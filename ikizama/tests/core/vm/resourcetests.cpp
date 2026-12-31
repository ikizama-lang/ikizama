// U05: the paths of the resources (NativeParameter::resource, a property whose editor is "file"): a string literal given
// to one is relative to the file where it is written; the compiler makes it relative to the folder of the program.

#include <ikizama/core/common/native.h>
#include <ikizama/core/common/nativedeclarations.h>
#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/core/stdlib/stdlib.h>
#include <ikizama/tests/global/runner.h>

#include <gtest/gtest.h>

#include <string>
#include <vector>

using namespace ::ikizama::core::common;
using namespace ::ikizama::tests;

namespace {

const Type STRING{VariableType::String};
const Type NONE{VariableType::None};

struct Picture
{
    RawString source;
};

// What the natives received.
std::vector<std::string>& received()
{
    static std::vector<std::string> paths;
    return paths;
}

// `res::open(path, label)`: path is a resource, label is not; `res::Picture` with the property `source` (editor "file").
const NativeRegistry& resourceRegistry()
{
    static NativeRegistry registry;
    static const bool initialized = [] {
        ::ikizama::core::stdlib::addStandardLibrary(registry);
        auto& res = registry.module("res");
        std::vector<NativeParameter> parameters{NativeParameter("path"), NativeParameter("label")};
        parameters[0].resource = true;
        res.add(
            "open",
            Type::function({STRING, STRING}, NONE),
            [](NativeContext&, std::span<const Constant> args) {
                received().push_back(std::string(*args[0].p.data.as.ikiObject->toRawStringPtr()) + " " +
                                     std::string(*args[1].p.data.as.ikiObject->toRawStringPtr()));
                return createConstant();
            },
            parameters);
        auto& picture = res.addClass("Picture");
        picture.constructor({}, [&picture](NativeContext& context, std::span<const Constant>) {
            return context.makeInstance(picture, std::make_shared<Picture>());
        });
        picture.property(
            "source",
            STRING,
            [](NativeContext& context, std::span<const Constant> args) {
                return context.makeString(hostData<Picture>(args[0])->source);
            },
            [](NativeContext&, std::span<const Constant> args) {
                hostData<Picture>(args[0])->source = *args[1].p.data.as.ikiObject->toRawStringPtr();
                received().push_back(std::string(hostData<Picture>(args[0])->source));
                return createConstant();
            });
        PropertyMetadata metadata;
        metadata.editor = "file";
        picture.metadata("source", metadata);
        return true;
    }();
    (void)initialized;
    return registry;
}

} // namespace

TEST(ResourceTests, PathsAreRelativeToTheFolderOfTheProgram)
{
    EXPECT_EQ(resourcePath("logo.png", "views/card.iki"), "views/logo.png");
    EXPECT_EQ(resourcePath("../logo.png", "views/card.iki"), "logo.png");
    EXPECT_EQ(resourcePath("icons/a.svg", "views/deep/card.iki"), "views/deep/icons/a.svg");
    // The main file, a name, an absolute path, a scheme: as they are.
    EXPECT_EQ(resourcePath("logo.png", "main.iki"), "logo.png");
    EXPECT_EQ(resourcePath("save", "views/card.iki"), "save");
    EXPECT_EQ(resourcePath("/images/logo.png", "views/card.iki"), "/images/logo.png");
    EXPECT_EQ(resourcePath("C:/images/logo.png", "views/card.iki"), "C:/images/logo.png");
    EXPECT_EQ(resourcePath("", "views/card.iki"), "");
}

TEST(ResourceTests, LiteralsGivenToResourcesInAModuleAreRewritten)
{
    received().clear();
    auto loader = std::make_shared<::ikizama::core::compiler::MemoryModuleLoader>();
    loader->add("views/card.iki", R"(
import res;
export fun show() {
    res::open("logo.png", "logo.png");
    res::open("../top.png", "label");
    res::open("save", "label");
    const name = "computed.png";
    res::open(name, "label");
    const picture = res::Picture();
    picture.source = "photo.jpg";
}
)");
    RunOptions options;
    options.natives = &resourceRegistry();
    options.moduleLoader = loader;
    options.fileName = "main.iki";
    const auto result = runSource(UnicodeString::fromUTF8(R"(
import res;
import "views/card.iki";
res::open("main.png", "label");
card::show();
)"),
                                  options);
    ASSERT_FALSE(result.error) << result.diagnostics;
    // A literal of the module is made relative to the folder of the program; the one of the main file, a name, a value
    // that is not a literal and a parameter that is not a resource stay as they are.
    EXPECT_EQ(received(),
              (std::vector<std::string>{"main.png label",
                                        "views/logo.png logo.png",
                                        "top.png label",
                                        "save label",
                                        "computed.png label",
                                        "views/photo.jpg"}));
}

TEST(ResourceTests, DeclarationsKeepTheResources)
{
    const std::string written = writeNativeDeclarations(resourceRegistry(), {"res"});
    EXPECT_NE(written.find("\"resource\""), std::string::npos) << written;
    NativeRegistry declared;
    readNativeDeclarations(written, declared, "test");
    const auto* module = declared.findModule("res");
    ASSERT_NE(module, nullptr);
    const auto overloads = module->overloads("open");
    ASSERT_EQ(overloads.size(), 1u);
    ASSERT_EQ(overloads[0]->parameters.size(), 2u);
    EXPECT_TRUE(overloads[0]->parameters[0].resource);
    EXPECT_FALSE(overloads[0]->parameters[1].resource);
}
