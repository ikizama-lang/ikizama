# The components and the controls (the `.ikui` files, `gui/lib`)

Notes for who works on the components in the compiler and the library `controls`: how it is made and what a change
must not forget. The tasks (`Txx`, `Uxx`) are those of the plans in `docs/`.

## The syntax

- U17: the components, the `.ikui` files (grammar [gui/docs/ikui.md](../ikui.md)), in the compiler of the
  language: `Parser::Source::Components` (chosen by the extension, `isComponentFile()`), `componentparser.cpp` (the
  words `component`, `property`, `id`, ... recognized by their place, `checkWord()`: a new one goes in
  `syntaxes/ikui.tmLanguage.json` too), the tree in `component.h` (`ComponentStmt`, `ObjectNode`,
  `PropertyAssignment`, `HandlerMember`, `RepeatMember`, `ConditionMember`, `StatesMember`, `TransitionsMember`, each
  with its exact span; `self`/`parent` are `VariableExpr::object()`).
- Tests `componenttests.cpp`, `tests/programs/components/**/*.ikui`.

## What a component becomes

- U18: the components compiled ([gui/docs/ikui.md](../ikui.md), "What a component means"): a `ComponentStmt` is
  lowered to a `ClassStmt` marked `isComponent()` by `Compiler::lowerComponent()` (`compilercomponents.cpp`, called by
  `flattenNamespaces()`): properties and signals are fields with
  `ClassStmt::Field::component`/`ClassInfo::Field::component` (`Function::ComponentField`, `.ikb` 4.25; the type of a
  property field is `ui::Property<T>`, `ClassInfo::Field::valueType()`), the objects with an `id` private const
  fields, and `init` is statements plus `ComponentExpr` steps (one `Expr` node, `Operation`
  Property/Signal/Assign/Handler/Object/Add/Repeat/Select/Show; walkers have a case for it), analyzed in
  `componentanalysis.cpp` (`ExpressionAnalyzer::visit(ComponentExpr)`: constant value or binding by
  `isConstantValue()`, the static dependencies by `Dependencies`, else `nullopt`, W0012; handlers by method of the
  host, signal, `on<P>Changed`, `onCompleted`; errors E0254–E0259) and emitted as calls of the hidden functions of the
  module of the host (`$bind`, `$add`, `$repeat`, ...). The names of a component inside it are `Expr::replacement()`
  set by the analysis (`componentMember()`: `count` → `this.count`), which `Compiler::emit()` follows; a property
  field read is a `MemberAccess::Kind::NativeProperty` with `throughField` (the `value` of the object in the field), a
  signal called is `MemberAccess::Kind::Signal`. The compiler knows the host only by the protocol in `native.h`:
  `NativeModule::components()`, `NativeRegistry::componentsModule()`, `NativeProperty::tracking` (`PropertyTracking`),
  `NativeFunction::pure`, `NativeClass::container()` (all in the declarations JSON); `onCompleted` around a component
  made outside a tree (`beginComponent()`: `$mark`/`$complete`). `ikizama-dev components` writes the catalog
  (`componentcatalog.h`); `CompilerOptions::componentSources` (off with `--no-debug-info`) gives each object its
  place.
- Tests: `tests/programs/components/{run,errors,modules,without_library}` run with the toy module of
  `tests/core/global/.../componentsmodule.h`.

## The behaviors

- U15 in the compiler: `behavior name: motion;` is a `BehaviorMember` (`ObjectMember::Kind::Behavior`,
  `TreeMember::Kind::Behavior` in the model, `TreePosition::behavior` for the completion), lowered to
  `Operation::Behavior` (`analyzeBehavior()`: a writable property of type `real`, `int` or a class of
  `NativeComponents::animated`, else E0262; the motion a `NativeComponents::motion`?, constant or followed) and
  emitted as `$behavior(object, name, f, deps)`; the objects of a tree that are not items are the classes of
  `NativeComponents::objects` (`isTreeObject()`: added to the item around them, kept by it; a host with `children()`
  that is not an item takes them, the parts of a group); a property named where a `ui::Property` is expected is the
  property itself (`propertyReference()`: `card.x` → `card.properties.x`, `phase` → the field,
  `GetExpr::readsPropertyObject()`).

## The library of the controls

- U20: the library `controls` ([gui/docs/controls.md](../controls.md)): `gui/lib/*.ikui` (the files are listed
  in `gui/lib/CMakeLists.txt`, `theme.ikui` first: **a new control is a new file there**), one module of several files
  (`ikizamac --lib controls a.ikui b.ikui`, `CompilationOptions::libraryFiles`), compiled by the build with the
  declarations of `ui` written by the build tool `gui-declarations` into `controls.ikl`, installed in `lib/ikizama`
  and embedded (`embeddedLibraries()`; the CMake target `ikizama::gui` is `gui` + `gui-controls`); found by
  `GuiLibraryLoader` (`module/libraries.h`: the files first, then the embedded ones), used wherever a program is run
  (runner, tests, drive, `--dap` through `dap::Session::Options::libraries`). `controls::theme` (`CurrentTheme`) is
  always the same object, whose values follow its `source` (a `Theme`): **a new value goes in `Theme` and in
  `CurrentTheme`**, and no name starts with `on` + capital (it is a handler: hence `textOnAccent`). `ui::appearance()`
  (`window/appearance.h`, `Appearance`, one per `VmThread`; `module/appearance.cpp`): scheme, dark (also from the
  system: `events::SystemScheme`), accent, density, high contrast; from outside `--appearance "dark compact"` and the
  command `appearance` of `drive`/MCP (`readAppearance()`). For the controls: `Item::setImplicitWidth/Height()` (given
  by the program, win over the content), the read-only `disabled` (effective) and `visibleFocus`,
  `MouseArea::click()`; colors in `render/colormath.h` (`ui::Color.mix()`, `contrast()`); `NativeClass::immutable()`:
  the methods of a class of values are pure, so a binding that calls them keeps its static dependencies.
- Tests: `controlstests.cpp`, `gui/tests/apps/theme.iki`, the blocks of `controls.md`.

## The controls

- U21: the controls ([gui/docs/controls.md](../controls.md), "The controls"): `button.ikui` (Button,
  ToolButton), `check.ikui` (CheckBox, RadioButton, Switch), `slider.ikui`, `progress.ikui`, `spinbox.ikui`,
  `panes.ikui` (Pane, Frame, GroupBox, ToolBar, ScrollView, SplitView, Separator), `tabs.ikui`; `FocusRing`. Two
  attributes of the language for the components: **`#[container(content)]`** on a component (the objects written in
  its instances go into the object with that `id`, which is public: `Function::ComponentField::Container`, `.ikb`
  4.26; `ExpressionAnalyzer::containerOf()`, also for `parent`; E0260) and **`#[input]`** on a property (a write of
  the component itself, `writesOwnInput()` → `MemberAccess::input` → the hidden function `$input`, keeps the binding
  given from outside: every value that the user changes is declared so). In `ui`: `accessibleState`/`accessibleValue`
  (the states of a control in the textual tree and the selectors: `:checked`, `value=40`), the read-only `mirrored`
  and `shown` (a timer of a control runs only while it is shown, and its function checks it: what a `for`/`if` removes
  loses its bindings), `ui::StackLayout`, `ScrollBar.color`, `#[ui::palette("Choices", icon = "switch")]` on a
  component (DU15); `Item::revealDescendant()`: the focus of the keyboard scrolls into view.
- Tests: `gui/tests/apps/controls.iki` (on the pages of `gui/examples/gallery.ikui`; its images are those of
  `controls.md`), `coffee.iki`.

## The tab bar

- U21b: the `TabBar` scrolls its tabs (a `ui::Flickable` with arrows over its edges where tabs are hidden; the chosen
  tab brought into view by `ui::Item.reveal()`); `Flickable::scrollBy()`, `Flickable::scrollPadding()` (CSS's: what
  something over the edges covers; for the tests `uncoveredRect()` in `treedump.h`), `SceneHost::reducedMotion()`
  (programmatic scrolls at once), a mirrored Flickable starts at the right (`Item::mirroredChanged()`); the pointer
  actions of the tests scroll an item into view first (`AppDriver::revealInFlickables()`). Test
  `gui/tests/apps/tabs.ikui`.
