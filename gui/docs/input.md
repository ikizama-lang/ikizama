# Input

How the events of the system reach the items (U09 of the plan, [docs/GUI-PLAN.md](../../docs/GUI-PLAN.md)): the pointer
(mouse, touch, pen), the wheel and the trackpad, the keyboard and the focus, and the input items `MouseArea`,
`Flickable` and `ScrollBar`. The code is in `src/items/input.h`, `inputrouter.h`, `mousearea.h`, `flickable.h` and
`src/window/sdlinput.h`.

## One way in

The main thread receives the events of SDL (DU5) and translates them (`SdlInputTranslator`) into the **input of a
window** (`InputEvent`: `PointerInput`, `WheelInput`, `PinchInput`, `KeyInput`, `TextInput`, `WindowFocusInput`), in
the logical units of the window: the coordinates of SDL are in the units of the window of the system (points on macOS
and Wayland, pixels on Windows and X11), a touch is normalized to the window. The input goes through the queue of the VM
thread (`events::Input`) to the **router** of the window (`InputRouter`, one per scene, `Scene::input()`), then the logic
sees it too (`Logic::event()`).

The click that activates a window reaches its items too: a button of an inactive window needs one click, not two
(`SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH`, set by `Application::start()`; SDL drops that click by default).

The input simulated by the tests and by the drivers of U12b is the same data and enters at the same point:
`Application::postInput()` (DU14). Nothing skips the real path: the hit test, the grabs, the filters, the hover and the
focus are the same for a real click and a simulated one.

The input is plain data (copied into the queue without allocating): a text longer than 63 bytes comes as several
`TextInput`s, cut between characters. SDL also turns the touches and the pens into mouse events: those copies are
dropped, the touches and the pens are translated themselves (`PointerType::Touch`, `Pen`, with their id and the
pressure of the pen). A time is in seconds on the clock of the frames (`FrameTime::seconds`); an input without a time
(the tests) takes the time of the last frame.

## The hit test

The items under a point are those whose **shape** contains it (`Item::contains()`: the rectangle of the item, rounded
for a `Rectangle`), found from the topmost: the children by z, then the later ones first, before their parent; through
the transforms of the items (a rotated item is hit where it is drawn; an item scaled to 0 is never hit), inside the
clips of their ancestors (a clipping `Rectangle` cuts by its rounded corners). Hidden and disabled items and the items
made **transparent to the input** (`setInputTransparent()`, CSS's `pointer-events: none`) are left out with their
children.

Only the items that **take input** are targets: they accept a button (`setAcceptedButtons()`), the hover, the wheel or
the pinch, set a cursor or take the focus by a click. The others (a plain `Rectangle`, a `Text`) let the pointer through
to what is under them: a label over a button does not stop its clicks.

`InputRouter::itemsAt(point)` gives the targets under a point; the **picking** of the tools (DU15) is separate:
`InputRouter::pick(point, options)` gives every item under the point, from the topmost, the disabled and the
transparent ones too (the hidden ones on request), with a filter; the overlay is never picked.

The walk leaves out an item with all its children when the point is outside its **bounds** (`Item::subtreeBounds()`:
its rectangle and those of its visible children through their transforms, only its own when it clips), kept by each
item and found again after a change of the geometry, the visibility or the children of the item or of one inside it.
The hit test after each input and the hover after each frame visit about the items near the point, not all of them: a
list of thousands of rows costs a pass over the rows of the list, not over their content.

## Presses and the grab

A press goes to the first item under the pointer that accepts its button and does not `ignore()` it (QML's accepted
flag: an item may look at a press and let it go to the item under it). That item **grabs** the pointer: the moves and
the release go to it wherever the pointer goes, until the last button is released. Another button pressed meanwhile
goes to the grabber too. The grab is **cancelled** (`pointerCancelled()`: no click) when the item leaves the scene, is
hidden, disabled or made transparent, when the window stops being active, or when an ancestor takes it.

**Filters**: an ancestor that filters (`setFiltersChildPointerEvents()`, as QML's `childMouseEventFilter`) sees the
events of the pointer of its descendants before them, the outermost first, in its own units; returning true takes the
grab from the target, which is cancelled. This is how a `Flickable` lets a press reach a button inside it and takes it
when the pointer starts to drag. An item that must keep its grab (a slider handle, a dragged item) sets `setKeepsGrab()`
while it drags (`MouseArea::setPreventStealing()`, QML's `keepMouseGrab`).

**Clicks** in a row: the system's count for the mouse (SDL's `clicks`, which follows the settings of the system), else
the router's (0.4 s and 6 units: the touches, the pens, the tests).

## Hover and cursor

The **hover** is the topmost target under the mouse (or a pen) and its ancestors, those that accept the hover
(`setAcceptsHover()`): `isHovered()`, `hoverChanged()`, `hoverMoved()` (CSS's `:hover`). A sibling covered by another
item is not hovered. When an item moves under a still mouse (a layout, an animation, a scroll) the hover follows at the
next frame. Touches do not hover.

The **cursor** is the cursor of the topmost target under the mouse, or of its first ancestor that sets one
(`setCursor()`, `CursorShape`; `Inherit` by default, an arrow at the root); the item that grabs the mouse keeps its
cursor wherever the mouse goes. The window sets it on SDL while the mouse is over it (SDL has no hand cursors: the open
and closed hands are the "move" cursor).

## Wheel and pinch

The wheel goes down the targets under the pointer to the first that accepts the wheel and does not ignore it. Its delta
is in steps of a wheel (a notch is 1; positive y away from the user, already corrected for the "natural" direction of
the system); `precise` marks the fractional steps of a trackpad or a smooth wheel. SDL3 gives no phases for the wheel
of a trackpad (when the fingers lift), so a trackpad cannot overshoot the edges as on macOS.

A pinch of the trackpad (SDL3 gives it on macOS and on some Wayland compositors) goes the same way, at the mouse, to the
items that accept it (`setAcceptsPinch()`); its `scale` is the change since the last update.

## Keyboard and focus

One item of a window has the **focus**; it has the **active focus** while the window is active (`hasFocus()`,
`hasActiveFocus()`). The keys go to the focus item, then up its ancestors until one accepts them (`keyPressed()`,
`keyReleased()`, with the key code of SDL, the physical key, the modifiers and the repeats of the system). A Tab or
Shift+Tab that nobody takes moves the focus along the **chain of Tab**: the visible, enabled items whose
`focusPolicy` is `Tab` or `Strong`, in the order of the tree, around at the ends, without what the pointer goes through
(`inputTransparent`, U29: a row that leaves a view while it fades); `setTabNext()` gives an explicit next
item (and its previous by the inverse). Ctrl, Alt or Super with Tab are not navigation.

U25: before that, a key that nobody takes goes to the shortcuts of the actions, then to the bar of the menus (Alt alone,
F10, Alt and a mnemonic), and the key Menu or Shift+F10 asks the focus item for its menu (`Item::contextMenu()`, as a press of
the right button that nobody takes does for the item under the pointer): [menus.md](menus.md).

The **focus policy** (as Qt's) says how an item takes the focus: `None` (only from the program, `forceActiveFocus()`),
`Tab`, `Click` (a press on it, or on a child that takes no focus, focuses it: the first ancestor of the item pressed
that takes the focus by a click), `Strong` (both). A press on nothing that takes the focus leaves it where it is (as Qt;
CSS clears it).

A **focus scope** (`setFocusScope()`) remembers which of its descendants had the focus and gives it back when it gets
the focus again (else to its first item of the chain of Tab, else takes it itself): a group of controls keeps its
current one.

The focus is **visible** (`hasVisibleFocus()`, CSS's `:focus-visible`) when it came from the keyboard: by Tab, or by
the program right after a key; a press of the pointer hides it. A focus ring is drawn only then. A focus item that is
hidden or disabled loses the focus (to nobody).

An item that takes the focus and shows it is **brought into view** (U21): the Flickables around it scroll to it
(`Item::revealDescendant()`, also for a part of an item: the cursor of a text field), as little as needed and with a margin, so that Tab never leaves the focus out of sight.

**Text** (U22): an item that accepts text (`acceptsTextInput()`: `TextEdit`, [textedit.md](textedit.md)) turns on the text
input of its window (the input method of SDL) while it has the active focus, and receives the text typed
(`textInput()`, from `TextInput`) and what the input method is composing (`textComposition()`, from `CompositionInput`, in
pieces as a long text). `textInputPurpose()` says what is written, `textInputArea()` where, after each layout: the window
of the candidates opens there. From a field to another the text input starts again, so that a composition never
follows the focus; an item that takes the composition for itself asks for it (`InputRouter::restartTextInput()`).

**The system**: the clipboard, the timers and the conventions of the platform reach the items through the host of their
scene (`Scene::host()`, `src/items/scenehost.h`). The clipboard belongs to the main thread, so its text is asked with a
function called when it comes; headless it is in memory, and the conventions are those of Windows and Linux.

## MouseArea

The one input item for the pointer (QML's `MouseArea`; QML's handlers `TapHandler`, `DragHandler`, `HoverHandler`
would be a second way to do the same things): an invisible item that takes the left button by default.

- signals (`Signal<...>`, `src/items/signal.h`): `pressed`, `released`, `clicked` (a press and a release of the same
  button in the area, without a drag; every click, the second of a double click too, whose event has `clicks` 2),
  `doubleClicked`, `positionChanged`, `entered`, `exited`, `canceled`, `dragStarted`, `dragFinished`, `wheelMoved`,
  `pinched`, `stateChanged`; the module `ui` of U10 connects the closures of the scripts to them;
- states: `isPressed()`, `pressedButtons()`, `containsPointer()` (hovered, or pressed and still inside),
  `pointerPosition()`, `isDragging()`;
- options: the buttons, `setHoverEnabled()`, `setWheelEnabled()`, `setPinchEnabled()` (off by default, so that a
  Flickable under it scrolls), `setCursor()`, `setPreventStealing()`;
- **drag**: `setDrag(DragOptions)` moves a target item with the pointer, along x, y or both, inside bounds (in the units
  of the parent of the target), after a threshold of 8 units; a drag is not a click and a Flickable around it does not
  take it.

Press-and-hold needs a timer: it comes with the timers of the module `ui` (U10).

## Flickable

A view on a content larger than itself (QML's `Flickable`): the content goes into `contentItem()`, which moves by
`-contentX`, `-contentY`. Clipped by default (QML is not: every application turns it on).

- **content size**: `setContentWidth()`/`setContentHeight()`, else the extent of the children of the content item;
  along an axis the Flickable does not scroll (`setDirection(Vertical)`), the size of the view, so that a column can
  take the width of the view;
- **drag**: a press inside it (on a child or not) is followed; past 8 units along an axis it scrolls, the child that
  had the press is cancelled. A press during a motion stops it and is not a click for the child under it;
- **inertia**: released, the content goes on at the velocity of the last 0.1 s of the drag, decaying exponentially
  (the velocity falls by e every 0.4 s: a flick travels velocity × 0.4 s), up to `maximumFlickVelocity()` (4000 units
  per second); a pointer still for 60 ms before the release gives no flick;
- **edges** (`BoundsBehavior`): past an edge a drag pulls the content elastically (the curve of iOS: `(1 − 1 / (d ×
  0.55 / L + 1)) × L` for a pull `d` in a view `L`), a flick overshoots, and a critically damped spring brings it back;
  `StopAtBounds`, `DragOverBounds`, `OvershootBounds`, `DragAndOvershootBounds` (the default, as QML);
- **wheel**: a step scrolls `wheelStep()` (48 units), animated by a spring (the steps add up while it moves), at once
  for a trackpad; Shift, or a Flickable that only scrolls across, turns it sideways; a Flickable at its edge lets the
  wheel go to what is under it (an outer Flickable);
- **program**: `setContentPosition()` (at once), `scrollTo()` (animated), `scrollBy()` (U21b: from where a running
  scroll is going, so that two clicks on an arrow add up), `flick(velocity)`, `stop()`;
- **scroll padding** (U21b, CSS's `scroll-padding`): `setScrollPadding()`, the room at the edges of the view that
  something over it covers (the arrows of a tab bar): an item brought into view is placed inside it, and the tests count
  what is under it as not shown (a click scrolls the item out first, `checkLayout()` sees no overlap);
- **less motion** (U21b): when the user asks for it (`SceneHost::reducedMotion()`, from the appearance in an
  application), `scrollTo()`, `scrollBy()`, the steps of the wheel and an item brought into view go there at once; a
  flick, the elastic edges and their springs stay (they follow the hand);
- **right to left** (U21b): a mirrored Flickable's content starts at its right (as its anchors and rows do): the view
  starts at the right end and keeps its distance from it when the content or the view changes size, a change of the
  direction shows from the other end what was shown, and the wheel turned sideways goes left; `contentX` is still
  measured from the left. Not for a content the item draws itself (a `TextEdit`, which scrolls to its caret);
- signals `contentMoved`, `contentResized`, `movingChanged`; states `isDragging()`, `isFlicking()`, `isMoving()`,
  `velocity()`.

The motions are computed from their start at the time of each frame (exact at any time, not integrated step by step):
headless, in virtual time, two runs give the same positions, and a slow frame does not slow the motion.

**ScrollBar**: a scroll bar is a separate item (`ScrollBar(Orientation)`, `setFlickable()`), placed by the program
(anchors to an edge of the Flickable, as a sibling or a child of it): a thumb the size of the view in the content (24
units at least, shrinking past an edge as on macOS), thin at rest and full when hovered or dragged, in its `color()`
(black by default, drawn fainter: the controls give the one of the texts of the theme); dragging the thumb
scrolls, a press on the track scrolls a page towards it; visible only while its Flickable scrolls along its axis.

## Animations

An item that moves by itself asks for `requestAnimation()`: `animate(seconds)` is called at the start of the next
frame, with the time of the frame, and the item asks again to go on; a frame is asked while an item animates. This is
the hook of the motions of the Flickable; the animations of the properties are those of U15
([animations.md](animations.md)).

## In the textual tree

The states `focused`, `visible-focus`, `hovered`; `pressed` and `dragging` of a `MouseArea`; `dragging` or `flicking`
of a `Flickable`; the properties `cursor`, `focusPolicy`, `focusScope`, `inputTransparent`, `acceptedButtons`,
`hoverEnabled`, and the position and size of the content of a `Flickable` ([testing.md](testing.md)).

## Trying it

`ikizama-gui --demo input` opens a window with buttons (hover, press, the pointing hand, the focus ring by Tab, Space
and Return), a card dragged inside its area (the wheel turns it, a pinch scales it, a double click straightens it), a
list of 60 rows that scrolls by drag, flick, wheel and scroll bar, and a status line with what the router knows; P
outlines the item under the mouse in the overlay (the picking of the tools). `--animate` flicks the list, turns the card
and moves the focus on its own. The textual tree is printed when the window closes (Escape closes it).

## Limits

- No trackpad phases (SDL3): the wheel of a trackpad does not overshoot nor flick on release.
- The barrel buttons and the eraser of a pen are not told apart (the tip is the left button); no tilt.
- Touch: one finger drives a Flickable; there is no gesture of two fingers (pinch and rotate on a touch screen).
- The cursors of SDL are the system cursors: no open and closed hands, no custom images (U05 can add them).
- The time of a double click and the drag threshold are fixed when the system does not count the clicks (SDL gives no
  setting); the wheel step of a trackpad is a guess to verify on each platform.
- No press-and-hold (the timers come with U10); no keyboard shortcuts yet (U25).
