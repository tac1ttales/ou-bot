#include "reply_model.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <stdexcept>

#include "damage.h"

// ---------------------------------------------------------------- what the network sees

namespace {

float share(double x) { return static_cast<float>(std::clamp(x, 0.0, 1.0)); }

int boostSum(const Side& side) {
    int sum = 0;
    for (int i = 0; i <= SPE; i++) sum += side.boosts[i];
    return std::clamp(sum, -4, 4);
}

// The most damage that these moves do, as a part of the target's remaining HP.
double hurt(const Dex& dex, const State& s, int attacker, const std::vector<int>& moves) {
    double most = 0;
    for (const MoveSlot& slot : s.sides[attacker].mon().moves) {
        if (slot.id < 0 || std::find(moves.begin(), moves.end(), slot.id) == moves.end()) continue;
        const MoveData& move = dex.move(slot.id);
        if (move.damaging()) most = std::max(most, calcDamage(dex, s, attacker, move).at(92) * (move.minHits + move.maxHits) / 2.0 / std::max<int>(1, s.sides[1 - attacker].mon().hp));
    }
    return std::min(1.0, most);
}

// How well the attacker's own types hit this Pokemon: 0 to 4.
double typeDanger(const Dex& dex, const Mon& attacker, const Mon& target) {
    double most = 0;
    for (const Type t : attacker.types) {
        if (t == Type::None) continue;
        double factor = 1;
        for (const Type d : target.types) if (d != Type::None) factor *= dex.effectiveness(t, d);
        most = std::max(most, factor);
    }
    return most;
}

}  // namespace

ReplyModel::Question ReplyModel::describe(const Simulator& sim, const State& s, int side, const ChoiceList& choices, const Past& past, int rating) {
    const Dex& dex = sim.dex();
    Question q;
    q.options.resize(static_cast<size_t>(choices.count));
    const Side &me = s.sides[side], &foe = s.sides[1 - side];
    if (me.active < 0 || foe.active < 0) return q;
    const Mon &mine = me.mon(), &theirs = foe.mon();
    q.own = mine.species;
    q.other = theirs.species;
    const std::vector<ChoiceVector> known = describeChoices(sim, s, side, choices);

    // --- What happened earlier ---
    std::vector<int> shown;                              // moves that their opponent's Pokemon has used
    std::vector<int> entered(6), answered(6);            // how often each Pokemon came in, and against this one
    std::vector<int> used(4), usedHere(4);
    int turns = 0, switches = 0, metBefore = 0, ranBefore = 0;
    bool justSwitched = false, otherJustSwitched = false, ranLastTime = false;
    auto slotOf = [&](const std::string& species) {
        const int index = dex.speciesIndex(species);
        for (int i = 0; i < 6; i++) if (index >= 0 && me.mons[i].species == index) return i;
        return -1;
    };
    if (past.own) for (const SeenAction& a : past.own->actions) {
        if (a.turn >= past.turn) break;
        turns++;
        const bool switched = a.action == "switch";
        switches += switched;
        justSwitched = switched && a.turn == past.turn - 1;
        const bool samePair = dex.speciesIndex(a.theirs) == mine.species && dex.speciesIndex(a.ours) == theirs.species;
        if (samePair) { metBefore++; ranBefore += switched; ranLastTime = switched; }
        if (switched) {
            const int slot = slotOf(a.into);
            if (slot >= 0) { entered[static_cast<size_t>(slot)]++; answered[static_cast<size_t>(slot)] += dex.speciesIndex(a.ours) == theirs.species; }
        } else if (dex.speciesIndex(a.theirs) == mine.species) {
            const int move = dex.moveIndex(a.action);
            for (size_t i = 0; i < 4; i++) if (mine.moves[i].id == move) { used[i]++; usedHere[i] += samePair; }
        }
    }
    if (past.other) for (const SeenAction& a : past.other->actions) {
        if (a.turn >= past.turn) break;
        otherJustSwitched = a.action == "switch" && a.turn == past.turn - 1;
        if (a.action != "switch" && dex.speciesIndex(a.theirs) == theirs.species) shown.push_back(dex.moveIndex(a.action));
    }

    // --- The position ---
    double danger = 0, best = 0, safest = 1, koFirst = 0;
    int safe = 0;
    for (const ChoiceVector& f : known) {
        danger = std::max<double>(danger, f[CF_leavesDanger]);
        best = std::max<double>(best, f[CF_damage]);
        koFirst = std::max<double>(koFirst, f[CF_knocksOutFirst]);
        if (f[CF_switches] > 0) { safest = std::min<double>(safest, f[CF_takesDamage]); safe += f[CF_takesDamage] < 0.34f; }
    }
    const int mySpeed = effectiveSpeed(s, side), otherSpeed = effectiveSpeed(s, 1 - side);
    size_t n = 0;
    auto add = [&](double x) { q.situation.at(n++) = static_cast<float>(x); };
    add(1);
    add(rating ? HumanModel::ratingFactor(rating) : 0);
    add(rating > 0);
    add(static_cast<double>(mine.hp) / mine.maxhp);
    add(static_cast<double>(theirs.hp) / theirs.maxhp);
    add(mine.status != Status::None);
    add(mine.status == Status::Toxic);
    add(theirs.status != Status::None);
    add(std::min<int>(me.turnsActive, 4) / 4.0);
    add(me.turnsActive == 0);
    add(std::min<int>(foe.turnsActive, 4) / 4.0);
    add(foe.turnsActive == 0);
    add(me.aliveCount() / 6.0);
    add(foe.aliveCount() / 6.0);
    add(boostSum(me) / 2.0);
    add(boostSum(foe) / 2.0);
    add(me.stealthRock);
    add(me.spikes / 3.0);
    add(foe.stealthRock);
    add(foe.spikes / 3.0);
    add(me.gimmickUsed);
    add(foe.gimmickUsed);
    add(danger);
    add(danger >= 1);
    add(best);
    add(koFirst);
    add(s.trickRoom ? mySpeed < otherSpeed : mySpeed > otherSpeed);
    add(safest);
    add(safe / 5.0);
    add(foe.subHp > 0);
    add(foe.choiceLock >= 0);
    add(hurt(dex, s, 1 - side, shown));                          // what they have seen can hit this hard
    add(typeDanger(dex, theirs, mine) / 2);
    add(typeDanger(dex, mine, theirs) / 2);
    add((switches + 1.0) / (turns + 5.0));
    add(std::min(turns, 20) / 20.0);
    add(justSwitched);
    add(otherJustSwitched);
    add(metBefore ? static_cast<double>(ranBefore) / metBefore : 0.2);
    add(ranLastTime);

    // --- Every choice ---
    for (int c = 0; c < choices.count; c++) {
        const Choice choice = choices.list[c];
        Question::Option& o = q.options[static_cast<size_t>(c)];
        std::copy(known[static_cast<size_t>(c)].begin(), known[static_cast<size_t>(c)].end(), o.facts.begin());
        float* f = o.facts.data() + kChoiceFeatures;
        if (choice.isSwitch()) {
            const size_t slot = static_cast<size_t>(choice.slot());
            const Mon& next = me.mons[slot];
            o.species = next.species;
            State there = s;
            there.sides[side].active = static_cast<int8_t>(slot);
            there.sides[side].boosts = {};
            there.sides[side].vols = 0;
            f[0] = std::min(entered[slot], 3) / 3.0f;
            f[1] = entered[slot] == 0 && next.hp == next.maxhp;             // probably still a secret
            f[2] = answered[slot] > 0;
            f[3] = share(hurt(dex, there, 1 - side, shown));
            f[4] = static_cast<float>(typeDanger(dex, theirs, next) / 2);
            f[5] = static_cast<float>(typeDanger(dex, next, theirs) / 2);
            f[6] = next.status != Status::None;
            f[7] = known[static_cast<size_t>(c)][CF_takesDamage] - static_cast<float>(safest);    // 0 = nobody is safer
            f[8] = static_cast<float>(danger) - known[static_cast<size_t>(c)][CF_takesDamage];    // safer than staying in
            f[9] = mine.ability == Ability::regenerator ? 1 - static_cast<float>(mine.hp) / mine.maxhp : 0;
        } else if (choice.isMove() && choice.code != Choice::kStruggle) {
            const size_t slot = static_cast<size_t>(choice.slot());
            o.move = mine.moves[slot].id;
            f[10] = std::min(used[slot], 4) / 4.0f;
            f[11] = used[slot] == 0;
            f[12] = usedHere[slot] > 0;
            f[13] = me.choiceLock >= 0;
            f[14] = static_cast<float>(best) - known[static_cast<size_t>(c)][CF_damage];          // another one hurts more
            f[15] = choice.gimmick() ? share(danger) : 0;
        }
    }
    return q;
}

// ---------------------------------------------------------------- the network

ReplyModel::Layout ReplyModel::layoutFor(const Dex& dex) {
    Layout l{};
    l.speciesCount = static_cast<int>(dex.speciesCount());
    l.moveCount = static_cast<int>(dex.moveCount());
    size_t next = 0;
    auto part = [&](size_t size) { const size_t start = next; next += size; return start; };
    l.option = part(kOption * kHidden);
    l.situation = part(kSituation * kHidden);
    l.own = part(static_cast<size_t>(l.speciesCount) * kHidden);
    l.other = part(static_cast<size_t>(l.speciesCount) * kHidden);
    l.species = part(static_cast<size_t>(l.speciesCount) * kHidden);
    l.move = part(static_cast<size_t>(l.moveCount) * kHidden);
    l.second = part(kHidden * kSecond);
    l.secondBias = part(kSecond);
    l.out = part(kSecond);
    l.size = next;
    return l;
}

void ReplyModel::reset(const Dex& dex, uint64_t seed) {
    at = layoutFor(dex);
    numbers.assign(at.size, 0.0f);
    Rng rng(seed);
    auto fill = [&](size_t from, size_t count, double size) { for (size_t i = 0; i < count; i++) numbers[from + i] = static_cast<float>((rng.unit() - 0.5) * 2 * size); };
    fill(at.option, kOption * kHidden, 0.15);
    fill(at.situation, kSituation * kHidden, 0.15);
    fill(at.second, kHidden * kSecond, 0.2);
    fill(at.out, kSecond, 0.2);                 // the tables of Pokemon and moves start at 0: nothing known
}

struct ReplyModel::Work {
    std::array<float, kHidden> shared{};                                 // the part that all choices have in common
    struct Cells { std::array<float, kHidden> first; std::array<float, kSecond> second; };
    std::vector<Cells> cells;
    std::vector<double> chances;
};

void ReplyModel::run(const Question& q, Work& w) const {
    const float* x = numbers.data();
    auto addRow = [&](std::array<float, kHidden>& to, size_t row, float times) { const float* from = x + row; for (int h = 0; h < kHidden; h++) to[h] += times * from[h]; };
    w.shared.fill(0);
    for (int i = 0; i < kSituation; i++) if (q.situation[i] != 0) addRow(w.shared, at.situation + static_cast<size_t>(i) * kHidden, q.situation[i]);
    if (q.own >= 0) addRow(w.shared, at.own + static_cast<size_t>(q.own) * kHidden, 1);
    if (q.other >= 0) addRow(w.shared, at.other + static_cast<size_t>(q.other) * kHidden, 1);
    w.cells.resize(q.options.size());
    w.chances.resize(q.options.size());
    double highest = -1e9, total = 0;
    for (size_t c = 0; c < q.options.size(); c++) {
        const Question::Option& o = q.options[c];
        auto& [first, second] = w.cells[c];
        first = w.shared;
        for (int i = 0; i < kOption; i++) if (o.facts[i] != 0) addRow(first, at.option + static_cast<size_t>(i) * kHidden, o.facts[i]);
        if (o.species >= 0) addRow(first, at.species + static_cast<size_t>(o.species) * kHidden, 1);
        if (o.move >= 0) addRow(first, at.move + static_cast<size_t>(o.move) * kHidden, 1);
        for (float& v : first) v = std::max(v, 0.0f);
        double score = 0;
        for (int k = 0; k < kSecond; k++) {
            const float* row = x + at.second + static_cast<size_t>(k) * kHidden;
            float sum = x[at.secondBias + static_cast<size_t>(k)];
            for (int h = 0; h < kHidden; h++) sum += row[h] * first[h];
            second[k] = std::max(sum, 0.0f);
            score += x[at.out + static_cast<size_t>(k)] * second[k];
        }
        w.chances[c] = score;
        highest = std::max(highest, score);
    }
    for (double& v : w.chances) total += v = std::exp(v - highest);
    for (double& v : w.chances) v /= total;
}

std::vector<double> ReplyModel::chances(const Question& question) const {
    Work work;
    run(question, work);
    return work.chances;
}

double ReplyModel::learnFrom(const Question& q, int picked, std::vector<float>& slopes) const {
    thread_local Work w;
    run(q, w);
    const float* x = numbers.data();
    float* g = slopes.data();
    std::array<float, kHidden> sharedSlope{};
    auto spread = [&](size_t row, float times, const std::array<float, kHidden>& slope) { float* to = g + row; for (int h = 0; h < kHidden; h++) to[h] += times * slope[h]; };
    for (size_t c = 0; c < q.options.size(); c++) {
        const Question::Option& o = q.options[c];
        const auto& [first, second] = w.cells[c];
        // Backwards through the network: from the score, to the second layer, to the first.
        const float error = static_cast<float>(w.chances[c]) - (static_cast<int>(c) == picked ? 1.0f : 0.0f);
        std::array<float, kHidden> slope{};
        for (int k = 0; k < kSecond; k++) {
            if (second[k] <= 0) continue;
            g[at.out + static_cast<size_t>(k)] += error * second[k];
            const float back = error * x[at.out + static_cast<size_t>(k)];
            g[at.secondBias + static_cast<size_t>(k)] += back;
            const float* row = x + at.second + static_cast<size_t>(k) * kHidden;
            float* to = g + at.second + static_cast<size_t>(k) * kHidden;
            for (int h = 0; h < kHidden; h++) { to[h] += back * first[h]; slope[h] += back * row[h]; }
        }
        for (int h = 0; h < kHidden; h++) if (first[h] <= 0) slope[h] = 0;
        for (int i = 0; i < kOption; i++) if (o.facts[i] != 0) spread(at.option + static_cast<size_t>(i) * kHidden, o.facts[i], slope);
        if (o.species >= 0) spread(at.species + static_cast<size_t>(o.species) * kHidden, 1, slope);
        if (o.move >= 0) spread(at.move + static_cast<size_t>(o.move) * kHidden, 1, slope);
        for (int h = 0; h < kHidden; h++) sharedSlope[h] += slope[h];
    }
    for (int i = 0; i < kSituation; i++) if (q.situation[i] != 0) spread(at.situation + static_cast<size_t>(i) * kHidden, q.situation[i], sharedSlope);
    if (q.own >= 0) spread(at.own + static_cast<size_t>(q.own) * kHidden, 1, sharedSlope);
    if (q.other >= 0) spread(at.other + static_cast<size_t>(q.other) * kHidden, 1, sharedSlope);
    return -std::log(std::max(1e-9, w.chances[static_cast<size_t>(picked)]));
}

// ---------------------------------------------------------------- the file

// One row per line: the name of the part, for a Pokemon or move its name, and then the numbers.
// Pokemon and moves that never came up keep zeros and are left out.
void ReplyModel::save(const Dex& dex, const std::string& file, const std::string& note) const {
    std::ofstream out(file);
    out << "# " << note << "\nsizes " << kOption << ' ' << kSituation << ' ' << kHidden << ' ' << kSecond << '\n';
    auto row = [&](const std::string& name, size_t from, int count) {
        const float* x = numbers.data() + from;
        if (std::all_of(x, x + count, [](float v) { return std::abs(v) < 0.0005f; })) return;
        out << name;
        char text[24];
        for (int i = 0; i < count; i++) { std::snprintf(text, sizeof text, " %.3g", x[i]); out << text; }
        out << '\n';
    };
    auto table = [&](const char* name, size_t from, int rows, int columns, auto label) {
        for (int i = 0; i < rows; i++) row(std::string(name) + ' ' + label(i), from + static_cast<size_t>(i) * static_cast<size_t>(columns), columns);
    };
    const auto number = [](int i) { return std::to_string(i); };
    const auto species = [&](int i) { return dex.species(i).id; };
    table("option", at.option, kOption, kHidden, number);
    table("situation", at.situation, kSituation, kHidden, number);
    table("own", at.own, at.speciesCount, kHidden, species);
    table("other", at.other, at.speciesCount, kHidden, species);
    table("species", at.species, at.speciesCount, kHidden, species);
    table("move", at.move, at.moveCount, kHidden, [&](int i) { return dex.move(i).id; });
    table("second", at.second, kSecond, kHidden, number);
    row("bias 0", at.secondBias, kSecond);
    row("out 0", at.out, kSecond);
    if (!out) throw std::runtime_error("cannot write " + file);
}

void ReplyModel::load(const Dex& dex, const std::string& file) {
    std::ifstream in(file);
    if (!in) throw std::runtime_error("cannot read " + file);
    at = layoutFor(dex);
    numbers.assign(at.size, 0.0f);
    bool sized = false;
    for (std::string line; std::getline(in, line);) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream words(line);
        std::string part, name;
        words >> part;
        if (part == "sizes") {
            int option = 0, situation = 0, hidden = 0, second = 0;
            words >> option >> situation >> hidden >> second;
            sized = option == kOption && situation == kSituation && hidden == kHidden && second == kSecond;
            if (!sized) break;
            continue;
        }
        words >> name;
        int index = -1, columns = kHidden;
        size_t from = 0;
        int rows = 0;
        if (part == "own" || part == "other" || part == "species") {
            index = dex.speciesIndex(name);
            rows = at.speciesCount;
            from = part == "own" ? at.own : part == "other" ? at.other : at.species;
        } else if (part == "move") {
            index = dex.moveIndex(name);
            rows = at.moveCount;
            from = at.move;
        } else {
            index = std::atoi(name.c_str());
            if (part == "option") { rows = kOption; from = at.option; }
            else if (part == "situation") { rows = kSituation; from = at.situation; }
            else if (part == "second") { rows = kSecond; from = at.second; }
            else if (part == "bias" || part == "out") { rows = 1; columns = kSecond; from = part == "out" ? at.out : at.secondBias; }
            if (index >= rows) throw std::runtime_error("bad line in " + file + ": " + part + ' ' + name);
        }
        if (index < 0) continue;                                         // a Pokemon that this game data doesn't have
        for (int i = 0; i < columns; i++)
            if (!(words >> numbers[from + static_cast<size_t>(index) * static_cast<size_t>(columns) + static_cast<size_t>(i)])) throw std::runtime_error("a line is too short in " + file);
    }
    if (!sized) throw std::runtime_error(file + " was made by another version of the bot; learn again");
}
