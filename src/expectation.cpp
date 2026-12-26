#include "expectation.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

constexpr std::array<double, Traits::kCareLevels> kCare = {8, 4, 2, 1, 0.5};
constexpr double kOddChoice = 0.05;          // share of choices that nothing explains
constexpr double kCareVaries = 1;            // how much players of one rating differ, in doublings
constexpr double kPersonal = 0.7;            // how far we go from what people do to what this player did before
constexpr double kOldCare = 0.5;             // earlier battles count half: people learn, and have good and bad days

std::vector<double> Expectation::usual(const PeopleModels& models, const ReplyModel* personal, const ReplyModel::Question& question) {
    std::vector<double> chances = models.replies.chances(question);
    if (!personal) return chances;
    const std::vector<double> theirs = personal->chances(question);
    double total = 0;
    for (size_t i = 0; i < chances.size(); i++) total += chances[i] = std::pow(std::max(1e-9, chances[i]), 1 - kPersonal) * std::pow(std::max(1e-9, theirs[i]), kPersonal);
    for (double& chance : chances) chance /= total;
    return chances;
}

void Expectation::guide(SearchOptions& options, const Simulator& sim, const Past& past) const {
    if (!options.expectPeople || options.replyShare <= 0) return;
    options.theirCareless = options.replyShare;
    options.theirRating = rating_;
    options.theirTemperature = usualTemperature(rating_) / care();
    options.theirLean = {1, 1, 1, 1};
    options.people = [this, models = options.expectPeople, &sim, past](const State& s, int side, const ChoiceList& choices, int rating) {
        const ReplyModel::Question q = ReplyModel::describe(sim, s, side, choices, past, rating);
        const std::vector<double> chances = usual(*models, personal_.get(), q);
        return models->habits ? models->habits->chances(q, chances, memory_, earlier_) : chances;
    };
}

void Expectation::expect(const SearchOptions& options, const Simulator& sim, const Past& past, const SearchResult& result) {
    waiting_.clear();
    turn_ = past.turn;
    if (!options.expectPeople) return;
    const Dex& dex = sim.dex();
    for (const WorldResult& w : result.theirs) {
        if (waiting_.size() >= 16) break;        // enough versions of their team
        const Side& side = w.world.sides[1];
        if (side.active < 0) continue;
        World world;
        ChoiceList choices;
        std::vector<double> values;
        for (const ActionResult& a : w.actions) {
            if (choices.count >= 14 || (!a.choice.isSwitch() && (!a.choice.isMove() || a.choice.code == Choice::kStruggle))) continue;
            choices.add(a.choice);
            values.push_back(a.value);
            SeenAction& looks = world.options.emplace_back();
            looks.gimmick = a.choice.gimmick();
            if (a.choice.isSwitch()) { looks.action = "switch"; looks.into = dex.species(side.mons[static_cast<size_t>(a.choice.slot())].species).id; }
            else looks.action = dex.move(side.mon().moves[static_cast<size_t>(a.choice.slot())].id).id;
        }
        if (choices.count < 2) continue;
        world.question = ReplyModel::describe(sim, w.world, 1, choices, past, rating_);
        world.usual = usual(*options.expectPeople, personal_.get(), world.question);
        const std::vector<double> theirs = options.expectPeople->habits ? options.expectPeople->habits->chances(world.question, world.usual, memory_, earlier_) : world.usual;
        for (size_t k = 0; k < kCare.size(); k++) world.chances[k] = personChances(theirs, values, usualTemperature(rating_) / kCare[k]);
        waiting_.push_back(std::move(world));
    }
}

void Expectation::update(const SearchOptions& options, const SeenPlay& play) {
    if (waiting_.empty() || play.actions.empty() || play.actions.back().turn != turn_) return;
    const SeenAction& did = play.actions.back();
    std::array<double, Traits::kCareLevels> chance{};        // of what they did, over all versions of their team
    const World* fits = nullptr;                 // the version that explains it best
    size_t picked = 0;
    constexpr size_t kUsual = 3;                 // the level of care that is 1
    for (const World& w : waiting_)
        for (size_t i = 0; i < w.options.size(); i++) {
            const SeenAction& o = w.options[i];
            if (o.action != did.action || o.into != did.into || o.gimmick != did.gimmick) continue;
            for (size_t k = 0; k < kCare.size(); k++) chance[k] += ((1 - kOddChoice) * w.chances[k][i] + kOddChoice / static_cast<double>(w.options.size())) / static_cast<double>(waiting_.size());
            if (!fits || w.chances[kUsual][i] > fits->chances[kUsual][picked]) { fits = &w; picked = i; }
        }
    if (fits) {                                  // else: a move that we didn't think of, which says nothing
        for (size_t k = 0; k < kCare.size(); k++) game_.care[k] += std::log(chance[k] / chance[kUsual]);
        surprise_ -= std::log(chance[kUsual]);
        if (options.expectPeople && options.expectPeople->habits) options.expectPeople->habits->remember(fits->question, fits->usual, static_cast<int>(picked), memory_, game_);
        else game_.choices++;
    }
    waiting_.clear();
}

double Expectation::care() const {
    double sum = 0, total = 0;
    std::array<double, Traits::kCareLevels> fit{};
    for (size_t k = 0; k < kCare.size(); k++) {
        const double doublings = std::log2(kCare[k]) / kCareVaries;
        fit[k] = game_.care[k] + kOldCare * earlier_.care[k] - doublings * doublings / 2;
    }
    const double best = *std::max_element(fit.begin(), fit.end());
    for (size_t k = 0; k < kCare.size(); k++) {
        const double weight = std::exp(fit[k] - best);
        total += weight;
        sum += weight * std::log(kCare[k]);
    }
    return std::exp(sum / total);
}

std::string Expectation::describe() const {
    char text[240];
    std::snprintf(text, sizeof text, "prediction: %.1f times as careful as usual at this rating, average surprise %.2f (%.0f choices seen, %.0f in earlier battles)%s", care(), game_.choices > 0 ? surprise_ / game_.choices : 0.0, game_.choices, earlier_.choices, personal_ ? ", studied this player" : "");
    return text;
}
