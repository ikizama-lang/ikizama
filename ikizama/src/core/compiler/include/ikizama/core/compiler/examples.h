#pragma once

// T70: the examples of the documentation comments (docs/grammar.md, "Examples in the documentation"): the code between
// two lines of three backquotes in the comments of a declaration, which `ikizama-dev test` compiles and runs.
//
//     // The area of a rectangle.
//     // ```
//     // geo::area(2.0, 3.0); // => 6.0
//     // ```
//     export fun area(w : real, h : real) : real { ... }

#include <ikizama/core/common/diagnostic.h>
#include <ikizama/core/common/source.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ikizama {
namespace core {
namespace compiler {

struct DocumentationExample
{
    // An expression with the value it must give: `area(2.0, 3.0); // => 6.0`.
    struct Check
    {
        // In program: where the assertion made from it starts (the span of its runtime error).
        int32_t start = 0;
        // In the source: from the expression to the value.
        ::ikizama::core::common::Span written;
    };

    // A line that the example must print: `// prints: 6`.
    struct Output
    {
        std::string text;
        // The comment, in the source.
        ::ikizama::core::common::Span span;
    };

    // The declaration, with the names around it: `area`, `Point::length`.
    std::string declaration;
    // Its number among the examples of the declarations with this name, from 1.
    int number = 1;
    // False for a block marked `no-run`: only compiled.
    bool run = true;
    // The opening line of the block, in the source.
    ::ikizama::core::common::Span opening;
    // The program: the code of the example at the same lines and columns as in the source, the rest of the file left
    // blank; the import of the file, which the example need not write, and the assertions made from the checks take the
    // place of the comments.
    ::ikizama::core::common::UnicodeString program;
    std::vector<Check> checks;
    std::vector<Output> output;
    // An expected value written where there is none to compare.
    std::optional<::ikizama::core::common::Diagnostic> error;

    // The place in the source of a span of program.
    [[nodiscard]] ::ikizama::core::common::Span inSource(const ::ikizama::core::common::Span& span,
                                                         const ::ikizama::core::common::SourceFile& source) const;
};

// The examples of a file, in order. fileName: its name without the folders (`geo.iki`), for the import. None in a file
// with syntax errors.
[[nodiscard]] std::vector<DocumentationExample> documentationExamples(const ::ikizama::core::common::SourceFile& source,
                                                                      const std::string& fileName);

// Whether a line of a documentation comment (without its slashes) opens a block with an example: three backquotes,
// alone or followed by `ikizama`, then perhaps `no-run`.
[[nodiscard]] bool opensExample(const std::string& line);

// The documentation as Markdown for the editors: the blocks of the examples say their language.
[[nodiscard]] std::string documentationMarkdown(const std::string& documentation);

} // namespace compiler
} // namespace core
} // namespace ikizama
