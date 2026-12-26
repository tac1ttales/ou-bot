// Compares our damage formula with known answers: from Smogon's calculator for
// gen 9 OU, and from Showdown's own simulator for Champions OU.
//   test_damage <repository folder> [gen9ou | gen9championsou]
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>

#include "damage.h"

static std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::stringstream in(s);
    for (std::string part; std::getline(in, part, sep);) out.push_back(part);
    return out;
}
static std::array<int, 6> six(const std::string& s) {
    std::array<int, 6> out{};
    auto parts = split(s, '/');
    for (size_t i = 0; i < 6 && i < parts.size(); i++) out[i] = std::stoi(parts[i]);
    return out;
}

static void readSide(const Dex& dex, const std::string& text, Side& side) {
    std::stringstream in(text);
    std::string species, item, ability, tera, status, hp, nature, evs, ivs, boosts;
    in >> species >> item >> ability >> tera >> status >> hp >> nature >> evs >> ivs >> boosts;
    Mon& m = side.mons[0];
    m.species = static_cast<int16_t>(dex.speciesIndex(species));
    const SpeciesData& sp = dex.species(m.species);
    const auto ev = six(evs), iv = six(ivs);
    std::array<int, 6> stats{};
    for (int i = 0; i < 6; i++) stats[i] = dex.rules().stat(static_cast<rules::Stat>(i), sp.stats[i], ev[i], dex.nature(nature), iv[i]);
    m.maxhp = static_cast<int16_t>(stats[0]);
    m.hp = static_cast<int16_t>(std::stoi(hp));
    for (int i = 0; i < 5; i++) m.stats[i] = static_cast<int16_t>(stats[i + 1]);
    m.types[0] = sp.types[0];
    m.types[1] = sp.types[1];
    m.weight = static_cast<uint16_t>(sp.weight * 10 + 0.5);
    m.canEvolve = sp.nfe;
    m.item = item == "-" ? Item::None : itemFromId(item);
    m.ability = abilityFromId(ability);
    if (const ItemData* it = item == "-" ? nullptr : dex.item(item))
        for (const std::string& u : it->users) m.itemLocked |= u == species || u == sp.base;
    if (tera != "-") { m.terastallized = true; m.teraType = typeFromName(tera); }
    if (status != "-") m.status = statusFromId(status);
    auto b = split(boosts, '/');
    for (int i = 0; i < 5; i++) side.boosts[i] = static_cast<int8_t>(std::stoi(b[i]));
    side.active = 0;
}

int main(int argc, char** argv) {
    std::string root = argc > 1 ? argv[1] : ".";
    const rules::Rules ruleset = rules::find_rules(argc > 2 ? argv[2] : "gen9ou").value();
    Dex dex(root + "/data/" + std::string(ruleset.mod), ruleset);
    std::ifstream in(root + (ruleset.mod == "champions" ? "/tests/champions_damage_cases.txt" : "/tests/damage_cases.txt"));
    int total = 0, wrong = 0;
    std::map<std::string, int> byMove;
    for (std::string text; std::getline(in, text);) {
        std::vector<std::string> f;
        for (size_t start = 0; start <= text.size();) {
            size_t end = std::min(text.find(" | ", start), text.size());
            f.push_back(text.substr(start, end - start));
            start = end + 3;
        }
        State s;
        readSide(dex, f[0], s.sides[0]);
        readSide(dex, f[1], s.sides[1]);
        const MoveData& move = dex.move(dex.moveIndex(f[2]));
        const std::map<std::string, Weather> w = {{"-", Weather::None}, {"Sun", Weather::Sun}, {"Rain", Weather::Rain}, {"Sand", Weather::Sand}, {"Snow", Weather::Snow}};
        const std::map<std::string, Terrain> t = {{"-", Terrain::None}, {"Electric", Terrain::Electric}, {"Grassy", Terrain::Grassy}, {"Psychic", Terrain::Psychic}, {"Misty", Terrain::Misty}};
        s.weather = w.at(f[4]);
        s.terrain = t.at(f[5]);
        s.sides[1].reflect = static_cast<uint8_t>(std::stoi(f[6]));
        s.sides[1].lightScreen = static_cast<uint8_t>(std::stoi(f[7]));
        s.sides[1].turnsActive = 1;      // the calculator leaves out Stakeout, which only counts right after a switch
        // Psychic Terrain blocking priority is the simulator's job, not the damage formula's.
        if (s.terrain == Terrain::Psychic && move.priority > 0) continue;
        HitContext ctx;
        ctx.crit = f[3] == "1" || move.willCrit;
        DamageResult r = calcDamage(dex, s, 0, move, ctx);
        int lo = std::stoi(f[8]), hi = std::stoi(f[9]);
        total++;
        if (r.at(85) != lo || r.at(100) != hi) {
            wrong++;
            byMove[f[2]]++;
            if (wrong <= 40) std::printf("MISMATCH ours %d-%d, expected %d-%d\n  %s\n", r.at(85), r.at(100), lo, hi, text.c_str());
        }
    }
    std::printf("%d of %d damage cases match\n", total - wrong, total);
    for (auto& [m, n] : byMove) std::printf("  %s: %d\n", m.c_str(), n);
    return total > 0 && wrong == 0 ? 0 : 1;
}
