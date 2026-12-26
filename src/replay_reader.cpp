#include "replay_reader.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>

namespace {

struct Action {
    bool known = false;
    bool gimmick = false;       // Terastallized before the move
    std::string move;           // empty for a switch
    int target = -1;            // whom it switched to
};

// Everything both players revealed during the whole battle.
struct Facts {
    std::array<std::vector<Evidence>, 2> sets;          // by Pokemon, in team preview order
    std::vector<std::array<Action, 2>> actions;         // by turn; turn 1 is actions[1]
};

bool startsWith(const std::string& s, const char* prefix) { return s.rfind(prefix, 0) == 0; }
bool has(const std::string& line, const char* text) { return line.find(text) != std::string::npos; }

Facts collect(const Dex& dex, const std::vector<std::string>& lines) {
    Facts facts;
    BattleView view(dex);
    std::array<std::vector<bool>, 2> itemMoved;         // Trick or Knock Off: later items weren't its own
    std::array<std::vector<bool>, 2> movedBefore;       // the same, before the latest move
    std::array<bool, 2> waiting{}, gimmick{};
    facts.actions.emplace_back();
    for (const std::string& line : lines) {
        const auto p = splitString(line, '|');
        const std::string cmd = p.size() > 1 ? p[1] : "";
        const bool named = p.size() > 2 && p[2].size() > 2 && p[2][0] == 'p' && (p[2][1] == '1' || p[2][1] == '2');
        const int s = named ? p[2][1] - '1' : 0;
        std::array<int, 2> before{view.side(0).active, view.side(1).active};
        view.handleLine(line);

        for (int k = 0; k < 2; k++) {
            const auto& mons = view.side(k).mons;
            facts.sets[k].resize(std::max(facts.sets[k].size(), mons.size()));
            itemMoved[k].resize(facts.sets[k].size());
            movedBefore[k].resize(facts.sets[k].size());
        }
        if (cmd == "turn") {
            facts.actions.resize(static_cast<size_t>(view.turn()) + 1);
            waiting = {true, true};
            gimmick = {};
            continue;
        }
        if (!named) continue;
        if (cmd == "move") movedBefore = itemMoved;

        // The item it brought: the first one we saw, unless it came from the opponent.
        const int active = view.side(s).active;
        if (active >= 0) {
            Evidence& own = facts.sets[s][active];
            const bool traded = cmd == "-item" && has(line, "[from] move:");
            const int other = view.side(1 - s).active;
            // After Trick, what one of them holds is what the other one brought.
            if (traded && !has(line, "Thief") && !has(line, "Covet") && other >= 0 && !movedBefore[1 - s][other] && facts.sets[1 - s][other].item.empty()) facts.sets[1 - s][other].item = toId(p[3]);
            if (cmd == "-enditem" && own.item.empty() && !itemMoved[s][active] && p.size() > 3) own.item = toId(p[3]);
            if (traded || cmd == "-enditem") itemMoved[s][active] = true;
        }
        for (int k = 0; k < 2; k++)
            for (size_t i = 0; i < view.side(k).mons.size(); i++) {
                const Evidence& seen = view.side(k).mons[i].seen;
                if (facts.sets[k][i].item.empty() && !itemMoved[k][i] && !seen.itemGone) facts.sets[k][i].item = seen.item;
            }

        // What the player chose. Being dragged out, fainting or being unable to move hides it.
        if (cmd == "-terastallize" || cmd == "-mega") gimmick[s] = true;
        if (cmd == "faint" || cmd == "drag" || cmd == "cant") waiting[s] = false;
        if (cmd == "upkeep") waiting = {};
        if (!waiting[s] || (cmd != "move" && cmd != "switch")) continue;
        waiting[s] = false;
        Action& action = facts.actions.back()[s];
        if (cmd == "move") {
            if (p.size() < 4 || has(line, "|[from]")) continue;
            action = {true, gimmick[s], toId(p[3]), -1};
        } else if (before[s] != active) {
            action = {true, false, "", active};
        }
    }
    for (int k = 0; k < 2; k++)
        for (size_t i = 0; i < view.side(k).mons.size(); i++) {
            const Evidence& seen = view.side(k).mons[i].seen;
            Evidence& out = facts.sets[k][i];
            out.moves = seen.moves;
            if (out.moves.size() > 4) out.moves.resize(4);
            out.ability = seen.ability;
            out.tera = seen.tera;
            if (!itemMoved[k][i]) { out.notChoice = seen.notChoice; out.notBoots = seen.notBoots; out.notVest = seen.notVest; }
        }
    return facts;
}

}  // namespace

Replay readReplay(const Dex& dex, const SetPredictor& sets, const std::string& jsonLine, Rng& rng, int worldsPerPlayer) {
    const Json j = Json::parse(jsonLine);
    Replay out = readReplay(dex, sets, splitString(j["log"].asString(), '\n'), rng, worldsPerPlayer);
    out.id = j["id"].asString();
    out.time = static_cast<long>(j["uploadtime"].asNumber());
    return out;
}

Replay readReplay(const Dex& dex, const SetPredictor& sets, const std::vector<std::string>& lines, Rng& rng, int worldsPerPlayer) {
    Replay out;
    std::string winner;
    bool disguises = false;
    int pokemon = 0;
    for (const std::string& line : lines) {
        if (startsWith(line, "|player|")) {
            const auto p = splitString(line, '|');
            const int s = p[2] == "p2" ? 1 : 0;
            if (p.size() > 3 && !p[3].empty() && out.players[s].empty()) {
                out.players[s] = p[3];
                if (p.size() > 5) out.ratings[s] = std::atoi(p[5].c_str());
            }
        } else if (startsWith(line, "|win|")) winner = line.substr(5);
        else if (startsWith(line, "|poke|")) { pokemon++; disguises |= has(line, "Zoroark") || has(line, "Zorua"); }
    }
    if (winner.empty() || disguises || pokemon != 12) return out;
    if (toId(winner) != toId(out.players[0]) && toId(winner) != toId(out.players[1])) return out;
    out.result = toId(winner) == toId(out.players[0]) ? 1 : 0;

    const Facts facts = collect(dex, lines);
    BattleView view(dex);
    for (const std::string& line : lines) {
        view.handleLine(line);
        if (!startsWith(line, "|turn|")) continue;
        if (view.side(0).mons.size() != 6 || view.side(1).mons.size() != 6) { out.turns.clear(); return out; }
        ReplayTurn t;
        t.turn = view.turn();
        auto whole = [&](int side, size_t i) {   // everything the battle ever showed about this set
            const Evidence& now = view.side(side).mons[i].seen;
            Evidence e = facts.sets[side][i];
            e.species = now.species;
            e.itemGone = now.itemGone;
            if (now.itemGone || !now.item.empty()) e.item = now.item;
            return e;
        };
        t.state = view.sampleWatched(sets, rng, whole);
        if (t.state.sides[0].active < 0 || t.state.sides[1].active < 0) continue;
        for (int s = 0; s < 2; s++) {
            const Action& action = facts.actions[static_cast<size_t>(t.turn)][s];
            if (!action.known) continue;
            if (action.move.empty()) { t.known[s] = true; t.chosen[s] = Choice::switchTo(action.target); continue; }
            const Mon& mon = t.state.sides[s].mon();
            for (int m = 0; m < 4; m++)
                if (mon.moves[m].id >= 0 && dex.move(mon.moves[m].id).id == action.move) { t.known[s] = true; t.chosen[s] = Choice::move(m, action.gimmick); }
        }
        for (int s = 0; s < 2; s++)
            for (int w = 0; w < worldsPerPlayer; w++) {
                State world = view.sampleWatched(sets, rng, [&](int side, size_t i) { return side == s ? whole(side, i) : view.side(side).mons[i].seen; });
                world.sides[s] = t.state.sides[s];      // their own team is the same in every world
                if (s == 1) std::swap(world.sides[0], world.sides[1]);
                t.eyes[s].push_back(world);
            }
        out.turns.push_back(std::move(t));
    }
    for (int s = 0; s < 2; s++) out.plays[s] = view.playOf(s);
    return out;
}

ReplayTeams readTeams(const Dex& dex, const std::string& jsonLine) {
    ReplayTeams out;
    const Json j = Json::parse(jsonLine);
    const auto lines = splitString(j["log"].asString(), '\n');
    int pokemon = 0;
    for (const std::string& line : lines) {
        if (startsWith(line, "|player|")) {
            const auto p = splitString(line, '|');
            const int s = p[2] == "p2" ? 1 : 0;
            if (p.size() > 3 && !p[3].empty() && out.players[s].empty()) {
                out.players[s] = toId(p[3]);
                if (p.size() > 5) out.ratings[s] = std::atoi(p[5].c_str());
            }
        } else if (startsWith(line, "|poke|")) {
            pokemon++;
            if (has(line, "Zoroark") || has(line, "Zorua")) return out;
        }
    }
    if (pokemon != 12) return out;
    out.time = static_cast<long>(j["uploadtime"].asNumber());
    Facts facts = collect(dex, lines);
    BattleView view(dex);
    for (const std::string& line : lines) view.handleLine(line);
    for (int s = 0; s < 2; s++) {
        if (view.side(s).mons.size() != 6) { out.teams = {}; return out; }
        for (size_t i = 0; i < 6; i++) facts.sets[s][i].species = view.side(s).mons[i].seen.species;
        out.teams[s] = std::move(facts.sets[s]);
    }
    return out;
}

std::vector<std::string> loadReplayLines(const std::string& folder) {
    std::vector<std::pair<long, std::string>> found;
    std::error_code ignored;
    for (const auto& entry : std::filesystem::directory_iterator(folder, ignored)) {
        if (entry.path().extension() != ".jsonl") continue;
        std::ifstream in(entry.path());
        for (std::string line; std::getline(in, line);) {
            // {"id":"...","uploadtime":1798102528,... The last line may be cut off by a stop.
            const size_t at = line.find("\"uploadtime\":");
            if (at != std::string::npos && line.back() == '}') found.push_back({std::atol(line.c_str() + at + 13), line});
        }
    }
    std::sort(found.begin(), found.end());
    std::vector<std::string> out;
    for (auto& [time, line] : found) out.push_back(std::move(line));
    return out;
}
