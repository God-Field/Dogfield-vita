#include "ui/chat.hpp"
#include <algorithm>

namespace gf {

static constexpr size_t LOG_LENGTH = 40; // more lines than fit on the screen

int Chat::countFrom(const std::string& userId) const {
    return static_cast<int>(std::count_if(waiting_.begin(), waiting_.end(), [&](const Message& message) { return message.userId == userId; })
        + std::count_if(crossing_.begin(), crossing_.end(), [&](const Crossing& shown) { return shown.message.userId == userId; }));
}

void Chat::receive(Message message) {
    if (!canWrite(message.userId)) return;
    if (sinceLastMs_ < SPACING_MS || !waiting_.empty()) waiting_.push_back(std::move(message));
    else show(std::move(message));
}

void Chat::show(Message message) {
    sinceLastMs_ = 0;
    log_.push_back(message);
    if (log_.size() > LOG_LENGTH) log_.erase(log_.begin());
    crossing_.push_back({std::move(message)});
}

void Chat::update(float dtMs) {
    sinceLastMs_ += dtMs;
    for (auto& shown : crossing_) shown.ageMs += dtMs;
    while (!crossing_.empty() && crossing_.front().ageMs >= CROSSING_MS) crossing_.pop_front();
    if (sinceLastMs_ < SPACING_MS || waiting_.empty()) return;
    Message next = std::move(waiting_.front());
    waiting_.pop_front();
    show(std::move(next));
}

} // namespace gf
