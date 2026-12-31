#pragma once

#include <ikizama/core/common/diagnostic.h>
#include <ikizama/core/common/function.h>
#include <ikizama/core/common/source.h>
#include <ikizama/core/compiler/classes.h>

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

// U18 (DU15): the catalog of the components of a program (the `.ikui` files) for the tools of the host, as the
// declarations of the native modules (T80) are the one of its items: the palette and the panel of the properties of the
// visual editor read both. `ikizama-dev components <file>` writes it.

namespace ikizama {
namespace core {
namespace compiler {

class ComponentStmt;
class Token;

struct ComponentDescription
{
    struct Property
    {
        std::string name;
        // As written in the messages (`list<string>`, `ui::Color`).
        std::string type;
        ::ikizama::core::common::Function::Visibility visibility =
            ::ikizama::core::common::Function::Visibility::Public;
        // The text of its value in the source, empty without one; whether it is a literal (the editor changes it in a
        // form).
        std::string value;
        bool isLiteral = false;
        std::string documentation;
        // The attributes of the modules written before it (`#[ui::metadata(group = "Text")]`).
        std::vector<::ikizama::core::common::Function::Attribute> attributes;
    };
    struct Signal
    {
        std::string name;
        // The names and the types of its values.
        std::vector<std::pair<std::string, std::string>> parameters;
        ::ikizama::core::common::Function::Visibility visibility =
            ::ikizama::core::common::Function::Visibility::Public;
        std::string documentation;
    };

    std::string name;
    // The file, by id and name, and the position of the name (1-based).
    int32_t fileId = 0;
    std::string file;
    int line = 0;
    int column = 0;
    bool exported = false;
    // Its base class, empty without one; the class of the objects it takes inside it, empty when it takes none.
    std::string base;
    std::string children;
    // U21: the object of its tree that holds them (`#[container(content)]`), its own or the one of its base.
    std::string container;
    std::string documentation;
    std::vector<Property> properties;
    std::vector<Signal> signals;
    // U16: the names of its own states (`states { ... }`), in their order.
    std::vector<std::string> states;
    std::vector<::ikizama::core::common::Function::Attribute> attributes;
};

// The description of a component, from the class that the compiler made of it.
[[nodiscard]] ComponentDescription describeComponent(
    const ComponentStmt& component,
    const ClassInfo& klass,
    const ::ikizama::core::common::SourceFile& source,
    const std::function<std::string(const Token*)>& documentation,
    const std::function<std::vector<::ikizama::core::common::Function::Attribute>(const Token*)>& attributes);

// The catalog as JSON: `{"ikizama-components": 1, "components": [...]}`.
[[nodiscard]] std::string writeComponentCatalog(const std::vector<ComponentDescription>& components);

} // namespace compiler
} // namespace core
} // namespace ikizama
