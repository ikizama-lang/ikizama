#include <ikizama/core/compiler/foreign.h>

#include <algorithm>
#include <map>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

namespace {

using foreign::Name;
using Safety = Fix::Safety;
using Table = std::map<std::string, Name, std::less<>>;

std::optional<Name> find(const Table& table, std::string_view name)
{
    const auto it = table.find(name);
    return it != table.end() ? std::optional(it->second) : std::nullopt;
}

Name only(const char* help)
{
    return Name{{}, help};
}

Name review(const char* replacement, const char* help = "")
{
    return Name{replacement, help, Safety::Maybe};
}

constexpr const char* PRINTING = "printing is `io::println(value);`, after `import io;` at the start of the file";
constexpr const char* INDEXED_LOOP = "a loop gives the index too: `for (i, x in values) { ... }`";
constexpr const char* ANY_TYPE =
    "there is no type for any value: write a union such as `int | string`, or a type parameter (`fun f<T>(x : T)`)";

} // namespace

std::optional<Name> foreign::value(std::string_view name)
{
    static const Table table{
        {"null", {"none"}},
        {"nil", {"none"}},
        {"None", {"none"}},
        {"NULL", {"none"}},
        {"Null", {"none"}},
        {"nullptr", {"none"}},
        {"undefined", {"none"}},
        {"True", {"true"}},
        {"TRUE", {"true"}},
        {"False", {"false"}},
        {"FALSE", {"false"}},
        {"NaN", only("not a number is `math::NAN`, after `import math;`")},
        {"Infinity", only("infinity is `math::INFINITY`, after `import math;`")},
        {"console", only(PRINTING)},
        {"System", only(PRINTING)},
        {"Console", only(PRINTING)},
        {"fmt", only(PRINTING)},
        {"cout", only(PRINTING)},
        {"sys", only("the arguments of the program are `os::args()`, after `import os;`")},
        {"process",
         only("the arguments of the program are `os::args()`, the environment `os::env(name)`, after `import os;`")},
        {"Math",
         only("the mathematical functions are those of the library `math`: `math::sqrt(x)`, after `import math;`")},
        {"JSON", only("JSON is read and written by the library `json`: `json::parse(text)`, after `import json;`")},
        {"pass", only("an empty block is written `{ }`")},
    };
    return find(table, name);
}

std::optional<Name> foreign::type(std::string_view name)
{
    static const Table table{
        {"float", {"real"}},
        {"double", {"real"}},
        {"Float", {"real"}},
        {"Double", {"real"}},
        {"f32", {"real"}},
        {"f64", {"real"}},
        {"float32", {"real"}},
        {"float64", {"real"}},
        {"number", review("real", "a number is an `int` or a `real`")},
        {"Number", review("real", "a number is an `int` or a `real`")},
        {"Int", {"int"}},
        {"Integer", {"int"}},
        {"integer", {"int"}},
        {"long", {"int"}},
        {"Long", {"int"}},
        {"short", {"int"}},
        {"i8", {"int"}},
        {"i16", {"int"}},
        {"i32", {"int"}},
        {"i64", {"int"}},
        {"isize", {"int"}},
        {"u8", {"int"}},
        {"u16", {"int"}},
        {"u32", {"int"}},
        {"u64", {"int"}},
        {"usize", {"int"}},
        {"int32", {"int"}},
        {"int64", {"int"}},
        {"uint", {"int"}},
        {"uint32", {"int"}},
        {"uint64", {"int"}},
        {"size_t", {"int"}},
        {"boolean", {"bool"}},
        {"Boolean", {"bool"}},
        {"Bool", {"bool"}},
        {"String", {"string"}},
        {"str", {"string"}},
        {"Str", {"string"}},
        {"char", {"string", "a character is a `string` of one character"}},
        {"Char", {"string", "a character is a `string` of one character"}},
        {"Character", {"string", "a character is a `string` of one character"}},
        {"rune", {"string", "a character is a `string` of one character"}},
        {"null", {"none"}},
        {"nil", {"none"}},
        {"None", {"none"}},
        {"undefined", {"none"}},
        {"void", {"none", "a function that returns nothing has no return type: `fun f() { ... }`"}},
        {"Void", {"none", "a function that returns nothing has no return type: `fun f() { ... }`"}},
        {"Unit", {"none", "a function that returns nothing has no return type: `fun f() { ... }`"}},
        {"unit", {"none", "a function that returns nothing has no return type: `fun f() { ... }`"}},
        {"List", {"list"}},
        {"Vec", {"list"}},
        {"vector", {"list"}},
        {"Vector", {"list"}},
        {"Array", {"list"}},
        {"array", {"list"}},
        {"ArrayList", {"list"}},
        {"MutableList", {"list"}},
        {"Map", {"map"}},
        {"dict", {"map"}},
        {"Dict", {"map"}},
        {"Dictionary", {"map"}},
        {"HashMap", {"map"}},
        {"BTreeMap", {"map"}},
        {"MutableMap", {"map"}},
        {"unordered_map", {"map"}},
        {"Record", {"map"}},
        {"Set", {"set"}},
        {"HashSet", {"set"}},
        {"MutableSet", {"set"}},
        {"unordered_set", {"set"}},
        {"Deque", {"deque"}},
        {"VecDeque", {"deque"}},
        {"Queue", {"deque"}},
        {"PriorityQueue", {"heap"}},
        {"BinaryHeap", {"heap"}},
        {"Generator", {"generator"}},
        {"Iterator", review("generator")},
        {"Iterable", review("generator")},
        {"Error", {"error"}},
        {"Exception", {"error"}},
        {"byte", review("int", "a byte is an `int`, a sequence of them is `bytes`")},
        {"Bytes", {"bytes"}},
        {"bytearray", {"bytes"}},
        {"Uint8Array", {"bytes"}},
        {"Optional", only("a value that may be missing has the type `T?`, for example `int?`")},
        {"Result", only("a function that can fail returns `T | error`, for example `int | error`")},
        {"any", only(ANY_TYPE)},
        {"Any", only(ANY_TYPE)},
        {"object", only(ANY_TYPE)},
        {"Object", only(ANY_TYPE)},
        {"dynamic", only(ANY_TYPE)},
        {"unknown", only(ANY_TYPE)},
        {"Function", only("the type of a function has its parameters and its result: `(int, string) -> bool`")},
        {"Callable", only("the type of a function has its parameters and its result: `(int, string) -> bool`")},
        {"Promise", only("there are no asynchronous functions: write the type of the value itself")},
        {"Future", only("there are no asynchronous functions: write the type of the value itself")},
    };
    return find(table, name);
}

const foreign::Container* foreign::container(std::string_view type)
{
    static const std::map<std::string, Container, std::less<>> table{
        {"list",
         {"[]",
          "a list is written `[1, 2]`; an empty one, `[]`, takes its type from where it goes: `var xs : list<int> = [];`"}},
        {"map",
         {"{}",
          "a map is written `{\"a\": 1}`; an empty one, `{}`, takes its type from where it goes: `var m : map<string, int> = "
          "{};`"}},
        {"set",
         {"{}",
          "a set is written `{1, 2}`, or made from a list with `values.toSet()`; an empty one, `{}`, takes its type from "
          "where it goes: `var s : set<int> = {};`"}},
        {"deque", {"[]", "a deque is written as a list, where its type is: `var line : deque<int> = [];`"}},
        {"heap", {"[]", "a heap is written as a list, where its type is: `var tasks : heap<int> = [];`"}},
    };
    const auto found = table.find(type);
    return found == table.end() ? nullptr : &found->second;
}

std::optional<Name> foreign::function(std::string_view name)
{
    static const Table table{
        {"len", {"length"}},
        {"size", {"length"}},
        {"count", {"length"}},
        {"str", {"toString"}},
        {"String", {"toString"}},
        {"repr", {"toString"}},
        {"float", {"toReal"}},
        {"Float", {"toReal"}},
        {"double", {"toReal"}},
        {"Double", {"toReal"}},
        {"parseFloat", {"toReal"}},
        {"Number", review("toReal")},
        {"parseInt", {"toInt"}},
        {"Int", review("toInt")},
        {"sorted", {"sorted"}},
        {"reversed", {"reversed"}},
        {"sum", {"sum"}},
        {"enumerate", only(INDEXED_LOOP)},
        {"zip", only("two lists are joined by a method: `a.zip(b)`")},
        {"map", only("it is a method: `values.map((x) => ...)`")},
        {"filter", only("it is a method: `values.filter((x) => ...)`")},
        {"isinstance", only("the type of a value is tested with `is`: `if (x is int) { ... }`")},
        {"printf", only("a formatted text is an interpolated string: `io::println($\"{x:.2}\");`, after `import io;`")},
        {"sprintf", only("a formatted text is an interpolated string: `$\"{x:.2}\"`")},
        {"open", only("files are read by the library `fs`: `fs::readFile(path)`, after `import fs;`")},
        {"require", only("a library is imported with `import io;`, a file with `import \"file.iki\";`")},
        {"Some", only("a value that may be missing has no wrapper: write the value itself, or `none`")},
        {"Ok", only("a result has no wrapper: return the value itself, or `error(\"...\")`")},
        {"Err", {"error", "an error is made with `error(\"...\")`", Safety::Maybe}},
        {"Error", {"error", "an error is made with `error(\"...\")`"}},
        {"Exception", {"error", "an error is made with `error(\"...\")`"}},
        {"not", {"!", "the negation is `!`: `!(a and b)`"}},
        {"super", only("the constructor of the base class is `super.init(...)`")},
    };
    return find(table, name);
}

std::optional<Name> foreign::method(std::string_view name, const std::vector<std::string>& known)
{
    struct Method
    {
        // The first one that the value has.
        std::vector<const char*> names;
        const char* help = "";
        Safety safety = Safety::Safe;
    };
    static const std::map<std::string, Method, std::less<>> table{
        {"append", {{"push", "add"}}},
        {"add", {{"push"}}},
        {"push_back", {{"push"}}},
        {"pushBack", {{"push"}}},
        {"emplace_back", {{"push"}}},
        {"addLast", {{"push"}}},
        {"enqueue", {{"push"}}},
        {"insert", {{"add"}, "an entry of a map is written `m[key] = value;`"}},
        {"put", {{}, "an entry of a map is written `m[key] = value;`"}},
        {"set", {{}, "an element is written `values[key] = value;`"}},
        {"get", {{}, "an element is read with `values[index]`"}},
        {"at", {{}, "an element is read with `values[index]`"}},
        {"charAt", {{}, "the characters of a string are `s.characters()`, a part of it `s.substring(start, count)`"}},
        {"extend", {{"pushAll", "addAll"}}},
        {"addAll", {{"pushAll"}}},
        {"push_front", {{"pushFront"}}},
        {"unshift", {{"pushFront"}, "a value goes first with `values.insert(0, value)`"}},
        {"shift", {{"popFront"}, "the first element is taken with `values.removeAt(0)`"}},
        {"size", {{"length"}}},
        {"len", {{"length"}}},
        {"count", {{"length"}}},
        {"getLength", {{"length"}}},
        {"includes", {{"contains"}}},
        {"has", {{"contains"}}},
        {"include", {{"contains"}}},
        {"containsKey", {{"contains"}}},
        {"contains_key", {{"contains"}}},
        {"has_key", {{"contains"}}},
        {"hasKey", {{"contains"}}},
        {"delete", {{"remove"}}},
        {"erase", {{"remove"}}},
        {"discard", {{"remove"}}},
        {"entries", {{"items"}, INDEXED_LOOP}},
        {"entrySet", {{"items"}}},
        {"iteritems", {{"items"}}},
        {"keySet", {{"keys"}}},
        {"getOrDefault", {{"get"}}},
        {"getOrElse", {{"get"}, "", Safety::Maybe}},
        {"empty", {{"isEmpty"}}},
        {"is_empty", {{"isEmpty"}}},
        {"clone", {{"copy"}}},
        {"dup", {{"copy"}}},
        {"some", {{"any"}}},
        {"exists", {{"any"}}},
        {"anyMatch", {{"any"}}},
        {"every", {{"all"}}},
        {"allMatch", {{"all"}}},
        {"where", {{"filter"}}},
        {"select", {{"filter"}, "", Safety::Maybe}},
        {"collect", {{"toList"}, "`map` and `filter` give a list already"}},
        {"fold", {{"reduce"}}},
        {"foldl", {{"reduce"}}},
        {"inject", {{"reduce"}}},
        {"unique", {{"distinct"}}},
        {"uniq", {{"distinct"}}},
        {"flat", {{"flatten"}}},
        {"forEach", {{}, "a loop goes over the elements: `for (x in values) { ... }`"}},
        {"for_each", {{}, "a loop goes over the elements: `for (x in values) { ... }`"}},
        {"each", {{}, "a loop goes over the elements: `for (x in values) { ... }`"}},
        {"enumerate", {{}, INDEXED_LOOP}},
        {"withIndex", {{}, INDEXED_LOOP}},
        {"each_with_index", {{}, INDEXED_LOOP}},
        {"forEachIndexed", {{}, INDEXED_LOOP}},
        {"iter", {{}, "the methods are called on the values themselves: `values.map((x) => ...)`"}},
        {"into_iter", {{}, "the methods are called on the values themselves: `values.map((x) => ...)`"}},
        {"stream", {{}, "the methods are called on the values themselves: `values.map((x) => ...)`"}},
        {"toUpperCase", {{"toUpper"}}},
        {"to_uppercase", {{"toUpper"}}},
        {"uppercase", {{"toUpper"}}},
        {"uppercased", {{"toUpper"}}},
        {"upper", {{"toUpper"}}},
        {"toLowerCase", {{"toLower"}}},
        {"to_lowercase", {{"toLower"}}},
        {"lowercase", {{"toLower"}}},
        {"lowercased", {{"toLower"}}},
        {"lower", {{"toLower"}}},
        {"strip", {{"trim"}}},
        {"trimmed", {{"trim"}}},
        {"lstrip", {{"trimStart"}}},
        {"trimLeft", {{"trimStart"}}},
        {"rstrip", {{"trimEnd"}}},
        {"trimRight", {{"trimEnd"}}},
        {"indexOf", {{"find"}}},
        {"index", {{"indexOf", "find"}}},
        {"lastIndexOf", {{"findLast"}}},
        {"rfind", {{"findLast"}}},
        {"substr", {{"substring"}}},
        {"slice",
         {{"substring"}, "`substring(start, count)` takes how many characters, not where they end", Safety::Maybe}},
        {"replaceAll", {{"replace"}}},
        {"gsub", {{"replace"}}},
        {"chars", {{"characters"}}},
        {"encode", {{"toBytes"}}},
        {"ljust", {{"padEnd"}}},
        {"rjust", {{"padStart"}}},
        {"to_string", {{"toString"}}},
        {"to_s", {{"toString"}}},
        {"str", {{"toString"}}},
        {"toInteger", {{"toInt"}}},
        {"to_i", {{"toInt"}}},
        {"toInt", {{"trunc"}}},
        {"toDouble", {{"toReal"}}},
        {"toFloat", {{"toReal"}}},
        {"to_f", {{"toReal"}}},
        {"toFixed", {{}, "the digits after the point are written in an interpolated string: `$\"{x:.2}\"`"}},
        {"concat", {{}, "two values are joined with `+`"}},
        {"join", {{}, "it is a method of the list: `values.join(\", \")`"}},
        {"floor", {{}, "it is a function of a library: `math::floor(x)`, after `import math;`"}},
        {"ceil", {{}, "it is a function of a library: `math::ceil(x)`, after `import math;`"}},
        {"abs", {{}, "it is a function of a library: `math::abs(x)`, after `import math;`"}},
        {"sqrt", {{}, "it is a function of a library: `math::sqrt(x)`, after `import math;`"}},
        {"pow", {{}, "it is a function of a library: `math::pow(x, y)`, after `import math;`"}},
        {"unwrap", {{}, "a value that can be `none` is given another one with `??`, or tested with `is`"}},
    };
    const auto it = table.find(name);

    if (it == table.end()) {
        return std::nullopt;
    }

    for (const auto* candidate : it->second.names) {
        if (std::find(known.begin(), known.end(), candidate) != known.end()) {
            // The help of a method that some values have not is for the others.
            const bool both = it->second.safety == Safety::Maybe;
            return Name{candidate, both ? it->second.help : "", it->second.safety};
        }
    }

    return *it->second.help ? std::optional(only(it->second.help)) : std::nullopt;
}

const char* foreign::declarationKeyword(std::string_view word)
{
    static const std::map<std::string, const char*, std::less<>> table{
        {"let", "var"},
        {"auto", "var"},
        {"mut", "var"},
        {"dim", "var"},
        {"local", "var"},
        {"val", "const"},
        {"final", "const"},
        {"fn", "fun"},
        {"func", "fun"},
        {"def", "fun"},
        {"function", "fun"},
    };
    const auto it = table.find(word);
    return it != table.end() ? it->second : nullptr;
}

void foreign::explain(Diagnostic& diagnostic, std::string_view written, const Name& name, const Span& at)
{
    // `cout` may be a mistake for `count`: the close name stays, with what the other language means.
    if (name.replacement.empty() && !diagnostic.fixes.empty()) {
        diagnostic.help.push_back(name.help);
        return;
    }

    // What the names look like says less than what they mean.
    diagnostic.help.clear();
    diagnostic.fixes.clear();

    if (!name.help.empty()) {
        diagnostic.help.push_back(name.help);
    }

    if (name.replacement.empty()) {
        return;
    }

    if (name.help.empty()) {
        diagnostic.help.push_back("in Ikizama it is `" + name.replacement + "`");
    }

    diagnostic.fixes.push_back(Fix{"change to `" + name.replacement + "`",
                                   {FixEdit{at, name.replacement, std::string(written), FixEdit::Adjust::WordInside}},
                                   name.safety});
}
