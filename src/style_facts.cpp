#include "style_facts.h"

#include <algorithm>

constexpr int kStrongMove = 65;     // power of a move that counts as a main attack

static int at(Weather w) { return static_cast<int>(w == Weather::HarshSun ? Weather::Sun : w == Weather::HeavyRain ? Weather::Rain : w); }
static int at(Terrain t) { return static_cast<int>(t); }

Weather StyleFacts::weatherFrom(const Dex& dex, const Mon& m) {
    switch (m.ability) {
        case Ability::drought: case Ability::orichalcumpulse: return Weather::Sun;
        case Ability::drizzle: return Weather::Rain;
        case Ability::sandstream: return Weather::Sand;
        case Ability::snowwarning: return Weather::Snow;
        default: break;
    }
    for (const MoveSlot& slot : m.moves) if (slot.id >= 0 && dex.move(slot.id).weather != Weather::None) return dex.move(slot.id).weather;
    return Weather::None;
}

Terrain StyleFacts::terrainFrom(const Dex& dex, const Mon& m) {
    switch (m.ability) {
        case Ability::electricsurge: case Ability::hadronengine: return Terrain::Electric;
        case Ability::grassysurge: return Terrain::Grassy;
        case Ability::mistysurge: return Terrain::Misty;
        case Ability::psychicsurge: return Terrain::Psychic;
        default: break;
    }
    for (const MoveSlot& slot : m.moves) if (slot.id >= 0 && dex.move(slot.id).terrain != Terrain::None) return dex.move(slot.id).terrain;
    return Terrain::None;
}

StyleFacts::StyleFacts(const Dex& dex, const State& start) {
    constexpr int sun = static_cast<int>(Weather::Sun), rain = static_cast<int>(Weather::Rain), sand = static_cast<int>(Weather::Sand), snow = static_cast<int>(Weather::Snow);
    constexpr int electric = static_cast<int>(Terrain::Electric), grassy = static_cast<int>(Terrain::Grassy), misty = static_cast<int>(Terrain::Misty), psychic = static_cast<int>(Terrain::Psychic);
    for (size_t side = 0; side < 2; side++)
        for (size_t i = 0; i < 6; i++) {
            const Mon& m = start.sides[side].mons[i];
            Traits& t = traits_[side][i];
            if (m.species < 0) continue;
            const auto has = [&](Type type) { return m.types[0] == type || m.types[1] == type; };
            const auto is = [&](std::initializer_list<Ability> list) { return std::find(list.begin(), list.end(), m.ability) != list.end(); };
            t.grounded = !has(Type::Flying) && m.ability != Ability::levitate && m.item != Item::airballoon;
            t.speed = static_cast<float>(m.stats[SPE]) * (m.item == Item::choicescarf ? 1.5f : 1.0f);

            // Its main attacks, one per type. An attacker that only has the weakened type suffers.
            std::array<bool, kTypeCount> attacks{};
            for (const MoveSlot& slot : m.moves) {
                if (slot.id < 0) continue;
                const MoveData& move = dex.move(slot.id);
                Type type = move.type;
                if (move.special == Special::ivycudgel) type = m.item == Item::wellspringmask ? Type::Water : m.item == Item::hearthflamemask ? Type::Fire : type;
                if (move.damaging() && move.bp >= kStrongMove && has(type)) attacks[static_cast<size_t>(type)] = true;
                switch (move.special) {
                    case Special::hurricane: case Special::thunder: t.weather[rain] += 0.5f; t.weather[sun] -= 0.5f; break;
                    case Special::electroshot: t.weather[rain] += 1; break;
                    case Special::hydrosteam: t.weather[sun] += 1; break;
                    case Special::solarbeam: case Special::solarblade: t.weather[sun] += 0.5f; break;
                    case Special::blizzard: t.weather[snow] += 0.5f; break;
                    case Special::synthesis: case Special::morningsun: case Special::moonlight:
                        t.weather[sun] += 0.5f; t.weather[rain] -= 0.5f; t.weather[sand] -= 0.5f; t.weather[snow] -= 0.5f; break;
                    case Special::shoreup: t.weather[sand] += 0.5f; break;
                    case Special::grassyglide: t.terrain[grassy] += 1; break;
                    case Special::expandingforce: t.terrain[psychic] += 1; break;
                    case Special::risingvoltage: case Special::psyblade: t.terrain[electric] += 1; break;
                    case Special::defog: case Special::rapidspin: case Special::mortalspin: case Special::tidyup: case Special::courtchange: t.removes = true; break;
                    case Special::ceaselessedge: case Special::stoneaxe: t.setsHazards = true; break;
                    default: break;
                }
                if (move.sideCond == SideCond::AuroraVeil) t.weather[snow] += 1;
                if (move.sideCond == SideCond::StealthRock || move.sideCond == SideCond::Spikes || move.sideCond == SideCond::ToxicSpikes) t.setsHazards = true;
                if (move.priority > 0 && move.damaging()) t.terrain[psychic] -= 0.5f;       // blocked against foes on the ground
                if (!move.damaging() && move.has(F_HEAL) && slot.pp > 0 && move.special != Special::wish && !move.healingWish) t.heals = true;
                const Boosts& up = move.hasSelfBoosts ? move.selfBoosts : move.boosts;
                if (!move.damaging() && (move.hasSelfBoosts || (move.hasBoosts && move.targetsSelf)) && (up[ATK] > 0 || up[SPA] > 0 || up[SPE] > 0)) t.setsUp = true;
            }
            const auto uses = [&](Type type) { return attacks[static_cast<size_t>(type)]; };
            const bool onlyOne = std::count(attacks.begin(), attacks.end(), true) == 1;
            if (uses(Type::Fire)) { t.weather[sun] += 1; t.weather[rain] -= onlyOne ? 1.0f : 0.5f; }
            if (uses(Type::Water)) { t.weather[rain] += 1; t.weather[sun] -= onlyOne ? 1.0f : 0.5f; }
            if (has(Type::Fire)) { t.weather[rain] -= 0.5f; t.weather[sun] += 0.5f; }   // hurt more, or less, by Water
            if (has(Type::Rock)) t.weather[sand] += 0.5f;
            if (has(Type::Ice)) t.weather[snow] += 0.5f;
            if (!has(Type::Rock) && !has(Type::Ground) && !has(Type::Steel) && m.ability != Ability::magicguard && m.ability != Ability::overcoat && m.item != Item::safetygoggles) t.weather[sand] -= 0.5f;
            if (t.grounded) {
                t.terrain[electric] += uses(Type::Electric) ? 1.0f : 0.0f;
                t.terrain[grassy] += (uses(Type::Grass) ? 1.0f : 0.0f) + 0.25f;       // it also heals a little every turn
                t.terrain[psychic] += uses(Type::Psychic) ? 1.0f : 0.0f;
                if (has(Type::Dragon)) t.terrain[misty] += 0.5f;
            }
            if (uses(Type::Dragon)) t.terrain[misty] -= 0.5f;
            if (uses(Type::Ground)) t.terrain[grassy] -= 0.5f;        // Earthquake is weaker

            // Abilities. Double Speed is the biggest gain of all.
            if (is({Ability::chlorophyll})) t.weather[sun] += 2;
            if (is({Ability::swiftswim})) t.weather[rain] += 2;
            if (is({Ability::sandrush})) t.weather[sand] += 2;
            if (is({Ability::slushrush})) t.weather[snow] += 2;
            if (is({Ability::surgesurfer})) t.terrain[electric] += 2;
            if (is({Ability::solarpower, Ability::orichalcumpulse}) || (m.ability == Ability::protosynthesis && m.item != Item::boosterenergy)) t.weather[sun] += 1;
            if (is({Ability::hadronengine}) || (m.ability == Ability::quarkdrive && m.item != Item::boosterenergy)) t.terrain[electric] += 1;
            if (is({Ability::sandforce})) t.weather[sand] += 1;
            if (is({Ability::raindish, Ability::dryskin, Ability::hydration})) t.weather[rain] += 0.5f;
            t.bringsWeather = weatherFrom(dex, m);
            t.bringsTerrain = terrainFrom(dex, m);
            t.setsHazards |= m.ability == Ability::toxicdebris;
            t.regenerator = m.ability == Ability::regenerator;
        }
}

std::array<StyleFacts::Facts, 2> StyleFacts::look(const State& s) const {
    std::array<Facts, 2> out{};
    std::array<int, 2> alive{s.sides[0].aliveCount(), s.sides[1].aliveCount()};
    if (!alive[0] || !alive[1]) return out;
    const auto w = static_cast<size_t>(at(s.weather)), ter = static_cast<size_t>(at(s.terrain));
    for (size_t side = 0; side < 2; side++) {
        const Side& me = s.sides[side];
        const Side& foe = s.sides[1 - side];
        Facts& f = out[side];
        std::array<float, 7> weather{};
        std::array<float, 5> terrain{};
        std::array<bool, 7> bringsWeather{};
        std::array<bool, 5> bringsTerrain{};
        float exposed = 0, web = 0;
        int setups = 0, boots = 0;
        bool removes = false, foeSets = false;
        for (size_t j = 0; j < 6; j++) foeSets |= foe.mons[j].alive() && traits_[1 - side][j].setsHazards;
        for (size_t i = 0; i < 6; i++) {
            const Mon& m = me.mons[i];
            const Traits& t = traits_[side][i];
            if (!m.alive()) continue;
            const float missing = 1 - static_cast<float>(m.hp) / m.maxhp;
            for (size_t k = 1; k < 5; k++) { weather[k] += t.weather[k]; terrain[k] += t.terrain[k]; }
            bringsWeather[static_cast<size_t>(at(t.bringsWeather))] = true;
            bringsTerrain[static_cast<size_t>(at(t.bringsTerrain))] = true;
            if (t.regenerator) { f[RegeneratorAlive]++; f[RegeneratorHurt] += missing; }
            else if (t.heals) { f[HealerAlive]++; f[HealerHurt] += missing; }
            removes |= t.removes;
            setups += t.setsUp;
            boots += m.item == Item::heavydutyboots;
            if (m.item != Item::heavydutyboots && m.ability != Ability::magicguard && static_cast<int>(i) != me.active)
                exposed += static_cast<float>(me.stealthRock) + (t.grounded ? 0.7f * me.spikes + 0.7f * me.toxicSpikes : 0.0f);
            if (foe.stickyWeb) for (size_t j = 0; j < 6; j++) {
                const Mon& other = foe.mons[j];
                const Traits& o = traits_[1 - side][j];
                if (other.alive() && o.grounded && other.item != Item::heavydutyboots) web += t.speed <= o.speed && t.speed > o.speed * 0.667f;
            }
        }
        const float foes = static_cast<float>(alive[1 - side]);
        f[WeatherGain] = weather[w];
        f[WeatherTurns] = weather[w] * static_cast<float>(std::min<int>(s.weatherTurns, 8)) / 8;
        f[TerrainGain] = terrain[ter];
        f[TerrainTurns] = terrain[ter] * static_cast<float>(std::min<int>(s.terrainTurns, 8)) / 8;
        for (size_t k = 1; k < 5; k++) {
            if (bringsWeather[k] && k != w) f[WeatherReturns] = std::max(f[WeatherReturns], weather[k]);
            if (bringsTerrain[k] && k != ter) f[TerrainReturns] = std::max(f[TerrainReturns], terrain[k]);
        }
        f[HazardsStay] = removes ? 0 : exposed;
        f[BootsHelp] = foeSets || me.stealthRock || me.spikes || me.toxicSpikes ? static_cast<float>(boots) : 0;
        f[ScreensForSetup] = static_cast<float>((me.reflect + me.lightScreen + 2 * me.auroraVeil) * setups);
        f[WebHelps] = web / foes;
    }
    return out;
}
