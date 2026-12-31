// U01: every library of DU6 links and reports its version.
#include "dependencies.h"

#include <gtest/gtest.h>

#include <algorithm>

namespace ikizama::gui::tests {

TEST(DependenciesTests, EveryLibraryReportsItsVersion)
{
    const auto libraries = dependencies();

    for (const char* name : {"SDL3", "SDL3_image", "FreeType", "HarfBuzz", "ICU", "lunasvg", "plutovg"}) {
        const auto found = std::find_if(
            libraries.begin(), libraries.end(), [&](const Dependency& dependency) { return dependency.name == name; });
        ASSERT_NE(found, libraries.end()) << name;
        EXPECT_FALSE(found->version.empty()) << name;
        EXPECT_NE(found->version, "?") << name;
        EXPECT_NE(found->version.find('.'), std::string::npos) << name << " " << found->version;
    }
}

} // namespace ikizama::gui::tests
