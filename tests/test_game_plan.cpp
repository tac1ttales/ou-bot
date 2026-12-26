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

    // A Choice item is a gift for an attacker and a burden for a wall, unless the wall can hand it on.
    {
        Weights weights;
        weights[Weight::TiedWall] = -50;
        State tied = s;
        const auto change = [&](std::vector<std::string> moves) {
            FullSet wall = makeSet("garganacl", "purifyingsalt", "leftovers", "impish", {252, 0, 252, 0, 4, 0}, std::move(moves));
            tied.sides[1].mons[1] = buildMon(dex, wall);
            const double before = evaluate(dex, tied, weights, 90);
            tied.sides[1].mons[1].item = Item::choicescarf;
            return evaluate(dex, tied, weights, 90) - before;
        };
        CHECK(change({"saltcure", "recover", "protect", "stealthrock"}) > 0.05);
        CHECK(std::abs(change({"saltcure", "earthquake", "bodypress", "recover"})) < 1e-9);
        CHECK(std::abs(change({"saltcure", "recover", "protect", "trick"})) < 1e-9);
    }

    // The plan follows items that change hands during the battle: a Scarf that arrives later counts like one from the start.
    {
        const auto build = [&](const std::string& item) { return buildMon(dex, makeSet("greattusk", "protosynthesis", item, "jolly", {0, 252, 0, 0, 4, 252}, {"headlongrush", "closecombat", "icespinner", "rapidspin"})); };
        const FullSet valiant = makeSet("ironvaliant", "quarkdrive", "leftovers", "timid", {0, 0, 0, 252, 4, 252}, {"moonblast", "psyshock", "thunderbolt", "calmmind"});
        State duel;
        duel.sides[0].mons[0] = build("");
        duel.sides[1].mons[0] = buildMon(dex, valiant);
        duel.sides[0].mons[0].hp = duel.sides[1].mons[0].hp = 60;      // whoever goes first wins
        duel.sides[0].active = duel.sides[1].active = 0;
        State later = duel, always = duel;
        later.sides[0].mons[0].item = Item::choicescarf;
        always.sides[0].mons[0] = build("choicescarf");
        always.sides[0].mons[0].hp = 60;
        const GamePlan plain(dex, duel), scarf(dex, always);
        CHECK(plain.look(later)[0].activeDuel > plain.look(duel)[0].activeDuel + 0.05);
        CHECK(std::abs(plain.look(later)[0].activeDuel - scarf.look(always)[0].activeDuel) < 0.02);
    }

    // Boosts are worth nothing against Unaware, until the Pokemon with it leaves.
    {
        const FullSet suicune = makeSet("suicune", "pressure", "leftovers", "bold", {252, 0, 252, 0, 4, 0}, {"calmmind", "scald", "rest", "sleeptalk"});
        const FullSet dondozo = makeSet("dondozo", "unaware", "leftovers", "impish", {252, 0, 252, 0, 4, 0}, {"curse", "rest", "sleeptalk", "avalanche"});
        State duel;
        duel.sides[0].mons[0] = buildMon(dex, suicune);
        duel.sides[1].mons[0] = buildMon(dex, dondozo);
        duel.sides[1].mons[1] = buildMon(dex, slowking);
        duel.sides[0].active = duel.sides[1].active = 0;
        State boosted = duel;
        boosted.sides[0].boosts[SPA] = boosted.sides[0].boosts[SPD] = 6;
        const Weights weights;
        CHECK(std::abs(evaluate(dex, boosted, weights, 90) - evaluate(dex, duel, weights, 90)) < 1e-9);
        duel.sides[1].active = boosted.sides[1].active = 1;
        CHECK(evaluate(dex, boosted, weights, 90) > evaluate(dex, duel, weights, 90) + 0.05);
    }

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

    // Boosts do nothing against Unaware, unless the attacker breaks abilities.
    {
        State wall;
        FullSet sweeper = kingambit, dondozo = makeSet("dondozo", "unaware", "leftovers", "impish", {252, 0, 252, 0, 4, 0}, {"liquidation", "rest", "sleeptalk", "bodypress"});
        wall.sides[0].mons[0] = buildMon(dex, sweeper);
        wall.sides[1].mons[0] = buildMon(dex, dondozo);
        wall.sides[0].active = wall.sides[1].active = 0;
        auto duel = [&](const State& x) { return GamePlan(dex, x).look(x)[1].activeDuel; };
        State up = wall;
        up.sides[0].boosts[ATK] = 6;
        CHECK(duel(up) == duel(wall) && duel(wall) > 0);
        State aware = up;
        aware.sides[1].mons[0].ability = Ability::oblivious;
        CHECK(duel(aware) < duel(up));
        State breaker = up;
        breaker.sides[0].mons[0].ability = Ability::moldbreaker;
        CHECK(duel(breaker) < duel(up));
        // It works the other way round too: Dondozo's attacks ignore their defence boosts.
        State guarded = wall;
        guarded.sides[0].boosts[DEF] = 6;
        CHECK(duel(guarded) == duel(wall));
    }

    // Holding out: a wall that heals can stay in against a weak attacker for a long time.
    {
        State wall;
        wall.sides[0].mons[0] = buildMon(dex, makeSet("blissey", "naturalcure", "heavydutyboots", "calm", {252, 0, 252, 0, 4, 0}, {"softboiled", "seismictoss", "toxic", "calmmind"}));
        wall.sides[1].mons[0] = buildMon(dex, gholdengo);
        const auto special = GamePlan(dex, wall).look(wall);
        CHECK(special[0].holds > 0.8 && special[0].holdsEasily < special[0].holds);
        State mixed = wall;
        mixed.sides[1].mons[1] = buildMon(dex, tusk);       // its Close Combat is too much
        const auto both = GamePlan(dex, mixed).look(mixed);
        CHECK(both[0].holds > 0.4 && both[0].holds < 0.8);
        State empty = wall;
        empty.sides[0].mons[0].moves[0].pp = 0;             // no healing left
        CHECK(GamePlan(dex, empty).look(empty)[0].holds == 0);
    }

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

    // Is a badly hurt Pokemon still worth keeping? Every time the same position gives the same answer.
    {
        const FullSet valiant = makeSet("ironvaliant", "quarkdrive", "lifeorb", "jolly", {0, 252, 0, 0, 4, 252}, {"closecombat", "knockoff"});
        const FullSet moltres = makeSet("moltres", "flamebody", "leftovers", "bold", {248, 0, 252, 0, 8, 0}, {"flamethrower", "roost"});
        State weak;
        weak.sides[0].mons[0] = buildMon(dex, kingambit);
        weak.sides[0].mons[1] = buildMon(dex, valiant);
        weak.sides[0].mons[2] = buildMon(dex, slowking);
        weak.sides[0].mons[3] = buildMon(dex, moltres);
        weak.sides[1].mons[0] = buildMon(dex, tusk);
        weak.sides[0].active = weak.sides[1].active = 0;
        const GamePlan weakPlan(dex, weak);
        auto with = [&](int slot, auto change) {   // our facts when this Pokemon has 10% HP left
            State x = weak;
            x.sides[0].mons[slot].hp = static_cast<int16_t>(x.sides[0].mons[slot].maxhp / 10);
            change(x);
            return weakPlan.look(x)[0];
        };
        auto nothing = [](State&) {};
        CHECK(weakPlan.look(weak)[0].weak == 0);
        CHECK(with(1, nothing).weak == 1);
        // Iron Valiant is faster than Great Tusk and still gets an attack in. Slowking is not, but gets HP back.
        CHECK(with(1, nothing).weakStrike > 0.3 && with(2, nothing).weakStrike == 0);
        CHECK(with(1, nothing).weakHeals == 0 && with(2, nothing).weakHeals == 1);
        CHECK(with(3, nothing).weakHelps == 0 && with(2, nothing).weakHelps == 1);
        // A slow one with a priority move gets one in too, but not once it is slower without one.
        CHECK(with(0, nothing).weakStrike > 0);
        CHECK(with(1, [](State& x) { x.sides[0].mons[1].status = Status::Paralysis; }).weakStrike == 0);
        // Stealth Rock: Moltres could never come back in, Slowking wears Heavy-Duty Boots.
        auto rocks = [](State& x) { x.sides[0].stealthRock = true; };
        CHECK(with(3, nothing).weakStuck == 0 && with(3, rocks).weakStuck == 1 && with(3, rocks).weakHeals == 0);
        CHECK(with(2, rocks).weakStuck == 0);
        // Spikes don't touch Pokemon in the air.
        CHECK(with(3, [](State& x) { x.sides[0].spikes = 3; }).weakStuck == 0 && with(1, [](State& x) { x.sides[0].spikes = 3; }).weakStuck == 1);

        // After something fainted, the best replacement comes in for free.
        State sacrificed = weak;
        sacrificed.sides[0].mons[1].hp = 0;
        CHECK(weakPlan.look(sacrificed)[0].freeEntry == 0);
        sacrificed.sides[0].active = 1;
        CHECK(weakPlan.look(sacrificed)[0].freeEntry > 0);
        // A sweeper that has to switch in takes a hit first.
        const auto direct = weakPlan.look(weak)[0];
        CHECK(direct.sweeper < 0 || direct.readySweep <= direct.sweep);
        CHECK(direct.activeSweep > 0 && direct.setup > 0);          // Kingambit can use Swords Dance now
        CHECK(weakPlan.look(weak)[1].setup == 0);                   // Great Tusk has nothing to set up with
        State waiting = weak;
        waiting.sides[0].active = 1;
        CHECK(weakPlan.look(waiting)[0].setup == 0);

        // The same from the other side.
        State other = weak;
        other.sides[0].mons[1].hp = 20;
        const auto here = weakPlan.look(other);
        std::swap(other.sides[0], other.sides[1]);
        const auto there = GamePlan(dex, other).look(other);
        CHECK(std::abs(here[0].weakStrike - there[1].weakStrike) < 1e-5 && std::abs(here[0].setup - there[1].setup) < 1e-5);
        CHECK(std::abs(here[0].readySweep - there[1].readySweep) < 1e-5);
        for (int k = 0; k < 2; k++) {
            State fainted = weak;
            fainted.sides[0].mons[1].hp = 0;
            fainted.sides[0].active = 1;
            if (k) std::swap(fainted.sides[0], fainted.sides[1]);
            CHECK(std::abs(GamePlan(dex, fainted).look(fainted)[k].freeEntry - weakPlan.look(sacrificed)[0].freeEntry) < 1e-5);
        }

        Weights only;
        only[Weight::WeakStrike] = 10;
        CHECK(only.usesPlan() && only.usesSacrifices() && !Weights().usesSacrifices());
        Weights copy;
        copy[Weight::PlanDuels] = 5;
        copy.takeSacrifices(only);
        CHECK(copy[Weight::WeakStrike] == 10 && copy[Weight::PlanDuels] == 5);
        only.takeSacrifices(Weights());
        CHECK(only == Weights());
    }

    // Weather and terrain that somebody can bring: the same as a new plan made afterwards.
    State dry = open;
    dry.sides[0].mons[1] = buildMon(dex, makeSet("pelipper", "drizzle", "damprock", "modest", {0, 0, 4, 252, 0, 252}, {"hurricane", "surf", "uturn", "roost"}));
    dry.sides[0].mons[0] = buildMon(dex, makeSet("barraskewda", "swiftswim", "choiceband", "adamant", {0, 252, 0, 0, 4, 252}, {"liquidation", "flipturn", "closecombat", "aquajet"}));
    dry.sides[1].mons[1] = buildMon(dex, makeSet("rillaboom", "grassysurge", "choiceband", "adamant", {0, 252, 0, 0, 4, 252}, {"grassyglide", "woodhammer", "uturn", "knockoff"}));
    const GamePlan dryPlan(dex, dry), onlyNow(dex, dry, true, true, false);
    State wet = dry, grass = dry;
    wet.weather = Weather::Rain;
    grass.terrain = Terrain::Grassy;
    for (const State* x : {&wet, &grass}) {
        CHECK(std::abs(dryPlan.look(*x)[0].duels - GamePlan(dex, *x).look(*x)[0].duels) < 1e-6);
        const auto ready = dryPlan.look(*x), late = onlyNow.look(*x);
        CHECK(std::abs(ready[0].duels - late[0].duels) + std::abs(ready[1].duels - late[1].duels) > 1e-4);
    }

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
