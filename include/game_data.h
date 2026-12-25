// Saves finished battles as data: for studying losses now, and for training later.
#pragma once
#include <string>

#include "battle_room.h"

struct GameInfo {
    std::string source;            // arena, challenge, public ladder, ...
    std::string bot, opponent;     // for battles.csv; games.jsonl always has the player's name
    int milliseconds = 0;          // thinking time per decision
    std::string opponentTeam;      // packed; only known when we chose it ourselves
    int replyTrial = 0;            // percent of the games in which --reply-trial uses the prediction, 0 = no trial
};

// Adds the battle to a folder: <battle>.log, one line in battles.csv and one JSON object in
// games.jsonl. docs/ladder.md describes them. Does nothing when dir is empty.
void saveGame(const std::string& dir, const Dex& dex, const BattleRecord& record, const GameInfo& info);
