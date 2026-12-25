#include "habit_model.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <stdexcept>

constexpr int kFacts = ReplyModel::kOption;

// The values inside the GRU during one step: how far each gate is open, the proposed new content,
// and the memory afterwards.
struct HabitModel::Inside { Memory forget, reset, fresh, after; };

static float sigmoid(float x) { return 1 / (1 + std::exp(-x)); }

void HabitModel::reset(const std::array<float, kFacts>& sizes, uint64_t seed) {
    numbers.assign(kSize, 0.0f);
    scale = sizes;
    Rng rng(seed);
    for (size_t gate : {aForget, aReset, aNew})
        for (size_t i = 0; i < static_cast<size_t>(kInput + kMemory) * kMemory; i++) numbers[gate + i] = static_cast<float>((rng.unit() + rng.unit() + rng.unit() - 1.5) * 0.1);
    for (int m = 0; m < kMemory; m++) numbers[aForget + static_cast<size_t>(kInput + kMemory) * kMemory + static_cast<size_t>(m)] = -1;   // starts out forgetting slowly
    numbers[aDoubt] = 20;                       // earlier battles only say much after about 20 choices
    numbers[aTrust] = 1;
}

// What happened: how the choice differed from the expected one, the choice itself, and the position.
void HabitModel::look(const ReplyModel::Question& q, const std::vector<double>& usual, int picked, std::array<float, kInput>& input) const {
    const auto& did = q.options[static_cast<size_t>(picked)].facts;
    for (int i = 0; i < kFacts; i++) {
        double expected = 0;
        for (size_t c = 0; c < q.options.size(); c++) expected += usual[c] * q.options[c].facts[i];
        input[static_cast<size_t>(i)] = scale[i] * (did[i] - static_cast<float>(expected));
        input[static_cast<size_t>(kFacts + i)] = scale[i] * did[i];
    }
    std::copy(q.situation.begin(), q.situation.end(), input.begin() + 2 * kFacts);
}

// A gate's weights are stored input by input: kMemory numbers for the first input, and so on.
static void gate(const float* weights, const std::array<float, HabitModel::kInput>& input, const HabitModel::Memory& memory, HabitModel::Memory& out) {
    out.fill(0);
    auto add = [&](size_t row, float times) { const float* w = weights + row * HabitModel::kMemory; for (int m = 0; m < HabitModel::kMemory; m++) out[m] += times * w[m]; };
    for (size_t i = 0; i < HabitModel::kInput; i++) if (input[i] != 0) add(i, input[i]);
    for (size_t i = 0; i < HabitModel::kMemory; i++) add(HabitModel::kInput + i, memory[i]);
    add(HabitModel::kInput + HabitModel::kMemory, 1);
}

void HabitModel::next(const std::array<float, kInput>& input, const Memory& memory, Inside& in) const {
    gate(numbers.data() + aForget, input, memory, in.forget);
    gate(numbers.data() + aReset, input, memory, in.reset);
    Memory kept;
    for (int m = 0; m < kMemory; m++) { in.forget[m] = sigmoid(in.forget[m]); in.reset[m] = sigmoid(in.reset[m]); kept[m] = in.reset[m] * memory[m]; }
    gate(numbers.data() + aNew, input, kept, in.fresh);
    for (int m = 0; m < kMemory; m++) {
        in.fresh[m] = std::tanh(in.fresh[m]);
        in.after[m] = (1 - in.forget[m]) * memory[m] + in.forget[m] * in.fresh[m];
    }
}

HabitModel::Taste HabitModel::taste(const Memory& memory, const Traits& earlier) const {
    Taste out{};
    for (int m = 0; m < kMemory; m++) {
        const float* w = numbers.data() + aTaste + static_cast<size_t>(m) * kFacts;
        for (int i = 0; i < kFacts; i++) out[i] += memory[m] * w[i];
    }
    const float counts = 1 / static_cast<float>(earlier.choices + std::abs(numbers[aDoubt]) + 1);
    for (int i = 0; i < kFacts; i++) out[i] += numbers[aEarlier + static_cast<size_t>(i)] * scale[i] * earlier.more[i] * counts;
    return out;
}

static std::vector<double> corrected(const ReplyModel::Question& q, const std::vector<double>& usual, const HabitModel::Taste& taste, const std::array<float, kFacts>& scale, double trust) {
    std::vector<double> out(usual.size());
    double highest = -1e9, total = 0;
    for (size_t c = 0; c < out.size(); c++) {
        double score = trust * std::log(std::max(1e-9, usual[c]));
        for (int i = 0; i < kFacts; i++) score += scale[i] * q.options[c].facts[i] * taste[i];
        highest = std::max(highest, out[c] = score);
    }
    for (double& x : out) total += x = std::exp(x - highest);
    for (double& x : out) x /= total;
    return out;
}

std::vector<double> HabitModel::chances(const ReplyModel::Question& q, const std::vector<double>& usual, const Memory& memory, const Traits& earlier) const {
    return corrected(q, usual, taste(memory, earlier), scale, numbers[aTrust]);
}

void HabitModel::remember(const ReplyModel::Question& q, const std::vector<double>& usual, int picked, Memory& memory, Traits& game) const {
    std::array<float, kInput> input;
    look(q, usual, picked, input);
    for (int i = 0; i < kFacts; i++) if (scale[i] > 0) game.more[i] += input[static_cast<size_t>(i)] / scale[i];
    game.choices++;
    Inside inside;
    next(input, memory, inside);
    memory = inside.after;
}

double HabitModel::learnFrom(const std::vector<Step>& battle, const Traits& earlier, std::vector<float>& slopes) const {
    const size_t n = battle.size();
    std::vector<std::array<float, kInput>> inputs(n);
    std::vector<Memory> before(n + 1);
    std::vector<Inside> inside(n);
    std::vector<Taste> tasteSlopes(n);
    before[0].fill(0);
    float* g = slopes.data();
    double surprise = 0;
    // Forwards through the battle: predict each choice, then remember it.
    for (size_t t = 0; t < n; t++) {
        const Step& step = battle[t];
        const auto chances = corrected(*step.question, step.usual, taste(before[t], earlier), scale, numbers[aTrust]);
        surprise -= std::log(std::max(1e-9, chances[static_cast<size_t>(step.picked)]));
        Taste& slope = tasteSlopes[t];
        slope.fill(0);
        for (size_t c = 0; c < chances.size(); c++) {
            const float error = static_cast<float>(chances[c]) - (static_cast<int>(c) == step.picked ? 1.0f : 0.0f);
            for (int i = 0; i < kFacts; i++) slope[i] += error * scale[i] * step.question->options[c].facts[i];
            g[aTrust] += error * static_cast<float>(std::log(std::max(1e-9, step.usual[c])));
        }
        look(*step.question, step.usual, step.picked, inputs[t]);
        next(inputs[t], before[t], inside[t]);
        before[t + 1] = inside[t].after;
    }
    // And backwards: what should the memory have been, so that the later predictions were better?
    const float counts = 1 / static_cast<float>(earlier.choices + std::abs(numbers[aDoubt]) + 1);
    auto spread = [&](size_t gateStart, const std::array<float, kInput>& input, const Memory& memory, const Memory& slope, Memory* back) {
        float* to = g + gateStart;
        const float* w = numbers.data() + gateStart;
        for (size_t i = 0; i < kInput; i++) if (input[i] != 0) for (int m = 0; m < kMemory; m++) to[i * kMemory + static_cast<size_t>(m)] += input[i] * slope[m];
        for (size_t i = 0; i < kMemory; i++) {
            const size_t row = (kInput + i) * kMemory;
            float sum = 0;
            for (int m = 0; m < kMemory; m++) { to[row + static_cast<size_t>(m)] += memory[i] * slope[m]; sum += w[row + static_cast<size_t>(m)] * slope[m]; }
            (*back)[i] = sum;
        }
        for (int m = 0; m < kMemory; m++) to[static_cast<size_t>(kInput + kMemory) * kMemory + static_cast<size_t>(m)] += slope[m];
    };
    Memory later{};                              // the slope of the memory after this turn
    for (size_t t = n; t-- > 0;) {
        const Memory& memory = before[t];
        const Inside& in = inside[t];
        Memory forget, fresh, reset, kept, back1, back2, back3, slope;
        for (int m = 0; m < kMemory; m++) {
            forget[m] = later[m] * (in.fresh[m] - memory[m]) * in.forget[m] * (1 - in.forget[m]);
            fresh[m] = later[m] * in.forget[m] * (1 - in.fresh[m] * in.fresh[m]);
            kept[m] = in.reset[m] * memory[m];
        }
        spread(aNew, inputs[t], kept, fresh, &back1);
        for (int m = 0; m < kMemory; m++) reset[m] = back1[m] * memory[m] * in.reset[m] * (1 - in.reset[m]);
        spread(aForget, inputs[t], memory, forget, &back2);
        spread(aReset, inputs[t], memory, reset, &back3);
        const Taste& liked = tasteSlopes[t];
        for (int m = 0; m < kMemory; m++) {
            const float* w = numbers.data() + aTaste + static_cast<size_t>(m) * kFacts;
            float* to = g + aTaste + static_cast<size_t>(m) * kFacts;
            float sum = 0;
            for (int i = 0; i < kFacts; i++) { to[i] += memory[m] * liked[i]; sum += w[i] * liked[i]; }
            slope[m] = later[m] * (1 - in.forget[m]) + back1[m] * in.reset[m] + back2[m] + back3[m] + sum;
        }
        later = slope;
        for (int i = 0; i < kFacts; i++) {
            const float seen = scale[i] * earlier.more[i] * counts;
            g[aEarlier + static_cast<size_t>(i)] += liked[i] * seen;
            g[aDoubt] -= liked[i] * numbers[aEarlier + static_cast<size_t>(i)] * seen * counts * (numbers[aDoubt] < 0 ? -1.0f : 1.0f);
        }
    }
    return surprise;
}

void HabitModel::save(const std::string& file, const std::string& note) const {
    std::ofstream out(file);
    out << "# " << note << "\nsizes " << kFacts << ' ' << ReplyModel::kSituation << ' ' << kMemory << "\nscale";
    char text[24];
    for (float x : scale) { std::snprintf(text, sizeof text, " %.4g", x); out << text; }
    out << "\nnumbers\n";
    for (size_t i = 0; i < numbers.size(); i++) { std::snprintf(text, sizeof text, "%.3g%c", numbers[i], i % kMemory == kMemory - 1 ? '\n' : ' '); out << text; }
    out << '\n';
    if (!out) throw std::runtime_error("cannot write " + file);
}

void HabitModel::load(const std::string& file) {
    std::ifstream in(file);
    if (!in) throw std::runtime_error("cannot read " + file);
    std::string line, word;
    std::getline(in, line);                       // the note
    int facts = 0, situation = 0, memory = 0;
    in >> word >> facts >> situation >> memory;
    if (facts != kFacts || situation != ReplyModel::kSituation || memory != kMemory) throw std::runtime_error(file + " was made by another version of the bot; learn again");
    in >> word;
    for (float& x : scale) in >> x;
    in >> word;
    numbers.assign(kSize, 0.0f);
    for (float& x : numbers) if (!(in >> x)) throw std::runtime_error(file + " is cut off; learn again");
}
