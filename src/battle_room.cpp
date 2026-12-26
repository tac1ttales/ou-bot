#include "battle_room.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

BattleRoom::BattleRoom(const Dex& dex, Bot& bot, std::string room, std::string username, std::vector<FullSet> team, bool keepGoing)
    : dex_(dex), bot_(bot), username_(std::move(username)), team_(std::move(team)), keepGoing_(keepGoing), view_(dex) {
    record_.room = std::move(room);
    record_.ourTeam = packTeam(dex, team_);
    view_->setOwnTeam(team_);
}

void BattleRoom::handle(const std::vector<std::string>& lines, const Send& send) {
    for (const std::string& line : lines) {
        try {
            handleLine(line, send);
        } catch (const std::exception& e) {
            if (!keepGoing_) throw;
            record_.log += "## problem reading \"" + line + "\": " + e.what() + "\n";
        }
    }
    // Decide only after the whole message, so the view knows everything that just happened.
    if (!finished_ && !answered_ && view_->me() >= 0) {
        answered_ = true;
        decide(send);
    }
}

void BattleRoom::handleLine(const std::string& line, const Send& send) {
    const auto p = splitString(line, '|');
    if (p.size() < 2) return;
    if (p[1].empty()) { view_->handleLine(line); return; }    // it separates the parts of a turn
    const std::string& cmd = p[1];
    if (cmd == "init") {
        // After a reconnection the server sends the battle again from the start.
        alreadyLogged_ = std::max(alreadyLogged_, logged_);
        logged_ = 0;
        view_.emplace(dex_);
        held_.reset();                 // the server asks again
        remembered_ = false;
        view_->setOwnTeam(team_);
        return;
    }
    if (cmd == "request") {
        const std::string json = line.substr(9);
        if (json.empty()) return;
        view_->setRequest(Json::parse(json));
        held_.reset();                 // it was the answer to an older question
        record_.me = view_->me();
        usedDefault_ = false;
        answered_ = view_->request()["wait"].asBool();
        return;
    }
    if (cmd == "error") {
        // Errors about anything else than our choice, such as the clock, need no answer.
        if (line.find(" choice]") == std::string::npos) return;
        // Said when an answer arrives twice, which happens after a reconnection.
        if (line.find("nothing to choose") != std::string::npos || line.find("too late") != std::string::npos) return;
        record_.rejected++;
        record_.log += line + "\n";
        // "Unavailable choice" is followed by a corrected request; otherwise fall back to a legal default.
        if (line.find("[Unavailable choice]") == std::string::npos && !usedDefault_) {
            usedDefault_ = true;
            send(record_.room + "|/choose default");
        }
        return;
    }
    if (cmd == "raw") {
        readRating(line.substr(5));
        return;
    }
    // "|inactive|Time left: 150 sec this turn | 140 sec total", said to us alone at the start of our turn
    if (cmd == "inactive" && p.size() > 3 && p[2].rfind("Time left: ", 0) == 0) view_->timer = {true, std::atof(p[2].c_str() + 11), std::atof(p[3].c_str())};
    if (cmd == "inactiveoff") view_->timer.running = false;
    // Chat, people coming and going, and clocks are not part of the battle.
    for (const char* skip : {"c", "c:", "j", "J", "l", "L", "n", "N", "join", "leave", "name", "chat", "t:", "title", "html", "uhtml", "uhtmlchange", "inactive", "inactiveoff", "deinit"})
        if (cmd == skip) return;
    if (++logged_ > alreadyLogged_) record_.log += line + "\n";

    if (cmd == "player" && p.size() > 3 && !p[3].empty() && toId(p[3]) != toId(username_)) {
        record_.opponent = p[3];
        botCheck_.start(askIfBot_, record_.opponent);
        if (p.size() > 5 && !p[5].empty()) record_.opponentRating = std::atoi(p[5].c_str());   // not repeated after a reconnection
    }
    if (cmd == "-message") {
        if (line.find(" forfeited") != std::string::npos) record_.ending = "forfeit";
        if (line.find("lost due to inactivity") != std::string::npos) record_.ending = "timeout";
    }
    if (cmd == "win" || cmd == "tie") finish(cmd == "win" && p.size() > 2 ? p[2] : "");
    else view_->handleLine(line);
}

void BattleRoom::finish(const std::string& winner) {
    record_.result = winner.empty() ? 0.5 : toId(winner) == toId(username_) ? 1.0 : 0.0;
    record_.turns = view_->turn();
    record_.reply = bot_.reply;
    // Not view_->me(): after a reconnection to a battle that ended, no request tells it.
    if (record_.me >= 0) record_.theirs = view_->broughtBy(1 - record_.me);
    record_.opponentIsBot = botCheck_.answer(1000);    // it had the whole battle to find out
    finished_ = true;
    held_.reset();
    bot_.finished(record_.result);
}

// "playboiconnie's rating: 1000 &rarr; <strong>1023</strong>..."
void BattleRoom::readRating(const std::string& html) {
    const size_t at = html.find("'s rating: "), strong = html.find("<strong>");
    const size_t escaped = html.find("&#39;s rating: ");   // the server may write the ' as a code
    const size_t name = std::min(at, escaped);
    if (name == std::string::npos || strong == std::string::npos || toId(html.substr(0, name)) != toId(username_)) return;
    record_.ratingBefore = std::atoi(html.c_str() + html.find(": ", name) + 2);
    record_.ratingAfter = std::atoi(html.c_str() + strong + 8);
}

// Compares the opposing team with the ones we know. Called at the first decision, because only
// then do we know both the team and which side we are.
void BattleRoom::remember() {
    remembered_ = true;
    BattleView::Recall recall;
    std::vector<std::string> ours;
    for (const FullSet& set : view_->ownTeam()) ours.push_back(set.species);
    if (memory_) recall = memory_->recall(record_.opponent, view_->theirSpecies(), ours);
    view_->skill().begin(record_.opponentRating, recall.skill, recall.choices, recall.habits);
    view_->expectation().begin(record_.opponentRating, recall.traits, recall.personal);
    if (record_.recognized.empty() && !recall.sets.empty()) {
        record_.recognized = "team recognized: " + std::to_string(recall.shared) + " of 6 Pokemon as in " + recall.source;
        if (recall.games) record_.recognized += "; " + std::to_string(recall.games) + " earlier games against this player";
        record_.log += "## " + record_.recognized + "\n";
    }
    view_->setRecall(std::move(recall));
}

void BattleRoom::decide(const Send& send) {
    std::string command = "default";
    try {
        if (!remembered_) remember();
        const auto options = view_->options();
        const auto start = std::chrono::steady_clock::now();
        bot_.lastThought.clear();
        bot_.lastIdeas.clear();
        const size_t pick = options.size() > 1 ? bot_.choose(*view_, options) : 0;
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        // The next "Time left" may arrive after we started to think, so keep count ourselves too.
        view_->timer.total -= ms / 1000;
        if (view_->timer.running && (record_.lowestClock < 0 || view_->timer.total < record_.lowestClock)) record_.lowestClock = view_->timer.total;
        record_.decisions++;
        record_.totalMs += ms;
        record_.slowestMs = std::max(record_.slowestMs, ms);
        if (view_->skill().choices() > record_.skill.choices()) record_.log += "## " + view_->skill().describe() + "\n";
        if (view_->expectation().game().choices > record_.traits.choices) record_.log += "## " + view_->expectation().describe() + "\n";
        if (view_->expectation().game().choices >= record_.traits.choices) record_.traits = view_->expectation().game();
        if (view_->skill().choices() >= record_.skill.choices()) record_.skill = view_->skill();
        record_.log += "## " + bot_.name() + " chose " + options[pick].label + (bot_.lastThought.empty() ? "" : "; " + bot_.lastThought) + "\n";
        if (options.size() > 1) record_.choices.push_back({view_->turn(), options[pick].label, ms, bot_.lastIdeas});
        command = options[pick].command;
    } catch (const std::exception& e) {
        if (!keepGoing_) throw;
        record_.log += std::string("## problem deciding: ") + e.what() + "\n";
    }
    // rqid lets the server ignore an answer to an outdated request.
    const std::string answer = "/choose " + command + "|" + std::to_string(view_->request()["rqid"].asInt());
    // After a reconnection we don't know the clock until the server mentions it, and it may be low.
    const bool clockUnknown = alreadyLogged_ > 0 && !view_->timer.running;
    const double wait = clicks_ && !clockUnknown ? clicks_->next(view_->timer) : 0;
    if (wait <= 0) {
        lastAnswer_ = answer;
        send(record_.room + "|" + answer);
        return;
    }
    // Not a sleep: other battles go on in the meantime.
    const auto now = Clock::now();
    held_ = Held{answer, now, now + std::chrono::milliseconds(static_cast<int>(wait))};
}

void BattleRoom::rename(const std::string& name, const Send& send) {
    record_.room = name;
    // A choice that is still held back goes to the new name by itself.
    if (!finished_ && !held_ && !lastAnswer_.empty()) send(name + "|" + lastAnswer_);
}

int BattleRoom::waitingFor() const {
    if (!held_) return -1;
    return static_cast<int>(std::max<long long>(0, std::chrono::ceil<std::chrono::milliseconds>(held_->due - Clock::now()).count()));
}

void BattleRoom::sendWaiting(const Send& send) {
    if (waitingFor() != 0) return;
    const Held held = *held_;
    held_.reset();
    lastAnswer_ = held.answer;
    send(record_.room + "|" + held.answer);
    const double waited = std::chrono::duration<double>(Clock::now() - held.since).count();
    view_->timer.total -= waited;
    if (view_->timer.running) record_.lowestClock = record_.lowestClock < 0 ? view_->timer.total : std::min(record_.lowestClock, view_->timer.total);
    char note[64];
    std::snprintf(note, sizeof note, "## waited %.1f s before clicking\n", waited);
    record_.log += note;
}
