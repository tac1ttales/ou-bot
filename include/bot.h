// The players. Each one looks at a BattleView and picks one of its options.
#pragma once
#include <memory>
#include <string>

#include "battle_view.h"
#include "search.h"

class Bot {
public:
    virtual ~Bot() = default;
    virtual std::string name() const = 0;
    // Returns an index into options, which always has at least two entries.
    virtual size_t choose(BattleView& view, const std::vector<BattleView::Option>& options) = 0;
    std::string lastThought;   // one line on why, for the battle log
};

// kind: "search", "maxdamage" or "random"
std::unique_ptr<Bot> makeBot(const std::string& kind, const Simulator& sim, const SetPredictor& sets, const SearchOptions& options);
