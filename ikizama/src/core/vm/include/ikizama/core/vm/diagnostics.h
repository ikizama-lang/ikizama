#pragma once

#include <ikizama/core/common/diagnostic.h>
#include <ikizama/core/common/source.h>
#include <ikizama/core/vm/virtualmachineexception.h>

#include <string>
#include <vector>

namespace ikizama {
namespace core {
namespace vm {

// A runtime error as a diagnostic: the failing expression as primary label, the stack trace as a note.
[[nodiscard]] ::ikizama::core::common::Diagnostic toDiagnostic(const VirtualMachineException& error);

// T66: a runtime error as JSON (docs/tools.md): its diagnostic, with the stack trace and the error value as data instead of
// notes. names: the files by id; sources: by file id, nullptr when the text is not available.
[[nodiscard]] std::string runtimeErrorToJson(const VirtualMachineException& error,
                                             const std::vector<std::string>& names,
                                             const std::vector<const ::ikizama::core::common::SourceFile*>& sources);

} // namespace vm
} // namespace core
} // namespace ikizama
