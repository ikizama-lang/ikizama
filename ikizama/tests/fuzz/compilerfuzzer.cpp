// libFuzzer target (preset linux-clang-fuzz): any text given to the compiler gives diagnostics, never a crash, a
// sanitizer report or an internal compiler error; a program that compiles runs to a clean end (with limits of steps,
// calls and memory). A first byte below 8 chooses the options (bit 0: the semantic model of the tools, T50; bit 1: the
// GC in stress mode; bit 2: a file of components, U17) and is not part of the text: the programs of tests/programs are seeds as they are.

#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/core/vm/virtualmachine.h>
#include <ikizama/core/vm/virtualmachineexception.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>

using namespace ::ikizama::core;

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size)
{
    const std::uint8_t flags = size > 0 && data[0] < 8 ? data[0] : 0;
    const std::size_t skip = size > 0 && data[0] < 8 ? 1 : 0;
    const std::string text(reinterpret_cast<const char*>(data) + skip, size - skip);

    compiler::CompilationOptions options;
    options.semanticModel = (flags & 1) != 0;
    const std::string name = (flags & 4) != 0 ? "input.ikui" : "input.iki";
    const auto compilation = compiler::compileProgram(name, name, text, compiler::MemoryModuleLoader(), options);

    if (compilation.failedStage == compiler::Compilation::Stage::Internal) {
        std::cerr << "internal compiler error\n";
        std::abort();
    }

    if (compilation.model && !compilation.model->internalError().empty()) {
        std::cerr << "internal error of the semantic model: " << compilation.model->internalError() << "\n";
        std::abort();
    }

    if (!compilation.script) {
        return 0;
    }

    std::ostringstream out;
    vm::VirtualMachine machine(out);
    machine.setStepLimit(10000);
    machine.setMaxCallDepth(200);
    machine.setMemoryLimit(16 * 1024 * 1024);
    machine.setGcStressMode((flags & 2) != 0);

    try {
        std::ignore = machine.interpret(compilation.script);
    } catch (const vm::VirtualMachineException&) {
        // A runtime error of the program, or a limit.
    }

    return 0;
}
