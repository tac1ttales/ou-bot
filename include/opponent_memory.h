// What we remember from earlier battles: which teams a player used, the sets they revealed and
// how they acted. At team preview it also recognizes teams of other people, such as Smogon's
// sample teams and tournament teams.
// Games come from the games.jsonl files that game_data.cpp writes, so the memory survives
// restarts and never leaves this computer.
#pragma once
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "battle_view.h"

// The first thing a player did in a turn, read from a battle log.
struct SeenAction {
    std::string ours, theirs;          // species on the field when they decided
    std::string action;                // a move id, or "switch"
};
struct SeenPlay {
    std::string lead;                  // species they sent out first
    std::vector<SeenAction> actions;
};
// side: which player to watch, 0 for p1 or 1 for p2.
SeenPlay readPlay(const std::string& log, int side);

class OpponentMemory {
public:
    struct Game {
        std::string date;              // "2026-12-24T07:17:18Z", so later games sort last
        std::string ourTeam;           // packed
        std::vector<Evidence> team;    // what each Pokemon showed
        SeenPlay play;
    };

    explicit OpponentMemory(const Dex& dex) : dex_(dex) {}

    // Reads every games.jsonl in a folder and the folders inside it. Returns the battle count.
    int load(const std::string& folder);
    // Reads the published teams in data/meta/<format>. Returns how many there are.
    int loadPublished(const std::string& folder);
    void add(const std::string& opponent, Game game);

    // The games against a player in this format, oldest first.
    std::vector<Game> games(const std::string& opponent) const;
    // What to expect from a player who brought these six. Empty when nothing looks familiar.
    BattleView::Recall recall(const std::string& opponent, const std::vector<std::string>& species) const;

private:
    struct Team {
        std::string date, from;        // from: who played it
        std::vector<Evidence> team;
    };
    std::string baseOf(const std::string& species) const;   // "ogerponwellspring" -> "ogerpon"
    const Dex& dex_;
    mutable std::mutex mutex_;         // battles can end and begin at the same time
    std::map<std::string, std::vector<Game>> players_;
    std::vector<Team> published_;
};
