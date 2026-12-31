#pragma once

#include <ikizama/core/common/constant.h>

namespace ikizama {
namespace core {
namespace vm {

class VirtualMachine;
class VirtualMachineException;

// T53: what a debugger is told by the virtual machine it is attached to (VirtualMachine::setDebugHooks()). The hooks
// run on the thread of the VM, while the program waits: they can read its frames and values (debugFrames(), ...) and
// call functions of the program (call(), debugCall()); the hooks are not called again during those calls. Without
// hooks the VM runs its usual loop, which has no check for them: a debugger costs nothing when there is none.
class DebugHooks
{
public:
    virtual ~DebugHooks() = default;

    // Before the first instruction of a statement (Function::DebugInfo::statements) of the running function: the
    // debugger decides whether the program stops there (a breakpoint, a step, a pause).
    virtual void onStatement(VirtualMachine& vm) = 0;

    // A runtime error, before it unwinds the frames (they can be read): caught, when a `try` of the program will catch
    // it. Called once per error, also when it crosses a native function that the program called.
    virtual void onError(VirtualMachine& vm, const VirtualMachineException& error, bool caught) = 0;

    // A function called by the program or by the host returns `value`, before its frame is removed (it can be read, at
    // the Return instruction). Not for the script, nor for a generator that ends.
    virtual void onReturn(VirtualMachine& vm, const ::ikizama::core::common::Constant& value)
    {
        static_cast<void>(vm);
        static_cast<void>(value);
    }
};

} // namespace vm
} // namespace core
} // namespace ikizama
