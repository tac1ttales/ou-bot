#include "click_delay.h"

#include <algorithm>
#include <cmath>
#include <numbers>

static constexpr double kShortest = 1000, kUsual = 2500, kLongest = 8000;   // milliseconds

// A tenth of what is above a minute: 9 seconds with a full ladder clock of 150, 4 with 100, none
// below 70. The minute is for thinking, and for other battles that think before we get to send.
double longestWait(const BattleView::Timer& timer) {
    if (!timer.running) return kLongest;
    const double most = 1000 * (std::min(timer.turn, timer.total) - 60) / 10;
    return most < kShortest ? 0 : std::min(most, kLongest);   // too short to notice is not worth it
}

double ClickDelay::next(const BattleView::Timer& timer) {
    if (!rng_.chance(percent_)) return 0;
    // Reaction times of people look like this: mostly near the usual value, now and then much longer.
    // The first line makes a bell curve out of two even random numbers (the Box-Muller method).
    const double bell = std::sqrt(-2 * std::log(1 - rng_.unit())) * std::cos(2 * std::numbers::pi * rng_.unit());
    const double wait = std::max(kShortest, kUsual * std::exp(0.5 * bell));
    return std::min(wait, longestWait(timer));
}
