// An application that hosts Ikizama (T45, docs/embedding.md): it gives the scripts a library `stage` with classes of
// the host, `stage::Prop` and its subclass `stage::Actor` (T78a, stage.h), runs a script, calls one of its functions
// with an actor of the application and reads a variable of the script. T78c: the script extends `stage::Actor`, and
// the application calls the method it overrides. T80: the script can also be a .ikb compiled by
// `ikizamac --natives stage.natives.json` (the declarations that the build writes, CMakeLists.txt).
//
//     embedding-example scene.iki
//     embedding-example scene.ikb

#include "stage.h"

#include <ikizama/core/stdlib/stdlib.h>
#include <ikizama/embed.h>

#include <iostream>
#include <memory>
#include <string>

using namespace ikizama::embed;

int main(int argc, char** argv)
{
    if (argc != 2) {
        std::cerr << "usage: embedding-example <script.iki or script.ikb>\n";
        return 2;
    }

    // The scripts get a part of the standard library (no `time`) and `stage`.
    NativeRegistry registry;
    ikizama::core::stdlib::addStandardLibrary(registry, {"io", "math", "strings"});
    const auto& actorClass = stage::addStage(registry);

    Vm vm(Options{.natives = &registry, .stepLimit = 100000});
    const std::string path = argv[1];
    auto program = path.ends_with(".ikb") ? vm.loadFile(path) : vm.compileFile(path);
    if (!program) {
        std::cerr << program.error().text;
        return 1;
    }
    if (auto ran = vm.run(program.value()); !ran) {
        std::cerr << ran.error().text;
        return 1;
    }

    // An actor of the application, given to the script.
    auto data = std::make_shared<stage::Actor>();
    data->name = "Hana";
    const auto hero = vm.newInstance(actorClass, data);
    auto guide = vm.call("intro", {hero});
    if (!guide) {
        std::cerr << guide.error().text;
        return 1;
    }
    std::cout << "the guide is at " << guide.value().asInt() << "\n";
    std::cout << "lines: " << vm.get("lines").value().asInt() << "\n";

    // T78c: an actor of the script, whose class overrides `greet`.
    const auto narrator = vm.call("narrator");
    if (!narrator) {
        std::cerr << narrator.error().text;
        return 1;
    }
    std::cout << "the narrator says: " << vm.callMethod(narrator.value(), "greet").value().asString() << "\n";

    // The arguments are checked against the signature of the function.
    const auto wrong = vm.call("intro", {Value(42)});
    std::cout << "refused: " << wrong.error().message << "\n";
    return 0;
}
