#!/usr/bin/env python3
"""The bytecode of a platform run on the others (the CI, with the tools of the packages).

    python3 tools/crossplatform.py make --tools <bin> <folder>
    python3 tools/crossplatform.py run --tools <bin> <folder> [--jobs <n>]
    python3 tools/crossplatform.py self-test --tools <bin> <folder>

make, on one platform: copies into the folder the programs of ikizama/tests/programs, the examples of the language and
those of the GUI, compiles them with the `ikizamac` of <bin> and runs them with its `ikizama` (the GUI with `ikizama-gui`,
without a screen). The folder keeps the sources, the compiled files and, in expected.json, what every compilation and every
run wrote and its exit code.

run, on another platform: needs only the folder and the tools of that platform.
  1. It runs the compiled files of the folder: the output, the errors and the exit code must be the same.
  2. It compiles the same sources: the files must have the same bytes, the diagnostics must be the same. So what this
     platform compiles runs on the first one too, without going back there.
The libraries that the tools carry (controls.ikl) must have the same bytes too.

self-test, where the folder was made: changes by hand, in a copy, an output, a compiled file and a diagnostic, and checks
that `run` finds exactly those.

The programs run with --deterministic and without permissions, as in their tests; those of the GUI, in virtual time, may
read and write files. What still depends on the system is in EXCEPTIONS, with the reason. Exit code: 0 all the same, 1 something differs, 2 wrong use.
"""

import argparse
import concurrent.futures
import difflib
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TIMEOUT = 300

# The frames after which the tree of an application is taken. Kakeibo reads its ledger in parts as long as the real clock
# says, a hundredth of it at least for each frame: its tree is the same once all is read and the animations have ended.
FRAMES = 30
MORE_FRAMES = {"gui/kakeibo/kakeibo.ikui": 600}

# Program: why its run is not compared (it is compiled and compared all the same).
EXCEPTIONS = {
}

# The natives of these programs are in the C++ of the tests or of an example: the plain tools cannot compile them.
NEED_NATIVES = ("programs/components/", "gui/embedding/")

# Source, name, version and compiled file of the libraries, compiled before the programs.
LIBRARIES = [
    ("examples/library/geometry/geometry.iki", "geometry", "1.0.0", "examples/library/geometry.ikl"),
    ("libraries/v1/geo.iki", "geo", "1.0.0", "libraries/v1/geo.ikl"),
]

# The folders of the repository in the folder made.
SOURCES = {
    "programs": "ikizama/tests/programs",
    "examples": "ikizama/examples",
    "libraries": "ikizama/tests/e2e/libraries",
    "gui": "gui/examples",
}

LIBRARY_PATHS = {
    "libraries/app.iki": ["v1"],
}


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def tool(tools, name):
    path = tools / (name + (".exe" if os.name == "nt" else ""))

    if not path.is_file():
        sys.exit(f"crossplatform: {path} is missing")

    return str(path)


def environment(temporary):
    variables = {name: value for name, value in os.environ.items() if not name.startswith("IKIZAMA_")}
    variables.update(TMPDIR=str(temporary), TEMP=str(temporary), TMP=str(temporary))
    return variables


def without_paths(text, places):
    """The folders of this run, which a message can name, become `<folder>` and `<tools>`."""
    for name, path in places.items():
        for written in (path.as_posix(), str(path)):
            text = text.replace(written, f"<{name}>")

    return text


def execute(command, folder, places):
    """What the command writes and its exit code: byte for byte (surrogateescape for what is not UTF-8), but the paths."""
    with tempfile.TemporaryDirectory() as temporary:
        try:
            done = subprocess.run(command, cwd=folder, env=environment(temporary), stdin=subprocess.DEVNULL,
                                  capture_output=True, timeout=TIMEOUT)
        except subprocess.TimeoutExpired:
            return {"exit": "timeout", "stdout": "", "stderr": ""}

    def text(written):
        # On Windows the standard output ends its lines with `\r\n`, as every program there.
        written = written.replace(b"\r\n", b"\n") if os.name == "nt" else written
        return without_paths(written.decode("utf-8", "surrogateescape"), places)

    return {"exit": done.returncode, "stdout": text(done.stdout), "stderr": text(done.stderr)}


def places_of(tools, folder):
    return {"folder": folder, "tools": tools.parent}


def discover(folder):
    """The programs of the folder: the same test cases as programtests.cpp, the examples with a main file."""
    names = []

    for path in sorted((folder / "programs").rglob("*.ik*")):
        name = path.relative_to(folder).as_posix()

        if path.suffix in (".iki", ".ikui") and ("/modules/" not in name or path.name == "main.iki"):
            names.append(name)

    names += [path.relative_to(folder).as_posix() for path in sorted((folder / "examples").glob("*.iki"))]
    names += ["examples/shop/main.iki", "examples/library/main.iki", "libraries/app.iki"]
    names += [path.relative_to(folder).as_posix() for path in sorted((folder / "gui").glob("*.ik*"))]
    names += ["gui/editor/editor.ikui", "gui/kakeibo/kakeibo.ikui", "gui/embedding/dashboard.ikui"]
    return names


def compile_flags(path):
    source = path.read_bytes().decode("utf-8", "surrogateescape")
    return " ".join(re.findall(r"^\s*//\s*compile-flags:\s*(.*?)\s*$", source, re.MULTILINE)).split()


def compiled_name(name):
    """With the whole name of the source: counter.iki and counter.ikui are two programs."""
    return name + ".ikb"


def compile_library(tools, folder, library):
    source, name, version, output = library
    return execute([tool(tools, "ikizamac"), "--color", "never", "--lib", name, "--lib-version", version, "-o", output,
                    source], folder, places_of(tools, folder))


def compile_program(tools, folder, program):
    source = Path(program["name"])
    paths = [word for path in program["libraries"] for word in ("--lib-path", path)]
    return execute([tool(tools, "ikizamac"), "--color", "never", *program["flags"], *paths, "-o",
                    compiled_name(source.name), source.name], folder / source.parent, places_of(tools, folder))


def run_program(tools, folder, program):
    compiled = Path(compiled_name(program["name"]))
    paths = [word for path in program["libraries"] for word in ("--lib-path", path)]

    if program["name"].startswith("gui/"):
        frames = str(MORE_FRAMES.get(program["name"], FRAMES))
        command = [tool(tools, "ikizama-gui"), "--headless", "--frames", frames, "--dump-tree", "--error-window", "never",
                   "--allow-read", "--allow-write"]
    else:
        command = [tool(tools, "ikizama"), "--color", "never", "--deterministic"]

    return execute([*command, *paths, compiled.name], folder / compiled.parent,
                   places_of(tools, folder))


def in_parallel(jobs, function, items):
    with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
        return list(pool.map(function, items))


def tool_libraries(tools):
    folder = tools.parent / "lib" / "ikizama"
    return {path.name: sha256(path) for path in sorted(folder.glob("*.ikl"))}


def copy_sources(source, target, compiled):
    """Without the compiled files, unless asked: a compilation must write its own."""
    ignored = None if compiled else shutil.ignore_patterns("*.ikb", "*.ikl")
    shutil.copytree(source, target, ignore=ignored, dirs_exist_ok=True)


def make(tools, folder, jobs):
    if folder.exists() and any(folder.iterdir()):
        sys.exit(f"crossplatform: {folder} is not empty")

    for name, source in SOURCES.items():
        copy_sources(ROOT / source, folder / name, compiled=False)

    libraries = []

    for library in LIBRARIES:
        result = compile_library(tools, folder, library)

        if result["exit"] != 0:
            sys.exit(f"crossplatform: {library[0]} does not compile\n{result['stderr']}")

        libraries.append({"library": library, "compile": result, "sha256": sha256(folder / library[3])})

    programs, natives = [], []

    for name in discover(folder):
        if name.startswith(NEED_NATIVES):
            natives.append(name)
        else:
            programs.append({"name": name, "flags": compile_flags(folder / name),
                             "libraries": LIBRARY_PATHS.get(name, [])})

    for program, result in zip(programs, in_parallel(jobs, lambda p: compile_program(tools, folder, p), programs)):
        compiled = folder / compiled_name(program["name"])
        program["compile"] = result
        program["sha256"] = sha256(compiled) if result["exit"] == 0 else None

    runnable = [program for program in programs if program["sha256"]]

    # In a copy: what the programs write does not stay in the folder.
    with tempfile.TemporaryDirectory() as temporary:
        place = Path(temporary).resolve() / "run"
        copy_sources(folder, place, compiled=True)
        results = in_parallel(jobs, lambda p: run_program(tools, place, p), runnable)

    for program, result in zip(runnable, results):
        program["run"] = result

    expected = {"programs": programs, "libraries": libraries, "natives": natives, "tools": tool_libraries(tools)}
    write_expected(folder, expected)
    describe(expected)
    return 0


def describe(expected):
    programs = expected["programs"]
    runnable = [program for program in programs if program["sha256"]]
    silent = [program for program in runnable if not program["run"]["stdout"] and not program["run"]["stderr"]]
    gui = [program for program in runnable if program["name"].startswith("gui/")]
    print(f"{len(programs)} programs compiled: {len(runnable)} run ({len(gui)} of the GUI), "
          f"{len(programs) - len(runnable)} have errors on purpose (their diagnostics are compared)")
    print(f"{len(silent)} of those that run write nothing: only their exit code is compared")
    print(f"{len(expected['natives'])} not compiled, they need natives written in C++: "
          f"{', '.join(sorted({name.rsplit('/', 1)[0] for name in expected['natives']}))}")

    for name, reason in EXCEPTIONS.items():
        print(f"run not compared: {name}: {reason}")


def differences(expected, actual):
    found = []

    if expected["exit"] != actual["exit"]:
        found.append(f"  exit code {actual['exit']}, expected {expected['exit']}")

    for stream in ("stdout", "stderr"):
        if expected[stream] != actual[stream]:
            lines = difflib.unified_diff(expected[stream].splitlines(True), actual[stream].splitlines(True),
                                         f"{stream} expected", f"{stream} here", n=1)
            found += [f"  {line.rstrip(chr(10))!a}" for line in list(lines)[:30]]

    return found


def read_expected(folder):
    return json.loads((folder / "expected.json").read_text(encoding="utf-8"))


def write_expected(folder, expected):
    (folder / "expected.json").write_text(json.dumps(expected, indent=1), encoding="utf-8", newline="\n")


def run(tools, folder, jobs):
    return 1 if compare(tools, folder, jobs) else 0


def self_test(tools, folder, jobs):
    with tempfile.TemporaryDirectory() as temporary:
        changed = Path(temporary) / "changed"
        copy_sources(folder, changed, compiled=True)
        expected = read_expected(changed)
        programs = {program["name"]: program for program in expected["programs"]}
        programs["examples/hello.iki"]["run"]["stdout"] += "changed"
        programs["examples/basics.iki"]["sha256"] = "0" * 64
        broken = next(program for program in expected["programs"] if not program["sha256"])
        broken["compile"]["stderr"] += "changed"
        write_expected(changed, expected)
        found = compare(tools, changed, jobs)

    wanted = {"run of examples/hello.iki", "compilation of examples/basics.iki", f"compilation of {broken['name']}"}
    print("self-test: " + ("the changes are found" if set(found) == wanted else f"found {found}, not {sorted(wanted)}"))
    return 0 if set(found) == wanted else 1


def compare(tools, folder, jobs):
    """What differs here from the folder, also printed."""
    expected = read_expected(folder)
    programs = expected["programs"]
    runnable = [program for program in programs if program["sha256"]]
    problems = []

    def report(what, lines):
        problems.append(what)
        print("\n".join([f"DIFFERENT {what}", *lines]))

    for name, digest in expected["tools"].items():
        if tool_libraries(tools).get(name) != digest:
            report(f"{name}, the library of the tools", ["  not the same bytes"])

    with tempfile.TemporaryDirectory() as temporary:
        place = Path(temporary).resolve() / "run"
        here = Path(temporary).resolve() / "compile"
        copy_sources(folder, place, compiled=True)
        copy_sources(folder, here, compiled=False)

        for program, result in zip(runnable, in_parallel(jobs, lambda p: run_program(tools, place, p), runnable)):
            lines = differences(program["run"], result)

            if lines and program["name"] not in EXCEPTIONS:
                report(f"run of {program['name']}", lines)

        for library in expected["libraries"]:
            lines = differences(library["compile"], compile_library(tools, here, library["library"]))
            output = here / library["library"][3]

            if not output.is_file() or sha256(output) != library["sha256"]:
                lines.append("  not the same bytes")

            if lines:
                report(f"compilation of {library['library'][0]}", lines)

        for program, result in zip(programs, in_parallel(jobs, lambda p: compile_program(tools, here, p), programs)):
            lines = differences(program["compile"], result)
            output = here / compiled_name(program["name"])

            if program["sha256"] and (not output.is_file() or sha256(output) != program["sha256"]):
                lines.append("  not the same bytes")

            if lines:
                report(f"compilation of {program['name']}", lines)

    describe(expected)
    print(f"{len(problems)} differences" if problems else "the same everywhere")
    return problems


def main():
    parser = argparse.ArgumentParser(description="The bytecode of a platform run on the others.")
    parser.add_argument("command", choices=["make", "run", "self-test"])
    parser.add_argument("folder", type=Path)
    parser.add_argument("--tools", type=Path, required=True, help="the folder bin of the tools")
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 2)
    options = parser.parse_args()
    sys.stdout.reconfigure(encoding="utf-8", errors="backslashreplace")
    command = {"make": make, "run": run, "self-test": self_test}[options.command]
    return command(options.tools.resolve(), options.folder.resolve(), options.jobs)


if __name__ == "__main__":
    sys.exit(main())
