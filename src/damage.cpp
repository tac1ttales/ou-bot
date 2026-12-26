#include "damage.h"

#include <cmath>

// The games multiply by fractions of 4096 and round halves down.
static int applyMod(int value, int mod) { return static_cast<int>((static_cast<int64_t>(value) * mod + 2047) / 4096); }
static int chain(int a, int b) { return static_cast<int>((static_cast<int64_t>(a) * b + 2048) >> 12); }
constexpr int kX1_5 = 6144, kX1_3 = 5325, kX1_2 = 4915, kX0_5 = 2048, kX0_75 = 3072, kX1_33 = 5461, kX2 = 8192;

Ability silencedAbilityOf(const State& s, int side) {
    const Side& me = s.sides[side];
    if (me.active < 0) return Ability::None;
    const Side& foe = s.sides[1 - side];
    bool gas = (me.mon().ability == Ability::neutralizinggas && !me.has(Vol::GastroAcid)) ||
               (foe.active >= 0 && foe.mon().alive() && foe.mon().ability == Ability::neutralizinggas && !foe.has(Vol::GastroAcid));
    const Ability own = me.mon().ability;
    if (me.has(Vol::GastroAcid)) return Ability::None;
    return !gas || me.mon().item == Item::abilityshield || cannotBeSuppressed(own) ? own : Ability::None;
}

bool cannotBeSuppressed(Ability a) {
    switch (a) {
        case Ability::asoneglastrier: case Ability::asonespectrier: case Ability::battlebond: case Ability::comatose: case Ability::disguise: case Ability::gulpmissile:
        case Ability::iceface: case Ability::multitype: case Ability::powerconstruct: case Ability::rkssystem: case Ability::schooling: case Ability::shieldsdown:
        case Ability::stancechange: case Ability::terashift: case Ability::zenmode: case Ability::zerotohero: return true;
        default: return false;
    }
}

bool mayEat(const State& s, int side) {
    const Side& foe = s.sides[1 - side];
    if (foe.active < 0 || !foe.mon().alive()) return true;
    const Ability theirs = abilityOf(s, 1 - side);
    return theirs != Ability::unnerve && theirs != Ability::asoneglastrier && theirs != Ability::asonespectrier;
}

bool isMoveLocked(const State& s, int side) {
    const Item item = s.sides[side].mon().item;
    return item == Item::choiceband || item == Item::choicescarf || item == Item::choicespecs || abilityOf(s, side) == Ability::gorillatactics;
}

bool breakable(Ability a) {
    switch (a) {
        case Ability::aromaveil: case Ability::armortail: case Ability::battlearmor: case Ability::bigpecks: case Ability::bulletproof: case Ability::clearbody:
        case Ability::contrary: case Ability::dazzling: case Ability::disguise: case Ability::dryskin: case Ability::eartheater: case Ability::eelevate:
        case Ability::filter: case Ability::flashfire: case Ability::fluffy: case Ability::furcoat: case Ability::goodasgold:
        case Ability::guarddog: case Ability::heatproof: case Ability::hypercutter: case Ability::iceface: case Ability::icescales:
        case Ability::immunity: case Ability::innerfocus: case Ability::insomnia: case Ability::keeneye: case Ability::levitate:
        case Ability::lightningrod: case Ability::limber: case Ability::magicbounce: case Ability::marvelscale: case Ability::mindseye:
        case Ability::mirrorarmor: case Ability::motordrive: case Ability::multiscale: case Ability::oblivious: case Ability::overcoat:
        case Ability::owntempo: case Ability::pastelveil: case Ability::punkrock: case Ability::purifyingsalt: case Ability::queenlymajesty:
        case Ability::sapsipper: case Ability::shellarmor: case Ability::shielddust: case Ability::simple: case Ability::solidrock:
        case Ability::soundproof: case Ability::stickyhold: case Ability::stormdrain: case Ability::sturdy: case Ability::suctioncups:
        case Ability::sweetveil: case Ability::terashell: case Ability::thermalexchange: case Ability::thickfat:
        case Ability::unaware: case Ability::vitalspirit: case Ability::voltabsorb: case Ability::waterabsorb:
        case Ability::waterbubble: case Ability::waterveil: case Ability::wellbakedbody: case Ability::whitesmoke: case Ability::windrider:
        case Ability::wonderguard: case Ability::aurabreak: case Ability::damp: case Ability::flowergift: case Ability::flowerveil: case Ability::grasspelt:
        case Ability::heavymetal: case Ability::illuminate: case Ability::leafguard: case Ability::lightmetal: case Ability::magmaarmor: case Ability::sandveil:
        case Ability::snowcloak: case Ability::tangledfeet: case Ability::telepathy: case Ability::wonderskin: case Ability::auraguard:
            return true;
        default: return false;
    }
}

bool breaksAbilities(const State& s, int attacker, const MoveData& move) {
    const Ability mine = abilityOf(s, attacker);
    return move.ignoreAbility || mine == Ability::moldbreaker || mine == Ability::teravolt || mine == Ability::turboblaze ||
           (mine == Ability::myceliummight && move.category == Category::Status);
}

Ability targetAbility(const State& s, int attacker, const MoveData& move) {
    const Ability theirs = abilityOf(s, 1 - attacker);
    return breaksAbilities(s, attacker, move) && breakable(theirs) && s.sides[1 - attacker].mon().item != Item::abilityshield ? Ability::None : theirs;
}

bool hasType(const Mon& mon, const Side& side, Type t) {
    if (mon.terastallized && mon.teraType != Type::Stellar) return mon.teraType == t;
    if (side.has(Vol::Roost)) {
        const std::array<Type, 2> now = typesNow(mon, side);
        return now[0] == t || now[1] == t;
    }
    return mon.types[0] == t || mon.types[1] == t;
}

std::array<Type, 2> typesNow(const Mon& mon, const Side& side) {
    if (mon.terastallized && mon.teraType != Type::Stellar) return {mon.teraType, Type::None};
    std::array<Type, 2> now = {mon.types[0], mon.types[1]};
    if (side.has(Vol::Roost) && (now[0] == Type::Flying || now[1] == Type::Flying)) {
        for (Type& t : now) if (t == Type::Flying) t = Type::None;
        if (now[0] == Type::None && now[1] == Type::None) now[0] = Type::Normal;   // a pure Flying type, such as Tornadus
    }
    return now;
}

void settleItems(State& s) {
    for (int side = 0; side < 2; side++) {
        Side& me = s.sides[side];
        if (me.active < 0) continue;
        Mon& mon = me.mon();
        const bool clumsy = mon.ability == Ability::klutz && abilityOf(s, side) == Ability::klutz;
        const bool sleeps = s.magicRoom > 0 || (clumsy && mon.heldItem() != Item::powerweight && mon.heldItem() != Item::abilityshield);
        if (sleeps && mon.item != Item::None) { mon.sleepingItem = mon.item; mon.item = Item::None; }
        if (!sleeps && mon.sleepingItem != Item::None) { if (mon.item == Item::None) mon.item = mon.sleepingItem; mon.sleepingItem = Item::None; }
    }
}

static bool groundedWith(const State& s, int side, Ability ability) {
    const Side& me = s.sides[side];
    const Mon& mon = me.mon();
    if (s.gravity || mon.item == Item::ironball || me.has(Vol::SmackDown) || me.has(Vol::Ingrain)) return true;
    if (hasType(mon, me, Type::Flying) || me.has(Vol::MagnetRise)) return false;
    if (mon.item == Item::airballoon) return false;
    return ability != Ability::levitate && ability != Ability::eelevate;
}
bool isGrounded(const State& s, int side) { return groundedWith(s, side, abilityOf(s, side)); }

Weather activeWeather(const State& s) {
    if (s.weather == Weather::None) return Weather::None;
    for (int i = 0; i < 2; i++) {
        Ability a = abilityOf(s, i);
        if (s.sides[i].active >= 0 && s.sides[i].mon().alive() && (a == Ability::cloudnine || a == Ability::airlock)) return Weather::None;
    }
    return s.weather;
}
Weather weatherForMoves(const State& s, int side) {
    return abilityOf(s, side) == Ability::megasol ? Weather::Sun : activeWeather(s);
}
static bool sunny(Weather w) { return w == Weather::Sun || w == Weather::HarshSun; }
static bool rainy(Weather w) { return w == Weather::Rain || w == Weather::HeavyRain; }

int boostedStat(int value, int stage) {
    return stage >= 0 ? value * (2 + stage) / 2 : value * 2 / (2 - stage);
}

int effectiveSpeed(const State& s, int side) {
    const Side& me = s.sides[side];
    const Mon& mon = me.mon();
    Ability ab = abilityOf(s, side);
    Weather w = activeWeather(s);
    int speed = boostedStat(mon.stats[SPE], me.boosts[SPE]);
    int mod = 4096;
    if ((ab == Ability::chlorophyll && sunny(w)) || (ab == Ability::swiftswim && rainy(w)) || (ab == Ability::sandrush && w == Weather::Sand) ||
        (ab == Ability::slushrush && w == Weather::Snow) || (ab == Ability::surgesurfer && s.terrain == Terrain::Electric) ||
        (ab == Ability::unburden && me.has(Vol::Unburden) && mon.heldItem() == Item::None))
        mod = chain(mod, kX2);
    if (ab == Ability::quickfeet && mon.status != Status::None) mod = chain(mod, kX1_5);
    if (ab == Ability::slowstart && me.turnsActive < 5) mod = chain(mod, kX0_5);
    if (me.has(Vol::Paradox) && me.paradoxStat == SPE) mod = chain(mod, kX1_5);
    if (mon.item == Item::choicescarf) mod = chain(mod, kX1_5);
    if (mon.item == Item::ironball || mon.item == Item::powerweight) mod = chain(mod, kX0_5);
    if (me.tailwind) mod = chain(mod, kX2);
    speed = applyMod(speed, mod);
    if (mon.status == Status::Paralysis && ab != Ability::quickfeet) speed /= 2;
    return std::max(speed, 1);
}

bool makesContact(const State& s, int attacker, const MoveData& move) {
    const Mon& mon = s.sides[attacker].mon();
    if (!move.has(F_CONTACT)) return false;
    if (mon.item == Item::punchingglove && move.has(F_PUNCH)) return false;
    return abilityOf(s, attacker) != Ability::longreach;
}

bool canLoseItem(const Mon& mon) { return mon.heldItem() != Item::None && !mon.itemLocked; }

// A few moves choose their type themselves, whatever Normalize says.
static bool normalizes(const MoveData& move) {
    return move.special != Special::revelationdance && move.special != Special::terrainpulse && move.special != Special::weatherball && move.id != "judgment" && move.id != "multiattack" &&
           move.id != "technoblast" && !move.id.starts_with("hiddenpower");
}

Type moveType(const Dex&, const State& s, int attacker, const MoveData& move) {
    const Mon& mon = s.sides[attacker].mon();
    Ability ab = abilityOf(s, attacker);
    switch (move.special) {
        case Special::terablast: if (mon.terastallized) return mon.teraType; break;
        case Special::struggle: return Type::None;
        case Special::aurawheel: if (mon.stage) return Type::Dark; break;
        case Special::terrainpulse:
            if (!isGrounded(s, attacker)) break;
            if (s.terrain == Terrain::Electric) return Type::Electric;
            if (s.terrain == Terrain::Grassy) return Type::Grass;
            if (s.terrain == Terrain::Misty) return Type::Fairy;
            if (s.terrain == Terrain::Psychic) return Type::Psychic;
            break;
        case Special::revelationdance: return mon.terastallized && mon.teraType != Type::Stellar ? mon.teraType : mon.types[0];
        case Special::ivycudgel:
            if (mon.item == Item::wellspringmask) return Type::Water;
            if (mon.item == Item::hearthflamemask) return Type::Fire;
            if (mon.item == Item::cornerstonemask) return Type::Rock;
            return Type::Grass;
        case Special::ragingbull: return mon.types[1] == Type::None ? (mon.types[0] == Type::Normal ? Type::Normal : Type::Fighting) : mon.types[1];
        case Special::weatherball: {
            Weather w = weatherForMoves(s, attacker);
            if (sunny(w)) return Type::Fire;
            if (rainy(w)) return Type::Water;
            if (w == Weather::Sand) return Type::Rock;
            if (w == Weather::Snow) return Type::Ice;
            return Type::Normal;
        }
        default: break;
    }
    if (ab == Ability::normalize && normalizes(move)) return Type::Normal;
    if (ab == Ability::liquidvoice && move.has(F_SOUND)) return Type::Water;
    if (move.type == Type::Normal && move.damaging()) {
        if (ab == Ability::pixilate) return Type::Fairy;
        if (ab == Ability::aerilate) return Type::Flying;
        if (ab == Ability::refrigerate) return Type::Ice;
        if (ab == Ability::galvanize) return Type::Electric;
        if (ab == Ability::dragonize) return Type::Dragon;
    }
    return move.type;
}

static Type itemBoostType(Item item) {
    switch (item) {
        case Item::silkscarf: return Type::Normal;
        case Item::charcoal: return Type::Fire;
        case Item::mysticwater: return Type::Water;
        case Item::magnet: return Type::Electric;
        case Item::miracleseed: return Type::Grass;
        case Item::nevermeltice: return Type::Ice;
        case Item::blackbelt: return Type::Fighting;
        case Item::poisonbarb: return Type::Poison;
        case Item::softsand: return Type::Ground;
        case Item::sharpbeak: return Type::Flying;
        case Item::twistedspoon: return Type::Psychic;
        case Item::silverpowder: return Type::Bug;
        case Item::hardstone: return Type::Rock;
        case Item::spelltag: return Type::Ghost;
        case Item::dragonfang: return Type::Dragon;
        case Item::blackglasses: return Type::Dark;
        case Item::metalcoat: return Type::Steel;
        case Item::fairyfeather: return Type::Fairy;
        default: return Type::None;
    }
}
Type resistBerryType(Item item) {
    switch (item) {
        case Item::chilanberry: return Type::Normal;
        case Item::occaberry: return Type::Fire;
        case Item::passhoberry: return Type::Water;
        case Item::wacanberry: return Type::Electric;
        case Item::rindoberry: return Type::Grass;
        case Item::yacheberry: return Type::Ice;
        case Item::chopleberry: return Type::Fighting;
        case Item::kebiaberry: return Type::Poison;
        case Item::shucaberry: return Type::Ground;
        case Item::cobaberry: return Type::Flying;
        case Item::payapaberry: return Type::Psychic;
        case Item::tangaberry: return Type::Bug;
        case Item::chartiberry: return Type::Rock;
        case Item::kasibberry: return Type::Ghost;
        case Item::habanberry: return Type::Dragon;
        case Item::colburberry: return Type::Dark;
        case Item::babiriberry: return Type::Steel;
        case Item::roseliberry: return Type::Fairy;
        default: return Type::None;
    }
}

int weightOf(const Mon& m, Ability ability) {
    const int own = ability == Ability::heavymetal ? m.weight * 2 : ability == Ability::lightmetal ? m.weight / 2 : m.weight;
    return m.item == Item::floatstone ? own / 2 : own;
}
static bool lowHp(const Mon& m) { return m.hp * 3 <= m.maxhp; }

static int basePower(const Dex& dex, const State& s, int attacker, const MoveData& move, const HitContext& ctx) {
    const Side& me = s.sides[attacker];
    const Side& foe = s.sides[1 - attacker];
    const Mon& mon = me.mon();
    const Mon& target = foe.mon();
    switch (move.special) {
        case Special::acrobatics: return mon.heldItem() == Item::None ? 110 : 55;
        case Special::avalanche: return me.wasHitThisTurn && foe.movedThisTurn && foe.turnsActive ? 120 : 60;   // not when the one that hit has left
        case Special::boltbeak: case Special::fishiousrend: return foe.movedThisTurn && foe.turnsActive ? move.bp : move.bp * 2;   // a newcomer has not moved
        case Special::payback: return foe.movedThisTurn && foe.turnsActive ? 100 : 50;
        case Special::assurance: return foe.wasHitThisTurn ? 120 : 60;
        case Special::electroball: {
            int ratio = effectiveSpeed(s, attacker) / effectiveSpeed(s, 1 - attacker);
            return ratio >= 4 ? 150 : ratio == 3 ? 120 : ratio == 2 ? 80 : ratio == 1 ? 60 : 40;
        }
        case Special::gyroball: return std::min(150, 25 * effectiveSpeed(s, 1 - attacker) / effectiveSpeed(s, attacker) + 1);
        case Special::eruption: case Special::waterspout: case Special::dragonenergy: return std::max(1, 150 * mon.hp / mon.maxhp);
        case Special::flail: case Special::reversal: {
            int p = 48 * mon.hp / mon.maxhp;
            return p <= 1 ? 200 : p <= 4 ? 150 : p <= 9 ? 100 : p <= 16 ? 80 : p <= 32 ? 40 : 20;
        }
        case Special::hardpress: return std::max(1, 100 * target.hp / target.maxhp);
        case Special::crushgrip: return std::max(1, 120 * target.hp / target.maxhp);
        case Special::grassknot: case Special::lowkick: {
            int w = weightOf(target, targetAbility(s, attacker, move));
            return w >= 2000 ? 120 : w >= 1000 ? 100 : w >= 500 ? 80 : w >= 250 ? 60 : w >= 100 ? 40 : 20;
        }
        case Special::heavyslam: case Special::heatcrash: {
            int ratio = weightOf(mon, abilityOf(s, attacker)) / std::max(1, weightOf(target, targetAbility(s, attacker, move)));
            return ratio >= 5 ? 120 : ratio == 4 ? 100 : ratio == 3 ? 80 : ratio == 2 ? 60 : 40;
        }
        case Special::hex: case Special::infernalparade: return target.status != Status::None || target.ability == Ability::comatose ? move.bp * 2 : move.bp;
        case Special::wakeupslap: return target.status == Status::Sleep || target.ability == Ability::comatose ? move.bp * 2 : move.bp;
        case Special::smellingsalts: return target.status == Status::Paralysis ? move.bp * 2 : move.bp;
        case Special::lastrespects: return std::min(5050, 50 + 50 * me.faintedCount());
        case Special::ragefist: return std::min(350, 50 + 50 * mon.timesHit);
        case Special::storedpower: case Special::powertrip: {
            int n = 0;
            for (int b : me.boosts) n += std::max(b, 0);
            return 20 + 20 * n;
        }
        case Special::temperflare: case Special::stompingtantrum: return me.lastMoveFailed ? move.bp * 2 : move.bp;
        case Special::tripleaxel: return 20 * ctx.hit;
        case Special::beatup: {   // each hit has the strength of the next healthy team member
            int hit = 0;
            for (int i = -1; i < 6; i++) {
                const int slot = i < 0 ? me.active : i;
                if ((i >= 0 && slot == me.active) || (i >= 0 && (!me.mons[i].alive() || me.mons[i].status != Status::None))) continue;
                if (++hit == ctx.hit) return 5 + dex.species(me.mons[slot].species).stats[1] / 10;
            }
            return 0;
        }
        case Special::fling: { const ItemData* item = dex.item(itemId(mon.item)); return item ? item->fling : 30; }
        case Special::ficklebeam: return ctx.allOut ? move.bp * 2 : move.bp;
        case Special::weatherball: return weatherForMoves(s, attacker) == Weather::None || weatherForMoves(s, attacker) == Weather::StrongWinds ? 50 : 100;
        case Special::terrainpulse: return s.terrain != Terrain::None && isGrounded(s, attacker) ? 100 : 50;
        case Special::risingvoltage: return s.terrain == Terrain::Electric && isGrounded(s, 1 - attacker) ? 140 : 70;
        case Special::terablast: return mon.terastallized && mon.teraType == Type::Stellar ? 100 : 80;
        default: break;
    }
    return move.bp;
}

int DamageResult::at(int roll) const {
    if (fixed >= 0) return fixed;
    if (effectiveness == 0) return 0;
    int d = base * roll / 100;
    if (stab != 4096) d = applyMod(d, stab);
    d = static_cast<int>(std::floor(d * effectiveness));
    if (burned) d /= 2;
    d = applyMod(d, finalMod);
    if (protectMod != 4096) d = applyMod(d, protectMod);
    return std::max(d, 1);
}

DamageResult calcDamage(const Dex& dex, const State& s, int attacker, const MoveData& move, const HitContext& ctx) {
    const Side& me = s.sides[attacker];
    const Side& foe = s.sides[1 - attacker];
    const Mon& mon = me.mon();
    const Mon& target = foe.mon();
    const Ability ab = abilityOf(s, attacker);
    const Ability def = targetAbility(s, attacker, move);
    const Weather weather = weatherForMoves(s, attacker);
    const Weather targetWeather = target.item == Item::utilityumbrella ? Weather::None : weather;
    const bool targetGrounded = groundedWith(s, 1 - attacker, def);

    DamageResult r;
    r.type = moveType(dex, s, attacker, move);
    r.contact = makesContact(s, attacker, move);
    r.category = move.category;
    const Type type = r.type;

    // Tera Blast, Photon Geyser and similar use whichever attack is higher.
    const bool stellarForm = move.special == Special::terastarstorm && mon.terastallized && mon.teraType == Type::Stellar;
    if ((move.special == Special::terablast && mon.terastallized) || move.special == Special::photongeyser || stellarForm) {
        if (boostedStat(mon.stats[ATK], me.boosts[ATK]) > boostedStat(mon.stats[SPA], me.boosts[SPA])) r.category = Category::Physical;
    }
    // Shell Side Arm turns physical (and makes contact) when that would hurt more.
    if (move.special == Special::shellsidearm) {
        const double asPhysical = double(boostedStat(mon.stats[ATK], me.boosts[ATK])) / boostedStat(target.stats[DEF], foe.boosts[DEF]);
        const double asSpecial = double(boostedStat(mon.stats[SPA], me.boosts[SPA])) / boostedStat(target.stats[SPD], foe.boosts[SPD]);
        if (asPhysical > asSpecial) { r.category = Category::Physical; r.contact = true; }
    }
    const bool physical = r.category == Category::Physical;

    // --- Type effectiveness ---
    double eff = 1;
    const bool stellarHit = type == Type::Stellar;
    if (stellarHit) {
        eff = target.terastallized ? 2 : 1;
    } else {
        for (Type t : typesNow(target, foe)) {
            if (t == Type::None) continue;
            double e = dex.effectiveness(type, t);
            if (e == 0 && t == Type::Ghost && (ab == Ability::scrappy || ab == Ability::mindseye)) e = 1;
            if (e == 0 && t == Type::Flying && type == Type::Ground && targetGrounded) e = 1;
            if (e == 0 && target.item == Item::ringtarget) e = 1;
            if (move.special == Special::freezedry && t == Type::Water) e = 2;
            if (move.special == Special::flyingpress) e *= dex.effectiveness(Type::Flying, t);      // Fighting and Flying at once
            if (weather == Weather::StrongWinds && t == Type::Flying && e > 1) e = 1;
            eff *= e;
        }
        // Iron Ball alone makes a Flying type take normal damage from the ground, whatever its other type is.
        if (type == Type::Ground && target.item == Item::ironball && hasType(target, foe, Type::Flying) && !s.gravity && !foe.has(Vol::Ingrain) && !foe.has(Vol::SmackDown)) eff = 1;
        if (foe.has(Vol::TarShot) && type == Type::Fire) eff *= 2;
    }
    if (def == Ability::terashell && target.hp == target.maxhp && eff >= 1) eff = 0.5;
    // Ability and item immunities
    const bool ringed = target.item == Item::ringtarget && def != Ability::levitate && def != Ability::eelevate && !foe.has(Vol::MagnetRise);
    if (type == Type::Ground && !targetGrounded && !ringed && !(move.id == "thousandarrows")) eff = 0;
    if ((type == Type::Water && (def == Ability::waterabsorb || def == Ability::stormdrain || def == Ability::dryskin)) ||
        (type == Type::Electric && (def == Ability::voltabsorb || def == Ability::lightningrod || def == Ability::motordrive)) ||
        (type == Type::Fire && (def == Ability::flashfire || def == Ability::wellbakedbody)) ||
        (type == Type::Grass && def == Ability::sapsipper) || (type == Type::Ground && def == Ability::eartheater) ||
        (move.has(F_SOUND) && def == Ability::soundproof) || (move.has(F_BULLET) && def == Ability::bulletproof) ||
        (move.has(F_WIND) && def == Ability::windrider) || (def == Ability::wonderguard && eff <= 1 && type != Type::None))
        eff = 0;
    if ((weather == Weather::HeavyRain && type == Type::Fire) || (weather == Weather::HarshSun && type == Type::Water)) eff = 0;
    r.effectiveness = eff;
    if (eff == 0) { r.fixed = 0; return r; }

    // --- Fixed damage ---
    switch (move.special) {
        case Special::superfang: case Special::naturesmadness: case Special::ruination: r.fixed = std::max(1, target.hp / 2); return r;
        case Special::fissure: case Special::guillotine: case Special::horndrill: case Special::sheercold:   // one hit, one knockout
            r.fixed = def == Ability::sturdy || (move.type == Type::Ice && hasType(target, foe, Type::Ice)) ? 0 : target.maxhp;
            return r;
        case Special::endeavor: r.fixed = std::max(0, target.hp - mon.hp); return r;
        case Special::finalgambit: r.fixed = mon.hp; return r;
        case Special::counter: r.fixed = me.damageTakenKind == Category::Physical ? me.damageTaken * 2 : 0; return r;
        case Special::mirrorcoat: r.fixed = me.damageTakenKind == Category::Special ? me.damageTaken * 2 : 0; return r;
        default: break;
    }
    if (move.id == "metalburst" || move.id == "comeuppance") { r.fixed = me.damageTaken * 3 / 2; return r; }
    if (move.levelDamage) { r.fixed = dex.rules().level; return r; }

    // --- Base power ---
    int bp = basePower(dex, s, attacker, move, ctx);
    if (bp == 0) { r.fixed = 0; return r; }
    int bpMod = 4096;
    const bool ate = move.type == Type::Normal && type != Type::Normal && move.special != Special::weatherball && move.special != Special::terrainpulse && !(move.special == Special::terablast && mon.terastallized) &&
                     (ab == Ability::pixilate || ab == Ability::aerilate || ab == Ability::refrigerate || ab == Ability::galvanize || ab == Ability::dragonize);
    if (ate || (ab == Ability::normalize && type == Type::Normal && normalizes(move))) bpMod = chain(bpMod, kX1_2);
    const bool sheer = ab == Ability::sheerforce && (!move.secondaries.empty() || move.sheerForce);
    if ((move.special == Special::facade && (mon.status == Status::Burn || mon.status == Status::Paralysis || mon.status == Status::Poison || mon.status == Status::Toxic)) ||
        (move.special == Special::brine && target.hp * 2 <= target.maxhp) ||
        ((move.special == Special::venoshock || move.special == Special::barbbarrage) && (target.status == Status::Poison || target.status == Status::Toxic)))
        bpMod = chain(bpMod, kX2);
    if (move.special == Special::knockoff && canLoseItem(target)) bpMod = chain(bpMod, kX1_5);
    if (move.special == Special::expandingforce && s.terrain == Terrain::Psychic && isGrounded(s, attacker)) bpMod = chain(bpMod, kX1_5);
    if (move.id == "mistyexplosion" && s.terrain == Terrain::Misty && isGrounded(s, attacker)) bpMod = chain(bpMod, kX1_5);
    if (move.special == Special::psyblade && s.terrain == Terrain::Electric) bpMod = chain(bpMod, kX1_5);
    if ((move.special == Special::solarbeam || move.special == Special::solarblade) && (rainy(weather) || weather == Weather::Sand || weather == Weather::Snow))
        bpMod = chain(bpMod, kX0_5);
    if (me.has(Vol::Charge) && type == Type::Electric) bpMod = chain(bpMod, kX2);
    if (ab == Ability::technician && applyMod(bp, bpMod) <= 60) bpMod = chain(bpMod, kX1_5);
    if ((ab == Ability::toughclaws && r.contact) || sheer || (ab == Ability::sandforce && weather == Weather::Sand && (type == Type::Rock || type == Type::Ground || type == Type::Steel)) ||
        (ab == Ability::punkrock && move.has(F_SOUND)) || (ab == Ability::analytic && ctx.attackerMovesLast))
        bpMod = chain(bpMod, kX1_3);
    if ((ab == Ability::ironfist && move.has(F_PUNCH)) || (ab == Ability::reckless && (move.recoil > 0 || move.crash))) bpMod = chain(bpMod, kX1_2);
    if ((ab == Ability::strongjaw && move.has(F_BITE)) || (ab == Ability::sharpness && move.has(F_SLICING)) || (ab == Ability::megalauncher && move.has(F_PULSE)) ||
        (ab == Ability::steelyspirit && type == Type::Steel))
        bpMod = chain(bpMod, kX1_5);
    if (ab == Ability::toxicboost && physical && (mon.status == Status::Poison || mon.status == Status::Toxic)) bpMod = chain(bpMod, dex.rules().toxic_boost);
    if (ab == Ability::flareboost && !physical && mon.status == Status::Burn) bpMod = chain(bpMod, kX1_5);
    if (ab == Ability::rivalry && (mon.gender == 1 || mon.gender == 2) && (target.gender == 1 || target.gender == 2)) bpMod = chain(bpMod, mon.gender == target.gender ? 5120 : kX0_75);
    if (type == Type::Fairy || type == Type::Dark) {
        const Ability aura = type == Type::Fairy ? Ability::fairyaura : Ability::darkaura, foes = abilityOf(s, 1 - attacker);
        if (ab == aura || foes == aura) bpMod = chain(bpMod, ab == Ability::aurabreak || def == Ability::aurabreak ? kX0_75 : 5448);
    }
    if (ab == Ability::supremeoverlord && me.fallen) {
        static constexpr int kOverlord[6] = {4096, 4506, 4915, 5325, 5734, 6144};
        bpMod = chain(bpMod, kOverlord[std::min<int>(me.fallen, 5)]);
    }
    if (def == Ability::dryskin && type == Type::Fire) bpMod = chain(bpMod, 5120);
    if (itemBoostType(mon.item) == type && type != Type::None) bpMod = chain(bpMod, kX1_2);
    if (mon.item == Item::wellspringmask || mon.item == Item::hearthflamemask || mon.item == Item::cornerstonemask) bpMod = chain(bpMod, kX1_2);
    if (mon.item == Item::souldew && (type == Type::Psychic || type == Type::Dragon)) bpMod = chain(bpMod, kX1_2);
    if ((mon.item == Item::muscleband && physical) || (mon.item == Item::wiseglasses && !physical)) bpMod = chain(bpMod, 4505);
    if (mon.item == Item::punchingglove && move.has(F_PUNCH)) bpMod = chain(bpMod, 4506);
    if (mon.item == Item::normalgem && type == Type::Normal) bpMod = chain(bpMod, kX1_3);
    const bool attackerGrounded = isGrounded(s, attacker);
    if (attackerGrounded && ((s.terrain == Terrain::Electric && type == Type::Electric) || (s.terrain == Terrain::Grassy && type == Type::Grass) ||
                             (s.terrain == Terrain::Psychic && type == Type::Psychic)))
        bpMod = chain(bpMod, kX1_3);
    if (targetGrounded && s.terrain == Terrain::Misty && type == Type::Dragon) bpMod = chain(bpMod, kX0_5);
    if (targetGrounded && s.terrain == Terrain::Grassy && (move.id == "earthquake" || move.id == "bulldoze" || move.id == "magnitude")) bpMod = chain(bpMod, kX0_5);
    bp = std::max(1, applyMod(bp, bpMod));
    // A Terastallized Pokemon's own-type moves have at least 60 power.
    // With Tera Stellar that goes for every type, once.
    const bool stellarBoost = mon.terastallized && mon.teraType == Type::Stellar && !(mon.stellarUsed >> static_cast<int>(type) & 1);
    if ((stellarBoost || (mon.terastallized && type == mon.teraType && type != Type::Stellar)) && bp < 60 && move.priority <= 0 && move.bp > 0 && move.maxHits == 1 &&
        move.special != Special::eruption && move.special != Special::waterspout && move.special != Special::dragonenergy)
        bp = 60;

    // --- Attack ---
    const Mon& atkMon = move.foulPlay ? target : mon;
    const Boosts& atkBoosts = move.foulPlay ? foe.boosts : me.boosts;
    const int atkStat = move.bodyPress ? DEF : physical ? ATK : SPA;
    int atkStage = def == Ability::unaware ? 0 : atkBoosts[atkStat];
    if (ctx.crit) atkStage = std::max(atkStage, 0);
    int attack = boostedStat(atkMon.stats[atkStat], atkStage);
    if (ab == Ability::hustle && physical) attack = applyMod(attack, kX1_5);
    int atkMod = 4096;
    if ((ab == Ability::hugepower || ab == Ability::purepower) && physical) atkMod = chain(atkMod, kX2);
    if ((ab == Ability::guts && mon.status != Status::None && physical) || (ab == Ability::solarpower && sunny(weather) && !physical) ||
        (lowHp(mon) && ((ab == Ability::overgrow && type == Type::Grass) || (ab == Ability::blaze && type == Type::Fire) || (ab == Ability::torrent && type == Type::Water) || (ab == Ability::swarm && type == Type::Bug))) ||
        (me.has(Vol::FlashFire) && ab == Ability::flashfire && type == Type::Fire) || (ab == Ability::steelworker && type == Type::Steel) || (ab == Ability::firemane && type == Type::Fire) ||
        (ab == Ability::dragonsmaw && type == Type::Dragon) || (ab == Ability::rockypayload && type == Type::Rock) || (ab == Ability::gorillatactics && physical) ||
        (ab == Ability::flowergift && physical && sunny(weather) && dex.species(mon.species).base == "cherrim"))
        atkMod = chain(atkMod, kX1_5);
    if (ab == Ability::stakeout && !foe.turnsActive) atkMod = chain(atkMod, kX2);
    if (ab == Ability::transistor && type == Type::Electric) atkMod = chain(atkMod, kX1_3);
    if (ab == Ability::waterbubble && type == Type::Water) atkMod = chain(atkMod, kX2);
    if ((ab == Ability::defeatist && mon.hp * 2 <= mon.maxhp) || (ab == Ability::slowstart && physical && me.turnsActive < 5)) atkMod = chain(atkMod, kX0_5);
    if (ab == Ability::orichalcumpulse && sunny(weather) && physical) atkMod = chain(atkMod, kX1_33);
    if (ab == Ability::hadronengine && s.terrain == Terrain::Electric && !physical) atkMod = chain(atkMod, kX1_33);
    if (me.has(Vol::Paradox) && me.paradoxStat == (physical ? ATK : SPA)) atkMod = chain(atkMod, kX1_3);
    if ((def == Ability::thickfat && (type == Type::Fire || type == Type::Ice)) || (def == Ability::waterbubble && type == Type::Fire) ||
        (def == Ability::purifyingsalt && type == Type::Ghost) || (def == Ability::heatproof && type == Type::Fire))
        atkMod = chain(atkMod, kX0_5);
    if ((def == Ability::tabletsofruin && ab != Ability::tabletsofruin && physical) || (def == Ability::vesselofruin && ab != Ability::vesselofruin && !physical))
        atkMod = chain(atkMod, kX0_75);
    if ((mon.item == Item::choiceband && physical) || (mon.item == Item::choicespecs && !physical)) atkMod = chain(atkMod, kX1_5);
    if (mon.item == Item::lightball && dex.species(mon.species).base == "pikachu") atkMod = chain(atkMod, kX2);
    attack = std::max(1, applyMod(attack, atkMod));

    // --- Defense ---
    const int defStat = physical || move.hitsDefense ? DEF : SPD;
    int defStage = foe.boosts[defStat];
    if (ab == Ability::unaware || move.ignoreDefBoosts) defStage = 0;
    if (ctx.crit) defStage = std::min(defStage, 0);
    int defense = boostedStat(target.stats[defStat], defStage);
    if (weather == Weather::Sand && defStat == SPD && hasType(target, foe, Type::Rock)) defense = applyMod(defense, kX1_5);
    if (weather == Weather::Snow && defStat == DEF && hasType(target, foe, Type::Ice)) defense = applyMod(defense, kX1_5);
    int defMod = 4096;
    if (def == Ability::marvelscale && target.status != Status::None && defStat == DEF) defMod = chain(defMod, kX1_5);
    if (def == Ability::furcoat && defStat == DEF) defMod = chain(defMod, kX2);
    if (def == Ability::grasspelt && defStat == DEF && s.terrain == Terrain::Grassy) defMod = chain(defMod, kX1_5);
    if (def == Ability::flowergift && defStat == SPD && sunny(targetWeather) && dex.species(target.species).base == "cherrim") defMod = chain(defMod, kX1_5);
    if ((ab == Ability::swordofruin && def != Ability::swordofruin && defStat == DEF) || (ab == Ability::beadsofruin && def != Ability::beadsofruin && defStat == SPD))
        defMod = chain(defMod, kX0_75);
    if (foe.has(Vol::Paradox) && foe.paradoxStat == defStat) defMod = chain(defMod, kX1_3);
    if ((target.item == Item::eviolite && target.canEvolve) || (target.item == Item::assaultvest && defStat == SPD)) defMod = chain(defMod, kX1_5);
    defense = std::max(1, applyMod(defense, defMod));

    // --- Base damage ---
    int damage = dex.rules().level_factor() * bp * attack / defense / 50 + 2;
    const Weather w = targetWeather;
    if ((sunny(w) && type == Type::Fire) || (rainy(w) && type == Type::Water) || (sunny(w) && move.special == Special::hydrosteam)) damage = applyMod(damage, kX1_5);
    else if ((sunny(w) && type == Type::Water) || (rainy(w) && type == Type::Fire)) damage = applyMod(damage, kX0_5);
    if (foe.has(Vol::GlaiveRush)) damage = applyMod(damage, kX2);
    if (ctx.crit) damage = damage * 3 / 2;
    r.base = damage;

    // --- Same-type bonus ---
    const bool originalType = mon.types[0] == type || mon.types[1] == type;
    if (type == Type::None) {
        r.stab = 4096;
    } else if (mon.terastallized && mon.teraType == Type::Stellar) {
        r.stab = stellarBoost ? (originalType ? kX2 : kX1_2) : originalType ? kX1_5 : 4096;
    } else if (mon.terastallized && mon.teraType == type) {
        r.stab = originalType ? (ab == Ability::adaptability ? 9216 : kX2) : (ab == Ability::adaptability ? kX2 : kX1_5);
    } else if (originalType) {
        r.stab = ab == Ability::adaptability && !mon.terastallized ? kX2 : kX1_5;
    }

    r.burned = mon.status == Status::Burn && physical && ab != Ability::guts && move.special != Special::facade;

    // --- Final modifiers ---
    int mod = 4096;
    // Earthquake hits a Pokemon that is digging twice as hard, Surf one that dives, and Gust one that flies.
    if (foe.has(Vol::Charging) && foe.lastMove >= 0 && move.reaches && move.doubledThere && (dex.move(target.moves[foe.lastMove].id).hidesIn & move.reaches)) mod = chain(mod, kX2);
    const bool screened = (physical && foe.reflect) || (!physical && foe.lightScreen) || foe.auroraVeil;
    if (screened && !ctx.crit && ab != Ability::infiltrator && move.id != "brickbreak" && move.id != "psychicfangs" && move.special != Special::ragingbull) mod = chain(mod, kX0_5);
    if (ab == Ability::neuroforce && eff > 1) mod = chain(mod, 5120);
    if (ab == Ability::sniper && ctx.crit) mod = chain(mod, kX1_5);
    if (ab == Ability::tintedlens && eff < 1) mod = chain(mod, kX2);
    if ((move.special == Special::collisioncourse || move.special == Special::electrodrift) && eff > 1) mod = chain(mod, kX1_33);
    const bool full = target.hp == target.maxhp && ctx.fullHpAtStart;
    if ((def == Ability::multiscale || def == Ability::shadowshield) && full) mod = chain(mod, kX0_5);
    if (def == Ability::auraguard && r.contact) mod = chain(mod, kX0_5);
    if (def == Ability::fluffy && r.contact) mod = chain(mod, kX0_5);
    if (def == Ability::fluffy && type == Type::Fire) mod = chain(mod, kX2);
    if ((def == Ability::punkrock && move.has(F_SOUND)) || (def == Ability::icescales && !physical)) mod = chain(mod, kX0_5);
    if ((def == Ability::filter || def == Ability::solidrock || def == Ability::prismarmor) && eff > 1) mod = chain(mod, kX0_75);
    if (mon.item == Item::expertbelt && eff > 1) mod = chain(mod, kX1_2);
    if (mon.item == Item::lifeorb) mod = chain(mod, 5324);
    if (mon.item == Item::metronome && me.sameMoves) {
        static constexpr int kMetronome[6] = {4096, 4915, 5734, 6553, 7372, 8192};
        mod = chain(mod, kMetronome[std::min<int>(me.sameMoves, 5)]);
    }
    if (resistBerryType(target.item) == type && type != Type::None && (eff > 1 || type == Type::Normal) && mayEat(s, 1 - attacker)) mod = chain(mod, def == Ability::ripen ? 1024 : kX0_5);
    if (target.oddMove >= 0 && target.oddDamage != 4096 && &dex.move(target.oddMove) == &move) mod = chain(mod, target.oddDamage);
    r.finalMod = mod;
    if (ctx.throughProtect) r.protectMod = dex.rules().through_protect;
    return r;
}
