// After choosing, sometimes waits a random moment before the choice is sent, as a person needs time
// to click. It doesn't look at the position, so the wait says nothing about how hard the choice was.
#pragma once
#include "battle_view.h"

class ClickDelay {
public:
    // percent: how many of 100 choices wait; 0 = never
    ClickDelay(int percent, uint64_t seed) : percent_(percent), rng_(seed) {}
    // Milliseconds to wait before sending this choice, often 0. Never more than longestWait.
    double next(const BattleView::Timer& timer);

private:
    int percent_;
    Rng rng_;
};

// The longest wait that the battle clock allows, in milliseconds. 0 when time gets short.
double longestWait(const BattleView::Timer& timer);
