#include <ikizama/core/compiler/designer.h>
#include "designeroperations.h"

#include <algorithm>
#include <string_view>

namespace ikizama::core::compiler::designer {

using ::ikizama::core::common::Span;
using ::ikizama::core::common::UnicodeString;
namespace json = ::ikizama::core::common::json;

namespace {

const char* const KIND_NAMES[] = {
    "insert", "remove", "move", "setProperty", "removeProperty", "setId", "wrap", "unwrap", "duplicate", "addHandler"};

} // namespace

Result apply(const std::string& source,
             const SemanticModel& model,
             int32_t fileId,
             const Operation& operation,
             const FormatOptions& format,
             const std::vector<Span>& errors)
{
    const Source text(source);

    try {
        Designer designer(text, model, fileId, format, errors);
        return designer.run(operation);
    } catch (const Refused& refused) {
        Result result;
        result.error = refused.reason;
        return result;
    } catch (const FormatterError& error) {
        Result result;
        result.error = std::string("the formatter failed: ") + error.what();
        return result;
    }
}

std::optional<Operation> readOperation(const json::Value& value, std::string& error)
{
    if (!value.isObject()) {
        error = "the operation is not an object";
        return std::nullopt;
    }

    Operation operation;
    const auto& kind = value["kind"];
    const auto* name = std::find_if(std::begin(KIND_NAMES), std::end(KIND_NAMES), [&](const char* known) {
        return kind.isString() && kind.asString() == known;
    });

    if (name == std::end(KIND_NAMES)) {
        error = "unknown kind of operation" + (kind.isString() ? " `" + kind.asString() + "`" : std::string());
        return std::nullopt;
    }

    operation.kind = static_cast<Operation::Kind>(name - std::begin(KIND_NAMES));
    const auto text = [&](const char* key) {
        const auto& field = value[key];
        return field.isString() ? field.asString() : std::string();
    };

    if (value["object"].isString()) {
        operation.objects.push_back(value["object"].asString());
    }

    if (value["objects"].isArray()) {
        for (const auto& object : value["objects"].asArray()) {
            if (!object.isString()) {
                error = "`objects` has a value that is not a path";
                return std::nullopt;
            }

            operation.objects.push_back(object.asString());
        }
    }

    if (const auto& place = value["place"]; place.isObject()) {
        operation.place.parent = place["parent"].isString() ? place["parent"].asString() : std::string();
        operation.place.before = place["before"].isString() ? place["before"].asString() : std::string();

        if (place["index"].isNumber()) {
            if (place["index"].asInteger() < 0) {
                error = "the index of the place is negative";
                return std::nullopt;
            }

            operation.place.index = static_cast<std::size_t>(place["index"].asInteger());
        }
    }

    operation.className = text("class");
    operation.import = text("import");
    operation.text = text("text");
    operation.name = text("name");
    operation.value = text("value");
    operation.target = text("target");

    if (const auto& values = value["values"]; values.isObject()) {
        for (const auto& [property, written] : values.asObject()) {
            if (!written.isString()) {
                error = "the value of `" + property + "` in `values` is not a text";
                return std::nullopt;
            }

            operation.values.emplace_back(property, written.asString());
        }
    }

    return operation;
}

std::vector<LineEdit> lineEdits(const std::string& before, const std::string& after)
{
    const auto split = [](std::string_view text) {
        std::vector<std::string_view> lines;
        std::size_t start = 0;

        while (start < text.size()) {
            const auto end = text.find('\n', start);
            const auto next = end == std::string_view::npos ? text.size() : end + 1;
            lines.push_back(text.substr(start, next - start));
            start = next;
        }

        return lines;
    };
    const auto a = split(before);
    const auto b = split(after);
    std::size_t prefix = 0;

    while (prefix < a.size() && prefix < b.size() && a[prefix] == b[prefix]) {
        ++prefix;
    }

    std::size_t suffix = 0;

    while (suffix < a.size() - prefix && suffix < b.size() - prefix &&
           a[a.size() - 1 - suffix] == b[b.size() - 1 - suffix]) {
        ++suffix;
    }

    const auto n = a.size() - prefix - suffix;
    const auto m = b.size() - prefix - suffix;
    const auto joined = [&](std::size_t first, std::size_t last) {
        std::string text;

        for (auto k = first; k < last; ++k) {
            text += b[k];
        }

        return text;
    };

    if (n == 0 && m == 0) {
        return {};
    }

    if (n == 0 || m == 0 || n * m > 4'000'000) {
        return {{prefix, prefix + n, joined(prefix, prefix + m)}};
    }

    // lengths[i][j]: the longest common subsequence of a[i..] and b[j..] (of the middles).
    std::vector<std::vector<std::uint32_t>> lengths(n + 1, std::vector<std::uint32_t>(m + 1, 0));

    for (auto i = n; i-- > 0;) {
        for (auto j = m; j-- > 0;) {
            lengths[i][j] = a[prefix + i] == b[prefix + j] ? lengths[i + 1][j + 1] + 1
                                                           : std::max(lengths[i + 1][j], lengths[i][j + 1]);
        }
    }

    std::vector<LineEdit> edits;
    std::size_t i = 0;
    std::size_t j = 0;
    std::optional<std::pair<std::size_t, std::size_t>> open;
    const auto close = [&]() {
        if (open) {
            edits.push_back({open->first, prefix + i, joined(open->second, prefix + j)});
            open.reset();
        }
    };

    while (i < n || j < m) {
        if (i < n && j < m && a[prefix + i] == b[prefix + j]) {
            close();
            ++i;
            ++j;
            continue;
        }

        if (!open) {
            open = std::pair{prefix + i, prefix + j};
        }

        if (j < m && (i == n || lengths[i][j + 1] >= lengths[i + 1][j])) {
            ++j;
        }
        else {
            ++i;
        }
    }

    close();
    return edits;
}

const SemanticModel::TreeObject* objectAt(const SemanticModel& model, int32_t fileId, int32_t offset)
{
    for (const auto* component : model.components(fileId)) {
        for (const auto& object : component->objects) {
            if (object.classSpan.start == offset && object.parent) {
                return &object;
            }
        }
    }

    return nullptr;
}

const SemanticModel::TreeObject* objectNamed(const SemanticModel& model,
                                             int32_t fileId,
                                             const std::string& path,
                                             const SemanticModel::ComponentTree** component)
{
    for (const auto* tree : model.components(fileId)) {
        for (const auto& object : tree->objects) {
            if (!object.path.empty() && object.path == path) {
                if (component != nullptr) {
                    *component = tree;
                }

                return &object;
            }
        }
    }

    return nullptr;
}

} // namespace ikizama::core::compiler::designer
