#!/usr/bin/env python3
"""The length of the source files (a rule of the repository, next to tools/blanklines.py).

A file has one responsibility and at most LIMIT lines; under a thousand is the normal case. The files in EXCEPTIONS are
longer for a reason written there, with the length they have: they may become shorter, never longer, and one that is
back within the limit leaves the list. A new exception is a decision, not a way to make the check pass.

    python3 tools/filelengths.py [--check] [--functions [<lines>]]

Without options: the files over the limit and the longest ones under it. --check: only the mistakes (exit code 1), for
the CI. --functions: the C++ functions longer than the lines given (300 by default). They are not an error: a long switch
over the instructions reads better whole.
"""

import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LIMIT = 1500
FOLDERS = ["ikizama", "gui", "tools", "cmake"]
SUFFIXES = {".cpp", ".h", ".hlsl", ".js", ".py", ".iki", ".ikui", ".cmake", ".css", ".html"}

# File: (lines, reason).
EXCEPTIONS = {
    "gui/examples/gallery.ikui": (1539, "one program that shows every control, a page after the other: the pages share its "
                                        "state, and its tests name the objects by their place in it"),
}


def source_files():
    listed = subprocess.run(["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard", "--", *FOLDERS],
                            cwd=ROOT, capture_output=True, text=True, check=True)
    names = sorted(set(listed.stdout.split("\0")) - {""})
    return [name for name in names
            if (Path(name).suffix in SUFFIXES or Path(name).name == "CMakeLists.txt") and (ROOT / name).is_file()]


def lines_of(name):
    return (ROOT / name).read_text(encoding="utf-8").splitlines()


def mistakes(lengths):
    found = []
    for name, length in lengths.items():
        if name not in EXCEPTIONS:
            if length > LIMIT:
                found.append(f"{name}: {length} lines, the limit is {LIMIT}: divide it by responsibility")
            continue
        allowed = EXCEPTIONS[name][0]
        if length <= LIMIT:
            found.append(f"{name}: {length} lines, within the limit: take it out of the exceptions of tools/filelengths.py")
        elif length > allowed:
            found.append(f"{name}: {length} lines, it had {allowed}: an exception can only become shorter")
        elif length < allowed:
            found.append(f"{name}: {length} lines, it had {allowed}: write the new length in tools/filelengths.py")
    for name in EXCEPTIONS:
        if name not in lengths:
            found.append(f"{name}: not there any more: take it out of the exceptions of tools/filelengths.py")
    return found


def functions(name, minimum):
    """The functions of a file formatted by clang-format: their braces are on lines of their own."""
    lines = lines_of(name)
    found = []
    opened = None
    for index, line in enumerate(lines):
        if opened is None and line.strip() == "{" and index > 0:
            # The header: up to the blank line, or the end of what comes before it.
            first = index
            while first > 0 and lines[first - 1].strip() and not lines[first - 1].rstrip().endswith((";", "}", ":")) and \
                    not lines[first - 1].lstrip().startswith("//"):
                first -= 1
            header = " ".join(part.strip() for part in lines[first:index])
            if "(" in header and not header.startswith(("class ", "struct ", "enum ")):
                opened = (index, line, header)
        elif opened is not None and line.rstrip() == opened[1].replace("{", "}"):
            length = index - opened[0] + 1
            if length > minimum:
                found.append((length, name, opened[0], opened[2].split("(")[0].split(" ")[-1]))
            opened = None
    return found


def main(arguments):
    names = source_files()
    if "--functions" in arguments:
        rest = [argument for argument in arguments if argument.isdigit()]
        minimum = int(rest[0]) if rest else 300
        found = [entry for name in names if name.endswith((".cpp", ".h")) for entry in functions(name, minimum)]
        for length, name, line, function in sorted(found, reverse=True):
            print(f"{length:6} {function}  {name}:{line}")
        return 0
    lengths = {name: len(lines_of(name)) for name in names}
    found = mistakes(lengths)
    for mistake in found:
        print(mistake)
    if "--check" in arguments:
        return 1 if found else 0
    for name in sorted(lengths, key=lengths.get, reverse=True)[:20]:
        print(f"{lengths[name]:6} {name}" + (f"  (exception: {EXCEPTIONS[name][1]})" if name in EXCEPTIONS else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
