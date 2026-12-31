#include <ikizama/core/compiler/compileexception.h>
#include <ikizama/core/compiler/environment.h>
#include <ikizama/core/compiler/internalerror.h>
#include <ikizama/core/compiler/semanticrecorder.h>
#include <ikizama/core/compiler/token.h>

#include <cassert>
#include <functional>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

Environment::Environment(const std::shared_ptr<Environment>& enclosingEnv)
    : m_enclosingEnv(enclosingEnv)
    , m_recorder(enclosingEnv ? enclosingEnv->m_recorder : nullptr)
{
}

Environment::Environment(const std::shared_ptr<Environment>& enclosingEnv, bool functionBoundary)
    : m_enclosingEnv(enclosingEnv)
    , m_functionBoundary(functionBoundary)
    , m_recorder(enclosingEnv ? enclosingEnv->m_recorder : nullptr)
{
}

Environment::Environment(const std::shared_ptr<Environment>& enclosingEnv,
                         const RawString& prefix,
                         Environment* storage)
    : m_prefix(prefix)
    , m_storage(storage)
    , m_enclosingEnv(enclosingEnv)
    , m_recorder(enclosingEnv ? enclosingEnv->m_recorder : nullptr)
{
    assert(!prefix.empty() && storage && enclosingEnv);
}

Environment::Definition Environment::define(Symbol::Kind kind,
                                            const std::shared_ptr<Token>& token,
                                            const std::optional<Type>& type,
                                            ikisize_t stackIndex)
{
    assert(token);

    const auto name = token->lexeme().toString();
    const auto definition = m_prefix.empty() ? defineNamed(name, kind, token, type, stackIndex)
                                             : m_storage->defineNamed(m_prefix + name, kind, token, type, stackIndex);
    if (definition.symbol && m_recorder) {
        m_recorder->defined(shared_from_this(), *definition.symbol);
    }

    return definition;
}

Environment::Definition Environment::defineNamed(const RawString& name,
                                                 Symbol::Kind kind,
                                                 const std::shared_ptr<Token>& token,
                                                 const std::optional<Type>& type,
                                                 ikisize_t stackIndex)
{
    if (auto it = m_symbols.find(name); it != m_symbols.end()) {
        return Definition{nullptr, &it->second};
    }

    Symbol symbol;
    symbol.kind = kind;
    symbol.type = type;
    symbol.declToken = token;
    symbol.stackIndex = stackIndex;
    symbol.isMutable = kind == Symbol::Kind::Variable || kind == Symbol::Kind::Parameter;
    symbol.key = name;

    return Definition{&m_symbols.emplace(name, std::move(symbol)).first->second, nullptr};
}

std::vector<std::string> Environment::visibleNames() const
{
    std::vector<std::string> names;

    for (const Environment* env = this; env; env = env->m_enclosingEnv.get()) {
        if (!env->m_prefix.empty()) {
            const auto members = env->memberNames();
            names.insert(names.end(), members.begin(), members.end());
        }

        for (const auto& [name, symbol] : env->m_symbols) {
            // The members of namespaces are reached through their namespace (or its scope, above).
            if (name.find("::") == RawString::npos) {
                names.push_back(name);
            }
        }
    }

    return names;
}

std::vector<std::string> Environment::memberNames(bool exportedOnly) const
{
    std::vector<std::string> names;

    if (m_prefix.empty()) {
        return names;
    }

    for (const auto& [name, symbol] : m_storage->m_symbols) {
        if (name.starts_with(m_prefix) && name.find("::", m_prefix.size()) == RawString::npos &&
            (!exportedOnly || symbol.exported)) {
            names.push_back(name.substr(m_prefix.size()));
        }
    }

    return names;
}

namespace {

// T27: the target of an alias (nullptr when it does not exist, or for aliases that refer to each other); any other
// symbol is returned as it is. The alias counts as used.
const Symbol* follow(const Symbol* symbol)
{
    if (!symbol || symbol->kind != Symbol::Kind::Alias) {
        return symbol;
    }

    if (symbol->resolving || !symbol->aliasScope) {
        return nullptr;
    }

    symbol->resolving = true;
    const auto* target = symbol->aliasScope->findName(symbol->aliasTarget);
    symbol->resolving = false;
    symbol->used = true;
    return target;
}

} // namespace

const Symbol* Environment::findAlias(const RawString& name) const
{
    const auto& symbols = m_prefix.empty() ? m_symbols : m_storage->m_symbols;
    const auto it = symbols.find(m_prefix + name);
    return it != symbols.end() && it->second.kind == Symbol::Kind::Alias ? &it->second : nullptr;
}

const Symbol* Environment::findLocal(const std::shared_ptr<Token>& token) const
{
    if (!token) {
        assert(false);
        return nullptr;
    }

    return findNameImpl(token->lexeme().toString(), true, token.get());
}

const Symbol* Environment::findName(const RawString& name) const
{
    return findNameImpl(name, false, nullptr);
}

namespace {

// T61: a member of a class (a field, a static member), which only its class or an instance names.
bool isClassMember(const Symbol& symbol)
{
    return symbol.kind == Symbol::Kind::Field || !symbol.staticOf.empty();
}

// T61: what `::` can read in the scope of a namespace-like symbol: a member of a namespace or of an enum, a static
// member of a class.
bool hasMembers(const Symbol& owner)
{
    return owner.kind == Symbol::Kind::Namespace || owner.kind == Symbol::Kind::Enum ||
           owner.kind == Symbol::Kind::Class;
}

const Symbol* staticOnly(const Symbol& owner, const Symbol* member)
{
    return member && owner.kind == Symbol::Kind::Class && member->staticOf.empty() ? nullptr : member;
}

} // namespace

const Symbol* Environment::findNameImpl(const RawString& name, bool skipMembers, const Token* declaration) const
{
    if (const auto separator = name.find("::"); separator != RawString::npos) {
        const auto* owner = findName(name.substr(0, separator));

        // T31: the members of an enum, like the ones of a namespace. T61: the static members of a class.
        if (!owner || !hasMembers(*owner)) {
            return nullptr;
        }

        const auto scope = owner->namespaceEnv.lock();
        return scope ? staticOnly(*owner, scope->findMember(name.substr(separator + 2), owner->moduleAlias)) : nullptr;
    }

    for (const Environment* env = this; env; env = env->m_enclosingEnv.get()) {
        if (!env->m_prefix.empty()) {
            const auto& symbols = env->m_storage->m_symbols;

            if (auto it = symbols.find(env->m_prefix + name); it != symbols.end()) {
                if (!skipMembers || !isClassMember(it->second) || it->second.declToken.get() == declaration) {
                    return follow(&it->second);
                }
            }
        }

        if (auto it = env->m_symbols.find(name); it != env->m_symbols.end()) {
            return follow(&it->second);
        }

        if (env->m_functionBoundary) {
            break;
        }
    }

    return nullptr;
}

const Symbol* Environment::findMember(const RawString& name, bool exportedOnly) const
{
    if (m_prefix.empty()) {
        return nullptr;
    }

    const auto& symbols = m_storage->m_symbols;
    const auto separator = name.find("::");
    const auto it = symbols.find(m_prefix + name.substr(0, separator));

    if (it == symbols.end() || (exportedOnly && !it->second.exported)) {
        return nullptr;
    }

    const auto* member = follow(&it->second);

    if (separator == RawString::npos || !member) {
        return member;
    }

    // A member of a nested namespace (or of an enum, T31, or a static member of a class, T61): exporting a namespace
    // exports all its members.
    if (!hasMembers(*member)) {
        return nullptr;
    }

    const auto scope = member->namespaceEnv.lock();
    return scope ? staticOnly(*member, scope->findMember(name.substr(separator + 2), false)) : nullptr;
}

bool Environment::holdsInFrame(const Symbol* symbol) const
{
    for (const Environment* env = this; env; env = env->m_enclosingEnv.get()) {
        const auto& symbols = env->m_prefix.empty() ? env->m_symbols : env->m_storage->m_symbols;

        if (const auto it = symbols.find(symbol->key); it != symbols.end() && &it->second == symbol) {
            return true;
        }

        if (env->m_functionBoundary) {
            break;
        }
    }

    return false;
}

bool Environment::isFunctionBoundary() const
{
    return m_functionBoundary;
}

ikisize_t Environment::stackSize() const
{
    // The scope of a namespace has no slots of its own: its members live in the slots of the script.
    if (!m_prefix.empty()) {
        return m_enclosingEnv->stackSize();
    }

    if (m_enclosingEnv && !m_functionBoundary) {
        return m_stackSize + m_enclosingEnv->stackSize();
    }

    return m_stackSize;
}

void Environment::incStack(const Chunk& chunk, ikisize_t v)
{
    if (!m_prefix.empty()) {
        m_enclosingEnv->incStack(chunk, v);
        return;
    }

    m_stackSize += v;
}

void Environment::decStack(const Chunk& chunk, ikisize_t v)
{
    if (!m_prefix.empty()) {
        m_enclosingEnv->decStack(chunk, v);
        return;
    }

    m_stackSize -= v;

    if (m_stackSize < 0) {
        throw InternalCompilerError("code generation",
                                    "negative stack size (line " + std::to_string(chunk.currentLine() + 1) + ")");
    }
}

namespace {

struct Captured
{
    const Symbol* symbol;
    ikisize_t upvalueIndex;
};

// Registers an upvalue of the function of context, enforcing MAX_UPVALUES.
ikisize_t addUpvalue(const std::shared_ptr<Token>& name,
                     const std::shared_ptr<FunctionContext>& context,
                     bool isLocal,
                     ikisize_t index)
{
    // T53: the name as written, for the debugger.
    const auto upvalueIndex =
        context->function->addUpvalue(static_cast<ikibool_t>(isLocal), index, name ? name->lexeme().toString() : "");

    if (context->function->upvalueCount() > MAX_UPVALUES) {
        throw CompileException("E0204",
                               name,
                               stringFormat(u"function `{0}` captures more than {1,number,#} variables",
                                            {UnicodeString::fromUTF8(context->function->name()), MAX_UPVALUES}));
    }

    return upvalueIndex;
}

// The declaration a name refers to in the frame of a scope (a name, or a known symbol for resolveSymbol()).
using FrameLookup = std::function<const Symbol*(const Environment&)>;

// Finds name in the functions enclosing context, registering the capture chain when requested.
std::optional<Captured> resolveUpvalue(const std::shared_ptr<Token>& name,
                                       const std::shared_ptr<FunctionContext>& context,
                                       bool capture,
                                       const FrameLookup& lookup)
{
    if (!context || !context->enclosingEnv) {
        return std::nullopt;
    }

    // A local of the immediately enclosing function: captured directly from its frame.
    if (const auto* symbol = lookup(*context->enclosingEnv); symbol) {
        ikisize_t index = 0;

        // A library function (T27) is a constant: nothing to capture. T28: a name of a compiled library is an
        // upvalue of the script (the only function whose scopes hold it).
        if (capture && symbol->external) {
            index = addUpvalue(name, context, false, symbol->external->bind());
        }
        else if (capture && symbol->kind != Symbol::Kind::Native) {
            index = addUpvalue(name, context, true, symbol->stackIndex);
            symbol->captured = true;
        }

        return Captured{symbol, index};
    }

    // Otherwise an upvalue of the enclosing function, captured transitively.
    if (auto outer = resolveUpvalue(name, context->enclosing, capture, lookup); outer.has_value()) {
        const auto index = capture && outer->symbol->kind != Symbol::Kind::Native
                               ? addUpvalue(name, context, false, outer->upvalueIndex)
                               : 0;
        return Captured{outer->symbol, index};
    }

    return std::nullopt;
}

} // namespace

Resolution ikizama::core::compiler::resolve(const std::shared_ptr<Token>& name,
                                            const std::shared_ptr<const Environment>& env,
                                            const std::shared_ptr<FunctionContext>& context,
                                            bool capture)
{
    Resolution resolution;

    if (const auto* symbol = env->findLocal(name); symbol) {
        resolution.kind = symbol->external ? Resolution::Kind::Upvalue : Resolution::Kind::Local;
        resolution.symbol = *symbol;
        resolution.declaration = symbol;
        resolution.index = symbol->external ? (capture ? symbol->external->bind() : 0) : symbol->stackIndex;
    }
    else if (auto captured = resolveUpvalue(
                 name, context, capture, [&name](const Environment& scope) { return scope.findLocal(name); });
             captured.has_value()) {
        resolution.kind = Resolution::Kind::Upvalue;
        resolution.symbol = *captured->symbol;
        resolution.declaration = captured->symbol;
        resolution.index = captured->upvalueIndex;
    }

    return resolution;
}

Resolution ikizama::core::compiler::resolveSymbol(const Symbol& symbol,
                                                  const std::shared_ptr<Token>& name,
                                                  const std::shared_ptr<const Environment>& env,
                                                  const std::shared_ptr<FunctionContext>& context,
                                                  bool capture)
{
    Resolution resolution;
    const auto lookup = [&symbol](const Environment& scope) {
        return scope.holdsInFrame(&symbol) ? &symbol : nullptr;
    };

    if (env->holdsInFrame(&symbol)) {
        resolution.kind = symbol.external ? Resolution::Kind::Upvalue : Resolution::Kind::Local;
        resolution.symbol = symbol;
        resolution.declaration = &symbol;
        resolution.index = symbol.external ? (capture ? symbol.external->bind() : 0) : symbol.stackIndex;
    }
    else if (auto captured = resolveUpvalue(name, context, capture, lookup); captured.has_value()) {
        resolution.kind = Resolution::Kind::Upvalue;
        resolution.symbol = *captured->symbol;
        resolution.declaration = captured->symbol;
        resolution.index = captured->upvalueIndex;
    }

    return resolution;
}
