// Reads the battle log that Showdown's page shows to a player ("Dragonite used Roost!") and
// turns it back into the server's own lines ("|move|p1a: Dragonite|Roost"), which BattleView
// understands. The person whose log it is always becomes p1.
//
// The page leaves things out, above all most HP numbers apart from the damage of attacks.
// The reader works those out from the rules, so HP can drift by a few percent.
#pragma once
#include <array>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "dex.h"
#include "set_predictor.h"

// The sentences of the log with gaps in them, from data/battle_text.txt.
class BattleText {
public:
    explicit BattleText(const std::string& path);

    struct Part { bool gap; std::string text; };       // fixed text, or the name of a gap such as POKEMON
    struct Sentence {
        std::string kind, id;                          // such as "damage", "stealthrock"
        std::vector<Part> parts;
        size_t fixed = 0;                              // how many letters are not in gaps
    };
    using Gaps = std::map<std::string, std::string>;
    // Decides if a text can stand in a gap: accept("MOVE", "Earthquake").
    using Accept = std::function<bool(const std::string& gap, const std::string& text)>;
    // The most specific sentence that fits, or nullptr.
    const Sentence* match(const std::string& line, const Accept& accept, Gaps& gaps) const;

private:
    std::vector<Sentence> sentences_;                  // most specific first
};

class LogReader {
public:
    // What the player has to decide after the last line.
    enum class Waiting { Nothing, Lead, Move, Replacement, Pivot, Over };

    struct Pokemon {
        std::string name, species;                     // nickname and species id
        double hp = 100;                               // percent
        std::string status;                            // brn, par, psn, tox, slp, frz or empty
        int toxicTurns = 0;
        bool seen = false, fainted = false;
        Type tera = Type::None;
        double maxHp = 300;                            // points; a guess for the opponent
        std::string ability;                           // as far as known
        bool confirmedHp = true;                       // false after a change the log gave no number for
    };
    struct Team {
        std::vector<Pokemon> mons;
        int active = -1;
        int spikes = 0;
        std::string lastMove;
        int lastTurn = 0;                              // when lastMove was used
        double lastLoss = 0;                           // percent lost to the last attack
        bool wish = false;
    };

    LogReader(const Dex& dex, const BattleText& text, const std::vector<FullSet>& ownTeam);

    // One line of the log. Returns the server's lines for it, often none.
    std::vector<std::string> read(const std::string& line);

    Waiting waiting() const;
    int turn() const { return turn_; }
    const Team& team(int side) const { return teams_[side]; }          // 0 = the player, 1 = the opponent
    // Corrects a value the log can't tell: HP in percent of the active Pokemon.
    std::string setHp(int side, double percent);
    const std::vector<std::string>& unknownLines() const { return unknown_; }
    bool ownTeamFits() const { return teamFits_; }                      // false: the log shows another team

private:
    struct Who { int side = -1, mon = -1; bool ok() const { return side >= 0; } };
    using Gaps = BattleText::Gaps;

    void teamLine(const std::string& line);
    void finishTeams();
    void apply(const BattleText::Sentence& sentence, const Gaps& gaps);
    void switchIn(int side, const std::string& fullName, bool dragged);
    void leave(int side);
    void damage(const std::string& id, Who who);
    void heal(const std::string& id, Who who);
    void change(Who who, double percent, const std::string& tail = "", bool exact = false);
    void upkeep();

    Who find(const std::string& text) const;            // "The opposing Great Tusk"
    Who named(const std::string& nickname, int side) const;
    Who activeOf(int side) const { return {side, teams_[side].active}; }
    std::pair<std::string, std::string> splitFullName(const std::string& text) const;   // nickname, species id
    bool acceptable(const std::string& gap, const std::string& text) const;
    Pokemon& mon(Who who) { return teams_[who.side].mons[static_cast<size_t>(who.mon)]; }
    std::string ident(Who who) const;                   // "p2a: Great Tusk"
    std::string condition(Who who) const;               // "62.5/100 brn"
    std::string speciesId(const std::string& name) const;
    std::string baseOf(const std::string& species) const;
    void say(const std::string& line) { out_.push_back(line); }

    const Dex& dex_;
    const BattleText& text_;
    std::array<Team, 2> teams_;
    std::vector<std::string> out_, unknown_;
    std::vector<std::string> header_;                   // the two "A / B / C" lines of team preview
    bool teamNext_ = false, teamsDone_ = false, teamFits_ = true;
    int turn_ = 0;
    bool started_ = false, over_ = false, atTurn_ = false, upkeepDone_ = false, pivot_ = false;
    int mover_ = -1;                                    // who used a move last
    bool stalled_[2] = {false, false};                  // protected itself this turn
    int choppedTurn_[2] = {0, 0};                       // hit by Throat Chop in this turn
    bool charging_[2] = {false, false};                 // first half of a move like Meteor Beam
    bool slept_ = false;                                // the last move was Sleep Talk
    Who confused_;
    Who bracketOwner_;                                  // from "[Gliscor's Poison Heal]", explains the next line
    std::string bracket_, weather_;
};
