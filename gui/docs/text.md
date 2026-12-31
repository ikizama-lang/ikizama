# Text

How the GUI library lays out and draws text (U04 of the plan, [docs/GUI-PLAN.md](../../docs/GUI-PLAN.md)): fonts and
their fallbacks, the layout of a paragraph, the rasterization of the glyphs. It is written for the people who work on the
library. The applications see text through the `Text` item (U07) and the text field (U22, [textedit.md](textedit.md)), which build on what is
described here.

The code is in `src/text/` (fonts, layout; no GPU) and `src/render/glyphatlas.*` (the rasters). FreeType and HarfBuzz
are used only in `src/text/`. ICU comes with the language.

## Fonts

A **`FontFace`** is one face of a font file: OpenType or TrueType, a face of a collection (`.ttc`), static or variable.
HarfBuzz shapes with it and FreeType rasterizes it. Both read the bytes of the file in memory, loaded through SDL, so
UTF-8 paths work on every platform. A Git LFS pointer in place of a font is reported as such.

A **`Font`** is a face at a weight and a style, and it is what the layout and the atlas work with. On a variable face
the weight goes on the `wght` axis, clamped to it. When the face cannot provide what is asked, the library synthesizes
it, as browsers do:

- a **bold**, when the weight is 600 or more and the face cannot reach 600. HarfBuzz widens the advances and FreeType
  emboldens the outlines, both by 1/24 em.
- an **oblique**, when italic is asked of a face that is not italic: a slant of 0.2, applied by HarfBuzz to the
  positions and by FreeType to the outlines.

Faces and fonts are immutable once made. Any thread can shape with them, and the rasterization takes the lock of the
face.

### The collection and the stacks

A **`FontCollection`** holds the fonts an application can use:

- **the embedded fonts**: Inter 4.1 (variable, weights 100–900, regular and italic, OFL), compiled into the library from
  `gui/assets/fonts/` (`gui/cmake/embed-fonts.cmake`). Its family `Inter` is the default. It covers Latin, Greek and
  Cyrillic.
- **the registered fonts**: files or bytes the application adds (`addFile`, `addMemory`), known by their typographic
  family or by a family given at registration.
- **the system fonts**, used only for the characters the others lack (below).

A text asks for a list of families, a weight and a style, and gets a **`FontStack`**, kept by the collection for the same
arguments. A stack holds the best face of each family the text names (unknown names are skipped, case is ignored, and
a family is also found by the name its faces give themselves, such as `Inter Variable`), then the default family, then
the other registered families. The first font is the **primary** one: its metrics make the lines. The best face of a
family follows CSS: italic first, then the weight. A variable face whose range contains the weight wins. Otherwise,
between 400 and 500 the heavier faces up to 500 come first, then the lighter ones, then the heavier ones beyond 500;
below 400 the lighter ones come first; above 500 the heavier ones do.

**The font of a grapheme cluster**, such as an emoji with its modifiers or a letter with its accents, is the first font
of the stack that has all its characters. Joiners, variation selectors, skin tones and tags are left out of the check.
An emoji with emoji presentation (by default, or with U+FE0F, but not with U+FE0E) takes a color font first. White
space takes the primary font. When no font has the cluster, the system is searched, and if that fails too the primary
font draws its "missing glyph" box.

### The system fonts

Without fontconfig (a new dependency on Linux, avoided by decision), the collection searches the standard font folders
of the platform (`src/platform/fontfolders.cpp`):

| Platform | Folders |
|---|---|
| Windows | `%WINDIR%\Fonts`, `%LOCALAPPDATA%\Microsoft\Windows\Fonts` |
| macOS | `/System/Library/Fonts`, `/Library/Fonts`, `~/Library/Fonts` |
| Linux | `$XDG_DATA_HOME/fonts` (`~/.local/share/fonts`), `~/.fonts`, the `fonts` folder of each `$XDG_DATA_DIRS` (`/usr/local/share`, `/usr/share`) |

Nothing is read until a cluster has no font. Then the folders are listed once, with their subfolders. The files are
sorted by preference: Noto Sans first, then Noto, then the usual sans-serif faces (DejaVu Sans, Segoe UI, Arial,
Helvetica, SF, Liberation Sans), then the others. Within each group the regular styles come before the bold, italic,
light, condensed and display ones, and monospaced and serif faces come last.

The files are then scanned in that order, one at a time, until one has the cluster. A color face comes first for an
emoji. Scanning a file reads only its character map, through a FreeType stream on SDL (the file is not loaded), and
keeps it as ranges. The face that wins is loaded and cached. So the first character of a new script costs a scan, and
the later ones cost a lookup in the ranges. On a Linux desktop with 359 font files (Debug build), the first Japanese
text cost 82 ms: the listing, ten faces scanned, a CJK collection loaded. Arabic and Hebrew after it cost 1–2 ms, and
the first emoji 13 ms (161 faces scanned).

**A family of the system by its name** (U29). A text that names a family that is not registered (`fontFamily: "DejaVu
Serif"`) gets it from the system: the files whose names look like it (`DejaVuSerif-Bold.ttf`) are scanned first, the
others only when none of them is the family; its faces are loaded and registered under the name asked, once. The generic
family **`monospace`** is the first of the monospaced families of the platform that is there
(`platform::monospaceFamilies()`: Cascadia Mono, Consolas on Windows; SF Mono, Menlo on macOS; DejaVu Sans Mono, Noto
Sans Mono, Liberation Mono, ... on Linux): what an editor of code asks. A family that is nowhere is skipped as before.

The profile of the tests (DU14) turns the system off (`Options::systemFonts`): only the embedded and registered fonts,
the same on every machine, so `monospace` is Inter there. A test can point the scan to a folder of its own
(`Options::systemFolders`).

## Layout

`layoutText(collection, spans, style)` (`src/text/textlayout.h`) lays out **spans** of UTF-8, each with its own weight,
style, color, underline, strikethrough or link, in a **`TextStyle`**: families, size, weight, italic, color, line height,
letter spacing, alignment, direction, wrapping, maximum width, maximum number of lines, ellipsis, locale, line breaking
rules and tab size. The result, a **`TextLayout`**, is plain data in logical units, with (0, 0) at its top left: the
glyphs (font, index, pen on the baseline, color), the decorations, the lines and the graphemes. A layout needs no GPU,
so it measures for the layout of U08 and runs on the thread of the VM. Positions in a text are **byte offsets in its
UTF-8**, always on grapheme boundaries.

The steps:

1. **Graphemes**: the extended grapheme clusters of UAX #29 (the character break iterator of ICU). Nothing ever cuts
   one: a line, the ellipsis, the caret or a selection.
2. **Bidi**: the levels of UAX #9 (ICU `ubidi`). Each paragraph takes its direction from its first strong character
   (`TextDirection::Auto`), or from the style.
3. **Fonts**: the font of each grapheme, from the stack of its span (above). The common and inherited characters take the
   script around them, so punctuation and spaces do not split a run.
4. **Shaping**: HarfBuzz shapes each run, a sequence of graphemes with the same font, script, bidi level and paragraph,
   with the whole text as its context, so that Arabic joins across a change of span. The direction comes from the
   level, the script from ICU, the language from the locale. HarfBuzz clusters become **units**: a grapheme, or the
   graphemes of a ligature. Line feeds and tabs are units of their own (no glyph; a tab is `tabSize` spaces wide, with
   no tab stops).
5. **Lines**: the break opportunities of UAX #14 (ICU, for the locale). With `LineBreakRules::Strict` they follow ICU's
   strict rules plus the Japanese kinsoku: no line starts with small kana, iteration marks, the long vowel,
   closing brackets or punctuation, and no line ends with an opening bracket. The lines are filled greedily. White space
   at the end of a line hangs: it does not count in the width, and it is never at the start of the next line. A word
   wider than the line is cut between units. Line feeds break the lines, and a text ending with one has an empty last
   line (where the caret goes).
6. **Limits**: the lines beyond `maxLines` are dropped. With `elide`, the last line kept ends with an ellipsis "…" (or
   "..." when the font lacks it). On a single line (`maxLines` 1, which then does not wrap), or on each line of a text
   that does not wrap, `TextElide::Start` and `Middle` take away the start or the middle instead. The graphemes taken
   away stay in the layout, marked invisible.
7. **Placement**: each line is reordered visually by its levels (UAX #9 L2; its hanging white space takes the level of
   the paragraph, rule L1) and aligned. `Start` and `End` follow the direction of the paragraph. `Justify` widens the
   spaces between the words of every line but the last of a paragraph. The width of the layout is `maxWidth` when set,
   otherwise the widest line.

**Vertical metrics.** Every line has the same height: the font's own (ascender + descender + line gap of the primary
font), or `lineHeight` times the size. The glyphs sit in the middle, with the extra space shared above and below (the
half-leading of CSS). Glyphs of taller fallback fonts may overflow the line, as in CSS.

**Questions a layout answers**, for the items, the layout of U08 and the text field of U22:

- `size`, `lines` (with the ink extent of each, its text range, its direction);
- `caretAt(position)`: the bar before the grapheme at the position. Inside a right-to-left grapheme that is its right
  edge, and at the end of a line it is after the last grapheme. There is no second caret at a direction boundary;
- `positionAt(point)`: the hit test. It finds the nearest line, then before or after the grapheme under the point by its
  half, in the direction of the grapheme. Past the end of a wrapped line, the position stays on that line, before its
  hanging space;
- `hitAt(point)`, `lineEnd(line)` and `caretAt(position, upstream)` (U22): the same for an editor. Where a line wraps
  without a space, its end and the start of the next line are one position with two places for the caret: `upstream` is
  the first one;
- `rangeRects(start, end)`: a selection, one rectangle per visual piece. A range in a line of mixed directions may give
  pieces apart;
- `spanAt(point)`: the span under a point (links);
- `nextPosition`/`previousPosition`: grapheme by grapheme.

**Decorations.** Underlines and strikethroughs are rectangles per run of a decorated span in visual order, the hanging
space left out. Their position and thickness come from the primary font of the span (OpenType `post` and `OS/2`).
`RenderList::drawText` draws them as boxes, snapped to the pixels, in the order of CSS: underlines, glyphs,
strikethroughs.

## Drawing

`RenderList::drawText(layout, origin, opacity)` records the glyphs (font, index, pen, size, color) in the list. The VM
thread builds the list, and the render thread rasterizes the glyphs at the scale of the screen.

**The glyph atlas** (`src/render/glyphatlas.h`) keeps the rasters in pages of 1024×1024 RGBA. Each raster is
premultiplied: white with the coverage as alpha, or the colors of an emoji. The atlas lives in memory, so the batcher
and its tests need no GPU, and the renderer uploads the rows that changed into one texture per page, with the instances
of the frame. A raster is kept by its font, its size in pixels and its subpixel step. Glyphs are packed on shelves, with
an empty pixel around each. When the pages are full (4), the page least recently used by a frame is emptied; a page
the current frame uses is never emptied, and a page is added beyond the maximum instead.

**Placement.** Under a transform that keeps glyphs upright and equally scaled on both axes (the common case), the batcher
works in pixels:

- the baseline goes on a whole pixel;
- the pen goes on a quarter of a pixel, with a raster per quarter (**horizontal subpixel positioning**), so the spacing
  of the layout is kept;
- the quad lands on whole pixels, and the sampling is exact.

FreeType hints lightly: vertically only (sharp horizontal stems), never changing the shapes or the advances
horizontally. Rotated, stretched or very large glyphs (beyond 256 pixels) are rasterized at the scale of the transform
(at most 256 pixels) and drawn transformed, with bilinear filtering.

**The shader.** A glyph is an instance of the box shader (kind `Glyph`): a quad without margin, its texture coordinates
in the place of the radii. Glyphs and boxes therefore share batches, and only a change of the page of the atlas cuts
one. The coverage is antialiased in grayscale (no subpixel RGB: it depends on the panel, and breaks under transforms
and on translucent targets). Blending happens in sRGB, like everything else (see [rendering.md](rendering.md)), where a
coverage reads darker than it is: dark text keeps its weight, but light text on a dark background looks thin. So the
coverage is raised by a gamma that goes with the luminance of the color, from 1 for black to 0.7 for white. A color
glyph keeps its own colors and takes only the alpha of the text.

## Limits (for now)

- One size per layout; the spans change the weight, the style, the color and the decorations, not the size or the
  family.
- One caret at a direction boundary (no split caret), and no tab stops.
- Letter spacing applies to every script, the cursive ones too (CSS keeps Arabic joined by not spacing it).
- Color fonts: bitmaps (CBDT, sbix) and the layers of COLR v0, as FreeType renders them; COLR v1 is drawn without its
  gradients.
- The fallback order of the system fonts is a heuristic on the names of the files. It does not use the preferences of
  the system (fontconfig, DirectWrite and CoreText would).
- A synthetic bold of a color bitmap only widens its advance.

## Tests

- `gui/tests/textlayouttests.cpp` (no GPU): measures, wrapping, cuts, line feeds, kinsoku, the three ellipses, the
  maximum of lines, bidi and paragraph directions, Arabic joining, the fonts by cluster, named families, graphemes,
  carets and hit tests, ranges, alignment, justification, letter spacing, tabs, rich spans, invalid UTF-8, no fonts.
- `gui/tests/fonttests.cpp` (no GPU): the embedded Inter, the matching of weights and styles, synthetic bold and
  oblique, rasters, the system fallback on a folder of the tests, LFS pointers, the atlas (cache, subpixel steps, the
  page least recently used).
- `gui/tests/texttests.cpp`: batching (no GPU), then reference images in `gui/tests/references/text/`: Latin at
  sizes, weights and styles, on light and dark backgrounds, at 1x, 1.5x and 2x; Arabic, Hebrew, Japanese, emoji and
  mixed lines; wrapping, alignment, justification, ellipses, rich text, letter spacing; rotations, a raster scaled
  beyond 256 pixels, a stretch; the exact color of covered pixels; the atlas uploaded once.

The fonts of the tests are in `gui/tests/fonts/` (Git LFS): Noto Sans Arabic, Hebrew and JP, and Noto Color Emoji (OFL).
