#pragma once

// T50: a program compiled with its semantic model, for the tests of the model.

#include <ikizama/core/compiler/pipeline.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <vector>

namespace ikizama::tests::semantic {

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

using Kind = SemanticModel::SymbolInfo::Kind;
using Role = SemanticModel::Occurrence::Role;

struct Compiled
{
    Compilation compilation;
    std::string text;

    [[nodiscard]] const SemanticModel& model() const
    {
        return *compilation.model;
    }

    // The offset of the n-th occurrence (0-based) of needle, plus delta (the sources of the tests are ASCII: UTF-16
    // offsets are byte offsets).
    [[nodiscard]] int32_t at(const std::string& needle, int32_t delta = 0, int n = 0) const
    {
        std::size_t position = text.find(needle);

        for (int i = 0; i < n && position != std::string::npos; ++i) {
            position = text.find(needle, position + 1);
        }

        EXPECT_NE(position, std::string::npos) << needle;
        return static_cast<int32_t>(position) + delta;
    }

    // The symbol at the n-th occurrence of needle.
    [[nodiscard]] const SemanticModel::SymbolInfo* symbolAt(const std::string& needle, int n = 0) const
    {
        const auto occurrence = model().symbolAt(0, at(needle, 0, n));
        return occurrence ? &model().symbol(occurrence->symbol) : nullptr;
    }

    [[nodiscard]] std::vector<std::string> visibleAt(int32_t offset) const
    {
        std::vector<std::string> names;

        for (const auto& visible : model().visibleSymbolsAt(0, offset)) {
            names.push_back(visible.name);
        }

        return names;
    }

    [[nodiscard]] std::vector<std::string> membersAt(int32_t offset) const
    {
        std::vector<std::string> names;
        const auto members = model().membersAt(0, offset);
        EXPECT_TRUE(members.has_value());

        for (const auto& member : members.value_or(std::vector<SemanticModel::Member>{})) {
            names.push_back(member.name);
        }

        return names;
    }
};

inline Compiled compile(const std::string& text)
{
    CompilationOptions options;
    options.semanticModel = true;
    Compiled result{compileSource(UnicodeString::fromUTF8(text), options), text};
    EXPECT_TRUE(result.compilation.model);
    EXPECT_EQ(result.compilation.model->internalError(), "");
    return result;
}

inline bool contains(const std::vector<std::string>& names, const std::string& name)
{
    return std::find(names.begin(), names.end(), name) != names.end();
}

} // namespace ikizama::tests::semantic
