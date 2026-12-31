// VirtualMachine: the values as texts, and the texts put together.
#include <ikizama/core/vm/virtualmachine.h>

#include <ikizama/core/common/bytes.h>
#include <ikizama/core/common/formatting.h>
#include <ikizama/core/common/constantoperation.h>

#include <algorithm>
#include <cstddef>

using namespace ikizama::core::common;
using namespace ikizama::core::vm;

Variant VirtualMachine::printable(const Constant& value)
{
    const auto& data = value.p.data;

    if (data.type == ConstantType::IkiInt64 && data.tag != 0 && data.tag <= m_enumTags.size()) {
        return Variant(m_enumTags[data.tag - 1].qualifiedName(data.as.ikiInt64));
    }

    if (data.type != ConstantType::IkiObject || !data.as.ikiObject) {
        return Variant::fromConstant(value);
    }

    switch (data.as.ikiObject->type()) {
        case IkiObjectType::RawString:
        case IkiObjectType::Bytes:
            return Variant::fromConstant(value);
        case IkiObjectType::Instance:
        case IkiObjectType::HostInstance: {
            if (auto text = instanceText(value)) {
                return Variant(std::move(*text));
            }

            // Not printable (only in the messages: the compiler prints only the `printable` classes).
            const auto name = data.as.ikiObject->type() == IkiObjectType::Instance
                                  ? static_cast<const Instance*>(data.as.ikiObject)->klass()->name()
                                  : static_cast<const HostInstance*>(data.as.ikiObject)->klass()->qualifiedName();
            return Variant(RawString("an instance of `" + name + "`"));
        }
        default:
            return Variant(inspect(value));
    }
}

RawString VirtualMachine::inspect(const Constant& value)
{
    RawString text;
    inspect(text, value);
    return text;
}

// T44h: an object being written: a value inside itself is not written again, and a collection started by a `toString`
// keeps it (markRoots()) even if that method takes it out of its container.
class VirtualMachine::Printing
{
public:
    Printing(std::vector<ikiobject*>& objects, ikiobject* object) : m_objects(objects)
    {
        m_objects.push_back(object);
    }

    ~Printing()
    {
        m_objects.pop_back();
    }

    Printing(const Printing&) = delete;
    Printing& operator=(const Printing&) = delete;

private:
    std::vector<ikiobject*>& m_objects;
};

bool VirtualMachine::isPrinting(const ikiobject* object) const
{
    return m_printing.size() >= MAX_PRINTED_DEPTH ||
           std::find(m_printing.begin(), m_printing.end(), object) != m_printing.end();
}

std::optional<RawString> VirtualMachine::instanceText(const Constant& value)
{
    // T34c: an instance of a `printable` class by its `toString`.
    auto* object = value.p.data.as.ikiObject;
    const auto* klass =
        object->type() == IkiObjectType::Instance ? static_cast<const Instance*>(object)->klass() : nullptr;

    if (isPrinting(object)) {
        return (klass ? klass->name() : static_cast<const HostInstance*>(object)->klass()->qualifiedName()) + "(...)";
    }

    const Printing printing(m_printing, object);
    const auto text = callContract(value, klass ? klass->contracts().toString : -1, "toString", {});

    if (text && text->p.data.type == ConstantType::IkiObject &&
        text->p.data.as.ikiObject->type() == IkiObjectType::RawString) {
        return *text->p.data.as.ikiObject->toRawStringPtr();
    }

    return std::nullopt;
}

void VirtualMachine::inspect(RawString& text, const Constant& value)
{
    checkNativeStack();

    // The containers can share their elements: a small value can have a huge text, which is not in the heap yet.
    if (m_memoryLimit != 0 && text.size() > m_memoryLimit) {
        throw error("E0506",
                    stringFormat(u"memory limit exceeded: more than {0,number,#} bytes in use",
                                 {static_cast<ikiint64_t>(m_memoryLimit)}));
    }

    if (text.size() > MAX_PRINTED_BYTES) {
        throw error("E0505",
                    stringFormat("the text of the value is longer than {0,number,#} bytes",
                                 {static_cast<ikiint64_t>(MAX_PRINTED_BYTES)}));
    }

    if (value.p.data.type != ConstantType::IkiObject || !value.p.data.as.ikiObject) {
        text += printable(value).toString();
        return;
    }

    auto* object = value.p.data.as.ikiObject;
    // The elements of a container. A `toString` may change it: its size and its elements are read again each time.
    const auto items = [&](const char* open, const char* close, const auto& size, const auto& item) {
        text += open;

        if (isPrinting(object)) {
            text += "...";
        }
        else {
            const Printing printing(m_printing, object);

            for (std::size_t i = 0; i < size(); ++i) {
                text += i > 0 ? ", " : "";
                item(i);
            }
        }

        text += close;
    };
    const auto list = [&](const char* open, const char* close, const auto& values) {
        items(
            open,
            close,
            [&] { return values.size(); },
            [&](std::size_t i) {
                const Constant element = values[i];
                inspect(text, element);
            });
    };
    const auto functionText = [&text](const RawString& name) {
        // The anonymous functions are `<lambda>`.
        text += name.empty() || name.starts_with("<") ? RawString("<function>") : "<function " + name + ">";
    };

    switch (object->type()) {
        case IkiObjectType::RawString:
            text += stringLiteral(*object->toRawStringPtr());
            return;
        case IkiObjectType::List:
        case IkiObjectType::Heap:
            list("[", "]", static_cast<const ListObject*>(object)->items());
            return;
        case IkiObjectType::Deque:
            list("[", "]", static_cast<const DequeObject*>(object)->items());
            return;
        case IkiObjectType::Set:
        case IkiObjectType::Map: {
            const auto* entries = static_cast<const MapObject*>(object);
            const bool map = object->type() == IkiObjectType::Map;
            items(
                "{",
                "}",
                [&] { return entries->size(); },
                [&](std::size_t i) {
                    const auto entry = entries->entries()[i];

                    if (!map) {
                        inspect(text, entry.first);
                        return;
                    }

                    // The `toString` of the key may remove the entry: its value is kept on the stack (T91).
                    m_stack.push_back(entry.second);
                    inspect(text, entry.first);
                    m_stack.pop_back();
                    text += ": ";
                    inspect(text, entry.second);
                });
            return;
        }
        case IkiObjectType::Tuple: {
            const auto* tuple = static_cast<const TupleObject*>(object);

            // T62: `(1, "a")`.
            if (!tuple->isVariant()) {
                list("(", ")", tuple->items());
                return;
            }

            if (tuple->enumTag() > m_enumTags.size() ||
                tuple->variant() >= m_enumTags[tuple->enumTag() - 1].variants.size()) {
                text += "?";
                return;
            }

            // T64: as declared, `Shape::Circle(1.5)`, `Shape::Rect { width: 2, height: 3 }`. Copies: a `toString` may add
            // enums to the table.
            const auto variant = m_enumTags[tuple->enumTag() - 1].variants[tuple->variant()];
            text += m_enumTags[tuple->enumTag() - 1].name + "::" + variant.name;

            if (tuple->items().empty()) {
                return;
            }

            if (variant.fieldNames.empty()) {
                list("(", ")", tuple->items());
                return;
            }

            items(
                " { ",
                " }",
                [&] { return tuple->items().size(); },
                [&](std::size_t i) {
                    text += i < variant.fieldNames.size() ? variant.fieldNames[i] + ": " : "";
                    inspect(text, tuple->items()[i]);
                });
            return;
        }
        case IkiObjectType::Instance: {
            if (const auto written = instanceText(value)) {
                text += *written;
                return;
            }

            // Not `printable`: its fields, as `#[derive(printable)]` writes them.
            const auto* instance = static_cast<const Instance*>(object);
            const auto& names = instance->klass()->fields();
            text += instance->klass()->name();
            bool first = true;
            text += "(";
            const Printing printing(m_printing, object);

            for (std::size_t i = 0; i < instance->fields().size(); ++i) {
                // T78c: not the hidden field with the part of the host.
                if (i < names.size() && names[i].starts_with("$")) {
                    continue;
                }

                text += (first ? "" : ", ") + (i < names.size() ? names[i] : RawString("?")) + ": ";
                first = false;
                const Constant field = instance->fields()[i];
                inspect(text, field);
            }

            text += ")";
            return;
        }
        case IkiObjectType::HostInstance:
            text += instanceText(value).value_or(
                "<" + static_cast<const HostInstance*>(object)->klass()->qualifiedName() + ">");
            return;
        case IkiObjectType::Error: {
            // As it is made: `error("message", "code")`.
            const auto* failure = static_cast<const ErrorObject*>(object);
            text += "error(" + stringLiteral(failure->message()) +
                    (failure->code().empty() ? RawString() : ", " + stringLiteral(failure->code())) + ")";
            return;
        }
        case IkiObjectType::BoundMethod:
            inspect(text, static_cast<const BoundMethod*>(object)->method());
            return;
        case IkiObjectType::Closure:
            functionText(static_cast<const Closure*>(object)->function()->name());
            return;
        case IkiObjectType::NativeFunction:
            functionText(static_cast<const NativeFunctionObject*>(object)->function()->qualifiedName());
            return;
        case IkiObjectType::Generator:
            text += "<generator>";
            return;
        case IkiObjectType::Bytes:
            text += bytesLiteral(*object->toRawStringPtr());
            return;
        default:
            text += "<function>";
            return;
    }
}

void VirtualMachine::format(const Constant& specConstant)
{
    // T44a: the specification was checked by the compiler for the type of the value, and by the verifier.
    const auto& specText = *specConstant.p.data.as.ikiObject->toRawStringPtr();
    // A copy: the `toString` of an instance may grow the stack (the value stays on it meanwhile).
    const auto value = m_stack.back();

    if (specText.empty() && value.p.data.type == ConstantType::IkiObject &&
        value.p.data.as.ikiObject->type() == IkiObjectType::RawString) {
        return; // a string as it is
    }

    RawString text;
    // T32b: the value of an enum (a printable value known only at run time) by its name.
    const auto printed = printable(value);

    try {
        text = formatting::formatValue(printed, formatting::parseSpec(specText), specText);
    } catch (const formatting::FormatError& formatError) {
        throw error("E0505", UnicodeString::fromUTF8(formatError.what()));
    }

    m_stack.back() = createConstant(std::move(text), m_heap.objects(), IkiObjectType::RawString);
}

void VirtualMachine::concat(std::size_t count)
{
    auto* const first = m_stack.end() - count;
    std::size_t length = 0;

    for (auto* value = first; value != m_stack.end(); ++value) {
        // The verifier does not check the types: a corrupted file may join something else.
        if (!constantoperation::isTextPiece(*value)) {
            throw corruptedBinary("Concat of a value that is not a string, none, a bool or a number");
        }

        length += constantoperation::maxTextLength(*value);
    }

    RawString text;
    text.reserve(length);

    for (auto* value = first; value != m_stack.end(); ++value) {
        constantoperation::appendText(text, *value);
    }

    const auto result = createConstant(std::move(text), m_heap.objects(), IkiObjectType::RawString);
    m_stack.truncate(m_stack.size() - count);
    m_stack.push_back(result);
}
