// Checks the long-term plan in positions where the right answer is clear.
#include <cmath>
#include <cstdio>

#include "game_plan.h"
#include "set_predictor.h"
#include "simulator.h"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAILED line %d: %s\n", __LINE__, #cond); failures++; } } while (0)

static FullSet makeSet(const std::string& species, const std::string& ability, const std::string& item, const std::string& nature,
                       std::array<int, 6> evs, std::vector<std::string> moves) {
    FullSet set;
    set.species = species;
    set.ability = ability;
    set.item = item;
    set.nature = nature;
    for (size_t i = 0; i < 6; i++) set.evs[i] = evs[i];
    set.moves = std::move(moves);
    return set;
}

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".";
    const Dex dex(root + "/data/gen9");
    const FullSet kingambit = makeSet("kingambit", "supremeoverlord", "leftovers", "adamant", {252, 252, 0, 0, 4, 0}, {"swordsdance", "kowtowcleave", "ironhead", "suckerpunch"});
    const FullSet gholdengo = makeSet("gholdengo", "goodasgold", "airballoon", "timid", {0, 0, 0, 252, 4, 252}, {"shadowball", "makeitrain", "nastyplot", "recover"});
    const FullSet slowking = makeSet("slowkinggalar", "regenerator", "heavydutyboots", "calm", {248, 0, 8, 0, 252, 0}, {"futuresight", "sludgebomb", "chillyreception", "thunderwave"});
    const FullSet tusk = makeSet("greattusk", "protosynthesis", "heavydutyboots", "jolly", {0, 252, 0, 0, 4, 252}, {"headlongrush", "closecombat", "icespinner", "rapidspin"});

    State s;
    s.sides[0].mons[0] = buildMon(dex, kingambit);
    s.sides[0].mons[1] = buildMon(dex, slowking);
    s.sides[1].mons[0] = buildMon(dex, gholdengo);
    s.sides[1].mons[1] = buildMon(dex, slowking);
    s.sides[1].mons[2] = buildMon(dex, tusk);
    const GamePlan plan(dex, s);
    const auto start = plan.look(s);

    // Great Tusk stops Kingambit. Without it, Kingambit wins.
    State open = s;
    open.sides[1].mons[2].hp = 0;
    const auto later = plan.look(open);
    CHECK(later[0].sweeper == 0);
    CHECK(later[0].sweep > start[0].sweep + 0.2);
    CHECK(plan.describe(s, 0) == "Kingambit could win this late, Great Tusk is most in the way");

    // A slower Pokemon wins the duel when a priority move finishes it, unless that is blocked.
    {
        State duel;
        duel.sides[0].mons[0] = buildMon(dex, makeSet("scizor", "technician", "leftovers", "adamant", {248, 252, 0, 0, 8, 0}, {"bulletpunch", "uturn"}));
        duel.sides[1].mons[0] = buildMon(dex, makeSet("ironvaliant", "quarkdrive", "lifeorb", "jolly", {0, 252, 0, 0, 4, 252}, {"closecombat", "knockoff"}));
        duel.sides[0].active = duel.sides[1].active = 0;
        duel.sides[0].mons[0].hp /= 5;
        duel.sides[1].mons[0].hp /= 5;
        const auto quick = GamePlan(dex, duel).look(duel), slow = GamePlan(dex, duel, false).look(duel);
        CHECK(quick[0].activeDuel > 0.05 && quick[1].activeDuel == 0);
        CHECK(slow[0].activeDuel == 0 && slow[1].activeDuel > 0.05);
        CHECK(quick[0].sweep == 1);
        duel.terrain = Terrain::Psychic;
        CHECK(GamePlan(dex, duel).look(duel)[0].activeDuel == 0);
        // Against someone who has one, moving first costs a last hit.
        duel.terrain = Terrain::None;
        duel.sides[1].mons[0].hp = duel.sides[1].mons[0].maxhp;
        CHECK(GamePlan(dex, duel).look(duel)[1].duels < GamePlan(dex, duel, false).look(duel)[1].duels);
    }

    // The two sides are described the same way.
    State turned = s;
    std::swap(turned.sides[0], turned.sides[1]);
    const auto other = GamePlan(dex, turned).look(turned);
    for (int side = 0; side < 2; side++) {
        CHECK(std::abs(other[1 - side].duels - start[side].duels) < 1e-5);
        CHECK(std::abs(other[1 - side].answers - start[side].answers) < 1e-5);
        CHECK(std::abs(other[1 - side].sweep - start[side].sweep) < 1e-5);
        CHECK(other[1 - side].sweeper == start[side].sweeper);
    }

    // Being hurt or burned makes a win condition worse, and a boost makes it better.
    State burned = open, hurt = open, boosted = s, plain = s;
    burned.sides[0].mons[0].status = Status::Burn;
    hurt.sides[0].mons[0].hp /= 4;
    CHECK(plan.look(burned)[0].duels < later[0].duels);
    CHECK(plan.look(hurt)[0].answers < later[0].answers);
    for (State* x : {&boosted, &plain}) x->sides[0].active = x->sides[1].active = 0;
    boosted.sides[0].boosts[ATK] = 2;
    CHECK(plan.look(boosted)[0].sweep > plan.look(plain)[0].sweep);

    // Terastallizing during the search is noticed: the same as making a new plan afterwards.
    FullSet flying = kingambit;
    flying.tera = Type::Flying;
    State tera = plain;
    tera.sides[0].mons[0] = buildMon(dex, flying);
    const GamePlan teraPlan(dex, tera);
    const double before = teraPlan.look(tera)[0].duels;
    tera.sides[0].mons[0].terastallized = tera.sides[0].gimmickUsed = true;
    const double after = teraPlan.look(tera)[0].duels;
    CHECK(std::abs(after - before) > 0.01);
    CHECK(std::abs(after - GamePlan(dex, tera).look(tera)[0].duels) < 1e-5);

    // Weights without a plan judge exactly as before.
    Weights weights;
    CHECK(!weights.usesPlan());
    CHECK(evaluate(dex, s, weights, 90) == evaluate(dex, s, weights, 90, &plan));
    weights[Weight::PlanLateSweep] = 100;
    CHECK(weights.usesPlan());
    CHECK(evaluate(dex, open, weights, 90, &plan) > evaluate(dex, open, weights, 90));
    weights.dropPlan();
    CHECK(weights == Weights());

    // Nobody left, or nobody chosen yet, must not break anything.
    State over = s;
    for (Mon& m : over.sides[1].mons) m.hp = 0;
    CHECK(plan.look(over)[0].sweeper == -1);
    CHECK(plan.describe(over, 0).empty());
    std::printf(failures ? "%d checks failed\n" : "all game plan checks passed\n", failures);
    return failures != 0;
}
