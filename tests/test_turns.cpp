// Plays turns that were first played in the real Pokemon Showdown, and checks that our simulator
// ends up in the same position. scripts/make_turn_cases.js writes the turns.
//
//   test_turns <bot folder> <turns file>              the share of turns that agree, and must not drop
//   test_turns <bot folder> <turns file> --json       one line per turn that differs, for study
//
// It is built with OUBOT_FIXED_DICE, so nothing is left to chance (see include/state.h).
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <set>
#include <string>
#include <vector>

#include "true_position.h"

using Differences = std::vector<std::string>;

static Choice readChoice(const std::string& text) {
    if (text == "recharge") return Choice::pass();
    if (text == "struggle") return Choice::struggle();
    const int slot = text[text.find(' ') + 1] - '0';
    return text[0] == 's' ? Choice::switchTo(slot) : Choice::move(slot, text.find("tera") != std::string::npos);
}

static void compareChoices(const Simulator& sim, const State& s, const Json& options, Differences& out) {
    for (int side = 0; side < 2; side++) {
        std::set<std::string> theirs, ours;
        const Json& there = options[static_cast<size_t>(side)];
        for (const Json& c : there["choices"].items()) theirs.insert(c.asString());
        for (const Choice c : sim.legalChoices(s, side)) {
            if (c.gimmick()) continue;
            ours.insert(c.isSwitch() ? "switch " + std::to_string(c.slot()) : c.code == Choice::kStruggle ? "struggle" : c.isMove() ? "move " + std::to_string(c.slot()) : "recharge");
        }
        if (ours == theirs) continue;
        std::string text = "choices side " + std::to_string(side) + ":";
        for (const std::string& c : theirs) if (!ours.count(c)) text += " -" + c;    // we miss it
        for (const std::string& c : ours) if (!theirs.count(c)) text += " +" + c;    // we allow it wrongly
        out.push_back(text);
    }
}

static void compare(const Dex& dex, const State& got, const State& want, Differences& out) {
    auto note = [&](int side, const std::string& what, int mine, int theirs) {
        out.push_back(what + " side " + std::to_string(side) + ": " + std::to_string(mine) + " instead of " + std::to_string(theirs));
    };
    for (int side = 0; side < 2; side++) {
        const Side &a = got.sides[static_cast<size_t>(side)], &b = want.sides[static_cast<size_t>(side)];
        for (size_t i = 0; i < 6; i++) {
            const Mon &x = a.mons[i], &y = b.mons[i];
            if (y.species < 0) continue;   // a smaller team
            const std::string who = " of " + dex.species(y.species).id;
            if (x.hp != y.hp) note(side, (std::abs(x.hp - y.hp) <= 2 && x.hp && y.hp ? "hp slightly" : "hp") + who, x.hp, y.hp);
            if (!y.alive()) continue;
            if (x.status != y.status) note(side, "status" + who, int(x.status), int(y.status));
            else if (x.status != Status::None && x.statusTurns != y.statusTurns && x.status != Status::Freeze && x.status != Status::Paralysis && x.status != Status::Burn && x.status != Status::Poison) note(side, "statusTurns" + who, x.statusTurns, y.statusTurns);
            if (x.heldItem() != y.heldItem()) note(side, std::string("item ") + itemId(x.heldItem()) + "/" + itemId(y.heldItem()) + who, int(x.heldItem()), int(y.heldItem()));
            if (x.ability != y.ability) note(side, std::string("ability ") + abilityId(x.ability) + "/" + abilityId(y.ability) + who, int(x.ability), int(y.ability));
            if (x.types[0] != y.types[0] || x.types[1] != y.types[1]) note(side, "types" + who, int(x.types[0]), int(y.types[0]));
            if (x.terastallized != y.terastallized) note(side, "tera" + who, x.terastallized, y.terastallized);
            if (x.stellarUsed != y.stellarUsed) note(side, "stellarUsed" + who, static_cast<int>(x.stellarUsed), static_cast<int>(y.stellarUsed));
            if (x.stats != y.stats) note(side, "stats" + who, x.stats[0], y.stats[0]);
            if (x.stage != y.stage) note(side, "stage" + who, x.stage, y.stage);
            if (x.lastItem != y.lastItem) note(side, std::string("lastItem ") + itemId(x.lastItem) + "/" + itemId(y.lastItem) + who, int(x.lastItem), int(y.lastItem));
            if (x.timesHit != y.timesHit) note(side, "timesHit" + who, x.timesHit, y.timesHit);
            for (size_t k = 0; k < 4; k++) if (y.moves[k].id >= 0 && x.moves[k].pp != y.moves[k].pp) note(side, "pp " + dex.move(y.moves[k].id).id, x.moves[k].pp, y.moves[k].pp);
        }
        if (a.active != b.active || !b.mon().alive()) { if (a.active != b.active) note(side, "active", a.active, b.active); continue; }
        static const char* const names[kBoosts] = {"atk", "def", "spa", "spd", "spe", "acc", "eva"};
        for (size_t k = 0; k < kBoosts; k++) if (a.boosts[k] != b.boosts[k]) note(side, std::string("boost ") + names[k], a.boosts[k], b.boosts[k]);
        for (int v = 1; v < int(Vol::Count); v++) if (a.has(Vol(v)) != b.has(Vol(v))) note(side, "vol " + std::to_string(v), a.has(Vol(v)), b.has(Vol(v)));
        const std::vector<Field> mine = fieldsOf(a), theirs = fieldsOf(b);
        for (size_t k = 0; k < mine.size(); k++)
            if (mine[k].value != theirs[k].value && (mine[k].onlyWith == Vol::None || (a.has(mine[k].onlyWith) && b.has(mine[k].onlyWith)))) note(side, mine[k].name, mine[k].value, theirs[k].value);
        // Only two moves ask whether the last one failed.
        const bool asks = std::any_of(b.mon().moves.begin(), b.mon().moves.end(), [&](const MoveSlot& m) { return m.id >= 0 && (dex.move(m.id).special == Special::temperflare || dex.move(m.id).special == Special::stompingtantrum); });
        if (asks && a.lastMoveFailed != b.lastMoveFailed) note(side, "lastMoveFailed", a.lastMoveFailed, b.lastMoveFailed);
        if (a.cudTurns != b.cudTurns) note(side, "cudTurns", a.cudTurns, b.cudTurns);
        if (a.healingWish != b.healingWish) note(side, "healingWish", a.healingWish, b.healingWish);
    }
    if (got.weather != want.weather) note(2, "weather", int(got.weather), int(want.weather));
    if (got.weatherTurns != want.weatherTurns) note(2, "weatherTurns", got.weatherTurns, want.weatherTurns);
    if (got.terrain != want.terrain) note(2, "terrain", int(got.terrain), int(want.terrain));
    if (got.terrainTurns != want.terrainTurns) note(2, "terrainTurns", got.terrainTurns, want.terrainTurns);
    if (got.gravity != want.gravity) note(2, "gravity", got.gravity, want.gravity);
    if (got.magicRoom != want.magicRoom) note(2, "magicRoom", got.magicRoom, want.magicRoom);
    if (got.trickRoom != want.trickRoom) note(2, "trickRoom", got.trickRoom, want.trickRoom);
}

static Differences play(const Dex& dex, const Simulator& sim, const Json& turn) {
    Differences out;
    std::set<std::string> unknown, unknownAfter;
    State s = readState(dex, turn["before"], turn["sets"], unknown);
    if (!unknown.empty()) return {"skipped: " + *unknown.begin()};
    const State want = readState(dex, turn["after"], turn["sets"], unknownAfter);
    for (const std::string& x : unknownAfter) out.push_back("no such thing here: " + x);
    compareChoices(sim, s, turn["options"], out);

    const std::string& way = turn["way"].asString();
    Rng::way = way == "wild" ? Rng::Way::Wild : way == "quiet" ? Rng::Way::Quiet : Rng::Way::Unlucky;
    Rng rng(1);
    sim.step(s, readChoice(turn["choices"][size_t{0}].asString()), readChoice(turn["choices"][size_t{1}].asString()), rng);
    for (const Json& pick : turn["replacements"].items()) {
        Choice c[2];
        for (size_t side = 0; side < 2; side++) {
            const int slot = pick[side].asInt(-1);
            if ((slot >= 0) != s.sides[side].needSwitch) { out.push_back("replacement side " + std::to_string(side) + (slot >= 0 ? ": we did not ask" : ": we asked")); return out; }
            c[side] = slot >= 0 ? Choice::switchTo(slot) : Choice::pass();
        }
        sim.step(s, c[0], c[1], rng);
    }
    if (turn["ended"].asBool() && s.over()) return out;
    for (size_t side = 0; side < 2; side++) if (s.sides[side].needSwitch) { out.push_back("replacement side " + std::to_string(side) + ": we asked"); return out; }
    compare(dex, s, want, out);
    return out;
}

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".";
    const std::string path = argc > 2 ? argv[2] : root + "/tests/turns.jsonl";
    const bool json = argc > 3 && !std::strcmp(argv[3], "--json");
    const double needed = argc > 3 && !json ? std::atof(argv[3]) : 0;
    const Dex dex(root + "/data/gen9");
    const Simulator sim(dex);
    std::ifstream in(path);
    if (!in) { std::printf("cannot open %s\n", path.c_str()); return 1; }
    int turns = 0, same = 0, skipped = 0, number = 0;
    for (std::string line; std::getline(in, line); number++) {
        const Differences d = play(dex, sim, Json::parse(line));
        if (d.size() == 1 && d[0].rfind("skipped", 0) == 0) { skipped++; if (json) std::printf("%d\t%s\n", number, d[0].c_str()); continue; }
        turns++;
        same += d.empty();
        if (json && !d.empty()) {
            std::printf("%d", number);
            for (const std::string& x : d) std::printf("\t%s", x.c_str());
            std::printf("\n");
        }
    }
    const double share = turns ? 100.0 * same / turns : 0;
    std::fprintf(json ? stderr : stdout, "%d of %d turns end exactly as in Showdown (%.2f%%), %d skipped\n", same, turns, share, skipped);
    return turns && share >= needed ? 0 : 1;
}
