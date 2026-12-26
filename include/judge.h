// How good is each of our teams on the ladder? Puts all the evidence together, because every kind
// of it is wrong in its own way:
//   - the exam (against our own bot) has many battles, but people and other bots play differently
//   - real games are what counts, but there are few of each team, so luck plays a big part
// The fit of the six Pokemon and the metagame count too, but earlier: they decide which teams get here.
#pragma once
#include <vector>

struct TeamRecord {
    double exam = 0;              // win rate in the exam; 0 = none
    int realGames = 0;            // on the ladder
    double realSurprise = 0;      // wins there, minus the wins that the ratings predict
};

struct Judgement {
    double better = 0;            // win chance compared with the average of our teams: 0.05 = five points better
    double doubt = 0;             // standard error of that
};

// One judgement per team, in the same order.
std::vector<Judgement> judgeTeams(const std::vector<TeamRecord>& teams);
