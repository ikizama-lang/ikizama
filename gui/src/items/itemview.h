#pragma once

// U23: the views of rows (docs/lists.md): a ListView (rows of any height, one under the other) and a GridView (cells of one
// size) over a model of any length; the TableView is in items/tableview.h. A view is a Flickable that makes only the rows
// in sight and a few around them: a row that leaves is given to the element that comes in (RowFactory::update()), so that
// scrolling makes nothing. What the rows show is made by the factory (the module ui: the objects of a `for` in a
// component); the view places them, selects them, moves among them with the keyboard and animates what a change of the
// model adds, removes and moves.
//
// U23b: over a model that is a tree (ItemModel::levels()) a TreeView (and a TableView, in its first column) indents the rows by
// their depth, with an arrow of the view before those that open, and Left and Right close and open them.
//
// The items of the content written before the rows (the header of the list) and after them (its footer) scroll with them:
// the marker, a silent item of the content, says where the rows are among them.
#include "items/flickable.h"
#include "items/indexranges.h"
#include "items/itemmodel.h"
#include "items/rowheights.h"
#include "reactive/easing.h"
#include "render/color.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ikizama::gui {

class ItemView;
class RowArrow;

enum class SelectionMode : std::uint8_t {
    // The rows are only shown: the arrow keys scroll.
    None,
    // The current row is the one selected.
    Single,
    // Any rows: with the pointer Ctrl adds and Shift extends, with the keyboard Shift extends and Ctrl moves without
    // selecting (as the lists of the desktops).
    Multiple,
};

// Where ItemView::scrollToIndex() brings a row.
enum class RowPosition : std::uint8_t {
    // Into sight, with the least movement.
    Visible,
    Start,
    Center,
    End,
};

// A row of a view (a cell of a grid): what the factory made for an element, with the background of its state. A row not in
// use has no index: it is hidden and the tools do not see it.
class ViewRow final : public Item
{
public:
    // What the factory keeps with the row.
    struct Data
    {
        virtual ~Data() = default;
    };

    explicit ViewRow(ItemView& view);
    ~ViewRow() override;

    [[nodiscard]] std::string_view typeName() const override;
    // The view, nullptr once it is gone.
    [[nodiscard]] ItemView* view() const
    {
        return m_view;
    }
    [[nodiscard]] std::size_t index() const
    {
        return m_index;
    }
    [[nodiscard]] bool isSelected() const
    {
        return m_selected;
    }
    [[nodiscard]] bool isCurrent() const
    {
        return m_current;
    }
    // Its element has another value (ModelChange::Kind::Updated), told to the factory: also the same object, changed inside.
    [[nodiscard]] bool isTouched() const
    {
        return m_touched;
    }
    std::unique_ptr<Data> data;

    [[nodiscard]] bool positionsChildren() const override
    {
        return true;
    }
    [[nodiscard]] bool isSilent() const override
    {
        return m_index == NoIndex;
    }
    void describe(ItemDescription& description) const override;
    // U28: an item of a list or of a tree, a row of a table: its place, its level, selected, open.
    void accessible(AccessibleInfo& info) const override;

protected:
    void paint(RenderList& list) const override;
    void arrange() override;
    void geometryChanged() override
    {
        requestArrange();
    }
    void childChanged(Item& child, ChildChange change) override;
    void hoverChanged() override
    {
        update();
    }

private:
    friend class ItemView;
    friend class ListView;

    ItemView* m_view;
    std::size_t m_index = NoIndex;
    // The element or the index is another one: the factory is told at the next populate().
    bool m_stale = false;
    bool m_touched = false;
    // Its content was laid out in the width of the row, for the element it shows.
    bool m_measured = false;
    // It was placed at least once since it shows its element.
    bool m_placed = false;
    bool m_selected = false;
    bool m_current = false;
    // The factory made its items.
    bool m_made = false;
    // U26: how far it is moved (down) to make room for a row being dragged, and where it is going.
    float m_shift = 0;
    float m_shiftTarget = 0;
    // Its place in the content, and the one it comes from while a change of the model is animated.
    struct Place
    {
        double top = 0;
        float left = 0;
    };
    Place m_place;
    std::optional<Place> m_from;
    // Its opacity when that animation started, while it comes or goes.
    std::optional<float> m_fades;
    // When its element went: it goes in its own time, whatever changes come after.
    double m_left = 0;
    // Lists with sections: the one of its element, which starts with it.
    std::string m_section;
    bool m_sectionKnown = false;
    bool m_startsSection = false;
    // U23b: its place in a tree, and the arrow that opens it (made for the first element that has some inside).
    struct Level
    {
        std::size_t depth = 0;
        bool opens = false;
        bool expanded = false;

        friend bool operator==(const Level&, const Level&) = default;
    };
    std::optional<Level> m_level;
    std::shared_ptr<RowArrow> m_arrow;
};

// Makes what the rows show. Called between two rounds of the layout (Item::populate()): it may run code of the program.
class RowFactory
{
public:
    virtual ~RowFactory() = default;

    // The items of the row for its element (row.index()), added to the row.
    virtual void make(ViewRow& row) = 0;
    // The row shows another element, or its element has another index or another value.
    virtual void update(ViewRow& row) = 0;
    // The row goes for good.
    virtual void release(ViewRow& /*row*/)
    {
    }
    // The section of an element (its rows are together in the model), and the item that is its title; nullptr: none.
    virtual std::string section(std::size_t /*index*/)
    {
        return {};
    }
    virtual std::shared_ptr<Item> makeSectionHeader(const std::string& /*section*/)
    {
        return nullptr;
    }
};

class ItemView : public Flickable
{
public:
    ItemView();
    ~ItemView() override;

    // The rows: what there is to show and who makes it. The rows go where the marker is, after the items the content has
    // now when it is not in it. Another call takes the place of the first one; nullptr for no rows.
    void setRows(std::shared_ptr<ItemModel> model, std::unique_ptr<RowFactory> factory);
    [[nodiscard]] ItemModel* model() const
    {
        return m_model.get();
    }
    [[nodiscard]] std::size_t count() const
    {
        return m_count;
    }
    // The silent item that says where the rows are among the items of the content: added to it by the first setRows(), or
    // before by the caller.
    [[nodiscard]] std::shared_ptr<Item> marker() const
    {
        return m_marker;
    }
    // An item of the content that stays at the top of the view, over the rows, which start under it (the header of a table);
    // it scrolls sideways with them. nullptr: none.
    [[nodiscard]] std::shared_ptr<Item> header() const
    {
        return m_header.lock();
    }
    void setHeader(const std::shared_ptr<Item>& header);
    // The model is the same, everything it has is made again (the functions of the sections are others).
    void refresh();

    // The selection.

    [[nodiscard]] SelectionMode selectionMode() const
    {
        return m_selectionMode;
    }
    void setSelectionMode(SelectionMode mode);
    // The row that the keyboard is on (NoIndex: none), which may be past the end while the model is empty.
    [[nodiscard]] std::size_t currentIndex() const
    {
        return m_current;
    }
    // Brought into sight; with SelectionMode::Single it is the one selected.
    void setCurrentIndex(std::size_t index);
    [[nodiscard]] const IndexRanges& selection() const
    {
        return m_selection;
    }
    [[nodiscard]] bool isSelected(std::size_t index) const
    {
        return m_selection.contains(index);
    }
    void select(std::size_t begin, std::size_t end);
    void deselect(std::size_t begin, std::size_t end);
    void selectAll();
    void clearSelection();
    // A click activates the row (a menu, a list of links), instead of a double click.
    [[nodiscard]] bool activatesOnClick() const
    {
        return m_activatesOnClick;
    }
    void setActivatesOnClick(bool activates);

    // The rows in sight and out of it.

    void scrollToIndex(std::size_t index, RowPosition position = RowPosition::Visible, bool animated = true);
    // The row at a point of the view, NoIndex when none.
    [[nodiscard]] std::size_t indexAt(Point point) const;
    // The rows made, those in sight and around them (tests, tools).
    [[nodiscard]] const std::vector<std::shared_ptr<ViewRow>>& rows() const
    {
        return m_rows;
    }
    [[nodiscard]] ViewRow* rowOf(std::size_t index) const;
    // The rows waiting to be used again.
    [[nodiscard]] std::size_t pooledRows() const
    {
        return m_pool.size();
    }
    // The first and one past the last row in sight, even in part.
    [[nodiscard]] IndexRange visibleRange() const;

    // A row that goes out of sight is given to the element that comes in; else it is made again each time.
    [[nodiscard]] bool reusesRows() const
    {
        return m_reuses;
    }
    void setReusesRows(bool reuses);
    // How far out of the view the rows are made (logical units).
    [[nodiscard]] float cacheMargin() const
    {
        return m_cacheMargin;
    }
    void setCacheMargin(float margin);
    [[nodiscard]] float spacing() const
    {
        return m_spacing;
    }
    void setSpacing(float spacing);
    // The room beside the rows, at their end (the right; the left, right to left), for the scroll bar over the view.
    [[nodiscard]] float gutter() const
    {
        return m_gutter;
    }
    void setGutter(float gutter);
    // A view at its end stays there when rows are added (a log, a chat).
    [[nodiscard]] bool followsEnd() const
    {
        return m_followsEnd;
    }
    void setFollowsEnd(bool follows);
    // How the rows that a change of the model moves go to their places, and those it adds or removes come and go (0
    // seconds: at once).
    struct ChangeMotion
    {
        double seconds = 0;
        Easing easing{Ease::CubicOut};

        friend bool operator==(const ChangeMotion&, const ChangeMotion&) = default;
    };
    [[nodiscard]] const ChangeMotion& changeMotion() const
    {
        return m_motion;
    }
    void setChangeMotion(const ChangeMotion& motion);

    // The background of the rows, by their state.
    [[nodiscard]] const Color& selectionColor() const
    {
        return m_selectionColor;
    }
    void setSelectionColor(const Color& color);
    [[nodiscard]] const Color& hoverColor() const
    {
        return m_hoverColor;
    }
    void setHoverColor(const Color& color);
    // Of the rows of odd index.
    [[nodiscard]] const Color& alternateColor() const
    {
        return m_alternateColor;
    }
    void setAlternateColor(const Color& color);
    // The outline of the current row while the keyboard is on the view.
    [[nodiscard]] const Color& focusColor() const
    {
        return m_focusColor;
    }
    void setFocusColor(const Color& color);
    [[nodiscard]] float rowRadius() const
    {
        return m_rowRadius;
    }
    void setRowRadius(float radius);

    // currentIndex() changed; the selection did.
    Signal<> currentChanged;
    Signal<> selectionChanged;
    // A row was chosen: a double click (a click: activatesOnClick()), Return.
    Signal<std::size_t> activated;
    // count() changed.
    Signal<> countChanged;

    // U26: the user drags the rows to other places with the mouse (a press on a row that moves past the threshold): a copy
    // of the row follows the pointer, the others make room, and at the release the model moves the element if it can
    // (ItemModel::moveElement(): a ui::ListModel), then reordered(from, to). A row dragged out of the view goes to the
    // views and the drop areas that take the format formats::Row (its source is what the row holds); rowDragFinished()
    // tells what they did.
    [[nodiscard]] bool reorderable() const
    {
        return m_reorderable;
    }

    void setReorderable(bool reorderable);

    // The formats of the drags of others that it takes between its rows (dropped()); empty: none.
    [[nodiscard]] const std::vector<std::string>& dropKeys() const
    {
        return m_dropKeys;
    }

    void setDropKeys(std::vector<std::string> keys);

    // Where a drop would go now: before the row at the index (count(): after the last), NoIndex when nothing is over it.
    [[nodiscard]] std::size_t dropIndex() const
    {
        return m_dropIndex;
    }

    // The row being dragged, NoIndex when none.
    [[nodiscard]] std::size_t draggedIndex() const
    {
        return m_draggedRow;
    }

    Signal<std::size_t, std::size_t> reordered;
    Signal<DragEvent&, std::size_t> dropped;
    Signal<std::size_t, DropAction> rowDragFinished;
    // dropIndex() or draggedIndex() changed.
    Signal<> dragStateChanged;

    void describe(ItemDescription& description) const override;
    // U28: a list (a tree when it shows levels), with its count; the role of its rows.
    void accessible(AccessibleInfo& info) const override;
    [[nodiscard]] virtual AccessibleRole rowRole() const
    {
        return AccessibleRole::ListItem;
    }
    // U28: what the view adds to the node of a row (a tree: its place among its siblings).
    virtual void accessibleRow(std::size_t /*index*/, AccessibleInfo& /*info*/) const
    {
    }

    // The type of the rows in the textual tree.
    [[nodiscard]] virtual std::string_view rowTypeName() const = 0;

protected:
    friend class ViewRow;

    // What a kind of view knows of the places of its rows, in the units of the rows (0 at the first one).

    [[nodiscard]] virtual double rowsHeight() const = 0;
    [[nodiscard]] virtual double rowTop(std::size_t index) const = 0;
    [[nodiscard]] virtual double rowHeight(std::size_t index) const = 0;
    // The rows that the stretch touches.
    [[nodiscard]] virtual IndexRange rowsIn(double from, double to) const = 0;
    // The rows changed; or everything about them (their width, the spacing).
    virtual void rowsChanged(const ModelChange& change) = 0;
    // The rows made may have been laid out: their heights are known.
    virtual void measureRows()
    {
    }
    // Gives its size to a row; returns its x in the content.
    virtual float sizeRow(ViewRow& row) = 0;
    // The room at the top of a row for what is above it (the title of its section), part of its height.
    [[nodiscard]] virtual float rowInset(std::size_t /*index*/) const
    {
        return 0;
    }
    // Lays out the content of a row in its size, and gives the row its implicit size.
    virtual void arrangeRow(ViewRow& row);
    static void setRowHeight(ViewRow& row, float height)
    {
        row.setImplicitSize(0, height);
    }
    // The width of the content (at least the one of the view).
    [[nodiscard]] virtual float rowsWidth() const
    {
        return std::max(width() - m_gutter, 0.0f);
    }
    // About how high a row is, before it is known.
    [[nodiscard]] virtual float estimatedHeight() const = 0;
    // The row that a key moves to from another one (the same one: none).
    [[nodiscard]] virtual std::size_t rowAfterKey(Key key, std::size_t from) const;
    // The room at the top of the view that something of the view covers (the header, the title of a section).
    [[nodiscard]] virtual float coveredTop() const
    {
        return headerHeight();
    }
    [[nodiscard]] float headerHeight() const;
    // U23b: the room before what a row holds for its depth in a tree and its arrow (0 when the model is not one), and the
    // arrow, which is not a part of what it holds.
    [[nodiscard]] virtual float levelInset(const ViewRow& /*row*/) const
    {
        return 0;
    }
    [[nodiscard]] static bool isArrow(const ViewRow& row, const Item& child);
    // Once the rows are in their places: the titles of the sections.
    virtual void rowsPlaced()
    {
    }
    // Between two rounds of the layout, once the rows there have to be are made.
    virtual void rowsMade()
    {
    }

    void arrange() override;
    void populate() override;
    void geometryChanged() override;
    void sceneChanged() override;
    void contentChildChanged(Item& child, ChildChange change) override;
    void contentPositionChanged() override;
    void contentClicked(const PointerEvent& event) override;
    void pointerPressed(PointerEvent& event) override;
    void pointerMoved(PointerEvent& event) override;
    void pointerReleased(PointerEvent& event) override;
    void pointerCancelled() override;
    bool filterChildPointerEvent(Item& target, PointerInput::Kind kind, PointerEvent& event) override;
    void dragEnter(DragEvent& event) override;
    void dragMove(DragEvent& event) override;
    void dragLeave() override;
    void dragDrop(DragEvent& event) override;
    void wheel(WheelEvent& event) override;
    void keyPressed(KeyEvent& event) override;
    void focusChanged(FocusReason reason) override;
    void animate(double seconds) override;

    // Everything about the places of the rows is another one: they are measured and placed again.
    void relayoutRows();
    void repaintRows();
    [[nodiscard]] RowFactory* factory() const
    {
        return m_factory.get();
    }
    // Where the rows start in the content (after the items before them), and where they are in the view.
    [[nodiscard]] double rowsTop() const
    {
        return m_rowsTop;
    }
    // Places something of the content that is not a row at a height of the rows.
    void placeAt(Item& item, double top) const;
    // Where a row is now, on its way too.
    [[nodiscard]] ViewRow::Place shownPlace(const ViewRow& row) const;
    // The part of the animation of the last change done, 1 when none runs.
    [[nodiscard]] float changeProgress() const;
    // An item of the content that the view made (a row, the title of a section), not one of the program.
    [[nodiscard]] virtual bool isOwnItem(const Item& item) const;
    [[nodiscard]] static bool isMeasured(const ViewRow& row)
    {
        return row.m_measured && !row.m_stale;
    }
    // The rows are laid out again in their new width.
    void forgetMeasures();
    // The current row moved by the user (the keyboard, a click), with the selection that follows.
    void moveCurrent(std::size_t index, bool extend, bool keep);
    // The section of a row, kept by it until the model changes.
    [[nodiscard]] const std::string& sectionOf(ViewRow& row);
    void forgetSections();
    static void setStartsSection(ViewRow& row, bool starts)
    {
        row.m_startsSection = starts;
    }
    [[nodiscard]] static bool startsSection(const ViewRow& row)
    {
        return row.m_startsSection;
    }

private:
    struct ScrollTarget
    {
        std::size_t index;
        RowPosition position;
        bool animated;
        bool started = false;
    };

    void modelChanged(const ModelChange& change);
    // The rows to make: those in the view and in the margin around it.
    [[nodiscard]] IndexRange neededRange() const;
    [[nodiscard]] bool needsRows() const;
    // The rows there have to be are made and measured.
    [[nodiscard]] bool isSettled() const;
    [[nodiscard]] bool isPinned(const ViewRow& row) const;
    void releaseRow(const std::shared_ptr<ViewRow>& row);
    void orderRows();
    // The items of the program around the rows: their widths, their heights before and after; then their places.
    void measureStatics(double& before, double& after);
    void placeStatics(double after);
    void showRow(ViewRow& row, float progress);
    void hideRow(ViewRow& row);
    void placeRows();
    void updateAnchor();
    void followTarget();
    [[nodiscard]] double targetPosition(const ScrollTarget& target) const;
    void moveItself(double y);
    void updateRowState(ViewRow& row);
    void updateRowStates();
    void updateFocusFrame();
    void changeCurrent(std::size_t index);
    void changeSelection(IndexRanges selection);
    // U26: the rows are one under the other: the others make room for a row being dragged (else a mark shows the place).
    [[nodiscard]] virtual bool stacksRows() const
    {
        return false;
    }

    // The change being told is animated: what the rows show now is where they start from.
    bool startChange();
    void endChange();
    [[nodiscard]] bool commandPressed(Modifiers modifiers) const;

    std::shared_ptr<ItemModel> m_model;
    Signal<const ModelChange&>::Connection m_connection = 0;
    std::unique_ptr<RowFactory> m_factory;
    std::shared_ptr<Item> m_marker;
    std::weak_ptr<Item> m_header;
    // The outline of the view while the keyboard is on it and no row shows it.
    std::shared_ptr<Item> m_focusFrame;
    std::size_t m_count = 0;

    // By index.
    std::vector<std::shared_ptr<ViewRow>> m_rows;
    std::vector<std::shared_ptr<ViewRow>> m_pool;
    // Those that show an element that went, while they fade.
    std::vector<std::shared_ptr<ViewRow>> m_leaving;
    bool m_populating = false;

    double m_rowsTop = 0;
    // The row that stays where it is when what is above it changes: the first in sight, and where it was in the content.
    std::size_t m_anchor = NoIndex;
    double m_anchorTop = 0;
    // The view is at its end; it moves by itself (not the user nor the program).
    bool m_atEnd = true;
    bool m_movesItself = false;
    bool m_followScroll = false;
    std::optional<ScrollTarget> m_target;

    SelectionMode m_selectionMode = SelectionMode::Single;
    std::size_t m_current = NoIndex;
    IndexRanges m_selection;
    // Where a selection with Shift starts.
    std::size_t m_selectionStart = NoIndex;
    bool m_activatesOnClick = false;
    bool m_pressedHere = false;

    bool m_reuses = true;
    bool m_followsEnd = false;
    float m_cacheMargin = 80;
    float m_spacing = 0;
    float m_gutter = 0;

    ChangeMotion m_motion;
    // The animation of a change: when it started (nullopt: none runs), the rows that the changes of this frame added, how
    // far those after them were moved.
    std::optional<double> m_changeStart;
    bool m_changing = false;
    // The rows are where the change puts them: the next frame is after it.
    bool m_changePlaced = false;
    IndexRanges m_added;
    std::size_t m_slideFrom = NoIndex;
    double m_slide = 0;

    Color m_selectionColor{0, 0, 0, 0.12f};
    Color m_hoverColor{0, 0, 0, 0};
    Color m_alternateColor{0, 0, 0, 0};
    Color m_focusColor{0, 0, 0, 0.6f};
    float m_rowRadius = 0;

    // U26: drag and drop of the rows.
    bool m_reorderable = false;
    std::vector<std::string> m_dropKeys;
    // The drag of the rows, the row pressed that may start one and where, the row being dragged, where a drop would go.
    std::shared_ptr<Drag> m_rowDrag;
    std::size_t m_pressedRow = NoIndex;
    Point m_pressScene;
    std::size_t m_draggedRow = NoIndex;
    std::size_t m_dropIndex = NoIndex;
    // The drop was taken by this view.
    bool m_droppedHere = false;
    // The view moves the element itself: the change is not a reason to stop the drag.
    bool m_applyingMove = false;
    // The rows move to their shifts (the time of the last step).
    std::optional<double> m_shiftTime;
    // Where a drop goes, in the views whose rows do not stack.
    std::shared_ptr<Item> m_dropMark;

private:
    // The press of the pointer on a row moved: the drag of the row starts.
    bool startRowDrag(const PointerEvent& event);
    void rowDragFinishedAt(DropAction action);
    // Where a drop at the point (units of the view) goes, among the rows: own, a row of the view takes the place of the
    // row under the point; else before or after it by the half it is in.
    [[nodiscard]] std::size_t dropIndexAt(Point point, bool own) const;
    void setDropIndex(std::size_t index);
    void updateShifts();
    [[nodiscard]] bool takesDrag(const DragEvent& event) const;
    [[nodiscard]] bool ownDrag(const DragEvent& event) const;
    void updateDropMark();
};

// The rows one under the other, each as high as what it holds, as wide as the view.
class ListView : public ItemView
{
public:
    // The room of the arrow of a row that opens (a target large enough for a finger).
    static constexpr float ArrowWidth = 24;

    ListView();

    [[nodiscard]] std::string_view typeName() const override
    {
        return "ListView";
    }
    [[nodiscard]] std::string_view rowTypeName() const override
    {
        return "ListRow";
    }
    // U28: a tree when it shows the levels of its model; its rows are placed among their siblings.
    void accessible(AccessibleInfo& info) const override;
    void accessibleRow(std::size_t index, AccessibleInfo& info) const override;

    // The height that a row not made yet is taken for, before any is measured (then their average).
    [[nodiscard]] float estimatedRowHeight() const
    {
        return m_estimatedRowHeight;
    }
    void setEstimatedRowHeight(float height);
    // The elements have sections (RowFactory::section()): their titles go above their first row, and the one of the rows
    // at the top of the view stays there.
    [[nodiscard]] bool hasSections() const
    {
        return m_sections;
    }
    void setSections(bool sections);
    // The title that is at the top of the view while its first row is not in sight (tests).
    [[nodiscard]] Item* stickyHeader() const;

    // U23b: a view that shows the levels of a tree (TreeView, TableView): how far a level is from the one it is in, and the
    // color of the arrows.
    [[nodiscard]] float indentation() const
    {
        return m_indentation;
    }
    void setIndentation(float indentation);
    [[nodiscard]] const Color& arrowColor() const
    {
        return m_arrowColor;
    }
    void setArrowColor(const Color& color);
    // Opens or closes a row of a tree, as its arrow does.
    void toggleRow(std::size_t index);

protected:
    // U26.
    [[nodiscard]] bool stacksRows() const override
    {
        return true;
    }

    [[nodiscard]] double rowsHeight() const override;
    [[nodiscard]] double rowTop(std::size_t index) const override;
    [[nodiscard]] double rowHeight(std::size_t index) const override;
    [[nodiscard]] IndexRange rowsIn(double from, double to) const override;
    void rowsChanged(const ModelChange& change) override;
    void measureRows() override;
    float sizeRow(ViewRow& row) override;
    void arrangeRow(ViewRow& row) override;
    [[nodiscard]] float rowInset(std::size_t index) const override;
    [[nodiscard]] bool isOwnItem(const Item& item) const override;
    void rowsMade() override;
    void rowsPlaced() override;
    [[nodiscard]] float coveredTop() const override;
    [[nodiscard]] float estimatedHeight() const override
    {
        return m_estimatedRowHeight;
    }
    void keyPressed(KeyEvent& event) override;
    [[nodiscard]] float levelInset(const ViewRow& row) const override;
    // The kind of view shows them, when its model has some.
    void showLevels()
    {
        m_showsLevels = true;
    }
    // Puts the arrow of a row in its room.
    void placeArrow(ViewRow& row) const;
    // The levels of the model shown, nullptr when there are none.
    [[nodiscard]] TreeLevels* levels() const;
    // Where the arrow of a row starts (its room is before it, right to left), from the start of the row.
    [[nodiscard]] virtual float levelStart() const
    {
        return 0;
    }

private:
    class SectionHeader;
    struct Section
    {
        std::shared_ptr<SectionHeader> header;
        // The row it is above, NoIndex: the one of the rows at the top of the view, whose first row is not made.
        std::size_t row = NoIndex;
    };

    void updateLevels();
    // The row at the top of the view, NoIndex when it is not made.
    [[nodiscard]] std::size_t topRow() const;
    // The title of the section of that row, nullptr when it has to be made.
    [[nodiscard]] const Section* topSection() const;

    RowHeights m_heights;
    float m_estimatedRowHeight = 24;
    float m_measuredWidth = -1;
    bool m_sections = false;
    std::vector<Section> m_headers;
    bool m_showsLevels = false;
    float m_indentation = 16;
    Color m_arrowColor{0, 0, 0, 0.6f};
};

// U23b: a list of the rows of a tree (docs/lists.md, "Trees").
class TreeView final : public ListView
{
public:
    TreeView()
    {
        showLevels();
    }

    [[nodiscard]] std::string_view typeName() const override
    {
        return "TreeView";
    }
    [[nodiscard]] std::string_view rowTypeName() const override
    {
        return "TreeRow";
    }
};

// The rows are cells of one size, in lines as wide as the view.
class GridView final : public ItemView
{
public:
    GridView();

    [[nodiscard]] std::string_view typeName() const override
    {
        return "GridView";
    }
    [[nodiscard]] std::string_view rowTypeName() const override
    {
        return "GridCell";
    }

    [[nodiscard]] float cellWidth() const
    {
        return m_cellWidth;
    }
    void setCellWidth(float width);
    [[nodiscard]] float cellHeight() const
    {
        return m_cellHeight;
    }
    void setCellHeight(float height);
    // The cells grow to fill the lines (never narrower than cellWidth()).
    [[nodiscard]] bool fillsWidth() const
    {
        return m_fillsWidth;
    }
    void setFillsWidth(bool fills);
    // The cells of a line, in the width the view has.
    [[nodiscard]] std::size_t columns() const;

protected:
    [[nodiscard]] double rowsHeight() const override;
    [[nodiscard]] double rowTop(std::size_t index) const override;
    [[nodiscard]] double rowHeight(std::size_t index) const override;
    [[nodiscard]] IndexRange rowsIn(double from, double to) const override;
    void rowsChanged(const ModelChange& change) override;
    float sizeRow(ViewRow& row) override;
    void arrangeRow(ViewRow& row) override;
    [[nodiscard]] std::size_t rowAfterKey(Key key, std::size_t from) const override;
    // The line is what counts: its cells are made together.
    [[nodiscard]] float estimatedHeight() const override
    {
        return m_cellHeight / float(columns());
    }

private:
    float m_cellWidth = 120;
    float m_cellHeight = 120;
    bool m_fillsWidth = false;
};

// U14: the properties of the views for the reactive graph, by their keys.
struct ItemViewProperties : FlickableProperties
{
    static constexpr PropertyKey count{"count"};
    static constexpr PropertyKey currentIndex{"currentIndex"};
    static constexpr PropertyKey selection{"selection"};
    static constexpr PropertyKey selectionMode{"selectionMode"};
    static constexpr PropertyKey activateOnClick{"activateOnClick"};
    static constexpr PropertyKey reuseItems{"reuseItems"};
    static constexpr PropertyKey cacheMargin{"cacheMargin"};
    static constexpr PropertyKey spacing{"spacing"};
    static constexpr PropertyKey gutter{"gutter"};
    static constexpr PropertyKey followEnd{"followEnd"};
    static constexpr PropertyKey changeMotion{"changeMotion"};
    static constexpr PropertyKey selectionColor{"selectionColor"};
    static constexpr PropertyKey hoverColor{"hoverColor"};
    static constexpr PropertyKey alternateColor{"alternateColor"};
    static constexpr PropertyKey focusColor{"focusColor"};
    static constexpr PropertyKey rowRadius{"rowRadius"};
    static constexpr PropertyKey header{"header"};
    // U26.
    static constexpr PropertyKey reorderable{"reorderable"};
    static constexpr PropertyKey dropKeys{"dropKeys"};
    static constexpr PropertyKey dropIndex{"dropIndex"};
    static constexpr PropertyKey draggedIndex{"draggedIndex"};
};

struct ListViewProperties : ItemViewProperties
{
    static constexpr PropertyKey estimatedRowHeight{"estimatedRowHeight"};
    static constexpr PropertyKey section{"section"};
    static constexpr PropertyKey sectionHeader{"sectionHeader"};
    static constexpr PropertyKey indentation{"indentation"};
    static constexpr PropertyKey arrowColor{"arrowColor"};
};

struct GridViewProperties : ItemViewProperties
{
    static constexpr PropertyKey cellWidth{"cellWidth"};
    static constexpr PropertyKey cellHeight{"cellHeight"};
    static constexpr PropertyKey fillWidth{"fillWidth"};
};

} // namespace ikizama::gui
