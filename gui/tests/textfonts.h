#pragma once

// U04: the fonts of the text tests: the embedded Inter and the fonts of tests/fonts (Noto Sans Arabic, Hebrew and JP,
// Noto Color Emoji), never the system ones (the profile of the tests, DU14), loaded once per process.
#include "text/fontcollection.h"
#include "text/textlayout.h"

#include <gtest/gtest.h>

#include <string>

namespace ikizama::gui::tests {

inline const char* const TestFontFiles[] = {
    "NotoSansArabic-Variable.ttf",
    "NotoSansHebrew-Variable.ttf",
    "NotoSansJP-Variable.ttf",
    "NotoColorEmoji.ttf",
};

inline std::string testFontPath(const std::string& file)
{
    return std::string(IKIZAMA_GUI_TEST_FONTS_DIR) + "/" + file;
}

inline FontCollection& testFonts()
{
    static FontCollection* collection = [] {
        auto* fonts = new FontCollection(FontCollection::Options{true, false, {}});

        for (const char* file : TestFontFiles) {
            std::string error;

            if (!fonts->addFile(testFontPath(file), error)) {
                ADD_FAILURE() << error;
            }
        }

        return fonts;
    }();
    return *collection;
}

// The family of the face of a glyph of a layout.
inline std::string familyOf(const TextLayout& layout, const LayoutGlyph& glyph)
{
    return layout.fonts[glyph.font]->face().family();
}

} // namespace ikizama::gui::tests
