#pragma once

// U04: the inside of a FontFace, shared by font.cpp (loading, rasterization), fontcollection.cpp and textlayout.cpp
// (shaping). FreeType and HarfBuzz appear only in the files of text/.
#include "text/font.h"

#include <ft2build.h>
#include FT_FREETYPE_H
#include <hb-ot.h>
#include <hb.h>

#include <mutex>

namespace ikizama::gui {

struct FontFace::Impl
{
    // The bytes of the file, read by FreeType and HarfBuzz in place: owned, or static (embedded).
    std::string owned;
    const unsigned char* bytes = nullptr;
    std::size_t size = 0;
    std::string family;
    std::string style;
    std::string name;
    int faceCount = 1;
    float weight = 400;
    float minimumWeight = 400;
    float maximumWeight = 400;
    bool variable = false;
    bool italic = false;
    bool color = false;
    FontMetrics metrics;
    unsigned int unitsPerEm = 1000;
    hb_blob_t* blob = nullptr;
    hb_face_t* hbFace = nullptr;
    // A font of the face at its default instance, for the coverage of the characters.
    hb_font_t* hbFont = nullptr;
    // The rasterization: FreeType is not thread-safe, the face is used under the lock.
    std::mutex lock;
    FT_Library library = nullptr;
    FT_Face face = nullptr;
    // The state set on the FreeType face, kept to avoid setting it again for every glyph.
    FT_F26Dot6 currentSize = 0;
    float currentWeight = -1;

    ~Impl();
};

} // namespace ikizama::gui
