// Checks the rules for teams that fit together, with small teams made for each rule.
#include <algorithm>
#include <cstdio>
#include <filesystem>

#include "meta.h"
#include "synergy.h"
#include "team_pool.h"
#include "teambuilder.h"
#include "teams.h"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAILED line %d: %s\n", __LINE__, #cond); failures++; } } while (0)

static FullSet mon(const char* species, const char* ability, const char* item, std::vector<std::string> moves, std::array<int, 6> evs = {0, 252, 0, 252, 0, 252}) {
    FullSet s;
    s.species = species;
    s.ability = ability;
    s.item = item;
    s.moves = std::move(moves);
    s.evs = evs;
    return s;
}

int main(int argc, char** argv) {
    if (argc > 1) std::filesystem::current_path(argv[1]);
    const Dex dex("data/gen9");
    const auto complains = [&](const Team& team, const std::string& about) {
        const std::vector<std::string> found = mismatches(dex, team);
        return std::any_of(found.begin(), found.end(), [&](const std::string& text) { return text.find(about) != std::string::npos; });
    };
    const FullSet pelipper = mon("pelipper", "drizzle", "damprock", {"hurricane", "uturn", "weatherball", "roost"}, {252, 0, 252, 0, 0, 0});
    const FullSet treads = mon("irontreads", "quarkdrive", "airballoon", {"stealthrock", "earthquake", "icespinner", "rapidspin"});
    const FullSet bolt = mon("ragingbolt", "protosynthesis", "boosterenergy", {"calmmind", "thunderclap", "dragonpulse", "thunderbolt"});
    const FullSet zapdos = mon("zapdos", "static", "choicespecs", {"hurricane", "heatwave", "voltswitch", "thunderbolt"});
    const FullSet zamazenta = mon("zamazenta", "dauntlessshield", "leftovers", {"irondefense", "bodypress", "crunch", "stoneedge"});
    const FullSet scizor = mon("scizor", "technician", "choiceband", {"bulletpunch", "uturn", "knockoff", "closecombat"});
    const FullSet barraskewda = mon("barraskewda", "swiftswim", "choiceband", {"liquidation", "closecombat", "aquajet", "flipturn"});
    const FullSet ogerpon = mon("ogerponwellspring", "waterabsorb", "wellspringmask", {"ivycudgel", "powerwhip", "uturn", "knockoff"});

    // The team that started this: Pelipper brings rain for nobody.
    CHECK(complains({pelipper, treads, bolt, zapdos, zamazenta, scizor}, "brings rain"));
    // With two partners that attack with Water, it is a rain team.
    CHECK(mismatches(dex, {pelipper, treads, bolt, zapdos, barraskewda, ogerpon}).empty());
    // Swift Swim needs somebody who brings rain.
    CHECK(complains({treads, bolt, zapdos, zamazenta, scizor, barraskewda}, "needs rain"));

    // Entry hazards: somebody sets them, and somebody removes them when a teammate fears Stealth Rock.
    FullSet noRocks = treads, noSpin = treads;
    noRocks.moves[0] = "earthpower";
    noSpin.moves[3] = "voltswitch";
    CHECK(complains({noRocks, bolt, zapdos, zamazenta, scizor, ogerpon}, "nobody sets entry hazards"));
    CHECK(complains({noSpin, bolt, zapdos, zamazenta, scizor, ogerpon}, "fears Stealth Rock"));
    CHECK(mismatches(dex, {treads, bolt, zapdos, zamazenta, scizor, ogerpon}).empty());

    // Trick Room on a fast team, and Aurora Veil without snow.
    FullSet room = zamazenta, veil = zapdos;
    room.moves[3] = "trickroom";
    veil.moves[3] = "auroraveil";
    CHECK(complains({treads, bolt, zapdos, room, scizor, ogerpon}, "Trick Room"));
    CHECK(complains({treads, bolt, veil, zamazenta, scizor, ogerpon}, "needs snow"));

    // What the bot plays and what it builds.
    for (const PoolTeam& t : loadPool("teams/pool/gen9ou")) {
        for (const std::string& problem : mismatches(dex, t.sets)) { std::printf("%s: %s\n", t.name.c_str(), problem.c_str()); failures++; }
        for (const Team& v : t.variants) CHECK(mismatches(dex, v).empty());
    }
    const Simulator sim(dex);
    const Meta meta(dex, "data/meta/gen9ou");
    const TeamBuilder builder(sim, meta, 4);
    Rng rng(1);
    for (const Style style : {Style::Strong, Style::Wacky}) {
        const std::vector<BuiltTeam> teams = builder.build(style, 16, 1);
        CHECK(teams.size() >= 10);
        for (const BuiltTeam& t : teams) {
            CHECK(mismatches(dex, builder.sets(t)).empty());
            CHECK(builder.mismatches(builder.change(t.members, {}, rng)).empty());
        }
    }
    // Mega Evolution, in Champions: what counts is the Mega's ability, types and speed.
    const Dex champions("data/champions", rules::kChampionsOU);
    const auto megaRole = [&](const char* species, const char* item, const char* ability, std::vector<std::string> moves) {
        FullSet set;
        set.species = species; set.item = item; set.ability = ability; set.moves = std::move(moves); set.nature = "modest"; set.level = 50;
        set.evs = {2, 0, 0, 32, 0, 32};
        return roleOf(champions, set);
    };
    const TeamRole charizard = megaRole("charizard", "charizarditey", "blaze", {"weatherball", "solarbeam", "roost", "dragonpulse"});
    CHECK(charizard.weather == Weather::Sun && charizard.megaWeather && charizard.inWeather[0] == 2);
    const TeamRole meganium = megaRole("meganium", "meganiumite", "overgrow", {"solarbeam", "weatherball", "synthesis", "dazzlinggleam"});
    CHECK(!meganium.needsWeather[0]);                                              // Mega Sol is its own sun
    CHECK(megaRole("meganium", "leftovers", "overgrow", {"solarbeam", "synthesis", "dazzlinggleam", "leechseed"}).needsWeather[0]);
    std::printf("%s\n", failures ? "FAILED" : "all passed");
    return failures ? 1 : 0;
}
