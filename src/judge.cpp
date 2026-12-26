#include "judge.h"

#include <cmath>

// Standard deviations, in win chance. The first two are estimates from the few teams with many real games:
// on 2026-12-26, the exam and the ladder put seven teams in quite different orders.
constexpr double kSpread = 0.05;        // how much good teams differ from each other
constexpr double kExamError = 0.06;     // how far the exam is off, however many battles it has
constexpr double kOneGame = 0.21;       // variance of one real game with a 70% chance: 0.7 * 0.3

std::vector<Judgement> judgeTeams(const std::vector<TeamRecord>& teams) {
    // Only differences between our teams matter. When all of them do better than their ratings say, the
    // rating is still climbing, and that says nothing about any one of them.
    double exams = 0, tested = 0, surprise = 0, games = 0;
    for (const TeamRecord& t : teams) {
        if (t.exam > 0) { exams += t.exam; tested++; }
        surprise += t.realSurprise;
        games += t.realGames;
    }
    std::vector<Judgement> out;
    for (const TeamRecord& t : teams) {
        // Before any real game: part of the exam's difference is real, the rest is the exam's error.
        const double trust = t.exam > 0 ? kSpread * kSpread / (kSpread * kSpread + kExamError * kExamError) : 0;
        const double guess = trust * (t.exam - (tested > 0 ? exams / tested : 0)), variance = kSpread * kSpread * (1 - trust);
        // That guess is worth as much as this many real games. Then the real ones are added.
        const double worth = kOneGame / variance;
        const double won = t.realSurprise - (games > 0 ? surprise / games * t.realGames : 0);
        out.push_back({(guess * worth + won) / (worth + t.realGames), std::sqrt(kOneGame / (worth + t.realGames))});
    }
    return out;
}
