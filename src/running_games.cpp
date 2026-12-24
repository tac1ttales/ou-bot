#include "running_games.h"

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

// The name comes from the server, so keep only what a file name should have.
static std::string fileFor(const std::string& dir, const std::string& room) {
    std::string file;
    for (const char c : room) file += (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' ? c : '_';
    return dir + "/" + file + ".txt";
}

RunningGames::RunningGames(const std::string& dir, std::string player) : dir_(dir + "/running"), player_(std::move(player)) {}

// Not being able to write here must not cost us the battle, so errors are ignored.
void RunningGames::add(const RunningGame& game) const {
    std::error_code ignored;
    fs::create_directories(dir_, ignored);
    std::ofstream(fileFor(dir_, game.room)) << player_ << '\n' << game.room << '\n' << game.team << '\n' << (game.challenged ? "challenged" : "") << '\n';
}

void RunningGames::remove(const std::string& room) const {
    std::error_code ignored;
    fs::remove(fileFor(dir_, room), ignored);
}

std::vector<RunningGame> RunningGames::left() const {
    std::vector<RunningGame> games;
    std::error_code none;
    for (const auto& entry : fs::directory_iterator(dir_, none)) {
        std::ifstream in(entry.path());
        std::string player, challenged;
        RunningGame game;
        // A file that was cut off halfway has fewer lines and is skipped.
        if (std::getline(in, player) && std::getline(in, game.room) && std::getline(in, game.team) && std::getline(in, challenged) && player == player_) {
            game.challenged = challenged == "challenged";
            games.push_back(game);
        }
    }
    return games;
}
