// Which playstyles people bring, and which of them win. Measured from saved battles between people
// (scripts/update_replays.js) and kept in data/meta/<format>/playstyles.json.
#pragma once
#include <array>
#include <string>
#include <vector>

#include "playstyle.h"

struct StyleStats {
    // How often a style wins compared with what the ratings of the two players predict.
    // 0.03 = three more wins in 100 battles than expected.
    struct Record {
        double battles = 0;           // one player's battles count for at most 5, see style_stats.cpp
        double edge = 0;
        double luck() const;          // the edge moves by about this much through luck alone
        double trusted() const;       // the edge, pulled towards 0 when there are few battles
    };
    std::string from, to;             // days of the first and the last battle
    int battles = 0;
    std::array<double, kPlaystyles> ladder{}, strong{};    // share of teams: everyone, and strong players
    std::array<double, kPlaystyles> trend{};               // everyone: the newer half of the days minus the older half
    std::array<Record, kPlaystyles> wins{};
    std::array<std::array<Record, kPlaystyles>, kPlaystyles> against{};   // [ours][theirs]

    bool known() const { return battles > 0; }
    // The chance that the next opponent brings this style: halfway between everyone and strong players.
    double expected(int style) const { return (ladder[style] + strong[style]) / 2; }
};

// Reads the battles of the last `days` days, counted back from the newest one.
StyleStats measureStyles(const Dex& dex, const SetPredictor& sets, const std::vector<std::string>& replayLines, int days);
StyleStats loadStyles(const std::string& path);            // empty when there is no such file
void saveStyles(const StyleStats& stats, const std::string& path);
