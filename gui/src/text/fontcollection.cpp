#include "text/fontcollection.h"

#include "platform/fontfolders.h"
#include "text/embeddedfonts.h"
#include "text/fontimpl.h"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_iostream.h>

#include <unicode/uchar.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iterator>
#include <set>
#include <tuple>

namespace ikizama::gui {

namespace {

std::string lowercase(std::string_view text)
{
    std::string result(text);
    std::transform(result.begin(), result.end(), result.begin(), [](char c) {
        return c >= 'A' && c <= 'Z' ? char(c - 'A' + 'a') : c;
    });
    return result;
}

bool sameName(std::string_view a, std::string_view b)
{
    return a.size() == b.size() && lowercase(a) == lowercase(b);
}

// How far a face is from the weight asked, as CSS matches the weights (CSS Fonts 4, "font-weight"): between 400 and
// 500 the heavier ones up to 500 first, then the lighter ones, then the heavier ones beyond 500; below 400 the lighter
// ones first; above 500 the heavier ones first. A smaller tuple is a better face.
std::pair<int, float> weightDistance(float minimum, float maximum, float desired)
{
    if (desired >= minimum && desired <= maximum) {
        return {0, 0.0F};
    }

    const float nearest = desired < minimum ? minimum : maximum;
    const bool heavier = nearest > desired;

    if (desired >= 400 && desired <= 500) {
        if (heavier && nearest <= 500) {
            return {1, nearest - desired};
        }

        if (!heavier) {
            return {2, desired - nearest};
        }

        return {3, nearest - desired};
    }

    if (desired < 400) {
        return heavier ? std::pair{2, nearest - desired} : std::pair{1, desired - nearest};
    }

    return heavier ? std::pair{1, nearest - desired} : std::pair{2, desired - nearest};
}

// The order in which the system fonts are tried: Noto Sans and the usual sans serif faces first, the regular styles
// before the others, monospaced and serif faces last. A smaller score is tried first.
int preference(std::string_view path)
{
    const std::size_t slash = path.find_last_of("/\\");
    const std::string name = lowercase(slash == std::string_view::npos ? path : path.substr(slash + 1));
    auto has = [&](std::string_view part) {
        return name.find(part) != std::string::npos;
    };
    int score = 3;
    if (has("notosans") || has("noto sans")) {
        score = 0;
    }
    else if (has("noto")) {
        score = 1;
    }
    else if (has("dejavusans") || has("segoeui") || has("arial") || has("helvetica") || has("sfns") ||
             has("liberationsans")) {
        score = 2;
    }

    for (const std::string_view style : {"bold",
                                         "italic",
                                         "oblique",
                                         "light",
                                         "thin",
                                         "black",
                                         "medium",
                                         "heavy",
                                         "condensed",
                                         "semi",
                                         "extra",
                                         "narrow",
                                         "display",
                                         "ui-"}) {
        if (has(style)) {
            score += 10;
            break;
        }
    }

    if (has("mono") || (has("serif") && !has("sans")) || has("code")) {
        score += 5;
    }

    return score;
}

// FreeType reads a system font through SDL (UTF-8 paths on every platform) without loading the whole file.
unsigned long readStream(FT_Stream stream, unsigned long offset, unsigned char* buffer, unsigned long count)
{
    auto* io = static_cast<SDL_IOStream*>(stream->descriptor.pointer);

    if (SDL_SeekIO(io, Sint64(offset), SDL_IO_SEEK_SET) < 0) {
        return count == 0 ? 1 : 0;
    }

    if (count == 0) {
        return 0;
    }

    return static_cast<unsigned long>(SDL_ReadIO(io, buffer, count));
}

void closeStream(FT_Stream)
{
}

} // namespace

bool isFontIgnorable(char32_t c)
{
    return c == 0x200d                        // zero width joiner
           || c == 0x200c                     // zero width non-joiner
           || (c >= 0xfe00 && c <= 0xfe0f)    // variation selectors
           || (c >= 0xe0100 && c <= 0xe01ef)  // variation selectors supplement
           || (c >= 0x1f3fb && c <= 0x1f3ff)  // skin tone modifiers (the color fonts have them; if not, a swatch)
           || (c >= 0xe0020 && c <= 0xe007f); // tags (flags of subdivisions)
}

bool isEmojiPresentation(std::u32string_view cluster)
{
    if (cluster.empty()) {
        return false;
    }

    if (cluster.find(U'︎') != std::u32string_view::npos) {
        return false;
    }

    if (cluster.find(U'️') != std::u32string_view::npos) {
        return true;
    }

    // A keycap or a flag (regional indicators) is an emoji in a sequence.
    if (cluster.find(U'⃣') != std::u32string_view::npos || (cluster.front() >= 0x1f1e6 && cluster.front() <= 0x1f1ff)) {
        return true;
    }

    return u_hasBinaryProperty(UChar32(cluster.front()), UCHAR_EMOJI_PRESENTATION) != 0;
}

FontStack::FontStack(std::vector<std::shared_ptr<Font>> fonts, FontCollection* collection, float weight, bool italic)
    : m_fonts(std::move(fonts))
    , m_collection(collection)
    , m_weight(weight)
    , m_italic(italic)
{
}

std::shared_ptr<Font> FontStack::select(std::u32string_view cluster) const
{
    if (m_fonts.empty()) {
        return nullptr;
    }

    auto covers = [&](const Font& font) {
        bool any = false;

        for (const char32_t c : cluster) {
            if (isFontIgnorable(c)) {
                continue;
            }

            if (!font.hasCharacter(c)) {
                return false;
            }

            any = true;
        }

        return any;
    };
    // White space and controls take the font of the text around them (the primary one, unless the run picks better).
    bool visible = false;

    for (const char32_t c : cluster) {
        if (!isFontIgnorable(c) && !u_isUWhiteSpace(UChar32(c)) && !u_iscntrl(UChar32(c))) {
            visible = true;
        }
    }

    if (!visible) {
        return m_fonts.front();
    }

    const bool emoji = isEmojiPresentation(cluster);

    if (emoji) {
        for (const auto& font : m_fonts) {
            if (font->face().isColor() && covers(*font)) {
                return font;
            }
        }
    }

    for (const auto& font : m_fonts) {
        if (covers(*font)) {
            return font;
        }
    }

    if (m_collection != nullptr) {
        if (auto font = m_collection->systemFallback(cluster, emoji, m_weight, m_italic)) {
            return font;
        }
    }

    return m_fonts.front();
}

// A face of a system font file, scanned: its names and the characters it has.
struct FontCollection::SystemFace
{
    std::size_t file = 0;
    int index = 0;
    std::string family;
    bool color = false;
    // Sorted ranges [first, last] of the characters.
    std::vector<std::pair<char32_t, char32_t>> ranges;

    [[nodiscard]] bool has(char32_t c) const
    {
        auto it = std::upper_bound(
            ranges.begin(), ranges.end(), c, [](char32_t value, const auto& range) { return value < range.first; });
        return it != ranges.begin() && std::prev(it)->second >= c;
    }
    [[nodiscard]] bool covers(std::u32string_view cluster) const
    {
        bool any = false;

        for (const char32_t c : cluster) {
            if (isFontIgnorable(c)) {
                continue;
            }

            if (!has(c)) {
                return false;
            }

            any = true;
        }

        return any;
    }
};

FontCollection::FontCollection() : FontCollection(Options{})
{
}

FontCollection::FontCollection(Options options) : m_options(std::move(options))
{
    if (m_options.embeddedFonts) {
        for (const EmbeddedFont& font : embeddedFonts()) {
            std::string error;

            if (auto face = FontFace::fromStaticMemory(font.data, font.size, std::string(font.name), 0, error)) {
                addFace(std::move(face), DefaultFamily);
            }
        }
    }
}

FontCollection::~FontCollection() = default;

bool FontCollection::addFile(const std::string& path, std::string& error, std::string_view family)
{
    auto faces = FontFace::loadAll(path, error);

    if (faces.empty()) {
        return false;
    }

    for (auto& face : faces) {
        addFace(std::move(face), family);
    }

    return true;
}

bool FontCollection::addMemory(std::string data, const std::string& name, std::string& error, std::string_view family)
{
    auto first = FontFace::fromMemory(data, name, 0, error);

    if (!first) {
        return false;
    }

    const int count = first->faceCount();
    addFace(std::move(first), family);

    for (int index = 1; index < count; ++index) {
        auto face = FontFace::fromMemory(data, name, index, error);

        if (!face) {
            return false;
        }

        addFace(std::move(face), family);
    }

    return true;
}

void FontCollection::addFace(std::shared_ptr<FontFace> face, std::string_view family)
{
    if (!face) {
        return;
    }

    const std::lock_guard lock(m_lock);
    const std::string name = family.empty() ? face->family() : std::string(family);
    Family* existing = findFamily(name);

    if (existing == nullptr) {
        existing = &m_families.emplace_back(Family{name, {}});
    }

    existing->faces.push_back(std::move(face));
    m_stacks.clear();
}

std::vector<std::string> FontCollection::families() const
{
    const std::lock_guard lock(m_lock);
    std::vector<std::string> result;

    for (const Family& family : m_families) {
        result.push_back(family.name);
    }

    return result;
}

bool FontCollection::hasFamily(std::string_view family) const
{
    const std::lock_guard lock(m_lock);
    return findFamily(family) != nullptr;
}

const FontCollection::Family* FontCollection::findFamily(std::string_view name) const
{
    for (const Family& family : m_families) {
        if (sameName(family.name, name)) {
            return &family;
        }
    }

    // The name the faces give themselves ("Inter Variable" for the embedded Inter).
    for (const Family& family : m_families) {
        for (const auto& face : family.faces) {
            if (sameName(face->family(), name)) {
                return &family;
            }
        }
    }

    return nullptr;
}

std::shared_ptr<Font> FontCollection::fontOf(const std::shared_ptr<FontFace>& face, float weight, bool italic)
{
    const auto key = std::make_tuple(face.get(), weight, italic);

    if (const auto found = m_fonts.find(key); found != m_fonts.end()) {
        return found->second;
    }

    auto font = Font::create(face, weight, italic);
    m_fonts.emplace(key, font);
    return font;
}

std::shared_ptr<Font> FontCollection::bestOf(const Family& family, float weight, bool italic)
{
    const FontFace* best = nullptr;
    std::shared_ptr<FontFace> bestShared;
    std::tuple<int, int, float> bestScore{};

    for (const auto& face : family.faces) {
        const auto [group, distance] = weightDistance(face->minimumWeight(), face->maximumWeight(), weight);
        const std::tuple<int, int, float> score{face->isItalic() == italic ? 0 : 1, group, distance};

        if (best == nullptr || score < bestScore) {
            best = face.get();
            bestShared = face;
            bestScore = score;
        }
    }

    return bestShared ? fontOf(bestShared, weight, italic) : nullptr;
}

std::shared_ptr<const FontStack> FontCollection::stack(std::span<const std::string> families, float weight, bool italic)
{
    std::string key;

    for (const std::string& family : families) {
        key += lowercase(family);
        key += '\n';
    }

    key += std::to_string(weight) + (italic ? " italic" : "");
    const std::lock_guard lock(m_lock);

    if (const auto found = m_stacks.find(key); found != m_stacks.end()) {
        return found->second;
    }

    // U29: a family named that is not registered may be one of the system.
    if (m_options.systemFonts) {
        for (const std::string& family : families) {
            if (findFamily(family) == nullptr && m_systemFamiliesAsked.insert(lowercase(family)).second) {
                addSystemFamily(family);
            }
        }
    }

    std::vector<const Family*> order;
    auto add = [&](const Family* family) {
        if (family != nullptr && std::find(order.begin(), order.end(), family) == order.end()) {
            order.push_back(family);
        }
    };

    for (const std::string& family : families) {
        add(findFamily(family));
    }

    add(findFamily(DefaultFamily));

    for (const Family& family : m_families) {
        add(&family);
    }

    std::vector<std::shared_ptr<Font>> fonts;

    for (const Family* family : order) {
        if (auto font = bestOf(*family, weight, italic)) {
            fonts.push_back(std::move(font));
        }
    }

    auto result = std::make_shared<const FontStack>(std::move(fonts), this, weight, italic);
    m_stacks.emplace(std::move(key), result);
    return result;
}

void FontCollection::listSystemFiles()
{
    m_systemListed = true;
    std::vector<std::string> folders =
        m_options.systemFolders.empty() ? platform::fontFolders() : m_options.systemFolders;
    std::set<std::string> seen;
    std::vector<std::string> files;
    // Breadth-first, a few levels deep (the font folders of Linux nest by package).
    std::vector<std::pair<std::string, int>> pending;

    for (const std::string& folder : folders) {
        pending.emplace_back(folder, 0);
    }

    while (!pending.empty()) {
        auto [folder, depth] = std::move(pending.back());
        pending.pop_back();
        int count = 0;
        char** entries = SDL_GlobDirectory(folder.c_str(), nullptr, 0, &count);

        if (entries == nullptr) {
            continue;
        }

        for (int i = 0; i < count; ++i) {
            std::string path = folder;

            if (!path.empty() && path.back() != '/' && path.back() != '\\') {
                path.push_back('/');
            }

            path += entries[i];
            SDL_PathInfo info{};

            if (!SDL_GetPathInfo(path.c_str(), &info)) {
                continue;
            }

            if (info.type == SDL_PATHTYPE_DIRECTORY) {
                if (depth < 6) {
                    pending.emplace_back(path, depth + 1);
                }

                continue;
            }

            const std::string lower = lowercase(path);

            if ((lower.ends_with(".ttf") || lower.ends_with(".otf") || lower.ends_with(".ttc") ||
                 lower.ends_with(".otc")) &&
                seen.insert(path).second) {
                files.push_back(std::move(path));
            }
        }

        SDL_free(entries);
    }

    std::stable_sort(files.begin(), files.end(), [](const std::string& a, const std::string& b) {
        return std::pair{preference(a), a} < std::pair{preference(b), b};
    });
    m_systemFiles = std::move(files);
    m_statistics.systemFiles = m_systemFiles.size();
}

bool FontCollection::scanSystemFile(std::size_t file)
{
    // U29: a file may be scanned out of order (addSystemFamily()), once.
    m_scannedFiles.resize(m_systemFiles.size(), false);

    if (m_scannedFiles[file]) {
        return true;
    }

    m_scannedFiles[file] = true;
    const std::string& path = m_systemFiles[file];
    SDL_IOStream* io = SDL_IOFromFile(path.c_str(), "rb");

    if (io == nullptr) {
        return false;
    }

    FT_Library library = nullptr;

    if (FT_Init_FreeType(&library) != 0) {
        SDL_CloseIO(io);
        return false;
    }

    FT_StreamRec stream{};
    stream.size = static_cast<unsigned long>(std::max<Sint64>(SDL_GetIOSize(io), 0));
    stream.descriptor.pointer = io;
    stream.read = readStream;
    stream.close = closeStream;
    FT_Open_Args arguments{};
    arguments.flags = FT_OPEN_STREAM;
    arguments.stream = &stream;
    int count = 1;

    for (int index = 0; index < count; ++index) {
        FT_Face face = nullptr;

        if (FT_Open_Face(library, &arguments, index, &face) != 0) {
            break;
        }

        count = int(std::max<FT_Long>(1, face->num_faces));

        if (FT_IS_SFNT(face)) {
            auto scanned = std::make_unique<SystemFace>();
            scanned->file = file;
            scanned->index = index;
            scanned->family = face->family_name != nullptr ? face->family_name : "";
            scanned->color = FT_HAS_COLOR(face);
            FT_UInt glyph = 0;

            for (FT_ULong c = FT_Get_First_Char(face, &glyph); glyph != 0; c = FT_Get_Next_Char(face, c, &glyph)) {
                const auto character = char32_t(c);

                if (!scanned->ranges.empty() && scanned->ranges.back().second + 1 == character) {
                    scanned->ranges.back().second = character;
                }
                else {
                    scanned->ranges.emplace_back(character, character);
                }
            }

            std::sort(scanned->ranges.begin(), scanned->ranges.end());
            m_systemFaces.push_back(std::move(scanned));
            ++m_statistics.systemFacesScanned;
        }

        FT_Done_Face(face);
    }

    FT_Done_FreeType(library);
    SDL_CloseIO(io);
    return true;
}

std::shared_ptr<Font> FontCollection::systemFallback(std::u32string_view cluster, bool emoji, float weight, bool italic)
{
    if (!m_options.systemFonts) {
        return nullptr;
    }

    const std::lock_guard lock(m_lock);

    if (!m_systemListed) {
        listSystemFiles();
    }

    // The faces in the order of their files: the ones scanned first, then the files not scanned yet, one at a time.
    auto find = [&](bool needColor) -> const SystemFace* {
        std::size_t face = 0;

        while (true) {
            for (; face < m_systemFaces.size(); ++face) {
                const SystemFace& candidate = *m_systemFaces[face];

                if ((!needColor || candidate.color) && candidate.covers(cluster)) {
                    return &candidate;
                }
            }

            if (m_systemScanned >= m_systemFiles.size()) {
                return nullptr;
            }

            scanSystemFile(m_systemScanned++);
        }
    };
    const SystemFace* found = emoji ? find(true) : nullptr;

    if (found == nullptr) {
        found = find(false);
    }

    if (found == nullptr) {
        return nullptr;
    }

    const auto key = std::make_pair(m_systemFiles[found->file], found->index);
    auto loaded = m_systemLoaded.find(key);

    if (loaded == m_systemLoaded.end()) {
        std::string error;
        auto face = FontFace::load(key.first, key.second, error);

        if (!face) {
            return nullptr;
        }

        ++m_statistics.systemFacesLoaded;
        loaded = m_systemLoaded.emplace(key, std::move(face)).first;
    }

    return fontOf(loaded->second, weight, italic);
}

void FontCollection::addSystemFamily(const std::string& name)
{
    if (!m_systemListed) {
        listSystemFiles();
    }

    const std::vector<std::string> candidates =
        sameName(name, "monospace") ? platform::monospaceFamilies() : std::vector<std::string>{name};
    // The letters and digits of a name, lower case: the files are often named so (DejaVuSansMono-Bold.ttf).
    const auto squeezed = [](std::string_view text) {
        std::string result;

        for (const char c : text) {
            if (std::isalnum(static_cast<unsigned char>(c)) != 0) {
                result.push_back(char(std::tolower(static_cast<unsigned char>(c))));
            }
        }

        return result;
    };
    // The files whose names look like a candidate first: most of the time the others need not be scanned.
    const auto faces = [&](const std::string& family) {
        std::vector<const SystemFace*> found;

        for (const auto& face : m_systemFaces) {
            if (sameName(face->family, family)) {
                found.push_back(face.get());
            }
        }

        return found;
    };
    const auto scanLike = [&](const std::string& family) {
        const std::string wanted = squeezed(family);

        for (std::size_t file = 0; file < m_systemFiles.size(); ++file) {
            std::string_view stem = m_systemFiles[file];
            stem = stem.substr(stem.find_last_of("/\\") + 1);
            stem = stem.substr(0, stem.rfind('.'));

            if (squeezed(stem).starts_with(wanted)) {
                scanSystemFile(file);
            }
        }
    };
    std::vector<const SystemFace*> found;

    for (const std::string& candidate : candidates) {
        scanLike(candidate);
        found = faces(candidate);

        if (!found.empty()) {
            break;
        }
    }

    if (found.empty()) {
        // Every file then, once.
        for (std::size_t file = 0; file < m_systemFiles.size(); ++file) {
            scanSystemFile(file);
        }

        m_systemScanned = m_systemFiles.size();

        for (const std::string& candidate : candidates) {
            found = faces(candidate);

            if (!found.empty()) {
                break;
            }
        }
    }

    if (found.empty()) {
        return;
    }

    Family family{name, {}};

    for (const SystemFace* face : found) {
        const auto key = std::make_pair(m_systemFiles[face->file], face->index);
        auto loaded = m_systemLoaded.find(key);

        if (loaded == m_systemLoaded.end()) {
            std::string error;
            auto loadedFace = FontFace::load(key.first, key.second, error);

            if (!loadedFace) {
                continue;
            }

            ++m_statistics.systemFacesLoaded;
            loaded = m_systemLoaded.emplace(key, std::move(loadedFace)).first;
        }

        family.faces.push_back(loaded->second);
    }

    if (!family.faces.empty()) {
        m_families.push_back(std::move(family));
        m_stacks.clear();
    }
}

FontCollection::Statistics FontCollection::statistics() const
{
    const std::lock_guard lock(m_lock);
    return m_statistics;
}

} // namespace ikizama::gui
