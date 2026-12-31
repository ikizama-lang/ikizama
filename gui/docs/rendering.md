# The renderer

How the GUI library draws (L0 of the plan, [docs/GUI-PLAN.md](../../docs/GUI-PLAN.md)): what a frame is made of, the units,
the colors, the clips. For the people who work on the library; the applications never see it directly (the items of U07
build the frames, [items.md](items.md)).

## The frame

The renderer draws a `RenderList` (`src/render/renderlist.h`) per window. Since U07 the VM thread does not build the
lists: it sends the changes of the items of each window as a delta of the scene graph in the snapshot of the frame
(`src/window/frame.h`, [items.md](items.md)); the main thread, which is the render thread, applies them to its copy of
the nodes and flattens the nodes into the list of the window (`SceneGraph::render()`, each node's own list appended
with `RenderList::append()`), then draws the windows whose content changed (U02). A render list holds, in the order of
drawing (painter's order: the item tree sorts by `z`, then by the order of the tree):

- **boxes**: rounded rectangles with a radius per corner, a border with a width per side and one color, a solid or
  gradient fill;
- **shadows**: outer or inset, like the `box-shadow` of CSS (offset, blur, spread);
- **glyphs** (U04, `drawText`): the glyphs of a laid out text, rasterized by the render thread at the scale of the
  screen ([text.md](text.md));
- **transforms** (`pushTransform`/`popTransform`): 2D affine, composed with the ones in effect;
- **clips** (`pushClip`/`popClip`): a rectangle, rounded or not, in the units of the transform in effect; they nest;
- **images** (U05, `drawImage`): a content (`src/render/imagecontent.h`: a `Bitmap`, an SVG `VectorImage`, the fill or
  the stroke of a path, `PathShape`) drawn into a rounded rectangle, a part of it, repeated, filtered or not, its pixels
  multiplied by a color or painted with a color or a gradient (`colorize`: a monochrome icon, a path);
- **layers** (U05, `pushLayer`/`popLayer`, `pushMask`/`popMask`): what is drawn between them goes into an offscreen
  target, then onto what is under it with an opacity and effects ([below](#layers)).

A list is cleared and filled again each time its content changes, keeping its memory; the snapshots keep theirs too.
Once the sizes are reached, a frame allocates nothing.

**Animations of the render thread** (U15, [animations.md](animations.md#on-the-render-thread)). A node may carry the
animations of its opacity and of the parts of its transform (`NodeProperties::animation`: a `NodeAnimation` with its
`ChannelAnimation`s, each a curve from a value to another from a time of the clock of the frames, with its loops, and the
parts the transform is made of: position, scale, rotation, origin). The main thread flattens such a window again at every
frame, with the values at the time of the frame (`SceneGraph::render(list, time)`), and draws it while an animation of its
nodes has not ended (`Window::animating()`), without the VM thread; headless the time is the one of the last tick
answered, so the pixels are the same as when the VM thread writes the values. The whole graph is flattened again for each
such frame ([performance.md](performance.md) says what that costs).

## Drawing

One shader draws everything (`shaders/box.vert.hlsl`, `shaders/box.frag.hlsl`): each box, shadow, clip shape, glyph or
image is an instance of 144 bytes, drawn as a quad of four vertices that covers the shape, its antialiasing and the blur of a shadow.
The fragment shader evaluates the shape with a signed distance function in the local units of the box. The distance in
pixels gives the coverage of the pixel, so every edge is antialiased without multisampling, at any scale and under any
transform.

The part that needs no GPU is `src/render/batcher.cpp`: it turns a list into instances and **batches**. Consecutive
shapes share a batch (one draw call) when they have the same scissor and stencil, and their glyphs and images the same
texture and sampler (a batch has the texture of its glyphs and images; boxes go with any); their transforms, colors and
gradients are data of the instance and never cut a batch. A thousand boxes without clips are one draw call. The shapes
outside the scissor are left out. `src/render/renderer.cpp` uploads the instances (one copy pass per window) into
buffers that are reused from frame to frame and grow when needed, then draws the batches. There is one renderer per GPU
device, shared by all the windows.

## Units and pixels

The render lists are in **logical units**: the pixels of a display at scale 1. The renderer multiplies them by the scale
of the display (`WindowGeometry::scale`: 1, 1.25, 1.5, 2, ...).

**Pixel snapping.** A box with `snap` (the default) under a transform that keeps rectangles aligned (a scale and a
translation, no rotation) gets its edges on whole pixels, rounded to the nearest. Its border widths become whole pixels,
rounded down, with one pixel at least: a border of 1 stays one sharp pixel at 1.5x, and a line thinner than a pixel
becomes a one-pixel hairline. The radii are not snapped. Shadows and rotated boxes are never snapped. A rectangular clip
is snapped the same way, so a box and a clip with the same rectangle cover the same pixels.

## Colors

- The API takes colors in **sRGB with straight alpha** (`Color`). The renderer **premultiplies** them, and everything
  after that is premultiplied: the instances, the stops, the targets, the blending (`1, 1 − source alpha`).
- **Blending happens in sRGB**, on the encoded values, as browsers and most toolkits do: the targets are `UNORM`, not
  `_SRGB`. The colors a designer picks are the colors on the screen.
- **Gradients interpolate in OKLab by default.** OKLab is a perceptual space: blue to yellow does not pass through grey,
  and two colors of the same lightness keep it in the middle. `ColorSpace::Srgb` gives the gradients of CSS without
  `in <space>` and of most design tools (to match a mockup); `ColorSpace::LinearSrgb` mixes light physically (lighter
  middles). In every space the interpolation is in premultiplied form, as CSS does, so a stop fading to transparent
  does not darken. The CPU converts the stops into the space, and the shader interpolates them and converts the result
  back to sRGB. The gradients are dithered (interleaved gradient noise, ±0.5 of a step of 8 bits) against banding.
- Gradients: linear (from a point to a point), radial (a center and the radii of an ellipse), conic (a center and the
  angle of the offset 0, clockwise from the top). Any number of stops; before the first and after the last the gradient
  keeps their colors. Their geometry is in the local units of the box.

## Clips

- A **rectangle without radii under a transform that keeps it aligned** is a **scissor**: free, exact on whole pixels.
- A **rounded rectangle, or any rectangle under a rotation**, uses the **stencil**. The shape of the clip is drawn into
  the stencil when the clip is pushed (the depth of the pixels inside it goes from `n` to `n + 1`), the content is
  drawn where the depth is `n + 1`, and the same shape is drawn again when the clip is popped (`n + 1` back to `n`).
  So clips nest to any depth (255 stencil clips). The content of a stencil clip is also scissored to its bounding box.
  The stencil target is made only for a window whose frame has such a clip.
- **The edges of a stencil clip are not antialiased**: a pixel is in when its center is inside the shape. The edges of
  the shapes drawn inside it are antialiased as usual. An antialiased clip needs a layer with a mask (U05, offscreen
  layers).
- A device without a stencil format (none known so far) clips them to their bounding box.

## Shadows

A shadow is the rounded rectangle moved by the offset, grown by the spread (with its radii) and blurred by a Gaussian
whose standard deviation is half the blur, as CSS specifies. It is computed exactly along one axis with the error
function and integrated along the other with four samples (Evan Wallace's method); its quad covers three standard
deviations. An outer shadow is drawn only outside its rectangle, so it does not show under a translucent box: draw it
before the box. An inset shadow is drawn only inside its rectangle: draw it after the fill.

## Images

The pixels of an image are found by the **raster cache** (`src/render/rastercache.h`), on the render thread and without a
GPU: a bitmap as it is; an SVG document or a path **rasterized at the scale it is drawn at** (lunasvg and plutovg, on the
CPU): its rectangle on the target in pixels per unit of the content, so a snapped icon is exactly its raster, sharp at
1x, 1.25x, 1.5x, 2x. A raster of at most 256 pixels a side goes into the **pages of the glyph atlas**, so the icons and
the text of a toolbar share one batch; a larger one, a bitmap drawn repeated, and the large bitmaps get a **texture of
their own** (a slot of the cache, made and uploaded by the renderer when a frame first draws it; a bitmap gets mipmaps,
drawn smaller it stays smooth). Rasters are kept by their content and scale: a scale that changes every frame (an
animated zoom) rasterizes every frame. The textures of their own not drawn for 120 frames are released.

An image is an instance of the box shader (`InstanceKind::Image`): a rounded rectangle, antialiased by its distance like
a box, whose pixels sample its texture (clamped half a pixel inside its part of an atlas page, or repeated); the
sampler is filtered (trilinear) or the nearest pixel. With `colorize` the coverage (the alpha of the texture) is painted
with the color or a gradient of the list: an icon drawn in any color, or a path with a gradient, is one raster. The
images are decoded by `src/render/imageloading.h` (SDL3_image for PNG, JPEG, WebP; lunasvg for SVG), shared by path while
they live.

U30: a **surface** (`src/render/gpusurface.h`) is a content whose pixels the application draws with SDL_GPU
([embedding.md](embedding.md), "Drawing with SDL_GPU"). The batcher gives each surface of a frame a texture of the size
of its rectangle on the target (`PreparedFrame::surfaces`, `TextureReference::Kind::Surface`); before the steps of the
frame the renderer makes the texture (transparent) when the surface is new or its size changed, and calls its painter
with the command buffer when the surface was invalidated since it was painted. A surface not drawn for 60 frames is
released, its painter told on the render thread.

## Layers

A layer is drawn into an **offscreen target**, then its target onto the one under it, as an image instance: an opacity
for the whole group, rounded corners antialiased, a color matrix applied to its straight colors. So a frame is a list of
**steps** (`PreparedFrame::steps`): the passes that draw batches into a target (cleared first), and the effects that
draw a target into another with a full-target triangle (`shaders/effect.*.hlsl`): a **reduction** to half the size (one
bilinear sample: the mean of four pixels) and one direction of a **Gaussian blur** (three standard deviations on each
side). The steps of a layer come before the pass that draws it: nested layers run from the inside out, the window's pass
is last.

- **Its pixels**: under a transform that keeps it aligned the target is the part of the parent's pixels the layer covers,
  and its content is drawn exactly as it would be without the layer (a layer at opacity 1 changes no pixel). Under a
  rotation it is drawn in its own units at the scale of the transform, and the target is drawn rotated. Only the part
  that can be seen is drawn (the scissor of the parent mapped back, grown by the effects), at most 4096 pixels a side.
- **Blur**: halved while the blur is wide (up to six times), then blurred along x and y; drawn larger than the layer by
  three standard deviations. **Shadow**: the alpha of the content blurred the same way, painted with the color under the
  content, moved by the offset. With rounded corners the content is cut first in its own target (a scissor to the
  layer's rectangle, then the rounded rectangle as a mask), so the shadow has the corners too.
- **Mask**: a target of the same size, drawn after the content; then a pass multiplies the content by its alpha
  (`BatchKind::Mask`, blending `0, source alpha`).
- **Targets** come from a pool of the renderer by size (rounded up to 64 pixels), reused from frame to frame; one not
  used for 60 frames is released. A target whose content has a stencil clip gets its stencil.

## Costs

What a frame costs on each thread and on the GPU, the benchmark `ikizama-gui-bench` that measures it and the goals of
the plan are in [performance.md](performance.md) (U06). The renderer, the batcher and the scene graph allocate nothing
in a frame whose items only change their properties; `Renderer::Statistics` has the time to prepare a frame and to
record it.

## Limits (for now)

- One color per border; the inner corners of a border with different widths on the two sides are circles (CSS draws
  ellipses), a small difference that only shows with very different widths.
- Under a scale that is not uniform, the antialiasing uses the mean scale (slightly soft or sharp edges along one axis).
- An image under a rotation or a scale that is not uniform samples a raster made at the mean scale (filtered); a path
  is a raster too (no tessellation): a path that changes every frame (an animated line) rasterizes every frame.
- A layer's rounded corners cut what blurs outside them; its shadow is the shadow of its content before the corners.

## Shaders

HLSL in `gui/shaders/`, compiled offline by SDL_shadercross into `gui/shaders/compiled/` (SPIR-V, MSL, DXIL and the JSON
of their resources), which is in git. Every build embeds them (`gui/cmake/Shaders.cmake`). After changing a shader:

```
cmake --preset linux-gcc-debug -DIKIZAMA_BUILD_GUI=ON -DIKIZAMA_GUI_SHADER_TOOLS=ON
cmake --build --preset linux-gcc-debug --target ikizama-gui-shaders
```

The tool exists only on Windows and Linux x64 (DXC). The GCC job of the CI checks that the compiled files match their
sources.

## Tests

`gui/tests/batchertests.cpp` (no GPU: batches, clips, snapping, radii, color spaces) and `gui/tests/renderertests.cpp`
(reference images in `gui/tests/references/renderer/`, drawn by lavapipe, at the scales 1, 1.5 and 2; exact pixels where
they matter); the text has its own ([text.md](text.md)). To rewrite the images after an intended change: `IKIZAMA_BLESS=1 ctest --preset <p> -R gui_`, then look at
the diff.
