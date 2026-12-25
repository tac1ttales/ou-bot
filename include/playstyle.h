// What kind of team is this? Players sort teams by how they want to win: with weather, by attacking
// from the first turn, or by outlasting the opponent. We read it from the six Pokemon and their sets.
#pragma once
#include <array>
#include <string>
#include <unordered_map>
#include <vector>

#include "set_predictor.h"

enum class Playstyle {
    Sun, Rain, Sand, Snow,   // built around a weather
    TrickRoom,               // makes the slower Pokemon move first
    HyperOffense,            // almost only attackers
    BulkyOffense,            // attackers and a few sturdy Pokemon to switch into
    Balance,                 // about half and half
    Stall,                   // almost only sturdy Pokemon, wins slowly
};
constexpr int kPlaystyles = 9;

const char* playstyleName(Playstyle p);              // "hyper offense"
const char* playstyleId(Playstyle p);                // "hyperoffense", for files
// The style with this id, or Stall + 1 when there is none.
int playstyleFromId(std::string_view id);

// Its ability in battle. A Pokemon that holds its Mega Stone gets the ability of its Mega Evolution.
std::string abilityInBattle(const Dex& dex, const FullSet& set);
// Puts more effort into surviving than into attacking and speed.
bool isSturdy(const FullSet& set);
// The weather it brings when it enters the battle. None for most Pokemon.
Weather weatherBroughtBy(const Dex& dex, const FullSet& set);
// Is it much better in this weather, such as Swift Swim in rain?
bool likesWeather(const Dex& dex, const FullSet& set, Weather w);

Playstyle playstyleOf(const Dex& dex, const std::vector<FullSet>& team);

// How likely each style is. All of them add up to 1.
using StyleShares = std::array<double, kPlaystyles>;
Playstyle mostLikely(const StyleShares& shares);

// The same when the sets are hidden, as at team preview: it goes by how people usually play each
// Pokemon, so the answer is a chance for every style. Reading changes nothing, so several threads
// can share one reader.
class StyleReader {
public:
    // Works out the habits of every species once, which takes about a second. Only the first way of
    // reading needs them.
    StyleReader(const Dex& dex, const SetPredictor& sets, bool withHabits = true);
    // From the six species alone.
    StyleShares read(const std::vector<std::string>& species) const;
    // With what the battle has shown about them so far. Slower: it guesses each such set again.
    StyleShares read(const std::vector<Evidence>& seen) const;

private:
    // How many sets of one Pokemon have a property, each from 0 to 1.
    struct Habit {
        double sturdy = 0, trickRoom = 0, sandLover = 0;
        std::array<double, 4> brings{};      // sun, rain, sand, snow
        void add(const Dex& dex, const FullSet& set, double share);
    };
    friend Playstyle playstyleOf(const Dex& dex, const std::vector<FullSet>& team);
    static StyleShares combine(const std::vector<Habit>& team);
    Habit guess(const Evidence& seen, int guesses) const;

    const Dex& dex_;
    const SetPredictor& sets_;
    std::unordered_map<std::string, Habit> habits_;
};
