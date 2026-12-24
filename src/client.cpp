#include "client.h"

#include <algorithm>
#include <chrono>
#include <stdexcept>
#include <thread>

Client::Client(const Dex& dex, Bot& bot, const std::string& host, int port, const std::string& username, const std::string& format)
    : dex_(dex), bot_(bot), socket_(host, port, "/showdown/websocket"), username_(username), format_(format) {}

std::string Client::next() {
    std::string message;
    if (!socket_.receive(message)) throw std::runtime_error("the server closed the connection");
    return message;
}

void Client::login() {
    while (true) {
        const std::string message = next();
        for (const std::string& line : splitString(message, '\n')) {
            const auto p = splitString(line, '|');
            if (p.size() < 2) continue;
            // A server started with --no-security accepts any free name without a password.
            if (p[1] == "challstr") socket_.send("|/trn " + username_ + ",0,");
            if (p[1] == "updateuser" && p.size() > 2 && toId(p[2]) == toId(username_)) return;
            if (p[1] == "nametaken") throw std::runtime_error("name refused: " + line);
        }
    }
}

void Client::setTeam(std::vector<FullSet> team) {
    packedTeam_ = packTeam(dex_, team);
    team_ = std::move(team);
}

BattleRecord Client::challenge(const std::string& opponent) { return play(opponent, true); }
BattleRecord Client::accept(const std::string& opponent) { return play(opponent, false); }

void Client::decide(BattleView& view, BattleRecord& record) {
    const auto options = view.options();
    const auto start = std::chrono::steady_clock::now();
    bot_.lastThought.clear();
    const size_t pick = options.size() > 1 ? bot_.choose(view, options) : 0;
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    record.decisions++;
    record.totalMs += ms;
    record.slowestMs = std::max(record.slowestMs, ms);
    record.log += "## " + bot_.name() + " chose " + options[pick].label + (bot_.lastThought.empty() ? "" : "; " + bot_.lastThought) + "\n";
    // rqid lets the server ignore an answer to an outdated request.
    socket_.send(record.room + "|/choose " + options[pick].command + "|" + std::to_string(view.request()["rqid"].asInt()));
}

BattleRecord Client::play(const std::string& target, bool sendsChallenge) {
    socket_.send("|/utm " + packedTeam_);
    auto sendChallenge = [&] { socket_.send("|/challenge " + target + ", " + format_); };
    if (sendsChallenge) sendChallenge();
    BattleRecord record;
    BattleView view(dex_);
    view.setOwnTeam(team_);
    bool started = false, answered = true;
    while (true) {
        const std::string message = next();
        const auto lines = splitString(message, '\n');
        std::string room;
        if (!lines[0].empty() && lines[0][0] == '>') room = lines[0].substr(1);

        if (room.rfind("battle-", 0) != 0) {   // lobby traffic
            for (const std::string& line : lines) {
                const auto p = splitString(line, '|');
                if (p.size() < 2) continue;
                if (p[1] == "popup") {
                    const std::string text = line.substr(7);
                    // The opponent may still be logging in or finishing the previous battle.
                    if (sendsChallenge && !started && (text.find("not found") != std::string::npos || text.find("offline") != std::string::npos || text.find("wait") != std::string::npos)) {
                        std::this_thread::sleep_for(std::chrono::milliseconds(300));
                        sendChallenge();
                    } else {
                        throw std::runtime_error("server says: " + text);
                    }
                }
                if (p[1] == "pm" && p.size() > 4 && !sendsChallenge && !started && p[4].rfind("/challenge " + format_, 0) == 0) {
                    const std::string from = toId(p[2]);
                    if (from != toId(username_) && (target.empty() || from == toId(target))) {
                        socket_.send("|/utm " + packedTeam_);
                        socket_.send("|/accept " + from);
                    }
                }
            }
            continue;
        }
        if (!record.room.empty() && room != record.room) continue;   // leftovers from an earlier battle
        for (size_t i = 1; i < lines.size(); i++) {
            const std::string& line = lines[i];
            const auto p = splitString(line, '|');
            if (p.size() < 2) continue;
            const std::string& cmd = p[1];
            if (cmd == "init") {
                record.room = room;
                started = true;
                if (onStart) onStart(room);
            }
            if (!started) continue;
            if (cmd != "request" && cmd != "t:" && !(p[1].empty())) record.log += line + "\n";
            if (cmd == "request") {
                const std::string json = line.substr(9);
                if (json.empty()) continue;
                view.setRequest(Json::parse(json));
                answered = view.request()["wait"].asBool();
            } else if (cmd == "error") {
                record.rejected++;
                // "Unavailable choice" is followed by a corrected request; otherwise fall back to a legal default.
                if (line.find("[Unavailable choice]") == std::string::npos) socket_.send(record.room + "|/choose default");
            } else if (cmd == "win" || cmd == "tie") {
                record.result = cmd == "tie" ? 0.5 : toId(p.size() > 2 ? p[2] : "") == toId(username_) ? 1.0 : 0.0;
                record.turns = view.turn();
                socket_.send("|/leave " + record.room);
                return record;
            } else {
                view.handleLine(line);
            }
        }
        if (started && !answered && view.me() >= 0) {
            answered = true;
            decide(view, record);
        }
    }
}
