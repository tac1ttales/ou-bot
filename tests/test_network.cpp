// Checks that the network is even-handed, that the slopes used for learning are right, and
// that a network survives being saved.
#include <cmath>
#include <cstdio>
#include <filesystem>

#include "move_network.h"
#include "network_trainer.h"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAILED line %d: %s\n", __LINE__, #cond); failures++; } } while (0)

static double error(const Network& net, const NetworkInputs& in, double answer) {
    const double chance = 1 / (1 + std::exp(-static_cast<double>(net.lead(in))));
    return -(answer * std::log(chance) + (1 - answer) * std::log(1 - chance));
}

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".";
    const Dex dex(root + "/data/gen9");
    const Simulator sim(dex);
    const SetPredictor sets(dex);
    Rng rng(5);

    // Some positions from a real practice battle.
    Player player;
    player.iterations = 64;
    std::vector<Example> examples;
    duelBattle(sim, sets.randomTeam(rng), sets.randomTeam(rng), player, player, 0.1, 0, 3, &examples);
    CHECK(examples.size() > 10);

    Network net;
    net.formula = Weights();
    net.knowsLocks = true;
    for (size_t i = kFirstFact + kFormulaFacts; i < kWeights; i++) net.formula.points[i] = 0;
    for (const Example& e : examples)      // a new network has nothing to add to the formula
        CHECK(std::abs(net.evaluate(dex, e.state, Matchups(dex, e.state)) - evaluate(dex, e.state, net.formula, net.scale)) < 1e-4);

    float* numbers = reinterpret_cast<float*>(&net.table);
    for (size_t i = 0; i < Network::kNumbers; i++) numbers[i] = static_cast<float>((rng.unit() - 0.5) * 0.3);

    int checked = 0;
    for (const Example& e : examples) {
        const Matchups matchups(dex, e.state);
        const double chance = net.evaluate(dex, e.state, matchups);
        State turned = e.state;
        std::swap(turned.sides[0], turned.sides[1]);
        CHECK(std::abs(chance + net.evaluate(dex, turned, Matchups(dex, turned)) - 1) < 1e-4);

        // The slope says how the error reacts to a tiny change. Make one and see.
        NetworkInputs in{};
        net.look(dex, e.state, matchups, in);
        Network::Table slopes{};
        CHECK(std::abs(addSlopes(net, in, 0.7f, 1, slopes) - chance) < 1e-4);
        for (int k = 0; k < 40; k++) {
            const size_t i = static_cast<size_t>(rng.below(static_cast<int>(Network::kNumbers)));
            const float before = numbers[i], tiny = 0.002f;
            numbers[i] = before + tiny;
            const double up = error(net, in, 0.7);
            numbers[i] = before - tiny;
            const double down = error(net, in, 0.7);
            numbers[i] = before;
            const double expected = (up - down) / (2 * tiny), found = reinterpret_cast<const float*>(&slopes)[i];
            // Where an output is about to reach 0 the two may differ, so allow a few misses.
            checked++;
            if (std::abs(expected - found) > 0.02 + 0.05 * std::abs(expected)) checked -= 50;
        }
    }
    CHECK(checked > 0);

    // Using the memory of an earlier position again must not change anything.
    for (size_t k = 0; k < examples.size(); k++) {
        const State &before = examples[k / 8 * 8].state, &now = examples[k].state;
        const Matchups matchups(dex, before);
        CHECK(std::abs(net.evaluate(dex, now, matchups) - net.evaluate(dex, now, matchups, net.remember(dex, before, matchups).get())) < 1e-5);
    }

    const std::string path = (std::filesystem::temp_directory_path() / "oubot_test_network.txt").string();
    net.save(path, "test");
    const Network again = Network::load(path);
    for (const Example& e : examples) {
        const Matchups matchups(dex, e.state);
        CHECK(std::abs(net.evaluate(dex, e.state, matchups) - again.evaluate(dex, e.state, matchups)) < 1e-3);
    }
    std::filesystem::remove(path);
    // The move network: starts as the human guide, and its slopes are right too.
    HumanModel people;
    people.load(dex, root + "/data/human/gen9ou/human_model.txt");
    MoveNetwork moves;
    float* moveNumbers = reinterpret_cast<float*>(&moves.table);
    std::vector<MoveLesson> lessons;
    for (const Example& e : examples) {
        const ChoiceList choices = sim.legalChoices(e.state, 0);
        if (choices.count < 2) continue;
        const std::vector<double> usual = people.chances(sim, e.state, 0, choices, kStrongRating);
        MoveLesson lesson{MoveNetwork::ask(sim, people, e.state, 0, choices), {}, false};
        const std::array<float, 14> chances = moves.answer(lesson.question);
        for (size_t c = 0; c < usual.size(); c++) CHECK(std::abs(chances[c] - usual[c]) < 1e-4);
        lesson.share[0] = 0.75f;
        lesson.share[1] = 0.25f;
        lessons.push_back(lesson);
    }
    CHECK(lessons.size() > 5);
    for (size_t i = 0; i < MoveNetwork::kNumbers; i++) moveNumbers[i] = static_cast<float>((rng.unit() - 0.5) * 0.3);
    int close = 0, tried = 0;
    for (const MoveLesson& lesson : lessons) {
        MoveNetwork::Table slopes{}, unused{};
        addMoveSlopes(moves, lesson, 1, slopes);
        for (int k = 0; k < 40; k++, tried++) {
            const size_t i = static_cast<size_t>(rng.below(static_cast<int>(MoveNetwork::kNumbers)));
            const float before = moveNumbers[i], tiny = 0.002f;
            moveNumbers[i] = before + tiny;
            const double up = addMoveSlopes(moves, lesson, 1, unused);
            moveNumbers[i] = before - tiny;
            const double down = addMoveSlopes(moves, lesson, 1, unused);
            moveNumbers[i] = before;
            const double expected = (up - down) / (2 * tiny), found = reinterpret_cast<const float*>(&slopes)[i];
            close += std::abs(expected - found) <= 0.02 + 0.05 * std::abs(expected);
        }
    }
    CHECK(close >= tried * 98 / 100);
    moves.save(path, "test");
    const MoveNetwork movesAgain = MoveNetwork::load(path);
    for (const MoveLesson& lesson : lessons)
        for (size_t c = 0; c < static_cast<size_t>(lesson.question.count); c++) CHECK(std::abs(moves.answer(lesson.question)[c] - movesAgain.answer(lesson.question)[c]) < 1e-3);
    std::filesystem::remove(path);

    std::printf(failures ? "%d checks failed\n" : "all network checks passed\n", failures);
    return failures != 0;
}
