#include "framework_learner.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <thread>

#include "battle_view.h"

constexpr double kDoubt = 40;          // how many sets it takes before we believe half of a difference
constexpr int kFewestSets = 20;        // skip Pokemon that we saw less often
constexpr int kFewestTimes = 5;        // skip choices that we saw less often, and facts
constexpr double kSmallest = 0.15;     // skip lifts that hardly matter

// Runs work(i) for every i below count, on several threads.
template <typename Work>
static void spread(size_t count, int threads, const Work& work) {
    std::vector<std::thread> pool;
    for (int t = 0; t < threads; t++)
        pool.emplace_back([&, t] { for (size_t i = static_cast<size_t>(t); i < count; i += static_cast<size_t>(threads)) work(i); });
    for (std::thread& t : pool) t.join();
}

static bool contains(const std::vector<std::string>& v, const std::string& x) { return std::find(v.begin(), v.end(), x) != v.end(); }

// ---------------------------------------------------------------- teams

std::vector<ShownTeam> shownTeams(const Dex& dex, const std::vector<std::string>& replayLines, int threads) {
    std::vector<ReplayTeams> battles(replayLines.size());
    spread(battles.size(), threads, [&](size_t i) { battles[i] = readTeams(dex, replayLines[i]); });
    std::vector<ShownTeam> out;
    std::map<std::string, size_t> known;           // player and six Pokemon -> number
    for (ReplayTeams& battle : battles)
        for (int s = 0; s < 2; s++) {
            auto& team = battle.teams[s];
            if (team.size() != 6) continue;
            for (Evidence& e : team) e.species = startingForme(dex, e.species);
            std::sort(team.begin(), team.end(), [](const Evidence& a, const Evidence& b) { return a.species < b.species; });
            std::string key = battle.players[s];
            for (const Evidence& e : team) key += "," + e.species;
            const auto [at, added] = known.try_emplace(key, out.size());
            if (added) { out.push_back({battle.time, battle.players[s], team}); continue; }
            // The same team again: add what is new. The first battle wins when they disagree.
            for (size_t i = 0; i < 6; i++) {
                Evidence& have = out[at->second].pokemon[i];
                if (have.item.empty()) have.item = team[i].item;
                if (have.ability.empty()) have.ability = team[i].ability;
                if (have.tera == Type::None) have.tera = team[i].tera;
                for (const std::string& move : team[i].moves) if (have.moves.size() < 4 && !contains(have.moves, move)) have.moves.push_back(move);
            }
        }
    return out;
}

// ---------------------------------------------------------------- counting

namespace {
using Counts = std::map<std::string, double>;      // choice -> how often
struct Tally {
    int sets = 0;
    Counts all;
    std::map<std::string, Counts> known;           // fact -> choices of the sets where it is true
    std::array<Counts, kFrameworks> with;
};

// Which of the four parts of a set a choice belongs to. Shares are counted within one part.
char partOf(const std::string& choice) { return choice[0]; }

std::vector<std::string> choicesOf(const Evidence& e) {
    std::vector<std::string> out;
    if (!e.item.empty()) out.push_back("item " + e.item);
    if (e.tera != Type::None) out.push_back("tera " + toId(typeName(e.tera)));
    for (const std::string& move : e.moves) out.push_back("move " + move);
    return out;
}

double at(const Counts& counts, const std::string& choice) { const auto it = counts.find(choice); return it == counts.end() ? 0 : it->second; }

// How much larger each choice's share is in `some` than in `all`. `fact` itself is left out: once
// a move is known, the question is which others come with it.
std::map<std::string, double> liftsOf(const Counts& some, const Counts& all, const std::string& fact) {
    std::map<char, double> someTotal, allTotal;
    for (const auto& [choice, n] : all) if (choice != fact) { allTotal[partOf(choice)] += n; someTotal[partOf(choice)] += at(some, choice); }
    std::map<std::string, double> out;
    for (const auto& [choice, n] : all) {
        if (choice == fact || n < kFewestTimes) continue;
        const char part = partOf(choice);
        const double usual = n / allTotal[part];
        out[choice] = std::log((at(some, choice) + kDoubt * usual) / (someTotal[part] + kDoubt) / usual);
    }
    return out;
}
}  // namespace

Frameworks FrameworkLearner::learn(const Dex& dex, const SetPredictor& sets, const std::vector<ShownTeam>& teams, int threads) {
    Frameworks out(dex, sets);
    std::vector<FrameworkChances> chances(teams.size());
    spread(teams.size(), threads, [&](size_t i) { chances[i] = out.recognize(teams[i].pokemon); });

    std::map<std::string, Tally> tallies;
    for (size_t t = 0; t < teams.size(); t++)
        for (const Evidence& e : teams[t].pokemon) {
            Tally& tally = tallies[e.species];
            const std::vector<std::string> choices = choicesOf(e);
            tally.sets++;
            for (const std::string& choice : choices) {
                tally.all[choice]++;
                for (const Evidence& mate : teams[t].pokemon) if (&mate != &e) tally.known["mate " + mate.species][choice]++;
                for (const std::string& other : choices) if (other != choice) tally.known[other][choice]++;
                for (int f = 0; f < kFrameworks; f++) if (chances[t][f] > 0.005) tally.with[f][choice] += chances[t][f];
            }
        }

    for (const auto& [species, tally] : tallies) {
        if (tally.sets < kFewestSets) continue;
        SpeciesHabits& habits = out.habits_[species];
        for (const auto& [fact, counts] : tally.known) {
            double times = 0;
            for (const auto& [choice, n] : counts) times = std::max(times, n);
            if (times < kFewestTimes) continue;
            Lifts lifts;
            for (const auto& [choice, lift] : liftsOf(counts, tally.all, fact))
                if (std::abs(lift) >= kSmallest) lifts.push_back({out.choiceNumber(choice), static_cast<float>(lift)});
            if (!lifts.empty()) habits.known[fact] = std::move(lifts);
        }
        for (int f = 0; f < kFrameworks; f++) {
            Counts others = tally.all;
            for (const auto& [choice, n] : tally.with[f]) others[choice] = std::max(0.0, others[choice] - n);
            const auto with = liftsOf(tally.with[f], tally.all, ""), without = liftsOf(others, tally.all, "");
            for (const auto& [choice, lift] : with) {
                const double otherwise = without.at(choice);
                if (std::max(std::abs(lift), std::abs(otherwise)) < kSmallest) continue;
                habits.with[f].push_back({out.choiceNumber(choice), static_cast<float>(lift)});
                habits.without[f].push_back({out.choiceNumber(choice), static_cast<float>(otherwise)});
            }
        }
    }
    return out;
}

// ---------------------------------------------------------------- how good are the guesses?

void GuessScore::Part::add(double p) {
    chance += p;
    logarithm += std::log(p);
    count++;
}

GuessScores scoreGuesses(const Dex& dex, const SetPredictor& sets, const Frameworks* frameworks, const std::vector<std::string>& replayLines, int threads) {
    constexpr int kGuesses = 100;
    std::vector<GuessScores> parts(static_cast<size_t>(threads));
    // The guesses are samples, so a rare truth may never come up. Half a guess for it avoids log(0).
    auto chance = [](double times) { return (times + 0.5) / (kGuesses + 1); };
    auto scoreTeam = [&](GuessScore& score, const std::vector<Evidence>& shown, const std::vector<Evidence>& truth, Rng& rng) {
        std::vector<Evidence> team = shown;
        std::vector<Evidence*> pointers;
        for (Evidence& e : team) pointers.push_back(&e);
        if (frameworks) frameworks->study(pointers);
        for (size_t i = 0; i < team.size(); i++) {
            std::vector<std::string> later;
            for (const std::string& move : truth[i].moves) if (!contains(team[i].moves, move)) later.push_back(move);
            const bool item = team[i].item.empty() && !team[i].itemGone && !truth[i].item.empty();
            const bool tera = team[i].tera == Type::None && truth[i].tera != Type::None;
            if (!item && !tera && later.empty()) continue;
            double items = 0, teras = 0;
            std::vector<double> moves(later.size());
            for (int g = 0; g < kGuesses; g++) {
                const FullSet guess = sets.sample(team[i], rng);
                items += guess.item == truth[i].item;
                teras += guess.tera == truth[i].tera;
                for (size_t m = 0; m < later.size(); m++) moves[m] += contains(guess.moves, later[m]);
            }
            if (item) score.items.add(chance(items));
            if (tera) score.tera.add(chance(teras));
            for (double n : moves) score.moves.add(chance(n));
        }
    };
    spread(replayLines.size(), threads, [&](size_t n) {
        const ReplayTeams battle = readTeams(dex, replayLines[n]);
        if (battle.teams[0].empty()) return;
        Rng rng(n + 1);
        GuessScores& scores = parts[n % static_cast<size_t>(threads)];
        BattleView view(dex);
        size_t next = 0;
        const Json j = Json::parse(replayLines[n]);
        for (const std::string& line : splitString(j["log"].asString(), '\n')) {
            const bool start = line == "|start", turn = line.rfind("|turn|", 0) == 0;
            view.handleLine(line);
            if ((!start && !turn) || view.turn() < kScoredTurns[next]) continue;
            for (int s = 0; s < 2; s++) {
                std::vector<Evidence> shown;
                for (const SeenMon& mon : view.side(s).mons) shown.push_back(mon.seen);
                if (shown.size() == 6) scoreTeam(scores[next], shown, battle.teams[s], rng);
            }
            if (++next == kScoredTurns.size()) break;
        }
    });
    GuessScores out;
    for (const GuessScores& part : parts)
        for (size_t k = 0; k < out.size(); k++)
            for (auto member : {&GuessScore::items, &GuessScore::moves, &GuessScore::tera}) {
                (out[k].*member).chance += (part[k].*member).chance;
                (out[k].*member).logarithm += (part[k].*member).logarithm;
                (out[k].*member).count += (part[k].*member).count;
            }
    return out;
}
