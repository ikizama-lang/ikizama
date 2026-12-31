"""U05: writes the built-in icons of the GUI (gui/assets/icons) from the icons of lucide-static.

    python3 gui/tools/icons.py <lucide-static>/icons

The names are in gui/tools/icons.txt. Each SVG is kept as Lucide writes it, without its license comment and its class
(the license is gui/assets/icons/LICENSE). An alias of a renamed icon (its class names another one) is refused: the
list names the icon by its current name. Standard library only.
"""

import pathlib
import re
import sys

HERE = pathlib.Path(__file__).resolve().parent
OUTPUT = HERE.parent / "assets" / "icons"


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    source = pathlib.Path(sys.argv[1])
    names = [line.strip() for line in (HERE / "icons.txt").read_text(encoding="utf-8").splitlines()
             if line.strip() and not line.startswith("#")]
    problems = []
    for old in OUTPUT.glob("*.svg"):
        old.unlink()
    for name in names:
        path = source / f"{name}.svg"
        if not path.exists():
            problems.append(f"{name}: not in {source}")
            continue
        text = path.read_text(encoding="utf-8")
        own = re.search(r'class="lucide lucide-([a-z0-9-]+)"', text)
        if own and own.group(1) != name:
            problems.append(f"{name}: an alias of {own.group(1)}")
            continue
        text = re.sub(r"<!--.*?-->\s*", "", text, flags=re.S)
        text = re.sub(r'\s*class="[^"]*"', "", text)
        lines = [line.strip() for line in text.strip().splitlines()]
        (OUTPUT / f"{name}.svg").write_text(" ".join(lines) + "\n", encoding="utf-8")
    for problem in problems:
        print(problem, file=sys.stderr)
    print(f"{len(names) - len(problems)} icons in {OUTPUT}")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
