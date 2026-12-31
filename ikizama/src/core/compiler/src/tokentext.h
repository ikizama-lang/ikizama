#pragma once

// The tokens as the messages of the parser name them.
#include <ikizama/core/compiler/token.h>

#include <string>

namespace ikizama::core::compiler {

// Source text of the tokens that always have the same text (punctuation, keywords).
const char* fixedText(Token::TokenType type);

bool isKeyword(Token::TokenType type);

// "keyword `var`", "identifier `x`", "`;`", "end of file", ...
std::string describe(const Token& token);

std::string quoted(Token::TokenType type);

// Why a keyword (T55: or a reserved word) cannot be written where a name is expected.
std::string notANameHelp(const Token& token);

} // namespace ikizama::core::compiler
