// Studies the players that we meet again and again.
//
// ReplyModel (reply_model.h) knows what people in general do. Some players are different, above all bots: they
// play the same way every time, but not the way people do. So for everybody we have played a few times, this
// makes a copy of that network and lets it learn from our battles against them, one after the other. The copy
// then helps to predict their next battle. See docs/predicting-opponents.md.
//
// It works in the background: when the bot starts, it goes through the saved battles, and after every battle
// it learns from that one. Until a copy is ready, the bot plays without it.
#pragma once
#include <condition_variable>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "expectation.h"
#include "set_predictor.h"

class Regulars {
public:
    Regulars(const Simulator& sim, const SetPredictor& sets, std::shared_ptr<const PeopleModels> people);
    ~Regulars();                                 // stops at once, even in the middle of studying

    // Our battles against them, oldest first. side: which player they were, 0 = p1. log: as BattleRecord has it.
    void add(const std::string& opponent, int side, std::string log);
    // The network for this player, or null when we don't know them well enough (yet).
    std::shared_ptr<const ReplyModel> of(const std::string& opponent) const;
    void finish();                               // waits until everything added so far has been studied

private:
    struct Battle { std::string opponent, log; int side; };
    struct Lesson { ReplyModel::Question question; int picked; };
    struct Player {
        std::deque<Battle> waiting;              // the first battles, until there are enough of them
        std::vector<Lesson> lessons;             // every choice we saw
        std::shared_ptr<const ReplyModel> network;
        int battles = 0;
    };

    void work();
    std::vector<Lesson> read(const Battle& battle, Rng& rng) const;
    void study(Player& player, const Battle& battle, Rng& rng);

    const Simulator& sim_;
    const SetPredictor& sets_;
    std::shared_ptr<const PeopleModels> people_;
    std::map<std::string, Player> players_;      // only the background thread changes it
    mutable std::mutex mutex_;                   // protects queue_, networks and the flags
    std::condition_variable changed_;
    std::deque<Battle> queue_;
    std::map<std::string, std::shared_ptr<const ReplyModel>> networks_;
    bool busy_ = false, stop_ = false;
    std::thread thread_;
};
