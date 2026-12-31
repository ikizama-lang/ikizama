#include <ikizama/core/vm/diagnostics.h>

#include <ikizama/core/common/diagnosticjson.h>

using namespace ikizama::core::common;
using namespace ikizama::core::vm;

Diagnostic ikizama::core::vm::toDiagnostic(const VirtualMachineException& error)
{
    std::string message;
    error.message().toUTF8String(message);

    auto diagnostic = Diagnostic::error(error.code(), message);

    if (const auto span = error.span(); span.has_value()) {
        diagnostic.primary = Label::at(*span);
    }
    else if (error.line() != StackTraceEntry::UNKNOWN_LINE) {
        diagnostic.primary = Label::atLine(error.line());
    }

    // T42: an error made by the program (`error(message, code)`) and raised by `panic` or `?`: its own code.
    if (const auto& code = error.programCode(); code && !code->empty()) {
        diagnostic.notes.push_back("the error has the code `" + *code + "`");
    }

    // "stack trace:" followed by the frames, innermost first (each frame already starts with "\n  at").
    std::string trace;
    error.stackTraceText().toUTF8String(trace);

    if (!trace.empty()) {
        diagnostic.notes.push_back("stack trace (innermost call first):" + trace);
    }

    return diagnostic;
}

std::string ikizama::core::vm::runtimeErrorToJson(const VirtualMachineException& error,
                                                  const std::vector<std::string>& names,
                                                  const std::vector<const SourceFile*>& sources)
{
    // A place whose text is not known is given by its line alone.
    const auto place = [&](const std::optional<Span>& span, ikisize_t line) -> std::string {
        const auto file = span && span->fileId >= 0 ? static_cast<std::size_t>(span->fileId) : 0;

        if (file >= names.size()) {
            return {};
        }

        if (span && file < sources.size() && sources[file]) {
            return jsonLocation(*sources[file], *span);
        }

        return line == StackTraceEntry::UNKNOWN_LINE ? std::string() : jsonLocation(names[file], line);
    };
    const auto utf8 = [](const UnicodeString& text) {
        std::string result;
        text.toUTF8String(result);
        return result;
    };

    std::string trace;

    for (const auto& [first, length, repeated] : error.traceGroups()) {
        for (auto i = first; i < first + length; ++i) {
            const auto& frame = error.stackTrace()[i];
            trace += (trace.empty() ? "" : ",") + ("{\"function\":" + jsonString(utf8(frame.function)));

            if (frame.native) {
                trace += ",\"native\":true";
            }
            else if (const auto where = place(frame.span, frame.line); !where.empty()) {
                trace += "," + where;
            }

            trace += "}";
        }

        if (repeated > 0) {
            trace +=
                ",{\"repeat\":{\"frames\":" + std::to_string(length) + ",\"times\":" + std::to_string(repeated) + "}}";
        }
    }

    auto diagnostic = toDiagnostic(error);
    // The stack trace and the code of the error, given below.
    diagnostic.notes.clear();
    JsonMembers members;
    members.location = place(error.span(), error.line());
    members.extra = "\"trace\":[" + trace + "]";

    // T42: an `error` value of the program that nobody caught.
    if (error.programCode()) {
        members.extra += ",\"error\":{\"message\":" + jsonString(utf8(error.message())) +
                         ",\"code\":" + jsonString(*error.programCode()) + "}";
    }

    return diagnosticToJson(diagnostic, {}, members);
}
