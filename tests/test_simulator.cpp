// Plays thousands of random battles inside the simulator and checks that every
// state stays sane. It then checks a few mechanics with known answers.
#include <chrono>
#include <cstdio>

#include "search.h"
#include "set_predictor.h"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAILED line %d: %s\n", __LINE__, #cond); failures++; } } while (0)

static State makeState(const Dex& dex, const std::vector<FullSet>& a, const std::vector<FullSet>& b) {
    State s;
    for (size_t i = 0; i < a.size(); i++) s.sides[0].mons[i] = buildMon(dex, a[i]);
    for (size_t i = 0; i < b.size(); i++) s.sides[1].mons[i] = buildMon(dex, b[i]);
    return s;
}
static bool sane(const State& s) {
    for (const Side& side : s.sides) {
        if (side.active < 0 || side.active > 5) return false;
        for (int8_t b : side.boosts) if (b < -6 || b > 6) return false;
        for (const Mon& m : side.mons) {
            if (m.hp < 0 || m.hp > m.maxhp) return false;
            for (const MoveSlot& slot : m.moves) if (slot.pp < 0) return false;
        }
        if (!s.turnOpen && !side.mon().alive() && !side.needSwitch && side.aliveCount() > 0 && !s.over()) return false;
    }
    return true;
}

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".";
    Dex dex(root + "/data/gen9");
    Simulator sim(dex);
    SetPredictor sets(dex);
    Rng rng(42);

    long steps = 0, unfinished = 0, wins = 0;
    const int games = 5000;
    const auto start = std::chrono::steady_clock::now();
    for (int g = 0; g < games; g++) {
        State s = makeState(dex, sets.randomTeam(rng), sets.randomTeam(rng));
        int n = 0;
        while (!s.over() && n++ < 3000) {
            const ChoiceList a = sim.legalChoices(s, 0), b = sim.legalChoices(s, 1);
            sim.step(s, a.list[rng.below(a.count)], b.list[rng.below(b.count)], rng);
            if (!sane(s)) { CHECK(!"state went bad"); break; }
        }
        steps += n;
        unfinished += !s.over();
        wins += s.over() && s.result() > 0.5;
    }
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::printf("%d random games, %ld steps, %.2f us per step, side 0 won %ld, unfinished %ld\n", games, steps, secs * 1e6 / steps, wins, unfinished);
    CHECK(unfinished == 0);
    CHECK(wins > games * 45 / 100 && wins < games * 55 / 100);   // neither side should have an edge

    auto set = [](const char* species, const char* item, const char* ability, std::vector<std::string> moves, const char* nature, std::array<int, 6> evs) {
        FullSet f;
        f.species = species; f.item = item; f.ability = ability; f.moves = std::move(moves); f.nature = nature; f.evs = evs;
        return f;
    };
    const FullSet tusk = set("greattusk", "leftovers", "protosynthesis", {"headlongrush", "rapidspin", "stealthrock", "icespinner"}, "jolly", {0, 252, 4, 0, 0, 252});
    const FullSet pult = set("dragapult", "choicespecs", "infiltrator", {"shadowball", "dracometeor", "uturn", "flamethrower"}, "timid", {0, 0, 4, 252, 0, 252});
    const FullSet gambit = set("kingambit", "leftovers", "supremeoverlord", {"suckerpunch", "kowtowcleave", "swordsdance", "ironhead"}, "adamant", {252, 252, 0, 0, 4, 0});
    const FullSet moltres = set("moltres", "leftovers", "flamebody", {"flamethrower", "roost", "uturn", "willowisp"}, "bold", {252, 0, 252, 0, 0, 0});

    {   // Stealth Rock, then a Flying/Fire type loses half its HP on entry.
        State s = makeState(dex, {tusk, gambit}, {pult, moltres});
        sim.step(s, Choice::switchTo(0), Choice::switchTo(0), rng);
        s.sides[1].stealthRock = 1;
        sim.step(s, Choice::move(2), Choice::switchTo(1), rng);
        const Mon& m = s.sides[1].mons[1];
        CHECK(s.sides[1].active == 1);
        CHECK(m.hp == m.maxhp - m.maxhp / 2 + m.maxhp / 16);   // Leftovers heal at the end of the turn
    }
    {   // U-turn stops the turn for a replacement, then the other move still happens.
        State s = makeState(dex, {pult, tusk}, {gambit, moltres});
        sim.step(s, Choice::switchTo(0), Choice::switchTo(0), rng);
        sim.step(s, Choice::move(2), Choice::move(2), rng);
        CHECK(s.sides[0].needSwitch && s.pendingSide == 1);
        const ChoiceList mine = sim.legalChoices(s, 0), theirs = sim.legalChoices(s, 1);
        CHECK(mine.count == 1 && mine.list[0] == Choice::switchTo(1));
        CHECK(theirs.count == 1 && theirs.list[0] == Choice::pass());
        sim.step(s, mine.list[0], theirs.list[0], rng);
        CHECK(s.sides[0].active == 1 && !s.turnOpen);
        CHECK(s.sides[1].boosts[ATK] == 2);                    // Swords Dance went through
    }
    {   // Sucker Punch works on an attacker and fails on a status move.
        State s = makeState(dex, {gambit}, {tusk});
        sim.step(s, Choice::switchTo(0), Choice::switchTo(0), rng);
        State attacked = s;
        sim.step(attacked, Choice::move(0), Choice::move(1), rng);
        CHECK(attacked.sides[1].mon().hp < attacked.sides[1].mon().maxhp);
        sim.step(s, Choice::move(0), Choice::move(2), rng);
        CHECK(s.sides[1].mon().hp == s.sides[1].mon().maxhp && s.sides[0].stealthRock == 1);
    }
    {   // Choice items lock the first move; Terastallizing is once per battle.
        State s = makeState(dex, {pult, tusk}, {gambit, moltres});
        sim.step(s, Choice::switchTo(0), Choice::switchTo(0), rng);
        s.sides[1].mon().hp = s.sides[1].mon().maxhp;
        sim.step(s, Choice::move(3, true), Choice::switchTo(1), rng);
        int moves = 0;
        for (Choice c : sim.legalChoices(s, 0)) if (c.isMove()) { moves++; CHECK(c == Choice::move(3)); }
        CHECK(moves == 1);
    }
    {   // Tera Stellar strengthens each type once, and a miss or a status move doesn't use it up.
        State s = makeState(dex, {tusk}, {gambit});
        sim.step(s, Choice::switchTo(0), Choice::switchTo(0), rng);
        Mon& mon = s.sides[0].mon();
        mon.teraType = Type::Stellar;
        const MoveData &ice = dex.move(dex.moveIndex("icespinner")), &ground = dex.move(dex.moveIndex("headlongrush"));
        CHECK(calcDamage(dex, s, 0, ground).stab == 6144 && calcDamage(dex, s, 0, ice).stab == 4096);
        sim.step(s, Choice::move(2, true), Choice::move(2), rng);                        // Stealth Rock
        CHECK(mon.stellarUsed == 0 && calcDamage(dex, s, 0, ground).stab == 8192 && calcDamage(dex, s, 0, ice).stab == 4915);
        sim.step(s, Choice::move(3), Choice::move(2), rng);
        CHECK(calcDamage(dex, s, 0, ice).stab == 4096 && calcDamage(dex, s, 0, ground).stab == 8192);
    }
    {   // The search must find an obvious knockout.
        State s = makeState(dex, {pult, tusk}, {gambit, moltres});
        sim.step(s, Choice::switchTo(1), Choice::switchTo(0), rng);
        SearchOptions o;
        o.threads = 1; o.worldsPerThread = 1; o.iterations = 5000;
        const SearchResult r = search(sim, [&](Rng&) { return s; }, o);
        CHECK(!r.actions.empty() && r.actions[0].choice.isMove() && r.actions[0].choice.slot() == 0);   // Headlong Rush
        const auto t = std::chrono::steady_clock::now();
        o.iterations = 100000;
        search(sim, [&](Rng&) { return s; }, o);
        std::printf("search speed: %.0f positions per second on one thread\n", 100000 / std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count());
    }
    std::printf(failures ? "%d checks failed\n" : "all simulator checks passed\n", failures);
    return failures != 0;
}
