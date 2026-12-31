#!/usr/bin/env python3
"""The blank lines around the blocks of C++ (a rule of the repository, next to .clang-format).

A statement with a block (if, for, while, do, switch, try, with its else and catch) that takes more than one line has a
blank line before it and after it, except at the start and at the end of the block around it, next to a label
(`case 1:`, `public:`) or a preprocessor line, and between the parts of one statement (`} else {`, `} while (x);`).
The comments just above a statement go with it: the blank line comes before them. clang-format keeps these lines.

    python3 tools/blanklines.py [--check] [file...]

Without files: the C++ files of git that clang-format checks (ikizama/src, ikizama/tests, gui). --check changes
nothing and lists the files that would change (exit code 1), for the CI.
"""

import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PATTERNS = ["ikizama/src/*.cpp", "ikizama/src/*.h", "ikizama/tests/*.cpp", "ikizama/tests/*.h", "gui/*.cpp", "gui/*.h"]

BLOCK_START = re.compile(r"^(if|for|while|switch|try|do)\b|^if constexpr\b")
CONTINUATION = re.compile(r"^\}\s*(else\b|catch\b|while\b)|^(else\b|catch\b)")
LABEL = re.compile(r"^(case\b.*|default\s*|public\s*|private\s*|protected\s*):\s*(//.*)?$")


def code_lines(lines):
    """For each line: True when it starts in code (not inside a raw string, a block comment or a macro)."""
    result = []
    raw_end = None
    in_comment = False
    in_macro = False
    for line in lines:
        starts_in_code = raw_end is None and not in_comment and not in_macro
        result.append(starts_in_code)
        stripped = line.strip()
        if starts_in_code and stripped.startswith("#"):
            in_macro = line.rstrip().endswith("\\")
            continue
        if in_macro:
            in_macro = line.rstrip().endswith("\\")
            continue
        index = 0
        while index < len(line):
            if raw_end is not None:
                found = line.find(raw_end, index)
                if found < 0:
                    break
                index = found + len(raw_end)
                raw_end = None
                continue
            if in_comment:
                found = line.find("*/", index)
                if found < 0:
                    break
                index = found + 2
                in_comment = False
                continue
            char = line[index]
            if line.startswith("//", index):
                break
            if line.startswith("/*", index):
                in_comment = True
                index += 2
                continue
            raw = re.match(r'(?:u8|u|U|L)?R"([^ ()\\\t]{0,16})\(', line[index:])
            if raw and (index == 0 or not (line[index - 1].isalnum() or line[index - 1] == "_")):
                raw_end = ")" + raw.group(1) + '"'
                index += raw.end()
                continue
            if char == '"' or char == "'":
                end = index + 1
                while end < len(line) and line[end] != char:
                    end += 2 if line[end] == "\\" else 1
                index = end + 1
                continue
            index += 1
    return result


def indentation(line):
    return len(line) - len(line.lstrip(" "))


def next_code(lines, code, line):
    """The first line from the line on that is code and not blank, or len(lines)."""
    while line < len(lines) and (not code[line] or not lines[line].strip()):
        line += 1
    return line


def statement_end(lines, start, code):
    """The last line of the statement that starts at the line, None for one of a single line."""
    indent = indentation(lines[start])
    # The header, also on more lines (its parentheses closed): up to the line that opens the block, or that ends the
    # statement without braces.
    line = start
    depth = 0
    while True:
        text = lines[line].strip()
        bare = re.sub(r'"(\\.|[^"\\])*"|\'(\\.|[^\'\\])*\'', '""', text.split("//")[0]).rstrip()
        depth += bare.count("(") - bare.count(")")
        if depth <= 0 and bare.endswith("{"):
            break
        if depth <= 0 and (bare.endswith(";") or bare.endswith("}")):
            return line if line > start else None
        line = next_code(lines, code, line + 1)
        if line >= len(lines) or indentation(lines[line]) < indent or \
                (indentation(lines[line]) == indent and depth <= 0):
            return None
    # The block, and the parts of the statement after it (else, catch, the while of a do).
    while True:
        line = next_code(lines, code, line + 1)
        while line < len(lines) and indentation(lines[line]) > indent:
            line = next_code(lines, code, line + 1)
        if line >= len(lines) or indentation(lines[line]) < indent:
            return None
        text = lines[line].strip()
        if not text.startswith("}"):
            return None
        if CONTINUATION.match(text):
            if text.endswith(";"):
                return line
            continue
        following = next_code(lines, code, line + 1)
        if following < len(lines) and indentation(lines[following]) == indent and \
                CONTINUATION.match(lines[following].strip()):
            line = following
            if lines[line].strip().endswith("{"):
                continue
            return None
        return line


def is_opening(text):
    return text.endswith("{") or text.endswith("(") or text.endswith("[") or text.endswith(",") or text.endswith("=")


def fix(text):
    lines = text.split("\n")
    code = code_lines(lines)
    before = set()
    after = set()
    for start, line in enumerate(lines):
        stripped = line.strip()
        if not code[start] or not BLOCK_START.match(stripped):
            continue
        # `while (x);` closing a do, or written after one.
        end = statement_end(lines, start, code)
        if end is None or end == start:
            continue
        # The comments above it go with it.
        first = start
        while first > 0 and code[first - 1] and lines[first - 1].strip().startswith("//") and \
                indentation(lines[first - 1]) == indentation(line):
            first -= 1
        if first > 0:
            previous = lines[first - 1].strip()
            if previous and code[first - 1] and not is_opening(previous) and not LABEL.match(previous) and \
                    not previous.startswith("#") and not previous.endswith("\\") and \
                    indentation(lines[first - 1]) == indentation(line):
                before.add(first)
        if end + 1 < len(lines):
            following = lines[end + 1].strip()
            if following and code[end + 1] and not following.startswith("}") and not following.startswith(")") and \
                    not following.startswith("]") and not following.startswith("#") and \
                    not CONTINUATION.match(following) and not LABEL.match(following) and \
                    indentation(lines[end + 1]) == indentation(line):
                after.add(end + 1)
    result = []
    for index, line in enumerate(lines):
        if index in before or index in after:
            if result and result[-1].strip():
                result.append("")
        result.append(line)
    return "\n".join(result)


def main(arguments):
    check = "--check" in arguments
    files = [Path(argument) for argument in arguments if argument != "--check"]
    if not files:
        listed = subprocess.run(["git", "ls-files", *PATTERNS], cwd=ROOT, capture_output=True, text=True, check=True)
        files = [ROOT / name for name in listed.stdout.split()]
    changed = []
    for path in files:
        text = path.read_text(encoding="utf-8")
        fixed = fix(text)
        if fixed != text:
            changed.append(path)
            if not check:
                path.write_text(fixed, encoding="utf-8")
    for path in changed:
        print(path.relative_to(ROOT) if path.is_absolute() and ROOT in path.parents else path)
    return 1 if check and changed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
