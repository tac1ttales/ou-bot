// Checks that the bot sees through Zoroark's disguise. See docs/disguise.md.
//   test_disguise <repository folder>
#include <cmath>
#include <cstdio>

#include "battle_view.h"
#include "search.h"

static int failures = 0;
static void check(bool ok, const std::string& what) {
    if (ok) return;
    std::printf("FAILED: %s\n", what.c_str());
    failures++;
}

struct Battle {
    const Dex& dex;
    const SetPredictor& sets;
    BattleView view;
    Rng rng{5};

    // Our Zamazenta against six of theirs. The first name is what comes in.
    Battle(const Dex& data, const SetPredictor& guesser, const std::vector<std::string>& theirs) : dex(data), sets(guesser), view(data) {
        FullSet ours;
        ours.species = "zamazenta";
        ours.item = "leftovers";
        ours.ability = "dauntlessshield";
        ours.moves = {"closecombat", "crunch", "icefang", "bodypress"};
        ours.evs = {0, 252, 0, 0, 4, 252};
        view.setOwnTeam({ours});
        // Five healthy teammates, so that there is something left to win.
        std::string pokemon = R"({"ident":"p1: Zamazenta","details":"Zamazenta","condition":"325/325","active":true,"teraType":"Steel",
            "stats":{"atk":339,"def":266,"spa":127,"spd":267,"spe":374},"moves":["closecombat","crunch","icefang","bodypress"],"baseAbility":"dauntlessshield","item":"leftovers"})";
        for (const char* name : {"Clefable", "Garchomp", "Gholdengo", "Rotom-Wash", "Skarmory"})
            pokemon += std::string(R"(,{"ident":"p1: )") + name + R"(","details":")" + name + R"(","condition":"300/300","active":false,"teraType":"Fairy",
            "stats":{"atk":200,"def":200,"spa":200,"spd":200,"spe":200},"moves":["protect","rest","sleeptalk","toxic"],"baseAbility":"","item":"leftovers"})";
        view.setRequest(Json::parse(R"({"side":{"id":"p1","pokemon":[)" + pokemon + "]}}"));
        play({"|poke|p1|Zamazenta|"});
        for (const std::string& name : theirs) play({"|poke|p2|" + name + "|"});
        play({"|start", "|switch|p1a: Zamazenta|Zamazenta|325/325"});
        comesIn(theirs[0]);
        play({"|turn|1"});
    }
    void play(const std::vector<std::string>& lines) { for (const std::string& line : lines) view.handleLine(line); }
    void comesIn(const std::string& name, const std::string& hp = "100/100") { play({"|switch|p2a: " + name + "|" + name + "|" + hp}); }
    double disguised() { view.studyClues(sets, rng, {}); return view.disguised(); }
    const SeenMon& mon(const std::string& species) const {
        for (const SeenMon& m : view.side(1).mons) if (m.seen.species == species) return m;
        return view.side(1).mons.at(0);
    }
    std::string best(const Simulator& sim) {
        SearchOptions options;
        options.threads = 1;
        options.worldsPerThread = 24;
        options.iterations = 400;
        const SearchResult result = search(sim, [&](Rng& r) { return view.sampleWorld(sets, r); }, options);
        const Choice choice = result.actions.at(0).choice;
        return choice.isMove() ? view.ownTeam()[0].moves.at(static_cast<size_t>(choice.slot())) : "switch";
    }
};

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".";
    const Dex dex(root + "/data/gen9");
    const SetPredictor sets(dex);
    const Simulator sim(dex);
    const std::vector<std::string> bench = {"Great Tusk", "Corviknight", "Dragapult", "Toxapex"};

    // --- the battle that started this: Close Combat does nothing. Which Pokemon it looks like doesn't matter ---
    for (const char* name : {"Ursaluna", "Snorlax", "Kingambit", "Tyranitar", "Blissey", "Maushold", "Ting-Lu", "Porygon2", "Hydreigon", "Heatran", "Weavile", "Archaludon", "Darkrai", "Glaceon"}) {
        std::vector<std::string> team = {name, "Zoroark-Hisui"};
        team.insert(team.end(), bench.begin(), bench.end());
        Battle battle(dex, sets, team);
        const double before = battle.disguised();
        const std::string first = battle.best(sim);
        battle.play({std::string("|move|p1a: Zamazenta|Close Combat|p2a: ") + name, std::string("|-immune|p2a: ") + name, "|", "|upkeep", "|turn|2"});
        const double after = battle.disguised();
        const std::string then = battle.best(sim);
        std::printf("%-12s disguise %2.0f%%, after the immunity %3.0f%%.  Best move %s, then %s\n", name, 100 * before, 100 * after, first.c_str(), then.c_str());
        check(before > 0.02 && before < 0.5, std::string(name) + " could be Zoroark, but probably isn't");
        check(after > 0.95, std::string("only Zoroark explains why Close Combat fails against ") + name);
        check(then != "closecombat" && then != "bodypress", std::string("no more Fighting moves into ") + name);
        check(!battle.view.findings().empty(), "and the bot says so");
    }

    // --- without a Zoroark there is no disguise ---
    Battle honest(dex, sets, {"Ursaluna", "Gholdengo", "Great Tusk", "Corviknight", "Dragapult", "Toxapex"});
    check(honest.disguised() == 0, "no Zoroark, no disguise");

    const std::vector<std::string> team = {"Ursaluna", "Zoroark-Hisui", "Great Tusk", "Corviknight", "Dragapult", "Toxapex"};
    // --- a move that Ursaluna can't learn ---
    Battle move(dex, sets, team);
    move.play({"|move|p2a: Ursaluna|Bitter Malice|p1a: Zamazenta", "|-damage|p1a: Zamazenta|250/325", "|", "|upkeep", "|turn|2"});
    check(move.disguised() > 0.99, "Ursaluna can't learn Bitter Malice");

    // --- a hit that doesn't break the disguise: there is none ---
    Battle hit(dex, sets, team);
    hit.play({"|move|p1a: Zamazenta|Crunch|p2a: Ursaluna", "|-damage|p2a: Ursaluna|70/100", "|", "|upkeep", "|turn|2"});
    check(hit.disguised() == 0, "a hit would have broken the disguise");

    // --- the disguise breaks: HP and moves belong to Zoroark, and the real Ursaluna is still healthy ---
    Battle broken(dex, sets, team);
    broken.play({"|move|p2a: Ursaluna|Hyper Voice|p1a: Zamazenta", "|-damage|p1a: Zamazenta|250/325", "|move|p1a: Zamazenta|Crunch|p2a: Ursaluna", "|-supereffective|p2a: Ursaluna",
                 "|-damage|p2a: Ursaluna|20/100", "|replace|p2a: Zoroark|Zoroark-Hisui, M", "|-end|p2a: Zoroark|Illusion", "|", "|upkeep", "|turn|2"});
    const SeenMon &zoroark = broken.mon("zoroarkhisui"), &ursaluna = broken.mon("ursaluna");
    check(std::abs(zoroark.hp - 0.2) < 0.01 && zoroark.seen.moves == std::vector<std::string>{"hypervoice"}, "Zoroark has the HP and the move");
    check(ursaluna.hp == 1 && ursaluna.seen.moves.empty() && !ursaluna.revealed, "Ursaluna has done nothing yet");
    check(broken.view.side(1).active == static_cast<int>(&zoroark - broken.view.side(1).mons.data()), "Zoroark is on the field");

    // --- it leaves in disguise, hurt by poison. Later its HP gives it away, and the real one as well ---
    Battle left(dex, sets, team);
    left.play({"|-status|p2a: Ursaluna|tox", "|-damage|p2a: Ursaluna|94/100 tox|[from] psn", "|", "|upkeep", "|turn|2"});
    left.disguised();
    left.comesIn("Corviknight");
    left.play({"|", "|upkeep", "|turn|3"});
    left.disguised();
    left.comesIn("Ursaluna");
    left.play({"|", "|upkeep", "|turn|4"});
    const double either = left.disguised();
    check(either > 0.2 && either < 0.8, "one of the two Ursalunas was Zoroark, but which one isn't clear yet");
    left.play({"|move|p2a: Ursaluna|Headlong Rush|p1a: Zamazenta", "|-damage|p1a: Zamazenta|250/325", "|", "|upkeep", "|turn|5"});
    check(left.disguised() < 0.01, "Zoroark can't learn Headlong Rush, so this is the real one");
    check(left.mon("ursaluna").hp == 1 && left.mon("ursaluna").status == Status::None, "it was never poisoned");
    check(left.mon("zoroarkhisui").status == Status::Toxic && std::abs(left.mon("zoroarkhisui").hp - 0.94) < 0.01, "so Zoroark was, before");

    // --- once the order of their team is clear, so is the disguise: Illusion copies the last healthy one ---
    broken.comesIn("Great Tusk");
    broken.play({"|", "|upkeep", "|turn|3"});
    broken.comesIn("Corviknight", "20/100");
    check(broken.disguised() > 0.95, "Corviknight can't come in with Zoroark's HP");

    // --- switched off, nothing changes ---
    Battle off(dex, sets, team);
    off.play({"|move|p2a: Ursaluna|Bitter Malice|p1a: Zamazenta", "|-damage|p1a: Zamazenta|250/325", "|", "|upkeep", "|turn|2"});
    off.view.studyClues(sets, off.rng, {true, false});
    check(off.view.disguised() == 0, "with --surprises no, everybody is what they look like");

    if (failures == 0) std::printf("disguise: all checks passed\n");
    return failures ? 1 : 0;
}
