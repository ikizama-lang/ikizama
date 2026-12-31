# The operations of Ikizama in Python, for the twins of the generated programs (T91): written from docs/grammar.md, not
# from the implementation, so that a program that behaves differently says that one of the two is wrong.
import math
import sys
from contextlib import closing

sys.setrecursionlimit(20000)
MIN = -(2**63)
MAX = 2**63 - 1


class Err(Exception):
    def __init__(self, code):
        self.code = code


class Leave(BaseException):
    """`break @label` and `continue @label`."""


class Box:
    __slots__ = ("v",)

    def __init__(self, v):
        self.v = v


def I(n):
    if not MIN <= n <= MAX:
        raise Err("E0501")
    return n


def wrapped(n):
    return (n - MIN) % 2**64 + MIN


def add(a, b):
    return I(a + b)


def sub(a, b):
    return I(a - b)


def mul(a, b):
    return I(a * b)


def neg(a):
    return I(-a)


def div(a, b):
    if b == 0:
        raise Err("E0500")
    q = abs(a) // abs(b)
    return I(q if (a < 0) == (b < 0) else -q)


def mod(a, b):
    if b == 0:
        raise Err("E0500")
    r = abs(a) % abs(b)
    return -r if a < 0 else r


def shl(a, n):
    if not 0 <= n <= 63:
        raise Err("E0512")
    return wrapped(a << n)


def shr(a, n):
    if not 0 <= n <= 63:
        raise Err("E0512")
    return a >> n


def rdiv(a, b):
    if b == 0:
        raise Err("E0500")
    return a / b


def real(n):
    return float(n)


def at(xs, i):
    if not 0 <= i < len(xs):
        raise Err("E0509")
    return xs[i]


def put(xs, i, v):
    if not 0 <= i < len(xs):
        raise Err("E0509")
    xs[i] = v


def pop(xs):
    if not xs:
        raise Err("E0509")
    return xs.pop()


def key(m, k):
    if k not in m:
        raise Err("E0510")
    return m[k]


def substring(s, start, count):
    if start < 0 or count < 0 or start + count > len(s):
        raise Err("E0505")
    return s[start:start + count]


def take(xs, n):
    if n < 0:
        raise Err("E0505")
    return xs[:n]


def drop(xs, n):
    if n < 0:
        raise Err("E0505")
    return xs[n:]


def loop(xs):
    """The elements of a list for a `for` loop: a change of its length is E0511."""
    size = len(xs)
    i = 0
    while True:
        if len(xs) != size:
            raise Err("E0511")
        if i >= size:
            return
        yield xs[i]
        i += 1


def lmap(xs, f):
    return [f(x) for x in loop(xs)]


def lfilter(xs, f):
    return [x for x in loop(xs) if f(x)]


def reduce(xs, start, f):
    for x in loop(xs):
        start = f(start, x)
    return start


def lany(xs, f):
    for x in loop(xs):
        if f(x):
            return True
    return False


def lall(xs, f):
    for x in loop(xs):
        if not f(x):
            return False
    return True


def total(xs):
    return reduce(xs, 0, add)


def distinct(xs):
    return list(dict.fromkeys(xs))


def orelse(x, f):
    return f() if x is None else x


def real_text(x):
    if x != x:
        return "nan"
    if math.isinf(x):
        return "inf" if x > 0 else "-inf"
    mantissa, exponent = ("%r" % x).lower(), 0
    if "e" in mantissa:
        mantissa, exponent = mantissa.split("e")
    sign = "-" if mantissa.startswith("-") else ""
    whole, _, fraction = mantissa.lstrip("-").partition(".")
    digits = whole + fraction
    exponent = int(exponent) + len(whole) - 1
    stripped = digits.lstrip("0")
    exponent -= len(digits) - len(stripped)
    digits = stripped.rstrip("0")
    if not digits:
        return sign + "0"
    scientific = digits[0] + ("." + digits[1:] if len(digits) > 1 else "") + "e%+03d" % exponent
    if exponent >= len(digits) - 1:
        fixed = str(abs(int(x)))
    elif exponent >= 0:
        fixed = digits[:exponent + 1] + "." + digits[exponent + 1:]
    else:
        fixed = "0." + "0" * (-exponent - 1) + digits
    return sign + (fixed if len(fixed) <= len(scientific) else scientific)


def text(v, inside=False):
    if v is None:
        return "none"
    if v is True:
        return "true"
    if v is False:
        return "false"
    if isinstance(v, float):
        return real_text(v)
    if isinstance(v, str):
        return '"' + v.replace("\\", "\\\\").replace('"', '\\"') + '"' if inside else v
    if isinstance(v, list):
        return "[" + ", ".join(text(x, True) for x in v) + "]"
    if isinstance(v, dict):
        return "{" + ", ".join(text(k, True) + ": " + text(x, True) for k, x in v.items()) + "}"
    if isinstance(v, tuple):
        return "(" + ", ".join(text(x, True) for x in v) + ")"
    if isinstance(v, Variant):
        return v.name + ("(" + ", ".join(text(x, True) for x in v.values) + ")" if v.values else "")
    return str(v)


class Variant:
    def __init__(self, name, *values):
        self.name = name
        self.values = values

    def __eq__(self, other):
        return self.name == other.name and self.values == other.values

    def __hash__(self):
        return hash((self.name, self.values))


def show(v):
    sys.stdout.write(text(v) + "\n")


STEPS = 4000
steps = 0


def tick():
    global steps
    steps += 1
    if steps > STEPS:
        raise Err("E0513")


def rmul(a, b):
    return a * b


def setitem(m, k, v):
    m[k] = v


def contains(xs, x):
    return x in xs


def find(xs, f):
    for x in loop(xs):
        if f(x):
            return x
    return None


def first(xs):
    return xs[0] if xs else None


def to_int(s):
    s2 = s[1:] if s[:1] in ("-", "+") else s
    return int(s) if s2.isascii() and s2.isdigit() and MIN <= int(s) <= MAX else None


def mloop(m):
    size, version = len(m), list(m)
    i = 0
    while True:
        if list(m) != version:
            raise Err("E0511")
        if i >= size:
            return
        yield version[i], m[version[i]]
        i += 1
