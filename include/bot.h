// The players. Each one looks at a BattleView and picks one of its options.
#pragma once
#include <memory>
#include <string>

#include "battle_view.h"
#include "influence.h"
#include "pace.h"
#include "search.h"

class Bot {
public:
    virtual ~Bot() = default;
    virtual std::string name() const = 0;
    // Returns an index into options, which always has at least two entries.
    virtual size_t choose(BattleView& view, const std::vector<BattleView::Option>& options) = 0;
    virtual void finished(double) {}   // the battle is over: 1 = won, 0 = lost

    struct Idea { std::string label; double share = 0, winChance = 0.5; };   // share: part of the search spent on it
    int reply = 0;                 // --reply: how much it relies on the prediction of the opponent, for the saved data
    std::string lastThought;       // one line on why, for the battle log
    std::vector<Idea> lastIdeas;   // the same as numbers, for the saved data
};

// kind: "search", "maxdamage" or "random"
std::unique_ptr<Bot> makeBot(const std::string& kind, const Simulator& sim, const SetPredictor& sets, const SearchOptions& options,
                             const PaceOptions& pace = {}, std::vector<std::shared_ptr<Influence>> influences = {});
