#include "fog.h"

#include <algorithm>

void Fog::watch(const Side& side, Choice c) {
    if (side.active < 0 || !c.isMove() || c.code == Choice::kStruggle) return;
    used_[static_cast<size_t>(side.active)][static_cast<size_t>(c.slot())] = true;
}

State Fog::guess(State s, Rng& rng) const {
    for (size_t i = 0; i < 6; i++) {
        Mon& m = s.sides[1].mons[i];
        if (m.species < 0 || !m.alive()) continue;
        Evidence seen;
        seen.species = dex_.species(m.species).id;
        for (size_t k = 0; k < 4; k++) if (used_[i][k] && m.moves[k].id >= 0) seen.moves.push_back(dex_.move(m.moves[k].id).id);
        seen.itemGone = m.item == Item::None;
        if (m.terastallized) seen.tera = m.teraType;
        const Mon guess = buildMon(dex_, sets_.sample(seen, rng));
        if (guess.species != m.species) continue;           // it has changed its forme
        m.hp = static_cast<int16_t>(std::max(1, m.hp * guess.maxhp / m.maxhp));
        m.maxhp = guess.maxhp;
        m.stats = guess.stats;
        m.ability = guess.ability;
        if (m.item != Item::None) { m.item = guess.item; m.berry = guess.berry; }
        if (!m.terastallized) m.teraType = guess.teraType;
        size_t next = 0;
        for (size_t k = 0; k < 4; k++) {
            if (used_[i][k]) continue;
            while (next < 4 && std::any_of(m.moves.begin(), m.moves.end(), [&](const MoveSlot& x) { return &x != &m.moves[k] && used_[i][static_cast<size_t>(&x - m.moves.data())] && x.id == guess.moves[next].id; })) next++;
            m.moves[k] = next < 4 ? guess.moves[next++] : MoveSlot{};
        }
    }
    // The guessed item decides whether it is stuck with one move.
    Side& them = s.sides[1];
    if (them.active >= 0 && them.choiceLock >= 0) {
        const Item item = them.mon().item;
        if (item != Item::choiceband && item != Item::choicescarf && item != Item::choicespecs) them.choiceLock = -1;
    }
    return s;
}
