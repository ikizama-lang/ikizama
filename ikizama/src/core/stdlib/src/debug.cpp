// The `debug` module of the standard library (T44h, docs/stdlib.md): what a program is doing, for who looks for a
// mistake. It needs no permission.

#include "support.h"

using namespace ikizama::core::common;
using namespace ikizama::core::stdlib::support;

void ikizama::core::stdlib::support::addDebug(NativeRegistry& registry)
{
    auto& debug = registry.module("debug");

    // Any value, also of the types that cannot be printed.
    const auto any = Type::typeParameter("T", "T");
    debug.add("inspect", Type::genericFunction({any}, {any}, STRING), [](NativeContext& context, Args args) {
        return context.makeString(context.inspect(args[0]));
    });
    debug.parameters("inspect", {"value"});
    debug.document("inspect",
                   "The text of any value: a string as a literal, a container with its elements, an instance by its "
                   "`toString` when its class is `printable`, else by its fields (also the private ones), `...` for a "
                   "value inside itself.");

    debug.add(
        "trace", fn({}, STRING), [](NativeContext& context, Args) { return context.makeString(context.stackTrace()); });
    debug.document(
        "trace",
        "The functions being called, a line for each one (`f (main.iki:3)`), innermost first: the text of the "
        "field `trace` of an `error` made here.");
}
