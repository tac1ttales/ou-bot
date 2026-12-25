// Follows one battle from Showdown's log and turns it into States for the search.
#pragma once
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "damage_clues.h"
#include "expectation.h"
#include "frameworks.h"
#include "json.h"
#include "play_reader.h"
#include "set_predictor.h"
#include "simulator.h"
#include "skill.h"

std::vector<std::string> splitString(const std::string& text, char sep);

struct SeenMon {
    std::string name;             // nickname, how the log refers to it
    std::string tempSpecies;      // after Transform
    Evidence seen;
    bool revealed = false, fainted = false, terastallized = false;
    double hp = 1;                // fraction
    Status status = Status::None;
    int statusTurns = 0;
    bool resting = false, abilityUsed = false;
    int timesHit = 0;
    bool rested = false;          // it left since we last saw its HP, so Regenerator has healed it
    std::map<std::string, int> ppUsed;
    std::vector<Type> tempTypes;
    std::vector<std::string> movesThisStay;
    double hpSlack = 0;           // how far the shown HP can be off; the server rounds theirs to whole percents
    std::vector<DamageClue> clues;       // hits that say something about its set
    std::vector<FullSet> likelySets;     // sets that explain those hits, from studyDamage
};

struct SideView {
    std::vector<SeenMon> mons;
    int active = -1;
    Side live;                    // boosts, volatile conditions, hazards, screens
    std::string lastMove, encoreMove, disabledMove;
    bool acted = false;           // moved, switched or was stopped this turn
    bool gimmickUsed = false;
};

class BattleView {
public:
    explicit BattleView(const Dex& dex) : dex_(dex) {}

    void handleLine(const std::string& line);        // one "|command|args" line
    void setRequest(Json request);
    // The team we brought. The server never repeats our natures and training,
    // and without them the stats after a Mega Evolution could only be guessed.
    void setOwnTeam(std::vector<FullSet> team) { ownTeam_ = std::move(team); }
    const std::vector<FullSet>& ownTeam() const { return ownTeam_; }

    // What earlier battles taught us about this player and this team; see opponent_memory.h.
    // Species are written without their forme.
    struct Recall {
        struct Keep { double item = 0, tera = 0, moves = 0; };   // chance that each part is unchanged
        struct Set { Evidence seen; Keep keep; };
        std::map<std::string, std::vector<Set>> sets;            // every world draws one of them
        int shared = 0;                                          // Pokemon in common with the known team
        std::string source;                                      // whose team it was
        double rocksMoved = 0;                                   // chance that a new Pokemon sets Stealth Rock
        std::map<std::string, double> leads;                     // chance to start with it
        std::map<std::pair<std::string, std::string>, std::map<std::string, int>> actions;   // {ours, theirs}: move id or "switch"
        int games = 0, turns = 0, switches = 0;                  // of this player
        SkillEstimate::Evidence skill{};                         // how carefully they chose, see skill.h
        int choices = 0;
        Habits habits{};                          // what they lean toward, with any team
        Traits traits{};                          // the same in more detail, see habit_model.h
    };
    void setRecall(Recall recall) { recall_ = std::move(recall); }
    SkillEstimate& skill() { return skill_; }
    const SkillEstimate& skill() const { return skill_; }
    Expectation& expectation() { return expectation_; }
    const Expectation& expectation() const { return expectation_; }
    const SeenPlay& theirPlay() const { return readers_[1 - std::max(0, me_)].play(); }   // their choices so far
    const SeenPlay& playOf(int side) const { return readers_[side].play(); }                 // 0 for p1, 1 for p2
    Past theirPast() const { return {&playOf(1 - std::max(0, me_)), &playOf(std::max(0, me_)), turn_}; }
    std::vector<std::string> theirSpecies() const;
    // Our guesses about one Pokemon, by name, to see which ones their choices support.
    std::vector<std::string> guessesFor(const Mon& mon) const;
    double followClues = 0;                          // how much sampleWorld listens to SkillEstimate::clues

    const Json& request() const { return request_; }
    int me() const { return me_; }                   // 0 for p1, 1 for p2, -1 unknown
    int turn() const { return turn_; }
    // The battle clock, which only runs when somebody turned it on. Seconds; see pace.h.
    struct Timer { bool running = false; double turn = 0, total = 0; };
    Timer timer;
    const SideView& side(int i) const { return sides_[i]; }
    bool preview() const { return request_["teamPreview"].asBool(); }

    // A decision the server will accept: how to say it to the server, and to a person.
    struct Option { Choice choice; std::string command, label; };
    std::vector<Option> options() const;

    // Reads the framework of their team from everything shown so far, and lets the guesses at their
    // sets follow it. Call it before every choice, so that it stays up to date.
    FrameworkChances studyTeam(const Frameworks& frameworks);
    // Works out which sets explain the damage so far. sampleWorld then draws from those, until
    // the next line of the battle arrives. Call it once before each search.
    void studyDamage(const SetPredictor& sets, Rng& rng);

    // One complete battle that fits everything seen so far; we are side 0.
    State sampleWorld(const SetPredictor& sets, Rng& rng) const;

    // The same position, but with sets for our team that the opponent could just as well expect
    // after what they have seen of it. Everything that they can see stays as it is.
    State disguise(const State& world, const SetPredictor& sets, Rng& rng) const;

    // The same for a battle between two others, such as a replay. known(side, i) says what to
    // assume about the set of that side's Pokemon i. Side 0 is p1.
    State sampleWatched(const SetPredictor& sets, Rng& rng, const std::function<Evidence(int, size_t)>& known) const;

    // Which of the opponent's choices to expect now, going by how this player acted before.
    // Drawn anew for each world, and often empty, which means "anything".
    ChoiceList expected(const State& world, const ChoiceList& legal, Rng& rng) const;

    // Call when choosing a move, so the next turn's move order can bound the opponent's speed.
    void rememberSpeeds(const State& world);

private:
    SeenMon* find(const std::string& ident);         // "p2a: Nick"
    int sideOf(const std::string& ident) const { return ident.size() > 1 && ident[1] == '2' ? 1 : 0; }
    void switchIn(const std::vector<std::string>& p, bool replace);
    void readHp(SeenMon& mon, const std::string& condition);
    void onMove(const std::vector<std::string>& p);
    void onStart(const std::vector<std::string>& p);
    void onEnd(const std::vector<std::string>& p);
    void readSource(const std::vector<std::string>& p);
    void learnAbility(SeenMon& mon, const std::string& ability) const;
    void noteDamage(int target, double before);
    void endOfTurn();
    void checkBoots(int side);
    void inferSpeed(int side, const std::string& moveId);
    std::string knownItem(int side) const;
    std::string knownAbility(int side) const;
    Mon myMon(size_t index) const;
    std::string baseOf(const std::string& species) const;
    Evidence withRecall(const Evidence& seen, Rng& rng) const;
    Mon withClues(const Mon& first, const std::function<Mon()>& another, Rng& rng) const;
    void fillHidden(Side& side, const SideView& view, const SetPredictor& sets, Rng& rng, const std::function<Evidence(size_t)>& known) const;
    void nameSlots(Side& side, const SideView& view) const;
    void setField(State& s) const;
    int newRocksUser(const SetPredictor& sets, Rng& rng) const;

    const Dex& dex_;
    Json request_;
    std::vector<FullSet> ownTeam_;
    Recall recall_;
    SkillEstimate skill_;
    Expectation expectation_;
    std::array<PlayReader, 2> readers_{PlayReader(0), PlayReader(1)};
    int me_ = -1, turn_ = 0, lastMover_ = -1;
    std::array<SideView, 2> sides_;
    Weather weather_ = Weather::None;
    Terrain terrain_ = Terrain::None;
    int weatherTurns_ = 0, terrainTurns_ = 0, trickRoom_ = 0;
    std::array<int, 2> rockCheck_{-1, -1};   // slot of each side that should take Stealth Rock damage

    struct SpeedNote { bool valid = false; int mine = 0; double theirFactor = 1; std::string myMon, theirMon; } note_;
    // The attack that is landing right now, so that we know what caused the damage.
    struct Strike { int side = -1, move = -1, hits = 0; bool crit = false; } strike_;
    bool studied_ = false;                   // likelySets are up to date
    struct FirstMove { int side = -1, priority = 0; } firstMove_;
};
