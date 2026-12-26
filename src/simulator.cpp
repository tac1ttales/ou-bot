#include "simulator.h"

static bool isSunny(Weather w) { return w == Weather::Sun || w == Weather::HarshSun; }
static bool isRainy(Weather w) { return w == Weather::Rain || w == Weather::HeavyRain; }
static bool stallVol(const Side& s) {
    return s.has(Vol::Protect) || s.has(Vol::SpikyShield) || s.has(Vol::BanefulBunker) || s.has(Vol::BurningBulwark) || s.has(Vol::SilkTrap) || s.has(Vol::KingsShield);
}

bool Simulator::isMeteor(const Mon& mon) const { return dex_.species(mon.species).id == "miniormeteor"; }

bool canMegaEvolve(const Dex& dex, const Mon& mon) { return mon.altSpecies >= 0 && dex.species(mon.altSpecies).isMega; }

void changeForme(const Dex& dex, Mon& mon) {
    if (mon.altSpecies < 0) return;
    std::swap(mon.species, mon.altSpecies);
    std::swap(mon.stats, mon.altStats);
    if (mon.altMaxhp) {
        std::swap(mon.maxhp, mon.altMaxhp);
        if (mon.alive()) mon.hp = static_cast<int16_t>(std::max(1, mon.hp + mon.maxhp - mon.altMaxhp));
    }
    const SpeciesData& now = dex.species(mon.species);
    for (int i = 0; i < 2; i++) mon.types[i] = mon.baseTypes[i] = now.types[i];
    mon.weight = static_cast<uint16_t>(now.weight * 10 + 0.5);
    if (now.isMega) {
        mon.ability = abilityFromId(now.abilities[0]);
        mon.altSpecies = -1;
    }
}

constexpr int kBigRoot = 5324;      // Big Root: 30% more from draining
// Showdown's way to take a share of a number, in 1/4096ths: halves round down.
static int shareOf(int value, int share) { return (value * share + 2047) / 4096; }

// Someone still alive has to be replaced before the turn can go on: U-turn, Eject Button and so on.
static bool switchDuringTurn(const State& s) {
    return (s.sides[0].needSwitch && s.sides[0].mon().alive()) || (s.sides[1].needSwitch && s.sides[1].mon().alive());
}

// ---------------------------------------------------------------- choices

ChoiceList Simulator::legalChoices(const State& s, int side) const {
    ChoiceList out;
    const Side& me = s.sides[side];
    const bool someoneMustSwitch = s.sides[0].needSwitch || s.sides[1].needSwitch;
    if (someoneMustSwitch || me.active < 0) {
        if (me.needSwitch || me.active < 0)
            for (int i = 0; i < 6; i++)
                if (i != me.active && me.mons[i].alive()) out.add(Choice::switchTo(i));
        if (!out.count) out.add(Choice::pass());
        return out;
    }
    const Mon& mon = me.mon();
    if (me.has(Vol::MustRecharge)) { out.add(Choice::pass()); return out; }
    if ((me.has(Vol::LockedMove) || me.has(Vol::Charging)) && me.lastMove >= 0) { out.add(Choice::move(me.lastMove)); return out; }

    const bool canGimmick = !me.gimmickUsed && (dex_.rules().gimmick == rules::Gimmick::Terastallize
                                                    ? mon.teraType != Type::None
                                                    : canMegaEvolve(dex_, mon));
    const bool choiceItem = isMoveLocked(s, side);
    for (int i = 0; i < 4; i++) {
        const MoveSlot& slot = mon.moves[i];
        if (slot.id < 0 || slot.pp <= 0 || slot.disabled) continue;
        const MoveData& move = dex_.move(slot.id);
        if (me.has(Vol::Encore) && me.encoreMove != i) continue;
        if (me.has(Vol::Disable) && me.disabledMove == i) continue;
        if (choiceItem && me.choiceLock >= 0 && me.choiceLock != i) continue;
        if ((me.has(Vol::Taunt) || mon.item == Item::assaultvest) && move.category == Category::Status) continue;
        if (me.has(Vol::HealBlock) && move.has(F_HEAL)) continue;
        if (me.has(Vol::ThroatChop) && move.has(F_SOUND)) continue;
        if (s.gravity && move.has(F_GRAVITY)) continue;
        if ((me.has(Vol::Torment) || move.has(F_CANTUSETWICE)) && me.lastMove == i) continue;
        out.add(Choice::move(i));
        if (canGimmick) out.add(Choice::move(i, true));
    }
    if (!out.count) out.add(Choice::struggle());

    const Side& foe = s.sides[1 - side];
    bool trapped = false;
    if (mon.item != Item::shedshell && !hasType(mon, me, Type::Ghost)) {
        const Ability theirs = foe.active >= 0 && foe.mon().alive() ? abilityOf(s, 1 - side) : Ability::None;
        trapped = me.has(Vol::PartialTrap) || me.has(Vol::Trapped) || me.has(Vol::NoRetreat) || me.has(Vol::Ingrain) || (theirs == Ability::shadowtag && mon.ability != Ability::shadowtag) ||
                  (theirs == Ability::arenatrap && isGrounded(s, side)) || (theirs == Ability::magnetpull && hasType(mon, me, Type::Steel));
    }
    if (!trapped)
        for (int i = 0; i < 6; i++)
            if (i != me.active && me.mons[i].alive()) out.add(Choice::switchTo(i));
    return out;
}

// ---------------------------------------------------------------- small effects

// While Mold Breaker is at work, the ability of its target does nothing. This takes that ability away for as long as it exists.
struct Simulator::Broken {
    Mon* mon = nullptr;
    Ability was = Ability::None;
    Broken(State& s, int side, bool breaks) {
        Mon& target = s.sides[side].mon();
        if (!breaks || !breakable(target.ability) || target.item == Item::abilityshield) return;
        mon = &target;
        was = target.ability;
        target.ability = Ability::None;
    }
    ~Broken() { if (mon && mon->ability == Ability::None) mon->ability = was; }
    Broken(const Broken&) = delete;
    Broken& operator=(const Broken&) = delete;
};

// High in the air with Fly, under the ground with Dig and so on.
bool Simulator::outOfReach(const Side& side) const {
    return side.has(Vol::Charging) && side.lastMove >= 0 && dex_.move(side.mon().moves[side.lastMove].id).hidesIn;
}

// Gravity and Smack Down bring a Pokemon down that is flying with Magnet Rise, Fly or Bounce. Says whether it was.
bool Simulator::knockDown(State& s, int side) const {
    Side& me = s.sides[side];
    if (me.active < 0 || !me.mon().alive()) return false;
    bool down = me.has(Vol::MagnetRise);
    me.remove(Vol::MagnetRise);
    if (outOfReach(me) && dex_.move(me.mon().moves[me.lastMove].id).hidesIn == 1) {
        me.remove(Vol::Charging);
        me.movedThisTurn = true;   // if it was about to strike, that is off
        if (s.pendingSide == side) s.pendingSide = -1;
        down = true;
    }
    return down;
}

void Simulator::hurt(State& s, int side, int amount, bool indirect) const {
    Mon& mon = s.sides[side].mon();
    if (!mon.alive() || amount <= 0) return;
    if (indirect && abilityOf(s, side) == Ability::magicguard) return;
    mon.hp = static_cast<int16_t>(std::max(0, mon.hp - amount));
    if (mon.alive()) checkBerries(s, side);
}

void Simulator::heal(State& s, int side, int amount) const {
    Side& me = s.sides[side];
    if (!me.mon().alive() || me.has(Vol::HealBlock)) return;
    me.mon().hp = static_cast<int16_t>(std::min<int>(me.mon().maxhp, me.mon().hp + std::max(amount, 1)));
}

void Simulator::loseItem(State& s, int side, Gone how) const {
    Side& me = s.sides[side];
    Mon& mon = me.mon();
    const Item item = mon.heldItem();
    if (item == Item::None) return;
    mon.item = mon.sleepingItem = Item::None;
    const Ability ab = abilityOf(s, side);
    if (ab != Ability::gorillatactics) me.choiceLock = -1;
    if (mon.ability == Ability::unburden) me.add(Vol::Unburden);
    if (how == Gone::Taken) return;
    mon.lastItem = item;
    mon.lastBerry = mon.berry;
    me.usedItem = true;
    if (how == Gone::Used && mon.berry) {
        if (ab == Ability::cheekpouch) heal(s, side, mon.maxhp / 3);
        if (ab == Ability::cudchew) { me.cudBerry = item; me.cudTurns = s.turnEnding ? 1 : 2; }
    }
}

// Brings back an item with Harvest or Pickup, or puts one in an empty hand.
void Simulator::pickUp(State& s, int side, Item item, bool berry) const {
    Mon& mon = s.sides[side].mon();
    mon.item = item;
    mon.berry = berry;
    settleItems(s);
    useSeed(s, side);
    settleBerries(s, side);
}

static bool cures(Item berry, Status st) {
    switch (berry) {
        case Item::lumberry: return st != Status::None;
        case Item::chestoberry: return st == Status::Sleep;
        case Item::cheriberry: return st == Status::Paralysis;
        case Item::rawstberry: return st == Status::Burn;
        case Item::aspearberry: return st == Status::Freeze;
        case Item::pechaberry: return st == Status::Poison || st == Status::Toxic;
        default: return false;
    }
}

// Uses up an item that raises stats.
void Simulator::useAndBoost(State& s, int side, Boosts by) const {
    const Mon& mon = s.sides[side].mon();
    if (mon.berry && abilityOf(s, side) == Ability::ripen) for (int8_t& b : by) b = static_cast<int8_t>(b * 2);
    loseItem(s, side);
    boost(s, side, by, false);
}

// What a berry does once it is eaten. Berries that only answer to an attack do nothing by themselves.
void Simulator::berryWorks(State& s, int side, Item berry) const {
    Side& me = s.sides[side];
    Mon& mon = me.mon();
    const int ripe = abilityOf(s, side) == Ability::ripen ? 2 : 1;
    auto raise = [&](Stat stat, int by) { Boosts up{}; up[stat] = static_cast<int8_t>(by * ripe); boost(s, side, up, false); };
    switch (berry) {
        case Item::sitrusberry: heal(s, side, mon.maxhp / 4 * ripe); break;
        case Item::oranberry: heal(s, side, 10 * ripe); break;
        case Item::figyberry: heal(s, side, mon.maxhp / 3 * ripe); break;
        case Item::liechiberry: raise(ATK, 1); break;
        case Item::ganlonberry: case Item::keeberry: raise(DEF, 1); break;
        case Item::petayaberry: raise(SPA, 1); break;
        case Item::apicotberry: case Item::marangaberry: raise(SPD, 1); break;
        case Item::salacberry: raise(SPE, 1); break;
        case Item::starfberry: raise(SPE, 2); break;   // really a random stat
        case Item::lansatberry: me.add(Vol::FocusEnergy); break;
        case Item::micleberry: me.add(Vol::Micle); break;
        case Item::persimberry: me.remove(Vol::Confusion); break;
        case Item::leppaberry: {
            MoveSlot* tired = nullptr;
            for (MoveSlot& m : mon.moves) if (m.id >= 0 && !m.pp && !tired) tired = &m;
            for (MoveSlot& m : mon.moves) if (m.id >= 0 && m.pp < dex_.move(m.id).pp && !tired) tired = &m;
            if (tired) tired->pp = static_cast<int8_t>(std::min(tired->pp + 10 * ripe, dex_.move(tired->id).pp));
            break;
        }
        default:
            if (cures(berry, mon.status)) { mon.status = Status::None; mon.statusTurns = 0; mon.resting = false; }
            if (berry == Item::lumberry) me.remove(Vol::Confusion);
    }
}

// Berries that are eaten when HP runs low.
void Simulator::checkBerries(State& s, int side) const {
    Side& me = s.sides[side];
    Mon& mon = me.mon();
    if (!mon.berry || mon.item == Item::None || !mon.alive() || s.turnEnding || mon.hp * 2 > mon.maxhp || !mayEat(s, side)) return;
    const bool quarter = mon.hp * 4 <= mon.maxhp || abilityOf(s, side) == Ability::gluttony;
    const Item berry = mon.item;
    switch (berry) {
        case Item::figyberry: if (!quarter) return; [[fallthrough]];
        case Item::sitrusberry: case Item::oranberry: if (me.has(Vol::HealBlock)) return; break;
        case Item::liechiberry: case Item::ganlonberry: case Item::petayaberry: case Item::apicotberry: case Item::salacberry: case Item::starfberry: case Item::lansatberry:
            if (!quarter) return;
            break;
        default: return;
    }
    mon.item = Item::None;      // while it works, it is gone already
    berryWorks(s, side, berry);
    mon.item = berry;
    loseItem(s, side);
}

// Eats whatever berry has a reason to be eaten: it just got one, or Unnerve stopped it until now.
void Simulator::settleBerries(State& s, int side) const {
    Side& me = s.sides[side];
    if (me.active < 0) return;
    Mon& mon = me.mon();
    if (!mon.berry || mon.item == Item::None || !mon.alive() || !mayEat(s, side)) return;
    bool now = cures(mon.item, mon.status) || (me.has(Vol::Confusion) && (mon.item == Item::lumberry || mon.item == Item::persimberry));
    if (mon.item == Item::leppaberry) for (const MoveSlot& m : mon.moves) now |= m.id >= 0 && !m.pp;
    if (now) { const Item berry = mon.item; loseItem(s, side); berryWorks(s, side, berry); }
    else checkBerries(s, side);
}

void Simulator::boost(State& s, int side, const Boosts& by, bool fromFoe) const {
    Side& me = s.sides[side];
    Mon& mon = me.mon();
    if (!mon.alive()) return;
    const Ability ab = abilityOf(s, side);
    int drops = 0;   // Defiant reacts to every stat that was lowered
    bool dropped = false, reflects = false, raised = false;
    Boosts reflected{}, gained{};
    for (int i = 0; i < kBoosts; i++) {
        int d = by[i];
        if (!d) continue;
        if (ab == Ability::contrary) d = -d;
        if (ab == Ability::simple) d *= 2;
        if (d < 0 && fromFoe) {
            if (me.mist || mon.item == Item::clearamulet || ab == Ability::clearbody || ab == Ability::whitesmoke || ab == Ability::fullmetalbody) continue;
            if ((ab == Ability::hypercutter && i == ATK) || ((ab == Ability::keeneye || ab == Ability::mindseye || ab == Ability::illuminate) && i == ACC) || (ab == Ability::bigpecks && i == DEF)) continue;
            if (ab == Ability::flowerveil && hasType(mon, me, Type::Grass)) continue;
            if (ab == Ability::mirrorarmor) { reflected[i] = static_cast<int8_t>(d); reflects = true; continue; }
        }
        const int before = me.boosts[i];
        me.boosts[i] = static_cast<int8_t>(std::clamp(before + d, -6, 6));
        dropped |= me.boosts[i] < before;
        drops += me.boosts[i] < before;
        gained[i] = static_cast<int8_t>(std::max(0, me.boosts[i] - before));
        raised |= gained[i] > 0;
    }
    if (reflects && abilityOf(s, 1 - side) != Ability::mirrorarmor) boost(s, 1 - side, reflected, true);
    if (dropped && fromFoe) {
        if (ab == Ability::defiant) me.boosts[ATK] = static_cast<int8_t>(std::min(6, me.boosts[ATK] + 2 * drops));
        if (ab == Ability::competitive) me.boosts[SPA] = static_cast<int8_t>(std::min(6, me.boosts[SPA] + 2 * drops));
    }
    if (dropped && mon.item == Item::whiteherb) {
        for (int8_t& b : me.boosts) b = std::max<int8_t>(b, 0);
        loseItem(s, side);
    }
    me.statDropped |= dropped;
    me.statRaised |= raised;
    // Mirror Herb copies what the other side gained, once.
    Side& foe = s.sides[1 - side];
    if (raised && foe.active >= 0 && foe.mon().alive()) {
        if (foe.mon().item == Item::mirrorherb) {
            loseItem(s, 1 - side);
            const Item own = mon.item;       // a second Mirror Herb doesn't copy the copy
            if (own == Item::mirrorherb) mon.item = Item::None;
            boost(s, 1 - side, gained, false);
            if (own == Item::mirrorherb) mon.item = own;
        }
        else if (!fromFoe && abilityOf(s, 1 - side) == Ability::opportunist && ab != Ability::opportunist) boost(s, 1 - side, gained, false);
    }
}

// Eject Pack: a Pokemon whose stats were lowered leaves, unless someone is leaving already.
void Simulator::ejectAfterDrop(State& s) const {
    for (int side = 0; side < 2; side++) {
        Side& me = s.sides[side];
        const bool dropped = me.statDropped;
        me.statDropped = false;
        if (!dropped || me.active < 0 || me.mon().item != Item::ejectpack || !me.mon().alive() || !me.canSwitchSomewhere() || switchDuringTurn(s)) continue;
        loseItem(s, side);
        me.needSwitch = true;
    }
}

bool Simulator::setStatus(State& s, int side, Status st, int source, Rng& rng) const {
    Side& me = s.sides[side];
    Mon& mon = me.mon();
    if (st == Status::None || !mon.alive() || mon.status != Status::None) return false;
    const Ability ab = abilityOf(s, side);
    const bool fromFoe = source != side;
    if (ab == Ability::purifyingsalt || ab == Ability::comatose || (fromFoe && me.safeguard)) return false;
    if ((ab == Ability::leafguard && isSunny(activeWeather(s))) || (ab == Ability::shieldsdown && isMeteor(mon)) || (ab == Ability::flowerveil && fromFoe && hasType(mon, me, Type::Grass))) return false;
    const bool grounded = isGrounded(s, side) && !outOfReach(me);   // terrain does nothing to a Pokemon that is digging
    if (s.terrain == Terrain::Misty && grounded) return false;
    switch (st) {
        case Status::Burn:
            if (hasType(mon, me, Type::Fire) || ab == Ability::waterveil || ab == Ability::waterbubble || ab == Ability::thermalexchange) return false;
            break;
        case Status::Paralysis:
            if (hasType(mon, me, Type::Electric) || ab == Ability::limber) return false;
            break;
        case Status::Poison: case Status::Toxic:
            if ((hasType(mon, me, Type::Poison) || hasType(mon, me, Type::Steel)) && !(fromFoe && abilityOf(s, source) == Ability::corrosion)) return false;
            if (ab == Ability::immunity || ab == Ability::pastelveil) return false;
            break;
        case Status::Sleep:
            if (ab == Ability::insomnia || ab == Ability::vitalspirit || ab == Ability::sweetveil || (s.terrain == Terrain::Electric && grounded)) return false;
            break;
        case Status::Freeze:
            if (hasType(mon, me, Type::Ice) || ab == Ability::magmaarmor || isSunny(activeWeather(s))) return false;
            break;
        default: break;
    }
    mon.status = st;
    mon.statusTurns = 0;
    mon.resting = false;
    if (fromFoe) {
        if ((st == Status::Poison || st == Status::Toxic) && abilityOf(s, source) == Ability::poisonpuppeteer && dex_.species(s.sides[source].mon().species).base == "pecharunt") addVol(s, side, Vol::Confusion, source, rng);
        if (ab == Ability::synchronize && st != Status::Sleep && st != Status::Freeze) setStatus(s, source, st, side, rng);
    }
    settleBerries(s, side);
    return true;
}

void Simulator::addVol(State& s, int side, Vol v, int source, Rng& rng) const {
    Side& me = s.sides[side];
    Mon& mon = me.mon();
    if (v == Vol::None || !mon.alive()) return;
    if (me.has(v)) { if (v == Vol::SmackDown) knockDown(s, side); return; }
    const Ability ab = abilityOf(s, side);
    switch (v) {
        case Vol::Confusion:
            if (ab == Ability::owntempo || (s.terrain == Terrain::Misty && isGrounded(s, side) && !outOfReach(me)) || (source != side && me.safeguard)) return;
            if ((mon.item == Item::lumberry || mon.item == Item::persimberry) && mayEat(s, side)) { loseItem(s, side); return; }
            me.confusionTurns = static_cast<uint8_t>(2 + rng.below(4));
            break;
        case Vol::Taunt:
            if (ab == Ability::oblivious || ab == Ability::aromaveil) return;
            if (mon.item == Item::mentalherb) { loseItem(s, side); return; }
            me.tauntTurns = me.movedThisTurn && me.turnsActive > 0 ? 4 : 3;
            break;
        case Vol::Encore:
            if (ab == Ability::aromaveil || me.lastMove < 0 || mon.moves[me.lastMove].pp <= 0) return;
            if (dex_.move(mon.moves[me.lastMove].id).special == Special::encore || dex_.move(mon.moves[me.lastMove].id).special == Special::sleeptalk) return;
            if (mon.item == Item::mentalherb) { loseItem(s, side); return; }
            me.encoreMove = me.lastMove;
            me.encoreTurns = me.movedThisTurn ? 4 : 3;
            break;
        case Vol::Disable:
            if (ab == Ability::aromaveil || me.lastMove < 0 || mon.moves[me.lastMove].pp <= 0) return;
            if (mon.item == Item::mentalherb) { loseItem(s, side); return; }
            me.disabledMove = me.lastMove;
            me.disableTurns = source != side && me.movedThisTurn ? 5 : 4;
            break;
        case Vol::LeechSeed: if (hasType(mon, me, Type::Grass)) return; break;
        case Vol::Yawn:
            if (mon.status != Status::None || (s.terrain == Terrain::Electric && isGrounded(s, side) && !outOfReach(me)) || ab == Ability::insomnia || ab == Ability::vitalspirit || ab == Ability::sweetveil || ab == Ability::purifyingsalt || (ab == Ability::leafguard && isSunny(activeWeather(s))) ||
                (ab == Ability::shieldsdown && isMeteor(mon)) || (ab == Ability::flowerveil && hasType(mon, me, Type::Grass))) return;
            me.yawnTurns = 2;
            break;
        case Vol::Attract: {      // only between a male and a female
            const uint8_t mine = mon.gender, theirs = s.sides[source].mon().gender;
            if (!((mine == 1 && theirs == 2) || (mine == 2 && theirs == 1)) || ab == Ability::oblivious || ab == Ability::aromaveil) return;
            if (mon.item == Item::mentalherb) { loseItem(s, side); return; }
            break;
        }
        case Vol::Trapped: if (hasType(mon, me, Type::Ghost)) return; break;
        case Vol::Flinch: if (me.movedThisTurn || ab == Ability::innerfocus) return; break;
        case Vol::PartialTrap: me.trapTurns = static_cast<uint8_t>(s.sides[source].mon().item == Item::gripclaw ? 8 : 5 + rng.below(2)); break;
        case Vol::HealBlock: if (mon.item == Item::mentalherb) { loseItem(s, side); return; } me.healBlockTurns = 2; break;
        case Vol::ThroatChop: me.throatChopTurns = 2; break;
        case Vol::MagnetRise: if (me.has(Vol::SmackDown) || me.has(Vol::Ingrain)) return; me.magnetRiseTurns = 5; break;
        case Vol::SyrupBomb: me.syrupTurns = 3; break;
        case Vol::SmackDown: {
            const bool high = hasType(mon, me, Type::Flying) || ab == Ability::levitate || ab == Ability::eelevate;
            const bool held = mon.item == Item::ironball || me.has(Vol::Ingrain) || s.gravity;   // on the ground already
            if (!knockDown(s, side) && (!high || held)) return;
            break;
        }
        default: break;
    }
    me.add(v);
}

// The weather of Desolate Land, Primordial Sea and Delta Stream lasts for as long as its Pokemon stays.
static bool isStrong(Weather w) { return w == Weather::HarshSun || w == Weather::HeavyRain || w == Weather::StrongWinds; }

static void becomeType(Side& side, Type t) {
    side.mon().types[0] = t;
    side.mon().types[1] = Type::None;
}

// Abilities that answer to other weather: Protosynthesis, Forecast, Ice Face.
void Simulator::weatherChanged(State& s) const {
    for (int i = 0; i < 2; i++) {
        refreshParadox(s, i);
        Side& me = s.sides[i];
        if (me.active < 0 || !me.mon().alive()) continue;
        Mon& mon = me.mon();
        const Ability ab = mon.ability;
        if (ab == Ability::forecast && abilityOf(s, i) == ab && dex_.species(mon.species).base == "castform") {
            const Weather w = activeWeather(s);
            becomeType(me, isSunny(w) ? Type::Fire : isRainy(w) ? Type::Water : w == Weather::Snow ? Type::Ice : Type::Normal);
        }
        if (ab == Ability::iceface && mon.abilityUsed && activeWeather(s) == Weather::Snow) { mon.abilityUsed = false; changeForme(dex_, mon); }
    }
}

// Abilities that answer to other terrain: Quark Drive, the seeds and Mimicry.
void Simulator::terrainChanged(State& s) const {
    for (int i = 0; i < 2; i++) {
        refreshParadox(s, i);
        useSeed(s, i);
        Side& me = s.sides[i];
        if (me.active < 0 || !me.mon().alive() || abilityOf(s, i) != Ability::mimicry) continue;
        if (s.terrain == Terrain::None) { me.mon().types[0] = me.mon().baseTypes[0]; me.mon().types[1] = me.mon().baseTypes[1]; }
        else becomeType(me, s.terrain == Terrain::Electric ? Type::Electric : s.terrain == Terrain::Grassy ? Type::Grass : s.terrain == Terrain::Misty ? Type::Fairy : Type::Psychic);
    }
}

void Simulator::clearTerrain(State& s) const {
    if (s.terrain == Terrain::None) return;
    s.terrain = Terrain::None;
    s.terrainTurns = 0;
    terrainChanged(s);
}

void Simulator::endStrongWeather(State& s) const {
    if (!isStrong(s.weather)) return;
    const Ability keeper = s.weather == Weather::HarshSun ? Ability::desolateland : s.weather == Weather::HeavyRain ? Ability::primordialsea : Ability::deltastream;
    for (int i = 0; i < 2; i++) if (s.sides[i].active >= 0 && s.sides[i].mon().alive() && abilityOf(s, i) == keeper) return;
    s.weather = Weather::None;
    s.weatherTurns = 0;
    weatherChanged(s);
}

void Simulator::setWeather(State& s, int side, Weather w) const {
    if (w == Weather::None || s.weather == w || (isStrong(s.weather) && !isStrong(w))) return;
    const Item item = s.sides[side].mon().item;
    const bool rock = (w == Weather::Sun && item == Item::heatrock) || (w == Weather::Rain && item == Item::damprock) ||
                      (w == Weather::Sand && item == Item::smoothrock) || (w == Weather::Snow && item == Item::icyrock);
    s.weather = w;
    s.weatherTurns = isStrong(w) ? 0 : rock ? 8 : 5;
    weatherChanged(s);
}

void Simulator::setTerrain(State& s, int side, Terrain t) const {
    if (t == Terrain::None || s.terrain == t) return;
    s.terrain = t;
    s.terrainTurns = s.sides[side].mon().item == Item::terrainextender ? 8 : 5;
    terrainChanged(s);
}

// Electric Seed and the other seeds are eaten as soon as their terrain is up.
void Simulator::useSeed(State& s, int side) const {
    const Side& me = s.sides[side];
    if (me.active < 0 || !me.mon().alive()) return;
    const Item item = me.mon().item;
    const bool physical = (item == Item::electricseed && s.terrain == Terrain::Electric) || (item == Item::grassyseed && s.terrain == Terrain::Grassy);
    const bool special = (item == Item::mistyseed && s.terrain == Terrain::Misty) || (item == Item::psychicseed && s.terrain == Terrain::Psychic);
    if (!physical && !special) return;
    Boosts up{};
    up[physical ? DEF : SPD] = 1;
    loseItem(s, side);
    boost(s, side, up, false);
}

// Protosynthesis and Quark Drive raise the highest stat, from weather/terrain or Booster Energy.
void Simulator::refreshParadox(State& s, int side) const {
    Side& me = s.sides[side];
    if (me.active < 0 || !me.mon().alive()) return;
    Mon& mon = me.mon();
    const Ability ab = abilityOf(s, side);
    if (ab != Ability::protosynthesis && ab != Ability::quarkdrive) return;
    const bool field = ab == Ability::protosynthesis ? activeWeather(s) == Weather::Sun : s.terrain == Terrain::Electric;
    if (me.has(Vol::Paradox)) {
        // A boost from sun or terrain ends with it, unless Booster Energy was eaten.
        if (!field && !mon.abilityUsed) { me.remove(Vol::Paradox); me.paradoxStat = -1; }
        else return;
    }
    if (!field) {
        if (mon.item != Item::boosterenergy) return;
        loseItem(s, side);
        mon.abilityUsed = true;
    }
    int best = 0;
    for (int i = 1; i < 5; i++)
        if (boostedStat(mon.stats[i], me.boosts[i]) > boostedStat(mon.stats[best], me.boosts[best])) best = i;
    me.add(Vol::Paradox);
    me.paradoxStat = static_cast<int8_t>(best);
}

// ---------------------------------------------------------------- switching

void Simulator::leave(State& s, int side, bool keepBoosts) const {
    Side& me = s.sides[side];
    if (me.active < 0) return;
    Mon& mon = me.mon();
    if (mon.alive()) {
        const Ability ab = abilityOf(s, side);
        if (ab == Ability::regenerator) mon.hp = static_cast<int16_t>(std::min<int>(mon.maxhp, mon.hp + mon.maxhp / 3));
        if (ab == Ability::naturalcure) mon.status = Status::None;
    }
    if (mon.status == Status::Toxic) mon.statusTurns = 0;
    if (mon.sleepingItem != Item::None) { mon.item = mon.sleepingItem; mon.sleepingItem = Item::None; }
    if (mon.ownAbility != Ability::None) { mon.ability = mon.ownAbility; mon.ownAbility = Ability::None; }
    if (mon.ability == Ability::protosynthesis || mon.ability == Ability::quarkdrive) mon.abilityUsed = false;
    for (MoveSlot& m : mon.moves) m.disabled = false;
    if (dex_.rules().rage_fist_resets) mon.timesHit = 0;
    if (mon.altSpecies >= 0) {
        const std::string& id = dex_.species(mon.species).id;
        if ((mon.ability == Ability::stancechange && inBladeForme(mon)) || id == "miniormeteor" || id == "wishiwashischool" || id == "darmanitanzen" || id == "darmanitangalarzen") changeForme(dex_, mon);
        else if (mon.ability == Ability::zerotohero && id == "palafin" && mon.alive()) changeForme(dex_, mon);
    }
    if (mon.stage && !(mon.terastallized && dex_.species(mon.species).base == "morpeko")) mon.stage = 0;   // Terastallizing while Hangry is for good
    mon.types[0] = mon.baseTypes[0];
    mon.types[1] = mon.baseTypes[1];
    if (!keepBoosts) {
        me.boosts = {};
        me.vols = 0;
        me.subHp = 0;
    } else {
        // Baton Pass and Shed Tail hand over the substitute; the rest is dropped.
        const uint64_t kept = me.vols & (1ull << int(Vol::Substitute));
        me.vols = kept;
    }
    me.confusionTurns = me.tauntTurns = me.encoreTurns = me.disableTurns = me.yawnTurns = me.lockedTurns = me.trapTurns = 0;
    me.perishTurns = me.healBlockTurns = me.throatChopTurns = me.magnetRiseTurns = me.syrupTurns = 0;
    me.encoreMove = me.disabledMove = me.lastMove = me.choiceLock = me.paradoxStat = -1;
    me.protectStreak = me.turnsActive = me.actions = me.sameMoves = 0;
    me.lastMoveFailed = me.statDropped = me.statRaised = me.usedItem = false;
    me.cudBerry = Item::None;
    me.cudTurns = 0;
    s.sides[1 - side].remove(Vol::PartialTrap);
    s.sides[1 - side].remove(Vol::Trapped);
    s.sides[1 - side].remove(Vol::Attract);
}

// Neutralizing Gas is over: the ability on the other side starts now.
void Simulator::gasGone(State& s, int side, Rng& rng) const {
    Side &me = s.sides[side], &foe = s.sides[1 - side];
    if (me.active < 0 || me.mon().ability != Ability::neutralizinggas || foe.active < 0 || !foe.mon().alive()) return;
    me.mon().ability = Ability::None;
    onEntry(s, 1 - side, rng);
    me.mon().ability = Ability::neutralizinggas;
}

void Simulator::placeOn(State& s, int side, int slot) const {
    Side& me = s.sides[side];
    leave(s, side, false);
    me.active = static_cast<int8_t>(slot);
    endStrongWeather(s);
    settleItems(s);
    me.needSwitch = false;
    if (!s.turnOpen) me.turnsActive = 1;   // replaced between turns, so it gets a full next turn
    me.fallen = static_cast<uint8_t>(std::min(5, me.faintedCount()));
    me.movedThisTurn = true;   // a Pokemon that just came in does not move this turn
}

void Simulator::sendOut(State& s, int side, int slot, Rng& rng, bool broken) const {
    Side& me = s.sides[side];
    if (me.active >= 0 && me.mon().alive()) gasGone(s, side, rng);
    placeOn(s, side, slot);
    primalForme(s, side);
    const int hpBefore = me.mon().hp;
    { const Broken off(s, side, broken); enterHazards(s, side, rng); }
    exitBelowHalf(s, side, hpBefore);
    if (me.mon().alive()) onEntry(s, side, rng);
    if (s.sides[1 - side].active >= 0 && s.sides[1 - side].mon().alive() && abilityOf(s, 1 - side) == Ability::trace) onEntry(s, 1 - side, rng);   // it found nothing to copy before
    endStrongWeather(s);
    if (s.sides[1 - side].active >= 0) settleBerries(s, 1 - side);   // Unnerve may have left
    ejectAfterDrop(s);
}

// Emergency Exit and Wimp Out: it leaves when its HP falls to half or below.
void Simulator::exitBelowHalf(State& s, int side, int before) const {
    Side& me = s.sides[side];
    if (!me.mon().alive() || before * 2 <= me.mon().maxhp || me.mon().hp * 2 > me.mon().maxhp) return;
    const Ability ab = abilityOf(s, side);
    if ((ab == Ability::emergencyexit || ab == Ability::wimpout) && me.canSwitchSomewhere() && !switchDuringTurn(s)) me.needSwitch = true;
}

void Simulator::enterHazards(State& s, int side, Rng& rng) const {
    Side& me = s.sides[side];
    Mon& mon = me.mon();
    if (me.healingWish && (mon.hp < mon.maxhp || mon.status != Status::None)) {
        mon.hp = mon.maxhp;
        mon.status = Status::None;
        me.healingWish = false;
    }
    if (mon.item == Item::heavydutyboots) {
        if (me.toxicSpikes && hasType(mon, me, Type::Poison) && isGrounded(s, side)) me.toxicSpikes = 0;   // boots or not
        return;
    }
    if (me.stealthRock) {
        double e = 1;
        if (mon.terastallized && mon.teraType != Type::Stellar) e = dex_.effectiveness(Type::Rock, mon.teraType);
        else e = dex_.effectiveness(Type::Rock, mon.types[0]) * dex_.effectiveness(Type::Rock, mon.types[1]);
        hurt(s, side, std::max(1, static_cast<int>(mon.maxhp * e / 8)), true);
    }
    if (!mon.alive() || !isGrounded(s, side)) return;
    if (me.spikes) hurt(s, side, mon.maxhp * (me.spikes == 1 ? 3 : me.spikes == 2 ? 4 : 6) / 24, true);
    if (!mon.alive()) return;
    if (me.toxicSpikes) {
        if (hasType(mon, me, Type::Poison)) me.toxicSpikes = 0;
        else if (!me.safeguard) setStatus(s, side, me.toxicSpikes == 2 ? Status::Toxic : Status::Poison, side, rng);   // no attacker, so no Poison Puppeteer
    }
    if (me.stickyWeb) {
        Boosts slow{};
        slow[SPE] = -1;
        boost(s, side, slow, true);
    }
}

// Abilities that cannot be traded away, or that cannot be copied.
static bool fixedAbility(Ability a, bool copying) {
    switch (a) {
        case Ability::None: case Ability::asoneglastrier: case Ability::asonespectrier: case Ability::battlebond: case Ability::comatose: case Ability::commander: case Ability::disguise:
        case Ability::embodyaspectteal: case Ability::embodyaspectwellspring: case Ability::embodyaspecthearthflame: case Ability::embodyaspectcornerstone:
        case Ability::hungerswitch: case Ability::iceface: case Ability::illusion: case Ability::multitype: case Ability::neutralizinggas: case Ability::poisonpuppeteer:
        case Ability::powerconstruct: case Ability::protosynthesis: case Ability::quarkdrive: case Ability::rkssystem: case Ability::schooling: case Ability::shieldsdown:
        case Ability::stancechange: case Ability::teraformzero: case Ability::terashell: case Ability::terashift: case Ability::zenmode: case Ability::zerotohero: return true;
        case Ability::wonderguard: return !copying;
        case Ability::flowergift: case Ability::forecast: case Ability::imposter: case Ability::powerofalchemy: case Ability::receiver: case Ability::trace: return copying;
        default: return false;
    }
}

// What the old ability had started is over.
static void forgetAbility(Side& side) {
    const Item item = side.mon().sleepingItem != Item::None ? side.mon().sleepingItem : side.mon().item;
    if (item != Item::choiceband && item != Item::choicescarf && item != Item::choicespecs) side.choiceLock = -1;   // Gorilla Tactics
    side.remove(Vol::ProteanUsed);
    side.remove(Vol::Paradox);
    side.paradoxStat = -1;
}

// Whoever gets Truant after acting loafs around next turn.
static void startTruant(State& s, int side) {
    Side& me = s.sides[side];
    if (me.mon().ability == Ability::truant) me.mon().stage = me.turnsActive > 0 && s.pendingSide != side;
}

// Worry Seed and similar moves: a new ability until it leaves.
void Simulator::giveAbility(State& s, int side, Ability to, Rng& rng) const {
    Mon& mon = s.sides[side].mon();
    if (cannotBeSuppressed(mon.ability) || cannotBeSuppressed(to) || mon.item == Item::abilityshield) return;
    if (mon.ownAbility == Ability::None) mon.ownAbility = mon.ability;
    mon.ability = to;
    forgetAbility(s.sides[side]);
    if (to == Ability::insomnia && mon.status == Status::Sleep) { mon.status = Status::None; mon.statusTurns = 0; }
    settleItems(s);
    onEntry(s, side, rng);
    startTruant(s, side);
    endStrongWeather(s);
    settleBerries(s, 1 - side);
}

void Simulator::swapAbilities(State& s, int side, Rng& rng) const {
    Mon &a = s.sides[side].mon(), &b = s.sides[1 - side].mon();
    if (fixedAbility(a.ability, false) || fixedAbility(b.ability, false) || a.item == Item::abilityshield || b.item == Item::abilityshield) return;
    for (Mon* m : {&a, &b}) if (m->ownAbility == Ability::None) m->ownAbility = m->ability;
    std::swap(a.ability, b.ability);
    for (Side& x : s.sides) forgetAbility(x);
    settleItems(s);
    onEntry(s, side, rng);        // Intimidate and similar start again for the new owner
    onEntry(s, 1 - side, rng);
    for (int i : {0, 1}) startTruant(s, i);
    endStrongWeather(s);
    for (int i : {0, 1}) settleBerries(s, i);
}

void Simulator::onEntry(State& s, int side, Rng& rng) const {
    Side& me = s.sides[side];
    Side& foe = s.sides[1 - side];
    Mon& mon = me.mon();
    const bool foeThere = foe.active >= 0 && foe.mon().alive();
    Boosts up{};
    switch (abilityOf(s, side)) {
        case Ability::drizzle: setWeather(s, side, Weather::Rain); break;
        case Ability::drought: case Ability::orichalcumpulse: setWeather(s, side, Weather::Sun); break;
        case Ability::sandstream: setWeather(s, side, Weather::Sand); break;
        case Ability::snowwarning: setWeather(s, side, Weather::Snow); break;
        case Ability::electricsurge: case Ability::hadronengine: setTerrain(s, side, Terrain::Electric); break;
        case Ability::grassysurge: setTerrain(s, side, Terrain::Grassy); break;
        case Ability::mistysurge: setTerrain(s, side, Terrain::Misty); break;
        case Ability::psychicsurge: setTerrain(s, side, Terrain::Psychic); break;
        case Ability::intrepidsword: if (!mon.abilityUsed) { mon.abilityUsed = true; up[ATK] = 1; boost(s, side, up, false); } break;
        case Ability::dauntlessshield: if (!mon.abilityUsed) { mon.abilityUsed = true; up[DEF] = 1; boost(s, side, up, false); } break;
        case Ability::download:
            if (foeThere) {
                const Mon& theirs = foe.mon();
                up[boostedStat(theirs.stats[DEF], foe.boosts[DEF]) >= boostedStat(theirs.stats[SPD], foe.boosts[SPD]) ? SPA : ATK] = 1;
                boost(s, side, up, false);
            }
            break;
        case Ability::trace:
            if (foeThere && !fixedAbility(foe.mon().ability, true) && mon.item != Item::abilityshield) {
                if (mon.ownAbility == Ability::None) mon.ownAbility = mon.ability;
                mon.ability = foe.mon().ability;
                onEntry(s, side, rng);
                return;
            }
            break;
        case Ability::deltastream: setWeather(s, side, Weather::StrongWinds); break;
        case Ability::desolateland: setWeather(s, side, Weather::HarshSun); break;
        case Ability::primordialsea: setWeather(s, side, Weather::HeavyRain); break;
        case Ability::forecast: case Ability::iceface: case Ability::cloudnine: case Ability::airlock: weatherChanged(s); break;
        case Ability::mimicry: if (s.terrain != Terrain::None) terrainChanged(s); break;
        case Ability::screencleaner: for (Side& x : s.sides) x.reflect = x.lightScreen = x.auroraVeil = 0; break;
        case Ability::shieldsdown: case Ability::schooling: formeByHp(s, side); break;
        case Ability::supersweetsyrup:
            if (mon.abilityUsed) break;
            mon.abilityUsed = true;
            up[EVA] = -1;
            if (foeThere && !foe.has(Vol::Substitute)) boost(s, 1 - side, up, true);
            break;
        case Ability::truant: mon.stage = 0; break;
        case Ability::specialorder: up[SPA] = 1; boost(s, side, up, false); break;
        case Ability::embodyaspectteal: up[SPE] = 1; boost(s, side, up, false); break;
        case Ability::embodyaspecthearthflame: up[ATK] = 1; boost(s, side, up, false); break;
        case Ability::embodyaspectwellspring: up[SPD] = 1; boost(s, side, up, false); break;
        case Ability::embodyaspectcornerstone: up[DEF] = 1; boost(s, side, up, false); break;
        case Ability::intimidate:
            if (foeThere && !foe.has(Vol::Substitute)) {
                const Ability theirs = abilityOf(s, 1 - side);
                Boosts down{};
                down[ATK] = -1;
                if (theirs == Ability::guarddog) { down[ATK] = 1; boost(s, 1 - side, down, false); }
                else if (theirs != Ability::innerfocus && theirs != Ability::oblivious && theirs != Ability::owntempo && theirs != Ability::scrappy) {
                    const int8_t before = foe.boosts[ATK];
                    boost(s, 1 - side, down, true);
                    if (theirs == Ability::rattled && foe.boosts[ATK] != before) boost(s, 1 - side, {0, 0, 0, 0, 1}, false);
                }
                if (foe.mon().item == Item::adrenalineorb && foe.boosts[SPE] < 6 && !(foe.mist && theirs != Ability::guarddog)) useAndBoost(s, 1 - side, {0, 0, 0, 0, 1});
            }
            break;
        default: break;
    }
    refreshParadox(s, side);
    useSeed(s, side);
    if (s.trickRoom && mon.item == Item::roomservice) useAndBoost(s, side, {0, 0, 0, 0, -1});
}

// Minior, Wishiwashi, Darmanitan and Zygarde look at their HP to choose a forme.
void Simulator::formeByHp(State& s, int side) const {
    Mon& mon = s.sides[side].mon();
    if (mon.altSpecies < 0 || !mon.alive()) return;
    const std::string& id = dex_.species(mon.species).id;
    bool now, wanted;
    switch (mon.ability) {
        case Ability::shieldsdown: if (dex_.species(mon.species).base != "minior") return; now = id == "miniormeteor"; wanted = mon.hp * 2 > mon.maxhp; break;
        case Ability::schooling: if (dex_.species(mon.species).base != "wishiwashi") return; now = id == "wishiwashischool"; wanted = mon.hp * 4 > mon.maxhp; break;
        case Ability::zenmode: now = id == "darmanitanzen" || id == "darmanitangalarzen"; wanted = mon.hp * 2 <= mon.maxhp; break;
        case Ability::powerconstruct: now = id == "zygardecomplete"; wanted = now || mon.hp * 2 <= mon.maxhp; break;
        default: return;
    }
    if (now != wanted) changeForme(dex_, mon);
}

// Groudon and Kyogre with their orbs, and Terapagos, change as soon as they are on the field.
void Simulator::primalForme(State& s, int side) const {
    Mon& mon = s.sides[side].mon();
    if (mon.altSpecies < 0 || !mon.alive()) return;
    const std::string& id = dex_.species(mon.species).id;
    if (id == "terapagos" && mon.ability == Ability::terashift) {
        changeForme(dex_, mon);
        mon.ability = Ability::terashell;
        // Next comes its Stellar forme. The training isn't known here any more, so add what the difference is worth without a nature.
        const int next = dex_.speciesIndex("terapagosstellar");
        mon.altSpecies = static_cast<int16_t>(next);
        if (next < 0) return;
        const SpeciesData &now = dex_.species(mon.species), &then = dex_.species(next);
        for (size_t i = 0; i < 5; i++) mon.altStats[i] = static_cast<int16_t>(mon.stats[i] + 2 * (then.stats[i + 1] - now.stats[i + 1]));
        mon.altMaxhp = static_cast<int16_t>(mon.maxhp + 2 * (then.stats[0] - now.stats[0]));
    } else if ((id == "groudon" && mon.item == Item::redorb) || (id == "kyogre" && mon.item == Item::blueorb)) {
        changeForme(dex_, mon);
        mon.ability = id == "groudon" ? Ability::desolateland : Ability::primordialsea;   // `id` still names the forme from before
        mon.altSpecies = -1;
    }
}

// Terastallize or Mega Evolve, just before the move that was chosen with it.
void Simulator::useGimmick(State& s, int side, Rng& rng) const {
    Side& me = s.sides[side];
    if (me.gimmickUsed || !me.mon().alive()) return;
    me.gimmickUsed = true;
    if (dex_.rules().gimmick == rules::Gimmick::Terastallize) {
        Mon& mon = me.mon();
        mon.terastallized = true;
        if (dex_.species(mon.species).id == "terapagosterastal") {
            changeForme(dex_, mon);
            mon.altSpecies = -1;
            mon.ability = Ability::teraformzero;
            s.weather = Weather::None;
            s.weatherTurns = 0;
            weatherChanged(s);
            clearTerrain(s);
        }
        // Ogerpon's mask starts to work: a new ability, which raises one stat at once.
        if (dex_.species(mon.species).base == "ogerpon") {
            mon.ability = mon.item == Item::wellspringmask ? Ability::embodyaspectwellspring : mon.item == Item::hearthflamemask ? Ability::embodyaspecthearthflame :
                          mon.item == Item::cornerstonemask ? Ability::embodyaspectcornerstone : Ability::embodyaspectteal;
            mon.ownAbility = Ability::None;
            onEntry(s, side, rng);
        }
    } else {
        changeForme(dex_, me.mon());
        onEntry(s, side, rng);   // the new ability starts as if it had just come in
    }
}

bool Simulator::inBladeForme(const Mon& mon) const { return dex_.species(mon.species).id == "aegislashblade"; }

void Simulator::forceOut(State& s, int side, Rng& rng, bool breaks) const {
    Side& me = s.sides[side];
    const Ability ab = abilityOf(s, side);
    if (!me.mon().alive() || ab == Ability::suctioncups || ab == Ability::guarddog || me.has(Vol::Ingrain)) return;
    int bench[6], n = 0;
    for (int i = 0; i < 6; i++)
        if (i != me.active && me.mons[i].alive()) bench[n++] = i;
    if (n) sendOut(s, side, bench[rng.below(n)], rng, breaks);
}

// ---------------------------------------------------------------- moves

bool Simulator::canAct(State& s, int side, int slot, const MoveData& move, Rng& rng) const {
    Side& me = s.sides[side];
    Mon& mon = me.mon();
    if (mon.status == Status::Sleep) {
        const int before = mon.statusTurns, attempt = before + (abilityOf(s, side) == Ability::earlybird ? 2 : 1);
        double sleepsOn = 1;      // Early Bird goes through two of its turns at once
        for (int i = before + 1; i <= attempt; i++) sleepsOn *= 1 - dex_.rules().wake_chance_on(i);
        const bool wakes = mon.resting ? attempt >= 3 : rng.unit() < 1 - sleepsOn;
        if (wakes) { mon.status = Status::None; mon.statusTurns = 0; }
        else { mon.statusTurns = static_cast<uint8_t>(attempt); if (!move.sleepUsable) return false; }
    }
    if (mon.status == Status::Freeze) {
        if (move.has(F_DEFROST) || rng.unit() < dex_.rules().thaw_chance_on(mon.statusTurns + 1)) { mon.status = Status::None; mon.statusTurns = 0; }
        else { mon.statusTurns++; return false; }
    }
    if (abilityOf(s, side) == Ability::truant) {
        mon.stage = !mon.stage;
        if (!mon.stage) return false;
    }
    if (me.has(Vol::Flinch)) {
        if (abilityOf(s, side) == Ability::steadfast) boost(s, side, {0, 0, 0, 0, 1}, false);
        return false;
    }
    // The other side may have blocked the move after it was chosen.
    if ((me.has(Vol::Disable) && me.disabledMove == slot) || (me.has(Vol::HealBlock) && move.has(F_HEAL)) || (me.has(Vol::ThroatChop) && move.has(F_SOUND)) ||
        (s.gravity && move.has(F_GRAVITY)) || (me.has(Vol::Taunt) && move.category == Category::Status))
        return false;
    if (me.has(Vol::Confusion)) {
        if (--me.confusionTurns == 0) me.remove(Vol::Confusion);
        else if (rng.below(3) == 0) {
            if (abilityOf(s, side) == Ability::disguise && !mon.abilityUsed) { mon.abilityUsed = true; hurt(s, side, mon.maxhp / 8, false); return false; }
            const int a = boostedStat(mon.stats[ATK], me.boosts[ATK]), d = boostedStat(mon.stats[DEF], me.boosts[DEF]);
            hurt(s, side, (dex_.rules().level_factor() * 40 * a / std::max(d, 1) / 50 + 2) * (85 + rng.below(16)) / 100, false);
            return false;
        }
    }
    if (me.has(Vol::Attract) && rng.chance(50)) return false;
    if (mon.status == Status::Paralysis && rng.unit() < dex_.rules().full_paralysis_chance) return false;
    return true;
}

int Simulator::priorityOf(const State& s, int side, Choice c) const {
    const Mon& mon = s.sides[side].mon();
    if (!c.isMove() || c.code == Choice::kStruggle) return 0;
    const MoveData& m = dex_.move(mon.moves[c.slot()].id);
    int p = m.priority;
    const Ability ab = abilityOf(s, side);
    if (ab == Ability::prankster && m.category == Category::Status) p++;
    if (ab == Ability::galewings && m.type == Type::Flying && mon.hp == mon.maxhp) p++;
    if (ab == Ability::triage && m.has(F_HEAL)) p += 3;
    if (m.special == Special::grassyglide && s.terrain == Terrain::Grassy && isGrounded(s, side)) p++;
    return p;
}

// Among moves of the same priority, some go first (1) and some go last (-1).
int Simulator::fractionalPriority(State& s, int side, Choice c, Rng& rng) const {
    Mon& mon = s.sides[side].mon();
    if (!c.isMove() || !mon.alive()) return 0;
    const Ability ab = abilityOf(s, side);
    const bool attacks = c.code == Choice::kStruggle || dex_.move(mon.moves[c.slot()].id).damaging();
    if (ab == Ability::quickdraw && attacks && rng.chance(30)) return 1;
    const bool slow = ab == Ability::myceliummight && !attacks;
    if (mon.item == Item::quickclaw && !slow && rng.chance(20)) return 1;
    if (mon.item == Item::custapberry && !slow && mayEat(s, side) && (mon.hp * 4 <= mon.maxhp || (ab == Ability::gluttony && mon.hp * 2 <= mon.maxhp))) {
        loseItem(s, side);
        s.sides[side].cudTurns = std::min<uint8_t>(s.sides[side].cudTurns, 1);
        return 1;
    }
    return slow || ab == Ability::stall || mon.item == Item::laggingtail ? -1 : 0;
}

// Mold Breaker gets a status past an ability that forbids it, and Skill Swap can bring such an ability too late. It is cured at once.
void Simulator::shakeOff(State& s, int side) const {
    Side& me = s.sides[side];
    if (me.active < 0 || !me.mon().alive()) return;
    Mon& mon = me.mon();
    if (mon.status == Status::None && !me.has(Vol::Confusion) && !me.has(Vol::Attract) && !me.has(Vol::Taunt)) return;
    bool cured = false;
    switch (abilityOf(s, side)) {
        case Ability::immunity: case Ability::pastelveil: cured = mon.status == Status::Poison || mon.status == Status::Toxic; break;
        case Ability::insomnia: case Ability::vitalspirit: cured = mon.status == Status::Sleep; break;
        case Ability::limber: cured = mon.status == Status::Paralysis; break;
        case Ability::magmaarmor: cured = mon.status == Status::Freeze; break;
        case Ability::thermalexchange: case Ability::waterbubble: case Ability::waterveil: cured = mon.status == Status::Burn; break;
        case Ability::owntempo: me.remove(Vol::Confusion); break;
        case Ability::oblivious: me.remove(Vol::Attract); me.remove(Vol::Taunt); break;
        default: break;
    }
    if (cured) { mon.status = Status::None; mon.statusTurns = 0; mon.resting = false; }
}

// Soul-Heart grows whenever somebody faints. `standing` says who was alive before.
void Simulator::soulHeart(State& s, const std::array<bool, 2>& standing) const {
    for (int fallen : {0, 1}) {
        const Side &gone = s.sides[fallen], &other = s.sides[1 - fallen];
        if (standing[static_cast<size_t>(fallen)] && !gone.mon().alive() && other.mon().alive() && abilityOf(s, 1 - fallen) == Ability::soulheart) boost(s, 1 - fallen, {0, 0, 1}, false);
    }
}

void Simulator::act(State& s, int side, Choice c, bool movesLast, Rng& rng) const {
    Side& me = s.sides[side];
    if (me.active < 0 || !me.mon().alive()) return;
    if (c.isSwitch()) { sendOut(s, side, c.slot(), rng); return; }
    if (me.actions < 200) me.actions++;
    if (!c.isMove()) {
        me.remove(Vol::MustRecharge);
        if (abilityOf(s, side) == Ability::truant) me.mon().stage = 0;
        me.movedThisTurn = true;
        return;
    }
    if (c.code == Choice::kStruggle) {
        const int struggle = dex_.moveIndex("struggle");
        me.remove(Vol::GlaiveRush);
        me.remove(Vol::DestinyBond);
        if (canAct(s, side, -2, dex_.move(struggle), rng)) { me.lastMove = -1; useMove(s, side, struggle, movesLast, rng); }
        me.movedThisTurn = true;
        ejectAfterDrop(s);
        return;
    }
    Mon& mon = me.mon();
    // Encore also replaces a move that was already chosen this turn.
    const int chosen = me.has(Vol::Encore) && me.encoreMove >= 0 ? me.encoreMove : c.slot();
    MoveSlot& slot = mon.moves[chosen];
    if (slot.id < 0) { me.movedThisTurn = true; return; }
    const MoveData& move = dex_.move(slot.id);
    me.remove(Vol::GlaiveRush);
    const bool bonded = me.has(Vol::DestinyBond);
    me.remove(Vol::DestinyBond);
    if (!canAct(s, side, chosen, move, rng)) {
        me.remove(Vol::Charging);
        if (moveType(dex_, s, side, move) == Type::Electric) me.remove(Vol::Charge);
        me.lastMoveFailed = true;
        endLock(s, side, rng);
        me.protectStreak = 0;
        me.movedThisTurn = true;
        return;
    }
    // Aegislash attacks in Blade Forme and returns to Shield Forme for King's Shield.
    if (mon.ability == Ability::stancechange && (move.damaging() || move.vol == Vol::KingsShield) && inBladeForme(mon) != move.damaging()) changeForme(dex_, mon);
    const bool choiceItem = isMoveLocked(s, side);
    const bool pressure = abilityOf(s, 1 - side) == Ability::pressure && !move.targetsSelf &&
                          (!move.targetsFoeSide || move.sideCond != SideCond::StickyWeb) && !(move.special == Special::curse && !hasType(mon, me, Type::Ghost));
    auto payPp = [&] {
        slot.pp = static_cast<int8_t>(std::max(0, slot.pp - (pressure ? 2 : 1)));
        if (!slot.pp) settleBerries(s, side);
    };
    // Two-turn moves: charge now, unless something lets them fire at once.
    bool secondHalf = false;
    if (move.has(F_CHARGE)) {
        if (me.has(Vol::Charging)) {
            me.remove(Vol::Charging);
            secondHalf = true;
        } else {
            const Weather w = weatherForMoves(s, side);
            Boosts up{};
            if (move.special == Special::dive) catchFish(s, side);
            if (move.special == Special::meteorbeam || move.special == Special::electroshot) { up[SPA] = 1; boost(s, side, up, false); }
            const bool instant = ((move.special == Special::solarbeam || move.special == Special::solarblade) && isSunny(w)) || (move.special == Special::electroshot && isRainy(w));
            if (!instant) {
                if (mon.item == Item::powerherb) loseItem(s, side);
                else {
                    me.add(Vol::Charging);
                    me.lastMove = static_cast<int8_t>(chosen);
                    if (choiceItem) me.choiceLock = me.lastMove;
                    changeTypeToMove(s, side, move);
                    payPp();
                    me.protectStreak = 0;
                    me.movedThisTurn = true;
                    return;
                }
            }
        }
    }
    if (!me.has(Vol::LockedMove) && !secondHalf) payPp();
    me.sameMoves = me.lastMove == chosen && !me.lastMoveFailed ? static_cast<uint8_t>(std::min(5, me.sameMoves + 1)) : 0;
    me.lastMove = static_cast<int8_t>(chosen);
    if (choiceItem) me.choiceLock = me.lastMove;
    if (bonded && move.vol == Vol::DestinyBond) { me.movedThisTurn = true; return; }   // never twice in a row
    const int activeBefore = me.active;
    if (move.has(F_DANCE) && s.sides[1 - side].mon().alive() && abilityOf(s, 1 - side) == Ability::dancer) danceAlong(s, side, slot.id, movesLast, rng);
    else useMove(s, side, slot.id, movesLast, rng);
    if (me.active == activeBefore) {
        me.movedThisTurn = true;
        if (me.has(Vol::Charge) && move.id != "charge" && moveType(dex_, s, side, move) == Type::Electric) me.remove(Vol::Charge);
    }
    ejectAfterDrop(s);
}

// Dancer: the other side uses the same dance at once, if it worked. That doesn't cost its turn.
void Simulator::danceAlong(State& s, int side, int moveId, bool movesLast, Rng& rng) const {
    const Side before[2] = {s.sides[0], s.sides[1]};
    const int hpBefore = s.sides[side].mon().hp, slotBefore = s.sides[side].active;
    useMove(s, side, moveId, movesLast, rng);
    if (s.sides[side].active == slotBefore && dex_.move(moveId).damaging()) exitBelowHalf(s, side, hpBefore);   // after recoil or a Rocky Helmet
    const MoveData& move = dex_.move(moveId);
    Side& foe = s.sides[1 - side];
    bool worked = false;
    if (move.damaging()) worked = foe.mon().hp != before[1 - side].mon().hp || foe.subHp != before[1 - side].subHp || foe.mon().timesHit != before[1 - side].mon().timesHit;
    else for (int i : {0, 1}) worked |= s.sides[i].boosts != before[i].boosts || s.sides[i].vols != before[i].vols || s.sides[i].mon().hp != before[i].mon().hp;
    if (!worked || !foe.mon().alive() || abilityOf(s, 1 - side) != Ability::dancer || outOfReach(foe) || switchDuringTurn(s)) return;
    const int8_t last = foe.lastMove;
    const uint8_t same = foe.sameMoves, streak = foe.protectStreak;
    const bool locked = foe.has(Vol::LockedMove);
    if (foe.actions < 200) foe.actions++;
    const bool held = isMoveLocked(s, 1 - side) && foe.choiceLock >= 0 && foe.mon().moves[foe.choiceLock].id != moveId;   // to another move
    if (canAct(s, 1 - side, -2, move, rng) && !held) useMove(s, 1 - side, moveId, false, rng);
    foe.lastMove = last;
    foe.sameMoves = same;
    foe.protectStreak = streak;
    if (!locked) foe.remove(Vol::LockedMove);
}

// Cramorant comes up with a fish from Surf and Dive. When it is hit, it spits that at the attacker.
void Simulator::catchFish(State& s, int side) const {
    Mon& mon = s.sides[side].mon();
    if (mon.ability != Ability::gulpmissile || mon.stage || dex_.species(mon.species).base != "cramorant") return;
    mon.stage = mon.hp * 2 <= mon.maxhp ? 2 : 1;
    std::copy(mon.baseTypes, mon.baseTypes + 2, mon.types);   // another forme, so Soak is over
}

// Outrage and similar are over: the user is confused if this was the last turn anyway.
void Simulator::endLock(State& s, int side, Rng& rng) const {
    Side& me = s.sides[side];
    if (!me.has(Vol::LockedMove)) return;
    me.remove(Vol::LockedMove);
    if (me.lockedTurns <= 1) addVol(s, side, Vol::Confusion, side, rng);
}

// The move did not reach its target. Some moves hurt the user all the same.
void Simulator::missed(State& s, int side, const MoveData& move, Rng& rng) const {
    Mon& mon = s.sides[side].mon();
    if (move.special == Special::fling) loseItem(s, side, Gone::Thrown);
    if (move.crash) hurt(s, side, mon.maxhp / 2, true);
    if (move.mindBlown) hurt(s, side, (mon.maxhp + 1) / 2, true);
    if (move.selfdestruct && move.damaging() && move.special != Special::finalgambit) mon.hp = 0;
    endLock(s, side, rng);
}

// Protean and Libero: once per entry, become the move's type.
void Simulator::changeTypeToMove(State& s, int side, const MoveData& move) const {
    Side& me = s.sides[side];
    Mon& mon = me.mon();
    const Ability ab = abilityOf(s, side);
    if ((ab != Ability::protean && ab != Ability::libero) || me.has(Vol::ProteanUsed) || mon.terastallized || move.has(F_FUTURE)) return;
    const Type t = moveType(dex_, s, side, move);
    if (t == Type::None || (mon.types[0] == t && mon.types[1] == Type::None)) return;
    me.add(Vol::ProteanUsed);
    mon.types[0] = t;
    mon.types[1] = Type::None;
}

// Moves with a condition, such as Sucker Punch, fail before anything else happens.
bool Simulator::cannotWork(const State& s, int side, const MoveData& move) const {
    const Side &me = s.sides[side], &foe = s.sides[1 - side];
    if (move.selfdestruct || move.mindBlown) {
        const bool damps = move.damaging() && move.special != Special::finalgambit && (abilityOf(s, side) == Ability::damp || targetAbility(s, side, move) == Ability::damp);
        if (damps && move.id != "steelbeam" && move.id != "chloroblast") return true;
    }
    switch (move.special) {
        case Special::aurawheel: return dex_.species(me.mon().species).base != "morpeko";
        case Special::suckerpunch: case Special::thunderclap: case Special::upperhand: {
            // These only work on a target that is about to attack; step() leaves its choice in s.pending.
            if (foe.movedThisTurn) return true;
            const Choice c = s.pending;
            if (s.pendingSide != 1 - side || !c.isMove()) return true;
            if (c.code == Choice::kStruggle) return move.special == Special::upperhand;
            const int id = foe.mon().moves[c.slot()].id;
            return id < 0 || !dex_.move(id).damaging() || (move.special == Special::upperhand && priorityOf(s, 1 - side, c) <= 0);
        }
        case Special::fakeout: case Special::firstimpression: return me.actions > 1;
        case Special::focuspunch: return me.wasHitThisTurn;
        case Special::poltergeist: return foe.mon().heldItem() == Item::None;
        case Special::dreameater: return foe.mon().status != Status::Sleep && abilityOf(s, 1 - side) != Ability::comatose;
        case Special::steelroller: return s.terrain == Terrain::None;
        case Special::doubleshock: return !hasType(me.mon(), me, Type::Electric);
        case Special::fling: return me.mon().item == Item::None || me.mon().itemLocked;
        default: return false;
    }
}

void Simulator::performMove(State& s, int side, int moveId, bool movesLast, Rng& rng) const {
    Side& me = s.sides[side];
    me.lastMove = -1;
    for (int i = 0; i < 4; i++) if (me.mon().moves[i].id == moveId) me.lastMove = static_cast<int8_t>(i);
    if (me.lastMove < 0) { me.lastMove = 0; me.mon().moves[0].id = static_cast<int16_t>(moveId); }
    s.pendingSide = -1;
    const int hpBefore = s.sides[side].mon().hp, slotBefore = s.sides[side].active;
    useMove(s, side, moveId, movesLast, rng);
    if (s.sides[side].active == slotBefore && dex_.move(moveId).damaging()) exitBelowHalf(s, side, hpBefore);   // after recoil or a Rocky Helmet
    ejectAfterDrop(s);
}

// Covert Cloak and Shield Dust stop everything that an attack does to its target besides the damage.
bool Simulator::blocksExtras(const State& s, int side, const MoveData& move) const {
    const Mon& target = s.sides[1 - side].mon();
    return target.item == Item::covertcloak || targetAbility(s, side, move) == Ability::shielddust || (target.odd != Mon::Odd::No && &dex_.move(target.oddMove) == &move);
}

void Simulator::useMove(State& s, int side, int moveId, bool movesLast, Rng& rng, bool bounced) const {
    Side& me = s.sides[side];
    Side& foe = s.sides[1 - side];
    const MoveData& move = dex_.move(moveId);
    if (!move.stalling && !bounced) me.protectStreak = 0;
    me.lastMoveFailed = false;
    if (move.special == Special::sleeptalk) {
        if (me.mon().status != Status::Sleep) return;
        int options[4], n = 0;
        for (const MoveSlot& m : me.mon().moves)
            if (m.id >= 0 && m.id != moveId && !dex_.move(m.id).has(F_CHARGE)) options[n++] = m.id;
        if (n) useMove(s, side, options[rng.below(n)], movesLast, rng);
        return;
    }
    const bool selfCurse = move.special == Special::curse && !hasType(me.mon(), me, Type::Ghost);
    const bool hitsFoe = !move.targetsSelf && !move.targetsField && !move.targetsFoeSide && !selfCurse;
    if (hitsFoe && !foe.mon().alive()) { endLock(s, side, rng); return; }   // nothing left to hit
    if (cannotWork(s, side, move) || (hitsFoe && foe.mon().odd == Mon::Odd::NoEffect && foe.mon().oddMove == moveId)) { me.lastMoveFailed = true; return; }
    if (!bounced) changeTypeToMove(s, side, move);

    if (hitsFoe) {
        const Ability def = targetAbility(s, side, move);
        const Ability mine = abilityOf(s, side);
        const int prio = me.lastMove < 0 ? 0 : priorityOf(s, side, Choice::move(me.lastMove));
        // High in the air, under the ground or gone altogether: out of reach.
        if (foe.has(Vol::Charging) && foe.lastMove >= 0 && !move.has(F_FUTURE) && mine != Ability::noguard && def != Ability::noguard) {
            const uint8_t where = dex_.move(foe.mon().moves[foe.lastMove].id).hidesIn;
            if (where && !(move.reaches & where) && !(move.id == "toxic" && hasType(me.mon(), me, Type::Poison))) { me.lastMoveFailed = true; missed(s, side, move, rng); return; }
        }
        if (prio > 0 && !bounced && ((s.terrain == Terrain::Psychic && isGrounded(s, 1 - side)) || def == Ability::dazzling || def == Ability::queenlymajesty || def == Ability::armortail)) return;
        if (prio > 0 && move.category == Category::Status && abilityOf(s, side) == Ability::prankster && hasType(foe.mon(), foe, Type::Dark)) return;
        const bool blocked = stallVol(foe) && !(foe.has(Vol::KingsShield) && move.category == Category::Status);   // King's Shield only stops attacks
        if (blocked && move.has(F_PROTECT) && !move.breaksProtect) {
            if ((abilityOf(s, side) == Ability::unseenfist || abilityOf(s, side) == Ability::piercingdrill) && makesContact(s, side, move)) {
                // hits through protection
            } else {
                if (makesContact(s, side, move) && me.mon().item != Item::protectivepads) {
                    Boosts slow{};
                    slow[SPE] = -1;
                    if (foe.has(Vol::SpikyShield)) hurt(s, side, me.mon().maxhp / 8, true);
                    if (foe.has(Vol::BanefulBunker)) setStatus(s, side, Status::Poison, 1 - side, rng);
                    if (foe.has(Vol::BurningBulwark)) setStatus(s, side, Status::Burn, 1 - side, rng);
                    if (foe.has(Vol::SilkTrap)) boost(s, side, slow, true);
                    if (foe.has(Vol::KingsShield)) boost(s, side, Boosts{-1, 0, 0, 0, 0, 0, 0}, true);
                }
                missed(s, side, move, rng);
                return;
            }
        }
        if (move.breaksProtect)
            for (Vol v : {Vol::Protect, Vol::SpikyShield, Vol::BanefulBunker, Vol::BurningBulwark, Vol::SilkTrap, Vol::KingsShield}) foe.remove(v);
        if (move.has(F_POWDER) && (hasType(foe.mon(), foe, Type::Grass) || def == Ability::overcoat || foe.mon().item == Item::safetygoggles)) return;

        if (!move.has(F_FUTURE) && absorbed(s, side, move, def)) { me.lastMoveFailed = move.damaging(); missed(s, side, move, rng); return; }

        // Accuracy
        int acc = move.accuracy;
        if (def == Ability::wonderskin && acc && move.category == Category::Status) acc = 50;
        const Weather w = weatherForMoves(s, side);
        if (move.sureInRain) {
            if (isRainy(w)) acc = 0;
            else if (isSunny(w) && (move.special == Special::thunder || move.special == Special::hurricane)) acc = 50;
        }
        if (move.special == Special::blizzard && w == Weather::Snow) acc = 0;
        if (move.id == "toxic" && hasType(me.mon(), me, Type::Poison)) acc = 0;
        if (mine == Ability::noguard || def == Ability::noguard || foe.has(Vol::GlaiveRush)) acc = 0;
        const bool knockout = move.special == Special::sheercold || move.special == Special::fissure || move.special == Special::guillotine || move.special == Special::horndrill;
        if (knockout && acc && !neverMisses) {      // nothing changes the chance of these moves
            if (move.special == Special::sheercold && !hasType(me.mon(), me, Type::Ice)) acc = 20;
            if (rng.unit() * 100 >= acc) { me.lastMoveFailed = true; missed(s, side, move, rng); return; }
        } else if (acc && !neverMisses) {
            int stage = std::clamp((def == Ability::unaware ? 0 : me.boosts[ACC]) - (move.ignoreDefBoosts || mine == Ability::unaware || mine == Ability::mindseye || mine == Ability::keeneye || mine == Ability::illuminate ? 0 : foe.boosts[EVA]), -6, 6);
            double p = acc * (stage >= 0 ? (3.0 + stage) / 3 : 3.0 / (3 - stage));
            if (s.gravity) p *= 6840.0 / 4096;
            if (me.mon().item == Item::widelens) p *= 1.1;
            if (mine == Ability::hustle && move.category == Category::Physical) p *= 0.8;
            if (mine == Ability::compoundeyes) p *= 5325.0 / 4096;
            if (mine == Ability::victorystar) p *= 4506.0 / 4096;
            if ((def == Ability::sandveil && activeWeather(s) == Weather::Sand) || (def == Ability::snowcloak && activeWeather(s) == Weather::Snow)) p *= 3277.0 / 4096;
            if (def == Ability::tangledfeet && foe.has(Vol::Confusion)) p *= 0.5;
            if (me.mon().item == Item::zoomlens && movesLast) p *= 1.2;
            if (me.has(Vol::Micle)) { me.remove(Vol::Micle); p *= 1.2; }
            if (foe.mon().item == Item::brightpowder) p *= 0.9;
            if (rng.unit() * 100 >= p) {
                if (me.mon().item == Item::blunderpolicy) useAndBoost(s, side, {0, 0, 0, 0, 2});
                me.lastMoveFailed = true;
                missed(s, side, move, rng);
                return;
            }
        }
    }
    if (move.damaging()) damagingMove(s, side, move, movesLast, rng);
    else statusMove(s, side, move, rng, bounced);
}

// Abilities that take in a move of some type, and reward the target for it.
bool Simulator::absorbed(State& s, int side, const MoveData& move, Ability def) const {
    const int them = 1 - side;
    switch (def) {
        case Ability::waterabsorb: case Ability::dryskin: case Ability::voltabsorb: case Ability::eartheater: case Ability::stormdrain: case Ability::lightningrod:
        case Ability::motordrive: case Ability::sapsipper: case Ability::windrider: case Ability::wellbakedbody: case Ability::flashfire: break;
        default: return false;
    }
    const Type type = moveType(dex_, s, side, move);
    auto raise = [&](Stat stat, int by) { Boosts up{}; up[stat] = static_cast<int8_t>(by); boost(s, them, up, false); return true; };
    switch (def) {
        case Ability::waterabsorb: case Ability::dryskin: if (type != Type::Water) return false; heal(s, them, s.sides[them].mon().maxhp / 4); return true;
        case Ability::voltabsorb: if (type != Type::Electric) return false; heal(s, them, s.sides[them].mon().maxhp / 4); return true;
        case Ability::eartheater: if (type != Type::Ground) return false; heal(s, them, s.sides[them].mon().maxhp / 4); return true;
        case Ability::stormdrain: return type == Type::Water && raise(SPA, 1);
        case Ability::lightningrod: return type == Type::Electric && raise(SPA, 1);
        case Ability::motordrive: return type == Type::Electric && raise(SPE, 1);
        case Ability::sapsipper: return type == Type::Grass && raise(ATK, 1);
        case Ability::windrider: return move.has(F_WIND) && raise(ATK, 1);
        case Ability::wellbakedbody: return type == Type::Fire && raise(DEF, 2);
        case Ability::flashfire: if (type != Type::Fire) return false; s.sides[them].add(Vol::FlashFire); return true;
        default: return false;
    }
}

void Simulator::damagingMove(State& s, int side, const MoveData& move, bool movesLast, Rng& rng) const {
    Side& me = s.sides[side];
    Side& foe = s.sides[1 - side];
    Mon& mon = me.mon();
    Mon& target = foe.mon();
    const Ability mine = abilityOf(s, side);

    if (move.has(F_FUTURE)) {
        if (!foe.futureTurns) { foe.futureTurns = 3; foe.futureSource = me.active; }
        return;
    }

    HitContext ctx;
    ctx.attackerMovesLast = movesLast;
    ctx.throughProtect = stallVol(foe);   // useMove() only lets an attack get this far if it may hit through
    ctx.allOut = move.special == Special::ficklebeam && rng.chance(30);
    const Ability def = targetAbility(s, side, move);
    const Type type = moveType(dex_, s, side, move);
    DamageResult r = calcDamage(dex_, s, side, move, ctx);
    if (r.effectiveness == 0 || r.fixed == 0) {
        me.lastMoveFailed = true;
        missed(s, side, move, rng);
        return;
    }
    if (move.special == Special::ragingbull || move.id == "brickbreak" || move.id == "psychicfangs") foe.reflect = foe.lightScreen = foe.auroraVeil = 0;

    if (move.special == Special::surf) catchFish(s, side);

    // How many hits?
    int hits = move.minHits;
    if (move.maxHits > move.minHits) {
        if (mine == Ability::skilllink) hits = move.maxHits;
        else if (mon.item == Item::loadeddice) hits = 4 + rng.below(2);
        else { const int k = rng.below(20); hits = k < 7 ? 2 : k < 14 ? 3 : k < 17 ? 4 : 5; }   // 35/35/15/15 %
    } else if (move.special == Special::populationbomb && mon.item == Item::loadeddice) {
        hits = 4 + rng.below(7);
    } else if (move.special == Special::beatup) {   // one hit for every healthy team member
        hits = 0;
        for (int i = 0; i < 6; i++) hits += i == me.active || (me.mons[i].alive() && me.mons[i].status == Status::None);
    }

    int critOneIn = 24;
    int stage = move.critStage + (me.has(Vol::FocusEnergy) ? 2 : 0) + (mon.item == Item::scopelens || mon.item == Item::razorclaw ? 1 : 0) + (mine == Ability::superluck ? 1 : 0);
    if (stage == 2) critOneIn = 8;
    else if (stage == 3) critOneIn = 2;
    else if (stage >= 4) critOneIn = 1;
    if (mine == Ability::merciless && (target.status == Status::Poison || target.status == Status::Toxic)) critOneIn = 1;
    const bool noCrit = def == Ability::shellarmor || def == Ability::battlearmor;

    int total = 0, landedHits = 0, lowHp = target.hp;   // lowHp: before a berry heals it
    const bool knocks = move.special == Special::knockoff && canLoseItem(target) && def != Ability::stickyhold;   // the berry is gone before it can be eaten
    auto drain = [&](int damage, bool sub) {
        if (move.drain <= 0 || damage <= 0) return;
        int drained = static_cast<int>(damage * move.drain + (sub ? 0.999 : 0.5));
        if (mon.item == Item::bigroot) drained = shareOf(drained, kBigRoot);
        if (def == Ability::liquidooze) hurt(s, side, drained, true);
        else heal(s, side, drained);
    };
    bool hitSub = false, landed = false;   // Disguise takes no damage, but the hit still counts
    const int laterHits = mon.item == Item::widelens ? move.accuracy * 11 / 10 : move.accuracy;
    for (int h = 1; h <= hits && target.alive() && mon.alive(); h++) {
        if (h > 1 && move.multiAccuracy && mine != Ability::skilllink && mon.item != Item::loadeddice && !rng.chance(laterHits)) break;
        landed = true;
        ctx.crit = !noCrit && (move.willCrit || rng.below(critOneIn) == 0);
        ctx.hit = h;
        ctx.fullHpAtStart = h == 1;
        if (h > 1 || ctx.crit) r = calcDamage(dex_, s, side, move, ctx);
        int damage = r.at(85 + rng.below(16));
        if (foe.has(Vol::Substitute) && !move.has(F_BYPASSSUB) && mine != Ability::infiltrator) {
            hitSub = true;
            const int dealt = std::min<int>(damage, foe.subHp);
            total += dealt;
            foe.subHp = static_cast<int16_t>(foe.subHp - damage);
            if (foe.subHp <= 0) { foe.subHp = 0; foe.remove(Vol::Substitute); }
            if (target.item == Item::airballoon) loseItem(s, 1 - side, Gone::Taken);
            drain(dealt, true);
            continue;
        }
        hitSub = false;
        if ((def == Ability::disguise && !target.abilityUsed) || (def == Ability::iceface && !target.abilityUsed && r.category == Category::Physical)) {
            target.abilityUsed = true;
            if (def == Ability::iceface) changeForme(dex_, target);
            else std::copy(target.baseTypes, target.baseTypes + 2, target.types);
            if (target.item == Item::airballoon) loseItem(s, 1 - side, Gone::Taken);
            if (def == Ability::disguise) hurt(s, 1 - side, target.maxhp / 8, false);
            if (target.timesHit < 6) target.timesHit++;
            contactEffects(s, side, move, rng);
            continue;
        }
        // A berry that softens the hit is eaten before the hit.
        const Item before = target.item;
        if (before >= Item::chilanberry && before <= Item::roseliberry && r.finalMod < 4096 && resistBerryType(before) == type && (r.effectiveness > 1 || type == Type::Normal) && mayEat(s, 1 - side)) loseItem(s, 1 - side);
        if (damage >= target.hp) {
            const bool full = target.hp == target.maxhp;
            if (foe.has(Vol::Endure) || (full && def == Ability::sturdy)) damage = target.hp - 1;
            else if (full && target.item == Item::focussash) { damage = target.hp - 1; loseItem(s, 1 - side); }
            else if (target.item == Item::focusband && rng.chance(10)) damage = target.hp - 1;
            else if (move.id == "falseswipe" || move.id == "holdback") damage = target.hp - 1;
        }
        damage = std::min<int>(damage, target.hp);
        total += damage;
        target.hp = static_cast<int16_t>(target.hp - damage);
        lowHp = target.hp;
        landedHits++;
        drain(damage, false);
        foe.wasHitThisTurn = true;
        foe.damageTaken = static_cast<int16_t>(damage);
        foe.damageTakenKind = r.category;
        if (target.timesHit < 6) target.timesHit++;
        if (before == Item::airballoon) loseItem(s, 1 - side, Gone::Taken);
        if (target.alive() && !knocks && move.special != Special::psychicnoise) checkBerries(s, 1 - side);
        if (target.status == Status::Freeze && (type == Type::Fire || move.thaws)) { target.status = Status::None; target.statusTurns = 0; }
        contactEffects(s, side, move, rng);
        if (target.item == (r.category == Category::Physical ? Item::jabocaberry : Item::rowapberry) && abilityOf(s, side) != Ability::magicguard && mon.alive() && mayEat(s, 1 - side)) {
            const bool ripe = abilityOf(s, 1 - side) == Ability::ripen;
            loseItem(s, 1 - side);
            hurt(s, side, mon.maxhp / (ripe ? 4 : 8), true);
        }
        whenHit(s, side, move, type, total, ctx.crit, rng);
        if (def == Ability::cursedbody && !me.has(Vol::Disable) && me.lastMove >= 0 && rng.chance(30)) addVol(s, side, Vol::Disable, side, rng);
        if (target.alive()) {
            Boosts up{};
            if (def == Ability::stamina) { up[DEF] = 1; boost(s, 1 - side, up, false); }
            else if (def == Ability::justified && type == Type::Dark) { up[ATK] = 1; boost(s, 1 - side, up, false); }
            else if (def == Ability::thermalexchange && type == Type::Fire) { up[ATK] = 1; boost(s, 1 - side, up, false); }
            else if (def == Ability::weakarmor && r.category == Category::Physical) { up[DEF] = -1; up[SPE] = 2; boost(s, 1 - side, up, false); }
            if (target.item == Item::weaknesspolicy && r.effectiveness > 1 && r.fixed < 0) { loseItem(s, 1 - side); up = {}; up[ATK] = up[SPA] = 2; boost(s, 1 - side, up, false); }
            if ((target.item == Item::absorbbulb && type == Type::Water)) useAndBoost(s, 1 - side, {0, 0, 1});
            else if (target.item == Item::luminousmoss && type == Type::Water) useAndBoost(s, 1 - side, {0, 0, 0, 1});
            else if ((target.item == Item::cellbattery && type == Type::Electric) || (target.item == Item::snowball && type == Type::Ice)) useAndBoost(s, 1 - side, {1});
            else if (target.item == Item::enigmaberry && r.effectiveness > 1 && !foe.has(Vol::HealBlock) && mayEat(s, 1 - side)) { loseItem(s, 1 - side); heal(s, 1 - side, target.maxhp / (abilityOf(s, 1 - side) == Ability::ripen ? 2 : 4)); }
            if (def == Ability::watercompaction && type == Type::Water) { up = {}; up[DEF] = 2; boost(s, 1 - side, up, false); }
        }
        if (def == Ability::spicyspray) setStatus(s, side, Status::Burn, 1 - side, rng);
        if (def == Ability::toxicdebris && r.category == Category::Physical && me.toxicSpikes < 2) me.toxicSpikes++;
    }
    if (mon.terastallized && mon.teraType == Type::Stellar && type != Type::None && r.fixed < 0) mon.stellarUsed |= 1u << static_cast<int>(type);
    if (landed && mon.item == Item::normalgem && type == Type::Normal) loseItem(s, side);
    if (total == 0 && !hitSub) { if (!foe.wasHitThisTurn) me.lastMoveFailed = true; }

    if (move.recoil > 0 && total > 0 && mine != Ability::rockhead) hurt(s, side, std::max(1, static_cast<int>(total * move.recoil + 0.5)), true);
    if (move.mindBlown && (total > 0 || hitSub)) hurt(s, side, (mon.maxhp + 1) / 2, true);
    if (move.special == Special::struggle) hurt(s, side, (mon.maxhp + 2) / 4, false);
    if (move.selfdestruct) mon.hp = 0;
    const bool sheer = mine == Ability::sheerforce && (!move.secondaries.empty() || move.sheerForce);
    if (move.special == Special::fling) loseItem(s, side, Gone::Thrown);
    if (mon.alive() && move.hasSelfBoosts && landed && (move.special != Special::diamondstorm || rng.chance(50))) boost(s, side, move.selfBoosts, false);

    const bool breaks = breaksAbilities(s, side, move);
    const bool safe = blocksExtras(s, side, move);
    if (!sheer) { const Broken off(s, 1 - side, breaks); secondaryEffects(s, side, move, hitSub, rng); }
    if ((mon.item == Item::kingsrock || mine == Ability::stench) && !sheer && !hitSub && target.alive() && !safe) {
        bool flinches = false;
        for (const SecondaryEffect& e : move.secondaries) flinches |= e.vol == Vol::Flinch;
        for (int h = 0; h < landedHits && !flinches; h++) if (rng.chance(mine == Ability::serenegrace ? 20 : 10)) addVol(s, 1 - side, Vol::Flinch, side, rng);
    }
    if (mine == Ability::toxicchain && !hitSub && !safe)
        for (int h = 0; h < landedHits; h++) if (rng.chance(30)) setStatus(s, 1 - side, Status::Toxic, side, rng);

    if (move.special == Special::psychicnoise && target.alive()) checkBerries(s, 1 - side);      // too late for a healing berry

    // Effects written into specific moves
    if (landed && !hitSub && target.alive()) {
        addVol(s, 1 - side, move.vol, side, rng);   // Magma Storm and other trapping moves
        switch (move.special) {
            case Special::knockoff:
                if (knocks && mon.alive()) loseItem(s, 1 - side, Gone::Taken);
                else if (knocks) checkBerries(s, 1 - side);
                break;
            case Special::clearsmog: foe.boosts = {}; break;
            case Special::saltcure: if (!safe) foe.add(Vol::SaltCure); break;
            case Special::direclaw: if (!safe && !sheer && rng.chance(move.secondaries[0].chance)) setStatus(s, 1 - side, std::array{Status::Poison, Status::Paralysis, Status::Sleep}[rng.below(3)], side, rng); break;
            case Special::triattack: if (!safe && !sheer && rng.chance(20)) setStatus(s, 1 - side, std::array{Status::Burn, Status::Paralysis, Status::Freeze}[rng.below(3)], side, rng); break;
            case Special::alluringvoice: if (!safe && !sheer && foe.statRaised) addVol(s, 1 - side, Vol::Confusion, side, rng); break;
            case Special::burningjealousy: if (!safe && !sheer && foe.statRaised) setStatus(s, 1 - side, Status::Burn, side, rng); break;
            case Special::sparklingaria: if (!safe && !sheer && target.status == Status::Burn) target.status = Status::None; break;
            case Special::wakeupslap: if (target.status == Status::Sleep) { target.status = Status::None; target.statusTurns = 0; target.resting = false; } break;
            case Special::smellingsalts: if (target.status == Status::Paralysis) target.status = Status::None; break;
            case Special::throatchop: if (!safe && !sheer) addVol(s, 1 - side, Vol::ThroatChop, side, rng); break;
            default: break;
        }
        // What Fling throws does the rest.
        if (move.special == Special::fling && !safe) {
            const Item thrown = mon.lastItem;
            if (mon.lastBerry) {
                berryWorks(s, 1 - side, thrown);
                if (abilityOf(s, 1 - side) == Ability::cheekpouch) heal(s, 1 - side, target.maxhp / 3);
                if (abilityOf(s, 1 - side) == Ability::cudchew) { foe.cudBerry = thrown; foe.cudTurns = 2; }
            } else if (thrown == Item::whiteherb) {
                for (int8_t& b : foe.boosts) b = std::max<int8_t>(b, 0);
            } else if (thrown == Item::flameorb) setStatus(s, 1 - side, Status::Burn, side, rng);
            else if (thrown == Item::toxicorb) setStatus(s, 1 - side, Status::Toxic, side, rng);
            else if (thrown == Item::poisonbarb) setStatus(s, 1 - side, Status::Poison, side, rng);
            else if (thrown == Item::lightball) setStatus(s, 1 - side, Status::Paralysis, side, rng);
            else if (thrown == Item::kingsrock) addVol(s, 1 - side, Vol::Flinch, side, rng);
        }
    }
    if (landed && mon.alive()) {
        switch (move.special) {
            case Special::mortalspin: if (target.alive() && !hitSub && !safe) setStatus(s, 1 - side, Status::Poison, side, rng); [[fallthrough]];
            case Special::rapidspin:
                me.stealthRock = me.spikes = me.toxicSpikes = me.stickyWeb = 0;
                me.remove(Vol::LeechSeed);
                me.remove(Vol::PartialTrap);
                break;
            case Special::stoneaxe: foe.stealthRock = 1; break;
            case Special::ceaselessedge: if (foe.spikes < 3) foe.spikes++; break;
            case Special::icespinner: case Special::steelroller: clearTerrain(s); break;
            case Special::doubleshock: for (Type& t : mon.types) if (t == Type::Electric) t = Type::None; break;
            default: break;
        }
        if (move.selfVol == Vol::LockedMove) {
            if (!me.has(Vol::LockedMove)) { me.add(Vol::LockedMove); me.lockedTurns = static_cast<uint8_t>(2 + rng.below(2)); }
            if (--me.lockedTurns == 0) { me.remove(Vol::LockedMove); addVol(s, side, Vol::Confusion, side, rng); }
        } else if (move.selfVol != Vol::None && move.selfVol != Vol::Roost) {
            me.add(move.selfVol);
        }
        if (move.has(F_SOUND) && mon.item == Item::throatspray) { loseItem(s, side); Boosts up{}; up[SPA] = 1; boost(s, side, up, false); }
    }
    if (!target.alive()) {
        if (foe.has(Vol::DestinyBond)) mon.hp = 0;
        Boosts up{};
        if (mon.alive()) {
            if (mine == Ability::moxie || mine == Ability::chillingneigh || mine == Ability::asoneglastrier) { up[ATK] = 1; boost(s, side, up, false); }
            else if (mine == Ability::grimneigh || mine == Ability::asonespectrier) { up[SPA] = 1; boost(s, side, up, false); }
            else if (mine == Ability::battlebond && !mon.abilityUsed && dex_.species(mon.species).id == "greninjabond" && foe.aliveCount() > 0) { mon.abilityUsed = true; boost(s, side, Boosts{1, 0, 1, 0, 1, 0, 0}, false); }
            else if (mine == Ability::beastboost || mine == Ability::eelevate) {
                int best = 0;
                for (int i = 1; i < 5; i++) if (mon.stats[i] > mon.stats[best]) best = i;
                up[best] = 1;
                boost(s, side, up, false);
            }
        }
    } else if ((def == Ability::berserk || def == Ability::angershell) && !sheer && lowHp * 2 <= target.maxhp && (lowHp + total) * 2 > target.maxhp) {
        boost(s, 1 - side, def == Ability::berserk ? Boosts{0, 0, 1, 0, 0, 0, 0} : Boosts{1, -1, 1, -1, 1, 0, 0}, false);
    }
    const bool reached = landed && !hitSub && target.alive();
    if (move.forceSwitch && reached) forceOut(s, 1 - side, rng, breaks);
    const bool stillThere = foe.active >= 0 && &foe.mon() == &target;
    if (reached && stillThere && !sheer) {
        if (def == Ability::colorchange && type != Type::None && !hasType(target, foe, type) && !target.terastallized) becomeType(foe, type);
        const bool eats = mayEat(s, 1 - side);
        if (eats && target.item == Item::keeberry && r.category == Category::Physical) useAndBoost(s, 1 - side, {0, 1});
        else if (eats && target.item == Item::marangaberry && r.category == Category::Special) useAndBoost(s, 1 - side, {0, 0, 0, 1});
        if (target.item == Item::ejectbutton && foe.canSwitchSomewhere()) {
            loseItem(s, 1 - side);
            foe.needSwitch = true;   // it leaves at once, and a U-turn user stays
        } else if (target.item == Item::redcard && mon.alive() && me.canSwitchSomewhere()) {
            loseItem(s, 1 - side);
            forceOut(s, side, rng);
            if (&me.mon() != &mon) return;   // a U-turn user that was dragged out does not choose a replacement
        }
        if ((def == Ability::emergencyexit || def == Ability::wimpout) && lowHp * 2 <= target.maxhp && (lowHp + total) * 2 > target.maxhp && target.hp * 2 <= target.maxhp && foe.canSwitchSomewhere() && !switchDuringTurn(s)) foe.needSwitch = true;
        if (makesContact(s, side, move) && mon.alive()) {
            const bool takes = target.heldItem() == Item::None && mon.sleepingItem == Item::None && def == Ability::pickpocket && canLoseItem(mon) && !foe.needSwitch;
            if (takes) { std::swap(mon.item, target.item); std::swap(mon.berry, target.berry); me.choiceLock = foe.choiceLock = -1; }
        }
    }
    if (landed && mon.item == Item::shellbell) heal(s, side, total / 8);
    if (landed && mon.item == Item::lifeorb && !sheer) hurt(s, side, mon.maxhp / 10, true);
    if (move.pivot && landed && mon.alive() && !foe.needSwitch && me.canSwitchSomewhere()) me.needSwitch = true;
    if (landed && (mine == Ability::magician || move.special == Special::thief || move.special == Special::covet) && mon.alive() && mon.sleepingItem == Item::None && target.sleepingItem == Item::None && mon.item == Item::None && !me.needSwitch && !hitSub && canLoseItem(target) && def != Ability::stickyhold && move.special != Special::fling) {
        std::swap(mon.item, target.item);
        std::swap(mon.berry, target.berry);
        foe.choiceLock = -1;
    }
}

// Abilities of the target that answer to every hit, whether it survived or not.
void Simulator::whenHit(State& s, int side, const MoveData& move, Type type, int damage, bool crit, Rng& rng) const {
    Side &me = s.sides[side], &foe = s.sides[1 - side];
    Mon &mon = me.mon(), &target = foe.mon();
    const Ability def = abilityOf(s, 1 - side);
    auto raise = [&](Stat stat, int by) { Boosts up{}; up[stat] = static_cast<int8_t>(by); boost(s, 1 - side, up, false); };
    switch (def) {
        case Ability::gulpmissile: {
            if (!target.stage || !mon.alive() || outOfReach(foe)) break;
            const int fish = target.stage;
            hurt(s, side, mon.maxhp / 4, true);
            if (fish == 1) boost(s, side, {0, -1}, true);
            else setStatus(s, side, Status::Paralysis, 1 - side, rng);
            target.stage = 0;
            std::copy(target.baseTypes, target.baseTypes + 2, target.types);
            break;
        }
        case Ability::electromorphosis: if (target.alive()) foe.add(Vol::Charge); break;
        case Ability::windpower: if (target.alive() && move.has(F_WIND)) foe.add(Vol::Charge); break;
        case Ability::steamengine: if (type == Type::Fire || type == Type::Water) raise(SPE, 6); break;
        case Ability::rattled: if (type == Type::Dark || type == Type::Bug || type == Type::Ghost) raise(SPE, 1); break;
        case Ability::angerpoint: if (crit) raise(ATK, 12); break;
        case Ability::sandspit: setWeather(s, 1 - side, Weather::Sand); break;
        case Ability::seedsower: setTerrain(s, 1 - side, Terrain::Grassy); break;
        case Ability::cottondown: boost(s, side, {0, 0, 0, 0, -1}, true); break;
        case Ability::innardsout: if (!target.alive()) hurt(s, side, damage, true); break;
        default: break;
    }
}

void Simulator::contactEffects(State& s, int side, const MoveData& move, Rng& rng) const {
    Mon& mon = s.sides[side].mon();
    Mon& target = s.sides[1 - side].mon();
    if (!makesContact(s, side, move)) return;
    const Ability mine = abilityOf(s, side), def = abilityOf(s, 1 - side);
    if (mine == Ability::poisontouch && target.alive() && target.item != Item::covertcloak && def != Ability::shielddust && rng.chance(30)) setStatus(s, 1 - side, Status::Poison, side, rng);
    if (mon.item == Item::protectivepads) return;
    if (def == Ability::roughskin || def == Ability::ironbarbs) hurt(s, side, mon.maxhp / 8, true);
    if (target.item == Item::rockyhelmet) hurt(s, side, mon.maxhp / 6, true);
    if (def == Ability::flamebody && rng.chance(30)) setStatus(s, side, Status::Burn, 1 - side, rng);
    if (def == Ability::static_ && rng.chance(30)) setStatus(s, side, Status::Paralysis, 1 - side, rng);
    if (def == Ability::poisonpoint && rng.chance(30)) setStatus(s, side, Status::Poison, 1 - side, rng);
    if (def == Ability::gooey || def == Ability::tanglinghair) { Boosts slow{}; slow[SPE] = -1; boost(s, side, slow, true); }
    if (def == Ability::effectspore && !hasType(mon, s.sides[side], Type::Grass) && mine != Ability::overcoat && mon.item != Item::safetygoggles) {
        const int r = rng.below(100);
        if (r < 30) setStatus(s, side, r < 11 ? Status::Sleep : r < 21 ? Status::Paralysis : Status::Poison, 1 - side, rng);
    }
    if (def == Ability::cutecharm && rng.chance(30)) addVol(s, side, Vol::Attract, 1 - side, rng);
    if (def == Ability::aftermath && !target.alive() && mine != Ability::damp) hurt(s, side, mon.maxhp / 4, true);
    if (def == Ability::perishbody && !s.sides[side].has(Vol::Perish))
        for (Side& x : s.sides) if (!x.has(Vol::Perish)) { x.add(Vol::Perish); x.perishTurns = 4; }
    if ((def == Ability::mummy || def == Ability::lingeringaroma) && mon.alive() && mon.ability != def) giveAbility(s, side, def, rng);
    if (def == Ability::wanderingspirit && mon.alive()) swapAbilities(s, side, rng);
    if (target.item == Item::stickybarb && mon.item == Item::None && mon.alive()) { mon.item = Item::stickybarb; target.item = Item::None; }
}

void Simulator::secondaryEffects(State& s, int side, const MoveData& move, bool hitSub, Rng& rng) const {
    const Ability mine = abilityOf(s, side);
    const Mon& target = s.sides[1 - side].mon();
    const bool safe = blocksExtras(s, side, move);
    for (const SecondaryEffect& e : move.secondaries) {
        if (!rng.chance(mine == Ability::serenegrace ? e.chance * 2 : e.chance)) continue;
        if (e.hasSelfBoosts) boost(s, side, e.selfBoosts, false);
        if (hitSub || !target.alive() || safe) continue;
        if (e.hasBoosts) boost(s, 1 - side, e.boosts, true);
        setStatus(s, 1 - side, e.status, side, rng);
        addVol(s, 1 - side, e.vol, side, rng);
    }
}

void Simulator::statusMove(State& s, int side, const MoveData& move, Rng& rng, bool bounced) const {
    Side& me = s.sides[side];
    Side& foe = s.sides[1 - side];
    Mon& mon = me.mon();
    Mon& target = foe.mon();
    const Ability mine = abilityOf(s, side);
    const Ability def = targetAbility(s, side, move);
    const bool atFoe = !move.targetsSelf && !move.targetsField && !(move.special == Special::curse && !hasType(mon, me, Type::Ghost));
    if (atFoe && !move.targetsFoeSide) {
        if (def == Ability::goodasgold) return;
        if (foe.has(Vol::Substitute) && !move.has(F_BYPASSSUB) && mine != Ability::infiltrator) return;
        if (move.type == Type::Electric && move.status == Status::Paralysis && hasType(target, foe, Type::Ground) && target.item != Item::ringtarget) return;
        if (move.has(F_SOUND) && def == Ability::soundproof) return;
    }
    if (atFoe && move.has(F_REFLECTABLE) && def == Ability::magicbounce && target.alive() && !bounced) {
        me.movedThisTurn = true;
        useMove(s, 1 - side, dex_.moveIndex(move.id), true, rng, true);
        return;
    }

    if (move.stalling) {
        int denominator = 1;
        for (int i = 0; i < me.protectStreak; i++) denominator *= 3;
        const bool ok = !foe.movedThisTurn && rng.below(std::min(denominator, 729)) == 0;
        if (ok) { me.add(move.vol == Vol::None ? Vol::Protect : move.vol); me.protectStreak++; }
        else me.protectStreak = 0;
        return;
    }

    const bool breaks = breaksAbilities(s, side, move);
    switch (move.special) {
        case Special::rest:
            if (mon.hp == mon.maxhp || mon.status == Status::Sleep || mine == Ability::insomnia || mine == Ability::vitalspirit || mine == Ability::purifyingsalt || mine == Ability::comatose || (mine == Ability::shieldsdown && isMeteor(mon)) || ((s.terrain == Terrain::Electric || s.terrain == Terrain::Misty) && isGrounded(s, side))) return;
            mon.status = Status::Sleep;
            mon.statusTurns = 0;
            mon.resting = true;
            mon.hp = mon.maxhp;
            settleBerries(s, side);
            return;
        case Special::moonlight: case Special::morningsun: case Special::synthesis: {
            const Weather w = weatherForMoves(s, side);
            heal(s, side, shareOf(mon.maxhp, isSunny(w) ? 2732 : w == Weather::None || w == Weather::StrongWinds ? 2048 : 1024));
            return;
        }
        case Special::shoreup: heal(s, side, shareOf(mon.maxhp, activeWeather(s) == Weather::Sand ? 2732 : 2048)); return;
        case Special::junglehealing: case Special::lunarblessing: heal(s, side, shareOf(mon.maxhp, 1024)); mon.status = Status::None; return;
        case Special::skillswap: swapAbilities(s, side, rng); return;
        case Special::worryseed: if (target.ability != Ability::insomnia && target.ability != Ability::truant) giveAbility(s, 1 - side, Ability::insomnia, rng); return;
        case Special::simplebeam: if (target.ability != Ability::simple && target.ability != Ability::truant) giveAbility(s, 1 - side, Ability::simple, rng); return;
        case Special::entrainment: if (target.ability != mon.ability && target.ability != Ability::truant && !fixedAbility(mon.ability, true) && mon.ability != Ability::wonderguard) giveAbility(s, 1 - side, mon.ability, rng); return;
        case Special::doodle: case Special::roleplay: if (target.ability != mon.ability && !fixedAbility(target.ability, true)) giveAbility(s, side, target.ability, rng); return;
        case Special::soak: case Special::magicpowder:
            if (target.terastallized) return;
            target.types[0] = move.type;
            target.types[1] = Type::None;
            return;
        case Special::corrosivegas: if (canLoseItem(target) && def != Ability::stickyhold) loseItem(s, 1 - side, Gone::Taken); return;
        case Special::stockpile: if (me.boosts[DEF] < 3 || me.boosts[SPD] < 3) boost(s, side, Boosts{0, 1, 0, 1, 0, 0, 0}, false); return;   // at most three times
        case Special::roost: if (mon.hp == mon.maxhp) return; heal(s, side, (mon.maxhp + 1) / 2); if (!mon.terastallized) me.add(Vol::Roost); return;
        case Special::wish: if (!me.wishTurns) { me.wishTurns = 2; me.wishHp = mon.maxhp / 2; } return;
        case Special::strengthsap: {
            const int gain = boostedStat(target.stats[ATK], foe.boosts[ATK]);
            if (foe.boosts[ATK] == -6) return;
            Boosts down{};
            down[ATK] = -1;
            { const Broken off(s, 1 - side, breaks); boost(s, 1 - side, down, true); }
            heal(s, side, mon.item == Item::bigroot ? shareOf(gain, kBigRoot) : gain);
            return;
        }
        case Special::painsplit: {
            const int avg = (mon.hp + target.hp) / 2;
            mon.hp = static_cast<int16_t>(std::min<int>(avg, mon.maxhp));
            target.hp = static_cast<int16_t>(std::min<int>(avg, target.maxhp));
            checkBerries(s, side);
            checkBerries(s, 1 - side);
            return;
        }
        case Special::bellydrum: if (mon.hp * 2 > mon.maxhp && me.boosts[ATK] < 6) { mon.hp = static_cast<int16_t>(mon.hp - mon.maxhp / 2); me.boosts[ATK] = 6; checkBerries(s, side); } return;
        case Special::filletaway: case Special::clangoroussoul: {
            const int cost = move.special == Special::filletaway ? mon.maxhp / 2 : mon.maxhp * 33 / 100;
            if (mon.hp <= cost) return;
            mon.hp = static_cast<int16_t>(mon.hp - cost);
            Boosts up = move.special == Special::filletaway ? Boosts{2, 0, 2, 0, 2, 0, 0} : Boosts{1, 1, 1, 1, 1, 0, 0};
            boost(s, side, up, false);
            checkBerries(s, side);
            return;
        }
        case Special::curse:
            if (hasType(mon, me, Type::Ghost)) {
                if (!target.alive() || foe.has(Vol::Curse)) return;
                mon.hp = static_cast<int16_t>(std::max(0, mon.hp - mon.maxhp / 2));
                foe.add(Vol::Curse);
                checkBerries(s, side);
            } else {
                boost(s, side, Boosts{1, 1, 0, 0, -1, 0, 0}, false);
            }
            return;
        case Special::growth: boost(s, side, isSunny(weatherForMoves(s, side)) ? Boosts{2, 0, 2, 0, 0, 0, 0} : Boosts{1, 0, 1, 0, 0, 0, 0}, false); return;
        case Special::defog:
            me.stealthRock = me.spikes = me.toxicSpikes = me.stickyWeb = 0;
            foe.stealthRock = foe.spikes = foe.toxicSpikes = foe.stickyWeb = 0;
            foe.reflect = foe.lightScreen = foe.auroraVeil = foe.safeguard = foe.mist = 0;
            clearTerrain(s);
            if (!foe.has(Vol::Substitute)) { const Broken off(s, 1 - side, breaks); boost(s, 1 - side, Boosts{0, 0, 0, 0, 0, 0, -1}, true); }
            return;
        case Special::tidyup:
            for (Side* x : {&me, &foe}) { x->stealthRock = x->spikes = x->toxicSpikes = x->stickyWeb = 0; x->remove(Vol::Substitute); x->subHp = 0; }
            boost(s, side, Boosts{1, 0, 0, 0, 1, 0, 0}, false);
            return;
        case Special::courtchange:
            std::swap(me.stealthRock, foe.stealthRock); std::swap(me.spikes, foe.spikes); std::swap(me.toxicSpikes, foe.toxicSpikes); std::swap(me.stickyWeb, foe.stickyWeb);
            std::swap(me.reflect, foe.reflect); std::swap(me.lightScreen, foe.lightScreen); std::swap(me.auroraVeil, foe.auroraVeil); std::swap(me.tailwind, foe.tailwind);
            return;
        case Special::haze: me.boosts = {}; foe.boosts = {}; return;
        case Special::purify:
            if (foe.mon().status == Status::None) return;
            foe.mon().status = Status::None;
            foe.mon().statusTurns = 0;
            foe.mon().resting = false;
            heal(s, side, (mon.maxhp + 1) / 2);
            return;
        case Special::spite: if (foe.lastMove >= 0 && foe.lastMove < 4) { MoveSlot& last = foe.mon().moves[foe.lastMove]; last.pp = static_cast<int8_t>(std::max(0, last.pp - 4)); } return;
        case Special::psychup: me.boosts = foe.boosts; return;
        case Special::healbell: case Special::aromatherapy: for (Mon& m : me.mons) m.status = Status::None; return;
        case Special::takeheart: mon.status = Status::None; boost(s, side, Boosts{0, 0, 1, 1, 0, 0, 0}, false); return;
        case Special::trick: case Special::switcheroo: {
            const bool ok = !mon.itemLocked && !target.itemLocked && def != Ability::stickyhold && (mon.heldItem() != Item::None || target.heldItem() != Item::None);
            if (!ok) return;
            for (Side* x : {&me, &foe}) if (x->mon().heldItem() != Item::None && x->mon().ability == Ability::unburden) x->add(Vol::Unburden);
            std::swap(mon.item, target.item);
            std::swap(mon.sleepingItem, target.sleepingItem);
            std::swap(mon.berry, target.berry);
            settleItems(s);
            for (int i : {0, 1}) if (abilityOf(s, i) != Ability::gorillatactics) s.sides[i].choiceLock = -1;
            for (int i : {side, 1 - side}) {      // a new berry may be eaten at once
                settleBerries(s, i);
            }
            return;
        }
        case Special::perishsong:
            for (Side* x : {&me, &foe}) if (!x->has(Vol::Perish)) { x->add(Vol::Perish); x->perishTurns = 4; }
            return;
        case Special::partingshot:
        {
            { const Broken off(s, 1 - side, breaks); boost(s, 1 - side, Boosts{-1, 0, -1, 0, 0, 0, 0}, true); }
            const bool worked = foe.statDropped;
            foe.statDropped = false;   // Eject Pack does not react to this move
            if (!worked && def != Ability::mirrorarmor) return;   // it failed, so the user stays
            if (me.canSwitchSomewhere()) me.needSwitch = true;
            return;
        }
        case Special::revivalblessing: {
            for (Mon& m : me.mons) if (m.species >= 0 && !m.alive()) { m.hp = m.maxhp / 2; m.status = Status::None; break; }
            return;
        }
        default: break;
    }
    if (move.vol == Vol::DestinyBond) { me.add(Vol::DestinyBond); return; }
    if (move.vol == Vol::Substitute) {
        const int cost = move.pivot == 2 ? (mon.maxhp + 1) / 2 : mon.maxhp / 4;
        if (me.has(Vol::Substitute) || mon.hp <= cost) return;
        if (move.pivot == 2 && !me.canSwitchSomewhere()) return;
        mon.hp = static_cast<int16_t>(mon.hp - cost);
        me.subHp = mon.maxhp / 4;
        me.add(Vol::Substitute);
        me.remove(Vol::PartialTrap);
        checkBerries(s, side);
        if (move.pivot == 2) me.needSwitch = true;
        return;
    }
    if (move.healingWish) { if (me.canSwitchSomewhere()) { mon.hp = 0; me.healingWish = true; } return; }
    if (move.heal > 0) heal(s, move.targetsSelf ? side : 1 - side, static_cast<int>(mon.maxhp * move.heal + 0.5));
    const int affected = move.targetsSelf ? side : 1 - side;
    if (move.hasBoosts || move.status != Status::None || move.vol != Vol::None) {
        const Broken off(s, affected, affected != side && breaksAbilities(s, side, move));
        if (move.hasBoosts) boost(s, affected, move.boosts, affected != side);
        if (move.hasSelfBoosts) boost(s, side, move.selfBoosts, false);
        if (move.status != Status::None) setStatus(s, affected, move.status, side, rng);
        if (move.vol != Vol::None && move.vol != Vol::GastroAcid) addVol(s, affected, move.vol, side, rng);
    } else if (move.hasSelfBoosts) boost(s, side, move.selfBoosts, false);
    if (move.vol == Vol::GastroAcid) {
        if (cannotBeSuppressed(target.ability) || target.item == Item::abilityshield) return;
        gasGone(s, 1 - side, rng);
        foe.add(Vol::GastroAcid);
        forgetAbility(foe);
        settleItems(s);
        endStrongWeather(s);
        settleBerries(s, side);
    }
    setWeather(s, side, move.weather);
    setTerrain(s, side, move.terrain);
    if (move.gravity && !s.gravity) {
        s.gravity = 5;
        for (int i : {0, 1}) knockDown(s, i);
    }
    if (move.magicRoom) { s.magicRoom = s.magicRoom ? 0 : 5; settleItems(s); for (int i : {0, 1}) settleBerries(s, i); }
    if (move.trickRoom) {
        s.trickRoom = s.trickRoom ? 0 : 5;
        for (int i : {0, 1}) if (s.trickRoom && s.sides[i].mon().alive() && s.sides[i].mon().item == Item::roomservice) useAndBoost(s, i, {0, 0, 0, 0, -1});
    }
    const uint8_t screenTurns = mon.item == Item::lightclay ? 8 : 5;
    switch (move.sideCond) {
        case SideCond::StealthRock: foe.stealthRock = 1; break;
        case SideCond::Spikes: if (foe.spikes < 3) foe.spikes++; break;
        case SideCond::ToxicSpikes: if (foe.toxicSpikes < 2) foe.toxicSpikes++; break;
        case SideCond::StickyWeb: foe.stickyWeb = 1; break;
        case SideCond::Reflect: if (!me.reflect) me.reflect = screenTurns; break;
        case SideCond::LightScreen: if (!me.lightScreen) me.lightScreen = screenTurns; break;
        case SideCond::AuroraVeil: if (!me.auroraVeil && activeWeather(s) == Weather::Snow) me.auroraVeil = screenTurns; break;
        case SideCond::Tailwind: if (!me.tailwind) { me.tailwind = 4; if (mine == Ability::windpower) me.add(Vol::Charge); } break;
        case SideCond::Safeguard: if (!me.safeguard) me.safeguard = 5; break;
        case SideCond::Mist: if (!me.mist) me.mist = 5; break;
        case SideCond::None: break;
    }
    if (move.selfdestruct) mon.hp = 0;   // Memento
    if (move.forceSwitch && target.alive()) forceOut(s, 1 - side, rng, breaksAbilities(s, side, move));
    if (move.pivot && me.canSwitchSomewhere()) me.needSwitch = true;   // Teleport, Chilly Reception
}

// ---------------------------------------------------------------- turn flow

void Simulator::endOfTurn(State& s, Rng& rng) const {
    endStrongWeather(s);
    for (int side : {0, 1}) settleBerries(s, side);   // Unnerve may have fainted
    s.turnEnding = true;
    const int hpBefore[2] = {s.sides[0].mon().hp, s.sides[1].mon().hp};
    const std::array<bool, 2> standing = {s.sides[0].mon().alive(), s.sides[1].mon().alive()};
    for (Side& x : s.sides) x.remove(Vol::Micle);
    const int fast = (effectiveSpeed(s, 0) >= effectiveSpeed(s, 1)) != (s.trickRoom > 0) ? 0 : 1;
    for (int side : {0, 1}) if (!s.sides[side].mon().alive()) gasGone(s, side, rng);
    if (s.weatherTurns && --s.weatherTurns == 0) { s.weather = Weather::None; weatherChanged(s); }
    const Weather w = activeWeather(s);

    // These come for the place on the field, whoever stands there.
    bool futureLands[2], wishLands[2];
    for (int side : {0, 1}) {
        Side& x = s.sides[side];
        futureLands[side] = x.futureTurns && --x.futureTurns == 0;
        wishLands[side] = x.wishTurns && --x.wishTurns == 0;
    }

    // Showdown goes through the effects one by one, each time for the faster side first. That
    // order decides who is left when both are about to faint.
    bool over = false;
    auto each = [&](auto&& effect) {
        for (int side : {fast, 1 - fast}) {
            Side &me = s.sides[side], &foe = s.sides[1 - side];
            if (over || !me.mon().alive()) continue;
            effect(side, me, foe, me.mon(), abilityOf(s, side));
            if (!me.mon().alive() || !foe.mon().alive()) over = s.over();
        }
    };

    each([&](int side, Side& me, Side&, Mon& mon, Ability ab) {   // weather
        if (w == Weather::None) return;
        const bool underground = outOfReach(me) && (dex_.move(mon.moves[me.lastMove].id).hidesIn & 6);   // Dig or Dive
        if (w == Weather::Sand && !hasType(mon, me, Type::Rock) && !hasType(mon, me, Type::Ground) && !hasType(mon, me, Type::Steel) && ab != Ability::sandforce &&
            ab != Ability::sandrush && ab != Ability::sandveil && ab != Ability::magicguard && ab != Ability::overcoat && mon.item != Item::safetygoggles && !underground)
            hurt(s, side, mon.maxhp / 16, true);
        if (ab == Ability::raindish && isRainy(w)) heal(s, side, mon.maxhp / 16);
        if (ab == Ability::dryskin && isRainy(w)) heal(s, side, mon.maxhp / 8);
        if ((ab == Ability::dryskin || ab == Ability::solarpower) && isSunny(w)) hurt(s, side, mon.maxhp / 8, true);
        if (ab == Ability::icebody && w == Weather::Snow) heal(s, side, mon.maxhp / 16);
    });
    each([&](int side, Side& me, Side& foe, Mon& mon, Ability) {   // Future Sight lands on whoever is there now
        if (!futureLands[side] || me.futureSource < 0) return;
        State view = s;   // attack from the user's stats even if it has left
        view.sides[1 - side].active = me.futureSource;
        if (me.futureSource != foe.active || !foe.mon().alive()) {
            view.sides[1 - side].boosts = {};
            view.sides[1 - side].vols = 0;
            view.sides[1 - side].mon().item = Item::None;   // on the bench, item and ability do nothing
            view.sides[1 - side].mon().ability = Ability::None;
        }
        HitContext ctx;
        ctx.crit = rng.below(24) == 0;
        const DamageResult hit = calcDamage(dex_, view, 1 - side, dex_.move(dex_.moveIndex("futuresight")), ctx);
        const int damage = hit.at(85 + rng.below(16));
        if (hit.effectiveness == 0 || outOfReach(me)) return;
        if (mon.item == Item::airballoon) loseItem(s, side, Gone::Taken);
        if (me.has(Vol::Substitute)) {
            me.subHp = static_cast<int16_t>(me.subHp - damage);
            if (me.subHp <= 0) { me.subHp = 0; me.remove(Vol::Substitute); }
            return;
        }
        if (abilityOf(s, side) == Ability::disguise && !mon.abilityUsed) { mon.abilityUsed = true; hurt(s, side, mon.maxhp / 8, false); }
        else hurt(s, side, damage, false);
        if (hit.effectiveness > 0 && mon.timesHit < 6) mon.timesHit++;
        if (me.futureSource == foe.active) whenHit(s, 1 - side, dex_.move(dex_.moveIndex("futuresight")), Type::Psychic, damage, ctx.crit, rng);
    });
    each([&](int side, Side& me, Side&, Mon&, Ability) { if (wishLands[side]) heal(s, side, me.wishHp); });
    each([&](int side, Side& me, Side&, Mon& mon, Ability ab) {
        if (s.terrain == Terrain::Grassy && isGrounded(s, side) && !outOfReach(me)) heal(s, side, mon.maxhp / 16);
        if (ab == Ability::shedskin && mon.status != Status::None && rng.below(3) == 0) mon.status = Status::None;
        if (ab == Ability::hydration && isRainy(w)) mon.status = Status::None;
        if (mon.item == Item::leftovers || (mon.item == Item::blacksludge && hasType(mon, me, Type::Poison))) heal(s, side, mon.maxhp / 16);
        else if (mon.item == Item::blacksludge) hurt(s, side, mon.maxhp / 8, true);
    });
    if ((s.sides[0].vols | s.sides[1].vols) != 0)
        each([&](int side, Side& me, Side& foe, Mon& mon, Ability) {
            const int sip = mon.item == Item::bigroot ? shareOf(mon.maxhp / 16, kBigRoot) : mon.maxhp / 16;
            if (me.has(Vol::AquaRing)) heal(s, side, sip);
            if (me.has(Vol::Ingrain)) heal(s, side, sip);
            if (me.has(Vol::LeechSeed) && foe.mon().alive()) {
                const int drained = std::min<int>(mon.hp, std::max(1, mon.maxhp / 8));
                const int before = mon.hp;
                hurt(s, side, drained, true);
                if (mon.hp < before) heal(s, 1 - side, foe.mon().item == Item::bigroot ? shareOf(drained, kBigRoot) : drained);
            }
        });
    each([&](int side, Side&, Side&, Mon& mon, Ability ab) {
        if (mon.status != Status::Poison && mon.status != Status::Toxic) return;
        if (mon.status == Status::Toxic && mon.statusTurns < 15) mon.statusTurns++;
        if (ab == Ability::poisonheal) heal(s, side, mon.maxhp / 8);
        else hurt(s, side, mon.status == Status::Toxic ? std::max(1, mon.maxhp / 16) * mon.statusTurns : mon.maxhp / 8, true);
    });
    each([&](int side, Side&, Side&, Mon& mon, Ability ab) { if (mon.status == Status::Burn) hurt(s, side, ab == Ability::heatproof ? mon.maxhp / 32 : mon.maxhp / 16, true); });
    if ((s.sides[0].vols | s.sides[1].vols) != 0) {
        each([&](int side, Side& me, Side&, Mon& mon, Ability) { if (me.has(Vol::Curse)) hurt(s, side, mon.maxhp / 4, true); });
        each([&](int side, Side& me, Side& foe, Mon& mon, Ability) {
            if (me.has(Vol::PartialTrap)) {
                if (--me.trapTurns == 0 || !foe.mon().alive()) me.remove(Vol::PartialTrap);
                else hurt(s, side, mon.maxhp / (foe.mon().item == Item::bindingband ? 6 : 8), true);
            }
            if (me.has(Vol::SaltCure)) hurt(s, side, mon.maxhp / (dex_.rules().salt_cure_divisor / (hasType(mon, me, Type::Water) || hasType(mon, me, Type::Steel) ? 2 : 1)), true);
        });
        each([&](int side, Side& me, Side&, Mon& mon, Ability) {
            if (me.has(Vol::SyrupBomb)) { boost(s, side, Boosts{0, 0, 0, 0, -1, 0, 0}, true); if (--me.syrupTurns == 0) me.remove(Vol::SyrupBomb); }
            if (me.has(Vol::Taunt) && --me.tauntTurns == 0) me.remove(Vol::Taunt);
            if (me.has(Vol::Encore) && --me.encoreTurns == 0) { me.remove(Vol::Encore); me.encoreMove = -1; }
            if (me.has(Vol::Disable) && --me.disableTurns == 0) { me.remove(Vol::Disable); me.disabledMove = -1; }
            if (me.has(Vol::HealBlock) && --me.healBlockTurns == 0) me.remove(Vol::HealBlock);
            if (me.has(Vol::ThroatChop) && --me.throatChopTurns == 0) me.remove(Vol::ThroatChop);
            if (me.has(Vol::MagnetRise) && --me.magnetRiseTurns == 0) me.remove(Vol::MagnetRise);
            if (me.has(Vol::Yawn) && --me.yawnTurns == 0) { me.remove(Vol::Yawn); setStatus(s, side, Status::Sleep, side, rng); }
            if (me.has(Vol::Perish) && --me.perishTurns == 0) mon.hp = 0;
        });
    }
    if (s.terrainTurns && --s.terrainTurns == 0) clearTerrain(s);
    if (s.trickRoom) s.trickRoom--;
    if (s.gravity) s.gravity--;
    if (s.magicRoom && --s.magicRoom == 0) { settleItems(s); for (int i : {0, 1}) settleBerries(s, i); }
    each([&](int side, Side& me, Side& foe, Mon& mon, Ability ab) {
        if (ab == Ability::speedboost && me.turnsActive > 0) boost(s, side, Boosts{0, 0, 0, 0, 1, 0, 0}, false);
        if (abilityOf(s, 1 - side) == Ability::baddreams && foe.mon().alive() && (mon.status == Status::Sleep || ab == Ability::comatose)) hurt(s, side, mon.maxhp / 8, true);
        if (mon.item == Item::stickybarb) hurt(s, side, mon.maxhp / 8, true);
        if (mon.item == Item::toxicorb) setStatus(s, side, Status::Toxic, side, rng);
        if (mon.item == Item::flameorb) setStatus(s, side, Status::Burn, side, rng);
        if (ab == Ability::moody) {
            int stats[5], n = 0;
            Boosts by{};
            for (int i = 0; i < 5; i++) if (me.boosts[i] < 6) stats[n++] = i;
            const int up = n ? stats[rng.below(n)] : -1;
            if (up >= 0) by[up] = 2;
            n = 0;
            for (int i = 0; i < 5; i++) if (me.boosts[i] > -6 && i != up) stats[n++] = i;
            if (n) by[stats[rng.below(n)]] = -1;
            boost(s, side, by, false);
        }
        if (ab == Ability::harvest && mon.lastBerry && mon.heldItem() == Item::None && (isSunny(activeWeather(s)) || rng.chance(50))) {
            const Item berry = mon.lastItem;
            mon.lastItem = Item::None;
            mon.lastBerry = false;
            pickUp(s, side, berry, true);
        }
        if (ab == Ability::pickup && foe.usedItem && foe.mon().alive() && foe.mon().lastItem != Item::None && mon.heldItem() == Item::None) {
            const Item found = foe.mon().lastItem;
            const bool berry = foe.mon().lastBerry;
            foe.mon().lastItem = Item::None;
            foe.mon().lastBerry = false;
            pickUp(s, side, found, berry);
        }
        if (ab == Ability::cudchew && me.cudTurns && --me.cudTurns == 0) {
            const Item berry = me.cudBerry;
            me.cudBerry = Item::None;
            berryWorks(s, side, berry);
        }
    });
    each([&](int side, Side&, Side&, Mon& mon, Ability ab) {
        if (ab == Ability::hungerswitch && !mon.terastallized && dex_.species(mon.species).base == "morpeko") {
            mon.stage = !mon.stage;
            std::copy(mon.baseTypes, mon.baseTypes + 2, mon.types);
        }
        formeByHp(s, side);
    });
    each([&](int side, Side& me, Side&, Mon& mon, Ability ab) {
        if (mon.item == Item::micleberry && (mon.hp * 4 <= mon.maxhp || (ab == Ability::gluttony && mon.hp * 2 <= mon.maxhp)) && mayEat(s, side)) { loseItem(s, side); me.add(Vol::Micle); }
    });
    // Other berries wait until all of this is over.
    s.turnEnding = false;
    for (int side : {fast, 1 - fast}) {
        const uint8_t before = s.sides[side].cudTurns;
        settleBerries(s, side);
        if (!before && s.sides[side].cudTurns) s.sides[side].cudTurns = 1;
    }
    for (int side : {fast, 1 - fast}) exitBelowHalf(s, side, hpBefore[side]);
    ejectAfterDrop(s);
    soulHeart(s, standing);
    for (Side& x : s.sides) {
        for (uint8_t* t : {&x.reflect, &x.lightScreen, &x.auroraVeil, &x.tailwind, &x.safeguard, &x.mist})
            if (*t) --*t;
        for (Vol v : {Vol::Protect, Vol::SpikyShield, Vol::BanefulBunker, Vol::BurningBulwark, Vol::SilkTrap, Vol::KingsShield, Vol::Endure, Vol::Flinch, Vol::Roost}) x.remove(v);
        if (x.turnsActive < 200) x.turnsActive++;
        x.wasHitThisTurn = x.statRaised = x.usedItem = false;
        x.damageTaken = 0;
        x.damageTakenKind = Category::Status;
    }
    s.turnOpen = false;
}

void Simulator::askForReplacements(State& s) const {
    for (Side& x : s.sides)
        if (!x.mon().alive() && x.aliveCount() > 0) x.needSwitch = true;
}

void Simulator::step(State& s, Choice first, Choice second, Rng& rng) const {
    if (s.over()) return;
    settleItems(s);
    Choice choices[2] = {first, second};

    // --- Leads or replacements ---
    if (s.sides[0].needSwitch || s.sides[1].needSwitch || s.sides[0].active < 0 || s.sides[1].active < 0) {
        const bool leads = s.sides[0].active < 0;
        if (leads) {
            // Both leads must be on the field before their abilities trigger.
            for (int i = 0; i < 2; i++) s.sides[i].active = static_cast<int8_t>(choices[i].isSwitch() ? choices[i].slot() : 0);
            const int fast = effectiveSpeed(s, 0) >= effectiveSpeed(s, 1) ? 0 : 1;
            onEntry(s, fast, rng);
            onEntry(s, 1 - fast, rng);
            ejectAfterDrop(s);
        } else {
            const bool asked[2] = {s.sides[0].needSwitch, s.sides[1].needSwitch};
            for (Side& x : s.sides) x.needSwitch = false;
            const bool both = asked[0] && asked[1] && choices[0].isSwitch() && choices[1].isSwitch();
            if (both) {
                // Both are on the field before their abilities start.
                s.pendingSide = -1;
                for (int i = 0; i < 2; i++) placeOn(s, i, choices[i].slot());
                const int fast = (effectiveSpeed(s, 0) >= effectiveSpeed(s, 1)) != (s.trickRoom > 0) ? 0 : 1;
                for (int i : {fast, 1 - fast}) enterHazards(s, i, rng);
                for (int i : {fast, 1 - fast}) if (s.sides[i].mon().alive()) onEntry(s, i, rng);
                ejectAfterDrop(s);
            }
            for (int i = 0; i < 2 && !both; i++) {
                if (!asked[i] || !choices[i].isSwitch()) continue;
                if (s.pendingSide == i) s.pendingSide = -1;   // it left before its move, so the move is lost
                sendOut(s, i, choices[i].slot(), rng);
            }
        }
        if (switchDuringTurn(s)) return;   // Eject Pack: the newcomer lowered a stat
        if (s.pendingSide >= 0) {
            const int side = s.pendingSide;
            const Choice c = s.pending;
            s.pendingSide = -1;
            const std::array<bool, 2> standing = {s.sides[0].mon().alive(), s.sides[1].mon().alive()};
            act(s, side, c, true, rng);
            for (int i : {0, 1}) shakeOff(s, i);
            soulHeart(s, standing);
            if (switchDuringTurn(s)) return;   // it pivoted too
        }
        if (s.turnOpen && !s.over()) endOfTurn(s, rng);
        askForReplacements(s);
        if (!s.sides[0].needSwitch && !s.sides[1].needSwitch) for (Side& x : s.sides) x.movedThisTurn = false;
        return;
    }

    // --- A normal turn ---
    s.turnOpen = true;
    s.pendingSide = -1;
    for (Side& x : s.sides) x.movedThisTurn = x.wasHitThisTurn = false;
    auto speed = [&](int i) { const int v = effectiveSpeed(s, i); return s.trickRoom ? -v : v; };
    auto firstOf = [&](int a, int b) { return a != b ? (a > b ? 0 : 1) : rng.below(2); };
    const int shift[2] = {fractionalPriority(s, 0, choices[0], rng), fractionalPriority(s, 1, choices[1], rng)};
    int lead;
    if (choices[0].isSwitch() != choices[1].isSwitch()) {
        lead = choices[0].isSwitch() ? 0 : 1;
    } else {
        // Both players' gimmicks happen before either move, the faster side first.
        const int fast = firstOf(speed(0), speed(1));
        for (int i : {fast, 1 - fast})
            if (choices[i].gimmick()) useGimmick(s, i, rng);
        const int p0 = priorityOf(s, 0, choices[0]) * 3 + shift[0], p1 = priorityOf(s, 1, choices[1]) * 3 + shift[1];
        lead = p0 != p1 ? (p0 > p1 ? 0 : 1) : firstOf(speed(0), speed(1));
    }
    for (int k = 0; k < 2; k++) {
        const int side = k == 0 ? lead : 1 - lead;
        if (k == 0) { s.pendingSide = static_cast<int8_t>(1 - lead); s.pending = choices[1 - lead]; }
        else s.pendingSide = -1;
        // Focus Punch, Protect and similar are handled through priority; a mon that
        // was forced out after choosing loses its action (movedThisTurn is set).
        if (k == 1 && s.sides[side].movedThisTurn) break;
        if (choices[side].gimmick()) useGimmick(s, side, rng);   // still to do when the other side switched first
        const std::array<bool, 2> standing = {s.sides[0].mon().alive(), s.sides[1].mon().alive()};
        act(s, side, choices[side], k == 1, rng);
        for (int i : {0, 1}) shakeOff(s, i);
        soulHeart(s, standing);
        if (switchDuringTurn(s)) return;   // U-turn or Eject Button: ask for the replacement now
    }
    s.pendingSide = -1;
    if (!s.over()) endOfTurn(s, rng);
    askForReplacements(s);
    if (!s.sides[0].needSwitch && !s.sides[1].needSwitch) for (Side& x : s.sides) x.movedThisTurn = false;
}
