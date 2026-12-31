// The `test` module of the standard library (T44f, docs/stdlib.md): what the tests use besides the built-in `assert`.
// The snapshots are kept by the test runner (`ikizama-dev test`, embed: Vm::runTests()), outside of the permissions of
// the program (T69): they belong to the test, not to the program. It needs no permission.

#include "support.h"

#include <ikizama/core/common/snapshots.h>
#include <ikizama/core/common/variant.h>

using namespace ikizama::core::common;
using namespace ikizama::core::stdlib::support;

namespace {

// E0527: a failed test, like a failed `assert`.
[[noreturn]] void fail(const std::string& message)
{
    throw NativeError("E0527", message);
}

// The lines of a text, each one indented and marked (`+ `), for the messages.
std::string indented(const std::string& text, const std::string& mark)
{
    std::string result;
    std::size_t start = 0;

    while (start < text.size()) {
        auto end = text.find('\n', start);

        if (end == std::string::npos) {
            end = text.size();
        }

        result += "\n" + mark + text.substr(start, end - start);
        start = end + 1;
    }

    return result;
}

} // namespace

void ikizama::core::stdlib::support::addTest(NativeRegistry& registry)
{
    auto& test = registry.module("test");

    // The text of a printable value compared with the snapshot saved under its name.
    const auto printable = Type::typeParameter("T", "T", TypeConstraint::Printable);
    test.add("snapshot",
             Type::genericFunction({printable}, {STRING, printable}, NONE),
             [](NativeContext& context, Args args) {
                 const auto name = asString(args[0]);

                 if (!isValidSnapshotName(name)) {
                     invalidArgument("test::snapshot: " + quote(name) +
                                     " is not a valid name of a snapshot: letters, digits, `_`, `-` and `.` (not "
                                     "first), at most 100 bytes");
                 }

                 auto* snapshots = context.snapshots();

                 if (!snapshots) {
                     throw NativeError("E0528",
                                       "test::snapshot works only in the tests run by the test runner (`ikizama-dev "
                                       "test`): there is nowhere to keep the snapshot `" +
                                           name + "`");
                 }

                 const auto text = context.printableValue(args[1]).toString();
                 const auto comparison = snapshots->compare(name, text);
                 using Kind = Snapshots::Comparison::Kind;

                 switch (comparison.kind) {
                     case Kind::Matched:
                     case Kind::Written:
                         break;
                     case Kind::Missing:
                         fail("the snapshot `" + name + "` is new (" + comparison.where +
                              "): check the value, then write it with `" + snapshots->updateCommand() + "`" +
                              indented(text, "  + "));
                     case Kind::Different:
                         fail("the snapshot `" + name + "` differs from " + comparison.where + " (- saved, + now)" +
                              indented(lineDifference(comparison.saved, text), "  "));
                     case Kind::Repeated:
                         throw NativeError("E0528",
                                           "the snapshot `" + name +
                                               "` is compared twice in this run: give each snapshot its own name");
                 }

                 return none();
             });
    test.parameters("snapshot", {"name", "value"});
    test.document("snapshot",
                  "Compares the text of `value` (as `io::println` writes it) with the snapshot saved under `name` next "
                  "to the test file (`<file>.snapshots/<name>.txt`): a new or different text fails the test (E0527, "
                  "with the difference), until `ikizama-dev test --bless` writes it. Only in the tests run by the "
                  "test runner (E0528 otherwise).");

    // Fails the test with a message, like a failed `assert`.
    test.add("fail", fn({STRING}, NONE), [](NativeContext&, Args args) -> Constant { fail(asString(args[0])); });
    test.parameters("fail", {"message"});
    test.document("fail", "Fails the test with this message (the runtime error E0527, like a failed `assert`).");
}
