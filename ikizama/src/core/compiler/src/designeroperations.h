#pragma once

// The visual editor (designer.h): an operation on the objects of a component, made into the replacements of the text.
#include "designeredits.h"

#include <ikizama/core/compiler/designer.h>
#include <ikizama/core/compiler/formatter.h>
#include <ikizama/core/compiler/semanticmodel.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace ikizama::core::compiler::designer {

using Tree = SemanticModel::ComponentTree;
using Object = SemanticModel::TreeObject;
using Member = SemanticModel::TreeMember;
using MemberKind = Member::Kind;

// The order of the members of an object (gui/docs/ikui.md, "For the tools"): its declarations, its `id` and values,
// its states, its handlers, its children.
int groupOf(MemberKind kind);

constexpr int CHILDREN = 4;
constexpr int VALUES = 1;

bool isChild(MemberKind kind);

// Where the members of a list are: the body of an object, or a block of a repeater or of a condition in it.
struct Location;
struct Slot
{
    const std::vector<Member>* members = nullptr;
    // The object whose member it is (in Tree::objects).
    std::size_t owner = 0;
    // A block: the repeater or the condition, and where it is.
    const Member::Block* block = nullptr;
    std::shared_ptr<const Location> holder;
};
struct Location
{
    Slot slot;
    std::size_t position = 0;

    [[nodiscard]] const Member& member() const
    {
        return (*slot.members)[position];
    }
};

class Designer
{
public:
    Designer(const Source& source,
             const SemanticModel& model,
             int32_t fileId,
             const FormatOptions& format,
             const std::vector<Span>& errors);
    Result run(const Operation& operation);

private:
    const Source& m_source;
    const SemanticModel& m_model;
    int32_t m_fileId = 0;
    FormatOptions m_format;
    const std::vector<Span>& m_errors;
    Rewrite m_rewrite;
    const Tree* m_tree = nullptr;
    std::vector<Extent> m_copied;
    // The names given by this operation.
    std::set<std::string> m_given;
    // The object where a member is written while another goes (Move): its braces stay as they are.
    std::optional<std::size_t> m_filled;

    [[nodiscard]] std::size_t lineOf(int32_t offset) const;

    // --- The objects ---

    // The object with the path (and its tree, which every object of the operation shares).
    std::size_t object(const std::string& path);
    std::size_t single(const Operation& operation);
    [[nodiscard]] const Object& objectAt(std::size_t index) const;
    void notRoot(std::size_t index) const;
    // Whether inner is outer or inside it.
    [[nodiscard]] bool within(std::size_t inner, std::size_t outer) const;
    static std::optional<Location> find(const std::vector<Member>& list, const Slot& slot, std::size_t index);
    [[nodiscard]] Location locate(std::size_t index) const;
    [[nodiscard]] Slot bodyOf(std::size_t index) const;

    // Between the braces of the slot (a block without braces: its member).
    [[nodiscard]] Span inside(const Slot& slot) const;

    // Where the slot of the place is, and the position of the new member in it.
    Location place(const Place& place);

    // --- Text ---

    [[nodiscard]] Extent extent(const Member& member) const;
    [[nodiscard]] bool ownsLines(const Extent& extent) const;
    [[nodiscard]] UnicodeString spaces(int columns) const;
    UnicodeString copy(const Extent& extent);

    // The members laid out from a column by the formatter, the mark moved with its token.
    UnicodeString format(const UnicodeString& members, int column, std::optional<int32_t>& mark) const;
    static std::vector<int32_t> tokenStarts(const UnicodeString& text);

    // The column of the members of a slot: the one of a member that starts its line, else one level more than the line of
    // what has the braces.
    [[nodiscard]] int column(const Slot& slot) const;

    // Lays out again the smallest member around a change that has its lines, up to the body of the component.
    void reformat(const Location& location);
    void reformatAround(const Slot& slot);

    // A text written in a line with other things: a line break after its last comment `//`, and before its first comment
    // (which stays on its own line).
    [[nodiscard]] UnicodeString inlined(UnicodeString text, std::optional<int32_t>& mark) const;

    // Writes a member (its text as it is written, mark: where its object starts in it) at the place of a slot.
    void insertMember(const Location& location, UnicodeString member, int group, std::optional<int32_t> mark);
    void removeMember(const Location& location);

    // --- Names ---

    // The names that an `id` of the component cannot take.
    std::set<std::string> taken() const;
    std::string unique(std::string base);
    std::string madeName(std::size_t index);

    // The occurrences of the `id` of an object.
    std::vector<Span> uses(std::size_t index) const;

    // The text of an object with other names for the ids inside it.
    UnicodeString renamedCopy(std::size_t index, const Extent& at);

    // --- Operations ---

    void setId(std::size_t index, std::string name);

    // The name of an object for a value of another one.
    std::string nameFor(std::size_t target, std::size_t from);
    std::vector<std::pair<std::size_t, std::string>> m_pendingIds;

    void setProperty(const Operation& operation);
    // Several values: those given changed in place, the others written together after the values of the object.
    void setProperties(const Operation& operation);

    // U36: `onOpened(times) { }`, with the names of the parameters of the signal (none for a method of the host).
    void addHandler(const Operation& operation);
    void writePendingIds();
    static void checkPropertyName(const std::string& name);
    void removeProperty(const Operation& operation);
    void addImport(const std::string& import);

    // The members of a copy: other names for its ids that the component has already.
    UnicodeString pasted(const std::string& text, int& group);
    void insert(const Operation& operation);
    void remove(const Operation& operation);
    void move(const Operation& operation);
    void duplicate(const Operation& operation);
    void wrap(const Operation& operation);
    void unwrap(const Operation& operation);
};

} // namespace ikizama::core::compiler::designer
