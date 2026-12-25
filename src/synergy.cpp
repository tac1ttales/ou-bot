#include "synergy.h"

#include <algorithm>

#include "playstyle.h"

// ---------------------------------------------------------------- settings
// We counted how many teams of good players break each rule, and only kept rules that few of them break.

constexpr int kWeatherUse = 4;        // points that the partners of a weather setter need together, see TeamRole::inWeather
constexpr int kTrickRoomers = 3;      // slow Pokemon on a Trick Room team
constexpr int kSlowSpeed = 200;       // the speed stat that counts as slow at level 100, half of that at level 50
constexpr int kBehindScreens = 2;     // Pokemon that set up behind Reflect, Light Screen or Aurora Veil
constexpr int kBehindWebs = 4;        // attackers on a team with Sticky Web
constexpr int kStrongMove = 65;       // power of a move that makes an attacker

static constexpr Weather kWeathers[] = {Weather::Sun, Weather::Rain, Weather::Sand, Weather::Snow};
static constexpr const char* kWeatherNames[] = {"sun", "rain", "sand", "snow"};
static constexpr const char* kWeatherItems[] = {"heatrock", "damprock", "smoothrock", "icyrock"};
static constexpr Terrain kTerrains[] = {Terrain::Electric, Terrain::Grassy, Terrain::Misty, Terrain::Psychic};
static constexpr const char* kTerrainNames[] = {"Electric Terrain", "Grassy Terrain", "Misty Terrain", "Psychic Terrain"};
enum { SUN, RAIN, SAND, SNOW };
enum { ELECTRIC, GRASSY, MISTY, PSYCHIC };

static bool oneOf(const std::string& id, std::initializer_list<const char*> list) {
    return std::any_of(list.begin(), list.end(), [&](const char* each) { return id == each; });
}

// ---------------------------------------------------------------- one Pokemon

TeamRole roleOf(const Dex& dex, const FullSet& set) {
    const Mon built = buildMon(dex, set);
    // With its Mega Stone it spends the battle as a Mega, so what counts are the types and speed of the Mega.
    const bool mega = canMegaEvolve(dex, built);
    const SpeciesData& species = dex.species(mega ? built.altSpecies : built.species);
    const std::string ability = abilityInBattle(dex, set);
    TeamRole r;
    const auto profits = [](int8_t& value, int points) { value = static_cast<int8_t>(std::max<int>(value, points)); };

    r.weather = weatherBroughtBy(dex, set);
    r.megaWeather = mega && r.weather != Weather::None;
    if (ability == "electricsurge" || ability == "hadronengine") r.terrain = Terrain::Electric;
    if (ability == "grassysurge" || ability == "seedsower") r.terrain = Terrain::Grassy;
    if (ability == "mistysurge") r.terrain = Terrain::Misty;
    if (ability == "psychicsurge") r.terrain = Terrain::Psychic;

    // Its strong attacks of its own types. Those are the ones it uses the most.
    std::array<bool, kTypeCount> attacks{};
    for (const std::string& id : set.moves) {
        const MoveData& move = dex.move(dex.moveIndex(id));
        Type type = move.type;
        if (id == "ivycudgel" && set.species.starts_with("ogerponwellspring")) type = Type::Water;
        if (id == "ivycudgel" && set.species.starts_with("ogerponhearthflame")) type = Type::Fire;
        if (move.damaging() && move.bp >= kStrongMove && (type == species.types[0] || type == species.types[1])) attacks[static_cast<size_t>(type)] = true;
    }
    const auto uses = [&](Type type) { return attacks[static_cast<size_t>(type)]; };
    const bool onlyOne = std::count(attacks.begin(), attacks.end(), true) == 1;
    r.attacker = !isSturdy(set);
    if (uses(Type::Fire)) { profits(r.inWeather[SUN], r.attacker ? 2 : 1); if (onlyOne) r.inWeather[RAIN] = -1; }
    if (uses(Type::Water)) { profits(r.inWeather[RAIN], r.attacker ? 2 : 1); if (onlyOne) r.inWeather[SUN] = -1; }
    if (uses(Type::Electric)) profits(r.inTerrain[ELECTRIC], 1);
    if (uses(Type::Grass)) profits(r.inTerrain[GRASSY], 1);
    if (uses(Type::Psychic)) profits(r.inTerrain[PSYCHIC], 1);
    for (const Type own : species.types) {
        if (own == Type::Rock) profits(r.inWeather[SAND], 1);      // more Special Defense
        if (own == Type::Ice) profits(r.inWeather[SNOW], 1);       // more Defense
    }

    // Abilities. Without the weather, most of these do nothing.
    for (int w = 0; w < 4; w++) if (likesWeather(dex, set, kWeathers[w])) {
        r.inWeather[w] = 2;
        // Protosynthesis also works with Booster Energy, and it is the only ability its owners can have.
        r.needsWeather[w] = !oneOf(ability, {"protosynthesis", "raindish", "dryskin", "hydration", "harvest", "sandveil", "snowcloak", "icebody"});
    }
    if (ability == "quarkdrive") profits(r.inTerrain[ELECTRIC], 2);
    if (ability == "surgesurfer") { r.inTerrain[ELECTRIC] = 2; r.needsTerrain[ELECTRIC] = true; }
    if (set.item == "electricseed") { r.inTerrain[ELECTRIC] = 2; r.needsTerrain[ELECTRIC] = true; }
    if (set.item == "grassyseed") { r.inTerrain[GRASSY] = 2; r.needsTerrain[GRASSY] = true; }
    if (set.item == "mistyseed") { r.inTerrain[MISTY] = 2; r.needsTerrain[MISTY] = true; }
    if (set.item == "psychicseed") { r.inTerrain[PSYCHIC] = 2; r.needsTerrain[PSYCHIC] = true; }
    for (int w = 0; w < 4; w++) r.longWeather |= set.item == kWeatherItems[w];

    // Moves.
    for (const std::string& id : set.moves) {
        const MoveData& move = dex.move(dex.moveIndex(id));
        for (int t = 0; t < 4; t++) if (move.terrain == kTerrains[t]) r.terrain = kTerrains[t];
        if (oneOf(id, {"hurricane", "thunder", "bleakwindstorm", "wildboltstorm", "sandsearstorm"})) profits(r.inWeather[RAIN], 1);   // never misses in rain
        if (id == "electroshot") { r.inWeather[RAIN] = 2; r.needsWeather[RAIN] = set.item != "powerherb"; }
        if (id == "hydrosteam") r.inWeather[SUN] = 2;
        if (id == "weatherball") for (int w = 0; w < 4; w++) if (r.weather == kWeathers[w]) r.inWeather[w] = 2;   // twice the power in its own weather
        if (id == "solarbeam" || id == "solarblade") { profits(r.inWeather[SUN], 1); r.needsWeather[SUN] = r.needsWeather[SUN] || (set.item != "powerherb" && ability != "megasol"); }   // Mega Sol: always sun for its own moves
        if (id == "blizzard") { profits(r.inWeather[SNOW], 1); }     // some use it without snow, when it misses often
        if (id == "auroraveil") { profits(r.inWeather[SNOW], 1); r.needsWeather[SNOW] = true; }
        if (id == "grassyglide") { r.inTerrain[GRASSY] = 2; r.needsTerrain[GRASSY] = true; }
        if (id == "risingvoltage") { r.inTerrain[ELECTRIC] = 2; r.needsTerrain[ELECTRIC] = true; }
        if (id == "expandingforce") { r.inTerrain[PSYCHIC] = 2; r.needsTerrain[PSYCHIC] = true; }

        r.trickRoom |= move.trickRoom;
        r.screens |= oneOf(id, {"reflect", "lightscreen", "auroraveil"});
        r.webs |= move.sideCond == SideCond::StickyWeb;
        r.hazards |= oneOf(id, {"stealthrock", "spikes", "toxicspikes", "stickyweb", "ceaselessedge", "stoneaxe"});
        r.removesHazards |= oneOf(id, {"rapidspin", "mortalspin", "defog", "tidyup", "courtchange"});
        const Boosts& up = move.hasSelfBoosts ? move.selfBoosts : move.boosts;
        r.setsUp |= move.category == Category::Status && (move.targetsSelf || move.hasSelfBoosts) && (up[ATK] > 0 || up[SPA] > 0 || up[SPE] > 0);
        r.setsUp |= oneOf(id, {"scaleshot", "poweruppunch", "bellydrum"});
    }
    if (ability == "toxicdebris") r.hazards = true;

    r.slow = (mega ? built.altStats : built.stats)[SPE] <= kSlowSpeed * set.level / 100;
    for (int attack = 0; attack < static_cast<int>(Type::Stellar); attack++) {
        double effect = 1;
        for (const Type own : species.types) if (own != Type::None) effect *= dex.effectiveness(static_cast<Type>(attack), own);
        if (attack == static_cast<int>(Type::Ground) && (ability == "levitate" || ability == "eartheater")) effect = 0;
        if (attack == static_cast<int>(Type::Water) && oneOf(ability, {"waterabsorb", "stormdrain", "dryskin"})) effect = 0;
        if (attack == static_cast<int>(Type::Electric) && oneOf(ability, {"voltabsorb", "lightningrod", "motordrive"})) effect = 0;
        if (attack == static_cast<int>(Type::Fire) && oneOf(ability, {"flashfire", "wellbakedbody"})) effect = 0;
        if (attack == static_cast<int>(Type::Rock)) r.fearsRocks = effect > 1 && set.item != "heavydutyboots" && ability != "magicguard";
        r.weakness[attack] = static_cast<int8_t>(effect > 1 ? 1 : effect < 1 ? -1 : 0);
    }
    return r;
}

// ---------------------------------------------------------------- the team

std::vector<std::string> mismatches(const std::vector<const TeamRole*>& team) {
    std::vector<std::string> out;
    const auto count = [&](auto property) { return static_cast<int>(std::count_if(team.begin(), team.end(), [&](const TeamRole* r) { return property(*r); })); };

    // Weather. Whoever brings it must have partners that win because of it.
    for (int w = 0; w < 4; w++) {
        const auto brings = [&](const TeamRole& r) { return r.weather == kWeathers[w]; };
        if (count(brings)) {
            // Tyranitar and Hippowdon are good without a sand team, unless they hold the item that makes sand last.
            if (w == SAND && !count([&](const TeamRole& r) { return brings(r) && r.longWeather; })) continue;
            // Mega Charizard Y and others bring weather for their own attacks.
            if (count([&](const TeamRole& r) { return brings(r) && r.megaWeather && r.inWeather[w] == 2; })) continue;
            // Snow that is only there for Aurora Veil has done its job. The rule for screens looks at the rest.
            if (w == SNOW && count([&](const TeamRole& r) { return brings(r) && r.screens; })) continue;
            int points = 0, most = 0;
            for (const TeamRole* r : team) if (!brings(*r)) { points += r->inWeather[w]; most = std::max<int>(most, r->inWeather[w]); }
            if (most < 2 || (w != SAND && points < kWeatherUse)) out.push_back(std::string("brings ") + kWeatherNames[w] + ", but the partners hardly use it");
        } else if (count([&](const TeamRole& r) { return r.needsWeather[w]; })) {
            out.push_back(std::string("needs ") + kWeatherNames[w] + ", but nobody brings it");
        }
    }
    std::array<bool, 4> brought{};
    for (int w = 0; w < 4; w++) brought[w] = count([&](const TeamRole& r) { return r.weather == kWeathers[w]; }) > 0;
    if (std::count(brought.begin(), brought.end(), true) > 1) out.push_back("two weathers replace each other");

    // Terrain. The one who brings it may be the one who uses it.
    for (int t = 0; t < 4; t++) {
        const bool here = count([&](const TeamRole& r) { return r.terrain == kTerrains[t]; }) > 0;
        if (here && !count([&](const TeamRole& r) { return r.inTerrain[t] > 0; })) out.push_back(std::string("brings ") + kTerrainNames[t] + ", but nobody uses it");
        if (!here && count([&](const TeamRole& r) { return r.needsTerrain[t]; })) out.push_back(std::string("needs ") + kTerrainNames[t] + ", but nobody brings it");
    }

    if (count([](const TeamRole& r) { return r.trickRoom; }) && count([](const TeamRole& r) { return r.slow; }) < kTrickRoomers) out.push_back("Trick Room with too few slow Pokemon");
    if (count([](const TeamRole& r) { return r.screens; }) && count([](const TeamRole& r) { return r.setsUp && !r.screens; }) < kBehindScreens) out.push_back("screens, but too few partners that set up behind them");

    // Entry hazards.
    const int hazards = count([](const TeamRole& r) { return r.hazards; }), removal = count([](const TeamRole& r) { return r.removesHazards; });
    if (!hazards) out.push_back("nobody sets entry hazards");
    if (!removal && count([](const TeamRole& r) { return r.fearsRocks; }) >= 1) out.push_back("fears Stealth Rock, but nobody removes it");
    if (count([](const TeamRole& r) { return r.webs; }) && count([](const TeamRole& r) { return r.attacker && !r.webs; }) < kBehindWebs) out.push_back("Sticky Web, but too few attackers that profit from slower opponents");

    // Weaknesses.
    for (int attack = 0; attack < static_cast<int>(Type::Stellar); attack++) {
        const int weak = count([&](const TeamRole& r) { return r.weakness[attack] > 0; }), safe = count([&](const TeamRole& r) { return r.weakness[attack] < 0; });
        if ((weak >= 3 && safe == 0) || (weak >= 5 && safe == 1)) out.push_back(std::to_string(weak) + " are weak to " + typeName(static_cast<Type>(attack)) + ", and only " + std::to_string(safe) + " resist it");
    }
    return out;
}

std::vector<std::string> mismatches(const Dex& dex, const std::vector<FullSet>& team) {
    std::vector<TeamRole> roles;
    for (const FullSet& set : team) roles.push_back(roleOf(dex, set));
    std::vector<const TeamRole*> pointers;
    for (const TeamRole& r : roles) pointers.push_back(&r);
    return mismatches(pointers);
}
