#include "ladder_stats.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <set>

#include "json.h"

namespace fs = std::filesystem;

static std::vector<std::string> split(const std::string& text, char sign) {
    std::vector<std::string> out(1);
    for (const char c : text) if (c == sign) out.emplace_back(); else out.back() += c;
    return out;
}

// The six names of a packed team: name|species|item|... where an empty species is the same as the name.
static std::vector<std::string> namesOf(const std::string& packed) {
    std::vector<std::string> out;
    for (const std::string& mon : split(packed, ']')) out.push_back(mon.substr(0, mon.find('|')));
    return out;
}

// Follows our side through the battle's log: who came in, and who was on the field at each turn.
static std::map<int, std::string> readLog(const std::string& path, const std::string& side, LadderGame& game) {
    std::map<int, std::string> active;       // by turn
    std::ifstream in(path);
    if (!in) return active;
    const std::vector<std::string> names = namesOf(game.team);
    std::string now;
    for (std::string line; std::getline(in, line);) {
        const auto parts = split(line, '|');     // |switch|p1a: Samurott|Samurott-Hisui, M|322/322
        if (parts.size() > 2 && parts[1] == "turn") active[std::atoi(parts[2].c_str())] = now;
        if (parts.size() < 4 || (parts[1] != "switch" && parts[1] != "drag") || parts[2].rfind(side + "a: ", 0) != 0) continue;
        // The name leaves out the form (Samurott for Samurott-Hisui), the text after it doesn't.
        now = parts[3].substr(0, parts[3].find(','));
        for (size_t i = 0; i < names.size() && i < 6; i++) if (names[i] == now) game.cameIn[i] = game.knowsCameIn = true;
    }
    return active;
}

std::vector<LadderGame> loadLadderGames(const std::string& folder, const std::string& format, const std::string& since) {
    std::vector<LadderGame> games;
    if (!fs::exists(folder)) return games;
    std::set<std::string> seen;              // people copy their logs folder, so a battle can be there twice
    for (const auto& entry : fs::recursive_directory_iterator(folder)) {
        if (entry.path().filename() != "games.jsonl") continue;
        std::ifstream in(entry.path());
        for (std::string line; std::getline(in, line);) {
            if (line.empty() || line.back() != '}') continue;       // cut off by a stop
            // The date is near the start, so old games are skipped without reading all of them.
            const size_t at = line.find("\"date\":\"");
            if (at == std::string::npos || line.compare(at + 8, since.size(), since) < 0) continue;
            const Json j = Json::parse(line);
            const double ours = j["rating_before"].asNumber(), theirs = j["opponent_rating"].asNumber();
            if (j["format"].asString() != format || !j["source"].asString().ends_with(" ladder") || ours <= 0 || theirs <= 0) continue;
            LadderGame game;
            game.battle = j["battle"].asString();
            game.date = j["date"].asString();
            if (!seen.insert(game.battle + game.date).second) continue;
            game.opponent = j["opponent"].asString();
            game.team = j["team"].asString();
            game.rating = static_cast<int>(ours);
            game.ratingAfter = j["rating_after"].asInt();
            game.opponentRating = static_cast<int>(theirs);
            game.reply = j["reply"].asInt();
            game.replyTrial = j["reply_trial"].asInt();
            game.result = j["result"].asNumber(0.5);
            game.expected = 1 / (1 + std::pow(10, (theirs - ours) / 400));     // Elo: 400 points more win 10 of 11 games
            const auto active = readLog((entry.path().parent_path() / (game.battle + ".log")).string(), j["side"].asString(), game);
            const auto& decisions = j["decisions"].items();
            for (size_t i = 0; i < decisions.size(); i++) {
                const std::string& chosen = decisions[i]["chosen"].asString();
                auto chanceOf = [](const Json& decision) {
                    for (const Json& idea : decision["ideas"].items()) if (idea[size_t{0}].asString() == decision["chosen"].asString()) return idea[2].asNumber(-1);
                    return -1.0;
                };
                const double before = chanceOf(decisions[i]), after = i + 1 < decisions.size() ? chanceOf(decisions[i + 1]) : game.result;
                const auto who = active.find(decisions[i]["turn"].asInt());
                if (before >= 0 && after >= 0 && who != active.end()) game.choices.push_back({who->second, chosen, before, after});
            }
            games.push_back(std::move(game));
        }
    }
    std::sort(games.begin(), games.end(), [](const LadderGame& a, const LadderGame& b) { return a.date < b.date; });
    return games;
}

std::vector<double> opponentWeights(const std::vector<LadderGame>& games, double most) {
    std::map<std::string, double> count;
    for (const LadderGame& g : games) count[g.opponent]++;
    // With only three opponents, each of them has to fill a third.
    most = std::max(most, 1.0 / static_cast<double>(std::max<size_t>(1, count.size())));
    std::map<std::string, double> share = count;
    // Taking games from one opponent makes the others' share larger, so repeat until nothing changes.
    for (int round = 0; round < 200; round++) {
        double total = 0;
        for (const auto& [name, n] : share) total += n;
        for (auto& [name, n] : share) n = std::min(count[name], most * total);
    }
    std::vector<double> out;
    for (const LadderGame& g : games) out.push_back(share[g.opponent] / count[g.opponent]);
    return out;
}

// How many standard errors something must lie below normal so that luck does it only with this chance.
static double farEnough(double chance) {
    double low = 0, high = 10;
    for (int i = 0; i < 60; i++) {
        const double z = (low + high) / 2;
        (0.5 * std::erfc(z / std::sqrt(2.0)) > chance ? low : high) = z;
    }
    return low;
}

std::vector<TeamRecord> judgeTeams(const std::vector<LadderGame>& games, int least) {
    const std::vector<double> weight = opponentWeights(games);
    struct Sum {
        double weight = 0, surprise = 0, luck = 0;
        void add(double w, const LadderGame& g) {
            weight += w;
            surprise += w * (g.result - g.expected);
            luck += w * w * g.expected * (1 - g.expected);
        }
        double mean() const { return weight > 0 ? surprise / weight : 0; }
        double variance() const { return weight > 0 ? luck / (weight * weight) : 0; }
    };
    std::map<std::string, std::vector<size_t>> byTeam;
    for (size_t i = 0; i < games.size(); i++) byTeam[games[i].team].push_back(i);
    int enough = 0;
    for (const auto& [team, list] : byTeam) enough += static_cast<int>(list.size()) >= least;
    // The more teams we watch, the likelier it is that one of them just has bad luck.
    const double limit = farEnough(0.01 / std::max(1, enough));

    std::vector<TeamRecord> out;
    for (const auto& [team, list] : byTeam) {
        TeamRecord r;
        r.team = team;
        r.games = static_cast<int>(list.size());
        Sum own, others;
        const std::vector<std::string> names = namesOf(team);
        std::vector<Sum> with(std::min<size_t>(6, names.size()));
        std::vector<int> came(with.size(), 0);
        for (size_t i = 0; i < games.size(); i++) (games[i].team == team ? own : others).add(weight[i], games[i]);
        for (const size_t i : list) {
            r.wins += games[i].result == 1;
            r.losses += games[i].result == 0;
            for (size_t k = 0; k < with.size(); k++) if (games[i].cameIn[k]) { with[k].add(weight[i], games[i]); came[k]++; }
        }
        r.surprise = own.mean();
        r.behind = others.mean() - own.mean();
        r.doubt = std::sqrt(own.variance() + others.variance());
        r.losing = r.games >= least && others.weight > 0 && r.behind > limit * r.doubt;
        for (size_t k = 0; k < with.size(); k++) r.sets.push_back({names[k], came[k], with[k].mean()});
        std::stable_sort(r.sets.begin(), r.sets.end(), [](const SetRecord& a, const SetRecord& b) { return (a.games > 0) != (b.games > 0) ? a.games > 0 : a.surprise < b.surprise; });
        out.push_back(r);
    }
    std::stable_sort(out.begin(), out.end(), [](const TeamRecord& a, const TeamRecord& b) { return a.games > b.games; });
    return out;
}

std::vector<Doubt> possibleMistakes(const std::vector<LadderGame>& games, int leastFalls) {
    constexpr double kFall = 0.15;
    std::map<std::pair<std::string, std::string>, Doubt> all;
    for (const LadderGame& g : games)
        for (const LadderGame::Choice& c : g.choices) {
            Doubt& d = all[{c.pokemon, c.action}];
            d.pokemon = c.pokemon;
            d.action = c.action;
            d.used++;
            if (c.before - c.after < kFall) continue;
            d.fell++;
            d.fellInLosses += g.result == 0;
        }
    std::vector<Doubt> out;
    for (const auto& [key, d] : all) if (d.fell >= leastFalls) out.push_back(d);
    std::stable_sort(out.begin(), out.end(), [](const Doubt& a, const Doubt& b) { return a.fell * b.used > b.fell * a.used; });
    return out;
}
