// Remembers on disk which battles are being played, so that the bot can go back to them when
// the program was stopped in the middle. A game's file disappears once its result is saved.
#pragma once
#include <string>
#include <vector>

struct RunningGame {
    std::string room;              // such as battle-gen9ou-123
    std::string team;              // ours, packed
    bool challenged = false;       // somebody challenged us; we did not search for it
};

class RunningGames {
public:
    // Kept in dir/running. The player is our account together with the server.
    RunningGames(const std::string& dir, std::string player);

    void add(const RunningGame& game) const;
    void remove(const std::string& room) const;
    std::vector<RunningGame> left() const;      // this player's games from an earlier run

private:
    std::string dir_, player_;
};
