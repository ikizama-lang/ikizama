#include "dependencies.h"

#include <SDL3/SDL_version.h>
#include <SDL3_image/SDL_image.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include <harfbuzz/hb.h>
#include <lunasvg.h>
#include <plutovg.h>
#include <unicode/uversion.h>

namespace ikizama::gui {

namespace {

std::string versionString(int version)
{
    return std::to_string(SDL_VERSIONNUM_MAJOR(version)) + "." + std::to_string(SDL_VERSIONNUM_MINOR(version)) + "." +
           std::to_string(SDL_VERSIONNUM_MICRO(version));
}

std::string freetypeVersion()
{
    FT_Library library = nullptr;

    if (FT_Init_FreeType(&library) != 0) {
        return "?";
    }

    FT_Int major = 0;
    FT_Int minor = 0;
    FT_Int patch = 0;
    FT_Library_Version(library, &major, &minor, &patch);
    FT_Done_FreeType(library);
    return std::to_string(major) + "." + std::to_string(minor) + "." + std::to_string(patch);
}

std::string icuVersion()
{
    UVersionInfo version{};
    u_getVersion(version);
    char text[U_MAX_VERSION_STRING_LENGTH]{};
    u_versionToString(version, text);
    return text;
}

} // namespace

std::vector<Dependency> dependencies()
{
    return {
        {"SDL3", versionString(SDL_GetVersion())},
        {"SDL3_image", versionString(IMG_Version())},
        {"FreeType", freetypeVersion()},
        {"HarfBuzz", hb_version_string()},
        {"ICU", icuVersion()},
        {"lunasvg", lunasvg_version_string()},
        {"plutovg", plutovg_version_string()},
    };
}

} // namespace ikizama::gui
