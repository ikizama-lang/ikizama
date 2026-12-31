#pragma once

// T44f: the snapshots of the tests. `test::snapshot(name, value)` compares the text of a value with the one saved under
// its name; the test runner keeps them (in files next to the test, embed: Vm::runTests()) and gives them to the VM
// (VirtualMachine::setSnapshots(), NativeContext::snapshots()). Without them a snapshot is a runtime error (E0528).

#include <string>

namespace ikizama {
namespace core {
namespace common {

class Snapshots
{
public:
    virtual ~Snapshots() = default;

    struct Comparison
    {
        enum class Kind {
            // The same text as the saved one.
            Matched,
            // Saved, the runner rewriting the snapshots (`--bless`): new or different.
            Written,
            // None saved under the name.
            Missing,
            // Saved with another text (saved).
            Different,
            // Already compared during this run: two snapshots with the same name.
            Repeated
        };
        Kind kind = Kind::Matched;
        // Different: the saved text.
        std::string saved;
        // Where the snapshot is kept, for the messages (`report.snapshots/total.txt`).
        std::string where;
    };

    // Compares the text of a value with the snapshot of this name (a valid name: isValidSnapshotName()).
    [[nodiscard]] virtual Comparison compare(const std::string& name, const std::string& text) = 0;

    // U12: how the user writes the snapshots that are new or different, for the messages: the command of the runner.
    [[nodiscard]] virtual std::string updateCommand() const
    {
        return "ikizama-dev test --bless";
    }
};

// A name that can be the name of a file everywhere: letters, digits, `_`, `-` and `.`, not first, at most 100 bytes.
[[nodiscard]] bool isValidSnapshotName(const std::string& name);

// The difference of two texts line by line, for the messages: the lines removed (`- `) and added (`+ `) with two lines
// of context around (`  `), `...` for the lines left out between them. Empty when the texts are equal.
[[nodiscard]] std::string lineDifference(const std::string& expected, const std::string& actual);

} // namespace common
} // namespace core
} // namespace ikizama
