#include "outcome_clues.h"

#include <algorithm>

constexpr int kTries = 64;               // times that we play the move with each guess
constexpr double kNeverZero = 0.0002;     // something we don't model may have happened
constexpr double kNoticeable = 0.015;    // share of HP; what the server shows of theirs is rounded to 0.01

static uint64_t bits(std::initializer_list<Vol> vols) {
    uint64_t out = 0;
    for (Vol v : vols) out |= 1ull << int(v);
    return out;
}

bool outcomeIsClear(const MoveData& move) {
    if (move.targetsSelf || move.targetsField || move.targetsFoeSide || move.has(F_CHARGE) || move.has(F_FUTURE) || move.forceSwitch || move.selfdestruct) return false;
    if (move.vol == Vol::Encore || move.vol == Vol::Disable || move.id == "attract") return false;
    switch (move.special) {
        // These depend on what the other side chose, on hidden things, or change more than we compare.
        case Special::suckerpunch: case Special::thunderclap: case Special::upperhand: case Special::focuspunch: case Special::fakeout: case Special::firstimpression:
        case Special::counter: case Special::mirrorcoat: case Special::trick: case Special::switcheroo: case Special::transform: case Special::painsplit:
        case Special::skillswap: case Special::psychup: case Special::defog: case Special::poltergeist: case Special::fling: case Special::doubleshock: case Special::endeavor:
        case Special::steelroller: case Special::finalgambit: case Special::sleeptalk: case Special::beatup: case Special::curse:
        case Special::alluringvoice: case Special::burningjealousy:
            return false;
        default: return move.id != "metalburst" && move.id != "comeuppance";
    }
}

Outcome outcomeOf(const State& before, const State& after, int user, bool drains) {
    // Conditions that the battle messages always show.
    static const uint64_t shown = bits({Vol::Confusion, Vol::Taunt, Vol::Yawn, Vol::SaltCure, Vol::HealBlock, Vol::LeechSeed, Vol::PartialTrap, Vol::ThroatChop, Vol::TarShot,
                                        Vol::SyrupBomb, Vol::SmackDown, Vol::FlashFire});
    const Side &u0 = before.sides[static_cast<size_t>(user)], &u1 = after.sides[static_cast<size_t>(user)];
    const Side &t0 = before.sides[static_cast<size_t>(1 - user)], &t1 = after.sides[static_cast<size_t>(1 - user)];
    Outcome out;
    out.userFainted = !u1.mon().alive();
    out.targetFainted = !t1.mon().alive();
    out.damaged = t1.mon().hp < t0.mon().hp;
    if (!out.userFainted) {
        out.userHurt = !drains && (u0.mon().hp - u1.mon().hp) > kNoticeable * u1.mon().maxhp;
        out.userItemGone = u0.mon().item != Item::None && u1.mon().item == Item::None;
        if (u0.mon().status == Status::None) out.userStatus = u1.mon().status;
        out.userVols = u1.vols & ~u0.vols & shown;
        for (size_t i = 0; i < kBoosts; i++) out.userBoosts[i] = static_cast<int8_t>(u1.boosts[i] - u0.boosts[i]);
    }
    if (!out.targetFainted) {
        out.targetItemGone = t0.mon().item != Item::None && t1.mon().item == Item::None;
        if (t0.mon().status == Status::None) out.targetStatus = t1.mon().status;
        out.targetVols = t1.vols & ~t0.vols & shown;
        for (size_t i = 0; i < kBoosts; i++) out.targetBoosts[i] = static_cast<int8_t>(t1.boosts[i] - t0.boosts[i]);
    }
    return out;
}

OutcomeClue::Expected OutcomeClue::expect(const Simulator& sim, const FullSet& guess) const {
    const auto key = std::pair{item ? *item : guess.item, guess.ability};
    if (const auto it = known_.find(key); it != known_.end()) return it->second;
    Expected out;
    State start = *before;
    if (!dress(sim.dex(), guess, start)) return out;
    const int user = theyMoved ? 1 : 0;
    Side &me = start.sides[static_cast<size_t>(user)], &foe = start.sides[static_cast<size_t>(1 - user)];
    const MoveData& data = sim.dex().move(move);
    if (seen.targetFainted) foe.mon().hp = 1;
    foe.movedThisTurn = movedLast;
    Rng rng(7);        // the same luck for every guess, so that only their sets make a difference
    int plays = 0, same = 0, affected = 0, damaged = 0;
    for (int i = 0; i < kTries; i++) {
        State s = start;
        const int us = me.active, them = foe.active;
        sim.performMove(s, user, move, movedLast, rng);
        if (s.sides[static_cast<size_t>(user)].active != us || s.sides[static_cast<size_t>(1 - user)].active != them) { plays++; continue; }
        const Outcome o = outcomeOf(start, s, user, data.drain > 0);
        // It lived, or it didn't, and that is what the damage clues are about. But a knockout that did no damage at all is a surprise.
        const bool noKnockout = o.targetFainted && !seen.targetFainted && !seen.damaged;
        if ((o.targetFainted != seen.targetFainted && !noKnockout) || o.userFainted != seen.userFainted) continue;
        plays++;
        same += o == seen;
        affected += o.affectsTarget();
        damaged += o.damaged;
    }
    if (plays) out = {double(same) / plays + kNeverZero, double(affected) / plays, double(damaged) / plays, true};
    return known_[key] = out;
}
