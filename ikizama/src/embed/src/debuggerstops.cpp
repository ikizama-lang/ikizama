// T53: the debugger of the embedding API (ikizama/debugger.h): the breakpoints, the steps, the traced calls.

#include "debuggerimpl.h"

#include <ikizama/core/vm/virtualmachine.h>
#include <ikizama/core/vm/virtualmachineexception.h>

#include <algorithm>
#include <charconv>
#include <mutex>
#include <system_error>

using namespace ::ikizama::core;
using namespace ::ikizama::core::common;
using namespace ::ikizama::embed;

namespace {

// The line (0-based) and file of the end of a function where a breakpoint can be: the line of its last instruction (the
// implicit return, at its closing brace). Not for the script, a generator, nor a function without statements.
std::optional<std::pair<ikisize_t, std::int32_t>> endOfFunction(const Function& function)
{
    const auto& statements = function.debugInfo().statements;

    if (function.type() == Function::Type::Script || statements.empty() ||
        function.returnType().kind() == VariableType::Generator || function.chunk().codeSize() == 0) {
        return std::nullopt;
    }

    const auto line = function.chunk().line(function.chunk().codeSize() - 1);

    if (!line) {
        return std::nullopt;
    }

    return std::make_pair(*line, statements.front().span.fileId);
}

bool isConstructor(const Function& function)
{
    return simpleName(function) == "init" && frameName(function) != "init";
}

// A hit condition: `5` (the 5th hit), `>= 5`, `> 5`, `== 5`, `< 5`, `<= 5`, `% 5` (every 5th); empty when invalid.
std::optional<std::pair<std::string, std::int64_t>> parseHitCondition(std::string text)
{
    const auto trim = [](std::string& s) {
        s.erase(0, s.find_first_not_of(" \t"));
        s.erase(s.find_last_not_of(" \t") + 1);
    };
    trim(text);
    std::string op = "==";

    for (const auto* candidate : {">=", "<=", "==", ">", "<", "%"}) {
        if (text.starts_with(candidate)) {
            op = candidate;
            text = text.substr(std::string(candidate).size());
            break;
        }
    }

    trim(text);
    std::int64_t value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);

    if (error != std::errc() || end != text.data() + text.size() || text.empty() || (op == "%" && value <= 0)) {
        return std::nullopt;
    }

    return std::make_pair(op, value);
}

bool hitConditionHolds(const std::pair<std::string, std::int64_t>& condition, std::int64_t hits)
{
    const auto& [op, value] = condition;

    if (op == ">=") {
        return hits >= value;
    }

    if (op == "<=") {
        return hits <= value;
    }

    if (op == ">") {
        return hits > value;
    }

    if (op == "<") {
        return hits < value;
    }

    if (op == "%") {
        return hits % value == 0;
    }

    return hits == value;
}

} // namespace

void Debugger::Impl::resolve(const std::string& file, BreakpointState& breakpoint) const
{
    breakpoint.locations.clear();
    breakpoint.result.id = breakpoint.id;
    breakpoint.result.line = breakpoint.spec.line;
    breakpoint.result.verified = false;
    breakpoint.result.message.clear();
    breakpoint.hitCondition.reset();

    if (!breakpoint.spec.hitCondition.empty()) {
        breakpoint.hitCondition = parseHitCondition(breakpoint.spec.hitCondition);

        if (!breakpoint.hitCondition) {
            breakpoint.result.message = "invalid hit condition `" + breakpoint.spec.hitCondition + "`";
            return;
        }
    }

    const auto* current = currentProgram();

    if (!current) {
        breakpoint.result.message = "no program yet";
        return;
    }

    // The functions of the program and of its compiled libraries, each with the ids of its files that are this one.
    struct Part
    {
        std::vector<std::pair<std::shared_ptr<Function>, const Function*>> functions;
        std::vector<std::int32_t> fileIds;
    };
    std::vector<Part> parts(1);

    for (std::size_t i = 0; i < current->m_fileNames.size(); ++i) {
        if (sameFile(current->m_fileNames[i], file) ||
            (i < current->m_paths.size() && sameFile(current->m_paths[i].generic_string(), file))) {
            parts[0].fileIds.push_back(static_cast<std::int32_t>(i));
        }
    }

    if (!parts[0].fileIds.empty()) {
        collectFunctions(current->m_script, nullptr, parts[0].functions);
    }

    for (const auto& library : *libraries()) {
        Part part;

        for (std::size_t i = 0; i < library.paths.size(); ++i) {
            if (!library.paths[i].empty() && sameFile(library.paths[i].generic_string(), file)) {
                part.fileIds.push_back(static_cast<std::int32_t>(i));
            }
        }

        if (!part.fileIds.empty()) {
            collectFunctions(library.script, nullptr, part.functions);
            parts.push_back(std::move(part));
        }
    }

    if (std::all_of(parts.begin(), parts.end(), [](const Part& part) { return part.fileIds.empty(); })) {
        breakpoint.result.message = "the file is not part of the program, nor of a compiled library that it imports";
        return;
    }

    // The first line with a statement or the end of a function (its closing brace), at the line of the breakpoint or
    // after it.
    std::optional<ikisize_t> line;
    const auto candidate = [&](ikisize_t candidateLine) {
        if (candidateLine >= breakpoint.spec.line && (!line || candidateLine < *line)) {
            line = candidateLine;
        }
    };

    for (const auto& part : parts) {
        const auto inFile = [&](std::int32_t fileId) {
            return std::find(part.fileIds.begin(), part.fileIds.end(), fileId) != part.fileIds.end();
        };

        for (const auto& [function, parent] : part.functions) {
            for (const auto& statement : function->debugInfo().statements) {
                if (inFile(statement.span.fileId)) {
                    candidate(statement.line + 1);
                }
            }

            if (const auto end = endOfFunction(*function); end && inFile(end->second)) {
                candidate(end->first + 1);
            }
        }
    }

    if (!line) {
        breakpoint.result.message = "no code at this line or after it";
        return;
    }

    for (const auto& part : parts) {
        const auto inFile = [&](std::int32_t fileId) {
            return std::find(part.fileIds.begin(), part.fileIds.end(), fileId) != part.fileIds.end();
        };

        for (const auto& [function, parent] : part.functions) {
            for (const auto& statement : function->debugInfo().statements) {
                if (inFile(statement.span.fileId) && statement.line + 1 == *line) {
                    breakpoint.locations.emplace_back(function.get(), statement.offset);
                }
            }
        }
    }

    // Only where no statement starts at the line (a lambda `(x) => x + 1` ends on the line of its statement).
    if (breakpoint.locations.empty()) {
        for (const auto& part : parts) {
            for (const auto& [function, parent] : part.functions) {
                if (const auto end = endOfFunction(*function);
                    end && end->first + 1 == *line &&
                    std::find(part.fileIds.begin(), part.fileIds.end(), end->second) != part.fileIds.end()) {
                    breakpoint.locations.emplace_back(function.get(), END_OF_FUNCTION);
                }
            }
        }
    }

    breakpoint.result.verified = true;
    breakpoint.result.line = static_cast<int>(*line);
}

void Debugger::Impl::refreshLocations()
{
    const auto* current = currentProgram();
    const auto* script = current ? current->m_script.get() : nullptr;
    // T53b: a reload changed the code of the functions (the same script).
    const auto reloads = vm.m_state->reloads;

    if (!breakpointsChanged.exchange(false) && script == resolvedFor && reloads == resolvedReloads) {
        return;
    }

    std::lock_guard lock(mutex);

    if (script != resolvedFor || reloads != resolvedReloads) {
        // Another program: every breakpoint again.
        for (auto& file : files) {
            for (auto& breakpoint : file.breakpoints) {
                resolve(file.file, breakpoint);
            }
        }

        expressions.clear();
        resolvedFor = script;
        resolvedReloads = reloads;
    }

    locations.clear();

    for (std::size_t f = 0; f < files.size(); ++f) {
        for (std::size_t b = 0; b < files[f].breakpoints.size(); ++b) {
            for (const auto& location : files[f].breakpoints[b].locations) {
                locations[location].emplace_back(f, b);
            }
        }
    }
}

void Debugger::Impl::onStatement(vm::VirtualMachine&)
{
    refreshLocations();

    if (tracing) {
        enterCall();
    }

    const bool wasStarted = std::exchange(started, true);
    std::optional<StopReason> reason;
    Stop details;

    if (pauseRequested.exchange(false)) {
        reason = wasStarted ? StopReason::Pause : StopReason::Entry;
    }

    const auto depth = machine.callDepth();

    if (!reason && step != Step::None) {
        if (step == Step::In || (step == Step::Over && depth <= stepDepth) ||
            (step == Step::Out && depth < stepDepth)) {
            reason = restarting ? StopReason::Restart : StopReason::Step;
        }
    }

    if (!locations.empty()) {
        // Only the innermost one: the stack can be deep, and this is every statement.
        const auto top = machine.debugFrames(1).front();
        details.breakpoints = hitBreakpoints(top.function, top.offset);

        // T53b: the stop of a restarted frame is a restart, also at a breakpoint.
        if (!details.breakpoints.empty() && reason != StopReason::Restart) {
            reason = StopReason::Breakpoint;
        }
    }

    if (reason) {
        details.reason = *reason;
        stop(std::move(details));
    }
}

std::vector<int> Debugger::Impl::hitBreakpoints(const Function* function, ikisize_t offset)
{
    std::vector<int> result;
    const auto it = locations.find({function, offset});

    if (it == locations.end()) {
        return result;
    }

    // Copies: a condition runs code of the program, and the breakpoints may change meanwhile.
    const auto places = it->second;

    for (const auto& [f, b] : places) {
        std::unique_lock lock(mutex);

        if (f >= files.size() || b >= files[f].breakpoints.size()) {
            continue;
        }

        auto breakpoint = files[f].breakpoints[b];
        lock.unlock();
        const bool stops = hit(breakpoint, 0);
        lock.lock();

        // The hits are kept (the breakpoint may have been replaced meanwhile: then they are lost).
        if (f < files.size() && b < files[f].breakpoints.size() && files[f].breakpoints[b].id == breakpoint.id) {
            files[f].breakpoints[b].hits = breakpoint.hits;
        }

        if (stops) {
            result.push_back(breakpoint.id);
        }
    }

    return result;
}

bool Debugger::Impl::hit(BreakpointState& breakpoint, int frame)
{
    if (!breakpoint.spec.condition.empty()) {
        // The condition, compiled once per place.
        frames = machine.debugFrames();
        auto value = evaluateValue("(" + breakpoint.spec.condition + ") == true", frame);

        if (!value.ok()) {
            if (owner.onLog) {
                owner.onLog("the condition of the breakpoint `" + breakpoint.spec.condition +
                            "` failed: " + value.error().message + "\n");
            }

            // Stops, so that the error is seen where it happens.
            return true;
        }

        const auto& result = value.value().first;

        if (result.p.data.type != ConstantType::IkiBool || !result.p.data.as.ikiBool) {
            return false;
        }
    }

    ++breakpoint.hits;

    if (breakpoint.hitCondition && !hitConditionHolds(*breakpoint.hitCondition, breakpoint.hits)) {
        return false;
    }

    if (!breakpoint.spec.logMessage.empty()) {
        // A logpoint: the message is an interpolated string of the frame.
        std::string literal = "$\"";

        for (const char c : breakpoint.spec.logMessage) {
            if (c == '"' || c == '\\') {
                literal += '\\';
            }

            literal += c;
        }

        literal += "\"";
        frames = machine.debugFrames();
        const auto value = evaluateValue(literal, frame);

        if (owner.onLog) {
            if (value.ok()) {
                const auto& text = value.value().first;
                owner.onLog((text.p.data.type == ConstantType::IkiObject && text.p.data.as.ikiObject &&
                                     text.p.data.as.ikiObject->type() == IkiObjectType::RawString
                                 ? *text.p.data.as.ikiObject->toRawStringPtr()
                                 : std::string()) +
                            "\n");
            }
            else {
                owner.onLog("the message of the logpoint failed: " + value.error().message + "\n");
            }
        }

        for (auto* object : std::exchange(pinned, {})) {
            machine.unpin(object);
        }

        return false;
    }

    return true;
}

void Debugger::Impl::onError(vm::VirtualMachine&, const vm::VirtualMachineException& error, bool caught)
{
    const auto filter = errorFilter.load();

    if (filter == ErrorFilter::None || (filter == ErrorFilter::Uncaught && caught)) {
        return;
    }

    Stop details;
    details.reason = StopReason::Error;
    details.caught = caught;
    const auto* current = currentProgram();
    details.error = detail::runtimeError(error, current ? current->m_sources : std::vector<SourceFile>{}, machine);
    stop(std::move(details));
}

void Debugger::Impl::stop(Stop details)
{
    step = Step::None;
    restarting = false;
    restartDepth.reset();

    if (!owner.onStop) {
        atEnd = false;
        returnValue.reset();
        return;
    }

    frames = machine.debugFrames();
    framesReloads = vm.m_state->reloads;
    stopped = true;
    references.clear();

    if (returnValue) {
        details.returnValue = describe(RETURN_VALUE_NAME, *returnValue, frames.front().function->returnType());
    }

    Resume resume = Resume::Continue;
    // T94: the time of a profile does not pass.
    machine.pauseProfile();

    try {
        resume = owner.onStop(details);
        machine.unpauseProfile();
    } catch (...) {
        machine.unpauseProfile();
        stopped = false;
        atEnd = false;
        returnValue.reset();
        frames.clear();
        references.clear();

        for (auto* object : std::exchange(pinned, {})) {
            machine.unpin(object);
        }

        throw;
    }

    stopped = false;
    frames.clear();
    references.clear();

    for (auto* object : std::exchange(pinned, {})) {
        machine.unpin(object);
    }

    stepDepth = machine.callDepth();

    if (restartDepth) {
        // T53b: a frame was restarted: to its first statement (the calls of its default values run without stopping).
        atEnd = false;
        returnValue.reset();
        stepDepth = *std::exchange(restartDepth, std::nullopt);
        step = Step::Over;
        restarting = true;
        return;
    }

    if (std::exchange(atEnd, false)) {
        // At the end of a function: its frame goes, the steps go on in the caller.
        returnValue.reset();
        --stepDepth;

        if (resume == Resume::StepOut) {
            resume = Resume::StepOver;
        }
    }

    switch (resume) {
        case Resume::Continue:
            step = Step::None;
            break;
        case Resume::StepIn:
            step = Step::In;
            break;
        case Resume::StepOver:
            step = Step::Over;
            break;
        case Resume::StepOut:
            step = Step::Out;
            break;
    }

    // A step at an error: the error unwinds the frames first.
}

void Debugger::Impl::onReturn(vm::VirtualMachine&, const Constant& value)
{
    refreshLocations();

    if (tracing) {
        enterCall();
        leaveCall(&value);
    }

    // A step that would leave the function stops at its end (not a step out: it asks to leave it), and a breakpoint at
    // its closing brace.
    const bool stepping = (step == Step::In || step == Step::Over) && machine.callDepth() <= stepDepth;

    if (!stepping && locations.empty()) {
        return;
    }

    frames = machine.debugFrames();
    const auto& function = *frames.front().function;
    // The value, but not of a function without one, nor of an initializer (it returns the instance).
    const bool hasValue = function.returnType().kind() != VariableType::None &&
                          !function.debugInfo().statements.empty() && !frameName(function).ends_with("::init");
    Stop details;
    details.breakpoints = locations.empty() ? std::vector<int>{} : hitBreakpoints(&function, END_OF_FUNCTION);

    if (!details.breakpoints.empty()) {
        details.reason = StopReason::Breakpoint;
    }
    else if (stepping && hasValue) {
        details.reason = StopReason::Step;
    }
    else {
        return;
    }

    atEnd = true;

    if (hasValue) {
        returnValue = value;
    }

    stop(std::move(details));
}

bool Debugger::Impl::isTraced(const Function& function) const
{
    // The script; what the compiler makes; a generator runs when its values are asked for, not when it is called.
    if (function.type() == Function::Type::Script || isHidden(function) ||
        function.returnType().kind() == VariableType::Generator) {
        return false;
    }

    return tracedFunctions.empty() ||
           std::find(tracedFunctions.begin(), tracedFunctions.end(), frameName(function)) != tracedFunctions.end();
}

void Debugger::Impl::enterCall()
{
    const auto depth = machine.callDepth();
    dropCalls(depth);
    const auto top = machine.debugFrames(3);
    const auto* function = top.front().function;

    if (!calls.empty() && calls.back().depth == depth) {
        if (calls.back().function == function) {
            return;
        }

        // Another function at the same depth: an error dropped the one that was there.
        dropCalls(depth - 1);
    }

    calls.push_back({depth, function, isTraced(*function)});

    if (!calls.back().traced || !owner.onCall) {
        return;
    }

    Call call;
    call.name = frameName(*function);

    // A method with default values is called through the hidden one that computes them.
    const std::size_t caller = top.size() > 2 && isHidden(*top[1].function) ? 2 : 1;

    if (top.size() > caller) {
        call.location = locationOf(top[caller], false);
    }

    // The parameters (`this` too) are the first slots of the frame; the instance of a constructor has no value yet.
    const auto& locals = function->debugInfo().locals;

    for (ikisize_t slot = 0; slot < function->arity() && slot < top.front().height; ++slot) {
        const auto local = std::find_if(locals.begin(), locals.end(), [&](const auto& l) { return l.slot == slot; });

        if (local != locals.end() && !(local->name == "this" && isConstructor(*function))) {
            call.arguments.push_back(describe(local->name, machine.debugSlot(top.front(), slot), local->type));
        }
    }

    references.clear();
    owner.onCall(call);
}

void Debugger::Impl::leaveCall(const Constant* value)
{
    if (calls.empty()) {
        return;
    }

    const auto active = calls.back();
    calls.pop_back();

    if (!active.traced || !owner.onReturn) {
        return;
    }

    Call call;
    call.name = frameName(*active.function);
    call.failed = value == nullptr;

    if (value && active.function->returnType().kind() != VariableType::None && !isConstructor(*active.function)) {
        call.returnValue = describe("", *value, active.function->returnType());
        references.clear();
    }

    owner.onReturn(call);
}

void Debugger::Impl::dropCalls(std::size_t depth)
{
    while (!calls.empty() && calls.back().depth > depth) {
        leaveCall(nullptr);
    }
}
