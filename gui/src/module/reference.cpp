#include "module/reference.h"

#include <ikizama/core/common/json.h>
#include <ikizama/core/common/nativedeclarations.h>

#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace ikizama::gui {

namespace {

namespace json = core::common::json;

// The top-level parts of a list in a compact signature, split at its commas.
std::vector<std::string> splitTopLevel(std::string_view text)
{
    std::vector<std::string> parts;
    int depth = 0;
    std::size_t start = 0;

    for (std::size_t index = 0; index < text.size(); ++index) {
        const char c = text[index];

        if (c == '(' || c == '<') {
            ++depth;
        }
        else if (c == ')' || (c == '>' && index > 0 && text[index - 1] != '-')) {
            --depth;
        }
        else if (c == ',' && depth == 0) {
            parts.emplace_back(text.substr(start, index - start));
            start = index + 1;
        }
    }

    if (start < text.size()) {
        parts.emplace_back(text.substr(start));
    }

    return parts;
}

// The index of the parenthesis that closes the one at open.
std::size_t closing(std::string_view text, std::size_t open)
{
    int depth = 0;

    for (std::size_t index = open; index < text.size(); ++index) {
        if (text[index] == '(') {
            ++depth;
        }
        else if (text[index] == ')' && --depth == 0) {
            return index;
        }
    }

    return std::string_view::npos;
}

// A type of the compact form of the declarations as the guide writes it: `(int, () -> none) -> ui::Timer`, enums without
// their mark, `ui::Color | none`.
std::string prettyType(std::string_view type)
{
    std::string text;

    for (std::size_t index = 0; index < type.size(); ++index) {
        const char c = type[index];

        if (c == '#') {
            continue;
        }

        if (c == '-' && index + 1 < type.size() && type[index + 1] == '>') {
            text += " -> ";
            ++index;
        }
        else if (c == ',') {
            text += ", ";
        }
        else if (c == '|') {
            text += " | ";
        }
        else {
            text += c;
        }
    }

    return text;
}

// A function type with the names of its parameters: `(milliseconds: int, function: () -> none) -> ui::Timer`; the
// return type left out when it is none.
std::string signature(const std::string& name, std::string_view type, const json::Value& parameters)
{
    if (type.empty() || type.front() != '(') {
        return name + ": " + prettyType(type);
    }

    const std::size_t end = closing(type, 0);

    if (end == std::string_view::npos) {
        return name + prettyType(type);
    }

    const auto types = splitTopLevel(type.substr(1, end - 1));
    std::string text = name + "(";

    for (std::size_t index = 0; index < types.size(); ++index) {
        if (index > 0) {
            text += ", ";
        }

        const std::string& parameter = parameters[index]["name"].asString();

        if (!parameter.empty()) {
            text += parameter + ": ";
        }

        text += prettyType(types[index]);

        if (parameters[index].find("default") != nullptr) {
            text += " = …";
        }
    }

    text += ")";
    const std::string_view result = end + 3 <= type.size() ? type.substr(end + 3) : std::string_view();

    if (!result.empty() && result != "none") {
        text += " -> " + prettyType(result);
    }

    return text;
}

std::string number(const json::Value& value)
{
    if (value.kind() == json::Value::Kind::Integer) {
        return std::to_string(value.asInteger());
    }

    const double real = value.asDouble();
    char buffer[32];

    if (std::floor(real) == real && std::fabs(real) < 1e15) {
        std::snprintf(buffer, sizeof(buffer), "%.1f", real);
    }
    else {
        std::snprintf(buffer, sizeof(buffer), "%g", real);
    }

    return buffer;
}

std::string valueText(const json::Value& value)
{
    if (value.isNumber()) {
        return number(value);
    }

    if (value.isBool()) {
        return value.asBool() ? "true" : "false";
    }

    if (value.isString()) {
        return json::quote(value.asString());
    }

    return value.dump();
}

// A text of a table cell: no line break, no `|`.
std::string cell(std::string text)
{
    std::string result;

    for (const char c : text) {
        if (c == '\n') {
            result += ' ';
        }
        else if (c == '|') {
            result += "\\|";
        }
        else {
            result += c;
        }
    }

    return result;
}

std::string anchor(const std::string& title)
{
    std::string text;

    for (const char c : title) {
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_') {
            text += c;
        }
        else if (c >= 'A' && c <= 'Z') {
            text += char(c - 'A' + 'a');
        }
        else if (c == ' ') {
            text += '-';
        }
    }

    return text;
}

class Writer
{
public:
    Writer(const json::Value& module, std::string name) : m_module(module), m_name(std::move(name))
    {
        for (const auto& klass : m_module["classes"].asArray()) {
            m_classes[klass["name"].asString()] = &klass;
        }

        for (const auto& value : m_module["enums"].asArray()) {
            m_enums[value["name"].asString()] = &value;
        }
    }

    std::string write()
    {
        m_out += "# The module `" + m_name + "`\n\n";
        m_out +=
            "<!-- Written from the declarations of the module by moduleReference() (gui/src/module/reference.h): do "
            "not edit, run the tests with IKIZAMA_BLESS=1 (ReferenceTests). -->\n\n";
        if (const auto& text = m_module["documentation"].asString(); !text.empty()) {
            m_out += text + "\n\n";
        }

        m_out +=
            "The guide of the library is [guide.md](guide.md); this file lists everything the module has. Types are "
            "written as in the signatures of Ikizama; a property is a field of the instance (`item.width = 100.0`), "
            "read-only when it says so; `= …` marks a parameter that can be left out.\n\n";

        std::vector<const json::Value*> items;
        std::vector<const json::Value*> reactive;
        std::vector<const json::Value*> views;
        std::vector<const json::Value*> events;
        std::vector<const json::Value*> others;

        for (const auto& klass : m_module["classes"].asArray()) {
            const std::string& name = klass["name"].asString();

            if (isItem(name)) {
                items.push_back(&klass);
            }
            else if (name == "Property" || name == "Signal" || name == "Connection") {
                // U14: the property first, then the signal and its connections.
                reactive.insert(reactive.begin() + std::ptrdiff_t(name == "Property" ? 0 : reactive.size()), &klass);
            }
            else if (derivesFrom(name, "ItemProperties")) {
                views.push_back(&klass);
            }
            else if (name.ends_with("Event")) {
                events.push_back(&klass);
            }
            else {
                others.push_back(&klass);
            }
        }

        // U18: not the functions that only the code of the components calls (`$bind`).
        auto functions = m_module["functions"].asArray();
        std::erase_if(functions, [](const json::Value& function) { return function["name"].asString()[0] == '$'; });
        const auto& enums = m_module["enums"].asArray();
        // The contents.
        std::vector<std::pair<std::string, std::vector<const json::Value*>>> sections;

        if (!functions.empty()) {
            m_out += "- [Functions](#functions)\n";
        }

        reactive.insert(reactive.end(), views.begin(), views.end());

        for (const auto& [title, classes] : {std::pair{std::string("Items"), items},
                                             std::pair{std::string("Properties and signals"), reactive},
                                             std::pair{std::string("Events"), events},
                                             std::pair{std::string("Other classes"), others}}) {
            if (classes.empty()) {
                continue;
            }

            m_out += "- [" + title + "](#" + anchor(title) + "):";

            for (std::size_t index = 0; index < classes.size(); ++index) {
                const std::string& name = (*classes[index])["name"].asString();
                m_out += std::string(index == 0 ? " " : ", ") + "[" + name + "](#" + anchor(m_name + name) + ")";
            }

            m_out += "\n";
            sections.emplace_back(title, classes);
        }

        if (!enums.empty()) {
            m_out += "- [Enums](#enums)\n";
        }

        m_out += "\n";

        if (!functions.empty()) {
            m_out += "## Functions\n\n";

            for (const auto& function : functions) {
                writeFunction(function, m_name + "::");
            }
        }

        for (const auto& [title, classes] : sections) {
            m_out += "## " + title + "\n\n";

            for (const json::Value* klass : classes) {
                writeClass(*klass);
            }
        }

        if (!enums.empty()) {
            m_out += "## Enums\n\n";

            for (const auto& value : enums) {
                writeEnum(value);
            }
        }

        // One line at the end.
        while (m_out.ends_with("\n\n")) {
            m_out.pop_back();
        }

        return m_out;
    }

private:
    [[nodiscard]] bool isItem(const std::string& name) const
    {
        return derivesFrom(name, "Item");
    }

    // The class is the base or derives from it (a class of the module).
    [[nodiscard]] bool derivesFrom(const std::string& name, const std::string& root) const
    {
        std::string current = name;

        for (int depth = 0; depth < 32; ++depth) {
            if (current == root) {
                return true;
            }

            const auto found = m_classes.find(current);

            if (found == m_classes.end()) {
                return false;
            }

            const std::string& base = (*found->second)["base"].asString();
            const std::string prefix = m_name + "::";

            if (!base.starts_with(prefix)) {
                return false;
            }

            current = base.substr(prefix.size());
        }

        return false;
    }

    // A default value; of an enum of the module, the name of its member (`ui::Cursor::Arrow`).
    [[nodiscard]] std::string defaultText(const std::string& type, const json::Value& value) const
    {
        const std::string prefix = "#" + m_name + "::";

        if (type.starts_with(prefix) && value.kind() == json::Value::Kind::Integer) {
            const std::string name = type.substr(prefix.size());

            if (const auto found = m_enums.find(name); found != m_enums.end()) {
                for (const auto& member : (*found->second)["members"].asArray()) {
                    if (member[1].asInteger() == value.asInteger()) {
                        return "`" + m_name + "::" + name + "::" + member[0].asString() + "`";
                    }
                }
            }
        }

        return valueText(value);
    }

    void writeDocumentation(const json::Value& value)
    {
        if (const auto& text = value["documentation"].asString(); !text.empty()) {
            m_out += text + "\n\n";
        }
    }

    void writeFunction(const json::Value& function, const std::string& prefix)
    {
        // Overloads: one entry each.
        if (const auto& overloads = function["overloads"]; overloads.isArray()) {
            for (const auto& overload : overloads.asArray()) {
                json::Value named = overload;
                named.set("name", function["name"]);
                writeFunction(named, prefix);
            }

            return;
        }

        m_out += "#### `" +
                 signature(prefix + function["name"].asString(), function["type"].asString(), function["parameters"]) +
                 "`\n\n";
        writeDocumentation(function);
    }

    void writeClass(const json::Value& klass)
    {
        const std::string& name = klass["name"].asString();
        m_out += "### " + m_name + "::" + name + "\n\n";
        std::string facts;

        if (const auto& base = klass["base"].asString(); !base.empty()) {
            facts += "Extends `" + base + "`.";
        }

        if (const auto& contracts = klass["implements"]; contracts.isArray() && !contracts.asArray().empty()) {
            facts += std::string(facts.empty() ? "" : " ") + "Implements";

            for (std::size_t index = 0; index < contracts.asArray().size(); ++index) {
                facts += std::string(index == 0 ? " `" : ", `") + contracts[index].asString() + "`";
            }

            facts += ".";
        }

        if (const auto& children = klass["children"].asString(); !children.empty()) {
            facts += std::string(facts.empty() ? "" : " ") + "Its children are `" + children + "`.";
        }

        writeDocumentation(klass);

        if (!facts.empty()) {
            m_out += facts + "\n\n";
        }

        if (const auto& constructor = klass["constructor"]; constructor.isObject()) {
            writeConstructor(name, constructor);
        }

        if (const auto& properties = klass["properties"]; properties.isArray() && !properties.asArray().empty()) {
            m_out += "| Property | Type | Description |\n|---|---|---|\n";

            for (const auto& property : properties.asArray()) {
                std::string description = property["documentation"].asString();
                std::vector<std::string> notes;

                if (property["readOnly"].asBool()) {
                    notes.emplace_back("read-only");
                }

                if (const auto* value = property.find("default")) {
                    notes.push_back("default " + defaultText(property["type"].asString(), *value));
                }

                if (const auto *minimum = property.find("minimum"), *maximum = property.find("maximum");
                    minimum != nullptr || maximum != nullptr) {
                    notes.push_back("from " + (minimum ? number(*minimum) : std::string("…")) + " to " +
                                    (maximum ? number(*maximum) : std::string("…")));
                }

                if (const auto* step = property.find("step")) {
                    notes.push_back("step " + number(*step));
                }

                if (const auto& group = property["group"].asString(); !group.empty()) {
                    notes.push_back("group " + group);
                }

                if (!notes.empty()) {
                    description += std::string(description.empty() ? "" : " ") + "(";

                    for (std::size_t index = 0; index < notes.size(); ++index) {
                        description += (index == 0 ? "" : ", ") + notes[index];
                    }

                    description += ")";
                }

                m_out += "| `" + property["name"].asString() + "` | `" + cell(prettyType(property["type"].asString())) +
                         "` | " + cell(description) + " |\n";
            }

            m_out += "\n";
        }

        writeMembers(klass["methods"], "Methods", "");
        writeMembers(klass["staticFunctions"], "Static functions", m_name + "::" + name + "::");

        if (const auto& constants = klass["constants"]; constants.isArray() && !constants.asArray().empty()) {
            m_out += "Constants:";

            for (std::size_t index = 0; index < constants.asArray().size(); ++index) {
                const auto& constant = constants[index];
                m_out += std::string(index == 0 ? " `" : ", `") + name + "::" + constant["name"].asString() + "`";
            }

            m_out += " (`" + cell(prettyType(constants[0]["type"].asString())) + "`).\n\n";
        }
    }

    void writeConstructor(const std::string& name, const json::Value& constructor)
    {
        const auto& types = constructor["parameterTypes"].asArray();
        const auto& parameters = constructor["parameters"];
        std::string positional;
        std::size_t named = 0;

        for (std::size_t index = 0; index < types.size(); ++index) {
            const auto& parameter = parameters[index];

            if (parameter.find("default") != nullptr) {
                ++named;
                continue;
            }

            positional += std::string(positional.empty() ? "" : ", ") + parameter["name"].asString() + ": " +
                          prettyType(types[index].asString());
        }

        m_out += "**Constructor** `" + m_name + "::" + name + "(" + positional;

        if (named > 0) {
            m_out += std::string(positional.empty() ? "" : ", ") + "…";
        }

        m_out += ")`";

        if (const auto& text = constructor["documentation"].asString(); !text.empty()) {
            m_out += ": " + text;
        }

        if (named > 0) {
            std::string list;

            for (std::size_t index = 0; index < types.size(); ++index) {
                const auto& parameter = parameters[index];

                if (parameter.find("default") != nullptr) {
                    list += std::string(list.empty() ? "`" : ", `") + parameter["name"].asString() + "`";
                }
            }

            m_out += " Named arguments, all optional: " + list + ".";
        }

        m_out += "\n\n";
    }

    void writeMembers(const json::Value& members, const std::string& title, const std::string& prefix)
    {
        if (!members.isArray() || members.asArray().empty()) {
            return;
        }

        m_out += title + ":\n\n";

        for (const auto& member : members.asArray()) {
            const std::string& name = member["name"].asString();

            // The methods of the contracts (implements) are said above.
            if (prefix.empty() && member["documentation"].asString().empty() &&
                (name == "equals" || name == "toString" || name == "compare" || name == "hash")) {
                continue;
            }

            const auto entry = [&](const json::Value& function) {
                m_out += "- `" + signature(prefix + name, function["type"].asString(), function["parameters"]) + "`";

                if (const auto& text = function["documentation"].asString(); !text.empty()) {
                    m_out += ": " + text;
                }

                m_out += "\n";
            };

            if (const auto& overloads = member["overloads"]; overloads.isArray()) {
                for (const auto& overload : overloads.asArray()) {
                    entry(overload);
                }
            }
            else {
                entry(member);
            }
        }

        m_out += "\n";
    }

    void writeEnum(const json::Value& value)
    {
        m_out += "### " + m_name + "::" + value["name"].asString() + "\n\n";
        writeDocumentation(value);
        m_out += "Values:";
        const auto& members = value["members"].asArray();

        for (std::size_t index = 0; index < members.size(); ++index) {
            m_out += std::string(index == 0 ? " `" : ", `") + members[index][0].asString() + "`";
        }

        m_out += ".\n\n";
    }

    const json::Value& m_module;
    std::string m_name;
    std::map<std::string, const json::Value*> m_classes;
    std::map<std::string, const json::Value*> m_enums;
    std::string m_out;
};

} // namespace

std::string moduleReference(const core::common::NativeRegistry& registry, const std::string& module)
{
    const auto declarations = json::parse(core::common::writeNativeDeclarations(registry, {module}));

    for (const auto& value : declarations["modules"].asArray()) {
        if (value["name"].asString() == module) {
            return Writer(value, module).write();
        }
    }

    return {};
}

} // namespace ikizama::gui
