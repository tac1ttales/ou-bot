// Spends thinking time where it matters. Obvious turns stop early and put the rest of their time
// in a bank. Close or important turns take from that bank, so a battle takes no longer in total.
#pragma once
#include <algorithm>
#include <functional>
#include <map>
#include <memory>

#include "battle_view.h"
#include "search.h"

// The battle clocks of all games that take turns on this computer. While one game thinks, the clocks
// of the others may run too, so all of them have to hurry when one is short of time.
class SharedClock {
public:
    void join() { playing_++; }
    void leave(const void* game) { playing_--; forget(game); }
    int playing() const { return playing_; }       // battles that wait for each other right now
    void set(const void* game, double secondsLeft) { left_[game] = secondsLeft; }
    void forget(const void* game) { left_.erase(game); }
    double lowest(double fallback) const {
        for (const auto& [game, seconds] : left_) fallback = std::min(fallback, seconds);
        return fallback;
    }

private:
    std::map<const void*, double> left_;
    int playing_ = 0;
};

struct PaceOptions {
    bool saveTime = false;     // think longer on close turns, shorter on obvious ones
    bool deepEndgame = false;  // near the end, look much deeper at fewer guesses of the hidden sets
    std::shared_ptr<SharedClock> clocks;   // of the battles that wait for each other; null when there is only ever one
};

class Pace {
public:
    explicit Pace(const PaceOptions& options) : options_(options) { if (options_.clocks) options_.clocks->join(); }
    // Runs the search one or more times and adds up what it found.
    // fewLeft: the battle is near its end and all opposing Pokemon are known.
    // limit: never think longer than this many milliseconds, whatever is in the bank.
    SearchResult think(const Simulator& sim, const WorldSampler& sample, SearchOptions search, double stakes, bool fewLeft, double limit = 1e9);
    ~Pace() { if (options_.clocks) options_.clocks->leave(this); }
    Pace(const Pace&) = delete;
    Pace& operator=(const Pace&) = delete;
    // How long this choice may take at most, in milliseconds; see longestThink.
    double limitFor(BattleView::Timer timer);
    double bank() const { return bank_; }

private:
    PaceOptions options_;
    double bank_ = 0;          // milliseconds saved so far
};

// The longest that one choice may take, in milliseconds, so that the battle clock never runs out.
double longestThink(const BattleView::Timer& timer, int games = 1);

// Two searches of the same position as one, each world counting the same.
SearchResult combine(SearchResult a, SearchResult b);
