// libFuzzer target (T91, preset linux-clang-fuzz): the parts of the standard library that read a text from outside (JSON,
// regular expressions, dates, encodings, numbers, paths, command lines, templates). The first byte, a digit, chooses the
// part of library.iki, which checks what must hold for every text; the rest is the text. A text can be refused (a runtime
// error), never crash, raise a sanitizer report or fail an `assert` of library.iki.

#include <ikizama/core/common/bytes.h>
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

namespace {

const compiler::Compilation& program()
{
    static const auto compilation = [] {
        const std::string path = IKIZAMA_FUZZ_LIBRARY_PROGRAM;
        return compiler::compileProgram(
            path, path, compiler::FileModuleLoader().read(path).value_or(""), compiler::FileModuleLoader());
    }();
    return compilation;
}

} // namespace

extern "C" int LLVMFuzzerInitialize(int*, char***)
{
    if (!program().succeeded()) {
        std::cerr << IKIZAMA_FUZZ_LIBRARY_PROGRAM << " does not compile\n";
        std::abort();
    }

    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size)
{
    if (size == 0) {
        return -1;
    }

    const std::string part(1, static_cast<char>(data[0]));
    const std::string text(reinterpret_cast<const char*>(data) + 1, size - 1);

    // The strings of a program are always well formed.
    if (common::invalidUtf8(part) || common::invalidUtf8(text)) {
        return -1;
    }

    const auto line = text.find('\n');
    std::ostringstream out;
    vm::VirtualMachine machine(out);
    machine.setStepLimit(2000000);
    machine.setMemoryLimit(64 * 1024 * 1024);
    machine.setArguments(
        {part, text.substr(0, line), line == std::string::npos ? std::string() : text.substr(line + 1), text});

    try {
        std::ignore = machine.interpret(program().script);
    } catch (const vm::VirtualMachineException& error) {
        if (error.code() == "E0527") {
            std::cerr << "library.iki: " << error.what() << "\n";
            std::abort();
        }
    }

    return 0;
}
