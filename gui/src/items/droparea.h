#pragma once

// U26: the DropArea item (QML's): an invisible area that takes the drags whose data has one of its formats (the drags of
// the application and the files and texts of other applications), tells where they go and receives their drops. It
// takes no other input: the presses go through it.
#include "items/item.h"
#include "items/signal.h"

#include <string>
#include <vector>

namespace ikizama::gui {

class DropArea : public Item
{
public:
    DropArea();

    [[nodiscard]] std::string_view typeName() const override
    {
        return "DropArea";
    }

    // The formats it takes (MIME types; any name of the text is the text): a drag with one of them. Empty: any drag.
    [[nodiscard]] const std::vector<std::string>& keys() const
    {
        return m_keys;
    }
    void setKeys(std::vector<std::string> keys);
    // The actions it takes (all by default): a drag whose source allows none of them is refused.
    [[nodiscard]] DropActions acceptedActions() const
    {
        return m_acceptedActions;
    }
    void setAcceptedActions(DropActions actions);
    // It takes drags (true by default).
    [[nodiscard]] bool active() const
    {
        return acceptsDrops();
    }
    void setActive(bool active);

    // A drag that it takes is over it, and where (in its units), with the action it would do.
    [[nodiscard]] bool containsDrag() const
    {
        return m_containsDrag;
    }
    [[nodiscard]] Point dragPosition() const
    {
        return m_dragPosition;
    }
    [[nodiscard]] DropAction dragAction() const
    {
        return m_dragAction;
    }
    // The drag over it (nullptr when none): valid while containsDrag().
    [[nodiscard]] const DragInfo* drag() const
    {
        return m_drag;
    }
    // The drag would be taken: one of the keys, one of the actions.
    [[nodiscard]] bool takes(const DragInfo& drag) const;

    // The signals: the handlers may ignore the event (refused) or choose its action (DragEvent::accept()).
    Signal<DragEvent&> entered;
    Signal<DragEvent&> moved;
    Signal<> exited;
    Signal<DragEvent&> dropped;
    // containsDrag, the position or the action changed.
    Signal<> stateChanged;

    void describe(ItemDescription& description) const override;

protected:
    void dragEnter(DragEvent& event) override;
    void dragMove(DragEvent& event) override;
    void dragLeave() override;
    void dragDrop(DragEvent& event) override;

private:
    // The action of the event that it would take: the one asked if it is allowed and taken, else the first taken.
    void chooseAction(DragEvent& event) const;
    void setState(bool contains, Point position, DropAction action, const DragInfo* drag);
    void reportState();

    struct Reported
    {
        bool containsDrag = false;
        float x = 0;
        float y = 0;
        DropAction action = DropAction::None;
    } m_reported;

    std::vector<std::string> m_keys;
    DropActions m_acceptedActions = dropActions::All;
    bool m_containsDrag = false;
    Point m_dragPosition;
    DropAction m_dragAction = DropAction::None;
    const DragInfo* m_drag = nullptr;
};

// The properties of a DropArea for the reactive graph (the module ui).
struct DropAreaProperties : ItemProperties
{
    static constexpr PropertyKey keys{"keys"};
    static constexpr PropertyKey acceptedActions{"acceptedActions"};
    static constexpr PropertyKey active{"active"};
    static constexpr PropertyKey containsDrag{"containsDrag"};
    static constexpr PropertyKey dragX{"dragX"};
    static constexpr PropertyKey dragY{"dragY"};
    static constexpr PropertyKey dragAction{"dragAction"};
};

} // namespace ikizama::gui
