"""Writes gui/assets/licenses/accesskit-crates.txt: the licenses of the Rust crates inside the library of AccessKit.

    python3 gui/tools/accesskit_licenses.py <accesskit-c>/Cargo.lock

AccessKit (gui/cmake/AccessKit.cmake) is a prebuilt static library: the crates of its Cargo.lock are linked into it, and their
licenses ask to go with every copy of a program that has them. Each crate is downloaded from crates.io, compared with the
checksum of Cargo.lock and read in memory, nothing of it is run nor kept; the same text is written once, with the crates that
have it. To be run again when the version of AccessKit changes; --check only compares the crates with the ones of the file.
Standard library only.
"""

import hashlib
import io
import pathlib
import re
import sys
import tarfile
import time
import tomllib
import urllib.request

OUTPUT = pathlib.Path(__file__).resolve().parent.parent / "assets" / "licenses" / "accesskit-crates.txt"
ADDRESS = "https://static.crates.io/crates/{name}/{name}-{version}.crate"
LICENSE_FILE = re.compile(r"^(licen[sc]e|copying|copyright|notice|unlicense)", re.IGNORECASE)
RULE = "=" * 100

HEADER = """The Rust crates inside the library of AccessKit (accesskit-c {version}), with their licenses.

Written by gui/tools/accesskit_licenses.py from the Cargo.lock of AccessKit: do not edit. The list is the one of every system
AccessKit is built for: the library of one of them has a part of it. The library has the standard library of Rust too
(https://github.com/rust-lang/rust, Copyright (c) The Rust Project Contributors), under the MIT License or the Apache
License 2.0, whose texts are below.
"""


def crates(lock):
    packages = tomllib.loads(lock.read_text(encoding="utf-8"))["package"]
    own = next(p["version"] for p in packages if p["name"] == "accesskit-c")
    return own, [p for p in packages if "source" in p]


def download(package):
    request = urllib.request.Request(ADDRESS.format(**package), headers={"User-Agent": "license-collector"})
    for attempt in range(3):
        try:
            with urllib.request.urlopen(request, timeout=60) as answer:
                data = answer.read()
            break
        except OSError:
            if attempt == 2:
                raise
            time.sleep(5)
    if hashlib.sha256(data).hexdigest() != package["checksum"]:
        sys.exit(f"{package['name']} {package['version']}: not the checksum of Cargo.lock")
    return data


def read(package):
    """The license a crate declares, its authors and the texts of its license files, by name."""
    texts = {}
    manifest = {}
    with tarfile.open(fileobj=io.BytesIO(download(package)), mode="r:gz") as archive:
        for member in archive:
            parts = pathlib.PurePosixPath(member.name).parts
            if not member.isfile() or len(parts) < 2:
                continue
            if parts[1:] == ("Cargo.toml",):
                manifest = tomllib.loads(archive.extractfile(member).read().decode("utf-8"))["package"]
            elif LICENSE_FILE.match(parts[-1]) or parts[1].lower() in ("licenses", "license"):
                text = archive.extractfile(member).read().decode("utf-8", "replace")
                lines = [line.rstrip() for line in text.replace("\f", "").splitlines()]
                texts["/".join(parts[1:])] = "\n".join(lines).strip("\n")
    return manifest, texts


def main():
    arguments = [a for a in sys.argv[1:] if a != "--check"]
    if len(arguments) != 1:
        print(__doc__)
        return 2
    version, packages = crates(pathlib.Path(arguments[0]))
    names = [f"{p['name']} {p['version']}" for p in packages]

    if "--check" in sys.argv:
        written = re.findall(r"^- (\S+ \S+): ", OUTPUT.read_text(encoding="utf-8"), re.MULTILINE)
        if written != names:
            print(f"{OUTPUT.name}: not the crates of this Cargo.lock: run gui/tools/accesskit_licenses.py")
            return 1
        return 0

    listed = []
    by_text = {}
    for package, name in zip(packages, names):
        manifest, texts = read(package)
        # A crate without a license file: its declaration and its authors are all it says.
        note = "" if texts else " (no license file in the crate"
        if note:
            authors = [re.sub(r"\s*<[^>]*>", "", a) for a in manifest.get("authors", [])]
            note += f"; authors: {', '.join(authors)})" if authors else ")"
        listed.append(f"- {name}: {manifest.get('license', manifest.get('license-file', 'no license declared'))}{note}")
        for file, text in texts.items():
            by_text.setdefault(text, []).append(f"{name} ({file})")
        print(listed[-1])
        # crates.io asks for no more than a request per second.
        time.sleep(1)

    parts = [HEADER.format(version=version), "\n".join(listed) + "\n"]
    for text, users in by_text.items():
        parts.append(f"{RULE}\n" + "\n".join(users) + f"\n{RULE}\n\n{text}\n")
    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    OUTPUT.write_text("\n".join(parts), encoding="utf-8", newline="\n")
    print(f"written {OUTPUT}: {len(listed)} crates, {len(by_text)} texts")
    return 0


if __name__ == "__main__":
    sys.exit(main())
