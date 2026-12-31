# Items and the scene graph

How the GUI library keeps what a window shows (L1 of the plan, [docs/GUI-PLAN.md](../../docs/GUI-PLAN.md), U07): the
items, their tree, their geometry, and how their changes reach the render thread. For the people who work on the
library; the scripts will see the items through the module `ui` (U10). The drawing itself is in
[rendering.md](rendering.md), the text in [text.md](text.md), the layout (anchors, positioners, layouts) in
[layout.md](layout.md), the textual tree of the tests in [testing.md](testing.md).

## Items

An item (`src/items/item.h`) is a C++ object on the VM thread with:

- a **parent and children**. Items are shared objects (`std::shared_ptr`): the tree holds its children, and from U10 the
  instances of the scripts hold their items too, so an item lives while a parent or a script holds it. A parent that
  goes away leaves its children without a parent; those nobody else holds go with it. `appendChild()` and
  `insertChild()` take a child from its old parent; a cycle (an ancestor as a child) is refused, and so is the root of a
  scene.
- a **geometry** in the units of its parent: `x`, `y`, `width`, `height`. A width or height that was never set is the
  **implicit** one, the natural size of the content (QML): 0 for an `Item`, the size of the text for a `Text`.
  `resetWidth()` goes back to it. A size given by a layout or by anchors (U08, [layout.md](layout.md)) is the
  **assigned** size: it wins over both while the item is placed that way.
- a **z** among its siblings: a higher z is drawn later (over); for the same z, the order of the children.
- `visible`, `enabled` (read by the input of U09) and `opacity` (0–1), each with its effective value (with the
  ancestors').
- a **transform**: `scale` and `rotation` (degrees, clockwise) around a `transformOrigin` (one of the nine points of the
  rectangle, the center by default, as QML). Whole quarter turns are exact, so a rectangle turned by 90° stays sharp.
- a **clip**: the children are drawn only inside the item, rounded by its corners for a `Rectangle`. The item's own
  paint is not clipped (its shadow stays), as CSS's `overflow: hidden`, unlike QML, where an item clips its own painting
  too.

The coordinates: `itemTransform()` (item → parent), `sceneTransform()` (item → window), `mapToScene()`,
`mapFromScene()`, `mapToItem()`, `mapFromItem()`, `mapRectToScene()`.

### The primitives

- `Rectangle` (`src/items/rectangle.h`): a color (white by default) or a gradient in the units of the item (the
  gradients of U03), radii per corner, a border (a width per side and a color), shadows (outer and inset, the
  `box-shadow` of CSS). It fills the item.
- `Text` (`src/items/text.h`): a plain text or spans with their own styles, laid out by U04 with the fonts of its
  scene. Its implicit width is the natural width (every paragraph on one line), its implicit height that of its lines
  in its width. It does not wrap by default (`TextWrap::None`, as QML); with a width set it wraps, aligns and elides in
  it; `verticalAlignment` places the lines in a taller item. Outside a scene it has no fonts and no size: it is laid out
  when it enters one.

- U05 ([images.md](images.md)): `ImageItem` (an image file or content, fitted by its fill mode, rounded, tinted, as a
  nine-patch), `IconItem` (a built-in icon or an SVG painted with one color), `PathItem` (SVG path data, filled and
  stroked; its `contains()` is its shape), `LayerItem` (its children in an offscreen layer: group opacity, rounded
  corners, blur, shadow, colors, a mask). An item is a layer when `layerEffect()` gives effects: its node carries them
  (`NodeProperties::layer`, and the node of its mask), and the scene graph draws the node and its children between
  `pushLayer()` and `popLayer()`, its opacity the layer's.

### Writing an item in C++

A subclass draws its content in `paint(RenderList&)`, in its own units, under its children, and calls `update()` when
the content changes. Content that needs work before it can be measured (the layout of a text) does it in `polish()`:
`requestPolish()` asks for it, the scene runs it before the next frame, or earlier when someone reads the implicit size;
there the item calls `setImplicitSize()`. `geometryChanged()` tells that the size changed, `sceneChanged()` that the
item entered or left a scene, `clipRadii()` gives the shape of its clip, `describe()` what it says of itself in the
textual tree. An item that places its children (U08) does it in `arrange()` (after `requestArrange()`), hears of the
changes of its children in `childChanged()`, and gives `sizeConstraints()`, `baselineOffset()`, `positionsChildren()`
and `insertionAt()` ([layout.md](layout.md)). U30 makes this the API of the items written by an application.

## Scenes

Each window has a scene (`src/items/scene.h`, `VmThread::scene(window)`), with a root item that fills the window (QML's
`contentItem`): the application adds its items under it. An item in a scene has a **node** in the scene graph of the
window (an id, reused after its node is destroyed) and a **reference** for the textual tree (`@12`, never reused in the
scene).

A change marks the item dirty, with what changed: its **properties** (position, transform, opacity, visibility, clip),
its **paint** (its content, or its size) or its **children** (added, removed, reordered, a z changed). The first change
after a frame asks for a frame (`Scene::setOnChange()`); nothing changed, nothing is done. When the frame is built,
`Scene::update()` lays out the items that asked (polish and arrange, [layout.md](layout.md)), then writes into the delta
of the window, for the dirty items only:

- `Destroy` for the nodes of the items that left the scene;
- `Root` the first time (and `Overlay` for the overlay, U09);
- `Properties`, `Paint` (the item paints into a new list) and `Children` (the nodes of the children, sorted by z).

U09: the scene also holds the **router of the input** of its window (`Scene::input()`, [input.md](input.md)), runs the
**animations** of the items at the start of each frame (`Item::requestAnimation()` → `animate(seconds)`, with the time
of the frame: virtual headless), and has an **overlay** (`Scene::overlay()`, made when a tool first asks for it): a
second tree drawn over the items, the size of the window, out of the textual tree, of the input and of the picking,
where the tools draw (the selection of the visual editor, DU15; the annotations of U12b).

An item entering a scene, with its subtree, is sent whole; one leaving it has its nodes destroyed. A change of a color
sends one paint, of a position one set of properties: the work of a frame follows what changed, not the size of the
tree.

## The scene graph

The render thread never reads an item (DU5). The delta of each window travels in the snapshot of the frame
(`WindowContent::delta`, `src/window/frame.h`); the main thread applies it to its copy of the nodes, the `SceneGraph` of
the window (`src/render/scenegraph.h`), and when something changed it flattens the nodes into the `RenderList` of the
window: for each visible node, its transform, its paint with the alpha multiplied by the opacity of the node and of its
ancestors, the clip, its children. Paints move from the delta into the nodes (swapped, not copied), and every list keeps
its memory, so the frames do not allocate once their sizes are reached.

A delta is a list of operations applied in order: two deltas one after the other are the delta of both
(`SceneDelta::append()`). The main thread takes every frame before it asks for the next one; if it ever did not, the
exchange merges the frame it missed into the next one (`FrameSnapshot::follow()`), so no change is lost. The windows
the VM opens before it publishes a frame are made (the commands are processed) before the frame's deltas are applied.

**Opacity** multiplies down the tree, as in QML: a half transparent item whose children overlap shows them through each
other. Group opacity (the item drawn first, then faded) is a `Layer` (U05).

## Costs

Measured on the user's machine (Release, GCC, `SceneTests.Benchmark`, `IKIZAMA_GUI_BENCHMARK=1`), 10,000 rounded
rectangles in 100 rows: building the tree 1.7 ms; the first frame 4.5 ms on the VM thread (every node sent) and 4.4 ms on
the render thread (applied and flattened); a frame where one item changed **under 1 µs** on the VM thread; flattening
the 10,000 nodes again 0.28 ms on the render thread, done only in the frames where something changed. Flattening the
whole graph is the simple way; U06 measured it with the whole stack ([performance.md](performance.md): 2.5 ms for the
40,000 nodes of a view that scrolls), and the lists of unchanged subtrees are the way when a task needs more.

## Limits

- One node per item; the paint of a node is drawn under all its children (no content over the children, e.g. a border
  over a clipped child: the border of a clipping `Rectangle` can be covered by its children).
- The clip of a rounded `Rectangle` uses the stencil (no antialiasing on its rounded edge, [rendering.md](rendering.md));
  a `Layer` with a `radius` is an antialiased clip.
- The gradients of a `Rectangle` are in the units of the item: they do not follow its size by themselves (U10 decides
  how the scripts write them).
- A `Text` outside a scene has no size; the module `ui` (U10) may give the detached texts the fonts of the module.
