// U20: a tool of the build: writes the declarations of the module ui (T80) into the file given, before ikizama-gui exists:
// the controls (this directory) are compiled with them and embedded in it.
#include "module/libraries.h"
#include "module/uimodule.h"

#include <ikizama/core/common/nativedeclarations.h>
#include <ikizama/core/stdlib/stdlib.h>

#include <exception>
#include <fstream>
#include <iostream>

// No library is embedded in this tool.
std::span<const ikizama::gui::EmbeddedLibrary> ikizama::gui::embeddedLibraries()
{
    return {};
}

int main(int argc, char* argv[])
{
    if (argc != 2) {
        std::cerr << "usage: gui-declarations <file.json>\n";
        return 64;
    }

    try {
        ikizama::core::common::NativeRegistry registry;
        ikizama::core::stdlib::addStandardLibrary(registry);
        const ikizama::gui::UiModule module(registry);
        std::ofstream out(argv[1], std::ios::binary);
        out << ikizama::core::common::writeNativeDeclarations(registry, {"ui"});
        out.close();

        if (!out) {
            std::cerr << "cannot write " << argv[1] << "\n";
            return 73;
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << "\n";
        return 1;
    }

    return 0;
}
