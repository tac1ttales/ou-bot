// Works out from the battle log what a player decided in each turn.
#pragma once
#include <string>
#include <vector>

struct SeenAction {
    std::string ours, theirs;          // species on the field when they decided
    std::string action;                // a move id, or "switch"
    std::string into;                  // the species they switched to
    int turn = 0;
    bool gimmick = false;              // terastallized (or Mega Evolved) with it
};
struct SeenPlay {
    std::string lead;                  // species they sent out first
    std::vector<SeenAction> actions;
};

class PlayReader {
public:
    explicit PlayReader(int side) : side_(side) {}   // which player to watch, 0 for p1 or 1 for p2
    void read(const std::vector<std::string>& p);    // one line of the log, split at '|'
    const SeenPlay& play() const { return play_; }

private:
    int side_;
    std::string active_[2];
    SeenAction now_;
    bool waiting_ = false;             // they haven't acted in this turn yet
    SeenPlay play_;
};

SeenPlay readPlay(const std::string& log, int side);
