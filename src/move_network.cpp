#include "move_network.h"

#include <algorithm>
#include <barrier>
#include <cmath>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <thread>

MoveQuestion MoveNetwork::ask(const Simulator& sim, const HumanModel& people, const State& s, int side, const ChoiceList& choices) {
    MoveQuestion q;
    q.count = choices.count;
    TeraFacts tera;
    const std::vector<ChoiceVector> described = describeChoices(sim, s, side, choices, &tera);
    const std::vector<double> usual = people.chances(described, movesOf(s, side, choices), kStrongRating, &tera);
    ChoiceVector average{};
    for (const ChoiceVector& f : described) for (size_t i = 0; i < f.size(); i++) average[i] += f[i] / static_cast<float>(described.size());

    const Side &me = s.sides[side], &foe = s.sides[1 - side];
    const auto health = [](const Side& x) { return x.active >= 0 ? static_cast<float>(x.mon().hp) / x.mon().maxhp : 0; };
    const auto turns = [](const Side& x) { return static_cast<float>(std::min<int>(x.turnsActive, 5)) / 5; };
    // The part of its moves that were never used: a secret to the other player.
    const auto unseen = [&](const Mon& m) {
        int n = 0;
        for (const MoveSlot& slot : m.moves) n += slot.id >= 0 && slot.pp >= sim.dex().move(slot.id).pp;
        return static_cast<float>(n) / 4;
    };
    const bool foeIn = foe.active >= 0;
    const int last = foeIn && foe.lastMove >= 0 ? foe.mon().moves[static_cast<size_t>(foe.lastMove)].id : -1;
    const std::array<float, kPositionFacts> facts{health(me), health(foe), me.aliveCount() / 6.0f, foe.aliveCount() / 6.0f, me.needSwitch ? 1.0f : 0.0f,
                                                  turns(me), turns(foe), foeIn ? unseen(foe.mon()) : 0, last >= 0 && sim.dex().move(last).damaging() ? 1.0f : 0.0f,
                                                  last >= 0 && !sim.dex().move(last).damaging() ? 1.0f : 0.0f, foe.gimmickUsed ? 0.0f : 1.0f};
    for (size_t c = 0; c < described.size(); c++) {
        auto to = std::copy(described[c].begin(), described[c].end(), q.inputs[c].begin());
        to = std::copy(average.begin(), average.end(), to);
        to = std::copy(facts.begin(), facts.end(), to);
        const Choice choice = choices.list[c];
        if (choice.isSwitch()) {
            to[2] = unseen(me.mons[static_cast<size_t>(choice.slot())]);
        } else if (choice.isMove() && choice.code != Choice::kStruggle && me.active >= 0) {
            const MoveSlot& slot = me.mon().moves[static_cast<size_t>(choice.slot())];
            to[0] = static_cast<float>(std::min<int>(slot.pp, 8)) / 8;
            to[1] = slot.id >= 0 && slot.pp >= sim.dex().move(slot.id).pp;      // would show a new move
        }
        q.human[c] = static_cast<float>(std::log(std::max(usual[c], 1e-6)));
    }
    return q;
}

// The hidden numbers of one choice, and its score.
static float scoreOf(const MoveNetwork::Table& t, const std::array<float, kMoveInputs>& in, float* hidden) {
    std::copy(t.hidden[kMoveInputs], t.hidden[kMoveInputs] + kMoveHidden, hidden);
    for (int i = 0; i < kMoveInputs; i++) {
        const float x = in[static_cast<size_t>(i)];
        if (x != 0) for (int o = 0; o < kMoveHidden; o++) hidden[o] += x * t.hidden[i][o];
    }
    float score = 0;
    for (int o = 0; o < kMoveHidden; o++) {
        hidden[o] = hidden[o] > 0 ? hidden[o] : 0;
        score += hidden[o] * t.out[o];
    }
    return score;
}

// Turns scores into chances: a score 1 higher means 2.7 times as likely.
static void toChances(std::array<float, 14>& scores, int count) {
    const float highest = *std::max_element(scores.begin(), scores.begin() + count);
    float total = 0;
    for (int c = 0; c < count; c++) total += scores[static_cast<size_t>(c)] = std::exp(scores[static_cast<size_t>(c)] - highest);
    for (int c = 0; c < count; c++) scores[static_cast<size_t>(c)] /= total;
}

std::array<float, 14> MoveNetwork::answer(const MoveQuestion& q) const {
    std::array<float, 14> out{};
    float hidden[kMoveHidden];
    for (size_t c = 0; c < static_cast<size_t>(q.count); c++) out[c] = q.human[c] + scoreOf(table, q.inputs[c], hidden);
    toChances(out, q.count);
    return out;
}

// ---------------------------------------------------------------- learning

double addMoveSlopes(const MoveNetwork& net, const MoveLesson& lesson, float importance, MoveNetwork::Table& slopes) {
    const MoveQuestion& q = lesson.question;
    float hidden[14][kMoveHidden];
    std::array<float, 14> chances{};
    for (size_t c = 0; c < static_cast<size_t>(q.count); c++) chances[c] = q.human[c] + scoreOf(net.table, q.inputs[c], hidden[c]);
    toChances(chances, q.count);
    double error = 0;
    for (size_t c = 0; c < static_cast<size_t>(q.count); c++) {
        error -= lesson.share[c] * std::log(std::max(chances[c], 1e-9f));
        const float slope = importance * (chances[c] - lesson.share[c]);   // of the score
        float back[kMoveHidden];
        for (int o = 0; o < kMoveHidden; o++) {
            slopes.out[o] += slope * hidden[c][o];
            back[o] = hidden[c][o] > 0 ? slope * net.table.out[o] : 0;
            slopes.hidden[kMoveInputs][o] += back[o];
        }
        for (int i = 0; i < kMoveInputs; i++) {
            const float x = q.inputs[c][static_cast<size_t>(i)];
            if (x != 0) for (int o = 0; o < kMoveHidden; o++) slopes.hidden[i][o] += x * back[o];
        }
    }
    return error;
}

template <class Work>
static void parallel(int threads, Work work) {
    std::vector<std::thread> others;
    for (int id = 1; id < threads; id++) others.emplace_back(work, id);
    work(0);
    for (std::thread& t : others) t.join();
}

static MoveMistakes check(const std::vector<MoveLesson>& lessons, const MoveNetwork& net) {
    MoveMistakes sum;
    double count = 0;
    for (const MoveLesson& l : lessons) {
        if (!l.heldOut) continue;
        const std::array<float, 14> chances = net.answer(l.question);
        for (size_t c = 0; c < static_cast<size_t>(l.question.count); c++) {
            if (l.share[c] <= 0) continue;
            sum.network -= l.share[c] * std::log(std::max(chances[c], 1e-9f));
            sum.human -= l.share[c] * l.question.human[c];
            sum.least -= l.share[c] * std::log(l.share[c]);
        }
        count++;
    }
    return {sum.network / count, sum.human / count, sum.least / count};
}

// The same method as learnNetwork in network_trainer.cpp, which explains it.
MoveMistakes learnMoves(const std::vector<MoveLesson>& lessons, MoveNetwork& net, int passes, double step, int threads, uint64_t seed,
                        const std::function<void(int, const MoveMistakes&)>& report) {
    std::vector<size_t> practice;
    for (size_t i = 0; i < lessons.size(); i++) if (!lessons[i].heldOut) practice.push_back(i);
    if (practice.empty() || practice.size() == lessons.size()) throw std::runtime_error("too few positions to learn from");
    Rng rng(seed);
    float* numbers = reinterpret_cast<float*>(&net.table);
    if (std::all_of(numbers, numbers + MoveNetwork::kNumbers, [](float x) { return x == 0; }))
        for (auto& row : net.table.hidden) for (float& x : row) x = static_cast<float>((rng.unit() * 2 - 1) * 0.25);

    constexpr size_t kBatch = 256;
    constexpr double kKeep = 0.9, kKeepSpread = 0.999;
    std::vector<double> average(MoveNetwork::kNumbers), spread(MoveNetwork::kNumbers);
    std::vector<MoveNetwork::Table> slopes(static_cast<size_t>(threads));
    const size_t batches = std::max<size_t>(1, practice.size() / kBatch), allSteps = batches * static_cast<size_t>(passes);
    size_t steps = 0, batch = 0;
    auto change = [&]() noexcept {
        steps++;
        const double rate = step * 0.5 * (1 + std::cos(3.14159265 * static_cast<double>(steps) / static_cast<double>(allSteps)));
        const double fixAverage = 1 - std::pow(kKeep, static_cast<double>(steps)), fixSpread = 1 - std::pow(kKeepSpread, static_cast<double>(steps));
        for (size_t i = 0; i < MoveNetwork::kNumbers; i++) {
            double slope = 0;
            for (const MoveNetwork::Table& part : slopes) slope += reinterpret_cast<const float*>(&part)[i];
            average[i] = kKeep * average[i] + (1 - kKeep) * slope;
            spread[i] = kKeepSpread * spread[i] + (1 - kKeepSpread) * slope * slope;
            numbers[i] -= static_cast<float>(rate * (average[i] / fixAverage / (std::sqrt(spread[i] / fixSpread) + 1e-8) + 0.01 * numbers[i]));
        }
        batch++;
    };
    MoveMistakes mistakes;
    for (int pass = 0; pass < passes; pass++) {
        for (size_t i = practice.size() - 1; i > 0; i--) std::swap(practice[i], practice[rng.next() % (i + 1)]);
        batch = 0;
        std::barrier ready(threads, change);
        parallel(threads, [&](int id) {
            while (batch < batches) {
                MoveNetwork::Table& mine = slopes[static_cast<size_t>(id)];
                mine = MoveNetwork::Table{};
                const size_t from = batch * kBatch, to = std::min(practice.size(), from + kBatch);
                for (size_t k = from + static_cast<size_t>(id); k < to; k += static_cast<size_t>(threads))
                    addMoveSlopes(net, lessons[practice[k]], 1.0f / static_cast<float>(to - from), mine);
                ready.arrive_and_wait();
            }
        });
        mistakes = check(lessons, net);
        if (report) report(pass + 1, mistakes);
    }
    return mistakes;
}

// ---------------------------------------------------------------- files

void MoveNetwork::save(const std::string& path, const std::string& comment) const {
    std::ofstream out(path);
    out << "# " << comment << "\nsize " << kNumbers << "\n";
    const float* numbers = reinterpret_cast<const float*>(&table);
    for (size_t i = 0; i < kNumbers; i++) out << numbers[i] << (i % 16 == 15 ? '\n' : ' ');
    out << "\n";
    if (!out.flush()) throw std::runtime_error("cannot save the move network in " + path);
}

MoveNetwork MoveNetwork::load(const std::string& path) {
    std::ifstream in(path);
    std::string line, word;
    size_t size = 0;
    if (!in || !std::getline(in, line) || !(in >> word >> size)) throw std::runtime_error("cannot read move network " + path);
    if (word != "size" || size != kNumbers) throw std::runtime_error(path + " was made for a move network of another size; train it again");
    MoveNetwork net;
    float* numbers = reinterpret_cast<float*>(&net.table);
    for (size_t i = 0; i < kNumbers; i++) if (!(in >> numbers[i])) throw std::runtime_error("move network file ends too early: " + path);
    return net;
}

void chooseGuide(SearchOptions& options, const Simulator& sim, const HumanModel& people, const std::string& what) {
    if (what == "human") {
        options.guide = [&](const State& s, int side, const ChoiceList& choices) { return people.chances(sim, s, side, choices, kStrongRating); };
        return;
    }
    const auto net = std::make_shared<const MoveNetwork>(MoveNetwork::load(what == "on" ? "data/networks/" + std::string(sim.dex().rules().format) + "-moves.txt" : what));
    options.guide = [&sim, &people, net](const State& s, int side, const ChoiceList& choices) {
        const std::array<float, 14> chances = net->answer(MoveNetwork::ask(sim, people, s, side, choices));
        return std::vector<double>(chances.begin(), chances.begin() + choices.count);
    };
}
