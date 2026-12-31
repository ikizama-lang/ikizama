// T53: the debugger of the embedding API (ikizama/debugger.h): the values shown.

#include "debuggerimpl.h"

using namespace ::ikizama::core;
using namespace ::ikizama::core::common;
using namespace ::ikizama::embed;

namespace {

// A string as the debug console shows it: quoted, with its escapes.
// The longest text of a value in a variable (the children show the rest).
constexpr std::size_t MAX_VALUE_TEXT = 200;

std::string shortened(std::string text)
{
    if (text.size() > MAX_VALUE_TEXT) {
        // Not in the middle of a UTF-8 sequence.
        std::size_t end = MAX_VALUE_TEXT;

        while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) {
            --end;
        }

        text = text.substr(0, end) + "…";
    }

    return text;
}

// The name of the type of a value, from what it is at run time (a value of a union, of a type parameter).
std::string runtimeTypeName(const Constant& value)
{
    switch (value.p.data.type) {
        case ConstantType::IkiNone:
            return "none";
        case ConstantType::IkiBool:
            return "bool";
        case ConstantType::IkiInt64:
            return "int";
        case ConstantType::IkiReal64:
            return "real";
        case ConstantType::IkiObject:
            break;
    }

    const auto* object = value.p.data.as.ikiObject;

    if (!object) {
        return "none";
    }

    switch (object->type()) {
        case IkiObjectType::RawString:
        case IkiObjectType::UnicodeString:
            return "string";
        case IkiObjectType::Bytes:
            return "bytes";
        case IkiObjectType::List:
            return "list";
        case IkiObjectType::Map:
            return "map";
        case IkiObjectType::Set:
            return "set";
        case IkiObjectType::Deque:
            return "deque";
        case IkiObjectType::Heap:
            return "heap";
        case IkiObjectType::Tuple:
            return static_cast<const TupleObject*>(object)->isVariant() ? "enum" : "tuple";
        case IkiObjectType::Instance:
            return Type::shownClassName(static_cast<const Instance*>(object)->klass()->id());
        case IkiObjectType::Error:
            return "error";
        case IkiObjectType::Generator:
            return "generator";
        case IkiObjectType::Closure:
        case IkiObjectType::Function:
        case IkiObjectType::NativeFunction:
        case IkiObjectType::BoundMethod:
            return "function";
        default:
            return "object";
    }
}

// The static type of a value when it tells more than its kind at run time.
std::string typeName(const Constant& value, const Type& type)
{
    if (type.kind() == VariableType::None || type.isUnion() || type.isTypeParameter() || type.isUnresolved()) {
        return runtimeTypeName(value);
    }

    const auto text = type.toString();
    return text.empty() ? runtimeTypeName(value) : text;
}

// The type of the elements of a container, when the type tells it.
Type elementType(const Type& type)
{
    return type.hasElements() ? type.element() : Type();
}

} // namespace

Debugger::Variable Debugger::Impl::describe(const std::string& name, const Constant& value, const Type& type) const
{
    Variable variable;
    variable.name = name;
    variable.type = typeName(value, type);
    const auto text = [&] {
        return toUtf8(UnicodeString::fromUTF8(static_cast<NativeContext&>(machine).printableValue(value).toString()));
    };

    if (value.p.data.type != ConstantType::IkiObject || !value.p.data.as.ikiObject) {
        variable.value = static_cast<NativeContext&>(machine).printableValue(value).toString();
        return variable;
    }

    const auto* object = value.p.data.as.ikiObject;
    std::size_t count = 0;

    switch (object->type()) {
        case IkiObjectType::RawString:
            variable.value = shortened(stringLiteral(*object->toRawStringPtr()));
            return variable;
        case IkiObjectType::Bytes:
            // T65: by their literal (not expandable: the bytes are in it).
            variable.value = shortened(bytesLiteral(*object->toRawStringPtr()));
            return variable;
        case IkiObjectType::List:
        case IkiObjectType::Set:
        case IkiObjectType::Heap:
            count = object->type() == IkiObjectType::Set ? static_cast<const MapObject*>(object)->size()
                                                         : static_cast<const ListObject*>(object)->items().size();
            break;
        case IkiObjectType::Map:
            count = static_cast<const MapObject*>(object)->size();
            break;
        case IkiObjectType::Deque:
            count = static_cast<const DequeObject*>(object)->items().size();
            break;
        case IkiObjectType::Tuple:
            count = static_cast<const TupleObject*>(object)->items().size();
            break;
        case IkiObjectType::Instance:
            count = static_cast<const Instance*>(object)->fields().size();
            break;
        case IkiObjectType::Error:
            count = 2;
            break;
        case IkiObjectType::Closure:
        case IkiObjectType::Function:
        case IkiObjectType::NativeFunction:
        case IkiObjectType::BoundMethod:
            variable.value = "<function " + (type.isFunction() ? type.toString() : std::string("?")) + ">";
            return variable;
        default:
            break;
    }

    if (object->type() == IkiObjectType::Error) {
        variable.value = shortened(text());
    }
    else {
        std::string preview;
        this->preview(preview, value, false);
        variable.value = shortened(std::move(preview));
    }

    if (count > 0) {
        variable.count = static_cast<int>(count);
        Reference reference;
        reference.kind = Reference::Kind::Value;
        reference.value = value;
        reference.type = type;
        variable.reference = addReference(std::move(reference));
    }

    return variable;
}

void Debugger::Impl::preview(std::string& text, const Constant& value, bool nested) const
{
    auto& context = static_cast<NativeContext&>(machine);

    if (value.p.data.type != ConstantType::IkiObject || !value.p.data.as.ikiObject) {
        text += context.printableValue(value).toString();
        return;
    }

    const auto* object = value.p.data.as.ikiObject;
    // The elements of a container, until the text is long enough.
    const auto items = [&](const char* open, const char* close, std::size_t count, const auto& item) {
        if (nested) {
            text += std::string(open) + (count == 0 ? "" : "…") + close;
            return;
        }

        text += open;

        for (std::size_t i = 0; i < count; ++i) {
            if (text.size() > MAX_VALUE_TEXT) {
                text += ", …";
                break;
            }

            if (i > 0) {
                text += ", ";
            }

            item(i);
        }

        text += close;
    };

    switch (object->type()) {
        case IkiObjectType::RawString:
            text += stringLiteral(*object->toRawStringPtr());
            return;
        case IkiObjectType::List:
        case IkiObjectType::Heap: {
            const auto& list = static_cast<const ListObject*>(object)->items();
            items("[", "]", list.size(), [&](std::size_t i) { preview(text, list[i], true); });
            return;
        }
        case IkiObjectType::Deque: {
            const auto& list = static_cast<const DequeObject*>(object)->items();
            items("[", "]", list.size(), [&](std::size_t i) { preview(text, list[i], true); });
            return;
        }
        case IkiObjectType::Set: {
            const auto& entries = static_cast<const MapObject*>(object)->entries();
            items("{", "}", entries.size(), [&](std::size_t i) { preview(text, entries[i].first, true); });
            return;
        }
        case IkiObjectType::Map: {
            const auto& entries = static_cast<const MapObject*>(object)->entries();
            items("{", "}", entries.size(), [&](std::size_t i) {
                preview(text, entries[i].first, true);
                text += ": ";
                preview(text, entries[i].second, true);
            });
            return;
        }
        case IkiObjectType::Tuple: {
            const auto* tuple = static_cast<const TupleObject*>(object);

            if (tuple->isVariant()) {
                break;
            }

            const auto& list = tuple->items();
            items("(", ")", list.size(), [&](std::size_t i) { preview(text, list[i], true); });
            return;
        }
        case IkiObjectType::Instance: {
            const auto* instance = static_cast<const Instance*>(object);

            if (instance->klass()->contracts().toString >= 0) {
                break; // a `printable` class: its toString()
            }

            const auto& names = instance->klass()->fields();
            const auto fields = instance->fields();
            text += instance->klass()->name() + " ";
            items("{", "}", fields.size(), [&](std::size_t i) {
                text += (i < names.size() ? names[i] : std::to_string(i)) + ": ";
                preview(text, fields[i], true);
            });
            return;
        }
        case IkiObjectType::Closure:
        case IkiObjectType::Function:
        case IkiObjectType::NativeFunction:
        case IkiObjectType::BoundMethod:
            text += "<function>";
            return;
        default:
            break;
    }

    text += toUtf8(UnicodeString::fromUTF8(context.printableValue(value).toString()));
}

std::vector<Debugger::Variable> Debugger::Impl::children(const Reference& reference) const
{
    std::vector<Variable> result;
    const auto& value = reference.value;

    if (value.p.data.type != ConstantType::IkiObject || !value.p.data.as.ikiObject) {
        return result;
    }

    const auto* object = value.p.data.as.ikiObject;
    const auto& type = reference.type;

    switch (object->type()) {
        case IkiObjectType::List:
        case IkiObjectType::Heap: {
            const auto& items = static_cast<const ListObject*>(object)->items();

            for (std::size_t i = 0; i < items.size(); ++i) {
                result.push_back(describe("[" + std::to_string(i) + "]", items[i], elementType(type)));
            }

            break;
        }
        case IkiObjectType::Deque: {
            const auto& items = static_cast<const DequeObject*>(object)->items();

            for (std::size_t i = 0; i < items.size(); ++i) {
                result.push_back(describe("[" + std::to_string(i) + "]", items[i], elementType(type)));
            }

            break;
        }
        case IkiObjectType::Set: {
            const auto& entries = static_cast<const MapObject*>(object)->entries();

            for (std::size_t i = 0; i < entries.size(); ++i) {
                result.push_back(describe("[" + std::to_string(i) + "]", entries[i].first, elementType(type)));
            }

            break;
        }
        case IkiObjectType::Map: {
            const bool typed = type.kind() == VariableType::Map;

            for (const auto& [key, item] : static_cast<const MapObject*>(object)->entries()) {
                const auto keyText = describe("", key, typed ? type.key() : Type()).value;
                result.push_back(describe("[" + keyText + "]", item, typed ? type.value() : Type()));
            }

            break;
        }
        case IkiObjectType::Tuple: {
            const auto& items = static_cast<const TupleObject*>(object)->items();
            const bool typed = type.isTuple() && type.elements().size() == items.size();

            for (std::size_t i = 0; i < items.size(); ++i) {
                result.push_back(describe(std::to_string(i), items[i], typed ? type.elements()[i] : Type()));
            }

            break;
        }
        case IkiObjectType::Instance: {
            const auto* instance = static_cast<const Instance*>(object);
            const auto& names = instance->klass()->fields();
            const auto fields = instance->fields();

            for (std::size_t i = 0; i < fields.size(); ++i) {
                result.push_back(describe(i < names.size() ? names[i] : std::to_string(i), fields[i], Type()));
            }

            break;
        }
        case IkiObjectType::Error: {
            const auto* error = static_cast<const ErrorObject*>(object);
            result.push_back(Variable{"code", stringLiteral(error->code()), "string", 0, 0});
            result.push_back(Variable{"message", shortened(stringLiteral(error->message())), "string", 0, 0});
            break;
        }
        default:
            break;
    }

    return result;
}
