#pragma once

#include <ikizama/core/common/json.h>
#include <ikizama/core/common/library.h>
#include <ikizama/core/common/native.h>
#include <ikizama/core/compiler/formatter.h>
#include <ikizama/core/compiler/pipeline.h>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>

// U35 (DU15): the requests of the visual editor to the language server (`ikui/designer/...`, gui/docs/designer.md),
// answered from the compilation of a document by the core of the designer (compiler/designer.h).

namespace ikizama::core::lsp::designer {

struct Document
{
    std::string uri;
    std::filesystem::path path;
    const std::string& text;
    std::int64_t version = 0;
    const ::ikizama::core::compiler::Compilation& compilation;
    // T77c: its file id there.
    int32_t file = 0;
};

// `ikui/designer/model`: the components of the document and their objects.
[[nodiscard]] ::ikizama::core::common::json::Value model(const Document& document);

// `ikui/designer/properties`: what the panel shows of an object: its properties (with their metadata and their value
// in the text) and its handlers.
[[nodiscard]] ::ikizama::core::common::json::Value properties(const Document& document, const std::string& object);

// `ikui/designer/palette`: the classes that can be objects of the document: those it sees, and the components of the
// compiled libraries that it could import (libraryNames).
[[nodiscard]] ::ikizama::core::common::json::Value palette(const Document& document,
                                                           const ::ikizama::core::common::NativeRegistry& natives,
                                                           const ::ikizama::core::common::LibraryLoader& libraries,
                                                           const std::vector<std::string>& libraryNames);

// `ikui/designer/apply`: an operation as a WorkspaceEdit of the document, or the reason it is refused; compile: the
// program with another text of the document, to check that the operation adds no error.
[[nodiscard]] ::ikizama::core::common::json::Value apply(
    const Document& document,
    const ::ikizama::core::common::json::Value& operation,
    const ::ikizama::core::compiler::FormatOptions& format,
    const std::function<::ikizama::core::compiler::Compilation(const std::string& text)>& compile);

} // namespace ikizama::core::lsp::designer
