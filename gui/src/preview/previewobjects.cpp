#include "preview/previewobjects.h"

#include <ikizama/core/compiler/parser.h>
#include <ikizama/core/compiler/scanner.h>

#include <algorithm>
#include <array>
#include <limits>

namespace ikizama::gui::preview {

namespace {

void findComponents(const std::vector<std::shared_ptr<compiler::Stmt>>& statements,
                    std::vector<const compiler::ComponentStmt*>& found)
{
    for (const auto& statement : statements) {
        if (const auto* component = dynamic_cast<const compiler::ComponentStmt*>(statement.get())) {
            found.push_back(component);
        }
        else if (const auto* space = dynamic_cast<const compiler::NamespaceStmt*>(statement.get())) {
            if (space->members()) {
                findComponents(*space->members(), found);
            }
        }
    }
}

std::shared_ptr<const ParsedSource> parseSource(const std::string& name, const std::string& text)
{
    if (!compiler::isComponentFile(name)) {
        return nullptr;
    }

    auto parsed = std::make_shared<ParsedSource>();
    parsed->file = std::make_unique<common::SourceFile>(common::SourceFile::fromUtf8(name, text));
    compiler::Scanner scanner(parsed->file->text());
    // A file being typed: what can be read of it.
    scanner.setRecovery(true);
    (void)scanner.scanTokens();

    if (!scanner.tokens()) {
        return nullptr;
    }

    parsed->tokens = *scanner.tokens();
    compiler::Parser parser(std::make_shared<std::vector<std::shared_ptr<compiler::Token>>>(parsed->tokens),
                            compiler::Parser::Source::Components);
    try {
        parser.parse();
    } catch (const std::exception&) {
        return nullptr;
    }

    if (!parser.statements()) {
        return nullptr;
    }

    parsed->statements = parser.statements();
    findComponents(*parsed->statements, parsed->components);
    return parsed;
}

} // namespace

Rect sceneRect(const Item& item)
{
    const std::array<Point, 4> corners{
        Point{0, 0}, Point{item.width(), 0}, Point{0, item.height()}, Point{item.width(), item.height()}};
    float left = std::numeric_limits<float>::max();
    float top = std::numeric_limits<float>::max();
    float right = std::numeric_limits<float>::lowest();
    float bottom = std::numeric_limits<float>::lowest();

    for (const Point corner : corners) {
        const Point mapped = item.mapToScene(corner);
        left = std::min(left, mapped.x);
        top = std::min(top, mapped.y);
        right = std::max(right, mapped.x);
        bottom = std::max(bottom, mapped.y);
    }

    return {left, top, right - left, bottom - top};
}

json::Value rectJson(const Rect& rect)
{
    return json::Value::makeObject(
        {{"x", double(rect.x)}, {"y", double(rect.y)}, {"width", double(rect.width)}, {"height", double(rect.height)}});
}

std::optional<Origin> splitOrigin(const std::string& origin)
{
    const auto space = origin.rfind(' ');

    if (space == std::string::npos) {
        return std::nullopt;
    }

    const auto place = origin.substr(0, space);
    const auto column = place.rfind(':');
    const auto line = column == std::string::npos || column == 0 ? std::string::npos : place.rfind(':', column - 1);

    if (line == std::string::npos) {
        return std::nullopt;
    }

    Origin split;
    split.name = place.substr(0, line);

    try {
        split.line = std::stoi(place.substr(line + 1, column - line - 1));
        split.column = std::stoi(place.substr(column + 1));
    } catch (const std::exception&) {
        return std::nullopt;
    }

    split.path = origin.substr(space + 1);
    return split;
}

std::shared_ptr<const ParsedSource> ParseCache::get(const std::filesystem::path& path,
                                                    const std::string& name,
                                                    const std::optional<std::string>& text)
{
    if (!text) {
        return nullptr;
    }

    auto& entry = files[path];

    if (entry.first != *text || !entry.second) {
        entry = {*text, parseSource(name, *text)};
    }

    return entry.second;
}

std::pair<int, int> lspPosition(const common::SourceFile& file, std::int32_t offset)
{
    const auto position = file.position(offset);
    return {int(position.line), int(offset - file.lineStart(position.line))};
}

std::int32_t offsetOf(const common::SourceFile& file, int line, int character)
{
    if (line < 0 || file.lineCount() == 0) {
        return 0;
    }

    const auto clamped = std::min<ikisize_t>(ikisize_t(line), file.lineCount() - 1);
    return file.lineStart(clamped) + std::max(0, character);
}

ParseCache& parseCache()
{
    // One per VM thread: the preview runs on it.
    thread_local ParseCache cache;
    return cache;
}

} // namespace ikizama::gui::preview
