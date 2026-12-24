// Talks to a Showdown server: logs in, handles challenges and plays battles.
#pragma once
#include <functional>
#include <string>

#include "bot.h"
#include "teams.h"
#include "websocket.h"

struct BattleRecord {
    std::string room;
    double result = 0.5;          // 1 win, 0 loss, 0.5 tie
    int turns = 0;
    int rejected = 0;             // choices the server refused as illegal
    int decisions = 0;
    double totalMs = 0, slowestMs = 0;
    std::string log;              // battle log plus the bot's thoughts
};

class Client {
public:
    Client(const Dex& dex, Bot& bot, const std::string& host, int port, const std::string& username, const std::string& format);

    void login();                                    // waits until the name is accepted
    void setTeam(std::vector<FullSet> team);
    // Each plays exactly one battle.
    BattleRecord challenge(const std::string& opponent);
    BattleRecord accept(const std::string& opponent);   // "" accepts anyone

    std::function<void(const std::string& room)> onStart;   // called when a battle begins

private:
    BattleRecord play(const std::string& target, bool sendsChallenge);
    void decide(BattleView& view, BattleRecord& record);
    std::string next();                              // next server message

    const Dex& dex_;
    Bot& bot_;
    WebSocket socket_;
    std::string username_, format_, packedTeam_;
    std::vector<FullSet> team_;
};
