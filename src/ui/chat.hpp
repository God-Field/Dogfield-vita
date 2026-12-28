#pragma once

#include <deque>
#include <optional>
#include <string>
#include <vector>

namespace gf {

/** The messages of a private room: when they appear and for how long. */
class Chat {
public:
    static constexpr float CROSSING_MS = 12000, SPACING_MS = 2000;
    struct Message { std::string userId, sender, text; bool isTeam = false; };
    struct Crossing { Message message; float ageMs = 0; };

    void receive(Message message);
    void update(float dtMs);
    bool canWrite(const std::string& userId) const { return countFrom(userId) < 5; }

    const std::vector<Message>& log() const { return log_; }
    const std::deque<Crossing>& crossing() const { return crossing_; }

    std::string draft;
    bool toTeam = false, isHidden = false;

private:
    std::vector<Message> log_;
    std::deque<Crossing> crossing_;
    std::deque<Message> waiting_;
    float sinceLastMs_ = SPACING_MS;

    void show(Message message);
    int countFrom(const std::string& userId) const;
};

} // namespace gf
