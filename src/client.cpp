#include "client.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <deque>
#include <ctime>
#include <map>
#include <optional>
#include <random>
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

// The server gives a battle another name when a player hides it: "|noinit|rename|battle-gen9ou-123-abcpw|...".
// It goes on under that name. "" = this message says nothing like that.
static std::string newNameOf(const std::vector<std::string>& lines) {
    if (lines.size() < 2 || lines[1].rfind("|noinit|rename|battle-", 0) != 0) return "";
    return splitString(lines[1], '|')[3];
}

// The name without the password of a hidden battle: battle-gen9ou-123
static std::string withoutPassword(const std::string& room) {
    const auto parts = splitString(room, '-');
    return parts.size() < 3 ? room : parts[0] + "-" + parts[1] + "-" + parts[2];
}

// Text from strangers may contain codes that change the terminal, so only show plain characters.
static std::string plain(const std::string& text) {
    std::string out;
    for (const char c : text) out += static_cast<unsigned char>(c) < 32 || c == 127 ? ' ' : c;
    return out;
}

// Unregistered names can't send private messages, so on a local server say it in the Lobby.
void Client::tell(const std::string& who, const std::string& text) {
    if (prove_) { send("|/pm " + toId(who) + ", " + text); return; }
    send("|/join lobby");
    send("lobby|" + who + ", " + text);
}

// The first message of a battle has its title, "Red vs. Blue".
static bool isBetween(const std::vector<std::string>& lines, const std::string& a, const std::string& b) {
    for (const std::string& line : lines)
        if (line.rfind("|title|", 0) == 0) {
            const std::string title = toId(line.substr(7));
            return title == toId(a) + "vs" + toId(b) || title == toId(b) + "vs" + toId(a);
        }
    return false;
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
        tell(who, problem);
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
            if (const std::string name = newNameOf(lines); !name.empty()) {
                battle->rename(name, [&](const std::string& text) { send(text); });
                continue;
            }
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

    // Challenges from others. We accept one at a time, and never while a search is being sent,
    // so that we always know what an error message of the server is about.
    struct Challenger { std::string id, name, format; };
    std::vector<Challenger> waiting;  // challenges that we haven't answered, oldest first
    struct Accepted { Challenger who; std::vector<FullSet> team; Clock::time_point since; bool doubtful; };
    std::optional<Accepted> accepting;   // said yes, and the battle hasn't begun
    std::map<std::string, Clock::time_point> told;   // when we last explained a refusal to somebody
    std::deque<Clock::time_point> starts;            // recent searches and accepted challenges
    // How many battles are running that began with a challenge from somebody else, or that didn't.
    auto count = [&](bool challenged) {
        return static_cast<int>(std::count_if(games.begin(), games.end(), [&](const auto& g) { return g.second.room->record().challenged == challenged; }));
    };
    auto forget = [&](const std::string& id) { std::erase_if(waiting, [&](const Challenger& c) { return c.id == id; }); };
    auto refuse = [&](const Challenger who, const std::string& problem) {   // a copy, because forget removes the original
        std::printf("%s challenged us to %s. Refused: %s\n", who.name.c_str(), who.format.c_str(), problem.c_str());
        send("|/reject " + who.id);
        // Explaining it once a minute is enough, however often they try.
        const auto last = told.find(who.id);
        if (last == told.end() || Clock::now() - last->second > seconds(60)) {
            told[who.id] = Clock::now();
            tell(who.name, problem);
        }
        forget(who.id);
        news = Clock::now();
    };

    ClickSettings clicks = plan.clicks;
    auto setClicks = [&](BattleRoom& room) { room.useClickDelay(clicks.percent, std::random_device{}(), clicks.longPercent); };

    // Starts to play in a battle, or goes back to one.
    auto begin = [&](const RunningGame& info, const std::vector<FullSet>& team) {
        Game game;
        game.bot = plan.nextBot(info.room, info.challenged);
        game.room = std::make_unique<BattleRoom>(dex_, *game.bot, info.room, username_, team, true);
        game.room->record().challenged = info.challenged;
        game.room->useMemory(memory_);
        game.room->useBotCheck(askIfBot);
        setClicks(*game.room);
        if (plan.running) plan.running->add(info);
        return games.emplace(info.room, std::move(game)).first;
    };
    // The battle goes on under another name.
    auto rename = [&](const std::string& from, const std::string& to) {
        auto node = games.extract(from);
        const BattleRecord& record = node.mapped().room->record();
        node.key() = to;
        node.mapped().room->rename(to, sender);
        if (plan.running) {
            plan.running->add({to, record.ourTeam, record.challenged});
            plan.running->remove(from);
        }
        games.insert(std::move(node));
    };
    Watcher watcher(plan.watch);
    std::vector<std::string> listedGames;   // our running battles, as the server last told them
    std::vector<std::string> rejoin;        // battles of an earlier run that we still have to enter

    auto handle = [&](const std::string& message) {
        const auto lines = splitString(message, '\n');
        const std::string room = battleRoomOf(lines);
        if (!room.empty()) {
            auto it = games.find(room);
            if (it == games.end()) {
                if (watcher.handle(room, lines, Clock::now(), sender)) return;
                if (lines.size() < 2 || lines[1].rfind("|init|", 0) != 0) return;
                const bool challenged = accepting && isBetween(lines, username_, accepting->who.name);
                if (!challenged && search == Search::None) return;
                const std::vector<FullSet>& team = challenged ? accepting->team : searchTeam;
                it = begin({room, packTeam(dex_, team), challenged}, team);
                if (challenged) accepting.reset();
                else set(Search::None);
                if (!challenged || !plan.search) started++;
                lookForBattle = false;
                news = Clock::now();
                if (onStart) onStart(room);
                send(room + "|/timer on");     // so nobody can leave us waiting forever
            }
            if (const std::string name = newNameOf(lines); !name.empty()) {
                rename(room, name);
                return;
            }
            if (lines.size() > 1 && lines[1].rfind("|noinit|", 0) == 0) {
                // The opponent may have hidden the battle while we were away.
                for (const std::string& name : listedGames) {
                    if (name == room || games.count(name) || withoutPassword(name) != withoutPassword(room)) continue;
                    rename(room, name);
                    send("|/join " + name);
                    return;
                }
                std::printf("%s ended while we were disconnected, so its result is unknown\n", room.c_str());
                std::fflush(stdout);
                if (plan.running) plan.running->remove(room);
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
            if (p[1] == "queryresponse" && p[2] == "roomlist") {
                watcher.handleList(line.substr(24));
            } else if (p[1] == "updatesearch") {
                bool listed = false;
                const Json status = Json::parse(line.substr(14));
                listedGames.clear();
                for (const auto& [id, title] : status["games"].fields()) listedGames.push_back(id);
                for (const Json& name : status["searching"].items()) listed |= name.asString() == format_;
                if (listed) {
                    if (search != Search::Leaving) set(Search::Waiting);
                    failures = 0;
                } else if (search == Search::Waiting && !challenging && !dropped) {
                    dropped = Clock::now();   // a battle begins now, or the server forgot us
                }
                if (lookForBattle && (search != Search::None || accepting))
                    for (const auto& [id, title] : status["games"].fields())
                        if (id.rfind("battle-" + format_ + "-", 0) == 0 && !games.count(id)) {
                            send("|/join " + id);
                            changed = Clock::now();
                        }
            } else if (p[1] == "popup") {
                const std::string text = plain(line.substr(7));
                std::printf("server says: %s\n", text.c_str());
                const bool banned = text.find("team was rejected") != std::string::npos;
                if (accepting) {
                    if (accepting->doubtful) continue;
                    if (banned && plan.onRefusedTeam && plan.onRefusedTeam(accepting->team, text)) {
                        waiting.push_back(accepting->who);      // once more, with another team
                        accepting.reset();
                        continue;
                    }
                    if (text.find("is not challenging you") != std::string::npos) {   // they took it back
                        accepting.reset();
                        continue;
                    }
                    // Give the battle a few more seconds, in case the message was about something else.
                    accepting->doubtful = true;
                    accepting->since = Clock::now();
                    refuse(accepting->who, "I could not start our battle. Please challenge me again in a few minutes.");
                } else if (search == Search::Asked && banned && plan.onRefusedTeam) {
                    if (plan.onRefusedTeam(searchTeam, text)) nextSearch = Clock::now(); else refusal = text;
                    set(Search::None);
                } else if (search == Search::Asked && challenging) {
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
            } else if (p[1] == "pm" && p.size() > 4 && plan.challengers && p[4].rfind("/challenge", 0) == 0) {
                // "/challenge gen9ou" from them: they want to play. "/challenge" alone, from either: it is gone.
                const bool gone = p[4].size() <= 11, fromUs = toId(p[2]) == toId(username_);
                const std::string other = fromUs ? p[3] : p[2];
                forget(toId(other));
                if (!gone && !fromUs) waiting.push_back({toId(other), plain(other.substr(1)), plain(p[4].substr(11))});
            } else if (p[1] == "pm" && p.size() > 4 && toId(p[2]) != toId(username_)) {
                if (challenging && toId(p[2]) == toId(plan.opponent) && p[4].find(" rejected the challenge.") != std::string::npos && p[4][0] == '/') {
                    refusal = plan.opponent + " rejected the challenge";
                    set(Search::None);
                    continue;
                }
                if (p[4].rfind("/nonotify ", 0) != 0 && p[4].rfind("/log ", 0) != 0) std::printf("message from %s: %s\n", plain(p[2]).c_str(), plain(p[4]).c_str());
            }
        }
        std::fflush(stdout);
    };

    // Hands over finished battles. The new rating arrives just after the result, so wait a moment for it.
    auto report = [&](bool connected) {
        for (auto it = games.begin(); it != games.end();) {
            BattleRoom& battle = *it->second.room;
            if (battle.finished() && (!connected || battle.record().ratingAfter || battle.record().challenged || Clock::now() - it->second.over > seconds(8))) {
                BattleRecord record = battle.record();
                it = games.erase(it);
                plan.onFinish(record);
                if (plan.running) plan.running->remove(record.room);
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
        watcher.disconnected();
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
                rejoin.clear();
                for (const auto& [room, game] : games) send("|/join " + room);
                waiting.clear();                   // the server sends the open challenges again
                if (accepting) {                   // our answer may have been lost, or the battle may have begun
                    accepting->since = Clock::now();
                    accepting->doubtful = true;
                }
                if (challenging) {
                    set(Search::None);         // the server tells us if it still has our challenge
                    nextSearch = Clock::now() + seconds(plan.pauseSeconds);
                } else if (!plan.search) {
                    lookForBattle = accepting.has_value();
                } else {
                    // The server may still have our search, or have found a battle for it.
                    lookForBattle = search != Search::None || accepting;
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
        std::printf("%s still running: %d %sgames started, %zu being played", clock, started, plan.games ? ("of " + std::to_string(plan.games) + " ").c_str() : "", games.size());
        if (plan.challengers) std::printf(", open to challenges");
        if (plan.watch.most) std::printf(", watching %zu others (%d saved)", watcher.watching(), watcher.saved());
        if (search != Search::None && !challenging)
            std::printf(", searching for %d min. Bots only meet other bots and people who allow them, so this can take a while", minutes(Clock::now() - searching));
        std::printf("\n");
        std::fflush(stdout);
        news = Clock::now();
    };

    bool caughtUp = false;            // we have read everything the server sent
    auto mayStart = [&] {
        while (!starts.empty() && Clock::now() - starts.front() > seconds(185)) starts.pop_front();
        return !plan.startsAllowed || static_cast<int>(starts.size()) < plan.startsAllowed;
    };

    // Accepts the open challenges, or tells the people why not.
    auto answerChallenges = [&](bool stop) {
        const auto now = Clock::now();
        if (accepting && caughtUp && now - accepting->since > seconds(accepting->doubtful ? 10 : 60)) {
            std::printf("the battle against %s did not begin\n", accepting->who.name.c_str());
            accepting.reset();
        }
        const std::vector<Challenger> all = waiting;   // a copy, because answering changes the list
        for (const Challenger& c : all) {
            bool playing = false;
            for (const auto& [room, game] : games) playing |= toId(game.room->record().opponent) == c.id && !game.room->finished();
            if (stop) { refuse(c, "I am about to go offline. Please try again another time."); continue; }
            // Custom rules follow after @@@. We don't know them, so they are refused like another format.
            if (c.format != format_) { refuse(c, "I only play " + std::string(dex_.rules().title) + " without custom rules. Pick that format and a team for it, then challenge me again."); continue; }
            if (playing) { refuse(c, "We are already playing. I play one game at a time with each person."); continue; }
            if (count(true) >= plan.challengers) { refuse(c, "I am already playing as many challengers as I can. Please challenge me again in a few minutes."); continue; }
            if (accepting || !mayStart()) continue;    // soon
            if (search == Search::Asked || search == Search::Leaving) continue;
            std::printf("%s challenged us. Accepting.\n", c.name.c_str());
            std::fflush(stdout);
            accepting = Accepted{c, plan.nextTeam(c.name), Clock::now(), false};
            send("|/utm " + packTeam(dex_, accepting->team));
            send("|/accept " + c.id);
            starts.push_back(Clock::now());
            forget(c.id);
            news = Clock::now();
        }
        std::fflush(stdout);
    };

    // Go back to the battles that an earlier run left behind. One that ended in the meantime is
    // shown once more by the server if that wasn't long ago, so its result is saved too.
    if (plan.running)
        for (const RunningGame& info : plan.running->left()) {
            try {
                begin(info, unpackTeam(info.team));
                std::printf("going back to %s, which was still running when the bot stopped\n", info.room.c_str());
            } catch (const std::exception& e) {
                std::printf("cannot go back to %s: %s\n", plain(info.room).c_str(), e.what());
                plan.running->remove(info.room);
            }
        }
    std::fflush(stdout);
    for (const auto& [room, game] : games) rejoin.push_back(room);

    while (true) {
        const auto now = Clock::now();
        const bool stop = plan.stopping() || !refusal.empty() || (plan.games && started >= plan.games);
        try {
            for (; !rejoin.empty(); rejoin.pop_back()) {
                send("|/join " + rejoin.back());
                send(rejoin.back() + "|/timer on");
            }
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
            // During the last game that we searched for, there is still time for challengers.
            if (plan.challengers) answerChallenges(stop && (plan.stopping() || !refusal.empty() || count(false) == 0));
            if (stop && games.empty() && search == Search::None && !accepting) break;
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
            const bool answering = accepting || !waiting.empty();
            if (plan.search && !stop && search == Search::None && !answering && count(false) < plan.parallel && now >= nextSearch && mayStart()) {
                searchTeam = plan.nextTeam(plan.opponent);
                starts.push_back(now);
                send("|/utm " + packTeam(dex_, searchTeam));
                send(challenging ? "|/challenge " + plan.opponent + ", " + format_ : "|/search " + format_);
                set(Search::Asked);
                searching = now;
                nextSearch = now + seconds(plan.pauseSeconds);
            }
            if (plan.watch.most && !stop) {
                std::set<std::string> avoid{toId(username_)};
                for (const auto& [room, game] : games) avoid.insert(toId(game.room->record().opponent));
                watcher.tick(now, sender, avoid);
            }
            if (now - news > seconds(plan.statusSeconds)) status();
            if (plan.changeClicks && plan.changeClicks(clicks))
                for (const auto& [room, game] : games) setClicks(*game.room);    // a choice that waits already keeps its wait
            int listen = 200;                      // milliseconds to listen, less when a choice is due sooner
            for (const auto& [room, game] : games) {
                game.room->sendWaiting(sender);
                if (const int wait = game.room->waitingFor(); wait >= 0) listen = std::min(listen, wait);
            }
            const auto message = socket_->poll(listen);
            caughtUp = !message;
            if (message) handle(*message);
        } catch (const ConnectionLost& e) {
            if (!reconnect(e.what())) break;
        }
    }
    try { watcher.stop(sender); } catch (const ConnectionLost&) {}      // we were leaving anyway
    if (!refusal.empty()) throw std::runtime_error((challenging ? "stopped challenging. " : "stopped searching. ") + refusal);
}
