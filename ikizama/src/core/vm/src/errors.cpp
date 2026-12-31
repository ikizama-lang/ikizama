// VirtualMachine: the errors (T42): raised, caught, made into values; the stack trace.
#include <ikizama/core/vm/virtualmachine.h>

#include <cstddef>

using namespace ikizama::core::common;
using namespace ikizama::core::vm;

bool VirtualMachine::catchError(const VirtualMachineException& exception)
{
    if (m_handlers.empty() || m_handlers.back().runDepth != m_runDepth || !exception.isCatchable()) {
        return false;
    }

    const auto handler = m_handlers.back();
    m_handlers.pop_back();

    // The frames above the one of the handler: its registers are in the frame of the function that it called.
    if (handler.frames < m_callFrames.size()) {
        const auto& frame = m_callFrames[handler.frames];
        m_chunk = frame.chunk;
        m_function = frame.function;
        m_stackBase = frame.prevStackBase;
        m_currentClosure = frame.prevClosure;
        m_defaults = frame.prevDefaults;
        abandonFrames(handler.frames);
        m_callFrames.resize(handler.frames);
    }

    closeUpvalues(static_cast<ikisize_t>(handler.stackHeight));
    m_stack.erase(m_stack.begin() + static_cast<std::ptrdiff_t>(handler.stackHeight), m_stack.end());
    m_stack.push_back(makeError(exception));
    m_ip = handler.ip;
    return true;
}

Constant VirtualMachine::makeError(const VirtualMachineException& exception)
{
    std::string message;
    exception.message().toUTF8String(message);
    auto* object = m_heap.allocate<ErrorObject>(exception.programCode().value_or(exception.code()),
                                                std::move(message),
                                                exception.traceText(),
                                                std::make_shared<VirtualMachineException>(exception));
    Constant c = createConstant();
    c.p.data.type = ConstantType::IkiObject;
    c.p.data.as.ikiObject = object;
    return c;
}

void VirtualMachine::errorOperation(ErrorOperation operation)
{
    const auto errorOf = [](const Constant& value) -> const ErrorObject* {
        if (value.p.data.type == ConstantType::IkiObject && value.p.data.as.ikiObject &&
            value.p.data.as.ikiObject->type() == IkiObjectType::Error) {
            return static_cast<const ErrorObject*>(value.p.data.as.ikiObject);
        }

        return nullptr;
    };
    const auto stringOf = [this](const Constant& value) -> const RawString& {
        if (value.p.data.type != ConstantType::IkiObject || !value.p.data.as.ikiObject ||
            value.p.data.as.ikiObject->type() != IkiObjectType::RawString) {
            throw corruptedBinary("an error operation on a value that is not a string");
        }

        return *value.p.data.as.ikiObject->toRawStringPtr();
    };
    const auto checkedError = [&](const Constant& value) -> const ErrorObject& {
        const auto* error = errorOf(value);

        if (!error) {
            throw corruptedBinary("an error operation on a value that is not an error");
        }

        return *error;
    };

    switch (operation) {
        case ErrorOperation::New: {
            const auto code = stringOf(m_stack.back());
            const auto message = stringOf(*(m_stack.end() - 2));
            // The stack trace of the place where the error is made; `panic(e)` raises it from there.
            auto exception = error("E0513", UnicodeString::fromUTF8(message));
            exception.setProgramCode(code);
            m_stack.pop_back();
            m_stack.back() = makeError(exception);
            return;
        }
        case ErrorOperation::Panic: {
            const auto value = m_stack.back();

            if (const auto* error = errorOf(value)) {
                if (const auto* origin = dynamic_cast<const VirtualMachineException*>(error->origin().get())) {
                    throw VirtualMachineException(*origin);
                }

                throw this->error("E0513", UnicodeString::fromUTF8(error->message()));
            }

            throw this->error("E0513", UnicodeString::fromUTF8(stringOf(value)));
        }
        case ErrorOperation::Assert:
            // T44f: a failed `assert(...)`.
            throw error("E0527", UnicodeString::fromUTF8(stringOf(m_stack.back())));
        case ErrorOperation::Check: {
            const bool isError = errorOf(m_stack.back()) != nullptr;
            m_stack.push_back(createConstant(static_cast<ikibool_t>(isError), m_heap.objects()));
            return;
        }
        case ErrorOperation::Message:
        case ErrorOperation::Code:
        case ErrorOperation::Trace: {
            const auto& error = checkedError(m_stack.back());
            RawString text = operation == ErrorOperation::Message ? error.message()
                             : operation == ErrorOperation::Code  ? error.code()
                                                                  : error.trace();
            m_stack.back() = createConstant(std::move(text), m_heap.objects(), IkiObjectType::RawString);
            return;
        }
    }

    throw corruptedBinary("invalid error operation");
}

RawString VirtualMachine::stackTrace() const
{
    return error("", UnicodeString()).traceText();
}

VirtualMachineException VirtualMachine::error(const char* code,
                                              const ::ikizama::core::common::UnicodeString& message,
                                              const NativeFunction* native) const
{
    const auto lineAt = [](const Chunk* chunk, const ikibyte_t* ip) {
        return chunk->line(static_cast<ikisize_t>(ip - chunk->code())).value_or(StackTraceEntry::UNKNOWN_LINE);
    };
    // The script of a library (T28) is shown with its name: `<geo>`.
    const auto nameOf = [](const Function* function) {
        if (function->type() != Function::Type::Script) {
            return UnicodeString::fromUTF8(function->name());
        }

        return function->name() == "main" ? UnicodeString(u"<script>")
                                          : UnicodeString::fromUTF8("<" + function->name() + ">");
    };

    // Innermost first: the running function at the failing instruction, then every caller at its Call instruction
    // (the one right before the return address).
    const auto spanAt = [this](const Chunk* chunk, const ikibyte_t* ip) {
        auto span = chunk->span(static_cast<ikisize_t>(ip - chunk->code()));

        // T28: the files of a library follow the ones of the program.
        if (const auto it = m_fileOffsets.find(chunk); span && it != m_fileOffsets.end()) {
            span->fileId += it->second;
        }

        return span;
    };

    std::vector<StackTraceEntry> trace;
    // T63: the hidden method `$m` computes the default values and calls `m`: one call for who reads the trace, and an error in
    // a default value is an error of `m`.
    const auto add = [&trace, &nameOf, &lineAt, &spanAt](
                         const Function* function, const Chunk* chunk, const ikibyte_t* ip) {
        auto name = nameOf(function);

        if (name.startsWith(u"$")) {
            name.remove(0, 1);

            if (!trace.empty() && !trace.back().native && trace.back().function == name) {
                return;
            }
        }

        trace.push_back(StackTraceEntry{std::move(name), lineAt(chunk, ip), spanAt(chunk, ip)});
    };

    if (native) {
        // The native function that failed, called by the instruction at m_ip.
        trace.push_back(StackTraceEntry{
            UnicodeString::fromUTF8(native->qualifiedName()), StackTraceEntry::UNKNOWN_LINE, std::nullopt, true});
    }

    add(m_function, m_chunk, m_ip);

    for (auto frame = m_callFrames.rbegin(); frame != m_callFrames.rend(); ++frame) {
        const ikibyte_t* callIp = nullptr;

        if (frame->returnIp) {
            callIp = frame->returnIp - frame->callSize;
        }
        else if (frame->fromInstruction) {
            // T34c: the instruction that called the method of a contract.
            callIp = frame->hostCallIp;
        }
        else {
            // A function called by the host (T45): below it, the code that was running when the host called, if any
            // (a native function called back into the program).
            trace.push_back(
                StackTraceEntry{UnicodeString(u"<host>"), StackTraceEntry::UNKNOWN_LINE, std::nullopt, true});
            if (!frame->hostCallIp) {
                break;
            }

            callIp = frame->hostCallIp;
        }

        add(frame->function, frame->chunk, callIp);
    }

    const auto line = trace[native ? 1 : 0].line;
    auto exception = VirtualMachineException(code, line, m_file, message, std::move(trace));
    exception.setFiles(m_files);
    return exception;
}

VirtualMachineCorruptedBinaryException VirtualMachine::corruptedBinary(
    const ::ikizama::core::common::UnicodeString& message) const
{
    return VirtualMachineCorruptedBinaryException(
        -1,
        m_file,
        stringFormat("Corrupted binary format at byte {0,number,#}: {1}",
                     {static_cast<ikiint64_t>(m_ip - m_chunk->code()), message}));
}
