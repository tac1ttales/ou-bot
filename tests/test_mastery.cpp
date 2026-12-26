// Checks practicing with single teams and learning from lost battles.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>

#include "mastery.h"
#include "search.h"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAILED line %d: %s\n", __LINE__, #cond); failures++; } } while (0)

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".";
    const Dex dex(root + "/data/gen9");
    const Simulator sim(dex);
    const SetPredictor sets(dex);
    const Weights hand;
    Rng rng(7);
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "oubot_test_mastery";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);

    const std::vector<FullSet> a = sets.randomTeam(rng), b = sets.randomTeam(rng);
    State s;
    for (size_t i = 0; i < 6; i++) { s.sides[0].mons[i] = buildMon(dex, a[i]); s.sides[1].mons[i] = buildMon(dex, b[i]); }
    sim.step(s, Choice::switchTo(0), Choice::switchTo(1), rng);

    {   // Without anything learned, a practiced team is judged like any other.
        Mastery m;
        CHECK(std::abs(evaluate(dex, s, *m.judge(dex, hand), 90) - evaluate(dex, s, hand, 90)) < 1e-9);
        // An important Pokemon of ours raises our chances, one of theirs lowers them.
        m.mine[speciesOf(dex, {a[3]})[0]] = {20, 10};
        const double more = evaluate(dex, s, *m.judge(dex, hand), 90);
        CHECK(more > evaluate(dex, s, hand, 90));
        State hurt = s;
        hurt.sides[0].mons[3].hp = 0;
        CHECK(std::abs(evaluate(dex, hurt, *m.judge(dex, hand), 90) - evaluate(dex, hurt, hand, 90)) < 1e-9);
        m.foes[speciesOf(dex, {b[2]})[0]] = {15, 0};
        CHECK(evaluate(dex, s, *m.judge(dex, hand), 90) < more);
        // The search uses it too: with a hopeless judge every choice looks bad.
        SearchOptions o;
        o.threads = o.worldsPerThread = 1;
        o.iterations = 200;
        o.weights = hand;
        m.ours.fill(-1000);
        o.team = m.judge(dex, hand);
        CHECK(search(sim, [&](Rng&) { return s; }, o).actions.at(0).value < 0.05);
    }
    {   // The order of the team doesn't matter for recognizing it.
        std::vector<FullSet> mixed = a;
        std::reverse(mixed.begin(), mixed.end());
        CHECK(speciesOf(dex, a) == speciesOf(dex, mixed));
        CHECK(speciesOf(dex, a) != speciesOf(dex, b));
    }
    {   // What was learned about a playstyle helps every team of that style, unless the team has its own.
        const Playstyle style = playstyleOf(dex, a), other = style == Playstyle::Stall ? Playstyle::Rain : Playstyle::Stall;
        Mastery general, own;
        general.name = "general";
        general.style = style;
        std::vector<Mastery> all{general};
        CHECK(findMastery(dex, all, a) == &all[0]);
        all[0].style = other;
        CHECK(!findMastery(dex, all, a));
        all[0].style = style;
        own.name = "own";
        own.species = speciesOf(dex, a);
        all.push_back(own);
        CHECK(findMastery(dex, all, a) == &all[1]);
        CHECK(!findMastery(dex, {}, a));

        SearchOptions search;
        search.weights = hand;
        search.iterations = 64;
        PracticeOptions o;
        o.games = 20;
        o.rounds = 1;
        o.threads = 1;
        o.study.turns = 0;
        const Mastery m = practiceStyle(sim, Playstyle::Stall, {a, b}, {a, b}, search, o);
        CHECK(m.name == "stall" && m.style == Playstyle::Stall && m.species.empty() && m.games == 20 && m.mine.size() > 6);
        const std::string path = (folder / "stall.txt").string();
        saveMastery(path, m);
        CHECK(loadMastery(path).style == Playstyle::Stall && loadMastery(path).mine.size() == m.mine.size());
        std::filesystem::remove(path);
    }
    {   // Practice, saving and loading. The same seed gives the same result.
        SearchOptions search;
        search.weights = hand;
        search.iterations = 64;
        PracticeOptions o;
        o.games = 60;
        o.threads = 1;
        o.study = {2, 4};
        const Mastery m = practiceTeam(sim, "test", a, {b}, search, o), again = practiceTeam(sim, "test", a, {b}, search, o);
        CHECK(m.games == 120 && m.lessons > 0 && m.mine.size() == 6 && m.foes.size() == 6);
        CHECK(m.ours == again.ours && m.ours != Mastery().ours);
        saveMastery((folder / "test.txt").string(), m);
        const std::vector<Mastery> all = loadMasteries(folder.string());
        CHECK(all.size() == 1 && all[0].name == "test" && all[0].species == m.species && all[0].games == 120 && all[0].lessons == m.lessons);
        for (size_t i = 0; i < kWeights; i++) CHECK(std::abs(all[0].ours[i] - m.ours[i]) < 0.006);
        CHECK(std::abs(all[0].foes.begin()->second.hp - m.foes.begin()->second.hp) < 0.006);
        // With hidden sets it learns something else, because both players have to guess.
        o.sets = &sets;
        const Mastery guessed = practiceTeam(sim, "test", a, {b}, search, o);
        CHECK(guessed.games == 120 && guessed.lessons > 0 && guessed.ours != m.ours);
        std::vector<Moment> moments;
        masteryGame(sim, a, b, nullptr, search, 5, &sets, nullptr, &moments);
        CHECK(!moments.empty() && moments[0].worlds.size() == 4);
        // Our own side is never guessed, and neither is their species and share of HP.
        for (const Moment& at : moments)
            for (const State& w : at.worlds)
                for (size_t i = 0; i < 6; i++) {
                    const Mon &x = w.sides[0].mons[i], &y = at.worlds[0].sides[0].mons[i];
                    CHECK(x.hp == y.hp && x.item == y.item && x.moves[3].id == y.moves[3].id);
                    CHECK(w.sides[1].mons[i].species == at.worlds[0].sides[1].mons[i].species && w.sides[1].mons[i].alive() == at.worlds[0].sides[1].mons[i].alive());
                }
        // When scouting, one search holds all the guesses, and it gets all the steps of the choice.
        search.scout = 8;
        moments.clear();
        masteryGame(sim, a, b, nullptr, search, 5, &sets, nullptr, &moments);
        CHECK(!moments.empty() && moments[0].worlds.size() == 8);
        search.scout = 0;
        o.stopping = [] { return true; };
        CHECK(practiceTeam(sim, "test", a, {b}, search, o).games == 0);
        CHECK(loadMasteries((folder / "missing").string()).empty());
    }
    {   // Turning points: the biggest drops first, small ones not at all.
        std::vector<Moment> moments(5);
        const double chances[] = {0.6, 0.59, 0.3, 0.25, 0.1};
        for (size_t i = 0; i < 5; i++) moments[i].winChance = chances[i];
        CHECK((turningPoints(moments, 2) == std::vector<size_t>{1, 3}));
        CHECK((turningPoints(moments, 9) == std::vector<size_t>{1, 3, 4, 2}));
    }
    {   // A long look at a moment. Giving up the best move costs something, playing it doesn't.
        Moment m;
        m.worlds = {s, s};
        m.winChance = 0.99;
        SearchOptions o;
        o.iterations = 256;
        o.weights = hand;
        const std::vector<Finding> first = studyLoss(sim, {m}, o, {1, 4});
        CHECK(first.size() == 1 && first[0].truth > 0 && first[0].truth < 1);
        if (!first.empty()) {
            m.played = first[0].better;
            const std::vector<Finding> second = studyLoss(sim, {m}, o, {1, 4});
            CHECK(second.size() == 1 && second[0].cost == 0);
        }
    }
    {   // A lesson survives saving, and a half-written line is skipped.
        LossLesson l;
        l.team = speciesOf(dex, a);
        l.turn = 14;
        l.mine = "kingambit";
        l.theirs = "greattusk";
        l.played = "swordsdance";
        l.better = "switch:gholdengo";
        l.truth = 0.25;
        l.facts = factsOf(dex, s, hand);
        const std::string path = (folder / "lessons.txt").string();
        appendLessons(path, {l, l});
        std::ofstream(path, std::ios::app) << "turn 3 kingambit greattusk suckerpunch kow";
        const auto loaded = loadLessons(path);
        CHECK(loaded.size() == 2 && loaded[1].team == l.team && loaded[1].better == l.better && loaded[1].truth == 0.25);
        CHECK(loaded.size() == 2 && loaded[1].facts.size() == l.facts.size() && loaded[1].facts.back().first == l.facts.back().first);
    }
    {   // Twenty lost battles in which their second Pokemon was worse for us than we thought.
        const std::string villain = speciesOf(dex, {b[1]})[0];
        LossLesson l;
        l.team = speciesOf(dex, a);
        l.truth = 0.2;
        l.facts = {{"foe." + villain + ".alive", -1.0f}};
        Mastery m, other;
        m.species = l.team;
        other.species = speciesOf(dex, b);
        const std::vector<LossLesson> lessons(20, l);
        correct(m, lessons, hand, 90);
        CHECK(m.lessons == 20 && m.foes[villain].alive > 5 && std::abs(m.foes[villain].hp) < 1e-6 && std::abs(m.ours[0]) < 1e-6);
        correct(other, lessons, hand, 90);      // about another team
        CHECK(other.lessons == 0 && other.foes.empty());
    }
    std::filesystem::remove_all(folder);
    std::printf(failures ? "%d checks failed\n" : "all mastery checks passed\n", failures);
    return failures != 0;
}
