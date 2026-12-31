#include "items/itemview.h"

#include "items/drag.h"
#include "items/inputrouter.h"
#include "items/rowarrow.h"
#include "items/scene.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace ikizama::gui {

namespace {

// The rows kept to be used again, at least.
constexpr std::size_t MinimumPool = 8;
// The rows made between two rounds of the layout, at least.
constexpr std::size_t RowsAtOnce = 32;

// Says where the rows are among the items of the content.
class RowMarker final : public Item
{
public:
    RowMarker()
    {
        setVisible(false);
    }
    [[nodiscard]] std::string_view typeName() const override
    {
        return "Rows";
    }
    [[nodiscard]] bool isSilent() const override
    {
        return true;
    }
};

// Over everything in the view, while the keyboard is on it and no row in sight shows that.
class FocusFrame final : public Item
{
public:
    FocusFrame()
    {
        setVisible(false);
        setInputTransparent(true);
        setZ(100);
    }
    [[nodiscard]] std::string_view typeName() const override
    {
        return "FocusFrame";
    }
    [[nodiscard]] bool isSilent() const override
    {
        return true;
    }

protected:
    void paint(RenderList& list) const override
    {
        const auto* view = dynamic_cast<const ItemView*>(parent());

        if (view == nullptr) {
            return;
        }

        Box box;
        box.rect = boundingRect();
        box.radii = CornerRadii::all(view->rowRadius());
        box.border = BorderWidths::all(2);
        box.borderColor = view->focusColor();
        list.drawBox(box);
    }
};

} // namespace

// ViewRow.

ViewRow::ViewRow(ItemView& view) : m_view(&view)
{
    setAcceptsHover(view.hoverColor().alpha > 0);
}

ViewRow::~ViewRow() = default;

std::string_view ViewRow::typeName() const
{
    return m_view != nullptr ? m_view->rowTypeName() : "ViewRow";
}

void ViewRow::describe(ItemDescription& description) const
{
    Item::describe(description);

    if (m_selected) {
        description.states.emplace_back("selected");
    }

    if (m_current) {
        description.states.emplace_back("current");
    }

    if (m_level && m_level->opens) {
        description.states.emplace_back(m_level->expanded ? "expanded" : "collapsed");
    }

    if (m_index != NoIndex) {
        description.properties.emplace_back("index", std::to_string(m_index));
    }

    if (m_level) {
        description.properties.emplace_back("depth", std::to_string(m_level->depth));
    }
}

void ViewRow::accessible(AccessibleInfo& info) const
{
    if (m_view == nullptr || m_index == NoIndex) {
        return;
    }

    info.role = m_view->rowRole();

    if (m_level) {
        if (info.role == AccessibleRole::ListItem) {
            info.role = AccessibleRole::TreeItem;
        }

        info.level = int(m_level->depth) + 1;

        if (m_level->opens) {
            info.states |= m_level->expanded ? accessible::Expanded : accessible::Collapsed;
        }
    }

    if (m_selected) {
        info.states |= accessible::Selected;
    }

    info.position = int(m_index) + 1;
    info.setSize = int(m_view->count());
    info.add(AccessibleAction::Click);
    m_view->accessibleRow(m_index, info);
}

void ViewRow::paint(RenderList& list) const
{
    if (m_view == nullptr || m_index == NoIndex) {
        return;
    }

    Box box;
    box.rect = boundingRect();
    box.radii = CornerRadii::all(m_view->rowRadius());
    box.fill = m_selected                                      ? m_view->selectionColor()
               : isHovered() && m_view->hoverColor().alpha > 0 ? m_view->hoverColor()
               : m_index % 2 == 1                              ? m_view->alternateColor()
                                                               : Color::transparent();
    if (m_current && m_view->hasVisibleFocus()) {
        box.border = BorderWidths::all(1.5f);
        box.borderColor = m_view->focusColor();
    }

    if (box.fill.alpha > 0 || box.borderColor.alpha > 0) {
        list.drawBox(box);
    }
}

void ViewRow::arrange()
{
    if (m_view == nullptr) {
        Item::arrange();
        return;
    }

    m_view->arrangeRow(*this);

    if (!m_measured && scene() != nullptr && scene()->hasPendingBindings()) {
        // Its content is not complete, measured now it could be empty: once the bindings are updated.
        m_view->requestPopulate();
        return;
    }

    if (!m_measured) {
        m_measured = true;
        m_view->requestArrange();
    }
}

void ViewRow::childChanged(Item& child, ChildChange change)
{
    Item::childChanged(child, change);

    if (change != ChildChange::Position) {
        requestArrange();
    }
}

// ItemView.

ItemView::ItemView() : m_marker(std::make_shared<RowMarker>()), m_focusFrame(std::make_shared<FocusFrame>())
{
    appendChild(m_focusFrame);
    setDirection(FlickDirection::Vertical);
    setFocusPolicy(FocusPolicy::Strong);
}

ItemView::~ItemView()
{
    if (m_model != nullptr) {
        m_model->elementsChanged.disconnect(m_connection);
    }

    for (const auto* rows : {&m_rows, &m_pool, &m_leaving}) {
        for (const auto& row : *rows) {
            row->m_view = nullptr;
        }
    }
}

void ItemView::setRows(std::shared_ptr<ItemModel> model, std::unique_ptr<RowFactory> factory)
{
    if (m_model != nullptr) {
        m_model->elementsChanged.disconnect(m_connection);
    }

    endChange();

    for (auto* rows : {&m_rows, &m_pool}) {
        const auto released = std::exchange(*rows, {});

        for (const auto& row : released) {
            releaseRow(row);
        }
    }

    m_model = std::move(model);
    m_factory = std::move(factory);

    if (m_model == nullptr || m_factory == nullptr) {
        m_model = nullptr;
        m_factory = nullptr;
    }
    else {
        m_connection = m_model->elementsChanged.connect([this](const ModelChange& change) { modelChanged(change); });

        if (m_marker->parent() == nullptr) {
            contentItem().appendChild(m_marker);
        }
    }

    modelChanged({});
}

void ItemView::setHeader(const std::shared_ptr<Item>& header)
{
    propertyWritten(ItemViewProperties::header);
    const auto old = m_header.lock();

    if (old == header) {
        return;
    }

    if (old != nullptr) {
        old->setZ(0);
    }

    m_header = header;

    if (header != nullptr) {
        // Over the rows and the titles of the sections.
        header->setZ(2);
    }

    propertyChanged(ItemViewProperties::header);
    requestArrange();
}

float ItemView::headerHeight() const
{
    const auto header = m_header.lock();
    return header != nullptr && header->isVisible() && header->parent() == contentItemPointer().get() ? header->height()
                                                                                                      : 0;
}

void ItemView::refresh()
{
    forgetSections();

    for (const auto& row : m_rows) {
        row->m_stale = true;
    }

    requestPopulate();
    requestArrange();
}

bool ItemView::isOwnItem(const Item& item) const
{
    return &item == m_marker.get() || &item == m_dropMark.get() || dynamic_cast<const ViewRow*>(&item) != nullptr;
}

ViewRow* ItemView::rowOf(std::size_t index) const
{
    const auto found = std::lower_bound(
        m_rows.begin(), m_rows.end(), index, [](const std::shared_ptr<ViewRow>& row, std::size_t value) {
            return row->m_index < value;
        });
    return found != m_rows.end() && (*found)->m_index == index ? found->get() : nullptr;
}

// The changes of the model.

void ItemView::modelChanged(const ModelChange& change)
{
    const auto keep = weak_from_this().lock();

    // U26: the row being dragged is maybe another element now.
    if (m_draggedRow != NoIndex && !m_applyingMove && scene() != nullptr) {
        scene()->host().dragSession().cancel();
    }

    const std::size_t before = m_count;
    const bool animated = startChange();

    if (animated) {
        m_added.apply(change);

        if (change.kind == ModelChange::Kind::Inserted) {
            m_added.add(change.index, change.index + change.count);
        }
        else if (change.kind == ModelChange::Kind::Remapped && change.order != nullptr) {
            // Those that no old element is.
            std::vector<bool> old(change.count, false);

            for (const std::size_t index : *change.order) {
                if (index < change.count) {
                    old[index] = true;
                }
            }

            for (std::size_t index = 0; index < change.count; ++index) {
                if (!old[index]) {
                    m_added.add(index, index + 1);
                }
            }
        }
        else if (change.kind == ModelChange::Kind::Removed) {
            // What comes in from under them slides with the others.
            m_slideFrom = change.index;
            const std::size_t end = change.index + change.count;
            m_slide += (end < before ? rowTop(end) : rowsHeight()) - rowTop(change.index);
        }
    }

    m_count = m_model != nullptr ? m_model->count() : 0;
    rowsChanged(change);
    // U23b: where the element is now that the one that went was in: the last one before it that is still there.
    const auto closedAround = [&change](std::size_t index) {
        while (index > 0) {
            if (const std::size_t now = indexAfter(change, --index); now != NoIndex) {
                return now;
            }
        }

        return NoIndex;
    };

    std::vector<std::shared_ptr<ViewRow>> kept;
    kept.reserve(m_rows.size());

    for (const auto& row : m_rows) {
        const std::size_t index = indexAfter(change, row->m_index);
        row->m_sectionKnown = false;

        if (index == NoIndex) {
            row->m_index = NoIndex;

            if (animated && row->m_placed) {
                row->setInputTransparent(true);
                row->m_fades = row->opacity();
                row->m_left = scene()->time();
                m_leaving.push_back(row);
            }
            else {
                m_pool.push_back(row);
            }

            continue;
        }

        const bool touched =
            change.kind == ModelChange::Kind::Updated && index >= change.index && index < change.index + change.count;
        if (index != row->m_index || touched) {
            row->m_index = index;
            row->m_stale = true;
            row->m_touched = row->m_touched || touched;
        }

        kept.push_back(row);
    }

    std::sort(kept.begin(), kept.end(), [](const auto& a, const auto& b) { return a->m_index < b->m_index; });
    m_rows = std::move(kept);

    // The first row in sight stays where it is; without it, the one that takes its place.
    if (m_anchor != NoIndex) {
        const std::size_t anchor = indexAfter(change, m_anchor);
        m_anchor = anchor != NoIndex                                          ? anchor
                   : change.folded                                            ? closedAround(m_anchor)
                   : change.kind == ModelChange::Kind::Removed && m_count > 0 ? std::min(change.index, m_count - 1)
                                                                              : NoIndex;
    }

    if (m_target && change.kind != ModelChange::Kind::Reset) {
        m_target->index = indexAfter(change, m_target->index);

        if (m_target->index == NoIndex) {
            m_target.reset();
        }
    }

    m_selectionStart = indexAfter(change, m_selectionStart);

    IndexRanges selection = m_selection;
    selection.apply(change);
    std::size_t current = m_current;

    if (change.kind != ModelChange::Kind::Reset) {
        current = indexAfter(change, m_current);

        // It went: the one after it takes its place, else the last.
        if (current == NoIndex && m_current != NoIndex && m_count > 0) {
            if (change.folded) {
                current = closedAround(m_current);
            }
            else if (change.kind == ModelChange::Kind::Removed) {
                current = std::min(change.index, m_count - 1);
            }
            else if (change.order != nullptr) {
                std::size_t next = m_current;

                while (next < change.order->size() && (*change.order)[next] == NoIndex) {
                    ++next;
                }

                current = next < change.order->size() ? (*change.order)[next] : m_count - 1;
            }
        }
    }
    else if (before > 0 || m_count > 0) {
        // The one given before there were rows holds; another content has no current row.
        current = before == 0 && m_current != NoIndex && m_current < m_count ? m_current : NoIndex;
    }

    if (m_selectionMode == SelectionMode::Single) {
        selection.clear();

        if (current != NoIndex && current < m_count) {
            selection.add(current, current + 1);
        }
    }

    requestArrange();
    requestPopulate();
    changeCurrent(current);
    changeSelection(std::move(selection));
    updateRowStates();

    if (m_count != before) {
        propertyChanged(ItemViewProperties::count);
        countChanged.emit();
    }
}

bool ItemView::startChange()
{
    if (m_motion.seconds <= 0 || !isShown() || scene()->host().reducedMotion() || m_rows.empty()) {
        if (m_changeStart) {
            endChange();
        }

        return false;
    }

    if (m_changing) {
        // Another change of the same frame: the rows start from where they were.
        return true;
    }

    for (const auto& row : m_rows) {
        if (row->m_placed) {
            row->m_from = shownPlace(*row);

            // U26: from where it was moved to make room for a row being dragged.
            row->m_from->top += double(row->m_shift);
            row->m_shift = 0;
            row->m_shiftTarget = 0;

            if (row->m_fades) {
                row->m_fades = row->opacity();
            }
        }
    }

    m_changing = true;
    m_changePlaced = false;
    m_changeStart = scene()->time();
    m_added.clear();
    m_slideFrom = NoIndex;
    m_slide = 0;
    requestAnimation();
    return true;
}

float ItemView::changeProgress() const
{
    if (!m_changeStart || scene() == nullptr) {
        return 1;
    }

    const double elapsed = scene()->time() - *m_changeStart;
    return elapsed >= m_motion.seconds ? 1.0f : m_motion.easing(float(elapsed / m_motion.seconds));
}

void ItemView::endChange()
{
    m_changeStart.reset();
    m_changing = false;
    m_added.clear();
    m_slideFrom = NoIndex;
    m_slide = 0;

    for (const auto& row : m_rows) {
        row->m_from.reset();

        if (row->m_fades) {
            row->m_fades.reset();
            row->setOpacity(1);
        }

        showRow(*row, 1);
    }

    for (const auto& row : std::exchange(m_leaving, {})) {
        hideRow(*row);
        m_pool.push_back(row);
    }
}

void ItemView::animate(double seconds)
{
    Flickable::animate(seconds);

    // U26: the rows go to where they make room for a row being dragged, quickly at first.
    if (m_shiftTime) {
        const double step = std::clamp((seconds - *m_shiftTime) * 14.0, 0.0, 1.0);
        bool moving = false;

        for (const auto& row : m_rows) {
            if (row->m_shift == row->m_shiftTarget) {
                continue;
            }

            row->m_shift += float(double(row->m_shiftTarget - row->m_shift) * step);

            if (std::abs(row->m_shiftTarget - row->m_shift) < 0.5f) {
                row->m_shift = row->m_shiftTarget;
            }

            moving = moving || row->m_shift != row->m_shiftTarget;
            showRow(*row, changeProgress());
        }

        m_shiftTime = moving ? std::optional<double>(seconds) : std::nullopt;

        if (moving) {
            requestAnimation();
        }
    }

    // The frame of the change is over: what comes into sight from now on is where it is.
    if (m_changing && m_changePlaced) {
        m_changing = false;
        m_added.clear();
        m_slideFrom = NoIndex;
        m_slide = 0;
    }

    if (!m_changeStart) {
        return;
    }

    if (seconds - *m_changeStart >= m_motion.seconds) {
        endChange();
    }
    else {
        const float progress = changeProgress();

        for (const auto& row : m_rows) {
            showRow(*row, progress);
        }

        for (const auto& row : m_leaving) {
            const double elapsed = seconds - row->m_left;

            if (elapsed >= m_motion.seconds) {
                hideRow(*row);
                m_pool.push_back(row);
                continue;
            }

            row->setOpacity(row->m_fades.value_or(1) * (1 - m_motion.easing(float(elapsed / m_motion.seconds))));
        }

        std::erase_if(m_leaving, [](const auto& row) { return !row->m_fades; });
        requestAnimation();
    }

    rowsPlaced();
}

// The rows.

IndexRange ItemView::visibleRange() const
{
    if (m_count == 0 || width() <= 0 || height() <= 0) {
        return {};
    }

    const double from = contentPosition(1) - m_rowsTop;
    return rowsIn(from, from + double(height()));
}

IndexRange ItemView::neededRange() const
{
    if (m_count == 0 || m_model == nullptr || scene() == nullptr || width() <= 0 || height() <= 0) {
        return {};
    }

    const double from = contentPosition(1) - m_rowsTop;
    return rowsIn(from - double(m_cacheMargin), from + double(height()) + double(m_cacheMargin));
}

bool ItemView::needsRows() const
{
    const IndexRange needed = neededRange();
    std::size_t present = 0;

    for (const auto& row : m_rows) {
        if (row->m_stale) {
            return true;
        }

        if (row->m_index >= needed.begin && row->m_index < needed.end) {
            ++present;
        }
    }

    const std::size_t count = needed.end - needed.begin;
    return present < count || m_rows.size() > 2 * count + MinimumPool;
}

bool ItemView::isSettled() const
{
    return !needsRows() && std::all_of(m_rows.begin(), m_rows.end(), [](const auto& row) { return isMeasured(*row); });
}

bool ItemView::isPinned(const ViewRow& row) const
{
    if (row.m_index == NoIndex || row.m_index >= m_count || scene() == nullptr) {
        return false;
    }

    // U26: it is being dragged (its copy follows the pointer).
    if (row.m_index == m_draggedRow) {
        return true;
    }

    // It has the focus or the pointer inside it: it is not another row while the user works in it.
    const InputRouter& input = scene()->input();
    const Item* focus = input.focusItem();
    const Item* grabber = input.grabber();
    return (focus != nullptr && row.isAncestorOf(*focus)) || (grabber != nullptr && row.isAncestorOf(*grabber));
}

void ItemView::hideRow(ViewRow& row)
{
    row.m_index = NoIndex;
    row.m_from.reset();
    row.m_fades.reset();
    row.m_placed = false;
    row.setVisible(false);
}

void ItemView::releaseRow(const std::shared_ptr<ViewRow>& row)
{
    row->m_index = NoIndex;

    if (m_factory != nullptr && row->m_made) {
        m_factory->release(*row);
    }

    contentItem().removeChild(*row);
    row->m_view = nullptr;
}

void ItemView::populate()
{
    if (m_populating) {
        return;
    }

    const auto keep = shared_from_this();
    m_populating = true;
    struct Done
    {
        bool& populating;
        ~Done()
        {
            populating = false;
        }
    } done{m_populating};

    // A few at a time: until those there are measured, how many more fit is not known (rows without a height would all).
    IndexRange needed = neededRange();
    const std::size_t atOnce =
        std::max(RowsAtOnce, 2 * std::size_t((height() + 2 * m_cacheMargin) / std::max(estimatedHeight(), 8.0f)));
    needed.end = std::min(needed.end, std::max(needed.begin + m_rows.size() + atOnce, needed.begin));
    std::vector<std::shared_ptr<ViewRow>> rows;
    std::vector<std::shared_ptr<ViewRow>> free;

    for (const auto& row : m_rows) {
        const bool inside = row->m_index >= needed.begin && row->m_index < needed.end;
        (inside || isPinned(*row) ? rows : free).push_back(row);
    }

    // Those out of sight are used again, then those kept hidden, then new ones.
    if (!m_reuses) {
        free.insert(free.end(), m_pool.begin(), m_pool.end());
        m_pool.clear();

        for (const auto& row : free) {
            releaseRow(row);
        }

        free.clear();
    }

    // Taken from the end: in the order they are.
    std::reverse(free.begin(), free.end());
    std::vector<std::shared_ptr<ViewRow>> assigned;
    const auto known = rows.size();
    std::size_t next = 0;

    for (std::size_t index = needed.begin; index < needed.end; ++index) {
        while (next < known && rows[next]->m_index < index) {
            ++next;
        }

        if (next < known && rows[next]->m_index == index) {
            continue;
        }

        std::shared_ptr<ViewRow> row;
        auto& from = !free.empty() ? free : m_pool;

        if (!from.empty()) {
            row = std::move(from.back());
            from.pop_back();
            hideRow(*row);
        }
        else {
            row = std::make_shared<ViewRow>(*this);
        }

        row->m_index = index;
        row->m_stale = true;
        row->m_touched = false;
        row->m_sectionKnown = false;
        assigned.push_back(row);
    }

    rows.insert(rows.end(), assigned.begin(), assigned.end());
    std::sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a->m_index < b->m_index; });
    m_rows = std::move(rows);
    m_pool.insert(m_pool.end(), free.begin(), free.end());

    for (const auto& row : m_pool) {
        hideRow(*row);
    }

    const std::size_t room = std::max(MinimumPool, needed.end - needed.begin);

    while (m_pool.size() > room) {
        const auto row = std::move(m_pool.back());
        m_pool.pop_back();
        releaseRow(row);
    }

    // At the end of the content first: the rows that stay keep their order without being moved.
    for (const auto& row : assigned) {
        contentItem().appendChild(row);
    }

    orderRows();

    for (const auto& row : assigned) {
        row->setInputTransparent(false);
        row->setOpacity(1);
        row->setVisible(true);
        updateRowState(*row);
    }

    requestArrange();

    // The factory may run code of the program, which may change the model: a row that lost its element is left alone.
    std::vector<std::shared_ptr<ViewRow>> stale;
    std::copy_if(m_rows.begin(), m_rows.end(), std::back_inserter(stale), [](const auto& row) { return row->m_stale; });

    for (const auto& row : stale) {
        if (row->m_index == NoIndex || m_factory == nullptr || row->m_view == nullptr) {
            continue;
        }

        row->m_stale = false;
        row->m_measured = false;
        row->update();
        row->requestArrange();

        if (std::exchange(row->m_made, true)) {
            m_factory->update(*row);
            row->m_touched = false;
        }
        else {
            m_factory->make(*row);
        }
    }

    for (const auto& row : m_rows) {
        if (!row->m_measured) {
            row->requestArrange();
        }
    }

    if (m_factory != nullptr) {
        rowsMade();
    }
}

void ItemView::orderRows()
{
    Item& content = contentItem();

    if (m_marker->parent() != &content) {
        return;
    }

    // Next to the marker, in their order: the one of the chain of Tab and of the textual tree.
    std::size_t place = m_marker->indexInParent() + 1;

    for (const auto& row : m_rows) {
        const auto children = content.children();

        if (place >= children.size() || children[place] != row) {
            content.insertChild(place, row);
        }

        ++place;
    }
}

bool ItemView::isArrow(const ViewRow& row, const Item& child)
{
    return row.m_arrow.get() == &child;
}

void ItemView::arrangeRow(ViewRow& row)
{
    const float inset = levelInset(row);
    const float width = std::max(row.width() - inset, 0.0f);
    float y = 0;

    for (const auto& child : row.children()) {
        if (!child->isVisible() || isArrow(row, *child)) {
            continue;
        }

        if (!child->hasExplicitWidth()) {
            child->assignWidth(width);
        }

        child->setPosition({row.isMirrored() ? width - child->width() : inset, y});
        y += child->height();
    }

    setRowHeight(row, y);
}

void ItemView::setReusesRows(bool reuses)
{
    assignProperty(ItemViewProperties::reuseItems, m_reuses, reuses);
}

void ItemView::setCacheMargin(float margin)
{
    if (assignProperty(ItemViewProperties::cacheMargin, m_cacheMargin, std::max(margin, 0.0f))) {
        requestArrange();
    }
}

void ItemView::setSpacing(float spacing)
{
    if (assignProperty(ItemViewProperties::spacing, m_spacing, std::max(spacing, 0.0f))) {
        relayoutRows();
    }
}

void ItemView::setGutter(float gutter)
{
    if (assignProperty(ItemViewProperties::gutter, m_gutter, std::max(gutter, 0.0f))) {
        relayoutRows();
    }
}

void ItemView::setFollowsEnd(bool follows)
{
    if (assignProperty(ItemViewProperties::followEnd, m_followsEnd, follows)) {
        requestArrange();
    }
}

void ItemView::setChangeMotion(const ChangeMotion& motion)
{
    assignProperty(ItemViewProperties::changeMotion, m_motion, motion);
}

void ItemView::setSelectionColor(const Color& color)
{
    if (assignProperty(ItemViewProperties::selectionColor, m_selectionColor, color)) {
        repaintRows();
    }
}

void ItemView::setHoverColor(const Color& color)
{
    if (!assignProperty(ItemViewProperties::hoverColor, m_hoverColor, color)) {
        return;
    }

    for (const auto* rows : {&m_rows, &m_pool, &m_leaving}) {
        for (const auto& row : *rows) {
            row->setAcceptsHover(color.alpha > 0);
        }
    }

    repaintRows();
}

void ItemView::setAlternateColor(const Color& color)
{
    if (assignProperty(ItemViewProperties::alternateColor, m_alternateColor, color)) {
        repaintRows();
    }
}

void ItemView::setFocusColor(const Color& color)
{
    if (assignProperty(ItemViewProperties::focusColor, m_focusColor, color)) {
        repaintRows();
    }
}

void ItemView::setRowRadius(float radius)
{
    if (assignProperty(ItemViewProperties::rowRadius, m_rowRadius, std::max(radius, 0.0f))) {
        repaintRows();
    }
}

void ItemView::accessible(AccessibleInfo& info) const
{
    Flickable::accessible(info);
    info.role = rowRole() == AccessibleRole::Row ? AccessibleRole::Table : AccessibleRole::List;

    if (m_selectionMode == SelectionMode::Multiple) {
        info.states |= accessible::Multiselectable;
    }

    info.rowCount = int(m_count);
}

void ItemView::describe(ItemDescription& description) const
{
    Flickable::describe(description);
    auto& properties = description.properties;
    properties.emplace_back("count", std::to_string(m_count));

    if (m_current != NoIndex) {
        properties.emplace_back("current", std::to_string(m_current));
    }

    if (!m_selection.empty() && m_selectionMode == SelectionMode::Multiple) {
        properties.emplace_back("selected", std::to_string(m_selection.size()));
    }

    if (const IndexRange visible = visibleRange(); visible.begin < visible.end) {
        properties.emplace_back("rows", std::to_string(visible.begin) + "-" + std::to_string(visible.end - 1));
    }

    // U26.
    if (m_draggedRow != NoIndex) {
        properties.emplace_back("dragging", std::to_string(m_draggedRow));
    }

    if (m_dropIndex != NoIndex) {
        properties.emplace_back("dropAt", std::to_string(m_dropIndex));
    }
}

} // namespace ikizama::gui
