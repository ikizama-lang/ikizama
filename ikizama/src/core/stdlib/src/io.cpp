// The `io` module of the standard library: the console (docs/stdlib.md). The standard output (T27), the standard
// error and the standard input (T44b). It needs no permission: the files are in `fs`.

#include "support.h"

#include <ikizama/core/common/bytes.h>
#include <ikizama/core/common/platform.h>
#include <ikizama/core/common/variant.h>

#include <iostream>
#include <istream>
#include <iterator>
#include <optional>
#include <ostream>
#include <string>

using namespace ikizama::core::common;
using namespace ikizama::core::stdlib::support;

namespace {

// print/println on out(), eprint/eprintln on err().
void addPrint(NativeModule& io, const char* name, bool newLine, std::ostream& (NativeContext::*stream)())
{
    for (const auto& type : {NONE, BOOL, INT, REAL, STRING}) {
        io.add(name, fn({type}, NONE), [newLine, stream](NativeContext& context, Args args) {
            auto& out = (context.*stream)();
            out << Variant::fromConstant(args[0]).toString();

            if (newLine) {
                out << '\n';
            }

            out.flush();
            return none();
        });
    }

    // T33a: a union of printable values, a `T : printable`, by the text of its value.
    io.convertToText(name, fn({STRING}, NONE));
    // T63.
    io.parameters(name, {"value"});

    if (newLine) {
        io.add(name, fn({}, NONE), [stream](NativeContext& context, Args) {
            auto& out = (context.*stream)();
            out << '\n';
            out.flush();
            return none();
        });
    }
}

// A line of the standard input without its end (`\n` or `\r\n`), nullopt at the end of the input. The bytes that are not
// UTF-8 become U+FFFD.
std::optional<RawString> nextLine(NativeContext& context)
{
    auto* in = context.in();

    if (!in) {
        return std::nullopt;
    }

    context.out().flush();
    std::string line;

    if (!std::getline(*in, line)) {
        return std::nullopt;
    }

    if (!line.empty() && line.back() == '\r') {
        line.pop_back();
    }

    return lossyUtf8(line);
}

Constant lineOrNone(NativeContext& context)
{
    auto line = nextLine(context);
    return line ? context.makeString(std::move(*line)) : none();
}

} // namespace

void ikizama::core::stdlib::support::addIo(NativeRegistry& registry)
{
    auto& io = registry.module("io");
    addPrint(io, "print", false, &NativeContext::out);
    addPrint(io, "println", true, &NativeContext::out);
    // T44b: the standard error.
    addPrint(io, "eprint", false, &NativeContext::err);
    addPrint(io, "eprintln", true, &NativeContext::err);

    // T44b: the next line, none at the end of the input.
    io.add("readLine", fn({}, OPTIONAL_STRING), [](NativeContext& context, Args) { return lineOrNone(context); });
    // T82: a question and its answer.
    io.add("input",
           fn({STRING}, OPTIONAL_STRING),
           [](NativeContext& context, Args args) {
               context.out() << asString(args[0]);
               return lineOrNone(context);
           },
           {{"prompt", Variant(RawString())}});
    // T82: a line at a time, when the program asks for it.
    io.add("lines", fn({}, Type::generator(STRING)), [](NativeContext& context, Args) {
        return context.makeGenerator([](NativeContext& context) -> std::optional<Constant> {
            auto line = nextLine(context);
            return line ? std::optional(context.makeString(std::move(*line))) : std::nullopt;
        });
    });
    io.add("flush", fn({}, NONE), [](NativeContext& context, Args) {
        context.out().flush();
        context.err().flush();
        return none();
    });
    // T82: false when the output goes to the host, and in a deterministic run (T71).
    io.add("isTerminal", fn({}, BOOL), [](NativeContext& context, Args) {
        const bool terminal =
            !context.determinism() && &context.out() == &std::cout && platform::isTerminal(platform::OutputStream::Out);
        return scalar(static_cast<ikibool_t>(terminal));
    });
    // T44b: the rest of the standard input, "" at its end.
    io.add("readAll", fn({}, STRING), [](NativeContext& context, Args) {
        auto* in = context.in();

        if (!in) {
            return context.makeString({});
        }

        context.out().flush();
        std::string text{std::istreambuf_iterator<char>(*in), std::istreambuf_iterator<char>()};

        if (text.size() > MAX_STRING_BYTES) {
            invalidArgument("io::readAll: the input is longer than " + std::to_string(MAX_STRING_BYTES) + " bytes");
        }

        return context.makeString(lossyUtf8(text));
    });

    // T93.
    for (const auto* name : {"readLine", "input", "readAll"}) {
        io.waits(name);
    }
}
