# States and transitions

A **state** of an item is a name, a condition and the values that some properties have while it holds: pressed, open,
narrow. A **transition** says how the properties go from a state to another (U16). They replace the bindings that repeat
the same condition for each property, and give them back their own values when the state ends.

The code is in `gui/src/module/states.h` (the groups of states, the values over the ones of the properties); the
transitions are behaviors of one change ([animations.md](animations.md)). The syntax is in
[ikui.md](ikui.md#states), every member in the [reference](reference.md).

```ikui
import ui;

export component Main : ui::Window {
    width: 320.0;
    height: 160.0;

    ui::Rectangle {
        id: card;
        anchors.centerIn: parent;
        width: 140.0;
        height: 60.0;
        radius: 8.0;
        color: ui::color("#e5e7eb");

        ui::Text { id: label; anchors.centerIn: parent; text: "Press me"; color: ui::color("#111827"); }
        ui::MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; }

        states {
            pressed when (area.pressed) { scale: 0.96; color: ui::color("#4f46e5"); label.color: ui::color("white"); }
            hovered when (area.containsMouse) { color: ui::color("#c7d2fe"); }
        }
        transitions {
            * -> pressed { scale: ui::Ease(80, "out-quad"); color: ui::Ease(80); }
            * -> * { scale: ui::Spring(300, 0.4); color: ui::Ease(200); }
        }
    }
}
```

## The current state

An item has one current state at most, `item.state` (its name, empty for none):

1. the first state **in the order written** whose `when` condition holds;
2. else the one that the program chose, `card.state = "wide";` (or a binding, `state: if (open) "wide" else "";`);
3. else none: the properties have their own values.

So the most important states come first (`pressed` before `hovered`), and a state chosen by the program is there again when
the condition that hid it ends. A state without a condition is only chosen by the program. A name that is no state is the
error `U0013`.

The conditions are followed as bindings: the state changes at the end of the handler, or before the next frame, once the
bindings that they read are up to date. `state` written by the program changes it at once. `onStateChanged(name) { ... }`
follows it, and the textual tree shows it: `Rectangle #card [90,50 140x60] state=pressed`.

Windows have states too: `states { narrow when (this.width < 400.0) { menu.visible: false; } }`.

## The values of a state

`scale: 0.96;` gives a value to a property of the item, `label.color: ...;` to one of another object of the component, by
its `id`. A value is given once when it is constant, else it is a binding, followed while the state holds.

What the property had is its **base**, suspended while a state changes it: a binding is not computed, and comes back up to
date when no state changes the property any more; so does a value; a width or a height that was not given goes back to the
one of the content. From a state to another, a property that both change goes straight from a value to the other.

- **A write of the program** to a property that the state changed (`card.width = 50.0`) is there until the state ends;
  then the base comes back. A program that wants to change the base does it outside the state, or in what the binding
  reads.
- **Two items** whose states change the same property (two rows that write in one label): the last one that entered its
  state shows; when it leaves, the other one, then the base.
- **An instance of a component** can have states of its own (`Card { states { ... } }`): they come before those that the
  component has in its declaration, in one group with them.
- **A state that changes what its condition reads** (`narrow when (self.width < 100.0) { width: 200.0; }`) would come and
  go forever: it is the error `U0002`, `box.state does not settle`.
- The first state of an item, when it is made, is entered without a transition.
- What a `for` or an `if` removes leaves its state: the properties of the other objects get their values back.

## Transitions

`from -> to { property: motion; }`: the properties named there are animated when the state changes so, with a motion each
(`ui::Ease`, `ui::Spring`, as for `behavior`). `*` is any state, and none. When several match, the most precise one is
taken: both names, then the state it goes to (`* -> pressed`), then the one it comes from (`pressed -> *`), then
`* -> *`.

- A property that the transition does not name changes at once, or as its `behavior` says; one that it names follows the
  transition, not the behavior.
- The motions are computed when the transition starts (`ui::Ease(theme.duration, theme.curve)`).
- **Interrupted** by another change of state, a property goes on from where it is, a spring with the velocity it has.
- A binding of the state whose value changes while the transition moves the property moves its end.
- Only a `real`, an `int` or a `ui::Color` can be animated (`E0262`). With reduced motion, and while the item is not
  shown, the values change at once. The opacity, the position, the scale and the rotation are animated on the render
  thread when nothing observes them, as every animation.

## From a program

```ikizama
import ui;

const window = ui::Window(title: "States", width: 320.0, height: 160.0);
const card = ui::Rectangle(x: 20.0, y: 20.0, width: 120.0, height: 60.0, color: ui::color("gray"));
const area = ui::MouseArea(width: 320.0, height: 160.0, hoverEnabled: true);
window.content.add(card);
window.content.add(area);

card.states = [
    ui::State("pressed", [ui::change(card.properties.scale, 0.9)], when: () => area.pressed),
    ui::State("wide", [
        ui::change(card.properties.width, () => window.width - 40.0),
        ui::change(card.properties.color, ui::color("teal")),
    ]),
];
card.transitions = [
    ui::Transition("*", "wide", [ui::animate(card.properties.width, ui::Ease(200))]),
];
card.state = "wide";
```

`ui::change(property, value)` gives a value, `ui::change(property, function)` a binding; `ui::animate(property, motion)` is
a motion of a transition. The list given to `states` takes the place of the one the item had, and the state is entered at
once. A `ui::State` belongs to one item.

## Tests

A test puts the item in its state as a user does, or writes `state`; `ui::test::settle()` waits for the end of the
transition, `ui::test::snapshot(name, wait: false)` takes the image of a moment of it ([animations.md](animations.md#tests)).
Example: `gui/examples/states.ikui`, tested by `gui/tests/apps/states.iki`.
