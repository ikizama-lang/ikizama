#include <gtest/gtest.h>

#include <ikizama/core/common/constant.h>
#include <ikizama/core/common/containerobjects.h>
#include <ikizama/core/common/variant.h>

#include <algorithm>
#include <random>

using namespace ::testing;
using namespace ::ikizama::core::common;

class ConstantTests : public Test
{
public:
    GarbageObjectsListType objects;

    void TearDown() override
    {
        clearGargabeObjectsList(objects);
    }
};

TEST_F(ConstantTests, constantsCanBeCompared)
{
    Constant c1 = createConstant(static_cast<ikiint64_t>(8954392), objects);
    Constant c2 = createConstant(static_cast<ikiint64_t>(8954392), objects);
    Constant c3 = createConstant(static_cast<ikiint64_t>(8954391), objects);
    Constant c4 = createConstant(static_cast<ikireal64_t>(8954391), objects);

    EXPECT_EQ(c1, c2);
    EXPECT_NE(c1, c3);
    EXPECT_NE(c3, c4);

    Constant c5 = createConstant(static_cast<ikibool_t>(true), objects);
    Constant c6 = createConstant(static_cast<ikibool_t>(true), objects);
    Constant c7 = createConstant(static_cast<ikibool_t>(false), objects);

    EXPECT_EQ(c5, c6);
    EXPECT_NE(c6, c7);

    Constant c8 = createConstant(static_cast<ikireal64_t>(6734234143.89), objects);
    Constant c9 = createConstant(static_cast<ikireal64_t>(6734234143.89), objects);
    Constant c10 = createConstant(static_cast<ikireal64_t>(6734234143.90), objects);

    EXPECT_EQ(c8, c9);
    EXPECT_NE(c9, c10);
}

// T88: random additions and removals against a plain list, with hashes that collide.
TEST_F(ConstantTests, MapObjectKeepsItsOrderWithRemovals)
{
    const auto find = [](const MapObject& map, ikiint64_t key) {
        auto search = map.search(static_cast<std::uint64_t>(key % 64));

        for (auto at = map.next(search); at != MapObject::NOT_FOUND; at = map.next(search)) {
            if (map.found(at).first.p.data.as.ikiInt64 == key) {
                return at;
            }
        }

        return MapObject::NOT_FOUND;
    };

    std::mt19937_64 random(88);
    MapObject map;
    std::vector<std::pair<ikiint64_t, ikiint64_t>> expected;

    for (int step = 0; step < 20'000; ++step) {
        // It grows, then it shrinks, in turns.
        const bool adds = random() % 100 < (step / 2'000 % 2 == 0 ? 70U : 30U);
        const auto key = static_cast<ikiint64_t>(random() % 1'000);
        const auto known =
            std::find_if(expected.begin(), expected.end(), [&](const auto& e) { return e.first == key; });
        const auto position = find(map, key);
        ASSERT_EQ(position != MapObject::NOT_FOUND, known != expected.end());

        if (known == expected.end()) {
            if (adds) {
                map.add(createConstant(key, objects),
                        createConstant(static_cast<ikiint64_t>(step), objects),
                        static_cast<std::uint64_t>(key % 64));
                expected.emplace_back(key, step);
            }
        }
        else {
            ASSERT_EQ(map.found(position).second.p.data.as.ikiInt64, known->second);

            if (!adds) {
                map.removeAt(position);
                expected.erase(known);
            }
        }

        ASSERT_EQ(map.size(), expected.size());

        if (!expected.empty()) {
            ASSERT_EQ(map.entryAt(0).first.p.data.as.ikiInt64, expected.front().first);
        }

        if (random() % 200 == 0) {
            ASSERT_EQ(map.entries().size(), expected.size());

            for (std::size_t i = 0; i < expected.size(); ++i) {
                ASSERT_EQ(map.entries()[i].first.p.data.as.ikiInt64, expected[i].first);
                ASSERT_EQ(map.entries()[i].second.p.data.as.ikiInt64, expected[i].second);
            }
        }
    }
}
