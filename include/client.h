// Talks to a Showdown server: logs in, handles challenges, searches the ladder.
#pragma once
#include <functional>
#include <memory>
#include <string>

#include "battle_room.h"
#include "live_settings.h"
#include "running_games.h"
#include "watcher.h"
#include "websocket.h"

struct ServerAddress {
    std::string host = "localhost";
    int port = 8000;
    bool tls = false;
};

struct LadderPlan {
    int games = 1;                // 0 = until the user stops it. Doesn't count the challenges accepted between searches
    bool search = true;           // false: start no games ourselves, only accept challenges
    int startsAllowed = 0;        // most searches and accepted challenges in 3 minutes, 0 = any number
    int parallel = 1;             // battles at the same time that we searched for or sent a challenge for
    int challengers = 0;          // so many more at the same time against people who challenge us, one per person.
                                  // The two never take each other's places. 0 = challenges get no answer
    int pauseSeconds = 0;         // at least this long between two searches or challenges
    std::string opponent;         // challenge this account instead of searching; "" = search
    int answerSeconds = 120;      // how long the opponent may take to answer a challenge
    ClickSettings clicks;         // how often choices wait before they are sent, at the start
    std::function<bool(ClickSettings&)> changeClicks;   // asked all the time; true: it changed them, for the running games too
    WatchPlan watch;              // battles of others that we watch and save in the meantime, see watcher.h
    int statusSeconds = 300;      // say what is going on when nothing else was printed for this long
    std::function<std::vector<FullSet>(const std::string& opponent)> nextTeam;   // "" = not known yet
    // The server does not allow this team, for example because of a ban since our last update. True: go on with another one.
    std::function<bool(const std::vector<FullSet>& team, const std::string& reason)> onRefusedTeam;
    std::function<std::unique_ptr<Bot>(const std::string& room, bool challenged)> nextBot;
    std::function<bool()> stopping;                    // true: start no more games
    std::function<void(BattleRecord&)> onFinish;
    const RunningGames* running = nullptr;   // where to note the running battles; those of an earlier run are continued
};

class Client {
public:
    // Turns the server's challenge into proof of who we are. Left out on a local server.
    using Prove = std::function<std::string(const std::string& challenge)>;

    Client(const Dex& dex, Bot* bot, const ServerAddress& server, const std::string& username, const std::string& format, Prove prove = {});

    void login();                                    // waits until the name is accepted
    void setTeam(std::vector<FullSet> team);
    void setBot(Bot* bot) { bot_ = bot; }            // who plays the next battle
    // Each plays exactly one battle.
    BattleRecord challenge(const std::string& opponent);
    BattleRecord accept(const std::string& opponent);   // "" accepts anyone
    // Plays the games of the plan, reconnecting when needed: rated ones against whoever the
    // server finds, or unrated ones against the opponent that the plan names or against
    // anyone who challenges us.
    void ladder(const LadderPlan& plan);

    int patience = 0;   // give up when no battle begins within this many seconds; 0 = never
    bool quiet = false;  // don't print who challenged us
    void useMemory(const OpponentMemory* memory) { memory_ = memory; }   // what earlier battles taught us
    // Picks the team for a challenger, now that we know who it is. Used by accept.
    std::function<std::vector<FullSet>(const std::string& opponent)> teamFor;
    BotCheck::Ask askIfBot;   // finds out whether an opponent is a registered bot; empty on a local server
    std::function<void(const std::string& room)> onStart;   // called when a battle begins

private:
    BattleRecord play(const std::string& target, bool sendsChallenge);
    void answerChallenge(const std::string& from, const std::string& challenge, const std::string& target, bool busy);
    void tell(const std::string& who, const std::string& text);
    void connect();
    std::string next() { return socket_->receive(); }   // next server message
    void send(const std::string& text) { socket_->send(text); }

    const Dex& dex_;
    Bot* bot_;
    ServerAddress server_;
    std::unique_ptr<WebSocket> socket_;
    std::string username_, format_, packedTeam_;
    Prove prove_;
    const OpponentMemory* memory_ = nullptr;
    std::vector<FullSet> team_;
};
