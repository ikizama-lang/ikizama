#pragma once

// U05: image files decoded into contents (docs/images.md): PNG, JPEG, WebP and the other formats of SDL3_image as
// bitmaps, SVG files as vector images, the built-in icons by name. A file decoded while its content lives elsewhere is
// shared: the same path gives the same content (and the renderer one texture). Thread-safe.
//
// ImageLoader decodes on a thread of its own: an application's images load while its windows go on (the items show
// them when they are ready). Its results wait until the thread that asked takes them (deliver()), the VM thread.
#include "render/imagecontent.h"

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace ikizama::gui {

struct ImageResult
{
    // nullptr on failure.
    std::shared_ptr<const ImageContent> content;
    std::string error;
};

// The file decoded (a path in UTF-8): SVG by its extension or its first character, the others by SDL3_image.
[[nodiscard]] ImageResult loadImageFile(const std::string& path);
// The bytes of a file decoded (name: for the messages and the extension).
[[nodiscard]] ImageResult decodeImage(std::string_view bytes, std::string_view name);
// A built-in icon (render/icons.h).
[[nodiscard]] ImageResult loadIcon(std::string_view name);

class ImageLoader
{
public:
    // notify: called on the loader's thread when a result waits (the application wakes the thread that delivers).
    explicit ImageLoader(std::function<void()> notify = {});
    ~ImageLoader();
    ImageLoader(const ImageLoader&) = delete;
    ImageLoader& operator=(const ImageLoader&) = delete;

    // Decodes the file on the loader's thread; done is called by deliver() with the result.
    void load(std::string path, std::function<void(ImageResult)> done);
    // Calls done for the loads finished (on the thread that calls it).
    void deliver();
    // The loads asked and not delivered yet.
    [[nodiscard]] std::size_t pending() const;

private:
    struct Request
    {
        std::string path;
        std::function<void(ImageResult)> done;
        ImageResult result;
    };

    void run();

    std::function<void()> m_notify;
    mutable std::mutex m_mutex;
    std::condition_variable m_wanted;
    std::deque<Request> m_queue;
    std::vector<Request> m_finished;
    std::size_t m_pending = 0;
    bool m_stopping = false;
    std::thread m_thread;
};

} // namespace ikizama::gui
