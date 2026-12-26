// The metagame: which Pokemon people use, how they use them, and what beats them.
// Loaded from data/meta/<format>/, which scripts/update_meta.js writes.
#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>

#include "legal.h"
#include "json.h"
#include "set_predictor.h"
#include "style_stats.h"

// How often something is chosen, from 0 to 1, by id. {"leftovers": 0.33, ...}
using Shares = std::map<std::string, double, std::less<>>;

// What the ladder statistics say about one Pokemon.
struct PokemonStats {
    std::string id, name;
    double usage = 0;             // share of teams it appears on, on the ladder, in the last full month
    double now = 0;               // the same in the last days; equal to usage when we have no recent battles
    double tournament = 0;        // the same, in the tournaments we follow
    double weight = 0;            // now and tournament together: how much to prepare for it
    Shares abilities, items, moves, tera, teammates;
    struct Counter { double meetings = 0, rate = 0; };
    std::map<std::string, Counter, std::less<>> counters;   // who forced it out or knocked it out, and how often
};

// One concrete set that a team can use.
struct Candidate {
    FullSet set;
    std::string label;            // "Swords Dance"
    std::string source;           // "gen9ou", "gen9uu", "sample team", "usage"
    std::string usageId;          // its name in the statistics; Mega Evolutions are counted separately
};

struct SampleTeam {
    std::string name, author;
    bool exact = true;            // false: read from a replay, with the hidden parts guessed
    std::vector<FullSet> pokemon;
    std::string date;             // the day it was played, "2026-12-24"; empty: not told
    int rating = 0;               // of the ladder player who used it, 0 = not told
    double weight = 1;            // how often it should come up, next to the others of its list
};

class Meta {
public:
    Meta(const Dex& dex, const std::string& dir);

    const std::string& month() const { return month_; }                      // "2026-11"
    const std::vector<PokemonStats>& ranking() const { return ranking_; }    // most used first
    const PokemonStats* find(std::string_view id) const;                     // null when rarely used
    double usage(std::string_view id) const;                                 // 0 when rarely used
    // Usage now minus usage `months` ago.
    double change(std::string_view id, int months) const;
    const std::vector<std::string>& bannedSince() const { return banned_; }

    const std::vector<Candidate>& candidates() const { return candidates_; }
    // The number of this set among the candidates. A set we don't know yet is added at the end.
    int candidateFor(const Dex& dex, const FullSet& set, const std::string& source);
    const std::vector<SampleTeam>& sampleTeams() const { return sampleTeams_; }
    // Teams from tournaments; empty until scripts/update_tournaments.js has run.
    const std::vector<SampleTeam>& tournamentTeams() const { return tournamentTeams_; }
    // Teams that strong ladder players used in the last two weeks; empty until scripts/update_recent.js has run.
    const std::vector<SampleTeam>& recentTeams() const { return recentTeams_; }
    // Teams that the bot met on the ladder itself; empty until scripts/update_faced.js has read our games.
    const std::vector<SampleTeam>& facedTeams() const { return facedTeams_; }
    int recentSides() const { return recentSides_; }           // how many teams the recent numbers count, 0 = we have none
    const std::string& recentUntil() const { return recentUntil_; }          // "2026-12-24"
    int tournamentSides() const { return tournamentSides_; }   // how many teams the tournament numbers count
    // Which playstyles people bring, and which win. Empty until "metatool styles" has measured it.
    const StyleStats& styles() const { return styles_; }
    // The set that looks most like what people actually bring. Null when no set is known.
    const Candidate* typicalSet(std::string_view id) const;
    std::string abilityName(const std::string& id) const;

private:
    void addCandidate(const Dex& dex, const std::string& id, const Json& set);
    int addSet(Candidate c);
    void loadRecent(const Dex& dex, const std::string& path);
    void loadFaced(const Dex& dex, const std::string& path);
    void loadTournaments(const Dex& dex, const std::string& path);
    double howCommon(const Candidate& c) const;

    std::string month_;
    std::vector<PokemonStats> ranking_;
    std::vector<std::string> banned_;
    std::vector<Shares> history_;   // one table per month, oldest first
    Legal legal_;
    std::vector<Candidate> candidates_;
    std::vector<SampleTeam> sampleTeams_, tournamentTeams_, recentTeams_, facedTeams_;
    std::map<std::string, int> knownSets_;   // to skip sets we already have; the number is the candidate's
    int tournamentSides_ = 0, recentSides_ = 0;
    std::string recentUntil_;
    StyleStats styles_;
    std::map<std::string, std::string> abilityNames_;
};

// A team in Showdown's export format, ready for the teambuilder or a --team file.
std::string exportTeam(const Dex& dex, const Meta& meta, const std::vector<FullSet>& team);
