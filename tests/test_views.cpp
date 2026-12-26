// Lets the bot read battles that were played in the real Pokemon Showdown, and checks before every
// decision that it understood the messages: boosts, conditions, how long they last, hazards, status,
// PP and items. scripts/make_turn_cases.js --views writes the battles, with the true position.
//
//   test_views <bot folder> <battles file> <needed percentage>
//   test_views <bot folder> <battles file> --json       every mistake, with the place
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>

#include "battle_view.h"
#include "true_position.h"

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".";
    const std::string path = argc > 2 ? argv[2] : root + "/tests/views.jsonl";
    const bool json = argc > 3 && !std::strcmp(argv[3], "--json");
    const double needed = argc > 3 && !json ? std::atof(argv[3]) : 0;
    const Dex dex(root + "/data/gen9");
    const SetPredictor sets(dex);
    std::ifstream in(path);
    if (!in) { std::printf("cannot open %s\n", path.c_str()); return 1; }
    int decisions = 0, right = 0, battle = 0;
    for (std::string line; std::getline(in, line); battle++) {
        const Json game = Json::parse(line);
        BattleView view(dex);
        std::vector<FullSet> team;
        for (const Json& j : game["sets"][size_t{0}].items()) {
            FullSet set;
            set.species = toId(j["species"].asString());
            set.item = j["item"].asString();
            set.ability = j["ability"].asString();
            set.nature = j["nature"].asString();
            set.tera = typeFromName(j["tera"].asString());
            for (size_t k = 0; k < 6; k++) { set.evs[k] = j["evs"][k].asInt(); set.ivs[k] = j["ivs"][k].asInt(31); }
            for (const Json& move : j["moves"].items()) set.moves.push_back(move.asString());
            team.push_back(set);
        }
        view.setOwnTeam(team);
        Rng rng(static_cast<uint64_t>(battle) + 1);
        int step = -1;
        std::string lastMistakes;
        for (const Json& at : game["steps"].items()) {
            step++;
            for (const Json& text : at["lines"].items()) view.handleLine(text.asString());
            view.setRequest(at["request"]);
            if (at["state"].isNull() || at["request"]["wait"].asBool()) continue;
            std::set<std::string> unknown;
            const State want = readState(dex, at["state"], game["sets"], unknown);
            const State got = view.sampleWorld(sets, rng);
            const bool midTurn = at["request"]["forceSwitch"].isArray();
            std::string mistakes;
            // Light Clay and similar items make things last three turns longer. Nobody can know that before the usual end.
            auto lasts = [](int mine, int theirs) { return mine == theirs || (mine && theirs == mine + 3); };
            auto note = [&](int side, const std::string& what, int mine, int theirs) {
                mistakes += "\t" + what + (side < 2 ? " side " + std::to_string(side) : "") + ": " + std::to_string(mine) + " instead of " + std::to_string(theirs);
            };
            for (int side = 0; side < 2; side++) {
                const Side &a = got.sides[side], &b = want.sides[side];
                if (a.active < 0 || b.active < 0) { note(side, "active", a.active, b.active); continue; }
                auto base = [&](const Mon& m) { return dex.species(m.species).base; };
                for (const Mon& y : b.mons) {
                    if (y.species < 0) continue;   // a smaller team
                    const Mon* x = nullptr;
                    for (const Mon& m : a.mons) if (m.species >= 0 && base(m) == base(y)) x = &m;
                    const std::string who = " of " + dex.species(y.species).id;
                    if (!x) { note(side, "missing" + who, 0, 1); continue; }
                    if (x->alive() != y.alive()) note(side, "alive" + who, x->alive(), y.alive());
                    if (!y.alive()) continue;
                    if (side == 0 ? x->hp != y.hp : std::abs(100.0 * x->hp / x->maxhp - 100.0 * y.hp / y.maxhp) > 1.6 && !(side == 1 && x->ability != y.ability && (x->ability == Ability::regenerator || y.ability == Ability::regenerator))) note(side, "hp" + who, x->hp, y.hp);
                    if (x->status != y.status) note(side, "status" + who, int(x->status), int(y.status));
                    else if ((x->status == Status::Toxic || x->status == Status::Sleep) && x->statusTurns != y.statusTurns) note(side, "statusTurns" + who, x->statusTurns, y.statusTurns);
                    if (x->status == Status::Sleep && x->resting != y.resting) note(side, "resting" + who, x->resting, y.resting);
                    if (!y.terastallized && (x->types[0] != y.types[0] || x->types[1] != y.types[1])) note(side, "types" + who, int(x->types[0]), int(y.types[0]));
                    if (x->terastallized != y.terastallized) note(side, "tera" + who, x->terastallized, y.terastallized);
                    if (x->stellarUsed != y.stellarUsed) note(side, "stellarUsed" + who, static_cast<int>(x->stellarUsed), static_cast<int>(y.stellarUsed));
                    if (x->timesHit != y.timesHit) note(side, "timesHit" + who, x->timesHit, y.timesHit);
                    // What it can do is a guess until it shows it.
                    const bool unsure = side == 1 && x->ability != y.ability;
                    if (x->stage != y.stage && !unsure) note(side, "stage" + who, x->stage, y.stage);
                    if (x->gender != y.gender && x->gender) note(side, "gender" + who, x->gender, y.gender);
                    if (x->lastItem != y.lastItem) note(side, std::string("lastItem ") + itemId(x->lastItem) + "/" + itemId(y.lastItem) + who, int(x->lastItem), int(y.lastItem));
                    if (dex.species(x->species).id != dex.species(y.species).id && base(y) != "minior") note(side, "forme of " + dex.species(x->species).id + who, x->species, y.species);
                    if (side == 0) for (size_t k = 0; k < 5; k++) if (x->stats[k] != y.stats[k]) note(side, "stat" + who, x->stats[k], y.stats[k]);
                    const SeenMon* seen = nullptr;
                    for (const SeenMon& m : view.side(side).mons) if (const int i = dex.speciesIndex(m.seen.species); i >= 0 && dex.species(i).base == base(y)) seen = &m;
                    if (side == 0 || (seen && (!seen->seen.item.empty() || seen->seen.itemGone)))
                        if (x->heldItem() != y.heldItem()) note(side, std::string("item ") + itemId(x->heldItem()) + "/" + itemId(y.heldItem()) + who, int(x->heldItem()), int(y.heldItem()));
                    if (side == 0 || (seen && !seen->seen.ability.empty()))
                        if (x->ability != y.ability) note(side, std::string("ability ") + abilityId(x->ability) + "/" + abilityId(y.ability) + who, int(x->ability), int(y.ability));
                    for (const MoveSlot& m : x->moves)
                        for (const MoveSlot& n : y.moves)
                            if (m.id >= 0 && m.id == n.id && std::max<int>(1, m.pp) != std::max<int>(1, n.pp)) note(side, "pp " + dex.move(m.id).id, m.pp, n.pp);
                }
                if (!b.mon().alive()) continue;
                if (a.mon().species < 0 || base(a.mon()) != base(b.mon())) { note(side, "active", a.active, b.active); continue; }
                static const char* const names[kBoosts] = {"atk", "def", "spa", "spd", "spe", "acc", "eva"};
                for (int k = 0; k < kBoosts; k++) if (a.boosts[k] != b.boosts[k]) note(side, std::string("boost ") + names[k], a.boosts[k], b.boosts[k]);
                for (int v = 1; v < int(Vol::Count); v++) if (a.has(Vol(v)) != b.has(Vol(v)) && !(Vol(v) == Vol::Unburden && side == 1 && a.mon().ability != b.mon().ability)) note(side, "vol " + std::to_string(v), a.has(Vol(v)), b.has(Vol(v)));
                const std::vector<Field> mine = fieldsOf(a), theirs = fieldsOf(b);
                for (size_t k = 0; k < mine.size(); k++) {
                    const std::string name = mine[k].name;
                    if (name == "active" || name == "choiceLock" || name == "subHp" || name == "confusionTurns" || name == "lockedTurns") continue;
                    if ((name == "reflect" || name == "lightScreen" || name == "auroraVeil") && lasts(mine[k].value, theirs[k].value)) continue;
                    if (name == "trapTurns" && std::abs(mine[k].value - theirs[k].value) <= 1) continue;   // four or five turns, by chance
                    if (name == "lastMove" || name == "encoreMove" || name == "disabledMove") {
                        auto id = [&](const Mon& m, int slot) { return slot < 0 || m.moves[slot].id < 0 ? -1 : int(m.moves[slot].id); };
                        if ((mine[k].onlyWith == Vol::None || (a.has(mine[k].onlyWith) && b.has(mine[k].onlyWith))) && id(a.mon(), mine[k].value) != id(b.mon(), theirs[k].value)) note(side, name, id(a.mon(), mine[k].value), id(b.mon(), theirs[k].value));
                        continue;
                    }
                    if (mine[k].value != theirs[k].value && (mine[k].onlyWith == Vol::None || (a.has(mine[k].onlyWith) && b.has(mine[k].onlyWith)))) note(side, name, mine[k].value, theirs[k].value);
                }
                if (a.wishTurns && b.wishTurns && side == 0 && a.wishHp != b.wishHp) note(side, "wishHp", a.wishHp, b.wishHp);
                if (a.healingWish != b.healingWish) note(side, "healingWish", a.healingWish, b.healingWish);
                if (a.fallen != b.fallen && b.mon().ability == Ability::supremeoverlord) note(side, "fallen", a.fallen, b.fallen);
            }
            if (got.weather != want.weather) note(2, "weather", int(got.weather), int(want.weather));
            else if (!lasts(got.weatherTurns, want.weatherTurns)) note(2, "weatherTurns", got.weatherTurns, want.weatherTurns);
            if (got.terrain != want.terrain) note(2, "terrain", int(got.terrain), int(want.terrain));
            else if (!lasts(got.terrainTurns, want.terrainTurns)) note(2, "terrainTurns", got.terrainTurns, want.terrainTurns);
            if (got.gravity != want.gravity) note(2, "gravity", got.gravity, want.gravity);
            if (got.magicRoom != want.magicRoom) note(2, "magicRoom", got.magicRoom, want.magicRoom);
            if (isGrounded(got, 0) != isGrounded(want, 0) && got.sides[0].mon().alive() && want.sides[0].mon().alive()) note(0, "grounded", isGrounded(got, 0), isGrounded(want, 0));
            if (got.trickRoom != want.trickRoom) note(2, "trickRoom", got.trickRoom, want.trickRoom);
            decisions++;
            right += mistakes.empty();
            // The same mistake at the next decision is not news.
            if (json && !mistakes.empty() && mistakes != lastMistakes) std::printf("%d %d%s%s\n", battle, step, midTurn ? " mid" : "", mistakes.c_str());
            lastMistakes = mistakes;
        }
    }
    const double share = decisions ? 100.0 * right / decisions : 0;
    std::fprintf(json ? stderr : stdout, "%d of %d positions read exactly right (%.2f%%)\n", right, decisions, share);
    return decisions && share >= needed ? 0 : 1;
}
