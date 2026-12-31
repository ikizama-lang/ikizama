# Fuzzers

[libFuzzer](https://llvm.org/docs/LibFuzzer.html) targets, built with Clang by the preset `linux-clang-fuzz`
(`-DIKIZAMA_BUILD_FUZZERS=ON`, with ASan and UBSan):

| Target | Input | Must never |
|---|---|---|
| `compilerfuzzer` | the text of a program (a first byte below 8 chooses the options: bit 0 the semantic model of the tools, bit 1 the GC in stress mode, bit 2 a file of components) | crash, raise a sanitizer report, give an internal compiler error; a program that compiles runs to a clean end |
| `bytecodefuzzer` | a `.ikb` file (the header gets the size and the checksum of the payload) | crash, raise a sanitizer report; a file is refused by `BytecodeReader` or runs to a clean end |
| `libraryfuzzer` | a digit, the part of [library.iki](library.iki), and a text (JSON, a regular expression and a text, a date, an encoding, a path, a command line, a template) | crash, raise a sanitizer report, fail an `assert` of `library.iki` (what must hold for every text) |
| `projectfuzzer` | the text of a `project.iki` | crash, raise a sanitizer report |
| `messagesfuzzer` | `lsp`, `dap` or `mcp`, then the lines of a session of `tests/lsp`, `tests/dap` or `tests/mcp`; its mutator moves the lines and changes their values | crash, raise a sanitizer report, answer with an internal error |

The programs run with limits of steps, calls and memory, so a program that never ends is not a failure.

## Build and run

```sh
cmake --preset linux-clang-fuzz
cmake --build --preset linux-clang-fuzz --target ikizama-fuzzers ikizama-fuzz-corpus
cd out/build/linux-clang-fuzz/ikizama/tests/fuzz
mkdir -p found/compiler found/bytecode found/library found/project found/messages
./compilerfuzzer -dict=<repository>/ikizama/tests/fuzz/ikizama.dict -max_total_time=600 found/compiler corpus/compiler
./bytecodefuzzer -max_total_time=600 found/bytecode corpus/bytecode    # and the others in the same way
```

`corpus/` holds the seeds (target `ikizama-fuzz-corpus`): the programs of `tests/programs` and `examples`, their `.ikb` files, the
project files and the sessions of the tests, a text for each part of `library.iki`. The fuzzers write what they learn into
the first directory (`found/`) and a failing input into `crash-<hash>` (`-artifact_prefix=` to choose where); run it again with `./compilerfuzzer crash-<hash>`. A bug found
this way becomes a test: a program in `tests/programs`, a case of `tests/core/vm/bytecoderobustnesstests.cpp`, a
session of the tools.

CTest (`ctest --preset linux-clang-fuzz -R '^fuzz_'`) only runs the seeds once; the CI runs each fuzzer for a few minutes.
