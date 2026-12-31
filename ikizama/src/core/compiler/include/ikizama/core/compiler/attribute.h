#pragma once

#include <ikizama/core/common/source.h>
#include <ikizama/core/compiler/token.h>

#include <memory>
#include <string>
#include <vector>

namespace ikizama::core::compiler {

// T34b: `#[name]`, `#[name(argument, ...)]` before a declaration, which tells the compiler something about it
// (`#[deprecated("use area")]`). The known attributes, where they go and their arguments are in attributes.h; the parser
// accepts any name.
struct Attribute
{
    // An argument: a value (a name, a string, a number, `true` or `false`), written alone or as `name = value`.
    struct Argument
    {
        // nullptr for an argument without a name.
        std::shared_ptr<Token> name;
        std::shared_ptr<Token> value;
    };

    // The `#[` token.
    std::shared_ptr<Token> hash;
    // T78a: the names before the last one of a qualified name (`ui` of `#[ui::preview]`), empty for an attribute of the
    // language.
    std::vector<std::shared_ptr<Token>> qualifier;
    std::shared_ptr<Token> name;
    // Written with parentheses (`#[test()]` has none but is written with them).
    bool parentheses = false;
    std::vector<Argument> arguments;
    // From `#[` to `]`.
    ::ikizama::core::common::Span span;

    // The name as written (`deprecated`, `ui::preview`).
    [[nodiscard]] std::string fullName() const
    {
        std::string text;

        for (const auto& part : qualifier) {
            text += part->lexeme().toString() + "::";
        }

        return text + name->lexeme().toString();
    }
    // From the first name to the last one.
    [[nodiscard]] ::ikizama::core::common::Span nameSpan() const
    {
        const auto& first = qualifier.empty() ? name : qualifier.front();
        return ::ikizama::core::common::Span{first->span().start, name->span().end, name->span().fileId};
    }
};

using Attributes = std::vector<Attribute>;

} // namespace ikizama::core::compiler
