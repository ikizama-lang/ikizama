#pragma once

// U01: the third-party libraries linked into the GUI (DU6) with the versions they report at run time; for the
// `--version` of the runner (U11), its credits and the test that every one of them links on every platform.
#include <string>
#include <vector>

namespace ikizama::gui {

struct Dependency
{
    std::string name;
    std::string version;
};

std::vector<Dependency> dependencies();

} // namespace ikizama::gui
