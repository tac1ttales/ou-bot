// After choosing, sometimes waits a random moment before the choice is sent, as a person needs time
// to click. It doesn't look at the position, so the wait says nothing about how hard the choice was.
#pragma once
#include "battle_view.h"

class ClickDelay {
public:
    // percent: how many of 100 choices wait a moment, longPercent: how many get a long pause; 0 = never
    ClickDelay(int percent, uint64_t seed, int longPercent = 0) : percent_(percent), longPercent_(longPercent), rng_(seed) {}
    // Milliseconds to wait before sending this choice, often 0. Never more than longestPause for a
    // long pause, and never more than longestWait for the others.
    double next(const BattleView::Timer& timer);

private:
    int percent_, longPercent_;
    Rng rng_;
};

// The longest wait that the battle clock allows, in milliseconds. 0 when time gets short.
double longestWait(const BattleView::Timer& timer);
// The same for a long pause, which needs a clock that is nearly full.
double longestPause(const BattleView::Timer& timer);
