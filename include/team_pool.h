// The bot's own teams, which get better over time. They live in a folder, by default
// teams/pool/<format>: one text file per team, and pool.json with how each one did.
//
// The pool starts with the best of what the builder makes and what good players published. Then,
// round after round:
//   1. Change: copy a team and swap one set or one Pokemon, often for something that works on
//      another good team. Now and then try a completely new team.
//   2. Practice: the changed team and the one it comes from play the same opponents. The worse
//      half of all changes drops out, and the rest plays on.
//   3. Exam: the best change plays many new battles, against teams that were never used in
//      practice. It takes the old team's place only when it wins clearly more often.
//   4. Clean up: teams that fell too far behind leave, also when they lose too much in real games.
// Every fourth round it invents instead: a search for strong teams that share at most three Pokemon
// with any team we know. They take the same exam as every other team. And one round in four looks
// for other versions of a team: the same six Pokemon with one other set.
//
// Every team must fit together, see synergy.h. A change that breaks this is never tried.
// Teams in the pool must differ in at least three Pokemon, and no Pokemon may be on more than four
// of them, so nobody can prepare for all of them at once.
#pragma once
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "playstyle.h"
#include "search.h"
#include "set_predictor.h"
#include "simulator.h"
#include "themes.h"

using Team = std::vector<FullSet>;

struct PoolTeam {
    std::string name;             // "moltres_2", also the name of its file
    std::string origin;           // "built", "published by ...", "from moltres: Zapdos instead of Kyurem"
    Team sets;
    std::vector<Team> variants;   // the same Pokemon with one other set, about as strong: harder to predict
    int games = 0;                // in exams
    double wins = 0;
    // Real games against people and other bots, from games.jsonl.
    int realGames = 0;
    double realSurprise = 0;      // wins minus the wins we expected

    double practice() const { return games ? wins / games : 0; }
    double luck() const;          // practice() moves by about this much through luck alone
    // practice(), moved a little by the real games. A few games change almost nothing.
    double strength() const;
};

struct GrowOptions {
    std::string folder;           // the pool
    std::string games;            // folder with games.jsonl files; empty = none
    int size = 8;                 // teams in the pool
    int rounds = 0;               // 0 = until stopped
    int changes = 16;             // teams to try per round
    int practiceGames = 60;       // per team in the first part of a round; doubles after each part
    int examGames = 1000;
    bool onlyInvent = false;      // spend every round on original teams, instead of every fourth
    bool onlyVersions = false;    // spend every round on other sets for the teams we have
    int generations = 8;          // for findStrongest
    int examSteps = 1024;         // steps per choice in its exam; practice uses search.iterations
    std::string against;          // a folder of teams that also play against us, such as teams/stall
    double againstShare = 0.3;    // their part of all opponents
    std::string without;          // for findStrongest: no team with this Pokemon, because we have enough of those (its id)
    double examGuide = 0;         // SearchOptions::guideWeight in that exam; practice goes without, which is faster
    std::optional<Playstyle> playstyle;     // spend every round on teams of this playstyle; they need not be original
    std::optional<Theme> theme;             // the same for a theme, such as Regenerator
    int threads = 4;
    uint64_t seed = 1;
    SearchOptions search;         // how the bot plays; iterations = steps per choice
    const SetPredictor* sets = nullptr;     // with sets, both sides guess what is hidden, as in real battles
    std::function<void(const std::string&)> say;
    std::function<bool()> stopping;
};

// Empty when there is no pool in this folder.
std::vector<PoolTeam> loadPool(const std::string& folder);
// Fills in realGames and realSurprise from every games.jsonl in the folder and the folders inside it.
// When both ratings are known, they say what to expect. Otherwise a team is compared with how all
// of these teams did together. Arena games don't count.
void countRealGames(const Dex& dex, const std::string& folder, std::vector<PoolTeam>& pool);
// Improves the pool until the last round, or until `stopping` turns true. Saves after every round.
void growPool(const Simulator& sim, const GrowOptions& options);

// The strongest teams we can find, for the opponents that turn up on the ladder. Everybody starts: our own
// teams, the ones of good players and new ones. The best have changed copies, for several generations. At
// last the best few, which differ from each other, think longer and play opponents that nobody has practiced
// against. `known` are teams to start from and to compare with, such as the masters. With a playstyle or a
// theme, only teams of that kind are looked for. Changes no files.
struct StrongTeam {
    Team sets;
    std::string origin;           // "from cinderace_3: Zapdos instead of Kyurem"
    int games = 0;
    double wins = 0;              // in the last exam
};
struct StrongTeams {
    std::vector<StrongTeam> found, known;       // each best first
    std::vector<Team> opponents;                // the ones of the exam; a team that we met often is in here more than once
};
StrongTeams findStrongest(const Simulator& sim, const GrowOptions& options, const std::vector<std::pair<std::string, Team>>& known);

// When one Pokemon of a team keeps losing: what could stand in its place?
struct Fix {
    Team sets;
    bool samePokemon = false;     // another set, or another Pokemon
    std::string difference;       // "Zapdos with another set"
    int games = 0;                // in the exam, for each of the two
    double wins = 0, oldWins = 0; // with the change, and the team as it was
};
// The best few, best first, also when none of them is better than the old team. Changes no files. The
// folder in the options only has to be a pool or missing. slot: 0 to 5, the place of the Pokemon in the team.
std::vector<Fix> findFixes(const Simulator& sim, const GrowOptions& options, const Team& team, int slot);
