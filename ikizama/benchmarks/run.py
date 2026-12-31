#!/usr/bin/env python3
"""Runs the benchmarks of this folder and compares their times with a saved reference (T38a).

Every benchmark is a program `<name>.iki` with the same program in Python, `<name>.py`, written in functions (local
variables: the honest comparison). The program is compiled once with `ikizamac`, then `ikizama` runs the `.ikb` several
times; the time of a run is the wall time of the process. The table shows the median and the fastest run, the change
from the reference and, with --python, the time of Python and the ratio.

The output of every run must be the same, and the same as the output of Python when it runs: a benchmark that computes
something else is not a measure.

    python3 ikizama/benchmarks/run.py                       # Release build of the default preset of the platform
    python3 ikizama/benchmarks/run.py --python              # also time the Python programs
    python3 ikizama/benchmarks/run.py --save                # write the reference (reference.json)
    python3 ikizama/benchmarks/run.py --save before.json    # times of a build, compared later with --reference
    python3 ikizama/benchmarks/run.py --reference before.json --max-slowdown 3
    python3 ikizama/benchmarks/run.py --build-dir ../other-tree/out/build/linux-gcc-release --save base.json

Only the Python standard library is used. See README.md.
"""

import argparse
import datetime
import json
import os
import platform
import statistics
import subprocess
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
DEFAULT_REFERENCE = HERE / "reference.json"
EXE = ".exe" if os.name == "nt" else ""


def default_preset():
    if sys.platform == "win32":
        return "windows-msvc"
    if sys.platform == "darwin":
        return "macos-clang-release"
    return "linux-gcc-release"


def find_tool(args, tool):
    """The executable `tool` in --bin-dir, else in the build folder (single or multi-config generator)."""
    if args.bin_dir:
        candidates = [Path(args.bin_dir) / (tool + EXE)]
    else:
        build = Path(args.build_dir) if args.build_dir else ROOT / "out" / "build" / args.preset
        apps = build / "ikizama" / "src" / "apps" / tool
        candidates = [apps / (tool + EXE), apps / "Release" / (tool + EXE)]
    for candidate in candidates:
        if candidate.is_file():
            return candidate
    sys.exit(f"error: {tool} not found (looked for {', '.join(str(c) for c in candidates)}); "
             "build a Release preset or pass --build-dir or --bin-dir")


def benchmarks(names):
    found = sorted(path.stem for path in HERE.glob("*.iki"))
    if not names:
        return found
    unknown = [name for name in names if name not in found]
    if unknown:
        sys.exit(f"error: unknown benchmark {', '.join(unknown)} (there are {', '.join(found)})")
    return names


def timed(command):
    start = time.perf_counter()
    result = subprocess.run(command, capture_output=True, text=True, encoding="utf-8")
    elapsed = time.perf_counter() - start
    if result.returncode != 0:
        raise RuntimeError(f"{' '.join(map(str, command))} exited with {result.returncode}:\n{result.stderr}")
    return elapsed, result.stdout


def measure(command, warmup, runs):
    """Times of `runs` runs after `warmup` ones; the output of every run must be the same."""
    outputs = set()
    times = []
    for index in range(warmup + runs):
        elapsed, output = timed(command)
        outputs.add(output)
        if index >= warmup:
            times.append(elapsed)
    if len(outputs) != 1:
        raise RuntimeError(f"{' '.join(map(str, command))} printed different outputs in different runs")
    return times, outputs.pop()


def git_commit():
    try:
        result = subprocess.run(["git", "rev-parse", "--short", "HEAD"], cwd=ROOT, capture_output=True, text=True)
        return result.stdout.strip() if result.returncode == 0 else None
    except OSError:
        return None


def processor():
    """The model of the processor (platform.processor() is empty on Linux)."""
    cpuinfo = Path("/proc/cpuinfo")
    if cpuinfo.is_file():
        for line in cpuinfo.read_text(errors="replace").splitlines():
            if line.startswith("model name"):
                return line.split(":", 1)[1].strip()
    return platform.processor() or platform.machine()


def python_version(executable):
    result = subprocess.run([executable, "-c", "import platform; print(platform.python_version())"],
                            capture_output=True, text=True)
    return result.stdout.strip() or "?"


def main():
    parser = argparse.ArgumentParser(description="Run the Ikizama benchmarks and compare with a reference.")
    parser.add_argument("names", nargs="*", help="benchmarks to run (default: all)")
    parser.add_argument("--preset", default=default_preset(),
                        help="build preset whose executables are used (default: %(default)s)")
    parser.add_argument("--build-dir", help="build folder of the root project (default: out/build/<preset>)")
    parser.add_argument("--bin-dir", help="folder with ikizamac and ikizama, as installed (instead of a build folder)")
    parser.add_argument("--runs", type=int, default=5, help="timed runs of each program (default: %(default)s)")
    parser.add_argument("--warmup", type=int, default=1, help="runs before the timed ones (default: %(default)s)")
    parser.add_argument("--python", action="store_true", help="also run the Python programs and compare")
    parser.add_argument("--python-exe", default=sys.executable, help="the Python interpreter (default: this one)")
    parser.add_argument("--reference", type=Path, default=DEFAULT_REFERENCE,
                        help="times to compare with (default: reference.json)")
    parser.add_argument("--no-reference", action="store_true", help="do not compare with any reference")
    parser.add_argument("--save", nargs="?", type=Path, const=DEFAULT_REFERENCE,
                        help="write the times to this file (default: reference.json)")
    parser.add_argument("--max-slowdown", type=float, metavar="PERCENT",
                        help="exit with 1 when a median is slower than the reference by more than PERCENT")
    args = parser.parse_args()
    if args.runs < 1 or args.warmup < 0:
        sys.exit("error: --runs must be at least 1 and --warmup at least 0")

    names = benchmarks(args.names)
    compiler = find_tool(args, "ikizamac")
    vm = find_tool(args, "ikizama")
    reference = {}
    if args.no_reference:
        if args.max_slowdown is not None:
            sys.exit("error: --max-slowdown needs a reference")
    elif args.reference.is_file():
        reference = json.loads(args.reference.read_text(encoding="utf-8")).get("benchmarks", {})
    elif args.reference != DEFAULT_REFERENCE or args.max_slowdown is not None:
        sys.exit(f"error: no reference {args.reference}")

    print(f"ikizama: {vm}")
    version = python_version(args.python_exe) if args.python else None
    if args.python:
        print(f"python: {args.python_exe} ({version})")
    print(f"{args.runs} runs after {args.warmup} of warm-up; times in seconds (wall time of the process)\n")
    header = f"{'benchmark':<12} {'median':>8} {'min':>8} {'max':>8} {'reference':>10} {'change':>8}"
    if args.python:
        header += f" {'python':>8} {'ikizama/py':>9}"
    print(header)
    print("-" * len(header))

    results = {}
    failures = []
    slower = []
    with tempfile.TemporaryDirectory(prefix="ikizama-benchmarks-") as work:
        for name in names:
            try:
                program = Path(work) / f"{name}.ikb"
                compiled = subprocess.run([compiler, "-o", program, HERE / f"{name}.iki"], capture_output=True,
                                          text=True, encoding="utf-8")
                if compiled.returncode != 0 or compiled.stderr:
                    raise RuntimeError(f"compilation of {name}.iki:\n{compiled.stderr}")
                times, output = measure([vm, program], args.warmup, args.runs)
                entry = {"median": statistics.median(times), "min": min(times), "max": max(times)}
                if args.python:
                    python_times, python_output = measure([args.python_exe, "-I", HERE / f"{name}.py"], args.warmup,
                                                          args.runs)
                    if python_output != output:
                        raise RuntimeError(f"{name}: Ikizama printed\n{output}but Python printed\n{python_output}")
                    entry["python"] = statistics.median(python_times)
            except RuntimeError as error:
                print(f"{name:<12} FAILED")
                failures.append(str(error))
                continue
            results[name] = entry

            line = f"{name:<12} {entry['median']:>8.3f} {entry['min']:>8.3f} {entry['max']:>8.3f}"
            previous = reference.get(name, {}).get("median")
            if previous:
                change = (entry["median"] / previous - 1.0) * 100.0
                line += f" {previous:>10.3f} {change:>+7.1f}%"
                if args.max_slowdown is not None and change > args.max_slowdown:
                    slower.append(f"{name}: {change:+.1f}%")
            else:
                line += f" {'-':>10} {'-':>8}"
            if args.python:
                line += f" {entry['python']:>8.3f} {entry['median'] / entry['python']:>9.2f}"
            print(line, flush=True)

    if results and len(results) > 1:
        changes = [results[name]["median"] / reference[name]["median"] for name in results
                   if reference.get(name, {}).get("median")]
        if changes:
            mean = statistics.geometric_mean(changes)
            print(f"\ngeometric mean of the changes: {(mean - 1.0) * 100.0:+.1f}% over {len(changes)} benchmarks")

    if args.save and results:
        saved = {
            "date": datetime.date.today().isoformat(),
            "commit": git_commit(),
            "machine": {
                "system": f"{platform.system()} {platform.release()}",
                "processor": processor(),
                "cpus": os.cpu_count(),
            },
            "ikizama": vm.relative_to(ROOT).as_posix() if vm.is_relative_to(ROOT) else str(vm),
            "runs": args.runs,
            "benchmarks": {name: {key: round(value, 4) for key, value in entry.items()}
                           for name, entry in results.items()},
        }
        if args.python:
            saved["python"] = version
        args.save.write_text(json.dumps(saved, indent=2) + "\n", encoding="utf-8")
        print(f"\ntimes written to {args.save}")

    for failure in failures:
        print(f"\nerror: {failure}", file=sys.stderr)
    if slower:
        print(f"\nslower than the reference by more than {args.max_slowdown}%: {', '.join(slower)}", file=sys.stderr)
    return 1 if failures or slower else 0


if __name__ == "__main__":
    sys.exit(main())
