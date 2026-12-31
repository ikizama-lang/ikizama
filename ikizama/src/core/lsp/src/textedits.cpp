#include "textedits.h"

#include <ikizama/core/common/string.h>
#include <ikizama/core/compiler/designer.h>

#include <algorithm>
#include <vector>

namespace ikizama::core::lsp {

using ::ikizama::core::common::json::Value;

Value lineTextEdits(const std::string& before, const std::string& after, const std::optional<LineRange>& only)
{
    std::vector<std::size_t> starts{0};

    for (std::size_t i = 0; i < before.size(); ++i) {
        if (before[i] == '\n') {
            starts.push_back(i + 1);
        }
    }

    const bool endsWithBreak = before.empty() || before.back() == '\n';
    const auto lines = endsWithBreak ? starts.size() - 1 : starts.size();
    // The position of the start of a line of the old text (the end of the text after its last line).
    const auto position = [&](std::size_t line) {
        if (line < lines || endsWithBreak) {
            return Value::makeObject({{"line", std::min(line, lines)}, {"character", 0}});
        }

        const auto last = ::ikizama::core::common::UnicodeString::fromUTF8(before.substr(starts[lines - 1]));
        return Value::makeObject({{"line", lines - 1}, {"character", last.length()}});
    };
    auto edits = Value::makeArray();

    for (const auto& change : ::ikizama::core::compiler::designer::lineEdits(before, after)) {
        if (only && (change.first >= only->last || std::max(change.last, change.first + 1) <= only->first)) {
            continue;
        }

        edits.push(Value::makeObject(
            {{"range", Value::makeObject({{"start", position(change.first)}, {"end", position(change.last)}})},
             {"newText", change.text}}));
    }

    return edits;
}

} // namespace ikizama::core::lsp
