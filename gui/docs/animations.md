# Animations

How the properties of an application move over time (U15): a change animated by a **behavior**, the **animations** a
program starts and stops, the **curves** and the **springs** they move along. They run in C++, on the clock of the frames:
a script only says what moves, never steps it, and the ones that can run on the **render thread** go on while the script
is busy. The [states and their transitions](states.md) (U16) are built on them.

The code is in `gui/src/reactive/animation.h` (`Animation`, `PropertyAnimation`, the groups, `Behavior`, `Animator`) and
`reactive/easing.h` (curves and springs), the part of the scripts in `gui/src/module/animations.cpp`; the render thread's
part in `render/scenegraph.h` (`ChannelAnimation`, `NodeAnimation`). The [reference](reference.md) lists every member.

## Behaviors

A behavior animates every change of a property: the value written (by the program or by a binding) is where an
animation goes, from where the value is.

```ikui
import ui;

export component Hover : ui::Window {
    width: 200.0;
    height: 120.0;

    ui::Rectangle {
        id: card;
        anchors.centerIn: parent;
        width: 120.0;
        height: 60.0;
        radius: 8.0;
        color: if (area.containsMouse) ui::color("teal") else ui::color("gray");
        opacity: if (area.pressed) 0.6 else 1.0;
        behavior color: ui::Ease(150, "out-cubic");
        behavior opacity: ui::Ease(80);
    }
    ui::MouseArea { id: area; anchors.fill: card; hoverEnabled: true; }
}
```

The value of `behavior name:` is a **motion**, a `ui::Motion?`:

- `ui::Ease(duration, curve)`: along a curve, in a time (milliseconds; 250 and `out-cubic` by default);
- `ui::Spring(duration, bounce)`: as a spring, which takes about its duration (400 by default) and bounces as much as
  `bounce` says (0 by default: not at all; up to 1; below 0 it is slower than without bouncing). A spring keeps its
  velocity when the value changes again on the way: a value that changes often moves without jerks.
- `none`: the changes are written at once.

The motion is a value or a binding, as any value of a component: `behavior color: ui::Ease(theme.duration, theme.curve);`
follows the theme. A behavior animates a property of type `real`, `int` (moved as a real, rounded) or `ui::Color`
(mixed in OKLab); another type is the error `E0262`.

A change is **not** animated before the end of the first frame after the behavior was made (the first value of a binding
is where the property starts, not where it goes), nor while its item is in no window or not shown, nor with the
animations off (below). A write of the same end while it runs changes nothing; another end moves it from where it is.

From a program, `ui::behavior(card.properties.opacity, ui::Ease(150))` does the same; `none` stops it.

## Animations

An animation moves a property from a value (`from`; none: the value it has when the animation starts) to another (`to`):

| Class | Moves |
|---|---|
| `ui::NumberAnimation` | a `real` property along a curve: `duration` (ms), `curve` |
| `ui::ColorAnimation` | a `ui::Color` property along a curve, in OKLab (`to` is black when not given) |
| `ui::SpringAnimation` | a `real` property as a spring: `duration`, `bounce`; it ends when the spring rests |
| `ui::PauseAnimation` | nothing: waits `duration` (in a sequence) |
| `ui::SequentialAnimation` | its parts one after the other, each from where its property is then |
| `ui::ParallelAnimation` | its parts together; it ends with the last |

Every animation has `running` (true while it runs, paused too: true starts it at the next frame, once the tree it is
written in is complete; false stops it; so `running: busy;` runs it while `busy` holds), `paused`, `loops` (1 by default; `ui::Animation::forever`), `currentLoop`, the methods `start()`,
`stop()` (where it is), `pause()`, `resume()`, `complete()` (to its end at once) and `restart()`, and the handlers
`onStarted`, `onFinished` (it reached its end, by itself or by `complete()`) and `onStopped` (it stopped, also at its end,
after `onFinished`). An animation started now begins at the next frame, from the values of now.

```ikizama
import io;
import ui;

const window = ui::Window(title: "Slide", width: 300.0, height: 120.0);
const box = ui::Rectangle(width: 40.0, height: 40.0, color: ui::color("teal"));
window.content.add(box);

const slide = ui::NumberAnimation(target: box.properties.x, to: 200.0, duration: 400, curve: "in-out-sine");
slide.onFinished(() => io::println($"arrived at {box.x}"));
slide.start();
```

**The property.** In a program the `target` is a `ui::Property` of the type the animation moves: `box.properties.x`
([reactive.md](reactive.md#from-ikizama)). In a component it is named, `target: box.x;` or a property of the component,
`target: phase;`: where a `ui::Property` is expected the compiler gives the property itself, not its value, and checks its
type (a `ui::ColorAnimation` of `box.x` is the error `E0300`).

**In a component** an animation is an object of the tree, kept by the item it is written in (it is not drawn); the parts
of a group are written inside it:

```ikui
import ui;

export component Pulse : ui::Window {
    width: 200.0;
    height: 160.0;

    property pulses : int = 0;

    ui::Rectangle {
        id: dot;
        anchors.centerIn: parent;
        width: 48.0;
        height: 48.0;
        radius: 24.0;
        color: ui::color("teal");
    }
    ui::SequentialAnimation {
        id: pulse;
        loops: 3;
        running: true;
        ui::NumberAnimation { target: dot.scale; to: 1.5; duration: 150; curve: "out-quad"; }
        ui::PauseAnimation { duration: 50; }
        ui::NumberAnimation { target: dot.scale; to: 1.0; duration: 400; curve: "out-elastic"; }
        onFinished { pulses += 1; }
    }
}
```

An animation started by the program is held while it runs (the program may drop it); one of a tree lives with its item,
and waits while that item is in no window: what a `for` or an `if` removes stops moving, and goes with it.

### Groups

A part of a group runs when its group does: starting it by itself is the error `U0012`, and so is giving the parts of a
group while it runs, or one animation to two groups. A sequence starts each part from where its property is when the part
starts; a frame that passes the end of a part gives the rest of its time to the next one.

### Curves

`linear`; `in-quad`, `out-quad`, `in-out-quad` and the same with `cubic`, `quart`, `sine`, `expo` and `back` (which goes
a little beyond, then back); `out-elastic`, `out-bounce`; CSS's `ease`, `ease-in`, `ease-out`, `ease-in-out`; and
`cubic-bezier(x1, y1, x2, y2)` with the times `x1`, `x2` between 0 and 1. Another name is the error `U0011` (with the
closest one). In starts slowly, out ends slowly, in-out does both; the controls use `out-cubic`
([controls.md](controls.md), the motion of the theme).

## The clock

The time of the animations is the time of the frames: real in an application, virtual headless and in the tests (frame
*n* at (*n* − 1)/60 s), so two runs give the same values and the same pixels. The animations advance at the start of each
frame, before the timers' changes are laid out; a running animation on the VM thread asks for the next frame, and none is
built while nothing animates.

- **Hidden windows.** The animations of the items of a minimized or hidden window wait: the time does not pass for them,
  and they go on from where they were when it is shown again. So do those of an item that is in no window.
- **Reduced motion.** `ui::appearance().reducedMotion` turns the animations off: they end at once (their properties take
  the values of their end, `onFinished` runs), one that loops forever stays at its start, the behaviors write at once.
  It is the `motion` of the appearance (`ui::MotionPreference::Reduced`, or `System` and the system asks for less motion:
  read on Windows, on macOS and, U28, on Linux from GNOME's `enable-animations`: [accessibility.md](accessibility.md#what-the-user-asks-of-the-system)),
  and `--appearance reduced-motion` / `full-motion` from outside.
- **Bindings.** An animation writes over the binding of its property without breaking it: when what the binding reads
  changes, the binding writes again.

## On the render thread

An animation along a curve of the **opacity** or of a part of the **transform** of an item (`x`, `y`, `scale`, `rotation`)
whose property nothing in the script observes (no binding reads it, no handler follows it) runs on the **render thread**
(DU5): the node of the item carries it (`NodeProperties::animation`, the curve, its start on the clock, its loops), the main
thread draws the window at every frame by itself, and the VM thread builds no frame for it: it wakes up when the animation
ends, to write the value of the end. So a spinner goes on turning while a handler takes long, and 10,000 animated items
cost the script nothing ([performance.md](performance.md)).

As soon as a binding reads the property, the animation comes back to the VM thread, which writes the value at each
frame; when nothing reads it any more, it goes back. A spring, a color and an animation of another property always run on
the VM thread.

While the render thread runs it, the item keeps the value of the start; what reads it sees the value drawn now: a read of
the property by the program, the input (an item is clicked where it is seen), the textual tree (`opacity=0.47
animating=opacity`, with `tree --properties`).

## Tests

- `ui::test::settle()` waits for the animations that end, not for those that loop forever (a spinner).
- `ui::test::snapshot(name)` lets the animations that end finish first (the image of their end); `snapshot(name, wait:
  false)` takes the image of now, the animations where they are, after the frame that draws what the test did: an image at
  a fixed time of the virtual clock.
- The textual tree with its properties shows the properties being animated: `animating=opacity,x`.
- `ui::appearance().motion = ui::MotionPreference::Reduced;` makes a test that does not look at the motion shorter.

Examples: `gui/examples/motion.ikui` (a card with a spring, a pulse with a sequence, a spinner), tested by
`gui/tests/apps/motion.iki`; the controls ([controls.md](controls.md)).

## From C++

`Animator` (one per VM thread, `VmThread::animator()`) is the clock: `advance(seconds)` at the start of each frame,
`schedule()` says whether the next frame is needed and when an animation of the render thread ends. A `PropertyAnimation`
writes through an `AnimationTarget` (how to read and write the value, its owner and key in the reactive graph, its item
and the part of its node); `Behavior::write()` takes the writes of a property. The tests at virtual time are
`gui/tests/animationtests.cpp`.
