#include "style_stats.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>

#include "battle_view.h"

constexpr int kStrongRating = 1700;     // from here on the ladder, and everyone in tournaments
constexpr double kMostPerPlayer = 5;    // battles that one player can add to what we know about a style
constexpr double kDoubt = 200;          // battles before we believe half of an edge

double StyleStats::Record::luck() const { return battles > 0 ? 0.5 / std::sqrt(battles) : 0.5; }
double StyleStats::Record::trusted() const { return edge * battles / (battles + kDoubt); }

static std::string dayOf(long seconds) {
    const std::time_t time = seconds;
    char text[16];
    std::strftime(text, sizeof text, "%Y-%m-%d", std::gmtime(&time));
    return text;
}

namespace {
// What one line of a replay file says about the teams and the result.
struct Preview {
    long time = 0;
    std::array<std::string, 2> players;
    std::array<int, 2> ratings{};                        // 0 = not told
    std::array<std::vector<std::string>, 2> pokemon;
    int winner = -1;
};
}  // namespace

static Preview readPreview(const std::string& jsonLine) {
    Preview out;
    const Json j = Json::parse(jsonLine);
    out.time = static_cast<long>(j["uploadtime"].asNumber());
    for (const std::string& line : splitString(j["log"].asString(), '\n')) {
        const auto p = splitString(line, '|');
        if (p.size() < 3) continue;
        const int side = p[2] == "p2" ? 1 : 0;
        if (p[1] == "player" && p.size() > 3 && !p[3].empty() && out.players[side].empty()) {
            out.players[side] = toId(p[3]);
            if (p.size() > 5) out.ratings[side] = std::atoi(p[5].c_str());
        } else if (p[1] == "poke" && p.size() > 3) {
            out.pokemon[side].push_back(toId(p[3].substr(0, p[3].find(','))));
        } else if (p[1] == "win") {
            out.winner = toId(p[2]) == out.players[0] ? 0 : toId(p[2]) == out.players[1] ? 1 : -1;
        }
    }
    return out;
}

StyleStats measureStyles(const Dex& dex, const SetPredictor& sets, const std::vector<std::string>& replayLines, int days) {
    const StyleReader reader(dex, sets);      // the sets are hidden, so it goes by what people usually bring
    StyleStats out;
    if (replayLines.empty()) return out;
    const long newest = readPreview(replayLines.back()).time, oldest = newest - days * 86400L, middle = newest - days * 43200L;
    std::array<double, kPlaystyles> older{}, newer{}, strong{};
    double olderTeams = 0, newerTeams = 0, strongTeams = 0;
    out.to = dayOf(newest);
    struct Row { Preview battle; std::array<int, 2> style; };
    std::vector<Row> rows;
    std::map<std::pair<std::string, int>, int> played;      // battles per player and style
    for (const std::string& line : replayLines) {
        Preview battle = readPreview(line);
        if (battle.time < oldest || battle.winner < 0 || battle.pokemon[0].size() != 6 || battle.pokemon[1].size() != 6) continue;
        if (out.from.empty()) out.from = dayOf(battle.time);
        std::array<int, 2> style{};
        for (int s = 0; s < 2; s++) {
            style[s] = static_cast<int>(mostLikely(reader.read(battle.pokemon[s])));
            played[{battle.players[s], style[s]}]++;
            out.ladder[style[s]]++;
            if (battle.time < middle) { older[style[s]]++; olderTeams++; } else { newer[style[s]]++; newerTeams++; }
            // Tournament battles have no rating.
            if (!battle.ratings[s] || battle.ratings[s] >= kStrongRating) { strong[style[s]]++; strongTeams++; }
        }
        rows.push_back({std::move(battle), style});
    }
    out.battles = static_cast<int>(rows.size());
    for (const Row& row : rows) {
        if (row.style[0] == row.style[1]) continue;         // says nothing about which style wins
        const auto& ratings = row.battle.ratings;
        const double expected = ratings[0] && ratings[1] ? 1 / (1 + std::pow(10, (ratings[1] - ratings[0]) / 400.0)) : 0.5;
        const double surprise = (row.battle.winner == 0 ? 1 : 0) - expected;
        // Somebody who plays the same style all day shows how good that person is, not the style.
        double weight = 1;
        for (int s = 0; s < 2; s++) weight *= std::min(1.0, kMostPerPlayer / played[{row.battle.players[s], row.style[s]}]);
        for (int s = 0; s < 2; s++)
            for (StyleStats::Record* r : {&out.wins[row.style[s]], &out.against[row.style[s]][row.style[1 - s]]}) {
                r->battles += weight;
                r->edge += weight * (s == 0 ? surprise : -surprise);
            }
    }
    for (int i = 0; i < kPlaystyles; i++) {
        out.ladder[i] /= std::max(1, 2 * out.battles);
        // A handful of strong teams says little, so the numbers start as if 100 of them were like everyone's.
        constexpr double kLikeEveryone = 100;
        out.strong[i] = (strong[i] + kLikeEveryone * out.ladder[i]) / (strongTeams + kLikeEveryone);
        if (olderTeams && newerTeams) out.trend[i] = newer[i] / newerTeams - older[i] / olderTeams;
        if (out.wins[i].battles > 0) out.wins[i].edge /= out.wins[i].battles;
        for (auto& r : out.against[i]) if (r.battles > 0) r.edge /= r.battles;
    }
    return out;
}

// ---------------------------------------------------------------- the file

StyleStats loadStyles(const std::string& path) {
    StyleStats out;
    if (!std::filesystem::exists(path)) return out;
    const Json j = Json::parseFile(path);
    out.from = j["from"].asString();
    out.to = j["to"].asString();
    out.battles = j["battles"].asInt();
    auto read = [](const Json& r) { return StyleStats::Record{r[size_t{0}].asNumber(), r[size_t{1}].asNumber()}; };
    for (int i = 0; i < kPlaystyles; i++) {
        const Json& style = j["styles"][playstyleId(static_cast<Playstyle>(i))];
        out.ladder[i] = style["ladder"].asNumber();
        out.strong[i] = style["strong"].asNumber();
        out.trend[i] = style["trend"].asNumber();
        out.wins[i] = read(style["wins"]);
        for (int k = 0; k < kPlaystyles; k++) out.against[i][k] = read(style["against"][playstyleId(static_cast<Playstyle>(k))]);
    }
    return out;
}

void saveStyles(const StyleStats& stats, const std::string& path) {
    std::ofstream out(path + ".new");      // then its real name, so that nobody ever reads half a file
    char text[128];
    auto record = [&](const StyleStats::Record& r) { std::snprintf(text, sizeof text, "[%.0f,%.4f]", r.battles, r.edge); return std::string(text); };
    out << "{\"from\":\"" << stats.from << "\",\"to\":\"" << stats.to << "\",\"battles\":" << stats.battles << ",\n\"styles\":{";
    for (int i = 0; i < kPlaystyles; i++) {
        std::snprintf(text, sizeof text, "\"ladder\":%.4f,\"strong\":%.4f,\"trend\":%.4f", stats.ladder[i], stats.strong[i], stats.trend[i]);
        out << (i ? ",\n\"" : "\n\"") << playstyleId(static_cast<Playstyle>(i)) << "\":{" << text;
        out << ",\"wins\":" << record(stats.wins[i]) << ",\n  \"against\":{";
        for (int k = 0; k < kPlaystyles; k++) out << (k ? "," : "") << "\"" << playstyleId(static_cast<Playstyle>(k)) << "\":" << record(stats.against[i][k]);
        out << "}}";
    }
    out << "\n}}\n";
    out.close();
    std::filesystem::rename(path + ".new", path);
}
