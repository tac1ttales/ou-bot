// What the rated games say: which teams keep losing, and which choices often come before trouble.
//
// Two things make this harder than counting wins. Opponents differ in strength, so every game is
// compared with what the two ratings predict. And one opponent can fill half of the games, so no
// opponent may count for more than a small share.
#pragma once
#include <array>
#include <map>
#include <string>
#include <vector>

struct LadderGame {
    std::string battle, date, opponent;
    std::string team;                    // ours, packed
    double result = 0.5;                 // 1 = we won
    double expected = 0.5;               // the chance to win that the two ratings predict
    int rating = 0, ratingAfter = 0, opponentRating = 0;   // before the game; ratingAfter is 0 when the server didn't say
    int reply = 0, replyTrial = 0;       // did it predict the opponent, and was the game part of that trial?
    std::array<bool, 6> cameIn{};        // which of our six were on the field, in the order of the team
    bool knowsCameIn = false;            // false: the battle's log is missing
    struct Choice { std::string pokemon, action; double before = 0, after = 0; };   // our estimated win chance, now and at the next choice
    std::vector<Choice> choices;
};

// Every rated game in the games.jsonl files of a folder and the folders inside it, each battle once.
// since: only games from this time on, such as "2026-12-25" or "2026-12-25T06:00:00Z".
std::vector<LadderGame> loadLadderGames(const std::string& folder, const std::string& format, const std::string& since = "");

// How much each game counts: 1, or less when its opponent would fill more than `most` of the total.
std::vector<double> opponentWeights(const std::vector<LadderGame>& games, double most = 0.15);

struct SetRecord {
    std::string name;                    // such as "Suicune"
    int games = 0;                       // in which it came in
    double surprise = 0;                 // wins per game more than the ratings predict, in those games
};
struct TeamRecord {
    std::string team;                    // packed. Another set makes it another team
    int games = 0, wins = 0, losses = 0;
    double surprise = 0;                 // wins per game more than the ratings predict
    double behind = 0;                   // how much worse that is than our other teams
    double doubt = 0;                    // standard error of `behind`
    bool losing = false;                 // more than bad luck explains
    std::vector<SetRecord> sets;         // most suspicious first. The ladder can't prove which one it is
};
// Most games first. A team needs `least` games before it can be called losing.
std::vector<TeamRecord> judgeTeams(const std::vector<LadderGame>& games, int least = 40);

// A choice after which our win chance often fell by 15 points or more. Bad luck does that too, so
// these are possible mistakes, and the games we won count as well.
struct Doubt {
    std::string pokemon, action;
    int used = 0, fell = 0, fellInLosses = 0;
};
std::vector<Doubt> possibleMistakes(const std::vector<LadderGame>& games, int leastFalls = 4);
