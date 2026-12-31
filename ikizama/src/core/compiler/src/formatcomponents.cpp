// The formatter (sourceformatter.h): the components (U19).
#include <ikizama/core/compiler/component.h>
#include <ikizama/core/compiler/stmt.h>

#include "sourceformatter.h"

#include <algorithm>
#include <functional>
#include <vector>

using namespace ikizama::core::common;

namespace ikizama::core::compiler::format {

Doc Formatter::component(const ComponentStmt& stmt)
{
    auto head = glueUntil({TT::LEFT_BRACE}, Context::Type);
    const auto members = membersOf(stmt);
    return concat({head, text(" "), objectBraces(members, true)});
}

std::vector<Formatter::Member> Formatter::membersOf(const ComponentStmt& stmt)
{
    auto members = membersOf(stmt.root->members);

    for (const auto& property : stmt.properties) {
        members.push_back({property.span.start, [this, &property] {
                               auto list = attributes(property.attributes);
                               return concat({list, fieldWithValue(property.value)});
                           }});
    }

    for (const auto& signal : stmt.signals) {
        members.push_back({signal.span.start, [this, &signal] {
                               return this->signal(signal);
                           }});
    }

    for (const auto& written : stmt.fields) {
        members.push_back({written.name->span().start, [this, &written] {
                               return field(written);
                           }});
    }

    for (const auto& method : stmt.methods) {
        members.push_back({method->name()->span().start, [this, &method] {
                               return statement(*method);
                           }});
    }

    std::sort(members.begin(), members.end(), [](const Member& a, const Member& b) { return a.position < b.position; });
    return members;
}

std::vector<Formatter::Member> Formatter::membersOf(const ObjectMembers& written)
{
    std::vector<Member> members;

    for (const auto& member : written) {
        members.push_back({member->span.start, [this, &member] {
                               return objectMember(*member);
                           }});
    }

    return members;
}

Doc Formatter::signal(const ComponentStmt::Signal& signal)
{
    std::vector<Doc> parts{attributes(signal.attributes), glueUntil({TT::LEFT_PAREN}, Context::Code)};
    parts.push_back(list(TT::LEFT_PAREN, TT::RIGHT_PAREN, signal.parameters.size(), [&](std::size_t) {
        auto name = take(TT::IDENTIFIER);
        return concat({name, typeAnnotation()});
    }));
    parts.push_back(take(TT::SEMICOLON));
    return concat(std::move(parts));
}

Doc Formatter::membersList(const std::vector<Member>& members, bool oneLine)
{
    std::vector<Doc> parts;

    for (std::size_t i = 0; i < members.size(); ++i) {
        if (i > 0) {
            parts.push_back(oneLine ? line() : hardLine(blankBeforeNext()));
        }

        parts.push_back(members[i].doc());
    }

    return concat(std::move(parts));
}

std::size_t Formatter::closingBrace() const
{
    int depth = 0;

    for (auto k = m_next; k < m_tokens.size(); ++k) {
        const auto type = m_tokens[k]->type();
        depth += type == TT::LEFT_BRACE ? 1 : type == TT::RIGHT_BRACE ? -1 : 0;

        if (depth == 0) {
            return k;
        }
    }

    fail("did not find a closing brace");
}

bool Formatter::bracesOnOneLine() const
{
    return m_info[closingBrace()].line == m_info[m_next].line;
}

Doc Formatter::withCommentsAfter(std::size_t last, const std::function<Doc()>& write)
{
    const auto comments = std::exchange(m_info[last].trailing, {});
    std::vector<Doc> parts{write()};

    for (const auto& run : comments) {
        parts.push_back(lineSuffix(run.text));
        parts.push_back(breakParent());
    }

    return concat(std::move(parts));
}

Doc Formatter::objectBraces(const std::vector<Member>& members, bool component)
{
    const bool oneLine = !component && bracesOnOneLine();

    if (members.empty() && m_info[m_next + 1].leading.empty()) {
        auto open = take(TT::LEFT_BRACE);
        return concat({open, text(" "), take(TT::RIGHT_BRACE)});
    }

    if (!oneLine) {
        return braced([&] { return membersList(members, false); }, false);
    }

    return withCommentsAfter(closingBrace(), [&] {
        auto open = take(TT::LEFT_BRACE);
        auto body = membersList(members, true);
        auto dangling = leadingComments(m_next, true);
        auto content = concat({open, indent(concat({line(), body, dangling})), line(), take(TT::RIGHT_BRACE)});
        return barrier(group(content, alwaysBreaks(content)));
    });
}

Doc Formatter::objectMember(const ObjectMember& member)
{
    switch (member.kind) {
        case ObjectMember::Kind::Id:
            return concat({glueUntil({TT::SEMICOLON}, Context::Code), take(TT::SEMICOLON)});
        case ObjectMember::Kind::Assignment: {
            const auto& assignment = static_cast<const PropertyAssignment&>(member);
            auto name = glueUntil({TT::COLON}, Context::Code);
            auto colon = take(TT::COLON);
            auto value = assigned(*assignment.value);
            return concat({name, colon, value, take(TT::SEMICOLON)});
        }
        case ObjectMember::Kind::Handler:
            return handler(static_cast<const HandlerMember&>(member));
        case ObjectMember::Kind::Behavior: {
            const auto& behavior = static_cast<const BehaviorMember&>(member);
            auto keyword = take(TT::IDENTIFIER);
            auto name = glueUntil({TT::COLON}, Context::Code);
            auto colon = take(TT::COLON);
            auto value = assigned(*behavior.value);
            return concat({keyword, text(" "), name, colon, value, take(TT::SEMICOLON)});
        }
        case ObjectMember::Kind::States: {
            auto keyword = take(TT::IDENTIFIER);
            std::vector<Member> entries;

            for (const auto& state : static_cast<const StatesMember&>(member).states) {
                entries.push_back({state.name->span().start, [this, &state] {
                                       std::vector<Doc> parts{take(TT::IDENTIFIER), text(" ")};

                                       if (state.condition) {
                                           parts.push_back(take(TT::IDENTIFIER));
                                           parts.push_back(text(" "));
                                           parts.push_back(condition(*state.condition));
                                           parts.push_back(text(" "));
                                       }

                                       parts.push_back(objectBraces(membersOf(state.values)));
                                       return concat(std::move(parts));
                                   }});
            }

            return concat({keyword, text(" "), objectBraces(entries)});
        }
        case ObjectMember::Kind::Transitions: {
            auto keyword = take(TT::IDENTIFIER);
            std::vector<Member> entries;

            for (const auto& transition : static_cast<const TransitionsMember&>(member).transitions) {
                entries.push_back({transition.from->span().start, [this, &transition] {
                                       std::vector<Doc> parts{takeAny(), text(" ")};
                                       parts.push_back(take(TT::ARROW));
                                       parts.push_back(text(" "));
                                       parts.push_back(takeAny());
                                       parts.push_back(text(" "));
                                       parts.push_back(objectBraces(membersOf(transition.motions)));
                                       return concat(std::move(parts));
                                   }});
            }

            return concat({keyword, text(" "), objectBraces(entries)});
        }
        case ObjectMember::Kind::Object: {
            const auto& node = static_cast<const ObjectNode&>(member);
            auto type = glueUntil({TT::LEFT_BRACE}, Context::Type);
            return concat({type, text(" "), objectBraces(membersOf(node.members))});
        }
        case ObjectMember::Kind::Repeat: {
            const auto& repeat = static_cast<const RepeatMember&>(member);
            std::vector<Doc> parts{take(TT::FOR), text(" "), take(TT::LEFT_PAREN)};
            parts.push_back(glueUntil({TT::IN}, Context::Code));
            parts.push_back(text(" "));
            parts.push_back(take(TT::IN));
            parts.push_back(text(" "));
            parts.push_back(expression(*repeat.iterable));
            parts.push_back(take(TT::RIGHT_PAREN));
            parts.push_back(text(" "));
            parts.push_back(objectBlock(repeat.body));
            return concat(std::move(parts));
        }
        case ObjectMember::Kind::Condition:
            return objectCondition(static_cast<const ConditionMember&>(member));
    }

    fail("met an unknown member of an object");
}

Doc Formatter::objectBlock(const ObjectBlock& block)
{
    return block.openBrace ? objectBraces(membersOf(block.members)) : objectMember(*block.members.front());
}

Doc Formatter::objectCondition(const ConditionMember& member)
{
    auto last = m_next;

    while (m_tokens[last]->span().end < member.span.end) {
        ++last;
    }

    const bool oneLine = m_info[last].line == m_info[m_next].line;
    const auto branches = [&] {
        std::vector<Doc> parts;

        for (std::size_t i = 0; i < member.branches.size(); ++i) {
            const auto& branch = member.branches[i];

            if (i > 0) {
                parts.push_back(oneLine ? line() : hardLine());
            }

            parts.push_back(takeAny());
            parts.push_back(text(" "));
            parts.push_back(condition(*branch.condition));
            parts.push_back(text(" "));
            parts.push_back(objectBlock(branch.body));
        }

        if (member.elseKeyword) {
            parts.push_back(oneLine ? line() : hardLine());
            parts.push_back(take(TT::ELSE));
            parts.push_back(text(" "));
            parts.push_back(objectBlock(member.otherwise));
        }

        auto content = concat(std::move(parts));
        return oneLine ? group(content) : content;
    };
    return oneLine ? withCommentsAfter(last, branches) : branches();
}

Doc Formatter::handler(const HandlerMember& member)
{
    const auto& declaration = *member.function->declaration();
    std::vector<Doc> parts{take(TT::IDENTIFIER)};

    if (at(TT::LEFT_PAREN)) {
        parts.push_back(parameters(declaration));
    }

    parts.push_back(text(" "));
    const auto& body = *declaration.body();

    if (static_cast<const BlockStmt&>(body).statements()->empty() && m_info[m_next + 1].leading.empty()) {
        auto open = take(TT::LEFT_BRACE);
        parts.push_back(concat({open, text(" "), take(TT::RIGHT_BRACE)}));
        return concat(std::move(parts));
    }

    parts.push_back(withCommentsAfter(closingBrace(), [&] {
        auto oneLine = bracesOnOneLine() ? blockOnOneLine(body) : nullptr;
        auto broken = block(body);
        return oneLine ? choice(oneLine, broken) : broken;
    }));
    return concat(std::move(parts));
}

Doc Formatter::blockOnOneLine(const Stmt& body)
{
    const auto last = closingBrace();

    for (auto k = m_next; k <= last; ++k) {
        if (!m_info[k].leading.empty() || !m_info[k].trailing.empty()) {
            return nullptr;
        }
    }

    const auto next = m_next;
    const auto lastType = m_lastType;
    const bool unary = m_unary;
    m_oneLine = true;
    auto doc = block(body);
    m_oneLine = false;

    for (auto k = next; k <= last; ++k) {
        m_info[k].leadingWritten = false;
    }

    m_next = next;
    m_lastType = lastType;
    m_unary = unary;
    return alwaysBreaks(doc) ? nullptr : doc;
}

} // namespace ikizama::core::compiler::format
