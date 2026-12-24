// Follows one battle from Showdown's log and turns it into States for the search.
#pragma once
#include <map>
#include <string>
#include <vector>

#include "json.h"
#include "set_predictor.h"
#include "simulator.h"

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
    std::map<std::string, int> ppUsed;
    std::vector<Type> tempTypes;
    std::vector<std::string> movesThisStay;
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

    const Json& request() const { return request_; }
    int me() const { return me_; }                   // 0 for p1, 1 for p2, -1 unknown
    int turn() const { return turn_; }
    const SideView& side(int i) const { return sides_[i]; }
    bool preview() const { return request_["teamPreview"].asBool(); }

    // A decision the server will accept: how to say it to the server, and to a person.
    struct Option { Choice choice; std::string command, label; };
    std::vector<Option> options() const;

    // One complete battle that fits everything seen so far; we are side 0.
    State sampleWorld(const SetPredictor& sets, Rng& rng) const;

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
    void endOfTurn();
    void checkBoots();
    void inferSpeed(int side, const std::string& moveId);
    Mon myMon(size_t index) const;

    const Dex& dex_;
    Json request_;
    std::vector<FullSet> ownTeam_;
    int me_ = -1, turn_ = 0;
    std::array<SideView, 2> sides_;
    Weather weather_ = Weather::None;
    Terrain terrain_ = Terrain::None;
    int weatherTurns_ = 0, terrainTurns_ = 0, trickRoom_ = 0;
    int rockCheck_ = -1;          // opposing slot that should take Stealth Rock damage

    struct SpeedNote { bool valid = false; int mine = 0; double theirFactor = 1; std::string myMon, theirMon; } note_;
    struct FirstMove { int side = -1, priority = 0; } firstMove_;
};
