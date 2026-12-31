#pragma once

#include <ikizama/core/common/json.h>
#include <ikizama/core/common/source.h>
#include <ikizama/core/compiler/formatter.h>
#include <ikizama/core/compiler/semanticmodel.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// U35 (DU15): the core of the visual editor of the components (gui/docs/designer.md). The file `.ikui` is the only source:
// every operation of the editor (insert an object, move it, give a property its value, ...) becomes a change of its
// text, as small as it can be: what it does not touch keeps its comments and its layout, and what it writes is laid out
// by the formatter (formatMembers()) in the style and at the column of its place. Without a window: the objects are
// those of the semantic model (SemanticModel::components()), named by their path (TreeObject::path, the key of the
// origins of the items, componentObjectPaths()). The language server answers the requests of the editor with it
// (`ikui/designer/...`) and checks that what an operation makes compiles.

namespace ikizama::core::compiler::designer {

// Where an object goes: among the children written in an object (its objects, repeaters and conditions, in their order)
// at an index (none: after the last one), or before another object (also in a `for` or an `if`).
struct Place
{
    std::string parent;
    std::optional<std::size_t> index;
    std::string before;
};

struct Operation
{
    enum class Kind {
        // A new object of a class (`className`, with the `import` it needs), or the members written in `text` (what was
        // copied), at `place`.
        Insert,
        // The objects (and what is inside them).
        Remove,
        // The object to `place`: another parent, another order.
        Move,
        // `name: value;` in the object (a literal or an expression, as written): its value changed, or the property
        // given. With `target` the value names that object (`value` is then the member of it, `right`; empty: the object
        // itself), whose `id` is made when it has none (`parent` and `self` when it is one of them).
        SetProperty,
        RemoveProperty,
        // The `id` of the object: given, or renamed with every use of it; `name` empty: one made from its class.
        SetId,
        // The objects (siblings, one after another) in a new object of `className`.
        Wrap,
        // The object replaced by its children.
        Unwrap,
        // A copy of the object after it, its ids renamed.
        Duplicate,
        // U36: the handler `name` (`onClicked`) in the object, empty, with the parameters of its signal: `onOpened(times)
        // { }`.
        AddHandler
    };

    Kind kind = Kind::Insert;
    std::vector<std::string> objects;
    Place place;
    std::string className;
    // What the class needs (`controls`, `"card.ikui"`): written after the imports of the file when it has not it.
    std::string import;
    std::string text;
    std::string name;
    std::string value;
    std::string target;
    // U36, SetProperty: several values of the object in one change (`x`, `y` of a move), in place of `name` and `value`.
    std::vector<std::pair<std::string, std::string>> values;
};

struct Result
{
    // The whole new text; empty when the operation is refused, with the reason.
    std::optional<std::string> text;
    std::string error;
    // Where the object made, moved or changed starts in the new text (UTF-16 offset of its class name).
    std::optional<int32_t> object;
};

// Applies an operation to a file of components (UTF-8; the file fileId of the model, which was built from this text).
// errors: the syntax errors of the file, never inside what the operation changes or copies.
[[nodiscard]] Result apply(const std::string& source,
                           const SemanticModel& model,
                           int32_t fileId,
                           const Operation& operation,
                           const FormatOptions& format,
                           const std::vector<::ikizama::core::common::Span>& errors = {});

// An operation as the requests write it (gui/docs/designer.md): `{"kind": "insert", "place": {"parent": ...}, ...}`.
[[nodiscard]] std::optional<Operation> readOperation(const ::ikizama::core::common::json::Value& value,
                                                     std::string& error);

// A change of lines: the lines [first, last) of the old text become text (whole lines with their line breaks).
struct LineEdit
{
    std::size_t first = 0;
    std::size_t last = 0;
    std::string text;
};

// The changes from one text to the other, through the longest common subsequence of their lines (also the formatter of
// the language server).
[[nodiscard]] std::vector<LineEdit> lineEdits(const std::string& before, const std::string& after);

// The object of the tree whose class name starts at the offset (Result::object), nullptr when none.
[[nodiscard]] const SemanticModel::TreeObject* objectAt(const SemanticModel& model, int32_t fileId, int32_t offset);
// The object with the path, nullptr when none (and its component).
[[nodiscard]] const SemanticModel::TreeObject* objectNamed(const SemanticModel& model,
                                                           int32_t fileId,
                                                           const std::string& path,
                                                           const SemanticModel::ComponentTree** component = nullptr);

} // namespace ikizama::core::compiler::designer
