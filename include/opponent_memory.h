// What we remember from earlier battles: which teams a player used, the sets they revealed and
// how they acted. At team preview it also recognizes teams of other people, such as Smogon's
// sample teams and tournament teams.
// Games come from the games.jsonl files that game_data.cpp writes, so the memory survives
// restarts and never leaves this computer.
#pragma once
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "battle_view.h"
#include "regulars.h"
#include "skill.h"

class OpponentMemory {
public:
    struct Game {
        std::string date;              // "2026-12-24T07:17:18Z", so later games sort last
        std::string ourTeam;           // packed
        std::vector<Evidence> team;    // what each Pokemon showed
        SeenPlay play;
        SkillEstimate::Evidence skill{};   // see skill.h
        Habits habits{};
        int choices = 0;               // how many choices that is based on
        Traits traits{};               // see habit_model.h
        std::string ourLead{};       // the Pokemon that we started with
        double foreseen = -1;          // the win chance that the search gave that lead, -1 = unknown
        double result = 0.5;           // 1 = we won

        // From the first decision of the battle: its label, "lead with Great Tusk", and win chance.
        void remember(const std::string& choice, double winChance, double won);
    };

    // What to learn from earlier games. docs/memory.md explains the numbers.
    struct Lessons {
        double otherTeam = 0.35;       // how much a lead counts that they chose against another team of ours; 1 = as much
        bool leadResults = true;       // compare how games with a lead ended with what the search had promised
    };
    Lessons lessons;

    explicit OpponentMemory(const Dex& dex) : dex_(dex) {}

    // Also lets `regulars` study every battle, now and later. Call it before load().
    void studyWith(std::shared_ptr<Regulars> regulars) { regulars_ = std::move(regulars); }
    // Reads every games.jsonl in a folder and the folders inside it. Returns the battle count.
    int load(const std::string& folder);
    // Reads the published teams in data/meta/<format>. Returns how many there are.
    int loadPublished(const std::string& folder);
    // log and side (theirs, 0 = p1) are only for studying them.
    void add(const std::string& opponent, Game game, int side = 0, const std::string& log = "");

    // The games against a player in this format, oldest first.
    std::vector<Game> games(const std::string& opponent) const;
    // What to expect from a player who brought these six against our six. Empty when nothing looks
    // familiar. Without ours, it doesn't matter which team we had in earlier games.
    BattleView::Recall recall(const std::string& opponent, const std::vector<std::string>& species, const std::vector<std::string>& ours = {}) const;

private:
    struct Team {
        std::string date, from;        // from: who played it
        std::vector<Evidence> team;
    };
    std::map<std::string, double> leadResults(const std::vector<const Game*>& same) const;
    std::string baseOf(const std::string& species) const;   // "ogerponwellspring" -> "ogerpon"
    const Dex& dex_;
    std::shared_ptr<Regulars> regulars_;
    mutable std::mutex mutex_;         // battles can end and begin at the same time
    std::map<std::string, std::vector<Game>> players_;
    std::vector<Team> published_;
};
