# Components: the `.ikui` files

A `.ikui` file declares **components**: classes of the interface written as a tree of objects, with properties,
bindings, signals and handlers. Expressions and statements are ordinary Ikizama, checked by the same compiler; a `.iki`
program imports a `.ikui` file like a module.

```ikui
import ui;

export component Counter : ui::Window {
    property count : int = 0;

    title: "Counter";
    width: 360;
    height: 240;

    ui::Column {
        anchors.centerIn: parent;
        spacing: 12;

        ui::Text {
            text: $"Clicks: {count}";
            color: if (count > 9) ui::color("crimson") else ui::color("black");
            fontSize: 32;
        }
        ui::Rectangle {
            width: 120;
            height: 44;
            radius: self.height / 2.0;
            color: if (area.containsMouse) ui::color("#6366f1") else ui::color("#4f46e5");

            ui::MouseArea {
                id: area;
                anchors.fill: parent;
                hoverEnabled: true;

                onClicked { count += 1; }
            }
        }
    }
}
```

This file is the reference of the syntax (U17), decided with the user on 13/12/2026, and of what it means (U18,
[What a component means](#what-a-component-means)). How to write an application with components is in the
[guide](guide.md#components).

## A file of components

```
file           → importDecl* ( attribute* "export"? ( componentDecl | declaration ) )* EOF ;

componentDecl  → "component" IDENTIFIER ( ":" classType )? "{" componentMember* "}" ;  (top level or namespace)
componentMember → propertyDecl | signalDecl
               | attribute* modifier* ( fieldDecl | funDecl )           (as in a class, but `init` and `abstract`)
               | objectMember ;

propertyDecl   → attribute* visibility? "property" IDENTIFIER ":" type ( "=" expression )? ";" ;
signalDecl     → attribute* visibility? "signal" IDENTIFIER "(" ( parameter ( "," parameter )* )? ")" ";" ;
parameter      → IDENTIFIER ":" type ;
```

`importDecl`, `declaration`, `attribute`, `modifier`, `fieldDecl`, `funDecl`, `type`, `expression` and `blockStmt` are
those of the language ([grammar.md](../../ikizama/docs/grammar.md)). The top level of the file has only declarations
(components, functions, classes, enums, constants, variables): no statements (E0130). Several components can share a
file; as everywhere, only those marked `export` are seen by the files that import it.

## Objects

```
object         → qualifiedName "{" objectMember* "}" ;
objectMember   → idDecl                                                 (first, at most one)
               | assignment
               | handler
               | treeMember
               | behavior                                               (U15)
               | states | transitions ;                                 (U16, one of each)

idDecl         → "id" ":" IDENTIFIER ";" ;
assignment     → IDENTIFIER ( "." IDENTIFIER )* ":" expression ";" ;
handler        → HANDLER ( "(" ( handlerParameter ( "," handlerParameter )* )? ")" )? blockStmt ;
handlerParameter → IDENTIFIER ( ":" type )? ;
HANDLER        → a name that starts with `on` and a capital letter: `onClicked` (so no property has one: E0261) ;

treeMember     → object | repeater | condition ;
repeater       → "for" "(" IDENTIFIER ( "," IDENTIFIER )? "in" expression ")" treeBody ;
condition      → "if" "(" expression ")" treeBody ( "elif" "(" expression ")" treeBody )* ( "else" treeBody )? ;
treeBody       → treeMember | "{" treeMember* "}" ;
```

| Written | Is |
|---|---|
| `ui::Text { ... }` | a child object: an instance of a class of the module or of another component |
| `id: plus;` | the name of the object in the component, the first line of the object |
| `width: 100;` | the value of a property; ended by `;`, one per line |
| `anchors.fill: parent;` | a property of a group (`anchors`, `layout`, `drag`); the name is on one line |
| `onClicked { count += 1; }` | a handler: a block of statements, without `:` |
| `onMoved(event) { ... }` | a handler that uses what the signal gives |
| `for (x in items) ui::Text { text: x; }` | an object for each element, made again when the elements change; `for (i, x in items)` with the index |
| `if (ready) ui::Text { } else ui::Text { }` | objects that are there while the condition holds |
| `ui::ListView { for (x in items) Row { } }` | the rows of a view, made where they are seen (U23, [lists.md](lists.md)) |

- **The words** `component`, `property`, `signal`, `id`, `behavior`, `states` and `transitions` are recognized by their
  place in a `.ikui` file (and `when` in `states`); they are ordinary names everywhere else, and in the `.iki` files
  always.
- **`this`** is the component, in its whole tree and in its functions. **`self`** is the object being described and
  **`parent`** the one around it in the source (through `for` and `if`): both exist only in the tree, where they cannot be
  declared as names (E0129).
- An object is not a value: an object needed elsewhere is declared with an `id`, and its name is used.
- A component has no `init`: it is made from its declaration.

Compared with QML: every property ends with `;` and has a type checked by the compiler, the handlers have no `:`, a
repeater is a `for`, and several components share a file. Compared with Slint: `:` gives a value as there, an `id` is a
member instead of `name := Object`, a handler is named after its signal (`onClicked`).

### Values and bindings

`name: expression;` is a **value** when the expression is constant (`100`, `"Save"`, `ui::Cursor::PointingHand`,
`ui::color("#333")`), and a **binding** when it reads properties: the property then follows them.

### For the tools

The syntax is meant to be changed by programs too (the visual editor, DU15): the file is the only source, and an edit
changes only the text of a node.

- One form for each thing: no optional separators, no second way to write an `id`, a handler or a group.
- The canonical order of an object: its `id`, its properties (one per line), its handlers, its children.
- Every node (object, property, value, `id`, handler) has its exact source range, also in an incomplete file
  ([component.h](../../ikizama/src/core/compiler/include/ikizama/core/compiler/component.h)): an error in a member
  leaves the others.
- A literal value (`100`, `-8`, `"Save"`, `true`, `none`) is told from an expression by its syntax
  (`PropertyAssignment::isLiteral()`): the editor changes the former in a form and shows the latter as code.
- A program that writes code asks the formatter for its layout (`formatMembers()`, U19): an object or a property in the
  style and at the indentation of its place. The semantic model gives the objects of a file with the place of each of
  their members (`SemanticModel::components()`), and the core of the visual editor makes its operations changes of the
  text ([designer.md](designer.md)).
- The tools find the metadata of a property of a component, and the place of a component in the palette of the visual
  editor, in the attributes of the module `ui` written before them: `#[ui::metadata("Text", minimum = 0.0)]`,
  `#[ui::palette("Choices", icon = "switch")]`.
- Code of more than a few lines goes in the functions of the component, which a handler calls: the tree stays
  declarative.

### Animations

```
behavior       → "behavior" IDENTIFIER ( "." IDENTIFIER )* ":" expression ";" ;
```

`behavior opacity: ui::Ease(150, "out-cubic");` animates every change of the property of the object (U15,
[animations.md](animations.md)): the value is a `ui::Motion?`, given once when it is constant, else followed as a binding
(`ui::Ease(theme.duration, theme.curve)`); the property is a `real`, an `int` or a `ui::Color` (else `E0262`). The
animations are objects of the tree, kept by the item they are written in and not drawn; the parts of a group are written
inside it. Where a property takes a `ui::Property` (the `target` of an animation), a property named there is given itself,
not its value: `target: card.x;`, `target: phase;` (a property of the component).

```text
ui::Rectangle {
    id: card;
    behavior opacity: ui::Ease(150, "out-cubic");          // every change of opacity is animated
}
ui::NumberAnimation { target: card.rotation; to: 360; loops: ui::Animation::forever; running: busy; }
```

### States

```
states         → "states" "{" ( IDENTIFIER ( "when" "(" expression ")" )? "{" assignment* "}" )* "}" ;        (U16)
transitions    → "transitions" "{" ( stateName "->" stateName "{" assignment* "}" )* "}" ;                    (U16)
stateName      → IDENTIFIER | "*" ;
```

The states of an object ([states.md](states.md)): the values that some properties have while a state holds, over their
own; the first one written whose condition holds is the current one, else the one that the program chooses with `state`.
A transition gives a motion to the properties that a change of state animates.

```ikui
import ui;

component Card : ui::Rectangle {
    property accent : ui::Color = ui::color("teal");

    width: 160;
    height: 48;

    ui::Text { id: label; anchors.centerIn: parent; text: "Card"; }
    ui::MouseArea { id: area; anchors.fill: parent; onDoubleClicked { this.state = "wide"; } }

    states {
        pressed when (area.pressed) { scale: 0.97; label.color: accent; } // `label.color`: of the object `label`
        wide { width: 400; }                                              // chosen by the program
    }
    transitions {
        * -> pressed { scale: ui::Ease(80, "out-quad"); }
        * -> * { scale: ui::Ease(200); width: ui::Spring(400); }
    }
}

export component Main : ui::Window {
    Card { anchors.centerIn: parent; }
}
```

- The assignments in a state and in a transition can name an object of the component first (`label.color`), by the `id` of
  one that is visible there; a grouped property is as elsewhere (`anchors.margins`, `label.layout.margins`).
- A state gives values, not handlers nor objects (E0127); an object has one `states` and one `transitions`, and the names
  in each are different (E0263). A transition between states that the object has not is the error E0264 (of a component
  with states of its own, whose names are not known, it is not checked); an object that is not an item nor a window has
  no states (E0265).
- `state`, `states` and `transitions` are members of every item and window: a component cannot declare others with these
  names (E0235).
- The states written in an instance of a component come before the ones that the component gives itself.

### Containers

The objects written in an instance of a component are its children, as those of any item: they go after the ones of its
own tree. A component that holds them elsewhere names the object of its tree that does, by its `id` (U21):

```ikui
import ui;

#[container(content)]
component Card : ui::Rectangle {
    property title : string = "Card";

    implicitWidth: content.implicitWidth + 24.0;
    implicitHeight: content.implicitHeight + 48.0;
    radius: 8;
    color: ui::color("#f3f4f6");

    ui::Text { text: title; x: 12; y: 10; fontWeight: 700; }
    ui::Column { id: content; x: 12; y: 36; spacing: 6; }
}

export component Main : ui::Window {
    width: 320;
    height: 200;

    Card {
        title: "Fruits";
        anchors.centerIn: parent;
        for (fruit in ["Apple", "Pear"]) ui::Text { text: fruit; } // in `content`
    }
}
```

`parent` in those objects is the container, whose place in the component is seen from outside too (`card.content`, which
never changes). The objects of a component that extends it go there as well: `component Fruits : Card { ui::Text { } }`.
The container is an object with an `id` that always exists (E0260), and can be a component with its own container.

### The values that the user changes

A write breaks the binding of a property, also the write of a component to its own property. `#[input]` on a property says
that the component writes there what its user chose (a click on a check box): then the binding given from outside stays,
and the property follows it again at its next change.

```ikui
import io;
import ui;

component Toggle : ui::Rectangle {
    #[input]
    property on : bool = false;
    signal toggled(on : bool);

    width: 48;
    height: 24;
    color: if (on) ui::color("seagreen") else ui::color("silver");

    ui::MouseArea { anchors.fill: parent; onClicked { on = !on; toggled(on); } }
}

export component Main : ui::Window {
    property night : bool = false;

    width: 200;
    height: 100;
    color: if (night) ui::color("#111827") else ui::color("white");

    // It follows `night` and changes it: no click breaks the binding.
    Toggle { anchors.centerIn: parent; on: night; onToggled(value) { night = value; } }
}
```

A write from outside (`toggle.on = true`) still breaks it.

## Importing components

```
import "counter.ikui";

const counter = counter::Counter();
```

The path of an import in quotes can be a `.ikui` file, from a `.iki` or from another `.ikui` file; the rest is as for
the modules of the language (the name of the file, `as`, `export`, no cycles).

## What a component means

A component is a **class** (U18): `component Card : ui::Rectangle { ... }` is a class that extends `ui::Rectangle`
(T78c), made without arguments (`Card()`), which can have methods, be extended by a class or by another component, be
imported by a program and used as a type. Its `init` is written by the compiler from the declarations and the tree.

```ikui
import io;
import ui;

// A component without a base class: an object with properties, no tree.
component Settings {
    property dark : bool = false;
}

component Card : ui::Rectangle {
    property title : string = "Card";
    property clicks : int = 0;
    signal opened(times : int, title : string);

    width: 160;
    height: 48;
    radius: 8;
    color: if (settings.dark) ui::color("#1f2937") else ui::color("#f3f4f6");

    Settings { id: settings; }
    ui::Text { id: caption; text: $"{title} ({clicks})"; anchors.centerIn: parent; }
    ui::MouseArea {
        anchors.fill: parent;
        onClicked { clicks += 1; opened(clicks, title); }
    }

    fun reset() {
        clicks = 0;
    }
}

export component Main : ui::Window {
    title: "Cards";
    width: 400;
    height: 200;

    ui::Row {
        anchors.centerIn: parent;
        spacing: 12;
        Card { title: "One"; onOpened(n, which) { io::println($"{which} {n}"); } }
        Card { title: "Two"; onClicksChanged(n) { if (n > 2) { self.reset(); } } }
    }
}
```

| Written | Is |
|---|---|
| `property title : string = "Card";` | a property: a public field whose value is a `ui::Property<string>` (`title` reads and writes its value) |
| `signal opened(times : int, title : string);` | a public field holding a `ui::Signal<(int, string)>`; `opened(1, "a")` emits it |
| `var`, `const`, `fun` | the fields and the methods of the class, as in a class |
| `id: caption;` | a private constant field of the component that holds the object; in a repeater or a condition, a name of the function that makes its objects |
| `name: value;` | the value of a property of the object, given once when it is constant, else a **binding** |
| `onClicked { ... }` | a handler: a function connected to the signal (or a method of the host that takes a handler) |
| `onTitleChanged(t) { ... }` | a handler of the changes of a property |
| `onCompleted { ... }` | runs once the outermost component being made has all its objects and values |
| `ui::Text { ... }` | an object made by its class, without arguments, then given its values, then added to its parent |
| `behavior opacity: motion;` | U15: the property animates its changes with the motion, given once or followed, in the order of the values |
| `states { ... }`, `transitions { ... }` | U16: the states given to the object, whose first one is entered once the component is complete; the values, the conditions and the motions are functions, as the bindings |
| `ui::NumberAnimation { ... }` | U15: an object of the tree that is not an item: kept by the item around it, or a part of the group around it |

**Names.** Inside a component, its own members are seen by their names (`title`, `reset()`), after the local names and
before the names of the file; `this` is the component, `self` the object being described, `parent` the object around it
in the source (the `content` of a window). The members of a base class are reached through `this` (`this.width`).

**Values and bindings.** A value is constant when it is made of literals, constants, the objects of the tree and the
pure functions of the libraries (`ui::color("red")`, the standard library): it is given once, when the object is made. Any
other value is a binding: the property is computed again when something the expression reads changes. The compiler
finds what a binding reads when it can: the properties of the components and the properties of the host that it follows
(`count`, `area.containsMouse`, `first.width`); then the binding is given its dependencies and nothing is recorded when
it runs. A binding that calls a function of the program, reads a property only in one branch of an `if`, or a property
of an object that can change, finds them when it runs, as the bindings of U14. A binding that reads a variable or a field
(`var`) does not follow it: W0012.

**Fields.** The value of a `var` or of a `const` is computed once, before the properties, the signals and the objects of
the component are made: it can use the fields written before it, not the other members of the component nor its methods
(E0220). What depends on a property is a property too (`property shown : ui::Model<Task> = tasks.filtered((t) => t.done ==
done);`).

**Order.** `init` computes the fields, makes the objects of the properties (with their constant values) and of the signals, calls
`super.init()`, makes the objects of the tree, gives the values, the bindings and the handlers in the order they are
written (the ones of the component first), adds the children (the innermost first), then `onCompleted`, the innermost
first. A component made by the code of a program (`Card()`) has its `onCompleted` run before the call returns; one made
in the tree of another, once that one is complete.

**Repeaters and conditions.** `for (x in list) ...` and `if (c) ... else ...` in a tree make their objects with a
function of their own, in their place among the other children. When the list (or the condition) changes, before the
bindings are updated: the elements still in the list keep their objects while they keep their order among themselves
(a filter, an insertion or a removal touches only the elements that come or go); the others, new or moved, are made
again, and the objects that go are removed with their bindings and handlers. A change of a list in place
(`items.push(x)`, `items[0] = x`) of a property of a component is a change of the property.

**The repeater of a view** (U23, [lists.md](lists.md#the-rows)). The `for` written in an item that extends the class of the
views (`ui::ItemView`) makes the objects of a row with a function that takes two `ui::Property`, the index and the element;
their names in the objects are the values that they hold, so the bindings follow them (a static dependency) and the view
gives the row to another element by writing them. A view has one `for` (E0266), and its names cannot be written (E0206); the
repeaters inside it are ordinary ones. Any repeater goes over a `list<T>` or a model of the library (`ui::Model<T>`).

**A file of components as a program.** `ikizama-gui app.ikui` runs the file: its last exported component (else its last
component) with a base class is made and shown: a `ui::Window` is a window, an item gets a window of its size, which it
fills.

**For the tools (DU15).** Each object knows where it is written (`counter.ikui:12:5 Counter/Column/Text`, in the textual
tree as `source=` and by the command `source` of `ikizama-gui drive`); `ikizamac --no-debug-info` leaves it out.
`ikizama-dev components app.ikui` writes the catalog of the components of the file and of the ones it imports as JSON:
their properties with their types, values (literal or not) and documentation, their signals, the class of the objects
they take, the attributes of the modules (`#[ui::metadata("Text", editor = "multiline")]` on a property). U32: the
preview shows any component of a file with a base class (`ikizama-gui --preview --component Card`), and a component marked
`#[ui::preview("Long titles", appearance = "dark")]` is an example of others with the values of its tree
([tools.md](tools.md#the-preview---preview)).

**The library of the items.** The compiler knows the module of the host only through its declarations
(`NativeModule::components()`, [embedding.md](../../ikizama/docs/embedding.md)): the class of the items, of the
properties, of the signals, how each property of the host is followed (`NativeClass::tracking()`), the pure functions,
the property that holds the objects of a window (`container`), the class of the views and of the models (`view`, `model`)
and the hidden functions that the code of a component
calls. Another application can give its own items to the components (U30).
