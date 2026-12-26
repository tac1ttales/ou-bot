// Decides whether a change to the bot is kept: the changed bot plays the current one on a server
// on this computer, with hidden teams and from both seats.
#pragma once
#include <functional>
#include <string>
#include <vector>

struct MatchScore {
    int wins = 0, losses = 0, ties = 0;           // of the changed bot
    int games() const { return wins + losses + ties; }
    double rate() const { return games() ? (wins + 0.5 * ties) / games() : 0.5; }
    double lead() const;                           // how far above (or below) even, in standard errors
};

enum class ExamKind {
    Change,       // a new idea has to win clearly
    FreshFacts,   // newer data gets in unless it clearly loses, because old data gets worse with time
    Majority,     // two versions that were both good before: the one that wins more
};
enum class ExamResult { GoOn, Keep, Reject };

// least: no decision before this many games. most: a decision at the latest after this many.
ExamResult judgeExam(const MatchScore& score, ExamKind kind, int least, int most);

struct MatchPlan {
    std::string changed, current;                  // two bot folders, each with build/oubot
    std::vector<std::string> changedOptions, currentOptions;   // such as --team
    std::string format = "gen9ou", logs;           // logs: a folder for the games, emptied before every round
    int port = 8123, milliseconds = 200, games = 8;   // games of one pair of bots per round
    int pairs = 1;                                 // pairs that play at the same time; each uses about two processor threads
};

// Plays one round and adds it to the score. rest() is called a few times per second; when it throws, the
// round ends, and the games finished so far still count.
void playRound(const MatchPlan& plan, MatchScore& score, const std::function<void()>& rest);
