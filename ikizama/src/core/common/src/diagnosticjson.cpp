#include <ikizama/core/common/diagnosticjson.h>
#include <ikizama/core/common/json.h>

#include <algorithm>

using namespace ikizama::core::common;

namespace {

// `{"line": l, "character": c}` of an offset.
std::string position(const SourceFile& source, int32_t offset)
{
    offset = std::clamp(offset, 0, source.text().length());
    const auto line = source.position(offset).line;
    return "{\"line\":" + std::to_string(line) + ",\"character\":" + std::to_string(offset - source.lineStart(line)) +
           "}";
}

std::string rangeOf(const SourceFile& source, const Span& span)
{
    return "{\"start\":" + position(source, span.start) + ",\"end\":" + position(source, span.end) + "}";
}

// `"file": ..., "range": {...}` of a label; empty when its file is not known.
std::string location(const Label& label, const std::vector<const SourceFile*>& sources)
{
    const auto fileId = label.span ? label.span->fileId : 0;

    if (fileId < 0 || static_cast<std::size_t>(fileId) >= sources.size() ||
        !sources[static_cast<std::size_t>(fileId)]) {
        return {};
    }

    const auto& source = *sources[static_cast<std::size_t>(fileId)];
    std::string range;

    if (label.span) {
        range = rangeOf(source, *label.span);
    }
    else if (label.line) {
        // Only the line is known: the range is its beginning.
        const auto start = position(source, source.lineStart(*label.line));
        range = "{\"start\":" + start + ",\"end\":" + start + "}";
    }
    else {
        return {};
    }

    return "\"file\":" + jsonString(source.name()) + ",\"range\":" + range;
}

std::string strings(const std::vector<std::string>& texts)
{
    std::string result = "[";

    for (std::size_t i = 0; i < texts.size(); ++i) {
        result += (i > 0 ? "," : "") + jsonString(texts[i]);
    }

    return result + "]";
}

} // namespace

std::string ikizama::core::common::jsonString(const std::string& text)
{
    return json::quote(text);
}

std::string ikizama::core::common::jsonLocation(const SourceFile& source, const Span& span)
{
    return "\"file\":" + jsonString(source.name()) + ",\"range\":" + rangeOf(source, span);
}

std::string ikizama::core::common::jsonLocation(const std::string& file, ikisize_t line)
{
    const auto start = "{\"line\":" + std::to_string(line) + ",\"character\":0}";
    return "\"file\":" + jsonString(file) + ",\"range\":{\"start\":" + start + ",\"end\":" + start + "}";
}

std::string ikizama::core::common::diagnosticToJson(const Diagnostic& diagnostic,
                                                    const std::vector<const SourceFile*>& sources,
                                                    const JsonMembers& members)
{
    std::string result = "{\"severity\":";
    result += diagnostic.severity == Severity::Error ? "\"error\"" : "\"warning\"";
    result += ",\"code\":" + jsonString(diagnostic.code);
    result += ",\"message\":" + jsonString(diagnostic.message);
    const auto primary = !members.location.empty() ? members.location
                         : diagnostic.primary      ? location(*diagnostic.primary, sources)
                                                   : std::string();

    if (!primary.empty()) {
        result += "," + primary;
    }

    result += ",\"labels\":[";
    bool firstLabel = true;
    const auto addLabel = [&](const std::string& where, const std::string& message, bool isPrimary) {
        if (where.empty()) {
            return;
        }

        result += firstLabel ? "" : ",";
        firstLabel = false;
        result += "{\"primary\":" + std::string(isPrimary ? "true" : "false") + "," + where +
                  ",\"message\":" + jsonString(message) + "}";
    };

    addLabel(primary, diagnostic.primary ? diagnostic.primary->message : std::string(), true);

    for (const auto& label : diagnostic.secondary) {
        addLabel(location(label, sources), label.message, false);
    }

    result += "],\"notes\":" + strings(diagnostic.notes);
    result += ",\"help\":" + strings(diagnostic.help);
    result += ",\"fixes\":[";
    bool firstFix = true;

    for (const auto& fix : diagnostic.fixes) {
        std::string edits;

        for (const auto& edit : fix.edits) {
            edits += (edits.empty() ? "{" : ",{") + location(Label::at(edit.span), sources) +
                     ",\"newText\":" + jsonString(edit.text) + "}";
        }

        result += std::string(firstFix ? "" : ",") + "{\"title\":" + jsonString(fix.title) +
                  ",\"safety\":" + (fix.isSafe() ? "\"safe\"" : "\"maybe\"") + ",\"edits\":[" + edits + "]}";
        firstFix = false;
    }

    return result + "]" + (members.extra.empty() ? "" : "," + members.extra) + "}";
}

std::string ikizama::core::common::diagnosticsToJson(const DiagnosticBag& diagnostics,
                                                     const std::vector<const SourceFile*>& sources)
{
    std::string result = "{\"diagnostics\":[";
    bool first = true;

    for (const auto& diagnostic : diagnostics.diagnostics()) {
        result += (first ? "\n" : ",\n") + diagnosticToJson(diagnostic, sources);
        first = false;
    }

    return result + (first ? "]}\n" : "\n]}\n");
}

std::string ikizama::core::common::diagnosticsToJsonLine(const std::vector<std::string>& diagnostics)
{
    std::string result;

    for (const auto& diagnostic : diagnostics) {
        result += (result.empty() ? "" : ",") + diagnostic;
    }

    return "{\"diagnostics\":[" + result + "]}\n";
}
