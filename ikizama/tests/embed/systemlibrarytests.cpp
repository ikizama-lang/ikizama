// T44b: the modules of the standard library that reach outside the VM, run as an application runs them: `fs` on files
// of a temporary folder (with names that are not ASCII), `io` on the input and the error stream of Options, `os` with
// the arguments and the environment, os::exit as Error::Kind::Exit. The modules that stay inside the VM (`path`,
// `encoding`, `hash`, `args`) are tested by the programs of tests/programs/stdlib.

#include <ikizama/embed.h>
#include <ikizama/core/stdlib/stdlib.h>

#include <gtest/gtest.h>

#include <unicode/timezone.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace ::ikizama::embed;

namespace fs = std::filesystem;

namespace {

std::string utf8(const fs::path& path)
{
    const auto text = path.u8string();
    return std::string(text.begin(), text.end());
}

fs::path fromUtf8(const std::string& text)
{
    return fs::path(std::u8string(text.begin(), text.end()));
}

std::string readFile(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

void writeFile(const fs::path& path, const std::string& bytes)
{
    std::ofstream(path, std::ios::binary) << bytes;
}

struct Outcome
{
    std::string output;
    std::string errorOutput;
    std::optional<Error> error;
};

class SystemLibraryTests : public ::testing::Test
{
protected:
    void SetUp() override
    {
        m_root = fs::temp_directory_path() / fromUtf8("ikizama-system-läbrary 日本");
        fs::remove_all(m_root);
        fs::create_directories(m_root);
        m_root = fs::canonical(m_root);
    }

    void TearDown() override
    {
        std::error_code ignored;
        fs::remove_all(m_root, ignored);
    }

    // Runs a script with every permission on the temporary folder (or the ones given); os::args() is the folder (as
    // written by the platform), then the arguments given.
    Outcome run(const std::string& source,
                std::optional<Permissions> permissions = std::nullopt,
                std::istream* input = nullptr,
                std::vector<std::string> arguments = {})
    {
        Outcome result;
        Options options;

        if (permissions) {
            options.permissions = *permissions;
        }
        else {
            options.permissions.allow(PermissionKind::Read, utf8(m_root));
            options.permissions.allow(PermissionKind::Write, utf8(m_root));
        }

        options.onOutput = [&result](std::string_view text) {
            result.output += text;
        };
        options.onErrorOutput = [&result](std::string_view text) {
            result.errorOutput += text;
        };
        options.input = input;
        arguments.insert(arguments.begin(), utf8(m_root));
        options.arguments = std::move(arguments);
        Vm vm(std::move(options));
        auto program = vm.compile(source, "system.iki");
        EXPECT_TRUE(program.ok()) << program.error().text;

        if (!program.ok()) {
            return result;
        }

        auto value = vm.run(program.value());

        if (!value.ok()) {
            result.error = value.error();
        }

        return result;
    }

    fs::path m_root;
};

// The beginning of the scripts: `root` is the temporary folder, `file(name)` a path in it.
constexpr const char* PRELUDE = R"(import fs;
import io;
import os;
import path;

const root = os::args()[0];
fun file(name : string) : string {
    return path::join(root, name);
}
fun check(result : none | error) {
    if (result is error) {
        io::println($"{result.code} {result.message}");
    }
}
)";

// T82: `say(value)` prints a value, or the code of an error.
constexpr const char* SAY = R"(
fun say(value : bool | int | string | bytes | error) {
    if (value is error) {
        io::println(value.code);
    }
    else {
        io::println(value);
    }
}
)";

TEST_F(SystemLibraryTests, wholeFiles)
{
    const auto result = run("import bytes;\n" + std::string(PRELUDE) + R"(
check(fs::writeFile(file("notes.txt"), "first\n"));
check(fs::appendFile(file("notes.txt"), "second\r\nthird"));
const text = fs::readFile(file("notes.txt"));
if (text is string) {
    io::println(text.length());
}
const lines = fs::readLines(file("notes.txt"));
if (lines is list<string>) {
    io::println(lines.join("|"));
}
const size = fs::size(file("notes.txt"));
if (size is int) {
    io::println(size);
}
io::println($"{fs::exists(file("notes.txt"))} {fs::isFile(file("notes.txt"))} {fs::isDirectory(root)}");
io::println($"{fs::exists(file("missing"))} {fs::isFile(root)} {fs::isDirectory(file("notes.txt"))}");
// Bytes, every value.
const all : list<int> = [];
for (i in range(0, 256)) {
    all.push(i);
}
check(fs::writeBytes(file("all.bin"), bytes::fromList(all)));
const back = fs::readBytes(file("all.bin"));
if (back is bytes) {
    io::println($"{back.length()} {back.toList() == all}");
}
)");
    ASSERT_FALSE(result.error) << result.error->text;
    EXPECT_EQ(result.output, "19\nfirst|second|third\n19\ntrue true true\nfalse false false\n256 true\n");
    EXPECT_EQ(readFile(m_root / "notes.txt"), "first\nsecond\r\nthird");
    const auto bytes = readFile(m_root / "all.bin");
    ASSERT_EQ(bytes.size(), 256u);

    for (std::size_t i = 0; i < bytes.size(); ++i) {
        EXPECT_EQ(static_cast<unsigned char>(bytes[i]), i);
    }
}

TEST_F(SystemLibraryTests, errorsAreValues)
{
    writeFile(m_root / "latin1.txt", "caf\xe9");
    fs::create_directories(m_root / "folder");
    const auto result = run(std::string(PRELUDE) + R"(
fun show(result : string | error) {
    if (result is error) {
        io::println(result.code);
    }
}
show(fs::readFile(file("missing.txt")));
show(fs::readFile(file("latin1.txt")));
show(fs::readFile(file("folder")));
check(fs::writeFile(file("no/such/folder/x.txt"), "x"));
check(fs::remove(file("missing.txt")));
check(fs::remove(root));
const size = fs::size(file("missing.txt"));
if (size is error) {
    io::println(size.code);
}
const listed = fs::list(file("missing"));
if (listed is error) {
    io::println(listed.code);
}
const lines = fs::readLines(file("latin1.txt"));
if (lines is error) {
    io::println(lines.message);
}
)");
    ASSERT_FALSE(result.error) << result.error->text;
    // The messages of the system differ between the platforms: only the codes, and the ones of our own.
    std::istringstream lines(result.output);
    std::vector<std::string> codes;

    for (std::string line; std::getline(lines, line);) {
        codes.push_back(line.substr(0, line.find(' ')));
    }

    ASSERT_EQ(codes.size(), 9u) << result.output;
    EXPECT_EQ(codes[0], "E0521");
    EXPECT_EQ(codes[1], "E0517");
    EXPECT_EQ(codes[2], "E0522");
    EXPECT_EQ(codes[3], "E0521");
    EXPECT_EQ(codes[4], "E0521");
    EXPECT_EQ(codes[5], "E0522");
    EXPECT_EQ(codes[6], "E0521");
    EXPECT_EQ(codes[7], "E0521");
    EXPECT_NE(result.output.find("is not UTF-8: invalid byte in line 1"), std::string::npos) << result.output;
}

TEST_F(SystemLibraryTests, fileObjects)
{
    const auto result = run(std::string(PRELUDE) + R"(
const out = fs::openWrite(file("log.txt"));
if (out is fs::File) {
    check(out.write("a"));
    check(out.writeLine("b"));
    check(out.writeLine());
    check(out.writeBytes(b"\xe6\x97\xa5\r\n"));
    check(out.flush());
    io::println($"{out.isOpen()} {path::basename(out.path)}");
    check(out.close());
    check(out.close());
    io::println(out.isOpen());
}
const more = fs::openAppend(file("log.txt"));
if (more is fs::File) {
    check(more.write("end"));
    check(more.close());
}
const input = fs::openRead(file("log.txt"));
if (input is fs::File) {
    var line = input.readLine();
    while (line is string) {
        io::println($"[{line}]");
        line = input.readLine();
    }
    io::println(line is none);
    check(input.close());
}
const again = fs::openRead(file("log.txt"));
if (again is fs::File) {
    const head = again.readBytes(count: 2);
    if (head is bytes) {
        io::println(head);
    }
    const rest = again.readAll();
    if (rest is string) {
        io::println(rest.length());
    }
    const empty = again.readBytes();
    if (empty is bytes) {
        io::println(empty.length());
    }
    const lines = again.readLines();
    if (lines is list<string>) {
        io::println(lines.length());
    }
}
)");
    ASSERT_FALSE(result.error) << result.error->text;
    EXPECT_EQ(result.output, "true log.txt\nfalse\n[ab]\n[]\n[日]\n[end]\ntrue\nb\"ab\"\n8\n0\n0\n");
    EXPECT_EQ(readFile(m_root / "log.txt"), "ab\n\n\xe6\x97\xa5\r\nend");
}

TEST_F(SystemLibraryTests, misusedFilesAreRuntimeErrors)
{
    writeFile(m_root / "data.txt", "data");
    const char* cases[][2] = {
        {"const f = fs::openRead(file(\"data.txt\"));\nif (f is fs::File) { check(f.close()); f.readAll(); }",
         "is closed"},
        {"const f = fs::openRead(file(\"data.txt\"));\nif (f is fs::File) { f.write(\"x\"); }",
         "is open for reading, not for writing"},
        {"const f = fs::openWrite(file(\"out.txt\"));\nif (f is fs::File) { f.readLine(); }",
         "is open for writing, not for reading"},
        {"const f = fs::openRead(file(\"data.txt\"));\nif (f is fs::File) { f.readBytes(count: -1); }",
         "the count -1 is not between 0 and"},
    };

    for (const auto& [code, message] : cases) {
        const auto result = run(std::string(PRELUDE) + code);
        ASSERT_TRUE(result.error) << code;
        EXPECT_EQ(result.error->kind, Error::Kind::Runtime);
        EXPECT_EQ(result.error->code, std::string(message).starts_with("the count") ? "E0505" : "E0520");
        EXPECT_NE(result.error->message.find(message), std::string::npos) << result.error->message;
    }
}

TEST_F(SystemLibraryTests, foldersAndNames)
{
    const auto result = run(std::string(PRELUDE) + R"(
check(fs::createDirectory(file("a/b/c")));
check(fs::createDirectory(file("a/b/c")));
check(fs::writeFile(file("a/über.txt"), "ü"));
check(fs::writeFile(file("a/日本.txt"), "日本"));
check(fs::writeFile(file("a/b/x.txt"), "x"));
const names = fs::list(file("a"));
if (names is list<string>) {
    io::println(names.join(","));
}
check(fs::copy(file("a/日本.txt"), file("a/b/copy.txt")));
check(fs::rename(file("a/über.txt"), file("a/b/moved.txt")));
const moved = fs::list(file("a/b"));
if (moved is list<string>) {
    io::println(moved.join(","));
}
check(fs::createDirectory(file("a/b/x.txt")));
check(fs::remove(file("a/b/x.txt")));
const removed = fs::removeAll(file("a"));
if (removed is int) {
    io::println(removed);
}
io::println(fs::exists(file("a")));
const none_ = fs::removeAll(file("a"));
if (none_ is int) {
    io::println(none_);
}
)");
    ASSERT_FALSE(result.error) << result.error->text;
    EXPECT_EQ(result.output,
              "b,über.txt,日本.txt\nc,copy.txt,moved.txt,x.txt\n"
              "E0522 cannot create the folder \"" +
                  utf8(m_root) + "/a/b/x.txt\": a file of its path is not a folder\n6\nfalse\n0\n");
}

TEST_F(SystemLibraryTests, permissionsOfEachPath)
{
    fs::create_directories(m_root / "public");
    fs::create_directories(m_root / "private");
    writeFile(m_root / "public" / "a.txt", "a");
    writeFile(m_root / "private" / "b.txt", "b");
    Permissions permissions;
    permissions.allow(PermissionKind::Read, utf8(m_root / "public"));
    permissions.allow(PermissionKind::Write, utf8(m_root / "public"));
    const auto result = run(std::string(PRELUDE) + R"(
fun show(result : string | error) {
    io::println(if (result is error) result.code else result);
}
show(fs::readFile(file("public/a.txt")));
show(fs::readFile(file("private/b.txt")));
show(fs::readFile(file("public/../private/b.txt")));
// Copying needs both: nothing is written when one is missing.
check(fs::copy(file("private/b.txt"), file("public/c.txt")));
io::println(fs::exists(file("public/c.txt")));
check(fs::copy(file("public/a.txt"), file("private/c.txt")));
check(fs::rename(file("public/a.txt"), file("private/a.txt")));
io::println(fs::exists(file("public/a.txt")));
)",
                            permissions);
    ASSERT_FALSE(result.error) << result.error->text;
    std::istringstream lines(result.output);
    std::vector<std::string> first;

    for (std::string line; std::getline(lines, line);) {
        first.push_back(line.substr(0, line.find(' ')));
    }

    EXPECT_EQ(first, (std::vector<std::string>{"a", "E0518", "E0518", "E0518", "false", "E0518", "E0518", "true"}))
        << result.output;
    EXPECT_FALSE(fs::exists(m_root / "private" / "c.txt"));
}

TEST_F(SystemLibraryTests, closedWhenCollected)
{
    // A file that the program forgets is closed (its last writes flushed) when it is collected.
    const auto result = run(std::string(PRELUDE) + R"(
fun write() {
    const out = fs::openWrite(file("forgotten.txt"));
    if (out is fs::File) {
        check(out.write("kept"));
    }
}
write();
)");
    ASSERT_FALSE(result.error) << result.error->text;
    // The VM is gone: every object was released.
    EXPECT_EQ(readFile(m_root / "forgotten.txt"), "kept");
}

TEST_F(SystemLibraryTests, console)
{
    std::istringstream input("first line\r\nsecond\n\nlast without end");
    const auto result = run(R"(import io;
var line = io::readLine();
while (line is string) {
    io::println($"[{line}]");
    line = io::readLine();
}
io::eprint("to ");
io::eprintln("stderr");
io::eprintln(42);
io::eprintln();
io::println(io::readAll() == "");
)",
                            Permissions(),
                            &input);
    ASSERT_FALSE(result.error) << result.error->text;
    EXPECT_EQ(result.output, "[first line]\n[second]\n[]\n[last without end]\ntrue\n");
    EXPECT_EQ(result.errorOutput, "to stderr\n42\n\n");

    std::istringstream all("all\nof it \xff");
    const auto rest = run("import io;\nio::print(io::readAll());\nio::print(io::readLine());\n", Permissions(), &all);
    ASSERT_FALSE(rest.error) << rest.error->text;
    // Bytes that are not UTF-8 become U+FFFD; at the end, readLine() gives none.
    EXPECT_EQ(rest.output, "all\nof it \xef\xbf\xbdnone");

    // Without an input, it ends at once.
    const auto nothing =
        run("import io;\nio::print(io::readLine());\nio::print(io::readAll().length());\n", Permissions());
    ASSERT_FALSE(nothing.error) << nothing.error->text;
    EXPECT_EQ(nothing.output, "none0");
}

TEST_F(SystemLibraryTests, argumentsAndEnvironment)
{
#ifdef _WIN32
    _wputenv_s(L"IKIZAMA_TEST_VARIABLE", L"val\u00FCe");
#else
    setenv("IKIZAMA_TEST_VARIABLE", "valüe", 1);
#endif
    const char* script = R"(import io;
import os;
const arguments = os::args();
io::println(arguments.length());
const rest : list<string> = [];
for (i in range(1, arguments.length())) {
    rest.push(arguments[i]);
}
io::println(rest.join("|"));
const value = os::env("IKIZAMA_TEST_VARIABLE");
io::println(if (value is error) value.code else value ?? "unset");
const unset = os::env("IKIZAMA_TEST_UNSET_VARIABLE");
io::println(if (unset is error) unset.code else unset ?? "unset");
io::println(os::platform());
const temporary = os::tempDirectory();
io::println(temporary is string);
)";
    Permissions permissions;
    permissions.allow(PermissionKind::Env, "IKIZAMA_TEST_VARIABLE");
    permissions.allow(PermissionKind::Env, "IKIZAMA_TEST_UNSET_VARIABLE");
    const auto result = run(script, permissions, nullptr, {"a b", "日本", "--flag"});
    ASSERT_FALSE(result.error) << result.error->text;
#if defined(_WIN32)
    const std::string platform = "windows";
#elif defined(__APPLE__)
    const std::string platform = "macos";
#else
    const std::string platform = "linux";
#endif
    EXPECT_EQ(result.output, "4\na b|日本|--flag\nvalüe\nunset\n" + platform + "\ntrue\n");

    const auto denied = run(script, Permissions(), nullptr, {});
    ASSERT_FALSE(denied.error) << denied.error->text;
    EXPECT_EQ(denied.output, "1\n\nE0518\nE0518\n" + platform + "\ntrue\n");
}

TEST_F(SystemLibraryTests, currentDirectory)
{
    const auto current = utf8(fs::current_path());
    Permissions permissions;
    permissions.allow(PermissionKind::Read, current);
    const auto result =
        run("import io;\nimport os;\nconst d = os::currentDirectory();\n"
            "io::print(if (d is error) d.code else d);\n",
            permissions);
    ASSERT_FALSE(result.error) << result.error->text;
    EXPECT_EQ(result.output, current);

    // path::toAbsolute against the current folder (normalized, `/` on every platform).
    const auto absolute =
        run("import io;\nimport path;\nconst p = path::toAbsolute(\"a/./b\");\n"
            "io::print(if (p is error) p.code else p);\n",
            permissions);
    ASSERT_FALSE(absolute.error) << absolute.error->text;
    const auto expected = (fs::current_path() / "a" / "b").lexically_normal().generic_u8string();
    EXPECT_EQ(absolute.output, std::string(expected.begin(), expected.end()));
}

TEST_F(SystemLibraryTests, exit)
{
    const char* script = R"(import io;
import os;
export fun leave(code : int) {
    try {
        os::exit(code);
    } catch (_e) {
        io::println("caught");
    } finally {
        io::println("finally");
    }
}
io::println("start");
leave(7);
io::println("not reached");
)";
    const auto result = run(script);
    ASSERT_TRUE(result.error);
    EXPECT_EQ(result.error->kind, Error::Kind::Exit);
    EXPECT_EQ(result.error->exitCode, 7);
    EXPECT_EQ(result.error->code, "E0519");
    EXPECT_EQ(result.output, "start\n");

    // From a call of the host, and out of the range of the exit codes (a runtime error).
    Options options;
    std::string output;
    options.onOutput = [&output](std::string_view text) {
        output += text;
    };
    Vm vm(std::move(options));
    auto program = vm.compile("import os;\nexport fun leave(code : int) { os::exit(code); }\n", "exit.iki");
    ASSERT_TRUE(program.ok()) << program.error().text;
    ASSERT_TRUE(vm.run(program.value()).ok());
    auto zero = vm.call("leave", {Value(0)});
    ASSERT_FALSE(zero.ok());
    EXPECT_EQ(zero.error().kind, Error::Kind::Exit);
    EXPECT_EQ(zero.error().exitCode, 0);
    auto wrong = vm.call("leave", {Value(256)});
    ASSERT_FALSE(wrong.ok());
    EXPECT_EQ(wrong.error().kind, Error::Kind::Runtime);
    EXPECT_EQ(wrong.error().code, "E0505");
}

// T82: the lines of a file and of the input by a generator, one at a time.
TEST_F(SystemLibraryTests, linesAreReadOneAtATime)
{
    writeFile(m_root / "data.txt", "one\r\ntwo\n\nfour");
    writeFile(m_root / "broken.txt", "good\nbad \xff\nnever");
    std::istringstream input("a\r\nb\nc\nd \xff");
    const auto result = run(std::string(PRELUDE) + R"(
const f = fs::openRead(file("data.txt"));
if (f is fs::File) {
    for (line in f.lines()) {
        io::println($"[{line}]");
        if (line == "two") {
            break;
        }
    }
    // The file goes on from there: the loop closes its generator, not the file.
    io::println($"{f.isOpen()} {f.readLine() == ""}");
    io::println(f.lines().map((line) => line.toUpper()).toList());
    io::println(f.lines().toList());
}
fun first(name : string) : string {
    const g = fs::openRead(file(name));
    return if (g is fs::File) g.lines().take(1).toList()[0] else "";
}
io::println(first("data.txt"));
fun attempt(work : () -> none) {
    try {
        work();
    } catch (e) {
        io::println($"{e.code} {e.message.split("\"")[2]}");
    }
}
const broken = fs::openRead(file("broken.txt"));
if (broken is fs::File) {
    const lines = broken.lines();
    attempt(fun () {
        for (line in lines) {
            io::println(line);
        }
    });
    // An error ends the generator.
    io::println(lines.hasNext());
    const more = broken.lines();
    broken.close();
    attempt(fun () { more.next(); });
}
const out = fs::openWrite(file("out.txt"));
if (out is fs::File) {
    const writer : fs::File = out;
    attempt(fun () { writer.lines(); });
}
for (line in io::lines()) {
    io::println(line);
    if (line == "b") {
        break;
    }
}
io::println(io::readLine());
io::println(io::lines().toList());
io::println(io::lines().hasNext());
)",
                            std::nullopt,
                            &input);
    ASSERT_FALSE(result.error) << result.error->text;
    EXPECT_EQ(result.output,
              "[one]\n[two]\ntrue true\n[\"FOUR\"]\n[]\none\n"
              "good\nE0517  is not UTF-8: invalid byte at position 4 of a line\nfalse\nE0520  is closed\n"
              "E0520  is open for writing, not for reading\n"
              "a\nb\nc\n[\"d \xef\xbf\xbd\"]\nfalse\n");
}

TEST_F(SystemLibraryTests, inputAndTerminal)
{
    std::istringstream input("Hana\n");
    const auto result = run(R"(import io;
const name = io::input("Name? ");
io::println(name ?? "nobody");
io::println(io::input() ?? "end");
io::flush();
io::println(io::isTerminal());
)",
                            Permissions(),
                            &input);
    ASSERT_FALSE(result.error) << result.error->text;
    EXPECT_EQ(result.output, "Name? Hana\nend\nfalse\n");
}

TEST_F(SystemLibraryTests, positionsInFiles)
{
    writeFile(m_root / "data.txt", "0123456789");
    const auto result = run(std::string(PRELUDE) + SAY + R"(
const f = fs::openRead(file("data.txt"));
if (f is fs::File) {
    say(f.position());
    f.readBytes(4);
    say(f.position());
    f.readAll();
    say(f.position());
    check(f.seek(8));
    say(f.readAll());
    check(f.seek(100));
    say(f.readAll() == "");
    check(f.seek(0));
    say(f.readBytes(1));
}
const w = fs::openWrite(file("out.txt"));
if (w is fs::File) {
    check(w.write("abcdef"));
    say(w.position());
    check(w.seek(2));
    check(w.write("X"));
    check(w.close());
}
say(fs::readFile(file("out.txt")));
const a = fs::openAppend(file("out.txt"));
if (a is fs::File) {
    say(a.position());
    check(a.write("!"));
    say(a.position());
    try {
        a.seek(0);
    } catch (e) {
        io::println(e.code);
    }
    check(a.close());
    try {
        a.position();
    } catch (e) {
        io::println(e.code);
    }
}
if (f is fs::File) {
    f.seek(-1);
}
)");
    ASSERT_TRUE(result.error);
    EXPECT_EQ(result.error->code, "E0505");
    EXPECT_EQ(result.output, "0\n4\n10\n89\ntrue\nb\"0\"\n6\nabXdef\n6\n7\nE0520\nE0520\n");
}

TEST_F(SystemLibraryTests, treesAndPatterns)
{
    const auto result = run(std::string(PRELUDE) + SAY + R"(
fun show(paths : list<string> | error) {
    if (paths is error) {
        io::println(paths.code);
    }
    else {
        io::println(paths.map((p) => path::relative(p, root)).join(" "));
    }
}
check(fs::createDirectory(file("src/deep/er")));
check(fs::createDirectory(file("src-old")));
for (name in ["src/b.iki", "src/a.iki", "src/deep/c.iki", "src/deep/er/日.iki", "src/notes.txt", "src-old/a.iki", ".hidden"]) {
    check(fs::writeFile(file(name), name));
}
show(fs::walk(root));
show(fs::walk(file("missing")));
show(fs::walk(file(".hidden")));
for (pattern in ["src/*.iki", "**/a.iki", "src/**", "*/deep", "src/**/*.iki", "[!s]*", "src/a.iki", "src/z.iki", "nothing/*", "src/a.iki/*"]) {
    show(fs::glob(file(pattern)));
}
const copied = fs::copyAll(file("src"), file("copy"));
say(copied);
show(fs::glob(file("copy/**")));
say(fs::copyAll(file("src/a.iki"), file("copy/a.iki")));
const into = fs::copyAll(file("src"), file("src/deep/again"));
say(into);
const absent = fs::copyAll(file("missing"), file("x"));
say(absent);
check(fs::move(file("copy"), file("moved")));
say(fs::exists(file("copy")));
say(fs::readFile(file("moved/deep/er/日.iki")));
check(fs::writeLines(file("lines.txt"), ["a", "", "è"]));
check(fs::appendBytes(file("lines.txt"), b"\xff"));
say(fs::readBytes(file("lines.txt")));
const now = fs::modifiedAt(file("lines.txt"));
if (now is int) {
    io::println(now >= 1700000000000 and now < 10000000000000);
}
const never = fs::modifiedAt(file("missing"));
say(never);
fs::glob("a/*/../b");
)");
    ASSERT_TRUE(result.error);
    EXPECT_EQ(result.error->code, "E0505");
    EXPECT_NE(result.error->message.find("has a `..` after a wildcard"), std::string::npos);
    EXPECT_EQ(result.output,
              ".hidden src src/a.iki src/b.iki src/deep src/deep/c.iki src/deep/er src/deep/er/日.iki src/notes.txt "
              "src-old src-old/a.iki\nE0521\nE0522\n"
              "src/a.iki src/b.iki\nsrc/a.iki src-old/a.iki\n"
              "src/a.iki src/b.iki src/deep src/deep/c.iki src/deep/er src/deep/er/日.iki src/notes.txt\nsrc/deep\n"
              "src/a.iki src/b.iki src/deep/c.iki src/deep/er/日.iki\n.hidden\nsrc/a.iki\n\n\n\n"
              "8\ncopy/a.iki copy/b.iki copy/deep copy/deep/c.iki copy/deep/er copy/deep/er/日.iki copy/notes.txt\n1\n"
              "E0522\nE0521\nfalse\nsrc/deep/er/日.iki\nb\"a\\n\\n\\xc3\\xa8\\n\\xff\"\ntrue\nE0521\n");
}

// T82: the functions that work on a whole folder neither read nor write through the links in it.
TEST_F(SystemLibraryTests, linksDoNotLeadOutside)
{
    fs::create_directories(m_root / "open" / "to");
    fs::create_directories(m_root / "secret");
    writeFile(m_root / "secret" / "key.txt", "key");
    writeFile(m_root / "open" / "a.txt", "a");
    std::error_code error;
    fs::create_directory_symlink(m_root / "secret", m_root / "open" / "link", error);

    if (error) {
        GTEST_SKIP() << "no symbolic links here: " << error.message();
    }

    fs::create_directory_symlink("..", m_root / "open" / "circle");
    fs::create_directories(m_root / "open" / "from" / "link");
    writeFile(m_root / "open" / "from" / "link" / "new.txt", "new");
    writeFile(m_root / "open" / "from" / "key.txt", "new");
    fs::create_directory_symlink(m_root / "secret", m_root / "open" / "to" / "link");
    fs::create_symlink(m_root / "secret" / "key.txt", m_root / "open" / "to" / "key.txt");
    Permissions permissions;
    permissions.allow(PermissionKind::Read, utf8(m_root / "open"));
    permissions.allow(PermissionKind::Write, utf8(m_root / "open"));
    const auto result = run(std::string(PRELUDE) + SAY + R"(
fun show(paths : list<string> | error) {
    io::println(if (paths is error) paths.code else paths.map((p) => path::basename(p)).join(" "));
}
show(fs::walk(file("open")));
show(fs::glob(file("open/*/key.txt")));
show(fs::glob(file("open/link/*")));
show(fs::glob(file("secret/*")));
say(fs::copyAll(file("open/from"), file("open/to")));
say(fs::readFile(file("open/to/link/new.txt")));
const moved = fs::move(file("open/a.txt"), file("secret/a.txt"));
if (moved is error) {
    say(moved);
}
const copied = fs::copyAll(file("open/link"), file("open/x"));
say(copied);
)",
                            permissions);
    ASSERT_FALSE(result.error) << result.error->text;
    EXPECT_EQ(result.output,
              "a.txt circle from key.txt link new.txt link to key.txt link\nkey.txt key.txt\nE0518\nE0518\n4\nnew\n"
              "E0518\nE0518\n");
    EXPECT_EQ(readFile(m_root / "secret" / "key.txt"), "key");
    EXPECT_FALSE(fs::exists(m_root / "secret" / "new.txt"));
}

TEST_F(SystemLibraryTests, temporaryFiles)
{
    const auto script = std::string(PRELUDE) + R"(
fun name(result : string | error) : string {
    return if (result is error) result.code else result;
}
io::println(name(fs::createTempFile("ikizama-test-", ".txt")));
io::println(name(fs::createTempFile("ikizama-test-", ".txt")));
io::println(name(fs::createTempDirectory("ikizama-test-")));
fs::createTempFile("../x");
)";
    Permissions permissions;
    permissions.allow(PermissionKind::Write, utf8(fs::temp_directory_path()));
    const auto result = run(script, permissions);
    ASSERT_TRUE(result.error);
    EXPECT_EQ(result.error->code, "E0505");
    std::istringstream lines(result.output);
    std::set<std::string> paths;

    for (std::string line; std::getline(lines, line);) {
        const auto path = fromUtf8(line);
        EXPECT_TRUE(utf8(path.filename()).starts_with("ikizama-test-")) << line;
        EXPECT_EQ(fs::is_directory(path), paths.size() == 2) << line;
        EXPECT_TRUE(fs::is_empty(path)) << line;
#ifndef _WIN32
        EXPECT_EQ(fs::status(path).permissions() & (fs::perms::group_all | fs::perms::others_all), fs::perms::none);
#endif
        std::error_code ignored;
        paths.insert(line);
        fs::remove(path, ignored);
    }

    EXPECT_EQ(paths.size(), 3u) << result.output;
    EXPECT_EQ(run(script, Permissions()).output, "E0518\nE0518\nE0518\n");
}

TEST_F(SystemLibraryTests, homeAndNamesOfTheEnvironment)
{
#ifdef _WIN32
    _putenv_s("IKIZAMA_TEST_NAME", "x");
#else
    setenv("IKIZAMA_TEST_NAME", "x", 1);
#endif
    const char* script = R"(import io;
import os;
const home = os::homeDirectory();
io::println(if (home is error) home.code == "E0522" || home.code == "E0518" else home != "");
const names = os::envNames();
io::println(if (names is error) names.code else names.contains("IKIZAMA_TEST_NAME").toString());
io::println(if (names is error) true else names == names.sorted());
)";
    EXPECT_EQ(run(script, Permissions::all()).output, "true\ntrue\ntrue\n");
    Permissions one;
    one.allow(PermissionKind::Env, "IKIZAMA_TEST_NAME");
    EXPECT_EQ(run(script, one).output, "true\nE0518\ntrue\n");
}

TEST_F(SystemLibraryTests, sandboxWithoutTheModules)
{
    // An application that leaves `fs` and `os` out (the console only): they cannot be imported.
    NativeRegistry registry;
    ::ikizama::core::stdlib::addStandardLibrary(registry, {"io", "path"});
    Options options;
    options.natives = &registry;
    Vm vm(std::move(options));

    for (const char* module : {"fs", "os"}) {
        auto program = vm.compile(std::string("import ") + module + ";\n", "sandbox.iki");
        ASSERT_FALSE(program.ok());
        EXPECT_EQ(program.error().code, "E0214");
    }

    EXPECT_TRUE(vm.compile("import io;\nimport path;\nio::println(path::join(\"a\", \"b\"));\n").ok());
}

TEST_F(SystemLibraryTests, jsonNeedsNoPermissionAndCanBeLeftOut)
{
    // T44d: `json` reads and writes text only: no permission. An application without it cannot derive `json` either.
    {
        Options options;
        std::ostringstream out;
        options.output = &out;
        Vm vm(std::move(options));
        auto program = vm.compile(
            "import io;\nimport json;\n"
            "#[derive(json)]\nclass P { public var x : int = 0; }\n"
            "const p = P::fromJson(json::parse(\"{\\\"x\\\": 4}\")?)?;\n"
            "io::println(p.toJson());\n",
            "json.iki");
        ASSERT_TRUE(program.ok()) << program.error().text;
        ASSERT_TRUE(vm.run(program.value()).ok());
        EXPECT_EQ(out.str(), "{\"x\":4}\n");
    }
    NativeRegistry registry;
    ::ikizama::core::stdlib::addStandardLibrary(registry, {"io"});
    Options options;
    options.natives = &registry;
    Vm vm(std::move(options));
    auto imported = vm.compile("import json;\n", "sandbox.iki");
    ASSERT_FALSE(imported.ok());
    EXPECT_EQ(imported.error().code, "E0214");
    auto derived = vm.compile("#[derive(json)]\nclass P { var x : int = 0; }\n", "sandbox.iki");
    ASSERT_FALSE(derived.ok());
    EXPECT_EQ(derived.error().code, "E0249");
}

} // namespace

// T44g: the zone "local", the default one, is the one of the computer.
TEST_F(SystemLibraryTests, theTimeZoneOfTheComputer)
{
    const std::unique_ptr<icu::TimeZone> before(icu::TimeZone::createDefault());
    const auto source = R"(
import io;
import time;
const t = time::DateTime(2026, 7, 1, 12);
io::println($"{time::localZone()} {t} {t.zone} {time::DateTime(2026, 1, 1, 8)}");
)";

    icu::TimeZone::adoptDefault(icu::TimeZone::createTimeZone("America/New_York"));
    const auto newYork = run(source);
    icu::TimeZone::adoptDefault(icu::TimeZone::createTimeZone("Asia/Tokyo"));
    const auto tokyo = run(source);
    // A computer that does not tell its zone.
    icu::TimeZone::adoptDefault(icu::TimeZone::getUnknown().clone());
    const auto unknown = run(source);
    icu::TimeZone::setDefault(*before);

    EXPECT_FALSE(newYork.error);
    EXPECT_EQ(newYork.output,
              "America/New_York 2026-07-01T12:00:00-04:00 America/New_York 2026-01-01T08:00:00-05:00\n");
    EXPECT_EQ(tokyo.output, "Asia/Tokyo 2026-07-01T12:00:00+09:00 Asia/Tokyo 2026-01-01T08:00:00+09:00\n");
    EXPECT_EQ(unknown.output, "UTC 2026-07-01T12:00:00Z UTC 2026-01-01T08:00:00Z\n");
}

// T83: the module `uuid` alone, without `math`, whose class its functions take; the UUIDs made from the time by two virtual
// machines are all different.
TEST_F(SystemLibraryTests, uuidsOfTwoVirtualMachines)
{
    ::ikizama::core::common::NativeRegistry registry;
    ::ikizama::core::stdlib::addStandardLibrary(registry, {"io", "uuid"});
    std::set<std::string> texts;

    for (int i = 0; i < 2; ++i) {
        std::ostringstream out;
        Options options;
        options.natives = &registry;
        options.output = &out;
        Vm vm(std::move(options));
        auto program = vm.compile(
            "import io;\nimport uuid;\n"
            "for (_i in range(0, 50)) { io::println(uuid::v7()); io::println(uuid::v1()); "
            "io::println(uuid::v6()); io::println(uuid::v4()); }\n",
            "ids.iki");
        ASSERT_TRUE(program.ok()) << program.error().message;
        ASSERT_TRUE(vm.run(program.value()).ok());
        std::istringstream lines(out.str());

        for (std::string line; std::getline(lines, line);) {
            texts.insert(line);
        }
    }

    EXPECT_EQ(texts.size(), 400u);
}
