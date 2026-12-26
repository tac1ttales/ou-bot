// Checks that the bot notices when something doesn't go as expected. See docs/surprises.md.
//   test_surprises <repository folder>
#include <cmath>
#include <cstdio>
#include <functional>

#include "battle_view.h"

static int failures = 0;
static void check(bool ok, const char* what) {
    if (ok) return;
    std::printf("FAILED: %s\n", what);
    failures++;
}

struct Battle {
    const SetPredictor& sets;
    BattleView view;
    Rng rng{5};

    Battle(const Dex& dex, const SetPredictor& guesser, const char* species, const char* name, std::vector<std::string> moves, const std::string& theirs) : sets(guesser), view(dex) {
        FullSet ours;
        ours.species = species;
        ours.item = "heavydutyboots";
        ours.ability = dex.species(dex.speciesIndex(species)).abilities[0];
        ours.moves = std::move(moves);
        ours.evs = {252, 0, 0, 4, 0, 252};
        view.setOwnTeam({ours});
        view.setRequest(Json::parse(R"({"side":{"id":"p1","pokemon":[]}})"));
        play({std::string("|poke|p1|") + name + "|", "|poke|p2|" + theirs + "|", "|start", std::string("|switch|p1a: ") + name + "|" + name + "|300/300",
              "|switch|p2a: " + theirs + "|" + theirs + "|100/100", "|turn|1"});
    }
    void play(const std::vector<std::string>& lines) { for (const std::string& line : lines) view.handleLine(line); }
    // The share of the guesses for which this is true.
    double share(const std::function<bool(const FullSet&)>& test) {
        view.studyClues(sets, rng, {});
        double n = 0;
        const auto& likely = view.side(1).mons[0].likelySets;
        for (const FullSet& set : likely) n += test(set);
        return likely.empty() ? -1 : n / static_cast<double>(likely.size());
    }
    double item(const std::string& id) { return share([&](const FullSet& set) { return set.item == id; }); }
    double ability(const std::string& id) { return share([&](const FullSet& set) { return set.ability == id; }); }
    void say(const char* what, double share) const {
        std::printf("%-55s %3.0f%%", what, 100 * share);
        for (const std::string& finding : view.findings()) std::printf("  \"%s\"", finding.c_str());
        std::printf("\n");
    }
};

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".";
    const Dex dex(root + "/data/gen9");
    const SetPredictor sets(dex);
    const Simulator sim(dex);

    // --- a poisoned Clefable that never loses HP ---
    {
        const std::vector<std::string> poisoned = {"|move|p1a: Toxapex|Toxic|p2a: Clefable", "|-status|p2a: Clefable|tox", "|", "|-damage|p2a: Clefable|94/100 tox|[from] psn", "|upkeep", "|turn|2"};
        Battle hurt(dex, sets, "toxapex", "Toxapex", {"toxic"}, "Clefable");
        hurt.play(poisoned);
        check(hurt.view.side(1).mons[0].seen.ability.empty() && hurt.view.side(1).mons[0].seen.notAbilities.count("magicguard"), "poison that hurts rules out Magic Guard");
        Battle guard(dex, sets, "toxapex", "Toxapex", {"toxic"}, "Clefable");
        guard.play({poisoned[0], poisoned[1], "|", "|upkeep", "|turn|2"});
        check(guard.view.side(1).mons[0].seen.ability == "magicguard", "poison that doesn't hurt means Magic Guard");
        Battle orb(dex, sets, "toxapex", "Toxapex", {"surf"}, "Clefable");
        orb.play({"|move|p1a: Toxapex|Surf|p2a: Clefable", "|-damage|p2a: Clefable|80/100", "|", "|-status|p2a: Clefable|tox|[from] item: Toxic Orb", "|upkeep", "|turn|2"});
        check(orb.view.side(1).mons[0].seen.ability.empty(), "a Toxic Orb works too late in the turn to hurt");
        // The rocks do nothing to a Clefable without an item.
        Battle rocks(dex, sets, "toxapex", "Toxapex", {"knockoff"}, "Clefable");
        rocks.play({"|move|p1a: Toxapex|Knock Off|p2a: Clefable", "|-damage|p2a: Clefable|90/100", "|-enditem|p2a: Clefable|Leftovers|[from] move: Knock Off|[of] p1a: Toxapex", "|-sidestart|p2: x|move: Stealth Rock", "|", "|upkeep", "|turn|2",
                    "|switch|p2a: Dondozo|Dondozo|100/100", "|-damage|p2a: Dondozo|88/100|[from] Stealth Rock", "|", "|upkeep", "|turn|3", "|switch|p2a: Clefable|Clefable|90/100", "|", "|upkeep", "|turn|4"});
        check(rocks.view.side(1).mons[0].seen.ability == "magicguard", "without an item, only Magic Guard stops Stealth Rock");
    }
    // --- what a rest on the bench did ---
    {
        const std::vector<std::string> away = {"|move|p1a: Toxapex|Surf|p2a: Hydrapple", "|-damage|p2a: Hydrapple|50/100", "|", "|upkeep", "|turn|2", "|switch|p2a: Dondozo|Dondozo|100/100", "|", "|upkeep", "|turn|3"};
        Battle healed(dex, sets, "toxapex", "Toxapex", {"surf"}, "Hydrapple"), same(dex, sets, "toxapex", "Toxapex", {"surf"}, "Hydrapple");
        healed.play(away);
        healed.play({"|switch|p2a: Hydrapple|Hydrapple|83/100"});
        check(healed.view.side(1).mons[0].seen.ability == "regenerator", "a third more HP means Regenerator");
        same.play(away);
        same.play({"|switch|p2a: Hydrapple|Hydrapple|50/100"});
        check(same.view.side(1).mons[0].seen.notAbilities.count("regenerator") && same.view.side(1).mons[0].seen.ability.empty(), "no HP back rules out Regenerator");
    }

    // --- the battle that started this: Nuzzle does nothing but damage ---
    const std::vector<std::string> nuzzle = {"|move|p1a: Hatterene|Nuzzle|p2a: Hatterene", "|-damage|p2a: Hatterene|96/100", "|", "|upkeep", "|turn|2"};
    Battle cloak(dex, sets, "hatterene", "Hatterene", {"nuzzle", "drainingkiss"}, "Hatterene");
    cloak.play(nuzzle);
    double share = cloak.item("covertcloak");
    cloak.say("Covert Cloak after one Nuzzle that didn't paralyze", share);
    check(share > 0.15, "a missing paralysis means Covert Cloak");
    check(!cloak.view.findings().empty(), "and the bot says so");
    cloak.play({nuzzle[0], "|-damage|p2a: Hatterene|92/100", "|", "|upkeep", "|turn|3"});
    share = cloak.item("covertcloak");
    cloak.say("Covert Cloak after two of them", share);
    check(share > 0.95, "the second time leaves little doubt");
    check(cloak.item("leftovers") == 0, "it didn't heal at the end of the turn, so no Leftovers");

    Battle normal(dex, sets, "hatterene", "Hatterene", {"nuzzle"}, "Hatterene");
    normal.play({nuzzle[0], nuzzle[1], "|-status|p2a: Hatterene|par", "|", "|upkeep", "|turn|2"});
    share = normal.item("covertcloak");
    normal.say("Covert Cloak after a Nuzzle that did paralyze", share);
    check(share == 0, "paralysis rules it out");
    check(normal.view.findings().empty(), "nothing unexpected, nothing to say");

    // --- a miss ---
    Battle missed(dex, sets, "hatterene", "Hatterene", {"nuzzle"}, "Hatterene");
    missed.play({"|move|p1a: Hatterene|Nuzzle|p2a: Hatterene|[miss]", "|-miss|p1a: Hatterene|p2a: Hatterene", "|", "|upkeep", "|turn|2"});
    check(missed.view.side(1).mons[0].outcomes.empty(), "a miss says nothing about their set");

    // --- a rare item, not in any list for this Pokemon ---
    Battle rare(dex, sets, "hatterene", "Hatterene", {"nuzzle"}, "Kingambit");
    rare.play({"|move|p1a: Hatterene|Nuzzle|p2a: Kingambit", "|-damage|p2a: Kingambit|96/100", "|", "|upkeep", "|turn|2",
               "|move|p1a: Hatterene|Nuzzle|p2a: Kingambit", "|-damage|p2a: Kingambit|92/100", "|", "|upkeep", "|turn|3"});
    share = rare.item("covertcloak");
    rare.say("Covert Cloak on Kingambit after two Nuzzles", share);
    check(share > 0.8, "an item that isn't in our lists for this Pokemon is found");

    // --- our attack makes contact and nothing hurts us: no Rocky Helmet. And the other way around ---
    Battle helmet(dex, sets, "greattusk", "Great Tusk", {"icespinner"}, "Corviknight");
    helmet.play({"|move|p1a: Great Tusk|Ice Spinner|p2a: Corviknight", "|-damage|p2a: Corviknight|80/100", "|", "|-heal|p2a: Corviknight|86/100|[from] item: Leftovers", "|upkeep", "|turn|2"});
    check(helmet.item("rockyhelmet") == 0, "no recoil, no Rocky Helmet");

    // --- they attack without losing HP: no Life Orb ---
    Battle orb(dex, sets, "dondozo", "Dondozo", {"wavecrash"}, "Darkrai");
    const double before = orb.share([](const FullSet&) { return true; });
    check(before == -1, "without a clue there is nothing to study");
    orb.play({"|move|p2a: Darkrai|Dark Pulse|p1a: Dondozo", "|-damage|p1a: Dondozo|220/300", "|", "|upkeep", "|turn|2"});
    check(orb.item("lifeorb") == 0, "an attack without a price is no Life Orb");

    // --- nothing explains it: the bot expects it again, more surely each time, until it works ---
    Battle strange(dex, sets, "gholdengo", "Gholdengo", {"thunderwave", "shadowball"}, "Dondozo");
    const std::vector<std::string> nothing = {"|move|p1a: Gholdengo|Thunder Wave|p2a: Dondozo", "|", "|upkeep", "|turn|2"};
    strange.play(nothing);
    strange.play(nothing);
    const int wave = dex.moveIndex("thunderwave");
    strange.view.studyClues(sets, strange.rng, {});
    const OddMoves& odd = strange.view.side(1).mons[0].likelyOdd.at(0);
    check(odd.count(wave) && odd.at(wave).times == 2 && odd.at(wave).effect == Mon::Odd::NoEffect, "two failures in a row are counted");
    strange.say("Thunder Wave that fails for no reason", 0);
    strange.play({nothing[0], "|-status|p2a: Dondozo|par", "|", "|upkeep", "|turn|4"});
    strange.view.studyClues(sets, strange.rng, {});
    check(!strange.view.side(1).mons[0].likelyOdd.at(0).count(wave), "once it works, the bot trusts it again");

    // --- the simulator plays along ---
    State s;
    s.sides[0].active = s.sides[1].active = 0;
    FullSet gholdengo, dondozo;
    gholdengo.species = "gholdengo"; gholdengo.moves = {"thunderwave"}; gholdengo.ability = "goodasgold";
    dondozo.species = "dondozo"; dondozo.moves = {"rest"}; dondozo.ability = "unaware";
    s.sides[0].mons[0] = buildMon(dex, gholdengo);
    s.sides[1].mons[0] = buildMon(dex, dondozo);
    auto paralyzes = [&] {
        Rng rng(1);
        int n = 0;
        for (int i = 0; i < 50; i++) { State t = s; sim.performMove(t, 0, wave, false, rng); n += t.sides[1].mon().status == Status::Paralysis; }
        return n;
    };
    check(paralyzes() > 35, "Thunder Wave normally works");
    s.sides[1].mon().oddMove = static_cast<int16_t>(wave);
    s.sides[1].mon().odd = Mon::Odd::NoEffect;
    check(paralyzes() == 0, "and not when we expect it to fail");

    // --- a hidden ability explains a surprise ---
    Battle hidden(dex, sets, "hatterene", "Hatterene", {"nuzzle"}, "Hatterene");
    hidden.play({"|move|p1a: Hatterene|Thunder Wave|p2a: Hatterene", "|move|p2a: Hatterene|Thunder Wave|p1a: Hatterene|[from] ability: Magic Bounce", "|", "|upkeep", "|turn|2"});
    check(hidden.view.side(1).mons[0].seen.ability == "magicbounce" && hidden.view.side(1).mons[0].outcomes.empty(), "a move that is sent back shows Magic Bounce");

    // --- after a Trick, it holds our item, and what we got was its own ---
    Battle trick(dex, sets, "gholdengo", "Gholdengo", {"trick"}, "Hatterene");
    trick.play({"|move|p1a: Gholdengo|Trick|p2a: Hatterene", "|-activate|p1a: Gholdengo|move: Trick|[of] p2a: Hatterene", "|-item|p2a: Hatterene|Choice Scarf|[from] move: Trick",
                "|-item|p1a: Gholdengo|Covert Cloak|[from] move: Trick", "|", "|upkeep", "|turn|2"});
    check(trick.view.side(1).mons[0].seen.item == "choicescarf" && trick.view.broughtBy(1)[0].seen.item == "covertcloak", "we remember the item that it brought, not the one that we gave it");
    check(cloak.view.broughtBy(1)[0].seen.item == "covertcloak", "and one that we are sure about without having seen it");

    // --- the same position again and again ---
    Battle circle(dex, sets, "hatterene", "Hatterene", {"nuzzle"}, "Landorus-Therian");
    FullSet lando;
    lando.species = "landorustherian"; lando.moves = {"earthquake", "uturn"}; lando.ability = "intimidate";
    FullSet hat;
    hat.species = "hatterene"; hat.moves = {"nuzzle", "drainingkiss"}; hat.ability = "magicbounce";
    s.sides[0].mons[0] = buildMon(dex, hat);
    s.sides[1].mons[0] = buildMon(dex, lando);
    for (int turn = 2; turn < 6; turn++) {
        check(circle.view.timesTried(s, 0, Choice::move(0)) == turn - 2, "each try in the same position counts");
        circle.play({"|move|p1a: Hatterene|Nuzzle|p2a: Landorus", "|-immune|p2a: Landorus", "|move|p2a: Landorus|Protect|p2a: Landorus", "|", "|upkeep", "|turn|" + std::to_string(turn)});
    }
    check(circle.view.timesTried(s, 0, Choice::move(1)) == 0, "another move is still untried");
    circle.play({"|move|p1a: Hatterene|Draining Kiss|p2a: Landorus", "|-damage|p2a: Landorus|90/100", "|", "|upkeep", "|turn|6"});
    check(circle.view.timesTried(s, 0, Choice::move(0)) == 0, "a changed position starts from zero");

    std::printf(failures ? "%d checks failed\n" : "all checks passed\n", failures);
    return failures ? 1 : 0;
}
