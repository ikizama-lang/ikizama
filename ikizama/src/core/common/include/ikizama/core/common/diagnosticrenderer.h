#pragma once

#include <ikizama/core/common/diagnostic.h>
#include <ikizama/core/common/source.h>

#include <string>
#include <vector>

namespace ikizama {
namespace core {
namespace common {

// Renders diagnostics as text in the style of rustc (see Diagnostic). Lines and columns are 1-based; columns
// count characters, and the underlines follow the display width of the text (East Asian wide characters and
// emoji take two cells, a tab four).
//
// Simplifications: a span over several lines is underlined only on its first line; labels on the same line
// must not overlap to be drawn nicely.
class DiagnosticRenderer
{
public:
    struct Options
    {
        // ANSI colors (decided by the caller: terminal detection, NO_COLOR).
        bool colors = false;
    };

    // Two constructors instead of a default argument: GCC rejects `Options options = {}` here, because the
    // default member initializers of a nested class are not usable before the enclosing class is complete.
    explicit DiagnosticRenderer(const SourceFile& source) : DiagnosticRenderer(source, Options{})
    {
    }

    DiagnosticRenderer(const SourceFile& source, Options options) : m_sources{&source}, m_options(options)
    {
    }

    // Several source files (modules, T26): the span of a label is in sources[span.fileId]; the first one is the main
    // file (used by the summary). The files must outlive the renderer; sources must not be empty.
    DiagnosticRenderer(std::vector<const SourceFile*> sources, Options options)
        : m_sources(std::move(sources))
        , m_options(options)
    {
    }

    // The diagnostic, ending with a newline.
    [[nodiscard]] std::string render(const Diagnostic& diagnostic) const;

    // All the diagnostics of the bag, followed by the summary (when there is one).
    [[nodiscard]] std::string render(const DiagnosticBag& bag) const;

    // "error: could not compile `file.iki` due to 2 previous errors; 1 warning emitted", or
    // "warning: `file.iki` generated 1 warning"; empty without diagnostics. Ends with a newline.
    [[nodiscard]] std::string summary(const DiagnosticBag& bag) const;

    // Number of terminal cells taken by a character.
    [[nodiscard]] static int displayWidth(UChar32 c);

private:
    // T66: the lines that a fix changes, before (`-`) and after (`+`); empty without the text of the files.
    [[nodiscard]] std::string renderFix(const Fix& fix, int gutter, std::int32_t mainFile) const;
    // The widest number of a line shown by a fix.
    [[nodiscard]] ikisize_t lastLine(const Fix& fix) const;
    [[nodiscard]] std::string paint(const std::string& text, const char* style) const;
    [[nodiscard]] const SourceFile& source(int32_t fileId) const;

    std::vector<const SourceFile*> m_sources;
    Options m_options;
};

} // namespace common
} // namespace core
} // namespace ikizama
