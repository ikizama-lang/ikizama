#pragma once

// T67: how the answers write the symbols, their signatures and the places in the sources.

#include <ikizama/core/common/json.h>
#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/core/compiler/semanticmodel.h>

#include <filesystem>
#include <functional>
#include <string>
#include <utility>

namespace ikizama {
namespace query {

using core::common::json::Value;
using core::compiler::SemanticModel;

// The places in the files of a compilation.
class Places
{
public:
    // shown: how the path of a file is written.
    Places(const core::compiler::Compilation& compilation,
           std::function<std::string(const std::filesystem::path&)> shown);

    // `geo.iki:4:12`, 1-based, in characters.
    [[nodiscard]] std::string text(const core::common::Span& span) const;
    // The members `file` and `range` of a place, as in the diagnostics (docs/tools.md): 0-based, in UTF-16 code units.
    void add(Value& object, const core::common::Span& span) const;
    [[nodiscard]] Value range(const core::common::Span& span) const;
    [[nodiscard]] std::string file(int32_t fileId) const;
    // The line of the source where the span starts, without the spaces around it.
    [[nodiscard]] std::string line(const core::common::Span& span) const;

private:
    const core::compiler::Compilation& m_compilation;
    std::function<std::string(const std::filesystem::path&)> m_shown;
};

// What is known of a symbol: `name`, `kind`, `signature`, `type`, `documentation`, ...; its place, when it is declared in
// a file of places (nullptr: not said).
[[nodiscard]] Value symbolValue(const SemanticModel::SymbolInfo& symbol, const Places* places);
// ... and of a member of a type: also `from`, the class that declares it.
[[nodiscard]] Value memberValue(const SemanticModel& model, const SemanticModel::Member& member, const Places* places);
[[nodiscard]] Value signatureValue(const SemanticModel::Signature& signature);

[[nodiscard]] std::vector<std::string> linesOf(const std::string& text);

} // namespace query
} // namespace ikizama
