"""Random programs, well typed, each written twice: in Ikizama and in Python (T91).

The names of Ikizama are few, so that they hide each other; the ones of Python are all different, and every variable is a
box, so that the closures of the twin keep the variables of their iteration as in Ikizama.
"""
import random

import prelude

INT, REAL, BOOL, STRING, SHAPE = "int", "real", "bool", "string", "Shape"


def LIST(t):
    return ("list", t)


def MAP(k, v):
    return ("map", k, v)


def OPT(t):
    return ("opt", t)


def TUPLE(*ts):
    return ("tuple",) + ts


def FUN(ps, r):
    return ("fun", tuple(ps), r)


def written(t):
    """The type in Ikizama."""
    if isinstance(t, str):
        return t
    if t[0] == "list":
        return "list<%s>" % written(t[1])
    if t[0] == "map":
        return "map<%s, %s>" % (written(t[1]), written(t[2]))
    if t[0] == "opt":
        return written(t[1]) + "?"
    if t[0] == "tuple":
        return "(%s)" % ", ".join(map(written, t[1:]))
    return "(%s) -> %s" % (", ".join(map(written, t[1])), written(t[2]))


class E:
    """An expression in the two languages; const: its value, when the compiler can know it."""

    def __init__(self, iki, py, const=None):
        self.iki, self.py, self.const = iki, py, const


class Var:
    def __init__(self, name, py, type, mutable, const=None):
        self.name, self.py, self.type, self.mutable, self.const = name, py, type, mutable, const


class Generator:
    NAMES = "a b c d x y z n m total item value left right".split()
    VALUES = [INT, INT, INT, REAL, BOOL, STRING, SHAPE, LIST(INT), LIST(STRING), MAP(STRING, INT), MAP(INT, INT),
              TUPLE(INT, STRING), OPT(INT), LIST(LIST(INT)), LIST(TUPLE(INT, STRING)), FUN([INT], INT)]

    def __init__(self, seed):
        self.r = random.Random(seed)
        self.counter = 0
        self.scopes = [[]]
        self.functions = []  # (name, parameters, result, defaults)
        self.generators = []
        self.iki, self.py = [], []
        self.indent = 0
        self.loops = []
        self.result = None  # of the function around
        self.in_function = self.in_finally = self.in_generator = False
        self.depth = 0
        self.flat = 0

    # -- writing ------------------------------------------------------------------------------------------------------
    def line(self, iki=None, py=None):
        if iki is not None:
            self.iki.append("    " * self.indent + iki)
        if py is not None:
            self.py.append("    " * self.py_indent + py)

    py_indent = 0

    def new(self, prefix="v"):
        self.counter += 1
        return "%s%d" % (prefix, self.counter)

    def visible(self):
        seen, out = set(), []
        for scope in reversed(self.scopes):
            for v in reversed(scope):
                if v.name not in seen:
                    seen.add(v.name)
                    out.append(v)
        return out

    def declare(self, type, mutable, avoid="", const=None, pattern=False):
        used = {v.name for v in self.scopes[-1]}
        if pattern:
            # The name of a constant is its value, in a pattern.
            used |= {v.name for scope in self.scopes for v in scope if not v.mutable}
        import re
        words = set(re.findall(r"\w+", avoid))
        names = [n for n in self.NAMES if n not in used and n not in words]
        name = self.r.choice(names) if names else self.new("w")
        v = Var(name, self.new(), type, mutable, const)
        self.scopes[-1].append(v)
        return v

    def pick(self, *options):
        return self.r.choice(options)

    def some_type(self):
        return self.r.choice(self.VALUES)

    # -- expressions --------------------------------------------------------------------------------------------------
    def operation(self, iki, py, *operands):
        """An operation that may fail: when the compiler can compute it, it must not (it would be an error of the
        compiler): then an operand is hidden behind a function."""
        value = None
        if all(o.const is not None for o in operands):
            try:
                value = eval(py % tuple("(%r)" % o.const for o in operands), prelude.__dict__)
            except prelude.Err:
                operands = (self.hide(operands[0]),) + operands[1:]
        return E(iki % tuple(o.iki for o in operands), py % tuple(o.py for o in operands), value)

    def hide(self, e):
        return E("id(%s)" % e.iki, e.py) if e.const is not None else e

    def literal(self, t):
        r = self.r
        if t == INT:
            n = r.choice([0, 1, 2, 3, 5, 7, 10, 63, 64, 100, 255, 1000003, 2**31, 2**62, prelude.MAX]) \
                if r.random() < 0.6 else r.randrange(20)
            if r.random() < 0.2:
                return E("(-%d)" % n, "(-%d)" % n, -n)
            return E(str(n), str(n), n)
        if t == REAL:
            x = r.choice(["0.0", "1.0", "0.5", "2.25", "1000000.0", "0.001", "123456789.125", "0.1"])
            return E(x, x, float(x))
        if t == BOOL:
            b = r.random() < 0.5
            return E("true" if b else "false", str(b), b)
        if t == STRING:
            s = r.choice(["", "a", "b", "ab", "hello", "Zoo", "à la carte", "x y", "日本", "12", "-7"])
            return E('"%s"' % s, '"%s"' % s, s)
        if t == SHAPE:
            kind = r.randrange(3)
            if kind == 0:
                return E("Shape::Empty", "SHAPES[0]")
            if kind == 1:
                a = self.expr(INT)
                return E("Shape::Circle(%s)" % a.iki, "Variant('Shape::Circle', %s)" % a.py)
            a, b = self.expr(INT), self.expr(STRING)
            return E("Shape::Tag(%s, %s)" % (a.iki, b.iki), "Variant('Shape::Tag', %s, %s)" % (a.py, b.py))
        if t[0] == "list":
            items = [self.expr(t[1]) for _ in range(r.randrange(1, 5))]
            return E("[%s]" % ", ".join(i.iki for i in items), "[%s]" % ", ".join(i.py for i in items))
        if t[0] == "map":
            # The keys written are different: the same one twice is a warning, and not what is tried here.
            keys = r.sample(["a", "b", "zz", "k"], r.randrange(1, 4)) if t[1] == STRING else r.sample(range(9), 2)
            items = [(('"%s"' % k) if t[1] == STRING else str(k), self.expr(t[2])) for k in keys]
            return E("{%s}" % ", ".join("%s: %s" % (k, v.iki) for k, v in items),
                     "{%s}" % ", ".join("%s: %s" % (k, v.py) for k, v in items))
        if t[0] == "tuple":
            items = [self.expr(x) for x in t[1:]]
            return E("(%s)" % ", ".join(i.iki for i in items), "(%s)" % ", ".join(i.py for i in items))
        if t[0] == "opt":
            return self.optional(t)
        return self.closure(t)

    def optional(self, t):
        kind = self.r.randrange(4)
        if kind == 0:
            s = self.expr(STRING)
            return E("%s.toIntOrNone()" % self.group(s), "to_int(%s)" % s.py)
        if kind == 1:
            m, k = self.expr(MAP(STRING, INT)), self.expr(STRING)
            return E("%s.getOrNone(%s)" % (self.group(m), k.iki), "%s.get(%s)" % (m.py, k.py))
        if kind == 2:
            xs, f = self.expr(LIST(INT)), self.lambda_(INT, BOOL)
            return E("%s.find(%s)" % (self.group(xs), f.iki), "find(%s, %s)" % (xs.py, f.py))
        xs = self.expr(LIST(INT))
        return E("%s.first()" % self.group(xs), "first(%s)" % xs.py)

    def group(self, e):
        return "(%s)" % e.iki

    def lambda_(self, *types):
        """`(p) => value`, given where its type is expected."""
        *ps, result = types
        self.scopes.append([])
        outside = [v.py for v in self.visible()]
        params = [self.declare(p, False) for p in ps]
        self.depth += 1
        body = self.expr(result)
        self.depth -= 1
        self.scopes.pop()
        inner = "lambda %s: (lambda %s: %s)(%s)" % (
            ", ".join(p.py for p in params), ", ".join(p.py for p in params), body.py,
            ", ".join("Box(%s)" % p.py for p in params))
        return E("(%s) => %s" % (", ".join(p.name for p in params), body.iki),
                 "(lambda %s: (%s))(%s)" % (", ".join(outside), inner, ", ".join(outside)))

    def closure(self, t):
        """`fun (p : T) : R { ... }`: its body in Python is a function written before the statement."""
        maker, outside = self.new("make"), [v.py for v in self.visible()]
        saved = (self.iki, self.indent, self.loops, self.result, self.in_function, self.in_finally, self.in_generator)
        self.iki, self.loops, self.result = [], [], t[2]
        self.in_function, self.in_finally, self.in_generator = True, False, False
        self.scopes.append([])
        params = [self.declare(p, False) for p in t[1]]
        lines_before = self.py
        self.py = []
        self.line(None, "def %s(%s):" % (maker, ", ".join(outside)))
        self.py_indent += 1
        self.line(None, "def f(%s):" % ", ".join(p.py for p in params))
        self.py_indent += 1
        self.indent += 1
        for p in params:
            self.line(None, "%s = Box(%s)" % (p.py, p.py))
        self.depth += 2
        self.line("tick();", "tick()")
        self.statements(self.r.randrange(0, 3))
        value = self.expr(t[2])
        self.line("return %s;" % value.iki, "return %s" % value.py)
        self.depth -= 2
        self.indent -= 1
        self.py_indent -= 1
        self.line(None, "return f")
        self.py_indent -= 1
        self.scopes.pop()
        body, made = self.iki, self.py
        self.iki, self.indent, self.loops, self.result, self.in_function, self.in_finally, self.in_generator = saved
        self.py = lines_before
        self.py.extend(made)
        head = "fun (%s) : %s {" % (", ".join("%s : %s" % (p.name, written(p.type)) for p in params), written(t[2]))
        return E(head + "\n" + "\n".join(body) + "\n" + "    " * self.indent + "}",
                 "%s(%s)" % (maker, ", ".join(outside)))

    def expr(self, t):
        self.depth += 1
        try:
            for _ in range(8):
                e = self.try_expr(t)
                if e is not None:
                    return e
            return self.simple(t)
        finally:
            self.depth -= 1

    def simple(self, t):
        candidates = [v for v in self.visible() if v.type == t]
        if candidates and self.r.random() < 0.8:
            v = self.r.choice(candidates)
            return E(v.name, v.py + ".v", v.const)
        if self.depth > 6 and not isinstance(t, str) and t[0] in ("list", "map"):
            return E("%s()" % self.empty(t), "[]" if t[0] == "list" else "{}")
        return self.literal(t)

    def empty(self, t):
        return {LIST(INT): "noInts", LIST(STRING): "noStrings", MAP(STRING, INT): "noAges", MAP(INT, INT): "noSquares",
                LIST(LIST(INT)): "noRows", LIST(TUPLE(INT, STRING)): "noPairs"}[t]

    def try_expr(self, t):
        r = self.r
        if self.depth > 4 or r.random() < 0.3:
            return self.simple(t)
        if r.random() < 0.08:
            c, a, b = self.expr(BOOL), self.expr(t), self.expr(t)
            if not (isinstance(t, tuple) and t[0] in ("fun",)):
                return E("(if (%s) %s else %s)" % (c.iki, a.iki, b.iki), "(%s if %s else %s)" % (a.py, c.py, b.py),
                         None if c.const is None else a.const if c.const else b.const)
        calls = [f for f in self.functions if f[2] == t]
        if calls and r.random() < 0.25:
            return self.call(r.choice(calls))
        method = getattr(self, "e_" + (t if isinstance(t, str) else t[0]).lower(), None)
        return method(t) if method else self.simple(t)

    def call(self, f):
        name, params, _, defaults = f
        count = len(params)
        while count and defaults[count - 1] is not None and self.r.random() < 0.5:
            count -= 1
        args = [self.expr(p[1]) for p in params[:count]]
        iki = [a.iki for a in args]
        # Named arguments, in any order: they are computed in the order in which they are written.
        if args and self.r.random() < 0.3:
            order = list(range(count))
            self.r.shuffle(order)
            return E("%s(%s)" % (name, ", ".join("%s: %s" % (params[i][0], iki[i]) for i in order)),
                     "%s(%s)" % (name, ", ".join("%s=%s" % (params[i][0], args[i].py) for i in order)))
        return E("%s(%s)" % (name, ", ".join(iki)), "%s(%s)" % (name, ", ".join(a.py for a in args)))

    def small(self):
        """An int that often is a good index, count or shift."""
        if self.r.random() < 0.25:
            return self.expr(INT)
        n = self.r.randrange(3)
        return E(str(n), str(n), n)

    def e_int(self, t):
        r = self.r
        k = r.randrange(24)
        if k < 9:
            op = r.choice([("+", "add(%s, %s)")] * 4 + [("-", "sub(%s, %s)")] * 3 + [("*", "mul(%s, %s)")] * 3 +
                          [("/", "div(%s, %s)"), ("%", "mod(%s, %s)"), ("&", "(%s & %s)"), ("|", "(%s | %s)"),
                           ("^", "(%s ^ %s)"), ("<<", "shl(%s, %s)"), (">>", "shr(%s, %s)")])
            right = self.small() if op[0] in ("<<", ">>") else self.expr(INT)
            return self.operation("(%s " + op[0].replace("%", "%%") + " %s)", op[1], self.expr(INT), right)
        if k == 9:
            return self.operation("(-%s)", "neg(%s)", self.expr(INT))
        if k == 10:
            a = self.expr(INT)
            return E("(~%s)" % a.iki, "(~%s)" % a.py, None if a.const is None else ~a.const)
        if k == 11:
            s = self.expr(STRING)
            return E("%s.length()" % self.group(s), "len(%s)" % s.py)
        if k == 12:
            xs = self.expr(r.choice([LIST(INT), LIST(STRING), MAP(STRING, INT)]))
            return E("%s.length()" % self.group(xs), "len(%s)" % xs.py)
        if k == 13:
            xs, i = self.expr(LIST(INT)), self.small()
            return E("%s[%s]" % (self.group(xs), i.iki), "at(%s, %s)" % (xs.py, i.py))
        if k == 14:
            m, i = self.expr(MAP(STRING, INT)), self.expr(STRING)
            return E("%s[%s]" % (self.group(m), i.iki), "key(%s, %s)" % (m.py, i.py))
        if k == 15:
            m, i, d = self.expr(MAP(INT, INT)), self.expr(INT), self.expr(INT)
            return E("%s.get(%s, %s)" % (self.group(m), i.iki, d.iki), "%s.get(%s, %s)" % (m.py, i.py, d.py))
        if k == 16:
            p = self.expr(TUPLE(INT, STRING))
            return E("%s.0" % self.group(p), "%s[0]" % p.py)
        if k == 17:
            o, d = self.expr(OPT(INT)), self.expr(INT)
            return E("(%s ?? %s)" % (o.iki, d.iki), "orelse(%s, lambda: %s)" % (o.py, d.py))
        if k == 18:
            xs, f, a = self.expr(LIST(INT)), self.lambda_(INT, INT, INT), self.expr(INT)
            return E("%s.reduce(%s, %s)" % (self.group(xs), a.iki, f.iki), "reduce(%s, %s, %s)" % (xs.py, a.py, f.py))
        if k == 19:
            xs = self.expr(LIST(INT))
            return E("%s.sum()" % self.group(xs), "total(%s)" % xs.py)
        if k == 20:
            if self.flat:
                return self.simple(INT)
            f, a = self.expr(FUN([INT], INT)), self.expr(INT)
            return E("%s(%s)" % (self.group(f), a.iki), "%s(%s)" % (f.py, a.py))
        if k == 21:
            return self.match(INT)
        if k == 22:
            o, a = self.object(), self.expr(INT)
            return E("%s.value(%s)" % (o.iki, a.iki), "%s.value(%s)" % (o.py, a.py))
        xs = self.expr(LIST(LIST(INT)))
        return E("%s.flatten().length()" % self.group(xs), "sum(map(len, %s))" % xs.py)

    def object(self):
        a, b = self.expr(INT), self.expr(INT)
        name = self.pick("Base", "Middle", "Leaf")
        return E("%s(%s, %s)" % (name, a.iki, b.iki), "%s(%s, %s)" % (name, a.py, b.py))

    def match(self, t):
        """`match` as a value over an int, a pair or a shape."""
        r = self.r
        arms, tests = [], []
        what = r.choice([INT, TUPLE(INT, STRING), SHAPE])
        value = self.expr(what)
        value = self.hide(value) if what == INT else E("idShape(%s)" % value.iki, value.py) if what == SHAPE else \
            E("idPair(%s)" % value.iki, value.py)

        def arm(pattern, condition, names, guard=False):
            self.scopes.append([])
            bound = []
            for index, type in names:
                v = self.declare(type, False, pattern=True)
                bound.append((v, index))
            text = pattern % tuple(v.name for v, _ in bound)
            args = ", ".join(v.py for v, _ in bound)
            given = ", ".join("Box(%s)" % index for _, index in bound)
            test = condition
            if guard:
                g = self.expr(BOOL)
                text += " if %s" % g.iki
                test = "(%s and (lambda %s: %s)(%s))" % (condition, args, g.py, given)
            body = self.expr(t)
            self.scopes.pop()
            arms.append("%s => %s" % (text, body.iki))
            tests.append((test, "(lambda %s: %s)(%s)" % (args, body.py, given)))

        if what == INT:
            for n in r.sample(range(6), r.randrange(1, 4)):
                arm("%d" % n, "it == %d" % n, [])
            if r.random() < 0.6:
                arm("%s", "True", [("it", INT)], guard=True)
        elif what == SHAPE:
            order = [("Shape::Empty", "it.name == 'Shape::Empty'", []),
                     ("Shape::Circle(%s)", "it.name == 'Shape::Circle'", [("it.values[0]", INT)]),
                     ("Shape::Tag(%s, %s)", "it.name == 'Shape::Tag'", [("it.values[0]", INT), ("it.values[1]", STRING)])]
            r.shuffle(order)
            for pattern, condition, names in order[:r.randrange(1, 3)]:
                arm(pattern, condition, names, guard=r.random() < 0.3)
        else:
            arm("(%s, \"a\")", "it[1] == 'a'", [("it[0]", INT)], guard=r.random() < 0.5)
            arm("(3, %s)", "it[0] == 3", [("it[1]", STRING)])
        arm("_", "True", [])
        py = tests[-1][1]
        for condition, body in reversed(tests[:-1]):
            py = "(%s if %s else %s)" % (body, condition, py)
        return E("(match (%s) { %s })" % (value.iki, ", ".join(arms)), "(lambda it: %s)(%s)" % (py, value.py))

    def e_real(self, t):
        k = self.r.randrange(8)
        if k < 5:
            op = self.pick(("+", "(%s + %s)"), ("-", "(%s - %s)"), ("*", "rmul(%s, %s)"), ("/", "rdiv(%s, %s)"))
            a, b = self.expr(REAL), self.expr(REAL)
            # The divisions by zero of constants are warnings or errors of the compiler.
            return E("(%s %s %s)" % (self.hidden_real(a), op[0], b.iki), op[1] % (a.py, b.py))
        if k == 5:
            a = self.expr(REAL)
            return E("(-%s)" % a.iki, "(-%s)" % a.py)
        a = self.expr(INT)
        return E("%s.toReal()" % self.group(a), "real(%s)" % a.py)

    @staticmethod
    def hidden_real(a):
        return "idReal(%s)" % a.iki

    def e_bool(self, t):
        r = self.r
        k = r.randrange(14)
        if k < 5:
            u = r.choice([INT, INT, STRING, REAL])
            op = r.choice(["<", "<=", ">", ">=", "==", "!="])
            a, b = self.expr(u), self.expr(u)
            return E("(%s %s %s)" % (a.iki, op, b.iki), "(%s %s %s)" % (a.py, op, b.py))
        if k == 5:
            u = r.choice([LIST(INT), MAP(STRING, INT), TUPLE(INT, STRING), SHAPE, LIST(TUPLE(INT, STRING))])
            a, b, op = self.expr(u), self.expr(u), r.choice(["==", "!="])
            return E("(%s %s %s)" % (a.iki, op, b.iki), "(%s %s %s)" % (a.py, op, b.py))
        if k < 9:
            a, b, op = self.expr(BOOL), self.expr(BOOL), r.choice(["and", "or"])
            return E("(%s %s %s)" % (a.iki, op, b.iki), "(%s %s %s)" % (a.py, op, b.py))
        if k == 9:
            a = self.expr(BOOL)
            return E("(!%s)" % a.iki, "(not %s)" % a.py)
        if k == 10:
            xs, x = self.expr(LIST(INT)), self.expr(INT)
            return E("%s.contains(%s)" % (self.group(xs), x.iki), "contains(%s, %s)" % (xs.py, x.py))
        if k == 11:
            xs, f, name = self.expr(LIST(INT)), self.lambda_(INT, BOOL), r.choice(["any", "all"])
            return E("%s.%s(%s)" % (self.group(xs), name, f.iki), "l%s(%s, %s)" % (name, xs.py, f.py))
        if k == 12:
            o = self.expr(OPT(INT))
            return E("(%s == none)" % o.iki, "(%s is None)" % o.py)
        a, b = self.expr(STRING), self.expr(STRING)
        name = r.choice([("contains", "contains(%s, %s)"), ("startsWith", "%s.startswith(%s)")])
        return E("%s.%s(%s)" % (self.group(a), name[0], b.iki), name[1] % (a.py, b.py))

    def e_string(self, t):
        r = self.r
        k = r.randrange(11)
        if k < 3:
            a, b = self.expr(STRING), self.expr(r.choice([STRING, INT]))
            return E("(%s + %s)" % (a.iki, b.iki), "(%s + text(%s))" % (a.py, b.py))
        if k < 6:
            iki, py = "", []
            for _ in range(r.randrange(1, 4)):
                # On one line: no function with a body inside a string.
                self.flat += 1
                part = self.expr(r.choice([INT, STRING, BOOL, REAL, LIST(INT), TUPLE(INT, STRING), LIST(STRING), SHAPE,
                                           MAP(STRING, INT), OPT(INT)]))
                self.flat -= 1
                sep = r.choice(["", " ", "-", "{{"])
                iki += sep + "{(%s)}" % part.iki
                py.append("'%s' + text(%s)" % (sep.replace("{{", "{"), part.py))
            return E('$"%s"' % iki, "(%s)" % " + ".join(py))
        if k == 6:
            a, b, c = self.expr(STRING), self.small(), self.small()
            return E("%s.substring(%s, %s)" % (self.group(a), b.iki, c.iki), "substring(%s, %s, %s)" % (a.py, b.py, c.py))
        if k == 7:
            xs = self.expr(self.pick(LIST(STRING), LIST(INT)))
            return E('%s.join("+")' % self.group(xs), "'+'.join(map(text, %s))" % xs.py)
        if k == 8:
            p = self.expr(TUPLE(INT, STRING))
            return E("%s.1" % self.group(p), "%s[1]" % p.py)
        if k == 9:
            return self.match(STRING)
        a = self.expr(STRING)
        return E("%s.toUpper()" % self.group(a), "%s.upper()" % a.py)

    def e_list(self, t):
        r, u = self.r, t[1]
        k = r.randrange(9)
        xs = self.expr(t)
        if k == 0 and u == INT:
            f = self.lambda_(INT, INT)
            return E("%s.map(%s)" % (self.group(xs), f.iki), "lmap(%s, %s)" % (xs.py, f.py))
        if k == 1 and u == INT:
            a = self.expr(LIST(STRING))
            f = self.lambda_(STRING, INT)
            return E("%s.map(%s)" % (self.group(a), f.iki), "lmap(%s, %s)" % (a.py, f.py))
        if k == 2 and u in (INT, STRING):
            f = self.lambda_(u, BOOL)
            return E("%s.filter(%s)" % (self.group(xs), f.iki), "lfilter(%s, %s)" % (xs.py, f.py))
        if k == 3 and u in (INT, STRING):
            return E("%s.sorted()" % self.group(xs), "sorted(%s)" % xs.py)
        if k == 4:
            n, name = self.small(), r.choice(["take", "drop"])
            return E("%s.%s(%s)" % (self.group(xs), name, n.iki), "%s(%s, %s)" % (name, xs.py, n.py))
        if k == 5:
            return E("%s.reversed()" % self.group(xs), "%s[::-1]" % xs.py)
        if k == 6 and u in (INT, STRING):
            return E("%s.distinct()" % self.group(xs), "distinct(%s)" % xs.py)
        if k == 7 and u == INT and self.generators:
            name = r.choice(self.generators)
            n = self.expr(INT)
            return E("%s(%s).toList()" % (name, n.iki), "list(%s(%s))" % (name, n.py))
        if k == 8 and u == INT:
            m = self.expr(MAP(STRING, INT))
            return E("%s.values()" % self.group(m), "list(%s.values())" % m.py)
        return xs

    # -- statements ---------------------------------------------------------------------------------------------------
    def block(self, count, iki_head, py_head, before=None, after=None):
        self.line(iki_head + " {", py_head + ":")
        self.indent += 1
        self.py_indent += 1
        self.line(None, "pass")
        self.scopes.append([])
        if before:
            before()
        self.statements(count)
        if after:
            after()
        self.scopes.pop()
        self.indent -= 1
        self.py_indent -= 1
        self.line("}")

    def statements(self, count):
        for _ in range(count):
            if self.statement():
                return

    def statement(self):
        """True when nothing can follow it."""
        self.depth += 1
        try:
            deep = self.depth > 5
            kind = self.r.randrange(13 if deep else 26)
            if kind < 4:
                return self.s_declare()
            if kind < 7:
                return self.s_assign()
            if kind < 10:
                return self.s_print()
            if kind < 12:
                return self.s_change()
            if kind == 12:
                return self.s_leave()
            if kind < 16:
                return self.s_if()
            if kind < 21:
                return self.s_loop()
            if kind < 24:
                return self.s_try()
            if kind == 24:
                return self.s_closures()
            return self.s_match()
        finally:
            self.depth -= 1

    def s_declare(self):
        t = self.some_type()
        saved, self.depth = self.depth, min(self.depth, 3) if self.depth < 6 else self.depth
        e = self.literal(t) if t[0] == "fun" else self.expr(t)
        self.depth = saved
        mutable = self.r.random() < 0.6
        v = self.declare(t, mutable, e.iki, None if mutable else e.const)
        self.line("%s %s : %s = %s;" % ("var" if mutable else "const", v.name, written(t), e.iki),
                  "%s = Box(%s)" % (v.py, e.py))

    def s_assign(self):
        # Not the optionals: the type of a variable narrowed by an assignment is another one.
        vs = [v for v in self.visible() if v.mutable and v.type[0] != "opt"]
        if not vs:
            return self.s_print()
        v = self.r.choice(vs)
        e = self.expr(v.type)
        if v.type == INT and self.r.random() < 0.6:
            op, f = self.pick(("+", "add"), ("-", "sub"), ("*", "mul"))
            e = self.hide(e)
            self.line("%s %s= %s;" % (v.name, op, e.iki), "%s.v = %s(%s.v, %s)" % (v.py, f, v.py, e.py))
        else:
            self.line("%s = %s;" % (v.name, e.iki), "%s.v = %s" % (v.py, e.py))

    def s_print(self):
        t = self.pick(INT, INT, REAL, BOOL, STRING, SHAPE, LIST(INT), LIST(STRING), MAP(STRING, INT), MAP(INT, INT),
                      TUPLE(INT, STRING), OPT(INT), LIST(LIST(INT)))
        e = self.expr(t)
        self.line("io::println(%s);" % e.iki, "show(%s)" % e.py)

    def s_change(self):
        """A change of a list or of a map."""
        r = self.r
        vs = [v for v in self.visible() if v.type in (LIST(INT), MAP(STRING, INT), MAP(INT, INT))]
        if not vs:
            return self.s_declare()
        v = r.choice(vs)
        a = self.expr(INT)
        if v.type == LIST(INT):
            k = r.randrange(4)
            if k == 0:
                i = self.small()
                self.line("%s[%s] = %s;" % (v.name, i.iki, a.iki), "put(%s.v, %s, %s)" % (v.py, i.py, a.py))
            elif k == 1:
                self.line("io::println(%s.pop());" % v.name, "show(pop(%s.v))" % v.py)
            else:
                self.line("%s.push(%s);" % (v.name, a.iki), "%s.v.append(%s)" % (v.py, a.py))
        else:
            k = self.expr(v.type[1])
            if r.random() < 0.25:
                self.line("%s.remove(%s);" % (v.name, k.iki), "%s.v.pop(%s, None)" % (v.py, k.py))
            else:
                self.line("%s[%s] = %s;" % (v.name, k.iki, a.iki), "setitem(%s.v, %s, %s)" % (v.py, k.py, a.py))

    def s_leave(self):
        r = self.r
        options = ["panic"]
        if self.loops and not self.in_finally:
            options += ["loop"] * 4
        if self.in_function and not self.in_finally and not self.in_generator:
            options += ["return"] * 2
        k = r.choice(options)
        c = self.expr(BOOL)

        def body():
            if k == "panic":
                self.line('panic("stop");', 'raise Err("E0513")')
            elif k == "return":
                e = self.expr(self.result)
                self.line("return %s;" % e.iki, "return %s" % e.py)
            else:
                label = r.choice(self.loops) if r.random() < 0.5 else None
                word = r.choice(["break", "continue"])
                if label is None:
                    self.line(word + ";", word)
                else:
                    label[word] = True
                    self.line("%s @%s;" % (word, label["name"]), "raise %s_%s" % (word.capitalize(), label["name"]))
        self.block(0, "if (%s)" % c.iki, "if %s" % c.py, before=body)

    def s_if(self):
        c = self.expr(BOOL)
        self.block(self.r.randrange(1, 4), "if (%s)" % c.iki, "if %s" % c.py)
        if self.r.random() < 0.3:
            # In Python the condition of the `elif` may need functions written before it: a nested `if`.
            c = self.simple(BOOL)
            self.block(self.r.randrange(1, 3), "elif (%s)" % c.iki, "elif %s" % c.py)
        if self.r.random() < 0.5:
            self.block(self.r.randrange(1, 4), "else", "else")

    def s_loop(self):
        r = self.r
        label = {"name": self.new("loop")}
        name = label["name"]
        k = r.randrange(6)
        if k == 5 and not self.generators:
            k = 0
        heads = {}
        a = self.expr({0: INT, 1: LIST(INT), 2: MAP(STRING, INT), 3: LIST(TUPLE(INT, STRING)), 4: BOOL, 5: INT}[k])
        # The exceptions of the labels: made always, raised where they are used.
        self.line(None, "class Break_%s(Leave): pass" % name)
        self.line(None, "class Continue_%s(Leave): pass" % name)
        self.line(None, "try:")
        self.py_indent += 1
        self.line(None, "pass")
        item, other = self.new("it"), self.new("it")
        self.scopes.append([])
        declared = []

        def declare(type, value):
            v = self.declare(type, r.random() < 0.3, a.iki)
            declared.append((v, value))
            return v.name

        count = None
        if k == 0:
            low, high = r.randrange(3), r.randrange(1, 6)
            step = r.choice(["", ", 2", ", -1"])
            low, high = (high, low) if step == ", -1" else (low, high)
            iki = "for (%s in range(%d, %d%s))" % (declare(INT, item), low, high, step)
            py = "for %s in range(%d, %d%s)" % (item, low, high, step)
        elif k == 1:
            if r.random() < 0.4:
                i = declare(INT, item + "[0]")
                iki = "for (%s, %s in %s)" % (i, declare(INT, item + "[1]"), a.iki)
                py = "for %s in enumerate(loop(%s))" % (item, a.py)
            else:
                iki = "for (%s in %s)" % (declare(INT, item), a.iki)
                py = "for %s in loop(%s)" % (item, a.py)
        elif k == 2:
            i = declare(STRING, item + "[0]")
            iki = "for (%s, %s in %s)" % (i, declare(INT, item + "[1]"), a.iki)
            py = "for %s in mloop(%s)" % (item, a.py)
        elif k == 3:
            i = declare(INT, item + "[0]")
            iki = "for ((%s, %s) in %s)" % (i, declare(STRING, item + "[1]"), a.iki)
            py = "for %s in loop(%s)" % (item, a.py)
        elif k == 4:
            count = self.new("count")
            self.line("var %s = 0;" % count, "%s = Box(0)" % count)
            iki = "while (%s < %d and %s)" % (count, r.randrange(1, 6), a.iki)
            py = "while %s.v < %s and %s" % (count, iki.split("< ")[1].split(" ")[0], a.py)
        else:
            g = r.choice(self.generators)
            iki = "for (%s in %s(%s))" % (declare(INT, item), g, a.iki)
            other = self.new("gen")
            self.line(None, "with closing(%s(%s)) as %s:" % (g, a.py, other))
            self.py_indent += 1
            py = "for %s in %s" % (item, other)
        self.loops.append(label)
        self.line("@%s: %s {" % (name, iki), py + ":")
        self.indent += 1
        self.py_indent += 1
        self.line("tick();", "tick()")
        for v, value in declared:
            self.line(None, "%s = Box(%s)" % (v.py, value))
        if count:
            self.line("%s += 1;" % count, "%s.v += 1" % count)
        self.line(None, "try:")
        self.py_indent += 1
        self.line(None, "pass")
        self.scopes.append([])
        self.statements(r.randrange(1, 5))
        self.scopes.pop()
        self.py_indent -= 1
        self.line(None, "except Continue_%s:" % name)
        self.line(None, "    pass")
        self.py_indent -= 1
        self.indent -= 1
        self.line("}")
        self.scopes.pop()
        self.loops.pop()
        if r.random() < 0.3:
            self.block(r.randrange(1, 3), "else", "else")
        if k == 5:
            self.py_indent -= 1
        self.py_indent -= 1
        self.line(None, "except Break_%s:" % name)
        self.line(None, "    pass")

    def s_try(self, always=False):
        r = self.r
        self.block(r.randrange(1, 5), "try", "try")
        has_catch = always or r.random() < 0.7
        if has_catch:
            self.line("catch (e) {", "except Err as error:")
            self.indent += 1
            self.py_indent += 1
            code = self.new("code")
            self.line("io::println(e.code);", "show(error.code)")
            self.scopes.append([])
            self.statements(r.randrange(0, 3))
            self.scopes.pop()
            self.indent -= 1
            self.py_indent -= 1
            self.line("}")
        if not has_catch or r.random() < 0.5:
            saved = self.in_finally, self.loops
            self.in_finally, self.loops = True, []
            self.block(r.randrange(1, 3), "finally", "finally")
            self.in_finally, self.loops = saved

    def s_closures(self):
        """The closures made by a loop keep the variables of their iteration."""
        fs = self.new("fs")
        self.line("const %s : list<(int) -> int> = [];" % fs, "%s = []" % fs)
        item = self.new("it")
        self.scopes.append([])
        v = self.declare(INT, True)
        self.line("for (%s in range(0, 3)) {" % v.name, "for %s in range(0, 3):" % item)
        self.indent += 1
        self.py_indent += 1
        self.line(None, "%s = Box(%s)" % (v.py, item))
        f = self.closure(FUN([INT], INT))
        self.line("%s.push(%s);" % (fs, f.iki), "%s.append(%s)" % (fs, f.py))
        self.line("%s += 10;" % v.name, "%s.v = add(%s.v, 10)" % (v.py, v.py))
        self.indent -= 1
        self.py_indent -= 1
        self.line("}")
        self.scopes.pop()
        a = self.expr(INT)
        self.line("for (f in %s) { io::println(f(%s)); }" % (fs, a.iki), "for f in %s: show(f(%s))" % (fs, a.py))

    def s_match(self):
        value = self.expr(SHAPE)
        it = self.new("it")
        self.line("match (idShape(%s)) {" % value.iki, "%s = %s" % (it, value.py))
        self.indent += 1
        arms = [("Shape::Empty", "Shape::Empty", []), ("Shape::Circle", "Shape::Circle(%s)", [INT]),
                ("Shape::Tag", "Shape::Tag(%s, %s)", [INT, STRING])]
        self.r.shuffle(arms)
        word = "if"
        for name, pattern, types in arms:
            self.scopes.append([])
            vs = [self.declare(t, False, pattern=True) for t in types]

            def bind(vs=vs):
                for i, v in enumerate(vs):
                    self.line(None, "%s = Box(%s.values[%d])" % (v.py, it, i))
            self.block(self.r.randrange(1, 3), (pattern % tuple(v.name for v in vs) if vs else pattern) + " =>",
                       "%s %s.name == '%s'" % (word, it, name), before=bind)
            self.scopes.pop()
            word = "elif"
        self.indent -= 1
        self.line("}")

    # -- declarations -------------------------------------------------------------------------------------------------
    def function(self, generator=False):
        name = self.new("gen" if generator else "fun")
        types = [INT] if generator else [self.r.choice(self.VALUES[:-1]) for _ in range(self.r.randrange(0, 4))]
        result = INT if generator else self.r.choice(self.VALUES[:-1])
        params = [("p%d" % i, t) for i, t in enumerate(types)]
        defaults = [None] * len(params)
        if not generator and params and self.r.random() < 0.4 and params[-1][1] in (INT, STRING):
            defaults[-1] = self.literal(params[-1][1])
        iki = ["%s : %s%s" % (p, written(t), " = " + d.iki if d else "") for (p, t), d in zip(params, defaults)]
        py = ["%s%s" % (p, "=" + d.py if d else "") for (p, _), d in zip(params, defaults)]
        self.line("fun %s(%s) : %s {" % (name, ", ".join(iki),
                                         "generator<int>" if generator else written(result)),
                  "def %s(%s):" % (name, ", ".join(py)))
        self.indent += 1
        self.py_indent += 1
        self.scopes.append([])
        for p, t in params:
            v = Var(p, self.new(), t, False)
            self.scopes[-1].append(v)
            self.line(None, "%s = Box(%s)" % (v.py, p))
        self.line("tick();", "tick()")
        self.result = result
        self.in_function, self.in_generator = True, generator
        self.scopes.append([])
        if generator:
            self.generator_body()
        else:
            self.statements(self.r.randrange(1, 6))
            e = self.expr(result)
            self.line("return %s;" % e.iki, "return %s" % e.py)
        self.scopes.pop()
        self.scopes.pop()
        self.in_function = self.in_generator = False
        self.indent -= 1
        self.py_indent -= 1
        self.line("}", "")
        self.line("")
        if generator:
            self.generators.append(name)
        else:
            self.functions.append((name, params, result, defaults))

    def generator_body(self):
        r = self.r
        i = self.new("i")
        limit = r.randrange(1, 5)
        self.line("for (%s in range(0, %d)) {" % (i, limit), "for %s in range(0, %s):" %
                  (i, limit))
        self.indent += 1
        self.py_indent += 1
        self.line("tick();", "tick()")
        guarded = r.random() < 0.6
        if guarded:
            self.line("try {", "try:")
            self.indent += 1
            self.py_indent += 1
        self.scopes.append([])
        self.statements(r.randrange(0, 3))
        e = self.expr(INT)
        self.line("yield %s;" % e.iki, "yield %s" % e.py)
        self.statements(r.randrange(0, 2))
        self.scopes.pop()
        if guarded:
            self.indent -= 1
            self.py_indent -= 1
            self.line("}")
            self.line("finally {", "finally:")
            self.line('    io::println("closing %s");' % i, "    show('closing %s')" % i)
            self.line("}")
        self.indent -= 1
        self.py_indent -= 1
        self.line("}")

    def classes(self):
        for name, parent in (("Base", None), ("Middle", "Base"), ("Leaf", "Middle")):
            self.line("class %s%s {" % (name, " : " + parent if parent else ""),
                      "class %s%s:" % (name, "(%s)" % parent if parent else ""))
            self.indent += 1
            self.py_indent += 1
            if parent is None:
                self.line("protected var first : int;")
                self.line("protected var second : int;")
                self.line("fun init(first : int, second : int) {", "def __init__(self, first, second):")
                self.line("    this.first = first;", "    self.first = first")
                self.line("    this.second = second;", "    self.second = second")
            else:
                self.line("fun init(first : int, second : int) {", "def __init__(self, first, second):")
                order = self.pick(("first", "second"), ("second", "first"))
                self.line("    super.init(%s, %s);" % order, "    super().__init__(%s, %s)" % order)
            self.line("}")
            for method in ("value", "step"):
                if parent and self.r.random() < 0.4:
                    continue
                self.line("%sfun %s(n : int) : int {" % ("override " if parent else "", method),
                          "def %s(self, n):" % method)
                self.indent += 1
                self.py_indent += 1
                self.line("tick();", "tick()")
                terms = [("this.first", "self.first"), ("this.second", "self.second"), ("n", "n"), ("3", "3")]
                if parent:
                    terms.append(("super.%s(n)" % method, "super().%s(n)" % method))
                if method == "value":
                    terms.append(("this.step(n)", "self.step(n)"))
                a, b, c = (self.r.choice(terms) for _ in range(3))
                op, f = self.pick(("+", "add"), ("*", "mul"), ("-", "sub"))
                if self.r.random() < 0.5:
                    self.line("this.first += %s;" % a[0], "self.first = add(self.first, %s)" % a[1])
                self.line("return %s %s (%s %s %s);" % (a[0], op, b[0], "+", c[0]),
                          "return %s(%s, add(%s, %s))" % (f, a[1], b[1], c[1]))
                self.indent -= 1
                self.py_indent -= 1
                self.line("}")
            self.indent -= 1
            self.py_indent -= 1
            self.line("}", "")

    HEAD_IKI = """import io;

enum Shape {
    Empty,
    Circle(int),
    Tag(int, string),
}

var steps = 0;

// The limit of the steps of the program: beyond it every step is an error.
fun tick() {
    steps += 1;

    if (steps > 4000) {
        panic("too many steps");
    }
}

// The compiler does not know the value of a call.
fun id(n : int) : int { return n; }
fun idReal(x : real) : real { return x; }
fun idShape(shape : Shape) : Shape { return shape; }
fun idPair(pair : (int, string)) : (int, string) { return pair; }
fun noInts() : list<int> { return []; }
fun noStrings() : list<string> { return []; }
fun noAges() : map<string, int> { return {}; }
fun noSquares() : map<int, int> { return {}; }
fun noRows() : list<list<int>> { return []; }
fun noPairs() : list<(int, string)> { return []; }
"""
    HEAD_PY = "from prelude import *\nSHAPES = [Variant('Shape::Empty')]\n"

    def program(self):
        self.classes()
        for _ in range(self.r.randrange(1, 4)):
            self.function()
            if self.r.random() < 0.6:
                self.function(generator=True)
        for _ in range(self.r.randrange(4, 10)):
            self.s_try(always=True) if self.r.random() < 0.7 else self.statement()
        return (self.HEAD_IKI + "\n" + "\n".join(self.iki) + "\n", self.HEAD_PY + "\n".join(self.py) + "\n")


if __name__ == "__main__":
    import sys
    iki, py = Generator(int(sys.argv[1])).program()
    print(iki if len(sys.argv) < 3 else py)
