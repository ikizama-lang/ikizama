#pragma once

// U11: the reference of a native module in Markdown (gui/docs/reference.md for the module ui), written from its
// declarations (T80: the same text the tools read), so that it never says something the module does not do: the
// functions, the classes (items first, then the events, then the others) with their constructors, properties (type,
// default, range, group), methods and static members, and the enums. Kept up to date by ReferenceTests (IKIZAMA_BLESS=1
// rewrites the file).
#include <ikizama/core/common/native.h>

#include <string>

namespace ikizama::gui {

[[nodiscard]] std::string moduleReference(const core::common::NativeRegistry& registry, const std::string& module);

} // namespace ikizama::gui
