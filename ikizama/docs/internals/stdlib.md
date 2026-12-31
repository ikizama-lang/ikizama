# The standard library (`src/core/stdlib`)

Notes for who works on the native modules: how it is made and what a change must not forget. The tasks (`Txx`, `Uxx`)
are those of the plans in `docs/`.

## The files

Beside the files that the notes below name. A class is divided in files by what its members do (T92); what those files
share is in an internal header.

- `calendar.cpp`: the calendar, the time zones, the instants.
- `timetext.cpp`: the texts of its values, written and read: ISO 8601, the patterns, the styles of the languages
  (ICU).
- `timevalues.h`: The values of the module `time`: the days of the calendar, the time zones, the instants, and their
  texts.

## Notes

- `src/core/stdlib` — the native standard library (T27, catalog in [docs/stdlib.md](../stdlib.md)): `bytes`
  (T65), `io`, `math` (with the class `math::Random`, T44a), `strings`, `time`, `utf8`.
- T44b: `io` is the console only (stdout, stderr through `NativeContext::err()`, stdin through `in()`), `fs` (files
  and folders, host class `fs::File`; checks the permissions of T69 with `require()`; errors E0521/E0522 as values,
  E0520 misuse), `os` (`args()` from `NativeContext::arguments()`, `env`, `exit` throws `ProgramExit` → the
  non-catchable runtime error E0519 with `VirtualMachineException::exitCode()`: the tools exit with it, embed
  `Error::Kind::Exit`, the debugger does not stop), `path` (text only, `platform::WINDOWS_PATHS`; T82: the patterns of
  `path::matches`/`fs::glob` in `pathpattern.cpp`; what walks a folder never enters a link), `debug` (T44h: `inspect`,
  `trace`; the text of every value, printed or inspected, is written by `VirtualMachine::inspect()`: strings inside a
  value as literals, `...` for cycles, the objects being written in `m_printing`, which are GC roots; the containers
  of printable values are `printable`, but the heaps; `NativeContext::callFunction()`, used by `time::measure` and
  `Regex.replace`, which refuses a result that is not of the type given (a corrupted `.ikb`); code
  of the VM that calls itself as deep as the data go calls `checkNativeStack()`: E0502 when the C++ stack is about to
  end), `encoding`/`hash` (base64, hex, crc32, sha256; E0524), T44d: `json` (the host class `json::Value`, nodes
  shared by reference; `parse` E0525, `stringify`, `of`; `#[derive(json)]` in `compilerjson.cpp`: `toJson()` and the
  static `fromJson()` whose bodies call the hidden natives `json::$encode`/`$decode` with a description of the field
  types written by `describeJson()`, E0526; `NativeContext::makeMap`/`makeEnumValue`/ `makeObject`; names `$...` of a
  native module, or static ones of a host class, are not declared; T82: a host class with the static `$fromJson(text)`
  is a text in JSON: `time::Date`, `DateTime`, `Duration`, `uuid::Uuid`), T44g: `time.cpp`: `time::Date`, `DateTime`,
  `Duration`, immutable host classes with their operators (`subtractRight` on `Duration` for `t - duration`); the
  calendar is ours (years 1–9999), ICU gives the zones and the texts of the languages; what asks the time goes through
  `currentTimestamp()`, the zone of the computer through `localZone()`; E0529, T83: `uuid.cpp`: `uuid::Uuid` and the
  versions 1, 3–7 (the bits in `common/uuid.h`, which takes the time and the random numbers; `sha1.h`, `md5.h`, T82:
  `sha512.h`); the clock is `systemTime()` of `support.h`, the random numbers that nobody can guess
  `platform::randomBytes()`, the generator of `math::Random` is in `random.h`; E0530, T44: `regex.cpp`: `regex::Regex`
  and `regex::Match` over `common/regex.h` (ICU: `Regex::compile()` with the place of a mistake, `RegexSearch`,
  `RegexReplacement`), a `NativeParameter::regex` is checked by the compiler (`ExpressionAnalyzer::checkRegex()`,
  E0352); a native that can work for long without calling the program calls `NativeContext::countSteps()` (step limit,
  `interrupt()`; also `time::sleep`, T82); E0531, E0532, `test` (T44f: `test::snapshot`/`fail`, through
  `NativeContext::snapshots()`, the interface `common/snapshots.h` with `lineDifference()`), `args`
  (`args::Parser`/`args::Arguments`, E0523, `parseOrExit`); program arguments: `ikizama prog.ikb a b`, `ikizama-dev
  run prog.iki -- a b`, DAP `launch` `args`, `Options::arguments`/`input`/`errorOutput` (one file per module, helpers
  in `src/support.h`, the table of modules in `stdlib.cpp`), added to a `NativeRegistry` (`standardLibrary()`, the
  default of `compileProgram()` and of the `.ikb` readers). `import io;` imports a library (else a compiled library
  `io.ikl`, T28: `CompilationOptions::libraries`; its names are `Symbol::external`, upvalues of the script), `use
  io::println;` gives a short name (there is no `print` statement). A new library function goes in the file of its
  module and `docs/stdlib.md`.
