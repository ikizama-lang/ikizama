# The common library (`src/core/common`)

Notes for who works on the types, the values, the bytecode and its files: how it is made and what a change must not
forget. The tasks (`Txx`, `Uxx`) are those of the plans in `docs/`.

## The files

Beside the files that the notes below name. A class is divided in files by what its members do (T92); what those files
share is in an internal header.

- `bytecodelayout.h`: What the writer and the reader of the bytecode files share (docs/bytecode-format.md).
- `bytecodewriter.cpp`: BytecodeWriter: a program or a library as the bytes of a `.ikb` or `.ikl` file.
- `containerobjects.h`: The containers as heap objects (T35): lists (also the heaps), tuples (also the variants of the
  enums with data), maps (also the sets), deques.
- `typerelations.cpp`: The relations between the types: what can be assigned to what, the types that a test tells
  apart (T32, T32b), the constraints that a type satisfies (T33).
- `typesignature.cpp`: The signatures of the types (`(int, string) -> bool`), read.

## Notes

- `src/core/common` — types, `Variant`/`Constant`, heap objects, `Chunk`, opcodes, instruction writers/mappers,
  disassembler, `Function`, native functions (`native.h`: `NativeFunction` with overloads, `NativeModule`,
  `NativeRegistry`, T27; constants of a module and `NativeContext::makeList()`, T44a; T78a: properties of the host
  classes, `NativeProperty`, whose getter/setter are native functions with `ofClass`/`member`/`accessor`, a base class
  `NativeClass::base()` with the redefinitions found by `implementationFor()` in `callNative()`, enums
  `NativeModule::addEnum()`/`NativeContext::makeEnum()`, attributes `NativeAttribute` with `AttributeTarget`; T78b:
  generic host classes, `NativeClass::typeParameters()`, `base(other, typeArguments)`, `ancestorTypes()`, the members
  typed with the type arguments of the instance by `findMember()`, the instances tagged like the script ones; T78c: a
  script class extending a host class is an `Instance` whose hidden first field `$host` (`HOST_FIELD`) holds the
  `HostInstance` made by `super.init(...)` (`NativeClass::baseConstructor()` → `NativeContext::constructBase()`: the
  constructor's `makeInstance()` returns the script instance), `ClassDescriptor::hostClass()`, `hostInstanceOf()`;
  `NativeClass::overridable()` methods are redirected to the script override by
  `VirtualMachine::redirectToOverride()`, their twin `NativeFunction::direct` serves `super.m()`, the host calls them
  by name with `NativeContext::callMethod()` / `Vm::callMethod()`; T80: `documentation` of the natives,
  `NativeModule::document()`/`NativeClass::document()`; U10: `PropertyMetadata` of a property for the tools (group,
  default, range, step, editor) with `NativeClass::metadata()`, and `NativeClass::children()`, the class of the
  children it takes; both in the declarations), `nativedeclarations.h` (T80: the declarations of native modules as
  JSON, `writeNativeDeclarations()`/ `readNativeDeclarations()`, read into a registry whose functions fail with E0516;
  written by the CMake function `ikizama_natives()` of `cmake/IkizamaNatives.cmake`, read by the tools through
  `driver::readNatives()`: `--natives`, `IKIZAMA_NATIVES`, `share/ikizama/natives`), `formatting.h` (T44a: the format
  specifications of the interpolated strings `$"{x:.2}"` and of `strings::format`, shared by the compiler, the
  `Format` instruction and the library), `.ikb`/`.ikl` format (`bytecode.h`, spec in
  [docs/bytecode-format.md](../bytecode-format.md)), `BytecodeVerifier` (`bytecodeverifier.h`, run by the
  reader: the VM runs only verified code and does not repeat its checks), compiled libraries (`library.h`, T28:
  `LibraryLoader`, `FileLibraryLoader` for the search path, `MemoryLibraryLoader`), `SourceFile`/`Span` (`source.h`:
  offsets in UTF-16 code units, columns in characters), `platform.h` (the only place for platform-specific APIs),
  `permissions.h` (T69: `Permissions`, what a program may access: read/write by folder with `..` and links resolved,
  env by name, net, run; `NativeFunction::permission` checked by `callNative()`, `NativeContext::require()` for a
  target, E0518; nothing granted by default: `--allow-*` of `ikizama`/`ikizama-dev run`, `Options::permissions`, the
  `permissions` of the DAP `launch`), `determinism.h` (T71: `Determinism`, the time, the random numbers and the UUIDs
  of a run with `--deterministic`, given by `NativeContext::determinism()`, `nullptr` in an ordinary run: **a native
  that asks the system for something that changes between two runs asks it first**; its time moves in
  `countLimitedStep()`; `deterministicoptions.h` is the light header with the options,
  `driver::DeterministicArguments` reads them).
- T53: `Function::DebugInfo` (an id `area`, `Point::length`, `outer/<lambda>`; the locals with slot, live range and
  type; the names of the upvalues; the statements with offset, line and span), written by the compiler
  (`recordStatement()` in `Compiler::compile(stmt)`, `m_openLocals`/`closeLocals()` when a scope ends,
  `m_functionIds`; a declared function is not a local), in the `.ikb` since 4.17 (left out by `--no-debug-info`),
  printed by `ikizama-dev disasm --debug-info`; `BytecodeVerifier::verifyFunction()` for a function compiled alone (an
  evaluation of the debugger); 4.18: the source root (`BytecodeWriter::Options::sourceRoot`, written by `ikizamac`
  relative to the output file, made absolute by `FileLibraryLoader`, carried by `LinkedProgram::Unit`): the debugger
  links the program itself (`Debugger::Impl::libraries()`) to resolve breakpoints in the sources of its libraries.

## A new opcode

- Adding an opcode requires touching: `opcode.h`, `opmapper.h` (+ `OP_CODE_SIZE`), `opwriter.h/.cpp`,
  `chunkdisassembler.cpp`, `virtualmachine.cpp` (GCC dispatch table **and** MSVC switch), `docs/bytecode-format.md`
  (instruction table; a new opcode raises the minor version of the format, a changed one the major),
  `bytecodeverifier.cpp` (operands and stack effect) and the reference `.ikb` files (`IKIZAMA_BLESS=1`),
  opcode/mapper/writer/disassembler tests.
