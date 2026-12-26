// Static game data (species, moves, items, type chart), loaded from data/<mod>/.
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "rules.h"

std::string toId(std::string_view text);   // "Great Tusk" -> "greattusk", as Showdown does

enum class Type : uint8_t {
    Normal, Fire, Water, Electric, Grass, Ice, Fighting, Poison, Ground, Flying, Psychic,
    Bug, Rock, Ghost, Dragon, Dark, Steel, Fairy, Stellar, None
};
constexpr int kTypeCount = 20;
Type typeFromName(std::string_view name);
const char* typeName(Type t);

enum class Category : uint8_t { Physical, Special, Status };
enum class Status : uint8_t { None, Burn, Paralysis, Poison, Toxic, Sleep, Freeze };
enum class Weather : uint8_t { None, Sun, Rain, Sand, Snow, HarshSun, HeavyRain, StrongWinds };
enum class Terrain : uint8_t { None, Electric, Grassy, Misty, Psychic };
Status statusFromId(std::string_view id);
Weather weatherFromId(std::string_view id);
Terrain terrainFromId(std::string_view id);

// Boost slots. The first five double as indexes into Mon::stats.
enum Stat { ATK, DEF, SPA, SPD, SPE, ACC, EVA };
constexpr int kBoosts = 7;

// Every ability of the game, whatever is legal at the moment, and the items the simulator treats
// specially. Other items are Other: they have a name in the dex, but no effect in a simulated battle.
#define OUBOT_ABILITIES(X) \
    X(adaptability) X(aerilate) X(airlock) X(analytic) X(auraguard) X(aromaveil) X(arenatrap) X(armortail) X(battlearmor) X(beadsofruin) X(beastboost) \
    X(berserk) X(blaze) X(bulletproof) X(chillingneigh) X(chlorophyll) X(clearbody) X(cloudnine) X(comatose) X(competitive) \
    X(contrary) X(corrosion) X(cudchew) X(cursedbody) X(dauntlessshield) X(dazzling) X(defeatist) X(defiant) X(disguise) X(dragonize) X(dragonsmaw) \
    X(drizzle) X(drought) X(dryskin) X(eartheater) X(eelevate) X(electricsurge) X(embodyaspectcornerstone) X(embodyaspecthearthflame) \
    X(embodyaspectteal) X(embodyaspectwellspring) X(fairyaura) X(filter) X(firemane) X(flamebody) X(flashfire) X(fluffy) X(fullmetalbody) X(furcoat) \
    X(galewings) X(galvanize) X(goodasgold) X(gooey) X(grassysurge) X(grimneigh) X(guarddog) X(guts) X(hadronengine) X(heatproof) X(heavymetal) \
    X(hospitality) X(hugepower) X(hustle) X(hydration) X(hypercutter) X(icebody) X(iceface) X(icescales) X(immunity) X(infiltrator) X(innerfocus) X(insomnia) \
    X(intimidate) X(intrepidsword) X(ironbarbs) X(ironfist) X(justified) X(keeneye) X(klutz) X(levitate) X(libero) X(lightningrod) X(limber) \
    X(liquidvoice) X(longreach) X(magicbounce) X(magicguard) X(magnetpull) X(marvelscale) X(megalauncher) X(megasol) X(minus) X(mirrorarmor) X(mistysurge) \
    X(moldbreaker) X(motordrive) X(moxie) X(multiscale) X(myceliummight) X(naturalcure) X(neuroforce) X(neutralizinggas) X(noguard) \
    X(oblivious) X(opportunist) X(orichalcumpulse) X(overcoat) X(overgrow) X(owntempo) X(parentalbond) X(pastelveil) X(piercingdrill) X(pixilate) X(plus) X(poisonheal) \
    X(poisonpoint) X(poisonpuppeteer) X(poisontouch) X(prankster) X(pressure) X(prismarmor) X(protean) X(protosynthesis) X(psychicsurge) X(punkrock) \
    X(purepower) X(purifyingsalt) X(quarkdrive) X(queenlymajesty) X(quickfeet) X(reckless) X(refrigerate) X(regenerator) X(rockhead) \
    X(rockypayload) X(roughskin) X(sandforce) X(sandrush) X(sandstream) X(sapsipper) X(scrappy) X(mindseye) X(serenegrace) X(shadowshield) \
    X(shadowtag) X(sharpness) X(shedskin) X(sheerforce) X(shellarmor) X(shielddust) X(simple) X(skilllink) X(slowstart) X(slushrush) X(sniper) \
    X(snowwarning) X(solarpower) X(solidrock) X(soundproof) X(specialorder) X(speedboost) X(spicyspray) X(stamina) X(stancechange) X(static_) X(steelworker) X(steelyspirit) X(stickyhold) \
    X(stormdrain) X(strongjaw) X(sturdy) X(suctioncups) X(supremeoverlord) X(surgesurfer) X(swarm) X(sweetveil) X(swiftswim) X(swordofruin) \
    X(synchronize) X(tabletsofruin) X(tanglinghair) X(technician) X(terashell) X(teravolt) X(thermalexchange) X(thickfat) X(tintedlens) X(torrent) X(toughclaws) \
    X(toxicboost) X(toxicchain) X(toxicdebris) X(transistor) X(triage) X(turboblaze) X(unaware) X(unburden) X(unseenfist) X(vesselofruin) \
    X(vitalspirit) X(voltabsorb) X(waterabsorb) X(waterbubble) X(watercompaction) X(waterveil) X(weakarmor) X(wellbakedbody) X(whitesmoke) X(windrider) X(wonderguard) \
    X(baddreams) X(battlebond) X(bigpecks) X(download) X(leafguard) X(liquidooze) X(magician) X(pickpocket) X(raindish) X(trace) X(angershell) X(sandveil) \
    X(aftermath) X(angerpoint) X(anticipation) X(asoneglastrier) X(asonespectrier) X(aurabreak) X(ballfetch) X(battery) X(cheekpouch) X(colorchange) X(commander) \
    X(compoundeyes) X(costar) X(cottondown) X(curiousmedicine) X(cutecharm) X(damp) X(dancer) X(darkaura) X(deltastream) X(desolateland) X(earlybird) \
    X(effectspore) X(electromorphosis) X(emergencyexit) X(flareboost) X(flowergift) X(flowerveil) X(forecast) X(forewarn) X(friendguard) X(frisk) X(gluttony) \
    X(gorillatactics) X(grasspelt) X(gulpmissile) X(harvest) X(healer) X(honeygather) X(hungerswitch) X(illuminate) X(illusion) X(imposter) X(innardsout) \
    X(lightmetal) X(lingeringaroma) X(magmaarmor) X(merciless) X(mimicry) X(moody) X(multitype) X(mummy) X(normalize) X(perishbody) X(pickup) \
    X(powerconstruct) X(powerofalchemy) X(powerspot) X(primordialsea) X(propellertail) X(quickdraw) X(rattled) X(receiver) X(ripen) X(rivalry) X(rkssystem) \
    X(runaway) X(sandspit) X(schooling) X(screencleaner) X(seedsower) X(shieldsdown) X(snowcloak) X(soulheart) X(stakeout) X(stall) X(stalwart) \
    X(steadfast) X(steamengine) X(stench) X(superluck) X(supersweetsyrup) X(symbiosis) X(tangledfeet) X(telepathy) X(teraformzero) X(terashift) X(truant) \
    X(unnerve) X(victorystar) X(wanderingspirit) X(wimpout) X(windpower) X(wonderskin) X(zenmode) X(zerotohero)

#define OUBOT_ITEMS(X) \
    X(airballoon) X(assaultvest) X(blacksludge) X(boosterenergy) X(brightpowder) X(chestoberry) X(choiceband) X(choicescarf) X(choicespecs) \
    X(clearamulet) X(covertcloak) X(damprock) X(electricseed) X(eviolite) X(expertbelt) X(flameorb) X(focussash) X(grassyseed) X(heatrock) \
    X(heavydutyboots) X(icyrock) X(ironball) X(leftovers) X(lifeorb) X(lightball) X(lightclay) X(loadeddice) X(lumberry) X(mentalherb) X(mistyseed) \
    X(muscleband) X(powerherb) X(protectivepads) X(psychicseed) X(punchingglove) X(redcard) X(rockyhelmet) X(safetygoggles) X(scopelens) X(shedshell) \
    X(shellbell) X(sitrusberry) X(smoothrock) X(souldew) X(terrainextender) X(throatspray) X(toxicorb) X(utilityumbrella) X(weaknesspolicy) \
    X(whiteherb) X(widelens) X(wiseglasses) X(cornerstonemask) X(hearthflamemask) X(wellspringmask) \
    X(silkscarf) X(charcoal) X(mysticwater) X(magnet) X(miracleseed) X(nevermeltice) X(blackbelt) X(poisonbarb) X(softsand) \
    X(sharpbeak) X(twistedspoon) X(silverpowder) X(hardstone) X(spelltag) X(dragonfang) X(blackglasses) X(metalcoat) X(fairyfeather) \
    X(chilanberry) X(occaberry) X(passhoberry) X(wacanberry) X(rindoberry) X(yacheberry) X(chopleberry) X(kebiaberry) X(shucaberry) \
    X(cobaberry) X(payapaberry) X(tangaberry) X(chartiberry) X(kasibberry) X(habanberry) X(colburberry) X(babiriberry) X(roseliberry) \
    X(custapberry) X(ejectbutton) X(ejectpack) X(mirrorherb) X(quickclaw) X(razorclaw) X(stickybarb) \
    X(abilityshield) X(absorbbulb) X(adrenalineorb) X(apicotberry) X(aspearberry) X(bigroot) X(bindingband) X(blunderpolicy) X(cellbattery) \
    X(cheriberry) X(enigmaberry) X(figyberry) X(floatstone) X(focusband) X(ganlonberry) X(gripclaw) X(jabocaberry) X(keeberry) X(kingsrock) \
    X(laggingtail) X(lansatberry) X(leppaberry) X(liechiberry) X(luminousmoss) X(marangaberry) X(metronome) X(micleberry) X(normalgem) \
    X(oranberry) X(pechaberry) X(persimberry) X(petayaberry) X(powerweight) X(rawstberry) X(ringtarget) X(roomservice) X(rowapberry) \
    X(salacberry) X(snowball) X(starfberry) X(zoomlens) X(redorb) X(blueorb)

#define X(name) name,
enum class Ability : uint16_t { None, Other, OUBOT_ABILITIES(X) };
enum class Item : uint8_t { None, Other, OUBOT_ITEMS(X) };
#undef X
Ability abilityFromId(std::string_view id);
Item itemFromId(std::string_view id);
const char* abilityId(Ability a);
const char* itemId(Item i);

// Conditions attached to the active Pokemon, removed when it leaves.
enum class Vol : uint8_t {
    None, Substitute, LeechSeed, Confusion, Taunt, Encore, Disable, Yawn, LockedMove, MustRecharge, Charging,
    Protect, SpikyShield, BanefulBunker, BurningBulwark, SilkTrap, KingsShield, Endure, Flinch, PartialTrap, SaltCure, FlashFire,
    Paradox, Unburden, NoRetreat, GlaiveRush, DestinyBond, Charge, FocusEnergy, Perish, MagnetRise, HealBlock, ThroatChop,
    TarShot, SyrupBomb, Ingrain, AquaRing, Curse, SmackDown, ProteanUsed, TypeChanged, Torment, Roost, Micle, GastroAcid, Trapped, Attract, Count
};
Vol volFromId(std::string_view id);

enum MoveFlag : uint32_t {
    F_CONTACT = 1u << 0, F_PROTECT = 1u << 1, F_BYPASSSUB = 1u << 2, F_SOUND = 1u << 3, F_BULLET = 1u << 4, F_PUNCH = 1u << 5,
    F_BITE = 1u << 6, F_SLICING = 1u << 7, F_WIND = 1u << 8, F_PULSE = 1u << 9, F_POWDER = 1u << 10, F_REFLECTABLE = 1u << 11,
    F_HEAL = 1u << 12, F_CHARGE = 1u << 13, F_FUTURE = 1u << 14, F_CANTUSETWICE = 1u << 15, F_DEFROST = 1u << 16, F_GRAVITY = 1u << 17, F_DANCE = 1u << 18,   // F_GRAVITY: a jump, which Gravity forbids
};

// Moves whose behaviour is not described by the data fields below.
#define OUBOT_SPECIAL_MOVES(X) \
    X(acrobatics) X(avalanche) X(barbbarrage) X(bellydrum) X(bodypress) X(boltbeak) X(brine) X(clangoroussoul) X(clearsmog) \
    X(collisioncourse) X(counter) X(courtchange) X(curse) X(defog) X(direclaw) X(doubleshock) X(dragonenergy) X(electrodrift) X(electroball) \
    X(electroshot) X(encore) X(endeavor) X(eruption) X(expandingforce) X(facade) X(fakeout) X(filletaway) X(finalgambit) X(firstimpression) X(fishiousrend) X(flowertrick) \
    X(focuspunch) X(foulplay) X(freezedry) X(fusionbolt) X(fusionflare) X(grassknot) X(gravapple) X(growth) X(gyroball) X(haze) X(healbell) X(heatcrash) X(heavyslam) X(hex) X(hurricane) X(blizzard) \
    X(icespinner) X(infernalparade) X(ivycudgel) X(knockoff) X(lastrespects) X(leechseed) X(lowkick) X(meteorbeam) X(mirrorcoat) X(moonlight) X(morningsun) \
    X(mortalspin) X(painsplit) X(partingshot) X(perishsong) X(photongeyser) X(poltergeist) X(populationbomb) X(powertrip) X(psyblade) X(psychup) \
    X(psychicnoise) X(ragefist) X(ragingbull) X(rapidspin) X(recover) X(rest) X(retaliate) X(revelationdance) X(revivalblessing) X(risingvoltage) X(roost) X(ruination) X(saltcure) X(shoreup) X(sleeptalk) \
    X(solarbeam) X(solarblade) X(spitup) X(steelroller) X(stoneaxe) X(ceaselessedge) X(storedpower) X(strengthsap) X(suckerpunch) \
    X(superfang) X(naturesmadness) X(switcheroo) X(synthesis) X(temperflare) X(stompingtantrum) X(terablast) X(terastarstorm) X(thunder) X(thunderclap) X(throatchop) X(tidyup) \
    X(transform) X(trick) X(tripleaxel) X(triattack) X(upperhand) X(venoshock) X(waterspout) X(weatherball) X(wish) X(grassyglide) \
    X(hydrosteam) X(hardpress) X(crushgrip) X(flail) X(reversal) X(payback) X(assurance) X(takeheart) X(aromatherapy) X(shellsidearm) X(burningjealousy) X(alluringvoice) X(struggle) \
    X(beatup) X(diamondstorm) X(fling) X(junglehealing) X(lunarblessing) X(skillswap) X(stockpile) X(ficklebeam) \
    X(worryseed) X(simplebeam) X(entrainment) X(doodle) X(roleplay) X(soak) X(magicpowder) X(corrosivegas) X(thief) X(covet) X(dreameater) X(terrainpulse) X(surf) X(dive) X(aurawheel) X(sheercold) X(fissure) X(guillotine) X(horndrill) \
    X(purify) X(sparklingaria) X(wakeupslap) X(smellingsalts) X(spite) X(flyingpress)
#define X(name) name,
enum class Special : uint8_t { None, OUBOT_SPECIAL_MOVES(X) };
#undef X

enum class SideCond : uint8_t { None, StealthRock, Spikes, ToxicSpikes, StickyWeb, Reflect, LightScreen, AuroraVeil, Tailwind, Safeguard, Mist };

using Boosts = std::array<int8_t, kBoosts>;

struct SecondaryEffect {
    int chance = 100;
    Status status = Status::None;
    Vol vol = Vol::None;
    bool hasBoosts = false, hasSelfBoosts = false;
    Boosts boosts{}, selfBoosts{};
};

struct MoveData {
    std::string id, name;
    Special special = Special::None;
    Type type = Type::Normal;
    Category category = Category::Status;
    int bp = 0;
    int accuracy = 0;                 // 0 = never misses
    int priority = 0;
    int pp = 5;                       // after PP Ups
    int critStage = 1;
    uint32_t flags = 0;
    bool willCrit = false, targetsSelf = false, targetsFoeSide = false, targetsField = false, forceSwitch = false, stalling = false, breaksProtect = false;
    bool ignoreAbility = false, ignoreDefBoosts = false, sleepUsable = false, crash = false, mindBlown = false, sheerForce = false, thaws = false;
    bool bodyPress = false, foulPlay = false, hitsDefense = false;   // Psyshock-style
    bool selfdestruct = false, multiAccuracy = false;
    bool sureInRain = false;          // Bleakwind Storm and its kind
    bool doubledThere = false;        // and hits twice as hard there
    uint8_t hidesIn = 0, reaches = 0; // Fly 1, Dig 2, Dive 4, Phantom Force 8: where the user is while charging, and who can still hit it there
    int levelDamage = 0;              // Seismic Toss, Night Shade
    int pivot = 0;                    // 1 U-turn style, 2 Shed Tail, 3 Baton Pass
    int minHits = 1, maxHits = 1;
    double drain = 0, recoil = 0, heal = 0;
    Status status = Status::None;
    Vol vol = Vol::None, selfVol = Vol::None;
    SideCond sideCond = SideCond::None;
    Weather weather = Weather::None;
    Terrain terrain = Terrain::None;
    bool trickRoom = false, gravity = false, magicRoom = false, healingWish = false;
    bool hasBoosts = false, hasSelfBoosts = false;
    Boosts boosts{}, selfBoosts{};
    std::vector<SecondaryEffect> secondaries;
    bool has(MoveFlag f) const { return flags & f; }
    bool damaging() const { return category != Category::Status; }
};

struct SpeciesData {
    std::string id, name, base, tier;
    Type types[2] = {Type::None, Type::None};
    std::array<int, 6> stats{};
    double weight = 0;
    std::vector<std::string> abilities;
    bool absent = false;              // not in this generation, such as Shedinja in Gen 9
    uint8_t gender = 0;               // when it is always the same: 1 male, 2 female, 3 neither
    bool nfe = false;
    bool isMega = false;
    std::string megaFrom, megaStone;  // for a Mega forme: who evolves into it, and with which item
};

struct ItemData {
    std::string id, name;
    Item code = Item::Other;
    bool berry = false, choice = false;
    int fling = 0;
    std::vector<std::string> users;   // species that cannot lose this item
    std::vector<std::pair<std::string, std::string>> megas;   // species id -> Mega forme id
    bool absent = false;              // not in this generation, such as Fire Gems in Gen 9
};


class Dex {
public:
    Dex(const std::string& dataDir, const rules::Rules& ruleset = rules::kGen9OU);

    const rules::Rules& rules() const { return rules_; }
    // Lookups by id return -1 when the name is unknown.
    int moveIndex(std::string_view id) const;
    int speciesIndex(std::string_view id) const;
    const MoveData& move(int index) const { return moves_[index]; }
    const SpeciesData& species(int index) const { return species_[index]; }
    size_t speciesCount() const { return species_.size(); }
    size_t moveCount() const { return moves_.size(); }
    const ItemData* item(std::string_view id) const;
    const std::vector<ItemData>& items() const { return items_; }
    // Whether a Pokemon can have a move at all. Yes if we don't know.
    bool canLearn(const std::string& species, const std::string& move) const;
    rules::Nature nature(std::string_view id) const;   // neutral when unknown
    double effectiveness(Type attack, Type defend) const { return chart_[int(attack)][int(defend)]; }
    const std::string& dataDir() const { return dataDir_; }

private:
    std::string dataDir_;
    rules::Rules rules_;
    std::vector<MoveData> moves_;
    std::vector<SpeciesData> species_;
    std::vector<ItemData> items_;
    std::unordered_map<std::string, int> moveIndex_, speciesIndex_, itemIndex_;
    std::unordered_map<std::string, std::vector<int>> learnable_;    // by species: its moves, sorted
    std::array<std::array<float, kTypeCount>, kTypeCount> chart_{};
};
