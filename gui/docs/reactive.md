# The reactive core

How the GUI library keeps properties up to date with the properties they are computed from (U13 of the plan,
[docs/GUI-PLAN.md](../../docs/GUI-PLAN.md)): properties, bindings, effects and the graph that links them, in C++. For
the people who work on the library; the scripts get the same thing through the module `ui` (U14, "From Ikizama" below; the
[guide](guide.md#properties-and-bindings) shows how to use it), and the `.ikui` files give the bindings the dependencies
found by the compiler (U18, "Components" below). The code is in `gui/src/reactive/`, the part of the scripts in
`gui/src/module/reactive.cpp`.

## Properties

A property known to the graph is a **node** of the graph. There are two kinds:

- a `Property<T>` (`reactive/property.h`): a value of its own, `get()` and `set()`, for C++. (The `ui::Property` of a
  program is an `Observable` with one property: its value is traced by the collector of the scripts.)
- a property of an `Observable` (`reactive/observable.h`): an object, an item, that keeps its properties in its own
  fields and declares each one with an `ObservableProperty`: its name and how to read and write it. The properties of the
  items are `ItemProperties::x`, `width`, `opacity`, ... (`items/item.h`), `RectangleProperties::color`, `radii`, ...
  (`items/rectangle.h`) and `TextProperties::text`, `color`, `fontSize`, ... (`items/text.h`). The read-only ones
  (`hovered`, `activeFocus`, `visibleFocus`, `disabled`) can be read by a binding, not bound. The properties that
  only the scripts bind (U14) are declared by their key alone (`PropertyKey`: `ItemProperties::cursor`,
  `MouseAreaProperties::pressed`, `FlickableProperties::contentY`, ...) and go through `graph.read(object, key, get)` and
  `graph.bindWith(object, key, evaluate)`.

Nothing is allocated for a property until a binding reads it or is bound to it: a `Property<T>` is its value and a null
pointer, an item has one pointer for all its properties. The setters of an item tell the graph about the property with
two calls, each one test of a pointer while nothing observes the item:

- `propertyWritten(key)`: the program writes the property (a binding on it breaks, see below);
- `propertyChanged(key)`: its value changed, whatever the reason (a width given by a layout, an implicit size measured
  again, the hover): what reads it is to be evaluated again.

An item property that changes without a setter (the width that follows the implicit width, the hover set by the router of
the input) only calls `propertyChanged()`. A new property of an item gets its key next to the others and the two calls in
its setter (`assignProperty(key, field, value)` does both for a property kept in a field); **its observers must hear
every change of the value its getter returns**, else a binding that reads it stays old in silence. The state that follows
the input (`pressed`, `mouseX`, the position of a Flickable) is compared with the one last told (`reportState()`) before
the signals are emitted, so that their handlers read the bindings up to date.

## Bindings

```cpp
ReactiveGraph graph;
Property<int> count(0);
graph.bind(*label, TextProperties::text, [&] { return "Clicks: " + std::to_string(graph.read(count)); });
graph.bind(*bar, ItemProperties::width, [&] { return graph.read(*panel, ItemProperties::width) / 2; });
```

A binding computes a property from others. Its function reads them through the graph (`graph.read(property)`,
`graph.read(item, key)`), which records them as its **dependencies**, again at each evaluation: a binding that reads
`a` or `b` depending on a flag depends only on the one it read last. Reading the same property twice makes one
dependency. With its dependencies given (`graph.bind(target, {graph.dependency(a)}, function)`, what U18's compiler will
do), what the function reads is not recorded.

The value a binding computes is written by the setter of the property, so an item marks itself dirty, asks for a frame,
lays out again, as when the program writes it.

## Push, then pull

A write only marks (push): the bindings that read the property are **dirty**, the ones downstream of them, which read
what those compute, are **to check**; they wait in a list. Nothing is evaluated then: ten writes in a handler cost ten
marks. The bindings are evaluated later (pull):

- all the waiting ones by `updateBindings()`: the scene runs it before each round of its layout
  (`Scene::updateLayout()`, also when the program reads a geometry or the router of the input looks for the item under
  the pointer), and the VM thread before it builds each frame;
- one when its property is read: `Property::get()`, `graph.read()` (the bindings it depends on first).

A binding to check first brings its own dependencies up to date, then compares their versions with the ones it read: it
is evaluated only if one of them really changed. A dirty one is evaluated, and its function pulls what it reads first.
So every binding is evaluated after what it reads, at most once for a change (a topological order without sorting), and
a binding never sees a mix of old and new values (no glitch): in a diamond, `bottom = left + right` with both sides
computed from `a`, a write of `a` evaluates `bottom` once, with both sides new. A binding whose new value is the same
as before stops the push there: what reads it is checked, not evaluated.

The pull walks the dependencies with a stack of its own, not with recursion: a chain of ten thousand bindings updates
from either end.

## Writing a bound property

A write by the program to a property with a binding **breaks the binding**: the value written stays and the binding is
gone (`hasBinding()` false). The binding's own writes do not break it. This is what QML (an assignment from JavaScript),
Qt 6's bindable properties and Slint do, and what the rest of the plan needs: a handler that sets a property bound by
default (the width of an item that the user resizes, a color changed on a click), the states and transitions of U16
that set values over the bindings, an animation that runs from the current value. An error instead would make the
program check whether a property is bound before writing it, and a binding of a component could never be overridden by
whoever uses it. The price is a binding broken by mistake, silently; the textual tree with the properties shows the
bound ones (`bound=text,width`, U14). `Text::setStyle()` writes only the properties of the style whose value it changes: setting
the size does not break a binding on the color.

An **animation** (U15) writes over a binding without breaking it: its writes are made in `graph.keepingBindings()`, and
the binding writes again when what it reads changes. `graph.hasObservers()` tells whether a binding or a handler reads a
property: an animation of it then stays on the VM thread ([animations.md](animations.md)).

A **state** (U16) puts its value over a binding for a while: `graph.suspend()` takes the binding off the property, which
keeps its value, and gives a handle that holds it, not evaluated whatever changes; `graph.resume()` gives it back, and it
computes the value again ([states.md](states.md)).

`graph.unbind()` removes a binding without writing; `graph.bind()` on a bound property replaces its binding.

## Loops and bindings that do not settle

A binding that reads, directly or not, the property it computes is a **loop**: found when the pull reaches a binding
already being updated below it, reported with the properties in it, in order:

```
binding loop: a.width -> Rectangle@4.width -> a.width
```

(an item is named by its `name`, else its type and its reference in the textual tree). The bindings of the loop are left
as they are until the next update, when the loop is found and reported again; the values stay finite. A binding or an
effect evaluated more than 100 times in one update (it writes what it reads, through a side effect) **does not settle**:
reported and left until the next update. Both are `ReactiveError`s given to `setOnError()` with their codes of the
[catalog](errors.md), `U0001` and `U0002`; the module `ui` reports them as the errors of the handlers.

## Effects and batches

An effect is a binding without a property: a function run again when what it read changes, for what reacts to a change
outside the graph (U14: the handlers of `onChanged()`). It runs at the first `flush()` after it is made, then after a
change of what it read. `flush()` updates the bindings, then runs the effects waiting, until nothing waits; the effects
see every binding up to date. The effect lives while its handle (`Effect`) does.

A `batch()` groups writes: the effects wait for its end, even if something updates the bindings inside it (a read of a
geometry), and run once, with the final values, when the outermost batch ends (`flush()`).

The graph tells `setOnScheduled()` when something starts to wait after nothing did: the VM thread asks for a frame. Its
frame then runs `flush()` and the layout of the scenes, a few rounds while an effect changes what a layout changes back.

## From Ikizama

The module `ui` (U14, `gui/src/module/reactive.cpp`) gives the graph to the programs with three classes:

- **`ui::Property<T>`** is a property, with `get()`, `set()`, `value`, `bind(function)`, `unbind()`, `bound` and
  `onChanged(handler)`. It is either a value of the program (`ui::Property(0)`) or a property of an item, from the view
  `item.properties`: `label.properties.width` is a `ui::Property<real>`, so the function of a binding and the handlers
  are typed by the compiler. Each class of items has its view (`ui::TextProperties`, whose base is `ui::ItemProperties`).
- **`ui::Signal<T>`** has `connect(handler, owner)`, `emit(value)`, `disconnectAll()` and `connections`.
- **`ui::Connection`**, returned by `onChanged()` and `connect()`, has `disconnect()` and `connected`.

**Dependencies.** Every property of the module is read through the graph, as a field (`label.width`) or as a
`ui::Property`: in the function of a binding the read is recorded, outside of one it costs a test. The views are
followed as a whole (`item.anchors.margins` depends on the anchors of the item, `item.layout` and `area.drag`
likewise), `geometry` through its four numbers, the size of a window through its `content`. What is not a property of
the module is not followed: the variables and the fields of the program, `timer.running`, `window.open`.

**When things run.** The function of a binding runs when its property is read, or before the next frame. Every call of
the library into the program (a handler, a timer, an `emit()`) is a batch: the handlers of the changes run when the
outermost one returns, once for each property, with its last value; the changes of the top level are handled before the
first frame. A handler of changes is called only for a change made after it was connected, and what it reads is not a
dependency.

**Same value.** A write of the value that a `ui::Property` already has changes nothing: the same number, the same text,
the same object. Two objects are different even when they are equal (two `ui::color("red")`).

**Errors.** A runtime error in the function of a binding is reported as the one of a handler, and the property keeps its
value until something the function read changes. Binding or writing a read-only property is `U0005`.

**Who holds what.** The graph is not a root of the collector. The function of a binding is held by the binding and traced
through its object (`Reactions`, in the attachment of the item or in the `ui::Property`), so it lives while the object is
reachable from the program or from a window, and goes when the binding breaks; a cycle label → function → label is
collected. A handler of changes goes with its property. A handler of a signal is held by the signal, or by its `owner`
when it has one: then it goes with that item.

## Components

The code of a component ([ikui.md](ikui.md), U18) binds the properties through the hidden functions of the module
(`gui/src/module/components.cpp`): `$bind(object, name, function, dependencies)` binds the property of an item, of a view
of an item (`anchors.margins`, `layout.fillWidth`: each has a key of its own, `ViewProperty`), of a window (`title`,
`width`, `color`: a window is an `Observable` too) or a `ui::Property` of a component. When the compiler knows what the
value reads, it passes the objects and their properties, and the binding is made with them as its given dependencies
(`ReactiveGraph::dependency()`): nothing is recorded when it runs. Otherwise it passes none, and the binding records its
dependencies as those of U14. `ReactiveGraph::Statistics::givenDependencies` counts the bindings made so.

**Structural effects.** A repeater or a condition of a tree (`DynamicChildren`) is an effect that makes and removes
objects: `ReactiveGraph::structure()` runs it at once, then again when its list or its condition changed, **before the
bindings** that wait and in the order they were made (the outer before the inner), so that no binding of an object that
is going is evaluated after what it reads is gone. The objects made for an element remember what was made while their
function ran (bindings, handlers of changes, the repeaters inside them): it is undone when they go, also if the items
live on until the collector takes them. The elements still in the list keep their objects (compared as a write of a
`ui::Property` compares its values): matched by value, those of the longest run in the old order stay where they are and
the others are made again in their new places, so that a filter, an insertion or a removal makes or removes only the
objects of the elements that come or go. With the index used (`for (i, x in ...)`), only those at the beginning (and
those at the end while the length stays).

`$input(property, value)` (U21) is the write of a component into its own property `#[input]`: the value changes and what
reads it follows, but the binding that the property was given stays, and writes again at the next change of what it reads
([ikui.md](ikui.md#the-values-that-the-user-changes)).

## Lifetimes and memory

Nodes, bindings and the links between them (a link is in the list of the dependencies of its binding and in the list of
the observers of its node) come from pools. A write in a stable state, when the bindings read the same properties as
last time, allocates nothing: the links are reused in place, the lists of the graph keep their capacity
(`ReactiveGraph::statistics()`, checked by `ReactiveTests.StableWriteAllocatesNothing`).

- An item or a `Property` that goes releases its nodes: its bindings go, and the links of the bindings that read it lose
  their source (they keep their value; the link goes at their next evaluation).
- A binding removed while the graph is busy (it unbinds itself, its item is destroyed by an effect) is freed when the
  graph is no longer busy; what its function holds goes last.
- A graph that goes before its properties tells them: they forget their nodes.
- A function that throws leaves the graph as it was (the exception goes on to the caller of `flush()`).

A node belongs to one graph: the VM thread has one (`VmThread::graph()`), for all its windows (a binding may read an
item of another window). It is not thread-safe, like the items.

## Costs

`ReactiveTests.Benchmark` (`IKIZAMA_GUI_BENCHMARK=1`, in Release) measures a write followed by `flush()` with N bindings
that read the property, the write alone (the marks), and a setter of an item that nothing observes. The numbers of the
last run are in the notes of U13 in the plan. `BindingTests.Benchmark` measures the same from Ikizama: a change with N
bindings that read it among 10,000 that do not (only the N functions run), and the longest frame while the collector
works on 10,000 items with their bindings; the numbers are in the notes of U14.
