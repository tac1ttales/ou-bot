#include "themes.h"

#include <algorithm>
#include <array>

#include "playstyle.h"
#include "synergy.h"

// ---------------------------------------------------------------- settings
// How many Pokemon a theme takes. One less, and most teams of good players would have the theme by accident.

constexpr int kRegenerators = 2, kParalyzers = 2, kStatusSpreaders = 2, kBoots = 4, kPivots = 4, kKnockOffs = 3, kSetters = 4, kSameType = 3, kToxic = 2, kHealers = 4;
constexpr int kStrongMove = 65;      // power of a move that makes an attacker

struct ThemeInfo { const char *id, *name; };
static constexpr std::array<ThemeInfo, kThemes> kInfo = {{
    {"auroraveil", "Aurora Veil"}, {"screens", "screens"}, {"stickyweb", "Sticky Web"}, {"hazardstack", "hazard stack"},
    {"regenerator", "Regenerator"}, {"wishregenerator", "Wish and Regenerator"}, {"paralysis", "paralysis"}, {"hex", "Hex and status"}, {"boots", "Heavy-Duty Boots"},
    {"electricterrain", "Electric Terrain"}, {"grassyterrain", "Grassy Terrain"}, {"mistyterrain", "Misty Terrain"}, {"psychicterrain", "Psychic Terrain"},
    {"pivots", "pivots"}, {"knockoff", "Knock Off"}, {"setup", "setup"}, {"sametype", "one attacking type"}, {"trapping", "trapping"}, {"futuresight", "Future Sight"},
    {"toxic", "Toxic"}, {"fatcore", "healing core"}, {"tailwind", "Tailwind"},
}};

const char* themeId(Theme t) { return kInfo[static_cast<size_t>(t)].id; }
const char* themeName(Theme t) { return kInfo[static_cast<size_t>(t)].name; }
std::optional<Theme> themeFromId(std::string_view id) {
    for (size_t i = 0; i < kInfo.size(); i++) if (id == kInfo[i].id) return static_cast<Theme>(i);
    return std::nullopt;
}

// ---------------------------------------------------------------- one Pokemon

Signs signsOf(const Dex& dex, const FullSet& set) {
    const auto knows = [&](std::initializer_list<const char*> moves) {
        return std::any_of(set.moves.begin(), set.moves.end(), [&](const std::string& id) { return std::find(moves.begin(), moves.end(), id) != moves.end(); });
    };
    const std::string ability = abilityInBattle(dex, set);
    const TeamRole role = roleOf(dex, set);
    Signs out;
    const auto mark = [&](Sign s, bool yes) { if (yes) out.set(static_cast<size_t>(s)); };

    mark(Sign::BringsSnow, role.weather == Weather::Snow);
    mark(Sign::AuroraVeil, knows({"auroraveil"}));
    mark(Sign::Reflect, knows({"reflect"}));
    mark(Sign::LightScreen, knows({"lightscreen"}));
    mark(Sign::StickyWeb, role.webs);
    mark(Sign::StealthRock, knows({"stealthrock", "stoneaxe"}));
    mark(Sign::Spikes, knows({"spikes", "ceaselessedge"}));
    mark(Sign::ToxicSpikes, knows({"toxicspikes"}) || ability == "toxicdebris");
    const bool heals = ability == "regenerator", wishes = knows({"wish"});
    mark(Sign::Regenerator, heals);
    mark(Sign::Wish, wishes);
    mark(Sign::WishAndRegenerator, wishes && heals);
    const bool paralyzes = knows({"thunderwave", "nuzzle", "glare", "stunspore", "bodyslam", "discharge", "forcepalm"});
    mark(Sign::Paralyzes, paralyzes);
    mark(Sign::SpreadsStatus, paralyzes || knows({"willowisp", "toxic", "toxicspikes", "scald", "malignantchain", "lavaplume", "sacredfire", "barbbarrage", "banefulbunker", "yawn"}));
    mark(Sign::HexMove, knows({"hex", "infernalparade", "barbbarrage", "venoshock"}));
    mark(Sign::Toxic, knows({"toxic"}));
    mark(Sign::Boots, set.item == "heavydutyboots");
    mark(Sign::BringsElectricTerrain, role.terrain == Terrain::Electric);
    mark(Sign::BringsGrassyTerrain, role.terrain == Terrain::Grassy);
    mark(Sign::BringsMistyTerrain, role.terrain == Terrain::Misty);
    mark(Sign::BringsPsychicTerrain, role.terrain == Terrain::Psychic);
    mark(Sign::Pivots, knows({"uturn", "voltswitch", "flipturn", "partingshot", "teleport", "chillyreception"}));
    mark(Sign::KnockOff, knows({"knockoff"}));
    mark(Sign::SetsUp, role.setsUp);
    mark(Sign::Traps, ability == "magnetpull" || ability == "arenatrap" || ability == "shadowtag" ||
                      knows({"whirlpool", "magmastorm", "infestation", "block", "meanlook", "spiritshackle", "jawlock", "thousandwaves", "sandtomb", "firespin"}));
    mark(Sign::FutureSight, knows({"futuresight", "doomdesire"}));
    mark(Sign::HealsItself, knows({"recover", "roost", "slackoff", "softboiled", "milkdrink", "moonlight", "morningsun", "synthesis", "shoreup", "strengthsap", "rest", "wish", "junglehealing", "lifedew"}));
    mark(Sign::Tailwind, knows({"tailwind"}));

    if (role.attacker) {
        const SpeciesData& species = dex.species(dex.speciesIndex(set.species));
        for (const std::string& id : set.moves) {
            const MoveData& move = dex.move(dex.moveIndex(id));
            if (move.damaging() && move.bp >= kStrongMove && (move.type == species.types[0] || move.type == species.types[1])) out.set(static_cast<size_t>(attackSign(move.type)));
        }
    }
    return out;
}

// ---------------------------------------------------------------- the team

SignCounts countSigns(const std::vector<Signs>& team) {
    SignCounts out{};
    for (const Signs& one : team) for (size_t i = 0; i < one.size(); i++) out[i] += one[i];
    return out;
}

double themeProgress(Theme theme, const SignCounts& team) {
    const auto count = [&](Sign s) { return team[static_cast<size_t>(s)]; };
    // "3 of 4" is 0.75. More than enough is still 1.
    const auto part = [](double have, int needed) { return std::min(1.0, have / needed); };
    const auto has = [&](Sign s, int needed = 1) { return part(count(s), needed); };

    switch (theme) {
        case Theme::AuroraVeil: return (has(Sign::BringsSnow) + has(Sign::AuroraVeil)) / 2;
        case Theme::Screens: return (has(Sign::Reflect) + has(Sign::LightScreen)) / 2;
        case Theme::StickyWeb: return has(Sign::StickyWeb);
        case Theme::HazardStack: return part(has(Sign::StealthRock) + has(Sign::Spikes) + has(Sign::ToxicSpikes), 2);
        case Theme::Regenerator: return has(Sign::Regenerator, kRegenerators);
        // Alomomola can do both, but then a second Pokemon must have Regenerator too.
        case Theme::WishRegenerator: return (has(Sign::Wish) + part(count(Sign::Regenerator) - has(Sign::WishAndRegenerator), 1)) / 2;
        case Theme::Paralysis: return has(Sign::Paralyzes, kParalyzers);
        case Theme::Hex: return (has(Sign::HexMove) + has(Sign::SpreadsStatus, kStatusSpreaders)) / 2;
        case Theme::Boots: return has(Sign::Boots, kBoots);
        case Theme::ElectricTerrain: return has(Sign::BringsElectricTerrain);
        case Theme::GrassyTerrain: return has(Sign::BringsGrassyTerrain);
        case Theme::MistyTerrain: return has(Sign::BringsMistyTerrain);
        case Theme::PsychicTerrain: return has(Sign::BringsPsychicTerrain);
        case Theme::Pivots: return has(Sign::Pivots, kPivots);
        case Theme::KnockOff: return has(Sign::KnockOff, kKnockOffs);
        case Theme::Setup: return has(Sign::SetsUp, kSetters);
        case Theme::SameType: return part(*std::max_element(team.begin() + static_cast<int>(Sign::AttacksWithType), team.end()), kSameType);
        case Theme::Trapping: return has(Sign::Traps);
        case Theme::FutureSight: return has(Sign::FutureSight);
        case Theme::Toxic: return has(Sign::Toxic, kToxic);
        case Theme::FatCore: return has(Sign::HealsItself, kHealers);
        case Theme::Tailwind: return has(Sign::Tailwind);
    }
    return 0;
}

double themeProgress(const Dex& dex, Theme theme, const std::vector<FullSet>& team) {
    std::vector<Signs> signs;
    for (const FullSet& set : team) signs.push_back(signsOf(dex, set));
    return themeProgress(theme, countSigns(signs));
}

std::vector<Theme> themesOf(const Dex& dex, const std::vector<FullSet>& team) {
    std::vector<Signs> signs;
    for (const FullSet& set : team) signs.push_back(signsOf(dex, set));
    const SignCounts counts = countSigns(signs);
    std::vector<Theme> out;
    for (int t = 0; t < kThemes; t++) if (themeProgress(static_cast<Theme>(t), counts) >= 1) out.push_back(static_cast<Theme>(t));
    return out;
}
