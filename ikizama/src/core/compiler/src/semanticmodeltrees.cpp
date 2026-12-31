// SemanticModel: the queries about the trees of the components (U19) and the attributes.
#include <ikizama/core/compiler/semanticmodel.h>
#include "nametext.h"
#include <ikizama/core/compiler/scanner.h>

#include <algorithm>
#include <functional>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

std::vector<const SemanticModel::ComponentTree*> SemanticModel::components(int32_t fileId) const
{
    std::vector<const ComponentTree*> result;

    for (const auto& component : m_components) {
        if (component.nameSpan.fileId == fileId) {
            result.push_back(&component);
        }
    }

    return result;
}

bool SemanticModel::insideTree(int32_t fileId, int32_t offset) const
{
    for (const auto* component : components(fileId)) {
        const auto& root = component->objects.front();

        if (!contains(root.body, fileId, offset)) {
            continue;
        }

        // The functions of the component are outside of it, the values of its properties are not.
        return std::none_of(root.members.begin(), root.members.end(), [&](const TreeMember& member) {
            return member.kind == TreeMember::Kind::Declaration && contains(member.range, fileId, offset) &&
                   offset < member.range.end && !(member.value && contains(*member.value, fileId, offset));
        });
    }

    return false;
}

std::optional<Type> SemanticModel::assignedTypeAt(int32_t fileId, int32_t offset) const
{
    for (const auto* component : components(fileId)) {
        // The value of a property of an object, or of a state (U16), where the offset is.
        const auto isAt = [&](const TreeMember& member) {
            if (member.kind != TreeMember::Kind::Property || offset <= member.nameSpan.end) {
                return false;
            }

            // In the value, or where it goes: after the `:`.
            const auto end = std::max(member.value ? member.value->end : 0, member.nameSpan.end);
            return offset <= end || text(fileId, end, offset).find_first_not_of(" \t:") == std::string::npos;
        };
        const auto typeOf = [&](std::optional<Type> type, const std::string& path) {
            std::size_t start = 0;

            while (type && start <= path.size()) {
                const auto dot = std::min(path.find('.', start), path.size());
                const auto name = path.substr(start, dot - start);
                const auto members = membersOf(*type);
                const auto it =
                    std::find_if(members.begin(), members.end(), [&name](const Member& m) { return m.name == name; });
                type = it != members.end() && it->kind == Member::Kind::Property ? it->type : std::nullopt;
                start = dot + 1;
            }

            return type;
        };

        for (const auto& object : component->objects) {
            for (const auto& member : object.members) {
                if (object.type && isAt(member)) {
                    return typeOf(object.type, member.name);
                }

                if (member.kind != TreeMember::Kind::States) {
                    continue;
                }

                for (const auto& state : member.blocks) {
                    for (const auto& value : state.members) {
                        if (!isAt(value)) {
                            continue;
                        }

                        // `label.color`: of the object `label`.
                        const auto dot = value.name.find('.');

                        if (const auto* named = dot != std::string::npos
                                                    ? component->objectNamed(value.name.substr(0, dot))
                                                    : nullptr) {
                            return typeOf(named->type, value.name.substr(dot + 1));
                        }

                        return typeOf(object.type, value.name);
                    }
                }
            }
        }
    }

    return std::nullopt;
}

const SemanticModel::TreeObject* SemanticModel::ComponentTree::objectNamed(const std::string& id) const
{
    const auto found = std::find_if(
        objects.begin(), objects.end(), [&](const auto& object) { return !id.empty() && object.id == id; });
    return found != objects.end() ? &*found : nullptr;
}

std::optional<SemanticModel::TreePosition> SemanticModel::treePositionAt(int32_t fileId, int32_t offset) const
{
    using TT = Token::TokenType;
    TreePosition position;

    for (const auto* component : components(fileId)) {
        for (std::size_t i = 0; i < component->objects.size(); ++i) {
            // The innermost one: the objects come after the ones around them.
            if (contains(component->objects[i].body, fileId, offset)) {
                position.component = component;
                position.object = i;
            }
        }
    }

    if (!position.component) {
        return std::nullopt;
    }

    // Not in a value, in the body of a handler, in a declaration; in the braces of a repeater or of a condition there are
    // only objects.
    const std::function<bool(const std::vector<TreeMember>&)> outside = [&](const std::vector<TreeMember>& members) {
        for (const auto& member : members) {
            if (offset < member.range.start || offset > member.range.end) {
                continue;
            }

            const bool atStart = offset == member.range.start;
            const bool after = offset == member.range.end && member.value && offset > member.value->end;

            switch (member.kind) {
                case TreeMember::Kind::Declaration:
                    if (!atStart && offset < member.range.end) {
                        return false;
                    }

                    break;
                case TreeMember::Kind::Handler:
                    if (offset > member.nameSpan.end && offset < member.range.end) {
                        return false;
                    }

                    break;
                case TreeMember::Kind::Property:
                case TreeMember::Kind::Behavior:
                    if (offset > member.nameSpan.end && !after) {
                        return false;
                    }

                    break;
                case TreeMember::Kind::Repeat:
                case TreeMember::Kind::Condition:
                    if (member.value && contains(*member.value, fileId, offset)) {
                        return false;
                    }

                    for (const auto& block : member.blocks) {
                        if (block.condition && contains(*block.condition, fileId, offset)) {
                            return false;
                        }

                        if (offset >= block.range.start && offset <= block.range.end) {
                            position.objectsOnly =
                                position.objectsOnly ||
                                (block.braces && offset > block.range.start && offset < block.range.end);
                            if (!outside(block.members)) {
                                return false;
                            }
                        }
                    }

                    break;
                case TreeMember::Kind::States:
                case TreeMember::Kind::Transitions: {
                    if (offset <= member.nameSpan.end) {
                        break;
                    }

                    const bool transitions = member.kind == TreeMember::Kind::Transitions;
                    const auto block = std::find_if(member.blocks.begin(), member.blocks.end(), [&](const auto& b) {
                        return offset > b.range.start && offset < b.range.end;
                    });

                    if (block == member.blocks.end()) {
                        // The name of a state: a new one in `states`, one of them in `transitions`.
                        if (offset < member.range.end) {
                            position.stateName = true;
                            position.behavior = transitions;
                            position.inState = true;
                        }

                        break;
                    }

                    position.inState = true;
                    position.behavior = transitions;

                    for (const auto& value : block->members) {
                        if (offset < value.nameSpan.start || offset > value.nameSpan.end) {
                            position.given.push_back(value.name);
                        }
                    }

                    if (!outside(block->members)) {
                        return false;
                    }

                    break;
                }
                default:
                    break;
            }
        }

        return true;
    };

    if (!outside(position.component->objects[position.object].members)) {
        return std::nullopt;
    }

    // What is written before the offset.
    const auto& source = m_sources[static_cast<std::size_t>(fileId)];
    Scanner scanner(source.text());
    scanner.setRecovery(true);
    std::ignore = scanner.scanTokens();
    const auto& tokens = *scanner.tokens();
    std::size_t next = 0; // the first token that ends after the offset

    while (next < tokens.size() && tokens[next]->type() != TT::END_OF_FILE && tokens[next]->span().end <= offset) {
        ++next;
    }

    if (next < tokens.size()) {
        const auto& token = *tokens[next];
        const bool inToken = token.type() != TT::END_OF_FILE && token.span().start < offset;
        const bool inComment = std::any_of(token.comments().begin(), token.comments().end(), [&](const auto& comment) {
            return comment.span.start < offset && offset <= comment.span.end;
        });

        if (inComment) {
            return std::nullopt;
        }

        if (inToken) {
            // In the middle of a name: what is before the offset.
            if (token.type() != TT::IDENTIFIER) {
                return std::nullopt;
            }

            position.prefix = text(fileId, token.span().start, offset);
        }
    }

    auto index = static_cast<std::ptrdiff_t>(next) - 1;
    const auto typeAt = [&](std::ptrdiff_t i) {
        return i >= 0 ? tokens[static_cast<std::size_t>(i)]->type() : TT::END_OF_FILE;
    };
    const auto nameAt = [&](std::ptrdiff_t i) {
        return tokens[static_cast<std::size_t>(i)]->lexeme().toString();
    };

    if (position.prefix.empty() && index >= 0 && tokens[static_cast<std::size_t>(index)]->span().end == offset) {
        const auto written = text(fileId, tokens[static_cast<std::size_t>(index)]->span().start, offset);

        if (!written.empty() && std::all_of(written.begin(), written.end(), isNameCharacter) &&
            !(written[0] >= '0' && written[0] <= '9')) {
            position.prefix = written;
            --index;
        }
    }

    while (typeAt(index) == TT::DOT && typeAt(index - 1) == TT::IDENTIFIER) {
        position.groups.insert(position.groups.begin(), nameAt(index - 1));
        index -= 2;
    }

    // U15: `behavior opa`.
    if (typeAt(index) == TT::IDENTIFIER && nameAt(index) == "behavior" &&
        (typeAt(index - 1) == TT::SEMICOLON || typeAt(index - 1) == TT::LEFT_BRACE ||
         typeAt(index - 1) == TT::RIGHT_BRACE)) {
        position.behavior = true;
        --index;
    }

    while (position.groups.empty() && typeAt(index) == TT::COLON_COLON && typeAt(index - 1) == TT::IDENTIFIER) {
        // `ui::Te`: the name of a class.
        position.objectsOnly = true;
        index -= 2;
    }

    const auto isHandler = [&](std::ptrdiff_t i) {
        if (typeAt(i) != TT::IDENTIFIER) {
            return false;
        }

        const auto name = nameAt(i);
        return name.size() > 2 && name.starts_with("on") && name[2] >= 'A' && name[2] <= 'Z';
    };
    // The token before the `(` of the `)` at an index.
    const auto beforeParentheses = [&](std::ptrdiff_t i) {
        int depth = 0;

        for (; i >= 0; --i) {
            depth += typeAt(i) == TT::RIGHT_PAREN ? 1 : typeAt(i) == TT::LEFT_PAREN ? -1 : 0;

            if (depth == 0) {
                return i - 1;
            }
        }

        return i;
    };
    const auto makesObjects = [&](std::ptrdiff_t i) {
        if (typeAt(i) == TT::ELSE) {
            return true;
        }

        if (typeAt(i) != TT::RIGHT_PAREN) {
            return false;
        }

        const auto keyword = typeAt(beforeParentheses(i));
        return keyword == TT::FOR || keyword == TT::IF || keyword == TT::ELIF;
    };

    if (position.stateName) {
        // U16: at the start of a transition, or after its arrow.
        if (typeAt(index) != TT::ARROW && typeAt(index) != TT::LEFT_BRACE && typeAt(index) != TT::RIGHT_BRACE) {
            return std::nullopt;
        }

        for (const auto& member : position.component->objects[position.object].members) {
            for (const auto& state : member.kind == TreeMember::Kind::States && position.behavior
                                         ? member.blocks
                                         : std::vector<TreeMember::Block>{}) {
                position.states.push_back(state.name);
            }
        }

        return position;
    }

    switch (typeAt(index)) {
        case TT::SEMICOLON:
        case TT::RIGHT_BRACE:
            break;
        case TT::LEFT_BRACE:
            if (isHandler(index - 1) ||
                (typeAt(index - 1) == TT::RIGHT_PAREN && isHandler(beforeParentheses(index - 1)))) {
                return std::nullopt;
            }

            position.objectsOnly = position.objectsOnly || makesObjects(index - 1);
            break;
        default:
            if (!makesObjects(index)) {
                return std::nullopt;
            }

            position.objectsOnly = true;
            break;
    }

    if (position.objectsOnly && !position.groups.empty()) {
        return std::nullopt;
    }

    return position;
}

bool SemanticModel::isAnimated(const Type& type) const
{
    if (type.kind() == VariableType::Real || type.kind() == VariableType::Int) {
        return true;
    }

    const auto name = type.toString();
    return std::find(m_animatedClasses.begin(), m_animatedClasses.end(), name) != m_animatedClasses.end();
}

const std::string* SemanticModel::Attribute::argument(const std::string& parameter) const
{
    for (const auto& [given, value] : arguments) {
        if (given == parameter) {
            return &value;
        }
    }

    return nullptr;
}

std::vector<std::pair<std::string, const AttributeDefinition*>> SemanticModel::attributesOf(int32_t fileId) const
{
    std::vector<std::pair<std::string, const AttributeDefinition*>> result;

    for (const auto& attribute : knownAttributes()) {
        result.emplace_back(attribute.name, &attribute);
    }

    if (const auto it = m_moduleAttributes.find(fileId); it != m_moduleAttributes.end()) {
        for (const auto& [name, definition] : it->second) {
            result.emplace_back(name, &definition);
        }
    }

    return result;
}

const AttributeDefinition* SemanticModel::findAttribute(int32_t fileId, const std::string& name) const
{
    if (const auto it = m_moduleAttributes.find(fileId); it != m_moduleAttributes.end()) {
        if (const auto definition = it->second.find(name); definition != it->second.end()) {
            return &definition->second;
        }
    }

    return name.find("::") == std::string::npos ? ::ikizama::core::compiler::findAttribute(name) : nullptr;
}

std::optional<SemanticModel::AttributeName> SemanticModel::attributeAt(int32_t fileId, int32_t offset) const
{
    for (const auto& attribute : m_attributes) {
        if (contains(attribute.span, fileId, offset)) {
            return attribute;
        }
    }

    return std::nullopt;
}
