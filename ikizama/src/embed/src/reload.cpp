// T53b: Vm::reload(), edit and continue: the functions of a program compiled again replace the running ones, when the
// values that the program already made do not depend on what changed.

#include <ikizama/embed.h>

#include "internal.h"

#include <ikizama/core/common/bytecodeverifier.h>
#include <ikizama/core/common/diagnosticrenderer.h>
#include <ikizama/core/common/native.h>

#include <algorithm>
#include <cstring>
#include <map>
#include <set>

using namespace ::ikizama::core;
using namespace ::ikizama::core::common;
using namespace ::ikizama::embed;

namespace {

Error usageError(std::string message)
{
    Error error;
    error.kind = Error::Kind::Usage;
    error.message = message;
    error.text = "error: " + message + "\n";
    return error;
}

// The functions of a program by their debug id (Function::DebugInfo::id, unique in a compilation), each with the
// function whose constant it is (nullptr for the script).
struct FunctionTree
{
    std::map<RawString, std::shared_ptr<Function>> byId;
    std::map<const Function*, const Function*> parents;
};

void collect(const std::shared_ptr<Function>& function, const Function* parent, FunctionTree& tree)
{
    if (tree.parents.contains(function.get())) {
        return;
    }

    tree.parents[function.get()] = parent;
    tree.byId.try_emplace(function->debugInfo().id, function);

    for (const auto& nested : function->chunk().functions()) {
        collect(nested, function.get(), tree);
    }
}

// Two types of two compilations (the type parameters have ids made by each compilation: their text is the same).
bool sameType(const Type& a, const Type& b)
{
    return a == b || a.structuralString() == b.structuralString();
}

// A top-level name without the prefix of its module (`$1::`).
std::string shownGlobal(const RawString& name)
{
    if (name.starts_with("$")) {
        if (const auto separator = name.find("::"); separator != RawString::npos) {
            return name.substr(separator + 2);
        }
    }

    return name;
}

// The name of a function in the messages: its own name (`area`, `Point::length`, `<lambda>`).
std::string shownName(const RawString& id)
{
    auto name = id;

    if (const auto slash = name.rfind('/'); slash != RawString::npos) {
        name = name.substr(slash + 1);
    }

    if (const auto hash = name.rfind('#'); hash != RawString::npos && hash > 0) {
        name = name.substr(0, hash);
    }

    return shownGlobal(name);
}

// The parameters of a function: the types of its first arity slots, alive from its start.
std::vector<Type> parameterTypes(const Function& function)
{
    std::vector<std::optional<Type>> types(static_cast<std::size_t>(std::max<ikisize_t>(0, function.arity())));

    for (const auto& local : function.debugInfo().locals) {
        if (local.start == 0 && local.slot >= 0 && local.slot < function.arity() &&
            !types[static_cast<std::size_t>(local.slot)]) {
            types[static_cast<std::size_t>(local.slot)] = local.type;
        }
    }

    std::vector<Type> result;

    for (auto& type : types) {
        result.push_back(type.value_or(Type()));
    }

    return result;
}

// The type of the variable that upvalue `index` of a function captures, as text: the locals of the enclosing function
// with that slot and name (several when the slot is reused), the top-level variable at that slot for the script, or the
// variable that the enclosing function itself captures. Empty for a function declared there (its own signature is
// compared).
std::string capturedType(const FunctionTree& tree, const Function& function, std::size_t index)
{
    const auto parent = tree.parents.find(&function);

    if (parent == tree.parents.end() || !parent->second || index >= function.upvalues().size()) {
        return {};
    }

    const auto& enclosing = *parent->second;
    const auto& upvalue = function.upvalues()[index];
    const auto& names = function.debugInfo().upvalueNames;
    const RawString name = index < names.size() ? names[index] : RawString();

    if (!upvalue.isLocal) {
        return capturedType(tree, enclosing, static_cast<std::size_t>(upvalue.index));
    }

    std::set<std::string> types;

    for (const auto& local : enclosing.debugInfo().locals) {
        if (local.slot == upvalue.index && local.name == name) {
            types.insert(local.type.structuralString());
        }
    }

    if (types.empty() && enclosing.layout()) {
        for (const auto& global : enclosing.layout()->globals) {
            if (global.slot == upvalue.index && global.kind != Function::Layout::Global::Kind::Function) {
                types.insert(global.type.structuralString());
            }
        }
    }

    std::string text;

    for (const auto& type : types) {
        text += type + ";";
    }

    return text;
}

// Two constants of the two programs (the function constants of the new one already refer to the running functions that
// they replace: the same function is the same pointer).
bool sameConstant(const Constant& a, const Constant& b)
{
    if (a.p.data.type != b.p.data.type || a.p.data.tag != b.p.data.tag) {
        return false;
    }

    if (a.p.data.type != ConstantType::IkiObject) {
        return std::memcmp(&a.p.data.as, &b.p.data.as, sizeof(a.p.data.as)) == 0;
    }

    const auto* x = a.p.data.as.ikiObject;
    const auto* y = b.p.data.as.ikiObject;

    if (x == y) {
        return true;
    }

    if (!x || !y || x->type() != y->type()) {
        return false;
    }

    switch (x->type()) {
        case IkiObjectType::RawString:
        case IkiObjectType::Bytes:
            return *x->toRawStringPtr() == *y->toRawStringPtr();
        case IkiObjectType::Function:
            return x->toFunctionPtr()->get() == y->toFunctionPtr()->get();
        case IkiObjectType::NativeFunction:
            return nativeFunctionOf(a) == nativeFunctionOf(b);
        case IkiObjectType::Class: {
            const auto& c = *static_cast<const ClassDescriptor*>(x);
            const auto& d = *static_cast<const ClassDescriptor*>(y);
            return c.id() == d.id() && c.name() == d.name() && c.fields() == d.fields() &&
                   c.ancestors() == d.ancestors() && c.methods() == d.methods() && c.contracts() == d.contracts() &&
                   c.typeParameters() == d.typeParameters() && c.ancestorTypes() == d.ancestorTypes();
        }
        default:
            return false;
    }
}

bool sameCode(const Function& a, const Function& b)
{
    const auto& x = a.chunk();
    const auto& y = b.chunk();

    if (x.codeAsStdVector() != y.codeAsStdVector() || x.constantsSize() != y.constantsSize()) {
        return false;
    }

    for (ikisize_t i = 0; i < x.constantsSize(); ++i) {
        if (!sameConstant(x.constants()[i], y.constants()[i])) {
            return false;
        }
    }

    return true;
}

bool samePositions(const Function& a, const Function& b)
{
    const auto& x = a.debugInfo();
    const auto& y = b.debugInfo();
    const auto sameLocals = std::equal(
        x.locals.begin(), x.locals.end(), y.locals.begin(), y.locals.end(), [](const auto& l, const auto& m) {
            return l.name == m.name && l.slot == m.slot && l.start == m.start && l.end == m.end &&
                   sameType(l.type, m.type);
        });
    const auto sameStatements = std::equal(
        x.statements.begin(),
        x.statements.end(),
        y.statements.begin(),
        y.statements.end(),
        [](const auto& s, const auto& t) { return s.offset == t.offset && s.line == t.line && s.span == t.span; });
    return sameLocals && sameStatements && x.upvalueNames == y.upvalueNames && x.declaration == y.declaration &&
           a.chunk().linesAsStdVector() == b.chunk().linesAsStdVector() &&
           a.chunk().spansAsStdVector() == b.chunk().spansAsStdVector();
}

// The changes that cannot be applied, one diagnostic each, placed in the new program.
class Checker
{
public:
    Checker(const FunctionTree& running, const FunctionTree& changed) : m_running(running), m_changed(changed)
    {
    }

    void check(const Function& oldScript, const Function& newScript)
    {
        checkImports(oldScript.imports(), newScript.imports());
        checkClasses(*oldScript.layout(), *newScript.layout());
        checkGlobals(*oldScript.layout(), *newScript.layout());
        checkEnums(*oldScript.layout(), *newScript.layout());

        for (const auto& [id, function] : m_changed.byId) {
            const auto old = m_running.byId.find(id);

            if (old != m_running.byId.end() && function->type() == Function::Type::Function) {
                checkFunction(*old->second, *function);
            }
        }
    }

    std::vector<Diagnostic> diagnostics;

private:
    void report(const char* code, std::string message, const std::optional<Span>& span, std::string help = {})
    {
        auto diagnostic = Diagnostic::error(code, std::move(message));

        if (span) {
            diagnostic.withPrimary(Label::at(*span));
        }

        diagnostic.notes.push_back("the running program keeps values that depend on it");
        diagnostic.help.push_back(help.empty() ? "restart the program to run it with this change" : std::move(help));
        diagnostics.push_back(std::move(diagnostic));
    }

    void checkFunction(const Function& old, const Function& changed)
    {
        const auto name = shownName(changed.debugInfo().id);
        const auto& span = changed.debugInfo().declaration;
        const auto oldParameters = parameterTypes(old);
        const auto newParameters = parameterTypes(changed);
        const bool sameParameters = std::equal(
            oldParameters.begin(), oldParameters.end(), newParameters.begin(), newParameters.end(), sameType);
        if (old.arity() != changed.arity() || !sameParameters || !sameType(old.returnType(), changed.returnType())) {
            report("E0700", "the signature of `" + name + "` changed", span);
            return;
        }

        const auto& a = old.upvalues();
        const auto& b = changed.upvalues();
        const bool sameUpvalues = std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const auto& u, const auto& v) {
            return u.isLocal == v.isLocal && u.index == v.index;
        });

        if (!sameUpvalues || old.debugInfo().upvalueNames != changed.debugInfo().upvalueNames) {
            report("E0701", "`" + name + "` uses other variables of the code around it", span);
            return;
        }

        for (std::size_t i = 0; i < b.size(); ++i) {
            if (capturedType(m_running, old, i) != capturedType(m_changed, changed, i)) {
                const auto& names = changed.debugInfo().upvalueNames;
                report("E0701",
                       "the type of `" + (i < names.size() ? names[i] : RawString("?")) + "`, which `" + name +
                           "` uses, changed",
                       span);
                return;
            }
        }
    }

    void checkImports(const Function::Imports& old, const Function::Imports& changed)
    {
        const auto libraries = [](const Function::Imports& imports) {
            std::vector<std::pair<RawString, RawString>> list;

            for (const auto& library : imports.libraries) {
                list.emplace_back(library.name, library.version);
            }

            return list;
        };
        const auto symbols = [](const Function::Imports& imports) {
            std::vector<std::string> list;

            for (const auto& symbol : imports.symbols) {
                list.push_back(std::to_string(symbol.library) + " " + symbol.name + " " +
                               std::to_string(static_cast<int>(symbol.kind)) + " " + symbol.type.structuralString());
            }

            return list;
        };
        const auto classes = [](const Function::Imports& imports) {
            std::vector<std::string> list;

            for (const auto& klass : imports.classes) {
                std::string text = std::to_string(klass.library) + " " + klass.id;

                for (const auto& field : klass.fields) {
                    text += " " + field.name + ":" + field.type.structuralString();
                }

                for (const auto& method : klass.methods) {
                    text += " " + method.name + ":" + method.type.structuralString();
                }

                list.push_back(std::move(text));
            }

            return list;
        };

        if (libraries(old) != libraries(changed) || symbols(old) != symbols(changed) ||
            classes(old) != classes(changed)) {
            report("E0705", "the names that the program imports from compiled libraries changed", std::nullopt);
        }
    }

    void checkGlobals(const Function::Layout& old, const Function::Layout& changed)
    {
        std::map<RawString, const Function::Layout::Global*> before;

        for (const auto& global : old.globals) {
            before[global.name] = &global;
        }

        // The methods are checked with their classes.
        std::set<ikisize_t> methods;

        for (const auto& klass : changed.classes) {
            for (const auto& method : klass.methods) {
                if (!method.isAbstract) {
                    methods.insert(method.slot);
                }
            }
        }

        for (const auto& global : changed.globals) {
            if (global.kind == Function::Layout::Global::Kind::Function && methods.contains(global.slot)) {
                continue;
            }

            const auto name = shownGlobal(global.name);
            const auto it = before.find(global.name);

            if (it == before.end()) {
                report("E0702",
                       global.kind == Function::Layout::Global::Kind::Function
                           ? "the function `" + name + "` is new at the top level"
                           : "the variable `" + name + "` is new at the top level",
                       global.span,
                       "the top-level code does not run again: restart the program to run it with this change");
                continue;
            }

            const auto& was = *it->second;

            if (was.slot != global.slot) {
                report("E0702", "`" + name + "` moved among the top-level declarations", global.span);
            }
            else if (was.kind != global.kind) {
                report("E0702", "`" + name + "` is another kind of declaration", global.span);
            }
            else if (global.kind != Function::Layout::Global::Kind::Function && !sameType(was.type, global.type)) {
                report("E0702",
                       "the type of the top-level variable `" + name + "` changed (`" + was.type.toString() + "` to `" +
                           global.type.toString() + "`)",
                       global.span);
            }
        }
    }

    void checkClasses(const Function::Layout& old, const Function::Layout& changed)
    {
        std::map<RawString, const Function::ClassExport*> before;

        for (const auto& klass : old.classes) {
            before[klass.id] = &klass;
        }

        for (std::size_t i = 0; i < changed.classes.size(); ++i) {
            const auto& klass = changed.classes[i];
            const auto& span = i < changed.classSpans.size() ? changed.classSpans[i] : std::nullopt;
            const auto it = before.find(klass.id);

            if (it == before.end()) {
                report("E0703", "the class `" + klass.shown + "` is new", span);
                continue;
            }

            const auto& was = *it->second;
            std::string what;
            const auto sameFields = std::equal(was.fields.begin(),
                                               was.fields.end(),
                                               klass.fields.begin(),
                                               klass.fields.end(),
                                               [](const auto& f, const auto& g) {
                                                   return f.name == g.name && sameType(f.type, g.type) &&
                                                          f.isConst == g.isConst && f.component == g.component;
                                               });
            const auto sameMethods = std::equal(was.methods.begin(),
                                                was.methods.end(),
                                                klass.methods.begin(),
                                                klass.methods.end(),
                                                [](const auto& m, const auto& n) {
                                                    return m.name == n.name && sameType(m.type, n.type) &&
                                                           m.isAbstract == n.isAbstract && m.slot == n.slot &&
                                                           m.visibility == n.visibility;
                                                });
            const auto sameTypeParameters = std::equal(was.typeParameters.begin(),
                                                       was.typeParameters.end(),
                                                       klass.typeParameters.begin(),
                                                       klass.typeParameters.end(),
                                                       sameType);
            if (!sameFields) {
                what = "its fields";
            }
            else if (!sameMethods) {
                what = "its methods";
            }
            else if (was.base != klass.base || was.isAbstract != klass.isAbstract || !sameTypeParameters ||
                     was.baseType.has_value() != klass.baseType.has_value() ||
                     (was.baseType && !sameType(*was.baseType, *klass.baseType))) {
                what = "its declaration";
            }
            else if (was.derives != klass.derives || was.implements != klass.implements ||
                     was.operators != klass.operators) {
                what = "its attributes `#[derive]` or `#[implements]`";
            }
            else if (was.classSlot != klass.classSlot) {
                what = "its place among the top-level declarations";
            }

            if (!what.empty()) {
                report("E0703", "the class `" + klass.shown + "` changed: " + what, span);
            }
        }
    }

    void checkEnums(const Function::Layout& old, const Function::Layout& changed)
    {
        std::map<RawString, const Function::Layout::Enum*> before;

        for (const auto& item : old.enums) {
            before[item.id] = &item;
        }

        for (const auto& item : changed.enums) {
            const auto it = before.find(item.id);

            if (it != before.end() && it->second->shape != item.shape) {
                report("E0704", "the values of the enum `" + shownGlobal(item.id) + "` changed", item.span);
            }
        }
    }

    const FunctionTree& m_running;
    const FunctionTree& m_changed;
};

} // namespace

Result<Vm::Reloaded> Vm::reload(Program& program)
{
    if (!m_state->program) {
        return usageError("no program ran in this VM: there is nothing to reload");
    }

    auto& running = *m_state->program;
    const auto oldScript = running.m_script;
    const auto newScript = program.m_script;

    if (!newScript || oldScript == newScript) {
        return usageError("reload() needs the program compiled again");
    }

    if (!oldScript->layout() || !newScript->layout()) {
        return usageError("only a program compiled from its sources can be reloaded (not one loaded from a .ikb file)");
    }

    FunctionTree before;
    FunctionTree after;
    collect(oldScript, nullptr, before);
    collect(newScript, nullptr, after);

    Checker checker(before, after);
    checker.check(*oldScript, *newScript);

    if (!checker.diagnostics.empty()) {
        Error error;
        error.kind = Error::Kind::Reload;
        error.code = checker.diagnostics.front().code;
        error.message = "cannot apply the changes: " + checker.diagnostics.front().message;
        error.diagnostics = checker.diagnostics;
        std::vector<const SourceFile*> sources;

        for (const auto& source : program.m_sources) {
            sources.push_back(&source);
        }

        if (sources.empty()) {
            error.text.clear();

            for (const auto& diagnostic : error.diagnostics) {
                error.text += "error[" + diagnostic.code + "]: " + diagnostic.message + "\n";
            }
        }
        else {
            // Without the summary of a compilation.
            const DiagnosticRenderer renderer(sources, DiagnosticRenderer::Options{});

            for (const auto& diagnostic : error.diagnostics) {
                error.text += renderer.render(diagnostic) + "\n";
            }
        }

        return error;
    }

    // The code that the VM runs is verified (the frames get the room that the verifier computes).
    if (newScript->maxStackHeight() == Function::UNKNOWN_STACK_HEIGHT) {
        BytecodeVerifier().verify(*newScript);
    }

    // The functions of the new program refer to the running ones that they replace.
    for (const auto& [id, function] : after.byId) {
        static_cast<void>(id);
        auto& constants = function->chunk().constantObjects();

        for (auto* object : constants) {
            if (object->type() != IkiObjectType::Function) {
                continue;
            }

            auto& target = *static_cast<ikiobjectImpl<std::shared_ptr<Function>>*>(object)->mutableValue();

            if (const auto old = before.byId.find(target->debugInfo().id); old != before.byId.end()) {
                target = old->second;
            }
        }
    }

    Reloaded reloaded;
    std::vector<vm::VirtualMachine::Replacement> replacements;

    for (const auto& [id, function] : after.byId) {
        const auto old = before.byId.find(id);

        if (old == before.byId.end()) {
            reloaded.added.push_back(shownName(id));
            continue;
        }

        if (sameCode(*old->second, *function)) {
            if (!samePositions(*old->second, *function)) {
                replacements.push_back({old->second, function, true});
            }

            continue;
        }

        replacements.push_back({old->second, function, false});

        if (function->type() == Function::Type::Function) {
            reloaded.changed.push_back(shownName(id));
        }
        else if (old->second == oldScript) {
            reloaded.topLevel = true;
        }
    }

    auto& machine = *m_state->machine;
    machine.replaceCode(replacements);

    if (machine.isRunning()) {
        for (const auto& frame : machine.debugFrames()) {
            if (machine.replacedBy(frame.function)) {
                ++reloaded.oldFrames;
            }
        }
    }

    // The program is the running one, with the new sources.
    program.m_script = oldScript;
    running = program;
    ++m_state->reloads;
    return reloaded;
}
