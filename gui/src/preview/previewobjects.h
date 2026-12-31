#pragma once

// The objects of the files of components, as the preview finds them: their places in the text and in the window.
#include "items/item.h"

#include <ikizama/core/common/json.h>
#include <ikizama/core/common/source.h>
#include <ikizama/core/compiler/component.h>
#include <ikizama/core/compiler/stmt.h>

#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ikizama::gui::preview {

namespace common = core::common;
namespace compiler = core::compiler;
namespace json = core::common::json;

// The rectangle of an item in its window (the box around its corners, for a turned one).
Rect sceneRect(const Item& item);

json::Value rectJson(const Rect& rect);

// An origin of an object (`card.ikui:12:5 Card/Column/Text`): the name of its file, its line and column (from 1, in
// characters) and its path.
struct Origin
{
    std::string name;
    int line = 0;
    int column = 0;
    std::string path;
};

std::optional<Origin> splitOrigin(const std::string& origin);

// A file of components parsed, for the places of its objects; nullopt when it does not parse.
struct ParsedSource
{
    std::unique_ptr<common::SourceFile> file;
    std::vector<std::shared_ptr<compiler::Token>> tokens;
    std::shared_ptr<std::vector<std::shared_ptr<compiler::Stmt>>> statements;
    std::vector<const compiler::ComponentStmt*> components;
};

// The objects of the components of a file with their paths.
template <typename Visit>
void forEachObjectPath(const ParsedSource& parsed, const Visit& visit)
{
    for (const auto* component : parsed.components) {
        if (!component->root) {
            continue;
        }

        const auto paths = compiler::componentObjectPaths(*component);

        if (paths.empty()) {
            continue;
        }

        visit(*component->root, paths[0]);
        compiler::forEachObject(component->root->members, [&](const compiler::ObjectNode& node) {
            const auto index = static_cast<std::size_t>(node.index);

            if (index < paths.size()) {
                visit(node, paths[index]);
            }
        });
    }
}

// LSP: the line from 0 and the character in UTF-16 code units of an offset.
std::pair<int, int> lspPosition(const common::SourceFile& file, std::int32_t offset);

std::int32_t offsetOf(const common::SourceFile& file, int line, int character);

// The parsed files, by path and text (a hover asks for them at each move of the pointer).
struct ParseCache
{
    std::map<std::filesystem::path, std::pair<std::string, std::shared_ptr<const ParsedSource>>> files;

    std::shared_ptr<const ParsedSource> get(const std::filesystem::path& path,
                                            const std::string& name,
                                            const std::optional<std::string>& text);
};

ParseCache& parseCache();

} // namespace ikizama::gui::preview
