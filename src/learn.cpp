#include "learn.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <numeric>
#include <thread>

#include "human_model.h"
#include "replay_reader.h"
#include "trainer.h"

namespace {

// One choice that somebody made, with everything they could have done instead.
struct Decision {
    std::vector<ChoiceVector> options;
    std::vector<int> moves;      // see movesOf
    int picked = 0;
    int rating = 0;
};

struct Accuracy { double surprise = 0; double right = 0; int count = 0; };

Accuracy examine(const HumanModel& model, const std::vector<Decision>& decisions) {
    Accuracy score;
    for (const Decision& d : decisions) {
        const auto chances = model.chances(d.options, d.moves, d.rating);
        score.surprise -= std::log(std::max(1e-9, chances[static_cast<size_t>(d.picked)]));
        score.right += std::max_element(chances.begin(), chances.end()) - chances.begin() == d.picked;
        score.count++;
    }
    score.surprise /= std::max(1, score.count);
    score.right /= std::max(1, score.count);
    return score;
}

// Adam: gradient descent that picks a fitting step size for every weight by itself.
HumanModel fit(const std::vector<Decision>& decisions, int rounds, uint64_t seed) {
    HumanModel model;
    int moves = 0;
    for (const Decision& d : decisions) for (int m : d.moves) moves = std::max(moves, m + 1);
    model.moveWeights.resize(static_cast<size_t>(moves));
    const size_t N = 2 * static_cast<size_t>(kChoiceFeatures + moves);        // first everything's weight, then its rating weight
    constexpr size_t kBatch = 256;
    std::vector<double> mean(N), spread(N), slope(N);
    auto weight = [&](size_t k) -> double& {
        const size_t part = k / (N / 2), i = k % (N / 2);
        if (i >= kChoiceFeatures) return model.moveWeights[i - kChoiceFeatures][part];
        return part ? model.ratingWeights[i] : model.weights[i];
    };
    std::vector<size_t> order(decisions.size());
    std::iota(order.begin(), order.end(), size_t{0});
    Rng rng(seed);
    long step = 0;
    for (int round = 0; round < rounds; round++) {
        for (size_t i = order.size(); i > 1; i--) std::swap(order[i - 1], order[static_cast<size_t>(rng.below(static_cast<int>(i)))]);
        const double rate = 0.02 * (1 - 0.95 * round / rounds);
        for (size_t start = 0; start < order.size(); start += kBatch) {
            std::fill(slope.begin(), slope.end(), 0.0);
            const size_t end = std::min(order.size(), start + kBatch);
            for (size_t i = start; i < end; i++) {
                const Decision& d = decisions[order[i]];
                const auto chances = model.chances(d.options, d.moves, d.rating);
                const double factor = HumanModel::ratingFactor(d.rating);
                // Raise the score of what was picked, lower the others by how likely we thought them.
                for (size_t c = 0; c < d.options.size(); c++) {
                    const double error = chances[c] - (static_cast<int>(c) == d.picked);
                    for (int k = 0; k < kChoiceFeatures; k++) {
                        slope[k] += error * d.options[c][k];
                        slope[N / 2 + static_cast<size_t>(k)] += error * d.options[c][k] * factor;
                    }
                    if (d.moves[c] >= 0) {
                        slope[static_cast<size_t>(kChoiceFeatures + d.moves[c])] += error;
                        slope[N / 2 + static_cast<size_t>(kChoiceFeatures + d.moves[c])] += error * factor;
                    }
                }
            }
            step++;
            for (size_t k = 0; k < N; k++) {
                double& w = weight(k);
                const double g = slope[k] / static_cast<double>(end - start) + (k % (N / 2) < kChoiceFeatures ? 1e-5 : 1e-4) * w;       // rare moves stay near 0
                mean[k] = 0.9 * mean[k] + 0.1 * g;
                spread[k] = 0.999 * spread[k] + 0.001 * g * g;
                w -= rate * mean[k] / (1 - std::pow(0.9, step)) / (std::sqrt(spread[k] / (1 - std::pow(0.999, step))) + 1e-8);
            }
        }
    }
    return model;
}

// Moves the weights this far towards what replays teach, from 0 to 1.
constexpr double kTrustInPeople = 0.25;

}  // namespace

int learnFromReplays(const Simulator& sim, const SetPredictor& sets, const LearnOptions& options) {
    const auto lines = loadReplayLines(options.folder);
    if (lines.empty()) throw std::runtime_error("no replays in " + options.folder + "; run scripts/update_replays.js first");
    // The newest tenth is the exam: battles that come after everything we learned from.
    const size_t examFrom = lines.size() - std::max<size_t>(1, lines.size() / 10);
    std::vector<std::vector<Decision>> found(lines.size());
    std::vector<std::vector<Lesson>> positions(lines.size());
    std::atomic<size_t> next{0};
    std::atomic<int> used{0}, unusable{0}, impossible{0};
    auto worker = [&] {
        for (size_t i; (i = next++) < lines.size();) {
            Rng rng(options.seed * 1000003 + i);
            const Replay replay = readReplay(sim.dex(), sets, lines[i], rng);
            replay.turns.empty() ? unusable++ : used++;
            for (const ReplayTurn& t : replay.turns) {
                // Positions from one battle share the same ending, so together they count as five.
                positions[i].push_back({featuresOf(sim.dex(), t.state, options.start), static_cast<float>(replay.result),
                                        5.0f / static_cast<float>(replay.turns.size()), i >= examFrom});
                for (int side = 0; side < 2; side++) {
                    if (!t.known[side]) continue;
                    const ChoiceList choices = sim.legalChoices(t.state, side);
                    const Choice* at = std::find(choices.begin(), choices.end(), t.chosen[side]);
                    if (at == choices.end()) { impossible++; continue; }
                    if (choices.count < 2) continue;
                    // Tournament players have no rating here, but they are strong.
                    const int rating = replay.ratings[side] ? replay.ratings[side] : replay.id.rfind("smogtours-", 0) == 0 ? 1900 : HumanModel::kTypicalRating;
                    found[i].push_back({describeChoices(sim, t.state, side, choices), movesOf(t.state, side, choices), static_cast<int>(at - choices.begin()), rating});
                }
            }
        }
    };
    std::vector<std::thread> threads;
    for (int i = 1; i < options.threads; i++) threads.emplace_back(worker);
    worker();
    for (std::thread& t : threads) t.join();

    std::vector<Decision> lessons, exam;
    for (size_t i = 0; i < found.size(); i++) {
        auto& to = i < examFrom ? lessons : exam;
        std::move(found[i].begin(), found[i].end(), std::back_inserter(to));
    }
    std::printf("%zu replays: %d used, %d left out. %zu choices to learn from, %zu for the exam, %d that our rules call impossible\n",
                lines.size(), used.load(), unusable.load(), lessons.size(), exam.size(), impossible.load());

    const HumanModel model = fit(lessons, options.rounds, options.seed);
    const Accuracy before = examine(HumanModel(), exam), after = examine(model, exam);
    std::printf("exam: the likeliest choice was right %.1f%% of the time. Average surprise %.3f, or %.3f when every choice is equally likely\n", 100 * after.right, after.surprise, before.surprise);
    for (int low : {1000, 1200, 1400, 1600, 1800}) {
        std::vector<Decision> band;
        for (const Decision& d : exam) if (d.rating >= low && (d.rating < low + 200 || low == 1800)) band.push_back(d);
        const Accuracy score = examine(model, band);
        if (score.count) std::printf("  rated %d and up: %.1f%% right, surprise %.3f (%d choices)\n", low, 100 * score.right, score.surprise, score.count);
    }
    const std::string source = std::to_string(used.load()) + " replays";
    std::filesystem::create_directories(options.out);
    namespace fs = std::filesystem;
    fs::create_directories(options.out);
    const std::string modelFile = options.out + "/human_model.txt";
    bool keep = true;
    if (fs::exists(modelFile)) {
        HumanModel old;
        try {
            old.load(sim.dex(), modelFile);
            const Accuracy previous = examine(old, exam);
            keep = after.surprise < previous.surprise;
            std::printf("the saved model has surprise %.3f on the same exam, so the %s one stays\n", previous.surprise, keep ? "new" : "saved");
        } catch (const std::runtime_error& e) { std::printf("%s\n", e.what()); }   // from an older version of the code
    }
    if (keep) model.save(sim.dex(), modelFile, "learned from " + source + ", " + std::to_string(lessons.size()) + " choices");

    std::vector<Lesson> all;
    for (const auto& part : positions) all.insert(all.end(), part.begin(), part.end());
    constexpr double kScale = 90;            // SearchOptions::evalScale, which turns points into chances
    const Weights learned = learn(all, options.start, kScale);
    std::printf("who wins, over %zu positions: error %.4f with the old weights, %.4f with the new ones (a coin flip has 0.693)\n",
                all.size(), predictionError(all, options.start, kScale), predictionError(all, learned, kScale));

    // People win from behind more often than our bot does against itself, so what they teach makes
    // every point count less. Stretch it back, and move only part of the way: the replays are a
    // second opinion, not a replacement for practice games.
    const auto healthy = [](const Weights& w) { return w[Weight::Alive] + w[Weight::Hp]; };
    Weights idea = options.start;
    for (size_t i = 0; i < kWeights; i++)
        idea.points[i] += kTrustInPeople * (learned.points[i] * healthy(options.start) / std::max(1.0, healthy(learned)) - idea.points[i]);
    saveWeights(options.out + "/weights.txt", idea, "practice games mixed with " + source);
    if (!options.idea.empty()) {
        saveWeights(options.idea, idea, "practice games mixed with " + source);
        std::printf("oubot train will test the new weights next time it runs: first a quiz, then the exam on the server\n");
    }
    return 0;
}
