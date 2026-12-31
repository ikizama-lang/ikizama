#include "tokentext.h"

#include <cctype>
#include <map>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

namespace ikizama::core::compiler {

const char* fixedText(Token::TokenType type)
{
    switch (type) {
        case Token::TokenType::LEFT_PAREN:
            return "(";
        case Token::TokenType::RIGHT_PAREN:
            return ")";
        case Token::TokenType::LEFT_BRACE:
            return "{";
        case Token::TokenType::RIGHT_BRACE:
            return "}";
        case Token::TokenType::LEFT_SQUARE:
            return "[";
        case Token::TokenType::RIGHT_SQUARE:
            return "]";
        case Token::TokenType::COMMA:
            return ",";
        case Token::TokenType::DOT:
            return ".";
        case Token::TokenType::COLON:
            return ":";
        case Token::TokenType::COLON_COLON:
            return "::";
        case Token::TokenType::NAMESPACE:
            return "namespace";
        case Token::TokenType::IMPORT:
            return "import";
        case Token::TokenType::IN:
            return "in";
        case Token::TokenType::IS:
            return "is";
        case Token::TokenType::QUESTION:
            return "?";
        case Token::TokenType::EXPORT:
            return "export";
        case Token::TokenType::AS:
            return "as";
        case Token::TokenType::SEMICOLON:
            return ";";
        case Token::TokenType::MINUS:
            return "-";
        case Token::TokenType::MINUS_EQUAL:
            return "-=";
        case Token::TokenType::ARROW:
            return "->";
        case Token::TokenType::PLUS:
            return "+";
        case Token::TokenType::PLUS_EQUAL:
            return "+=";
        case Token::TokenType::STAR:
            return "*";
        case Token::TokenType::STAR_EQUAL:
            return "*=";
        case Token::TokenType::SLASH:
            return "/";
        case Token::TokenType::SLASH_EQUAL:
            return "/=";
        case Token::TokenType::BANG:
            return "!";
        case Token::TokenType::BANG_EQUAL:
            return "!=";
        case Token::TokenType::EQUAL:
            return "=";
        case Token::TokenType::EQUAL_EQUAL:
            return "==";
        case Token::TokenType::EQUAL_EQUAL_EQUAL:
            return "===";
        case Token::TokenType::BANG_EQUAL_EQUAL:
            return "!==";
        case Token::TokenType::LESS:
            return "<";
        case Token::TokenType::LESS_EQUAL:
            return "<=";
        case Token::TokenType::GREATER:
            return ">";
        case Token::TokenType::GREATER_EQUAL:
            return ">=";
        case Token::TokenType::PERCENT:
            return "%";
        case Token::TokenType::PERCENT_EQUAL:
            return "%=";
        case Token::TokenType::AMPERSAND:
            return "&";
        case Token::TokenType::AMPERSAND_EQUAL:
            return "&=";
        case Token::TokenType::PIPE:
            return "|";
        case Token::TokenType::PIPE_EQUAL:
            return "|=";
        case Token::TokenType::CARET:
            return "^";
        case Token::TokenType::CARET_EQUAL:
            return "^=";
        case Token::TokenType::TILDE:
            return "~";
        case Token::TokenType::LESS_LESS:
            return "<<";
        case Token::TokenType::LESS_LESS_EQUAL:
            return "<<=";
        case Token::TokenType::HASH_LEFT_SQUARE:
            return "#[";
        case Token::TokenType::GREATER_GREATER:
            return ">>";
        case Token::TokenType::GREATER_GREATER_EQUAL:
            return ">>=";
        case Token::TokenType::EQUAL_GREATER:
            return "=>";
        case Token::TokenType::QUESTION_QUESTION:
            return "??";
        case Token::TokenType::CLASS:
            return "class";
        case Token::TokenType::ELIF:
            return "elif";
        case Token::TokenType::ELSE:
            return "else";
        case Token::TokenType::ENUM:
            return "enum";
        case Token::TokenType::FALSE:
            return "false";
        case Token::TokenType::FUN:
            return "fun";
        case Token::TokenType::FOR:
            return "for";
        case Token::TokenType::IF:
            return "if";
        case Token::TokenType::MATCH:
            return "match";
        case Token::TokenType::NONE:
            return "none";
        case Token::TokenType::RETURN:
            return "return";
        case Token::TokenType::SUPER:
            return "super";
        case Token::TokenType::ABSTRACT:
            return "abstract";
        case Token::TokenType::OVERRIDE:
            return "override";
        case Token::TokenType::PRIVATE:
            return "private";
        case Token::TokenType::PROTECTED:
            return "protected";
        case Token::TokenType::PUBLIC:
            return "public";
        case Token::TokenType::STATIC:
            return "static";
        case Token::TokenType::THIS:
            return "this";
        case Token::TokenType::TRUE:
            return "true";
        case Token::TokenType::USE:
            return "use";
        case Token::TokenType::TYPENAME:
            return "typename";
        case Token::TokenType::TYPEOF:
            return "typeof";
        case Token::TokenType::VAR:
            return "var";
        case Token::TokenType::CONST:
            return "const";
        case Token::TokenType::BREAK:
            return "break";
        case Token::TokenType::TRY:
            return "try";
        case Token::TokenType::CATCH:
            return "catch";
        case Token::TokenType::FINALLY:
            return "finally";
        case Token::TokenType::PANIC:
            return "panic";
        case Token::TokenType::YIELD:
            return "yield";
        case Token::TokenType::CONTINUE:
            return "continue";
        case Token::TokenType::WHILE:
            return "while";
        case Token::TokenType::BOOL_TYPE:
            return "bool";
        case Token::TokenType::INT_TYPE:
            return "int";
        case Token::TokenType::REAL_TYPE:
            return "real";
        case Token::TokenType::STRING_TYPE:
            return "string";
        default:
            return nullptr;
    }
}

bool isKeyword(Token::TokenType type)
{
    switch (type) {
        case Token::TokenType::AND:
        case Token::TokenType::OR:
        case Token::TokenType::RESERVED:
            return true;
        default:
            break;
    }

    const auto* text = fixedText(type);
    return text && std::isalpha(static_cast<unsigned char>(text[0]));
}

std::string describe(const Token& token)
{
    switch (token.type()) {
        case Token::TokenType::END_OF_FILE:
            return "end of file";
        case Token::TokenType::IDENTIFIER:
            return "identifier `" + token.lexeme().toString() + "`";
        case Token::TokenType::NUMBER:
            return "number `" + (token.written().empty() ? token.lexeme().toString() : token.written()) + "`";
        case Token::TokenType::STRING:
            return "string literal";
        case Token::TokenType::BYTES:
            return "bytes literal";
        case Token::TokenType::INTERPOLATION_START:
            return "interpolated string";
        case Token::TokenType::INTERPOLATION_MIDDLE:
        case Token::TokenType::INTERPOLATION_END:
            return "`}`";
        case Token::TokenType::FORMAT_SPEC:
            return "format specification `:" + token.lexeme().toString() + "`";
        case Token::TokenType::AND:
        case Token::TokenType::OR:
            return "operator `" + token.lexeme().toString() + "`";
        case Token::TokenType::RESERVED:
            return "reserved word `" + token.lexeme().toString() + "`";
        default:
            break;
    }

    if (const auto* text = fixedText(token.type())) {
        return std::string(isKeyword(token.type()) ? "keyword `" : "`") + text + "`";
    }

    return "`" + token.lexeme().toString() + "`";
}

std::string quoted(Token::TokenType type)
{
    const auto* text = fixedText(type);
    return std::string("`") + (text ? text : "?") + "`";
}

std::string notANameHelp(const Token& token)
{
    if (token.type() == Token::TokenType::RESERVED) {
        static const std::map<std::string, std::string> alternatives = {
            {"type", "kind"}, {"module", "unit"}, {"where", "place"}, {"operator", "op"}, {"struct", "record"}};
        const auto word = token.lexeme().toString();
        const auto alternative = alternatives.find(word);
        return "`" + word + "` is reserved for a future version of the language and cannot be used as a name" +
               (alternative != alternatives.end() ? ": choose another one, for example `" + alternative->second + "`"
                                                  : std::string(": choose another one"));
    }

    const auto* text = fixedText(token.type());
    return "`" + (text ? std::string(text) : token.lexeme().toString()) + "` is a keyword and cannot be used as a name";
}

} // namespace ikizama::core::compiler
