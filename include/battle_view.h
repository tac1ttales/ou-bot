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
#include "outcome_clues.h"
#include "play_reader.h"
#include "set_predictor.h"
#include "simulator.h"
#include "skill.h"

std::vector<std::string> splitString(const std::string& text, char sep);

// Our moves that keep doing something else than a set explains, by move. See docs/surprises.md.
struct OddMove { int times = 0; Mon::Odd effect = Mon::Odd::No; double damage = 1; };
using OddMoves = std::map<int, OddMove>;

struct SeenMon {
    std::string name;             // nickname, how the log refers to it
    std::string tempSpecies;      // after Transform
    std::string tempAbility;      // after Skill Swap, Worry Seed, Trace and similar, until it leaves
    Evidence seen;
    bool revealed = false, fainted = false, terastallized = false;
    double hp = 1;                // fraction
    Status status = Status::None;
    int statusTurns = 0;
    bool resting = false, abilityUsed = false;
    int timesHit = 0;
    uint8_t stage = 0;            // a fish in Cramorant's mouth, a hungry Morpeko; see Mon
    uint8_t gender = 0;           // see Mon
    bool loafs = false;           // with Truant, it can't act next turn
    std::string lastItem;         // what it used up last; Harvest and Pickup bring it back
    uint32_t stellarUsed = 0;     // types that Tera Stellar strengthened already, see Mon
    std::string firstItem;        // what it brought, once we know; after a Trick it holds something else
    int tradedOn = 0;             // the turn when it first got another item
    bool rested = false;          // it left since we last saw its HP, so Regenerator has healed it
    bool leftAsItself = false;    // nothing kept its own ability from working when it left
    std::map<std::string, int> ppUsed;
    std::vector<Type> tempTypes;
    std::vector<std::string> movesThisStay;
    double hpSlack = 0;           // how far the shown HP can be off; the server rounds theirs to whole percents
    std::vector<DamageClue> clues;       // hits that say something about its set
    std::vector<std::shared_ptr<OutcomeClue>> outcomes;   // what moves did besides damage, see outcome_clues.h
    std::vector<FullSet> likelySets;     // sets that explain all of these, from studyClues
    std::vector<OddMoves> likelyOdd;     // for each of them, what it still leaves unexplained
};

struct SideView {
    std::vector<SeenMon> mons;
    int active = -1;
    Side live;                    // boosts, volatile conditions, hazards, screens
    std::string lastMove, encoreMove, disabledMove;
    bool copies = false;          // Dancer: its next move is a copy
    bool acted = false;           // moved, switched or was stopped this turn
    bool gimmickUsed = false;
    std::array<int, 3> screenBy{-1, -1, -1};   // who set Reflect, Light Screen and Aurora Veil, as a place in mons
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
        std::map<std::string, double> leadResults;               // our lead: how much better it did against them than the search promised
        std::map<std::pair<std::string, std::string>, std::map<std::string, int>> actions;   // {ours, theirs}: move id or "switch"
        int games = 0, turns = 0, switches = 0;                  // of this player
        SkillEstimate::Evidence skill{};                         // how carefully they chose, see skill.h
        int choices = 0;
        Habits habits{};                          // what they lean toward, with any team
        Traits traits{};                          // the same in more detail, see habit_model.h
        std::shared_ptr<const ReplyModel> personal;   // a network that studied this player, see regulars.h
    };
    void setRecall(Recall recall) { recall_ = std::move(recall); }
    const Recall& recalled() const { return recall_; }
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
    bool oldHabits = false;                       // whether expected() repeats what they did in earlier battles

    const Json& request() const { return request_; }
    int me() const { return me_; }                   // 0 for p1, 1 for p2, -1 unknown
    int turn() const { return turn_; }
    // The battle clock, which only runs when somebody turned it on. Seconds; see pace.h.
    struct Timer { bool running = false; double turn = 0, total = 0; };
    Timer timer;
    const SideView& side(int i) const { return sides_[i]; }
    std::vector<SeenMon> broughtBy(int side) const;  // its team with the items that it started with, to remember it
    bool preview() const { return request_["teamPreview"].asBool(); }

    // A decision the server will accept: how to say it to the server, and to a person.
    struct Option { Choice choice; std::string command, label; };
    std::vector<Option> options() const;

    // Reads the framework of their team from everything shown so far, and lets the guesses at their
    // sets follow it. Call it before every choice, so that it stays up to date.
    FrameworkChances studyTeam(const Frameworks& frameworks);
    // Works out which sets explain what moves did so far. sampleWorld then draws from those, until
    // the next line of the battle arrives. Call it once before each search.
    struct Study { bool damage = true, surprises = true; };
    void studyClues(const SetPredictor& sets, Rng& rng, Study study);
    void studyDamage(const SetPredictor& sets, Rng& rng) { studyClues(sets, rng, {}); }
    // What the last study found out about surprising moves, for a person: "Nuzzle ... : Covert Cloak (97%)".
    const std::vector<std::string>& findings() const { return findings_; }

    // How often a side already chose this in exactly the same position, so that it led back here. Side 0 is us.
    int timesTried(const State& world, int side, Choice c) const;
    bool followHabits = true;                        // expect what they did before in the same position

    // Chance that the opponent's active Pokemon is a disguised Zoroark, as of the last study.
    double disguised() const { return mask_.possible ? mask_.chance : 0; }

    // One complete battle that fits everything seen so far; we are side 0.
    State sampleWorld(const SetPredictor& sets, Rng& rng) const;

    // The same position, but with sets for our team that the opponent could just as well expect
    // after what they have seen of it. Everything that they can see stays as it is.
    State disguise(const State& world, const SetPredictor& sets, Rng& rng) const;

    // The same for a battle between two others, such as a replay. known(side, i) says what to
    // assume about the set of that side's Pokemon i. Side 0 is p1.
    State sampleWatched(const SetPredictor& sets, Rng& rng, const std::function<Evidence(int, size_t)>& known) const;

    // Which of the opponent's choices to expect now, going by how this player acted before: always for
    // their lead, and for later choices only with oldHabits.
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
    void learnItem(SeenMon& mon, const std::string& item) const;
    void learnAbility(SeenMon& mon, const std::string& ability) const;
    void noteDamage(int target, double before);
    bool takePhoto(ClueScene& scene, double ourHp, double theirHp) const;
    void openMove(int side, int move, const std::vector<std::string>& p);
    void closeMove();
    void followMove(const std::vector<std::string>& p);
    void startResidual();
    void quietItems();
    void quietAbilities();
    bool ownAbilityWorks(int side) const;
    void whatStayedQuiet();
    void hitFromTheGround();
    void newAbility(SeenMon& mon, const std::string& now, const std::string& before) const;
    void broughtDown(Side& live, const std::string& move) const;
    static bool hasClues(const SeenMon& mon, Study what) { return !mon.fainted && ((what.damage && !mon.clues.empty()) || (what.surprises && !mon.outcomes.empty())); }
    double study(SeenMon& mon, const SetPredictor& sets, Rng& rng, Study what);    // returns how well its usual sets explain the clues
    struct Arrival { int who = -1, look = -1; unsigned fainted = 0; };
    // Several stories about who was who, because a disguise that left without breaking can still come out later.
    struct Story { std::vector<SeenMon> mons; std::vector<Arrival> parties; double chance = 1, odds = 0; double part(bool disguised) const; };
    const Story* likeliest(bool disguised) const;
    double chanceOfLook(const std::vector<Arrival>& parties, int look, unsigned fainted) const;
    bool couldLookLike(const SeenMon& mon, double hp, Status status) const;
    void arrives(int shown, double hp, Status status);
    void settleDisguise();
    void keepLikely(std::vector<Story>& stories);
    void takeOffMask(const std::string& species);
    void revived(int side, const SeenMon& mon);
    SideView unmasked() const;
    SeenMon afterStay(const SeenMon& mon, const SeenMon& now) const;
    void watchMask(const std::vector<std::string>& p);
    void studyMask(const SetPredictor& sets, Rng& rng, Study what);
    OddMoves oddMoves(const SeenMon& mon, const FullSet& set, const Simulator& sim, Study what) const;
    std::string place() const;
    void nextPlace();
    std::string nameOf(const State& world, int side, Choice c) const;
    Choice usualHere(const State& world, const ChoiceList& legal, Rng& rng) const;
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
    void copyMemory(Mon& mon, const SeenMon& seen) const;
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
    int weatherTurns_ = 0, terrainTurns_ = 0, trickRoom_ = 0, gravity_ = 0, magicRoom_ = 0;
    // Who just came in, and into what: an Air Balloon and many abilities would be announced next.
    struct Entry { bool fresh = false, foeThere = false; Weather weather = Weather::None; Terrain terrain = Terrain::None; };
    std::array<Entry, 2> came_{};
    std::array<int, 2> rockCheck_{-1, -1};   // slot of each side that should take Stealth Rock damage

    struct SpeedNote { bool valid = false; int mine = 0; double theirFactor = 1; std::string myMon, theirMon; } note_;
    // The last move with Tera Stellar, until we know that it hit: whose, and which type it used up.
    struct StellarHit { int side = -1, slot = -1; uint32_t type = 0; } stellarHit_;
    // The attack that is landing right now, so that we know what caused the damage.
    struct Strike { int side = -1, move = -1, hits = 0; bool crit = false; } strike_;
    std::shared_ptr<OutcomeClue> watched_;   // the move that is happening right now
    std::array<int, 2> watchedMons_{-1, -1};
    std::array<bool, 2> itemLost_{};
    bool targetDamaged_ = false, ateBerry_ = false;
    // The end of a turn, when items such as Leftovers work: who is there, its HP just before, and whether something else filled it.
    bool residual_ = false, healedFull_ = false, healBlocked_ = false, restHealed_ = false;
    int restMon_ = -1;
    double restHp_ = 1;
    Status restStatus_ = Status::None;
    bool statusHurt_ = false;                // poison or a burn took HP
    // Every position so far, and how often each side did what in it. See place().
    std::map<std::string, std::array<std::map<std::string, int>, 2>> beenHere_;
    std::string here_;
    std::array<std::string, 2> did_;         // this turn
    std::vector<std::string> findings_;
    // Zoroark can look like another Pokemon; see disguise.cpp. All of this is about the opponent's side.
    int zoroark_ = -1, stay_ = 0;            // its place in their team, and how often somebody of theirs came in
    struct Mask {
        bool possible = false, real = false; // they have a Zoroark; but this one is certainly what it looks like
        bool wasHit = false;                 // a hit breaks the disguise, so without that message it is real
        bool broke = false;                  // we saw the disguise break
        bool quietItem = false;              // the item that the real one has did nothing
        int shown = -1;                      // what it looks like, as a place in their team
        double odds = 0, chance = 0;         // when it came in; now
        SeenMon before, zoroarkBefore;       // both of them just before
        std::vector<std::string> quiet;      // abilities that would have been announced
        SideView other;                      // the battle as it is if this is Zoroark
    } mask_;
    std::vector<Story> stories_;             // as they were when the active Pokemon came in; the best one first
    bool studied_ = false;                   // likelySets are up to date
    struct FirstMove { int side = -1, priority = 0; } firstMove_;
};
