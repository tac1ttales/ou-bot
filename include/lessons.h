// Learning from every loss: going back to where it went wrong.
//
// The bot remembers its decisions during a battle. After a defeat it finds the turns where its
// winning chances dropped most and thinks about each of them for much longer than it could while
// playing. That tells how good the position really was, and which choice was better. One long look
// at the right position teaches more than the result of the battle, which also depends on luck.
//
// The answers correct what the bot knows about its own team; see correct() in mastery.h.
#pragma once
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "influence.h"
#include "search.h"

// One decision of a battle, kept until we know who won.
struct Moment {
    std::vector<State> worlds;    // some guesses at the whole situation; we are side 0
    Choice played;
    double winChance = 0.5;       // as it seemed during the battle
    int turn = 0;
};

struct StudyOptions {
    int turns = 3;                // how many turning points to look at
    double timesLonger = 10;      // than the normal search
};

// The moments right before the biggest drops, biggest first.
std::vector<size_t> turningPoints(const std::vector<Moment>& moments, int count);

// What a long look at one moment found.
struct Finding {
    size_t moment = 0;
    Choice better;                // what we played, when nothing was better
    double truth = 0.5;           // win chance in that position
    double cost = 0;              // win chance lost by what we played, 0 = none
};
// Thinks long about the turning points of a lost battle. search: as it was during the battle.
std::vector<Finding> studyLoss(const Simulator& sim, const std::vector<Moment>& moments, SearchOptions search, const StudyOptions& options);

// A finding on paper: one line in the notebook.
struct LossLesson {
    std::vector<std::string> team;                       // our species, sorted
    int turn = 0;
    std::string mine, theirs;                            // the Pokemon in battle
    std::string played, better;                          // move ids, "+tera" added when it Terastallized, or "switch:" and a species
    double before = 0.5, truth = 0.5, cost = 0;
    std::vector<std::pair<std::string, float>> facts;    // what the judge knows about the position; see factsOf() in mastery.h
};
void appendLessons(const std::string& path, const std::vector<LossLesson>& lessons);
// Skips lines that it doesn't understand, such as a half-written last one.
std::vector<LossLesson> loadLessons(const std::string& path);

// Watches the bot's battles and studies the lost ones in the background. It has no wishes about
// the choices: we tried "in this matchup, this move was wrong last time", and it didn't help.
class LossCoach : public Influence {
public:
    // path: the notebook. search: the bot's normal settings.
    LossCoach(const Simulator& sim, std::string path, const SearchOptions& search, const StudyOptions& options = {});
    ~LossCoach() override;
    std::string name() const override { return "lessons"; }
    void decided(const BattleView& view, const SearchResult& result, const ActionResult& picked) override;
    void finished(double result) override;
    void wait();                  // until the running study is done

private:
    const Simulator& sim_;
    std::string path_;
    SearchOptions search_;
    StudyOptions options_;
    std::vector<Moment> moments_;
    std::thread studying_;
};
