// T53: the debugger of the embedding API (ikizama/debugger.h).

#include "debuggerimpl.h"

#include <ikizama/core/vm/debughooks.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <system_error>

using namespace ::ikizama::core;
using namespace ::ikizama::core::common;
using namespace ::ikizama::embed;

std::string ikizama::embed::toUtf8(const UnicodeString& text)
{
    std::string result;
    text.toUTF8String(result);
    return result;
}

Error ikizama::embed::usageError(std::string message)
{
    Error error;
    error.kind = Error::Kind::Usage;
    error.message = message;
    error.text = "error: " + message + "\n";
    return error;
}

bool ikizama::embed::sameFile(const std::string& a, const std::string& b)
{
    if (a == b) {
        return true;
    }

    std::error_code error;
    const auto pa = std::filesystem::weakly_canonical(std::filesystem::path(std::u8string(a.begin(), a.end())), error);

    if (error) {
        return false;
    }

    const auto pb = std::filesystem::weakly_canonical(std::filesystem::path(std::u8string(b.begin(), b.end())), error);
    return !error && pa == pb;
}

void ikizama::embed::collectFunctions(const std::shared_ptr<Function>& function,
                                      const Function* parent,
                                      std::vector<std::pair<std::shared_ptr<Function>, const Function*>>& functions)
{
    functions.emplace_back(function, parent);

    for (const auto& nested : function->chunk().functions()) {
        collectFunctions(nested, function.get(), functions);
    }
}

const Function::DebugInfo::Statement* ikizama::embed::statementAt(const Function& function, ikisize_t offset)
{
    const auto& statements = function.debugInfo().statements;
    const auto it = std::upper_bound(
        statements.begin(), statements.end(), offset, [](ikisize_t o, const auto& s) { return o < s.offset; });
    return it == statements.begin() ? nullptr : &*std::prev(it);
}

std::string ikizama::embed::frameName(const Function& function)
{
    if (function.type() == Function::Type::Script) {
        return function.name() == "main" ? "<script>" : "<" + function.name() + ">";
    }

    auto id = function.debugInfo().id;

    if (id.empty()) {
        return function.name();
    }

    if (const auto slash = id.rfind('/'); slash != RawString::npos) {
        id = id.substr(slash + 1);
    }

    if (const auto hash = id.rfind('#'); hash != RawString::npos && hash > 0) {
        id = id.substr(0, hash);
    }

    // The prefix of a module (`$1::`) is not shown.
    if (id.starts_with("$")) {
        if (const auto separator = id.find("::"); separator != RawString::npos) {
            id = id.substr(separator + 2);
        }
    }

    return id;
}

std::string ikizama::embed::simpleName(const Function& function)
{
    const auto name = frameName(function);
    const auto separator = name.rfind("::");
    return separator == std::string::npos ? name : name.substr(separator + 2);
}

bool ikizama::embed::isHidden(const Function& function)
{
    return simpleName(function).starts_with("$");
}

const Program* Debugger::Impl::currentProgram() const
{
    // T53b: after Vm::reload() the program of the VM has the new sources.
    if (vm.m_state->program && (!program || program->m_script.get() != vm.m_state->program->m_script.get() ||
                                (program->m_sources.empty() && !vm.m_state->program->m_sources.empty()) ||
                                programReloads != vm.m_state->reloads)) {
        return &*vm.m_state->program;
    }

    return program ? &*program : nullptr;
}

std::shared_ptr<const std::vector<Debugger::Impl::LibrarySources>> Debugger::Impl::libraries() const
{
    const auto* current = currentProgram();
    std::lock_guard lock(librariesMutex);

    if (!current) {
        return std::make_shared<std::vector<LibrarySources>>();
    }

    if (linkedLibraries && librariesOf == current->m_script.get()) {
        return linkedLibraries;
    }

    auto result = std::make_shared<std::vector<LibrarySources>>();

    if (vm.m_state->options.libraries) {
        try {
            const auto linked = vm::link(current->m_script, current->m_fileNames, vm.m_state->options.libraries);
            // As VirtualMachine::interpret(): the program has at least one file (`<input>`).
            auto offset = static_cast<std::int32_t>(std::max<std::size_t>(1, current->m_fileNames.size()));

            for (const auto& unit : linked.units) {
                if (unit.name.empty()) {
                    continue;
                }

                LibrarySources library{unit.script, offset, {}};

                for (std::size_t i = 0; i < unit.sourceNames.size(); ++i) {
                    if (unit.sourceRoot.empty()) {
                        library.paths.emplace_back();
                        continue;
                    }

                    const auto name =
                        std::filesystem::path(std::u8string(unit.sourceNames[i].begin(), unit.sourceNames[i].end()));
                    library.paths.push_back(
                        (std::filesystem::path(std::u8string(unit.sourceRoot.begin(), unit.sourceRoot.end())) /
                         (i == 0 ? name.filename() : name))
                            .lexically_normal());
                }

                offset += static_cast<std::int32_t>(unit.sourceNames.size());
                result->push_back(std::move(library));
            }
        } catch (const std::exception&) {
            // Not linked: Vm::run() reports why.
        }
    }

    librariesOf = current->m_script.get();
    linkedLibraries = result;
    return result;
}

const SourceFile* Debugger::Impl::librarySource(const std::filesystem::path& path) const
{
    std::lock_guard lock(librariesMutex);
    auto [it, added] = librarySources.try_emplace(path);

    if (added) {
        std::ifstream in(path, std::ios::binary);

        if (in) {
            const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            const auto u8 = path.generic_u8string();
            it->second = SourceFile::fromUtf8(std::string(u8.begin(), u8.end()), text);
        }
    }

    return it->second ? &*it->second : nullptr;
}

std::string Debugger::Impl::fileName(std::int32_t fileId) const
{
    const auto& names = machine.files();

    if (fileId >= 0 && static_cast<std::size_t>(fileId) < names.size()) {
        return toUtf8(names[static_cast<std::size_t>(fileId)]);
    }

    return {};
}

Debugger::Location Debugger::Impl::locationOf(const DebugFrame& frame, bool innermost, bool endOfFunction) const
{
    Location location;
    const auto& function = *frame.function;
    // The source file of a file id of the function, and its path (empty when unknown): of the program, or of the
    // compiled library of the function (found through its source root).
    const auto sourceOf = [&](std::int32_t fileId) -> std::pair<const SourceFile*, std::filesystem::path> {
        if (fileId < 0) {
            return {nullptr, {}};
        }

        const auto id = static_cast<std::size_t>(fileId);

        if (frame.fileOffset == 0) {
            const auto* current = currentProgram();

            if (!current || id >= current->m_sources.size()) {
                return {nullptr, {}};
            }

            return {&current->m_sources[id],
                    id < current->m_paths.size() ? current->m_paths[id] : std::filesystem::path()};
        }

        for (const auto& library : *libraries()) {
            if (library.fileOffset == frame.fileOffset && id < library.paths.size() && !library.paths[id].empty()) {
                if (const auto* source = librarySource(library.paths[id])) {
                    return {source, library.paths[id]};
                }
            }
        }

        return {nullptr, {}};
    };
    // The innermost frame at its statement; the others at the call (its span), or the statement of the call.
    std::optional<Span> span;
    ikisize_t line = -1;
    const auto* statement = statementAt(function, frame.offset);

    if (endOfFunction) {
        const auto last = std::max<ikisize_t>(0, function.chunk().codeSize() - 1);
        span = function.chunk().span(last);
        line = function.chunk().line(last).value_or(-1);

        // The implicit return has no span: the closing brace on its line.
        if (!span && line >= 0 && statement) {
            const auto* source = sourceOf(statement->span.fileId).first;

            if (source && line < source->lineCount()) {
                if (const auto brace = source->lineText(line).lastIndexOf(u'}'); brace >= 0) {
                    const auto start = source->lineStart(line) + brace;
                    span = Span{start, start + 1, statement->span.fileId};
                }
            }
        }
    }
    else if (innermost && statement && statement->offset == frame.offset) {
        span = statement->span;
        line = statement->line;
    }
    else if (const auto callSpan = function.chunk().span(frame.offset)) {
        span = callSpan;
        line = function.chunk().line(frame.offset).value_or(-1);
    }
    else if (statement) {
        span = statement->span;
        line = statement->line;
    }
    else {
        line = function.chunk().line(frame.offset).value_or(-1);
    }

    if (line < 0) {
        return location;
    }

    location.line = static_cast<int>(line + 1);
    location.column = 1;
    location.endLine = location.line;
    location.endColumn = 1;

    if (span) {
        location.file = fileName(span->fileId + frame.fileOffset);
        const auto [source, path] = sourceOf(span->fileId);
        location.path = path;

        if (source) {
            const auto start = source->position(span->start);
            const auto end = source->position(span->end);
            location.line = static_cast<int>(start.line + 1);
            location.column = static_cast<int>(start.column + 1);
            location.endLine = static_cast<int>(end.line + 1);
            location.endColumn = static_cast<int>(end.column + 1);
        }
    }
    else {
        location.file = fileName(frame.fileOffset);
    }

    return location;
}

int Debugger::Impl::addReference(Reference reference) const
{
    references.push_back(std::move(reference));
    return static_cast<int>(references.size());
}

// -----------------------------------------------------------------------------------------------------------------
// Debugger
// -----------------------------------------------------------------------------------------------------------------

Debugger::Debugger(Vm& vm) : m_impl(std::make_unique<Impl>(*this, vm))
{
    m_impl->machine.setDebugHooks(m_impl.get());
}

Debugger::~Debugger()
{
    if (m_impl->machine.debugHooks() == m_impl.get()) {
        m_impl->machine.setDebugHooks(nullptr);
    }
}

void Debugger::setProgram(const Program& program)
{
    std::lock_guard lock(m_impl->mutex);
    m_impl->program = program;
    m_impl->programReloads = m_impl->vm.m_state->reloads;

    for (auto& file : m_impl->files) {
        for (auto& breakpoint : file.breakpoints) {
            m_impl->resolve(file.file, breakpoint);
        }
    }

    m_impl->breakpointsChanged = true;
}

std::vector<Debugger::Breakpoint> Debugger::setBreakpoints(const std::string& file,
                                                           const std::vector<SourceBreakpoint>& breakpoints)
{
    std::lock_guard lock(m_impl->mutex);
    auto it =
        std::find_if(m_impl->files.begin(), m_impl->files.end(), [&](const auto& f) { return sameFile(f.file, file); });
    if (it == m_impl->files.end()) {
        m_impl->files.push_back(Impl::FileBreakpoints{file, {}});
        it = std::prev(m_impl->files.end());
    }

    // A breakpoint at the same line keeps its id and its hits.
    std::vector<Impl::BreakpointState> states;
    std::vector<Breakpoint> results;

    for (const auto& spec : breakpoints) {
        Impl::BreakpointState state;
        const auto previous = std::find_if(
            it->breakpoints.begin(), it->breakpoints.end(), [&](const auto& b) { return b.spec.line == spec.line; });
        if (previous != it->breakpoints.end()) {
            state.id = previous->id;
            state.hits = previous->hits;
        }
        else {
            state.id = m_impl->nextId++;
        }

        state.spec = spec;
        m_impl->resolve(file, state);
        results.push_back(state.result);
        states.push_back(std::move(state));
    }

    it->breakpoints = std::move(states);
    m_impl->breakpointsChanged = true;
    return results;
}

std::optional<Error> Debugger::checkExpression(int breakpoint, const std::string& expression, bool condition) const
{
    std::vector<std::pair<const Function*, ikisize_t>> places;

    {
        std::lock_guard lock(m_impl->mutex);

        for (const auto& file : m_impl->files) {
            for (const auto& state : file.breakpoints) {
                if (state.id == breakpoint) {
                    places = state.locations;
                }
            }
        }
    }

    if (places.empty()) {
        return usageError("no breakpoint " + std::to_string(breakpoint));
    }

    for (const auto& [function, offset] : places) {
        const auto* statement =
            statementAt(*function, offset == END_OF_FUNCTION ? function->chunk().codeSize() : offset);
        auto compiled = m_impl->compileExpression(expression, *function, statement);

        if (compiled.ok() && condition && compiled.value()->lambda->returnType().kind() != VariableType::Bool) {
            return usageError("a condition is a `bool`, not `" + compiled.value()->lambda->returnType().toString() +
                              "`");
        }

        if (!compiled.ok()) {
            return compiled.error();
        }
    }

    return std::nullopt;
}

bool Debugger::hasFile(const std::string& file) const
{
    const auto* current = m_impl->currentProgram();

    if (!current) {
        return false;
    }

    for (std::size_t i = 0; i < current->m_fileNames.size(); ++i) {
        if (sameFile(current->m_fileNames[i], file) ||
            (i < current->m_paths.size() && sameFile(current->m_paths[i].generic_string(), file))) {
            return true;
        }
    }

    for (const auto& library : *m_impl->libraries()) {
        for (const auto& path : library.paths) {
            if (!path.empty() && sameFile(path.generic_string(), file)) {
                return true;
            }
        }
    }

    return false;
}

std::vector<std::string> Debugger::functions() const
{
    std::vector<std::string> result;

    if (const auto* current = m_impl->currentProgram()) {
        std::vector<std::pair<std::shared_ptr<Function>, const Function*>> all;
        collectFunctions(current->m_script, nullptr, all);

        for (const auto& [function, parent] : all) {
            const auto name = frameName(*function);

            if (function->type() != Function::Type::Script && !name.empty() && !name.starts_with("<") &&
                !isHidden(*function) && function->returnType().kind() != VariableType::Generator &&
                std::find(result.begin(), result.end(), name) == result.end()) {
                result.push_back(name);
            }
        }
    }

    std::sort(result.begin(), result.end());
    return result;
}

void Debugger::traceCalls(std::vector<std::string> functions)
{
    m_impl->tracing = true;
    m_impl->tracedFunctions = std::move(functions);
}

void Debugger::setErrorFilter(ErrorFilter filter)
{
    m_impl->errorFilter = filter;
}

void Debugger::pause()
{
    m_impl->pauseRequested = true;
}

std::vector<Debugger::Frame> Debugger::frames() const
{
    m_impl->syncFrames();
    std::vector<Frame> result;

    if (!m_impl->stopped) {
        return result;
    }

    result.reserve(m_impl->frames.size());

    for (std::size_t i = 0; i < m_impl->frames.size(); ++i) {
        const auto& frame = m_impl->frames[i];
        // Filled in place (a Frame moved into the vector made GCC 15 warn of a string copy overflowing, with LTO).
        auto& entry = result.emplace_back();
        entry.name = frameName(*frame.function);

        if (i == 0 && m_impl->atEnd) {
            // At the end of the function: the place of its last instruction (the closing brace of its body).
            entry.location = m_impl->locationOf(frame, true, true);
        }
        else {
            entry.id = static_cast<int>(i);
            entry.location = m_impl->locationOf(frame, i == 0);
        }

        // T53b.
        entry.oldCode = m_impl->machine.replacedBy(frame.function) != nullptr;
        entry.canRestart = m_impl->machine.canRestartFrame(i).empty();
    }

    return result;
}

std::vector<Debugger::Scope> Debugger::scopes(int frame) const
{
    m_impl->syncFrames();
    std::vector<Scope> result;

    if (!m_impl->stopped || frame < 0 || static_cast<std::size_t>(frame) >= m_impl->frames.size()) {
        return result;
    }

    const auto& debugFrame = m_impl->frames[static_cast<std::size_t>(frame)];
    const bool script = debugFrame.function->type() == Function::Type::Script;
    result.push_back(Scope{script ? "Globals" : "Locals",
                           m_impl->addReference(Impl::Reference{
                               script ? Impl::Reference::Kind::Globals : Impl::Reference::Kind::Locals, frame})});
    if (!debugFrame.function->upvalues().empty() && debugFrame.closure && !script) {
        result.push_back(
            Scope{"Captured", m_impl->addReference(Impl::Reference{Impl::Reference::Kind::Captured, frame})});
    }

    if (!script && debugFrame.fileOffset == 0) {
        result.push_back(
            Scope{"Globals", m_impl->addReference(Impl::Reference{Impl::Reference::Kind::Globals, frame})});
    }

    return result;
}

std::vector<Debugger::Variable> Debugger::variables(int reference) const
{
    m_impl->syncFrames();
    std::vector<Variable> result;

    if (!m_impl->stopped || reference <= 0 || static_cast<std::size_t>(reference) > m_impl->references.size()) {
        return result;
    }

    // A copy: describe() adds references.
    const auto ref = m_impl->references[static_cast<std::size_t>(reference) - 1];

    if (ref.kind == Impl::Reference::Kind::Value) {
        return m_impl->children(ref);
    }

    const auto& frame = m_impl->frames[static_cast<std::size_t>(ref.frame)];
    // The locals alive at the instruction of a frame (the innermost one of a name that is shadowed), by slot.
    const auto localsOf = [&](const Function& function, const DebugFrame* where, ikisize_t base, ikisize_t height) {
        std::map<std::string, const Function::DebugInfo::Local*> byName;

        for (const auto& local : function.debugInfo().locals) {
            const bool alive = where ? local.start <= where->offset && where->offset < local.end
                                     : local.end == static_cast<ikisize_t>(function.chunk().codeSize());
            if (alive && local.slot < height) {
                auto& entry = byName[local.name];

                if (!entry || entry->start <= local.start) {
                    entry = &local;
                }
            }
        }

        std::vector<const Function::DebugInfo::Local*> sorted;

        for (const auto& [name, local] : byName) {
            sorted.push_back(local);
        }

        std::sort(sorted.begin(), sorted.end(), [](const auto* a, const auto* b) { return a->slot < b->slot; });

        for (const auto* local : sorted) {
            DebugFrame slotFrame{&function, 0, base, height, nullptr, 0};
            result.push_back(
                m_impl->describe(local->name, m_impl->machine.debugSlot(slotFrame, local->slot), local->type));
        }
    };

    switch (ref.kind) {
        case Impl::Reference::Kind::Locals:
            if (ref.frame == 0 && m_impl->returnValue) {
                result.push_back(
                    m_impl->describe(RETURN_VALUE_NAME, *m_impl->returnValue, frame.function->returnType()));
            }

            localsOf(*frame.function, &frame, frame.base, frame.height);
            break;
        case Impl::Reference::Kind::Captured: {
            const auto& names = frame.function->debugInfo().upvalueNames;

            for (std::size_t i = 0; i < frame.function->upvalues().size(); ++i) {
                const auto name = i < names.size() && !names[i].empty() ? names[i] : "#" + std::to_string(i);
                result.push_back(
                    m_impl->describe(name, m_impl->machine.debugUpvalue(frame, static_cast<ikisize_t>(i)), Type()));
            }

            break;
        }
        case Impl::Reference::Kind::Globals: {
            // The script of the program: its frame when it runs (the outermost one), else its top-level variables.
            const auto* current = m_impl->currentProgram();

            if (!current) {
                break;
            }

            const auto& script = *current->m_script;
            const DebugFrame* scriptFrame = nullptr;

            for (const auto& f : m_impl->frames) {
                if (f.function == &script) {
                    scriptFrame = &f;
                }
            }

            const auto base = m_impl->machine.programBase();
            const auto height =
                scriptFrame ? scriptFrame->height : static_cast<ikisize_t>(m_impl->machine.stackSize()) - base;
            localsOf(script, scriptFrame, base, height);
            break;
        }
        case Impl::Reference::Kind::Value:
            break;
    }

    return result;
}

Result<Debugger::Variable> Debugger::evaluate(const std::string& expression, int frame)
{
    m_impl->syncFrames();

    if (!m_impl->stopped) {
        return usageError("the program is not stopped");
    }

    auto value = m_impl->evaluateValue(expression, frame);

    if (!value.ok()) {
        return value.error();
    }

    return m_impl->describe("", value.value().first, value.value().second);
}

std::optional<Error> Debugger::restartFrame(int frame)
{
    m_impl->syncFrames();

    if (!m_impl->stopped) {
        return usageError("the program is not stopped");
    }

    if (frame < 0 || static_cast<std::size_t>(frame) >= m_impl->frames.size()) {
        return usageError("no frame " + std::to_string(frame));
    }

    if (const auto why = m_impl->machine.restartFrame(static_cast<std::size_t>(frame)); !why.empty()) {
        return usageError(why);
    }

    // The frames and the variables are the ones of the restarted program (until onStop returns).
    m_impl->restartDepth = m_impl->machine.callDepth();
    m_impl->atEnd = false;
    m_impl->returnValue.reset();
    m_impl->frames = m_impl->machine.debugFrames();
    m_impl->references.clear();
    return std::nullopt;
}

Result<Debugger::Variable> Debugger::setVariable(int reference, const std::string& name, const std::string& value)
{
    m_impl->syncFrames();

    if (!m_impl->stopped || reference <= 0 || static_cast<std::size_t>(reference) > m_impl->references.size()) {
        return usageError("no such variables");
    }

    const auto ref = m_impl->references[static_cast<std::size_t>(reference) - 1];

    if (ref.kind == Impl::Reference::Kind::Value) {
        return usageError("only the variables of a frame can be assigned");
    }

    if (name == RETURN_VALUE_NAME) {
        return usageError("the return value cannot be changed");
    }

    auto result = m_impl->evaluateValue(name + " = (" + value + ")", ref.frame);

    if (!result.ok()) {
        return result.error();
    }

    return m_impl->describe(name, result.value().first, result.value().second);
}
