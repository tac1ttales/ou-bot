// Checks what is new in Champions OU: Mega Evolution, Aegislash's stances and
// the changed abilities. Also plays thousands of random battles in the simulator.
//   test_champions <repository folder>
#include <cmath>
#include <cstdio>

#include "battle_view.h"
#include "evaluation.h"
#include "game_plan.h"
#include "human_model.h"
#include "teams.h"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAILED line %d: %s\n", __LINE__, #cond); failures++; } } while (0)

static State makeState(const Dex& dex, const std::vector<FullSet>& a, const std::vector<FullSet>& b) {
    State s;
    for (size_t i = 0; i < a.size(); i++) s.sides[0].mons[i] = buildMon(dex, a[i]);
    for (size_t i = 0; i < b.size(); i++) s.sides[1].mons[i] = buildMon(dex, b[i]);
    return s;
}
static FullSet set(const char* species, const char* item, const char* ability, std::vector<std::string> moves, const char* nature, std::array<int, 6> points) {
    FullSet f;
    f.species = species; f.item = item; f.ability = ability; f.moves = std::move(moves); f.nature = nature; f.evs = points; f.level = 50;
    return f;
}
static bool offersGimmick(const ChoiceList& list) {
    for (Choice c : list) if (c.gimmick()) return true;
    return false;
}

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".";
    const Dex dex(root + "/data/champions", rules::kChampionsOU);
    const Simulator sim(dex);
    const SetPredictor sets(dex);
    Rng rng(42);

    {   // Random battles between random teams must always finish and stay sane.
        const int games = 5000;
        int unfinished = 0, bad = 0, wins = 0, megas = 0;
        for (int g = 0; g < games; g++) {
            State s = makeState(dex, sets.randomTeam(rng), sets.randomTeam(rng));
            for (int n = 0; n < 3000 && !s.over(); n++) {
                const ChoiceList a = sim.legalChoices(s, 0), b = sim.legalChoices(s, 1);
                sim.step(s, a.list[rng.below(a.count)], b.list[rng.below(b.count)], rng);
                for (const Side& side : s.sides)
                    for (const Mon& m : side.mons) bad += m.hp < 0 || m.hp > m.maxhp || m.terastallized;
            }
            for (const Side& side : s.sides) {
                int evolved = 0;
                for (const Mon& m : side.mons) evolved += dex.species(m.species).isMega;
                bad += evolved > 1 || (evolved == 1) != side.gimmickUsed;   // once per battle
                megas += evolved;
            }
            unfinished += !s.over();
            wins += s.over() && s.result() > 0.5;
        }
        std::printf("%d random games, %d Mega Evolutions, side 0 won %d, unfinished %d, bad states %d\n", games, megas, wins, unfinished, bad);
        CHECK(unfinished == 0);
        CHECK(bad == 0);
        CHECK(megas > games / 2);
        CHECK(wins > games * 45 / 100 && wins < games * 55 / 100);
    }

    const FullSet latios = set("latios", "latiosite", "levitate", {"psyshock", "dracometeor", "mysticalfire", "earthquake"}, "hasty", {0, 2, 0, 32, 0, 32});
    const FullSet manectric = set("manectric", "manectite", "lightningrod", {"thunderbolt", "protect", "overheat", "voltswitch"}, "timid", {2, 0, 0, 32, 0, 32});
    const FullSet meganium = set("meganium", "meganiumite", "overgrow", {"solarbeam", "weatherball", "synthesis", "earthpower"}, "modest", {32, 0, 0, 32, 2, 0});
    const FullSet aegislash = set("aegislash", "leftovers", "stancechange", {"ironhead", "kingsshield", "swordsdance", "shadowsneak"}, "adamant", {32, 32, 0, 0, 2, 0});
    const FullSet garchomp = set("garchomp", "rockyhelmet", "roughskin", {"earthquake", "stealthrock", "dragontail", "swordsdance"}, "impish", {32, 0, 32, 0, 2, 0});
    const FullSet corviknight = set("corviknight", "leftovers", "pressure", {"bravebird", "roost", "uturn", "defog"}, "impish", {32, 0, 32, 0, 2, 0});

    {   // Mega Evolving: new stats, same HP, once per battle, and it lasts after switching.
        State s = makeState(dex, {latios, manectric}, {corviknight, garchomp});
        sim.step(s, Choice::switchTo(0), Choice::switchTo(0), rng);
        CHECK(offersGimmick(sim.legalChoices(s, 0)) && !offersGimmick(sim.legalChoices(s, 1)));
        const int hp = s.sides[0].mon().maxhp;
        sim.step(s, Choice::move(2, true), Choice::move(1), rng);
        const Mon& m = s.sides[0].mons[0];
        CHECK(dex.species(m.species).id == "latiosmega");
        // Base Special Attack 160 with 32 points; base Attack 130 with 2 points. Hasty changes neither.
        CHECK(m.maxhp == hp && m.stats[SPA] == 160 + 32 + 20 && m.stats[ATK] == 130 + 2 + 20);
        sim.step(s, Choice::switchTo(1), Choice::move(1), rng);
        CHECK(!offersGimmick(sim.legalChoices(s, 0)));     // Manectric has a stone too, but the turn is spent
        sim.step(s, Choice::switchTo(0), Choice::move(1), rng);
        CHECK(dex.species(s.sides[0].mon().species).id == "latiosmega");
    }
    {   // The new ability starts at once: Mega Manectric's Intimidate hits what is there after a switch.
        State s = makeState(dex, {manectric}, {corviknight, garchomp});
        sim.step(s, Choice::switchTo(0), Choice::switchTo(0), rng);
        sim.step(s, Choice::move(1, true), Choice::switchTo(1), rng);
        CHECK(s.sides[1].active == 1 && s.sides[1].boosts[ATK] == -1);
        CHECK(s.sides[0].mon().ability == Ability::intimidate);
    }
    {   // Mega Sol fires Solar Beam without charging and turns Weather Ball into a Fire move.
        State s = makeState(dex, {meganium}, {garchomp, corviknight});
        sim.step(s, Choice::switchTo(0), Choice::switchTo(1), rng);
        CHECK(moveType(dex, s, 0, dex.move(dex.moveIndex("weatherball"))) == Type::Normal);
        sim.step(s, Choice::move(0, true), Choice::move(1), rng);
        CHECK(!s.sides[0].has(Vol::Charging));
        CHECK(moveType(dex, s, 0, dex.move(dex.moveIndex("weatherball"))) == Type::Fire);
        CHECK(s.weather == Weather::None);
    }
    {   // Aegislash attacks as Blade, guards as Shield, and King's Shield lowers Attack on contact.
        State s = makeState(dex, {aegislash}, {corviknight, garchomp});
        sim.step(s, Choice::switchTo(0), Choice::switchTo(0), rng);
        const auto shield = s.sides[0].mon().stats;
        sim.step(s, Choice::move(0), Choice::move(1), rng);
        CHECK(dex.species(s.sides[0].mon().species).id == "aegislashblade" && s.sides[0].mon().stats[ATK] > shield[ATK]);
        const int before = s.sides[0].mon().hp;
        sim.step(s, Choice::move(1), Choice::move(0), rng);
        CHECK(dex.species(s.sides[0].mon().species).id == "aegislash" && s.sides[0].mon().stats == shield);
        CHECK(s.sides[1].boosts[ATK] == -1 && s.sides[0].mon().hp >= before);
    }
    {   // Reading a battle: the server's messages lead to the same forme and stats.
        BattleView view(dex);
        view.setOwnTeam({latios});
        view.setRequest(Json::parse(R"({"active":[{"moves":[{"move":"Psyshock","id":"psyshock","pp":12,"maxpp":12,"target":"normal","disabled":false}],"canMegaEvo":true}],
            "side":{"name":"a","id":"p1","pokemon":[{"ident":"p1: Latios","details":"Latios, L50, M","condition":"155/155","active":true,
            "stats":{"atk":112,"def":90,"spa":182,"spd":130,"spe":178},"moves":["psyshock"],"baseAbility":"levitate","item":"latiosite","ability":"levitate"}]}})"));
        for (const char* line : {"|poke|p1|Latios, L50, M|", "|poke|p2|Manectric, L50, M|", "|switch|p1a: Latios|Latios, L50, M|155/155", "|switch|p2a: Manectric|Manectric, L50, M|100/100"}) view.handleLine(line);
        bool canSayMega = false;
        for (const auto& option : view.options()) canSayMega |= option.command == "move 1 mega" && option.choice == Choice::move(0, true);
        CHECK(canSayMega);
        const Mon mine = view.sampleWorld(sets, rng).sides[0].mon();
        CHECK(mine.altSpecies == dex.speciesIndex("latiosmega") && mine.altStats[SPA] == 160 + 32 + 20);
        for (const char* line : {"|detailschange|p2a: Manectric|Manectric-Mega, L50, M", "|-mega|p2a: Manectric|Manectric|Manectite", "|-damage|p2a: Manectric|50/100y"}) view.handleLine(line);
        const State s = view.sampleWorld(sets, rng);
        const Mon& theirs = s.sides[1].mon();
        CHECK(dex.species(theirs.species).id == "manectricmega" && theirs.ability == Ability::intimidate && s.sides[1].gimmickUsed);
        CHECK(theirs.hp * 2 >= theirs.maxhp - 1 && theirs.hp * 2 <= theirs.maxhp + 1);
    }
    {   // The long-term plan counts a Pokemon that can still Mega Evolve as if it had, and notices
        // when another one of its team used that up.
        const State before = makeState(dex, {latios, manectric}, {corviknight, garchomp});
        State start = before;
        sim.step(start, Choice::switchTo(0), Choice::switchTo(0), rng);
        State evolved = start, spent = start;
        changeForme(dex, evolved.sides[0].mons[0]);
        evolved.sides[0].gimmickUsed = true;
        changeForme(dex, spent.sides[0].mons[1]);
        spent.sides[0].gimmickUsed = true;
        const GamePlan plan(dex, start);
        for (const State& now : {evolved, spent}) {
            const auto prepared = plan.look(now), fresh = GamePlan(dex, now).look(now);
            CHECK(std::abs(prepared[0].duels - fresh[0].duels) < 1e-4 && std::abs(prepared[1].duels - fresh[1].duels) < 1e-4);
            CHECK(std::abs(prepared[0].sweep - fresh[0].sweep) < 1e-4 && std::abs(prepared[1].sweep - fresh[1].sweep) < 1e-4);
        }
        CHECK(std::abs(plan.look(start)[0].activeDuel - plan.look(evolved)[0].activeDuel) < 1e-4);
        CHECK(plan.look(spent)[0].duels < plan.look(start)[0].duels);
        // The option itself is a fact about the side, until it is used.
        const size_t option = static_cast<size_t>(Weight::CanTerastallize);
        CHECK(featuresOf(dex, start, Weights())[option] == 1 && featuresOf(dex, evolved, Weights())[option] == 0);
    }
    {   // What people do: a move with Mega Evolution is described with the new types and stats.
        State s = makeState(dex, {latios}, {garchomp});
        sim.step(s, Choice::switchTo(0), Choice::switchTo(0), rng);
        const ChoiceList choices = sim.legalChoices(s, 0);
        const auto described = describeChoices(sim, s, 0, choices);
        double normal = 0, mega = 0;
        for (int i = 0; i < choices.count; i++)
            if (choices.list[i].isMove() && choices.list[i].slot() == 0) (choices.list[i].gimmick() ? mega : normal) = described[static_cast<size_t>(i)][CF_damage];
        CHECK(normal > 0 && mega > normal);
    }
    std::printf(failures ? "%d checks failed\n" : "all Champions checks passed\n", failures);
    return failures != 0;
}
