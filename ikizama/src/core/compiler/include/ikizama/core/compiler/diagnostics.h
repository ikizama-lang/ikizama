#pragma once

#include <ikizama/core/common/diagnostic.h>
#include <ikizama/core/compiler/compileexception.h>
#include <ikizama/core/compiler/internalerror.h>
#include <ikizama/core/compiler/parserexception.h>
#include <ikizama/core/compiler/scanner.h>

namespace ikizama {
namespace core {
namespace compiler {

// Conversions of the errors of the scanner, parser and compiler to diagnostics (codes in docs/errors.md).
[[nodiscard]] ::ikizama::core::common::Diagnostic toDiagnostic(const Scanner::ErrorInfo& error);
[[nodiscard]] ::ikizama::core::common::Diagnostic toDiagnostic(const ParserException& error);
[[nodiscard]] ::ikizama::core::common::Diagnostic toDiagnostic(const CompileException& error);
// A bug of the compiler (T16e): no code, "internal compiler error: ..." with the phase and a request to report
// it, in the style of rustc.
[[nodiscard]] ::ikizama::core::common::Diagnostic toDiagnostic(const InternalCompilerError& error);

} // namespace compiler
} // namespace core
} // namespace ikizama
