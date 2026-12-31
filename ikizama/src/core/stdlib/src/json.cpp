// The `json` module of the standard library (T44d): docs/stdlib.md. A JSON value is a `json::Value`, a class of the host
// whose instances refer to a node of a tree: `get`/`at` give the node inside (the same one, not a copy), `set`/`push`
// change it in place, `copy()` makes a tree of its own. `json::parse` reads a text (an `error` E0525 with the line and
// the column), `json::stringify` writes one, `json::of` converts the values of the scripts. `#[derive(json)]` (the
// compiler) generates `toJson()` and `fromJson(value)` from the fields of a class: their bodies call the hidden
// functions `$encode` and `$decode` (`$decode` reads a description of the types of the fields, see
// describeJsonClass() in the compiler; a value of another shape is the `error` E0526).

#include "support.h"

#include <ikizama/core/common/basetypes.h>
#include <ikizama/core/common/enums.h>
#include <ikizama/core/common/json.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

using namespace ikizama::core::common;
using namespace ikizama::core::stdlib::support;

namespace {

// The kinds of the values, in the order of the enum `json::Kind`.
enum class Kind : ikiint64_t {
    Null,
    Bool,
    Int,
    Real,
    String,
    Array,
    Object
};

struct Node;
using NodePtr = std::shared_ptr<Node>;

struct Node
{
    Kind kind = Kind::Null;
    bool boolean = false;
    ikiint64_t integer = 0;
    ikireal64_t real = 0;
    std::string text;
    std::vector<NodePtr> items;
    // In the order of their insertion, the names all different.
    std::vector<std::pair<std::string, NodePtr>> members;

    Node() = default;
    Node(const Node&) = default;
    Node& operator=(const Node&) = delete;

    // The nodes inside that nobody else has go one at a time: a program can nest them as deep as it likes, and a
    // destructor inside the other would end the native stack.
    ~Node()
    {
        std::vector<NodePtr> dropped;
        takeChildren(dropped);

        while (!dropped.empty()) {
            const auto node = std::move(dropped.back());
            dropped.pop_back();

            if (node.use_count() == 1) {
                node->takeChildren(dropped);
            }
        }
    }

    [[nodiscard]] NodePtr* find(const std::string& key)
    {
        for (auto& [name, value] : members) {
            if (name == key) {
                return &value;
            }
        }

        return nullptr;
    }

private:
    void takeChildren(std::vector<NodePtr>& nodes)
    {
        for (auto& item : items) {
            nodes.push_back(std::move(item));
        }

        for (auto& [name, value] : members) {
            nodes.push_back(std::move(value));
        }

        items.clear();
        members.clear();
    }
};

// Nested arrays and objects beyond this are refused (by json::parse too).
constexpr int MAX_DEPTH = 512;

// What goes over a tree of the program stops here: E0505.
void checkDepth(int depth)
{
    if (depth > MAX_DEPTH) {
        invalidArgument("json::Value: the value is nested too deeply (more than " + std::to_string(MAX_DEPTH) +
                        " levels)");
    }
}

NodePtr makeNode(Kind kind)
{
    auto node = std::make_shared<Node>();
    node->kind = kind;
    return node;
}

const char* kindName(Kind kind)
{
    switch (kind) {
        case Kind::Null:
            return "null";
        case Kind::Bool:
            return "a bool";
        case Kind::Int:
            return "an int";
        case Kind::Real:
            return "a real";
        case Kind::String:
            return "a string";
        case Kind::Array:
            return "an array";
        case Kind::Object:
            return "an object";
    }

    return "?";
}

NodePtr fromJson(const json::Value& value)
{
    switch (value.kind()) {
        case json::Value::Kind::Null:
            return makeNode(Kind::Null);
        case json::Value::Kind::Bool: {
            auto node = makeNode(Kind::Bool);
            node->boolean = value.asBool();
            return node;
        }
        case json::Value::Kind::Integer: {
            auto node = makeNode(Kind::Int);
            node->integer = value.asInteger();
            return node;
        }
        case json::Value::Kind::Double: {
            auto node = makeNode(Kind::Real);
            node->real = value.asDouble();
            return node;
        }
        case json::Value::Kind::String: {
            auto node = makeNode(Kind::String);
            node->text = value.asString();
            return node;
        }
        case json::Value::Kind::Array: {
            auto node = makeNode(Kind::Array);

            for (const auto& item : value.asArray()) {
                node->items.push_back(fromJson(item));
            }

            return node;
        }
        case json::Value::Kind::Object: {
            auto node = makeNode(Kind::Object);

            // A name written twice: the last value.
            for (const auto& [key, item] : value.asObject()) {
                if (auto* existing = node->find(key)) {
                    *existing = fromJson(item);
                }
                else {
                    node->members.emplace_back(key, fromJson(item));
                }
            }

            return node;
        }
    }

    return makeNode(Kind::Null);
}

NodePtr copyOf(const Node& node, int depth = 0)
{
    checkDepth(depth);
    auto copy = std::make_shared<Node>(node);

    for (auto& item : copy->items) {
        item = copyOf(*item, depth + 1);
    }

    for (auto& [key, value] : copy->members) {
        value = copyOf(*value, depth + 1);
    }

    return copy;
}

bool equal(const Node& a, const Node& b, int depth = 0)
{
    checkDepth(depth);

    if (&a == &b) {
        return true;
    }

    if (a.kind != b.kind) {
        return false;
    }

    switch (a.kind) {
        case Kind::Null:
            return true;
        case Kind::Bool:
            return a.boolean == b.boolean;
        case Kind::Int:
            return a.integer == b.integer;
        case Kind::Real:
            return a.real == b.real;
        case Kind::String:
            return a.text == b.text;
        case Kind::Array:
            if (a.items.size() != b.items.size()) {
                return false;
            }

            for (std::size_t i = 0; i < a.items.size(); ++i) {
                if (!equal(*a.items[i], *b.items[i], depth + 1)) {
                    return false;
                }
            }

            return true;
        case Kind::Object:
            // The same members, in any order.
            if (a.members.size() != b.members.size()) {
                return false;
            }

            for (const auto& [key, value] : a.members) {
                const auto* other = const_cast<Node&>(b).find(key);

                if (!other || !equal(*value, **other, depth + 1)) {
                    return false;
                }
            }

            return true;
    }

    return false;
}

// Whether the tree of node holds target (a value put inside itself would make a cycle).
bool contains(const Node& node, const Node* target)
{
    std::vector<const Node*> pending = {&node};
    // The nodes that are in more than one place, looked into once.
    std::unordered_set<const Node*> shared;

    const auto add = [&](const NodePtr& child) {
        if (child.use_count() == 1 || shared.insert(child.get()).second) {
            pending.push_back(child.get());
        }
    };

    while (!pending.empty()) {
        const auto* current = pending.back();
        pending.pop_back();

        if (current == target) {
            return true;
        }

        for (const auto& item : current->items) {
            add(item);
        }

        for (const auto& [key, value] : current->members) {
            add(value);
        }
    }

    return false;
}

std::string realText(ikireal64_t value)
{
    auto text = ikireal64_to_chars(value);

    // A real is read back as a real (`1.0`, not `1`).
    if (text.find_first_of(".eE") == std::string::npos) {
        text += ".0";
    }

    return text;
}

void write(const Node& node, std::string& out, int indent, int depth)
{
    checkDepth(depth);

    const auto newLine = [&](int level) {
        if (indent > 0) {
            out += '\n';
            out.append(static_cast<std::size_t>(indent * level), ' ');
        }
    };

    switch (node.kind) {
        case Kind::Null:
            out += "null";
            return;
        case Kind::Bool:
            out += node.boolean ? "true" : "false";
            return;
        case Kind::Int:
            out += std::to_string(node.integer);
            return;
        case Kind::Real:
            out += realText(node.real);
            return;
        case Kind::String:
            out += json::quote(node.text);
            return;
        case Kind::Array:
            if (node.items.empty()) {
                out += "[]";
                return;
            }

            out += '[';

            for (std::size_t i = 0; i < node.items.size(); ++i) {
                if (i > 0) {
                    out += ',';
                }

                newLine(depth + 1);
                write(*node.items[i], out, indent, depth + 1);
            }

            newLine(depth);
            out += ']';
            return;
        case Kind::Object:
            if (node.members.empty()) {
                out += "{}";
                return;
            }

            out += '{';

            for (std::size_t i = 0; i < node.members.size(); ++i) {
                if (i > 0) {
                    out += ',';
                }

                newLine(depth + 1);
                out += json::quote(node.members[i].first);
                out += indent > 0 ? ": " : ":";
                write(*node.members[i].second, out, indent, depth + 1);
            }

            newLine(depth);
            out += '}';
            return;
    }
}

std::string textOf(const Node& node, int indent = 0)
{
    std::string out;
    write(node, out, indent, 0);
    return out;
}

// The line and the column (in characters, from 1) of a byte offset of a UTF-8 text.
std::pair<std::size_t, std::size_t> lineAndColumn(const std::string& text, std::size_t offset)
{
    std::size_t line = 1;
    std::size_t column = 1;

    for (std::size_t i = 0; i < offset && i < text.size(); ++i) {
        const auto c = static_cast<unsigned char>(text[i]);

        if (c == '\n') {
            ++line;
            column = 1;
        }
        else if ((c & 0xC0) != 0x80) {
            ++column;
        }
    }

    return {line, column};
}

// What the module keeps of its declarations, for the implementations.
struct Module
{
    const NativeClass* value = nullptr;
    const NativeEnum* kind = nullptr;
};

const NodePtr& nodeOf(const Constant& instance)
{
    return *hostData<NodePtr>(instance);
}

Constant wrap(NativeContext& context, const Module& module, NodePtr node)
{
    return context.makeInstance(*module.value, std::make_shared<NodePtr>(std::move(node)));
}

// The value of a script as a JSON node (json::of, `toJson()`): none, bool, int, real, string, the values of the enums
// (their names), lists, tuples, maps with string keys (or enum keys, their names), json::Value (the same node) and the
// instances of a class with a `toJson()` method (`#[derive(json)]`).
class Encoder
{
public:
    Encoder(NativeContext& context, const Module& module, const char* function)
        : m_context(context)
        , m_module(module)
        , m_function(function)
    {
    }

    NodePtr encode(const Constant& value, int depth)
    {
        if (depth > MAX_DEPTH) {
            fail("the value is nested too deeply (does it hold itself?)");
        }

        const auto& data = value.p.data;

        switch (data.type) {
            case ConstantType::IkiNone:
                return makeNode(Kind::Null);
            case ConstantType::IkiBool: {
                auto node = makeNode(Kind::Bool);
                node->boolean = data.as.ikiBool;
                return node;
            }
            case ConstantType::IkiInt64: {
                // T32b: the value of an enum is an int that carries its enum: written by its name.
                if (data.tag != 0) {
                    auto node = makeNode(Kind::String);
                    node->text = enumName(value);
                    return node;
                }

                auto node = makeNode(Kind::Int);
                node->integer = data.as.ikiInt64;
                return node;
            }
            case ConstantType::IkiReal64: {
                if (!std::isfinite(data.as.ikiReal64)) {
                    fail("JSON has no number for " + ikireal64_to_chars(data.as.ikiReal64));
                }

                auto node = makeNode(Kind::Real);
                node->real = data.as.ikiReal64;
                return node;
            }
            case ConstantType::IkiObject:
                break;
            default:
                fail("this value cannot be converted to JSON");
        }

        const auto* object = data.as.ikiObject;

        switch (object->type()) {
            case IkiObjectType::RawString: {
                auto node = makeNode(Kind::String);
                node->text = *object->toRawStringPtr();
                return node;
            }
            case IkiObjectType::List: {
                // A copy: a `toJson()` of an element may change the list.
                const auto items = static_cast<const ListObject*>(object)->items();
                m_context.hold(items);
                auto node = makeNode(Kind::Array);

                for (const auto& item : items) {
                    node->items.push_back(encode(item, depth + 1));
                }

                return node;
            }
            case IkiObjectType::Tuple: {
                const auto* tuple = static_cast<const TupleObject*>(object);

                if (tuple->isVariant()) {
                    fail("the values of an enum with data cannot be converted to JSON");
                }

                const auto items = tuple->items();
                auto node = makeNode(Kind::Array);

                for (const auto& item : items) {
                    node->items.push_back(encode(item, depth + 1));
                }

                return node;
            }
            case IkiObjectType::Map: {
                const auto entries = static_cast<const MapObject*>(object)->entries();
                auto node = makeNode(Kind::Object);

                for (const auto& [key, item] : entries) {
                    const Constant held[] = {key, item};
                    m_context.hold(held);
                }

                for (const auto& [key, item] : entries) {
                    std::string name;

                    if (key.p.data.type == ConstantType::IkiObject &&
                        key.p.data.as.ikiObject->type() == IkiObjectType::RawString) {
                        name = *key.p.data.as.ikiObject->toRawStringPtr();
                    }
                    else if (key.p.data.type == ConstantType::IkiInt64 && key.p.data.tag != 0) {
                        name = enumName(key);
                    }
                    else {
                        fail("the keys of a map converted to JSON are strings (or the values of an enum), not " +
                             m_context.printableValue(key).toString());
                    }

                    auto encoded = encode(item, depth + 1);

                    if (auto* existing = node->find(name)) {
                        *existing = std::move(encoded);
                    }
                    else {
                        node->members.emplace_back(std::move(name), std::move(encoded));
                    }
                }

                return node;
            }
            case IkiObjectType::HostInstance: {
                const auto* instance = static_cast<const HostInstance*>(object);

                if (instance->klass() == m_module.value) {
                    return nodeOf(value);
                }

                // T82: a date, a duration, a UUID: its text.
                if (!instance->klass()->staticOverloads("$fromJson").empty()) {
                    const Constant self[] = {value};
                    auto node = makeNode(Kind::String);
                    node->text = asString(instance->klass()->findMethod("toString")->implementation(m_context, self));
                    return node;
                }

                fail("an instance of `" + instance->klass()->qualifiedName() + "` cannot be converted to JSON");
            }
            case IkiObjectType::Instance: {
                const auto* instance = static_cast<const Instance*>(object);
                const auto& methods = instance->klass()->methods();

                if (std::find(methods.begin(), methods.end(), RawString("toJson")) == methods.end()) {
                    fail("the class `" + instance->klass()->name() +
                         "` has no method `toJson()`: write `#[derive(json)]` before it");
                }

                const auto result = m_context.callMethod(value, "toJson", {});
                const auto* host = hostInstanceOf(result);

                if (!host || host->klass() != m_module.value) {
                    fail("the method `toJson()` of `" + instance->klass()->name() + "` does not return a json::Value");
                }

                return nodeOf(result);
            }
            default:
                fail("this value cannot be converted to JSON");
        }
    }

    // The fields of an instance (`toJson()` of `#[derive(json)]`): the first count, by their names.
    NodePtr encodeFields(const Constant& value, std::size_t count)
    {
        const auto* object = value.p.data.type == ConstantType::IkiObject ? value.p.data.as.ikiObject : nullptr;

        if (!object || object->type() != IkiObjectType::Instance) {
            throw NativeError("E0508", "json::$encode of a value that is not an instance");
        }

        const auto* instance = static_cast<const Instance*>(object);
        const auto& names = instance->klass()->fields();
        // A copy: a `toJson()` of a field may change the instance.
        const std::vector<Constant> fields(instance->fields().begin(), instance->fields().end());
        m_context.hold(fields);

        if (count > fields.size() || count > names.size()) {
            throw NativeError("E0508", "json::$encode of an instance without these fields");
        }

        auto node = makeNode(Kind::Object);

        for (std::size_t i = 0; i < count; ++i) {
            node->members.emplace_back(names[i], encode(fields[i], 1));
        }

        return node;
    }

private:
    [[noreturn]] void fail(const std::string& message) const
    {
        invalidArgument(std::string(m_function) + ": " + message);
    }

    // "Red" for `Color::Red`.
    std::string enumName(const Constant& value)
    {
        const auto text = m_context.printableValue(value).toString();
        const auto separator = text.rfind("::");
        return separator == std::string::npos ? text : text.substr(separator + 2);
    }

    NativeContext& m_context;
    const Module& m_module;
    const char* m_function;
};

// The description of the types of the fields of the classes of `#[derive(json)]` (written by the compiler):
// {"classes": [{"name": "Point", "fields": [["x", "int"], ...]}, ...], "enums": ["<EnumDescriptor::text()>", ...]}, a
// type being "bool", "int", "real", "string", "value" (json::Value), {"optional": T}, {"list": T}, {"map": T} (string
// keys), {"class": k}, {"enum": k} or {"text": k} (indexes in the lists). The first class is the one that is read; the
// classes are given as values (their class objects) in the same order. T82: "texts", when there are some, are the classes
// of the library written as a text (`time::Date`); the functions that read them (`$fromJson`) are given after the classes.
struct Schema
{
    struct Type
    {
        enum class Kind {
            Bool,
            Int,
            Real,
            String,
            Value,
            Optional,
            List,
            Map,
            Class,
            Enum,
            Text
        } kind = Kind::Bool;
        std::size_t index = 0;
        std::shared_ptr<Type> element;
    };

    struct Class
    {
        std::string name;
        std::vector<std::pair<std::string, Type>> fields;
    };

    std::vector<Class> classes;
    std::vector<EnumDescriptor> enums;
    std::size_t texts = 0;
};

[[noreturn]] void invalidSchema()
{
    throw NativeError("E0508", "json::$decode: invalid description of the fields");
}

Schema::Type schemaType(const json::Value& value, const Schema& schema)
{
    Schema::Type type;

    if (value.isString()) {
        static const std::pair<const char*, Schema::Type::Kind> names[] = {
            {"bool", Schema::Type::Kind::Bool},
            {"int", Schema::Type::Kind::Int},
            {"real", Schema::Type::Kind::Real},
            {"string", Schema::Type::Kind::String},
            {"value", Schema::Type::Kind::Value},
        };

        for (const auto& [name, kind] : names) {
            if (value.asString() == name) {
                type.kind = kind;
                return type;
            }
        }

        invalidSchema();
    }

    if (!value.isObject() || value.asObject().size() != 1) {
        invalidSchema();
    }

    const auto& [key, inner] = value.asObject().front();

    if (key == "optional" || key == "list" || key == "map") {
        type.kind = key == "optional" ? Schema::Type::Kind::Optional
                    : key == "list"   ? Schema::Type::Kind::List
                                      : Schema::Type::Kind::Map;
        type.element = std::make_shared<Schema::Type>(schemaType(inner, schema));
        return type;
    }

    if ((key == "class" || key == "enum" || key == "text") && inner.kind() == json::Value::Kind::Integer &&
        inner.asInteger() >= 0) {
        type.kind = key == "class"  ? Schema::Type::Kind::Class
                    : key == "enum" ? Schema::Type::Kind::Enum
                                    : Schema::Type::Kind::Text;
        type.index = static_cast<std::size_t>(inner.asInteger());

        // The classes are counted when they are all read (a field can name a class after its own).
        if ((type.kind == Schema::Type::Kind::Enum && type.index >= schema.enums.size()) ||
            (type.kind == Schema::Type::Kind::Text && type.index >= schema.texts)) {
            invalidSchema();
        }

        return type;
    }

    invalidSchema();
}

Schema parseSchema(const std::string& text)
{
    json::Value value;

    try {
        value = json::parse(text);
    } catch (const json::ParseError&) {
        invalidSchema();
    }

    Schema schema;

    for (const auto& item : value["enums"].asArray()) {
        auto descriptor = item.isString() ? EnumDescriptor::parse(item.asString()) : std::nullopt;

        if (!descriptor || descriptor->hasData()) {
            invalidSchema();
        }

        schema.enums.push_back(std::move(*descriptor));
    }

    if (value["texts"].isArray()) {
        schema.texts = value["texts"].asArray().size();
    }

    const auto check = [&schema](const Schema::Type& type, const auto& self) -> void {
        if (type.kind == Schema::Type::Kind::Class && type.index >= schema.classes.size()) {
            invalidSchema();
        }

        if (type.element) {
            self(*type.element, self);
        }
    };

    for (const auto& item : value["classes"].asArray()) {
        Schema::Class klass;
        klass.name = item["name"].asString();

        for (const auto& field : item["fields"].asArray()) {
            if (!field.isArray() || field.asArray().size() != 2 || !field[std::size_t{0}].isString()) {
                invalidSchema();
            }

            klass.fields.emplace_back(field[std::size_t{0}].asString(), schemaType(field[std::size_t{1}], schema));
        }

        schema.classes.push_back(std::move(klass));
    }

    if (schema.classes.empty()) {
        invalidSchema();
    }

    for (const auto& klass : schema.classes) {
        for (const auto& [name, type] : klass.fields) {
            check(type, check);
        }
    }

    return schema;
}

// A JSON value read as a value of the types of the description (`fromJson()` of `#[derive(json)]`); a value of another
// shape is a message with its path (`$.points[2].x`).
class Decoder
{
public:
    Decoder(NativeContext& context, const Module& module, const Schema& schema, const std::vector<Constant>& classes)
        : m_context(context)
        , m_module(module)
        , m_schema(schema)
        , m_classes(classes)
    {
    }

    std::optional<Constant> decode(const NodePtr& node, const Schema::Type& type, const std::string& path)
    {
        using K = Schema::Type::Kind;
        const auto expected = [&](const std::string& what) -> std::optional<Constant> {
            m_error = path + " is " + kindName(node->kind) + ", not " + what;
            return std::nullopt;
        };

        switch (type.kind) {
            case K::Bool:
                if (node->kind != Kind::Bool) {
                    return expected("a bool");
                }

                return scalar(static_cast<ikibool_t>(node->boolean));
            case K::Int:
                if (node->kind != Kind::Int) {
                    return expected("an int");
                }

                return scalar(node->integer);
            case K::Real:
                if (node->kind == Kind::Int) {
                    return scalar(static_cast<ikireal64_t>(node->integer));
                }

                if (node->kind != Kind::Real) {
                    return expected("a number");
                }

                return scalar(node->real);
            case K::String:
                if (node->kind != Kind::String) {
                    return expected("a string");
                }

                return m_context.makeString(node->text);
            case K::Value:
                return wrap(m_context, m_module, node);
            case K::Optional:
                if (node->kind == Kind::Null) {
                    return none();
                }

                return decode(node, *type.element, path);
            case K::List: {
                if (node->kind != Kind::Array) {
                    return expected("an array");
                }

                std::vector<Constant> items;
                items.reserve(node->items.size());

                for (std::size_t i = 0; i < node->items.size(); ++i) {
                    auto item = decode(node->items[i], *type.element, path + "[" + std::to_string(i) + "]");

                    if (!item) {
                        return std::nullopt;
                    }

                    items.push_back(*item);
                }

                return m_context.makeList(std::move(items));
            }
            case K::Map: {
                if (node->kind != Kind::Object) {
                    return expected("an object");
                }

                std::vector<std::pair<Constant, Constant>> entries;

                for (const auto& [key, item] : node->members) {
                    auto value = decode(item, *type.element, memberPath(path, key));

                    if (!value) {
                        return std::nullopt;
                    }

                    entries.emplace_back(m_context.makeString(key), *value);
                }

                return m_context.makeMap(std::move(entries));
            }
            case K::Enum: {
                const auto& descriptor = m_schema.enums[type.index];

                if (node->kind == Kind::String) {
                    for (const auto& [name, number] : descriptor.members) {
                        if (name == node->text) {
                            return m_context.makeEnumValue(descriptor, number);
                        }
                    }
                }

                std::string names;

                for (const auto& [name, number] : descriptor.members) {
                    names += (names.empty() ? "\"" : ", \"") + name + "\"";
                }

                if (node->kind == Kind::String) {
                    m_error =
                        path + " is \"" + node->text + "\", not a value of `" + descriptor.name + "` (" + names + ")";
                    return std::nullopt;
                }

                return expected("a value of `" + descriptor.name + "` (" + names + ")");
            }
            case K::Class:
                return decodeClass(node, type.index, path);
            case K::Text: {
                if (node->kind != Kind::String) {
                    return expected("a string");
                }

                const auto* read = nativeFunctionOf(m_classes[m_schema.classes.size() + type.index]);

                if (!read) {
                    invalidSchema();
                }

                const Constant text[] = {m_context.makeString(node->text)};
                const auto result = read->implementation(m_context, text);

                if (result.p.data.type == ConstantType::IkiObject &&
                    result.p.data.as.ikiObject->type() == IkiObjectType::Error) {
                    m_error = path + ": " + static_cast<const ErrorObject*>(result.p.data.as.ikiObject)->message();
                    return std::nullopt;
                }

                return result;
            }
        }

        return std::nullopt;
    }

    std::optional<Constant> decodeClass(const NodePtr& node, std::size_t index, const std::string& path)
    {
        const auto& klass = m_schema.classes[index];

        if (node->kind != Kind::Object) {
            m_error = path + " is " + kindName(node->kind) + ", not an object (for `" + klass.name + "`)";
            return std::nullopt;
        }

        if (++m_depth > MAX_DEPTH) {
            m_error = path + " is nested too deeply";
            return std::nullopt;
        }

        std::vector<Constant> fields;
        fields.reserve(klass.fields.size());

        for (const auto& [name, type] : klass.fields) {
            const auto* member = node->find(name);

            if (!member) {
                if (type.kind == Schema::Type::Kind::Optional) {
                    fields.push_back(none());
                    continue;
                }

                m_error = path + " has no member \"" + name + "\" (the field `" + name + "` of `" + klass.name + "`)";
                return std::nullopt;
            }

            auto value = decode(*member, type, memberPath(path, name));

            if (!value) {
                return std::nullopt;
            }

            fields.push_back(*value);
        }

        --m_depth;

        if (index >= m_schema.classes.size()) {
            invalidSchema();
        }

        return m_context.makeObject(m_classes[index], std::move(fields));
    }

    [[nodiscard]] const std::string& error() const
    {
        return m_error;
    }

private:
    static std::string memberPath(const std::string& path, const std::string& key)
    {
        const bool simple = !key.empty() && std::all_of(key.begin(), key.end(), [](char c) {
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
        });
        return simple ? path + "." + key : path + "[" + json::quote(key) + "]";
    }

    NativeContext& m_context;
    const Module& m_module;
    const Schema& m_schema;
    const std::vector<Constant>& m_classes;
    std::string m_error;
    int m_depth = 0;
};

// The node of an argument that is a json::Value.
const NodePtr& argumentNode(Args args, std::size_t index)
{
    return nodeOf(args[index]);
}

} // namespace

void ikizama::core::stdlib::support::addJson(NativeRegistry& registry)
{
    auto& module = registry.module("json");
    // Shared by the implementations, owned by them (the registry keeps the module and the class alive).
    auto declarations = std::make_shared<Module>();
    auto& valueClass = module.addClass("Value");
    const auto& kindEnum = module.addEnum("Kind", {"Null", "Bool", "Int", "Real", "String", "Array", "Object"});
    declarations->value = &valueClass;
    declarations->kind = &kindEnum;
    const auto VALUE = valueClass.type();
    const auto OPTIONAL_VALUE = Type::unionOf({VALUE, NONE});
    const auto VALUE_LIST = Type::list(VALUE);

    module.document({},
                    "Reads and writes JSON (RFC 8259): `json::parse`, `json::stringify`, the values as `json::Value`, "
                    "`json::of` from the values of the program, `#[derive(json)]` for the classes.");

    module.add("parse", fn({STRING}, orError(VALUE)), [declarations](NativeContext& context, Args args) {
        const auto& text = asString(args[0]);

        try {
            return wrap(context, *declarations, fromJson(json::parse(text)));
        } catch (const json::ParseError& error) {
            std::string message = error.what();

            // "expected ':' at offset 12": the reason, then the line and the column.
            if (const auto at = message.rfind(" at offset "); at != std::string::npos) {
                message.resize(at);
            }

            const auto [line, column] = lineAndColumn(text, error.position());
            return context.makeError(
                "E0525",
                "invalid JSON at line " + std::to_string(line) + ", column " + std::to_string(column) + ": " + message);
        }
    });
    module.document("parse",
                    "The value of a JSON text, or the `error` E0525 with the line, the column and the reason. Integers "
                    "that fit in an `int` are ints, the other numbers reals.");
    module.add("stringify",
               fn({VALUE, INT}, STRING),
               [](NativeContext& context, Args args) {
                   const auto indent = asInt(args[1]);

                   if (indent < 0 || indent > 16) {
                       invalidArgument("json::stringify: the indentation " + std::to_string(indent) +
                                       " is not between 0 and 16");
                   }

                   return context.makeString(textOf(*argumentNode(args, 0), static_cast<int>(indent)));
               },
               {"value", {"indent", Variant(ikiint64_t{0})}});
    module.document("stringify",
                    "The JSON text of a value: on one line, or with a line per element and member indented by "
                    "`indent` spaces.");

    const auto anything = Type::typeParameter("T", "T");
    module.add(
        "of", Type::genericFunction({anything}, {anything}, VALUE), [declarations](NativeContext& context, Args args) {
            const auto value = args[0];
            return wrap(context, *declarations, Encoder(context, *declarations, "json::of").encode(value, 0));
        });
    module.document(
        "of",
        "A value of the program as JSON: `none` is null, bool, int, real and string, a list or a tuple is an "
        "array, a map with string keys an object, the value of an enum its name, a `json::Value` itself, a date, a "
        "duration or a UUID its text, "
        "an instance its `toJson()` (`#[derive(json)]`). Another value is a runtime error (E0505).");
    module.add("null", fn({}, VALUE), [declarations](NativeContext& context, Args) {
        return wrap(context, *declarations, makeNode(Kind::Null));
    });
    module.document("null", "A new null value.");
    module.add("array", fn({}, VALUE), [declarations](NativeContext& context, Args) {
        return wrap(context, *declarations, makeNode(Kind::Array));
    });
    module.document("array", "A new empty array: `push` adds its elements.");
    module.add("object", fn({}, VALUE), [declarations](NativeContext& context, Args) {
        return wrap(context, *declarations, makeNode(Kind::Object));
    });
    module.document("object", "A new empty object: `set` adds its members.");

    // `#[derive(json)]`: hidden (a name of a script cannot start with `$`).
    module.add("$encode",
               Type::genericFunction({anything}, {anything, INT}, VALUE),
               [declarations](NativeContext& context, Args args) {
                   const auto value = args[0];
                   const auto count = asInt(args[1]);

                   if (count < 0) {
                       throw NativeError("E0508", "json::$encode with a negative number of fields");
                   }

                   Encoder encoder(context, *declarations, "toJson");
                   return wrap(context, *declarations, encoder.encodeFields(value, static_cast<std::size_t>(count)));
               });
    module.add("$decode",
               Type::genericFunction({anything}, {VALUE, STRING, anything}, anything),
               [declarations](NativeContext& context, Args args) {
                   const auto schema = parseSchema(asString(args[1]));
                   const auto* list = args[2].p.data.type == ConstantType::IkiObject &&
                                              args[2].p.data.as.ikiObject->type() == IkiObjectType::List
                                          ? static_cast<const ListObject*>(args[2].p.data.as.ikiObject)
                                          : nullptr;
                   if (!list || list->items().size() != schema.classes.size() + schema.texts) {
                       throw NativeError("E0508", "json::$decode without the classes of its description");
                   }

                   const std::vector<Constant> classes(list->items().begin(), list->items().end());
                   Decoder decoder(context, *declarations, schema, classes);

                   if (auto result = decoder.decodeClass(argumentNode(args, 0), 0, "$")) {
                       return *result;
                   }

                   return context.makeError(
                       "E0526", "cannot read a `" + schema.classes.front().name + "` from JSON: " + decoder.error());
               });

    valueClass.document({},
                        "A JSON value: null, a bool, an int, a real, a string, an array or an object (its members in "
                        "the order they were added). The values inside an array or an object are shared, not copied: "
                        "`v.get(\"a\")` changed with `set` or `push` changes `v`.");
    valueClass.method("kind", fn({}, kindEnum.type()), [declarations](NativeContext& context, Args args) {
        return context.makeEnum(*declarations->kind, static_cast<ikiint64_t>(argumentNode(args, 0)->kind));
    });
    const std::pair<const char*, Kind> tests[] = {
        {"isNull", Kind::Null},
        {"isBool", Kind::Bool},
        {"isInt", Kind::Int},
        {"isReal", Kind::Real},
        {"isString", Kind::String},
        {"isArray", Kind::Array},
        {"isObject", Kind::Object},
    };

    for (const auto& [name, kind] : tests) {
        valueClass.method(name, fn({}, BOOL), [kind](NativeContext&, Args args) {
            return scalar(static_cast<ikibool_t>(argumentNode(args, 0)->kind == kind));
        });
    }

    valueClass.method("isNumber", fn({}, BOOL), [](NativeContext&, Args args) {
        const auto kind = argumentNode(args, 0)->kind;
        return scalar(static_cast<ikibool_t>(kind == Kind::Int || kind == Kind::Real));
    });
    valueClass.method("asBool", fn({}, Type::unionOf({BOOL, NONE})), [](NativeContext&, Args args) {
        const auto& node = argumentNode(args, 0);
        return node->kind == Kind::Bool ? scalar(static_cast<ikibool_t>(node->boolean)) : none();
    });
    valueClass.document("asBool", "The bool, or `none` for another kind of value.");
    valueClass.method("asInt", fn({}, Type::unionOf({INT, NONE})), [](NativeContext&, Args args) {
        const auto& node = argumentNode(args, 0);
        return node->kind == Kind::Int ? scalar(node->integer) : none();
    });
    valueClass.document("asInt", "The int, or `none` for another kind of value (also a real).");
    valueClass.method("asReal", fn({}, Type::unionOf({REAL, NONE})), [](NativeContext&, Args args) {
        const auto& node = argumentNode(args, 0);
        return node->kind == Kind::Real  ? scalar(node->real)
               : node->kind == Kind::Int ? scalar(static_cast<ikireal64_t>(node->integer))
                                         : none();
    });
    valueClass.document("asReal", "The number (an int too) as a real, or `none` for another kind of value.");
    valueClass.method("asString", fn({}, OPTIONAL_STRING), [](NativeContext& context, Args args) {
        const auto& node = argumentNode(args, 0);
        return node->kind == Kind::String ? context.makeString(node->text) : none();
    });
    valueClass.document("asString", "The string, or `none` for another kind of value.");
    valueClass.method(
        "asList", fn({}, Type::unionOf({VALUE_LIST, NONE})), [declarations](NativeContext& context, Args args) {
            const auto node = argumentNode(args, 0);

            if (node->kind != Kind::Array) {
                return none();
            }

            std::vector<Constant> items;
            items.reserve(node->items.size());

            for (const auto& item : node->items) {
                items.push_back(wrap(context, *declarations, item));
            }

            return context.makeList(std::move(items));
        });
    valueClass.document("asList", "The elements of an array, or `none` for another kind of value.");
    valueClass.method("asMap",
                      fn({}, Type::unionOf({Type::map(STRING, VALUE), NONE})),
                      [declarations](NativeContext& context, Args args) {
                          const auto node = argumentNode(args, 0);

                          if (node->kind != Kind::Object) {
                              return none();
                          }

                          std::vector<std::pair<Constant, Constant>> entries;

                          for (const auto& [key, item] : node->members) {
                              entries.emplace_back(context.makeString(key), wrap(context, *declarations, item));
                          }

                          return context.makeMap(std::move(entries));
                      });
    valueClass.document("asMap", "The members of an object, or `none` for another kind of value.");
    valueClass.method("get",
                      fn({STRING}, OPTIONAL_VALUE),
                      [declarations](NativeContext& context, Args args) {
                          const auto& node = argumentNode(args, 0);
                          auto* member = node->kind == Kind::Object ? node->find(asString(args[1])) : nullptr;
                          return member ? wrap(context, *declarations, *member) : none();
                      },
                      {"key"});
    valueClass.document("get", "The member with this name of an object, or `none` (also for another kind of value).");
    valueClass.method(
        "at",
        fn({INT}, OPTIONAL_VALUE),
        [declarations](NativeContext& context, Args args) {
            const auto& node = argumentNode(args, 0);
            const auto index = asInt(args[1]);

            if (node->kind != Kind::Array || index < 0 || static_cast<std::size_t>(index) >= node->items.size()) {
                return none();
            }

            return wrap(context, *declarations, node->items[static_cast<std::size_t>(index)]);
        },
        {"index"});
    valueClass.document("at", "The element at this index of an array, or `none` (also for another kind of value).");
    valueClass.method(
        "has",
        fn({STRING}, BOOL),
        [](NativeContext&, Args args) {
            const auto& node = argumentNode(args, 0);
            return scalar(static_cast<ikibool_t>(node->kind == Kind::Object && node->find(asString(args[1]))));
        },
        {"key"});
    valueClass.method("keys", fn({}, STRING_LIST), [](NativeContext& context, Args args) {
        std::vector<RawString> keys;

        for (const auto& [key, item] : argumentNode(args, 0)->members) {
            keys.emplace_back(key);
        }

        return makeStringList(context, keys);
    });
    valueClass.document("keys", "The names of the members of an object, in their order (empty for another value).");
    valueClass.method("length", fn({}, INT), [](NativeContext&, Args args) {
        const auto& node = argumentNode(args, 0);
        return scalar(static_cast<ikiint64_t>(node->kind == Kind::Array    ? node->items.size()
                                              : node->kind == Kind::Object ? node->members.size()
                                                                           : 0));
    });
    valueClass.document("length", "The number of elements of an array or of members of an object; 0 for the others.");

    // A value put inside a value: not one that holds it.
    const auto checkCycle = [](const Node& target, const Node& value, const char* method) {
        if (contains(value, &target)) {
            invalidArgument(std::string("json::Value.") + method +
                            ": the value holds the array or object it is put in");
        }
    };
    valueClass.method("set",
                      fn({STRING, VALUE}, NONE),
                      [checkCycle](NativeContext&, Args args) {
                          const auto& node = argumentNode(args, 0);

                          if (node->kind != Kind::Object) {
                              invalidArgument(std::string("json::Value.set: the value is ") + kindName(node->kind) +
                                              ", not an object");
                          }

                          const auto& value = argumentNode(args, 2);
                          checkCycle(*node, *value, "set");
                          const auto& key = asString(args[1]);

                          if (auto* existing = node->find(key)) {
                              *existing = value;
                          }
                          else {
                              node->members.emplace_back(key, value);
                          }

                          return none();
                      },
                      {"key", "value"});
    valueClass.document("set", "Sets the member with this name of an object (added at the end when it is new).");
    valueClass.method("push",
                      fn({VALUE}, NONE),
                      [checkCycle](NativeContext&, Args args) {
                          const auto& node = argumentNode(args, 0);

                          if (node->kind != Kind::Array) {
                              invalidArgument(std::string("json::Value.push: the value is ") + kindName(node->kind) +
                                              ", not an array");
                          }

                          const auto& value = argumentNode(args, 1);
                          checkCycle(*node, *value, "push");
                          node->items.push_back(value);
                          return none();
                      },
                      {"value"});
    valueClass.document("push", "Adds an element at the end of an array.");
    valueClass.method("remove",
                      fn({STRING}, BOOL),
                      [](NativeContext&, Args args) {
                          const auto& node = argumentNode(args, 0);
                          const auto& key = asString(args[1]);
                          auto& members = node->members;
                          const auto it = std::find_if(members.begin(), members.end(), [&key](const auto& member) {
                              return member.first == key;
                          });

                          if (it == members.end()) {
                              return scalar(ikibool_t{false});
                          }

                          members.erase(it);
                          return scalar(ikibool_t{true});
                      },
                      {"key"});
    valueClass.document("remove", "Removes the member with this name of an object: whether there was one.");
    valueClass.method("copy", fn({}, VALUE), [declarations](NativeContext& context, Args args) {
        return wrap(context, *declarations, copyOf(*argumentNode(args, 0)));
    });
    valueClass.document("copy", "A copy of the whole value, which shares nothing with it.");
    valueClass.method("toString", fn({}, STRING), [](NativeContext& context, Args args) {
        return context.makeString(textOf(*argumentNode(args, 0)));
    });
    valueClass.document("toString", "The JSON text on one line (`json::stringify(value)`).");
    valueClass.method("equals", fn({VALUE}, BOOL), [](NativeContext&, Args args) {
        return scalar(static_cast<ikibool_t>(equal(*argumentNode(args, 0), *argumentNode(args, 1))));
    });
    valueClass.document("equals", "Whether the two values are equal (the members of the objects in any order).");
    valueClass.implements(TypeConstraint::Printable).implements(TypeConstraint::Equatable);
}
