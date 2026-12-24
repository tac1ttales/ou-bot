#include "client.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <map>
#include <stdexcept>
#include <thread>

using Clock = std::chrono::steady_clock;
using std::chrono::seconds;

Client::Client(const Dex& dex, Bot* bot, const ServerAddress& server, const std::string& username, const std::string& format, Prove prove)
    : dex_(dex), bot_(bot), server_(server), username_(username), format_(format), prove_(std::move(prove)) {
    connect();
}

void Client::connect() {
    socket_.reset();
    socket_ = std::make_unique<WebSocket>(server_.host, server_.port, "/showdown/websocket", server_.tls);
}

std::string Client::next() {
    std::string message;
    if (!socket_->receive(message)) throw ConnectionLost("the server closed the connection");
    return message;
}

void Client::login() {
    while (true) {
        const std::string message = next();
        for (const std::string& line : splitString(message, '\n')) {
            const auto p = splitString(line, '|');
            if (p.size() < 2) continue;
            // A server started with --no-security accepts any free name without a password.
            if (p[1] == "challstr") send("|/trn " + username_ + ",0," + (prove_ ? prove_(line.substr(10)) : ""));
            if (p[1] == "updateuser" && p.size() > 2 && toId(p[2]) == toId(username_)) return;
            if (p[1] == "nametaken") {
                if (line.find("already using") == std::string::npos) throw std::runtime_error("name refused: " + line);
                throw std::runtime_error("somebody is already using the name " + username_ + ". Either another copy of the bot is still running "
                                         "(look in your other terminal windows and press Ctrl+C there), or you picked that name in the browser. "
                                         "You can also give the bot another name with --name.");
            }
        }
    }
}

void Client::setTeam(std::vector<FullSet> team) {
    packedTeam_ = packTeam(dex_, team);
    team_ = std::move(team);
}

BattleRecord Client::challenge(const std::string& opponent) { return play(opponent, true); }
BattleRecord Client::accept(const std::string& opponent) { return play(opponent, false); }

// Lines of a battle start with ">battle-gen9ou-123"; everything else is about the whole server.
static std::string battleRoomOf(const std::vector<std::string>& lines) {
    return lines[0].rfind(">battle-", 0) == 0 ? lines[0].substr(1) : "";
}

// Text from strangers may contain codes that change the terminal, so only show plain characters.
static std::string plain(const std::string& text) {
    std::string out;
    for (const char c : text) out += static_cast<unsigned char>(c) < 32 || c == 127 ? ' ' : c;
    return out;
}

// Somebody challenged us: "/challenge gen9ou". Accepts it, or tells them why not.
void Client::answerChallenge(const std::string& from, const std::string& challenge, const std::string& target, bool busy) {
    const std::string format = splitString(challenge.substr(11), '@')[0];   // custom rules follow after @@@
    const std::string who = plain(from.substr(1));                         // the first character is a rank or a space
    std::string problem;
    if (!target.empty() && toId(from) != toId(target)) problem = "I am waiting for " + target + ".";
    else if (busy) problem = "I am still in a battle. Challenge me again when it is over.";
    else if (toId(format) != format_) problem = "I only play " + std::string(dex_.rules().title) + ". Pick that format and a team for it, then challenge me again.";
    if (problem.empty()) {
        if (!quiet) std::printf("%s challenged us. Accepting.\n", who.c_str());
        if (teamFor) setTeam(teamFor(who));
        send("|/utm " + packedTeam_);
        send("|/accept " + toId(from));
    } else {
        std::printf("%s challenged us to %s. Refused: %s\n", who.c_str(), plain(format).c_str(), problem.c_str());
        send("|/reject " + toId(from));
        // Showdown only lets registered names send private messages, so say it in the Lobby.
        send("|/join lobby");
        send("lobby|" + who + ", " + problem);
    }
    std::fflush(stdout);
}

BattleRecord Client::play(const std::string& target, bool sendsChallenge) {
    send("|/utm " + packedTeam_);
    auto sendChallenge = [&] { send("|/challenge " + target + ", " + format_); };
    if (sendsChallenge) sendChallenge();
    std::unique_ptr<BattleRoom> battle;
    const auto giveUp = Clock::now() + seconds(patience);
    bool timerOn = false;
    while (true) {
        while (patience && !battle && !socket_->ready(200))
            if (Clock::now() > giveUp) throw std::runtime_error((target.empty() ? "nobody" : target) + " did not start a battle");
        const auto lines = splitString(next(), '\n');
        const std::string room = battleRoomOf(lines);
        if (!room.empty()) {
            // A room we don't know and that isn't just opening is left over from an earlier battle.
            if (!battle && lines.size() > 1 && lines[1].rfind("|init|", 0) == 0) {
                battle = std::make_unique<BattleRoom>(dex_, *bot_, room, username_, team_);
                battle->useMemory(memory_);
                battle->useBotCheck(askIfBot);
                if (onStart) onStart(room);
            }
            if (!battle || battle->record().room != room) continue;
            battle->handle(lines, [&](const std::string& text) { send(text); });
            // A person who closes the browser would leave us waiting forever, so start the clock.
            for (const std::string& line : lines) {
                const auto p = splitString(line, '|');
                if ((sendsChallenge && !patience) || battle->finished() || p.size() < 3 || toId(p[2]) != toId(battle->record().opponent)) continue;
                if (p[1] == "l" || p[1] == "L") { send(room + "|/timer on"); timerOn = true; }
                if ((p[1] == "j" || p[1] == "J") && timerOn) { send(room + "|/timer off"); timerOn = false; }
            }
            if (battle->finished()) {
                send("|/leave " + room);
                return battle->record();
            }
            continue;
        }
        for (const std::string& line : lines) {
            const auto p = splitString(line, '|');
            if (p.size() < 2) continue;
            if (p[1] == "popup") {
                const std::string text = line.substr(7);
                // The opponent may still be logging in or finishing the previous battle.
                if (sendsChallenge && !battle && (text.find("not found") != std::string::npos || text.find("offline") != std::string::npos || text.find("wait") != std::string::npos)) {
                    if (patience && Clock::now() > giveUp) throw std::runtime_error(target + " is not on the server");
                    std::this_thread::sleep_for(std::chrono::milliseconds(300));
                    sendChallenge();
                } else if (!sendsChallenge) {   // such as a challenge that was cancelled just before we accepted
                    std::printf("server says: %s\n", plain(text).c_str());
                    std::fflush(stdout);
                } else {
                    throw std::runtime_error("server says: " + text);
                }
            }
            if (p[1] == "pm" && p.size() > 4 && !sendsChallenge && p[4].rfind("/challenge ", 0) == 0 && toId(p[2]) != toId(username_))
                answerChallenge(p[2], p[4], target, battle != nullptr);
        }
    }
}

void Client::ladder(const LadderPlan& plan) {
    struct Game {
        std::unique_ptr<Bot> bot;
        std::unique_ptr<BattleRoom> room;
        Clock::time_point over;       // when it finished
    };
    std::map<std::string, Game> games;
    std::vector<FullSet> searchTeam;
    // Asked: the server has our search but hasn't confirmed it. Leaving: we cancelled it.
    enum class Search { None, Asked, Waiting, Leaving } search = Search::None;
    Clock::time_point changed = Clock::now(), nextSearch = Clock::now();
    int started = 0, failures = 0;
    std::string refusal;              // why the server won't let us search
    auto set = [&](Search s) { search = s; changed = Clock::now(); };
    auto sender = [&](const std::string& text) { send(text); };

    auto handle = [&](const std::string& message) {
        const auto lines = splitString(message, '\n');
        const std::string room = battleRoomOf(lines);
        if (!room.empty()) {
            auto it = games.find(room);
            if (it == games.end()) {
                if (search == Search::None || lines.size() < 2 || lines[1].rfind("|init|", 0) != 0) return;
                Game game;
                game.bot = plan.nextBot();
                game.room = std::make_unique<BattleRoom>(dex_, *game.bot, room, username_, searchTeam, true);
                game.room->useMemory(memory_);
                game.room->useBotCheck(askIfBot);
                it = games.emplace(room, std::move(game)).first;
                set(Search::None);
                started++;
                if (onStart) onStart(room);
                send(room + "|/timer on");     // so nobody can leave us waiting forever
            }
            if (lines.size() > 1 && lines[1].rfind("|noinit|", 0) == 0) {
                std::printf("%s ended while we were disconnected, so its result is unknown\n", room.c_str());
                games.erase(it);
                return;
            }
            BattleRoom& battle = *it->second.room;
            const bool before = battle.finished();
            battle.handle(lines, sender);
            if (battle.finished() && !before) it->second.over = Clock::now();
            return;
        }
        for (const std::string& line : lines) {
            const auto p = splitString(line, '|');
            if (p.size() < 3) continue;
            if (p[1] == "updatesearch") {
                bool listed = false;
                const Json status = Json::parse(line.substr(14));
                for (const Json& name : status["searching"].items()) listed |= name.asString() == format_;
                if (listed && search != Search::Leaving) set(Search::Waiting);
            } else if (p[1] == "popup") {
                const std::string text = plain(line.substr(7));
                std::printf("server says: %s\n", text.c_str());
                if (search == Search::Asked) { refusal = text; set(Search::None); }
            } else if (p[1] == "pm" && p.size() > 4 && toId(p[2]) != toId(username_)) {
                std::printf("message from %s: %s\n", plain(p[2]).c_str(), plain(p[4]).c_str());
            }
        }
        std::fflush(stdout);
    };

    auto reconnect = [&](std::string why) {
        for (const int wait : {2, 5, 15, 30, 60, 60}) {
            std::printf("connection lost (%s), trying again in %d s\n", why.c_str(), wait);
            std::fflush(stdout);
            std::this_thread::sleep_for(seconds(wait));
            try {
                connect();
                login();
                for (const auto& [room, game] : games) send("|/join " + room);
                set(Search::None);             // the server tells us if it still has our search
                std::printf("connected again\n");
                return;
            } catch (const std::exception& e) { why = e.what(); }
        }
        throw std::runtime_error("could not connect again: " + why);
    };

    while (true) {
        const auto now = Clock::now();
        const bool stop = plan.stopping() || !refusal.empty() || started >= plan.games;
        try {
            // The new rating arrives just after the result, so wait a moment for it.
            for (auto it = games.begin(); it != games.end();) {
                BattleRoom& battle = *it->second.room;
                if (battle.finished() && (battle.record().ratingAfter || now - it->second.over > seconds(8))) {
                    BattleRecord record = battle.record();
                    it = games.erase(it);
                    plan.onFinish(record);
                    send("|/leave " + record.room);
                } else {
                    ++it;
                }
            }
            if (stop && (search == Search::Asked || search == Search::Waiting)) {
                send("|/cancelsearch");
                set(Search::Leaving);
            }
            // A battle may still begin just after cancelling. Then it is played, not abandoned.
            if (search == Search::Leaving && now - changed > seconds(3)) set(Search::None);
            if (stop && games.empty() && search == Search::None) break;
            if (search == Search::Asked && now - changed > seconds(60)) {
                set(Search::None);
                if (++failures == 3) refusal = "the server did not answer three searches";
            }
            if (!stop && search == Search::None && static_cast<int>(games.size()) < plan.parallel && now >= nextSearch) {
                searchTeam = plan.nextTeam();
                send("|/utm " + packTeam(dex_, searchTeam));
                send("|/search " + format_);
                set(Search::Asked);
                nextSearch = now + seconds(plan.pauseSeconds);
            }
            if (socket_->ready(200)) handle(next());
        } catch (const ConnectionLost& e) {
            reconnect(e.what());
        }
    }
    if (!refusal.empty()) throw std::runtime_error("stopped searching. " + refusal);
}
