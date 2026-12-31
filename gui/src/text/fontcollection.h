#pragma once

// U04: the fonts an application can use (docs/text.md): the ones embedded in the library (Inter, regular and italic),
// the files the application registers and, when the system is allowed, the fonts installed on the system, scanned only
// when a character has no font (the standard folders of each platform, no fontconfig). A text asks for families, a
// weight and a style and gets a FontStack: the best face of each family it names, the default family, the other
// registered families, then the system for the characters none of them has.
//
// Threads: every function can be called from any thread (the caches are under a lock).
#include "text/font.h"

#include <map>
#include <memory>
#include <mutex>
#include <span>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ikizama::gui {

class FontCollection;

// The fonts of a text in order of preference; the first is the primary font (its metrics make the lines).
class FontStack
{
public:
    FontStack(std::vector<std::shared_ptr<Font>> fonts, FontCollection* collection, float weight, bool italic);

    [[nodiscard]] const std::vector<std::shared_ptr<Font>>& fonts() const
    {
        return m_fonts;
    }
    [[nodiscard]] const std::shared_ptr<Font>& primary() const
    {
        return m_fonts.front();
    }

    // The font of a grapheme cluster (a user-perceived character, e.g. an emoji with its modifiers): the first font
    // that has all its characters (joiners and variation selectors aside), a color one first for an emoji with emoji
    // presentation (by default or with U+FE0F); else a font of the system; else the primary font (its "missing glyph"
    // box).
    [[nodiscard]] std::shared_ptr<Font> select(std::u32string_view cluster) const;

private:
    std::vector<std::shared_ptr<Font>> m_fonts;
    FontCollection* m_collection;
    float m_weight;
    bool m_italic;
};

class FontCollection
{
public:
    struct Options
    {
        // The fonts embedded in the library (the family Inter); without them the first registered face is the
        // default.
        bool embeddedFonts = true;
        // The fonts of the system for the characters the registered ones do not have. Off in the profile of the tests
        // (DU14): only the embedded and registered fonts, the same on every machine.
        bool systemFonts = true;
        // The folders of the system fonts, searched with their subfolders; empty: those of the platform.
        std::vector<std::string> systemFolders;
    };

    // The family of the embedded fonts and the default of a text that names none.
    static constexpr std::string_view DefaultFamily = "Inter";

    FontCollection();
    explicit FontCollection(Options options);
    ~FontCollection();

    FontCollection(const FontCollection&) = delete;
    FontCollection& operator=(const FontCollection&) = delete;

    // Registers every face of a font file (OpenType, TrueType, collections); false on failure (error set). The
    // faces are known by their family (or by the one given).
    bool addFile(const std::string& path, std::string& error, std::string_view family = {});
    bool addMemory(std::string data, const std::string& name, std::string& error, std::string_view family = {});
    void addFace(std::shared_ptr<FontFace> face, std::string_view family = {});

    // The registered families, in order of registration.
    [[nodiscard]] std::vector<std::string> families() const;
    [[nodiscard]] bool hasFamily(std::string_view family) const;

    // The stack of a text: the families it names (unknown ones are looked for among the fonts of the system when it is
    // searched, U29, else skipped; case is ignored; `monospace` is a monospaced family of the system), then the default
    // family, then the other registered families. Kept: the same arguments give the same stack.
    [[nodiscard]] std::shared_ptr<const FontStack> stack(std::span<const std::string> families,
                                                         float weight,
                                                         bool italic);

    // A font of the system for a cluster, or nullptr: the first face, in the order of preference of the scan
    // (Noto Sans and the regular styles first), that has its characters; a color face first for an emoji.
    [[nodiscard]] std::shared_ptr<Font> systemFallback(std::u32string_view cluster,
                                                       bool emoji,
                                                       float weight,
                                                       bool italic);

    struct Statistics
    {
        // The system font files found and the faces scanned for their characters.
        std::size_t systemFiles = 0;
        std::size_t systemFacesScanned = 0;
        std::size_t systemFacesLoaded = 0;
    };
    [[nodiscard]] Statistics statistics() const;

private:
    struct Family
    {
        std::string name;
        std::vector<std::shared_ptr<FontFace>> faces;
    };
    struct SystemFace;

    // Under the lock.
    [[nodiscard]] const Family* findFamily(std::string_view name) const;
    Family* findFamily(std::string_view name)
    {
        return const_cast<Family*>(std::as_const(*this).findFamily(name));
    }
    std::shared_ptr<Font> fontOf(const std::shared_ptr<FontFace>& face, float weight, bool italic);
    std::shared_ptr<Font> bestOf(const Family& family, float weight, bool italic);
    void listSystemFiles();
    bool scanSystemFile(std::size_t file);
    // U29: a family that is not registered, from the fonts of the system, registered under the name (once per name; the
    // generic `monospace` is the first family of platform::monospaceFamilies() there).
    void addSystemFamily(const std::string& name);
    std::set<std::string> m_systemFamiliesAsked;
    std::vector<bool> m_scannedFiles;

    Options m_options;
    mutable std::mutex m_lock;
    std::vector<Family> m_families;
    std::map<std::string, std::shared_ptr<const FontStack>> m_stacks;
    std::map<std::tuple<const FontFace*, float, bool>, std::shared_ptr<Font>> m_fonts;
    // The system: the files in order of preference, scanned on demand.
    bool m_systemListed = false;
    std::vector<std::string> m_systemFiles;
    std::size_t m_systemScanned = 0;
    std::vector<std::unique_ptr<SystemFace>> m_systemFaces;
    std::map<std::pair<std::string, int>, std::shared_ptr<FontFace>> m_systemLoaded;
    Statistics m_statistics;
};

// Characters that never select a font: they join or modify their neighbours and come with the cluster.
[[nodiscard]] bool isFontIgnorable(char32_t character);
// The cluster wants a color emoji: emoji presentation by default or with U+FE0F, not U+FE0E.
[[nodiscard]] bool isEmojiPresentation(std::u32string_view cluster);

} // namespace ikizama::gui
