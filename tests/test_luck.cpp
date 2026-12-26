// Checks how the bot plays around bad luck, and that it notices when a battle goes in circles.
#include <cstdio>

#include "circles.h"
#include "luck.h"
#include "settings.h"

static int failures = 0;
static void check(bool ok, const char* what) {
    if (ok) return;
    std::printf("FAILED: %s\n", what);
    failures++;
}

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".";
    const Dex dex(root + "/data/gen9");
    const Simulator sim(dex);

    // From a ladder game: Cinderace can knock Primarina out with Pyro Ball, which can miss, or with a
    // sure move. If it doesn't work, Surf knocks Cinderace out.
    FullSet cinderace, primarina, kingambit;
    cinderace.species = "cinderace", cinderace.ability = "libero", cinderace.item = "heavydutyboots", cinderace.nature = "jolly";
    cinderace.evs = {0, 252, 0, 0, 4, 252}, cinderace.moves = {"pyroball", "uturn", "courtchange", "suckerpunch"};
    primarina.species = "primarina", primarina.ability = "torrent", primarina.item = "leftovers", primarina.nature = "modest";
    primarina.evs = {252, 0, 0, 252, 4, 0}, primarina.moves = {"surf", "moonblast", "psychicnoise", "flipturn"};
    kingambit.species = "kingambit", kingambit.ability = "supremeoverlord", kingambit.item = "leftovers", kingambit.nature = "adamant";
    kingambit.evs = {252, 252, 0, 0, 4, 0}, kingambit.moves = {"swordsdance", "kowtowcleave", "ironhead", "suckerpunch"};
    State s;
    for (Side& side : s.sides) {
        side.mons[1] = buildMon(dex, kingambit);
        side.active = 0;
    }
    s.sides[0].mons[0] = buildMon(dex, cinderace);
    s.sides[1].mons[0] = buildMon(dex, primarina);
    s.sides[1].mons[0].hp = 40;
    SearchOptions options;
    SearchResult result;
    const Choice pyroBall = Choice::move(0), uTurn = Choice::move(1), suckerPunch = Choice::move(3), surf = Choice::move(0);
    result.actions = {{pyroBall, 0.5, 0.75}, {suckerPunch, 0.3, 0.75}, {uTurn, 0.2, 0.75}};
    WorldResult theirs;
    theirs.world = s;
    theirs.actions = {{surf, 1, 0.25}};
    result.theirs = {theirs};
    const Dice risky = rollTheDice(sim, options, result, pyroBall), sure = rollTheDice(sim, options, result, suckerPunch);
    check(sure.unlucky > risky.unlucky + 0.10 && risky.unlucky < risky.usual, "a sure knockout is better than one that can miss, when unlucky");
    check(rollTheDice(sim, options, result, pyroBall).unlucky == risky.unlucky, "the same position gives the same answer");
    LuckGuard guard(sim, options);
    const BattleView anything(dex);
    check(guard.nudge(anything, result, result.actions[0]) == 0 && guard.nudge(anything, result, result.actions[1]) > 0, "the safe move gets a nudge");

    // Two Pokemon that switch back and forth.
    BattleView view(dex);
    for (const char* line : {"|poke|p1|Toxapex|", "|poke|p1|Weezing-Galar|", "|poke|p2|Gholdengo|", "|poke|p2|Cinderace|", "|start", "|switch|p1a: Toxapex|Toxapex|100/100",
                             "|switch|p2a: Cinderace|Cinderace|100/100", "|turn|1"}) view.handleLine(line);
    Circles circles;
    const ActionResult change{Choice::switchTo(1), 0.9, 0.69}, other{Choice::move(0), 0.1, 0.66};
    int turn = 1, firstStuck = 0;
    for (int round = 0; round < 14; round++)
        for (const bool away : {true, false}) {
            const int before = circles.visit(view);
            if (away && before > 0 && Circles::stuck(before, change) && !firstStuck) firstStuck = before;
            if (away) check(before == round, "every return is counted");
            for (const std::string& line : {std::string(away ? "|switch|p1a: Weezing|Weezing-Galar|100/100" : "|switch|p1a: Toxapex|Toxapex|100/100"),
                                            std::string(away ? "|switch|p2a: Gholdengo|Gholdengo|100/100" : "|switch|p2a: Cinderace|Cinderace|100/100"), std::string("|upkeep"), "|turn|" + std::to_string(++turn)})
                view.handleLine(line);
        }
    check(firstStuck == 10, "after ten times, it notices the circle");
    check(!Circles::worthIt(10, change, {other.choice, 0.1, 0.60}) && Circles::worthIt(26, change, {other.choice, 0.1, 0.60}), "the longer it goes on, the more it gives up");
    check(!Circles::worthIt(100, change, {other.choice, 0.1, 0.45}), "a tie is better than being behind");
    const int again = circles.visit(view);
    check(Circles::stuck(again, change), "it is still stuck here");
    check(!Circles::stuck(again, {change.choice, 0.9, 0.31}), "whoever is behind doesn't mind");
    view.handleLine("|-damage|p2a: Cinderace|90/100");
    check(circles.visit(view) == 0, "with less HP it is a new position");
    check(!Circles::stuck(20, other), "repeating a move uses up PP, so that is no circle");
    const Choice third = Choice::switchTo(2);
    check(Circles::insteadOf(10, change.choice, third) && !Circles::insteadOf(10, change.choice, change.choice), "first it tries anything else");
    check(!Circles::insteadOf(20, change.choice, third) && Circles::insteadOf(20, change.choice, other.choice), "later only moves");

    if (!failures) std::printf("luck and circles: all checks passed\n");
    return failures != 0;
}
