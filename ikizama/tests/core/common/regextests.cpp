// T44: the engine of the regular expressions (common/regex.h). The module `regex` is tested by the programs of
// tests/programs/stdlib.

#include <ikizama/core/common/regex.h>

#include <gtest/gtest.h>

#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

using namespace ikizama::core::common;

namespace {

std::shared_ptr<const Regex> compiled(std::string_view pattern, const RegexOptions& options = {})
{
    auto result = Regex::compile(pattern, options);
    const auto* regex = std::get_if<std::shared_ptr<const Regex>>(&result);
    return regex ? *regex : nullptr;
}

std::string replaced(std::string_view pattern, std::string_view text, std::string_view with)
{
    const auto regex = compiled(pattern);
    const auto replacement = RegexReplacement::parse(with, *regex);

    if (const auto* problem = std::get_if<std::string>(&replacement)) {
        return "error: " + *problem;
    }

    RegexSearch search(regex, text);
    std::string out;

    while (search.find()) {
        std::get<RegexReplacement>(replacement).append(out, search);
        out += ';';
    }

    return out;
}

} // namespace

TEST(RegexTests, problemsAndTheirPlaces)
{
    const std::vector<std::pair<const char*, int>> cases = {
        {"(a", 0},
        {"a(b(c)", 1},
        {"[a", 0},
        {"[a(", 0},
        {"x\\([(]\\Q(\\E(", 11},
        {"a)", 1},
        {"*", 0},
        {"[z-a]", 3},
        {"a{2,1}", 5},
        {"\\q", 1},
        {"a\n(b", 2},
        {"a\r\n\\q", 4},
        {"花👍\\q", 4},
        {"(a)\\2", 4},
        {"(", 0},
    };

    for (const auto& [pattern, offset] : cases) {
        const auto result = Regex::compile(std::string_view(pattern));
        const auto* problem = std::get_if<RegexProblem>(&result);
        ASSERT_NE(problem, nullptr) << pattern;
        EXPECT_FALSE(problem->message.empty()) << pattern;
        EXPECT_EQ(problem->offset, offset) << pattern;
    }
}

// Whatever the pattern, the place of the problem is in it.
TEST(RegexTests, everyShortPatternIsReadOrRefused)
{
    const std::string_view characters = "a\\([{*?)]}|^-:<,2Q\n";
    std::string pattern(4, ' ');

    for (std::size_t n = 0; n < characters.size() * characters.size() * characters.size() * characters.size(); ++n) {
        auto rest = n;

        for (auto& c : pattern) {
            c = characters[rest % characters.size()];
            rest /= characters.size();
        }

        const auto result = Regex::compile(std::string_view(pattern));

        if (const auto* problem = std::get_if<RegexProblem>(&result)) {
            ASSERT_GE(problem->offset, 0) << pattern;
            ASSERT_LE(problem->offset, 4) << pattern;
        }
    }
}

TEST(RegexTests, groups)
{
    const auto regex = compiled("(?<first>a)(b)?|c");
    ASSERT_TRUE(regex);
    EXPECT_EQ(regex->groupCount(), 2);
    EXPECT_EQ(regex->groupNumber("first"), 1);
    EXPECT_EQ(regex->groupNumber("second"), std::nullopt);
    EXPECT_EQ(regex->groupNumber(""), std::nullopt);
    RegexSearch search(regex, "xac");
    ASSERT_TRUE(search.find());
    EXPECT_EQ(search.group(0), "a");
    EXPECT_EQ(search.group(1), "a");
    EXPECT_EQ(search.group(2), std::nullopt);
    ASSERT_TRUE(search.find());
    EXPECT_EQ(search.group(1), std::nullopt);
    EXPECT_FALSE(search.find());
}

TEST(RegexTests, options)
{
    EXPECT_FALSE(RegexSearch(compiled("a"), "A").find());
    EXPECT_TRUE(RegexSearch(compiled("a", {.ignoreCase = true}), "A").find());
    EXPECT_FALSE(RegexSearch(compiled("^b"), "a\nb").find());
    EXPECT_TRUE(RegexSearch(compiled("^b", {.multiline = true}), "a\nb").find());
    EXPECT_FALSE(RegexSearch(compiled("a.b"), "a\nb").find());
    EXPECT_TRUE(RegexSearch(compiled("a.b", {.dotAll = true}), "a\nb").find());
}

TEST(RegexTests, replacements)
{
    EXPECT_EQ(replaced("(a)(?<n>b)?", "ab a", "[$1$2]"), "[ab];[a];");
    EXPECT_EQ(replaced("(a)(?<n>b)?", "ab", "${n}${1}$0$$1"), "baab$1;");
    EXPECT_EQ(replaced("(a)", "a", "$10 ${1}0 $00"), "a0 a0 a0;");
    EXPECT_EQ(replaced("(a)(b)(c)(d)(e)(f)(g)(h)(i)(j)", "abcdefghij", "$10$11"), "ja1;");

    for (const char* with : {"$2", "${m}", "${2}", "${}", "${99999999999}", "$", "$x", "${1", "a$ b"}) {
        EXPECT_TRUE(replaced("(a)", "a", with).starts_with("error: ")) << with;
    }
}

TEST(RegexTests, escaped)
{
    std::string all = "花";

    for (char c = 1; c < 127; ++c) {
        all += c;
    }

    EXPECT_TRUE(RegexSearch(compiled(escapeRegex(all)), all).matches());
    EXPECT_TRUE(RegexSearch(compiled("[" + escapeRegex("^a-b]&&[") + "]+"), "^-]&[").matches());
    EXPECT_EQ(escapeRegex("a.b"), "a\\.b");
}

// What the step function throws ends a search that would not end.
TEST(RegexTests, stepsStopASearch)
{
    int steps = 0;
    RegexSearch search(compiled("(a+)+b"), std::string(60, 'a'), [&steps] {
        if (++steps == 20) {
            throw std::runtime_error("enough");
        }
    });
    EXPECT_THROW((void)search.find(), std::runtime_error);
    EXPECT_EQ(steps, 20);
    EXPECT_THROW((void)RegexSearch(compiled("(?:a|b)*"), std::string(20'000'000, 'a')).matches(), RegexTooComplex);
}
