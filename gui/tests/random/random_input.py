#!/usr/bin/env python3
"""T91: random input to the example applications, given by `ikizama-gui drive`.

    random_input.py --runner <ikizama-gui> [--count 120] [--seeds 1-2] [--only gallery] [--jobs 4] [--keep <folder>]

The environment variable IKIZAMA_RANDOM_INPUT (`first-last`) gives other seeds to the test of CTest.

For each application and seed: random clicks, drags, keys, texts, wheel, sizes of the window, times that pass, on the items
that are there. The application must never crash or stop answering, nor have a runtime error, a loop of its bindings or a
layout that does not settle, and the same commands must give the same answers the second time (the time is virtual). A
failure prints its seed; its commands go in the folder of --keep, to be run again with `drive --script`.
"""
import argparse
import concurrent.futures
import json
import os
import random
import re
import subprocess
import sys
import tempfile
from pathlib import Path

EXAMPLES = Path(__file__).resolve().parents[2] / "examples"

APPLICATIONS = {
    "board": "board.ikui",
    "coffee": "coffee.ikui",
    "converter": "converter.ikui",
    "counter": "counter.ikui",
    "dragdrop": "dragdrop.ikui",
    "editor": "editor/editor.ikui",
    "gallery": "gallery.ikui",
    "kakeibo": "kakeibo/kakeibo.ikui",
    "library": "library.ikui",
    "motion": "motion.ikui",
    "palette": "palette.ikui",
    "project": "project.ikui",
    "reminder": "reminder.ikui",
    "states": "states.ikui",
    "stopwatch": "stopwatch.ikui",
    "theme": "theme.ikui",
    "todo": "todo.ikui",
}

KEYS = ["Tab", "Shift+Tab", "Return", "Space", "Escape", "Up", "Down", "Left", "Right", "Home", "End", "PageUp", "PageDown",
        "Backspace", "Delete", "Alt", "F10", "Menu", "Shift+F10", "Ctrl+A", "Ctrl+C", "Ctrl+V", "Ctrl+X", "Ctrl+Z",
        "Ctrl+Shift+Z", "Shift+Left", "Shift+Down", "Ctrl+Right", "Shift+End", "Ctrl+Home", "Alt+F", "Ctrl+S", "Ctrl+N",
        "Ctrl+F", "a", "1", "F2"]
TEXTS = ["a", "12", "-3.5", "è😀", "", " ", "0", "99999999999999999999", "many words in a line", "שלום", "\\n", "e\u0301"]
# Told by the runtime about the program or about the library: no example has any of them.
# Kakeibo makes its sample a part at a time, each of so many milliseconds on the clock of the computer: how far it is after
# a command is not the same every time.
LOADING = "Making a sample ledger"
LOADS = {"kakeibo"}
PROBLEM = re.compile(r"error\[|warning\[|internal error|U0\d\d\d", re.I)


class Session:
    def __init__(self, runner, program, environment):
        self.errors = tempfile.TemporaryFile()
        self.data = tempfile.TemporaryDirectory()
        self.process = subprocess.Popen([runner, "drive", "--no-gpu", "--json", "--timeout", "120", str(program)],
                                        stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=self.errors,
                                        cwd=self.data.name, env=environment)

    def answer(self):
        line = self.process.stdout.readline()
        return json.loads(line) if line else None

    def ask(self, command):
        try:
            self.process.stdin.write((command + "\n").encode())
            self.process.stdin.flush()
        except BrokenPipeError:
            return None
        return self.answer()

    def end(self):
        try:
            self.process.stdin.close()
        except BrokenPipeError:
            pass
        try:
            code = self.process.wait(timeout=60)
        except subprocess.TimeoutExpired:
            self.process.kill()
            code = "does not end"
        self.errors.seek(0)
        text = self.errors.read().decode("utf-8", "replace")
        self.errors.close()
        self.data.cleanup()
        return code, text


def references(answer):
    return re.findall(r"^\s*(@\d+) (?!window)", str((answer or {}).get("result", "")), re.M)


def command(rng, items):
    item = rng.choice(items)
    place = f" --at {rng.randint(-2, 60)},{rng.randint(-2, 40)}" if rng.random() < 0.2 else ""
    button = rng.choice(["", "", "", "", " --button right", " --modifiers Ctrl", " --modifiers Shift"])
    choices = [
        (30, lambda: f"click {item}{button}{place}"),
        (4, lambda: f"double-click {item}{place}"),
        (4, lambda: f"press {item}{place}"),
        (4, lambda: "release"),
        (5, lambda: f"hover {item}{place}"),
        (5, lambda: f"drag {item} {rng.randint(-200, 200)} {rng.randint(-200, 200)}"),
        (4, lambda: f"drag {item} to {rng.choice(items)}"),
        (6, lambda: f"scroll {item} {rng.randint(-50, 50)} {rng.randint(-600, 600)}"),
        (3, lambda: f"focus {item}"),
        (5, lambda: f"act {item} {rng.choice(['click', 'focus', 'increment', 'decrement', 'expand', 'collapse', 'scroll-into-view', 'scroll-down', 'show-context-menu'])}"),
        (2, lambda: f'act {item} set-value --text "{rng.choice(TEXTS)}"'),
        (12, lambda: f'type "{rng.choice(TEXTS)}"'),
        (25, lambda: "key " + " ".join(rng.choice(KEYS) for _ in range(rng.randint(1, 4)))),
        (2, lambda: f'compose "{rng.choice(TEXTS)}"'),
        (2, lambda: f'drop {item} --text "{rng.choice(TEXTS)}"'),
        (8, lambda: f"advance {rng.choice([1, 16, 100, 1000, 60000])}"),
        (4, lambda: "settle"),
        (4, lambda: f"resize {rng.choice([1, 50, 200, 640, 1500])} {rng.choice([1, 40, 300, 900])}"),
        (2, lambda: f"appearance {rng.choice(['dark', 'light', 'compact', 'touch', 'normal', 'high-contrast'])}"),
        (2, lambda: "answer-dialog cancel"),
        (1, lambda: "check"),
    ]
    return rng.choices([c for _, c in choices], [w for w, _ in choices])[0]()


def run(runner, name, seed, count, given=None):
    """The commands given, the answers, and what went wrong."""
    environment = {**os.environ, "LC_ALL": "C.UTF-8", "TZ": "UTC"}
    session = Session(runner, EXAMPLES / APPLICATIONS[name], environment)
    rng = random.Random(f"{name} {seed}")
    commands, answers, problem = [], [session.answer()], None
    items = references(session.ask("tree"))

    for i in range(len(given) if given is not None else count):
        if given is None and not items:
            break
        text = given[i] if given is not None else command(rng, items)
        commands.append(text)
        answer = session.ask(text)
        if answer is None:
            break
        answers.append(answer)
        # A command that cannot be done (nothing takes the press) is an ordinary answer.
        told = json.dumps({key: value for key, value in answer.items() if key != "error"}, ensure_ascii=False)
        if PROBLEM.search(told) or "internal" in str(answer.get("error")):
            problem = f"`{text}`: {json.dumps(answer, ensure_ascii=False)[:1500]}"
            break
        tree = session.ask("tree")
        if LOADING in json.dumps(tree):
            # Until it has finished: from there on the state is the same again.
            session.ask(f'wait progressbar "{LOADING}" --state gone --timeout 60000')
        if name in LOADS:
            # The animations that follow the loading are at another point too.
            session.ask("settle")
            tree = session.ask("tree")
        items = references(tree)

    code, errors = session.end()
    if problem is None and code != 0:
        problem = f"ended with {code} after `{commands[-1] if commands else 'the start'}`\n{errors[-3000:]}"
    elif problem is None and PROBLEM.search(errors):
        problem = errors[:3000]
    return commands, answers, problem


def check(runner, name, seed, count, keep):
    commands, answers, problem = run(runner, name, seed, count)
    if problem is None and seed % 2 == 1:
        again = run(runner, name, seed, count, commands)[1]
        for i, (one, two) in enumerate(zip(answers, again)):
            if one != two and LOADING not in json.dumps([one, two]):
                problem = (f"`{commands[i - 1]}` gives another answer the second time:\n"
                           f"{json.dumps(one, ensure_ascii=False)[:800]}\n{json.dumps(two, ensure_ascii=False)[:800]}")
                break
    if problem and keep:
        Path(keep).mkdir(parents=True, exist_ok=True)
        (Path(keep) / f"{name}_{seed}.drive").write_text("\n".join(commands) + "\n", encoding="utf-8")
    return name, seed, len(commands), problem


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--runner", required=True)
    parser.add_argument("--count", type=int, default=120)
    parser.add_argument("--seeds", default=os.environ.get("IKIZAMA_RANDOM_INPUT", "1-2"))
    parser.add_argument("--only", choices=sorted(APPLICATIONS))
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--keep")
    arguments = parser.parse_args()
    first, last = (int(n) for n in arguments.seeds.split("-"))
    names = [arguments.only] if arguments.only else sorted(APPLICATIONS)
    failed = total = 0

    with concurrent.futures.ThreadPoolExecutor(arguments.jobs) as pool:
        runs = [pool.submit(check, str(Path(arguments.runner).resolve()), name, seed, arguments.count, arguments.keep)
                for seed in range(first, last + 1) for name in names]
        for done in concurrent.futures.as_completed(runs):
            name, seed, count, problem = done.result()
            total += count
            if problem:
                failed += 1
                print(f"{name}, seed {seed}, after {count} commands: {problem}\n")

    print(f"{len(runs)} sessions, {total} commands: {failed} failed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
