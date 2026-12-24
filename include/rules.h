// rules.h - the numbers and formulas that differ between Pokemon rulesets.
//
// The battle simulator and search are the same for every format. Whatever
// changes between gen 9 OU and Champions OU lives here, so that the rest of the
// code can ask "what does this ruleset say?" and never needs an
// `if (champions)`.
//
// Every value below is checked against Pokemon Showdown's own simulator by
// tests/test_rules.cpp.
#pragma once

#include <algorithm>
#include <array>
#include <optional>
#include <string_view>

namespace rules {

// Stats are always stored in this order, the same one Showdown uses.
enum Stat { HP, ATK, DEF, SPA, SPD, SPE, STAT_COUNT };
using StatArray = std::array<int, STAT_COUNT>;

// The once-per-battle button a player can press together with a move.
enum class Gimmick { Terastallize, MegaEvolve };

// How "training" a Pokemon turns into stats.
enum class StatFormula {
    EffortValues, // gen 3-9: up to 252 in a stat and 510 in total, plus IVs
    StatPoints,   // Champions: up to 32 in a stat and 66 in total, no IVs
};

// A nature raises one stat by 10% and lowers another by 10%.
// Neutral natures (Hardy, Serious, ...) are stored as HP/HP, because no nature
// can touch HP.
struct Nature {
    std::string_view name;
    Stat plus = HP;
    Stat minus = HP;
};

inline constexpr std::array<Nature, 25> kNatures{{
    {"Hardy"},   {"Docile"}, {"Serious"}, {"Bashful"}, {"Quirky"},
    {"Lonely", ATK, DEF},  {"Brave", ATK, SPE},   {"Adamant", ATK, SPA}, {"Naughty", ATK, SPD},
    {"Bold", DEF, ATK},    {"Relaxed", DEF, SPE}, {"Impish", DEF, SPA},  {"Lax", DEF, SPD},
    {"Modest", SPA, ATK},  {"Mild", SPA, DEF},    {"Quiet", SPA, SPE},   {"Rash", SPA, SPD},
    {"Calm", SPD, ATK},    {"Gentle", SPD, DEF},  {"Sassy", SPD, SPE},   {"Careful", SPD, SPA},
    {"Timid", SPE, ATK},   {"Hasty", SPE, DEF},   {"Jolly", SPE, SPA},   {"Naive", SPE, SPD},
}};

inline constexpr std::optional<Nature> find_nature(std::string_view name) {
    for (const Nature& n : kNatures)
        if (n.name == name) return n;
    return std::nullopt;
}

struct Rules {
    std::string_view mod;    // Showdown's name for the ruleset's data
    std::string_view format; // the ladder this ruleset is played on
    std::string_view title;  // how the browser lists it
    int level;
    StatFormula stat_formula;
    int max_training_per_stat; // EVs or stat points
    int max_training_total;
    Gimmick gimmick;
    int max_same_item; // copies of one item allowed on a team, 0 = no limit

    // Chance that paralysis stops a Pokemon from moving.
    double full_paralysis_chance;

    // Chance to wake up (or thaw) on the 1st, 2nd, 3rd... attempt to move,
    // given that the Pokemon is still asleep (or frozen) by then. A Pokemon
    // that recovers moves on that same turn. The last entry repeats forever.
    std::array<double, 4> wake_chance;
    std::array<double, 3> thaw_chance;

    // Smaller changes to single moves and abilities.
    int salt_cure_divisor;           // Salt Cure takes 1/n of max HP, twice that from Water and Steel
    int toxic_boost;                 // Toxic Boost multiplier, in 1/4096ths
    int through_protect;             // damage of Unseen Fist and Piercing Drill into Protect, in 1/4096ths
    bool rage_fist_resets;           // Rage Fist forgets the hits taken when its user leaves

    // `attempt` counts from 1.
    constexpr double wake_chance_on(int attempt) const { return at(wake_chance, attempt); }
    constexpr double thaw_chance_on(int attempt) const { return at(thaw_chance, attempt); }

    // Final value of one stat, before boosts, items and abilities.
    // `training` is EVs or stat points. `iv` is ignored under stat points.
    constexpr int stat(Stat which, int base, int training, const Nature& nature, int iv = 31) const {
        // Shedinja's base HP of 1 means "always exactly 1 HP".
        if (which == HP && base == 1) return 1;

        int value = 0;
        if (stat_formula == StatFormula::StatPoints) {
            // Level 50 with perfect IVs, already worked out: one stat point is
            // worth exactly one point of the stat (before nature).
            value = base + training + (which == HP ? 75 : 20);
        } else {
            const int scaled = (2 * base + iv + training / 4) * level / 100;
            value = scaled + (which == HP ? level + 10 : 5);
        }
        if (which == HP || nature.plus == nature.minus) return value;
        // Integer division rounds down, which is what the games do.
        if (which == nature.plus) return value * 110 / 100;
        if (which == nature.minus) return value * 90 / 100;
        return value;
    }

    constexpr StatArray stats(const StatArray& base, const StatArray& training,
                              const Nature& nature, int iv = 31) const {
        StatArray out{};
        for (int s = HP; s < STAT_COUNT; ++s)
            out[s] = stat(static_cast<Stat>(s), base[s], training[s], nature, iv);
        return out;
    }

    // The (2 * level / 5 + 2) term of the damage formula.
    constexpr int level_factor() const { return 2 * level / 5 + 2; }

    // Highest PP a move can have. `base_pp` is the move's PP in Showdown's data
    // and `boostable` is false for the few moves marked noPPBoosts.
    constexpr int max_pp(int base_pp, bool boostable = true) const {
        if (stat_formula == StatFormula::StatPoints) {
            const int pp = std::min(base_pp, 20);
            return boostable ? (pp / 5 + 1) * 4 : pp;
        }
        return boostable ? base_pp * 8 / 5 : base_pp;
    }

    // The percentage that the opponent sees for a Pokemon at hp/max_hp.
    // Gen 9 rounds up and Champions rounds down, so "50%" means different
    // things. (Champions also adds a colour letter, as in "50/100y".)
    constexpr int shown_percent(int hp, int max_hp) const {
        if (hp <= 0) return 0;
        if (stat_formula == StatFormula::StatPoints) return std::max(1, 100 * hp / max_hp);
        const int pct = (100 * hp + max_hp - 1) / max_hp;
        return (pct == 100 && hp < max_hp) ? 99 : pct;
    }

private:
    template <std::size_t N>
    static constexpr double at(const std::array<double, N>& table, int attempt) {
        const int last = static_cast<int>(N) - 1;
        return table[std::clamp(attempt - 1, 0, last)];
    }
};

inline constexpr Rules kGen9OU{
    .mod = "gen9",
    .format = "gen9ou",
    .title = "[Gen 9] OU",
    .level = 100,
    .stat_formula = StatFormula::EffortValues,
    .max_training_per_stat = 252,
    .max_training_total = 510,
    .gimmick = Gimmick::Terastallize,
    .max_same_item = 0,
    .full_paralysis_chance = 1.0 / 4,
    .wake_chance = {0.0, 1.0 / 3, 1.0 / 2, 1.0}, // 1, 2 or 3 turns lost, equally likely
    .thaw_chance = {0.2, 0.2, 0.2},
    .salt_cure_divisor = 8,
    .toxic_boost = 6144,
    .through_protect = 4096,
    .rage_fist_resets = false,
};

inline constexpr Rules kChampionsOU{
    .mod = "champions",
    .format = "gen9championsou",
    .title = "[Gen 9 Champions] OU",
    .level = 50,
    .stat_formula = StatFormula::StatPoints,
    .max_training_per_stat = 32,
    .max_training_total = 66,
    .gimmick = Gimmick::MegaEvolve,
    .max_same_item = 1,
    .full_paralysis_chance = 1.0 / 8,
    .wake_chance = {0.0, 1.0 / 3, 1.0, 1.0}, // 1 turn lost (1/3) or 2 turns lost (2/3)
    .thaw_chance = {0.25, 0.25, 1.0},        // never loses more than 2 turns
    .salt_cure_divisor = 16,
    .toxic_boost = 8192,
    .through_protect = 1024,
    .rage_fist_resets = true,
};

// The ruleset played on a ladder, by Showdown's name for it.
inline constexpr std::optional<Rules> find_rules(std::string_view format) {
    for (const Rules& r : {kGen9OU, kChampionsOU})
        if (r.format == format) return r;
    return std::nullopt;
}

} // namespace rules
