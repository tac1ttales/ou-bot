// Watches public battles between strong players and saves them, to learn from.
//
// Most battles are never uploaded as a replay. While the bot plays, it can sit in the audience of a few
// others over the same connection. That costs almost nothing: it only keeps the text that arrives, and
// writes it to a file at the end, in the same format as scripts/update_replays.js.
//
// It is meant to be a polite guest: one new battle every few seconds at most, and it never says anything.
#pragma once
#include <chrono>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

struct WatchPlan {
    int most = 0;                 // how many battles at the same time, 0 = off
    int minRating = 1700;         // the lower of the two ratings must be at least this
    std::string format;           // "gen9ou"
    std::string folder;           // where to save them, one file per month
};

class Watcher {
public:
    using Clock = std::chrono::steady_clock;
    using Send = std::function<void(const std::string&)>;

    explicit Watcher(WatchPlan plan) : plan_(std::move(plan)) {}

    // Call this often. Asks for the list of battles, joins new ones and saves finished ones.
    // We stay away from battles of the people in `avoid`: ourselves, and whoever we are playing.
    void tick(Clock::time_point now, const Send& send, const std::set<std::string>& avoid);

    void handleList(const std::string& json);     // the answer to our question for the list
    // Lines of a battle. False = we aren't watching that one.
    bool handle(const std::string& room, const std::vector<std::string>& lines, Clock::time_point now, const Send& send);
    void disconnected() { watching_.clear(); listed_.clear(); }   // what was half seen is lost
    void stop(const Send& send);                  // leave every battle

    int saved() const { return saved_; }
    size_t watching() const { return watching_.size(); }

private:
    struct Battle {
        std::vector<std::string> log;
        Clock::time_point news;                   // when we last heard from it
        bool began = false, over = false;
    };
    struct Listed { std::string room, one, two; };

    void save(const std::string& room, const Battle& battle);

    WatchPlan plan_;
    std::map<std::string, Battle> watching_;
    std::vector<Listed> listed_;                  // battles that we could join
    std::set<std::string> seen_;                  // battles that we joined before
    Clock::time_point nextList_{}, nextJoin_{};
    int saved_ = 0;
};
