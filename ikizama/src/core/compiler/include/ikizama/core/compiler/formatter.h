#pragma once

#include <ikizama/core/common/diagnostic.h>

#include <optional>
#include <stdexcept>
#include <string>

namespace ikizama::core::compiler {

// T52: the formatter, one layout for the Ikizama code (docs/tools.md, "Formatting"). It lays out the tokens of the source
// again, with their comments, and changes nothing else: the text of the literals, the names and the comments stays as
// it is, so the program is the same (checked on every run: the formatted text gives the same tokens and comments).
struct FormatOptions
{
    // The longest line (in columns: a wide character counts two) that the formatter tries not to exceed.
    int width = 120;
    // The spaces of a level of indentation.
    int indent = 4;
    // U19: the source is a file of components (`.ikui`, isComponentFile()).
    bool components = false;
};

struct FormatResult
{
    // The formatted text (UTF-8, with the line breaks of the source: `\r\n` when its first line ends so); empty when
    // the source has syntax errors, which are in diagnostics: such a file is never changed.
    std::optional<std::string> text;
    ::ikizama::core::common::DiagnosticBag diagnostics;
};

// A bug of the formatter: the text it made is not the same program (it is not returned).
class FormatterError : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

// Formats a whole source file (UTF-8). Throws FormatterError on a bug of the formatter.
FormatResult formatSource(const std::string& source, const FormatOptions& options = {});

// U19: formats what a program writes in an object of a component (DU15): some of its members (`width: 10.0;`,
// `ui::Text { text: "a"; }`, `onClicked { ... }`), in the layout of a whole file and from a column, the indentation of
// the members of that object. The text has whole lines, the first one indented too. The positions of the diagnostics are
// those of the fragment.
FormatResult formatMembers(const std::string& members, int column, const FormatOptions& options = {});

} // namespace ikizama::core::compiler
