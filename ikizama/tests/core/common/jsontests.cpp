// T51: the JSON values of the language server.

#include <ikizama/core/common/json.h>

#include <gtest/gtest.h>

using namespace ikizama::core::common;
using json::Value;

TEST(JsonTests, ParsesEveryKind)
{
    const auto value =
        json::parse(R"( {"a": null, "b": true, "c": false, "d": -12, "e": 1.5e3, "f": "x\"\\\/\n\u00e9\ud83d\ude00",
                         "g": [1, [2, {}], []], "h": {"i": {"j": 0}}} )");
    EXPECT_TRUE(value["a"].isNull());
    EXPECT_TRUE(value["b"].asBool());
    EXPECT_FALSE(value["c"].asBool(true));
    EXPECT_EQ(value["d"].kind(), Value::Kind::Integer);
    EXPECT_EQ(value["d"].asInteger(), -12);
    EXPECT_EQ(value["e"].kind(), Value::Kind::Double);
    EXPECT_EQ(value["e"].asDouble(), 1500.0);
    EXPECT_EQ(value["f"].asString(), "x\"\\/\n\xC3\xA9\xF0\x9F\x98\x80");
    EXPECT_EQ(value["g"].asArray().size(), 3u);
    EXPECT_EQ(value["g"][1][0].asInteger(), 2);
    EXPECT_EQ(value["h"]["i"]["j"].asInteger(7), 0);
    // Missing members and wrong kinds give null values and the fallbacks.
    EXPECT_TRUE(value["missing"]["deeper"].isNull());
    EXPECT_EQ(value["f"].asInteger(5), 5);
    EXPECT_EQ(value["g"][10].asString(), "");
}

TEST(JsonTests, DumpsCompactAndInOrder)
{
    auto value = Value::makeObject({{"z", 1}, {"a", Value::makeArray({true, nullptr, "s\t"})}});
    value.set("m", 2.5);
    value.set("z", "replaced");
    EXPECT_EQ(value.dump(), R"({"z":"replaced","a":[true,null,"s\t"],"m":2.5})");
    EXPECT_EQ(json::parse(value.dump()), value);
    EXPECT_EQ(Value(std::string("\x01")).dump(), "\"\\u0001\"");
    EXPECT_EQ(Value(static_cast<std::int64_t>(9007199254740993)).dump(), "9007199254740993");
}

TEST(JsonTests, RejectsInvalidTexts)
{
    for (const char* text :
         {"", "{", "[1,]", "{\"a\" 1}", "\"open", "tru", "01x", "[1] 2", "{\"a\":}", "\"\\q\"", "\"\x01\"", "-"}) {
        EXPECT_THROW(std::ignore = json::parse(text), json::ParseError) << text;
    }

    EXPECT_THROW(std::ignore = json::parse(std::string(600, '[') + std::string(600, ']')), json::ParseError);
}

// T44d: RFC 8259 numbers: no leading zeros, nothing beyond the range of a double; the position of the error.
TEST(JsonTests, RejectsLeadingZerosAndNumbersOutOfRange)
{
    for (const char* text : {"01", "-01", "00.5", "1e999", "-1e999", "[1, 1e400]"}) {
        EXPECT_THROW(std::ignore = json::parse(text), json::ParseError) << text;
    }

    EXPECT_EQ(json::parse("0").asInteger(), 0);
    EXPECT_EQ(json::parse("-0.5").asDouble(), -0.5);
    EXPECT_EQ(json::parse("0e5").asDouble(), 0.0);

    try {
        std::ignore = json::parse("[1, 007]");
        FAIL();
    } catch (const json::ParseError& error) {
        EXPECT_EQ(error.position(), 4u);
    }
}

TEST(JsonTests, ReportsTheCharacterOfAnError)
{
    const auto positionOf = [](const char* text) -> std::size_t {
        try {
            std::ignore = json::parse(text);
        } catch (const json::ParseError& error) {
            return error.position();
        }

        return std::string::npos;
    };
    EXPECT_EQ(positionOf("\"ab\ncd\""), 3u);
    EXPECT_EQ(positionOf("\"ab\\x\""), 3u);
}
