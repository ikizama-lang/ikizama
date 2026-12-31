// T53: the debugger of the embedding API (ikizama/debugger.h): the expressions evaluated in a stopped program.

#include "debuggerimpl.h"

#include <ikizama/core/vm/virtualmachine.h>
#include <ikizama/core/vm/virtualmachineexception.h>

#include <algorithm>
#include <filesystem>
#include <map>

using namespace ::ikizama::core;
using namespace ::ikizama::core::common;
using namespace ::ikizama::embed;

namespace {

// The modules of a program compiled again (the evaluation): the texts of its files by path, one of them changed.
class OverlayLoader : public compiler::ModuleLoader
{
public:
    std::map<std::filesystem::path, std::string> texts;

    [[nodiscard]] std::filesystem::path identify(const std::filesystem::path& path) const override
    {
        // The links as the first compilation resolved them, or the files would not be found among the texts.
        const auto normal = path.lexically_normal();
        return texts.contains(normal) ? normal : compiler::FileModuleLoader().identify(path);
    }
    [[nodiscard]] std::optional<std::string> read(const std::filesystem::path& path) const override
    {
        if (const auto it = texts.find(path.lexically_normal()); it != texts.end()) {
            return it->second;
        }

        return compiler::FileModuleLoader().read(path);
    }
};

} // namespace

Result<std::shared_ptr<const Debugger::Impl::CompiledExpression>> Debugger::Impl::compileExpression(
    const std::string& expression, const Function& function, const Function::DebugInfo::Statement* statement) const
{
    const auto* current = currentProgram();

    if (!current || current->m_sources.empty()) {
        return usageError("the sources of the program are not known: nothing can be evaluated");
    }

    if (!statement || statement->span.fileId < 0 ||
        static_cast<std::size_t>(statement->span.fileId) >= current->m_sources.size()) {
        return usageError("nothing can be evaluated in this frame (no sources)");
    }

    const auto fileId = static_cast<std::size_t>(statement->span.fileId);
    const auto& source = current->m_sources[fileId].text();

    // The value of a short anonymous function (`(x) => x * 2`) is not a place for a statement.
    for (auto i = statement->span.start - 1; i >= 0; --i) {
        const auto c = source.charAt(i);

        if (c == u' ' || c == u'\t' || c == u'\n' || c == u'\r') {
            continue;
        }

        if (c == u'>' && i > 0 && source.charAt(i - 1) == u'=') {
            return usageError("nothing can be evaluated in the value of a short anonymous function");
        }

        break;
    }

    // The expression in a function made at the statement, in the program compiled again.
    const UnicodeString prefix(u"(() => (");
    const auto start = statement->span.start;
    UnicodeString text(source, 0, start);
    text.append(prefix);
    text.append(UnicodeString::fromUTF8(expression));
    text.append(UnicodeString(u"\n)); "));
    text.append(UnicodeString(source, start));
    const auto valueStart = start + prefix.length();

    OverlayLoader loader;

    for (std::size_t i = 0; i < current->m_sources.size() && i < current->m_paths.size(); ++i) {
        loader.texts[current->m_paths[i].lexically_normal()] = toUtf8(current->m_sources[i].text());
    }

    std::string mainText = toUtf8(fileId == 0 ? text : current->m_sources[0].text());

    if (fileId != 0 && fileId < current->m_paths.size()) {
        loader.texts[current->m_paths[fileId].lexically_normal()] = toUtf8(text);
    }

    compiler::CompilationOptions options;
    options.natives = &vm.m_state->natives();
    options.libraries = vm.m_state->options.libraries;
    // The identity of the file, not the path given (which can be relative): the imported files are looked for from it, and
    // have to be the ones among the texts.
    const auto mainPath = !current->m_paths.empty()     ? current->m_paths.front()
                          : current->m_mainPath.empty() ? std::filesystem::path(current->m_fileNames.front())
                                                        : current->m_mainPath;
    const auto compilation =
        compiler::compileProgram(current->m_fileNames.front(), mainPath, mainText, loader, options);
    if (!compilation.succeeded()) {
        // Only the errors (the warnings are about the program), without the source: it has the expression injected.
        auto error = detail::compileError(compilation);
        std::erase_if(error.diagnostics, [](const auto& diagnostic) { return diagnostic.severity != Severity::Error; });
        error.text = error.message + "\n";
        return error;
    }

    // The function of the frame in the new program (by its id), and the function of the expression inside it.
    auto result = std::make_shared<CompiledExpression>();
    result->script = compilation.script;
    collectFunctions(compilation.script, nullptr, result->functions);

    for (const auto& [candidate, parent] : result->functions) {
        const auto& statements = candidate->debugInfo().statements;

        if (parent && parent->debugInfo().id == function.debugInfo().id &&
            (function.type() == Function::Type::Script) == (parent->type() == Function::Type::Script) &&
            statements.size() == 1 && statements.front().span.start >= start &&
            statements.front().span.start <= valueStart && statements.front().span.fileId == statement->span.fileId) {
            result->lambda = candidate;
            result->enclosing = parent;
            break;
        }
    }

    if (!result->lambda) {
        return usageError("nothing can be evaluated in this frame");
    }

    return std::shared_ptr<const CompiledExpression>(std::move(result));
}

Result<std::pair<Constant, Type>> Debugger::Impl::evaluateValue(const std::string& expression, int frameIndex)
{
    if (frameIndex < 0 || static_cast<std::size_t>(frameIndex) >= frames.size()) {
        return usageError("no frame " + std::to_string(frameIndex));
    }

    const auto& frame = frames[static_cast<std::size_t>(frameIndex)];
    const auto* current = currentProgram();

    if (!current || current->m_sources.empty()) {
        return usageError("the sources of the program are not known: nothing can be evaluated");
    }

    const auto& function = *frame.function;

    if (machine.replacedBy(&function)) {
        return usageError(
            "this frame runs the code that its function had before the changes: nothing can be evaluated "
            "there (restart the frame to run the new code)");
    }

    if (frame.fileOffset != 0) {
        return usageError("nothing can be evaluated in this frame (no sources)");
    }

    const auto* statement = statementAt(function, frame.offset);
    auto& cached = expressions[{&function, statement ? statement->offset : -1, expression}];

    if (!cached) {
        auto compiled = compileExpression(expression, function, statement);

        if (!compiled.ok()) {
            return compiled.error();
        }

        cached = compiled.value();
    }

    // Kept while it runs.
    const auto compiled = cached;
    const auto& functions = compiled->functions;
    const auto& lambda = compiled->lambda;
    const auto* enclosing = compiled->enclosing;

    const auto parentOf = [&](const Function* f) -> const Function* {
        for (const auto& [candidate, parent] : functions) {
            if (candidate.get() == f) {
                return parent;
            }
        }

        return nullptr;
    };

    // Its captures: the slots of the frame, the upvalues of the closure of the frame (by name), the top-level
    // variables of the script.
    std::vector<vm::VirtualMachine::Capture> captures;
    const auto& names = lambda->debugInfo().upvalueNames;

    for (std::size_t i = 0; i < lambda->upvalues().size(); ++i) {
        const auto& desc = lambda->upvalues()[i];
        const auto name = i < names.size() ? names[i] : RawString();

        if (desc.isLocal) {
            if (desc.index >= frame.height) {
                return usageError("`" + name + "` has no value yet here");
            }

            captures.push_back({vm::VirtualMachine::Capture::Kind::Slot, desc.index});
            continue;
        }

        // An upvalue of the frame's function, by name.
        const auto& frameNames = function.debugInfo().upvalueNames;
        const auto found = std::find(frameNames.begin(), frameNames.end(), name);

        if (!name.empty() && found != frameNames.end() && frame.closure) {
            captures.push_back(
                {vm::VirtualMachine::Capture::Kind::Upvalue, static_cast<ikisize_t>(found - frameNames.begin())});
            continue;
        }

        // Else a top-level variable of the script, through the enclosing functions.
        const Function* holder = enclosing;
        auto index = desc.index;
        std::optional<ikisize_t> slot;

        while (holder) {
            if (index < 0 || static_cast<std::size_t>(index) >= holder->upvalues().size()) {
                break;
            }

            const auto& outer = holder->upvalues()[static_cast<std::size_t>(index)];
            const auto* parent = parentOf(holder);

            if (outer.isLocal) {
                if (parent && parent->type() == Function::Type::Script) {
                    slot = outer.index;
                }

                break;
            }

            index = outer.index;
            holder = parent;
        }

        if (!slot) {
            return usageError("`" + name + "` is not captured by `" + frameName(function) +
                              "`: it cannot be read here");
        }

        captures.push_back({vm::VirtualMachine::Capture::Kind::Stack, machine.programBase() + *slot});
    }

    try {
        const auto value = machine.debugCall(frame, lambda, captures);

        if (value.p.data.type == ConstantType::IkiObject && value.p.data.as.ikiObject) {
            machine.pin(value.p.data.as.ikiObject);
            pinned.push_back(value.p.data.as.ikiObject);
        }

        return std::make_pair(value, lambda->returnType());
    } catch (const vm::VirtualMachineException& e) {
        return detail::runtimeError(e, current->m_sources, machine);
    } catch (const std::exception& e) {
        return usageError(e.what());
    }
}
