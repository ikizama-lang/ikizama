// T67: the questions about a program (`ikizama-dev query`). Every cases/<name>.queries holds one question per line, as on
// the command line (`type main.iki:21:25 --json`; lines starting with `#` are comments); the answers are compared with
// cases/<name>.expected: IKIZAMA_BLESS=1 rewrites it (review the diff). workspace* and components* ask about the workspace
// of the tests of the language server (components*: with the module `ui` of the tests), project* about its project, files*
// about files/.

#include <ikizama/core/common/bytecode.h>
#include <ikizama/core/common/library.h>
#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/core/lsp/protocol.h>
#include <ikizama/core/lsp/server.h>
#include <ikizama/core/stdlib/stdlib.h>
#include <ikizama/query/query.h>
#include <ikizama/tests/global/componentsmodule.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
namespace json = ikizama::core::common::json;
namespace common = ikizama::core::common;
namespace compiler = ikizama::core::compiler;
namespace query = ikizama::query;

namespace {

std::string read(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::erase(text, '\r');
    return text;
}

const fs::path& testsDirectory()
{
    static const fs::path path = IKIZAMA_QUERY_TESTS_DIR;
    return path;
}

fs::path workspace(const std::string& name)
{
    return fs::weakly_canonical(fs::path(IKIZAMA_LSP_TESTS_DIR) / name);
}

std::vector<fs::path> cases()
{
    std::vector<fs::path> paths;

    for (const auto& entry : fs::directory_iterator(testsDirectory() / "cases")) {
        if (entry.path().extension() == ".queries") {
            paths.push_back(entry.path());
        }
    }

    std::sort(paths.begin(), paths.end());
    return paths;
}

// The questions are asked from a folder, as on the command line.
class CurrentPath
{
public:
    explicit CurrentPath(const fs::path& path) : m_previous(fs::current_path())
    {
        fs::current_path(path);
    }

    ~CurrentPath()
    {
        fs::current_path(m_previous);
    }

    CurrentPath(const CurrentPath&) = delete;
    CurrentPath& operator=(const CurrentPath&) = delete;

private:
    fs::path m_previous;
};

// `<question> <target> [<name>] [--all] [--json]`; a name can have spaces.
query::Request request(const std::string& line, bool& asJson)
{
    std::istringstream words(line);
    std::string question;
    std::string target;
    words >> question >> target;
    query::Request request;
    request.question = query::questionNamed(question).value();
    request.target = query::Target::parse(target);
    asJson = false;

    for (std::string word; words >> word;) {
        if (word == "--json") {
            asJson = true;
        }
        else if (word == "--all") {
            request.all = true;
        }
        else {
            request.name += (request.name.empty() ? "" : " ") + word;
        }
    }

    return request;
}

query::Answer ask(query::Question question, const std::string& target, const query::Options& options)
{
    query::Request request;
    request.question = question;
    request.target.file = target;
    return query::ask(request, options);
}

std::string compiledLibrary(const std::string& name, const std::string& text)
{
    compiler::CompilationOptions options;
    options.libraryName = name;
    const auto compilation =
        compiler::compileProgram(name + ".iki", name + ".iki", text, compiler::MemoryModuleLoader{}, options);

    if (!compilation.succeeded()) {
        return {};
    }

    const common::BytecodeWriter::Options writer{true, name + ".iki", {}, common::LibraryInfo{name, "1.0.0"}};
    const auto bytes = common::BytecodeWriter(writer).write(*compilation.script);
    return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

// What an outline leaves out, written back: a program that the parser takes.
std::string withBodies(const std::string& outline)
{
    std::istringstream lines(outline);
    std::string text;

    for (std::string line; std::getline(lines, line);) {
        const auto start = line.find_first_not_of(' ');

        if (start != std::string::npos && !line.substr(start).starts_with("//")) {
            const auto isFunction =
                std::regex_search(line, std::regex(R"(^ *((private|protected|static|override|export) )*fun )"));

            if (isFunction && line.ends_with(";")) {
                line.back() = ' ';
                line += "{ panic \"\"; }";
            }

            line = std::regex_replace(line, std::regex(R"(= \.\.\.)"), "= none");
            // As `println` writes them: the language has no exponents, and the smallest integer is not a literal.
            line = std::regex_replace(line, std::regex(R"([0-9.]+e[-+][0-9]+|-9223372036854775808)"), "1.0");
        }

        text += line + "\n";
    }

    return text;
}

void expectParsed(const std::string& outline, const std::string& name)
{
    ASSERT_FALSE(outline.empty()) << name;
    compiler::CompilationOptions options;
    options.parseOnly = true;
    const auto file = name + (outline.find("component ") != std::string::npos ? ".ikui" : ".iki");
    const auto compilation =
        compiler::compileProgram(file, file, withBodies(outline), compiler::MemoryModuleLoader{}, options);

    for (const auto& diagnostic : compilation.diagnostics.diagnostics()) {
        ADD_FAILURE() << name << ": " << diagnostic.message << "\n" << withBodies(outline);
        break;
    }
}

class QueryCases : public testing::TestWithParam<fs::path>
{
};

} // namespace

TEST_P(QueryCases, run)
{
    const auto name = GetParam().stem().string();
    const CurrentPath current(name.starts_with("files")     ? testsDirectory() / "files"
                              : name.starts_with("project") ? workspace("project")
                                                            : workspace("workspace"));
    query::Options options;
    options.folder = ".";

    if (name.starts_with("components")) {
        options.natives = &ikizama::tests::componentsRegistry();
    }

    std::istringstream lines(read(GetParam()));
    std::string output;

    for (std::string line; std::getline(lines, line);) {
        if (line.empty() || line.starts_with("#")) {
            continue;
        }

        bool asJson = false;
        const auto asked = request(line, asJson);
        const auto answer = query::ask(asked, options);
        output += "$ " + line + "\n";

        if (asJson) {
            output += answer.json(asked).dump() + "\n";
            continue;
        }

        output += answer.text;
        EXPECT_EQ(answer.status == query::Answer::Status::Found, answer.message.empty()) << line;
        EXPECT_EQ(answer.message.empty(), !answer.text.empty()) << line;

        if (!answer.message.empty()) {
            output += "error: " + answer.message + "\n";
        }

        if (answer.errors > 0) {
            output += "errors: " + std::to_string(answer.errors) + "\n";
        }

        if (!answer.projectError.empty()) {
            output += "project error: " + answer.projectError + "\n";
        }
    }

    auto expected = GetParam();
    expected.replace_extension(".expected");

    if (const char* bless = std::getenv("IKIZAMA_BLESS"); bless && std::string(bless) == "1") {
        std::ofstream(expected, std::ios::binary) << output;
        return;
    }

    ASSERT_TRUE(fs::exists(expected)) << "missing " << expected << " (run with IKIZAMA_BLESS=1)";
    EXPECT_EQ(output, read(expected)) << name;
}

INSTANTIATE_TEST_SUITE_P(Queries, QueryCases, testing::ValuesIn(cases()), [](const auto& info) {
    return info.param.stem().string();
});

TEST(QueryTests, Targets)
{
    const auto parsed = query::Target::parse("a/main.iki:12:5");
    EXPECT_EQ(parsed.file, "a/main.iki");
    ASSERT_TRUE(parsed.position);
    EXPECT_EQ(parsed.position->line, 12);
    EXPECT_EQ(parsed.position->column, 5);

    EXPECT_EQ(query::Target::parse("C:\\a.iki:3:1").file, "C:\\a.iki");
    EXPECT_EQ(query::Target::parse("C:\\a.iki").file, "C:\\a.iki");
    EXPECT_FALSE(query::Target::parse("C:\\a.iki").position);
    EXPECT_EQ(query::Target::parse("strings").file, "strings");

    for (const auto* wrong : {"main.iki:12", "main.iki:0:1", "main.iki:1:0", "main.iki:1:99999999999"}) {
        EXPECT_THROW((void)query::Target::parse(wrong), std::invalid_argument) << wrong;
    }
}

TEST(QueryTests, QuestionsHaveNames)
{
    for (const auto* name :
         {"type", "definition", "references", "symbols", "members", "signature", "visible", "outline"}) {
        const auto question = query::questionNamed(name);
        ASSERT_TRUE(question) << name;
        EXPECT_STREQ(query::questionName(*question), name);
    }

    EXPECT_FALSE(query::questionNamed("types"));
}

// The outline of every library of the language is in the syntax of the language, but for what it leaves out.
TEST(QueryTests, OutlinesOfTheStandardLibraryAreIkizama)
{
    for (const auto& name : ikizama::core::stdlib::standardLibrary().moduleNames()) {
        const auto answer = ask(query::Question::Outline, name, {});
        ASSERT_EQ(answer.status, query::Answer::Status::Found) << name << ": " << answer.message;
        expectParsed(answer.text, name);
        // The hidden functions of the compiler are not declarations.
        EXPECT_EQ(answer.text.find("fun $"), std::string::npos) << name;
    }
}

// T68: the interface of a library in the notation of docs/ai-reference.md: an outline without what a reader does not need
// (documentation, `fun`, `;`, the fields one by one).
std::string compactOutline(const std::string& outline)
{
    std::istringstream lines(outline);
    std::string text;
    std::string enumeration;
    std::string fields;
    const auto replaceAll = [](std::string& line, const std::string& from, const std::string& to) {
        for (auto at = line.find(from); at != std::string::npos; at = line.find(from, at + to.size())) {
            line.replace(at, from.size(), to);
        }
    };
    const auto writeFields = [&] {
        if (!fields.empty()) {
            text += "  " + std::exchange(fields, {}) + "\n";
        }
    };

    for (std::string line; std::getline(lines, line);) {
        const auto start = line.find_first_not_of(' ');

        if (start == std::string::npos || line.compare(start, 2, "//") == 0 || line.compare(start, 2, "#[") == 0) {
            continue;
        }

        auto code = line.substr(start);

        if (!enumeration.empty() || code.starts_with("enum ")) {
            enumeration += (enumeration.empty() ? "" : " ") + code;

            if (code == "}") {
                text += std::exchange(enumeration, {}) + "\n";
            }

            continue;
        }

        replaceAll(code, "fun ", "");
        replaceAll(code, " : ", ": ");

        if (code.ends_with(";")) {
            code.pop_back();
        }

        if (code.starts_with("public const ") || code.starts_with("public var ")) {
            fields += (fields.empty() ? "" : "; ") + code.substr(std::string("public ").size());
            continue;
        }

        writeFields();
        text += (start > 0 ? "  " : "") + code + "\n";
    }

    return text;
}

// T68: the end of docs/ai-reference.md has every library, as it is.
TEST(QueryTests, TheReferenceForAssistantsHasTheLibraries)
{
    const fs::path path = IKIZAMA_DOCS_DIR "/ai-reference.md";
    const std::string marker = "<!-- signatures -->\n";
    const auto text = read(path);
    const auto end = text.find(marker);
    ASSERT_NE(end, std::string::npos);
    auto expected = text.substr(0, end) + marker;

    for (const auto& name : ikizama::core::stdlib::standardLibrary().moduleNames()) {
        const auto answer = ask(query::Question::Outline, name, {});
        ASSERT_EQ(answer.status, query::Answer::Status::Found) << name;
        expected += "\n### `" + name + "`\n\n```text\n" + compactOutline(answer.text) + "```\n";
    }

    if (const char* bless = std::getenv("IKIZAMA_BLESS"); bless && std::string(bless) == "1") {
        std::ofstream(path, std::ios::binary) << expected;
        return;
    }

    EXPECT_TRUE(text == expected) << "a library has changed: run with IKIZAMA_BLESS=1 to update it";
}

// A compiled library tells the same as its source, but for the values it does not keep.
TEST(QueryTests, OutlineOfACompiledLibrary)
{
    const auto source = read(testsDirectory() / "files" / "sample.iki");
    const auto bytes = compiledLibrary("sample", source);
    ASSERT_FALSE(bytes.empty());
    compiler::MemoryModuleLoader files;
    files.add("sample.iki", source);
    files.add("libs/sample.ikl", bytes);
    files.add("libs/broken.ikl", bytes.substr(0, bytes.size() / 2));
    files.add("libs/text.ikl", "hello");
    query::Options options;
    options.loader = &files;

    const auto fromSource = ask(query::Question::Outline, "sample.iki", options);
    const auto compiled = ask(query::Question::Outline, "libs/sample.ikl", options);
    ASSERT_EQ(fromSource.status, query::Answer::Status::Found) << fromSource.message;
    ASSERT_EQ(compiled.status, query::Answer::Status::Found) << compiled.message;
    expectParsed(fromSource.text, "sample");
    expectParsed(compiled.text, "sample");

    // The same lines, whatever their order.
    const auto declarations = [](const std::string& text) {
        std::istringstream lines(
            std::regex_replace(text, std::regex(R"(export |sample::| = (\.\.\.|[0-9]+|"[^"]*"))"), ""));
        std::multiset<std::string> result;

        for (std::string line; std::getline(lines, line);) {
            if (!line.empty()) {
                result.insert(line);
            }
        }

        return result;
    };
    auto expected = declarations(fromSource.text);
    // The compiled libraries do not have the aliases of the types.
    EXPECT_EQ(expected.erase("typename Ids = list<int>;"), 1U);
    EXPECT_EQ(expected, declarations(compiled.text)) << compiled.text;

    for (const auto* broken : {"libs/broken.ikl", "libs/text.ikl"}) {
        EXPECT_EQ(ask(query::Question::Outline, broken, options).status, query::Answer::Status::InvalidLibrary)
            << broken;
    }

    EXPECT_EQ(ask(query::Question::Outline, "libs/none.ikl", options).status, query::Answer::Status::Unreadable);
}

// The answers are those of the language server, for every place of the files of its workspace.
TEST(QueryTests, SameAnswersAsTheLanguageServer)
{
    const auto root = workspace("workspace");
    const CurrentPath current(root);
    json::Value received;
    ikizama::core::lsp::Server server([&received](const json::Value& message) {
        if (message["id"].asInteger() == 7) {
            received = message["result"];
        }
    });
    server.handle(json::parse(R"({"jsonrpc":"2.0","id":0,"method":"initialize","params":{"capabilities":{}}})"));
    query::Options options;
    options.folder = ".";
    int compared = 0;

    for (const std::string name : {"main.iki", "geo.iki", "errors.iki"}) {
        const auto uri = ikizama::core::lsp::pathToUri(root / name);
        const auto text = read(root / name);
        server.handle(json::Value::makeObject(
            {{"jsonrpc", "2.0"},
             {"method", "textDocument/didOpen"},
             {"params",
              json::Value::makeObject(
                  {{"textDocument",
                    json::Value::makeObject(
                        {{"uri", uri}, {"languageId", "ikizama"}, {"version", 1}, {"text", text}})}})}}));
        server.compilePending();

        const auto ask = [&](const std::string& method, int line, int column) {
            received = json::Value();
            server.handle(json::Value::makeObject(
                {{"jsonrpc", "2.0"},
                 {"id", 7},
                 {"method", method},
                 {"params",
                  json::Value::makeObject(
                      {{"textDocument", json::Value::makeObject({{"uri", uri}})},
                       {"context", json::Value::makeObject({{"includeDeclaration", true}})},
                       {"position", json::Value::makeObject({{"line", line - 1}, {"character", column - 1}})}})}}));
            return received;
        };
        // `<uri> <range>` of the places of an answer.
        const auto place = [&](const json::Value& value, bool ofQuery) {
            const auto file =
                ofQuery ? ikizama::core::lsp::pathToUri(root / value["file"].asString()) : value["uri"].asString();
            return file + " " + value["range"].dump();
        };

        std::istringstream lines(text);
        int line = 0;

        for (std::string content; std::getline(lines, content);) {
            ++line;

            // The start of each word: the answers do not change inside it.
            for (std::size_t i = 0; i < content.size(); ++i) {
                const auto isWord = [&](std::size_t at) {
                    return std::isalnum(static_cast<unsigned char>(content[at])) != 0;
                };

                if (!isWord(i) || (i > 0 && isWord(i - 1))) {
                    continue;
                }

                const auto column = static_cast<int>(i) + 1;
                query::Request request;
                request.target = {name, query::Position{line, column}};
                const auto where = name + ":" + std::to_string(line) + ":" + std::to_string(column);

                request.question = query::Question::References;
                std::multiset<std::string> asked;
                std::multiset<std::string> expected;
                const auto references = query::ask(request, options);

                for (const auto& each : references.value["references"].asArray()) {
                    asked.insert(place(each, true));
                }

                const auto known = ask("textDocument/references", line, column);

                for (const auto& each : known.asArray()) {
                    expected.insert(place(each, false));
                }

                EXPECT_EQ(asked, expected) << where;

                request.question = query::Question::Definition;
                const auto definition = query::ask(request, options);
                auto location = ask("textDocument/definition", line, column);

                if (location.isArray() && !location.asArray().empty()) {
                    location = json::Value(location.asArray().front());
                }

                const auto kind = definition.value["kind"].asString();

                // The editor stays on the `import` of a library or of a module, the question says what it is.
                if (kind == "library" || kind == "module") {
                    continue;
                }

                if (location["uri"].isString()) {
                    ++compared;
                    EXPECT_EQ(place(definition.value, true), place(location, false)) << where;
                }
                else {
                    EXPECT_FALSE(definition.value["file"].isString()) << where << " " << definition.text;
                }
            }
        }
    }

    EXPECT_GT(compared, 30);
}
