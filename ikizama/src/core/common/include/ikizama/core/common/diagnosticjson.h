#pragma once

#include <ikizama/core/common/diagnostic.h>
#include <ikizama/core/common/source.h>

#include <string>
#include <vector>

namespace ikizama {
namespace core {
namespace common {

// T50: the diagnostics as JSON, for the tools (`ikizamac --diagnostics-format=json`, format in docs/tools.md). The
// positions are the ones of LSP: 0-based lines, characters in UTF-16 code units. sources: by file id (Span::fileId).
[[nodiscard]] std::string diagnosticsToJson(const DiagnosticBag& diagnostics,
                                            const std::vector<const SourceFile*>& sources);

// T66: what a runtime error adds to its diagnostic.
struct JsonMembers
{
    // The place of the error (jsonLocation()) instead of the one of its primary label, when it is not empty.
    std::string location;
    // More members, `"name":value,...`.
    std::string extra;
};

// T66: one diagnostic, a JSON object on one line.
[[nodiscard]] std::string diagnosticToJson(const Diagnostic& diagnostic,
                                           const std::vector<const SourceFile*>& sources,
                                           const JsonMembers& members = {});

// T66: a document with these diagnostics (diagnosticToJson()) on one line, for a stream that other things are written to.
[[nodiscard]] std::string diagnosticsToJsonLine(const std::vector<std::string>& diagnostics);

// T66: the members `"file"` and `"range"` of a place; without the text of the file only its line (0-based) is known.
[[nodiscard]] std::string jsonLocation(const SourceFile& source, const Span& span);
[[nodiscard]] std::string jsonLocation(const std::string& file, ikisize_t line);

// A JSON string literal (with the quotes) of a UTF-8 text.
[[nodiscard]] std::string jsonString(const std::string& text);

} // namespace common
} // namespace core
} // namespace ikizama
