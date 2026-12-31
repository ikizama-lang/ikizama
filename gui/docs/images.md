# Images, icons, paths and layers

The items that draw more than boxes and text (U05): `ui::Image` shows a file, `ui::Icon` a monochrome icon, `ui::Path` a
shape written as SVG path data, and `ui::Layer` draws its children as one picture, with group opacity and effects. Their
properties are in the [reference](reference.md); how the renderer draws them is in [rendering.md](rendering.md). The
page "Images" of the gallery (`ikizama-gui gui/examples/gallery.ikui`) shows them all:

![The page of the images of the gallery](../tests/apps/controls.snapshots/images_light.png)

## Images

```text
ui::Image { source: "photos/cat.jpg"; width: 160.0; height: 120.0; fillMode: ui::FillMode::Fill; radius: 8.0; }
```

- **Formats**: PNG, JPEG, WebP (and the other formats of SDL3_image), and **SVG**, which is drawn at the scale of the
  screen: sharp at every density and under any scale.
- **Size**: its implicit size is the size of the image (its pixels, or the units of an SVG); `fillMode` says how it fills
  the item:

  | `fillMode`  | The image                                                                         |
  |-------------|-----------------------------------------------------------------------------------|
  | `Stretch`   | at the size of the item, whatever its proportions (the default)                   |
  | `Fit`       | as large as it fits, centered, with its proportions                               |
  | `Fill`      | as small as it covers the item, centered: cut, with its proportions              |
  | `Center`    | at its own size, centered (cut when larger)                                       |
  | `Tile`      | at its own size, repeated from the top left                                       |
  | `NinePatch` | its corners at their size (`slice`), its edges and its middle stretched: a frame |

- `radius` rounds its corners (antialiased: a round avatar has half its size), `color` multiplies its pixels (its alpha
  is an opacity), `smooth: false` keeps pixel art sharp (the nearest pixel instead of a filtered one).
- **Loading**: a file is decoded on a thread of its own while the window goes on; `status` is `Loading`, then `Ready`
  (or `Error`, with the reason in the log, [U0009](errors.md#u0009--an-image-that-cannot-be-loaded)), and the image shows
  up in the next frame. `asynchronous: false` decodes it before the source is set. Headless (`--headless`, the tests,
  `drive`) every image is ready at once, so two runs draw the same frames (DU14). A file shown by several items is decoded
  once and is one texture.

### Where the files are

A relative path is **relative to the file where it is written**: `"logo.png"` in `views/card.ikui` is the file
`views/logo.png` of the program. The compiler does it: a string literal given to a resource (the `source` of an image or
of an icon) in another folder is made relative to the folder of the main file, and the application reads its resources
from there. So the program, the preview, the editor and a bundle (U33) find the same files. A path computed at run time
(`"photos/" + name`) is relative to the folder of the program; an absolute path is used as it is.

Two limits for now: a path given to a property of a component (the `icon` of a `Button`, a `property` of your own) is
relative to the folder of the program wherever it is written, and under the debugger the paths are relative to the
working folder.

## Icons

```ikui
import ui;

export component Icons : ui::Window {
    title: "Icons";
    width: 220.0;
    height: 60.0;

    ui::Row {
        x: 16.0;
        y: 16.0;
        spacing: 8.0;

        ui::Icon { source: "save"; color: ui::color("#1c7ed6"); }
        ui::Icon { source: "search"; }
        ui::Icon { source: "settings"; color: ui::color("#495057"); }
        ui::Icon { source: "trash-2"; color: ui::color("crimson"); }
    }
}
```

A `ui::Icon` is painted with one `color` (black by default); its size is 24 × 24 unless given. Its `source` is:

- the **name** of a built-in icon, a word without a folder or an extension: about two hundred icons of
  [Lucide](https://lucide.dev) (ISC license), listed in `gui/tools/icons.txt`. A name that is not one is an
  [error U0010](errors.md#u0010--no-icon-of-that-name) that suggests the closest;
- or the **file** of an SVG: its shapes are painted with the color, whatever their own colors (draw it in one color,
  `currentColor`).

The controls take the same names: `Button { text: "Save"; icon: "save"; }`, and `icon` alone makes a button of an icon.

## Paths

```ikui
import ui;

export component Shapes : ui::Window {
    title: "Shapes";
    width: 220.0;
    height: 90.0;

    ui::Row {
        x: 16.0;
        y: 16.0;
        spacing: 16.0;

        ui::Path {
            data: "M 24 2 L 30 18 L 46 18 L 33 28 L 38 45 L 24 35 L 10 45 L 15 28 L 2 18 L 18 18 Z";
            fill: ui::color("gold");
            stroke: ui::color("darkorange");
            strokeWidth: 2.0;
            joinStyle: ui::JoinStyle::Round;
        }
        ui::Path {
            data: "M 2 30 C 14 0, 30 60, 46 10";
            stroke: ui::color("rebeccapurple");
            strokeWidth: 3.0;
            capStyle: ui::CapStyle::Round;
            dashes: [6.0, 5.0];
        }
    }
}
```

`data` is SVG path data in the units of the item: `M x y` moves, `L`, `H` and `V` draw lines, `C`, `S`, `Q` and `T` curves,
`A` arcs, `Z` closes; lowercase letters are relative. Data that is not valid is the runtime error `E0505`. The path has a
`fill` (transparent by default, with its `fillRule`) and a `stroke` (black, `strokeWidth` 1, with `joinStyle`, `capStyle`,
`miterLimit`, `dashes` and `dashOffset`). Its implicit size reaches the right and the bottom of what it draws, and the
pointer is on it only inside its fill or on its line. A path made from a string is redrawn when the string changes:
`data: $"M 0 0 L {x} {y}"` follows `x` and `y`.

## Layers

```ikui
import ui;

export component Layers : ui::Window {
    title: "Layers";
    width: 280.0;
    height: 90.0;

    ui::Row {
        x: 16.0;
        y: 16.0;
        spacing: 16.0;

        // The two squares faded as one: they do not show through each other.
        ui::Layer {
            width: 72.0;
            height: 48.0;
            opacity: 0.6;
            radius: 10.0;
            shadow: ui::Shadow(color: ui::color("#00000066"), y: 3.0, blur: 8.0);

            ui::Rectangle { width: 44.0; height: 48.0; color: ui::color("hotpink"); }
            ui::Rectangle { x: 28.0; width: 44.0; height: 48.0; color: ui::color("deepskyblue"); }
        }
        // A mask: the stripes show only through the letters.
        ui::Layer {
            width: 140.0;
            height: 48.0;
            mask: letters;

            ui::Column {
                ui::Rectangle { width: 140.0; height: 16.0; color: ui::color("tomato"); }
                ui::Rectangle { width: 140.0; height: 16.0; color: ui::color("gold"); }
                ui::Rectangle { width: 140.0; height: 16.0; color: ui::color("mediumseagreen"); }
            }
            ui::Text { id: letters; text: "MASK"; fontSize: 40.0; fontWeight: 900; }
        }
    }
}
```

A `ui::Layer` draws its children into a picture of its own the size of the item (what is outside it is cut), then onto
the window:

- with its **`opacity` as a group**: without a layer, the opacity of an item multiplies the colors of each child, and
  overlapping children show through each other;
- with antialiased rounded corners (`radius`): a clip whose edge is smooth, unlike the `clip` of a rounded `Rectangle`;
- with **effects**: a Gaussian `blur` (its standard deviation, as CSS's `blur()`), a `shadow` of what it draws (the
  shape of its pixels inside its rounded corners, with the color, offset and blur of a `ui::Shadow`), `saturation`
  (0: gray), `contrast` and `brightness`;
- with a **`mask`**: one of its children whose alpha keeps (opaque) or hides (transparent) the layer; it is drawn only as
  the mask.

A layer costs a texture and a pass of the GPU while it is shown, and its effects more: use one where it is needed.

## In the tests and the tools

The textual tree shows the source of an image or of an icon as its text and its status when it is not ready
(`@4 Image "photos/cat.jpg" [8,8 160x120] loading`), and with the properties the fill mode, the size of the image, the
effects of a layer and the style of a path:

```text
@4 Image "landscape.jpg" [8,8 96x60] radius=8 sourceSize=160x100
@12 Icon "save" [8,76 24x24] color=#1c7ed6
@21 Layer [118,108 72x48] opacity=0.6 radius=10 shadow=#00000066 0,3 8
```

In C++ the items are `ImageItem`, `IconItem`, `PathItem` and `LayerItem` (`src/items/imageitem.h`, `pathitem.h`,
`layeritem.h`); the files are decoded by `src/render/imageloading.h` through the host of the scene
(`SceneHost::loadImage()`, at once in the tests, by the loader's thread in an application).
