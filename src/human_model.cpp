#include "human_model.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <stdexcept>

const char* const kChoiceFeatureNames[kChoiceFeatures] = {
#define X(name) #name,
    OUBOT_CHOICE_FEATURES(X)
#undef X
};
const char* const kTeraFeatureNames[kTeraFeatures] = {
#define X(name) #name,
    OUBOT_TERA_FEATURES(X)
#undef X
};

namespace {

// Average damage as a part of the target's remaining HP, up to 1.5.
double damageShare(const Dex& dex, const State& s, int attacker, const MoveData& move) {
    if (!move.damaging()) return 0;
    const double hits = (move.minHits + move.maxHits) / 2.0;
    return std::min(1.5, calcDamage(dex, s, attacker, move).at(92) * hits / std::max<int>(1, s.sides[1 - attacker].mon().hp));
}

double bestShare(const Dex& dex, const State& s, int attacker) {
    double best = 0;
    for (const MoveSlot& slot : s.sides[attacker].mon().moves)
        if (slot.id >= 0) best = std::max(best, damageShare(dex, s, attacker, dex.move(slot.id)));
    return best;
}

bool isFaster(const State& s, int side) {
    const int mine = effectiveSpeed(s, side), theirs = effectiveSpeed(s, 1 - side);
    return s.trickRoom ? mine < theirs : mine > theirs;
}

int sumOf(const Boosts& boosts, bool positive) {
    int sum = 0;
    for (int i = 0; i <= SPE; i++) sum += positive ? std::max<int>(0, boosts[i]) : std::max<int>(0, -boosts[i]);
    return sum;
}

bool clearsHazards(const MoveData& m) {
    return m.special == Special::defog || m.special == Special::rapidspin || m.special == Special::mortalspin || m.special == Special::tidyup || m.special == Special::courtchange;
}

bool hazardFull(const Side& foe, SideCond c) {
    switch (c) {
        case SideCond::StealthRock: return foe.stealthRock;
        case SideCond::Spikes: return foe.spikes >= 3;
        case SideCond::ToxicSpikes: return foe.toxicSpikes >= 2;
        case SideCond::StickyWeb: return foe.stickyWeb;
        default: return false;
    }
}

// The part of its full HP that a Pokemon loses to hazards when it comes in.
double hazardCost(const Dex& dex, const Side& side, const Mon& m) {
    if (m.item == Item::heavydutyboots || m.ability == Ability::magicguard) return 0;
    double cost = 0;
    if (side.stealthRock) {
        double factor = dex.effectiveness(Type::Rock, m.types[0]);
        if (m.types[1] != Type::None) factor *= dex.effectiveness(Type::Rock, m.types[1]);
        cost += factor / 8;
    }
    const bool airborne = m.types[0] == Type::Flying || m.types[1] == Type::Flying || m.ability == Ability::levitate;
    if (!airborne && side.spikes) cost += side.spikes == 1 ? 1 / 8.0 : side.spikes == 2 ? 1 / 6.0 : 1 / 4.0;
    if (!airborne && side.toxicSpikes && m.status == Status::None) cost += 0.1;
    return cost;
}

}  // namespace

std::vector<ChoiceVector> describeChoices(const Simulator& sim, const State& s, int side, const ChoiceList& choices, TeraFacts* tera) {
    const Dex& dex = sim.dex();
    std::vector<ChoiceVector> out(static_cast<size_t>(choices.count));
    if (tera) { tera->species = -1; tera->choices.assign(out.size(), {}); }
    const Side &me = s.sides[side], &foe = s.sides[1 - side];
    if (me.active < 0 || foe.active < 0) return out;
    const Mon &mine = me.mon(), &theirs = foe.mon();
    const bool facing = mine.alive() && theirs.alive();

    // How the two active Pokemon stand against each other
    const double danger = facing ? bestShare(dex, s, 1 - side) : 0;
    const bool faster = facing && isFaster(s, side);
    double best = 0;                         // our best damage without the gimmick
    std::array<double, 4> shares{};
    if (facing)
        for (int i = 0; i < 4; i++)
            if (mine.moves[i].id >= 0) best = std::max(best, shares[i] = damageShare(dex, s, side, dex.move(mine.moves[i].id)));
    const bool canDie = danger >= 1;
    const int boosted = sumOf(me.boosts, true), dropped = sumOf(me.boosts, false);
    const bool trouble = me.has(Vol::LeechSeed) || me.has(Vol::Yawn) || me.has(Vol::Confusion) || me.has(Vol::SaltCure) || me.has(Vol::Encore) || me.has(Vol::Perish);

    State after = s;                         // the same position after Terastallizing or Mega Evolving
    double dangerAfter = danger;
    bool teraReady = false;

    for (int c = 0; c < choices.count; c++) {
        const Choice choice = choices.list[c];
        ChoiceVector& f = out[static_cast<size_t>(c)];
        if (choice.isSwitch()) {
            const Mon& next = me.mons[choice.slot()];
            f[CF_switches] = 1;
            if (facing) {
                f[CF_leavesDanger] = static_cast<float>(std::min(1.0, danger) * (faster && best >= 1 ? 0 : 1));
                f[CF_leavesThreatening] = static_cast<float>(std::min(1.0, best));
                f[CF_leavesUseless] = best < 0.15;
                f[CF_leavesBoosts] = static_cast<float>(std::min(4, boosted)) / 2;
                f[CF_leavesDrops] = static_cast<float>(std::min(4, dropped)) / 2;
                f[CF_leavesTrouble] = trouble;
                f[CF_justCameIn] = me.turnsActive == 0;
            }
            f[CF_entryHazards] = static_cast<float>(4 * hazardCost(dex, me, next));
            f[CF_targetHealth] = static_cast<float>(next.hp) / next.maxhp;
            if (!theirs.alive()) continue;
            State there = s;
            Side& side2 = there.sides[side];
            side2.active = static_cast<int8_t>(choice.slot());
            side2.boosts = {};
            side2.vols = 0;
            const double hurt = bestShare(dex, there, 1 - side);
            f[CF_takesDamage] = static_cast<float>(std::min(1.0, hurt));
            f[CF_diesOnEntry] = hurt >= 1;
            if (foe.lastMove >= 0 && theirs.moves[foe.lastMove].id >= 0)
                f[CF_takesLastMove] = static_cast<float>(std::min(1.0, damageShare(dex, there, 1 - side, dex.move(theirs.moves[foe.lastMove].id))));
            f[CF_hitsBack] = static_cast<float>(std::min(1.0, bestShare(dex, there, side)));
            f[CF_isFaster] = isFaster(there, side);
            continue;
        }
        if (!choice.isMove() || choice.code == Choice::kStruggle || !facing) continue;
        const MoveData& move = dex.move(mine.moves[choice.slot()].id);
        double share = shares[choice.slot()];
        if (choice.gimmick()) {
            if (!teraReady) {
                teraReady = true;
                Mon& m = after.sides[side].mon();
                if (dex.rules().gimmick == rules::Gimmick::Terastallize) {
                    m.terastallized = true;
                    if (m.teraType != Type::Stellar) { m.types[0] = m.teraType; m.types[1] = Type::None; }
                } else changeForme(dex, m);      // Mega Evolution
                dangerAfter = bestShare(dex, after, 1 - side);
            }
            const double before = share;
            share = damageShare(dex, after, side, move);
            f[CF_tera] = 1;
            f[CF_teraKnocksOut] = share >= 1 && before < 1;
            f[CF_teraSaves] = canDie && dangerAfter < 1;
            f[CF_teraLate] = static_cast<float>(me.faintedCount() + foe.faintedCount()) / 6;
            if (tera) {
                TeraVector& t = tera->choices[static_cast<size_t>(c)];
                tera->species = mine.species;
                const int raises = move.damaging() ? 0 : move.targetsSelf && move.hasBoosts ? sumOf(move.boosts, true) : move.hasSelfBoosts ? sumOf(move.selfBoosts, true) : 0;
                t[TF_safer] = static_cast<float>(std::min(1.0, danger) - std::min(1.0, dangerAfter));
                t[TF_stronger] = static_cast<float>(std::min(1.0, share) - std::min(1.0, before));
                t[TF_stillDies] = canDie && dangerAfter >= 1;
                t[TF_raises] = raises > 0;
                t[TF_raisesSafer] = raises > 0 ? std::max(0.0f, t[TF_safer]) : 0;
                t[TF_otherStatusMove] = !move.damaging() && !raises;
                t[TF_afterBoosts] = static_cast<float>(std::min(4, boosted)) / 2;
                t[TF_healthy] = static_cast<float>(mine.hp) / mine.maxhp;
                t[TF_lastPokemon] = me.aliveCount() == 1;
                t[TF_otherHasUsed] = foe.gimmickUsed;
                t[TF_justCame] = me.turnsActive <= 1;
            }
        }
        const bool goesFirst = move.priority > 0 || (move.priority == 0 && faster);
        f[CF_inaccurate] = move.accuracy ? static_cast<float>(100 - move.accuracy) / 100 : 0;
        f[CF_priority] = move.priority > 0 && move.damaging();
        f[CF_priorityWhenSlower] = move.priority > 0 && move.damaging() && !faster;
        f[CF_pivots] = move.pivot > 0;
        f[CF_pivotsWhenBehind] = move.pivot > 0 ? static_cast<float>(std::min(1.0, danger)) : 0;
        f[CF_sameMoveAgain] = me.lastMove == choice.slot();
        f[CF_sameMoveWorked] = me.lastMove == choice.slot() && !foe.turnsActive;   // it just brought in a new target
        f[CF_clearsHazards] = clearsHazards(move) && (me.stealthRock || me.spikes || me.toxicSpikes || me.stickyWeb);
        f[CF_nothingToClear] = clearsHazards(move) && !f[CF_clearsHazards];
        if (move.sideCond >= SideCond::StealthRock && move.sideCond <= SideCond::StickyWeb) {
            f[CF_hazardAlreadyUp] = hazardFull(foe, move.sideCond);
            f[CF_setsHazard] = !f[CF_hazardAlreadyUp];
        }
        if (move.damaging()) {
            f[CF_damage] = static_cast<float>(std::min(1.0, share));
            f[CF_knocksOut] = share >= 1;
            f[CF_knocksOutFirst] = share >= 1 && goesFirst;
            f[CF_bestDamage] = !choice.gimmick() && share > 0 && shares[choice.slot()] >= best;
            f[CF_noEffect] = share <= 0;
            f[CF_recoil] = static_cast<float>(move.recoil);
            f[CF_knockOffItem] = move.special == Special::knockoff && canLoseItem(theirs);
            f[CF_attackDrops] = static_cast<float>(sumOf(move.selfBoosts, false));
            continue;
        }
        f[CF_status] = 1;
        f[CF_statusThreatened] = canDie && !goesFirst;
        if (move.heal > 0 || move.has(F_HEAL)) {
            f[CF_heals] = 1;
            f[CF_healsMissing] = 1 - static_cast<float>(mine.hp) / mine.maxhp;
        }
        const int raises = move.targetsSelf && move.hasBoosts ? sumOf(move.boosts, true) : move.hasSelfBoosts ? sumOf(move.selfBoosts, true) : 0;
        if (raises) {
            f[CF_boosts] = static_cast<float>(std::min(3, raises)) / 2;
            f[CF_boostsThreatened] = f[CF_boosts] * static_cast<float>(std::min(1.0, danger));
            f[CF_boostsAgain] = f[CF_boosts] * static_cast<float>(std::min(4, boosted)) / 2;
        }
        if (move.status != Status::None) {
            f[CF_statusWasted] = theirs.status != Status::None || foe.has(Vol::Substitute);
            f[CF_inflictsStatus] = !f[CF_statusWasted];
        }
        f[CF_protects] = move.stalling;
        f[CF_protectsAgain] = move.stalling && me.protectStreak > 0;
        f[CF_screens] = move.sideCond >= SideCond::Reflect;
    }
    return out;
}

std::vector<int> movesOf(const State& s, int side, const ChoiceList& choices) {
    std::vector<int> out;
    for (Choice c : choices) out.push_back(c.isMove() && c.code != Choice::kStruggle && s.sides[side].active >= 0 ? s.sides[side].mon().moves[c.slot()].id : -1);
    return out;
}

std::vector<double> personChances(const std::vector<double>& usual, const std::vector<double>& winChances, double temperature) {
    constexpr double kUsual = 0.8;       // a bit less than 1, because part of what is usual is also what is good
    std::vector<double> out(usual.size());
    double best = 0, total = 0;
    for (double w : winChances) best = std::max(best, w);
    for (size_t i = 0; i < out.size(); i++) total += out[i] = std::pow(std::max(usual[i], 1e-6), kUsual) * std::exp((winChances[i] - best) / temperature);
    for (double& x : out) x /= total;
    return out;
}

double usualTemperature(int rating) {
    if (!rating) rating = HumanModel::kTypicalRating;
    // 0.25 at 1100, 0.14 at 1300, 0.09 at 1500, 0.07 at 1700
    return 1 / std::clamp(4 + (rating - 1100) / 60.0, 3.0, 16.0);
}

double HumanModel::ratingFactor(int rating) { return std::clamp((rating - kTypicalRating) / 300.0, -2.0, 1.5); }

std::vector<double> HumanModel::chances(const std::vector<ChoiceVector>& described, const std::vector<int>& moves, int rating, const TeraFacts* tera) const {
    const double factor = ratingFactor(rating);
    std::vector<double> out;
    double highest = -1e9, total = 0;
    for (size_t c = 0; c < described.size(); c++) {
        const ChoiceVector& f = described[c];
        double score = 0;
        if (moves[c] >= 0 && static_cast<size_t>(moves[c]) < moveWeights.size()) {
            const auto& [weight, rated] = moveWeights[static_cast<size_t>(moves[c])];
            score = weight + factor * rated;
        }
        for (int i = 0; i < kChoiceFeatures; i++) score += f[i] * (weights[i] + factor * ratingWeights[i]);
        if (tera && tera->species >= 0 && f[CF_tera] > 0) {
            for (int i = 0; i < kTeraFeatures; i++) score += tera->choices[c][i] * (teraWeights[i][0] + factor * teraWeights[i][1]);
            if (static_cast<size_t>(tera->species) < teraSpecies.size()) score += teraSpecies[static_cast<size_t>(tera->species)][0] + factor * teraSpecies[static_cast<size_t>(tera->species)][1];
        }
        out.push_back(score);
        highest = std::max(highest, score);
    }
    for (double& x : out) total += x = std::exp(x - highest);
    for (double& x : out) x /= total;
    return out;
}

std::vector<double> HumanModel::chances(const Simulator& sim, const State& s, int side, const ChoiceList& choices, int rating) const {
    TeraFacts tera;
    const std::vector<ChoiceVector> described = describeChoices(sim, s, side, choices, &tera);
    return chances(described, movesOf(s, side, choices), rating, &tera);
}

// One line per number: its name, its weight, and what 300 rating points add. '#' starts a note.
void HumanModel::load(const Dex& dex, const std::string& file) {
    std::ifstream in(file);
    if (!in) throw std::runtime_error("cannot read " + file);
    int found = 0;
    for (std::string line; std::getline(in, line);) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream words(line);
        std::string name;
        double weight = 0, rating = 0;
        words >> name;
        if (name == "move") {
            words >> name >> weight >> rating;
            const int move = dex.moveIndex(name);
            if (move < 0) continue;
            if (moveWeights.size() <= static_cast<size_t>(move)) moveWeights.resize(static_cast<size_t>(move) + 1);
            moveWeights[static_cast<size_t>(move)] = {weight, rating};
            continue;
        }
        if (name == "terafact") {            // what TeraFacts are worth; missing in older files, and then they count for nothing
            words >> name >> weight >> rating;
            for (int i = 0; i < kTeraFeatures; i++) if (name == kTeraFeatureNames[i]) teraWeights[i] = {weight, rating};
            continue;
        }
        if (name == "terauser") {
            words >> name >> weight >> rating;
            const int species = dex.speciesIndex(name);
            if (species < 0) continue;
            if (teraSpecies.size() <= static_cast<size_t>(species)) teraSpecies.resize(static_cast<size_t>(species) + 1);
            teraSpecies[static_cast<size_t>(species)] = {weight, rating};
            continue;
        }
        words >> weight >> rating;
        for (int i = 0; i < kChoiceFeatures; i++) if (name == kChoiceFeatureNames[i]) { weights[i] = weight; ratingWeights[i] = rating; found++; }
    }
    if (found != kChoiceFeatures) throw std::runtime_error(file + " was made by another version of the bot; learn again");
}

void HumanModel::save(const Dex& dex, const std::string& file, const std::string& note) const {
    std::ofstream out(file);
    out << "# " << note << "\n# name, weight, change per 300 rating points\n";
    for (int i = 0; i < kChoiceFeatures; i++) out << kChoiceFeatureNames[i] << ' ' << weights[i] << ' ' << ratingWeights[i] << '\n';
    for (int i = 0; i < kTeraFeatures; i++) out << "terafact " << kTeraFeatureNames[i] << ' ' << teraWeights[i][0] << ' ' << teraWeights[i][1] << '\n';
    for (size_t p = 0; p < teraSpecies.size(); p++)
        if (std::abs(teraSpecies[p][0]) >= 0.0005 || std::abs(teraSpecies[p][1]) >= 0.0005) out << "terauser " << dex.species(static_cast<int>(p)).id << ' ' << teraSpecies[p][0] << ' ' << teraSpecies[p][1] << '\n';
    for (size_t m = 0; m < moveWeights.size(); m++)
        if (moveWeights[m][0] != 0 || moveWeights[m][1] != 0) out << "move " << dex.move(static_cast<int>(m)).id << ' ' << moveWeights[m][0] << ' ' << moveWeights[m][1] << '\n';
    if (!out) throw std::runtime_error("cannot write " + file);
}
