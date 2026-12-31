#!/usr/bin/env python3
# T51: writes tests/lsp/sessions/*.session, with the positions computed from the files of tests/lsp/workspace (edit the
# sessions here, then: python3 tests/lsp/generate_sessions.py . && IKIZAMA_BLESS=1 <build>/tests/lsp/lsptests).
import json, os, sys
ROOT = sys.argv[1]
WS = os.path.join(ROOT, "tests/lsp/workspace")
OUT = os.path.join(ROOT, "tests/lsp/sessions")

def text(name):
    return open(os.path.join(WS, name), encoding="utf-8").read()

def pos(src, needle, delta=0, n=0):
    i = -1
    for _ in range(n + 1):
        i = src.index(needle, i + 1)
    i += delta
    line = src.count("\n", 0, i)
    col = i - (src.rfind("\n", 0, i) + 1)
    return {"line": line, "character": col}

def end(src):
    return pos(src, src[-1:], 1, src.count(src[-1:]) - 1) if src else {"line": 0, "character": 0}

class Session:
    def __init__(self, name, comment):
        self.name = name
        self.lines = ["# " + l for l in comment.split("\n")]
        self.id = 0
    def raw(self, line):
        self.lines.append(line)
    def comment(self, c):
        self.lines.append("")
        self.lines.extend("# " + l for l in c.split("\n"))
    def msg(self, obj):
        obj = dict({"jsonrpc": "2.0"}, **obj)
        self.lines.append(json.dumps(obj, ensure_ascii=False))
    def req(self, method, params):
        self.id += 1
        self.msg({"id": self.id, "method": method, "params": params})
    def note(self, method, params):
        self.msg({"method": method, "params": params})
    def init(self, capabilities={}):
        self.req("initialize", {"processId": None, "rootUri": "${ROOT}", "capabilities": capabilities})
        self.note("initialized", {})
    def open(self, f):
        self.lines.append("open " + f)
    def openText(self, f, t, version=1):
        self.note("textDocument/didOpen", {"textDocument": {"uri": "${ROOT}/" + f, "languageId": "ikizama", "version": version, "text": t}})
    def change(self, f, version, start, endp, newText):
        self.note("textDocument/didChange", {"textDocument": {"uri": "${ROOT}/" + f, "version": version},
                                             "contentChanges": [{"range": {"start": start, "end": endp}, "text": newText}]})
    def at(self, method, f, p, **extra):
        params = {"textDocument": {"uri": "${ROOT}/" + f}, "position": p}
        params.update(extra)
        self.req(method, params)
    def end(self):
        self.req("shutdown", None)
        self.note("exit", None)
        with open(os.path.join(OUT, self.name + ".session"), "w", encoding="utf-8", newline="\n") as out:
            out.write("\n".join(self.lines) + "\n")

main = text("main.iki"); geo = text("geo.iki"); errors = text("errors.iki")

# --- lifecycle ---
s = Session("lifecycle", "The life of the server: requests before `initialize` and after `shutdown`, unknown methods, wrong\nnotifications and documents (T51).")
s.req("textDocument/hover", {"textDocument": {"uri": "${ROOT}/main.iki"}, "position": {"line": 0, "character": 0}})
s.init()
s.comment("A second initialize, an unknown method, an unknown notification, a cancellation (ignored).")
s.req("initialize", {"rootUri": None, "capabilities": {}})
s.req("unknown/method", {})
s.note("unknown/notification", {})
s.note("$/cancelRequest", {"id": 1})
s.comment("A change of a document that is not open: logged.")
s.change("main.iki", 2, {"line": 0, "character": 0}, {"line": 0, "character": 0}, "x")
s.comment("A file that does not exist, a request without its parameters.")
s.at("textDocument/hover", "missing.iki", {"line": 0, "character": 0})
s.req("textDocument/definition", {})
s.req("shutdown", None)
s.req("textDocument/hover", {"textDocument": {"uri": "${ROOT}/main.iki"}, "position": {"line": 0, "character": 0}})
s.note("exit", None)
with open(os.path.join(OUT, "lifecycle.session"), "w", encoding="utf-8", newline="\n") as o:
    o.write("\n".join(s.lines) + "\n")

# --- diagnostics ---
s = Session("diagnostics", "Diagnostics: of the open documents and of the modules they import, updated by the changes, removed\nwhen a document is closed (T51).")
s.init()
s.comment("main.iki: a warning in it and one in geo.iki (not open: published by main.iki).")
s.open("main.iki")
s.comment("errors.iki: an undefined name (with a suggestion) and an unused variable.")
s.open("errors.iki")
s.comment("Fix the name with an incremental change.")
s.change("errors.iki", 2, pos(errors, "cuont"), pos(errors, "cuont", 5), "count")
s.comment("A syntax error (the whole text replaced), then a scanner error.")
s.note("textDocument/didChange", {"textDocument": {"uri": "${ROOT}/errors.iki", "version": 3}, "contentChanges": [{"text": "var a = (1 +;\n"}]})
s.note("textDocument/didChange", {"textDocument": {"uri": "${ROOT}/errors.iki", "version": 4}, "contentChanges": [{"text": "var a = \"open\n"}]})
s.comment("geo.iki opened and changed: its own diagnostics; main.iki is compiled again and no longer publishes them.")
s.open("geo.iki")
s.change("geo.iki", 2, pos(geo, "w * h"), pos(geo, "w * h", 5), "w * 2")
s.comment("Closed: no diagnostics.")
s.note("textDocument/didClose", {"textDocument": {"uri": "${ROOT}/errors.iki"}})
s.end()

# --- uris ---
s = Session("uris", "A module opened under another way of writing its URI than the one of the server (as `file:///d%3A/x` of VS Code\nfor `file:///D:/x`): it is the same file for the documents that import it.")
s.init()
s.openText("uses.iki", "import \"geo.iki\";\nconst _n = geo::hidden();\n")
s.comment("The server reads the module from the disk, under its own URI.")
s.at("textDocument/definition", "uses.iki", {"line": 1, "character": 18})
s.at("textDocument/hover", "geo.iki", pos(geo, "area("))
s.comment("The module opened with `hidden` exported: uses.iki is compiled again, without the error; the definition is in the\ndocument of the client.")
s.openText("%67eo.iki", geo.replace("fun hidden", "export fun hidden"))
s.at("textDocument/definition", "uses.iki", {"line": 1, "character": 18})
s.comment("Private again.")
s.note("textDocument/didChange", {"textDocument": {"uri": "${ROOT}/%67eo.iki", "version": 2}, "contentChanges": [{"text": geo}]})
s.end()

# --- completion ---
s = Session("completion", "Completion: members after `.` (classes, lists), after `::` (namespaces, modules, libraries), the visible\nnames and the keywords, the files after `import \"` (T51).")
s.init()
s.open("main.iki")
e = end(main)
s.comment("`p.` at the end of the file.")
s.change("main.iki", 2, e, e, "p.")
s.at("textDocument/completion", "main.iki", {"line": e["line"], "character": 2})
s.comment("`p.le`: the same members (the client filters).")
s.change("main.iki", 3, {"line": e["line"], "character": 2}, {"line": e["line"], "character": 2}, "le")
s.at("textDocument/completion", "main.iki", {"line": e["line"], "character": 4})
s.comment("`geo::`, `util::`, `io::`.")
for i, prefix in enumerate(["geo::", "util::", "io::"]):
    s.change("main.iki", 4 + i, {"line": e["line"], "character": 0}, {"line": e["line"] + 1, "character": 0}, prefix)
    s.at("textDocument/completion", "main.iki", {"line": e["line"], "character": len(prefix)})
s.comment("Inside the method: the names visible there and the keywords.")
s.at("textDocument/completion", "main.iki", pos(main, "return this.x"))
s.comment("A list.")
s.openText("list.iki", "var items = [1, 2];\nitems.")
s.at("textDocument/completion", "list.iki", {"line": 1, "character": 6})
s.comment("The files and the directories after `import \"`.")
s.openText("new.iki", "import \"")
s.at("textDocument/completion", "new.iki", {"line": 0, "character": 8})
s.change("new.iki", 2, {"line": 0, "character": 8}, {"line": 0, "character": 8}, "lib/")
s.at("textDocument/completion", "new.iki", {"line": 0, "character": 12})
s.end()

# --- navigation ---
s = Session("navigation", "Hover, definition, references, highlights, the symbols of a document and of the workspace (T51).")
s.init()
s.open("main.iki")
s.comment("Hover: a class with its documentation, a field, a native function, a function of a module, a constant, an\nexpression, nothing.")
s.at("textDocument/hover", "main.iki", pos(main, "Point {", 2))
s.at("textDocument/hover", "main.iki", pos(main, "p.x", 2))
s.at("textDocument/hover", "main.iki", pos(main, "println(util", 3))
s.at("textDocument/hover", "main.iki", pos(main, "area(p.x", 1))
s.at("textDocument/hover", "main.iki", pos(main, "total =", 1))
s.at("textDocument/hover", "main.iki", pos(main, "2.0)", 1))
s.at("textDocument/hover", "main.iki", pos(main, "\n\n", 1))
s.comment("An int literal in another base: its decimal value (T89).")
s.openText("numbers.iki", "const mask = 0xff_ff + 10;\n")
s.at("textDocument/hover", "numbers.iki", {"line": 0, "character": 15})
s.at("textDocument/hover", "numbers.iki", {"line": 0, "character": 24})
s.comment("An int literal where a real is expected, also given to an overload (T90).")
s.openText("reals.iki", "import math;\nconst half : real = 0x10;\nconst most = math::max(0.5, -2);\n")
s.at("textDocument/hover", "reals.iki", {"line": 1, "character": 21})
s.at("textDocument/hover", "reals.iki", {"line": 2, "character": 29})
s.comment("Definition: in another file, a module (its file), a label, a class in a type.")
s.at("textDocument/definition", "main.iki", pos(main, "area(p.x", 1))
s.at("textDocument/definition", "main.iki", pos(main, "geo::area", 1))
s.at("textDocument/definition", "main.iki", pos(main, "@outer;", 2))
s.at("textDocument/definition", "main.iki", pos(main, "Point =", 2))
s.comment("References of the field `x`, with and without the declaration; the highlights of `i`.")
s.at("textDocument/references", "main.iki", pos(main, "x : real", 0), context={"includeDeclaration": True})
s.at("textDocument/references", "main.iki", pos(main, "x : real", 0), context={"includeDeclaration": False})
s.at("textDocument/documentHighlight", "main.iki", pos(main, "i < 3", 0))
s.comment("The structure of main.iki; the symbols of the workspace that match `ar`.")
s.req("textDocument/documentSymbol", {"textDocument": {"uri": "${ROOT}/main.iki"}})
s.req("workspace/symbol", {"query": "ar"})
s.end()

# --- signatures ---
sig = "/// The area of a rectangle.\nfun area(w : real, h : real) : real {\n    return w * h;\n}\nvar a = area("
s = Session("signatures", "Signature help while a call is typed, overloads of a native function (T51).")
s.init()
s.openText("sig.iki", sig)
e = end(sig)
s.at("textDocument/signatureHelp", "sig.iki", e)
s.change("sig.iki", 2, e, e, "1.0, ")
s.at("textDocument/signatureHelp", "sig.iki", {"line": e["line"], "character": e["character"] + 5})
s.change("sig.iki", 3, {"line": e["line"], "character": e["character"] + 5}, {"line": e["line"], "character": e["character"] + 5}, "2.0);\n")
s.comment("After the call: none.")
s.at("textDocument/signatureHelp", "sig.iki", {"line": e["line"] + 1, "character": 0})
s.comment("The overloads of io::println, the one of a string chosen.")
s.openText("print.iki", "import io;\nio::println(\"text\");\n")
s.at("textDocument/signatureHelp", "print.iki", {"line": 1, "character": 13})
s.end()

# --- rename ---
s = Session("rename", "Rename: in the file and in the imported modules, classes in the types, labels, members; the names that\ncannot be renamed and the conflicts (T51).")
s.init()
s.open("main.iki")
s.at("textDocument/prepareRename", "main.iki", pos(main, "total =", 1))
s.at("textDocument/rename", "main.iki", pos(main, "total =", 1), newName="sum")
s.comment("A function of a module: also its declaration in geo.iki.")
s.at("textDocument/rename", "main.iki", pos(main, "area(p.x", 1), newName="surface")
s.comment("A class, also in the type of `p`; a field; a label.")
s.at("textDocument/rename", "main.iki", pos(main, "Point()", 1), newName="Vector")
s.at("textDocument/rename", "main.iki", pos(main, "x : real", 0), newName="px")
s.at("textDocument/rename", "main.iki", pos(main, "@outer:", 1), newName="@loop")
s.comment("Errors: a library function, the module named by its file, a keyword, a reserved word (T55), a label without `@`,\na name already declared in the scope, a name that a use would find elsewhere.")
s.at("textDocument/prepareRename", "main.iki", pos(main, "println(util", 1))
s.at("textDocument/prepareRename", "main.iki", pos(main, "geo::area", 1))
s.at("textDocument/rename", "main.iki", pos(main, "total =", 1), newName="while")
s.at("textDocument/rename", "main.iki", pos(main, "total =", 1), newName="type")
s.at("textDocument/rename", "main.iki", pos(main, "@outer:", 1), newName="loop")
s.at("textDocument/rename", "main.iki", pos(main, "total =", 1), newName="p")
s.comment("Allowed: a parameter with the name of the function (it hides the function in the body).")
s.at("textDocument/rename", "main.iki", pos(main, "n : int", 0), newName="twice")
s.comment("Not allowed: `value` renamed `limit` would hide the variable `limit` used in the function; and the opposite,\na use of `value` would find an inner `limit`.")
conflict = "var limit = 10;\nfun f(value : int) : int {\n    return value + limit;\n}\nfun g(value : int) : int {\n    var limit = 1;\n    return value + limit;\n}\n"
s.openText("conflict.iki", conflict)
s.at("textDocument/rename", "conflict.iki", pos(conflict, "value :", 0), newName="limit")
s.at("textDocument/rename", "conflict.iki", pos(conflict, "limit = 10", 0), newName="value")
s.end()

# --- features ---
s = Session("features", "Semantic tokens, inlay hints of the inferred types (T51).")
s.init()
s.open("main.iki")
s.req("textDocument/semanticTokens/full", {"textDocument": {"uri": "${ROOT}/main.iki"}})
s.req("textDocument/inlayHint", {"textDocument": {"uri": "${ROOT}/main.iki"}, "range": {"start": {"line": 0, "character": 0}, "end": {"line": 100, "character": 0}}})
s.open("errors.iki")
s.end()

# --- fixes (T66) ---
def action(s, f, diagnostics, only=None):
    context = {"diagnostics": diagnostics}
    if only:
        context["only"] = only
    s.req("textDocument/codeAction", {"textDocument": {"uri": "${ROOT}/" + f},
                                      "range": diagnostics[0]["range"] if diagnostics else {"start": {"line": 0, "character": 0}, "end": {"line": 0, "character": 0}},
                                      "context": context})
def diagnostic(src, needle, code, message, severity=1, n=0):
    return {"range": {"start": pos(src, needle, 0, n), "end": pos(src, needle, len(needle), n)}, "severity": severity, "code": code, "message": message}

s = Session("fixes", "The structured fixes: in the data of the diagnostics, as quick fixes, all together (`source.fixAll.ikizama`,\n`ikizama/fixAll`) (T66).")
s.init()
s.open("errors.iki")
unknown = diagnostic(errors, "cuont", "E0200", "undefined variable `cuont`: not found in this scope\nhelp: did you mean `count`?")
unused = diagnostic(errors, "unused", "W0001", "unused variable `unused`\nhelp: if this is intentional, prefix it with an underscore: `_unused`", 2)
s.comment("The actions of the two diagnostics of errors.iki (as the client sends them back): a safe one, preferred, and one to\nreview. None for a diagnostic of another text, nor of another kind.")
action(s, "errors.iki", [unknown, unused])
action(s, "errors.iki", [dict(unknown, range=unused["range"])])
action(s, "errors.iki", [unknown], ["refactor"])
s.comment("All the safe fixes of the file, only when they are asked for; what they show is fixed too (`x.toReal()`).")
several = "fun half(n : real) : real { return n / 2.0; }\nfun main(width : int) {\n    const size : real = widht\n    const text = $\"{half(size)}\";\n}\nmain(1);\n"
s.openText("several.iki", several)
action(s, "several.iki", [], ["source.fixAll"])
action(s, "several.iki", [], ["source.fixAll.ikizama"])
action(s, "several.iki", [], ["source.organizeImports"])
s.comment("Nothing to fix: no action.")
s.openText("right.iki", "import io;\nio::println(1);\n")
action(s, "right.iki", [], ["source.fixAll.ikizama"])
s.comment("A fix in another file: `export` in the module.")
s.openText("shape.iki", "/// Its side.\nfun side() : int {\n    return 2;\n}\n")
user = "import io;\nimport \"shape.iki\";\nio::println(shape::side());\n"
s.openText("user.iki", user)
action(s, "user.iki", [diagnostic(user, "shape::side", "E0212", "`side` is private to module `shape`: not exported\nhelp: mark the declaration with `export` to use it from other modules")])
s.comment("The commands of the editor: a file, a text not saved, the whole workspace (also the files that are not open).")
s.req("ikizama/fixAll", {"textDocument": {"uri": "${ROOT}/several.iki"}})
s.req("ikizama/fixAll", {"textDocument": {"uri": "${ROOT}/right.iki"}})
s.req("ikizama/fixAll", {})
s.end()

# --- robustness ---
s = Session("robustness", "Code being typed and wrong requests: the server answers and goes on (T51).")
s.init()
s.comment("Unicode before the positions (UTF-16), a scanner error, a syntax error.")
uni = "var s = \"😀\"; var n = s;\nvar t = \"open\nvar u = (n\n"
s.openText("unicode.iki", uni)
s.at("textDocument/hover", "unicode.iki", {"line": 0, "character": 23})
s.at("textDocument/completion", "unicode.iki", {"line": 2, "character": 10})
s.comment("Positions out of the text, a change past its end.")
s.at("textDocument/hover", "unicode.iki", {"line": 99, "character": 99})
s.change("unicode.iki", 2, {"line": 50, "character": 0}, {"line": 60, "character": 0}, "var w = 1;\n")
s.at("textDocument/documentSymbol", "unicode.iki", {"line": 0, "character": 0})
s.comment("Every request on an empty document.")
s.openText("empty.iki", "")
for m in ["textDocument/hover", "textDocument/completion", "textDocument/definition", "textDocument/references", "textDocument/signatureHelp", "textDocument/documentHighlight"]:
    s.at(m, "empty.iki", {"line": 0, "character": 0})
s.end()

# --- components (U19) ---
card = text("card.ikui")
snippets = {"textDocument": {"completion": {"completionItem": {"snippetSupport": True}}}}
def completeIn(s, name, body):
    """Opens `name` with the text and completes at its `|`."""
    at = body.index("|")
    plain = body[:at] + body[at + 1:]
    s.openText(name, plain)
    s.at("textDocument/completion", name, pos(plain + "\0", plain[at:at + 1] or "\0", 0, plain[:at].count(plain[at:at + 1])))

s = Session("components", "The components (`.ikui` files): no diagnostics, hover, definition, references and highlights of their\nproperties, signals and objects, outline, tokens, hints, signature help (U19).")
s.init()
s.open("card.ikui")
s.comment("Hover: a component, a property, a signal, the `id` of an object, a property and a handler of the host, the\nhandler of a signal and the one of a property, a property read by its name, one of a group, a class of the host.")
for needle, delta in [("Card :", 1), ("title :", 1), ("opened(clicks", 1), ("caption.text", 1), ("width", 1), ("onClicked", 3), ("onOpened", 3), ("onTitleChanged", 3), ("clicks += 1", 1), ("margin", 1), ("ui::Text {", 5)]:
    s.at("textDocument/hover", "card.ikui", pos(card, needle, delta))
s.comment("Definition: of the property read, of the signal from its handler, of the objects, in each component its own.")
for needle, delta in [("title} (", 1), ("onOpened", 3), ("onTitleChanged", 3), ("caption.text = title", 1), ("caption.text = t;", 1), ("each.title", 1), ("each.title", 6), ("Card {\n        id: first", 1), ("name; }\n}", 1)]:
    s.at("textDocument/definition", "card.ikui", pos(card, needle, delta))
s.comment("References and highlights.")
s.at("textDocument/references", "card.ikui", pos(card, "title :", 1), context={"includeDeclaration": True})
s.at("textDocument/documentHighlight", "card.ikui", pos(card, "clicks :", 1))
s.comment("Outline, tokens, hints (none for the objects and the parameters of the handlers), signature of a signal.")
s.req("textDocument/documentSymbol", {"textDocument": {"uri": "${ROOT}/card.ikui"}})
s.req("textDocument/semanticTokens/full", {"textDocument": {"uri": "${ROOT}/card.ikui"}})
s.req("textDocument/inlayHint", {"textDocument": {"uri": "${ROOT}/card.ikui"}, "range": {"start": {"line": 0, "character": 0}, "end": {"line": 100, "character": 0}}})
s.at("textDocument/signatureHelp", "card.ikui", pos(card, "opened(clicks, ", 15))
s.comment("A program that uses the file: the definition is there; the diagnostics of a wrong component.")
use = "import \"card.ikui\";\nconst one = card::Card();\none.title = \"Two\";\none.opened(1, \"a\");\n"
s.openText("uses.iki", use)
s.at("textDocument/definition", "uses.iki", pos(use, "title", 1))
s.at("textDocument/hover", "uses.iki", pos(use, "Card()", 1))
s.openText("wrong.ikui", "import ui;\ncomponent A : ui::Area {\n    onClickd { }\n    widht: 3.0;\n}\n")
s.comment("Formatting (`.ikui` files have their own syntax).")
s.openText("layout.ikui", "import ui;\ncomponent A:ui::Item{\n  width:1.0;\n    ui::Text{text:\"a\";}\n}\n")
s.req("textDocument/formatting", {"textDocument": {"uri": "${ROOT}/layout.ikui"}, "options": {"tabSize": 4, "insertSpaces": True}})
s.end()

s = Session("components_completion", "The completion in the components: the members that an object can have (properties, groups, handlers,\nobjects), the names in the values, code being typed (U19).")
s.init(snippets)
s.comment("The members of an object.")
completeIn(s, "a.ikui", "import ui;\ncomponent Card : ui::Item {\n    property title : string = \"\";\n    signal opened(times : int);\n}\ncomponent Main : ui::Item {\n    Card { width: 1.0; | }\n}\n")
s.comment("The component itself: also its declarations. A name being typed, on its own line; the handlers of the changes.")
completeIn(s, "b.ikui", "import ui;\ncomponent Main : ui::Item {\n    property title : string = \"\";\n    on|\n    ui::Text { text: \"a\"; }\n}\n")
s.comment("A group; what follows the name is there already.")
completeIn(s, "c.ikui", "import ui;\ncomponent Main : ui::Item {\n    box.|\n}\n")
completeIn(s, "d.ikui", "import ui;\ncomponent Main : ui::Item {\n    wi|d: 1.0;\n}\n")
s.comment("Only objects after a repeater and after `ui::`.")
completeIn(s, "e.ikui", "import ui;\ncomponent Main : ui::Item {\n    for (x in [1]) |\n}\n")
completeIn(s, "f.ikui", "import ui;\ncomponent Main : ui::Item {\n    ui::T|\n}\n")
s.comment("In a value: the values of an enum first, the names of the component, `self` and `parent`; the members of an object.")
completeIn(s, "g.ikui", "import ui;\nenum Side { Left, Right }\ncomponent Card : ui::Item {\n    property side : Side = Side::Left;\n}\ncomponent Main : ui::Item {\n    property title : string = \"\";\n    Card { id: card; side: |; }\n}\n")
completeIn(s, "h.ikui", "import ui;\ncomponent Main : ui::Item {\n    ui::Text { id: caption; text: caption.|; }\n}\n")
s.comment("The object named by `#[container(`.")
completeIn(s, "i.ikui", "import ui;\n#[container(|)]\ncomponent Main : ui::Item {\n    ui::Item { id: content; }\n}\n")
s.end()

s = Session("components_rename", "Rename in the components: a property and a signal with their handlers, an object also in\n`#[container(...)]`; what cannot be done (U19).")
s.init()
s.open("card.ikui")
s.at("textDocument/rename", "card.ikui", pos(card, "title :", 1), newName="caption2")
s.at("textDocument/prepareRename", "card.ikui", pos(card, "onOpened", 3))
s.at("textDocument/rename", "card.ikui", pos(card, "onOpened", 3), newName="shown")
s.at("textDocument/rename", "card.ikui", pos(card, "id: first", 5), newName="front")
s.at("textDocument/rename", "card.ikui", pos(card, "id: each", 5), newName="one")
box = "import ui;\n#[container(content)]\ncomponent Panel : ui::Item {\n    property size : int = 1;\n    ui::Item { id: content; }\n    ui::Area { onClicked(step) { size = step; } }\n}\nconst limit = 3;\ncomponent Other : ui::Item {\n    property most : int = 1;\n    ui::Area { onClicked { most = limit; } }\n}\n"
s.openText("box.ikui", box)
s.at("textDocument/rename", "box.ikui", pos(box, "id: content", 5), newName="inside")
s.comment("Not allowed: the name of a handler, `self`, a name of the same component, a name that a handler declares\n(`size = step`), a name that hides one of the file, a property of the host.")
s.at("textDocument/rename", "card.ikui", pos(card, "title :", 1), newName="onTitle")
s.at("textDocument/rename", "card.ikui", pos(card, "id: first", 5), newName="self")
s.at("textDocument/rename", "card.ikui", pos(card, "title :", 1), newName="clicks")
s.at("textDocument/rename", "box.ikui", pos(box, "size :", 1), newName="step")
s.at("textDocument/rename", "box.ikui", pos(box, "most :", 1), newName="limit")
s.at("textDocument/prepareRename", "card.ikui", pos(card, "width", 1))
s.end()

# --- the designer (U35) ---
s = Session("components_designer", "The requests of the visual editor (`ikui/designer/...`): the objects of a document, the properties of an\nobject with their metadata and values, the palette, the operations as WorkspaceEdits; what is refused (U35).")
s.init()
designer = ("import ui;\n\n"
            "#[ui::palette(\"Cards\", icon = \"square\")]\n"
            "component Card : ui::Item {\n"
            "    #[ui::metadata(\"Text\", minimum = 1.0)]\n"
            "    property title : string = \"Card\";\n"
            "    signal opened();\n\n"
            "    width: 160.0;\n\n"
            "    ui::Text { id: caption; text: title; }\n"
            "    ui::Area {\n"
            "        id: area;\n"
            "        onClicked { caption.text = \"!\"; }\n"
            "    }\n"
            "    for (n in [\"a\", \"b\"]) ui::Text { text: n; }\n"
            "}\n\n"
            "export component Main : ui::Window {\n"
            "    Card { title: \"Main\"; onOpened { } }\n"
            "}\n")
s.openText("designer.ikui", designer)
doc = {"uri": "${ROOT}/designer.ikui"}
s.comment("The objects, the properties of an object and of a component (with their metadata, their values and their\nhandlers), the palette.")
s.req("ikui/designer/model", {"textDocument": doc})
s.req("ikui/designer/properties", {"textDocument": doc, "object": "Card/Text"})
s.req("ikui/designer/properties", {"textDocument": doc, "object": "Main/Card"})
s.req("ikui/designer/palette", {"textDocument": doc})
s.comment("Operations: an object inserted (the one made is told), a property given that names another object (its id is\nmade), an object moved.")
s.req("ikui/designer/apply", {"textDocument": doc, "version": 1, "operation": {"kind": "insert", "place": {"parent": "Card", "index": 1}, "class": "ui::Text"}})
s.req("ikui/designer/apply", {"textDocument": doc, "operation": {"kind": "setProperty", "object": "Card/Text#2", "name": "width", "target": "Card/Area", "value": "width"}})
s.req("ikui/designer/apply", {"textDocument": doc, "operation": {"kind": "move", "object": "Card/Area", "place": {"parent": "Card", "index": 0}}})
s.comment("Refused: what does not compile (an object whose id is used, a property that the class has not), an older\nversion of the document, an object that is not there; an operation that is not one is an error.")
s.req("ikui/designer/apply", {"textDocument": doc, "operation": {"kind": "remove", "object": "Card/Text"}})
s.req("ikui/designer/apply", {"textDocument": doc, "operation": {"kind": "setProperty", "object": "Card/Text", "name": "colour", "value": "none"}})
s.req("ikui/designer/apply", {"textDocument": doc, "version": 0, "operation": {"kind": "remove", "object": "Card/Area"}})
s.req("ikui/designer/apply", {"textDocument": doc, "operation": {"kind": "remove", "object": "Card/Button"}})
s.req("ikui/designer/apply", {"textDocument": doc, "operation": {"kind": "explode"}})
s.req("ikui/designer/properties", {"textDocument": doc, "object": "Nothing"})
s.end()

# --- project ---
PROJECT = os.path.join(ROOT, "tests/lsp/project")

def projectText(name):
    return open(os.path.join(PROJECT, name), encoding="utf-8").read()

app = projectText("main.iki"); shape = projectText("shapes/shape.iki"); square = projectText("shapes/square.iki")
colors = projectText("colors.iki"); notes = projectText("notes.iki"); build = projectText("project.iki")
s = Session("project", "T77c: the files of a project (project/): the libraries used from their sources, the project file.")
s.init()
s.comment("An executable: no library is compiled in build/lib, the ones of the project are read from their sources.")
s.open("main.iki")
s.at("textDocument/hover", "main.iki", pos(app, "squareArea", 2))
s.comment("The definitions are in the sources of the library: a class, a function, a method, the library itself.")
s.at("textDocument/definition", "main.iki", pos(app, "Square(", 2))
s.at("textDocument/definition", "main.iki", pos(app, "squareArea", 2))
s.at("textDocument/definition", "main.iki", pos(app, "area()", 2))
s.at("textDocument/definition", "main.iki", pos(app, "shapes;", 2))
s.at("textDocument/completion", "main.iki", pos(app, "squareArea"))
s.comment("The second file of a library: it sees the names of the first one.")
s.open("shapes/square.iki")
s.at("textDocument/definition", "shapes/square.iki", pos(square, ": Shape", 3))
s.at("textDocument/hover", "shapes/square.iki", pos(square, "this.side * ", 6))
s.at("textDocument/definition", "shapes/square.iki", pos(square, "this.side * ", 6))
s.at("textDocument/definition", "shapes/square.iki", pos(square, ").area()", 3))
s.at("textDocument/references", "shapes/square.iki", pos(square, "Square"), context={"includeDeclaration": True})
s.req("textDocument/documentSymbol", {"textDocument": {"uri": "${ROOT}/shapes/square.iki"}})
s.req("textDocument/semanticTokens/full", {"textDocument": {"uri": "${ROOT}/shapes/square.iki"}})
s.comment("A change of a library, not saved, is seen at once by its users; so is an error (they go on with what it was).")
s.change("shapes/square.iki", 2, pos(square, "squareArea(side : real"), pos(square, "squareArea(side : real", 22), "squareArea(side : string")
s.change("shapes/square.iki", 3, pos(square, "squareArea(side : real"), pos(square, "squareArea(side : string", 0) if "squareArea(side : string" in square else dict(pos(square, "squareArea(side : real"), character=pos(square, "squareArea(side : real")["character"] + 24), "squareArea(side : real")
s.change("shapes/square.iki", 4, pos(square, "squareArea"), pos(square, "squareArea", 6), "area")
s.change("shapes/square.iki", 5, pos(square, "squareArea"), pos(square, "squareArea", 4), "square")
s.comment("A file that no target has sees all the libraries; the test.")
s.open("notes.iki")
s.at("textDocument/definition", "notes.iki", pos(notes, "RED", 1))
s.open("tests/area.iki")
s.req("ikizama/tests", {"textDocument": {"uri": "${ROOT}/tests/area.iki"}})
s.comment("The project of a file.")
s.req("ikizama/project", {"textDocument": {"uri": "${ROOT}/main.iki"}})
s.comment("The project file: the module build, then an error of its evaluation, an error of its types, a library that the\nexecutable no longer lists.")
s.open("project.iki")
s.at("textDocument/hover", "project.iki", pos(build, "executable", 2))
s.change("project.iki", 2, pos(build, '"main.iki"'), pos(build, '"main.iki"', 10), '"../main.iki"')
s.change("project.iki", 3, pos(build, '"main.iki"'), pos(build, '"main.iki"', 13), "12")
s.change("project.iki", 4, pos(build, '"main.iki"'), pos(build, '"main.iki"', 2), '"main.iki"')
last = pos(build, "[shapes]", 1, build.count("[shapes]", 0, build.index("const tests")) - 1)
s.change("project.iki", 5, last, dict(last, character=last["character"] + 6), "colors")
s.change("project.iki", 6, last, dict(last, character=last["character"] + 6), "shapes")
s.comment("Closed with an error on the disk or not, the files go on.")
s.note("textDocument/didClose", {"textDocument": {"uri": "${ROOT}/project.iki"}})
s.end()
