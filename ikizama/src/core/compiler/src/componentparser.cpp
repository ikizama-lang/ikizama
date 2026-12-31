// U17: the components (`.ikui` files, gui/docs/ikui.md): the part of the parser that reads a component and its tree of
// objects. The values, the conditions and the bodies are the expressions and statements of the language.
#include <ikizama/core/compiler/component.h>
#include <ikizama/core/compiler/parser.h>
#include <ikizama/core/compiler/suggestions.h>

#include "parserguards.h"

#include <algorithm>
#include <utility>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

namespace {

std::string quoted(const std::string& text)
{
    return "`" + text + "`";
}

// `onClicked`: the name of a handler.
bool isHandlerName(const std::string& name)
{
    return name.size() > 2 && name.starts_with("on") && name[2] >= 'A' && name[2] <= 'Z';
}

} // namespace

Token::TokenType Parser::typeAt(int32_t offset) const
{
    const auto index = static_cast<std::size_t>(m_current + offset);
    return index < m_tokens->size() ? (*m_tokens)[index]->type() : Token::TokenType::END_OF_FILE;
}

bool Parser::checkWord(const char* word, std::initializer_list<Token::TokenType> next) const
{
    if (typeAt(0) != Token::TokenType::IDENTIFIER || peek()->lexeme().toString() != word) {
        return false;
    }

    const auto after = typeAt(1);
    return std::find(next.begin(), next.end(), after) != next.end();
}

bool Parser::objectFollows() const
{
    int32_t at = 0;

    if (typeAt(at) != Token::TokenType::IDENTIFIER) {
        return false;
    }

    ++at;

    while (typeAt(at) == Token::TokenType::COLON_COLON && typeAt(at + 1) == Token::TokenType::IDENTIFIER) {
        at += 2;
    }

    return typeAt(at) == Token::TokenType::LEFT_BRACE;
}

void Parser::synchronizeMember(int32_t start)
{
    // A member being typed (`wid`, `anchors.`) is alone on its line: the next line that starts like a member is another
    // one, kept in the tree. Else up to the `;`, over the blocks, not past the `}` of the object.
    const auto startsMember = [this] {
        const auto name = typeAt(0) == Token::TokenType::IDENTIFIER ? peek()->lexeme().toString() : std::string();

        switch (typeAt(0)) {
            case Token::TokenType::IDENTIFIER:
                return typeAt(1) == Token::TokenType::COLON || typeAt(1) == Token::TokenType::DOT || objectFollows() ||
                       (isHandlerName(name) && typeAt(1) == Token::TokenType::LEFT_PAREN) ||
                       checkWord("property", {Token::TokenType::IDENTIFIER}) ||
                       checkWord("signal", {Token::TokenType::IDENTIFIER});
            case Token::TokenType::FOR:
            case Token::TokenType::IF:
            case Token::TokenType::HASH_LEFT_SQUARE:
            case Token::TokenType::PUBLIC:
            case Token::TokenType::PRIVATE:
            case Token::TokenType::PROTECTED:
            case Token::TokenType::OVERRIDE:
            case Token::TokenType::STATIC:
            case Token::TokenType::VAR:
            case Token::TokenType::CONST:
            case Token::TokenType::FUN:
                return true;
            default:
                return false;
        }
    };

    while (!isAtEnd() && !check(Token::TokenType::RIGHT_BRACE)) {
        if (m_current != start && peek()->line() > previous()->line() && startsMember()) {
            return;
        }

        if (check(Token::TokenType::LEFT_BRACE)) {
            skipBlock();

            if (isAtEnd() || peek()->line() > previous()->line()) {
                return;
            }

            continue;
        }

        if (advance()->type() == Token::TokenType::SEMICOLON) {
            return;
        }
    }
}

std::shared_ptr<Stmt> Parser::componentDeclaration()
{
    const auto keyword = previous();
    const auto name = expectName("component name");

    // Like a class.
    if (m_blockDepth != m_namespaceDepth || m_functionDepth != 0) {
        auto diagnostic =
            Diagnostic::error("E0114", "a component can be declared only at the top level or inside a namespace");
        diagnostic.primary = Label::at(keyword->span().to(name->span()), "not allowed here");
        report(ParserException(keyword, diagnostic));
    }

    std::optional<ClassStmt::Base> base;

    if (match({Token::TokenType::COLON})) {
        const auto typeNamesMark = m_typeNames.size();
        const auto typeStart = peek()->span().start;
        auto type = parseTypeSignature();
        base = ClassStmt::Base{
            type, Span{typeStart, previous()->span().end, previous()->span().fileId}, typeNamesSince(typeNamesMark)};
    }

    auto component = std::make_shared<ComponentStmt>(keyword, name, std::move(base));
    component->root = std::make_shared<ObjectNode>();
    auto& root = *component->root;
    root.openBrace = expect(Token::TokenType::LEFT_BRACE, "after the component name");

    const auto outerObjects = std::exchange(m_objects, {&root});
    const auto outerCount = std::exchange(m_objectCount, 1);
    ++m_classDepth;

    try {
        objectMembers(root, component.get());
    } catch (...) {
        --m_classDepth;
        m_objects = outerObjects;
        m_objectCount = outerCount;
        throw;
    }

    --m_classDepth;
    m_objects = outerObjects;
    m_objectCount = outerCount;
    root.closingBrace = expectClosing(Token::TokenType::RIGHT_BRACE, "to close the component", root.openBrace);
    root.span = keyword->span().to(previous()->span());
    return component;
}

void Parser::objectMembers(ObjectNode& object, ComponentStmt* component)
{
    ++m_blockDepth;
    struct Depth
    {
        int& depth;
        ~Depth()
        {
            --depth;
        }
    } depth{m_blockDepth};

    while (!check(Token::TokenType::RIGHT_BRACE) && !isAtEnd() && m_errors.size() < MAX_ERRORS) {
        StatementGuard guard(*this);
        const auto startToken = m_current;
        const auto declares = [this] {
            switch (typeAt(0)) {
                case Token::TokenType::HASH_LEFT_SQUARE:
                case Token::TokenType::PUBLIC:
                case Token::TokenType::PRIVATE:
                case Token::TokenType::PROTECTED:
                case Token::TokenType::ABSTRACT:
                case Token::TokenType::OVERRIDE:
                case Token::TokenType::STATIC:
                case Token::TokenType::VAR:
                case Token::TokenType::CONST:
                case Token::TokenType::FUN:
                    return true;
                default:
                    return checkWord("property", {Token::TokenType::IDENTIFIER}) ||
                           checkWord("signal", {Token::TokenType::IDENTIFIER});
            }
        };

        try {
            if (declares()) {
                if (!component) {
                    auto diagnostic =
                        Diagnostic::error("E0127", "only the component has declarations, not its objects");
                    diagnostic.primary = Label::at(peek()->span(), "a declaration in an object");
                    diagnostic.help.push_back("declare it in the component, before its objects");
                    report(ParserException(peek(), diagnostic));
                    // Read, and dropped.
                    ComponentStmt misplaced(object.type, object.type, std::nullopt);
                    classMember(misplaced.fields, misplaced.methods, &misplaced);
                    continue;
                }

                // The functions of the component are outside of the tree: `self` and `parent` are names there.
                classMember(component->fields, component->methods, component);
            }
            else if (auto member = objectMember(object)) {
                object.members.push_back(std::move(member));
            }
        } catch (const ParserException& e) {
            if (!m_statementFailed) {
                report(e);
            }

            synchronizeMember(startToken);
        }

        if (m_current == startToken && !isAtEnd()) {
            std::ignore = advance(); // always make progress
        }
    }
}

std::shared_ptr<ObjectMember> Parser::objectMember(ObjectNode& object)
{
    const auto start = peek()->span();
    const auto placed = [&](std::shared_ptr<ObjectMember> member) {
        if (member) {
            member->span = start.to(previous()->span());
        }

        return member;
    };

    // U16: before the objects, which have a name and braces too (a property named `states` is followed by `:`).
    if (checkWord("states", {Token::TokenType::LEFT_BRACE})) {
        return placed(statesMember(object));
    }

    if (checkWord("transitions", {Token::TokenType::LEFT_BRACE})) {
        return placed(transitionsMember(object));
    }

    if (auto member = treeMember(object)) {
        return member;
    }

    if (checkWord("id", {Token::TokenType::COLON})) {
        return placed(objectId(object));
    }

    // U15: `behavior opacity: ui::Ease(150);` (a property named `behavior` is followed by `:`).
    if (checkWord("behavior", {Token::TokenType::IDENTIFIER})) {
        return placed(behaviorMember());
    }

    if (check(Token::TokenType::IDENTIFIER)) {
        const auto name = peek()->lexeme().toString();
        const auto next = typeAt(1);

        if (isHandlerName(name)) {
            if (next == Token::TokenType::LEFT_BRACE || next == Token::TokenType::LEFT_PAREN) {
                return placed(handlerMember());
            }

            auto diagnostic = Diagnostic::error("E0127", "a handler is a name and a block");
            diagnostic.primary = Label::at(peek()->span(), "no block after it");
            diagnostic.help.push_back("write `" + name + " { ... }`, or `" + name +
                                      "(event) { ... }` to use what the signal gives");
            throw ParserException(peek(), diagnostic);
        }

        if (next == Token::TokenType::COLON || next == Token::TokenType::DOT) {
            return placed(propertyAssignment());
        }

        if (next == Token::TokenType::EQUAL) {
            auto diagnostic = Diagnostic::error("E0127", "a property is given its value with `:`");
            diagnostic.primary = Label::at((*m_tokens)[static_cast<std::size_t>(m_current + 1)]->span(), "not `=`");
            diagnostic.help.push_back("write `" + name + ": ...;`");
            throw ParserException(peek(), diagnostic);
        }
    }

    auto diagnostic = expected(object.isRoot() ? "a member of the component" : "a member of the object");
    diagnostic.code = "E0127";
    diagnostic.notes.push_back(
        std::string(object.isRoot() ? "a component has `property`, `signal`, `var`, `const` and `fun` declarations, "
                                    : "an object has ") +
        "properties (`width: 100.0;`), handlers (`onClicked { ... }`), behaviors (`behavior opacity: ...;`), `states`, "
        "`transitions` and objects (`ui::Text { ... }`, also after `for` and `if`)");
    throw error(diagnostic);
}

std::shared_ptr<ObjectMember> Parser::treeMember(ObjectNode& parent)
{
    const auto start = peek()->span();
    std::shared_ptr<ObjectMember> member;

    if (match({Token::TokenType::FOR})) {
        member = repeatMember(parent);
    }
    else if (match({Token::TokenType::IF})) {
        member = conditionMember(parent);
    }
    else if (objectFollows() && !isHandlerName(peek()->lexeme().toString())) {
        member = objectNode(parent);
    }

    if (member) {
        member->span = start.to(previous()->span());
    }

    return member;
}

std::shared_ptr<ObjectMember> Parser::objectId(const ObjectNode& object)
{
    auto node = std::make_shared<ObjectId>();
    node->keyword = advance();
    std::ignore = advance();
    node->name = expectName("the name of the object");
    endOfStatement("after the name of the object");
    const auto wrong = [&](const std::string& message, const std::string& label, const std::string& help) {
        auto diagnostic = Diagnostic::error("E0128", message);
        diagnostic.primary = Label::at(node->keyword->span().to(node->name->span()), label);

        if (const auto* other = object.id()) {
            diagnostic.secondary.push_back(Label::at(other->name->span(), "its name is here"));
        }

        diagnostic.help.push_back(help);
        report(ParserException(node->keyword, diagnostic));
    };

    if (object.isRoot()) {
        wrong("a component has no `id`", "the component itself", "use `this`, the component, in its whole tree");
        return nullptr;
    }

    if (object.id()) {
        wrong("an object has one `id`", "a second name", "remove one of them");
        return nullptr;
    }

    if (!object.members.empty()) {
        wrong("the `id` comes first in its object", "after other members", "move it to the first line of the object");
    }

    return node;
}

std::shared_ptr<ObjectMember> Parser::propertyAssignment()
{
    auto node = std::make_shared<PropertyAssignment>();
    node->path.push_back(advance());

    while (match({Token::TokenType::DOT})) {
        // `anchors.|` while typing: an empty name; what is on the next line is another member.
        const bool found = check(Token::TokenType::IDENTIFIER) && peek()->line() == previous()->line();
        node->path.push_back(found ? advance() : missingMember());
    }

    if (!check(Token::TokenType::COLON)) {
        // `anchors.fi` while typing: the member is kept, without a value.
        const auto found = peek();
        recover(expected("`:`", "after the name of the property"));
        node->value = std::make_shared<ErrorExpr>(found);
        node->value->setSpan(Span{previous()->span().end, previous()->span().end, previous()->span().fileId});

        if (found->line() == previous()->line()) {
            synchronizeMember(-1);
        }

        return node;
    }

    node->colon = advance();

    if (objectFollows()) {
        auto diagnostic = Diagnostic::error("E0127", "an object is not a value");
        diagnostic.primary = Label::at(peek()->span(), "an object");
        diagnostic.help.push_back("declare the object on its own with an `id`, then use its name here");
        throw ParserException(peek(), diagnostic);
    }

    node->value = expression();
    endOfStatement("after the value of the property");
    return node;
}

std::shared_ptr<ObjectMember> Parser::behaviorMember()
{
    auto node = std::make_shared<BehaviorMember>();
    node->keyword = advance();
    node->path.push_back(advance());

    while (match({Token::TokenType::DOT})) {
        const bool found = check(Token::TokenType::IDENTIFIER) && peek()->line() == previous()->line();
        node->path.push_back(found ? advance() : missingMember());
    }

    if (!check(Token::TokenType::COLON)) {
        // `behavior opa` while typing: the member is kept, without a motion.
        const auto found = peek();
        recover(expected("`:`", "after the name of the property"));
        node->value = std::make_shared<ErrorExpr>(found);
        node->value->setSpan(Span{previous()->span().end, previous()->span().end, previous()->span().fileId});

        if (found->line() == previous()->line()) {
            synchronizeMember(-1);
        }

        return node;
    }

    node->colon = advance();
    node->value = expression();
    endOfStatement("after the motion of the behavior");
    return node;
}

namespace {

// The member of the kind that the object has already, nullptr when none.
const ObjectMember* memberOf(const ObjectNode& object, ObjectMember::Kind kind)
{
    const auto found = std::find_if(
        object.members.begin(), object.members.end(), [kind](const auto& member) { return member->kind == kind; });
    return found != object.members.end() ? found->get() : nullptr;
}

} // namespace

std::shared_ptr<Token> Parser::valuesBlock(ObjectMembers& values,
                                           const std::shared_ptr<Token>& openBrace,
                                           const char* what)
{
    while (!check(Token::TokenType::RIGHT_BRACE) && !isAtEnd() && m_errors.size() < MAX_ERRORS) {
        StatementGuard guard(*this);
        const auto startToken = m_current;

        try {
            const auto next = typeAt(1);

            if (!check(Token::TokenType::IDENTIFIER) ||
                (next != Token::TokenType::COLON && next != Token::TokenType::DOT)) {
                auto diagnostic = expected("a property and its value", std::string("in ") + what);
                diagnostic.code = "E0127";
                diagnostic.notes.push_back(
                    std::string(what) +
                    (std::string(what) == "a state"
                         ? " gives values to properties: `opacity: 0.5;`, or `label.color: accent;` for another object"
                         : " gives a motion to each property it animates: `opacity: ui::Ease(150);`"));
                throw error(diagnostic);
            }

            const auto start = peek()->span();

            if (auto member = propertyAssignment()) {
                member->span = start.to(previous()->span());
                values.push_back(std::move(member));
            }
        } catch (const ParserException& e) {
            if (!m_statementFailed) {
                report(e);
            }

            synchronizeMember(startToken);
        }

        if (m_current == startToken && !isAtEnd()) {
            std::ignore = advance();
        }
    }

    if (check(Token::TokenType::RIGHT_BRACE)) {
        return advance();
    }

    recover(expected("`}`", std::string("to close ") + what, openBrace));
    return nullptr;
}

template <typename Entry>
std::shared_ptr<Token> Parser::entries(const std::shared_ptr<Token>& openBrace, const char* what, const Entry& entry)
{
    ++m_blockDepth;
    struct Depth
    {
        int& depth;
        ~Depth()
        {
            --depth;
        }
    } depth{m_blockDepth};

    while (!check(Token::TokenType::RIGHT_BRACE) && !isAtEnd() && m_errors.size() < MAX_ERRORS) {
        StatementGuard guard(*this);
        const auto startToken = m_current;

        try {
            entry();
        } catch (const ParserException& e) {
            if (!m_statementFailed) {
                report(e);
            }

            // Past the braces of the entry, or before the end of the block.
            while (!isAtEnd() && !check(Token::TokenType::RIGHT_BRACE) && !check(Token::TokenType::LEFT_BRACE)) {
                std::ignore = advance();
            }

            if (check(Token::TokenType::LEFT_BRACE)) {
                skipBlock();
            }
        }

        if (m_current == startToken && !isAtEnd()) {
            std::ignore = advance();
        }
    }

    if (check(Token::TokenType::RIGHT_BRACE)) {
        return advance();
    }

    recover(expected("`}`", std::string("to close ") + what, openBrace));
    return nullptr;
}

std::shared_ptr<ObjectMember> Parser::statesMember(const ObjectNode& object)
{
    auto node = std::make_shared<StatesMember>();
    node->keyword = advance();
    node->openBrace = advance();

    if (const auto* other = memberOf(object, ObjectMember::Kind::States)) {
        auto diagnostic = Diagnostic::error("E0263", "an object has one `states`");
        diagnostic.primary = Label::at(node->keyword->span(), "a second one");
        diagnostic.secondary.push_back(
            Label::at(static_cast<const StatesMember&>(*other).keyword->span(), "the first one is here"));
        diagnostic.help.push_back("write all its states in the first one");
        report(ParserException(node->keyword, diagnostic));
    }

    node->closingBrace = entries(node->openBrace, "`states`", [&] {
        StatesMember::State state;
        state.name = expectName("the name of a state");

        if (checkWord("when", {Token::TokenType::LEFT_PAREN})) {
            state.when = advance();
            const auto open = advance();
            state.condition = expression();
            std::ignore = expectClosing(Token::TokenType::RIGHT_PAREN, "after the condition of the state", open);
        }

        if (!check(Token::TokenType::LEFT_BRACE)) {
            auto diagnostic = expected("`{`", state.when ? "after the condition of the state" : "after its name");
            diagnostic.help.push_back("a state is written `pressed when (area.pressed) { scale: 0.97; }`");
            throw error(diagnostic);
        }

        state.openBrace = advance();
        state.closingBrace = valuesBlock(state.values, state.openBrace, "a state");
        state.span = state.name->span().to(previous()->span());
        const auto name = state.name->lexeme().toString();
        const auto same = std::find_if(node->states.begin(), node->states.end(), [&](const auto& other) {
            return other.name->lexeme().toString() == name;
        });

        if (same != node->states.end()) {
            auto diagnostic = Diagnostic::error("E0263", "two states are named " + quoted(name));
            diagnostic.primary = Label::at(state.name->span(), "the same name again");
            diagnostic.secondary.push_back(Label::at(same->name->span(), "the first one is here"));
            report(ParserException(state.name, diagnostic));
        }

        node->states.push_back(std::move(state));
    });
    return node;
}

std::shared_ptr<ObjectMember> Parser::transitionsMember(const ObjectNode& object)
{
    auto node = std::make_shared<TransitionsMember>();
    node->keyword = advance();
    node->openBrace = advance();

    if (const auto* other = memberOf(object, ObjectMember::Kind::Transitions)) {
        auto diagnostic = Diagnostic::error("E0263", "an object has one `transitions`");
        diagnostic.primary = Label::at(node->keyword->span(), "a second one");
        diagnostic.secondary.push_back(
            Label::at(static_cast<const TransitionsMember&>(*other).keyword->span(), "the first one is here"));
        diagnostic.help.push_back("write all its transitions in the first one");
        report(ParserException(node->keyword, diagnostic));
    }

    const auto stateName = [this] {
        return match({Token::TokenType::STAR}) ? previous() : expectName("the name of a state, or `*`");
    };
    node->closingBrace = entries(node->openBrace, "`transitions`", [&] {
        TransitionsMember::Transition transition;
        transition.from = stateName();

        if (!check(Token::TokenType::ARROW)) {
            auto diagnostic = expected("`->`", "after the state it comes from");
            diagnostic.help.push_back("a transition is written `* -> pressed { scale: ui::Ease(80); }`");
            throw error(diagnostic);
        }

        transition.arrow = advance();
        transition.to = stateName();
        transition.openBrace = expect(Token::TokenType::LEFT_BRACE, "after the state it goes to");
        transition.closingBrace = valuesBlock(transition.motions, transition.openBrace, "a transition");
        transition.span = transition.from->span().to(previous()->span());
        const auto same = std::find_if(node->transitions.begin(), node->transitions.end(), [&](const auto& other) {
            return other.name() == transition.name();
        });

        if (same != node->transitions.end()) {
            auto diagnostic = Diagnostic::error("E0263", "two transitions are " + quoted(transition.name()));
            diagnostic.primary = Label::at(transition.from->span().to(transition.to->span()), "the same states again");
            diagnostic.secondary.push_back(Label::at(same->from->span().to(same->to->span()), "the first one is here"));
            report(ParserException(transition.from, diagnostic));
        }

        node->transitions.push_back(std::move(transition));
    });
    return node;
}

std::shared_ptr<ObjectMember> Parser::handlerMember()
{
    auto node = std::make_shared<HandlerMember>();
    node->name = advance();
    const auto typeNamesMark = m_typeNames.size();
    auto parameters = std::make_shared<FunDeclarationStmt::ParametersListType>();
    std::vector<bool> typed;

    if (match({Token::TokenType::LEFT_PAREN})) {
        const auto open = previous();

        if (!check(Token::TokenType::RIGHT_PAREN)) {
            do {
                const auto parameter = expectName("parameter name");
                const bool hasType = match({Token::TokenType::COLON});
                parameters->push_back(FunDeclarationStmt::ParameterType(
                    parameter, hasType ? parseTypeSignature() : Type(VariableType::None)));
                typed.push_back(hasType);
            } while (match({Token::TokenType::COMMA}) && parameters->size() < 255);
        }

        std::ignore = expectClosing(Token::TokenType::RIGHT_PAREN, "to close the parameters of the handler", open);
    }

    const auto signature = node->name->span().to(previous()->span());
    auto typeNames = typeNamesSince(typeNamesMark);

    if (!check(Token::TokenType::LEFT_BRACE)) {
        auto diagnostic = expected("`{`", "before the body of the handler");
        throw error(diagnostic);
    }

    // As an anonymous function: `break` and `continue` do not leave it.
    const auto loopDepth = std::exchange(m_loopDepth, 0);
    const auto labelsStart = std::exchange(m_labelsStart, m_labels.size());
    const auto sawYield = std::exchange(m_sawYield, false);
    ++m_functionDepth;
    std::shared_ptr<Stmt> body;
    const auto restore = [&] {
        m_loopDepth = loopDepth;
        m_labelsStart = labelsStart;
        m_sawYield = sawYield;
        --m_functionDepth;
    };

    try {
        body = statement();
    } catch (...) {
        restore();
        throw;
    }

    restore();

    // Named after the handler in the stack traces.
    auto declaration =
        std::make_shared<FunDeclarationStmt>(node->name, parameters, Type(VariableType::None), std::move(body));
    declaration->setAnonymous();
    declaration->setSignatureSpans(signature, std::nullopt);
    declaration->setTypeNames(std::move(typeNames));
    std::ignore = spanned(declaration, node->name->span().start);
    node->function = std::make_shared<FunctionExpr>(node->name, declaration, std::move(typed), false, nullptr, nullptr);
    std::ignore = finish(node->function, node->name->span().start, 0);
    return node;
}

std::shared_ptr<ObjectMember> Parser::objectNode(ObjectNode& parent)
{
    NestingGuard nesting(*this);
    auto node = std::make_shared<ObjectNode>();
    node->parent = &parent;
    node->index = m_objectCount++;
    node->type = qualifiedName(advance());
    node->openBrace = expect(Token::TokenType::LEFT_BRACE, "after the name of the class");
    m_objects.push_back(node.get());

    try {
        objectMembers(*node, nullptr);
    } catch (...) {
        m_objects.pop_back();
        throw;
    }

    m_objects.pop_back();

    if (check(Token::TokenType::RIGHT_BRACE)) {
        node->closingBrace = advance();
    }
    else {
        recover(expected("`}`", "to close the object", node->openBrace));
    }

    return node;
}

ObjectBlock Parser::objectBlock(ObjectNode& parent, const std::string& after)
{
    ObjectBlock block;
    const auto wrong = [&] {
        auto diagnostic = expected("an object", after);
        diagnostic.code = "E0127";
        diagnostic.notes.push_back(
            "`for` and `if` in a tree make objects: `for (x in items) ui::Text { ... }`, or several in braces; the "
            "properties go in the objects (`visible: ready;`)");
        return error(diagnostic);
    };

    if (!match({Token::TokenType::LEFT_BRACE})) {
        auto member = treeMember(parent);

        if (!member) {
            throw wrong();
        }

        block.members.push_back(std::move(member));
        return block;
    }

    block.openBrace = previous();
    ++m_blockDepth;
    struct Depth
    {
        int& depth;
        ~Depth()
        {
            --depth;
        }
    } depth{m_blockDepth};

    while (!check(Token::TokenType::RIGHT_BRACE) && !isAtEnd() && m_errors.size() < MAX_ERRORS) {
        StatementGuard guard(*this);
        const auto startToken = m_current;

        try {
            auto member = treeMember(parent);

            if (!member) {
                throw wrong();
            }

            block.members.push_back(std::move(member));
        } catch (const ParserException& e) {
            if (!m_statementFailed) {
                report(e);
            }

            synchronizeMember(startToken);
        }

        if (m_current == startToken && !isAtEnd()) {
            std::ignore = advance();
        }
    }

    block.closingBrace = expect(Token::TokenType::RIGHT_BRACE, "to close the objects", block.openBrace);
    return block;
}

std::shared_ptr<ObjectMember> Parser::repeatMember(ObjectNode& parent)
{
    NestingGuard nesting(*this);
    auto node = std::make_shared<RepeatMember>();
    node->keyword = previous();
    const auto open = expect(Token::TokenType::LEFT_PAREN, "after `for`");

    do {
        node->variables.push_back(expectName("variable name"));
    } while (node->variables.size() < 2 && match({Token::TokenType::COMMA}));

    if (!check(Token::TokenType::IN)) {
        auto diagnostic = expected("`in`", "after the variable");
        diagnostic.help.push_back("a repeater makes an object for each element: `for (x in items) ui::Text { ... }`");
        throw error(diagnostic);
    }

    std::ignore = advance();
    node->iterable = expression();
    std::ignore = expectClosing(Token::TokenType::RIGHT_PAREN, "after the elements", open);
    node->body = objectBlock(parent, "after `for (...)`");
    return node;
}

std::shared_ptr<ObjectMember> Parser::conditionMember(ObjectNode& parent)
{
    NestingGuard nesting(*this);
    auto node = std::make_shared<ConditionMember>();

    do {
        ConditionMember::Branch branch;
        branch.keyword = previous();
        const auto word = branch.keyword->type() == Token::TokenType::IF ? "`if`" : "`elif`";
        const auto open = expect(Token::TokenType::LEFT_PAREN, std::string("after ") + word);
        branch.condition = expression();
        std::ignore = expectClosing(Token::TokenType::RIGHT_PAREN, "after the condition", open);
        branch.body = objectBlock(parent, "after the condition");
        node->branches.push_back(std::move(branch));
    } while (match({Token::TokenType::ELIF}));

    if (match({Token::TokenType::ELSE})) {
        node->elseKeyword = previous();
        node->otherwise = objectBlock(parent, "after `else`");
    }

    return node;
}

ComponentStmt::Property Parser::propertyDeclaration(int32_t start)
{
    ComponentStmt::Property property;
    property.keyword = previous();
    property.name = expectName("property name");

    if (const auto name = property.name->lexeme().toString(); isHandlerName(name)) {
        // U19: `onAccent: value;` would be a handler of the signal `accent`.
        auto diagnostic = Diagnostic::error("E0261", quoted(name) + " is the name of a handler, not of a property");
        diagnostic.primary = Label::at(property.name->span(), "starts with `on` and a capital letter");
        diagnostic.notes.push_back(
            "in the tree of a component such a name is the handler of a signal: the property could "
            "not be given a value there");
        diagnostic.help.push_back("choose another name");
        report(ParserException(property.name, diagnostic));
    }

    if (!check(Token::TokenType::COLON)) {
        auto diagnostic = expected("`:`", "after the name of the property");
        diagnostic.help.push_back("a property is declared with its type: `property " +
                                  property.name->lexeme().toString() + " : int = 0;`");
        throw error(diagnostic);
    }

    std::ignore = advance();
    const auto typeStart = peek()->span().start;
    const auto typeNamesMark = m_typeNames.size();
    property.type = parseTypeSignature();
    property.typeSpan = Span{typeStart, previous()->span().end, previous()->span().fileId};
    property.typeNames = typeNamesSince(typeNamesMark);

    if (match({Token::TokenType::EQUAL})) {
        property.value = expression();
    }

    endOfStatement("after the declaration of the property");
    property.span = Span{start, previous()->span().end, previous()->span().fileId};
    return property;
}

ComponentStmt::Signal Parser::signalDeclaration(int32_t start)
{
    ComponentStmt::Signal signal;
    signal.keyword = previous();
    signal.name = expectName("signal name");

    if (!check(Token::TokenType::LEFT_PAREN)) {
        auto diagnostic = expected("`(`", "after the name of the signal");
        diagnostic.help.push_back("a signal has parameters as a function, also when they are none: `signal " +
                                  signal.name->lexeme().toString() + "();`");
        throw error(diagnostic);
    }

    const auto open = advance();

    if (!check(Token::TokenType::RIGHT_PAREN)) {
        do {
            ComponentStmt::Signal::Parameter parameter;
            parameter.name = expectName("parameter name");
            std::ignore = expect(Token::TokenType::COLON, "after the parameter name");
            const auto typeStart = peek()->span().start;
            const auto typeNamesMark = m_typeNames.size();
            parameter.type = parseTypeSignature();
            parameter.typeSpan = Span{typeStart, previous()->span().end, previous()->span().fileId};
            parameter.typeNames = typeNamesSince(typeNamesMark);
            signal.parameters.push_back(std::move(parameter));
        } while (match({Token::TokenType::COMMA}) && signal.parameters.size() < 255);
    }

    std::ignore = expectClosing(Token::TokenType::RIGHT_PAREN, "to close the parameters of the signal", open);
    endOfStatement("after the declaration of the signal");
    signal.span = Span{start, previous()->span().end, previous()->span().fileId};
    return signal;
}
