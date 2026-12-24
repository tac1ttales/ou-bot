#include <cstdio>
#include <stdexcept>

#include "bot.h"

namespace {

class RandomBot : public Bot {
public:
    explicit RandomBot(uint64_t seed) : rng_(seed) {}
    std::string name() const override { return "random"; }
    size_t choose(BattleView&, const std::vector<BattleView::Option>& options) override { return rng_.below(static_cast<int>(options.size())); }

private:
    Rng rng_;
};

// Uses the move with the highest expected damage now. Never switches by choice.
class MaxDamageBot : public Bot {
public:
    MaxDamageBot(const Simulator& sim, const SetPredictor& sets, uint64_t seed) : sim_(sim), sets_(sets), rng_(seed) {}
    std::string name() const override { return "maxdamage"; }
    size_t choose(BattleView& view, const std::vector<BattleView::Option>& options) override {
        size_t best = rng_.below(static_cast<int>(options.size()));
        double bestDamage = -1;
        const State s = view.sampleWorld(sets_, rng_);
        if (s.sides[0].active < 0 || s.sides[1].active < 0) return best;
        for (size_t i = 0; i < options.size(); i++) {
            const Choice c = options[i].choice;
            if (!c.isMove() || c.code == Choice::kStruggle || c.gimmick()) continue;
            const MoveData& move = sim_.dex().move(s.sides[0].mon().moves[c.slot()].id);
            double damage = 0;
            if (move.damaging()) {
                damage = calcDamage(sim_.dex(), s, 0, move).at(92) * (move.accuracy ? move.accuracy / 100.0 : 1.0);
                damage *= (move.minHits + move.maxHits) / 2.0;
            }
            if (damage > bestDamage) { bestDamage = damage; best = i; }
        }
        return best;
    }

private:
    const Simulator& sim_;
    const SetPredictor& sets_;
    Rng rng_;
};

class SearchBot : public Bot {
public:
    SearchBot(const Simulator& sim, const SetPredictor& sets, const SearchOptions& options) : sim_(sim), sets_(sets), options_(options), rng_(options.seed) {}
    std::string name() const override { return "search"; }
    size_t choose(BattleView& view, const std::vector<BattleView::Option>& options) override {
        SearchOptions o = options_;
        o.seed = rng_.next();
        o.rootChoices.clear();
        for (const auto& option : options) o.rootChoices.push_back(option.choice);
        const SearchResult result = search(sim_, [&](Rng& rng) { return view.sampleWorld(sets_, rng); }, o);
        view.rememberSpeeds(view.sampleWorld(sets_, rng_));

        lastThought = "searched " + std::to_string(result.iterations) + " positions:";
        for (size_t i = 0; i < result.actions.size(); i++) {
            for (const auto& option : options) {
                if (!(option.choice == result.actions[i].choice)) continue;
                lastIdeas.push_back({option.label, result.actions[i].share, result.actions[i].value});
                if (i >= 4) break;   // the log only shows the best four
                char text[128];
                std::snprintf(text, sizeof text, " [%s %.0f%% of visits, win %.0f%%]", option.label.c_str(), 100 * result.actions[i].share, 100 * result.actions[i].value);
                lastThought += text;
                break;
            }
        }
        for (const ActionResult& action : result.actions)
            for (size_t i = 0; i < options.size(); i++)
                if (options[i].choice == action.choice) return i;
        return 0;
    }

private:
    const Simulator& sim_;
    const SetPredictor& sets_;
    SearchOptions options_;
    Rng rng_;
};

}  // namespace

std::unique_ptr<Bot> makeBot(const std::string& kind, const Simulator& sim, const SetPredictor& sets, const SearchOptions& options) {
    if (kind == "search") return std::make_unique<SearchBot>(sim, sets, options);
    if (kind == "maxdamage") return std::make_unique<MaxDamageBot>(sim, sets, options.seed);
    if (kind == "random") return std::make_unique<RandomBot>(options.seed);
    throw std::runtime_error("unknown bot: " + kind);
}
