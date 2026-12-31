# The virtual machine (`src/core/vm`)

Notes for who works on the loop, the heap and the profilers: how it is made and what a change must not forget. The
tasks (`Txx`, `Uxx`) are those of the plans in `docs/`.

## The files

Beside the files that the notes below name. A class is divided in files by what its members do (T92); what those files
share is in an internal header. `virtualmachine.cpp` keeps the loop and the functions of its fast paths; the files of
the operations that it calls have its options of GCC too (CMakeLists.txt).

- `arithmetic.h`: The operators on ints, reals and bools for the hot instructions of the loop (T38, T39:
  virtualmachine.cpp), and the numbers written in one store.
- `containers.cpp`: the operations of the containers (T35, T44e).
- `debugging.cpp`: what the debugger asks (T53), the code replaced while it runs (T53b).
- `errors.cpp`: the errors (T42): raised, caught, made into values; the stack trace.
- `execution.cpp`: a program run, the calls (of the program, of the native functions, of the host), the limits, the
  roots of the collector.
- `generators.cpp`: the generators (T43).
- `nativevalues.cpp`: what the native functions ask (NativeContext): the values that they make, the calls of the
  methods.
- `runtimetypes.cpp`: the types of the values at run time (T32, T32b, T35b), the enums and their variants.
- `stackprofile.cpp`: the profiles of the time (T93) and of the memory (T94).
- `texts.cpp`: the values as texts, and the texts put together.
- `values.cpp`: the values compared, ordered and hashed, the entries of the maps, the methods of the classes that do
  so (T34c, T34d).
- `vmsupport.h`: What the files of the virtual machine share (T92).

## Notes

- `src/core/vm` — `VirtualMachine` and `Heap` (objects allocated at run time; T47: incremental tri-color GC, phases
  Idle/Propagate/Sweep in `heap.h`, steps paced by the bytes allocated (`Heap::shouldStep()` in `collectIfNeeded()`),
  an atomic phase that marks the roots again, an in-place incremental sweep (`GarbageObjectsList::sweepSome()`;
  iterate the objects only after `finishSweep()`); **every write of a reference into a heap object is followed by
  `m_heap.barrier(object)`** before anything can allocate (fields, items, upvalues, generators; `mapSet()` has it; a
  traced host handle shades its value itself); a `MapObject` (T88) keeps a hole for each entry removed, closed by
  `entries()`: a position given by `mapFind()` is read with `found()`, the size is `size()`, the collector goes over
  `slots()`; `checkColors()` runs at each step of the stress mode in Debug; the growth of containers is counted with
  `Heap::grew()`; the roots are listed in `VirtualMachine::markRoots()`; T42: the handlers of `TryBegin` in
  `m_handlers`, a caught runtime error unwinds in `catchError()` and becomes an `ErrorObject`,
  `VirtualMachineException::isCatchable()`; T43: a `GeneratorObject`, kinds `Frame`/`Map`/`Filter`/`Take`/... (T82:
  `Native`, made by `NativeContext::makeGenerator()` from a C++ function that gives the next value), keeps the slots,
  ip, handlers and the upvalues of its frame, parked in it while it waits (`Upvalue::park()`); it is resumed by
  pushing its frame with the instruction that asked as the return address and no call size, so that instruction runs
  again after `Yield`/`Return` (`GeneratorStep`); `abandonFrames()` ends the generators of the frames an error drops);
  `linker.h` (T28, [docs/libraries.md](../libraries.md)): `link()` finds the compiled libraries of a program
  and binds its imported names to their variables (checked by name and type); `interpret(LinkedProgram)` runs each
  library once and keeps its top-level variables.
- The environment variable `IKIZAMA_GC_STRESS=1` runs every program, also of the tools and of the GUI, with a GC step
  after every allocation (`=full`: a whole collection; `tests/programs` runs both, variants `_gcstress` and `_gcfull`;
  with ASan nothing is recycled by the pool, so that a missing root is a use after free).
- T91: **whatever C++ code keeps in a local while the program's code may run is a root**: in the VM `Held` (values)
  and `HeldByNative` (the scope of a native call), in a native `NativeContext::hold()`; the program's code can remove
  it from its container meanwhile. The host instances with a trace function are traced again in the atomic phase
  (`Heap::m_hosts`): what the function lists can move without a barrier.
- The code of a chunk is aligned to the lines of the cache (`CodeBytes`): else the times of a loop depended on where
  its bytes were.
- T38: `dispatch()` is threaded (every handler jumps to the next, `DISPATCH()`/`NEXT()`; a `switch` per handler on
  MSVC) and keeps `ip`, the top of the stack `sp`, the frame `base` and the constants in locals: `SYNC()` writes them
  back before anything that reads the VM's state (a helper, a runtime error, a collection), `RELOAD()` after anything
  that changes it; operands read in place (`IKIZAMA_OPERAND`, `opmapper.h`); the stack is a `ValueStack`
  (`valuestack.h`: unchecked pushes in the loop, each frame reserved for `Function::maxStackHeight()`, computed by the
  verifier; `interpret()` verifies the code it gets unverified); `Constant` is trivially copyable; `Binary`/`Unary`
  have a fast path for ints and reals; frames hold a raw `const Function*`.
- T40: an interpolated string is one `Concat n` instruction (one allocation; `constantoperation::appendText()`, shared
  with `+`); an `Instance` keeps its fields after it in one block (`Instance::create()`, `Heap::adopt()`);
  `IkiObjectPool` recycles blocks by multiples of 8 bytes; the sweep makes the survivors white again (no pass before
  marking); `CallFrame`s are written in place (a frame copied whole stalled store forwarding).
- T39: typed instructions chosen by the compiler from the annotations (`BinaryInt`/`BinaryReal` and their
  `...Constant` forms, `UnaryInt`/`UnaryReal`, the compare-and-jump `JumpIfNotInt`/`JumpIfNotReal` of a condition:
  `Compiler::compileCondition()`), `LocalVariableStore`/`IncrementLocal` for an assignment used as a statement
  (`compileDiscarded()`), `ForRange` for a `for` over `range`, `Generator ForNext` for a `for` over a generator; they
  never dereference their operands (a corrupted `.ikb` gives wrong numbers, not a crash), overflow and division by
  zero fall back to the general path (same errors); numbers are written with one 16-byte store
  (`platform::storeWords`, `setInt`/`setReal`): values written piecewise and read whole stall store forwarding.
- Natives: `Int`/`Real` arguments unchecked, the others by a cheap check.
- T53: `debughooks.h` (`DebugHooks`: `onStatement`, `onError` before the error unwinds, `onReturn` before the frame of
  a function goes: the debugger stops there a step that leaves a function, with `(return value)` in its `Locals`),
  `setDebugHooks()`.
- T53b: `replaceCode()` (`Function::exchangeCode()`: the old chunk moves, buffers and all, into a copy kept in
  `m_retired`, which the frames and the started generators (`GeneratorObject::code`) go on running; `takePositions()`
  when only the positions moved), `restartFrame()` (only from a hook, frames of the innermost run, `m_runStopDepth`;
  the hooks see `m_frameRestarted`; the debug loop takes the marks again when `m_codeGeneration` changes);
  `dispatch<bool Debug>`: `run()` picks the instance with the hooks only while hooks are set (and not inside a hook:
  an evaluation runs without them), its `DISPATCH()` checks the marks of the statements of the function
  (`statementMarks()`, from its debug information); `debugFrames()`, `debugSlot()`, `debugUpvalue()`, `programBase()`,
  `debugCall()` for the debugger.
- With GCC `virtualmachine.cpp` is compiled with `-fno-crossjumping -fno-tree-tail-merge` (the handlers keep their own
  indirect jump; merged, the bare loops lost 12%), its functions and jump targets aligned (T93: else a change
  elsewhere moves them, ±8%) and `countStep()` is always inlined: compare by `cycles:u` after changing the loop.
- **An error that crosses the C++ code that calls itself is never thrown again inside the `catch`** (`run()`, `call()`,
  `callNative()`, the generators): `keepFailure()` in it, `throwFailure()` after it. With MSVC the stack is free only at the
  end of the `catch`: a `throw;` at each level ended the process with a stack overflow on the way out of E0502. What is
  thrown again can be a copy, so the address of an exception says nothing (`VirtualMachineException::isReported()`).
- T93: the profiler of the time ([docs/tools.md](../tools.md), "The profile of the time"): `startProfile()`/
  `stopProfile()` (also of `embed::Vm`), the data in `profile.h` (`Profile`: the tree of the calls; `summarize()`,
  `profileText()`, `cpuProfile()`, whose member `ikizama` is the JSON summary), the recorder in `src/profiler.h` (a
  thread that says when a sample is due, woken by `platform::waitUntil()`: the clock of Windows ticks every 16 ms). The loop has three instances, `dispatch<Loop::Ordinary|Debug|Profile>`: in
  the last one the table of the handlers is read at each instruction, and the thread swaps it with one that sends
  every instruction to `do_profileSample` (MSVC: a test). A run called by the application takes a sample only at each
  interval of the program's own time (`Profiler::enter()`/`leave()`, U37: thousands of short calls in a frame). Native
  functions and collector steps are in a `ProfileScope`; **a native function that only waits is declared with
  `NativeModule::waits(name)`** (its time is kept apart), a container operation whose time grows with the container
  has its name in `containerName()` (`profiler.cpp`).
- T94: the profiler of the memory ([docs/tools.md](../tools.md), "The profile of the memory"):
  `Profile::memory` (`MemoryProfile`: the samples, one every `ProfileOptions::memoryInterval` bytes on average, with
  the node of the tree of the calls, the type and when they were freed; the points of the memory in the time),
  `summarizeMemory()`, `heapProfile()`, `progressLine()` (a program that runs: `ProfileOptions::onProgress`). The heap
  tells the profiler through `HeapWatch` (`heap.h`): the sample is due inside `shouldStep()` (one test for both,
  nothing when off), the growth of a container gives it to `Heap::grew(bytes, container)`, an object sampled is
  `m_watched`; its `freed` is the end of the sweep, when the heap counts it. `VirtualMachine::memoryByType()` counts
  the objects in use.
