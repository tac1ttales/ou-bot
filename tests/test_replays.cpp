// Checks how replays are read and what the model of human choices says. tests/replay.jsonl is a
// public ladder battle without its players' names.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>

#include "expectation.h"
#include "human_model.h"
#include "replay_reader.h"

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
    const SetPredictor sets(dex);
    Rng rng(1);
    std::string line;
    std::getline(std::ifstream(root + "/tests/replay.jsonl"), line);
    const Replay replay = readReplay(dex, sets, line, rng, 2);

    check(replay.result == 0 && replay.ratings[0] == 1568 && replay.ratings[1] == 1599, "finds the winner and the ratings");
    check(replay.turns.size() == 29 && replay.turns[0].turn == 1, "one position for every turn");
    if (replay.turns.size() != 29) return 1;
    auto name = [&](const Mon& m) { return dex.species(m.species).id; };
    auto hasMove = [&](const Mon& m, const char* id) { return std::any_of(m.moves.begin(), m.moves.end(), [&](const MoveSlot& s) { return s.id >= 0 && dex.move(s.id).id == id; }); };

    // Turn 1: Dragapult leaves for Kingambit while Gholdengo uses Shadow Ball.
    const ReplayTurn& first = replay.turns[0];
    const Side &one = first.state.sides[0], &two = first.state.sides[1];
    check(name(one.mon()) == "dragapult" && name(two.mon()) == "gholdengo", "knows who is in battle");
    check(first.known[0] && first.chosen[0].isSwitch() && name(one.mons[first.chosen[0].slot()]) == "kingambit", "finds a switch");
    check(first.known[1] && first.chosen[1].isMove() && dex.move(two.mon().moves[first.chosen[1].slot()].id).id == "shadowball", "finds a move");
    check(hasMove(two.mon(), "trick") && hasMove(two.mon(), "makeitrain"), "moves shown later were there from the start");
    check(two.mon().item == Item::choicescarf, "the item given away with Trick was its own before");
    // Turn 5: they have swapped items.
    check(replay.turns[4].state.sides[1].mon().item == Item::assaultvest, "after Trick it holds the other item");
    check(first.eyes[0].size() == 2 && name(first.eyes[1][0].sides[0].mon()) == "gholdengo", "each player sees their own side as side 0");

    int impossible = 0;
    for (const ReplayTurn& t : replay.turns)
        for (int s = 0; s < 2; s++) {
            const ChoiceList legal = sim.legalChoices(t.state, s);
            impossible += t.known[s] && std::find(legal.begin(), legal.end(), t.chosen[s]) == legal.end();
        }
    check(impossible == 0, "every choice was possible");
    std::string broken = line;
    broken.replace(broken.find("|win|"), 5, "|xxx|");
    check(readReplay(dex, sets, broken, rng).turns.empty(), "a battle without a winner is left out");

    // Ogerpon can knock out Landorus at turn 10. A model that likes knockouts should expect that.
    HumanModel model;
    const State& s = replay.turns[9].state;
    const ChoiceList legal = sim.legalChoices(s, 0);
    auto chances = model.chances(sim, s, 0, legal, 1500);
    check(std::abs(chances[0] - 1.0 / legal.count) < 1e-9, "without weights every choice is as likely");
    model.weights[CF_knocksOut] = 3;
    model.weights[CF_tera] = -3;
    chances = model.chances(sim, s, 0, legal, 1500);
    double total = 0;
    for (double c : chances) total += c;
    const Choice likely = legal.list[std::max_element(chances.begin(), chances.end()) - chances.begin()];
    check(std::abs(total - 1) < 1e-9, "the chances add up to 1");
    check(likely == replay.turns[9].chosen[0], "expects the knockout that happened");
    const std::string file = (std::filesystem::temp_directory_path() / "oubot-test-human-model.txt").string();
    model.teraWeights[TF_safer] = {2, 0.5};
    model.teraSpecies.resize(static_cast<size_t>(dex.speciesIndex("garganacl")) + 1);
    model.teraSpecies.back() = {1.5, 0.25};
    model.save(dex, file, "test");
    HumanModel again;
    again.load(dex, file);
    check(again.weights == model.weights && again.teraWeights == model.teraWeights && again.teraSpecies == model.teraSpecies, "a saved model can be read back");
    std::filesystem::remove(file);

    // A bad habit counts for more with a weak player than with a strong one.
    const std::vector<double> usual = {0.7, 0.3}, good = {0.4, 0.6};
    check(personChances(usual, good, usualTemperature(1100))[0] > personChances(usual, good, usualTemperature(1800))[0], "strong players follow habits less");
    check(personChances(usual, {0.5, 0.5}, 0.1)[0] > 0.6, "between equally good choices, habits decide");

    // The network that expects the opponent's choice. Its slopes must be what really happens when a number changes.
    ReplyModel network;
    network.reset(dex, 3);
    const Past past{&replay.plays[0], &replay.plays[1], replay.turns[9].turn};
    const ReplyModel::Question question = ReplyModel::describe(sim, s, 0, legal, past, 1500);
    const int picked = static_cast<int>(std::find(legal.begin(), legal.end(), replay.turns[9].chosen[0]) - legal.begin());
    std::vector<float> slopes(network.numbers.size());
    const double surprise = network.learnFrom(question, picked, slopes);
    size_t steepest = 0;
    for (size_t i = 0; i < slopes.size(); i++) if (std::abs(slopes[i]) > std::abs(slopes[steepest])) steepest = i;
    ReplyModel changed = network;
    changed.numbers[steepest] += 0.001f;
    std::vector<float> unused(slopes.size());
    const double measured = (changed.learnFrom(question, picked, unused) - surprise) / 0.001;
    check(std::abs(measured - slopes[steepest]) < 0.03 * std::abs(slopes[steepest]) + 1e-3, "the network's slopes are right");
    for (int step = 0; step < 300; step++) {
        std::fill(slopes.begin(), slopes.end(), 0.0f);
        network.learnFrom(question, picked, slopes);
        for (size_t i = 0; i < slopes.size(); i++) network.numbers[i] -= 0.01f * slopes[i];
    }
    check(network.chances(question)[static_cast<size_t>(picked)] > std::exp(-surprise) + 0.1, "the network learns from an example");
    const std::string netFile = (std::filesystem::temp_directory_path() / "oubot-test-reply-model.txt").string();
    network.save(dex, netFile, "test");
    ReplyModel readBack;
    readBack.load(dex, netFile);
    check(std::abs(readBack.chances(question)[0] - network.chances(question)[0]) < 0.01, "a saved network can be read back");
    std::filesystem::remove(netFile);

    // It must not peek: what happens from this turn on may not change the question.
    SeenPlay early = replay.plays[0];
    std::erase_if(early.actions, [&](const SeenAction& a) { return a.turn >= past.turn; });
    const ReplyModel::Question same = ReplyModel::describe(sim, s, 0, legal, {&early, &replay.plays[1], past.turn}, 1500);
    bool equal = same.situation == question.situation;
    for (size_t i = 0; i < same.options.size(); i++) equal &= same.options[i].facts == question.options[i].facts;
    check(equal && early.actions.size() < replay.plays[0].actions.size(), "the network only knows what happened before this turn");

    // Getting to know a player: the slopes again, through a whole battle.
    std::vector<ReplyModel::Question> questions;
    std::vector<HabitModel::Step> battle;
    questions.reserve(replay.turns.size());
    for (const ReplayTurn& t : replay.turns) {
        const ChoiceList list = sim.legalChoices(t.state, 0);
        const Choice* at = std::find(list.begin(), list.end(), t.chosen[0]);
        if (!t.known[0] || at == list.end() || list.count < 2) continue;
        questions.push_back(ReplyModel::describe(sim, t.state, 0, list, {&replay.plays[0], &replay.plays[1], t.turn}, 1500));
        battle.push_back({&questions.back(), network.chances(questions.back()), static_cast<int>(at - list.begin())});
    }
    HabitModel habits;
    std::array<float, ReplyModel::kOption> sizes;
    sizes.fill(1);
    habits.reset(sizes, 5);
    for (size_t i = HabitModel::aTaste; i < HabitModel::aDoubt; i++) habits.numbers[i] = 0.03f * static_cast<float>(i % 7) - 0.09f;
    Traits earlier;
    earlier.choices = 30;
    for (size_t i = 0; i < earlier.more.size(); i++) earlier.more[i] = static_cast<float>(i % 5) - 2;
    std::vector<float> habitSlopes(HabitModel::kSize), ignored(HabitModel::kSize);
    habits.learnFrom(battle, earlier, habitSlopes);
    for (const auto& [from, to] : {std::pair{HabitModel::aForget, HabitModel::aReset}, std::pair{HabitModel::aReset, HabitModel::aNew}, std::pair{HabitModel::aNew, HabitModel::aTaste},
                                   std::pair{HabitModel::aTaste, HabitModel::aEarlier}, std::pair{HabitModel::aEarlier, HabitModel::aDoubt}, std::pair{HabitModel::aDoubt, HabitModel::kSize}}) {
        size_t steep = from;
        for (size_t i = from; i < to; i++) if (std::abs(habitSlopes[i]) > std::abs(habitSlopes[steep])) steep = i;
        HabitModel up = habits, down = habits;
        up.numbers[steep] += 0.002f;
        down.numbers[steep] -= 0.002f;
        const double real = (up.learnFrom(battle, earlier, ignored) - down.learnFrom(battle, earlier, ignored)) / (static_cast<double>(up.numbers[steep]) - static_cast<double>(down.numbers[steep]));
        check(battle.size() > 20 && std::abs(real - habitSlopes[steep]) < 0.05 * std::abs(habitSlopes[steep]) + 1e-2, "the habit model's slopes are right");
    }

    // A careful player and a careless one, who both face the same choices.
    auto opponents = std::make_shared<PeopleModels>();
    opponents->replies = network;
    SearchOptions options;
    options.expectPeople = opponents;
    options.replyShare = 0.9;
    auto careAfter = [&](bool careful) {
        Expectation expectation;
        expectation.begin(1500, {});
        SearchResult found;
        WorldResult world;
        world.world = s;
        std::swap(world.world.sides[0], world.world.sides[1]);
        for (int i = 0; i < legal.count; i++) world.actions.push_back({legal.list[i], 0.1, i == 0 ? 0.6 : 0.3});
        found.theirs.push_back(world);
        const Choice did = legal.list[careful ? 0 : 1];
        SeenPlay seen;
        for (int turn = 1; turn <= 8; turn++) {
            expectation.expect(options, sim, {nullptr, nullptr, turn}, found);
            seen.actions.push_back({"", "", dex.move(s.sides[0].mon().moves[did.slot()].id).id, "", turn, did.gimmick()});
            expectation.update(options, seen);
        }
        check(expectation.game().choices == 8, "every choice is noted once");
        return expectation.care();
    };
    check(legal.list[0].isMove() && legal.list[1].isMove(), "both choices are moves");
    check(careAfter(true) > 1.2 && careAfter(false) < 1, "careful and careless players are told apart");

    std::printf(failures ? "%d checks failed\n" : "replays: all checks passed\n", failures);
    return failures != 0;
}
