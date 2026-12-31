#include "foreignsupport.h"

#include <ikizama/core/compiler/foreign.h>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

namespace ikizama::core::compiler::foreign {

std::string quoted(const std::string& text)
{
    return "`" + text + "`";
}

Span startOf(const Span& span)
{
    return Span{span.start, span.start, span.fileId};
}

Span endOf(const Span& span)
{
    return Span{span.end, span.end, span.fileId};
}

FixEdit replace(const Span& span, std::string text)
{
    return FixEdit{span, std::move(text), {}};
}

const char* typeKeyword(TT type)
{
    switch (type) {
        case TT::BOOL_TYPE:
            return "bool";
        case TT::INT_TYPE:
            return "int";
        case TT::REAL_TYPE:
            return "real";
        case TT::STRING_TYPE:
            return "string";
        default:
            return nullptr;
    }
}

Diagnostic make(const char* code, std::string message, const Span& at, std::string label)
{
    auto diagnostic = Diagnostic::error(code, std::move(message));
    diagnostic.primary = Label::at(at, std::move(label));
    return diagnostic;
}

std::shared_ptr<Token> labelToken(const std::shared_ptr<Token>& name)
{
    return std::make_shared<Token>(TT::LABEL,
                                   name->line(),
                                   name->column(),
                                   name->span().start,
                                   Variant("@" + name->lexeme().toString()),
                                   name->span());
}

bool startsValue(TT type)
{
    switch (type) {
        case TT::IDENTIFIER:
        case TT::NUMBER:
        case TT::STRING:
        case TT::BYTES:
        case TT::INTERPOLATION_START:
        case TT::TRUE:
        case TT::FALSE:
        case TT::NONE:
        case TT::THIS:
        case TT::BANG:
        case TT::FUN:
        case TT::IF:
            return true;
        default:
            return false;
    }
}

} // namespace ikizama::core::compiler::foreign
