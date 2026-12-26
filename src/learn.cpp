#include "learn.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <map>
#include <numeric>
#include <thread>

#include "habit_model.h"
#include "human_model.h"
#include "replay_reader.h"
#include "reply_model.h"
#include "trainer.h"

namespace {

// One choice that somebody made, with everything they could have done instead.
struct Decision {
    std::vector<ChoiceVector> options;
    std::vector<int> moves;      // see movesOf
    int picked = 0;
    int rating = 0;
    TeraFacts tera = {};
};

struct Accuracy { double surprise = 0; double right = 0; int count = 0; double teraSurprise = 0; int teraCount = 0; };   // tera: only "does it Terastallize now?"

Accuracy examine(const HumanModel& model, const std::vector<Decision>& decisions) {
    Accuracy score;
    for (const Decision& d : decisions) {
        const auto chances = model.chances(d.options, d.moves, d.rating, &d.tera);
        score.surprise -= std::log(std::max(1e-9, chances[static_cast<size_t>(d.picked)]));
        score.right += std::max_element(chances.begin(), chances.end()) - chances.begin() == d.picked;
        score.count++;
        if (d.tera.species < 0) continue;
        double now = 0;
        for (size_t c = 0; c < chances.size(); c++) if (d.options[c][CF_tera] > 0) now += chances[c];
        score.teraSurprise -= std::log(std::max(1e-9, d.options[static_cast<size_t>(d.picked)][CF_tera] > 0 ? now : 1 - now));
        score.teraCount++;
    }
    score.teraSurprise /= std::max(1, score.teraCount);
    score.surprise /= std::max(1, score.count);
    score.right /= std::max(1, score.count);
    return score;
}

// Adam: gradient descent that picks a fitting step size for every weight by itself.
HumanModel fit(const std::vector<Decision>& decisions, int rounds, uint64_t seed) {
    HumanModel model;
    int moves = 0, species = 0;
    for (const Decision& d : decisions) { species = std::max(species, d.tera.species + 1); for (int m : d.moves) moves = std::max(moves, m + 1); }
    model.moveWeights.resize(static_cast<size_t>(moves));
    model.teraSpecies.resize(static_cast<size_t>(species));
    const size_t teraAt = static_cast<size_t>(kChoiceFeatures + moves), usersAt = teraAt + kTeraFeatures;
    const size_t N = 2 * (usersAt + static_cast<size_t>(species));        // first everything's weight, then its rating weight
    constexpr size_t kBatch = 256;
    std::vector<double> mean(N), spread(N), slope(N);
    auto weight = [&](size_t k) -> double& {
        const size_t part = k / (N / 2), i = k % (N / 2);
        if (i >= usersAt) return model.teraSpecies[i - usersAt][part];
        if (i >= teraAt) return model.teraWeights[i - teraAt][part];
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
                const auto chances = model.chances(d.options, d.moves, d.rating, &d.tera);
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
                    if (d.tera.species >= 0 && d.options[c][CF_tera] > 0) {
                        auto add = [&](size_t k, double x) { slope[k] += error * x; slope[N / 2 + k] += error * x * factor; };
                        for (size_t k = 0; k < kTeraFeatures; k++) add(teraAt + k, d.tera.choices[c][k]);
                        add(usersAt + static_cast<size_t>(d.tera.species), 1);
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

// ---------------------------------------------------------------- the network of reply_model.h

struct ReplyLesson { ReplyModel::Question question; int picked = 0; size_t battle = 0; int side = 0; std::string player = {}; };

// Runs work(0) to work(threads - 1) at the same time.
template <class Work> void together(int threads, Work work) {
    std::vector<std::thread> others;
    for (int i = 1; i < threads; i++) others.emplace_back(work, i);
    work(0);
    for (std::thread& t : others) t.join();
}

constexpr double kGoOnRate = 0.0002;

struct ReplyScore { double surprise = 0, right = 0, switchSurprise = 0; };   // switchSurprise: only "stay or switch?"

ReplyScore examine(const ReplyModel& model, const std::vector<ReplyLesson>& exam, int threads) {
    std::vector<ReplyScore> parts(static_cast<size_t>(threads));
    together(threads, [&](int id) {
        ReplyScore score;
        for (size_t i = static_cast<size_t>(id); i < exam.size(); i += static_cast<size_t>(threads)) {
            const auto& options = exam[i].question.options;
            const size_t picked = static_cast<size_t>(exam[i].picked);
            const auto chances = model.chances(exam[i].question);
            double leaves = 0;
            for (size_t c = 0; c < options.size(); c++) if (options[c].species >= 0) leaves += chances[c];
            score.surprise -= std::log(std::max(1e-9, chances[picked]));
            score.right += static_cast<size_t>(std::max_element(chances.begin(), chances.end()) - chances.begin()) == picked;
            score.switchSurprise -= std::log(std::max(1e-9, options[picked].species >= 0 ? leaves : 1 - leaves));
        }
        parts[static_cast<size_t>(id)] = score;
    });
    ReplyScore all;
    const double n = static_cast<double>(std::max<size_t>(1, exam.size()));
    for (const ReplyScore& p : parts) { all.surprise += p.surprise / n; all.right += p.right / n; all.switchSurprise += p.switchSurprise / n; }
    return all;
}

// Adam again, with the work of each batch shared between threads. With `from`, learning goes on from that
// network, in one round of small steps: it keeps what it knows and only picks up what is new.
ReplyModel fitReplies(const Dex& dex, const std::vector<ReplyLesson>& lessons, int rounds, int threads, uint64_t seed, const ReplyModel* from = nullptr) {
    ReplyModel model;
    if (from) { model = *from; rounds = 1; }
    else model.reset(dex, seed);
    const double boldest = from ? kGoOnRate : 0.0015;
    const size_t N = model.numbers.size(), team = static_cast<size_t>(threads);
    std::vector<float> mean(N), spread(N);
    std::vector<std::vector<float>> slopes(team, std::vector<float>(N));
    std::vector<size_t> order(lessons.size());
    std::iota(order.begin(), order.end(), size_t{0});
    Rng rng(seed + 4);
    constexpr size_t kBatch = 512;
    const double steps = static_cast<double>(rounds) * static_cast<double>(lessons.size() / kBatch + 1);
    long step = 0;
    for (int round = 0; round < rounds; round++) {
        for (size_t i = order.size(); i > 1; i--) std::swap(order[i - 1], order[static_cast<size_t>(rng.below(static_cast<int>(i)))]);
        for (size_t start = 0; start < order.size(); start += kBatch) {
            const size_t end = std::min(order.size(), start + kBatch);
            together(threads, [&](int id) {
                auto& mine = slopes[static_cast<size_t>(id)];
                std::fill(mine.begin(), mine.end(), 0.0f);
                for (size_t i = start + static_cast<size_t>(id); i < end; i += team) model.learnFrom(lessons[order[i]].question, lessons[order[i]].picked, mine);
            });
            step++;
            // Small steps at first, while the averages are still unreliable, and again at the end.
            const float rate = static_cast<float>(boldest * std::min(1.0, static_cast<double>(step) / 500) * std::max(0.03, 1 - static_cast<double>(step) / steps));
            const float young = static_cast<float>(1 / (1 - std::pow(0.9, step))), youngSpread = static_cast<float>(1 / (1 - std::pow(0.999, step)));
            together(threads, [&](int id) {
                for (size_t i = N * static_cast<size_t>(id) / team; i < N * static_cast<size_t>(id + 1) / team; i++) {
                    float g = 0;
                    for (const auto& s : slopes) g += s[i];
                    const bool name = i >= model.at.own && i < model.at.second;       // belongs to one Pokemon or move
                    if (name && g == 0 && mean[i] == 0) continue;                     // which never came up
                    g = g / static_cast<float>(end - start) + (name ? 3e-5f : 1e-6f) * model.numbers[i];
                    mean[i] = 0.9f * mean[i] + 0.1f * g;
                    spread[i] = 0.999f * spread[i] + 0.001f * g * g;
                    model.numbers[i] -= rate * mean[i] * young / (std::sqrt(spread[i] * youngSpread) + 1e-7f);
                }
            });
        }
    }
    return model;
}

// Everything one player chose in one battle, for the network of habit_model.h.
struct Performance { std::vector<HabitModel::Step> steps; Traits earlier; };

// Groups the choices by battle and player. The predictions must come from a network that has not
// learned from that battle, or the habit model would learn to trust them too much.
std::vector<Performance> performances(const std::vector<ReplyLesson>& lessons, const std::function<const ReplyModel&(size_t battle)>& modelFor, std::map<std::string, Traits>& players, int threads) {
    std::vector<std::vector<double>> usual(lessons.size());
    together(threads, [&](int id) { for (size_t i = static_cast<size_t>(id); i < lessons.size(); i += static_cast<size_t>(threads)) usual[i] = modelFor(lessons[i].battle).chances(lessons[i].question); });
    std::vector<Performance> out;
    for (size_t start = 0, end; start < lessons.size(); start = end) {
        for (end = start; end < lessons.size() && lessons[end].battle == lessons[start].battle;) end++;
        for (int side = 0; side < 2; side++) {
            Performance now;
            Traits* player = nullptr;
            Traits game;
            for (size_t i = start; i < end; i++) {
                const ReplyLesson& l = lessons[i];
                if (l.side != side) continue;
                if (!player) now.earlier = *(player = &players[l.player]);          // battles come oldest first
                for (size_t k = 0; k < game.more.size(); k++) {
                    double expected = 0;
                    for (size_t c = 0; c < usual[i].size(); c++) expected += usual[i][c] * l.question.options[c].facts[k];
                    game.more[k] += l.question.options[static_cast<size_t>(l.picked)].facts[k] - static_cast<float>(expected);
                }
                game.choices++;
                now.steps.push_back({&l.question, std::move(usual[i]), l.picked});
            }
            if (!player) continue;
            for (size_t k = 0; k < game.more.size(); k++) player->more[k] += game.more[k];
            player->choices += game.choices;
            out.push_back(std::move(now));
        }
    }
    return out;
}

double surpriseOf(const HabitModel& model, const std::vector<Performance>& all, int threads) {
    std::vector<double> parts(static_cast<size_t>(threads));
    size_t choices = 0;
    for (const Performance& p : all) choices += p.steps.size();
    together(threads, [&](int id) {
        std::vector<float> unused(HabitModel::kSize);
        for (size_t i = static_cast<size_t>(id); i < all.size(); i += static_cast<size_t>(threads)) parts[static_cast<size_t>(id)] += model.learnFrom(all[i].steps, all[i].earlier, unused);
    });
    return std::accumulate(parts.begin(), parts.end(), 0.0) / static_cast<double>(std::max<size_t>(1, choices));
}

HabitModel fitHabits(const std::vector<Performance>& lessons, int rounds, int threads, uint64_t seed) {
    // One divided by how much each property varies.
    std::array<double, ReplyModel::kOption> sum{}, squares{};
    double count = 0;
    for (size_t i = 0; i < lessons.size(); i += 50)
        for (const auto& step : lessons[i].steps) for (const auto& option : step.question->options) {
            count++;
            for (size_t k = 0; k < sum.size(); k++) { sum[k] += option.facts[k]; squares[k] += option.facts[k] * option.facts[k]; }
        }
    std::array<float, ReplyModel::kOption> scale{};
    for (size_t k = 0; k < sum.size(); k++) scale[k] = static_cast<float>(1 / (0.05 + std::sqrt(std::max(0.0, squares[k] / count - sum[k] * sum[k] / (count * count)))));
    HabitModel model;
    model.reset(scale, seed);
    const size_t N = HabitModel::kSize, team = static_cast<size_t>(threads);
    std::vector<float> mean(N), spread(N);
    std::vector<std::vector<float>> slopes(team, std::vector<float>(N));
    std::vector<size_t> order(lessons.size());
    std::iota(order.begin(), order.end(), size_t{0});
    Rng rng(seed + 9);
    constexpr size_t kBatch = 48;                // battles
    const double steps = static_cast<double>(rounds) * static_cast<double>(lessons.size() / kBatch + 1);
    long step = 0;
    for (int round = 0; round < rounds; round++) {
        for (size_t i = order.size(); i > 1; i--) std::swap(order[i - 1], order[static_cast<size_t>(rng.below(static_cast<int>(i)))]);
        for (size_t start = 0; start < order.size(); start += kBatch) {
            const size_t end = std::min(order.size(), start + kBatch);
            size_t choices = 0;
            for (size_t i = start; i < end; i++) choices += lessons[order[i]].steps.size();
            together(threads, [&](int id) {
                auto& mine = slopes[static_cast<size_t>(id)];
                std::fill(mine.begin(), mine.end(), 0.0f);
                for (size_t i = start + static_cast<size_t>(id); i < end; i += team) model.learnFrom(lessons[order[i]].steps, lessons[order[i]].earlier, mine);
            });
            step++;
            const double rate = 0.003 * std::max(0.03, 1 - static_cast<double>(step) / steps), young = 1 - std::pow(0.9, step), youngSpread = 1 - std::pow(0.999, step);
            for (size_t i = 0; i < N; i++) {
                float g = 0;
                for (const auto& s : slopes) g += s[i];
                g /= static_cast<float>(std::max<size_t>(1, choices));
                mean[i] = 0.9f * mean[i] + 0.1f * g;
                spread[i] = 0.999f * spread[i] + 0.001f * g * g;
                model.numbers[i] -= static_cast<float>(rate * mean[i] / young / (std::sqrt(spread[i] / youngSpread) + 1e-8));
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
    std::vector<std::vector<ReplyLesson>> replies(lines.size());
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
                    TeraFacts tera;
                    std::vector<ChoiceVector> described = describeChoices(sim, t.state, side, choices, &tera);
                    if (tera.species < 0) tera.choices.clear();
                    found[i].push_back({std::move(described), movesOf(t.state, side, choices), static_cast<int>(at - choices.begin()), rating, std::move(tera)});
                    replies[i].push_back({ReplyModel::describe(sim, t.state, side, choices, {&replay.plays[side], &replay.plays[1 - side], t.turn}, rating), found[i].back().picked, i, side, toId(replay.players[side])});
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
    std::printf("  \"do they Terastallize now?\": surprise %.4f over %d choices\n", after.teraSurprise, after.teraCount);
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
            std::printf("the saved model has surprise %.3f (Terastallizing %.4f) on the same exam, so the %s one stays\n", previous.surprise, previous.teraSurprise, keep ? "new" : "saved");
        } catch (const std::runtime_error& e) { std::printf("%s\n", e.what()); }   // from an older version of the code
    }
    if (keep) model.save(sim.dex(), modelFile, "learned from " + source + ", " + std::to_string(lessons.size()) + " choices");

    std::vector<ReplyLesson> replyLessons, replyExam;
    for (size_t i = 0; i < replies.size(); i++) {
        auto& to = i < examFrom ? replyLessons : replyExam;
        std::move(replies[i].begin(), replies[i].end(), std::back_inserter(to));
        replies[i] = {};
    }
    const std::string replyFile = options.out + "/reply_model.txt";
    ReplyModel old;
    bool goOn = false;                           // the saved network learned from far more battles than are here
    for (const std::string& file : {replyFile, options.known + "/reply_model.txt"}) {
        if (goOn || !fs::exists(file)) continue;
        try { old.load(sim.dex(), file); goOn = true; }
        catch (const std::runtime_error& e) { std::printf("%s\n", e.what()); }        // from an older version of the code
    }
    const ReplyModel network = fitReplies(sim.dex(), replyLessons, options.rounds, options.threads, options.seed, goOn ? &old : nullptr);
    const ReplyScore score = examine(network, replyExam, options.threads);
    std::printf("network that expects the opponent's choice: right %.1f%% of the time, surprise %.3f, and %.3f for only \"stay or switch?\"\n", 100 * score.right, score.surprise, score.switchSurprise);
    keep = true;
    if (goOn) {
        const ReplyScore previous = examine(old, replyExam, options.threads);
        keep = score.surprise < previous.surprise;
        std::printf("the saved one has surprise %.3f on the same exam, so the %s one stays\n", previous.surprise, keep ? "new" : "saved");
    }
    if (keep) {
        // Getting to know a player builds on the network, so the two are learned and kept together. Its
        // lessons are predictions for battles that the network didn't learn from: by the saved network, which
        // knows each battle too little to matter, or by two networks that learned from the other half.
        std::array<ReplyModel, 2> halves;
        for (size_t half = 0; !goOn && half < 2; half++) {
            std::vector<ReplyLesson> part;
            for (const ReplyLesson& l : replyLessons) if (l.battle % 2 == half) part.push_back(l);
            halves[half] = fitReplies(sim.dex(), part, options.rounds, options.threads, options.seed);
        }
        std::map<std::string, Traits> players;
        const auto lessonsByPlayer = performances(replyLessons, [&](size_t battle) -> const ReplyModel& { return goOn ? old : halves[1 - battle % 2]; }, players, options.threads);
        const auto examByPlayer = performances(replyExam, [&](size_t) -> const ReplyModel& { return network; }, players, options.threads);
        const HabitModel habits = fitHabits(lessonsByPlayer, 2, options.threads, options.seed);
        std::printf("getting to know each player lowers the surprise from %.4f to %.4f\n", score.surprise, surpriseOf(habits, examByPlayer, options.threads));
        habits.save(options.out + "/habit_model.txt", "learned from " + source + ", " + std::to_string(lessonsByPlayer.size()) + " performances");
    }
    if (keep) network.save(sim.dex(), replyFile, "learned from " + source + ", " + std::to_string(replyLessons.size()) + " choices");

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
