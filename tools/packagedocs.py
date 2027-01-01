#!/usr/bin/env python3
"""The documentation and the examples that go in the archives of the tools (ikizama/cmake/package-tools.cmake).

    python3 tools/packagedocs.py <folder>

It copies the documents for the users and the examples of the language and of the GUI, the ones that are in git, with the folders
they have here (ikizama/docs, ikizama/examples, gui/docs, gui/examples), so that the links between them hold. The
pictures that the documents show go with them, from wherever they are; a link to another file of the repository becomes its
address on GitHub at the tag of the version, and one that leads nowhere is an error.
"""

import posixpath
import re
import shutil
import subprocess
import sys
from pathlib import Path

from releasenotes import ADDRESS, ROOT, source_version

FOLDERS = ["ikizama/docs", "ikizama/examples", "gui/docs", "gui/examples"]
# The notes on the code, for who changes it.
INTERNALS = ("ikizama/docs/internals/", "gui/docs/internals/")


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)

    output = Path(sys.argv[1])
    listed = subprocess.run(["git", "-C", str(ROOT), "ls-files", "-z", "--", *FOLDERS], capture_output=True, check=True)
    files = [name for name in listed.stdout.decode("utf-8").split("\0") if name and not name.startswith(INTERNALS)]

    # The pictures, most of them references of the tests of the GUI.
    for name in [name for name in files if name.endswith(".md")]:
        for target in re.findall(r"!\[[^\]]*\]\(([^)\s]+)\)", (ROOT / name).read_text(encoding="utf-8")):
            path = posixpath.normpath(posixpath.join(posixpath.dirname(name), target))

            if path not in files and (ROOT / path).is_file():
                files.append(path)

    folders = {str(parent) for name in files for parent in Path(name).parents}
    tag = f"v{source_version()}"
    problems = []

    def link(name, match):
        target, hash_, anchor = match.group(1).partition("#")

        if not target or re.match(r"[a-z]+:", target):
            return match.group(0)

        path = posixpath.normpath(posixpath.join(posixpath.dirname(name), target))

        if path in files or path in folders:
            return match.group(0)

        if not (ROOT / path).exists():
            problems.append(f"{name}: {match.group(1)}")

        kind = "tree" if (ROOT / path).is_dir() else "blob"
        return f"]({ADDRESS}/{kind}/{tag}/{path}{hash_}{anchor})"

    for name in files:
        target = output / name
        target.parent.mkdir(parents=True, exist_ok=True)

        if name.endswith(".md"):
            text = (ROOT / name).read_text(encoding="utf-8")
            text = re.sub(r"\]\(([^)\s]+)\)", lambda match, name=name: link(name, match), text)
            target.write_text(text, encoding="utf-8", newline="\n")
        else:
            shutil.copyfile(ROOT / name, target)

    if problems:
        sys.exit("packagedocs: links that lead nowhere:\n" + "\n".join(problems))


if __name__ == "__main__":
    main()
