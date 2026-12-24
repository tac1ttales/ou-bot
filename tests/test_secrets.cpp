// Checks the parts of the search that deal with what each player doesn't know.
// See docs/secrets.md.
#include <cmath>
#include <cstdio>

#include "battle_view.h"
#include "search.h"

static int failures = 0;
static void check(bool ok, const char* what) {
    if (ok) return;
    std::printf("FAILED: %s\n", what);
    failures++;
}

static FullSet set(const char* species, const char* item, const char* ability, std::vector<std::string> moves, std::array<int, 6> evs) {
    FullSet f;
    f.species = species;
    f.item = item;
    f.ability = ability;
    f.moves = std::move(moves);
    f.evs = evs;
    return f;
}

static double shareOf(const std::vector<ActionResult>& actions, Choice c) {
    for (const ActionResult& a : actions) if (a.choice == c) return a.share;
    return 0;
}
static double winChance(const SearchResult& r) { return r.actions[0].value; }

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".";
    const Dex dex(root + "/data/gen9");
    const Simulator sim(dex);
    auto battle = [&](const std::vector<FullSet>& ours, const std::vector<FullSet>& theirs) {
        State s;
        for (size_t i = 0; i < ours.size(); i++) s.sides[0].mons[i] = buildMon(dex, ours[i]);
        for (size_t i = 0; i < theirs.size(); i++) s.sides[1].mons[i] = buildMon(dex, theirs[i]);
        s.sides[0].active = s.sides[1].active = 0;
        s.sides[0].gimmickUsed = s.sides[1].gimmickUsed = true;
        return s;
    };
    SearchOptions o;
    o.threads = 1;
    o.exploration = 0.3;      // try everything often enough for a clear answer
    o.worldsPerThread = 1;
    o.iterations = 20000;
    o.askTheirs = true;

    // --- hiding: our Great Tusk knocks out Scizor with a move that nobody expects ---
    const FullSet surprise = set("greattusk", "leftovers", "protosynthesis", {"rapidspin", "overheat"}, {0, 0, 0, 252, 4, 252});
    const FullSet usual = set("greattusk", "leftovers", "protosynthesis", {"rapidspin", "stealthrock"}, {252, 0, 252, 0, 0, 0});
    const FullSet scizor = set("scizor", "leftovers", "technician", {"swordsdance", "bulletpunch"}, {252, 252, 0, 0, 4, 0});
    const FullSet moltres = set("moltres", "heavydutyboots", "flamebody", {"flamethrower", "roost"}, {252, 0, 252, 0, 4, 0});
    const FullSet bolt = set("ragingbolt", "leftovers", "protosynthesis", {"dracometeor"}, {252, 0, 0, 252, 4, 0});
    const State real = battle({surprise, bolt}, {scizor, moltres}), expected = battle({usual, bolt}, {scizor, moltres});
    const SearchResult known = search(sim, [&](Rng&) { return real; }, o);
    SearchOptions hidden = o;
    hidden.disguises = 4;
    hidden.disguise = [&](const State&, Rng&) { return expected; };
    const SearchResult unknown = search(sim, [&](Rng&) { return real; }, hidden);
    const Choice leave = Choice::switchTo(1);
    std::printf("Scizor leaves: %.2f of the time if they know, %.2f if they don't. We win %.2f and %.2f\n", shareOf(known.theirs[0].actions, leave),
                shareOf(unknown.theirs[0].actions, leave), winChance(known), winChance(unknown));
    check(shareOf(unknown.theirs[0].actions, leave) < shareOf(known.theirs[0].actions, leave) - 0.1, "they don't run from a move they haven't seen");
    check(winChance(unknown) > winChance(known) + 0.02, "a hidden move is worth more than a known one");
    check(unknown.actions[0].choice == Choice::move(1), "and is used when it wins the most");

    // --- scouting: their Garchomp has one of two sets with opposite answers ---
    const FullSet tusk = set("greattusk", "leftovers", "protosynthesis", {"earthquake"}, {252, 252, 0, 0, 4, 0});
    auto against = [&](const char* move) {
        State s = battle({tusk, moltres}, {set("garchomp", "choiceband", "roughskin", {move}, {0, 252, 0, 0, 4, 252}), scizor});
        for (int i = 0; i < 2; i++) s.sides[0].mons[i].hp = static_cast<int16_t>(s.sides[0].mons[i].maxhp * 2 / 5);
        return s;
    };
    const State ground = against("earthquake"), electric = against("thunderpunch");   // Moltres is immune to one, Great Tusk to the other
    auto alternate = [&, i = 0](Rng&) mutable { return i++ % 2 ? electric : ground; };
    SearchOptions apart = o, together = o;
    apart.worldsPerThread = 2;
    together.scout = 2;
    together.iterations = 40000;
    const SearchResult seen = search(sim, alternate, apart), unseen = search(sim, alternate, together);
    std::printf("against an unknown set we win %.3f, and %.3f if we could see it\n", winChance(unseen), winChance(seen));
    check(unseen.theirs.size() == 2, "reports on both sets");
    check(winChance(unseen) < winChance(seen), "not knowing their set costs something");

    // --- what the opponent has seen of our team stays the same in every disguise ---
    const SetPredictor sets(dex);
    BattleView view(dex);
    view.setRequest(Json::parse(
        R"({"active":[{"moves":[{"move":"Earthquake","id":"earthquake"},{"move":"Rapid Spin","id":"rapidspin"},{"move":"Overheat","id":"overheat"}]}],
            "side":{"name":"Us","id":"p2","pokemon":[{"ident":"p2: Great Tusk","details":"Great Tusk","condition":"200/371","active":true,"teraType":"Fire",
            "stats":{"atk":361,"def":300,"spa":127,"spd":142,"spe":300},"moves":["earthquake","rapidspin","overheat"],"item":"leftovers","ability":"protosynthesis"}]}})"));
    for (const char* line : {"|poke|p1|Dragapult|", "|poke|p2|Great Tusk|", "|start", "|switch|p1a: Dragapult|Dragapult|100/100", "|switch|p2a: Great Tusk|Great Tusk|200/371",
                             "|turn|1", "|move|p2a: Great Tusk|Rapid Spin|p1a: Dragapult", "|turn|2"}) view.handleLine(line);
    Rng rng(3);
    const State world = view.sampleWorld(sets, rng);
    int surprises = 0, other = 0;
    for (int i = 0; i < 50; i++) {
        const State d = view.disguise(world, sets, rng);
        const Mon &was = world.sides[0].mon(), &now = d.sides[0].mon();
        check(now.moves[1].id == was.moves[1].id, "a move they have seen stays in its place");
        check(std::abs(double(now.hp) / now.maxhp - double(was.hp) / was.maxhp) < 0.01, "HP looks the same");
        for (const MoveSlot& m : now.moves) surprises += m.id == dex.moveIndex("overheat");
        other += now.item != was.item;
    }
    check(surprises == 0, "nobody expects Overheat from Great Tusk");
    check(other > 0, "they don't know the item");

    if (!failures) std::puts("all checks passed");
    return failures != 0;
}
