// Checks that strong team styles are noticed in a position, and by whom they are liked.
#include <cmath>
#include <cstdio>

#include "game_plan.h"
#include "set_predictor.h"
#include "simulator.h"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAILED line %d: %s\n", __LINE__, #cond); failures++; } } while (0)

static FullSet makeSet(const std::string& species, const std::string& ability, const std::string& item, std::vector<std::string> moves) {
    FullSet set;
    set.species = species;
    set.ability = ability;
    set.item = item;
    set.nature = "hardy";
    for (size_t i = 0; i < 6; i++) set.evs[i] = 84;
    set.moves = std::move(moves);
    return set;
}

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".";
    const Dex dex(root + "/data/gen9");
    using F = StyleFacts;
    const FullSet pelipper = makeSet("pelipper", "drizzle", "damprock", {"hurricane", "surf", "uturn", "roost"});
    const FullSet barraskewda = makeSet("barraskewda", "swiftswim", "choiceband", {"liquidation", "flipturn", "closecombat", "aquajet"});
    const FullSet volcarona = makeSet("volcarona", "flamebody", "heavydutyboots", {"fierydance", "quiverdance", "gigadrain", "morningsun"});
    const FullSet kingambit = makeSet("kingambit", "supremeoverlord", "leftovers", {"swordsdance", "kowtowcleave", "ironhead", "suckerpunch"});
    const FullSet rillaboom = makeSet("rillaboom", "grassysurge", "choiceband", {"grassyglide", "woodhammer", "uturn", "knockoff"});
    const FullSet alomomola = makeSet("alomomola", "regenerator", "heavydutyboots", {"wish", "flipturn", "protect", "scald"});
    const FullSet tusk = makeSet("greattusk", "protosynthesis", "boosterenergy", {"headlongrush", "closecombat", "icespinner", "rapidspin"});

    State s;
    const std::vector<FullSet> ours{pelipper, barraskewda, rillaboom, alomomola}, theirs{volcarona, kingambit, tusk, alomomola};
    for (size_t i = 0; i < 4; i++) { s.sides[0].mons[i] = buildMon(dex, ours[i]); s.sides[1].mons[i] = buildMon(dex, theirs[i]); }
    s.sides[0].active = s.sides[1].active = 0;
    const F facts(dex, s);

    // No rain yet, but Pelipper can bring it. Their team brings no weather.
    CHECK(facts.look(s)[0][F::WeatherGain] == 0);
    CHECK(facts.look(s)[0][F::WeatherReturns] > 2);
    CHECK(facts.look(s)[1][F::WeatherReturns] == 0);
    State rain = s;
    rain.weather = Weather::Rain;
    rain.weatherTurns = 8;
    const auto wet = facts.look(rain);
    CHECK(wet[0][F::WeatherGain] > 2 && wet[1][F::WeatherGain] < 0);
    CHECK(wet[0][F::WeatherReturns] == 0);                                   // already there
    rain.weatherTurns = 2;
    CHECK(facts.look(rain)[0][F::WeatherTurns] < wet[0][F::WeatherTurns]);
    rain.sides[0].mons[1].hp = 0;                                            // without Barraskewda, rain is worth less
    CHECK(facts.look(rain)[0][F::WeatherGain] < wet[0][F::WeatherGain]);

    State grass = s;
    grass.terrain = Terrain::Grassy;
    grass.terrainTurns = 5;
    CHECK(facts.look(grass)[0][F::TerrainGain] > facts.look(grass)[1][F::TerrainGain]);
    CHECK(facts.look(s)[0][F::TerrainReturns] > 0);

    // Regenerator, healing moves and Wish.
    State hurt = s;
    hurt.sides[0].mons[3].hp /= 2;
    hurt.sides[0].mons[1].hp /= 2;
    CHECK(facts.look(hurt)[0][F::RegeneratorAlive] == 1);
    CHECK(std::abs(facts.look(hurt)[0][F::RegeneratorHurt] - 0.5) < 0.01);
    CHECK(facts.look(hurt)[0][F::HealerAlive] == 1);                          // Pelipper with Roost

    // Hazards count as lasting only while nobody can remove them.
    State rocks = s;
    rocks.sides[0].stealthRock = rocks.sides[1].stealthRock = 1;
    CHECK(facts.look(rocks)[0][F::HazardsStay] > 0);
    CHECK(facts.look(rocks)[1][F::HazardsStay] == 0);                         // Great Tusk has Rapid Spin
    rocks.sides[1].mons[2].hp = 0;
    CHECK(facts.look(rocks)[1][F::HazardsStay] > 0);

    // Sticky Web counts for the foes that ours only outspeed because of it.
    State web = s;
    web.sides[0].stickyWeb = web.sides[1].stickyWeb = 1;
    CHECK(facts.look(s)[0][F::WebHelps] == 0);
    CHECK(facts.look(web)[0][F::WebHelps] + facts.look(web)[1][F::WebHelps] > 0);

    // Screens are for partners that raise their stats.
    State veil = s;
    veil.sides[0].auroraVeil = veil.sides[1].auroraVeil = 5;
    CHECK(facts.look(veil)[0][F::ScreensForSetup] == 0);
    CHECK(facts.look(veil)[1][F::ScreensForSetup] == 20);                      // Volcarona and Kingambit

    // Weights at 0 judge exactly as before, and the switch takes them out again.
    const GamePlan plan(dex, s);
    Weights weights;
    CHECK(!weights.usesStyles());
    CHECK(evaluate(dex, rain, weights, 90) == evaluate(dex, rain, weights, 90, &plan));
    weights[Weight::WeatherGain] = 10;
    CHECK(weights.usesStyles());
    CHECK(evaluate(dex, rain, weights, 90, &plan) > evaluate(dex, rain, weights, 90));
    weights.dropStyles();
    CHECK(weights == Weights());

    std::printf(failures ? "%d checks failed\n" : "all style checks passed\n", failures);
    return failures != 0;
}
