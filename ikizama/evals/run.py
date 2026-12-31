#!/usr/bin/env python3
"""Measures how well an AI model writes Ikizama with nothing but its reference, with or without the tools of ikizama-mcp (T88).

Every task of `tasks/` is given to the model through Claude Code (`claude -p`, with the access of who runs it: no key is read
here), with `docs/ai-reference.md` in the system prompt. Its program is compiled, the errors are given back for a few rounds,
then the tests of the task judge it. The programs of the model run without permissions but the reading of their own folder,
with limits of time and memory.

    python3 ikizama/evals/run.py --model haiku                     # all the tasks, compared with the saved results
    python3 ikizama/evals/run.py --model haiku --mcp               # the model can call the tools
    python3 ikizama/evals/run.py --model sonnet lru csv --keep out # some tasks; the answers are kept in out/
    python3 ikizama/evals/run.py --model haiku --save              # write the results (results.json)
    python3 ikizama/evals/run.py --check                           # no model: the solutions of the tasks pass their tests

Only the Python standard library is used. See README.md.
"""

import argparse
import collections
import concurrent.futures
import datetime
import glob
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
TASKS = HERE / "tasks"
REFERENCE_TEXT = HERE.parent / "docs" / "ai-reference.md"
RESULTS = HERE / "results.json"
EXE = ".exe" if os.name == "nt" else ""
KINDS = ("write", "fix", "read")

SYSTEM_PROMPT = """You write programs in Ikizama, a programming language that you have never seen. This is its reference: rely on \
it and not on other languages.

"""

ANSWER_WITH_CODE = """

The program is a module that a test file imports: write `export` before everything that the task names, and print nothing. \
Answer with the complete program in a single code block."""

ANSWER_WITH_OUTPUT = """

Answer with exactly what it prints, line by line, in a single code block."""

USE_THE_TOOLS = """ Before answering, check and try your program with the tools."""


# --- The tasks ---------------------------------------------------------------------------------------------------------


class Task:
    """A folder of `tasks/`: task.md (`name: value` lines, an empty line, the text), then
    write/fix: solution.iki and tests.iki, which imports it; fix: start.iki, the wrong program; read: program.iki;
    files/: what the program finds next to it."""

    def __init__(self, folder):
        self.name = folder.name
        self.folder = folder
        head, _, text = (folder / "task.md").read_text(encoding="utf-8").partition("\n\n")
        self.properties = dict(line.split(": ", 1) for line in head.splitlines())
        self.kind = self.properties.get("kind")
        self.level = int(self.properties.get("level", 0))
        self.text = text.strip()
        needed = ["program.iki"] if self.kind == "read" else ["solution.iki", "tests.iki"]

        if self.kind == "fix":
            needed.append("start.iki")

        missing = [name for name in needed if not (folder / name).is_file()]

        if self.kind not in KINDS or not 1 <= self.level <= 3 or not self.text or missing:
            raise ValueError(f"{folder}: wrong task" + (f", without {', '.join(missing)}" if missing else ""))

    def prompt(self, tools):
        text = self.text
        shown = {"fix": self.folder / "start.iki", "read": self.folder / "program.iki"}.get(self.kind)

        if shown:
            text += f"\n\n```ikizama\n{shown.read_text(encoding='utf-8').rstrip()}\n```"

        for path in sorted(self.folder.glob("files/*.iki")):
            text += f"\n\n`{path.name}`:\n\n```ikizama\n{path.read_text(encoding='utf-8').rstrip()}\n```"

        if self.kind == "read":
            return text + ANSWER_WITH_OUTPUT

        return text + ANSWER_WITH_CODE + (USE_THE_TOOLS if tools else "")

    def prepare(self, work):
        """The files next to the program, in the folder where it is compiled and run."""
        for path in self.folder.glob("files/*"):
            shutil.copy(path, work)


def load_tasks(names):
    tasks = [Task(folder) for folder in sorted(TASKS.iterdir()) if folder.is_dir()]
    known = [task.name for task in tasks]
    unknown = [name for name in names if name not in known]

    if unknown:
        sys.exit(f"error: unknown task {', '.join(unknown)} (there are {', '.join(known)})")

    return [task for task in tasks if not names or task.name in names]


# --- Ikizama -----------------------------------------------------------------------------------------------------------


class Ikizama:
    """The executables of a build, and what they say of a program in a folder."""

    LIMITS = ["--timeout", "20", "--max-memory", "512M"]

    def __init__(self, args):
        self.dev = self.find(args, "ikizama-dev")
        self.mcp = self.find(args, "ikizama-mcp") if args.mcp else None

    @staticmethod
    def find(args, tool):
        if args.bin_dir:
            candidates = [Path(args.bin_dir) / (tool + EXE)]
        else:
            build = Path(args.build_dir) if args.build_dir else ROOT / "out" / "build" / args.preset
            # The language also builds on its own, without the root project.
            candidates = [build / root / "src" / "apps" / tool / configuration / (tool + EXE)
                          for root in ("ikizama", "") for configuration in ("", "Release", "Debug")]

        for candidate in candidates:
            if candidate.is_file():
                return candidate.resolve()

        sys.exit(f"error: {tool} not found (looked for {', '.join(map(str, candidates))}); build it, or pass --preset, "
                 "--build-dir or --bin-dir")

    def run(self, work, *arguments):
        return subprocess.run([self.dev, *arguments], cwd=work, capture_output=True, text=True, encoding="utf-8",
                              errors="replace", stdin=subprocess.DEVNULL, timeout=120)

    def check(self, work, file):
        """Whether the program compiles, and its diagnostics."""
        result = self.run(work, "check", file)
        return result.returncode == 0, result.stderr

    def test(self, work):
        """The tests passed, all the tests and what went wrong."""
        result = self.run(work, "test", *self.LIMITS, "--allow-read=.", "tests.iki")
        summary = re.findall(r"(\d+) tests?: (\d+) passed", result.stdout + result.stderr)
        total, passed = map(int, summary[-1]) if summary else (0, 0)
        return passed, total, "" if result.returncode == 0 else result.stdout + result.stderr

    def output(self, work, file):
        result = self.run(work, "run", *self.LIMITS, file)

        if result.returncode != 0:
            raise RuntimeError(f"{file} exited with {result.returncode}:\n{result.stderr}")

        return result.stdout


def error_codes(text):
    """The codes of the errors in rendered diagnostics (not of the warnings)."""
    return re.findall(r"error\[(E\d{4})\]", text)


# --- The model ---------------------------------------------------------------------------------------------------------


def find_claude(given):
    """Claude Code: the one given, the one of the PATH, else the one inside the extension of VS Code."""
    if given:
        return [sys.executable, given] if given.endswith(".py") else [given]

    found = shutil.which("claude")

    if not found:
        pattern = Path.home() / ".vscode" / "extensions" / "anthropic.claude-code-*" / "resources" / "native-binary"
        inside = sorted(glob.glob(str(pattern / ("claude" + EXE))), key=os.path.getmtime)
        found = inside[-1] if inside else None

    if not found:
        sys.exit("error: Claude Code not found: pass --claude <path>")

    return [found]


class Reply:
    def __init__(self):
        self.text = ""
        self.output_tokens = 0
        self.cost = 0.0
        self.model = None
        self.tool_calls = collections.Counter()
        self.codes = []
        self.log = []


class Model:
    """A model reached with `claude -p`: no built-in tool, no settings, no memory, an empty folder."""

    def __init__(self, args, ikizama, folder):
        self.command = find_claude(args.claude)
        self.name = args.model
        self.timeout = args.timeout
        self.empty = folder / "empty"
        self.empty.mkdir()
        self.system = folder / "system.md"
        self.system.write_text(SYSTEM_PROMPT + REFERENCE_TEXT.read_text(encoding="utf-8"), encoding="utf-8")
        self.mcp = None

        if ikizama.mcp:
            self.mcp = folder / "mcp.json"
            server = {"command": str(ikizama.mcp), "args": ["--tool", str(ikizama.dev)]}
            self.mcp.write_text(json.dumps({"mcpServers": {"ikizama": server}}), encoding="utf-8")

    def ask(self, prompt):
        command = [*self.command, "-p", "--model", self.name, "--tools", "", "--no-session-persistence",
                   "--system-prompt-file", str(self.system), "--output-format", "stream-json", "--verbose",
                   "--setting-sources", "", "--strict-mcp-config"]

        if self.mcp:
            command += ["--mcp-config", str(self.mcp), "--allowedTools", "mcp__ikizama"]
        else:
            command.append("--safe-mode")

        result = subprocess.run(command, input=prompt, cwd=self.empty, capture_output=True, text=True,
                                encoding="utf-8", timeout=self.timeout)
        reply = Reply()
        final = None

        for line in result.stdout.splitlines():
            try:
                event = json.loads(line)
            except ValueError:
                continue

            if event.get("type") == "result":
                final = event
            elif event.get("type") in ("assistant", "user"):
                self.read_tools(event, reply)

        if final is None or final.get("is_error") or not isinstance(final.get("result"), str):
            problem = (final or {}).get("result") or result.stderr.strip() or "no answer"
            raise RuntimeError(f"Claude Code: {str(problem)[:500]}")

        reply.text = final["result"]
        reply.output_tokens = final.get("usage", {}).get("output_tokens", 0)
        reply.cost = final.get("total_cost_usd") or 0.0
        reply.model = next(iter(final.get("modelUsage") or {}), None)
        return reply

    @staticmethod
    def read_tools(event, reply):
        content = event.get("message", {}).get("content")

        for part in content if isinstance(content, list) else []:
            if part.get("type") == "tool_use":
                name = part.get("name", "").removeprefix("mcp__ikizama__")
                reply.tool_calls[name] += 1
                reply.log.append(f"### {name}\n" + "\n".join(
                    f"{key}: {value}" for key, value in part.get("input", {}).items()))
            elif part.get("type") == "tool_result":
                parts = part.get("content")
                text = parts if isinstance(parts, str) else "\n".join(item.get("text", "") for item in parts or [])
                reply.codes += error_codes(text)
                reply.log.append(f"### answer\n{text}")


def code_of(text):
    """The last code block of an answer, or all of it."""
    blocks = re.findall(r"^[ \t]*```[^\n]*\n(.*?)^[ \t]*```", text, re.DOTALL | re.MULTILINE)
    return blocks[-1] if blocks else text


# --- The judgement -----------------------------------------------------------------------------------------------------


def normalized(output):
    return [line.rstrip() for line in output.strip().splitlines()]


def evaluate(task, model, ikizama, rounds, keep):
    """What the model did with a task."""
    result = {"kind": task.kind, "level": task.level, "solved": False}
    start = time.monotonic()
    replies = []
    prompt = task.prompt(bool(ikizama.mcp))

    def ask(text):
        replies.append(model.ask(text))

        if keep:
            (keep / f"{task.name}.{len(replies)}.md").write_text(
                "\n\n".join([*replies[-1].log, replies[-1].text]) + "\n", encoding="utf-8")

        return code_of(replies[-1].text)

    with tempfile.TemporaryDirectory(prefix="ikizama-evals-") as folder:
        work = Path(folder)
        task.prepare(work)

        if task.kind == "read":
            shutil.copy(task.folder / "program.iki", work)
            expected = normalized(ikizama.output(work, "program.iki"))
            result["solved"] = normalized(ask(prompt)) == expected
        else:
            codes = []
            code = ask(prompt)

            for index in range(1, rounds + 1):
                (work / "solution.iki").write_bytes(code.encode("utf-8"))
                compiles, diagnostics = ikizama.check(work, "solution.iki")
                codes += error_codes(diagnostics)

                if compiles:
                    result["rounds"] = index
                    break

                if index < rounds:
                    code = ask(f"{prompt}\n\nYour previous answer was:\n\n```ikizama\n{code.rstrip()}\n```\n\nIt does "
                               f"not compile:\n\n```text\n{diagnostics.rstrip()}\n```")

            if "rounds" in result:
                shutil.copy(task.folder / "tests.iki", work)
                passed, total, problem = ikizama.test(work)
                result["passed"], result["tests"] = passed, total
                result["solved"] = total > 0 and passed == total and not problem

                if problem:
                    result["failure"] = problem.strip()[:2000]
            else:
                result["failure"] = diagnostics.strip()[:2000]

            if codes:
                result["codes"] = codes

    result["output_tokens"] = sum(reply.output_tokens for reply in replies)
    result["cost"] = round(sum(reply.cost for reply in replies), 5)
    result["seconds"] = round(time.monotonic() - start, 1)
    result["model"] = next((reply.model for reply in replies if reply.model), None)
    calls = sum((reply.tool_calls for reply in replies), collections.Counter())
    tool_codes = [code for reply in replies for code in reply.codes]

    if calls:
        result["tool_calls"] = dict(sorted(calls.items()))

    if tool_codes:
        result["tool_codes"] = tool_codes

    return result


def check_solutions(tasks, ikizama, jobs):
    """The solutions pass their tests without warnings, the programs to correct do not, the ones to read run."""

    def problem_of(task):
        with tempfile.TemporaryDirectory(prefix="ikizama-evals-") as folder:
            work = Path(folder)
            task.prepare(work)

            if task.kind == "read":
                shutil.copy(task.folder / "program.iki", work)
                return None if ikizama.output(work, "program.iki") else "prints nothing"

            shutil.copy(task.folder / "tests.iki", work)
            shutil.copy(task.folder / "solution.iki", work)

            for file in ("solution.iki", "tests.iki"):
                compiles, diagnostics = ikizama.check(work, file)

                if not compiles or diagnostics:
                    return diagnostics

            passed, total, failure = ikizama.test(work)

            if failure or total == 0:
                return failure or "no tests"

            if task.kind == "fix":
                shutil.copy(task.folder / "start.iki", work / "solution.iki")

                if ikizama.test(work)[2] == "":
                    return "the program to correct passes the tests"

            return None

    failures = 0

    with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
        for task, problem in zip(tasks, pool.map(problem_of, tasks)):
            if problem:
                failures += 1
                print(f"FAILED {task.name}\n{problem}")

    print(f"{len(tasks)} tasks: {len(tasks) - failures} right, {failures} wrong")
    return 1 if failures else 0


# --- The report --------------------------------------------------------------------------------------------------------


def summary_of(results):
    programs = [result for result in results.values() if result["kind"] != "read"]
    return {
        "tasks": len(results),
        "solved": sum(result["solved"] for result in results.values()),
        "programs": len(programs),
        "first_try": sum(result.get("rounds") == 1 for result in programs),
        "compiled": sum("rounds" in result for result in programs),
        "tests": sum(result.get("tests", 0) for result in programs),
        "passed": sum(result.get("passed", 0) for result in programs),
        "output_tokens": sum(result["output_tokens"] for result in results.values()),
        "cost": round(sum(result["cost"] for result in results.values()), 4),
    }


def outcome(result):
    if result is None:
        return "-"

    if result["solved"]:
        return "solved" if result.get("rounds", 1) == 1 else f"solved ({result['rounds']})"

    if result["kind"] == "read":
        return "wrong"

    return "failed" if "rounds" in result else "no compile"


def print_report(results, previous):
    header = f"{'task':<14} {'kind':<6} {'level':>5}  {'result':<12} {'tests':>6} {'tokens':>7} {'time':>6}  {'before':<12} errors"
    print(header)
    print("-" * len(header))

    for name, result in results.items():
        tests = f"{result['passed']}/{result['tests']}" if "tests" in result else "-"
        codes = " ".join(dict.fromkeys(result.get("codes", []) + result.get("tool_codes", [])))
        before = outcome(previous.get(name)) if previous else ""
        print(f"{name:<14} {result['kind']:<6} {result['level']:>5}  {outcome(result):<12} {tests:>6} "
              f"{result['output_tokens']:>7} {result['seconds']:>5.0f}s  {before:<12} {codes}".rstrip())

    total = summary_of(results)
    print(f"\nsolved {total['solved']} of {total['tasks']}; programs that compile at the first try {total['first_try']} of "
          f"{total['programs']}, in the end {total['compiled']}; tests passed {total['passed']} of {total['tests']}")
    print(f"{total['output_tokens']} tokens written, {total['cost']:.2f} $ at the prices of the API")
    codes = collections.Counter(code for result in results.values()
                                for code in result.get("codes", []) + result.get("tool_codes", []))

    if codes:
        print("errors met: " + ", ".join(f"{code} {count}" for code, count in codes.most_common()))

    calls = sum((collections.Counter(result.get("tool_calls", {})) for result in results.values()), collections.Counter())

    if calls:
        print("tools called: " + ", ".join(f"{name} {count}" for name, count in calls.most_common()))

    common = [name for name in results if name in previous]

    if common:
        better = [name for name in common if results[name]["solved"] and not previous[name]["solved"]]
        worse = [name for name in common if previous[name]["solved"] and not results[name]["solved"]]
        print(f"before: solved {sum(previous[name]['solved'] for name in common)} of the same {len(common)}, at the first "
              f"try {sum(previous[name].get('rounds') == 1 for name in common)}; now solved: {', '.join(better) or 'none'}; "
              f"not solved any more: {', '.join(worse) or 'none'}")


def git_commit():
    try:
        result = subprocess.run(["git", "rev-parse", "--short", "HEAD"], cwd=ROOT, capture_output=True, text=True)
        return result.stdout.strip() if result.returncode == 0 else None
    except OSError:
        return None


def read_results(path):
    return json.loads(path.read_text(encoding="utf-8")) if path.is_file() else {}


def save_results(path, key, results):
    """The results of this model (with or without the tools), next to those of the others; without the text of the failures.
    The tasks that did not run keep the results they had."""
    saved = read_results(path)
    results = {name: {field: value for field, value in result.items() if field not in ("failure", "seconds")}
               for name, result in results.items()}
    results = dict(sorted({**saved.get(key, {}).get("tasks", {}), **results}.items()))
    saved[key] = {
        "date": datetime.date.today().isoformat(),
        "commit": git_commit(),
        "summary": summary_of(results),
        "tasks": results,
    }
    path.write_text(json.dumps(dict(sorted(saved.items())), indent=1) + "\n", encoding="utf-8")


def default_preset():
    return {"win32": "windows-msvc", "darwin": "macos-clang-release"}.get(sys.platform, "linux-gcc-release")


def main():
    parser = argparse.ArgumentParser(description="Measure how well an AI model writes Ikizama.")
    parser.add_argument("tasks", nargs="*", help="tasks to run (default: all)")
    parser.add_argument("--model", help="the model, as Claude Code names it: haiku, sonnet, opus, or a whole id")
    parser.add_argument("--mcp", action="store_true", help="give the model the tools of ikizama-mcp")
    parser.add_argument("--rounds", type=int, default=3, help="answers allowed to get a program that compiles "
                        "(default: %(default)s)")
    parser.add_argument("--jobs", type=int, default=4, help="tasks at the same time (default: %(default)s)")
    parser.add_argument("--timeout", type=int, default=600, help="seconds for an answer (default: %(default)s)")
    parser.add_argument("--claude", help="the executable of Claude Code (default: in the PATH, else in VS Code)")
    parser.add_argument("--preset", default=default_preset(), help="build preset of the tools (default: %(default)s)")
    parser.add_argument("--build-dir", help="build folder of the root project (default: out/build/<preset>)")
    parser.add_argument("--bin-dir", help="folder with the tools, as installed (instead of a build folder)")
    parser.add_argument("--reference", type=Path, default=RESULTS, help="results to compare with (default: results.json)")
    parser.add_argument("--save", nargs="?", type=Path, const=RESULTS, help="write the results (default: results.json)")
    parser.add_argument("--json", type=Path, metavar="FILE", help="write the whole report, with the failures")
    parser.add_argument("--keep", type=Path, metavar="FOLDER", help="write the answers of the model in this folder")
    parser.add_argument("--check", action="store_true", help="only check the tasks: their solutions pass the tests")
    args = parser.parse_args()

    if args.rounds < 1 or args.jobs < 1:
        parser.error("--rounds and --jobs must be at least 1")

    tasks = load_tasks(args.tasks)
    ikizama = Ikizama(args)

    if args.check:
        return check_solutions(tasks, ikizama, args.jobs)

    if not args.model:
        parser.error("--model is needed (or --check)")

    if args.keep:
        args.keep.mkdir(parents=True, exist_ok=True)

    key = args.model + ("+mcp" if args.mcp else "")
    previous = read_results(args.reference).get(key, {}).get("tasks", {})
    results = {}
    problems = []

    with tempfile.TemporaryDirectory(prefix="ikizama-evals-") as folder:
        model = Model(args, ikizama, Path(folder))

        with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
            running = {task.name: pool.submit(evaluate, task, model, ikizama, args.rounds, args.keep) for task in tasks}

            for name, future in running.items():
                try:
                    results[name] = future.result()
                    print(f"{name}: {outcome(results[name])}", file=sys.stderr, flush=True)
                except (RuntimeError, subprocess.TimeoutExpired, OSError) as error:
                    problems.append(f"{name}: {error}")

    if results:
        print_report(results, previous)

    if args.json:
        args.json.write_text(json.dumps({"key": key, "summary": summary_of(results), "tasks": results}, indent=1) + "\n",
                             encoding="utf-8")

    # A task without an answer (the network, the limits of the access) says nothing about the model.
    for problem in problems:
        print(f"error: {problem}", file=sys.stderr)

    if args.save and not problems:
        save_results(args.save, key, results)
        print(f"results written to {args.save}")

    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
