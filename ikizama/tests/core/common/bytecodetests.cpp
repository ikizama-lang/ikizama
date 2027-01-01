// T18: the .ikb format (docs/bytecode-format.md). Round trips of every part of a function, determinism and the
// errors on invalid files. Whole programs are round-tripped by the program tests.

#include <ikizama/core/common/bytecode.h>
#include <ikizama/core/common/opwriter.h>
#include <ikizama/core/common/version.h>

#include <gtest/gtest.h>

#include <cmath>
#include <cstring>
#include <limits>

using namespace ::ikizama::core::common;

namespace {

// A script with every kind of constant, two levels of nested functions with both kinds of upvalues, lines and
// spans. The code passes the verifier (T19), which BytecodeReader runs.
std::shared_ptr<Function> sampleScript()
{
    auto innermost = std::make_shared<Function>(Function::Type::Function, "innermost", Type(), 0);
    std::ignore = innermost->addUpvalue(false, 1);
    std::ignore = innermost->addUpvalue(true, 0);
    OpUpvalueVariableWriter(innermost->chunk(), 9, 0).write();
    OpReturnWriter(innermost->chunk(), 9).write();

    auto inner = std::make_shared<Function>(
        Function::Type::Function, "inner", Type::function({Type(VariableType::Int)}, Type(VariableType::Bool)), 2);
    std::ignore = inner->addUpvalue(true, 3, "counter");
    std::ignore = inner->addUpvalue(true, 0, "日本");
    // T53.
    inner->debugInfo().id = "inner";
    inner->debugInfo().locals = {{"x", 0, 0, 5, Type(VariableType::Int)},
                                 {"y", 1, 2, 4, Type::list(Type(VariableType::String))}};
    inner->debugInfo().statements = {{0, 6, Span{30, 40, 0}}, {4, 7, Span{41, 50, 0}}};
    auto& innerChunk = inner->chunk();
    const auto innermostConstant =
        createConstant(std::shared_ptr<Function>(innermost), innerChunk.constantObjects(), IkiObjectType::Function);
    OpClosureWriter(innerChunk, 6, innermostConstant).write();
    OpPopWriter(innerChunk, 6).write();
    OpConstantWriter(innerChunk, 7, createConstant(true, innerChunk.constantObjects())).write();
    OpReturnWriter(innerChunk, 8).write();

    auto script = std::make_shared<Function>(Function::Type::Script, "main", Type(), 0);
    auto& chunk = script->chunk();
    auto& objects = chunk.constantObjects();
    const auto smallest = static_cast<ikiint64_t>(-9223372036854775807 - 1);
    OpConstantWriter(chunk, 0, createConstant()).write();
    OpConstantWriter(chunk, 0, createConstant(smallest, objects)).write();
    OpConstantWriter(chunk, 1, createConstant(-0.0, objects)).write();
    OpConstantWriter(chunk, 1, createConstant(std::numeric_limits<double>::infinity(), objects)).write();
    OpConstantWriter(chunk, 1, createConstant(std::numeric_limits<double>::quiet_NaN(), objects)).write();
    OpConstantWriter(chunk, 2, createConstant(RawString("日本 😀 \n"), objects, IkiObjectType::RawString)).write();
    OpBinaryWriter(chunk, 2, OpBinaryOperatorType::Plus).withSpan(Span{10, 15, 0}).write();
    OpClosureWriter(chunk, 3, createConstant(std::shared_ptr<Function>(inner), objects, IkiObjectType::Function))
        .write();
    OpCallWriter(chunk, 3, 1).withSpan(Span{20, 26, 0}).write();
    OpReturnWriter(chunk, 4).write();
    return script;
}

std::vector<std::byte> fileOfReal(double value)
{
    auto script = std::make_shared<Function>(Function::Type::Script, "main", Type(), 0);
    auto& chunk = script->chunk();
    OpConstantWriter(chunk, 0, createConstant(value, chunk.constantObjects())).write();
    OpReturnWriter(chunk, 0).write();
    return BytecodeWriter(BytecodeWriter::Options{true, "real.iki"}).write(*script);
}

std::vector<std::byte> sampleFile(bool debugInfo = true)
{
    return BytecodeWriter(BytecodeWriter::Options{debugInfo, "sample.iki"}).write(*sampleScript());
}

void expectSameConstant(const Constant& a, const Constant& b)
{
    ASSERT_EQ(a.p.data.type, b.p.data.type);

    switch (a.p.data.type) {
        case ConstantType::IkiReal64: {
            // Bit by bit: -0.0 and NaN included.
            std::uint64_t x;
            std::uint64_t y;
            std::memcpy(&x, &a.p.data.as.ikiReal64, sizeof(x));
            std::memcpy(&y, &b.p.data.as.ikiReal64, sizeof(y));
            EXPECT_EQ(x, y);
            break;
        }
        case ConstantType::IkiObject:
            ASSERT_EQ(a.p.data.as.ikiObject->type(), b.p.data.as.ikiObject->type());

            if (a.p.data.as.ikiObject->type() == IkiObjectType::RawString) {
                EXPECT_EQ(*a.p.data.as.ikiObject->toRawStringPtr(), *b.p.data.as.ikiObject->toRawStringPtr());
            }

            break;
        default:
            EXPECT_TRUE(a == b);
    }
}

void expectSameFunction(const Function& a, const Function& b, bool debugInfo)
{
    EXPECT_EQ(a.type(), b.type());
    EXPECT_EQ(a.name(), b.name());
    EXPECT_EQ(a.returnType(), b.returnType());
    EXPECT_EQ(a.arity(), b.arity());
    ASSERT_EQ(a.upvalues().size(), b.upvalues().size());

    for (std::size_t i = 0; i < a.upvalues().size(); ++i) {
        EXPECT_EQ(a.upvalues()[i].isLocal, b.upvalues()[i].isLocal);
        EXPECT_EQ(a.upvalues()[i].index, b.upvalues()[i].index);
    }

    EXPECT_EQ(a.chunk().codeAsStdVector(), b.chunk().codeAsStdVector());
    ASSERT_EQ(a.chunk().constantsSize(), b.chunk().constantsSize());

    for (ikisize_t i = 0; i < a.chunk().constantsSize(); ++i) {
        expectSameConstant(a.chunk().constants()[i], b.chunk().constants()[i]);
    }

    if (debugInfo) {
        EXPECT_EQ(a.chunk().linesAsStdVector(), b.chunk().linesAsStdVector());
        ASSERT_EQ(a.chunk().spansAsStdVector().size(), b.chunk().spansAsStdVector().size());

        for (std::size_t i = 0; i < a.chunk().spansAsStdVector().size(); ++i) {
            const auto& [offsetA, spanA] = a.chunk().spansAsStdVector()[i];
            const auto& [offsetB, spanB] = b.chunk().spansAsStdVector()[i];
            EXPECT_EQ(offsetA, offsetB);
            EXPECT_EQ(spanA.start, spanB.start);
            EXPECT_EQ(spanA.end, spanB.end);
        }

        // T53.
        const auto& debugA = a.debugInfo();
        const auto& debugB = b.debugInfo();
        EXPECT_EQ(debugA.id, debugB.id);
        EXPECT_EQ(debugA.upvalueNames, debugB.upvalueNames);
        ASSERT_EQ(debugA.locals.size(), debugB.locals.size());

        for (std::size_t i = 0; i < debugA.locals.size(); ++i) {
            EXPECT_EQ(debugA.locals[i].name, debugB.locals[i].name);
            EXPECT_EQ(debugA.locals[i].slot, debugB.locals[i].slot);
            EXPECT_EQ(debugA.locals[i].start, debugB.locals[i].start);
            EXPECT_EQ(debugA.locals[i].end, debugB.locals[i].end);
            EXPECT_EQ(debugA.locals[i].type, debugB.locals[i].type);
        }

        ASSERT_EQ(debugA.statements.size(), debugB.statements.size());

        for (std::size_t i = 0; i < debugA.statements.size(); ++i) {
            EXPECT_EQ(debugA.statements[i].offset, debugB.statements[i].offset);
            EXPECT_EQ(debugA.statements[i].line, debugB.statements[i].line);
            EXPECT_EQ(debugA.statements[i].span, debugB.statements[i].span);
        }
    }
    else {
        EXPECT_TRUE(b.chunk().linesAsStdVector().empty());
        EXPECT_TRUE(b.chunk().spansAsStdVector().empty());
        EXPECT_TRUE(b.debugInfo().locals.empty());
        EXPECT_TRUE(b.debugInfo().statements.empty());
        EXPECT_TRUE(b.debugInfo().upvalueNames.empty());
        EXPECT_TRUE(b.debugInfo().id.empty());
    }

    const auto functionsA = a.chunk().functions();
    const auto functionsB = b.chunk().functions();
    ASSERT_EQ(functionsA.size(), functionsB.size());

    for (std::size_t i = 0; i < functionsA.size(); ++i) {
        expectSameFunction(*functionsA[i], *functionsB[i], debugInfo);
    }
}

// Expects a BytecodeFormatException whose message contains the text.
void expectFormatError(std::span<const std::byte> bytes, const std::string& text)
{
    try {
        std::ignore = BytecodeReader().read(bytes);
        ADD_FAILURE() << "no error, expected: " << text;
    } catch (const BytecodeFormatException& e) {
        EXPECT_NE(e.message().find(text), std::string::npos) << e.what();
    }
}

// Rewrites the checksum after a change of the payload (to reach the checks that come after it).
void fixChecksum(std::vector<std::byte>& file)
{
    const auto checksum = crc32(std::span(file).subspan(20));
    std::memcpy(file.data() + 16, &checksum, sizeof(checksum));
}

} // namespace

TEST(BytecodeTests, crc32OfTheStandardCheckValue)
{
    const std::string text = "123456789";
    EXPECT_EQ(crc32(std::as_bytes(std::span(text))), 0xCBF43926u);
    EXPECT_EQ(crc32({}), 0u);
}

TEST(BytecodeTests, roundTripWithDebugInfo)
{
    const auto script = sampleScript();
    const auto program = BytecodeReader().read(sampleFile());

    EXPECT_EQ(program.compilerVersion, IKIZAMA_VERSION);
    EXPECT_TRUE(program.hasDebugInfo);
    EXPECT_EQ(program.sourceName, "sample.iki");
    expectSameFunction(*script, *program.script, true);
    EXPECT_EQ(program.script->chunk().line(0), script->chunk().line(0));
}

TEST(BytecodeTests, sourceFiles)
{
    // T26: the names of the source files of a program made of modules, by file id; a span must refer to one.
    auto script = sampleScript();
    const auto bytes =
        BytecodeWriter(BytecodeWriter::Options{true, "main.iki", {"geo.iki", "util/io.iki"}}).write(*script);
    const auto program = BytecodeReader().read(bytes);
    EXPECT_EQ(program.sourceName, "main.iki");
    EXPECT_EQ(program.sourceNames, (std::vector<std::string>{"main.iki", "geo.iki", "util/io.iki"}));
    EXPECT_EQ(program.sourceRoot, "");

    // 4.18: the directory of the sources, with the debug information only.
    BytecodeWriter::Options withRoot{true, "main.iki", {"geo.iki"}};
    withRoot.sourceRoot = "/home/user/project";
    EXPECT_EQ(BytecodeReader().read(BytecodeWriter(withRoot).write(*script)).sourceRoot, "/home/user/project");
    withRoot.debugInfo = false;
    EXPECT_EQ(BytecodeReader().read(BytecodeWriter(withRoot).write(*script)).sourceRoot, "");

    OpReturnWriter(script->chunk(), 1).withSpan(Span{0, 1, 3}).write();
    expectFormatError(
        BytecodeWriter(BytecodeWriter::Options{true, "main.iki", {"geo.iki", "util/io.iki"}}).write(*script),
        "invalid source file 3");
}

TEST(BytecodeTests, roundTripWithoutDebugInfo)
{
    const auto program = BytecodeReader().read(sampleFile(false));
    EXPECT_FALSE(program.hasDebugInfo);
    EXPECT_EQ(program.sourceName, "");
    expectSameFunction(*sampleScript(), *program.script, false);
    EXPECT_LT(sampleFile(false).size(), sampleFile(true).size());
}

// T96: the sign of a computed NaN depends on the processor, the file does not.
TEST(BytecodeTests, everyNaNGivesTheSameBytes)
{
    const auto nan = std::numeric_limits<double>::quiet_NaN();
    EXPECT_EQ(fileOfReal(nan), fileOfReal(std::copysign(nan, -1.0)));
    EXPECT_EQ(fileOfReal(nan), fileOfReal(std::nan("1")));
    EXPECT_NE(fileOfReal(0.0), fileOfReal(-0.0));
}

TEST(BytecodeTests, theSameProgramGivesTheSameBytes)
{
    EXPECT_EQ(sampleFile(), sampleFile());
}

TEST(BytecodeTests, header)
{
    const auto file = sampleFile();
    EXPECT_EQ(std::memcmp(file.data(), "IKBC", 4), 0);
    EXPECT_EQ(static_cast<int>(file[4]), BYTECODE_FORMAT_MAJOR);
    EXPECT_EQ(static_cast<int>(file[6]), BYTECODE_FORMAT_MINOR);
    EXPECT_EQ(static_cast<int>(file[8]), 1); // debug info
}

TEST(BytecodeTests, invalidHeaders)
{
    const auto valid = sampleFile();

    expectFormatError(std::span(valid).first(10), "too short");

    auto magic = valid;
    magic[0] = std::byte{'X'};
    expectFormatError(magic, "wrong magic");

    auto major = valid;
    major[4] = std::byte{BYTECODE_FORMAT_MAJOR + 1};
    expectFormatError(major,
                      "unsupported .ikb format version " + std::to_string(BYTECODE_FORMAT_MAJOR + 1) + "." +
                          std::to_string(BYTECODE_FORMAT_MINOR));

    auto minor = valid;
    minor[6] = std::byte{BYTECODE_FORMAT_MINOR + 1};
    expectFormatError(minor, "is newer than the one of this version");

    auto flags = valid;
    flags[8] = std::byte{0x80};
    expectFormatError(flags, "unknown flags");

    auto longer = valid;
    longer.push_back(std::byte{0});
    expectFormatError(longer, "the header says");

    auto corrupted = valid;
    corrupted[40] ^= std::byte{0x01};
    expectFormatError(corrupted, "checksum mismatch");
}

TEST(BytecodeTests, invalidPayloads)
{
    // Changed and re-checksummed payloads: the structure is checked.
    const auto valid = sampleFile();

    // Data after the program (payload size and checksum updated).
    auto trailing = valid;
    trailing.push_back(std::byte{0});
    const auto size = static_cast<std::uint32_t>(trailing.size() - 20);
    std::memcpy(trailing.data() + 12, &size, sizeof(size));
    fixChecksum(trailing);
    expectFormatError(trailing, "unexpected data after the program");

    // The first function must be the script: its type is the first byte after the compiler version and the table
    // of the source files (count and one name) and the source root (4.18, empty).
    const auto versionLength = std::string(IKIZAMA_VERSION).size();
    const auto functionStart = 20 + 4 + versionLength + 4 + 4 + std::string("sample.iki").size() + 4;
    auto notScript = valid;
    notScript[functionStart] = std::byte{0};
    fixChecksum(notScript);
    expectFormatError(notScript, "does not start with the script");

    auto badType = valid;
    badType[functionStart] = std::byte{9};
    fixChecksum(badType);
    expectFormatError(badType, "invalid function type");
}

TEST(BytecodeTests, invalidDebugInformation)
{
    // T53: the tables of the locals and of the statements are checked against the code.
    const auto withInner = [](const auto& change) {
        auto script = sampleScript();
        change(*script->chunk().functions().front());
        return BytecodeWriter(BytecodeWriter::Options{true, "sample.iki"}).write(*script);
    };
    expectFormatError(withInner([](Function& f) { f.debugInfo().locals[0].end = 100; }), "invalid local table");
    expectFormatError(withInner([](Function& f) { f.debugInfo().locals[1].start = -1; }), "local start");
    expectFormatError(withInner([](Function& f) { std::swap(f.debugInfo().locals[0], f.debugInfo().locals[1]); }),
                      "invalid local table");
    expectFormatError(withInner([](Function& f) { f.debugInfo().statements[1].offset = 0; }),
                      "invalid statement table");
    expectFormatError(withInner([](Function& f) { f.debugInfo().statements[1].offset = 100; }),
                      "invalid statement table");
    expectFormatError(withInner([](Function& f) { f.debugInfo().statements[0].span.fileId = 3; }),
                      "invalid source file 3 in the statement table of function 'inner'");
}

TEST(BytecodeTests, everyTruncationIsAnError)
{
    // Never a crash, always a clean error, whatever the length (also with the size in the header adjusted, so that
    // the truncation is found by the structural checks).
    const auto valid = sampleFile();

    for (std::size_t length = 0; length < valid.size(); ++length) {
        std::vector<std::byte> truncated(valid.begin(), valid.begin() + static_cast<std::ptrdiff_t>(length));
        EXPECT_THROW(std::ignore = BytecodeReader().read(truncated), BytecodeFormatException) << length;

        if (length > 20) {
            const auto size = static_cast<std::uint32_t>(length - 20);
            std::memcpy(truncated.data() + 12, &size, sizeof(size));
            fixChecksum(truncated);
            EXPECT_THROW(std::ignore = BytecodeReader().read(truncated), BytecodeFormatException) << length;
        }
    }
}

TEST(BytecodeTests, files)
{
    const auto path = std::filesystem::temp_directory_path() / "ikizama_bytecodetests.ikb";
    writeBytecodeFile(path, sampleFile());
    EXPECT_EQ(readBytecodeFile(path), sampleFile());
    std::filesystem::remove(path);
    EXPECT_THROW(std::ignore = readBytecodeFile(path), std::runtime_error);
}

// T45: the export table, and files of an older minor version (before 3.2) without it.
TEST(BytecodeTests, exportTable)
{
    auto script = sampleScript();
    script->setExports({Function::Export{"geo::area",
                                         2,
                                         Function::Export::Kind::Function,
                                         Type::function({Type(VariableType::Real)}, Type(VariableType::Real))},
                        Function::Export{"count", 1, Function::Export::Kind::Variable, Type(VariableType::Int)}});
    const auto bytes = BytecodeWriter(BytecodeWriter::Options{true, "sample.iki"}).write(*script);
    const auto program = BytecodeReader().read(bytes);
    ASSERT_EQ(program.script->exports().size(), 2u);
    EXPECT_EQ(program.script->exports()[0].name, "geo::area");
    EXPECT_EQ(program.script->exports()[0].slot, 2);
    EXPECT_EQ(program.script->exports()[0].kind, Function::Export::Kind::Function);
    EXPECT_EQ(program.script->exports()[0].type.toString(), "(real) -> real");
    EXPECT_EQ(program.script->findExport("count")->type, Type(VariableType::Int));

    // T34: the files of the format 3 (before the class objects) are not read any more.
    auto old = sampleFile();
    old[4] = std::byte{3};
    old[6] = std::byte{10};
    fixChecksum(old);
    EXPECT_THROW(std::ignore = BytecodeReader().read(old), BytecodeFormatException);
}

// T28: a library (.ikl): its name and version, its classes; the imports of compiled libraries, which are the upvalues
// of the script.
TEST(BytecodeTests, libraryAndImports)
{
    const auto point = Type::classType("%geo::Point", "Point");
    auto script = std::make_shared<Function>(Function::Type::Script, "geo", Type(), 0);
    OpUpvalueVariableWriter(script->chunk(), 0, 0).write();
    OpReturnWriter(script->chunk(), 0).write();
    script->imports().libraries.push_back(Function::Imports::Library{"units", "2.0.1"});
    script->imports().symbols.push_back(
        Function::Imports::Symbol{0, "meter", Function::Export::Kind::Constant, Type(VariableType::Real)});
    script->imports().classes.push_back(
        Function::Imports::Class{0,
                                 "%units::Length",
                                 {{"value", Type(VariableType::Real)}},
                                 {{"length", Type::function({}, Type(VariableType::Real))}}});
    std::ignore = script->addUpvalue(false, 0);
    // T34: a base class, the visibility of the members, an abstract method.
    Function::ClassExport exported{
        "Point",
        "%geo::Point",
        "Point",
        "%geo::Shape",
        true,
        4,
        {{"x", Type(VariableType::Real), Function::Visibility::Public},
         {"y", Type(VariableType::Real), Function::Visibility::Protected}},
        {{"init", 0, Type::function({point}, point)},
         {"length", 1, Type::function({point}, Type(VariableType::Real))},
         {"area", 0, Type::function({point}, Type(VariableType::Real)), Function::Visibility::Protected, true}}};
    script->setClasses({exported});

    BytecodeWriter::Options options{true, "geo.iki"};
    options.library = LibraryInfo{"geo", "1.0.0"};
    const auto bytes = BytecodeWriter(options).write(*script);
    const auto program = BytecodeReader().read(bytes);
    ASSERT_TRUE(program.library.has_value());
    EXPECT_EQ(program.library->name, "geo");
    EXPECT_EQ(program.library->version, "1.0.0");
    ASSERT_EQ(program.script->classes().size(), 1u);
    const auto& c = program.script->classes().front();
    EXPECT_EQ(c.name, "Point");
    EXPECT_EQ(c.id, "%geo::Point");
    EXPECT_EQ(c.fields.size(), 2u);
    EXPECT_EQ(c.findMethod("length")->slot, 1);
    EXPECT_EQ(c.findMethod("length")->type.toString(), "(geo::Point) -> real");
    EXPECT_EQ(c.base, "%geo::Shape");
    EXPECT_TRUE(c.isAbstract);
    EXPECT_EQ(c.classSlot, 4);
    EXPECT_EQ(c.fields[1].visibility, Function::Visibility::Protected);
    EXPECT_TRUE(c.findMethod("area")->isAbstract);
    EXPECT_EQ(c.findMethod("area")->visibility, Function::Visibility::Protected);
    EXPECT_FALSE(c.findMethod("length")->isAbstract);
    const auto& imports = program.script->imports();
    ASSERT_EQ(imports.libraries.size(), 1u);
    EXPECT_EQ(imports.libraries[0].version, "2.0.1");
    ASSERT_EQ(imports.symbols.size(), 1u);
    EXPECT_EQ(imports.symbols[0].name, "meter");
    EXPECT_EQ(imports.symbols[0].kind, Function::Export::Kind::Constant);
    ASSERT_EQ(imports.classes.size(), 1u);
    EXPECT_EQ(imports.classes[0].fields[0].name, "value");
    ASSERT_EQ(imports.classes[0].methods.size(), 1u);
    EXPECT_EQ(imports.classes[0].methods[0].name, "length");

    // A program is not a library: no name, no classes.
    EXPECT_FALSE(BytecodeReader().read(sampleFile()).library.has_value());
    const auto expectInvalid = [](const std::shared_ptr<Function>& f, const std::string& message, bool library) {
        BytecodeWriter::Options writerOptions{true, "x.iki"};

        if (library) {
            writerOptions.library = LibraryInfo{"x", "1"};
        }

        try {
            std::ignore = BytecodeReader().read(BytecodeWriter(writerOptions).write(*f));
            ADD_FAILURE() << "read: " << message;
        } catch (const BytecodeFormatException& e) {
            EXPECT_NE(std::string(e.what()).find(message), std::string::npos) << e.what();
        }
    };
    expectInvalid(script, "classes in a program", false);

    // The upvalues of a script are its imported names, in order.
    auto noImports = std::make_shared<Function>(Function::Type::Script, "main", Type(), 0);
    OpUpvalueVariableWriter(noImports->chunk(), 0, 0).write();
    OpReturnWriter(noImports->chunk(), 0).write();
    std::ignore = noImports->addUpvalue(false, 0);
    expectInvalid(noImports, "the upvalues of the script are not its imported names", false);

    auto wrongLibrary = std::make_shared<Function>(Function::Type::Script, "main", Type(), 0);
    OpReturnWriter(wrongLibrary->chunk(), 0).write();
    wrongLibrary->imports().symbols.push_back(
        Function::Imports::Symbol{3, "f", Function::Export::Kind::Function, Type()});
    expectInvalid(wrongLibrary, "invalid library index 3", false);

    // T28b (4.24): the enums of a library and the ones the script uses.
    auto withEnums = std::make_shared<Function>(Function::Type::Script, "geo", Type(), 0);
    OpReturnWriter(withEnums->chunk(), 0).write();
    withEnums->imports().libraries.push_back(Function::Imports::Library{"units", "2.0.1"});
    withEnums->imports().enums.push_back(Function::Imports::Enum{0, "%units::Unit", "\nMeter=0"});
    Function::EnumExport color;
    color.name = "Color";
    color.id = "%geo::Color";
    color.members = {{"Red", 0}, {"Green", 5}};
    color.members[1].deprecation = Function::Deprecation{"use `Red`", ""};
    Function::EnumExport option;
    option.id = "%geo::Option";
    option.hasData = true;
    const auto parameter = Type::typeParameter("T", "T");
    option.typeParameters = {parameter};
    option.members = {{"None"}, {"Some", 0, false, {""}, {parameter}}, {"Pair", 0, true, {"a", "b"}, {point, point}}};
    withEnums->setEnums({color, option});
    const auto read = BytecodeReader().read(BytecodeWriter(options).write(*withEnums));
    ASSERT_EQ(read.script->enums().size(), 2u);
    const auto& readColor = read.script->enums()[0];
    EXPECT_EQ(readColor.name, "Color");
    EXPECT_EQ(readColor.shape(), "\nRed=0\nGreen=5");
    ASSERT_TRUE(readColor.members[1].deprecation.has_value());
    EXPECT_EQ(readColor.members[1].deprecation->note, "use `Red`");
    const auto& readOption = read.script->enums()[1];
    EXPECT_EQ(readOption.name, "");
    EXPECT_TRUE(readOption.hasData);
    EXPECT_EQ(readOption.shape(), option.shape());
    EXPECT_EQ(readOption.shape(), "<'T>\nNone()\nSome('T)\nPair{a:%geo::Point,b:%geo::Point}");
    ASSERT_EQ(read.script->imports().enums.size(), 1u);
    EXPECT_EQ(read.script->imports().enums[0].shape, "\nMeter=0");
    expectInvalid(withEnums, "enums in a program", false);

    // An invalid library name.
    BytecodeWriter::Options badName{true, "x.iki"};
    badName.library = LibraryInfo{"two words", "1"};
    EXPECT_THROW(std::ignore = BytecodeReader().read(BytecodeWriter(badName).write(*sampleScript())),
                 BytecodeFormatException);
}
