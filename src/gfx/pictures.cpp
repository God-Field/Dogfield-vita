#include "pictures.hpp"
#include <chrono>
#include "net/http_client.hpp"

namespace gf {

static constexpr size_t MOST_TEXTURES = 300; // 26 KB each for cards

/** As large as those of the game. */
static std::pair<int, int> sizeOf(const std::string& key) {
    if (key.starts_with("curses/small/")) return {30, 16};
    if (key.starts_with("curses/")) return {60, 32};
    if (key.starts_with("elements/")) return {20, 20};
    if (key.starts_with("guardians/large/")) return {300, 300};
    if (key.starts_with("guardians/medium/")) return {80, 64};
    if (key.starts_with("guardians/small/")) return {50, 40};
    return {80, 80};
}

static bool isPicture(const std::string& key) {
    for (const char* folder : {"/", "items/", "curses/", "elements/", "guardians/"}) if (key.starts_with(folder)) return true;
    return false;
}

void Pictures::shutdown() {
    isOver_ = true;
    wake_.notify_all();
    thread_.join();
    forgetAll();
}

void Pictures::forgetAll() {
    bool hasTextures = false;
    for (const auto& [key, picture] : pictures_) hasTextures |= picture.texture != nullptr;
    if (hasTextures) gpu::finish();
    for (auto& [key, picture] : pictures_) gpu::destroy(picture.texture);
    pictures_.clear();
}

void Pictures::setServer(const std::string& url) {
    const std::lock_guard guard(lock_);
    if (url == server_) return;
    server_ = url;
    ++generation_;
    forgetAll();
}

const Texture* Pictures::get(const std::string& key) {
    if (server_.empty() || isOver_ || !isPicture(key)) return nullptr;
    const Texture* texture = nullptr;
    bool isWanted = false;
    {
        const std::lock_guard guard(lock_);
        Picture& picture = pictures_[key];
        picture.usedAt = frame_;
        isWanted = picture.state == Picture::Wanted;
        texture = picture.texture;
    }
    if (isWanted) {
        if (!thread_.isStarted()) thread_.start([this] { run(); });
        wake_.notify_one();
    }
    return texture;
}

void Pictures::update() {
    ++frame_;
    if (pictures_.empty()) return; // only this thread adds some
    const std::lock_guard guard(lock_);
    size_t count = 0;
    auto oldest = pictures_.end();
    int made = 0;
    for (auto at = pictures_.begin(); at != pictures_.end(); ++at) {
        Picture& picture = at->second;
        if (picture.hasPixels && made < 4) { // a few in each frame, so that it does not take longer
            ++made;
            picture.texture = gpu::create(picture.pixels.width, picture.pixels.height, false);
            if (picture.texture) gpu::write(picture.texture, 0, 0, picture.pixels.width, picture.pixels.height, picture.pixels.bytes.data(), picture.pixels.width * 4);
            picture.pixels = {};
            picture.hasPixels = false;
            picture.state = picture.texture ? Picture::Ready : Picture::Missing;
        }
        if (!picture.texture) continue;
        ++count;
        if (frame_ - picture.usedAt > 60 && (oldest == pictures_.end() || picture.usedAt < oldest->second.usedAt)) oldest = at;
    }
    if (count > MOST_TEXTURES && oldest != pictures_.end()) {
        gpu::finish();
        gpu::destroy(oldest->second.texture);
        pictures_.erase(oldest);
    }
}

void Pictures::run() {
    while (!isOver_) {
        std::string key, url;
        uint32_t generation = 0;
        {
            // What was asked for last is on the screen now.
            std::unique_lock guard(lock_);
            Picture* next = nullptr;
            for (auto& [name, picture] : pictures_) {
                if (picture.state != Picture::Wanted || (next && picture.usedAt <= next->usedAt)) continue;
                next = &picture;
                key = name;
            }
            if (!next) {
                wake_.wait_for(guard, std::chrono::seconds(1));
                continue;
            }
            next->state = Picture::Loading;
            generation = generation_;
            url = server_ + (key[0] == '/' ? key : "/images/" + key + ".webp");
        }

        const HttpResponse response = HttpClient::request("GET", url, {});
        const bool isAnswered = response.error.empty() && response.statusCode < 500;
        const auto [width, height] = sizeOf(key);
        auto pixels = response.ok() ? decodeImage(response.body, width, height) : std::nullopt;
        {
            const std::lock_guard guard(lock_);
            const auto found = generation == generation_ ? pictures_.find(key) : pictures_.end();
            if (found != pictures_.end()) {
                Picture& picture = found->second;
                if (pixels) {
                    picture.pixels = std::move(*pixels);
                    picture.hasPixels = true;
                } else picture.state = isAnswered ? Picture::Missing : Picture::Wanted;
            }
        }
        if (!isAnswered) {
            std::unique_lock guard(lock_);
            wake_.wait_for(guard, std::chrono::seconds(3), [this] { return isOver_.load(); });
        }
    }
}

} // namespace gf
