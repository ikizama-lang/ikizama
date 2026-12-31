#!/usr/bin/env python3
"""Times the benchmarks in Ikizama and in other languages: the same algorithm in each, the same output checked.

The programs of the other languages are in this folder, `<name>.<extension>` (`<name>.luajit.lua` where LuaJIT needs its
own: it has only doubles and no bitwise operators). Each language runs only if its interpreter is installed; a missing
one is a column of dashes. The time of a run is the wall time of the process, so it includes starting the interpreter:
--long runs every benchmark about ten times longer (the same factor in every language), so that the start and the
warm-up of a JIT weigh little.

    python3 ikizama/benchmarks/languages/compare.py                    # every language found, the short series
    python3 ikizama/benchmarks/languages/compare.py --long --runs 3    # the long series (minutes: Python and Perl are slow)
    python3 ikizama/benchmarks/languages/compare.py --languages ikizama,lua5.4,luajit-joff loop calls

PHP runs without its configuration files (`php -n`): an extension such as Xdebug in the system configuration slows it
down several times; its JIT needs `opcache.file_update_protection=0`, because the programs are written to a
temporary folder just before they run and OPcache leaves alone files changed in the last two seconds. Only the Python standard library is used. See README.md.
"""

import argparse
import os
import re
import shutil
import statistics
import subprocess
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
BENCHMARKS = HERE.parent
ROOT = BENCHMARKS.parent.parent
EXE = ".exe" if os.name == "nt" else ""

# The factor of the long series: the arguments of the calls that print the results. loop_range only 4 times: with 10
# its sum passes 2^53 and JavaScript (doubles) prints another number; calls and trees grow by their depth.
LONG = {"5000000": "50000000", "4000000": "40000000", "3000000": "30000000", "2000000": "20000000",
        "1000000": "10000000", "500000": "5000000", "20000000": "200000000"}
LONG_SPECIAL = {"loop_range": {"20000000": "80000000"}, "calls": {"30": "35", "2000000": "20000000"},
                "trees": {"13": "16"}}
PRINTING = re.compile(r"\s*(print|echo|console\.log|printf|io::println)")

PHP = ["php", "-n", "-d", "extension=mbstring", "-d", "memory_limit=-1"]


def languages(ikizama):
    """name → (interpreter that must exist, command for a program file, extension of the program)."""
    def luajit_file(folder, name):
        own = folder / f"{name}.luajit.lua"
        return own if own.exists() else folder / f"{name}.lua"
    return {
        "ikizama": (None, lambda folder, name: [ikizama, folder / f"{name}.ikb"]),
        "python": ("python3", lambda folder, name: ["python3", "-I", folder / f"{name}.py"]),
        "php": ("php", lambda folder, name: PHP + ["-d", "opcache.enable_cli=0", folder / f"{name}.php"]),
        "php-jit": ("php", lambda folder, name: PHP + ["-d", "opcache.enable_cli=1", "-d", "opcache.jit=tracing",
                                                       "-d", "opcache.jit_buffer_size=64M", "-d", "opcache.file_update_protection=0",
                                                       folder / f"{name}.php"]),
        "perl": ("perl", lambda folder, name: ["perl", folder / f"{name}.pl"]),
        "node-nojit": ("node", lambda folder, name: ["node", "--jitless", folder / f"{name}.js"]),
        "node": ("node", lambda folder, name: ["node", folder / f"{name}.js"]),
        "lua5.4": ("lua5.4", lambda folder, name: ["lua5.4", folder / f"{name}.lua"]),
        "luajit-joff": ("luajit", lambda folder, name: ["luajit", "-joff", luajit_file(folder, name)]),
        "luajit": ("luajit", lambda folder, name: ["luajit", luajit_file(folder, name)]),
    }


def find_tool(args, tool):
    build = Path(args.build_dir) if args.build_dir else ROOT / "out" / "build" / args.preset
    apps = build / "ikizama" / "src" / "apps" / tool
    for candidate in (apps / (tool + EXE), apps / "Release" / (tool + EXE)):
        if candidate.is_file():
            return candidate
    sys.exit(f"error: {tool} not found in {apps}; build a Release preset or pass --build-dir")


def sources(name):
    """Every program of a benchmark: the Ikizama one and the Python twin, then the other languages."""
    yield BENCHMARKS / f"{name}.iki"
    yield BENCHMARKS / f"{name}.py"
    yield from sorted(HERE.glob(f"{name}.*"))


def lengthened(text, name):
    table = LONG_SPECIAL.get(name, LONG)
    lines = []
    for line in text.splitlines(keepends=True):
        if PRINTING.match(line):
            line = re.sub(r"\((\d+)\)", lambda match: "(" + table.get(match.group(1), match.group(1)) + ")", line)
        lines.append(line)
    return "".join(lines)


def main():
    parser = argparse.ArgumentParser(description="Time the benchmarks in Ikizama and in other languages.")
    parser.add_argument("names", nargs="*", help="benchmarks to run (default: all)")
    parser.add_argument("--languages", help="comma-separated columns (default: every one whose interpreter is found)")
    parser.add_argument("--long", action="store_true", help="the long series: about ten times the work")
    parser.add_argument("--runs", type=int, default=5, help="timed runs of each program (default: %(default)s)")
    parser.add_argument("--preset", default="linux-gcc-release", help="build preset of ikizamac and ikizama")
    parser.add_argument("--build-dir", help="build folder of the root project (default: out/build/<preset>)")
    args = parser.parse_args()

    found = sorted(path.stem for path in BENCHMARKS.glob("*.iki"))
    names = args.names or found
    for name in names:
        if name not in found:
            sys.exit(f"error: unknown benchmark {name} (there are {', '.join(found)})")
    compiler, vm = find_tool(args, "ikizamac"), find_tool(args, "ikizama")
    every = languages(vm)
    chosen = args.languages.split(",") if args.languages else list(every)
    for language in chosen:
        if language not in every:
            sys.exit(f"error: unknown language {language} (there are {', '.join(every)})")
    missing = {language for language in chosen if every[language][0] and not shutil.which(every[language][0])}
    if missing:
        print(f"not installed: {', '.join(sorted(missing))}")
    print(f"{'long' if args.long else 'short'} series, median of {args.runs} runs, seconds (wall time of the process)\n")
    print(f"{'benchmark':<12}" + "".join(f"{language:>12}" for language in chosen), flush=True)

    status = 0
    with tempfile.TemporaryDirectory(prefix="ikizama-languages-") as work:
        folder = Path(work)
        for name in names:
            for source in sources(name):
                text = source.read_text(encoding="utf-8")
                (folder / source.name).write_text(lengthened(text, name) if args.long else text, encoding="utf-8")
            subprocess.run([compiler, "-o", folder / f"{name}.ikb", folder / f"{name}.iki"], check=True)
            row = f"{name:<12}"
            outputs = {}
            for language in chosen:
                command = every[language][1](folder, name)
                if language in missing or not Path(command[-1]).exists():
                    row += f"{'-':>12}"
                    continue
                times = []
                for _ in range(args.runs):
                    start = time.perf_counter()
                    result = subprocess.run(command, capture_output=True, text=True, encoding="utf-8")
                    times.append(time.perf_counter() - start)
                    if result.returncode != 0:
                        sys.exit(f"error: {' '.join(map(str, command))} exited with {result.returncode}:\n"
                                 f"{result.stderr}")
                    outputs[language] = result.stdout
                row += f"{statistics.median(times):>12.3f}"
            if len(set(outputs.values())) > 1:
                row += "  different outputs: " + ", ".join(f"{language}={output!r}"
                                                           for language, output in outputs.items())
                status = 1
            print(row, flush=True)
    return status


if __name__ == "__main__":
    sys.exit(main())
