// One battle: reads the server's lines, asks the bot for decisions and keeps a record.
#pragma once
#include <chrono>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "account.h"
#include "bot.h"
#include "click_delay.h"
#include "opponent_memory.h"
#include "teams.h"

struct Decision {
    int turn = 0;
    std::string chosen;
    double ms = 0;
    std::vector<Bot::Idea> ideas;  // what the bot considered, best first
};

struct BattleRecord {
    std::string room, opponent;
    double result = 0.5;           // 1 win, 0 loss, 0.5 tie
    std::string ending = "played"; // or "forfeit" / "timeout"
    int turns = 0;
    int rejected = 0;              // choices the server refused as illegal
    int decisions = 0;
    double totalMs = 0, slowestMs = 0;
    double lowestClock = -1;        // the least time we had left on the battle clock, in seconds; -1 = it was off
    int me = -1;                   // 0 for p1, 1 for p2
    bool challenged = false;       // they challenged us, so the game is unrated
    std::optional<bool> opponentIsBot;   // a registered bot? empty = unknown
    int opponentRating = 0;        // ladder ratings, 0 = not told
    int ratingBefore = 0, ratingAfter = 0;
    std::string log;               // battle log plus the bot's thoughts
    std::vector<Decision> choices;
    std::string ourTeam;           // packed, as sent to the server
    std::vector<SeenMon> theirs;   // what the opponent showed
    SkillEstimate skill;           // how carefully they played
    Traits traits;                 // how they differ from other people
    int reply = 0;                 // how much our bot relied on the prediction of the opponent, see --reply
    std::string recognized;        // what we remembered about them, for people
};

class BattleRoom {
public:
    using Send = std::function<void(const std::string&)>;
    // keepGoing: a problem in our own code picks the server's default move instead of
    // ending the program. For the ladder, where other battles may be running.
    BattleRoom(const Dex& dex, Bot& bot, std::string room, std::string username, std::vector<FullSet> team, bool keepGoing = false);

    void useMemory(const OpponentMemory* memory) { memory_ = memory; }   // may be null
    void useBotCheck(BotCheck::Ask ask) { askIfBot_ = std::move(ask); }  // may be empty
    // Sometimes hold a choice back for a moment. Then somebody must call sendWaiting regularly.
    void useClickDelay(int percent, uint64_t seed, int longPercent = 0) { clicks_.emplace(percent, seed, longPercent); }
    void handle(const std::vector<std::string>& lines, const Send& send);
    // The battle goes on under another name. Repeats our last answer, because it is lost if it was
    // sent to the old name; the server ignores it otherwise.
    void rename(const std::string& name, const Send& send);
    void sendWaiting(const Send& send);          // sends the choice that was held back, once its time has come
    int waitingFor() const;                      // milliseconds until then, 0 = now, -1 = nothing is held back
    bool finished() const { return finished_; }
    BattleRecord& record() { return record_; }

private:
    using Clock = std::chrono::steady_clock;
    struct Held { std::string answer; Clock::time_point since, due; };   // a choice that waits to be sent

    void handleLine(const std::string& line, const Send& send);
    void remember();
    void decide(const Send& send);
    void readRating(const std::string& html);
    void finish(const std::string& winner);

    const Dex& dex_;
    Bot& bot_;
    std::string username_;
    std::vector<FullSet> team_;
    bool keepGoing_;
    std::optional<BattleView> view_;  // optional, so it can be started afresh
    BattleRecord record_;
    const OpponentMemory* memory_ = nullptr;
    BotCheck::Ask askIfBot_;
    BotCheck botCheck_;
    std::optional<ClickDelay> clicks_;
    std::optional<Held> held_;
    bool remembered_ = false, finished_ = false, answered_ = true, usedDefault_ = false;
    std::string lastAnswer_;       // our last choice, as sent
    size_t logged_ = 0, alreadyLogged_ = 0;   // to skip repeated lines after a reconnection
};
