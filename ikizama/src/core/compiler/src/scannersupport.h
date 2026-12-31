#pragma once

// What the files of the scanner share.
#include <ikizama/core/common/string.h>

namespace ikizama::core::compiler {

// `text`, in the style of the other diagnostics.
inline common::UnicodeString quoted(const common::UnicodeString& text)
{
    return common::UnicodeString(u"`").append(text).append(common::UnicodeString(u"`"));
}

} // namespace ikizama::core::compiler
