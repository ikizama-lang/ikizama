#pragma once

#include <ikizama/core/common/native.h>

namespace ikizama {
namespace tests {

// U18: a module `ui` of the host for the tests of the components (`.ikui` files), as small as the protocol allows
// (NativeModule::components()): the classes `Item`, `Text`, `Area`, `Window`, `Property<T>` and `Signal<T>`, U23 `View`
// (which keeps the objects of its `for`) and `Items<T>` (a `Model<T>`), and the hidden functions that the code of the
// components calls. It has no graph: a property with a binding calls its function at each
// read, the repeaters make their objects again when the tree is described, and `ui::settle()` calls the handlers of the
// properties that changed. The real library is in gui/ (its module is named `ui` too).
//
//   item.describe()        the tree: `Item "label" [Text "a", Text "b"]`
//   area.click(x, what)    runs the handlers given to `onClicked`
//   ui::settle()           the handlers of the changes
//   ui::bindings()         the dependencies of each binding made so far: `text(count)`, `width(?)` when not known
// Each call forgets what the programs before did (one program at a time).
[[nodiscard]] const ::ikizama::core::common::NativeRegistry& componentsRegistry();

} // namespace tests
} // namespace ikizama
