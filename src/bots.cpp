#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>
#include <stdexcept>

#include "bot.h"
#include "circles.h"
#include "game_plan.h"
#include "human_model.h"
#include "mastery.h"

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
    SearchBot(const Simulator& sim, const SetPredictor& sets, const SearchOptions& options, const PaceOptions& pace, std::vector<std::shared_ptr<Influence>> influences)
        : sim_(sim), sets_(sets), options_(options), pace_(pace), influences_(std::move(influences)), rng_(options.seed) {
        if (options.expectPeople) reply = static_cast<int>(options.replyShare * 100 + 0.5);
    }
    std::string name() const override { return "search"; }
    size_t choose(BattleView& view, const std::vector<BattleView::Option>& options) override {
        SearchOptions o = options_;
        o.seed = rng_.next();
        o.rootChoices.clear();
        for (const auto& option : options) o.rootChoices.push_back(option.choice);
        o.expected = [&](const State& world, const ChoiceList& legal, Rng& rng) { return view.expected(world, legal, rng); };
        if (o.disguises > 0) o.disguise = [&](const State& world, Rng& rng) { return view.disguise(world, sets_, rng); };
        if (o.masteries && !view.ownTeam().empty()) o.team = practiced(view.ownTeam());
        SkillEstimate& skill = view.skill();
        skill.update(view.theirPlay());
        view.followClues = options_.followClues;
        view.oldHabits = options_.oldHabits;
        o.askTheirs = true;      // judge their choices even when we don't act on it, for the records
        if (options_.theirCareless > 0) {
            // The less we have seen, the more we expect a strong opponent: hoping for a mistake
            // that doesn't come is worse than missing a chance.
            o.theirCareless = options_.theirCareless * skill.mistakes();
            o.theirTemperature = skill.temperature();
            o.theirLean = skill.lean();
            o.theirRating = skill.rating();
            if (o.people) o.theirTemperature = usualTemperature(o.theirRating) * skill.comparedToRating();
        }
        // The prediction is only for turns on which both choose at the same time. What people send in after
        // a Pokemon fainted, it never learned.
        Expectation& expectation = view.expectation();
        expectation.update(options_, view.theirPlay());
        const bool bothChoose = view.me() >= 0 && !view.preview() && !view.request()["forceSwitch"][size_t{0}].asBool();
        if (bothChoose) expectation.guide(o, sim_, view.theirPast());
        // Bold predictions are expected as often as this player makes them, and not every turn.
        o.theirBold = options_.theirBold * skill.trust() * skill.bold();
        double stakes = 1;
        for (const auto& influence : influences_) stakes = std::max(stakes, influence->stakes(view));
        std::string framework;
        view.followHabits = options_.surprises;
        if (options_.frameworks || options_.readDamage || options_.surprises) {      // takes a few milliseconds, which the search gives up
            const auto start = std::chrono::steady_clock::now();
            // First the team, because the sets that explain the damage are drawn with its hints.
            if (options_.frameworks) framework = describe(view.studyTeam(*options_.frameworks));
            view.studyClues(sets_, rng_, {options_.readDamage, options_.surprises});
            const auto spent = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
            o.milliseconds = std::max(o.milliseconds / 2, o.milliseconds - static_cast<int>(spent));
        }
        const int before = options_.leaveCircles && !view.preview() ? circles_.visit(view) : 0;
        SearchResult result = pace_.think(sim_, [&](Rng& rng) { return view.sampleWorld(sets_, rng); }, o, stakes, fewLeft(view), pace_.limitFor(view.timer));
        bool leftCircle = false;
        if (before > 0 && !result.actions.empty() && Circles::stuck(before, result.actions[0])) {
            const Choice usual = result.actions[0].choice;
            std::erase_if(o.rootChoices, [&](Choice c) { return !Circles::insteadOf(before, usual, c); });
            if (!o.rootChoices.empty()) {
                o.milliseconds /= 2;
                SearchResult other = search(sim_, [&](Rng& rng) { return view.sampleWorld(sets_, rng); }, o);
                if (!other.actions.empty() && Circles::worthIt(before, result.actions[0], other.actions[0])) {
                    result = std::move(other);
                    leftCircle = true;
                }
            }
        }
        const State guess = view.sampleWorld(sets_, rng_);
        view.rememberSpeeds(guess);

        lastThought = (leftCircle ? "leaving a circle, " : "") + ("searched " + std::to_string(result.iterations)) + " positions:";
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
        if (!framework.empty()) lastThought += " | Their team: " + framework + ".";
        for (const std::string& finding : view.findings()) lastThought += " | Surprise: " + finding + ".";
        if (!o.judgeFor && o.weights.usesPlan()) {
            const GamePlan plan(sim_.dex(), guess);
            lastThought += " | Plan: " + plan.describe(guess, 0) + ". Theirs: " + plan.describe(guess, 1) + ".";
        }
        if (bothChoose) lastThought += teraForecast(result);
        if (bothChoose) expectation.expect(o, sim_, view.theirPast(), result);
        if (!view.preview()) skill.expect(view.turn(), theirOptions(view, result));
        if (view.preview()) learnFromLeads(view, result);
        const ActionResult picked = options_.ownPerson ? likeAPerson(result) : options_.ownBold > 0 && rng_.unit() < options_.ownBold ? predict(result) : options_.ownTemperature > 0 ? careless(result.actions) : vary(options_.surprises ? moveOn(view, guess, wishes(view, result)) : wishes(view, result));
        for (const auto& influence : influences_) influence->decided(view, result, picked);
        for (size_t i = 0; i < options.size(); i++)
            if (options[i].choice == picked.choice) return i;
        for (const ActionResult& action : result.actions)
            for (size_t i = 0; i < options.size(); i++)
                if (options[i].choice == action.choice) return i;
        return 0;
    }

    void finished(double result) override { circles_ = Circles(); for (const auto& influence : influences_) influence->finished(result); }

private:
    // " | Tera: 17% that they Terastallize now. Type if they do: Steel 82%, Fire 11%." For the log.
    std::string teraForecast(const SearchResult& result) const {
        if (sim_.dex().rules().gimmick != rules::Gimmick::Terastallize || result.theirs.empty()) return "";
        std::map<std::string, double> types;
        double now = 0;
        for (const WorldResult& w : result.theirs) {
            const Side& side = w.world.sides[1];
            if (side.gimmickUsed || side.active < 0 || !side.mon().alive()) return "";
            for (const ActionResult& a : w.actions) if (a.choice.gimmick()) { now += a.share; types[typeName(side.mon().teraType)] += a.share; }
        }
        std::vector<std::pair<double, std::string>> likely;
        for (const auto& [type, share] : types) likely.push_back({share, type});
        std::sort(likely.rbegin(), likely.rend());
        char text[64];
        std::snprintf(text, sizeof text, " | Tera: %.0f%% that they Terastallize now", 100 * now / static_cast<double>(result.theirs.size()));
        std::string out = text;
        for (size_t i = 0; i < likely.size() && i < 3 && now > 0; i++) {
            std::snprintf(text, sizeof text, "%s %s %.0f%%", i ? "," : ". Type if they do:", likely[i].second.c_str(), 100 * likely[i].first / now);
            out += text;
        }
        return out + ".";
    }

    // What the bot learned about the team it plays now; null for a team it has not practiced.
    std::shared_ptr<const TeamJudge> practiced(const std::vector<FullSet>& team) {
        std::vector<std::string> species = speciesOf(sim_.dex(), team);
        if (species != judgedTeam_) {     // a new battle with another team
            teamJudge_ = nullptr;
            if (const Mastery* m = findMastery(sim_.dex(), *options_.masteries, team)) teamJudge_ = m->judge(sim_.dex(), options_.weights);
            judgedTeam_ = std::move(species);
        }
        return teamJudge_;
    }

    // At most five Pokemon left in total, and we have seen all of theirs.
    static bool fewLeft(const BattleView& view) {
        if (view.preview() || view.me() < 0) return false;
        int left = 0;
        for (int side = 0; side < 2; side++) {
            const auto& mons = view.side(side).mons;
            left += 6 - static_cast<int>(mons.size());                     // not even seen at team preview
            for (const SeenMon& m : mons) {
                left += !m.fainted;
                if (side != view.me() && !m.fainted && !m.revealed) return false;
            }
        }
        return left <= 5;
    }

    // Puts the lead first that is best after what earlier games against this team taught us, and drops
    // the ones that are clearly worse. The search alone finds the same leads best every time, also when
    // it keeps losing with them.
    void learnFromLeads(const BattleView& view, SearchResult& result) {
        const auto& lessons = view.recalled().leadResults;
        auto& actions = result.actions;
        if (lessons.empty() || actions.empty()) return;
        const double most = actions[0].value, least = 0.03 * actions[0].share;
        const Choice usual = actions[0].choice;
        const auto score = [&](const ActionResult& a) {
            const size_t slot = static_cast<size_t>(a.choice.slot());
            const int species = slot < view.ownTeam().size() ? sim_.dex().speciesIndex(view.ownTeam()[slot].species) : -1;
            const auto lesson = species < 0 ? lessons.end() : lessons.find(sim_.dex().species(species).base);
            return std::min(a.value, most) + (lesson == lessons.end() ? 0 : lesson->second);
        };
        // At team preview all leads look about equally good, so nearly every one may take over. Only
        // a lead that was hardly searched has an unreliable win chance.
        std::erase_if(actions, [&](const ActionResult& a) { return a.share < least; });
        std::stable_sort(actions.begin(), actions.end(), [&](const ActionResult& a, const ActionResult& b) { return score(a) > score(b) + 1e-9; });
        const double best = score(actions[0]);
        std::erase_if(actions, [&](const ActionResult& a) { return score(a) < best - kNearlyEqual; });
        const bool avoided = std::none_of(actions.begin(), actions.end(), [&](const ActionResult& a) { return a.choice == usual; });
        if (avoided) lastThought += " | The usual lead did worse against this team than I expected, so I try another one.";
    }

    // The choices with the influences' wishes added. The best choice stays first unless another
    // one is about as good and somebody wishes for it.
    std::vector<ActionResult> wishes(const BattleView& view, const SearchResult& result) const {
        std::vector<ActionResult> actions = result.actions;
        if (influences_.empty() || actions.empty()) return actions;
        size_t best = 0;
        double bestScore = -1;
        for (size_t i = 0; i < actions.size(); i++) {
            // A choice that was hardly searched has an unreliable win chance.
            if (actions[i].share < 0.3 * actions[0].share || actions[i].value < actions[0].value - kMostNudge) continue;
            double nudge = 0;
            for (const auto& influence : influences_) nudge += influence->nudge(view, result, actions[i]);
            nudge = std::clamp(nudge, -kMostNudge, kMostNudge);
            const double score = (i == 0 ? actions[0].value : std::min(actions[i].value, actions[0].value)) + nudge;
            if (score > bestScore + 1e-9) { bestScore = score; best = i; }
        }
        std::rotate(actions.begin(), actions.begin() + static_cast<long>(best), actions.begin() + static_cast<long>(best) + 1);
        return actions;
    }

    // Somebody who does the same thing in the same position goes around in circles. So the more often we
    // tried a choice here, the more readily another one that is about as good takes its place.
    std::vector<ActionResult> moveOn(const BattleView& view, const State& world, std::vector<ActionResult> actions) {
        if (view.preview() || actions.empty()) return actions;
        const int tried = view.timesTried(world, 0, actions[0].choice);
        if (tried < kCircles) return actions;
        if (outlasts(view, world, actions[0].choice)) {
            lastThought += " | Nothing changed " + std::to_string(tried) + " times, but their move runs out of PP before ours.";
            return actions;
        }
        size_t best = 0;
        double bestScore = -1;
        for (size_t i = 0; i < actions.size(); i++) {
            if (actions[i].share < 0.1 * actions[0].share) continue;        // hardly searched, so its win chance is unreliable
            const int times = view.timesTried(world, 0, actions[i].choice);
            const double score = std::min(actions[i].value, actions[0].value) - (times >= kCircles ? 0.01 * std::min(times, 5) : 0);
            if (score > bestScore + 1e-9) { bestScore = score; best = i; }
        }
        if (best == 0) return actions;
        lastThought += " | Nothing changed " + std::to_string(tried) + " times, so something else now.";
        return {actions[best]};
    }

    // Both keep using moves that do nothing, and theirs is used up first. Then waiting is worth something.
    static bool outlasts(const BattleView& view, const State& world, Choice ours) {
        const Side &me = world.sides[0], &them = world.sides[1];
        if (!ours.isMove() || ours.code == Choice::kStruggle || me.active < 0 || them.active < 0 || them.lastMove < 0) return false;
        return view.timesTried(world, 1, Choice::move(them.lastMove)) >= kCircles && them.mon().moves[them.lastMove].pp < me.mon().moves[ours.slot()].pp;
    }

    std::vector<SkillEstimate::World> theirOptions(const BattleView& view, const SearchResult& result) const {
        const Dex& dex = sim_.dex();
        std::vector<SkillEstimate::World> out;
        for (const WorldResult& w : result.theirs) {
            const Side& side = w.world.sides[1];
            if (side.active < 0) continue;
            SkillEstimate::World& options = out.emplace_back();
            std::vector<size_t> likely;              // our replies that they could expect
            double total = 0;
            for (size_t r = 0; r < w.ours.size(); r++) if (w.ours[r].share >= kPlausible) { likely.push_back(r); total += w.ours[r].share; }
            options.guesses = view.guessesFor(side.mon());
            for (size_t r : likely) options.replies.push_back(w.ours[r].share / total);
            for (size_t i = 0; i < w.actions.size(); i++) {
                const ActionResult& a = w.actions[i];
                if (a.choice.isSwitch()) options.options.push_back({"switch", dex.species(side.mons[a.choice.slot()].species).id, false, a.value, Kind::Switch});
                else if (a.choice.isMove() && a.choice.code != Choice::kStruggle) options.options.push_back({dex.move(side.mon().moves[a.choice.slot()].id).id, "", a.choice.gimmick(), a.value, kindOf(dex, side, a.choice)});
                else continue;
                for (size_t r : likely) options.options.back().against.push_back(w.against[i][r]);
            }
        }
        return out;
    }

    // What a person might choose here, to have somebody like that to test against.
    ActionResult likeAPerson(const SearchResult& result) {
        const State& world = result.theirs[0].world;
        ChoiceList choices;
        std::vector<double> values;
        for (const ActionResult& a : result.actions) if (choices.count < 14) { choices.add(a.choice); values.push_back(a.value); }
        const std::vector<double> chances = personChances(options_.people(world, 0, choices, options_.ownPerson), values, usualTemperature(options_.ownPerson));
        double left = rng_.unit();
        for (size_t i = 0; i < chances.size(); i++) if ((left -= chances[i]) < 0) return result.actions[i];
        return result.actions[0];
    }

    // Our best choice against one that they are likely to make.
    ActionResult predict(const SearchResult& result) {
        const WorldResult& w = result.theirs[static_cast<size_t>(rng_.below(static_cast<int>(result.theirs.size())))];
        double total = 0;
        for (const ActionResult& a : w.actions) if (a.share >= kPlausible) total += a.share;
        double left = rng_.unit() * total;
        size_t expected = 0;
        for (size_t i = 0; i < w.actions.size(); i++) {
            if (w.actions[i].share < kPlausible) continue;
            expected = i;
            if ((left -= w.actions[i].share) < 0) break;
        }
        const auto& theirs = w.against[expected];
        return w.ours[static_cast<size_t>(std::min_element(theirs.begin(), theirs.end()) - theirs.begin())];
    }

    ActionResult careless(const std::vector<ActionResult>& actions) {
        double best = 0, total = 0;
        for (const ActionResult& a : actions) best = std::max(best, a.value);
        for (const ActionResult& a : actions) total += std::exp((a.value - best) / options_.ownTemperature);
        double left = rng_.unit() * total;
        for (const ActionResult& a : actions) if ((left -= std::exp((a.value - best) / options_.ownTemperature)) < 0) return a;
        return actions.empty() ? ActionResult{} : actions[0];
    }

    // One of the choices that are about as good as the best one, each as often as it was searched.
    ActionResult vary(const std::vector<ActionResult>& actions) {
        std::vector<ActionResult> close;
        double total = 0;
        for (const ActionResult& a : actions) {
            if (a.share < options_.varyShare * actions[0].share || a.value < actions[0].value - kNearlyEqual) continue;
            close.push_back(a);
            total += a.share;
        }
        double left = rng_.unit() * total;
        for (const ActionResult& a : close) if ((left -= a.share) < 0) return a;
        return actions.empty() ? ActionResult{} : actions[0];
    }

    static constexpr int kCircles = 2;             // this often in the same position is going around in circles
    static constexpr double kNearlyEqual = 0.02;   // win chance that we give up at most
    const Simulator& sim_;
    const SetPredictor& sets_;
    SearchOptions options_;
    Pace pace_;
    std::vector<std::string> judgedTeam_;
    std::shared_ptr<const TeamJudge> teamJudge_;
    std::vector<std::shared_ptr<Influence>> influences_;
    Circles circles_;
    Rng rng_;
};

}  // namespace

std::unique_ptr<Bot> makeBot(const std::string& kind, const Simulator& sim, const SetPredictor& sets, const SearchOptions& options,
                             const PaceOptions& pace, std::vector<std::shared_ptr<Influence>> influences) {
    if (kind == "search") return std::make_unique<SearchBot>(sim, sets, options, pace, std::move(influences));
    if (kind == "maxdamage") return std::make_unique<MaxDamageBot>(sim, sets, options.seed);
    if (kind == "random") return std::make_unique<RandomBot>(options.seed);
    throw std::runtime_error("unknown bot: " + kind);
}
