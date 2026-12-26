#include "network_trainer.h"

#include <algorithm>
#include <barrier>
#include <cmath>
#include <cstring>
#include <fstream>
#include <numeric>
#include <stdexcept>
#include <thread>

#include "fog.h"
#include "search.h"

#if defined(__GNUC__) && !defined(__clang__) && defined(__x86_64__) && defined(__linux__)
#define OUBOT_FAST __attribute__((target_clones("default", "arch=x86-64-v3")))
#define OUBOT_INLINE inline __attribute__((always_inline))
#else
#define OUBOT_FAST
#define OUBOT_INLINE inline
#endif

// ---------------------------------------------------------------- practice

// The same battle seen from the other chair, because search() thinks for side 0.
static State flipped(State s) {
    std::swap(s.sides[0], s.sides[1]);
    if (s.pendingSide >= 0) s.pendingSide = static_cast<int8_t>(1 - s.pendingSide);
    return s;
}

// Picks one of many positions with equal chances, without knowing how many will come.
struct Lottery {
    Rng rng;
    State state{};
    int seen = 0;
    void offer(const State& s) { if (!s.over() && rng.below(++seen) == 0) state = s; }
};

// The win chance, averaged over the choices by how often each was tried.
static double averageOf(const std::vector<ActionResult>& actions) {
    double value = 0, share = 0;
    for (const ActionResult& a : actions) { value += a.share * a.value; share += a.share; }
    return share > 0 ? value / share : 0.5;
}

double hiddenBattle(const Simulator& sim, const SetPredictor& sets, const HumanModel& people, const Team& a, const Team& b, const std::array<SearchOptions, 2>& players,
                    const NetworkPractice& practice, uint32_t battle, uint64_t seed, Harvest* harvest) {
    Rng rng(seed);
    State s;
    for (size_t i = 0; i < a.size(); i++) s.sides[0].mons[i] = buildMon(sim.dex(), a[i]);
    for (size_t i = 0; i < b.size(); i++) s.sides[1].mons[i] = buildMon(sim.dex(), b[i]);
    std::array<Fog, 2> fog{Fog(sim.dex(), sets), Fog(sim.dex(), sets)};      // what each player has seen of the other
    const size_t start = harvest ? harvest->positions.size() : 0;
    int step = 0;

    auto keepChoices = [&](const State& world, int side, const std::vector<ActionResult>& actions) {
        const ChoiceList choices = sim.legalChoices(world, side);
        if (choices.count < 2) return;
        MoveLesson lesson{MoveNetwork::ask(sim, people, world, side, choices), {}, battle % 10 == 9};
        float total = 0;
        for (const ActionResult& x : actions)
            for (size_t c = 0; c < static_cast<size_t>(choices.count); c++) if (choices.list[c] == x.choice) total += lesson.share[c] = static_cast<float>(x.share);
        if (total < 0.9f) return;             // the search saw other choices than we do now
        for (float& share : lesson.share) share /= total;
        harvest->choices.push_back(lesson);
    };

    auto choose = [&](const State& view, size_t player) {
        const ChoiceList choices = sim.legalChoices(view, 0);
        if (choices.count == 1) return choices.list[0];
        const bool study = harvest && step > 0 && rng.unit() < practice.study;
        SearchOptions o = players[player];
        o.seed = rng.next();
        Lottery lottery{Rng(rng.next())};
        if (study) {
            o.milliseconds = 0;
            o.iterations = practice.studySteps;
            o.askTheirs = true;
            if (o.judgeFor)
                o.judgeFor = [inner = o.judgeFor, &lottery](const State& world, std::shared_ptr<const TeamJudge> team) {
                    return [judge = inner(world, team), &lottery](const State& x) { lottery.offer(x); return judge(x); };
                };
        }
        const SearchResult found = search(sim, [&](Rng& r) { return fog[player].guess(view, r); }, o);
        if (study) {
            // The position as it is, from the first player's chair.
            const double value = averageOf(found.actions);
            harvest->positions.push_back({player ? flipped(view) : view, static_cast<float>(player ? 1 - value : value), 0, battle});
            keepChoices(view, 0, found.actions);
            // Two of the guesses at the other team. The search knows how good the position would be with each.
            for (const size_t w : {size_t{0}, found.theirs.size() / 2}) {
                if (w >= found.theirs.size() || found.theirs[w].actions.size() < 2) continue;
                const WorldResult& guess = found.theirs[w];
                harvest->positions.push_back({guess.world, static_cast<float>(1 - averageOf(guess.actions)), -1, battle});
                keepChoices(guess.world, 1, guess.actions);
            }
            // Most positions that the network has to judge are never played: the search makes them up,
            // and it is drawn to those that the network judges too kindly. So take one of exactly
            // those, and think about it properly.
            if (lottery.seen && sim.legalChoices(lottery.state, 0).count > 1) {
                SearchOptions open = players[player];
                open.seed = rng.next();
                open.scout = 0;               // here nothing is hidden, so there is only one world
                open.worldsPerThread = 1;
                open.milliseconds = 0;
                open.iterations = practice.studySteps / 5;
                harvest->positions.push_back({lottery.state, static_cast<float>(averageOf(search(sim, [&](Rng&) { return lottery.state; }, open).actions)), -1, battle});
            }
        }
        if (harvest && rng.unit() < practice.surprise) return choices.list[static_cast<size_t>(rng.below(choices.count))];
        return found.actions.at(0).choice;
    };

    for (; step < 400 && !s.over(); step++) {
        const Choice x = choose(s, 0), y = choose(flipped(s), 1);
        fog[0].watch(s.sides[1], y);
        fog[1].watch(s.sides[0], x);
        sim.step(s, x, y, rng);
    }
    const double result = s.over() ? s.result() : 0.5;   // still going after 400 steps: call it a draw
    if (harvest) for (size_t i = start; i < harvest->positions.size(); i++) if (harvest->positions[i].result >= 0) harvest->positions[i].result = static_cast<float>(result);
    return result;
}

// ---------------------------------------------------------------- learning

// output += inputs x table (last row = constant), then nothing below 0
template <int N, int M>
static OUBOT_INLINE void forward(const float* in, const float (*table)[M], float* out) {
    for (int o = 0; o < M; o++) out[o] = table[N][o];
    for (int i = 0; i < N; i++) if (in[i] != 0) for (int o = 0; o < M; o++) out[o] += in[i] * table[i][o];
    for (int o = 0; o < M; o++) out[o] = out[o] > 0 ? out[o] : 0;
}

// The way back: given how the error changes with each output, find how it changes with each
// number of the table, and with each input.
template <int N, int M>
static OUBOT_INLINE void backward(const float* in, const float (*table)[M], const float* out, const float* outSlope, float (*slopes)[M], float* inSlope) {
    float live[M];
    for (int o = 0; o < M; o++) live[o] = out[o] > 0 ? outSlope[o] : 0;   // an output stuck at 0 teaches nothing
    for (int i = 0; i < N; i++) {
        if (in[i] != 0) for (int o = 0; o < M; o++) slopes[i][o] += in[i] * live[o];
        if (inSlope) {
            float sum = 0;
            for (int o = 0; o < M; o++) sum += table[i][o] * live[o];
            inSlope[i] += sum;
        }
    }
    for (int o = 0; o < M; o++) slopes[N][o] += live[o];
}

OUBOT_FAST double addSlopes(const Network& net, const NetworkInputs& in, float answer, float importance, Network::Table& slopes) {
    const Network::Table& t = net.table;
    // The same steps as in network.cpp, but every result in between is kept.
    float pairs[2][6][6][kPairOutputs], monIn[2][6][kMonInputs], mons[2][6][kMonOutputs], sides[2][kSideInputs] = {};
    for (int side = 0; side < 2; side++) {
        for (int i = 0; i < 6; i++) {
            if (!in.alive[side][i]) continue;
            float* m = monIn[side][i];
            std::fill(m, m + kMonInputs, 0.0f);
            for (int j = 0; j < 6; j++) {
                if (!in.alive[1 - side][j]) continue;
                float* p = pairs[side][i][j];
                forward<kPairInputs, kPairOutputs>(in.pairs[side][i][j], t.pair, p);
                for (int o = 0; o < kPairOutputs; o++) m[o] += p[o];
                if (j == in.active[1 - side]) for (int o = 0; o < kPairOutputs; o++) m[kPairOutputs + o] = p[o];
            }
            std::copy(in.mons[side][i], in.mons[side][i] + kMonFacts, m + 2 * kPairOutputs);
            forward<kMonInputs, kMonOutputs>(m, t.mon, mons[side][i]);
            for (int o = 0; o < kMonOutputs; o++) sides[side][o] += mons[side][i][o];
            if (i == in.active[side]) std::copy(mons[side][i], mons[side][i] + kMonOutputs, sides[side] + kMonOutputs);
        }
        std::copy(in.sides[side], in.sides[side] + kFormulaFacts, sides[side] + 2 * kMonOutputs);
    }
    float both[2][2 * kSideInputs], hidden[2][kHidden], lead = in.lead;
    for (int chair = 0; chair < 2; chair++) {
        std::copy(sides[chair], sides[chair] + kSideInputs, both[chair]);
        std::copy(sides[1 - chair], sides[1 - chair] + kSideInputs, both[chair] + kSideInputs);
        forward<2 * kSideInputs, kHidden>(both[chair], t.hidden, hidden[chair]);
        for (int o = 0; o < kHidden; o++) lead += (chair ? -1 : 1) * hidden[chair][o] * t.out[o];
    }
    const double chance = 1 / (1 + std::exp(-static_cast<double>(lead)));

    const float slope = importance * static_cast<float>(chance - answer);
    float sideSlope[2][kSideInputs] = {};
    for (int chair = 0; chair < 2; chair++) {
        const float s = chair ? -slope : slope;
        float outSlope[kHidden], bothSlope[2 * kSideInputs] = {};
        for (int o = 0; o < kHidden; o++) {
            slopes.out[o] += s * hidden[chair][o];
            outSlope[o] = s * t.out[o];
        }
        backward<2 * kSideInputs, kHidden>(both[chair], t.hidden, hidden[chair], outSlope, slopes.hidden, bothSlope);
        for (int k = 0; k < kSideInputs; k++) {
            sideSlope[chair][k] += bothSlope[k];
            sideSlope[1 - chair][k] += bothSlope[kSideInputs + k];
        }
    }
    for (int side = 0; side < 2; side++)
        for (int i = 0; i < 6; i++) {
            if (!in.alive[side][i]) continue;
            float monSlope[kMonOutputs], inSlope[kMonInputs] = {};
            for (int o = 0; o < kMonOutputs; o++) monSlope[o] = sideSlope[side][o] + (i == in.active[side] ? sideSlope[side][kMonOutputs + o] : 0);
            backward<kMonInputs, kMonOutputs>(monIn[side][i], t.mon, mons[side][i], monSlope, slopes.mon, inSlope);
            for (int j = 0; j < 6; j++) {
                if (!in.alive[1 - side][j]) continue;
                float pairSlope[kPairOutputs];
                for (int o = 0; o < kPairOutputs; o++) pairSlope[o] = inSlope[o] + (j == in.active[1 - side] ? inSlope[kPairOutputs + o] : 0);
                backward<kPairInputs, kPairOutputs>(in.pairs[side][i][j], t.pair, pairs[side][i][j], pairSlope, slopes.pair, nullptr);
            }
        }
    return chance;
}

static double crossEntropy(double chance, double answer) {
    chance = std::clamp(chance, 1e-6, 1 - 1e-6);
    return -(answer * std::log(chance) + (1 - answer) * std::log(1 - chance));
}

template <class Work>
static void parallel(int threads, Work work) {
    std::vector<std::thread> others;
    for (int id = 1; id < threads; id++) others.emplace_back(work, id);
    work(0);
    for (std::thread& t : others) t.join();
}

Mistakes learnNetwork(const Dex& dex, const std::vector<Example>& examples, Network& net, const LearnOptions& options,
                      const std::function<void(int, const Mistakes&)>& report) {
    const int threads = std::max(1, options.threads);
    // Working out the inputs is the slow part, so do it once.
    std::vector<NetworkInputs> inputs(examples.size());
    std::vector<size_t> practice, aside;
    for (size_t i = 0; i < examples.size(); i++) (examples[i].battle % 10 == 9 ? aside : practice).push_back(i);
    if (practice.empty() || aside.empty()) throw std::runtime_error("too few battles to learn from");
    parallel(threads, [&](int id) {
        for (size_t i = static_cast<size_t>(id); i < examples.size(); i += static_cast<size_t>(threads)) {
            inputs[i] = NetworkInputs{};
            net.look(dex, examples[i].state, Matchups(dex, examples[i].state), inputs[i], nullptr, options.teamOf ? options.teamOf(examples[i]) : nullptr);
        }
    });
    auto answer = [&](const Example& e) { return e.result < 0 ? e.value : static_cast<float>(options.trustResult * e.result + (1 - options.trustResult) * e.value); };
    auto check = [&] {
        std::vector<Mistakes> parts(static_cast<size_t>(threads));
        parallel(threads, [&](int id) {
            for (size_t k = static_cast<size_t>(id); k < aside.size(); k += static_cast<size_t>(threads)) {
                const NetworkInputs& in = inputs[aside[k]];
                const float a = answer(examples[aside[k]]);
                parts[static_cast<size_t>(id)].network += crossEntropy(1 / (1 + std::exp(-static_cast<double>(net.lead(in)))), a);
                parts[static_cast<size_t>(id)].formula += crossEntropy(1 / (1 + std::exp(-static_cast<double>(in.lead))), a);
                parts[static_cast<size_t>(id)].least += crossEntropy(a, a);
            }
        });
        Mistakes sum;
        for (const Mistakes& m : parts) { sum.network += m.network / static_cast<double>(aside.size()); sum.formula += m.formula / static_cast<double>(aside.size()); sum.least += m.least / static_cast<double>(aside.size()); }
        return sum;
    };

    // A new network starts with small random numbers, except the last step, which starts at 0:
    // its first opinion is exactly the formula's.
    Rng rng(options.seed);
    float* numbers = reinterpret_cast<float*>(&net.table);
    if (std::all_of(numbers, numbers + Network::kNumbers, [](float x) { return x == 0; })) {
        auto fill = [&](float* from, size_t count, double size) { for (size_t i = 0; i < count; i++) from[i] = static_cast<float>((rng.unit() * 2 - 1) * size); };
        fill(&net.table.pair[0][0], sizeof net.table.pair / sizeof(float), 0.6);
        fill(&net.table.mon[0][0], sizeof net.table.mon / sizeof(float), 0.25);
        fill(&net.table.hidden[0][0], sizeof net.table.hidden / sizeof(float), 0.1);
    }

    // "Adam": every number gets its own step size, from the average and the spread of its recent slopes.
    constexpr size_t kBatch = 512;
    constexpr double kKeep = 0.9, kKeepSpread = 0.999;
    std::vector<double> average(Network::kNumbers), spread(Network::kNumbers);
    std::vector<Network::Table> slopes(static_cast<size_t>(threads));
    const size_t batches = std::max<size_t>(1, practice.size() / kBatch), allSteps = batches * static_cast<size_t>(options.passes);
    size_t steps = 0;
    Mistakes mistakes;
    const size_t helpers = static_cast<size_t>(threads);
    // The threads stay alive the whole time and wait for each other after every batch.
    // The last one to arrive changes the numbers while the others wait.
    size_t batch = 0;
    auto change = [&]() noexcept {
        steps++;
        const double rate = options.step * 0.5 * (1 + std::cos(3.14159265 * static_cast<double>(steps) / static_cast<double>(allSteps)));
        const double fixAverage = 1 - std::pow(kKeep, static_cast<double>(steps)), fixSpread = 1 - std::pow(kKeepSpread, static_cast<double>(steps));
        for (size_t i = 0; i < Network::kNumbers; i++) {
            double slope = 0;
            for (const Network::Table& part : slopes) slope += reinterpret_cast<const float*>(&part)[i];
            average[i] = kKeep * average[i] + (1 - kKeep) * slope;
            spread[i] = kKeepSpread * spread[i] + (1 - kKeepSpread) * slope * slope;
            numbers[i] -= static_cast<float>(rate * (average[i] / fixAverage / (std::sqrt(spread[i] / fixSpread) + 1e-8) + 0.01 * numbers[i]));
        }
        batch++;
    };
    for (int pass = 0; pass < options.passes; pass++) {
        for (size_t i = practice.size() - 1; i > 0; i--) std::swap(practice[i], practice[rng.next() % (i + 1)]);
        batch = 0;
        std::barrier ready(threads, change);
        parallel(threads, [&](int id) {
            while (batch < batches) {
                Network::Table& mine = slopes[static_cast<size_t>(id)];
                mine = Network::Table{};
                const size_t from = batch * kBatch, to = std::min(practice.size(), from + kBatch);
                for (size_t k = from + static_cast<size_t>(id); k < to; k += helpers)
                    addSlopes(net, inputs[practice[k]], answer(examples[practice[k]]), 1.0f / static_cast<float>(to - from), mine);
                ready.arrive_and_wait();
            }
        });
        mistakes = check();
        if (report) report(pass + 1, mistakes);
    }
    return mistakes;
}

// ---------------------------------------------------------------- files

template <class Item>
static void saveAll(const std::string& path, const std::vector<Item>& items) {
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(items.data()), static_cast<std::streamsize>(items.size() * sizeof(Item)));
    if (!out.flush()) throw std::runtime_error("cannot save " + path);
}

template <class Item>
static void addAll(const std::string& path, std::vector<Item>& items) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in || static_cast<size_t>(in.tellg()) % sizeof(Item) != 0) throw std::runtime_error("no usable positions in " + path + "; were they made by another version?");
    const size_t count = static_cast<size_t>(in.tellg()) / sizeof(Item), before = items.size();
    in.seekg(0);
    items.resize(before + count);
    in.read(reinterpret_cast<char*>(items.data() + before), static_cast<std::streamsize>(count * sizeof(Item)));
}

void saveExamples(const std::string& path, const std::vector<Example>& examples) { saveAll(path, examples); }
void loadExamples(const std::string& path, std::vector<Example>& examples) { addAll(path, examples); }
void saveMoveLessons(const std::string& path, const std::vector<MoveLesson>& lessons) { saveAll(path, lessons); }
void loadMoveLessons(const std::string& path, std::vector<MoveLesson>& lessons) { addAll(path, lessons); }
