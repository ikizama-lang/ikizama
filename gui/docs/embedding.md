# Applications in C++

An application written in C++ can have its interface written in Ikizama: `.iki` and `.ikui` files with the module `ui`
and the controls, run by the library as `ikizama-gui` runs them ([guide.md](guide.md)), next to the classes, functions,
items and models that the application writes in C++. This is the second way to start an application of the GUI; the
first is the runner `ikizama-gui`, the third (to come) a copy of the runner with the program inside it.

What the application gives the scripts goes through the embedding API of the language
([../../ikizama/docs/embedding.md](../../ikizama/docs/embedding.md): native modules, classes of the host, values held by
the host); this page is about what the GUI adds. The example is [../examples/embedding](../examples/embedding): a
dashboard whose dial is drawn in C++, whose bars are drawn with SDL_GPU and whose list shows the readings that the
application measures.

## Building against the GUI

The GUI is a component of the CMake package of Ikizama, installed by `cmake --install` from a build configured with
`-DIKIZAMA_BUILD_GUI=ON`:

```cmake
find_package(ikizama CONFIG REQUIRED COMPONENTS gui)
add_executable(app main.cpp)
target_link_libraries(app PRIVATE ikizama::gui)
```

`ikizama::gui` is the library with its controls embedded (`import controls;` needs no file) and the libraries of the
language under it. Its libraries are static: the application links what they use, found by the package (SDL3,
SDL3_image, FreeType, HarfBuzz, lunasvg, plutovg, ICU, magic_enum); with vcpkg, the ports of the feature `gui` of the
manifest of this repository. In a project that adds the repository with `add_subdirectory()`, `ikizama::gui` is the same
target.

The C++ API is `#include <ikizama/gui.h>`. Its types are those of the implementation (namespace `ikizama::gui`, their
headers installed in `include/ikizama/gui`): until the 1.0 of the GUI they may change from one version to the next.

## A first application

```cpp
#include <ikizama/gui.h>

int main()
{
    ikizama::gui::App app({.program = "main.ikui"});
    // The natives of the VM: the standard library and ui are there; the application adds its modules before it starts.
    auto& tools = app.natives().module("tools");
    tools.add("greeting", ikizama::embed::Type::function({}, ikizama::embed::Type(ikizama::embed::VariableType::String)),
              [](ikizama::embed::NativeContext& context, auto) { return context.makeString("Hello from C++"); });
    return app.run();
}
```

`App::run()` starts the application (SDL, the GPU, the thread of the VM, which runs the program), runs the loop of the
events of SDL until the application ends and returns its exit code: 0, the code of `os::exit()`, or that of the tools
for an error of the program (1 it does not compile, 2 an error at run time, ...; the error goes to the log). An
application with its own main callbacks of SDL (`SDL_MAIN_USE_CALLBACKS`) calls `start()` in `SDL_AppInit`, `iterate()`
in `SDL_AppIterate` (false: it ended), `handleEvent()` in `SDL_AppEvent` and `shutdown()` in `SDL_AppQuit`.

`AppOptions` has the program (a file `.iki`, `.ikui` or `.ikb` with the modules it imports, or a source text), its
arguments (`os::args()`), the folders of its compiled libraries, and `application`, the options of `ikizama-gui`: headless
with virtual time and a number of frames, the fonts, the appearance, the log, the options of the VM (`permissions`, its
output), `data` the [folder of the application](desktop.md#the-folder-of-the-application) (U29: `data.organization` and
`data.name` for the folder of the system, by default the name of the application for SDL, `SDL_SetAppMetadata()`; or a
`data.folder`). `onTree` has the textual tree of each window when it closes ([testing.md](testing.md)), `onError` the errors
of the handlers, `watch` turns on the hot reload of the files of the program ([tools.md](tools.md), "Hot reload").

## Threads

The main thread draws (it calls the functions of `App`); the program, its items and the native functions of the
application run on the thread of the VM. The C++ code of the application reaches them with `post()`, from any thread:
the function runs on the thread of the VM between two events, after the top level of the program (one given before
`start()` waits for it).

```cpp
// A thread of the application: a new reading, given to its model (below) on the thread of the VM.
app.post([readings, reading](ikizama::gui::VmThread&) { readings->add(reading); });
```

`VmThread::vm()` is the VM of the program, for `embed::Vm::call()` and the other functions of the embedding API.

## Items written in C++

A class of items derives from `ikizama::gui::Item` (or from another item of the library) and draws its content in
`paint()`, in its own units, on a `RenderList`: rounded boxes with borders and gradients (`drawBox`), shadows
(`drawShadow`), text laid out (`drawText`), images, SVG documents and paths (`drawImage` with a `Bitmap`, a `VectorImage`
or a `PathShape`), transforms, clips and layers with their effects ([rendering.md](rendering.md),
[images.md](images.md)). Its geometry, its layout (`setImplicitSize()`, `requestPolish()`), its input (`pointerPressed()`,
`keyPressed()`, ... after `setAcceptedButtons()`, [input.md](input.md)) and its description in the textual tree
(`describe()`) are those of every item ([items.md](items.md)).

```cpp
class Gauge : public ikizama::gui::Item
{
public:
    static constexpr ikizama::gui::PropertyKey valueKey{"value"};

    std::string_view typeName() const override { return "Gauge"; }
    double value() const { return m_value; }
    void setValue(double value)
    {
        if (assignProperty(valueKey, m_value, value)) {   // the graph is told; true when it changed
            update();                                     // paint again
        }
    }

    ikizama::gui::Signal<double> picked;

protected:
    void paint(ikizama::gui::RenderList& list) const override;

private:
    double m_value = 0;
};
```

`ItemType<T>` declares the class to the scripts, in a module of the application:

```cpp
ikizama::gui::ItemType<Gauge> gauge(natives, natives.module("meters"), "Gauge");
gauge.real("value", &Gauge::valueKey,
           [](const Gauge& g) { return g.value(); },
           [](Gauge& g, double v) { g.setValue(v); },
           {"Value", ikizama::embed::Variant(ikireal64_t{0}), 0.0, 1.0, 0.01},   // for the tools: group, default, range
           "How far the dial is, from 0 to 1.")
     .signal("onPicked", &Gauge::picked, "The user picked a value.")
     .addConstructor("A dial at 0.");
```

Then `meters::Gauge` is an item as those of `ui` are, in a program and in the tree of a component:

```text
import meters;
import ui;

export component Main : ui::Window {
    property level : real = 0.6;

    meters::Gauge {
        width: 180.0;
        height: 180.0;
        value: level;                       // a binding: the compiler knows it depends on level
        onPicked(value) { level = value; }
    }
    ui::Text { y: 190.0; text: $"{level}"; }
}
```

The rules:
- **The class extends an item of ui**: `ItemBase::Item` (the default), `Rectangle`, `MouseArea` or `Flickable`; it has
  their properties, constructor arguments, handlers and methods. `T` is made with `T()`, and its `typeName()` is the name
  of the class (an item made in C++ that a script reaches gets an instance of that class).
- **The properties**: `real`, `whole` (`int`), `flag` (`bool`), `text` (`string`), `color` (`ui::Color`), `choice` (an
  enum of a native module), or `property` with any type and its own conversions. Each one has the key of the property
  in the reactive graph ([reactive.md](reactive.md)): a binding that reads it depends on it, a component binds it,
  `item.properties.value` is a `ui::Property`, a `behavior` animates it ([animations.md](animations.md)); `nullptr` for
  one that never changes by itself. A setter of `nullptr` makes it read-only. Every writable property is a named
  argument of the constructor (`meters::Gauge(value: 0.5, width: 100.0)`), after those of the base.
- **The item tells the graph of every change** of the value that its getter returns: `assignProperty(key, field, value)`
  in its setter, or `propertyChanged(key)` where the value changes by itself. A write of the program breaks the binding
  of the property, as in QML (the setter of the class calls `propertyWritten(key)`; so does `assignProperty()`). A value
  that the user gives (a drag, a key) should keep the binding that the program gave: the item tells only
  `propertyChanged(key)`, then emits its signal, whose handler writes what the binding reads, as the inputs of the
  controls do (`#[input]` in [controls.md](controls.md)).
- **The signals** are `Signal<Values...>` of the item (or of its bases), whose values are bools, numbers or strings: the
  handler `onPicked(value)` of a component, `gauge.onPicked((value) => ...)` in a program.
- **Methods**: `method(name, type, function, parameters, documentation)`, whose function gets the item; for the rest
  (static functions, constants) `native()` is the class (`NativeClass`, [../../ikizama/docs/embedding.md](../../ikizama/docs/embedding.md)).
- Everything runs on the thread of the VM.

## Drawing with SDL_GPU

An item whose pixels the application draws with its own pipelines (a 3D view, a video, shaders of its own) derives from
`GpuItem` with a `GpuPainter`. On the main thread, before the passes of the frame, the painter gets a texture of the
size of the item on the screen (in pixels, at the scale of the display) and the command buffer of the frame, and records
what it draws: its render passes, copies, pipelines. Then the texture is drawn as any image of the item: with the
opacity of the item, in its layers, under its clips.

```cpp
class Painter : public ikizama::gui::GpuPainter
{
public:
    void paint(const ikizama::gui::GpuTarget& target) override
    {
        // target.device, target.commands (outside any pass), target.texture (premultiplied alpha), its width, height
        // and scale (pixels per unit).
    }
    void release(SDL_GPUDevice* device) override
    {
        // The surface is no longer drawn: its resources go.
    }
};
```

- The texture keeps its pixels: the painter is called again when the item asks (`requestRender()`, which also asks for
  a frame) or when its size on the screen changed (a new texture, transparent).
- The painter lives on the main thread: the item makes it, then only the main thread uses it, and releases its
  resources there. What it draws comes from the item through state that both threads share, under a lock: the item
  writes it in its setters, then calls `requestRender()`.
- The texture is `R8G8B8A8_UNORM`, usable as a color target, a sampled texture and the destination of a copy.

`Spectrum` in the example makes its pixels on the processor and uploads them with a copy pass; an application with
shaders binds its pipeline in a render pass of the target.

## Models of the application

A view of the interface (`ui::ListView`, `controls::ListView`, a table, [lists.md](lists.md)) can show data of the
application: a `HostModel` is a `ui::Model<T>` whose elements the application makes when they are first asked for. A
view asks only for the rows in sight: a model of a million rows makes a few dozen.

```cpp
class Readings : public ikizama::gui::HostModel
{
public:
    using HostModel::HostModel;
    std::size_t count() const override { return m_values.size(); }
    ikizama::embed::Value element(ikizama::embed::Vm& vm, std::size_t index) override { return m_values[index]; }
    void add(double value)
    {
        m_values.push_back(value);
        inserted(m_values.size() - 1, 1);   // after the change: the views and the bindings follow
    }

private:
    std::vector<double> m_values;
};

auto readings = std::make_shared<Readings>(natives.ui());
natives.module("meters").add(
    "readings",
    ikizama::embed::Type::function({}, ikizama::gui::HostModel::modelType(natives.ui(), ikizama::embed::Type(ikizama::embed::VariableType::Real))),
    [readings](ikizama::embed::NativeContext& context, auto) { return readings->value(context); });
```

The changes are told after they were made: `inserted`, `removed`, `moved`, `updated` and `reset`; the elements made are
kept, the same objects, until a change says they are others. The elements are values of any type of the scripts: an
instance of a class of the host (`vm.newInstance(readingClass, data)`, as `meters::Reading` in the example), a number, a
string. Everything runs on the thread of the VM: a thread of the application changes the model through `post()`.

## Declarations for the tools

The tools (`ikizamac`, the language server, VS Code) know `ui` from the declarations that `ikizama-gui` writes; the
modules of the application they learn from a file that `ikizama_gui_natives()` writes at build time, as
`ikizama_natives()` does for an application of the language
([../../ikizama/docs/embedding.md](../../ikizama/docs/embedding.md), "Declarations of the native modules"):

```cmake
add_library(app-meters STATIC meters.cpp)        # std::shared_ptr<Readings> addMeters(ikizama::gui::Natives&)
target_link_libraries(app-meters PUBLIC ikizama::gui)
ikizama_gui_natives(meters FUNCTION example::addMeters HEADER meters.h LIBRARIES app-meters TARGET app)
```

The function is called with an `ikizama::gui::Natives&`, which has the standard library and `ui`. The file,
`meters.natives.json`, has `ui` too (the items of the application extend its classes), so it is enough for the tools:
`ikizamac --natives meters.natives.json dashboard.ikui`, or the setting `ikizama.natives` of VS Code. With
`INSTALL_DESTINATION ${CMAKE_INSTALL_DATADIR}/ikizama/natives` the tools of the same installation find it by themselves.

## The example

[../examples/embedding](../examples/embedding) is built with the GUI (`out/build/<preset>/gui/examples/embedding/`):

```
gui-embedding-example gui/examples/embedding/dashboard.ikui
gui-embedding-example --headless --frames 10 --dump-tree gui/examples/embedding/dashboard.ikui
```

`meters.cpp` has the dial (`meters::Gauge`, paths drawn in C++, a value picked with the mouse), the bars
(`meters::Spectrum`, SDL_GPU) and the readings (`meters::readings()`, a model of the application fed by a thread of
its own through `post()`); `dashboard.ikui` is the interface. Its tests run it headless, compile its interface with the
declarations alone and run the `.ikb` file, and build it against the installed package (`gui_e2e_embedding_package`).

## Not yet

- The stability of the API: its types are those of the implementation until the 1.0 of the GUI.
- Items that are not items: animations or objects of the trees of the components written in C++ (`NativeComponents::objects`).
- The tools that run programs themselves (`ikizama-gui test`, `drive`, `mcp`, the preview of VS Code) have only `ui` and
  the controls: a program that imports the modules of an application runs in the application only (its textual tree
  with `AppOptions::onTree`, its tests in C++ as those of the example).
