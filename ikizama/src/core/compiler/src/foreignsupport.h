#pragma once

// What the files of the constructs of other languages share (T84: foreignparser.cpp, foreigndeclarations.cpp, ...).
#include <ikizama/core/common/diagnostic.h>
#include <ikizama/core/common/source.h>
#include <ikizama/core/compiler/token.h>

#include <memory>
#include <string>

namespace ikizama::core::compiler::foreign {

using namespace common;

using TT = Token::TokenType;
using Safety = Fix::Safety;

constexpr const char* DECLARATION = "E0132";
constexpr const char* STATEMENT = "E0133";
constexpr const char* EXPRESSION = "E0134";
constexpr const char* IMPORT = "E0135";
constexpr const char* TYPE = "E0136";

std::string quoted(const std::string& text);

Span startOf(const Span& span);

Span endOf(const Span& span);

FixEdit replace(const Span& span, std::string text);

const char* typeKeyword(TT type);

Diagnostic make(const char* code, std::string message, const Span& at, std::string label);

std::shared_ptr<Token> labelToken(const std::shared_ptr<Token>& name);

// What a value starts with, and nothing else can start with after another value (not `(`, `[` nor `-`).
bool startsValue(TT type);

} // namespace ikizama::core::compiler::foreign
