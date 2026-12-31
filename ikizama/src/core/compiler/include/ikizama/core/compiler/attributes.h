#pragma once

#include <ikizama/core/common/diagnostic.h>
#include <ikizama/core/common/native.h>
#include <ikizama/core/common/source.h>
#include <ikizama/core/compiler/attribute.h>

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace ikizama::core::compiler {

// T34b: the attributes the compiler knows (attribute.h for their syntax): where each one can be written and its
// arguments. There are no attributes defined by the programs; T78a: the native modules define attributes
// (NativeAttribute), written qualified where the module is imported (`#[ui::preview]`).

// What an attribute is written before (common/native.h: the native modules declare attributes too, T78a).
using ::ikizama::core::common::AttributeTarget;

// "a function", "a field", ... (for the messages).
[[nodiscard]] std::string attributeTargetName(AttributeTarget target);

struct AttributeDefinition
{
    struct Parameter
    {
        enum class Kind {
            String,
            Name,
            // T78a: for the attributes of the native modules.
            Int,
            Real,
            Bool
        };
        std::string name;
        Kind kind = Kind::String;
        // Can be written without its name, in this position.
        bool positional = false;
        // T78a: must be given (the attributes of the language have only optional arguments).
        bool required = false;
    };

    std::string name;
    // One sentence, for the hover of the tools and the messages.
    std::string description;
    // AttributeTarget values.
    unsigned targets = 0;
    // All optional.
    std::vector<Parameter> parameters;
    // T34c: instead of parameters, a list of names from this set (`#[derive(equatable, key)]`): at least one, each
    // once, in any order. Checked arguments: each name with an empty value. With a sentence each (for the tools).
    struct Name
    {
        std::string name;
        std::string description;
    };
    std::vector<Name> names;

    // T78a: an attribute of a native module, named with its module (`ui::preview`).
    [[nodiscard]] static AttributeDefinition fromNative(const ::ikizama::core::common::NativeAttribute& attribute,
                                                        const std::string& module);
};

[[nodiscard]] const std::vector<AttributeDefinition>& knownAttributes();
// nullptr for an unknown name.
[[nodiscard]] const AttributeDefinition* findAttribute(const std::string& name);

// The arguments of a checked attribute, by parameter name (the text of a string, the name of a name).
using AttributeArguments = std::map<std::string, std::string>;

// T78a: the attributes of the native modules imported by a file, by their name as written there (`ui::preview`, with
// the name of the import); the definitions are named with the name of their module.
using ModuleAttributes = std::map<std::string, AttributeDefinition>;

// Checks the attributes of a declaration (E0242 unknown, E0243 not allowed there, E0244 wrong arguments, E0245
// repeated); what: the declaration, for the messages ("the function `f`"). Returns the valid ones, by name (T78a: an
// attribute of a module by the name of its definition, `ui::preview`). moduleAttributes: the attributes of the native
// modules imported by the file (nullptr: none).
[[nodiscard]] std::map<std::string, AttributeArguments> checkAttributes(
    const Attributes& attributes,
    AttributeTarget target,
    ::ikizama::core::common::DiagnosticBag& diagnostics,
    const ModuleAttributes* moduleAttributes = nullptr);

// `#[deprecated]` of a declaration (also of a compiled library: then without a declaration span).
struct Deprecation
{
    // "function `area`", "field `Point.x`".
    std::string what;
    std::string note;
    std::string since;
    // The declaration (no warning for the uses inside it) and its attribute; none for a compiled library.
    std::optional<::ikizama::core::common::Span> declaration;
    std::optional<::ikizama::core::common::Span> attribute;

    // `deprecated since 1.2: use area`, `deprecated` (the text kept by the compiled libraries is the note and since).
    [[nodiscard]] std::string describe() const;
};

// The deprecated declarations of a compilation, by the token of their name (Symbol::declToken, the name of a field or
// of a method, the token made for a name of a compiled library).
class Deprecations
{
public:
    void add(const Token* name, Deprecation deprecation)
    {
        m_byName[name] = std::move(deprecation);
    }
    [[nodiscard]] const Deprecation* find(const Token* name) const;
    [[nodiscard]] bool empty() const
    {
        return m_byName.empty();
    }
    void clear()
    {
        m_byName.clear();
        m_warned.clear();
    }

    // W0009 for a use (at) of the declaration named by name, when it is deprecated: once per use (an expression can
    // be analyzed more than once), never inside the deprecated declaration itself.
    void use(const Token& at, const Token* name, ::ikizama::core::common::DiagnosticBag& diagnostics) const;

private:
    std::map<const Token*, Deprecation> m_byName;
    mutable std::set<std::pair<int32_t, int32_t>> m_warned;
};

} // namespace ikizama::core::compiler
