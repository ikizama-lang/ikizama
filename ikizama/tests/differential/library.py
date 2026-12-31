#!/usr/bin/env python3
"""T91: the standard library compared with the one of Python on random values.

    library.py --build-dir <dir> [--count 3] [--seed 1] [--keep <folder>]

For each seed a program of some thousands of calls (paths, hashes, encodings, regular expressions, JSON) prints a line for
each call; here is what Python answers to the same question. The seeds of IKIZAMA_DIFFERENTIAL (`first-last`) are used too.
"""
import argparse
import base64
import hashlib
import hmac
import json
import math
import os
import posixpath
import random
import re
import sys
import tempfile
import urllib.parse
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from differential import execute, tool  # noqa: E402

PRELUDE = """import io;
import path;
import hash;
import encoding;
import regex;
import json;
import utf8;

// A text by its code points, so that every line of the output is ASCII.
fun shown(text : string) : string {
    return utf8::codePoints(text).join(".");
}

fun groups(found : regex::Match) : string {
    return found.groups().map((x) => if (x is string) shown(x) else "none").join("|");
}

fun outcome(f : () -> string) : string {
    try {
        return f();
    }
    catch (e) {
        return e.code;
    }
}

fun hexOf(data : bytes | error) : string {
    return if (data is error) data.code else encoding::hexEncode(data);
}

fun textOf(text : string | error) : string {
    return if (text is error) text.code else shown(text);
}

fun jsonOf(value : json::Value | error) : string {
    return if (value is error) value.code else shown(json::stringify(value));
}

"""


def shown(text):
    return ".".join(str(ord(c)) for c in text)


def literal(text):
    return '"' + "".join(c if c.isascii() and c.isalnum() or c in " .,/" else "\\u{%x}" % ord(c) for c in text) + '"'


def bytes_literal(data):
    return 'b"' + "".join("\\x%02x" % c for c in data) + '"'


class Questions:
    def __init__(self, seed):
        self.random = random.Random(seed)
        self.items = []

    def ask(self, code, answer):
        self.items.append((code, answer))

    def pick(self, *values):
        return self.random.choice(values)

    # Paths

    def path(self):
        r = self.random
        parts = [self.pick("a", "b", ".", "..", "c.txt", "x.tar.gz", ".profile", "..a", "a.", "", "日", "a b")
                 for _ in range(r.randint(0, 5))]
        return ("/" if r.random() < 0.35 else "") + "/".join(parts) + ("/" if r.random() < 0.2 else "")

    def paths(self):
        path, other = self.path(), self.path()
        p, o = literal(path), literal(other)
        self.ask("shown(path::normalize(%s))" % p, shown(normalized(path)))
        name = posixpath.basename(path.rstrip("/"))
        stem, extension = (name, "") if name in (".", "..") else posixpath.splitext(name)
        self.ask("shown(path::basename(%s))" % p, shown(name))
        self.ask("shown(path::extension(%s))" % p, shown(extension))
        self.ask("shown(path::stem(%s))" % p, shown(stem))

        if other:
            self.ask("shown(path::join(%s, %s))" % (p, o), shown(posixpath.join(path, other)))

        # Where one of the two starts above the current folder Python looks at the disk.
        above = normalized(path).startswith("..") or normalized(other).startswith("..")
        if path.startswith("/") == other.startswith("/") and not above:
            relative = posixpath.relpath(normalized(path), normalized(other))
            self.ask("shown(path::relative(%s, %s))" % (p, o), shown(relative))

    # Hashes and encodings

    def hashes(self, size):
        data = self.random.randbytes(size)
        key = self.random.randbytes(self.pick(0, 1, 63, 64, 65, 130))
        d = bytes_literal(data)
        for name in ("md5", "sha1", "sha256", "sha512"):
            self.ask("hexOf(hash::%s(%s))" % (name, d), hashlib.new(name, data).hexdigest())
        self.ask("hexOf(hash::hmacSha256(%s, %s))" % (bytes_literal(key), d), hmac.new(key, data, "sha256").hexdigest())
        self.ask("hash::crc32(%s).toString()" % d, str(zlib.crc32(data)))

    def encodings(self, size):
        data = self.random.randbytes(size)
        d = bytes_literal(data)
        for encode, decode, option, text in (
                ("base64Encode", "base64Decode", "", base64.b64encode(data).decode()),
                ("base64Encode", "base64Decode", ", url: true", base64.urlsafe_b64encode(data).decode().rstrip("=")),
                ("base32Encode", "base32Decode", "", base64.b32encode(data).decode()),
                ("hexEncode", "hexDecode", "", data.hex())):
            self.ask("encoding::%s(%s%s)" % (encode, d, option), text)
            self.ask("hexOf(encoding::%s(%s%s))" % (decode, literal(text), option), data.hex())
        text = "".join(self.pick(*"aZ0-_.~ &+%/é日😀\0") for _ in range(size % 20))
        self.ask("shown(encoding::urlEncode(%s))" % literal(text), shown(urllib.parse.quote(text, safe="-_.~")))
        self.ask("textOf(encoding::urlDecode(%s))" % literal(urllib.parse.quote(text)), shown(text))

    # Regular expressions

    def pattern(self, depth=0):
        kind = self.random.randrange(13)
        inside = lambda: self.pattern(depth + 1)
        if depth > 3 or kind < 3:
            return self.pick("a", "b", "c")
        if kind == 3:
            return self.pick("[ab]", "[^a]", ".", "[a-c]", "\\b", "日", "\\.")
        if kind == 4:
            return "(" + inside() + ")"
        if kind == 5:
            return "(?:" + inside() + "|" + inside() + ")"
        if kind in (6, 7):
            return "(?:" + inside() + ")" + self.pick("?", "{2}", "{1,2}", "??")
        if kind == 8:
            return self.pick("a", "b") + self.pick("*", "+", "*?", "+?")
        if kind == 9:
            return self.pick("(?=", "(?!") + inside() + ")"
        return inside() + inside()

    def expressions(self):
        pattern = self.pattern()
        text = "".join(self.pick(*"aaabbbc.日😀\n ") for _ in range(self.random.randint(0, 12)))
        compiled = re.compile(pattern)
        found = matches(compiled, text)
        r, t = "regex::Regex(%s)" % literal(pattern), literal(text)
        self.ask('%s.findAll(%s).map((m) => $"{m.start}-{m.end}:{groups(m)}").join(" ")' % (r, t),
                 " ".join("%d-%d:%s" % (m.start(), m.end(), "|".join("none" if g is None else shown(g) for g in m.groups()))
                          for m in found))
        self.ask("%s.matches(%s).toString()" % (r, t), str(compiled.fullmatch(text) is not None).lower())
        replaced, position = "", 0
        for m in found:
            replaced += text[position:m.start()] + "<" + m[0] + ">"
            position = m.end()
        self.ask('shown(%s.replace(%s, "<$0>"))' % (r, t), shown(replaced + text[position:]))

    # JSON

    def value(self, depth=0):
        kind = self.random.randrange(9 if depth < 4 else 6)
        size = self.random.randint(0, 4)
        if kind == 0:
            return None
        if kind == 1:
            return self.random.random() < 0.5
        if kind == 2:
            return self.pick(0, -1, 2**63 - 1, -2**63, self.random.randrange(10**6))
        if kind == 3:
            return self.pick(0.5, -1.25, 1e300, 1e-7, 123456.75, -0.001)
        if kind in (4, 5):
            return "".join(self.pick(*'ab"\\/\n\t\x01é日😀\u2028') for _ in range(size))
        if kind in (6, 7):
            return [self.value(depth + 1) for _ in range(size)]
        return {"".join(self.pick(*'xyz"é') for _ in range(size % 3)): self.value(depth + 1) for _ in range(size)}

    def json(self, broken):
        r = self.random
        text = json.dumps(self.value(), ensure_ascii=r.random() < 0.5, indent=self.pick(None, None, 1))
        if broken:
            for _ in range(r.randint(1, 2)):
                i = r.randrange(len(text) + 1)
                text = self.pick(text[:i] + text[i + 1:], text[:i] + self.pick(*'{}[],:"\\ 0-.eE1u\n\x01\t') + text[i:])
        try:
            value = strict_json(text)
        except ValueError:
            value = ValueError
        # Half a surrogate pair is U+FFFD in Ikizama and a character of its own in Python; -0 is the int 0.
        if not has_surrogates(value) and "-0" not in text:
            self.ask("jsonOf(json::parse(%s))" % literal(text), "E0525" if value is ValueError else Json(value))

    def make(self):
        for _ in range(100):
            self.paths()
        for size in (*range(0, 70), 111, 112, 113, 119, 120, 127, 128, 129, 200):
            self.hashes(size)
            self.encodings(size)
        for _ in range(400):
            self.expressions()
        for i in range(400):
            self.json(broken=i % 2 == 1)
        return self.items


class Json:
    """The value of a text in JSON: any text of an equal value is the right answer."""

    def __init__(self, value):
        self.value = value

    def __eq__(self, answer):
        try:
            return equal(self.value, strict_json("".join(chr(int(c)) for c in answer.split("."))))
        except ValueError:
            return False

    def __str__(self):
        return repr(self.value)


def equal(a, b):
    if type(a) is not type(b):
        return False
    if isinstance(a, list):
        return len(a) == len(b) and all(map(equal, a, b))
    if isinstance(a, dict):
        return a.keys() == b.keys() and all(equal(a[k], b[k]) for k in a)
    return a == b


def strict_json(text):
    """As the standard says: no NaN, no infinity; an int that does not fit in 64 bits is a real."""
    def refused(_):
        raise ValueError

    def integer(digits):
        return int(digits) if -2**63 <= int(digits) < 2**63 else real(digits)

    def real(digits):
        return float(digits) if math.isfinite(float(digits)) else refused(digits)

    return json.loads(text, parse_constant=refused, parse_int=integer, parse_float=real)


def has_surrogates(value):
    if isinstance(value, str):
        return any(0xD800 <= ord(c) < 0xE000 for c in value)
    if isinstance(value, list):
        return any(map(has_surrogates, value))
    return isinstance(value, dict) and any(has_surrogates(x) for item in value.items() for x in item)


def normalized(path):
    # POSIX leaves the meaning of two slashes at the start to the system.
    return re.sub("^//", "/", posixpath.normpath(path))


def matches(pattern, text):
    """As ICU, Java and JavaScript: after an empty match the search goes on from the next character (Python looks for one
    that is not empty in the same place)."""
    found, position = [], 0
    while position <= len(text) and (m := pattern.search(text, position)):
        found.append(m)
        position = m.end() + (m.end() == m.start())
    return found


def check(seed, dev, folder):
    questions = Questions(seed).make()
    program = folder / ("library-%d.iki" % seed)
    program.write_text(PRELUDE + "".join("io::println(outcome(() => %s));\n" % code for code, _ in questions),
                       encoding="utf-8")
    code, out, err = execute([dev, "run", "--timeout", "120", program])
    if code != 0:
        sys.exit("seed %d: exit code %d\n%s" % (seed, code, err[:3000]))
    different = [(q, want, got) for (q, want), got in zip(questions, out.split("\n")) if want != got]
    for question, want, got in different[:10]:
        print("seed %d: %s\n    Python  %s\n    Ikizama %s" % (seed, question, want, got))
    return len(questions), len(different)


def main():
    arguments = argparse.ArgumentParser()
    arguments.add_argument("--build-dir", type=Path, required=True)
    arguments.add_argument("--count", type=int, default=3)
    arguments.add_argument("--seed", type=int, default=1)
    arguments.add_argument("--keep", type=Path)
    options = arguments.parse_args()
    seeds = range(options.seed, options.seed + options.count)
    if wanted := os.environ.get("IKIZAMA_DIFFERENTIAL"):
        first, last = wanted.split("-")
        seeds = range(int(first), int(last) + 1)
    dev = tool(options.build_dir, "ikizama-dev")
    with tempfile.TemporaryDirectory() as temporary:
        folder = options.keep or Path(temporary)
        folder.mkdir(parents=True, exist_ok=True)
        results = [check(seed, dev, folder) for seed in seeds]
    print("%d calls, %d different" % (sum(r[0] for r in results), sum(r[1] for r in results)))
    return 1 if any(r[1] for r in results) else 0


if __name__ == "__main__":
    sys.exit(main())
