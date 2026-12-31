#pragma once

#include <ikizama/core/common/json.h>

#include <cstddef>
#include <optional>
#include <string>

namespace ikizama::core::lsp {

struct LineRange
{
    std::size_t first = 0;
    // After the last one.
    std::size_t last = 0;
};

// The `TextEdit`s of LSP that change a text into another one, a group of lines each; only: the ones that touch these lines.
[[nodiscard]] ::ikizama::core::common::json::Value lineTextEdits(const std::string& before,
                                                                 const std::string& after,
                                                                 const std::optional<LineRange>& only = std::nullopt);

} // namespace ikizama::core::lsp
