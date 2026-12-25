// Checks that a guessed set never contradicts what we saw, even for unusual or unknown Pokemon.
#include <cstdio>
#include <filesystem>

#include "battle_view.h"
#include "set_predictor.h"

static int failures = 0;
static void check(bool ok, const char* what) {
    if (ok) return;
    std::printf("FAILED: %s\n", what);
    failures++;
}

static int speedOf(const Dex& dex, const FullSet& set) { return buildMon(dex, set).stats[SPE] * (set.item == "choicescarf" ? 3 : 2) / 2; }

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".";
    const Dex dex(root + "/data/gen9");
    const SetPredictor predictor(dex, false);   // only the written sets, so new statistics can't change the result
    Rng rng(7);

    // Great Tusk without a Choice Scarf can have any of these speeds, but common sets have only a few.
    Evidence tusk;
    tusk.species = "greattusk";
    tusk.item = "leftovers";
    for (int speed = 215; speed <= 295; speed += 10) {
        tusk.minSpeed = speed;
        tusk.maxSpeed = speed + 4;
        const FullSet set = predictor.sample(tusk, rng);
        const int got = speedOf(dex, set);
        int training = 0;
        for (int ev : set.evs) training += ev;
        check(got >= tusk.minSpeed && got <= tusk.maxSpeed, "a guess is as fast as what we saw");
        check(training <= 510, "a changed set stays within the training limit");
        check(set.item == "leftovers", "an item that we saw stays");
    }

    // Faster than it can be on its own: only a Choice Scarf explains that.
    tusk.item.clear();
    tusk.minSpeed = 400;
    tusk.maxSpeed = 100000;
    check(predictor.sample(tusk, rng).item == "choicescarf", "too fast means Choice Scarf");
    tusk.notChoice = true;
    check(predictor.sample(tusk, rng).item != "choicescarf", "no Choice Scarf after two different moves");

    // Nobody wrote a set for this one, and it isn't in the statistics.
    std::filesystem::current_path(root);   // the ladder statistics are looked up from here
    const SetPredictor withLadder(dex);
    Evidence unknown;
    unknown.species = "koraidon";
    const FullSet guess = withLadder.sample(unknown, rng);
    check(guess.moves.size() == 4, "an unknown Pokemon still gets four moves");
    check(!guess.ability.empty(), "an unknown Pokemon still gets its ability");

    // Both cost a ladder game: Fire Punch into a Flash Fire that had just been shown, and a revived
    // Kyurem that an older version still counted as fainted.
    BattleView view(dex);
    view.setRequest(Json::parse(R"({"side":{"id":"p2","pokemon":[]}})"));
    for (const char* line : {"|poke|p1|Ceruledge|", "|poke|p1|Kyurem|", "|poke|p1|Pawmot|", "|poke|p2|Dragonite|", "|start",
                             "|switch|p2a: Dragonite|Dragonite|100/100", "|switch|p1a: Ceruledge|Ceruledge|100/100", "|turn|1",
                             "|move|p2a: Dragonite|Fire Punch|p1a: Ceruledge", "|-start|p1a: Ceruledge|ability: Flash Fire",
                             "|turn|2", "|switch|p1a: Icy|Kyurem|100/100", "|-damage|p1a: Icy|0 fnt", "|faint|p1a: Icy"}) view.handleLine(line);
    check(view.side(0).mons[0].seen.ability == "flashfire", "an ability shown by its effect is remembered");
    check(view.side(0).mons[1].fainted, "a Pokemon without HP has fainted");
    for (const char* line : {"|switch|p1a: Pawmot|Pawmot|100/100", "|move|p1a: Pawmot|Revival Blessing|p1a: Pawmot",
                             "|-heal|p1: Icy|50/100|[from] move: Revival Blessing", "|switch|p1a: Icy|Kyurem|50/100"}) view.handleLine(line);
    check(!view.side(0).mons[1].fainted, "Revival Blessing brings a Pokemon back");
    const State world = view.sampleWatched(predictor, rng, [&](int side, size_t i) { return view.side(side).mons[i].seen; });
    check(world.sides[0].active >= 0 && world.sides[0].mon().hp * 2 >= world.sides[0].mon().maxhp - 1, "the search sees the revived Pokemon with half its HP");

    if (!failures) std::puts("All guess tests passed.");
    return failures != 0;
}
