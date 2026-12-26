// The master teams: a few teams the bot knows deeply and keeps up to date. See docs/masters.md.
//
// Every candidate practices (mastery.h) against one part of the real teams and takes an exam against
// the other part, which it has never met. The teams with the best exams stay. When people start to
// bring other teams, the masters practice and take their exams again.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "mastery.h"
#include "meta.h"

struct ExamScore {
    double won = 0;               // a draw counts as half
    int games = 0;
    double rate() const { return games ? won / games : 0; }
    double error() const;         // standard error of the rate
};
struct MasterTeam {
    std::string name;
    std::vector<FullSet> team;
    Mastery practice;             // games == 0: it plays better with the general weights alone
    ExamScore score;              // in battles that played no part in choosing it
    std::string field;            // the real teams it was tested against, see MasterField::name
    // Real games against people and other bots, from games.jsonl; see countRealGames in team_pool.h.
    int realGames = 0;
    double realSurprise = 0;      // wins minus the wins we expected
    bool losing = false;          // clearly fewer wins than expected
    // The exam, moved a little by the real games. A few games change almost nothing.
    double strength() const { return score.rate() + realSurprise / (realGames + 100); }
};

// By more than luck explains: over twice the standard error of the difference.
bool clearlyBetter(const MasterTeam& a, const MasterTeam& b);

// The teams that people bring, split in two. Teams with the same six Pokemon land on the same side.
struct MasterField {
    std::string name;             // changes when the teams change
    std::vector<std::vector<FullSet>> practice, exam;
    // Every other exam battle is against one of these. Against the teams that people bring, all good
    // teams win about equally often. Strong opponents show the difference.
    std::vector<std::vector<FullSet>> rivals;
};
MasterField splitField(const Dex& dex, const std::string& name, const std::vector<std::vector<FullSet>>& teams, const std::vector<std::vector<FullSet>>& rivals = {});

struct MasterOptions {
    int places = 6;
    int maxShared = 3;            // two masters have at most this many Pokemon in common
    // No Pokemon is on more than half of the places, so that nobody can prepare for all of them at once.
    int perPokemon() const { return places > 3 ? places / 2 : places; }
    // A free place stays free rather than going to a team this much weaker than the average master.
    double maxBehind = 0.08;
    // Says what doesn't fit together in a team; empty = nothing. Such a team never becomes a master.
    std::function<std::string(const std::vector<FullSet>&)> misfit;
    int examGames = 1000;
    int examSteps = 8192;         // about as deep as real games: with fewer, teams that win slowly look weak
    double examGuide = 0;         // SearchOptions::guideWeight in the exams. Practice goes without, which is faster
    std::string games;            // folder with games.jsonl files of real games; empty = none
    bool retest = false;          // test the masters again even when the field is the same
    PracticeOptions practice;     // threads, seed, sets, say and stopping also count for the exams
};

class MasterTeams {
public:
    // folder has teams/NAME.txt, practice/NAME.txt and masters.txt. Empty when it doesn't exist.
    MasterTeams(const Dex& dex, const Meta& meta, std::string folder);

    const std::vector<MasterTeam>& teams() const { return teams_; }

    // Tests the masters again if needed, then lets the challengers try. Saves after every team.
    // search: weights and settings, with iterations = steps per choice while practicing.
    void update(const Simulator& sim, const std::vector<std::pair<std::string, std::vector<FullSet>>>& challengers, const MasterField& field,
                const SearchOptions& search, const MasterOptions& options);

    // Which place a challenger gets: the index of the master it replaces, teams.size() for a free
    // place, or -1. The masters stay different from each other, so a team much like one of them can
    // only replace that one. Otherwise the weakest has to go.
    static int placeFor(const Dex& dex, const std::vector<MasterTeam>& teams, const MasterTeam& challenger, const MasterOptions& options);

private:
    void save() const;
    void countLosses(const std::vector<std::pair<std::string, std::vector<FullSet>>>& challengers, const MasterOptions& options);

    const Dex& dex_;
    const Meta& meta_;
    std::string folder_;
    std::vector<MasterTeam> teams_;
    std::vector<std::string> tried_;     // challengers that failed, so that they don't try again on the same field
};

// Battles against the exam teams and the rivals in turn, on several threads. The same seed gives every team the same luck.
ExamScore takeExam(const Simulator& sim, const std::vector<FullSet>& team, const Mastery* mastery, const MasterField& field,
                   const SearchOptions& search, int games, uint64_t seed, const PracticeOptions& options);
