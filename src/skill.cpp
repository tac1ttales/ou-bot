#include "skill.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

constexpr double kSurprise = 0.05;     // share of choices that no temperature explains, e.g. because we misjudge the position
// Measured on 14,014 choices from human replays, at every rating. About 0.1 at the top and 0.03
// among beginners, but that difference is within the uncertainty.
constexpr double kUsualBold = 0.06;    // share of choices that are predictions
constexpr double kClueDoubt = 4;       // versions of their team
constexpr double kMostClue = 1.5;      // clues make a guess at most 4.5 times as likely
constexpr double kOldGames = 0.5;      // earlier games count half: people learn, and have good and bad days

void SkillEstimate::begin(int rating, const Evidence& earlier, int earlierChoices, const Habits& earlierHabits) {
    // The rating is only a starting point, worth a few observed choices. In human replays the
    // temperature is about 0.04 up to a rating of 1300 and 0.02 from 1600 on.
    const double expected = std::log2(0.04) - std::clamp(((rating ? rating : 1450) - 1300) / 300.0, 0.0, 1.0);
    rating_ = rating;
    ratingTemperature_ = std::exp2(expected);
    for (size_t i = 0; i < kModels; i++) {
        const double distance = std::log2(kTemperatures[i / kBoldLevels]) - expected;
        const double bolder = std::log2(kBoldShares[i % kBoldLevels] / kUsualBold);
        prior_[i] = -distance * distance / (2 * 1.2 * 1.2) - bolder * bolder / (2 * 1.5 * 1.5) + kOldGames * earlier[i];
    }
    earlierChoices_ = earlierChoices;
    earlierHabits_ = earlierHabits;
}

void SkillEstimate::expect(int turn, std::vector<World> worlds) {
    turn_ = turn;
    waiting_ = std::move(worlds);
}

void SkillEstimate::update(const SeenPlay& play) {
    if (waiting_.empty() || play.actions.empty() || play.actions.back().turn != turn_) return;
    const SeenAction& did = play.actions.back();
    Evidence likelihood{};
    Habits now;
    const double skill = temperature(), boldShare = bold();
    double loss = 0, seen = 0;
    std::map<std::string, std::pair<double, int>> with;     // for each guess, how well they fit in all
    int used = 0;
    // The chance of option k for a player of temperature t who judges the options by `value`.
    auto chance = [](const World& world, size_t k, double t, auto&& value) {
        double best = 0, total = 0;
        for (const Option& o : world.options) best = std::max(best, value(o));
        for (const Option& o : world.options) total += std::exp((value(o) - best) / t);
        return std::exp((value(world.options[k]) - best) / t) / total;
    };
    for (const World& world : waiting_) {
        const auto& options = world.options;
        const auto chosen = std::find_if(options.begin(), options.end(), [&](const Option& o) { return o.action == did.action && o.into == did.into && o.gimmick == did.gimmick; });
        // Versions of their team without that move can't tell us anything about the choice.
        if (chosen == options.end() || options.size() < 2) continue;
        const size_t k = static_cast<size_t>(chosen - options.begin());
        auto overall = [](const Option& o) { return o.value; };
        auto explained = [&](double t) {             // chance of this choice: {when safe, when bold}
            const double safe = chance(world, k, t, overall);
            if (world.replies.empty()) return std::pair{safe, safe};
            double daring = 0;
            for (size_t r = 0; r < world.replies.size(); r++) daring += world.replies[r] * chance(world, k, t, [r](const Option& o) { return o.against[r]; });
            return std::pair{safe, daring};
        };
        for (size_t i = 0; i < kLevels; i++) {
            const auto [safe, daring] = explained(kTemperatures[i]);
            for (size_t b = 0; b < kBoldLevels; b++)
                likelihood[i * kBoldLevels + b] += (1 - kSurprise) * ((1 - kBoldShares[b]) * safe + kBoldShares[b] * daring) + kSurprise / static_cast<double>(options.size());
        }
        // A version of their team in which the choice makes sense says more about what they were
        // thinking than one in which it doesn't. So surprise sets aren't taken for mistakes.
        const auto [safe, daring] = explained(skill);
        const double fits = (1 - boldShare) * safe + boldShare * daring + kSurprise / static_cast<double>(options.size());
        const double isBold = boldShare * daring / fits;
        const double best = std::max_element(options.begin(), options.end(), [](const Option& a, const Option& b) { return a.value < b.value; })->value;
        for (size_t o = 0; o < options.size(); o++) now.expected[static_cast<size_t>(options[o].kind)] += fits * chance(world, o, skill, overall);
        now.did[static_cast<size_t>(chosen->kind)] += fits;
        loss += fits * (1 - isBold) * (best - chosen->value);
        for (const std::string& guess : world.guesses) { with[guess].first += fits; with[guess].second++; }
        seen += fits;
        used++;
    }
    waiting_.clear();
    if (!used) return;
    // Few versions can agree by chance, so each guess starts with some average ones.
    const double usual = seen / used;
    for (const auto& [guess, sum] : with) {
        double& clue = clues_[guess];
        clue = std::clamp(clue + std::log((sum.first + kClueDoubt * usual) / ((sum.second + kClueDoubt) * usual)), -kMostClue, kMostClue);
    }
    for (size_t i = 0; i < kModels; i++) evidence_[i] += std::log(likelihood[i] / used);
    for (size_t k = 0; k < kKinds; k++) {
        habits_.did[k] += now.did[k] / seen;
        habits_.expected[k] += now.expected[k] / seen;
    }
    loss_ += loss / seen;
    choices_++;
}

std::array<double, SkillEstimate::kModels> SkillEstimate::weights() const {
    std::array<double, kModels> out{};
    double top = -1e9, total = 0;
    for (size_t i = 0; i < kModels; i++) top = std::max(top, prior_[i] + evidence_[i]);
    for (size_t i = 0; i < kModels; i++) total += out[i] = std::exp(prior_[i] + evidence_[i] - top);
    for (double& w : out) w /= total;
    return out;
}

double SkillEstimate::temperature() const {
    double sum = 0;
    const auto weight = weights();
    for (size_t i = 0; i < kModels; i++) sum += weight[i] * std::log(kTemperatures[i / kBoldLevels]);
    return std::exp(sum);
}

double SkillEstimate::comparedToRating() const { return temperature() / ratingTemperature_; }

double SkillEstimate::bold() const {
    double sum = 0;
    const auto weight = weights();
    for (size_t i = 0; i < kModels; i++) sum += weight[i] * kBoldShares[i % kBoldLevels];
    return sum;
}

Lean SkillEstimate::lean() const {
    // Starting with a few choices "as expected" keeps one odd turn from looking like a habit.
    constexpr double kDoubt = 5;
    Lean out;
    for (size_t k = 0; k < kKinds; k++)
        out[k] = std::clamp((habits_.did[k] + earlierHabits_.did[k] + kDoubt) / (habits_.expected[k] + earlierHabits_.expected[k] + kDoubt), 0.33, 3.0);
    return out;
}

double SkillEstimate::trust() const {
    const double seen = choices_ + kOldGames * earlierChoices_;
    return seen / (seen + 15);
}

double SkillEstimate::mistakes() const {
    static constexpr double kCareful = 0.02, kCareless = 0.05;
    return trust() * std::clamp((temperature() - kCareful) / (kCareless - kCareful), 0.0, 1.0);
}

std::string SkillEstimate::describe() const {
    static constexpr const char* kDoes[kKinds] = {"switches", "attacks", "uses status moves", "terastallizes"};
    char text[240];
    std::snprintf(text, sizeof text, "opponent so far: temperature %.2f, gives away %.1f%% per choice, makes a bold prediction in %.0f%% of choices (%d choices seen, trust %.0f%%)", temperature(), 100 * averageLoss(), 100 * bold(), choices_, 100 * trust());
    std::string out = text;
    const Lean leans = lean();
    for (size_t k = 0; k < kKinds; k++) {
        if (leans[k] < 1.35 && leans[k] > 0.74) continue;      // close enough to what we expect
        std::snprintf(text, sizeof text, "; %s %.1f times as often as expected", kDoes[k], leans[k]);
        out += text;
    }
    return out;
}
