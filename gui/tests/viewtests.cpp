// U23: the views of rows without scripts nor a GPU: the heights and the ranges against plain vectors, a ListView of
// variable rows, a GridView and a TableView in virtual time (the rows made and used again, the view that stays where it is
// when the model changes, the selection, the keyboard, the sections, the animated changes).
#include "items/inputrouter.h"
#include "items/itemview.h"
#include "items/rectangle.h"
#include "items/scene.h"
#include "items/tableview.h"
#include "items/treedump.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <random>
#include <string>
#include <vector>

namespace ikizama::gui::tests {

namespace {

// What a model of the tests has: a name, the height of its row and its section.
struct Element
{
    int id = 0;
    float height = 20;
    std::string section;
};

class TestModel final : public ItemModel
{
public:
    [[nodiscard]] std::size_t count() const override
    {
        return elements.size();
    }
    void fill(int count, float height = 20)
    {
        elements.clear();

        for (int id = 0; id < count; ++id) {
            elements.push_back({id, height, {}});
        }

        next = count;
        elementsChanged.emit(ModelChange{});
    }
    void insert(std::size_t index, std::vector<Element> added)
    {
        elements.insert(elements.begin() + std::ptrdiff_t(index), added.begin(), added.end());
        elementsChanged.emit(ModelChange{ModelChange::Kind::Inserted, index, added.size()});
    }
    void insert(std::size_t index, std::size_t count, float height = 20)
    {
        std::vector<Element> added;

        for (std::size_t i = 0; i < count; ++i) {
            added.push_back({next++, height, {}});
        }

        insert(index, std::move(added));
    }
    void remove(std::size_t index, std::size_t count)
    {
        const auto first = elements.begin() + std::ptrdiff_t(index);
        elements.erase(first, first + std::ptrdiff_t(count));
        elementsChanged.emit(ModelChange{ModelChange::Kind::Removed, index, count});
    }
    void move(std::size_t index, std::size_t count, std::size_t to)
    {
        const auto first = elements.begin() + std::ptrdiff_t(index);
        const std::vector<Element> moved(first, first + std::ptrdiff_t(count));
        elements.erase(first, first + std::ptrdiff_t(count));
        elements.insert(elements.begin() + std::ptrdiff_t(to), moved.begin(), moved.end());
        elementsChanged.emit(ModelChange{ModelChange::Kind::Moved, index, count, to});
    }
    void update(std::size_t index, float height)
    {
        elements[index].height = height;
        elementsChanged.emit(ModelChange{ModelChange::Kind::Updated, index, 1});
    }
    // The elements at the old indexes given, in this order.
    void keep(const std::vector<std::size_t>& indexes)
    {
        std::vector<std::size_t> order(elements.size(), NoIndex);
        std::vector<Element> kept;

        for (const std::size_t index : indexes) {
            order[index] = kept.size();
            kept.push_back(elements[index]);
        }

        elements = std::move(kept);
        ModelChange change{ModelChange::Kind::Remapped, 0, elements.size()};
        change.order = &order;
        elementsChanged.emit(change);
    }

    std::vector<Element> elements;
    int next = 0;
};

struct Counts
{
    int made = 0;
    int updated = 0;
    int released = 0;
    int headers = 0;
};

class TestFactory final : public RowFactory
{
public:
    TestFactory(std::shared_ptr<TestModel> model, std::shared_ptr<Counts> counts)
        : m_model(std::move(model))
        , m_counts(std::move(counts))
    {
    }
    void make(ViewRow& row) override
    {
        ++m_counts->made;
        row.appendChild(std::make_shared<Rectangle>());
        show(row);
    }
    void update(ViewRow& row) override
    {
        ++m_counts->updated;
        show(row);
    }
    void release(ViewRow&) override
    {
        ++m_counts->released;
    }
    std::string section(std::size_t index) override
    {
        return m_model->elements[index].section;
    }
    std::shared_ptr<Item> makeSectionHeader(const std::string& section) override
    {
        ++m_counts->headers;
        auto header = std::make_shared<Rectangle>();
        header->setName(section);
        header->setHeight(10);
        return header;
    }

private:
    void show(ViewRow& row)
    {
        const Element& element = m_model->elements[row.index()];
        row.children()[0]->setName("e" + std::to_string(element.id));
        row.children()[0]->setHeight(element.height);
    }

    std::shared_ptr<TestModel> m_model;
    std::shared_ptr<Counts> m_counts;
};

// A view in a scene of 400x300, with its model.
template <typename View>
class ViewHarness
{
public:
    explicit ViewHarness(Size size = {200, 200})
    {
        scene.setSize({400, 300});
        scene.setOnWarning([this](std::string_view message) { warnings.emplace_back(message); });
        view->setSize(size);
        scene.root().appendChild(view);
    }
    void show()
    {
        view->setRows(model, std::make_unique<TestFactory>(model, counts));
        frame();
    }
    void frame()
    {
        time += 1.0 / 60;
        scene.advance(time);
        SceneDelta delta;
        scene.update(delta);
    }
    // Until nothing moves.
    void settle()
    {
        for (int index = 0; index < 600; ++index) {
            frame();

            if (!scene.hasAnimations()) {
                return;
            }
        }

        ADD_FAILURE() << "the view does not stop";
    }
    void press(Point point, Modifiers held = modifiers::None, std::uint8_t clicks = 1)
    {
        PointerInput input;
        input.kind = PointerInput::Kind::Press;
        input.position = point;
        input.button = buttons::Left;
        input.buttons = buttons::Left;
        input.modifiers = held;
        input.clicks = clicks;
        input.time = time;
        scene.input().dispatch(input);
        input.kind = PointerInput::Kind::Release;
        input.buttons = buttons::None;
        scene.input().dispatch(input);
    }
    void key(Key key, Modifiers held = modifiers::None)
    {
        KeyInput input;
        input.key = key;
        input.modifiers = held;
        input.time = time;
        scene.input().dispatch(input);
        input.pressed = false;
        scene.input().dispatch(input);
        settle();
    }
    // The names of what the rows in sight show, with where they are in the view.
    std::vector<std::string> shown() const
    {
        std::vector<std::string> result;

        for (const auto& row : view->rows()) {
            const Rect rect = row->mapRectToScene(row->boundingRect());

            if (rect.bottom() > 0 && rect.y < view->height()) {
                result.push_back(row->children()[0]->name() + "@" + formatNumber(rect.y));
            }
        }

        return result;
    }
    // Every row in sight is there, shows its element in its height, and follows the one before it.
    void check() const
    {
        EXPECT_TRUE(warnings.empty()) << warnings.front();
        const IndexRange visible = view->visibleRange();

        for (std::size_t index = visible.begin; index < visible.end; ++index) {
            const ViewRow* row = view->rowOf(index);
            ASSERT_NE(row, nullptr) << index;
            const Element& element = model->elements[index];
            EXPECT_EQ(row->children()[0]->name(), "e" + std::to_string(element.id));
            EXPECT_EQ(row->height(), element.height);
            EXPECT_TRUE(row->isVisible());

            if (index > visible.begin) {
                const ViewRow* before = view->rowOf(index - 1);
                ASSERT_NE(before, nullptr) << index;
                EXPECT_NEAR(row->y(), before->y() + before->height() + view->spacing(), 0.01) << index;
            }
        }

        const float maximum = view->maximumContentY();
        EXPECT_GE(view->contentY(), 0);
        EXPECT_LE(view->contentY(), maximum + 0.01f);

        if (!model->elements.empty()) {
            const auto* first = view->rowOf(visible.begin);
            ASSERT_NE(first, nullptr);
            EXPECT_LE(first->mapToScene({0, 0}).y, 0.01f);
        }

        // The rows in the tree are in order, next to each other.
        std::size_t last = 0;

        for (const auto& child : view->contentItem().children()) {
            if (const auto* row = dynamic_cast<const ViewRow*>(child.get()); row != nullptr && !row->isSilent()) {
                EXPECT_GE(row->index(), last);
                last = row->index();
            }
        }
    }

    Scene scene;
    double time = 0;
    std::shared_ptr<View> view = std::make_shared<View>();
    std::shared_ptr<TestModel> model = std::make_shared<TestModel>();
    std::shared_ptr<Counts> counts = std::make_shared<Counts>();
    std::vector<std::string> warnings;
};

using Shown = std::vector<std::string>;

std::vector<std::size_t> indexes(const IndexRanges& ranges)
{
    std::vector<std::size_t> result;

    for (const IndexRange& range : ranges.ranges()) {
        for (std::size_t index = range.begin; index < range.end; ++index) {
            result.push_back(index);
        }
    }

    return result;
}

// A change of a vector told as a ModelChange, at random.
template <typename T, typename Make>
ModelChange randomChange(std::vector<T>& values,
                         std::vector<std::size_t>& order,
                         std::mt19937& random,
                         const Make& make)
{
    const auto below = [&](std::size_t limit) {
        return limit == 0 ? std::size_t{0} : std::size_t(random() % limit);
    };
    const std::size_t kind = values.empty() ? 0 : below(4);

    if (kind == 0) {
        const std::size_t index = below(values.size() + 1);
        const std::size_t count = 1 + below(random() % 10 == 0 ? 900 : 5);
        std::vector<T> added;

        for (std::size_t i = 0; i < count; ++i) {
            added.push_back(make());
        }

        values.insert(values.begin() + std::ptrdiff_t(index), added.begin(), added.end());
        return {ModelChange::Kind::Inserted, index, count};
    }

    const std::size_t index = below(values.size());
    const std::size_t count = 1 + below(std::min(values.size() - index, std::size_t(random() % 10 == 0 ? 600 : 5)));
    const auto first = values.begin() + std::ptrdiff_t(index);

    if (kind == 1) {
        values.erase(first, first + std::ptrdiff_t(count));
        return {ModelChange::Kind::Removed, index, count};
    }

    if (kind == 2) {
        const std::vector<T> moved(first, first + std::ptrdiff_t(count));
        values.erase(first, first + std::ptrdiff_t(count));
        const std::size_t to = below(values.size() + 1);
        values.insert(values.begin() + std::ptrdiff_t(to), moved.begin(), moved.end());
        return {ModelChange::Kind::Moved, index, count, to};
    }

    // A filter and another order.
    std::vector<std::size_t> kept;

    for (std::size_t i = 0; i < values.size(); ++i) {
        if (random() % 8 != 0) {
            kept.push_back(i);
        }
    }

    if (random() % 2 == 0) {
        std::shuffle(kept.begin(), kept.end(), random);
    }

    order.assign(values.size(), NoIndex);
    std::vector<T> result;

    for (const std::size_t i : kept) {
        order[i] = result.size();
        result.push_back(values[i]);
    }

    values = std::move(result);
    ModelChange change{ModelChange::Kind::Remapped, 0, values.size()};
    change.order = &order;
    return change;
}

} // namespace

TEST(ViewTests, HeightsAgreeWithAVector)
{
    std::mt19937 random(7);
    RowHeights heights;
    heights.setDefaultEstimate(30);
    heights.setSpacing(2);
    std::vector<float> model;
    std::vector<std::size_t> order;

    for (int step = 0; step < 600; ++step) {
        const ModelChange change = randomChange(model, order, random, [] { return -1.0f; });

        switch (change.kind) {
            case ModelChange::Kind::Inserted:
                heights.insert(change.index, change.count);
                break;
            case ModelChange::Kind::Removed:
                heights.erase(change.index, change.count);
                break;
            case ModelChange::Kind::Moved:
                heights.move(change.index, change.count, change.to);
                break;
            default:
                heights.remap(order, change.count);
        }

        for (int measured = 0; measured < 20 && !model.empty(); ++measured) {
            const std::size_t index = random() % model.size();
            model[index] = float(random() % 60);
            heights.set(index, model[index]);
        }

        ASSERT_EQ(heights.count(), model.size());

        if (step % 5 != 0) {
            continue;
        }

        double sum = 0;
        std::size_t known = 0;

        for (const float height : model) {
            if (height >= 0) {
                sum += height;
                ++known;
            }
        }

        const double estimate = known > 0 ? sum / double(known) : heights.estimate();
        ASSERT_NEAR(heights.estimate(), estimate, 1e-6);
        double offset = 0;

        for (std::size_t index = 0; index < model.size(); ++index) {
            const double height = model[index] >= 0 ? double(model[index]) : estimate;

            if (index % 37 == 0) {
                ASSERT_NEAR(heights.offset(index), offset, 1e-3) << index;
                ASSERT_NEAR(heights.height(index), height, 1e-6);
                ASSERT_EQ(heights.at(offset + 0.25), index);
                ASSERT_EQ(heights.at(offset + height + 1.5), index);
            }

            offset += height + 2;
        }

        ASSERT_NEAR(heights.total(), model.empty() ? 0 : offset - 2, 1e-3);
    }
}

TEST(ViewTests, HeightsKeepTheirEstimate)
{
    RowHeights heights;
    heights.setDefaultEstimate(30);
    heights.reset(1000);
    EXPECT_EQ(heights.total(), 30000);
    heights.set(10, 40);
    EXPECT_EQ(heights.total(), 40000);
    EXPECT_TRUE(heights.measured(10));
    EXPECT_FALSE(heights.measured(11));
    // Measured again (another width), or other rows: about as high as before.
    heights.forget();
    EXPECT_EQ(heights.total(), 40000);
    heights.set(3, 20);
    heights.reset(10);
    EXPECT_EQ(heights.total(), 200);
    // A million rows of a height that floats would round.
    heights.reset(1'000'000);
    heights.set(0, 20.25f);
    EXPECT_EQ(heights.offset(999'999), 20.25 * 999'999);
    EXPECT_EQ(heights.at(20.25 * 777'777 + 1), 777'777u);
    EXPECT_EQ(heights.at(1e12), 999'999u);
    EXPECT_EQ(heights.at(-5), 0u);
}

TEST(ViewTests, RangesAgreeWithAVector)
{
    std::mt19937 random(11);
    IndexRanges ranges;
    std::vector<char> model;
    std::vector<std::size_t> order;

    for (int step = 0; step < 2000; ++step) {
        const auto before = model;
        const ModelChange change = randomChange(model, order, random, [] { return char(0); });
        ranges.apply(change);

        for (std::size_t index = 0; index < before.size() && step % 50 == 0; ++index) {
            const std::size_t now = indexAfter(change, index);
            ASSERT_TRUE(now == NoIndex || model[now] == before[index]);
        }

        if (!model.empty()) {
            const std::size_t begin = random() % model.size();
            const std::size_t end = std::min(model.size(), begin + 1 + random() % 40);
            const bool add = random() % 3 != 0;
            add ? ranges.add(begin, end) : ranges.remove(begin, end);
            std::fill(model.begin() + std::ptrdiff_t(begin), model.begin() + std::ptrdiff_t(end), char(add));
        }

        ASSERT_EQ(ranges.size(), std::size_t(std::count(model.begin(), model.end(), char(1))));

        for (std::size_t index = 0; index < model.size(); index += 7) {
            ASSERT_EQ(ranges.contains(index), model[index] == 1) << index;
        }

        for (std::size_t i = 1; i < ranges.ranges().size(); ++i) {
            ASSERT_LT(ranges.ranges()[i - 1].end, ranges.ranges()[i].begin);
        }
    }
}

TEST(ViewTests, ListMakesOnlyTheRowsInSight)
{
    ViewHarness<ListView> harness;
    harness.model->fill(100'000);
    harness.show();
    harness.check();
    EXPECT_EQ(harness.shown().front(), "e0@0");
    EXPECT_EQ(harness.shown().size(), 10u);
    EXPECT_EQ(harness.view->contentHeight(), 2'000'000);
    // Those in sight and in the margin of 80.
    const int made = harness.counts->made;
    EXPECT_LE(made, 20);

    // Scrolled a little at a time the rows are used again: at most a couple of new ones.
    for (int step = 0; step < 300; ++step) {
        harness.view->setContentPosition({0, float(step) * 7});
        harness.frame();
        harness.check();
    }

    EXPECT_LE(harness.counts->made, made + 6);
    EXPECT_GT(harness.counts->updated, 80);
    // The rows not in use are hidden from the tools.
    const std::string tree = dumpTree(*harness.view);
    EXPECT_EQ(std::string::npos, tree.find("hidden"));

    // Anywhere, at once.
    harness.view->setContentPosition({0, 1'000'007});
    harness.frame();
    harness.check();
    EXPECT_EQ(harness.shown().front(), "e50000@-7");
    harness.view->setContentPosition({0, 1e9f});
    harness.frame();
    harness.check();
    EXPECT_EQ(harness.shown().back(), "e99999@180");
}

TEST(ViewTests, RowsAreMadeAgainWithoutReuse)
{
    ViewHarness<ListView> harness;
    harness.model->fill(1000);
    harness.view->setReusesRows(false);
    harness.show();
    const int made = harness.counts->made;
    harness.view->setContentPosition({0, 5000});
    harness.frame();
    harness.check();
    EXPECT_EQ(harness.counts->updated, 0);
    EXPECT_GT(harness.counts->made, made + 9);
    EXPECT_EQ(harness.counts->released, made);
    EXPECT_EQ(harness.view->pooledRows(), 0u);
}

TEST(ViewTests, VariableRowsUnderRandomChanges)
{
    std::mt19937 random(23);
    ViewHarness<ListView> harness;
    std::vector<Element> elements;

    for (int id = 0; id < 400; ++id) {
        elements.push_back({id, float(8 + random() % 70), {}});
    }

    harness.model->next = 400;
    harness.model->elements = elements;
    harness.view->setSpacing(3);
    harness.show();
    harness.check();

    for (int step = 0; step < 1500; ++step) {
        TestModel& model = *harness.model;
        const std::size_t count = model.count();
        const std::size_t index = count > 0 ? random() % count : 0;

        switch (random() % 8) {
            case 0:
                model.insert(index, 1 + random() % 4, float(8 + random() % 70));
                break;
            case 1:
                if (count > 40) {
                    model.remove(index, std::min(count - index, std::size_t(1 + random() % 4)));
                }

                break;
            case 2:
                if (count > 10) {
                    const std::size_t moved = std::min(count - index, std::size_t(1 + random() % 3));
                    model.move(index, moved, random() % (count - moved + 1));
                }

                break;
            case 3:
                if (count > 0) {
                    model.update(index, float(8 + random() % 70));
                }

                break;
            case 4:
                harness.view->setContentPosition({0, float(random() % 9000)});
                break;
            case 5:
                harness.view->scrollToIndex(index, RowPosition(random() % 4), false);
                break;
            case 6:
                if (random() % 10 == 0) {
                    harness.view->setWidth(float(150 + random() % 100));
                }

                break;
            default:
                harness.view->setContentPosition({0, harness.view->contentY() + float(int(random() % 90) - 45)});
        }

        harness.frame();
        harness.check();
        ASSERT_FALSE(testing::Test::HasFailure()) << "step " << step;
    }
}

TEST(ViewTests, TheViewStaysWhereItIs)
{
    ViewHarness<ListView> harness;
    harness.model->fill(1000);
    harness.show();
    harness.view->setContentPosition({0, 405});
    harness.frame();
    const Shown before = harness.shown();
    EXPECT_EQ(before.front(), "e20@-5");
    // What changes above is not seen.
    harness.model->insert(3, 5, 33);
    harness.frame();
    EXPECT_EQ(harness.shown(), before);
    harness.model->remove(0, 10);
    harness.frame();
    EXPECT_EQ(harness.shown(), before);
    harness.check();
    // At the start what comes is seen.
    harness.view->setContentPosition({0, 0});
    harness.frame();
    harness.model->insert(0, 1);
    harness.frame();
    EXPECT_EQ(harness.shown().front(), "e1005@0");
    harness.check();
}

TEST(ViewTests, FollowsTheEnd)
{
    ViewHarness<ListView> harness;
    harness.model->fill(3);
    harness.view->setFollowsEnd(true);
    harness.show();
    harness.model->insert(3, 100);
    harness.frame();
    EXPECT_EQ(harness.shown().back(), "e102@180");
    harness.model->insert(103, 1, 50);
    harness.frame();
    EXPECT_EQ(harness.shown().back(), "e103@150");
    // Not once the user went up.
    harness.view->setContentPosition({0, 100});
    harness.frame();
    const Shown before = harness.shown();
    harness.model->insert(104, 1);
    harness.frame();
    EXPECT_EQ(harness.shown(), before);
    harness.check();
}

TEST(ViewTests, ScrollsToARow)
{
    ViewHarness<ListView> harness;
    std::mt19937 random(5);
    std::vector<Element> elements;

    for (int id = 0; id < 5000; ++id) {
        elements.push_back({id, float(10 + random() % 50), {}});
    }

    harness.model->elements = elements;
    harness.show();
    const auto place = [&](std::size_t index) {
        const ViewRow* row = harness.view->rowOf(index);
        return row != nullptr ? row->mapRectToScene(row->boundingRect()) : Rect{-1, -1, -1, -1};
    };

    for (const bool animated : {false, true}) {
        for (const std::size_t index : {3000u, 10u, 4999u, 2500u, 2510u}) {
            harness.view->scrollToIndex(index, RowPosition::Start, animated);
            harness.settle();
            EXPECT_NEAR(place(index).y, index == 4999 ? 200 - place(index).height : 0, 0.6) << index;
            harness.view->scrollToIndex(index, RowPosition::End, animated);
            harness.settle();
            EXPECT_NEAR(place(index).bottom(), 200, 0.6) << index;
            harness.view->scrollToIndex(index, RowPosition::Visible, animated);
            const float y = harness.view->contentY();
            harness.settle();
            EXPECT_EQ(harness.view->contentY(), y);
            harness.check();
        }
    }
}

TEST(ViewTests, StartsAtTheCurrentRow)
{
    // Given before there are rows, which are not as high as they are taken for.
    ViewHarness<ListView> harness;
    harness.model->fill(1000, 20);
    harness.view->setEstimatedRowHeight(50);
    harness.view->setSpacing(5);
    harness.view->setCurrentIndex(500);
    harness.show();
    harness.check();
    ASSERT_NE(harness.view->rowOf(500), nullptr);
    EXPECT_TRUE(harness.view->rowOf(500)->isSelected());
    const Rect rect = harness.view->rowOf(500)->mapRectToScene({0, 0, 200, 20});
    EXPECT_TRUE(rect.y >= 0 && rect.bottom() <= 200) << rect.y;
}

TEST(ViewTests, SingleSelectionWithTheKeyboard)
{
    ViewHarness<ListView> harness;
    harness.model->fill(100);
    harness.show();
    int changes = 0;
    harness.view->currentChanged.connect([&] { ++changes; });
    harness.press({50, 50});
    EXPECT_EQ(harness.view->currentIndex(), 2u);
    EXPECT_TRUE(harness.view->hasActiveFocus());
    EXPECT_TRUE(harness.view->rowOf(2)->isSelected());
    harness.key(keys::Down);
    EXPECT_EQ(indexes(harness.view->selection()), (std::vector<std::size_t>{3}));
    harness.key(keys::PageDown);
    EXPECT_EQ(harness.view->currentIndex(), 13u);
    EXPECT_NEAR(harness.view->contentY(), 80, 0.5);
    harness.key(keys::End);
    EXPECT_EQ(harness.view->currentIndex(), 99u);
    EXPECT_EQ(harness.shown().back(), "e99@180");
    harness.key(keys::Up);
    harness.key(keys::Home);
    EXPECT_EQ(harness.view->currentIndex(), 0u);
    EXPECT_EQ(harness.view->contentY(), 0);
    EXPECT_EQ(changes, 6);
    // Removed, the next one takes its place.
    harness.model->remove(0, 1);
    harness.frame();
    EXPECT_EQ(harness.view->currentIndex(), 0u);
    EXPECT_TRUE(harness.view->rowOf(0)->isSelected());
    // It follows its element.
    harness.model->insert(0, 4);
    EXPECT_EQ(harness.view->currentIndex(), 4u);
    std::vector<std::size_t> activated;
    harness.view->activated.connect([&](std::size_t index) { activated.push_back(index); });
    harness.key(keys::Return);
    harness.press({50, 10}, modifiers::None, 1);
    harness.press({50, 10}, modifiers::None, 2);
    EXPECT_EQ(activated, (std::vector<std::size_t>{4, 0}));
}

TEST(ViewTests, MultipleSelection)
{
    ViewHarness<ListView> harness;
    harness.model->fill(100);
    harness.view->setSelectionMode(SelectionMode::Multiple);
    harness.show();
    const auto selected = [&] {
        return indexes(harness.view->selection());
    };
    using Indexes = std::vector<std::size_t>;
    harness.press({50, 30});
    harness.press({50, 90}, modifiers::Shift);
    EXPECT_EQ(selected(), (Indexes{1, 2, 3, 4}));
    harness.press({50, 50}, modifiers::Control);
    harness.press({50, 130}, modifiers::Control);
    EXPECT_EQ(selected(), (Indexes{1, 3, 4, 6}));
    EXPECT_EQ(harness.view->currentIndex(), 6u);
    harness.key(keys::Down, modifiers::Control);
    EXPECT_EQ(selected(), (Indexes{1, 3, 4, 6}));
    harness.key(keys::Space);
    EXPECT_EQ(selected(), (Indexes{1, 3, 4, 6, 7}));
    harness.model->remove(2, 2);
    EXPECT_EQ(selected(), (Indexes{1, 2, 4, 5}));
    harness.key(keys::Down, modifiers::Shift);
    EXPECT_EQ(selected(), (Indexes{5, 6}));
    harness.key(keys::character(U'a'), modifiers::Control);
    EXPECT_EQ(harness.view->selection().size(), 98u);
    EXPECT_EQ(harness.view->selection().ranges().size(), 1u);
    harness.key(keys::Up);
    EXPECT_EQ(selected(), (Indexes{5}));
}

TEST(ViewTests, WithoutSelectionTheKeysScroll)
{
    ViewHarness<ListView> harness;
    harness.model->fill(100);
    harness.view->setSelectionMode(SelectionMode::None);
    harness.show();
    harness.press({50, 50});
    EXPECT_TRUE(harness.view->selection().empty());
    harness.key(keys::Down);
    EXPECT_EQ(harness.view->contentY(), 48);
    harness.key(keys::End);
    EXPECT_EQ(harness.view->contentY(), 1800);
}

TEST(ViewTests, TheRowOfTheFocusStays)
{
    ViewHarness<ListView> harness;
    harness.model->fill(1000);
    harness.show();
    Item& content = *harness.view->rowOf(2)->children()[0];
    content.setFocusPolicy(FocusPolicy::Strong);
    content.forceActiveFocus();
    harness.view->setContentPosition({0, 9000});
    harness.frame();
    harness.check();
    ASSERT_NE(harness.view->rowOf(2), nullptr);
    EXPECT_TRUE(harness.view->rowOf(2)->children()[0]->hasActiveFocus());
    EXPECT_EQ(content.name(), "e2");
}

TEST(ViewTests, ItemsAroundTheRows)
{
    ViewHarness<ListView> harness;
    harness.model->fill(50);
    auto header = std::make_shared<Rectangle>();
    header->setHeight(30);
    harness.view->contentItem().appendChild(header);
    harness.view->setRows(harness.model, std::make_unique<TestFactory>(harness.model, harness.counts));
    auto footer = std::make_shared<Rectangle>();
    footer->setHeight(40);
    harness.view->contentItem().appendChild(footer);
    harness.frame();
    EXPECT_EQ(header->geometry(), (Rect{0, 0, 200, 30}));
    EXPECT_EQ(harness.shown().front(), "e0@30");
    EXPECT_EQ(harness.view->contentHeight(), 30 + 1000 + 40);
    harness.view->setContentPosition({0, 5000});
    harness.frame();
    EXPECT_EQ(footer->mapToScene({0, 0}).y, 160);
    EXPECT_EQ(harness.shown().back(), "e49@140");
    // Empty: the two alone.
    harness.model->fill(0);
    harness.frame();
    EXPECT_EQ(footer->mapToScene({0, 0}).y, 30);
}

TEST(ViewTests, Sections)
{
    ViewHarness<ListView> harness;
    std::vector<Element> elements;

    for (int id = 0; id < 60; ++id) {
        elements.push_back({id, 20, std::string(1, char('A' + id / 10))});
    }

    harness.model->elements = elements;
    harness.view->setSections(true);
    harness.show();
    const auto headers = [&] {
        Shown result;

        for (const auto& child : harness.view->contentItem().children()) {
            if (child->typeName() == "SectionHeader" && child->isVisible()) {
                const Rect rect = child->mapRectToScene(child->boundingRect());

                if (rect.bottom() > 0 && rect.y < 200) {
                    result.push_back(child->children()[0]->name() + "@" + formatNumber(rect.y));
                }
            }
        }

        std::sort(result.begin(), result.end());
        return result;
    };
    EXPECT_EQ(headers(), (Shown{"A@0"}));
    EXPECT_EQ(harness.shown().front(), "e0@10");
    // The title of the rows at the top stays there.
    harness.view->setContentPosition({0, 100});
    harness.frame();
    EXPECT_EQ(headers(), (Shown{"A@0", "B@110"}));
    // The next one pushes it.
    harness.view->setContentPosition({0, 205});
    harness.frame();
    EXPECT_EQ(headers(), (Shown{"A@-5", "B@5"}));
    // Also when its first row is far above.
    harness.view->setContentPosition({0, 830});
    harness.frame();
    EXPECT_EQ(headers().front(), "D@0");
    // A row brought to the top is not under it.
    harness.view->scrollToIndex(25, RowPosition::Start, false);
    harness.frame();
    harness.frame();
    EXPECT_EQ(harness.view->rowOf(25)->mapToScene({0, 0}).y, 10);
    EXPECT_EQ(headers().front(), "C@0");
    // A section that comes to be, and one that goes.
    harness.view->setContentPosition({0, 0});
    harness.model->remove(0, 10);
    harness.frame();
    EXPECT_EQ(headers(), (Shown{"B@0"}));
    EXPECT_TRUE(harness.warnings.empty());
}

TEST(ViewTests, ChangesAreAnimated)
{
    ViewHarness<ListView> harness;
    harness.model->fill(30);
    harness.view->setChangeMotion({0.2, Easing(Ease::Linear)});
    harness.show();
    EXPECT_FALSE(harness.scene.hasAnimations());
    const auto place = [&](std::size_t index) {
        return harness.view->rowOf(index)->mapToScene({0, 0}).y;
    };
    // The rows after the new one go down to make room, it comes in.
    harness.model->insert(2, 1);
    harness.frame();
    EXPECT_NEAR(place(3), 40 + 20.0 / 12, 0.01);
    EXPECT_NEAR(harness.view->rowOf(2)->opacity(), 1.0 / 12, 0.01);

    for (int frame = 0; frame < 5; ++frame) {
        harness.frame();
    }

    EXPECT_NEAR(place(3), 50, 0.01);
    // In the middle of it another one goes: from where they are.
    harness.model->remove(0, 1);
    harness.frame();
    EXPECT_NEAR(place(0), 20 - 20.0 / 12, 0.01);
    EXPECT_NEAR(place(2), 50 - 10.0 / 12, 0.01);
    harness.settle();
    harness.check();
    EXPECT_EQ(place(2), 40);
    EXPECT_EQ(harness.view->rowOf(1)->opacity(), 1);
    EXPECT_EQ(harness.shown().size(), 10u);
    // What fades is not a row any more: a click there takes the one that comes.
    const std::string tree = dumpTree(*harness.view);
    EXPECT_EQ(std::string::npos, tree.find("hidden")) << tree;
}

TEST(ViewTests, ChangesFasterThanTheirAnimation)
{
    // A change at each frame, whose animation would last twelve: each row that goes fades in its own time, and is used
    // again.
    ViewHarness<ListView> harness;
    harness.model->fill(30);
    harness.view->setChangeMotion({0.2, Easing(Ease::Linear)});
    harness.show();
    std::size_t most = 0;

    for (int frame = 0; frame < 300; ++frame) {
        harness.model->remove(1, 1);
        harness.model->insert(3, 1);
        harness.frame();
        most = std::max(most, harness.view->contentItem().children().size());
    }

    EXPECT_LT(most, 60u);
    EXPECT_LT(harness.counts->made, 60);
    harness.settle();
    harness.check();
}

TEST(ViewTests, Grid)
{
    ViewHarness<GridView> harness({210, 200});
    harness.model->fill(1000);
    harness.view->setCellWidth(50);
    harness.view->setCellHeight(40);
    harness.view->setSpacing(4);
    harness.show();
    EXPECT_EQ(harness.view->columns(), 3u);
    EXPECT_EQ(harness.view->rowOf(4)->geometry(), (Rect{54, 44, 50, 40}));
    EXPECT_EQ(harness.view->contentHeight(), 334 * 44 - 4);
    EXPECT_LT(harness.counts->made, 40);
    harness.press({60, 50});
    EXPECT_EQ(harness.view->currentIndex(), 4u);
    harness.key(keys::Right);
    harness.key(keys::Down);
    EXPECT_EQ(harness.view->currentIndex(), 8u);
    harness.key(keys::End);
    harness.key(keys::Up);
    EXPECT_EQ(harness.view->currentIndex(), 996u);
    harness.key(keys::Right);
    harness.key(keys::Down);
    EXPECT_EQ(harness.view->currentIndex(), 999u);
    // Wider: more columns, the row at the top still there.
    harness.view->setContentPosition({0, 440});
    harness.frame();
    EXPECT_EQ(harness.shown().front(), "e30@0");
    harness.view->setWidth(280);
    harness.view->setFillsWidth(true);
    harness.frame();
    EXPECT_EQ(harness.view->columns(), 5u);
    EXPECT_EQ(harness.view->rowOf(30)->mapToScene({0, 0}).y, 0);
    EXPECT_NEAR(harness.view->rowOf(30)->width(), (280 - 16) / 5.0, 0.01);
    EXPECT_TRUE(harness.warnings.empty());
}

TEST(ViewTests, TableColumns)
{
    ViewHarness<TableView> harness({300, 200});
    harness.model->fill(20);
    const auto column = [&](float width, float stretch, float minimum = 30) {
        auto made = std::make_shared<TableColumn>();
        TableColumn::Data data;
        data.width = width;
        data.stretch = stretch;
        data.minimumWidth = minimum;
        made->setData(data);
        harness.view->addColumn(made);
        return made;
    };
    const auto name = column(100, 1);
    const auto size = column(80, 0);
    const auto date = column(80, 2);
    harness.show();
    EXPECT_NEAR(name->actualWidth(), 220 / 3.0, 0.01);
    EXPECT_EQ(size->actualWidth(), 80);
    EXPECT_NEAR(date->x(), 220 / 3.0 + 80, 0.01);
    // The first item of a row is its first cell.
    const Item& cell = *harness.view->rowOf(0)->children()[0];
    EXPECT_NEAR(cell.width(), 220 / 3.0 - 16, 0.01);
    EXPECT_EQ(cell.x(), 8);
    EXPECT_EQ(harness.view->rowOf(0)->height(), 28);
    // Too narrow for them: the table scrolls sideways.
    auto data = size->data();
    data.width = 400;
    size->setData(data);
    harness.frame();
    EXPECT_EQ(name->actualWidth(), 30);
    EXPECT_EQ(harness.view->contentWidth(), 460);
    EXPECT_EQ(harness.view->maximumContentX(), 160);
    harness.press({50, 10});
    harness.key(keys::Right);
    EXPECT_EQ(harness.view->contentX(), 48);
    int sorted = 0;
    harness.view->sortChanged.connect([&] { ++sorted; });
    harness.view->toggleSort(1);
    EXPECT_FALSE(harness.view->sortsDescending());
    harness.view->toggleSort(1);
    EXPECT_TRUE(harness.view->sortsDescending());
    harness.view->toggleSort(0);
    EXPECT_EQ(harness.view->sortColumn(), 0u);
    EXPECT_EQ(sorted, 3);
    EXPECT_TRUE(harness.warnings.empty());
}

} // namespace ikizama::gui::tests
