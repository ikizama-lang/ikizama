#pragma once

// What the parts of the embedding library share (not installed).

#include <ikizama/embed.h>

#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/core/vm/virtualmachineexception.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <streambuf>
#include <vector>

namespace ikizama {
namespace embed {

struct Vm::State
{
    explicit State(Options settings);

    [[nodiscard]] const NativeRegistry& natives() const
    {
        return options.natives ? *options.natives : ::ikizama::core::stdlib::standardLibrary();
    }

    Options options;
    std::unique_ptr<std::streambuf> buffer;
    std::unique_ptr<std::ostream> stream;
    // T44b: Options::onErrorOutput.
    std::unique_ptr<std::streambuf> errorBuffer;
    std::unique_ptr<std::ostream> errorStream;
    // Declared last: destroyed first (its objects refer to nothing else of the state).
    std::unique_ptr<::ikizama::core::vm::VirtualMachine> machine;
    std::optional<Program> program;
    bool ran = false;
    // U10: the top-level code of the program is running: a function of the host it called (an event loop such as
    // `ui::run()`) may call back into the program (Vm::invoke(), call(), get(), ...).
    bool running = false;
    // T53b: the number of reload()s (a debugger resolves its breakpoints again after one).
    std::uint64_t reloads = 0;
};

namespace detail {

// The errors of a failed compilation, as a value.
Error compileError(const ::ikizama::core::compiler::Compilation& compilation);

// A runtime error as a value, rendered with the sources of the program when they are known.
Error runtimeError(const ::ikizama::core::vm::VirtualMachineException& e,
                   const std::vector<::ikizama::core::common::SourceFile>& sources,
                   const ::ikizama::core::vm::VirtualMachine& machine);

} // namespace detail
} // namespace embed
} // namespace ikizama
