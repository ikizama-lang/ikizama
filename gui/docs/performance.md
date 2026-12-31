# Performance

What a frame of the GUI costs, how it is measured and the goals of the plan ([docs/GUI-PLAN.md](../../docs/GUI-PLAN.md),
"Obiettivi di prestazioni"). For the people who work on the library: a task that touches the path of the frames (the
items, the layout, the bindings, the scene graph, the batcher, the renderer, the shaders) runs the benchmark before and
after and writes down what changed.

## The benchmark

`ikizama-gui-bench` (`gui/benchmarks/`, built with the GUI, never installed) runs programs written in Ikizama
(`gui/benchmarks/scenarios/`) headless through the whole stack: the VM and its bindings, the items and their layout on
the VM thread; the scene graph, the batcher and the GPU on the main thread. Only a Release build gives numbers that mean
something.

```
out/build/linux-gcc-release/gui/benchmarks/ikizama-gui-bench                 # everything
out/build/linux-gcc-release/gui/benchmarks/ikizama-gui-bench scroll --details # a scenario, the parts of its frames
```

| Option | |
|---|---|
| `--frames <n>`, `--warmup <n>` | the frames measured (120) after the warm-up (10) |
| `--scale <s>` | pixels per logical unit (1); 2 is a HiDPI screen |
| `--no-gpu` | no GPU device: everything but the pixels |
| `--no-gpu-wait` | the frames do not wait for the GPU (its time is not measured) |
| `--details` | the parts of a frame on each thread, and the first frame |
| `--json <file>` | the results as JSON too, to compare two builds |
| `--quick` | a few frames of each: the CTest `gui_bench`, which checks that it runs, never how fast (the machines of the CI vary) |
| `--offscreen` | the windows of the offscreen video driver of SDL, here and in the process started: nothing on the screen (the CTest) |
| `--scenarios <dir>`, `--runner <path>` | another folder of scenarios; the `ikizama-gui` started for the start of a process |
| `boxes`, `start`, `idle`, ... | only these measures (all by default) |

The scenarios, each in a window of 1920 × 1080:

| Scenario | What changes each frame |
|---|---|
| `boxes` | 10,000 rounded rectangles with a border; one changes its color |
| `texts` | 10,000 short texts; one changes (laid out again) |
| `scroll` | a `Flickable` over 20,000 cells (a rectangle and a text each), about half of them visible, scrolled by 8 units |
| `list` | U23: a `controls::ListView` of 100,000 rows (an icon, two texts, a value), scrolled by more than a row (`list.ikui`) |
| `list-pages` | U23: the same, dragged by its scroll bar: another page, every row given to another element |
| `table` | U23: a `controls::TableView` of 100,000 sorted rows and six columns, scrolled by more than a row (`table.ikui`) |
| `tree` | U23b: a `controls::TreeView` of 110,100 rows on three levels, scrolled by more than a row; a folder in sight closes and opens (`tree.ikui`) |
| `animate` | 10,000 rectangles that all move, each by bindings on one property of the window (`animate.ikui`) |
| `animations` | U15: the same 10,000 rectangles, each moved by a native animation that loops forever, on the render thread (`animations.ikui`) |
| `animations-vm` | U15: the same animations, each observed by a binding of its rectangle: on the VM thread (`animations-vm.ikui`) |
| `images` | 2,000 icons, 400 images (a photo with round corners, an SVG), 24 layers (opacity, blur, shadow, colors); an icon changes its color and a square moves in each layer |

For each scenario it prints the time from the application made to its first frame drawn (`start`: the program compiled,
its top level, the first frame), then the medians of the frames: the processor time of a frame on the VM thread (`VM`) and
on the main thread (`main`), the wait for the GPU to finish it (`GPU`), the iteration of the headless loop (`frame`:
headless the two threads run one after the other and the GPU waits for both; with a window the VM thread builds the next
frame while the GPU draws this one), the draw calls, the instances of the shaders, the allocations of a frame on each
thread and the memory the process took. `--details` splits the frame: on the VM thread the timers (the functions of the
script, with the bindings their changes set off: a call into the script flushes the graph when it returns), the
animations of the items, the bindings and the layouts settled before the frame, the scenes made into deltas; on the main
thread the deltas received, the scene graph flattened, the frame prepared (the batcher, with the glyphs and the images
rasterized), recorded (the uploads, the passes) and submitted.

Then two measures of the application itself:

- **the start**: an empty window (`empty.iki`), the first one in the process and the next ones, headless, the gallery of
  the controls (`gui/examples/gallery.ikui`), and the process `ikizama-gui --frames 1` as a user starts it (to its end).
  Each split into the video of SDL (the windowing system), `Application::start()` (the GPU device, the windows, the VM
  thread started) and the first frame (the program compiled and run on the VM thread while the device is made, the frame
  built, drawn and finished by the GPU), then the end;
- **a window that waits**: the gallery, after its first frames, for a second: the ticks, the frames built and drawn, and
  the processor time of the whole process.

### How it measures

The application measures its frames only when it is asked: `ApplicationOptions::profile` (`src/window/profile.h`).
`ProfileOptions::onFrame` is called on the main thread after each frame has been drawn, with a `FrameProfile`: the parts
timed on the VM thread (`VmThread::onTick()`, sent with the snapshot of the frame) and on the main thread
(`Application::draw()`), and what the renderer did. `waitForGpu` makes each frame wait for the GPU (a fence), which
gives its time without the overlap of two frames. The allocations come from `ProfileOptions::allocations`, a function
that returns those of the calling thread: the benchmark and the tests link the counter `gui/benchmarks/allocationcounter.h`
(the target `gui-allocation-counter`, which replaces the global `operator new`; what C libraries allocate with `malloc`,
SDL and the drivers, is not counted).

U37: `ProfileOptions::watch`, a `FrameWatch`, follows the same frames to say **why** one was slow: the `FrameRecorder` of the module
(`src/module/frames.h`) is told every call that the library makes into the program (`module::Work` around it) and gives the
work of each slow frame. `ikizama-gui --profile` and the command `frames` of `drive` use it
([tools.md](tools.md#the-profile-of-an-application)); without one a call costs the test of a pointer. An application in C++ sets
the same recorder in `ScriptOptions::frames` and in `ApplicationOptions::profile.watch`.

## No allocation in a stable frame

A frame whose items only change their properties allocates nothing, on either thread: the vectors of the deltas, of the
render lists, of the prepared frame and of the renderer keep their memory from frame to frame, the bindings and the
timers reuse their nodes and their functions. `PerformanceTests` (`gui/tests/performancetests.cpp`) checks it on a
script that moves boxes, a text, an icon, a clip and a layer with a timer and a binding, and on the scene graph and the
batcher alone without a GPU. What legitimately allocates is new content: a text laid out again (`texts`: about 40
allocations for the one that changes), an item made or removed, a glyph or an image rasterized the first time.

## The goals

Measured on the user's machine: a laptop with an Intel Core i7-1195G7 and its integrated GPU, Iris Xe (Tiger Lake GT2,
Mesa's Vulkan driver), Linux with GNOME on Wayland; Release build (GCC); a window of 1920 × 1080 at scale 1 (at scale 2
where noted). On a laptop the numbers move by two or three times with its heat and its power budget, which the processor
and the GPU share: compare two builds by alternating them, several times, on a cool machine.

| Scenario | items | VM | main | GPU | draws | instances | GPU at scale 2 |
|---|---|---|---|---|---|---|---|
| `boxes` | 10,000 | 0.02 | 1.48 | 4.72 | 1 | 10,000 | 4.64 |
| `texts` | 10,000 | 0.07 | 3.25 | 2.65 | 1 | 28,826 | 5.47 |
| `scroll` | 40,000 | 0.02 | 6.72 | 5.12 | 1 | 29,390 | 7.66 |
| `animate` | 10,000 | 23.6 | 1.80 | 2.22 | 1 | 10,000 | 4.84 |
| `images` | 2,500 | 0.03 | 1.09 | 4.52 | 61 | 2,642 | 4.62 |

(Milliseconds per frame, medians. The main thread of `scroll`: the graph flattened 2.5, the frame prepared 3.8.)

| Goal of the plan | Measured | |
|---|---|---|
| 10,000 visible items, boxes and texts, at 120 frames per second (8.3 ms) on an integrated GPU | each thread and the GPU under 8.3 ms in `boxes`, `texts` and `scroll` (with a window the VM thread, the main thread and the GPU work on different frames) | met; `scroll` at scale 2 is near the limit (GPU 7.7) |
| a click that changes a property costs only the closures that depend on it | the frame where one box changes: 0.02 ms on the VM thread; `BindingTests.Benchmark` (U14, [reactive.md](reactive.md)) | met |
| no allocation per frame in the renderer | none in a stable frame, on either thread | met, and checked by `PerformanceTests` |
| no work while a window waits | the gallery at rest: no tick, no frame, 0.1 ms of processor time in a second | met, and checked by `PerformanceTests` |
| an empty window starts in less than 100 ms | to its first frame, in the process: 64 ms with X11, 77 ms on Wayland when the windowing system is loaded; the first window on GNOME's Wayland 240 ms; the process `ikizama-gui --frames 1` to its end 126 ms with X11, 257 ms on GNOME's Wayland | met in the process with X11; not on GNOME's Wayland, whose decorations cost 140 ms (below) |
| a `ListView` of 100,000 rows scrolls at 120 frames per second (8.3 ms) | a frame that scrolls by more than a row 1.3 ms (`list`; `table` 1.7), one that shows another page 4.0 (`list-pages`) | met (U23, below) |

`animate`, where 10,000 items move each frame by bindings of the script (30,000 bindings evaluated, two calls of
`math::sin`/`cos` each), takes 23 ms on the VM thread: about 40 frames per second. It is not one of the goals: an
animation of many items is the job of the native animations of U15, which run in C++.

**The animations of U15** ([animations.md](animations.md)), measured on 16/12/2026 against `animate` on the same machine
(Release GCC; ms per frame, medians):

| Scenario | VM | main | GPU | frame | start |
|---|---|---|---|---|---|
| `animate` (bindings of the script) | 29.3 | 2.33 | 2.29 | 34.1 | 236 |
| `animations` (native, render thread) | 0 | 4.91 | 2.34 | 9.1 | 355 |
| `animations-vm` (native, observed: VM thread) | 13.4 | 2.86 | 2.29 | 18.7 | 347 |

On the render thread the VM thread builds no frame at all: the main thread draws alone, and pays for the whole graph
flattened again at each frame (2.3 ms, the values of 10,000 nodes computed) and prepared (2.2 ms). On the VM thread the
animations cost 4.5 ms (10,000 values written through their properties) and the bindings that observe them 6.5 ms. The
10,000 animation objects make the start 120 ms longer (each an object of the program with its bindings).

**The views of U23** ([lists.md](lists.md)), measured on 21/12/2026 on the same machine (Release GCC; ms per frame,
medians; `scroll` in the same run, for comparison: 20,000 cells that all exist):

| Scenario | rows | items made | VM | main | GPU | frame | start | memory |
|---|---|---|---|---|---|---|---|---|
| `scroll` (every cell made) | 20,000 | 40,003 | 0.02 | 6.66 | 5.19 | 12.2 | 285 | 160 MB |
| `list` | 100,000 | 339 | 0.15 | 0.13 | 0.92 | 1.3 | 46 | 26 MB |
| `list-pages` | 100,000 | 339 | 2.40 | 0.17 | 1.22 | 4.0 | 46 | 27 MB |
| `table` | 100,000 | 365 | 0.15 | 0.18 | 1.35 | 1.7 | 72 | 7 MB |

What a frame costs is what is in sight: a row that comes in costs the bindings that read its element and its texts laid out
again (about 60 µs for a row of `list`, half of the 1,000 allocations of the frame), nothing else is made. The main thread
flattens a few hundred nodes: the lists of the subtrees that do not move, thought of for this task, are not needed.

The tree of U23b, 110,100 rows all open (100 folders of 100 folders of 10 files), measured the same way beside the others:

| Scenario | rows | items made | VM | main | GPU | frame | start | memory |
|---|---|---|---|---|---|---|---|---|
| `tree` | 110,100 | 380 | 0.07 | 0.09 | 0.93 | 1.1 | 125 | 56 MB |

The start has the making of the 110,100 objects and the call of the function for each of them (`expandAll()`, 63 ms). Then an
open branch costs what comes and goes: closing or opening one of 1,100 rows takes 0.03 ms, `collapseAll()` 3 ms.

The start, split: the video of SDL 10 ms with X11 (the connection to XWayland), 144 ms the first time on GNOME's Wayland;
`Application::start()` about 30 ms, almost all of it the GPU device (SDL makes a Vulkan instance to try the driver, then
another one for the device); the first frame 17–25 ms with a window (its swapchain), 5 ms headless. The gallery adds 60 ms
of fonts of the system: its page of texts in a dozen scripts needs their fonts, which are found by opening the files
(no fontconfig, [text.md](text.md)). The process adds the loading of the Vulkan driver and its end (about 60 ms).

## What it costs, and the levers

What the measures showed, for the tasks that will need more:

- **The GPU pays per instance, not per pixel.** A box costs about 0.35 µs of GPU and an icon 2.3 µs, at scale 1 as at
  scale 2 (four times the pixels). Each vertex of the box shader carries nine `float4` of flat values to the fragment
  shader: with only three, the GPU time of `boxes` fell by 28% (3.70 → 2.65 ms, alternated runs). The way to it: the
  instances in a storage buffer that both stages read (the index of the instance from a uniform of the batch:
  `SV_InstanceID` does not count the first instance the same way on every backend). In the images, the size of the
  texture read with `GetDimensions` at every pixel costs 10% (it can come with the instance); `SampleLevel` instead of
  `SampleGrad` gains nothing.
- **The main thread flattens the whole graph** when anything changes: 2.5 ms for the 40,000 nodes of `scroll`, half of
  them outside the view (the batcher leaves them out, after they are flattened). Kept lists of the subtrees that did not
  change, or bounds of the subtrees to skip what is outside a clip, are the way. The views of U23 do not need it: they
  make only what is seen.
- **Preparing costs about 80 ns per glyph** (`texts`: 2.2 ms for 28,826 glyphs; a cache of the glyphs looked up last,
  in front of the map of the atlas, took 8% off). Batches kept per node would avoid preparing what did not change.
- **Memory**: about 4 KB per item (`scroll`: 147 MB for 40,000 items; the VM holds 1.3 MB of them): the C++ item with its
  properties, its node on each thread, the render list of each node.
- **The start**: on GNOME's Wayland SDL decorates its windows with libdecor, whose plugin loads GTK and its theme: 140
  ms, the first window only. X11 avoids it (`SDL_VIDEO_DRIVER=x11`), but not the windows of Wayland. Holding the Vulkan
  loader between the two instances of SDL gained nothing. A cache on disk of the fonts of the system would save the
  gallery its 60 ms.
- **What was changed by U06**: the VM thread starts before the GPU device is made (the program compiles meanwhile: the
  gallery 15–20 ms sooner); a repeating timer is started again by the VM thread with its own function, and the module
  calls the function of a timer without making a `Value` (three allocations a frame less); the stack of the layers of the
  batcher keeps its memory; two references into the targets of a frame that a new target could move (found by the
  allocation test under ASan) are copies.
