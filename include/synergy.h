// Do six Pokemon play as one team? Winning practice battles is not enough: a Pokemon that brings
// rain is mostly wasted when nobody uses the rain, even if the other five are strong.
//
// Every Pokemon has a TeamRole: what it gives to its partners and what it needs from them. The
// rules in synergy.cpp compare the six roles and name everything that doesn't fit.
#pragma once
#include <array>
#include <string>
#include <vector>

#include "set_predictor.h"

struct TeamRole {
    // What it does for the team.
    Weather weather = Weather::None;       // brings it
    bool longWeather = false;              // with the item that makes the weather last
    bool megaWeather = false;              // only after Mega Evolution, in Champions
    Terrain terrain = Terrain::None;
    bool trickRoom = false, screens = false, webs = false;
    bool hazards = false;                  // sets Stealth Rock, Spikes, Toxic Spikes or Sticky Web
    bool removesHazards = false;

    // How much it profits from each weather (sun, rain, sand, snow) and terrain (electric, grassy,
    // misty, psychic): 2 = that is its main strength, 1 = it helps, -1 = it hurts.
    std::array<int8_t, 4> inWeather{}, inTerrain{};
    // The same, but a part of its set does nothing without it.
    std::array<bool, 4> needsWeather{}, needsTerrain{};

    bool setsUp = false;                   // raises its own attacks or speed with a move
    bool slow = false;                     // moves first in Trick Room
    bool fearsRocks = false;               // loses a quarter or more to Stealth Rock
    bool attacker = false;                 // puts more effort into attack and speed than into surviving
    std::array<int8_t, kTypeCount> weakness{};   // +1 weak, -1 resists, per attacking type
};

TeamRole roleOf(const Dex& dex, const FullSet& set);

// Everything that doesn't fit. Empty = these six work together.
std::vector<std::string> mismatches(const std::vector<const TeamRole*>& team);
std::vector<std::string> mismatches(const Dex& dex, const std::vector<FullSet>& team);
