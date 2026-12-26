#include "watcher.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>

#include "battle_view.h"
#include "json.h"

using std::chrono::seconds;

constexpr auto kListEvery = seconds(60), kJoinEvery = seconds(10);
constexpr auto kLastWords = seconds(4);           // the new ratings arrive just after the result
constexpr auto kSilence = std::chrono::minutes(15);   // longer than any player may think

// What a replay needs. Chat, and who comes to watch, is nobody's business.
static bool isPartOfBattle(const std::string& line) {
    if (line.empty() || line[0] != '|') return false;
    const std::string kind = line.substr(1, line.find('|', 1) - 1);
    for (const char* skip : {"c", "c:", "chat", "j", "J", "join", "l", "L", "leave", "n", "N", "name", "init", "title", "inactive", "inactiveoff", "raw", "html", "uhtml", "uhtmlchange", "error", "bigerror", "message", "debug", "askreg", "hidelines", "unlink", "tempnotify", "tempnotifyoff", "deinit"})
        if (kind == skip) return false;
    return true;
}

// Not called "quoted", because std::quoted would then be chosen for a string that may change.
static std::string asJson(const std::string& text) {
    std::string out = "\"";
    for (const char c : text) {
        if (c == '"' || c == '\\') { out += '\\'; out += c; }
        else if (c == '\n') out += "\\n";
        else if (static_cast<unsigned char>(c) < 32) out += ' ';
        else out += c;
    }
    return out + '"';
}

void Watcher::tick(Clock::time_point now, const Send& send, const std::set<std::string>& avoid) {
    if (plan_.most <= 0) return;
    for (auto it = watching_.begin(); it != watching_.end();) {
        const Battle& battle = it->second;
        const bool done = battle.over && now - battle.news > kLastWords;
        if (!done && now - battle.news < kSilence) { ++it; continue; }
        if (done) save(it->first, battle);
        send("|/leave " + it->first);
        it = watching_.erase(it);
    }
    if (static_cast<int>(watching_.size()) >= plan_.most) return;
    if (listed_.empty() && now >= nextList_) {
        send("|/cmd roomlist " + plan_.format + "," + std::to_string(plan_.minRating));
        nextList_ = now + kListEvery;
    }
    while (!listed_.empty() && now >= nextJoin_) {
        const Listed next = listed_.back();
        listed_.pop_back();
        if (seen_.count(next.room) || avoid.count(toId(next.one)) || avoid.count(toId(next.two))) continue;
        seen_.insert(next.room);
        watching_[next.room].news = now;
        send("|/join " + next.room);
        nextJoin_ = now + kJoinEvery;
    }
}

void Watcher::handleList(const std::string& json) {
    if (plan_.most <= 0) return;
    listed_.clear();
    const Json answer = Json::parse(json);
    for (const auto& [room, about] : answer["rooms"].fields()) {
        // A room with more dashes has a password and is hidden from the public.
        if (room.rfind("battle-" + plan_.format + "-", 0) != 0 || std::count(room.begin(), room.end(), '-') != 2 || seen_.count(room)) continue;
        if (about["minElo"].asInt() < plan_.minRating) continue;
        listed_.push_back({room, about["p1"].asString(), about["p2"].asString()});
    }
}

bool Watcher::handle(const std::string& room, const std::vector<std::string>& lines, Clock::time_point now, const Send& send) {
    const auto it = watching_.find(room);
    if (it == watching_.end()) return false;
    Battle& battle = it->second;
    for (size_t i = 1; i < lines.size(); i++) {   // the first line is the name of the room
        // Gone, not for us, or the players hid it: then we don't keep it either.
        if (lines[i].rfind("|noinit|", 0) == 0 || lines[i].rfind("|deinit", 0) == 0) {
            if (lines[i].find("|rename|") != std::string::npos) send("|/leave " + room);
            watching_.erase(it);
            return true;
        }
        if (lines[i].rfind("|init|", 0) == 0) { battle.began = true; battle.log.clear(); }   // the log up to now follows
        if (!isPartOfBattle(lines[i])) continue;
        battle.log.push_back(lines[i]);
        battle.news = now;
        if (lines[i].rfind("|win|", 0) == 0 || lines[i].rfind("|tie", 0) == 0) battle.over = true;
    }
    return true;
}

void Watcher::stop(const Send& send) {
    for (const auto& [room, battle] : watching_) {
        if (battle.over) save(room, battle);
        send("|/leave " + room);
    }
    disconnected();
}

void Watcher::save(const std::string& room, const Battle& battle) {
    if (!battle.began) return;
    // A replay shows the lower of the two ratings.
    int rating = 0, turns = 0;
    std::string log;
    for (const std::string& line : battle.log) {
        const auto p = splitString(line, '|');
        if (p.size() > 5 && p[1] == "player" && std::atoi(p[5].c_str()) > 0) rating = rating ? std::min(rating, std::atoi(p[5].c_str())) : std::atoi(p[5].c_str());
        turns += p.size() > 1 && p[1] == "turn";
        log += line + "\n";
    }
    if (!turns) return;                           // nobody played
    const std::time_t now = std::time(nullptr);
    char month[8];
    std::strftime(month, sizeof month, "%Y-%m", std::gmtime(&now));
    std::error_code ignored;
    std::filesystem::create_directories(plan_.folder, ignored);
    std::ofstream out(plan_.folder + "/watched-" + month + ".jsonl", std::ios::app);
    // "gen9ou-123", the name that its replay would have, so that the same battle isn't downloaded again.
    out << "{\"id\":" << asJson(room.substr(7)) << ",\"uploadtime\":" << now << ",\"rating\":" << rating << ",\"log\":" << asJson(log) << "}" << std::endl;
    if (out) saved_++;
    else std::printf("cannot save the battle we watched in %s\n", plan_.folder.c_str());
}
