#!/usr/bin/env python3
"""T91: random programs, compared with their twins in Python and between the ways of running them.

    differential.py --build-dir <dir> [--count 40] [--seed 1] [--jobs 4] [--keep <folder>] [--only <seed>]

The environment variable IKIZAMA_DIFFERENTIAL (`first-last`) gives other seeds to the test of CTest.

Each program (generator.py) is run by its twin in Python and in Ikizama: from its source, from its `.ikb`, with a step of
the collector after every allocation, with a whole collection, without the debug information, and formatted. The output and
the code of the error that ends it must be the same. A program that differs is written in the folder of --keep.
"""
import argparse
import concurrent.futures
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from generator import Generator  # noqa: E402

LIMITS = ["--max-memory", "1G", "--timeout", "60"]


def execute(command, env=None):
    done = subprocess.run([str(c) for c in command], capture_output=True, stdin=subprocess.DEVNULL, timeout=300,
                          env={**os.environ, "PYTHONPATH": str(Path(__file__).parent), "PYTHONIOENCODING": "utf-8",
                               **(env or {})})
    return done.returncode, done.stdout.decode("utf-8", "replace").replace("\r\n", "\n"), done.stderr.decode("utf-8", "replace")


def outcome(command, env=None):
    """The output, then the code of the error that ended the program."""
    code, out, err = execute(command, env)
    if code == 0:
        return out
    found = re.findall(r"^error\[(E\d+)\]|^prelude\.Err: (E\d+)", err, re.M)
    if code in (1, 2) and found:
        # In Python the last one: the errors before are those that it replaced (raised in a `finally`).
        return out + "ended by " + "".join(found[-1]) + "\n"
    return out + "exit code %d\n%s" % (code, err)


def tool(build, name):
    for folder in (build, build / "ikizama"):
        for path in (folder / "src/apps" / name).rglob(name + (".exe" if os.name == "nt" else "")):
            if path.is_file():
                return path
    sys.exit("no %s in %s" % (name, build))


def check(seed, tools, folder):
    iki, py = Generator(seed).program()
    source, twin, binary, bare = (folder / (str(seed) + s) for s in (".iki", ".py", ".ikb", "-bare.ikb"))
    source.write_text(iki, encoding="utf-8")
    twin.write_text(py, encoding="utf-8")
    dev, compiler, vm = tools
    expected = outcome([sys.executable, twin])
    if "exit code" in expected:
        return seed, "the twin", expected, ""
    code, _, errors = execute([compiler, source, "-o", binary])
    if code != 0:
        found = re.findall(r"^error.*\n.*--> .*\n.*\n.*\n.*", errors, re.M)
        return seed, "the compiler", expected, "\n".join(found or [errors])
    execute([compiler, "--no-debug-info", source, "-o", bare])
    formatted = folder / (str(seed) + "-formatted.iki")
    formatted.write_text(iki, encoding="utf-8")
    code, _, errors = execute([dev, "fmt", formatted])
    if code != 0:
        return seed, "the formatter", expected, errors
    ways = {
        "the source": ([dev, "run", *LIMITS, source], None),
        "the .ikb": ([vm, *LIMITS, binary], None),
        "the .ikb without debug information": ([vm, *LIMITS, bare], None),
        "the collector at every allocation": ([vm, *LIMITS, binary], {"IKIZAMA_GC_STRESS": "1"}),
        "a whole collection at every allocation": ([vm, *LIMITS, binary], {"IKIZAMA_GC_STRESS": "full"}),
        "the formatted source": ([dev, "run", *LIMITS, formatted], None),
    }
    for name, (command, env) in ways.items():
        given = outcome(command, env)
        if given != expected:
            return seed, name, expected, given
    for path in folder.glob("%d[.-]*" % seed):
        path.unlink()
    return seed, None, expected, ""


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--build-dir", type=Path, required=True)
    parser.add_argument("--count", type=int, default=40)
    parser.add_argument("--seed", type=int, default=1)
    parser.add_argument("--only", type=int)
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--keep", type=Path)
    arguments = parser.parse_args()
    asked = os.environ.get("IKIZAMA_DIFFERENTIAL")
    if asked and arguments.only is None:
        first, last = map(int, asked.split("-"))
        arguments.seed, arguments.count = first, last - first + 1
    tools = [tool(arguments.build_dir, name) for name in ("ikizama-dev", "ikizamac", "ikizama")]
    seeds = [arguments.only] if arguments.only is not None else range(arguments.seed, arguments.seed + arguments.count)
    failures, lines, ended = 0, 0, {}
    with tempfile.TemporaryDirectory() as temporary:
        folder = arguments.keep or Path(temporary)
        folder.mkdir(parents=True, exist_ok=True)
        with concurrent.futures.ThreadPoolExecutor(arguments.jobs) as pool:
            for seed, way, expected, given in pool.map(lambda s: check(s, tools, folder), seeds):
                lines += expected.count("\n")
                for code in re.findall(r"\bE05\d\d\b", expected):
                    ended[code] = ended.get(code, 0) + 1
                if way is None:
                    continue
                failures += 1
                print("== program %d: %s" % (seed, way))
                want, have = expected.splitlines(), given.splitlines()
                at = next((i for i, (a, b) in enumerate(zip(want, have)) if a != b), min(len(want), len(have)))
                print("   line %d of the output" % (at + 1))
                print("   expected: " + (want[at] if at < len(want) else "<end>")[:300])
                print("   given:    " + "\n             ".join(have[0 if way == "the compiler" else at:][:12] or ["<end>"])[:1500])
    print("%d programs, %d lines of output, %d different; errors met: %s" % (
        len(seeds), lines, failures, " ".join("%s:%d" % e for e in sorted(ended.items()))))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
