// ListView: rows of their own heights, the sections with their headers, the levels of a tree.

#include "items/itemview.h"

#include "items/rowarrow.h"

#include <algorithm>

namespace ikizama::gui {

void ListView::accessibleRow(std::size_t index, AccessibleInfo& info) const
{
    const TreeLevels* tree = levels();
    // The rows shown are counted: past this many, their place in the whole view.
    constexpr std::size_t MostCounted = 20000;

    if (tree == nullptr || count() > MostCounted) {
        return;
    }

    const std::size_t parent = tree->parentOf(index);
    int position = 0;
    int size = 0;

    for (std::size_t other = 0; other < count(); ++other) {
        if (tree->parentOf(other) == parent) {
            ++size;
            position += other <= index ? 1 : 0;
        }
    }

    info.position = position;
    info.setSize = size;
}

void ListView::accessible(AccessibleInfo& info) const
{
    ItemView::accessible(info);

    if (levels() != nullptr && info.role == AccessibleRole::List) {
        info.role = AccessibleRole::Tree;
    }
}

// The title of a section: as wide as the view.
class ListView::SectionHeader final : public Item
{
public:
    explicit SectionHeader(std::string section) : m_section(std::move(section))
    {
        // Over the rows it stays on.
        setZ(1);
    }
    [[nodiscard]] std::string_view typeName() const override
    {
        return "SectionHeader";
    }
    [[nodiscard]] const std::string& section() const
    {
        return m_section;
    }
    [[nodiscard]] bool positionsChildren() const override
    {
        return true;
    }

protected:
    void geometryChanged() override
    {
        requestArrange();
    }
    void childChanged(Item& child, ChildChange change) override
    {
        Item::childChanged(child, change);

        if (change != ChildChange::Position) {
            requestArrange();
        }
    }
    void arrange() override
    {
        float height = 0;

        for (const auto& child : children()) {
            if (!child->hasExplicitWidth()) {
                child->assignWidth(width());
            }

            child->setPosition({isMirrored() ? width() - child->width() : 0, 0});
            height = std::max(height, child->height());
        }

        setImplicitSize(0, height);
    }

private:
    std::string m_section;
};

ListView::ListView() = default;

void ListView::setEstimatedRowHeight(float height)
{
    if (assignProperty(ListViewProperties::estimatedRowHeight, m_estimatedRowHeight, std::max(height, 1.0f))) {
        m_heights.setDefaultEstimate(m_estimatedRowHeight);
        relayoutRows();
    }
}

void ListView::setSections(bool sections)
{
    m_sections = sections;
    m_heights.forget();
    refresh();
}

bool ListView::isOwnItem(const Item& item) const
{
    return ItemView::isOwnItem(item) || dynamic_cast<const SectionHeader*>(&item) != nullptr;
}

double ListView::rowsHeight() const
{
    return m_heights.total();
}

double ListView::rowTop(std::size_t index) const
{
    return m_heights.offset(index);
}

double ListView::rowHeight(std::size_t index) const
{
    return m_heights.height(index);
}

IndexRange ListView::rowsIn(double from, double to) const
{
    if (m_heights.count() == 0) {
        return {};
    }

    return {m_heights.at(from), m_heights.at(to) + 1};
}

void ListView::rowsChanged(const ModelChange& change)
{
    switch (change.kind) {
        case ModelChange::Kind::Inserted:
            m_heights.insert(change.index, change.count);
            break;
        case ModelChange::Kind::Removed:
            m_heights.erase(change.index, change.count);
            break;
        case ModelChange::Kind::Moved:
            m_heights.move(change.index, change.count, change.to);
            break;
        case ModelChange::Kind::Updated:
            // Those not made are measured when they are seen; the others when they are laid out again.
            break;
        case ModelChange::Kind::Remapped:
            m_heights.remap(*change.order, change.count);
            break;
        case ModelChange::Kind::Reset:
            m_heights.reset(count());
            break;
    }

    if (m_heights.count() != count()) {
        m_heights.reset(count());
    }

    for (Section& section : m_headers) {
        section.row = indexAfter(change, section.row);
    }
}

float ListView::rowInset(std::size_t index) const
{
    for (const Section& section : m_headers) {
        if (section.row == index && index != NoIndex) {
            return section.header->implicitHeight();
        }
    }

    return 0;
}

void ListView::measureRows()
{
    m_heights.setSpacing(spacing());
    const float width = rowsWidth();

    if (width != m_measuredWidth) {
        m_measuredWidth = width;
        m_heights.forget();
        forgetMeasures();
    }

    for (const Section& section : m_headers) {
        section.header->assignWidth(std::max(this->width() - gutter(), 0.0f));
    }

    for (const auto& row : rows()) {
        if (isMeasured(*row)) {
            m_heights.set(row->index(), rowInset(row->index()) + row->implicitHeight());
        }
    }
}

float ListView::sizeRow(ViewRow& row)
{
    row.assignWidth(rowsWidth());
    row.assignHeight(isMeasured(row) ? row.implicitHeight() : float(rowHeight(row.index())) - rowInset(row.index()));
    return isMirrored() ? gutter() : 0;
}

std::size_t ListView::topRow() const
{
    // Under the header.
    const double from = contentPosition(1) + double(headerHeight()) - rowsTop();

    if (count() == 0) {
        return NoIndex;
    }

    const std::size_t index = m_heights.at(from);
    return rowOf(index) != nullptr ? index : NoIndex;
}

const ListView::Section* ListView::topSection() const
{
    const std::size_t top = topRow();

    if (top == NoIndex) {
        return nullptr;
    }

    // Its first row, when it is made (the rows before it in sight are of the same section up to it).
    for (std::size_t index = top;; --index) {
        const ViewRow* row = rowOf(index);

        if (row == nullptr) {
            break;
        }

        if (startsSection(*row)) {
            for (const Section& section : m_headers) {
                if (section.row == index) {
                    return &section;
                }
            }

            return nullptr;
        }

        if (index == 0) {
            break;
        }
    }

    const std::string& name = const_cast<ListView*>(this)->sectionOf(*rowOf(top));

    for (const Section& section : m_headers) {
        if (section.row == NoIndex && section.header->section() == name) {
            return &section;
        }
    }

    return nullptr;
}

// The levels of a tree.

TreeLevels* ListView::levels() const
{
    return m_showsLevels && model() != nullptr ? model()->levels() : nullptr;
}

float ListView::levelInset(const ViewRow& row) const
{
    return row.m_level ? m_indentation * float(row.m_level->depth) + ArrowWidth : 0;
}

void ListView::updateLevels()
{
    TreeLevels* tree = levels();
    // Whether an element has others inside it may be told by the program, which may change the model: a copy.
    const std::vector<std::shared_ptr<ViewRow>> made = rows();

    for (const auto& row : made) {
        std::optional<ViewRow::Level> level;

        if (tree != nullptr && row->m_index < count()) {
            const bool opens = tree->hasChildren(row->m_index);

            if (levels() != tree) {
                // Another model: everything is made again.
                return;
            }

            if (row->m_index >= count()) {
                continue;
            }

            level = {tree->depth(row->m_index), opens, opens && tree->isExpanded(row->m_index)};
        }

        if (level && level->opens && row->m_arrow == nullptr) {
            row->m_arrow = std::make_shared<RowArrow>(*row);
            row->appendChild(row->m_arrow);
        }

        if (row->m_arrow != nullptr) {
            row->m_arrow->setVisible(level && level->opens);
            // A row that shows another element is as it is, one that opens turns its arrow.
            row->m_arrow->setExpanded(level && level->expanded, row->m_placed);

            if (!row->m_placed) {
                // While it waited to be used again the color may have become another one.
                row->m_arrow->repaint();
            }
        }

        if (level != row->m_level) {
            const bool sameRoom = level && row->m_level && level->depth == row->m_level->depth;
            row->m_level = level;

            if (!sameRoom) {
                row->m_measured = false;
            }

            row->requestArrange();
        }
    }
}

void ListView::placeArrow(ViewRow& row) const
{
    if (row.m_arrow == nullptr || !row.m_level) {
        return;
    }

    const float start = levelStart() + m_indentation * float(row.m_level->depth);
    row.m_arrow->setSize({ArrowWidth, row.height()});
    row.m_arrow->setPosition({row.isMirrored() ? row.width() - start - ArrowWidth : start, 0});
}

void ListView::arrangeRow(ViewRow& row)
{
    ItemView::arrangeRow(row);
    placeArrow(row);
}

void ListView::toggleRow(std::size_t index)
{
    if (TreeLevels* tree = levels(); tree != nullptr && index < count()) {
        tree->setExpanded(index, !tree->isExpanded(index));
    }
}

void ListView::setIndentation(float indentation)
{
    if (assignProperty(ListViewProperties::indentation, m_indentation, std::max(indentation, 0.0f))) {
        forgetMeasures();
    }
}

void ListView::setArrowColor(const Color& color)
{
    if (!assignProperty(ListViewProperties::arrowColor, m_arrowColor, color)) {
        return;
    }

    for (const auto& row : rows()) {
        if (row->m_arrow != nullptr) {
            row->m_arrow->repaint();
        }
    }
}

void ListView::keyPressed(KeyEvent& event)
{
    const auto keep = shared_from_this();
    ItemView::keyPressed(event);
    TreeLevels* tree = levels();
    const std::size_t index = currentIndex();

    if (event.accepted || tree == nullptr || index >= count() || selectionMode() == SelectionMode::None ||
        event.modifiers != modifiers::None || (event.key != keys::Left && event.key != keys::Right)) {
        return;
    }

    // Right opens the row, then goes to the first one in it; Left closes it, then goes to the one it is in.
    if ((event.key == keys::Right) != isMirrored()) {
        if (!tree->hasChildren(index)) {
            return;
        }

        event.accepted = true;

        if (tree->isExpanded(index)) {
            moveCurrent(index + 1, false, false);
        }
        else {
            tree->setExpanded(index, true);
        }

        return;
    }

    if (tree->isExpanded(index)) {
        event.accepted = true;
        tree->setExpanded(index, false);
    }
    else if (const std::size_t parent = tree->parentOf(index); parent != NoIndex) {
        event.accepted = true;
        moveCurrent(parent, false, false);
    }
}

void ListView::rowsMade()
{
    updateLevels();

    if (!m_sections || factory() == nullptr) {
        for (const Section& section : std::exchange(m_headers, {})) {
            contentItem().removeChild(*section.header);
        }

        for (const auto& row : rows()) {
            setStartsSection(*row, false);
        }

        return;
    }

    // The titles to show: over the first row of each section, and the one of the rows at the top.
    struct Needed
    {
        std::string section;
        std::size_t row;
    };
    std::vector<Needed> needed;
    const std::vector<std::shared_ptr<ViewRow>> made = rows();

    for (std::size_t position = 0; position < made.size(); ++position) {
        ViewRow& row = *made[position];
        const std::size_t index = row.index();

        if (index == NoIndex) {
            continue;
        }

        const std::string section = sectionOf(row);
        bool starts = index == 0;

        if (!starts) {
            ViewRow* before =
                position > 0 && made[position - 1]->index() == index - 1 ? made[position - 1].get() : nullptr;
            starts = section != (before != nullptr ? sectionOf(*before) : factory()->section(index - 1));
        }

        starts = starts && !section.empty();
        setStartsSection(row, starts);

        if (starts) {
            needed.push_back({section, index});
        }
    }

    if (const std::size_t top = topRow(); top != NoIndex) {
        std::size_t index = top;
        const ViewRow* row = rowOf(index);

        while (row != nullptr && !startsSection(*row) && index > 0) {
            row = rowOf(--index);
        }

        if (row == nullptr || !startsSection(*row)) {
            if (const std::string section = sectionOf(*rowOf(top)); !section.empty()) {
                needed.push_back({section, NoIndex});
            }
        }
    }

    // The titles there are of the same sections stay.
    std::vector<Section> headers;
    std::vector<Section> old = std::exchange(m_headers, {});

    for (const Needed& need : needed) {
        auto found = std::find_if(old.begin(), old.end(), [&](const Section& section) {
            return section.row == need.row && section.header->section() == need.section;
        });

        if (found == old.end()) {
            found = std::find_if(old.begin(), old.end(), [&](const Section& section) {
                return section.header->section() == need.section;
            });
        }

        if (found != old.end()) {
            headers.push_back({found->header, need.row});
            old.erase(found);
            continue;
        }

        const auto item = factory()->makeSectionHeader(need.section);

        if (item == nullptr) {
            continue;
        }

        const auto header = std::make_shared<SectionHeader>(need.section);
        header->appendChild(item);
        header->assignWidth(std::max(width() - gutter(), 0.0f));
        header->setX(isMirrored() ? gutter() : 0);
        contentItem().appendChild(header);
        headers.push_back({header, need.row});
    }

    for (const Section& section : old) {
        contentItem().removeChild(*section.header);
    }

    m_headers = std::move(headers);
    requestArrange();
}

void ListView::rowsPlaced()
{
    if (m_headers.empty() && !m_sections) {
        return;
    }

    const Section* top = topSection();
    const double position = contentPosition(1) + double(headerHeight());
    // The one after it pushes it up.
    double next = position + double(height()) + 1;

    for (const Section& section : m_headers) {
        const ViewRow* row = section.row != NoIndex ? rowOf(section.row) : nullptr;

        if (row == nullptr) {
            continue;
        }

        const double natural = shownPlace(*row).top - double(section.header->implicitHeight());

        if (&section != top) {
            placeAt(*section.header, natural);

            if (natural > position) {
                next = std::min(next, natural);
            }
        }
    }

    for (const Section& section : m_headers) {
        section.header->setVisible(section.row != NoIndex || &section == top);
    }

    if (top != nullptr) {
        const double height = top->header->implicitHeight();
        const ViewRow* row = top->row != NoIndex ? rowOf(top->row) : nullptr;
        const double kept = std::min(position, next - height);
        placeAt(*top->header, row != nullptr ? std::max(shownPlace(*row).top - height, kept) : kept);
    }

    // The title of the rows that came to the top has to be made.
    if (m_sections && top == nullptr && topRow() != NoIndex && !sectionOf(*rowOf(topRow())).empty()) {
        requestPopulate();
    }
}

float ListView::coveredTop() const
{
    float height = 0;

    for (const Section& section : m_headers) {
        height = std::max(height, section.header->implicitHeight());
    }

    return headerHeight() + height;
}

Item* ListView::stickyHeader() const
{
    const Section* top = topSection();

    if (top == nullptr) {
        return nullptr;
    }

    const ViewRow* row = top->row != NoIndex ? rowOf(top->row) : nullptr;
    return row == nullptr || shownPlace(*row).top - double(top->header->implicitHeight()) <
                                 contentPosition(1) + double(headerHeight())
               ? top->header.get()
               : nullptr;
}

} // namespace ikizama::gui
