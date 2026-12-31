#!/usr/bin/env python3
"""The notes of a release, from the changelog.

    python3 tools/releasenotes.py v0.9.0          prints the section of the version of ikizama/CHANGELOG.md
    python3 tools/releasenotes.py --check         only checks that the version of the sources can be released

It fails when the tag is not the version of ikizama/CMakeLists.txt, when the changelog has no section with a date for that
version, or when something is still under "Unreleased": what .github/workflows/release.yml wants before it builds anything.
The relative links of the changelog become addresses of the files at that tag, because a page of a release has no folder.
"""

import posixpath
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ADDRESS = "https://github.com/ikizama-lang/ikizama"


def fail(message):
    sys.exit(f"releasenotes: {message}")


def source_version():
    text = (ROOT / "ikizama/CMakeLists.txt").read_text(encoding="utf-8")
    match = re.search(r"^project\(ikizama VERSION (\d+\.\d+\.\d+)", text, re.MULTILINE)
    return match.group(1) if match else fail("no version in ikizama/CMakeLists.txt")


def sections():
    """The title (`0.9.0 — 2026-12-31`) and the text of each section of the changelog."""
    text = (ROOT / "ikizama/CHANGELOG.md").read_text(encoding="utf-8")
    parts = re.split(r"^## (.+)$", text, flags=re.MULTILINE)
    return [(title.strip(), body.strip()) for title, body in zip(parts[1::2], parts[2::2])]


def absolute_links(text, tag):
    def replace(match):
        target = match.group(1)

        if re.match(r"[a-z]+:|#", target):
            return match.group(0)

        path, hash_, anchor = target.partition("#")
        path = posixpath.normpath(posixpath.join("ikizama", path))
        kind = "tree" if (ROOT / path).is_dir() else "blob"
        return f"]({ADDRESS}/{kind}/{tag}/{path}{hash_}{anchor})"

    return re.sub(r"\]\(([^)\s]+)\)", replace, text)


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)

    version = source_version()
    tag = f"v{version}" if sys.argv[1] == "--check" else sys.argv[1]

    if tag != f"v{version}":
        fail(f"the tag is {tag}, the version of ikizama/CMakeLists.txt is {version}")

    notes = None

    for title, body in sections():
        if title.lower().startswith("unreleased") and body:
            fail("the changelog has something under \"Unreleased\": move it under the version")

        if re.fullmatch(re.escape(version) + r" — \d{4}-\d{2}-\d{2}", title):
            notes = body

    if not notes:
        fail(f"the changelog has no section \"## {version} — <year>-<month>-<day>\"")

    if sys.argv[1] != "--check":
        print(absolute_links(notes, tag))


if __name__ == "__main__":
    main()
