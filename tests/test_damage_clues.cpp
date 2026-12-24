// Checks what the bot concludes from damage. See docs/damage-clues.md.
//   test_damage_clues <repository folder>
#include <cmath>
#include <cstdio>
#include <fstream>

#include "battle_view.h"
#include "damage.h"
#include "teams.h"

static int failures = 0;
static void check(bool ok, const char* what) {
    if (ok) return;
    std::printf("FAILED: %s\n", what);
    failures++;
}

static FullSet set(const char* species, const char* item, const char* ability, const char* nature, std::vector<std::string> moves, std::array<int, 6> evs) {
    FullSet f;
    f.species = species;
    f.item = item;
    f.ability = ability;
    f.nature = nature;
    f.moves = std::move(moves);
    f.evs = evs;
    return f;
}

// A battle in which our only Pokemon is `ours`, up to and including turn 1.
static BattleView begin(const Dex& dex, const FullSet& ours, const std::string& ourName, const std::string& theirName) {
    BattleView view(dex);
    view.setOwnTeam({ours});
    view.setRequest(Json::parse(R"({"side":{"id":"p1","pokemon":[]}})"));
    const std::string hp = std::to_string(buildMon(dex, ours).maxhp);
    for (const std::string& line : {"|poke|p1|" + ourName + "|", "|poke|p2|" + theirName + "|", std::string("|start"),
                                    "|switch|p1a: " + ourName + "|" + ourName + "|" + hp + "/" + hp, "|switch|p2a: " + theirName + "|" + theirName + "|100/100", std::string("|turn|1")})
        view.handleLine(line);
    return view;
}

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".";
    const Dex dex(root + "/data/gen9");
    const SetPredictor sets(dex);
    Rng rng(5);

    // --- the true set explains every hit of a real battle, as the server told it ---
    std::ifstream in(root + "/tests/damage_battle.txt");
    std::vector<FullSet> ours, theirs;
    BattleView battle(dex);
    int hits = 0, explained = 0;
    for (std::string line; std::getline(in, line);) {
        if (line.rfind("@ours ", 0) == 0) { ours = loadTeam(root + "/" + line.substr(6)); battle.setOwnTeam(ours); continue; }
        if (line.rfind("@theirs ", 0) == 0) { theirs = loadTeam(root + "/" + line.substr(8)); continue; }
        if (line.rfind("|request|", 0) == 0) { battle.setRequest(Json::parse(line.substr(9))); continue; }
        battle.handleLine(line);
        if (line.rfind("|-damage|", 0) != 0 || line.find("[from]") != std::string::npos) continue;
        const SideView& side = battle.side(1);
        const SeenMon& mon = side.mons[static_cast<size_t>(side.active)];
        if (mon.clues.empty()) continue;
        for (FullSet real : theirs) {
            if (dex.species(dex.speciesIndex(real.species)).base != dex.species(dex.speciesIndex(mon.seen.species)).base) continue;
            hits++;
            const double chance = mon.clues.back().chance(dex, real);
            if (chance > 0.06) explained++;      // at least one of the 16 damage rolls matches exactly
            else std::printf("not explained: %s (%.3f)\n", line.c_str(), chance);
        }
    }
    std::printf("the true sets explain %d of %d hits\n", explained, hits);
    check(hits > 30 && explained == hits, "the true set explains every hit");

    // --- we hit them: a Kingambit that takes little damage has HP training ---
    const FullSet tusk = set("greattusk", "leftovers", "protosynthesis", "jolly", {"earthquake"}, {0, 252, 0, 0, 4, 252});
    auto averageHp = [&](const FullSet& real) {
        // What an Earthquake with a middle roll does to it, as the server would show it.
        State s;
        s.sides[0].mons[0] = buildMon(dex, tusk);
        s.sides[1].mons[0] = buildMon(dex, real);
        s.sides[0].active = s.sides[1].active = 0;
        const Mon& mon = s.sides[1].mon();
        const int left = mon.hp - calcDamage(dex, s, 0, dex.move(dex.moveIndex("earthquake"))).at(93);
        BattleView view = begin(dex, tusk, "Great Tusk", "Kingambit");
        view.handleLine("|move|p1a: Great Tusk|Earthquake|p2a: Kingambit");
        view.handleLine("|-supereffective|p2a: Kingambit");
        view.handleLine(left > 0 ? "|-damage|p2a: Kingambit|" + std::to_string((100 * left + mon.maxhp - 1) / mon.maxhp) + "/100" : "|-damage|p2a: Kingambit|0 fnt");
        check(view.side(1).mons[0].clues.size() == 1, "one hit, one clue");
        view.studyDamage(sets, rng);
        double hp = 0;
        for (const FullSet& guess : view.side(1).mons[0].likelySets) hp += buildMon(dex, guess).maxhp;
        return hp / static_cast<double>(std::max<size_t>(1, view.side(1).mons[0].likelySets.size()));
    };
    const double bulky = averageHp(set("kingambit", "leftovers", "supremeoverlord", "adamant", {"suckerpunch"}, {252, 252, 0, 0, 4, 0}));
    const double frail = averageHp(set("kingambit", "leftovers", "supremeoverlord", "adamant", {"suckerpunch"}, {0, 252, 0, 0, 4, 252}));
    std::printf("after one hit we guess %.0f HP for a bulky Kingambit and %.0f for a frail one\n", bulky, frail);
    check(bulky > frail + 15, "damage taken tells bulky from frail");

    // --- they hit us: too much damage means a Choice Band or similar ---
    const FullSet wall = set("dondozo", "leftovers", "unaware", "impish", {"wavecrash"}, {252, 0, 252, 0, 4, 0});
    auto bandShare = [&](const char* item) {
        State s;
        s.sides[0].mons[0] = buildMon(dex, wall);
        s.sides[1].mons[0] = buildMon(dex, set("dragonite", item, "multiscale", "adamant", {"extremespeed"}, {0, 252, 0, 0, 4, 252}));
        s.sides[0].active = s.sides[1].active = 0;
        const int max = s.sides[0].mon().maxhp, left = max - calcDamage(dex, s, 1, dex.move(dex.moveIndex("extremespeed"))).at(92);
        BattleView view = begin(dex, wall, "Dondozo", "Dragonite");
        view.handleLine("|move|p2a: Dragonite|Extreme Speed|p1a: Dondozo");
        view.handleLine("|-damage|p1a: Dondozo|" + std::to_string(left) + "/" + std::to_string(max));
        view.studyDamage(sets, rng);
        double share = 0;
        for (const FullSet& guess : view.side(1).mons[0].likelySets) share += guess.item == "choiceband";
        return share / static_cast<double>(std::max<size_t>(1, view.side(1).mons[0].likelySets.size()));
    };
    const double band = bandShare("choiceband"), boots = bandShare("heavydutyboots");
    std::printf("Choice Band in %.0f%% of the guesses after a strong hit, %.0f%% after a normal one\n", 100 * band, 100 * boots);
    check(band > 0.7 && boots < 0.05, "damage dealt shows a Choice Band");

    // --- damage that says nothing about an attack ---
    BattleView quiet = begin(dex, tusk, "Great Tusk", "Kingambit");
    for (const char* line : {"|move|p1a: Great Tusk|Earthquake|p2a: Kingambit", "|-miss|p1a: Great Tusk|p2a: Kingambit", "|-damage|p2a: Kingambit|94/100|[from] Leech Seed|[of] p1a: Great Tusk",
                             "|upkeep", "|turn|2", "|move|p1a: Great Tusk|Earthquake|p2a: Kingambit", "|-enditem|p2a: Kingambit|Shuca Berry|[weaken]", "|-damage|p2a: Kingambit|60/100"})
        quiet.handleLine(line);
    check(quiet.side(1).mons[0].clues.empty(), "Leech Seed and a berry's help are no clues");

    // --- an item that is lost later still counts for the hits before ---
    BattleView knocked = begin(dex, tusk, "Great Tusk", "Kingambit");
    for (const char* line : {"|move|p1a: Great Tusk|Earthquake|p2a: Kingambit", "|-damage|p2a: Kingambit|40/100", "|turn|2", "|move|p1a: Great Tusk|Knock Off|p2a: Kingambit",
                             "|-damage|p2a: Kingambit|30/100", "|-enditem|p2a: Kingambit|Assault Vest|[from] move: Knock Off|[of] p1a: Great Tusk"})
        knocked.handleLine(line);
    const auto& clues = knocked.side(1).mons[0].clues;
    check(clues.size() == 2 && clues[0].item == "assaultvest" && clues[1].item == "assaultvest", "earlier hits keep the item that was there");

    // --- "82%" means something else in Champions, which rounds down ---
    auto range = [&](const Dex& rules) {
        BattleView view = begin(rules, set("garchomp", "leftovers", "roughskin", "jolly", {"earthquake"}, {}), "Garchomp", "Kingambit");
        view.handleLine("|move|p1a: Garchomp|Earthquake|p2a: Kingambit");
        view.handleLine("|-damage|p2a: Kingambit|82/100");
        const DamageClue& clue = view.side(1).mons[0].clues.at(0);
        return std::pair{std::lround(100 * clue.least), std::lround(100 * clue.most)};
    };
    const Dex champions(root + "/data/champions", rules::find_rules("gen9championsou").value());
    check(range(dex) == std::pair{18L, 19L} && range(champions) == std::pair{17L, 18L}, "whole percents are read as the game rounds them");

    // --- Plates raise damage like the older items ---
    check(itemFromId("earthplate") == itemFromId("softsand") && itemFromId("earthplate") != Item::Other, "Earth Plate counts");

    if (!failures) std::puts("all checks passed");
    return failures != 0;
}
