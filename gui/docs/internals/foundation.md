# The base of the library (`gui/src/window`, `render`, `text`)

Notes for who works on the project, the threads, the windows, the renderer and the text: how it is made and what a
change must not forget. The tasks (`Txx`, `Uxx`) are those of the plans in `docs/`.

## The files

Beside the files that the notes below name. A class is divided in files by what its members do (T92); what those files
share is in an internal header.

- `applicationdesktop.cpp`: What an application shows outside its windows: the dialogs of the system, the tray, the
  badge (main thread).
- `dialogsink.h`: U24: where the dialogs of the system give their answers: on any thread, also after the end of the
  application.
- `systemclipboard.h`: U26: the clipboards of the system, through SDL (main thread).
- `vmthreaddesktop.cpp`: What a program shows outside its windows: the dialogs of the system, the tray, the
  notifications, the badge.
- `vmthreadhost.h`: U22: what the items ask of the system. Headless the clipboard is the one in memory and the
  conventions those of the tests (SceneHost).
- `vmthreadwindows.cpp`: The windows of a VmThread: their state, what changes in them, the ones that belong to others.

## The project, the windows, the renderer and the text

- `gui/` — the widget GUI library (plan in [docs/GUI-PLAN.md](../../../docs/GUI-PLAN.md), layout in `gui/README.md`).
- U01: the CMake project (`gui/CMakeLists.txt`: with `gui/` as the source directory it includes the vcpkg toolchain
  with the feature `gui` and adds `ikizama/` itself; `gui/cmake/Config.cmake`, `ikizama_gui_target_options()`), the
  static library `ikizama::gui` (namespace `ikizama::gui`, output `ikizama-gui`; headers next to their sources in
  `gui/src/`, the public C++ API will be `gui/include/ikizama/gui.h`), `dependencies.h` (the libraries of DU6 with
  their run-time versions). Tests in `gui/tests` (`guitests`, CTest label `gui`: `ctest --preset <p> -L gui`); GPU
  tests draw offscreen with the fixture `gui/tests/gputest.h` and compare with `gui/tests/references/`
  (`IKIZAMA_BLESS=1` with `-R gui_`; the tests choose lavapipe by themselves, `gui/cmake/TestDriver.cmake`: a new
  directory of tests ends with `ikizama_gui_use_test_driver()`), skipped without a device.
- U02: `gui/src/window/` (DU5: the main thread is the render thread, the VM on its own thread): `Application` (driven
  by the main callbacks of the runner `gui/apps/ikizama-gui`, executable `ikizama-gui`, a demo until U11; or by a
  test: `start()`, `handleEvent()`, `iterate()`), `VmThread` + `Logic` (the `embed::Vm` lives on the VM thread),
  `EventQueue` (main → VM, lock-free SPSC with overflow; the other threads `pushShared()`, a list under a mutex:
  `VmThread::post()` chooses by the thread), `FrameExchange` (VM → main snapshots by swap; every `Tick` answered with
  `publish()` or `acknowledge()`), `CommandQueue` (VM → main: windows, `RequestFrame`, `Quit`), `Window` (swapchain or
  headless offscreen target; logical unit = pixels / display scale). Frames on demand: `requestFrame()` → one `Tick`
  at a time → snapshot → the windows whose content version changed; headless one tick per `iterate()`, virtual time
  1/60 s, waits for the answer, no GPU needed but for the pixels. Tests of real windows use the SDL video driver
  `offscreen` (a real swapchain with lavapipe; skipped where it cannot).
- U03: `gui/src/render/` ([gui/docs/rendering.md](../rendering.md)): `RenderList` (the content of a window in
  `WindowContent::list`, filled on the VM thread through `VmThread::updateContent()`; boxes, shadows, transforms,
  clips, gradients, in logical units), `batcher.h` (no GPU: instances of the box shader, batches cut only by
  scissor/stencil, pixel snapping, stencil clips by increment/decrement), `Renderer` (one per device, shared by the
  windows; a `RenderSurface` per target holds its stencil), `color.h` (straight sRGB in, premultiplied everywhere,
  gradients in OKLab by default), `geometry.h`. One SDF shader `gui/shaders/box.{vert,frag}.hlsl`, compiled into
  `gui/shaders/compiled/` (in git) by SDL_shadercross with `-DIKIZAMA_GUI_SHADER_TOOLS=ON` and the target
  `ikizama-gui-shaders` (`gui/cmake/Shaders.cmake`), embedded at build time; the CI checks they are up to date.
  Third-party code and assets in `gui/LICENSES.md`; platform code only through SDL3 or in `gui/src/platform/`.
- U04: `gui/src/text/` ([gui/docs/text.md](../text.md)): `FontFace`/`Font` (FreeType + HarfBuzz, variable
  weight, synthetic bold/oblique), `FontCollection` (Inter embedded by `gui/cmake/embed-fonts.cmake`, CSS weight
  matching, `FontStack` fallback per grapheme, system fonts scanned without fontconfig from
  `platform::fontFolders()`), `layoutText()` → `TextLayout` (ICU graphemes, bidi, line breaking with optional kinsoku,
  elision, alignment, spans; caret/hit-test queries; positions are UTF-8 byte offsets); `gui/src/render/glyphatlas.h`
  (CPU pages, LRU by frame; glyphs are instances of the box shader, batches cut only by an atlas page change,
  `RenderList::drawText`). Test fonts (Noto, LFS) in `gui/tests/fonts/`, fixture `gui/tests/rendertest.h`. CI: the job
  `gui` of `ci.yml`.

## Images, icons, paths and layers

- U05: images, icons, paths and layers ([gui/docs/images.md](../images.md),
  [gui/docs/rendering.md](../rendering.md) "Images"/"Layers"). L0: `render/imagecontent.h` (`ImageContent` with
  an id never reused: `Bitmap`, `VectorImage` (lunasvg), `PathGeometry`/`PathShape` (plutovg: fill or stroke as a
  coverage; `contains()`)), `RenderList::drawImage()` (`ImageDraw`: source, radii, color or `colorize` with a
  gradient, tile, sampling) and `pushLayer()`/`pushMask()` (`Layer`, `LayerEffect`: radii, blur, shadow, color
  matrix); `render/rastercache.h` (no GPU: small rasters in the pages of the `GlyphAtlas`
  (`findRaster()`/`addRaster()`), others in slots the renderer uploads, bitmaps with mipmaps); the batcher makes
  **steps** (`PreparedFrame::steps`: passes into the frame's target or offscreen `targets`, then `Reduce`/
  `BlurX`/`BlurY`), the layers' steps before the pass that draws them; `Batch::texture` indexes
  `PreparedFrame::textures` (page, slot, target) with a `Sampler`; `InstanceKind::Image` in `box.frag.hlsl` (+
  `InstanceFill::ColorMatrix`, flags colorize/tile), `effect.{vert,frag}.hlsl`; the renderer pools the offscreen
  targets by size.
- `render/imageloading.h` (`loadImageFile()` shared by path, SDL3_image PNG/JPEG/WebP + SVG; `ImageLoader` thread:
  `commands::DeliverImages` → `events::ImagesLoaded`; `SceneHost::loadImage()`: at once headless/tests, DU14),
  `render/icons.h` (Lucide subset in `gui/assets/icons`, `gui/tools/icons.txt` + `icons.py`, embedded sorted **by
  name**).
- L1: `ImageItem`/`IconItem` (`items/imageitem.h`: source and status, fill modes, nine-patch), `PathItem`, `LayerItem`
  (`Item::layerEffect()`/ `layerMask()` → `NodeProperties::layer`/`mask`, drawn by `SceneGraph::renderNode()`);
  `ItemDescription::readable` (an image's source is not part of its parent's text for the selectors).
- Module: `module/images.cpp` (`ui::Image`, `Icon`, `Path`, `Layer`, enums, `ui::icons()`), errors U0009/U0010
  (warnings of the scene). **Resources**: a `NativeParameter::resource`, or a property whose metadata editor is
  `"file"`, takes a path: the analyzer rewrites a string literal given to it in a module of another folder (also in
  the branches of an `if` and in a binding of a component) relative to the program's folder (`resourcePath()` in
  `native.h`, `ExpressionAnalyzer::resolveResource()`; declarations JSON `"resource"`); at run time
  `UiModule::resolveResource()` against `setResourceFolderOf(program)` (runner, tests, drive).
- Controls: `Button.icon`, the CheckBox mark a `ui::Path`, `TextField.clearButton`/`revealButton` (`FieldButton`).
  Gallery page "Images" (`gui/examples/images/`).
- Tests: `imagerendertests.cpp`, `imageitemtests.cpp` (`gui/tests/images/`),
  `ikizama/tests/core/vm/resourcetests.cpp`.

## The times of a frame

- U06: the benchmark ([gui/docs/performance.md](../performance.md)): `gui/benchmarks/` (`ikizama-gui-bench`: the
  programs of `scenarios/` run headless through the whole stack, VM to GPU; `--details`, `--json`, `--scale`,
  `--quick` for the CTest `gui_bench`; the start of an empty window, of the gallery and of the process; a window that
  waits). `ApplicationOptions::profile` (`window/profile.h`, `FrameProfile`): the parts of a frame timed on the VM
  thread (`VmThread::onTick()`, sent in `FrameSnapshot::profile`) and on the main thread (`Application::draw()`,
  `Window::flattenTime()`, `Renderer::Statistics::prepareTime`/`recordTime`; `waitForGpu`). The counter of the
  allocations `gui/benchmarks/allocationcounter.h` (the target `gui-allocation-counter` replaces the global `operator
  new`; linked by the bench and `guitests`): **a stable frame allocates nothing** on either thread
  (`PerformanceTests`): what a frame uses keeps its memory from frame to frame (`PreparedFrame::layerStack`), a
  repeating timer is started again by `VmThread::fireTimers()` with its own function and id, a timer of the module
  calls its function by `UiModule::callConstant()`. The VM thread starts before the GPU device is made
  (`Application::startVideo()`/ `startDevice()`). `platform/processinfo.h` (processor time, resident memory). **A task
  that touches the path of the frames runs the benchmark and notes its numbers.**
