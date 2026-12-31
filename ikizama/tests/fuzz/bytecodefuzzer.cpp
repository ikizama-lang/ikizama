// libFuzzer target (preset linux-clang-fuzz): any .ikb file is refused by BytecodeReader (BytecodeFormatException) or
// runs to a clean end (with limits of steps, calls and memory): the verifier lets through only code that the VM runs
// safely (T19). The header gets the size and the checksum of the payload, otherwise the checksum would refuse almost
// every mutation.

#include <ikizama/core/common/bytecode.h>
#include <ikizama/core/stdlib/stdlib.h>
#include <ikizama/core/vm/linker.h>
#include <ikizama/core/vm/virtualmachine.h>
#include <ikizama/core/vm/virtualmachineexception.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <sstream>
#include <vector>

using namespace ::ikizama::core;

namespace {

constexpr std::size_t HEADER_SIZE = 20;

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size)
{
    std::vector<std::byte> file(size);

    if (size > 0) {
        std::memcpy(file.data(), data, size);
    }

    if (size >= HEADER_SIZE) {
        const auto payload = static_cast<std::uint32_t>(size - HEADER_SIZE);
        std::memcpy(file.data() + 12, &payload, sizeof(payload));
        const auto checksum = common::crc32(std::span(file).subspan(HEADER_SIZE));
        std::memcpy(file.data() + 16, &checksum, sizeof(checksum));
    }

    common::BytecodeReader::Program program;

    try {
        program = common::BytecodeReader(&stdlib::standardLibrary()).read(file);
    } catch (const common::BytecodeFormatException&) {
        return 0;
    }

    std::ostringstream out;
    vm::VirtualMachine machine(out);
    machine.setStepLimit(10000);
    machine.setMaxCallDepth(200);
    machine.setMemoryLimit(16 * 1024 * 1024);
    // The time is virtual: a changed duration would make `time::sleep` wait for real.
    machine.setDeterministic(common::DeterministicOptions{});

    try {
        std::ignore = machine.interpret(program.script);
    } catch (const vm::VirtualMachineException&) {
        // A runtime error of the program, or a limit.
    } catch (const vm::VirtualMachineCorruptedBinaryException&) {
        // A check of the VM that the verifier cannot do (the type of a value at run time).
    } catch (const vm::LinkError&) {
        // A program that imports compiled libraries (T28): none is given (E0600).
    }

    return 0;
}
