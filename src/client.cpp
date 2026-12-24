#include "client.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <map>
#include <optional>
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

void Client::login() {
    const auto giveUp = Clock::now() + seconds(60);
    while (true) {
        const auto message = socket_->poll(1000);
        if (Clock::now() > giveUp) throw ConnectionLost("the server did not log us in");
        if (!message) continue;
        for (const std::string& line : splitString(*message, '\n')) {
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
        std::optional<std::string> message;
        while (patience && !battle && !(message = socket_->poll(200)))
            if (Clock::now() > giveUp) throw std::runtime_error((target.empty() ? "nobody" : target) + " did not start a battle");
        const auto lines = splitString(message ? *message : next(), '\n');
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
    // Challenging one account works like searching. Only the commands and the answers differ.
    const bool challenging = !plan.opponent.empty();
    struct Game {
        std::unique_ptr<Bot> bot;
        std::unique_ptr<BattleRoom> room;
        Clock::time_point over;       // when it finished
    };
    std::map<std::string, Game> games;
    std::vector<FullSet> searchTeam;
    // Asked: the server has our search or challenge but hasn't confirmed it. Leaving: we cancelled it.
    enum class Search { None, Asked, Waiting, Leaving } search = Search::None;
    Clock::time_point changed = Clock::now(), nextSearch = Clock::now();
    int started = 0, failures = 0;
    std::string refusal;              // why the server or the opponent won't let us play
    bool answered = false;            // our challenge is gone: accepted, or refused
    std::optional<Clock::time_point> dropped;   // since when the server no longer lists our search
    bool lookForBattle = false;       // our search may have found a battle while we were disconnected
    Clock::time_point news = Clock::now(), searching = Clock::now();   // last thing printed; when this search began
    auto set = [&](Search s) { search = s; changed = Clock::now(); answered = false; dropped.reset(); };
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
                lookForBattle = false;
                news = Clock::now();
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
                if (listed) {
                    if (search != Search::Leaving) set(Search::Waiting);
                    failures = 0;
                } else if (search == Search::Waiting && !challenging && !dropped) {
                    dropped = Clock::now();   // a battle begins now, or the server forgot us
                }
                if (lookForBattle && search != Search::None)
                    for (const auto& [id, title] : status["games"].fields())
                        if (id.rfind("battle-" + format_ + "-", 0) == 0 && !games.count(id)) {
                            send("|/join " + id);
                            changed = Clock::now();
                        }
            } else if (p[1] == "popup") {
                const std::string text = plain(line.substr(7));
                std::printf("server says: %s\n", text.c_str());
                if (search == Search::Asked && challenging) {
                    refusal = text;
                    set(Search::None);
                } else if (search == Search::Asked) {
                    // Too many searches or a restarting server pass by themselves. Other reasons get three tries.
                    const bool passes = text.find("Due to high load") != std::string::npos || text.find("in a few minutes") != std::string::npos;
                    if (!passes && ++failures == 3) refusal = text;
                    else std::printf("trying again in a minute\n");
                    nextSearch = std::max(nextSearch, Clock::now() + seconds(60));
                    send("|/cancelsearch");   // in case an older search is in the way
                    set(Search::Leaving);
                }
            } else if (p[1] == "pm" && p.size() > 4 && challenging && p[4].rfind("/challenge", 0) == 0 &&
                       (toId(p[2]) == toId(plan.opponent) || toId(p[3]) == toId(plan.opponent))) {
                // "/challenge gen9ou" from us: it is waiting for an answer. "/challenge" alone: it is gone.
                if (p[4].size() <= 11) {
                    if (search == Search::Waiting && !answered) { answered = true; changed = Clock::now(); }
                } else if (toId(p[2]) == toId(username_) && search != Search::Leaving) {
                    std::printf("challenged %s, waiting for an answer\n", plan.opponent.c_str());
                    set(Search::Waiting);
                }
            } else if (p[1] == "pm" && p.size() > 4 && toId(p[2]) != toId(username_)) {
                if (challenging && toId(p[2]) == toId(plan.opponent) && p[4].find(" rejected the challenge.") != std::string::npos && p[4][0] == '/') {
                    refusal = plan.opponent + " rejected the challenge";
                    set(Search::None);
                    continue;
                }
                if (p[4].rfind("/nonotify ", 0) != 0) std::printf("message from %s: %s\n", plain(p[2]).c_str(), plain(p[4]).c_str());
            }
        }
        std::fflush(stdout);
    };

    // Hands over finished battles. The new rating arrives just after the result, so wait a moment for it.
    auto report = [&](bool connected) {
        for (auto it = games.begin(); it != games.end();) {
            BattleRoom& battle = *it->second.room;
            if (battle.finished() && (!connected || battle.record().ratingAfter || Clock::now() - it->second.over > seconds(8))) {
                BattleRecord record = battle.record();
                it = games.erase(it);
                plan.onFinish(record);
                news = Clock::now();
                if (connected) send("|/leave " + record.room);
            } else {
                ++it;
            }
        }
    };

    // False: the user wants to stop, and there is no battle to come back for.
    auto reconnect = [&](std::string why) {
        report(false);
        const auto giveUp = Clock::now() + std::chrono::hours(2);
        for (int wait = 2; Clock::now() < giveUp; wait = std::min(60, wait * 2)) {
            std::printf("connection lost (%s), trying again in %d s\n", why.c_str(), wait);
            std::fflush(stdout);
            for (int i = 0; i < wait; i++) {
                if (plan.stopping() && games.empty()) return false;
                std::this_thread::sleep_for(seconds(1));
            }
            try {
                connect();
                login();
                for (const auto& [room, game] : games) send("|/join " + room);
                if (challenging) {
                    set(Search::None);         // the server tells us if it still has our challenge
                    nextSearch = Clock::now() + seconds(plan.pauseSeconds);
                } else {
                    // The server may still have our search, or have found a battle for it.
                    lookForBattle = search != Search::None;
                    send("|/cancelsearch");
                    set(Search::Leaving);
                }
                std::printf("connected again\n");
                std::fflush(stdout);
                news = Clock::now();
                return true;
            } catch (const std::exception& e) { why = e.what(); }
        }
        throw std::runtime_error("could not connect again: " + why);
    };

    // So that waiting for an opponent doesn't look like a crash.
    auto status = [&] {
        const auto minutes = [](Clock::duration d) { return static_cast<int>(std::chrono::duration_cast<std::chrono::minutes>(d).count()); };
        const std::time_t t = std::time(nullptr);
        char clock[8];
        std::strftime(clock, sizeof clock, "%H:%M", std::localtime(&t));
        std::printf("%s still running: %d of %d games started, %zu being played", clock, started, plan.games, games.size());
        if (search != Search::None && !challenging)
            std::printf(", searching for %d min. Bots only meet other bots and people who allow them, so this can take a while", minutes(Clock::now() - searching));
        std::printf("\n");
        std::fflush(stdout);
        news = Clock::now();
    };

    bool caughtUp = false;            // we have read everything the server sent
    while (true) {
        const auto now = Clock::now();
        const bool stop = plan.stopping() || !refusal.empty() || started >= plan.games;
        try {
            report(true);
            if (stop && (search == Search::Asked || search == Search::Waiting)) {
                send(challenging ? "|/cancelchallenge " + plan.opponent : "|/cancelsearch");
                set(Search::Leaving);
            }
            // A battle may still begin just after cancelling. Then it is played, not abandoned.
            if (search == Search::Leaving && caughtUp && now - changed > seconds(3)) {
                set(Search::None);
                lookForBattle = false;
            }
            if (stop && games.empty() && search == Search::None) break;
            if (search == Search::Waiting && dropped && caughtUp && now - *dropped > seconds(10)) {
                std::printf("the server dropped our search, searching again\n");
                news = now;
                send("|/cancelsearch");
                set(Search::Leaving);
            }
            if (search == Search::Asked && now - changed > seconds(60)) {
                set(Search::None);
                if (++failures == 3) refusal = challenging ? "the server did not answer three challenges" : "the server did not answer three searches";
            }
            if (challenging && !stop && search == Search::Waiting) {
                // An accepted challenge disappears just before its battle begins.
                if (answered && now - changed > seconds(15)) refusal = "the challenge ended without a battle";
                if (!answered && now - changed > seconds(plan.answerSeconds)) refusal = plan.opponent + " did not answer within " + std::to_string(plan.answerSeconds) + " seconds";
            }
            if (!stop && search == Search::None && static_cast<int>(games.size()) < plan.parallel && now >= nextSearch) {
                searchTeam = plan.nextTeam();
                send("|/utm " + packTeam(dex_, searchTeam));
                send(challenging ? "|/challenge " + plan.opponent + ", " + format_ : "|/search " + format_);
                set(Search::Asked);
                searching = now;
                nextSearch = now + seconds(plan.pauseSeconds);
            }
            if (now - news > seconds(plan.statusSeconds)) status();
            const auto message = socket_->poll(200);
            caughtUp = !message;
            if (message) handle(*message);
        } catch (const ConnectionLost& e) {
            if (!reconnect(e.what())) break;
        }
    }
    if (!refusal.empty()) throw std::runtime_error((challenging ? "stopped challenging. " : "stopped searching. ") + refusal);
}
