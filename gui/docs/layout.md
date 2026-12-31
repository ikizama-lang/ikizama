# Layout

How the GUI library places and sizes its items (U08 of the plan, [docs/GUI-PLAN.md](../../docs/GUI-PLAN.md)): anchors,
the positioners `Row`, `Column` and `Flow`, the layouts `RowLayout`, `ColumnLayout` and `GridLayout`, and the layout
pass of each frame. For the people who work on the library; the scripts will see the same items and properties through
the module `ui` (U10). The items themselves are in [items.md](items.md).

## Sizes

An item has three sizes on each axis:

- the **implicit** size: what its content needs (the text of a `Text`, the children of a positioner or a layout), set by
  the item itself; or by the program for an item it composes (`setImplicitWidth()`, U20: a control gives the one of its
  label and its padding), which wins from then on;
- the **explicit** size: what the program set (`setWidth()`), until `resetWidth()`;
- the **assigned** size: what the layout or the anchors that place the item gave it (`assignWidth()`).

`width()` is the assigned width, else the explicit one, else the implicit one. An assigned size hides the explicit one
without replacing it: a layout reads the explicit width of a child as its preferred width, and a child that leaves its
parent loses its assigned size and is back at its own. `hasDefiniteWidth()` (explicit or assigned) says that the width
comes from outside the content: a `Text` wraps in it, a `Flow` breaks its rows at it.

An implicit size never follows the size given to the item: a `Text` keeps its natural width as its implicit width
whatever width it is given, a `Flow` the width of one row. Only the other axis may follow (the height of a wrapped
text in its width): that is what lets the layout settle.

## The layout pass

`Scene::update()` lays out before it writes the delta of the frame (`Scene::updateLayout()`, also called by the program
to read the geometry of a layout it just changed). Two passes:

- **polish** measures, bottom up: an item that asked for it (`requestPolish()`) sets its implicit size. It is lazy:
  reading the implicit size of a child polishes the child first, so a layout measures its children by reading them.
- **arrange** places, top down: an item that asked for it (`requestArrange()`) places its children (`arrange()`); the
  base `Item` resolves the anchors of its children, the positioners and the layouts place theirs. The items are
  arranged in rounds, parents before children; what an arrangement changes (the size of a child) asks for the
  arrangement of the child in the next round, and the polish runs again between rounds.

A change asks for the least: a child tells its parent what changed (`Item::childChanged()`: its position, size,
implicit size, visibility, layout properties or anchors, or that it came, went or moved), the parent asks for its own
measure or arrangement, and an implicit size that changes goes up the same way. Nothing changed, nothing is done; many
changes in a frame are one pass; a change in a row of a column of rows arranges that row and the column, not the other
rows. While an item arranges, the changes it makes to its children are not told back to it.

Nested layouts settle in about one round per level; a wrapped text in a layout in one more (its width first, then its
height). A layout that never settles (sizes feeding back in a loop) stops after 1000 rounds with a warning
(`Scene::setOnWarning()`, the log of the application).

## Anchors

The rules of QML. An item anchors its edges (`left`, `horizontalCenter`, `right`, `top`, `verticalCenter`, `bottom`,
`baseline`) to edges of the same axis of its **parent** or of a **sibling** (`AnchorLine::ofParent()`,
`AnchorLine::of(item)`); an anchor to any other item, or to an edge of the other axis, is ignored. The rectangle of a
sibling is its geometry (x, y, width, height), its transform left out.

- One line of an axis sets the position: `left` → x, `right` → x = right − width, `horizontalCenter` → centered.
- Two lines of an axis set the size too: `left` and `right`, or an edge and the center (the center is in the middle).
- `baseline` puts the baseline of the item (the first line of a `Text`, `Item::baselineOffset()`; the top of other
  items) on the line; it counts only without `top`, `verticalCenter` and `bottom`.
- `margins` is the margin of every edge, `leftMargin`, ... override it; `horizontalCenterOffset`, `verticalCenterOffset`
  and `baselineOffset` move the centers and the baseline.
- `Anchors::fill(item, margins)` and `Anchors::centerIn(item)` (nullptr: the parent) are the shortcuts.

An anchor to the parent (`ofParent`) follows the item to another parent. Siblings are placed before the items anchored
to them; an anchor loop is reported (a warning) and the rest is placed. The children of a positioner or a layout have
their anchors ignored: the container places them. Without anchors an item is back at its own size, where it was.

## Positioners

`Row`, `Column` and `Flow` (`src/items/positioners.h`) put their visible children one after the other with a `spacing`
between them and a `padding` around them, at the size the children have: they never size them. Their implicit size is
the size of their children with the spacing and the padding.

- `Row`: side by side; `alignment` places them vertically in the height of the row (start: the top).
- `Column`: one under the other; `alignment` places them horizontally (start: the left).
- `Flow`: in rows broken at the width of the flow (`FlowDirection::TopToBottom`: in columns broken at its height).
  Without a width set or given, a flow is one row; its implicit width is always that of one row, its implicit height
  that of its rows in its width.

## Layouts

`RowLayout`, `ColumnLayout` and `GridLayout` (`src/items/layouts.h`) size their children, as QML's Qt Quick Layouts. A
child has, on each axis:

- a **minimum**, a **preferred** and a **maximum** size: its `LayoutProperties` (`minimumWidth`, `preferredWidth`,
  `maximumWidth`, ...), else the defaults of the item (`Item::sizeConstraints()`: 0 and unlimited for an `Item`) and its
  preferred size (the width set, else the implicit width);
- **fill** (`fillWidth`, `fillHeight`): the child takes the space left, up to its maximum; without it, the child keeps
  its preferred size (and shrinks toward its minimum when the space is short). A layout inside a layout fills by default
  (QML);
- a **stretch** (`horizontalStretch`, `verticalStretch`): its share of the space left among those that fill (0 counts as
  1);
- **margins** around it inside its cell, and an **alignment** in the cell (`horizontalAlignment`, `verticalAlignment`:
  start by default, vertically centered by default);
- in a `GridLayout`, a **cell** (`row`, `column`, -1: the next free one) and **spans** (`rowSpan`, `columnSpan`).

The columns (the rows) share the length of the layout (`src/items/layoutsolver.h`): with more than the preferred sizes,
every column has its preferred size and those that fill share the rest by their stretch, each up to its maximum (what
one cannot take goes to the others); nothing fills: the rest stays at the end (QML would spread it between the cells).
With less, the columns that fill shrink first, from their preferred sizes toward their minimums by the same fraction of
the way, and only when they are at their minimums do the others shrink (a sidebar of fixed width keeps it next to
content that fills, even when a wrapped paragraph in the content would like to be very wide); with less than the
minimums, every column has its minimum and the layout overflows. A layout with a single column (a
`ColumnLayout`, across its width) gives it the whole length, so the children align in it. A minimum above the maximum
wins.

A column has the largest minimum, preferred size and maximum of its children, fills when one of them fills, and has the
largest stretch; a child that spans several columns widens them in equal parts when they are too narrow for it.

Each child gets its width in its cell (assigned), then the rows are measured again with the heights at those widths (a
wrapped text), then each child gets its height and its place by its alignment. A layout's implicit size is the sum of
the preferred sizes, its `sizeConstraints()` the sums of the minimums and maximums (unlimited when a child that fills
has no maximum). `padding` is around the cells; `spacing` (`rowSpacing` and `columnSpacing` in a grid) between them.

`GridLayout` puts its visible children in the order of the children: left to right in rows of `columns` cells
(`GridFlow::LeftToRight`, 0: one row) or top to bottom in columns of `rows` cells (`GridFlow::TopToBottom`), skipping
the cells taken by the spans of the children before; a child with a `row` or a `column` takes that cell (even over
another child) and the next ones go on after it. `Layout::columns()` and `rows()` give the tracks of the last
arrangement.

**StackLayout** (U21, QML's): its children on top of each other, each filling it, and only the one of `currentIndex`
shown (none with -1): the pages of a `TabBar`. It sets the `visible` of its children itself. Its implicit size is the one
of the largest child, so that it does not change with the page; in another layout it fills.

**No FlexBox.** The plan left open whether to add one: the layouts above cover it. `flex-grow` is fill with a stretch,
`flex-basis` the preferred size, `flex-shrink` the way to the minimum (first those that fill), `flex-wrap` a `Flow`,
`justify-content` items that fill (an empty `Item` with `fillWidth` pushes the next children to the end). A second model
for the same layouts would split the controls, the visual editor and the guide in two.

## Right to left

`Item::setLayoutDirection()` (`LeftToRight`, `RightToLeft`, `Inherit`: the default) with the effective direction
inherited from the parent (left to right at the root): an application in Arabic or Hebrew sets it once at the root.
Mirrored, a `Row` and a `RowLayout` start at the right, a `Flow` fills its rows from the right, the columns of a
`GridLayout` go from the right, the alignment start is the right, and the horizontal anchors turn (QML's
`LayoutMirroring`): `left` is the right edge of the target, `leftMargin` its margin, `horizontalCenterOffset` changes
sign. Paddings and margins stay physical. An item that computes a position by hand, or that moves with the arrows, looks at
`isMirrored()` (`this.mirrored` in Ikizama). The text keeps its own direction (bidi, [text.md](text.md)).

## The visual editor

DU15 asks the layouts where an item dropped at a point would go (`Item::insertionAt(point)`, in the units of the
container), with a rectangle to highlight:

- an `Item`: free placement at the point (`Insertion::Kind::Position`);
- a `Row`, `Column`, `RowLayout`, `ColumnLayout`: before the first visible child whose middle is past the point (an index
  of `children()`), the highlight a line in the middle of the gap (`Kind::Index`);
- a `Flow`: in the line under the point (else the nearest), then as in a row;
- a `GridLayout`: the cell under the point, or a new row or column past the last ones when the grid may grow that way
  (`Kind::Cell`, the highlight the cell).

The per-child properties (fill, sizes, stretch, cell, spans, alignment, margins, anchors) are plain properties of the
item (`LayoutProperties`, `Anchors`), named in the textual tree as the scripts will name them (`layout.fillWidth`,
`anchors.margins`); U10 makes them readable and writable by name like the others.

## In the textual tree

The properties of the tree ([testing.md](testing.md)) add, after those of the type of the item, how its parent places
it: `anchors=fill:parent`, `anchors=centerIn:#name`, else the lines (`anchors=right:#toolbar.right,top:parent.top`; a
sibling by its name, else its reference `@n`), the margins and offsets (`anchors.margins=8`, `anchors.leftMargin=4`),
and the layout properties that are set (`layout.fillWidth=true`, `layout.preferredWidth=120`, `layout.row=1`,
`layout.horizontalAlignment=center`). The containers add theirs: `spacing`, `padding` (`8`, or `left,top,right,bottom`),
`alignment`, `flow`, `columns`, `rows`, `rowSpacing`, `columnSpacing`; every item its `layoutDirection` when set.

## Costs

Measured on the user's machine (Release, GCC, `LayoutInvalidationTests.Benchmark`, `IKIZAMA_GUI_BENCHMARK=1`), 10,000
rectangles in 100 `RowLayout`s in a `ColumnLayout`: the first layout and frame 3.4 ms; a frame where one child changed
its width 13 µs (its row and the column); a frame where the window changed its size 0.9 ms (everything arranged again).

## Limits

- The anchors of the children of a positioner or a layout are ignored silently (QML warns); the layout checks of U12b
  can report them.
- A child that spans several rows or columns widens them in equal parts, not by their stretch.
- With nothing that fills, the space left stays at the end of a row or a grid (QML spreads it between the cells).
- No `baseline` alignment in the layouts yet (the anchors have it).
