#include "render/imageloading.h"

#include "render/icons.h"

#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_thread.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_surface.h>
#include <SDL3_image/SDL_image.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <map>
#include <optional>

namespace ikizama::gui {

namespace {

// The contents that live, by their key (a path, or "icon:" and a name): a load while one lives shares it.
class SharedContents
{
public:
    std::shared_ptr<const ImageContent> find(const std::string& key)
    {
        std::lock_guard lock(m_mutex);
        const auto found = m_contents.find(key);

        if (found == m_contents.end()) {
            return nullptr;
        }

        auto content = found->second.lock();

        if (!content) {
            m_contents.erase(found);
        }

        return content;
    }

    // The content kept, or the one another thread kept in the meantime.
    std::shared_ptr<const ImageContent> keep(const std::string& key, std::shared_ptr<const ImageContent> content)
    {
        std::lock_guard lock(m_mutex);
        auto& entry = m_contents[key];

        if (auto existing = entry.lock()) {
            return existing;
        }

        entry = content;

        // The entries of the contents gone, now and then.
        if (++m_kept % 64 == 0) {
            std::erase_if(m_contents, [](const auto& item) { return item.second.expired(); });
        }

        return content;
    }

private:
    std::mutex m_mutex;
    std::map<std::string, std::weak_ptr<const ImageContent>, std::less<>> m_contents;
    std::size_t m_kept = 0;
};

SharedContents& shared()
{
    static SharedContents contents;
    return contents;
}

bool looksLikeSvg(std::string_view bytes, std::string_view name)
{
    std::string extension;

    if (const auto dot = name.rfind('.'); dot != std::string_view::npos) {
        for (const char c : name.substr(dot + 1)) {
            extension.push_back(char(std::tolower(static_cast<unsigned char>(c))));
        }
    }

    if (extension == "svg") {
        return true;
    }

    // A document that starts with markup (an SVG without its extension).
    const auto first =
        std::find_if(bytes.begin(), bytes.end(), [](char c) { return !std::isspace(static_cast<unsigned char>(c)); });
    return first != bytes.end() && *first == '<';
}

// Only the formats of the documentation, each with its decoder. IMG_Load_IO() would try all those of SDL3_image, many of
// them old and rare (XCF, LBM, ANI, ...), where most of its memory errors with damaged files were found: an image can come
// from anybody.
SDL_Surface* loadRaster(SDL_IOStream* stream)
{
    if (IMG_isPNG(stream)) {
        return IMG_LoadPNG_IO(stream);
    }

    if (IMG_isJPG(stream)) {
        return IMG_LoadJPG_IO(stream);
    }

    if (IMG_isWEBP(stream)) {
        return IMG_LoadWEBP_IO(stream);
    }

    SDL_SetError("the formats are PNG, JPEG, WebP and SVG");
    return nullptr;
}

ImageResult decodeRaster(std::string_view bytes, std::string_view name)
{
    SDL_IOStream* stream = SDL_IOFromConstMem(bytes.data(), bytes.size());

    if (stream == nullptr) {
        return {nullptr, std::string(name) + ": " + SDL_GetError()};
    }

    SDL_Surface* decoded = loadRaster(stream);
    std::string error = decoded == nullptr ? SDL_GetError() : "";
    SDL_CloseIO(stream);

    if (decoded == nullptr) {
        return {nullptr, std::string(name) + ": not an image that can be read (" + error + ")"};
    }

    SDL_Surface* rgba = SDL_ConvertSurface(decoded, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(decoded);

    if (rgba == nullptr) {
        return {nullptr, std::string(name) + ": " + SDL_GetError()};
    }

    Image image{rgba->w, rgba->h, std::vector<std::uint8_t>(std::size_t(rgba->w) * std::size_t(rgba->h) * 4)};

    for (int y = 0; y < rgba->h; ++y) {
        std::memcpy(image.pixels.data() + std::size_t(y) * std::size_t(rgba->w) * 4,
                    static_cast<const std::uint8_t*>(rgba->pixels) + std::ptrdiff_t(y) * rgba->pitch,
                    std::size_t(rgba->w) * 4);
    }

    SDL_DestroySurface(rgba);

    if (image.empty()) {
        return {nullptr, std::string(name) + ": the image is empty"};
    }

    return {Bitmap::fromStraight(std::move(image)), {}};
}

std::size_t editDistance(std::string_view a, std::string_view b)
{
    std::vector<std::size_t> row(b.size() + 1);

    for (std::size_t j = 0; j <= b.size(); ++j) {
        row[j] = j;
    }

    for (std::size_t i = 1; i <= a.size(); ++i) {
        std::size_t diagonal = row[0];
        row[0] = i;

        for (std::size_t j = 1; j <= b.size(); ++j) {
            const std::size_t above = row[j];
            row[j] = std::min({row[j] + 1, row[j - 1] + 1, diagonal + (a[i - 1] == b[j - 1] ? 0 : 1)});
            diagonal = above;
        }
    }

    return row[b.size()];
}

// The built-in icon whose name is closest to the one given, when it is close enough to be a typo.
std::optional<std::string_view> closestIcon(std::string_view name)
{
    std::optional<std::string_view> best;
    std::size_t bestDistance = std::max<std::size_t>(2, name.size() / 3) + 1;

    for (const EmbeddedIcon& icon : embeddedIcons()) {
        const std::size_t distance = editDistance(name, icon.name);

        if (distance < bestDistance) {
            best = icon.name;
            bestDistance = distance;
        }
    }

    return best;
}

} // namespace

ImageResult decodeImage(std::string_view bytes, std::string_view name)
{
    if (looksLikeSvg(bytes, name)) {
        std::string error;
        auto content = VectorImage::parse(bytes, error);

        if (!content) {
            return {nullptr, std::string(name) + ": " + error};
        }

        return {std::move(content), {}};
    }

    return decodeRaster(bytes, name);
}

ImageResult loadImageFile(const std::string& path)
{
    if (auto content = shared().find(path)) {
        return {std::move(content), {}};
    }

    std::size_t size = 0;
    void* data = SDL_LoadFile(path.c_str(), &size);

    if (data == nullptr) {
        return {nullptr, "cannot read " + path + ": " + SDL_GetError()};
    }

    ImageResult result = decodeImage({static_cast<const char*>(data), size}, path);
    SDL_free(data);

    if (result.content) {
        result.content = shared().keep(path, std::move(result.content));
    }

    return result;
}

ImageResult loadIcon(std::string_view name)
{
    const std::string key = "icon:" + std::string(name);

    if (auto content = shared().find(key)) {
        return {std::move(content), {}};
    }

    const auto svg = iconSvg(name);

    if (!svg) {
        std::string message = "no icon is named \"" + std::string(name) + "\"";

        if (const auto closest = closestIcon(name)) {
            message += ": did you mean \"" + std::string(*closest) + "\"?";
        }

        return {nullptr, message};
    }

    ImageResult result = decodeImage(*svg, std::string(name) + ".svg");

    if (result.content) {
        result.content = shared().keep(key, std::move(result.content));
    }

    return result;
}

ImageLoader::ImageLoader(std::function<void()> notify) : m_notify(std::move(notify))
{
}

ImageLoader::~ImageLoader()
{
    {
        std::lock_guard lock(m_mutex);
        m_stopping = true;
    }
    m_wanted.notify_all();

    if (m_thread.joinable()) {
        m_thread.join();
    }
}

void ImageLoader::load(std::string path, std::function<void(ImageResult)> done)
{
    {
        std::lock_guard lock(m_mutex);
        m_queue.push_back({std::move(path), std::move(done), {}});
        ++m_pending;

        // The thread starts with the first load.
        if (!m_thread.joinable()) {
            m_thread = std::thread([this] {
                run();
                // A thread not made by SDL frees what SDL keeps for it (the text of its last error) itself.
                SDL_CleanupTLS();
            });
        }
    }
    m_wanted.notify_one();
}

void ImageLoader::run()
{
    std::unique_lock lock(m_mutex);

    while (true) {
        m_wanted.wait(lock, [this] { return m_stopping || !m_queue.empty(); });

        if (m_stopping) {
            return;
        }

        Request request = std::move(m_queue.front());
        m_queue.pop_front();
        lock.unlock();
        request.result = loadImageFile(request.path);
        lock.lock();
        m_finished.push_back(std::move(request));

        if (m_notify) {
            lock.unlock();
            m_notify();
            lock.lock();
        }
    }
}

void ImageLoader::deliver()
{
    std::vector<Request> finished;
    {
        std::lock_guard lock(m_mutex);
        finished.swap(m_finished);
        m_pending -= finished.size();
    }

    for (Request& request : finished) {
        request.done(std::move(request.result));
    }
}

std::size_t ImageLoader::pending() const
{
    std::lock_guard lock(m_mutex);
    return m_pending;
}

} // namespace ikizama::gui
