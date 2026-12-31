// T47: the incremental garbage collector, driven by hand: the colors, the write barrier, the phases, whole collections.
#include <ikizama/core/common/containerobjects.h>
#include <ikizama/core/vm/heap.h>

#include <gtest/gtest.h>

#include <vector>

using namespace ::ikizama::core::common;
using ::ikizama::core::vm::Heap;

namespace {

Constant objectValue(ikiobject* object)
{
    Constant c = createConstant();
    c.p.data.type = ConstantType::IkiObject;
    c.p.data.as.ikiObject = object;
    return c;
}

ikiobject* makeString(Heap& heap, const char* text)
{
    return createConstant(RawString(text), heap.objects(), IkiObjectType::RawString).p.data.as.ikiObject;
}

// A heap whose only root is a list of lists (the stress mode Incremental: steps of a few objects).
struct Fixture
{
    Fixture()
    {
        heap.setStressMode(Heap::Stress::Incremental);
        root = heap.allocate<ListObject>();

        for (int i = 0; i < 10; ++i) {
            root->items().push_back(objectValue(heap.allocate<ListObject>()));
        }
    }

    void step()
    {
        heap.step(roots);
    }

    void finishCycle()
    {
        while (heap.phase() != Heap::Phase::Idle) {
            step();
        }
    }

    Heap heap;
    ListObject* root = nullptr;
    Heap::RootMarker roots = [this] {
        heap.mark(root);
    };
};

} // namespace

TEST(GcTests, aStepTracesOnlyPartOfTheHeap)
{
    Fixture f;
    f.step();
    EXPECT_EQ(f.heap.phase(), Heap::Phase::Propagate);
    EXPECT_EQ(f.root->mark(), GarbageMarkType::BLACK);
    std::size_t gray = 0;

    for (const auto& item : f.root->items()) {
        gray += item.p.data.as.ikiObject->mark() == GarbageMarkType::GRAY ? 1 : 0;
    }

    EXPECT_GT(gray, 0U);
    EXPECT_FALSE(f.heap.checkColors().has_value());

    f.finishCycle();
    EXPECT_EQ(f.heap.size(), 11U);
    EXPECT_EQ(f.heap.statistics().cycles, 1U);
    EXPECT_GT(f.heap.statistics().steps, 1U);
    // The survivors are white again for the next cycle.
    EXPECT_EQ(f.root->mark(), GarbageMarkType::WHITE);
}

TEST(GcTests, aBlackObjectThatGetsAWhiteReferenceIsTracedAgain)
{
    Fixture f;
    f.step();
    ASSERT_EQ(f.root->mark(), GarbageMarkType::BLACK);

    // A string made during the marking (white), only referred to by the black root.
    auto* late = makeString(f.heap, "late");
    f.root->items().push_back(objectValue(late));
    const auto violation = f.heap.checkColors();
    ASSERT_TRUE(violation.has_value());
    EXPECT_EQ(*violation, "a black List refers to a white RawString");

    f.heap.barrier(f.root);
    EXPECT_EQ(f.root->mark(), GarbageMarkType::GRAY);
    EXPECT_FALSE(f.heap.checkColors().has_value());

    f.finishCycle();
    EXPECT_EQ(f.heap.statistics().freed, 0U);
    EXPECT_EQ(f.heap.size(), 12U);
    EXPECT_EQ(*late->toRawStringPtr(), RawString("late"));
}

TEST(GcTests, theBarrierDoesNothingOutsideTheMarking)
{
    Fixture f;
    // Idle: everything is white.
    f.heap.barrier(f.root);
    EXPECT_EQ(f.root->mark(), GarbageMarkType::WHITE);

    // Sweeping: the survivors not swept yet are black (the last list made is swept last), and stay so.
    auto* last = f.root->items().back().p.data.as.ikiObject;

    while (f.heap.phase() != Heap::Phase::Sweep) {
        f.step();
    }

    ASSERT_EQ(last->mark(), GarbageMarkType::BLACK);
    f.heap.barrier(last);
    EXPECT_EQ(last->mark(), GarbageMarkType::BLACK);
    f.finishCycle();
    EXPECT_EQ(last->mark(), GarbageMarkType::WHITE);
}

TEST(GcTests, garbageIsFreedByTheCycleThatFindsItUnreachable)
{
    Fixture f;
    f.step();
    // Dropped from the root while the cycle runs: the root was traced before (its lists are reached, kept until the
    // next cycle).
    f.root->items().clear();
    // Made and dropped during the marking: never reached.
    std::ignore = makeString(f.heap, "garbage");
    f.finishCycle();
    EXPECT_EQ(f.heap.statistics().freed, 1U);
    EXPECT_EQ(f.heap.size(), 11U);

    f.step();
    f.finishCycle();
    EXPECT_EQ(f.heap.statistics().freed, 11U);
    EXPECT_EQ(f.heap.size(), 1U);
}

TEST(GcTests, objectsMadeWhileSweepingSurviveTheCycle)
{
    Fixture f;

    while (f.heap.phase() != Heap::Phase::Sweep) {
        f.step();
    }

    std::ignore = makeString(f.heap, "made while sweeping");
    f.finishCycle();
    EXPECT_EQ(f.heap.size(), 12U);
    // Garbage for the next cycle.
    EXPECT_EQ(f.heap.collect(f.roots), 1U);
    EXPECT_EQ(f.heap.size(), 11U);
}

TEST(GcTests, aWholeCollectionFinishesTheCycleInProgress)
{
    Fixture f;
    f.step();
    ASSERT_EQ(f.heap.phase(), Heap::Phase::Propagate);
    f.root->items().resize(5, createConstant());
    // The cycle in progress had reached the lists dropped: the new cycle frees them.
    EXPECT_EQ(f.heap.collect(f.roots), 5U);
    EXPECT_EQ(f.heap.phase(), Heap::Phase::Idle);
    EXPECT_EQ(f.heap.size(), 6U);
}

TEST(GcTests, objectsCanBeIteratedAfterTheSweepIsFinished)
{
    Fixture f;
    f.root->items().resize(2, createConstant());

    while (f.heap.phase() != Heap::Phase::Sweep) {
        f.step();
    }

    f.heap.finishSweep();
    EXPECT_EQ(f.heap.phase(), Heap::Phase::Idle);
    std::size_t lists = 0;

    for (const auto* object : f.heap.objects()) {
        lists += object->type() == IkiObjectType::List ? 1 : 0;
    }

    EXPECT_EQ(lists, 3U);
}

TEST(GcTests, theCycleStartsAfterThePauseAndStepsFollowTheAllocation)
{
    Heap heap;
    std::vector<ikiobject*> kept;
    const Heap::RootMarker roots = [&] {
        for (auto* object : kept) {
            heap.mark(object);
        }
    };

    // Below the first threshold: no step.
    while (heap.bytes() + 1024 < Heap::INITIAL_THRESHOLD) {
        kept.push_back(makeString(heap, "a string long enough to be on the heap of the C++ library"));
        ASSERT_FALSE(heap.shouldStep());
    }

    while (!heap.shouldStep()) {
        kept.push_back(makeString(heap, "a string long enough to be on the heap of the C++ library"));
    }

    heap.step(roots);
    EXPECT_EQ(heap.phase(), Heap::Phase::Propagate);
    // A step is not a whole cycle: the next comes after STEP_SIZE bytes.
    EXPECT_FALSE(heap.shouldStep());

    while (heap.phase() != Heap::Phase::Idle) {
        while (!heap.shouldStep()) {
            std::ignore = makeString(heap, "garbage long enough to be on the heap of the C++ library");
        }

        heap.step(roots);
    }

    // The cycle ended before the heap doubled; the next starts at twice the bytes alive.
    EXPECT_EQ(heap.statistics().cycles, 1U);
    EXPECT_LT(heap.statistics().peakBytes, 2 * Heap::INITIAL_THRESHOLD);
    EXPECT_FALSE(heap.shouldStep());
    std::size_t kept_ = 0;

    for (const auto* object : heap.objects()) {
        kept_ += object->type() == IkiObjectType::RawString ? 1 : 0;
    }

    EXPECT_GE(kept_, kept.size());
}

TEST(GcTests, aMemoryLimitMakesAStepRunAtOnce)
{
    Heap heap;
    heap.setByteLimit(4096);

    while (!heap.shouldStep()) {
        std::ignore = makeString(heap, "x");
    }

    EXPECT_GT(heap.bytes(), 4096U);
    EXPECT_LT(heap.bytes(), Heap::INITIAL_THRESHOLD);
    EXPECT_GT(heap.collect([] {}), 0U);
    EXPECT_EQ(heap.bytes(), 0U);
}

TEST(GcTests, theGrowthOfContainersIsCounted)
{
    Heap heap;
    const auto before = heap.bytes();
    heap.grew(1000);
    EXPECT_EQ(heap.bytes(), before + 1000);
    // A sweep measures the objects again.
    auto* list = heap.allocate<ListObject>();
    list->items().resize(100, createConstant());
    heap.grew(100 * sizeof(Constant));
    heap.collect([&] { heap.mark(list); });
    EXPECT_EQ(heap.bytes(), list->memorySize());
}
