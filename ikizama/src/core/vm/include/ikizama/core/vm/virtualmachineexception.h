#pragma once

#include <ikizama/core/common/string.h>
#include <ikizama/core/common/basetypes.h>
#include <ikizama/core/common/source.h>

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ikizama {
namespace core {
namespace vm {

// One entry of the stack trace of a runtime error.
struct StackTraceEntry
{
    static constexpr ikisize_t UNKNOWN_LINE = -1;

    // Name of the function; "<script>" for the top-level code.
    ::ikizama::core::common::UnicodeString function;
    // 0-based line of the instruction running in that frame (the call, for the callers); UNKNOWN_LINE if unknown.
    ikisize_t line;
    // Source span of that instruction (the failing expression, the call for the callers), when recorded.
    std::optional<::ikizama::core::common::Span> span;
    // A native function (T27): it has no position, the frame below it is the call.
    bool native = false;
};

// A runtime error of the program. The data is structured (message, position, stack trace) so that the
// diagnostic renderer (T14) can format it; toString() gives a plain text form.
class VirtualMachineException : public std::exception
{
public:
    explicit VirtualMachineException(std::string code,
                                     ikisize_t line,
                                     const ::ikizama::core::common::UnicodeString& file,
                                     const ::ikizama::core::common::UnicodeString& message,
                                     std::vector<StackTraceEntry> stackTrace = {})
        : std::exception()
        , m_code(std::move(code))
        , m_line(line)
        , m_file(file)
        , m_message(message)
        , m_stackTrace(std::move(stackTrace))
    {
    }

    virtual ~VirtualMachineException() = default;

    // Catalog code (docs/errors.md).
    const std::string& code() const
    {
        return m_code;
    }

    // T42: the code of an `error` value made by the program (`error("not found", "io.notFound")`), raised by `panic`
    // with the code E0513: the code that the error has when it is caught again. Empty for the other errors.
    [[nodiscard]] const std::optional<std::string>& programCode() const
    {
        return m_programCode;
    }

    void setProgramCode(std::string code)
    {
        m_programCode = std::move(code);
    }

    // T42: whether a `catch` of the program can catch the error: not the limits set by the host on the time (steps,
    // interrupt) nor an invalid call of corrupted bytecode. T47: the memory limit can be caught (the program may let go
    // of data; the limit holds anyway: the next allocation above it fails again).
    [[nodiscard]] bool isCatchable() const
    {
        return m_code != "E0503" && m_code != "E0504" && m_code != "E0507" && !m_exitCode;
    }

    // T44b: the code of os::exit(code) (the error E0519, which ends the program without running its `finally` blocks):
    // the tools exit with it and print nothing. Empty for the other errors.
    [[nodiscard]] const std::optional<int>& exitCode() const
    {
        return m_exitCode;
    }

    void setExitCode(int code)
    {
        m_exitCode = code;
    }

    // T53: whether the debugger was told of the error: once, also when it crosses the runs of the native functions that
    // called back into the program (as a copy, where throwing it again makes one).
    [[nodiscard]] bool isReported() const
    {
        return m_reported;
    }

    void setReported()
    {
        m_reported = true;
    }

    // T42: the stack trace of an `error` value: one line per frame, `f (main.iki:3)`, innermost first.
    [[nodiscard]] std::string traceText() const
    {
        std::string text;
        stackTraceText().toUTF8String(text);
        // "\n  at f (main.iki:3)\n  at <script> (main.iki:5)" -> "f (main.iki:3)\n<script> (main.iki:5)".
        std::string result;
        std::size_t position = 0;

        while (position < text.size()) {
            auto next = text.find('\n', position + 1);

            if (next == std::string::npos) {
                next = text.size();
            }

            auto line = text.substr(position, next - position);

            if (line.starts_with("\n")) {
                line.erase(0, 1);
            }

            if (line.starts_with("  ")) {
                line.erase(0, 2);
            }

            if (line.starts_with("at ")) {
                line.erase(0, 3);
            }

            result += (result.empty() ? "" : "\n") + line;
            position = next;
        }

        return result;
    }

    // The error itself, without position or stack trace (e.g. "integer division by 0").
    const ::ikizama::core::common::UnicodeString& message() const
    {
        return m_message;
    }

    // 0-based line of the failing instruction; StackTraceEntry::UNKNOWN_LINE if unknown.
    ikisize_t line() const
    {
        return m_line;
    }

    ::ikizama::core::common::UnicodeString file() const
    {
        return m_file;
    }

    // The names of the source files by file id (modules, T26); the frames whose span is in another file than the
    // main one are shown with that file.
    void setFiles(std::vector<::ikizama::core::common::UnicodeString> files)
    {
        m_files = std::move(files);
    }

    // The file of a frame: the one of its span when known, otherwise the main file.
    [[nodiscard]] ::ikizama::core::common::UnicodeString fileOf(const StackTraceEntry& entry) const
    {
        if (entry.span && entry.span->fileId >= 0 && static_cast<std::size_t>(entry.span->fileId) < m_files.size()) {
            return m_files[static_cast<std::size_t>(entry.span->fileId)];
        }

        return m_file;
    }

    // Innermost frame first.
    const std::vector<StackTraceEntry>& stackTrace() const
    {
        return m_stackTrace;
    }

    // Source span of the failing expression, when recorded by the compiler.
    std::optional<::ikizama::core::common::Span> span() const
    {
        // The innermost frame with a position (a native function has none: then its call).
        for (const auto& entry : m_stackTrace) {
            if (entry.span || !entry.native) {
                return entry.span;
            }
        }

        return std::nullopt;
    }

    // "runtime error: <message>" followed by stackTraceText() (1-based lines).
    ::ikizama::core::common::UnicodeString toString() const
    {
        ::ikizama::core::common::UnicodeString text(u"runtime error: ");
        text.append(m_message);
        text.append(stackTraceText());
        return text;
    }

    // T66: the frames of the stack trace without their repetitions (deep recursion): `length` frames from `first`, which
    // come again `repeated` more times.
    struct TraceGroup
    {
        std::size_t first = 0;
        std::size_t length = 1;
        std::size_t repeated = 0;
    };

    [[nodiscard]] std::vector<TraceGroup> traceGroups() const
    {
        std::vector<TraceGroup> groups;

        for (std::size_t i = 0; i < m_stackTrace.size();) {
            // The shortest group of frames that starts here and repeats (one frame, or the ones of a mutual recursion).
            TraceGroup group{i, 1, repetitions(i, 1)};

            for (std::size_t length = 2; group.repeated == 0 && length <= MAX_REPEATED_GROUP; ++length) {
                // Twice at least: a short trace is clearer whole.
                if (const auto count = repetitions(i, length); count >= 2) {
                    group.length = length;
                    group.repeated = count;
                }
            }

            groups.push_back(group);
            i += group.length * (group.repeated + 1);
        }

        return groups;
    }

    // One "\n  at <function> (<file>:<line>)" per frame ("(native)" for a native function, T27), innermost first; identical consecutive frames (deep
    // recursion) are printed once, followed by "\n  [previous frame repeated N more times]", and so is a group of frames
    // that repeats (a mutual recursion): "\n  [previous 2 frames repeated N more times]".
    ::ikizama::core::common::UnicodeString stackTraceText() const
    {
        ::ikizama::core::common::UnicodeString text;

        for (const auto& [first, length, repeated] : traceGroups()) {
            for (std::size_t frame = first; frame < first + length; ++frame) {
                appendFrame(text, m_stackTrace[frame]);
            }

            if (repeated > 0) {
                text.append(length == 1 ? ::ikizama::core::common::UnicodeString(u"\n  [previous frame repeated ")
                                        : ::ikizama::core::common::UnicodeString::fromUTF8(
                                              "\n  [previous " + std::to_string(length) + " frames repeated "))
                    .append(::ikizama::core::common::UnicodeString::fromUTF8(std::to_string(repeated)))
                    .append(repeated == 1 ? u" more time]" : u" more times]");
            }
        }

        return text;
    }

private:
    static constexpr std::size_t MAX_REPEATED_GROUP = 8;

    [[nodiscard]] bool sameFrame(const StackTraceEntry& a, const StackTraceEntry& b) const
    {
        return a.function == b.function && a.line == b.line && a.native == b.native && fileOf(a) == fileOf(b);
    }

    // How many times the group of frames at start comes again right after itself.
    [[nodiscard]] std::size_t repetitions(std::size_t start, std::size_t length) const
    {
        std::size_t next = start + length;

        while (next < m_stackTrace.size() && sameFrame(m_stackTrace[next], m_stackTrace[next - length])) {
            ++next;
        }

        return (next - start) / length - 1;
    }

    void appendFrame(::ikizama::core::common::UnicodeString& text, const StackTraceEntry& entry) const
    {
        text.append(u"\n  at ").append(entry.function).append(u" (");

        if (entry.native) {
            text.append(u"native");
        }
        else {
            text.append(fileOf(entry));
        }

        if (!entry.native && entry.line != StackTraceEntry::UNKNOWN_LINE) {
            text.append(u":").append(::ikizama::core::common::UnicodeString::fromUTF8(std::to_string(entry.line + 1)));
        }

        text.append(u")");
    }

    std::string m_code;
    ikisize_t m_line;
    ::ikizama::core::common::UnicodeString m_file;
    ::ikizama::core::common::UnicodeString m_message;
    std::vector<StackTraceEntry> m_stackTrace;
    std::vector<::ikizama::core::common::UnicodeString> m_files;
    std::optional<std::string> m_programCode;
    std::optional<int> m_exitCode;
    bool m_reported = false;
};

class VirtualMachineCorruptedBinaryException : public std::exception
{
public:
    explicit VirtualMachineCorruptedBinaryException(ikisize_t line,
                                                    const ::ikizama::core::common::UnicodeString& file,
                                                    const ::ikizama::core::common::UnicodeString& message)
        : std::exception()
        , m_line(line)
        , m_file(file)
        , m_message(message)
    {
    }

    virtual ~VirtualMachineCorruptedBinaryException() = default;

    const ::ikizama::core::common::UnicodeString& message() const
    {
        return m_message;
    }

    ikisize_t line() const
    {
        return m_line;
    }

    ::ikizama::core::common::UnicodeString file() const
    {
        return m_file;
    }

private:
    ikisize_t m_line;
    ::ikizama::core::common::UnicodeString m_file;
    ::ikizama::core::common::UnicodeString m_message;
};

} // namespace vm
} // namespace core
} // namespace ikizama
