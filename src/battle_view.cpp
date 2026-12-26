#include "battle_view.h"
#include "log_text.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

std::vector<std::string> splitString(const std::string& text, char sep) {
    std::vector<std::string> out(1);
    for (char c : text) {
        if (c == sep) out.emplace_back();
        else out.back() += c;
    }
    return out;
}

template <typename T>
static const T& pick(const std::vector<T>& v, Rng& rng) { return v[static_cast<size_t>(rng.below(static_cast<int>(v.size())))]; }

constexpr size_t kMostClues = 12;      // per Pokemon; the newest ones
constexpr double kNearlyFull = 0.985;  // HP; what the server shows is rounded

static void clearActive(Side& side) {   // what a switch wipes; hazards and screens stay
    side.boosts = {};
    side.vols = 0;
    side.subHp = 0;
    side.confusionTurns = side.tauntTurns = side.encoreTurns = side.disableTurns = side.yawnTurns = side.lockedTurns = side.trapTurns = 0;
    side.perishTurns = side.healBlockTurns = side.throatChopTurns = side.magnetRiseTurns = side.syrupTurns = 0;
    side.paradoxStat = -1;
    side.protectStreak = side.turnsActive = side.actions = side.fallen = 0;
    side.lastMoveFailed = false;
    side.sameMoves = 0;
}

SeenMon* BattleView::find(const std::string& ident) {
    const size_t colon = ident.find(": ");
    if (colon == std::string::npos) return nullptr;
    SideView& side = sides_[sideOf(ident)];
    // "p2a: X" means the active Pokemon, whatever it is called.
    if (colon == 3 && side.active >= 0) return &side.mons[side.active];
    const std::string name = ident.substr(colon + 2);
    for (SeenMon& m : side.mons) if (m.revealed && m.name == name) return &m;
    return nullptr;
}

constexpr double kStaysDisguised = 0.75;     // in battles between people it stays in 81% of the time, see docs/experiments/2026-12-26-disguise.md

void BattleView::readHp(SeenMon& mon, const std::string& condition) {
    const auto parts = splitString(condition, ' ');
    const std::string& hp = parts[0];
    const size_t slash = hp.find('/');
    if (slash != std::string::npos) mon.hp = std::atof(hp.c_str()) / std::max(1.0, std::atof(hp.c_str() + slash + 1));
    else mon.hp = std::atof(hp.c_str()) / 100;
    if (contains(parts, "fnt")) { mon.hp = 0; mon.fainted = true; return; }
    mon.hpSlack = slash != std::string::npos && std::atof(hp.c_str() + slash + 1) != 100 ? 0 : 0.01;
    const Status before = mon.status;
    mon.status = parts.size() > 1 ? statusFromId(parts[1]) : Status::None;
    if (mon.status != before) { mon.statusTurns = 0; mon.resting = false; }
}

// Formes that last only while the Pokemon stays, and the one it goes back to.
static const std::vector<std::pair<std::string, std::string>> passingFormes = {
    {"aegislashblade", "aegislash"}, {"miniormeteor", "minior"}, {"wishiwashischool", "wishiwashi"}, {"darmanitanzen", "darmanitan"}, {"darmanitangalarzen", "darmanitangalar"}};

void BattleView::switchIn(const std::vector<std::string>& p, bool replace) {
    strike_ = {};
    const int s = sideOf(arg(p, 2));
    checkBoots(s);          // not the other side: when both come in together, the rocks hit after both messages
    SideView& side = sides_[s];
    // It only looked like another Pokemon (Illusion), so what its hits said was about the wrong one.
    if (replace && s != me_ && me_ >= 0) takeOffMask(toId(splitString(arg(p, 3), ',')[0]));
    if (replace && side.active >= 0 && !mask_.broke) {
        side.mons[side.active].clues.clear();
        side.mons[side.active].outcomes.clear();
    }
    if (!replace && s != me_ && me_ >= 0) settleDisguise();
    const std::string name = arg(p, 2).substr(std::min<size_t>(5, arg(p, 2).size()));
    const auto details = splitString(arg(p, 3), ',');
    const std::string shown = toId(details[0]), species = shown == "morpekohangry" ? "morpeko" : shown;
    const int index = dex_.speciesIndex(species);
    const std::string base = index >= 0 ? dex_.species(index).base : species;
    auto baseOf = [&](const SeenMon& m) {
        const int i = dex_.speciesIndex(m.seen.species);
        return i >= 0 ? dex_.species(i).base : m.seen.species;
    };
    if (!replace && side.active >= 0) {
        // Leaving: Regenerator and Natural Cure act now, and stay-only knowledge is dropped.
        SeenMon& old = side.mons[side.active];
        old.leftAsItself = !old.fainted && ownAbilityWorks(s);
        old.tempTypes.clear();
        old.movesThisStay.clear();
        old.tempSpecies.clear();
        old.tempAbility.clear();
        old.loafs = false;
        if (!(old.terastallized && baseOf(old) == "morpeko")) old.stage = 0;
        for (const auto& [now, usual] : passingFormes) if (old.seen.species == now) old.seen.species = usual;
        if (old.status == Status::Toxic) old.statusTurns = 0;
        old.rested = !old.fainted && knownAbility(1 - s) != "neutralizinggas";
    }
    int found = -1;
    for (size_t i = 0; i < side.mons.size() && found < 0; i++)
        if (side.mons[i].revealed && side.mons[i].name == name && baseOf(side.mons[i]) == base) found = static_cast<int>(i);
    for (size_t i = 0; i < side.mons.size() && found < 0; i++)
        if ((!side.mons[i].revealed || side.mons[i].name.empty()) && baseOf(side.mons[i]) == base) found = static_cast<int>(i);
    if (found < 0) {   // no team preview entry
        side.mons.emplace_back();
        found = static_cast<int>(side.mons.size()) - 1;
    }
    if (!replace && s != me_ && me_ >= 0) {
        SeenMon now;
        readHp(now, arg(p, 4));
        arrives(found, now.hp, now.status);
    }
    SeenMon& mon = side.mons[found];
    mon.name = name;
    mon.revealed = true;
    mon.rested = false;
    mon.seen.species = species;
    mon.gender = 3;
    for (const std::string& d : details) if (d == " M" || d == " F") mon.gender = d == " M" ? 1 : 2;
    side.active = found;
    if (did_[static_cast<size_t>(s)].empty() && p[1] == "switch") did_[static_cast<size_t>(s)] = "switch " + base;
    if (!replace) {
        clearActive(side.live);
        side.lastMove.clear();
        side.encoreMove.clear();
        side.disabledMove.clear();
        sides_[1 - s].live.remove(Vol::PartialTrap);
        sides_[1 - s].live.remove(Vol::Trapped);
        sides_[1 - s].live.remove(Vol::Attract);
        side.copies = false;
        const SideView& across = sides_[1 - s];
        came_[static_cast<size_t>(s)] = {true, across.active >= 0 && !across.mons[across.active].fainted, weather_, terrain_};
    }
    const double hpBefore = mon.hp;
    const Status statusBefore = mon.status;
    if (!arg(p, 4).empty()) readHp(mon, arg(p, 4));      // the message about a disguise that breaks says nothing about HP
    if (!replace && mon.leftAsItself && hpBefore > 0 && mon.seen.ability.empty()) {
        // Regenerator heals a third on the bench, and Natural Cure a condition. Rounding hides up to two percent.
        const double due = std::min(1.0 / 3, 1 - hpBefore), healed = mon.hp - hpBefore;
        if (due > 0.05 && std::abs(healed) < 0.02) mon.seen.notAbilities.insert("regenerator");
        else if (due > 0.05 && std::abs(healed - due) < 0.02) learnAbility(mon, "regenerator");
        if (statusBefore != Status::None && mon.status == statusBefore) mon.seen.notAbilities.insert("naturalcure");
    }
    mon.leftAsItself = false;
    side.acted = true;
    if (side.live.stealthRock && !replace) rockCheck_[s] = found;
}

// Nothing replaces or switches off the ability that the active Pokemon brought.
bool BattleView::ownAbilityWorks(int side) const {
    if (sides_[side].active < 0) return false;
    const SeenMon& mon = sides_[side].mons[sides_[side].active];
    return mon.tempSpecies.empty() && mon.tempAbility.empty() && !sides_[side].live.has(Vol::GastroAcid) && knownAbility(1 - side) != "neutralizinggas";
}

// No Stealth Rock damage on entry means Heavy-Duty Boots or Magic Guard.
void BattleView::checkBoots(int side) {
    for (int s = 0; s < 2; s++) {
        if ((side >= 0 && s != side) || rockCheck_[s] < 0) continue;
        SeenMon& mon = sides_[s].mons[rockCheck_[s]];
        rockCheck_[s] = -1;
        const int index = dex_.speciesIndex(mon.seen.species);
        if (!dex_.item("heavydutyboots")) return;   // not in this ruleset
        if (index < 0) continue;
        if (contains(dex_.species(index).abilities, "magicguard") && mon.seen.ability.empty() && !mon.seen.notAbilities.count("magicguard")) {
            // Either of the two, unless it can't be the boots.
            if (mon.seen.itemGone || mon.seen.notBoots || (!mon.seen.item.empty() && mon.seen.item != "heavydutyboots")) learnAbility(mon, "magicguard");
            continue;
        }
        if (mon.seen.ability == "magicguard") continue;
        if (mon.seen.item.empty() && !mon.seen.itemGone) learnItem(mon, "heavydutyboots");
    }
}

// Only abilities that the species can have: Skill Swap and the like can show another one.
void BattleView::learnAbility(SeenMon& mon, const std::string& ability) const {
    const int index = dex_.speciesIndex(mon.seen.species);
    if (!mon.tempAbility.empty()) return;
    if (index >= 0 && contains(dex_.species(index).abilities, ability)) mon.seen.ability = ability;
}

// Air Balloon and many abilities are announced as soon as their owner is on the field. So when nothing was said, it has none of them.
void BattleView::whatStayedQuiet() {
    for (int s : {0, 1}) {
        Entry& entry = came_[static_cast<size_t>(s)];
        if (!entry.fresh || sides_[s].active < 0) continue;
        entry.fresh = false;
        SeenMon& mon = sides_[s].mons[sides_[s].active];
        const int species = dex_.speciesIndex(mon.seen.species);
        if (species < 0 || !mon.tempSpecies.empty()) continue;
        if (!gravity_ && !magicRoom_ && !contains(dex_.species(species).abilities, "klutz")) mon.seen.notBalloon = true;
        if (!mon.tempAbility.empty() || mon.fainted) continue;
        const bool unknown = mon.seen.ability.empty(), maybeMasked = s != me_ && mask_.possible;
        auto isNot = [&](const char* ability) {
            if (unknown) mon.seen.notAbilities.insert(ability);
            if (maybeMasked) mask_.quiet.push_back(ability);
        };
        isNot("neutralizinggas");
        if (knownAbility(1 - s) == "neutralizinggas") continue;     // that keeps the others quiet
        for (const char* loud : {"moldbreaker", "teravolt", "turboblaze", "pressure", "unnerve"}) isNot(loud);
        if (entry.foeThere) isNot("intimidate");
        static const std::vector<std::pair<const char*, Terrain>> terrains = {{"electricsurge", Terrain::Electric}, {"grassysurge", Terrain::Grassy}, {"mistysurge", Terrain::Misty}, {"psychicsurge", Terrain::Psychic}};
        static const std::vector<std::pair<const char*, Weather>> weathers = {{"drizzle", Weather::Rain}, {"drought", Weather::Sun}, {"sandstream", Weather::Sand}, {"snowwarning", Weather::Snow}};
        for (const auto& [ability, terrain] : terrains) if (entry.terrain != terrain) isNot(ability);
        for (const auto& [ability, weather] : weathers) if (entry.weather != weather) isNot(ability);
    }
}

// It showed the item that it holds.
void BattleView::learnItem(SeenMon& mon, const std::string& item) const {
    mon.seen.item = item;
    if (mon.firstItem.empty() && !mon.tradedOn) mon.firstItem = item;
}

std::vector<SeenMon> BattleView::broughtBy(int side) const {
    std::vector<SeenMon> team = sides_[side].mons;
    for (SeenMon& mon : team) {
        mon.seen.item = mon.firstItem;
        if (!mon.firstItem.empty() || mon.tradedOn || mon.outcomes.empty() || mon.likelySets.empty()) continue;
        // It never showed its item, but what moves did to it may leave hardly any doubt.
        std::map<std::string, size_t> count;
        for (const FullSet& set : mon.likelySets) if (++count[set.item] > mon.likelySets.size() * 19 / 20) mon.seen.item = set.item;
    }
    return team;
}

// "[from] item: Leftovers" and "[from] ability: Rough Skin" reveal their owner's item or ability.
void BattleView::readSource(const std::vector<std::string>& p) {
    const std::string item = tagged(p, "[from] item: "), ability = tagged(p, "[from] ability: "), of = tagged(p, "[of] ");
    if (item.empty() && ability.empty()) return;
    if (p[1] != "-enditem" && p[1] != "-item") if (const ItemData* eaten = dex_.item(toId(item)); eaten && eaten->berry) return;   // a berry is gone before it works, or somebody threw it
    if (p[1] == "-enditem" && !ability.empty()) return;      // Pickpocket: the next message says who took it
    const bool subjectOwns = of.empty() || p[1] == "-heal" || (p[1] == "-item" && ability != "Frisk");
    SeenMon* mon = find(subjectOwns ? arg(p, 2) : of);
    if (!mon) return;
    if (!item.empty() && p[1] != "-enditem" && p[1] != "-item") {
        learnItem(*mon, toId(item));
        if (toId(item) == "stickybarb") mon->seen.itemGone = false;      // it jumps to whoever touches its holder without an item. Berries and seeds are gone before they work
    }
    if (!ability.empty()) {
        learnAbility(*mon, toId(ability));
    }
}

// What the active Pokemon of a side has, if we know it: our own always, theirs once it was shown.
std::string BattleView::knownItem(int side) const {
    if (side < 0 || sides_[side].active < 0) return "";
    const SeenMon& mon = sides_[side].mons[sides_[side].active];
    if (mon.seen.itemGone || !mon.seen.item.empty()) return mon.seen.item;
    if (side == me_) for (const FullSet& set : ownTeam_) if (baseOf(set.species) == baseOf(mon.seen.species)) return toId(set.item);
    return "";
}
std::string BattleView::knownAbility(int side) const {
    if (side < 0 || sides_[side].active < 0) return "";
    const SeenMon& mon = sides_[side].mons[sides_[side].active];
    if (sides_[side].live.has(Vol::GastroAcid)) return "";
    if (!mon.tempAbility.empty()) return mon.tempAbility;
    if (!mon.seen.ability.empty()) return mon.seen.ability;
    if (side == me_) for (const FullSet& set : ownTeam_) if (baseOf(set.species) == baseOf(mon.seen.species)) return toId(set.ability);
    return "";
}

void BattleView::rememberSpeeds(const State& world) {
    note_.valid = false;
    if (me_ < 0 || sides_[0].active < 0 || sides_[1].active < 0) return;
    const SeenMon& theirs = sides_[1 - me_].mons[sides_[1 - me_].active];
    State probe = world;
    Mon& mon = probe.sides[1].mon();
    const int species = dex_.speciesIndex(theirs.seen.species);
    if (species < 0) return;
    // Speed-changing abilities we have not seen would make the bound wrong.
    for (const std::string& a : dex_.species(species).abilities)
        if (theirs.seen.ability.empty() && (a == "swiftswim" || a == "chlorophyll" || a == "sandrush" || a == "slushrush" || a == "surgesurfer" || a == "unburden" || a == "quickfeet")) return;
    mon.stats[SPE] = 1000;
    if (mon.item == Item::choicescarf || mon.item == Item::ironball) mon.item = Item::Other;
    note_.valid = true;
    note_.mine = effectiveSpeed(probe, 0);
    note_.theirFactor = effectiveSpeed(probe, 1) / 1000.0;
    note_.myMon = sides_[me_].mons[sides_[me_].active].name;
    note_.theirMon = theirs.name;
}

void BattleView::inferSpeed(int side, const std::string& moveId) {
    const int index = dex_.moveIndex(moveId);
    if (index < 0 || me_ < 0) { note_.valid = false; return; }
    const MoveData& move = dex_.move(index);
    int priority = move.priority;
    // Moves whose priority depends on abilities or terrain are not worth the risk.
    const SeenMon& user = sides_[side].mons[sides_[side].active];
    const int species = dex_.speciesIndex(user.seen.species);
    if (move.special == Special::grassyglide || species < 0) { note_.valid = false; return; }
    for (const std::string& a : dex_.species(species).abilities)
        if ((a == "prankster" && !move.damaging()) || (a == "galewings" && move.type == Type::Flying) || a == "triage" || a == "myceliummight") { note_.valid = false; return; }
    if (firstMove_.side < 0) { firstMove_ = {side, priority}; return; }
    if (firstMove_.side == side || firstMove_.priority != priority || !note_.valid) return;
    note_.valid = false;
    SeenMon& theirs = sides_[1 - me_].mons[sides_[1 - me_].active];
    if (theirs.name != note_.theirMon || sides_[me_].mons[sides_[me_].active].name != note_.myMon) return;
    const bool theyWereFaster = (firstMove_.side != me_) != (trickRoom_ > 0);
    const double bound = note_.mine / std::max(0.01, note_.theirFactor);
    // One percent of slack covers rounding.
    if (theyWereFaster) theirs.seen.minSpeed = std::max(theirs.seen.minSpeed, static_cast<int>(bound * 0.99));
    else theirs.seen.maxSpeed = std::min(theirs.seen.maxSpeed, static_cast<int>(bound * 1.01) + 1);
    if (theirs.seen.minSpeed > theirs.seen.maxSpeed) { theirs.seen.minSpeed = 0; theirs.seen.maxSpeed = 100000; }   // contradiction: start over
}

// Moves whose damage doesn't depend on power or type.
static bool fixedDamage(const MoveData& move) {
    switch (move.special) {
        case Special::superfang: case Special::naturesmadness: case Special::ruination: case Special::endeavor: case Special::finalgambit:
        case Special::counter: case Special::mirrorcoat: return true;
        default: return move.levelDamage || move.id == "metalburst" || move.id == "comeuppance";
    }
}

void BattleView::onMove(const std::vector<std::string>& p) {
    checkBoots(-1);
    const int s = sideOf(arg(p, 2));
    SideView& side = sides_[s];
    SeenMon* mon = find(arg(p, 2));
    if (!mon) return;
    const std::string id = toId(arg(p, 3));
    const std::string from = tagged(p, "[from]");
    const int index = dex_.moveIndex(id);
    // Moves called by another move or ability are not part of the set.
    const std::string source = effectId(from);
    if (source == "magicbounce") { learnAbility(*mon, source); strike_ = {}; return; }    // sending a move back is not its own move
    const bool copied = source == "dancer" || side.copies;
    side.copies = false;
    const bool own = !copied && (from.empty() || source == "lockedmove");
    if (copied && side.live.actions < 200) side.live.actions++;
    if (copied && index >= 0 && dex_.move(index).healingWish && !contains(p, "[still]")) side.live.healingWish = true;
    mon->loafs = true;       // counts only with Truant
    if (own) inferSpeed(s, id);
    if (own && did_[static_cast<size_t>(s)].empty()) did_[static_cast<size_t>(s)] = id;
    if (own && index >= 0) openMove(s, index, p);
    strike_ = {};
    // Tera Stellar strengthens each type once. A hit uses that up; a miss gives it back, see handleLine.
    stellarHit_ = {};
    if (index >= 0 && dex_.move(index).damaging() && !fixedDamage(dex_.move(index)) && mon->terastallized && mon->seen.tera == Type::Stellar) {
        const uint32_t type = 1u << static_cast<int>(dex_.move(index).special == Special::terablast ? Type::Stellar : dex_.move(index).type);
        if (!(mon->stellarUsed & type)) stellarHit_ = {s, side.active, type};
        mon->stellarUsed |= type;
    }
    if (index >= 0 && damageIsClear(dex_.move(index))) strike_ = {s, index, 0, dex_.move(index).willCrit};
    const bool counted = side.acted;      // Sleep Talk: "cant" already counted this turn
    if (!copied) side.acted = true;
    lastMover_ = s;
    side.live.remove(Vol::Charging);
    side.live.remove(Vol::MustRecharge);
    side.live.remove(Vol::GlaiveRush);
    side.live.remove(Vol::DestinyBond);
    if (own && !counted && side.live.actions < 200) side.live.actions++;
    if (id == "struggle") side.lastMove.clear();
    if (!own || index < 0 || id == "struggle") return;
    const MoveData& move = dex_.move(index);
    if (mon->tempSpecies.empty() && !contains(mon->seen.moves, id)) mon->seen.moves.push_back(id);
    if (source != "lockedmove") {
        const bool atFoe = !move.targetsSelf && !(move.targetsFoeSide && move.sideCond == SideCond::StickyWeb) && !(move.special == Special::curse && mon->hp > 0 && arg(p, 4) == arg(p, 2));
        // Pressure takes one more, unless its owner has just fainted or something switches the ability off.
        const bool pressure = knownAbility(1 - s) == "pressure" && (knownAbility(s) != "neutralizinggas" || knownItem(1 - s) == "abilityshield") && !sides_[1 - s].live.has(Vol::GastroAcid) &&
                              std::find(p.begin(), p.end(), "[notarget]") == p.end();
        mon->ppUsed[id] += atFoe && pressure ? 2 : 1;
    }
    if (!contains(mon->movesThisStay, id)) mon->movesThisStay.push_back(id);
    if (mon->movesThisStay.size() > 1) mon->seen.notChoice = true;
    if (!move.damaging()) mon->seen.notVest = true;
    side.live.sameMoves = static_cast<uint8_t>(id == side.lastMove ? std::min(5, side.live.sameMoves + 1) : 0);   // for the Metronome item
    side.lastMove = id;
    side.live.protectStreak = move.stalling ? side.live.protectStreak : 0;
    if (id == "wish" && !side.live.wishTurns) { side.live.wishTurns = 2; side.live.wishHp = static_cast<int16_t>(-1 - side.active); }   // who made it; see nameSlots
    if (move.healingWish) side.live.healingWish = true;
    if (move.selfVol == Vol::LockedMove) {
        if (!side.live.has(Vol::LockedMove)) { side.live.add(Vol::LockedMove); side.live.lockedTurns = 3; }
        if (--side.live.lockedTurns == 0) side.live.remove(Vol::LockedMove);
    }
    if (move.selfVol == Vol::GlaiveRush) side.live.add(Vol::GlaiveRush);
}

// Writes down the battle as it is now, for a clue. False when something about it is too unclear.
bool BattleView::takePhoto(ClueScene& scene, double ourHp, double theirHp) const {
    if (me_ < 0) return false;
    const SideView &ours = sides_[me_], &foes = sides_[1 - me_];
    if (ours.active < 0 || foes.active < 0 || ours.active >= 6 || foes.active >= 6) return false;
    const SeenMon &our = ours.mons[ours.active], &their = foes.mons[foes.active];
    if (!our.tempSpecies.empty() || !their.tempSpecies.empty()) return false;
    const FullSet* own = nullptr;
    for (const FullSet& set : ownTeam_) if (baseOf(set.species) == baseOf(our.seen.species)) own = &set;
    const int species = dex_.speciesIndex(our.seen.species);
    if (!own || species < 0 || dex_.speciesIndex(their.seen.species) < 0) return false;
    FullSet mine = *own;
    if (mine.species != our.seen.species) {
        mine.species = our.seen.species;
        const auto& abilities = dex_.species(species).abilities;
        if (!abilities.empty() && !contains(abilities, mine.ability)) mine.ability = abilities[0];
    }
    if (our.seen.itemGone) mine.item.clear();
    else if (!our.seen.item.empty()) mine.item = our.seen.item;

    auto state = std::make_shared<State>();
    for (int k = 0; k < 2; k++) {
        const SideView& view = k ? foes : ours;
        Side& side = state->sides[k];
        side = view.live;
        side.active = static_cast<int8_t>(view.active);
        for (size_t i = 0; i < view.mons.size() && i < 6; i++) {   // the bench only counts as alive or fainted
            side.mons[i].species = static_cast<int16_t>(std::max(0, dex_.speciesIndex(view.mons[i].seen.species)));
            side.mons[i].hp = view.mons[i].fainted ? 0 : 1;
        }
    }
    auto dress = [](Mon& mon, const SeenMon& seen, double hp) {   // what the log showed about it
        mon.hp = static_cast<int16_t>(std::max(1.0, std::round(hp * mon.maxhp)));
        mon.status = seen.status;
        mon.terastallized = seen.terastallized;
        mon.timesHit = static_cast<uint8_t>(std::min(seen.timesHit, 6));
        mon.stellarUsed = seen.stellarUsed;
        if (seen.tempTypes.empty()) return;
        mon.types[0] = seen.tempTypes[0];
        mon.types[1] = seen.tempTypes.size() > 1 ? seen.tempTypes[1] : Type::None;
    };
    state->sides[0].mon() = buildMon(dex_, mine);
    dress(state->sides[0].mon(), our, ourHp);
    state->sides[1].mon().maxhp = 1000;             // so that its HP is a share
    dress(state->sides[1].mon(), their, theirHp);
    setField(*state);

    scene.before = state;
    scene.species = their.seen.species;
    scene.stay = stay_;
    if (their.seen.itemGone) scene.item = "";
    else if (!their.seen.item.empty()) scene.item = their.seen.item;
    scene.hp = theirHp;
    scene.newTypes = !their.tempTypes.empty();
    return true;
}

// Earthquake or another Ground move hurt their Pokemon, so it doesn't have Levitate, unless something else explains it.
void BattleView::hitFromTheGround() {
    SeenMon& their = sides_[1 - me_].mons[sides_[1 - me_].active];
    const Side& live = sides_[1 - me_].live;
    const std::string mine = knownAbility(me_), item = knownItem(1 - me_);
    const bool other = gravity_ || live.has(Vol::SmackDown) || live.has(Vol::Ingrain) || live.has(Vol::GastroAcid) || item == "ironball" || !their.tempAbility.empty() ||
                       mine == "moldbreaker" || mine == "teravolt" || mine == "turboblaze" || mine == "neutralizinggas";
    if (!other) their.seen.notAbilities.insert("levitate");
}

// An attack just took HP from the active Pokemon of `target`, which had `before` of it.
void BattleView::noteDamage(int target, double before) {
    if (me_ < 0 || strike_.side < 0 || strike_.side == target) return;
    const bool crit = strike_.crit;
    strike_.hits++;
    strike_.crit = dex_.move(strike_.move).willCrit;
    const SideView &ours = sides_[me_], &foes = sides_[1 - me_];
    if (ours.active < 0 || foes.active < 0) return;
    if (target != me_ && dex_.move(strike_.move).type == Type::Ground) hitFromTheGround();
    const SeenMon &our = ours.mons[ours.active], &their = foes.mons[foes.active];
    // The game doesn't say which boosts Tera Stellar has used up.
    if (sides_[strike_.side].mons[sides_[strike_.side].active].seen.tera == Type::Stellar) return;
    const bool theyHit = target == me_;
    DamageClue clue;
    if (!takePhoto(clue, theyHit ? before : our.hp, theyHit ? their.hp : before)) return;

    const SeenMon& hurt = theyHit ? our : their;
    clue.theyHit = theyHit;
    clue.move = strike_.move;
    clue.hit = strike_.hits;
    clue.crit = crit;
    clue.movedLast = sides_[target].acted;
    // The server shows their HP in whole percents. In Gen 9 OU it rounds up, so 57% is anything
    // above 56, up to 57, and 99% also covers "nearly full". In Champions it rounds down. Full HP is exact.
    const double slack = hurt.hpSlack;
    const bool down = dex_.rules().mod == "champions";
    auto lowest = [&](double hp) { return hp >= 1 || down ? hp : hp - slack; };
    auto highest = [&](double hp) { return hp >= 1 ? 1.0 : down || hp > 0.985 ? hp + slack : hp; };
    clue.least = lowest(before) - highest(hurt.hp);
    clue.most = highest(before) - lowest(hurt.hp);
    // After a knockout, or when something may have saved its last bit of HP, we only know "at least".
    if (hurt.fainted || hurt.hp <= 0.01) clue.most = 100;
    std::vector<DamageClue>& clues = sides_[1 - me_].mons[foes.active].clues;
    if (clues.size() >= kMostClues) clues.erase(clues.begin());
    clues.push_back(std::move(clue));
}

// It has another ability until it leaves, and the message also tells the one it had.
void BattleView::newAbility(SeenMon& mon, const std::string& now, const std::string& before) const {
    learnAbility(mon, before);
    mon.tempAbility = now;
}

// Gravity and Smack Down end Magnet Rise, Fly and Bounce.
void BattleView::broughtDown(Side& live, const std::string& move) const {
    live.remove(Vol::MagnetRise);
    const int id = dex_.moveIndex(move);
    if (id >= 0 && dex_.move(id).hidesIn == 1) live.remove(Vol::Charging);
}

void BattleView::onStart(const std::vector<std::string>& p) {
    const int s = sideOf(arg(p, 2));
    SideView& side = sides_[s];
    Side& live = side.live;
    SeenMon* mon = find(arg(p, 2));
    if (!mon) return;
    const std::string id = effectId(arg(p, 3));
    if (id == "typechange") {
        mon->tempTypes.clear();
        for (const std::string& t : splitString(arg(p, 4), '/')) mon->tempTypes.push_back(typeFromName(t));
        const std::string by = tagged(p, "[from] ability: ");
        if (by == "Protean" || by == "Libero") live.add(Vol::ProteanUsed);
        return;
    }
    if (startsWith(id, "perish") && id.size() == 7) { live.add(Vol::Perish); live.perishTurns = static_cast<uint8_t>(std::max(1, id[6] - '0')); return; }
    if (startsWith(id, "fallen")) { live.fallen = static_cast<uint8_t>(id.back() - '0'); return; }
    if (startsWith(id, "protosynthesis") || startsWith(id, "quarkdrive")) {
        static const char* const names[] = {"atk", "def", "spa", "spd", "spe"};
        for (int i = 0; i < 5; i++) if (id.substr(id.size() - 3) == names[i]) live.paradoxStat = static_cast<int8_t>(i);
        live.add(Vol::Paradox);
        for (const std::string& x : p) if (x == "[fromitem]") mon->abilityUsed = true;
        return;
    }
    if (id == "futuresight" || id == "doomdesire") { sides_[1 - s].live.futureTurns = 3; sides_[1 - s].live.futureSource = static_cast<int8_t>(side.active); return; }
    const Vol v = volFromId(id);
    if (v == Vol::None) return;
    if (v == Vol::SmackDown) broughtDown(live, side.lastMove);
    live.add(v);
    switch (v) {
        case Vol::Confusion: live.confusionTurns = 3; live.remove(Vol::LockedMove); break;
        case Vol::Taunt: live.tauntTurns = side.acted && live.turnsActive > 0 ? 4 : 3; break;
        case Vol::Encore: live.encoreTurns = side.acted ? 4 : 3; side.encoreMove = side.lastMove; break;
        case Vol::Disable: live.disableTurns = side.acted && lastMover_ != s ? 5 : 4; side.disabledMove = toId(arg(p, 4)); break;
        case Vol::Yawn: live.yawnTurns = 2; break;
        case Vol::ThroatChop: live.throatChopTurns = 2; break;
        case Vol::HealBlock: live.healBlockTurns = 2; break;
        case Vol::MagnetRise: live.magnetRiseTurns = 5; break;
        case Vol::SyrupBomb: live.syrupTurns = 3; break;
        default: break;
    }
}

void BattleView::onEnd(const std::vector<std::string>& p) {
    const int s = sideOf(arg(p, 2));
    const std::string id = effectId(arg(p, 3));
    if (id == "typechange") { if (SeenMon* mon = find(arg(p, 2))) mon->tempTypes.clear(); return; }
    if (id == "futuresight" || id == "doomdesire") { sides_[s].live.futureTurns = 0; strike_ = {}; lastMover_ = 1 - s; return; }
    if (startsWith(id, "protosynthesis") || startsWith(id, "quarkdrive")) {
        sides_[s].live.remove(Vol::Paradox);
        sides_[s].live.paradoxStat = -1;
        return;
    }
    Vol v = volFromId(id);
    // Trapping moves end under their own name ("Magma Storm").
    for (const std::string& x : p) if (x == "[partiallytrapped]") v = Vol::PartialTrap;
    if (v != Vol::None) sides_[s].live.remove(v);
}

void BattleView::endOfTurn() {
    checkBoots(-1);
    // Something that lasts longer than five turns was made with an item that makes it last eight.
    auto passes = [](auto& turns) { if (turns) turns = turns == 1 ? 3 : turns - 1; };
    passes(weatherTurns_);
    passes(terrainTurns_);
    if (trickRoom_ > 1) trickRoom_--;
    if (gravity_ > 1) gravity_--;
    if (magicRoom_ > 1) magicRoom_--;
    for (SideView& side : sides_) {
        Side& l = side.live;
        const std::array<uint8_t*, 3> screens{&l.reflect, &l.lightScreen, &l.auroraVeil};
        for (size_t i = 0; i < screens.size(); i++) {
            const bool outlasts = *screens[i] == 1;
            passes(*screens[i]);
            const int by = side.screenBy[i];
            if (!outlasts || by < 0) continue;
            // So whoever set it holds Light Clay, and its other screens last longer too.
            SeenMon& setter = side.mons[static_cast<size_t>(by)];
            if (!setter.seen.item.empty() || setter.seen.itemGone) continue;
            learnItem(setter, "lightclay");
            for (size_t k = 0; k < screens.size(); k++)
                if (k != i && side.screenBy[k] == by && *screens[k]) *screens[k] = static_cast<uint8_t>(*screens[k] + 3);
        }
        for (uint8_t* t : {&l.tailwind, &l.safeguard, &l.mist, &l.tauntTurns, &l.encoreTurns, &l.disableTurns,
                           &l.yawnTurns, &l.throatChopTurns, &l.healBlockTurns, &l.magnetRiseTurns, &l.syrupTurns, &l.trapTurns, &l.confusionTurns})
            if (*t > 1) --*t;
        if (l.wishTurns) l.wishTurns--;
        if (l.cudTurns > 1) l.cudTurns--;
        l.usedItem = false;
        if (l.futureTurns) l.futureTurns--;    // without a message when nobody is left to hit
        l.remove(Vol::Roost);
        if (side.active >= 0 && side.mons[side.active].status == Status::Toxic) side.mons[side.active].statusTurns = std::min(15, side.mons[side.active].statusTurns + 1);
    }
}

void BattleView::handleLine(const std::string& line) {
    if (line.empty() || line[0] != '|') return;
    studied_ = false;
    const auto p = splitString(line, '|');
    followMove(p);
    watchMask(p);
    for (PlayReader& reader : readers_) reader.read(p);
    const std::string& cmd = p[1];
    if (cmd == "poke") {
        SeenMon m;
        m.seen.species = toId(splitString(arg(p, 3), ',')[0]);
        sides_[arg(p, 2) == "p2" ? 1 : 0].mons.push_back(m);
        return;
    }
    if (cmd == "switch" || cmd == "drag") { switchIn(p, false); return; }
    if (cmd == "replace") { switchIn(p, true); return; }
    if (cmd == "turn") {
        whatStayedQuiet();
        turn_ = std::atoi(arg(p, 2).c_str());
        strike_ = {};
        for (SideView& s : sides_) {
            s.acted = s.copies = false;
            if (s.live.turnsActive < 200) s.live.turnsActive++;
        }
        firstMove_ = {};
        nextPlace();
        return;
    }
    if (cmd == "upkeep") { strike_ = {}; quietItems(); endOfTurn(); return; }
    if (cmd == "move") { onMove(p); return; }
    readSource(p);
    auto blocks = [&](const std::string& id) { const int move = dex_.moveIndex(id); return id != "endure" && move >= 0 && dex_.move(move).stalling; };   // Protect and the like
    if (stellarHit_.side >= 0 && (cmd == "-miss" || cmd == "-immune" || cmd == "-fail" || (cmd == "-activate" && blocks(effectId(arg(p, 3)))))) {
        sides_[stellarHit_.side].mons[static_cast<size_t>(stellarHit_.slot)].stellarUsed &= ~stellarHit_.type;
        stellarHit_ = {};
    }
    if (cmd == "-damage") stellarHit_ = {};
    if (cmd == "-weather") {
        if (contains(p, "[upkeep]")) strike_ = {};    // the turn's attacks are over
        const Weather w = weatherFromId(toId(arg(p, 2)));
        if (tagged(p, "[upkeep]").empty() && std::find(p.begin(), p.end(), "[upkeep]") == p.end()) { 
            weather_ = w;
            const std::string owner = tagged(p, "[of] ");      // of an ability; a move doesn't say it, but it was the last one
            const int by = owner.empty() ? lastMover_ : sideOf(owner);
            static const std::map<Weather, std::string> rocks = {{Weather::Sun, "heatrock"}, {Weather::Rain, "damprock"}, {Weather::Sand, "smoothrock"}, {Weather::Snow, "icyrock"}};
            weatherTurns_ = w == Weather::None || w == Weather::HarshSun || w == Weather::HeavyRain || w == Weather::StrongWinds ? 0 : rocks.count(w) && knownItem(by) == rocks.at(w) ? 8 : 5;
        }
        return;
    }
    if (cmd == "-fieldstart" || cmd == "-fieldend") {
        const bool start = cmd == "-fieldstart";
        const std::string id = effectId(arg(p, 2));
        if (id == "trickroom") trickRoom_ = start ? 5 : 0;
        if (id == "gravity") gravity_ = start ? 5 : 0;
        if (id == "magicroom") magicRoom_ = start ? 5 : 0;
        const Terrain t = terrainFromId(id);
        if (t != Terrain::None) { terrain_ = start ? t : Terrain::None; terrainTurns_ = !start ? 0 : knownItem(tagged(p, "[of] ").empty() ? lastMover_ : sideOf(tagged(p, "[of] "))) == "terrainextender" ? 8 : 5; }
        return;
    }
    if (cmd == "-sidestart" || cmd == "-sideend") {
        Side& l = sides_[sideOf(arg(p, 2))].live;
        const bool start = cmd == "-sidestart";
        const std::string id = effectId(arg(p, 3));
        auto timed = [&](uint8_t& field, int turns) { field = static_cast<uint8_t>(start ? turns : 0); };
        auto layered = [&](uint8_t& field, int max) { field = static_cast<uint8_t>(start ? std::min(max, field + 1) : 0); };
        SideView& target = sides_[sideOf(arg(p, 2))];
        auto screenUp = [&](size_t which) { target.screenBy[which] = start ? target.active : -1; };
        const int screen = knownItem(sideOf(arg(p, 2))) == "lightclay" ? 8 : 5;
        if (id == "stealthrock") layered(l.stealthRock, 1);
        else if (id == "spikes") layered(l.spikes, 3);
        else if (id == "toxicspikes") layered(l.toxicSpikes, 2);
        else if (id == "stickyweb") layered(l.stickyWeb, 1);
        else if (id == "reflect") { timed(l.reflect, screen); screenUp(0); }
        else if (id == "lightscreen") { timed(l.lightScreen, screen); screenUp(1); }
        else if (id == "auroraveil") { timed(l.auroraVeil, screen); screenUp(2); }
        else if (id == "tailwind") timed(l.tailwind, 4);
        else if (id == "safeguard") timed(l.safeguard, 5);
        else if (id == "mist") timed(l.mist, 5);
        return;
    }
    if (cmd == "-swapsideconditions") {
        Side &a = sides_[0].live, &b = sides_[1].live;
        for (auto field : {&Side::stealthRock, &Side::spikes, &Side::toxicSpikes, &Side::stickyWeb, &Side::reflect, &Side::lightScreen, &Side::auroraVeil, &Side::tailwind, &Side::safeguard, &Side::mist})
            std::swap(a.*field, b.*field);
        sides_[0].screenBy = sides_[1].screenBy = {-1, -1, -1};   // whoever set them is on the other side now
        return;
    }
    if (cmd == "-clearallboost") { for (SideView& s : sides_) s.live.boosts = {}; return; }

    // Everything below is about one Pokemon.
    SeenMon* mon = find(arg(p, 2));
    if (!mon) return;
    const int s = sideOf(arg(p, 2));
    Side& live = sides_[s].live;
    static const char* const statNames[kBoosts] = {"atk", "def", "spa", "spd", "spe", "accuracy", "evasion"};
    auto statOf = [&](const std::string& n) { for (int i = 0; i < kBoosts; i++) if (n == statNames[i]) return i; return 0; };

    if (cmd == "-damage" || cmd == "-heal" || cmd == "-sethp") {
        const std::string from = tagged(p, "[from] ");
        const double before = mon->hp;
        readHp(*mon, arg(p, 3));
        if (residual_ && cmd == "-heal" && s != me_ && from == "item: Leftovers") restHealed_ = true;
        if (residual_ && cmd == "-heal" && mon->hp > kNearlyFull) healedFull_ |= s != me_;
        if (mon->fainted && mon->hp > 0) { mon->fainted = false; mon->status = Status::None; revived(s, *mon); }   // Revival Blessing
        if (cmd == "-damage" && from.empty()) { noteDamage(s, before); if (lastMover_ != s) mon->timesHit++; }   // not the price of its own Substitute
        static const std::set<std::string> indirect = {"psn", "brn", "Stealth Rock", "Spikes", "Leech Seed", "Salt Cure", "Sandstorm", "item: Life Orb", "item: Rocky Helmet"};
        if (cmd == "-damage" && indirect.count(from) && ownAbilityWorks(s)) {
            mon->seen.notAbilities.insert("magicguard");
            if (from == "psn") mon->seen.notAbilities.insert("poisonheal");
        }
        if (from == "psn" || from == "brn") statusHurt_ |= s != me_;
        if (from == "Stealth Rock" || from == "Spikes") { mon->seen.notBoots = true; rockCheck_[s] = -1; }
        if (from == "confusion") {        // it hit itself instead of moving
            sides_[s].acted = true;
            if (live.actions < 200) live.actions++;
            live.protectStreak = 0;
            live.remove(Vol::Charging);
            live.remove(Vol::DestinyBond);
            note_.valid = false;
        }
        if (from == "move: Lunar Dance") mon->ppUsed.clear();
        if (from == "move: Healing Wish" || from == "move: Lunar Dance") live.healingWish = false;
        if (from == "confusion") { live.remove(Vol::LockedMove); sides_[s].copies = false; }
    } else if (cmd == "-crit") {
        strike_.crit = true;
    } else if (cmd == "faint") {
        mon->hp = 0;
        mon->fainted = true;
        rockCheck_[s] = -1;
        sides_[1 - s].live.remove(Vol::Trapped);
    } else if (cmd == "-status") {
        mon->status = statusFromId(arg(p, 3));
        mon->statusTurns = tagged(p, "[from] item: ") == "Toxic Orb" ? -1 : 0;   // it hurts for the first time next turn
        mon->resting = tagged(p, "[from] move: ") == "Rest";
    } else if (cmd == "-curestatus") {
        mon->status = Status::None;
        mon->statusTurns = 0;
    } else if (cmd == "-cureteam") {
        for (SeenMon& m : sides_[s].mons) m.status = Status::None;
        if (s != me_) for (Story& story : stories_) for (SeenMon& m : story.mons) m.status = Status::None;
        if (s != me_) mask_.before.status = mask_.zoroarkBefore.status = Status::None;
    } else if (cmd == "cant") {
        const std::string why = effectId(arg(p, 3));
        const bool truant = why == "truant", counted = sides_[s].acted && !sides_[s].copies;
        sides_[s].copies = false;
        if (truant) learnAbility(*mon, why);
        mon->loafs = !truant && why != "slp" && why != "frz" && why != "recharge";
        sides_[s].acted = true;
        if (!counted && live.actions < 200) live.actions++;   // Fake Out needs the first try, whether it worked or not
        live.protectStreak = 0;
        live.remove(Vol::DestinyBond);
        note_.valid = false;
        strike_ = {};
        live.remove(Vol::MustRecharge);
        live.remove(Vol::Charging);
        live.remove(Vol::LockedMove);
        if (why == "slp" || why == "frz") mon->statusTurns += why == "slp" && knownAbility(s) == "earlybird" ? 2 : 1;
    } else if (cmd == "-boost" || cmd == "-unboost") {
        const int d = std::atoi(arg(p, 4).c_str()) * (cmd == "-boost" ? 1 : -1);
        int8_t& b = live.boosts[statOf(arg(p, 3))];
        b = static_cast<int8_t>(std::clamp(b + d, -6, 6));
    } else if (cmd == "-setboost") {
        live.boosts[statOf(arg(p, 3))] = static_cast<int8_t>(std::atoi(arg(p, 4).c_str()));
    } else if (cmd == "-clearboost") {
        live.boosts = {};
    } else if (cmd == "-clearnegativeboost") {
        for (int8_t& b : live.boosts) b = std::max<int8_t>(b, 0);
    } else if (cmd == "-clearpositiveboost") {
        for (int8_t& b : live.boosts) b = std::min<int8_t>(b, 0);
    } else if (cmd == "-invertboost") {
        for (int8_t& b : live.boosts) b = static_cast<int8_t>(-b);
    } else if (cmd == "-copyboost") {
        live.boosts = sides_[1 - s].live.boosts;
    } else if (cmd == "-swapboost") {
        std::swap(live.boosts, sides_[1 - s].live.boosts);
    } else if (cmd == "-start") {
        if (startsWith(arg(p, 3), "ability: ")) learnAbility(*mon, effectId(arg(p, 3)));   // "ability: Flash Fire"
        onStart(p);
    } else if (cmd == "-end") {
        onEnd(p);
    } else if (cmd == "-activate") {
        const std::string id = effectId(arg(p, 3));
        const int move = dex_.moveIndex(id);
        if (move >= 0 && dex_.move(move).vol == Vol::PartialTrap) { live.add(Vol::PartialTrap); live.trapTurns = 5; }
        if (id == "gravity") broughtDown(live, sides_[s].lastMove);
        if (id == "trapped") live.add(Vol::Trapped);
        if (move >= 0 && dex_.move(move).stalling && lastMover_ == 1 - s) sides_[1 - s].live.remove(Vol::LockedMove);    // Protect stopped Outrage
        if (id == "skillswap" && !arg(p, 4).empty() && arg(p, 4)[0] != '[') {      // both abilities: what the user gets, and what it gives
            newAbility(*mon, toId(arg(p, 4)), toId(arg(p, 5)));
            live.remove(Vol::ProteanUsed);
            if (SeenMon* other = find(tagged(p, "[of] "))) { newAbility(*other, toId(arg(p, 5)), toId(arg(p, 4))); sides_[1 - s].live.remove(Vol::ProteanUsed); }
        }
        if (id == "quickclaw" || id == "custapberry" || id == "quickdraw") note_.valid = false;
        if (id == "dancer") sides_[s].copies = true;
        if (id == "spite") mon->ppUsed[toId(arg(p, 4))] += std::atoi(arg(p, 5).c_str());
        if (id == "cudchew") sides_[s].live.cudBerry = Item::Other;       // the next message is about a berry that it doesn't hold
        if (id == "leppaberry") { int& used = mon->ppUsed[toId(arg(p, 4))]; used = std::max(0, used - (knownAbility(s) == "ripen" ? 20 : 10)); }
        if (id == "mummy" || id == "lingeringaroma") {
            const std::string victim = arg(p, 4).empty() || arg(p, 4)[0] == '[' ? tagged(p, "[of] ") : arg(p, 4);
            if (SeenMon* touched = find(victim)) { newAbility(*touched, id, toId(tagged(p, "[ability] "))); sides_[sideOf(victim)].live.remove(Vol::ProteanUsed); }
        }
    } else if (cmd == "-singleturn") {
        const std::string id = effectId(arg(p, 3));
        const int move = dex_.moveIndex(id);
        if (move >= 0 && dex_.move(move).stalling) live.protectStreak++;
        if (id == "roost") live.add(Vol::Roost);     // it stands on the ground until the turn ends
    } else if (cmd == "-singlemove") {
        if (effectId(arg(p, 3)) == "destinybond") live.add(Vol::DestinyBond);
    } else if (cmd == "-fail") {
        const int last = dex_.moveIndex(sides_[s].lastMove);
        if (lastMover_ == s && last >= 0 && dex_.move(last).stalling) live.protectStreak = 0;
        if (lastMover_ == s) live.remove(Vol::LockedMove);
        if (lastMover_ == s && last >= 0 && dex_.move(last).healingWish) live.healingWish = false;
    } else if (cmd == "-immune" || cmd == "-miss") {
        const int user = cmd == "-miss" ? s : 1 - s;      // Outrage that does nothing doesn't go on
        if (lastMover_ == user) sides_[user].live.remove(Vol::LockedMove);
    } else if (cmd == "-anim") {
        live.remove(Vol::Charging);                  // Power Herb, sun or rain: it fires at once
    } else if (cmd == "-mustrecharge") {
        live.add(Vol::MustRecharge);
    } else if (cmd == "-prepare") {
        live.add(Vol::Charging);
    } else if (cmd == "-item") {
        // Trick and similar bring a new item. What it held during earlier hits was then never shown.
        const std::string from = tagged(p, "[from] ");
        if (!from.empty() && from != "ability: Frisk") {
            std::erase_if(mon->clues, [](const DamageClue& c) { return !c.item; });
            std::erase_if(mon->outcomes, [](const auto& c) { return !c->item; });
        }
        const bool swap = from == "move: Trick" || from == "move: Switcheroo";
        if (from == "ability: Harvest" || from == "move: Recycle") mon->lastItem.clear();
        if (sides_[1 - s].active >= 0) {
            SeenMon& across = sides_[1 - s].mons[sides_[1 - s].active];
            if (from == "ability: Pickup") across.lastItem.clear();
            if (from == "ability: Magician" || from == "ability: Pickpocket" || from == "move: Thief" || from == "move: Covet") {     // taken from the other one
                if (across.firstItem.empty() && !across.tradedOn) across.firstItem = toId(arg(p, 3));
                across.seen.item.clear();
                across.seen.itemGone = true;
                sides_[1 - s].live.add(Vol::Unburden);
            }
        }
        if (from.empty() || from == "ability: Frisk") learnItem(*mon, toId(arg(p, 3)));
        else {
            // What one of them gets now, the other one had until now.
            SideView& across = sides_[1 - s];
            if (swap && across.active >= 0) {
                SeenMon& giver = across.mons[across.active];
                if (giver.firstItem.empty() && (!giver.tradedOn || giver.tradedOn == turn_)) giver.firstItem = toId(arg(p, 3));
            }
            if (!mon->tradedOn) mon->tradedOn = turn_;
            if (swap && !mon->seen.itemGone) live.add(Vol::Unburden);
            mon->seen.item = toId(arg(p, 3));
        }
        mon->seen.itemGone = false;
        mon->seen.notChoice = false;          // it may have been swapped in by Trick
        mon->seen.notBoots = false;
        mon->seen.notBalloon = false;
        mon->seen.notItems.clear();
    } else if (cmd == "-enditem") {
        const std::string lost = toId(arg(p, 3)), how = tagged(p, "[from] ");
        const bool eaten = contains(p, "[eat]");
        if (live.cudBerry == Item::Other) {                              // Cud Chew: eaten again, whatever it holds now
            live.cudBerry = Item::None;
            live.cudTurns = 0;
            if (lost == "micleberry") live.add(Vol::Micle);
            return;
        }
        if (lost == "micleberry" && !eaten && how.empty()) { live.remove(Vol::Micle); return; }     // it did its work; eaten long ago
        if (eaten && lost == "micleberry") live.add(Vol::Micle);
        if (lost != "airballoon" && (how.empty() || how == "move: Fling" || how == "gem") && !contains(p, "[silent]")) {   // used up, not taken away
            mon->lastItem = lost;
            live.usedItem = true;
            const ItemData* berry = dex_.item(lost);
            if (berry && berry->berry && how.empty()) { live.cudBerry = berry->code; live.cudTurns = 2; }     // counts only with Cud Chew
        }
        if (!strike_.hits) strike_ = {};      // a berry or Focus Sash changes the damage that comes next
        for (DamageClue& clue : mon->clues) if (!clue.item) clue.item = toId(arg(p, 3));
        for (const auto& clue : mon->outcomes) if (!clue->item) clue->item = toId(arg(p, 3));
        learnItem(*mon, toId(arg(p, 3)));
        mon->seen.item.clear();
        mon->seen.itemGone = true;
        live.add(Vol::Unburden);              // counts only if it turns out to have that ability; see nameSlots
    } else if (cmd == "-ability") {
        const int index = dex_.speciesIndex(mon->seen.species);
        const std::string id = toId(arg(p, 3)), before = toId(arg(p, 4));
        if (!arg(p, 4).empty() && arg(p, 4)[0] != '[' && !tagged(p, "[from] ").empty()) {      // a move or Trace changed it
            newAbility(*mon, id, before);
            live.remove(Vol::ProteanUsed);
        } else if (mon->tempAbility.empty() && index >= 0 && contains(dex_.species(index).abilities, id)) mon->seen.ability = id;
        else if (tagged(p, "[from] ").empty() && id != "asone" && id != "unnerve" && dex_.speciesIndex(mon->seen.species) >= 0) mon->tempAbility = id;      // it can't have this by itself, but it does now
    } else if (cmd == "-endability") {
        live.add(Vol::GastroAcid);
        mon->loafs = false;
    } else if (cmd == "-terastallize") {
        mon->terastallized = true;
        mon->seen.tera = typeFromName(arg(p, 3));
        mon->tempTypes.clear();
        sides_[s].gimmickUsed = true;
    } else if (cmd == "-mega") {                   // "|-mega|p1a: Latios|Latios|Latiosite"
        sides_[s].gimmickUsed = true;
        learnItem(*mon, toId(arg(p, 4)));
        mon->tempTypes.clear();
        // Everything learned about its speed was about the old forme.
        note_.valid = false;
        mon->seen.minSpeed = 0;
        mon->seen.maxSpeed = 100000;
    } else if (cmd == "detailschange" || cmd == "-formechange") {
        const std::string species = toId(splitString(arg(p, 3), ',')[0]);
        const std::string temper = species == "cramorant" || species == "morpeko" ? "0" : species == "cramorantgulping" || species == "morpekohangry" ? "1" : species == "cramorantgorging" ? "2" : "";
        const int forme = dex_.speciesIndex(species);
        mon->tempTypes.clear();
        if (!temper.empty()) mon->stage = static_cast<uint8_t>(temper[0] - '0');
        else if (baseOf(species) == "castform" || baseOf(species) == "cherrim") {      // still the same Pokemon, but Castform's type follows the weather
            if (forme >= 0 && baseOf(species) == "castform") mon->tempTypes = {dex_.species(forme).types[0]};
        } else if (forme >= 0) mon->seen.species = species;
    } else if (cmd == "-transform") {
        if (const SeenMon* into = find(arg(p, 3))) { mon->tempSpecies = into->seen.species; live.boosts = sides_[1 - s].live.boosts; }
    }
}

void BattleView::setRequest(Json request) {
    whatStayedQuiet();
    request_ = std::move(request);
    const std::string& id = request_["side"]["id"].asString();
    if (!id.empty()) me_ = id == "p2" ? 1 : 0;
}

Mon BattleView::myMon(size_t index) const {
    const Json& j = request_["side"]["pokemon"][index];
    FullSet set;
    std::string species = toId(splitString(j["details"].asString(), ',')[0]);
    if (species == "morpekohangry") species = "morpeko";        // the same numbers; see Mon::stage
    auto baseOf = [&](const std::string& id) { const int i = dex_.speciesIndex(id); return i >= 0 ? dex_.species(i).base : id; };
    for (const FullSet& own : ownTeam_)
        if (baseOf(own.species) == baseOf(species)) set = own;   // natures and training for the other forme
    set.species = species;
    set.moves.clear();
    const SideView& mine = sides_[me_];
    for (const Json& m : j["moves"].items()) set.moves.push_back(m.asString());
    set.item = j["item"].asString();
    set.ability = j["ability"].isString() ? j["ability"].asString() : j["baseAbility"].asString();
    set.tera = typeFromName(j["teraType"].asString());
    Mon m = buildMon(dex_, set);
    // The request gives our exact numbers, so replace the computed ones.
    static const char* const names[] = {"atk", "def", "spa", "spd", "spe"};
    for (int i = 0; i < 5; i++) m.stats[i] = static_cast<int16_t>(j["stats"][names[i]].asInt(m.stats[i]));
    const auto condition = splitString(j["condition"].asString(), ' ');
    const size_t slash = condition[0].find('/');
    if (slash != std::string::npos) m.maxhp = static_cast<int16_t>(std::max(1, std::atoi(condition[0].c_str() + slash + 1)));
    m.hp = static_cast<int16_t>(std::atoi(condition[0].c_str()));
    // The request speaks of the usual forme, also while it is in another one.
    if (j["active"].asBool() && mine.active >= 0 && m.altSpecies >= 0 && dex_.species(m.altSpecies).id == mine.mons[mine.active].seen.species) {
        const int16_t hp = m.hp, maxhp = m.maxhp;
        changeForme(dex_, m);
        m.hp = hp;
        m.maxhp = maxhp;
    }
    if (condition.size() > 1 && condition[1] != "fnt") m.status = statusFromId(condition[1]);
    m.terastallized = !j["terastallized"].asString().empty();
    if (j["active"].asBool() && j["baseAbility"].isString() && j["baseAbility"].asString() != j["ability"].asString()) m.ownAbility = abilityFromId(j["baseAbility"].asString());

    // What only the log knows: PP, sleep turns and temporary types.
    const std::string name = j["ident"].asString().substr(std::min<size_t>(4, j["ident"].asString().size()));
    for (const SeenMon& seen : sides_[me_].mons) {
        if (!seen.revealed || seen.name != name) continue;
        m.statusTurns = static_cast<uint8_t>(std::clamp(seen.statusTurns, 0, 15));
        m.resting = seen.resting;
        m.timesHit = static_cast<uint8_t>(std::min(seen.timesHit, 6));
        m.stellarUsed = seen.stellarUsed;
        copyMemory(m, seen);
        m.abilityUsed = m.abilityUsed || seen.abilityUsed || m.ability == Ability::dauntlessshield || m.ability == Ability::intrepidsword;
        for (MoveSlot& slot : m.moves) {
            if (slot.id < 0) continue;
            auto used = seen.ppUsed.find(dex_.move(slot.id).id);
            if (used != seen.ppUsed.end()) slot.pp = static_cast<int8_t>(std::max(1, slot.pp - used->second));
        }
        if (!seen.tempTypes.empty()) {
            m.types[0] = seen.tempTypes[0];
            m.types[1] = seen.tempTypes.size() > 1 ? seen.tempTypes[1] : Type::None;
        }
    }
    return m;
}

std::vector<BattleView::Option> BattleView::options() const {
    std::vector<Option> out;
    const auto& team = request_["side"]["pokemon"].items();
    // "p1: Great Tusk" -> "Great Tusk"
    auto nameOf = [&](size_t i) { const std::string ident = team[i]["ident"].asString(); return ident.substr(std::min(ident.size(), ident.find(": ") + 2)); };
    if (preview()) {
        for (size_t i = 0; i < team.size(); i++) {
            std::string order = std::to_string(i + 1);
            for (size_t j = 0; j < team.size(); j++) if (j != i) order += std::to_string(j + 1);
            out.push_back({Choice::switchTo(static_cast<int>(i)), "team " + order, "lead with " + nameOf(i)});
        }
        return out;
    }
    const bool forced = request_["forceSwitch"][size_t{0}].asBool();
    const Json& active = request_["active"][size_t{0}];
    if (!forced) {
        const auto& moves = active["moves"].items();
        const Mon mine = myMon(0);
        std::string gimmick;                       // the word that goes after the move
        if (!active["canTerastallize"].asString().empty()) gimmick = " terastallize";
        if (active["canMegaEvo"].asBool()) gimmick = " mega";
        for (size_t i = 0; i < moves.size(); i++) {
            if (moves[i]["disabled"].asBool() || moves[i]["disabled"].isString()) continue;
            const std::string command = "move " + std::to_string(i + 1), name = moves[i]["move"].asString();
            const int id = dex_.moveIndex(moves[i]["id"].asString());
            int slot = -1;
            for (int k = 0; k < 4; k++) if (id >= 0 && mine.moves[k].id == id) slot = k;
            if (slot < 0) { out.push_back({moves[i]["id"].asString() == "recharge" ? Choice::pass() : Choice::struggle(), command, name}); continue; }
            out.push_back({Choice::move(slot), command, name});
            if (!gimmick.empty()) out.push_back({Choice::move(slot, true), command + gimmick, name + " and" + gimmick});
        }
    }
    if (forced || !active["trapped"].asBool()) {
        bool reviving = false;
        for (const Json& m : team) reviving |= m["reviving"].asBool();
        for (size_t i = 0; i < team.size() && i < 6; i++) {
            const bool fainted = team[i]["condition"].asString().find("fnt") != std::string::npos;
            if (team[i]["active"].asBool() || fainted != reviving) continue;
            out.push_back({Choice::switchTo(static_cast<int>(i)), "switch " + std::to_string(i + 1), (reviving ? "revive " : "switch to ") + nameOf(i)});
        }
    }
    if (out.empty()) out.push_back({Choice::pass(), "default", "no choice"});
    return out;
}

std::string BattleView::baseOf(const std::string& species) const {
    const int index = dex_.speciesIndex(species);
    return index >= 0 ? dex_.species(index).base : species;
}

std::vector<std::string> BattleView::theirSpecies() const {
    std::vector<std::string> out;
    if (me_ >= 0) for (const SeenMon& m : sides_[1 - me_].mons) out.push_back(m.seen.species);
    return out;
}

ChoiceList BattleView::expected(const State& world, const ChoiceList& legal, Rng& rng) const {
    ChoiceList out;
    if (preview()) {
        double left = rng.unit();
        const auto species = theirSpecies();
        for (Choice c : legal) {
            if (!c.isSwitch() || c.slot() >= static_cast<int>(species.size())) continue;
            const auto it = recall_.leads.find(baseOf(species[c.slot()]));
            if (it != recall_.leads.end() && (left -= it->second) < 0) { out.add(c); return out; }
        }
        return out;
    }
    const int ours = world.sides[0].active, theirs = world.sides[1].active;
    if (followHabits && ours >= 0 && theirs >= 0 && !world.sides[0].needSwitch && !world.sides[1].needSwitch)
        if (const Choice again = usualHere(world, legal, rng); !(again == Choice::pass())) { out.add(again); return out; }
    // A disguised Zoroark counts on not being recognized, so it seldom leaves, even when we could knock it out.
    if (mask_.possible && theirs >= 0 && theirs == zoroark_ && !world.sides[0].needSwitch && !world.sides[1].needSwitch && rng.unit() < kStaysDisguised) {
        for (Choice c : legal) if (!c.isSwitch()) out.add(c);
        return out;
    }
    if (!oldHabits || !recall_.turns || ours < 0 || theirs < 0 || world.sides[0].needSwitch || world.sides[1].needSwitch) return out;
    auto wants = [&](Choice c, const std::string& action) {
        if (action == "switch") return c.isSwitch();
        return c.isMove() && c.code != Choice::kStruggle && dex_.move(world.sides[1].mon().moves[c.slot()].id).id == action;
    };
    // The same two Pokemon faced each other before: once is a weak hint, five times a habit.
    // When the bot played itself twice with the same teams, it repeated its choice half the time.
    const auto it = recall_.actions.find({dex_.species(world.sides[0].mon().species).base, dex_.species(world.sides[1].mon().species).base});
    if (it != recall_.actions.end()) {
        int total = 0;
        for (const auto& [action, times] : it->second) total += times;
        if (rng.unit() < total / (total + 5.0)) {
            int pick = rng.below(total);
            for (const auto& [action, times] : it->second) {
                if ((pick -= times) >= 0) continue;
                for (Choice c : legal) if (wants(c, action)) out.add(c);
                return out;
            }
        }
    }
    // Otherwise go by how often this player switches at all. One or two games say little about that.
    if (recall_.games >= 3 && rng.unit() < 0.5 * recall_.turns / (recall_.turns + 60.0)) {
        const bool switches = rng.unit() * recall_.turns < recall_.switches;
        for (Choice c : legal) if (c.isSwitch() == switches) out.add(c);
    }
    return out;
}

// Adds the set we saw earlier to what this battle shows. Each part may have changed, so each is
// kept only some of the time, and parts that this battle contradicts are left out.
Evidence BattleView::withRecall(const Evidence& seen, Rng& rng) const {
    const auto it = recall_.sets.find(baseOf(seen.species));
    if (it == recall_.sets.end()) return seen;
    const Recall::Set& known = it->second[static_cast<size_t>(rng.below(static_cast<int>(it->second.size())))];
    const Evidence& old = known.seen;
    Recall::Keep keep = known.keep;
    Evidence out = seen;

    // A move that doesn't fit any more, or another item, shows that the set was changed.
    int differences = !out.item.empty() && !old.item.empty() && out.item != old.item;
    if (old.moves.size() == 4) for (const std::string& move : seen.moves) differences += !contains(old.moves, move);
    for (int i = 0; i < differences; i++) { keep.item *= 0.7; keep.tera *= 0.7; keep.moves *= 0.7; }

    for (const std::string& move : old.moves)
        if (out.moves.size() < 4 && !contains(out.moves, move) && rng.unit() < keep.moves) out.moves.push_back(move);
    const ItemData* held = dex_.item(old.item);
    const bool impossible = held && !seen.mayHold(*held);
    if (out.item.empty() && !impossible && rng.unit() < keep.item) out.item = old.item;
    if (out.ability.empty() && rng.unit() < keep.item) out.ability = old.ability;
    if (out.tera == Type::None && rng.unit() < keep.tera) out.tera = old.tera;
    return out;
}

// Who sets Stealth Rock now that the Pokemon that did it was replaced? -1 = nobody we can name.
int BattleView::newRocksUser(const SetPredictor& sets, Rng& rng) const {
    if (rng.unit() >= recall_.rocksMoved) return -1;
    const SideView& theirs = sides_[1 - me_];
    std::vector<double> weights;
    double total = 0;
    for (const SeenMon& m : theirs.mons) {
        if (contains(m.seen.moves, "stealthrock")) return -1;
        weights.push_back(m.seen.moves.size() < 4 ? sets.moveShare(m.seen.species, "stealthrock") : 0);
        total += weights.back();
    }
    double left = rng.unit() * total;
    for (size_t i = 0; i < weights.size(); i++) if (weights[i] > 0 && (left -= weights[i]) < 0) return static_cast<int>(i);
    return -1;
}

// One side that we only watch: revealed facts, plus guesses for the rest. known(i) says what we
// know about the set of Pokemon i.
std::vector<std::string> BattleView::guessesFor(const Mon& mon) const {
    const std::string name = dex_.species(mon.species).base + ":";
    std::vector<std::string> out = {name + "item" + std::to_string(static_cast<int>(mon.item)), name + "tera" + std::to_string(static_cast<int>(mon.teraType))};
    for (const MoveSlot& move : mon.moves) if (move.id >= 0) out.push_back(name + dex_.move(move.id).id);
    return out;
}

// Draws a few sets and keeps one, more often those that explain what they did before.
Mon BattleView::withClues(const Mon& first, const std::function<Mon()>& another, Rng& rng) const {
    const auto& clues = skill_.clues();
    std::array<Mon, 4> tries;
    std::array<double, 4> weight{};
    double total = 0;
    for (size_t i = 0; i < tries.size(); i++) {
        tries[i] = i ? another() : first;
        double support = 0;
        for (const std::string& guess : guessesFor(tries[i])) if (const auto clue = clues.find(guess); clue != clues.end()) support += clue->second;
        total += weight[i] = std::exp(followClues * support);
    }
    double left = rng.unit() * total;
    for (size_t i = 0; i < tries.size(); i++) if ((left -= weight[i]) < 0) return tries[i];
    return first;
}

void BattleView::fillHidden(Side& side, const SideView& view, const SetPredictor& sets, Rng& rng, const std::function<Evidence(size_t)>& known) const {
    size_t slot = 0;
    const bool clued = followClues > 0 && &view == &sides_[1 - std::max(0, me_)] && !skill_.clues().empty();
    for (size_t i = 0; i < view.mons.size(); i++) {
        const bool isActive = static_cast<int>(i) == view.active;
        if (slot >= 6) { if (!isActive) continue; slot = 5; }
        const SeenMon& seen = view.mons[i];
        Evidence evidence = known(i);
        if (!seen.tempSpecies.empty()) { evidence = Evidence{}; evidence.species = seen.tempSpecies; }
        const bool explained = studied_ && !seen.likelySets.empty() && seen.tempSpecies.empty();
        auto guess = [&] {
            if (!explained) return buildMon(dex_, sets.sample(evidence, rng));
            const size_t at = static_cast<size_t>(rng.below(static_cast<int>(seen.likelySets.size())));
            Mon mon = buildMon(dex_, seen.likelySets[at]);
            // What keeps going wrong will probably go wrong again: after once in half of the worlds, after twice in two thirds.
            for (const auto& [move, odd] : seen.likelyOdd[at]) {
                if (rng.unit() >= odd.times / (odd.times + 1.0)) continue;
                mon.oddMove = static_cast<int16_t>(move);
                mon.odd = odd.effect;
                mon.oddDamage = static_cast<uint16_t>(std::lround(4096 * odd.damage));
                break;
            }
            return mon;
        };
        Mon m = guess();
        if (clued && !seen.fainted) m = withClues(m, guess, rng);
        const double hp = seen.rested && m.ability == Ability::regenerator ? std::min(1.0, seen.hp + 1.0 / 3) : seen.hp;
        m.hp = static_cast<int16_t>(seen.fainted ? 0 : std::max(1.0, std::round(hp * m.maxhp)));
        m.status = seen.status;
        m.statusTurns = static_cast<uint8_t>(std::clamp(seen.statusTurns, 0, 15));
        m.resting = seen.resting;
        m.terastallized = seen.terastallized;
        m.timesHit = static_cast<uint8_t>(std::min(seen.timesHit, 6));
        m.stellarUsed = seen.stellarUsed;
        if (seen.revealed) copyMemory(m, seen);
        m.abilityUsed = m.abilityUsed || seen.abilityUsed || (seen.revealed && (m.ability == Ability::dauntlessshield || m.ability == Ability::intrepidsword));
        for (MoveSlot& x : m.moves) {
            if (x.id < 0) continue;
            auto used = seen.ppUsed.find(dex_.move(x.id).id);
            if (used == seen.ppUsed.end()) continue;
            // An empty move can't be chosen any more. More uses than it has PP means we counted wrong, so then it may still work.
            const int left = x.pp - used->second;
            x.pp = static_cast<int8_t>(left < 0 ? 1 : left);
        }
        if (!seen.tempTypes.empty()) {
            m.types[0] = seen.tempTypes[0];
            m.types[1] = seen.tempTypes.size() > 1 ? seen.tempTypes[1] : Type::None;
        }
        if (isActive && !seen.tempAbility.empty()) {
            m.ownAbility = m.ability;
            m.ability = abilityFromId(seen.tempAbility);
        }
        if (m.ability == Ability::truant) m.stage = isActive && seen.loafs;
        else if (m.ownAbility == Ability::truant) m.stage = 0;
        side.mons[slot] = m;
        if (isActive && !preview()) side.active = static_cast<int8_t>(slot);
        slot++;
    }
}

// What the log says about a Pokemon and its abilities that work in stages.
void BattleView::copyMemory(Mon& mon, const SeenMon& seen) const {
    mon.gender = seen.gender;
    mon.stage = mon.ability == Ability::truant ? seen.loafs : seen.stage;
    if (const ItemData* last = dex_.item(seen.lastItem)) { mon.lastItem = last->code; mon.lastBerry = last->berry; }
}

// Moves are remembered by name; translate them into this world's slots.
void BattleView::nameSlots(Side& side, const SideView& view) const {
    side.lastMove = side.encoreMove = side.disabledMove = side.choiceLock = -1;
    side.needSwitch = false;
    if (side.active < 0) return;
    const Mon& mon = side.mon();
    for (int i = 0; i < 4; i++) {
        if (mon.moves[i].id < 0) continue;
        const std::string& id = dex_.move(mon.moves[i].id).id;
        if (id == view.lastMove) side.lastMove = static_cast<int8_t>(i);
        if (id == view.encoreMove) side.encoreMove = static_cast<int8_t>(i);
        if (id == view.disabledMove) side.disabledMove = static_cast<int8_t>(i);
    }
    if (mon.item == Item::choiceband || mon.item == Item::choicescarf || mon.item == Item::choicespecs || mon.ability == Ability::gorillatactics) side.choiceLock = side.lastMove;
    if (mon.ability != Ability::unburden) side.remove(Vol::Unburden);
    if (mon.ability != Ability::cudchew || side.cudBerry == Item::Other) { side.cudBerry = Item::None; side.cudTurns = 0; }
    if (side.has(Vol::Encore) && side.encoreMove < 0) side.remove(Vol::Encore);
    if ((side.has(Vol::LockedMove) || side.has(Vol::Charging)) && side.lastMove < 0) { side.remove(Vol::LockedMove); side.remove(Vol::Charging); }
    if (side.has(Vol::Substitute)) side.subHp = std::max<int16_t>(1, mon.maxhp / 4);
    if (side.wishHp < 0) {
        const std::string wisher = baseOf(view.mons[static_cast<size_t>(-1 - side.wishHp)].seen.species);
        side.wishHp = mon.maxhp / 2;
        for (const Mon& m : side.mons) if (m.species >= 0 && dex_.species(m.species).base == wisher) side.wishHp = m.maxhp / 2;
    }
    side.movedThisTurn = view.acted;
}

FrameworkChances BattleView::studyTeam(const Frameworks& frameworks) {
    if (me_ < 0) return {};
    std::vector<Evidence*> team;
    for (SeenMon& mon : sides_[1 - me_].mons) team.push_back(&mon.seen);
    return frameworks.study(team);
}

State BattleView::sampleWatched(const SetPredictor& sets, Rng& rng, const std::function<Evidence(int, size_t)>& known) const {
    State s;
    for (int k = 0; k < 2; k++) {
        Side& side = s.sides[k];
        side = sides_[k].live;
        side.active = -1;
        fillHidden(side, sides_[k], sets, rng, [&](size_t i) { return known(k, i); });
        side.gimmickUsed = sides_[k].gimmickUsed;
        nameSlots(side, sides_[k]);
        side.futureSource = static_cast<int8_t>(std::clamp<int>(side.futureSource, 0, 5));
        side.movedThisTurn = false;
    }
    setField(s);
    return s;
}

void BattleView::setField(State& s) const {
    s.weather = weather_;
    s.weatherTurns = static_cast<uint8_t>(weatherTurns_);
    s.terrain = terrain_;
    s.terrainTurns = static_cast<uint8_t>(terrainTurns_);
    s.trickRoom = static_cast<uint8_t>(trickRoom_);
    s.gravity = static_cast<uint8_t>(gravity_);
    s.magicRoom = static_cast<uint8_t>(magicRoom_);
    settleItems(s);
}

State BattleView::sampleWorld(const SetPredictor& sets, Rng& rng) const {
    State s;
    const SideView& mine = sides_[me_];
    // It may be a disguised Zoroark, so in some of the worlds it is.
    const bool masked = studied_ && mask_.possible && !mask_.other.mons.empty() && rng.unit() < mask_.chance;
    const SideView& theirs = masked ? mask_.other : sides_[1 - me_];
    const auto& team = request_["side"]["pokemon"].items();

    // --- Our side: known exactly ---
    Side& a = s.sides[0];
    a = mine.live;
    a.active = -1;
    for (size_t i = 0; i < team.size() && i < 6; i++) {
        a.mons[i] = myMon(i);
        if (team[i]["active"].asBool() && !preview()) a.active = static_cast<int8_t>(i);
    }
    a.gimmickUsed = mine.gimmickUsed;

    // --- Their side: revealed facts plus guesses ---
    Side& b = s.sides[1];
    b = theirs.live;
    b.active = -1;
    const int rocksUser = recall_.rocksMoved > 0 ? newRocksUser(sets, rng) : -1;
    fillHidden(b, theirs, sets, rng, [&](size_t i) {
        const Evidence& seen = theirs.mons[i].seen;
        Evidence evidence = recall_.sets.empty() ? seen : withRecall(seen, rng);
        if (static_cast<int>(i) == rocksUser && evidence.moves.size() < 4 && !contains(evidence.moves, "stealthrock")) evidence.moves.push_back("stealthrock");
        return evidence;
    });
    b.gimmickUsed = theirs.gimmickUsed;

    nameSlots(a, mine);
    nameSlots(b, theirs);
    a.futureSource = b.futureSource = 0;
    if (a.futureTurns) a.futureSource = static_cast<int8_t>(std::clamp<int>(mine.live.futureSource, 0, 5));
    if (b.futureTurns) {   // our own slots move around in the request, so look the source up by name
        const int source = theirs.live.futureSource;
        for (size_t i = 0; i < team.size() && source >= 0 && source < static_cast<int>(mine.mons.size()); i++)
            if (team[i]["ident"].asString().substr(4) == mine.mons[source].name) b.futureSource = static_cast<int8_t>(i);
    }

    if (!preview() && a.active >= 0) {
        // The server tells us which moves are blocked right now.
        for (const Json& m : request_["active"][size_t{0}]["moves"].items())
            for (MoveSlot& x : a.mon().moves)
                if (x.id >= 0 && dex_.move(x.id).id == m["id"].asString() && m["disabled"].asBool()) x.disabled = true;
    }
    setField(s);

    if (request_["forceSwitch"][size_t{0}].asBool()) {
        a.needSwitch = true;
        const bool pivoting = a.active >= 0 && a.mon().alive();
        s.turnOpen = pivoting;
        if (!pivoting && b.active >= 0 && !b.mon().alive() && b.aliveCount() > 0) b.needSwitch = true;
        if (pivoting && !theirs.acted && b.active >= 0 && b.mon().alive()) {
            // They have already chosen a move that we have not seen: guess one.
            int moves[4], n = 0;
            for (int i = 0; i < 4; i++) if (b.mon().moves[i].id >= 0 && (b.choiceLock < 0 || b.choiceLock == i)) moves[n++] = i;
            if (n) { s.pendingSide = 1; s.pending = Choice::move(moves[rng.below(n)]); }
        }
    }
    if (!s.turnOpen) a.movedThisTurn = b.movedThisTurn = false;
    return s;
}

State BattleView::disguise(const State& world, const SetPredictor& sets, Rng& rng) const {
    State out = world;
    for (Mon& mon : out.sides[0].mons) {
        if (mon.species < 0 || !mon.alive()) continue;
        const Mon real = mon;
        const std::string base = dex_.species(real.species).base;
        const SeenMon* seen = nullptr;
        for (const SeenMon& m : sides_[me_].mons) if (baseOf(m.seen.species) == base) seen = &m;
        if (!seen || !seen->tempSpecies.empty()) continue;
        Evidence evidence = seen->seen;
        evidence.species = dex_.species(real.species).id;
        mon = buildMon(dex_, sets.sample(evidence, rng));
        // A move of the real set stays in its place, because the position names moves by their place.
        std::array<MoveSlot, 4> moves{};
        std::vector<MoveSlot> others;
        for (const MoveSlot& slot : mon.moves) {
            if (slot.id < 0) continue;
            const auto same = std::find_if(real.moves.begin(), real.moves.end(), [&](const MoveSlot& r) { return r.id == slot.id; });
            if (same != real.moves.end()) moves[static_cast<size_t>(same - real.moves.begin())] = *same;
            else others.push_back(slot);
        }
        for (MoveSlot& slot : moves) if (slot.id < 0 && !others.empty()) { slot = others.back(); others.pop_back(); }
        mon.moves = moves;
        mon.hp = static_cast<int16_t>(std::max(1, static_cast<int>(real.hp) * mon.maxhp / real.maxhp));
        mon.status = real.status;
        mon.statusTurns = real.statusTurns;
        mon.resting = real.resting;
        mon.terastallized = real.terastallized;
        mon.timesHit = real.timesHit;
        mon.stellarUsed = real.stellarUsed;
        mon.abilityUsed = real.abilityUsed;
        mon.stage = real.stage;
        mon.gender = real.gender;
        mon.lastItem = real.lastItem;
        mon.lastBerry = real.lastBerry;
        mon.types[0] = real.types[0];
        mon.types[1] = real.types[1];
    }
    Side& side = out.sides[0];
    if (side.active >= 0) {
        const Item item = side.mon().item;
        side.choiceLock = item == Item::choiceband || item == Item::choicescarf || item == Item::choicespecs || side.mon().ability == Ability::gorillatactics ? side.lastMove : int8_t{-1};
    }
    return out;
}
