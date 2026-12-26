// Ideas that a team can be built around, next to its playstyle: two Pokemon with Regenerator, two
// kinds of entry hazards, a terrain and so on. A team has one playstyle, but any number of themes.
//
// This is for teams whose sets we know: our own, and the ones we build or practice against. What the
// opponent's hidden sets are is a question for frameworks.h.
#pragma once
#include <array>
#include <bitset>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "set_predictor.h"

enum class Theme {
    AuroraVeil,         // snow and Aurora Veil, so that partners can set up behind it
    Screens,            // Reflect and Light Screen, for the same reason
    StickyWeb,          // slows down everybody who comes in
    HazardStack,        // two kinds of hazards: every switch of the opponent hurts twice
    Regenerator,        // two or more Pokemon that heal a third whenever they leave
    WishRegenerator,    // somebody heals partners with Wish, somebody else heals by switching
    Paralysis,          // two Pokemon that paralyze, so that slower partners move first
    Hex,                // spreads burns, poison and paralysis for an attack that is stronger against them
    Boots,              // four pairs of Heavy-Duty Boots: hazards do nothing, so it switches freely
    ElectricTerrain, GrassyTerrain, MistyTerrain, PsychicTerrain,
    Pivots,             // four Pokemon with moves such as U-turn, which keep the right one on the field
    KnockOff,           // three Pokemon that take the opponent's items away
    Setup,              // four Pokemon that raise their own stats: one of them will get through
    SameType,           // three attackers of one type: they wear down the same defenders for each other
    Trapping,           // catches a defender that must not leave, such as Magnezone against Corviknight
    FutureSight,        // a hit that lands two turns later, together with a partner's attack
    Toxic,              // two Pokemon with Toxic: whoever comes in gets worn down
    FatCore,            // four Pokemon that heal themselves with a move, between balance and stall
    Tailwind,           // doubles the speed of the whole team for four turns
};
constexpr int kThemes = 22;

const char* themeId(Theme t);        // "wishregenerator", for files and options
const char* themeName(Theme t);      // "Wish and Regenerator"
std::optional<Theme> themeFromId(std::string_view id);

// What one Pokemon adds. A theme asks for one or more of these signs.
enum class Sign {
    BringsSnow, AuroraVeil, Reflect, LightScreen, StickyWeb, StealthRock, Spikes, ToxicSpikes,
    Regenerator, Wish, WishAndRegenerator,          // the last one: both on the same Pokemon
    Paralyzes, SpreadsStatus, HexMove, Toxic, Boots,
    BringsElectricTerrain, BringsGrassyTerrain, BringsMistyTerrain, BringsPsychicTerrain,
    Pivots, KnockOff, SetsUp, Traps, FutureSight, HealsItself, Tailwind,
    AttacksWithType,                                // from here on one sign per type, see attackSign
};
constexpr int kSigns = static_cast<int>(Sign::AttacksWithType) + kTypeCount;
constexpr int attackSign(Type t) { return static_cast<int>(Sign::AttacksWithType) + static_cast<int>(t); }
using Signs = std::bitset<kSigns>;
Signs signsOf(const Dex& dex, const FullSet& set);

// On how many Pokemon of a team each sign is. With hidden sets this can be a guess, such as 1.4.
using SignCounts = std::array<double, kSigns>;
SignCounts countSigns(const std::vector<Signs>& team);

// How far a team is on the way to a theme, from 0 to 1. At 1 it has the theme.
double themeProgress(Theme t, const SignCounts& team);
double themeProgress(const Dex& dex, Theme t, const std::vector<FullSet>& team);
std::vector<Theme> themesOf(const Dex& dex, const std::vector<FullSet>& team);
