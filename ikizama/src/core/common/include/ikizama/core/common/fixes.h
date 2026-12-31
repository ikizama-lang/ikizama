#pragma once

#include <ikizama/core/common/diagnostic.h>
#include <ikizama/core/common/source.h>
#include <ikizama/core/common/string.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace ikizama {
namespace core {
namespace common {

// T66: the last step of a compilation: the spans of the fixes are made exact with the text of the files (FixEdit::adjust),
// and the fixes that do not fit it are dropped (another text at that place, a file that is not there, two edits that
// overlap). sources: by file id.
void prepareFixes(DiagnosticBag& diagnostics, const std::vector<const SourceFile*>& sources);

// The files changed by applyFixes().
struct AppliedFixes
{
    // By file id: the whole new text.
    std::map<std::int32_t, UnicodeString> texts;
    // By file id: the edits made, in the order of the source, none overlapping.
    std::map<std::int32_t, std::vector<FixEdit>> edits;
    // How many problems were fixed.
    std::size_t count = 0;
};

struct ApplyOptions
{
    // Also the fixes to review (Fix::Safety::Maybe): the first one of each diagnostic.
    bool unsafe = false;
    // Only the fixes whose edits are all in this file; negative: of any file.
    std::int32_t onlyFile = -1;
};

// Applies together a fix of every diagnostic that has one. A fix that touches a place already changed by another is left
// for the next round: after a new compilation it is there again, if it is still needed.
[[nodiscard]] AppliedFixes applyFixes(const std::vector<Diagnostic>& diagnostics,
                                      const std::vector<const SourceFile*>& sources,
                                      const ApplyOptions& options = {});

// The text with the edits of one file made (they must not overlap).
[[nodiscard]] UnicodeString applyEdits(const UnicodeString& text, std::vector<FixEdit> edits);

} // namespace common
} // namespace core
} // namespace ikizama
