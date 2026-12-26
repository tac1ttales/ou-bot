// Builds teams for the current metagame.
//
// How it works, in four steps:
//   1. Duel every known set against the most common Pokemon, one against one.
//   2. Pick a playstyle and one Pokemon (the "star") for it, and add random partners.
//   3. Keep swapping partners for whatever raises the team's score the most.
//   4. Play practice battles against real teams (Smogon's samples and tournament
//      teams), as many of each playstyle as people bring, and keep the winners.
#pragma once
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "meta.h"
#include "search.h"
#include "synergy.h"

enum class Style {
    Strong,   // popular, proven Pokemon that work together
    Wacky,    // at least three picks that almost nobody expects
};

struct Threat {
    const PokemonStats* stats = nullptr;
    FullSet set;
    double weight = 0;            // how much it counts; all weights add up to 1
};

// Why a team got its score. All parts add up to total.
struct TeamScore {
    double coverage = 0;          // how well it answers the common Pokemon, 0 to 1
    double structure = 0;         // 0 or less: missing jobs, shared weaknesses and parts that do not fit together
    double popularity = 0;        // strong teams only: proven picks and partners
    double total = 0;
    std::vector<std::string> problems;
};

// Practice battles against one playstyle.
struct Tally { int games = 0; double wins = 0; };

struct BuiltTeam {
    std::vector<int> members;     // indexes into Meta::candidates(); the star comes first
    TeamScore score;
    int practiceGames = 0;
    double practiceWins = 0;
    std::array<Tally, kPlaystyles> against{};   // the same battles, by the opponent's playstyle
};

class TeamBuilder {
public:
    // Runs all the duels, which takes a while. threads: how many to run at once.
    TeamBuilder(const Simulator& sim, const Meta& meta, int threads);

    // Up to `count` teams, best first. No two are built around the same star.
    std::vector<BuiltTeam> build(Style style, int count, uint64_t seed) const;
    TeamScore score(const std::vector<int>& members, Style style, bool explain) const;
    // Plays `games` battles against the opponents and records the wins.
    void practice(std::vector<BuiltTeam>& teams, int games, uint64_t seed) const;
    // All of the above: drafts teams, then a knockout tournament where each round drops the
    // worse half and doubles the battles, so most of the time goes into the teams that matter.
    // onRound(round, teams, games) is called before each round.
    std::vector<BuiltTeam> buildBest(Style style, int count, int drafts, int games, uint64_t seed,
                                     const std::function<void(int, int, int)>& onRound = {}) const;

    std::vector<FullSet> sets(const BuiltTeam& team) const;
    // What does not fit together, see synergy.h. build() only returns teams without any of it.
    std::vector<std::string> mismatches(const std::vector<int>& members) const;
    Playstyle playstyle(const BuiltTeam& team) const { return playstyleOf(sim_.dex(), sets(team)); }
    // The same team with one thing changed: another set for one Pokemon, or another Pokemon. ideas:
    // sets that proved themselves on other teams; it often picks one of those. Unchanged when nothing fits.
    // The new team always fits together.
    std::vector<int> change(const std::vector<int>& members, const std::vector<int>& ideas, Rng& rng, int slot = -1) const;
    // Duels the sets that were added to the metagame since the last time, so that they can be used.
    void learnNewSets();
    // The teams to practice against, in the order that meets every playstyle as often as people bring it.
    struct Opponent { const SampleTeam* team; int style; };
    const std::vector<Opponent>& opponents() const { return opponents_; }
    // "best against stall (71%), worst against rain (40%)", from the practice battles
    std::string record(const BuiltTeam& team) const;
    bool offMeta(int candidate) const;
    const std::vector<Threat>& threats() const { return threats_; }
    // How candidate c does against threat t: 0 loses, 1 wins.
    double matchup(int c, int t) const { return matchups_[c * threats_.size() + t]; }
    // How well a team answers one threat: its best answer, helped by its second best.
    double answer(const std::vector<int>& members, int t) const;

private:
    struct Traits {               // facts about a candidate that scoring needs often
        std::string base;         // species without forme, for Species Clause
        bool sturdy = false, bringsWeather = false, stealthRock = false, hazardRemoval = false, physical = false, special = false, choice = false, mega = false;
        double outspeeds = 0;     // share of the threats it is faster than
        std::array<int8_t, kTypeCount> weakness{};   // +1 weak, -1 resists, per attacking type
        TeamRole role;            // for how well the team fits together
        double weight = 0;        // see PokemonStats
        double popularity = 0;    // the higher of ladder and tournament usage
    };
    Traits describe(const Candidate& c) const;
    double duel(const FullSet& ours, const FullSet& theirs, uint64_t seed) const;
    double withEvidence(double duelResult, const Candidate& c, const Threat& t) const;
    // What a draft is aiming for. The first `core` members make the style work, so they always stay.
    struct Plan {
        Style style = Style::Strong;
        int core = 1;
        int fewestSturdy = 0, mostSturdy = 6;
        bool noWeather = false;   // nobody may bring sun, rain or snow: that would be another style
        int setter = -1;          // weather teams: who brings the weather. Only one Pokemon may
    };
    std::vector<Playstyle> stylesToDraft(int count) const;
    bool startCore(std::optional<Playstyle> target, Plan& plan, std::vector<int>& members, std::vector<double>& starChance, Rng& rng) const;
    bool legal(const std::vector<int>& members, int slot, int candidate) const;
    bool fits(const std::vector<int>& members, int slot, int candidate, const Plan& plan) const;
    double value(const std::vector<int>& members, const Plan& plan) const;
    void improve(std::vector<int>& members, const Plan& plan) const;
    void prepareOpponents();
    double partnership(int a, int b) const;

    const Simulator& sim_;
    const Meta& meta_;
    int threads_;
    std::vector<Opponent> opponents_;            // for practice battles, in the order we meet them
    std::vector<Threat> threats_;
    std::vector<Traits> traits_;
    std::vector<double> matchups_;
};

// One battle inside the simulator, both sides seeing everything. 1 = `ours` won.
double practiceBattle(const Simulator& sim, const std::vector<FullSet>& ours, const std::vector<FullSet>& theirs, int thinking, uint64_t seed);
