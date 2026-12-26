#include "mastery.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <thread>

#include "game_plan.h"
#include "search.h"

// ---------------------------------------------------------------- using it

std::shared_ptr<const TeamJudge> Mastery::judge(const Dex& dex, const Weights& general) const {
    auto out = std::make_shared<TeamJudge>();
    for (size_t i = 0; i < kWeights; i++) {
        out->ours.points[i] = general.points[i] + ours[i];
        out->theirs.points[i] = general.points[i] + theirs[i];
    }
    for (size_t side = 0; side < 2; side++) {
        out->species[side].resize(dex.speciesCount());
        for (size_t i = 0; i < dex.speciesCount(); i++) {
            const auto& known = side == 0 ? mine : foes;
            const auto it = known.find(dex.species(static_cast<int>(i)).base);
            if (it != known.end()) out->species[side][i] = it->second;
        }
    }
    return out;
}

std::vector<std::string> speciesOf(const Dex& dex, const std::vector<FullSet>& team) {
    std::vector<std::string> out;
    for (const FullSet& set : team) {
        const int index = dex.speciesIndex(set.species);
        if (index < 0) throw std::runtime_error("unknown species in team: " + set.species);
        out.push_back(dex.species(index).base);
    }
    std::sort(out.begin(), out.end());
    return out;
}

// ---------------------------------------------------------------- files

// Lines such as "ours stealth_rock -3.84" and "mine greattusk 12.5 30.1".
Mastery loadMastery(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot open " + path);
    Mastery m;
    m.name = std::filesystem::path(path).stem().string();
    for (std::string line; std::getline(in, line);) {
        std::istringstream words(line);
        std::string kind, name;
        if (!(words >> kind) || kind[0] == '#') continue;
        bool fine = true;
        if (kind == "team") {
            while (words >> name) m.species.push_back(name);
            std::sort(m.species.begin(), m.species.end());
        } else if (kind == "style") {
            const int style = words >> name ? playstyleFromId(name) : kPlaystyles;
            fine = style < kPlaystyles;
            m.style = static_cast<Playstyle>(style);
        } else if (kind == "games") {
            fine = static_cast<bool>(words >> m.games);
        } else if (kind == "lessons") {
            fine = static_cast<bool>(words >> m.lessons);
        } else if (kind == "ours" || kind == "theirs") {
            double points = 0;
            fine = words >> name >> points && std::isfinite(points);
            for (size_t i = 0; i < kWeights; i++) if (name == weightName(i)) (kind == "ours" ? m.ours : m.theirs)[i] = points;
        } else if (kind == "mine" || kind == "foe") {
            TeamJudge::Value v;
            fine = words >> name >> v.alive >> v.hp && std::isfinite(v.alive) && std::isfinite(v.hp);
            (kind == "mine" ? m.mine : m.foes)[name] = v;
        } else {
            fine = false;
        }
        if (!fine) throw std::runtime_error(path + ": line not understood: " + line);
    }
    if (m.species.empty() && !m.style) throw std::runtime_error(path + ": no team in it");
    return m;
}

void saveMastery(const std::string& path, const Mastery& m) {
    std::ofstream out(path + ".new");
    out << "# Extra points when the bot plays this team, on top of the general weights. See docs/mastery.md.\n";
    if (m.style) {
        out << "style " << playstyleId(*m.style);
    } else {
        out << "team";
        for (const std::string& name : m.species) out << ' ' << name;
    }
    out << "\ngames " << m.games << "\nlessons " << m.lessons << "\n";
    char line[120];
    auto weights = [&](const char* kind, const std::array<double, kWeights>& extra) {
        for (size_t i = 0; i < kWeights; i++) {
            std::snprintf(line, sizeof line, "%-6s %-20s %8.2f\n", kind, weightName(i), extra[i]);
            out << line;
        }
    };
    auto values = [&](const char* kind, const std::map<std::string, TeamJudge::Value>& all) {
        for (const auto& [name, v] : all) {
            std::snprintf(line, sizeof line, "%-6s %-20s %8.2f %8.2f\n", kind, name.c_str(), v.alive, v.hp);
            out << line;
        }
    };
    weights("ours", m.ours);
    weights("theirs", m.theirs);
    values("mine", m.mine);
    values("foe", m.foes);
    out.close();
    if (!out) throw std::runtime_error("cannot save " + path);
    std::filesystem::rename(path + ".new", path);
}

std::vector<Mastery> loadMasteries(const std::string& folder) {
    std::vector<Mastery> out;
    if (!std::filesystem::is_directory(folder)) return out;
    std::vector<std::string> files;
    for (const auto& entry : std::filesystem::directory_iterator(folder))
        if (entry.path().extension() == ".txt") files.push_back(entry.path().string());
    std::sort(files.begin(), files.end());
    for (const std::string& file : files) out.push_back(loadMastery(file));
    return out;
}

const Mastery* findMastery(const Dex& dex, const std::vector<Mastery>& all, const std::vector<FullSet>& team) {
    const std::vector<std::string> species = speciesOf(dex, team);
    for (const Mastery& m : all) if (!m.style && m.species == species) return &m;
    if (std::none_of(all.begin(), all.end(), [](const Mastery& m) { return m.style.has_value(); })) return nullptr;
    const Playstyle style = playstyleOf(dex, team);
    for (const Mastery& m : all) if (m.style == style) return &m;
    return nullptr;
}

// ---------------------------------------------------------------- learning

namespace {

// One position as a list of (number of the unknown, how often it counts); most counts are 0.
struct Example {
    std::vector<std::pair<uint16_t, float>> facts;
    float result = 0, importance = 0;
    bool heldOut = false;
};

// Numbers all the unknowns: weights for our side, weights for theirs, two values for each species.
class Unknowns {
public:
    static constexpr size_t kOurs = 0, kTheirs = kWeights, kFirstSpecies = 2 * kWeights;

    Unknowns(const std::vector<std::string>& mine, const std::set<std::string>& foes) {
        for (const std::string& name : mine) add(0, name);
        for (const std::string& name : foes) add(1, name);
    }
    size_t count() const { return count_; }

    // Positions of side 0 = our team. general: decides when a Pokemon is too weak for details to count.
    std::vector<std::pair<uint16_t, float>> describe(const Dex& dex, const State& s, const Weights& general) const {
        std::vector<std::pair<uint16_t, float>> out;
        const GamePlan plan(dex, s);
        const auto sides = featuresOfSides(dex, s, general, general.usesPlan() ? &plan : nullptr);
        for (size_t side = 0; side < 2; side++) {
            const float sign = side == 0 ? 1.0f : -1.0f;
            for (size_t i = 0; i < kWeights; i++) if (sides[side][i] != 0) out.push_back({static_cast<uint16_t>((side == 0 ? kOurs : kTheirs) + i), sign * sides[side][i]});
            for (const Mon& m : s.sides[side].mons) {
                if (!m.alive()) continue;
                const auto it = species_[side].find(dex.species(m.species).base);
                if (it == species_[side].end()) continue;
                out.push_back({static_cast<uint16_t>(it->second), sign});
                out.push_back({static_cast<uint16_t>(it->second + 1), sign * static_cast<float>(m.hp) / static_cast<float>(m.maxhp)});
            }
        }
        return out;
    }

    std::string name(size_t index) const {
        if (index < kTheirs) return std::string("ours.") + weightName(index);
        if (index < kFirstSpecies) return std::string("theirs.") + weightName(index - kTheirs);
        for (size_t side = 0; side < 2; side++)
            for (const auto& [species, at] : species_[side])
                if (index == at || index == at + 1) return (side == 0 ? "mine." : "foe.") + species + (index == at ? ".alive" : ".hp");
        return "";
    }

    std::vector<double> read(const Mastery& m) const {
        std::vector<double> points(count_, 0);
        for (size_t i = 0; i < kWeights; i++) { points[kOurs + i] = m.ours[i]; points[kTheirs + i] = m.theirs[i]; }
        for (size_t side = 0; side < 2; side++)
            for (const auto& [species, at] : species_[side]) {
                const auto& known = side == 0 ? m.mine : m.foes;
                const auto it = known.find(species);
                if (it != known.end()) { points[at] = it->second.alive; points[at + 1] = it->second.hp; }
            }
        return points;
    }
    void write(const std::vector<double>& points, Mastery& m) const {
        for (size_t i = 0; i < kWeights; i++) { m.ours[i] = points[kOurs + i]; m.theirs[i] = points[kTheirs + i]; }
        for (size_t side = 0; side < 2; side++)
            for (const auto& [species, at] : species_[side]) (side == 0 ? m.mine : m.foes)[species] = {points[at], points[at + 1]};
    }
    // The points before anything was learned: the general weights for both sides.
    std::vector<double> generalPoints(const Weights& general) const {
        std::vector<double> points(count_, 0);
        for (size_t i = 0; i < kWeights; i++) points[kOurs + i] = points[kTheirs + i] = general.points[i];
        return points;
    }
    // How many points each may move from its start without much evidence.
    std::vector<double> stray() const {
        std::vector<double> out(count_, 12);
        std::fill(out.begin(), out.begin() + kFirstSpecies, 10);
        return out;
    }

private:
    void add(size_t side, const std::string& name) { if (species_[side].try_emplace(name, count_).second) count_ += 2; }
    std::array<std::map<std::string, size_t>, 2> species_;
    size_t count_ = kFirstSpecies;
};

double predict(const Example& e, const std::vector<double>& points, double scale) {
    double lead = 0;
    for (const auto& [i, times] : e.facts) lead += points[i] * times;
    return 1 / (1 + std::exp(-lead / scale));
}

double errorOf(const std::vector<Example>& examples, const std::vector<double>& points, double scale) {
    double error = 0, total = 0;
    for (const Example& e : examples) {
        if (!e.heldOut) continue;
        const double p = std::clamp(predict(e, points, scale), 1e-6, 1 - 1e-6);
        error -= e.importance * (e.result * std::log(p) + (1 - e.result) * std::log(1 - p));
        total += e.importance;
    }
    return total > 0 ? error / total : 0;
}

// The same method as learn() in trainer.cpp, for any number of unknowns. stray: how many points
// each one may move away from its start without much evidence.
std::vector<double> fit(const std::vector<Example>& examples, const std::vector<double>& start, const std::vector<double>& stray, double scale) {
    const size_t n = start.size();
    std::vector<double> points = start;
    for (int round = 0; round < 8; round++) {
        std::vector<std::vector<double>> m(n, std::vector<double>(n + 1, 0));    // curvature | -slope
        for (size_t i = 0; i < n; i++) {
            m[i][i] = 1 / (stray[i] * stray[i]);
            m[i][n] = -(points[i] - start[i]) / (stray[i] * stray[i]);
        }
        for (const Example& e : examples) {
            if (e.heldOut) continue;
            const double p = predict(e, points, scale);
            const double curve = e.importance * p * (1 - p) / (scale * scale), slope = e.importance * (p - e.result) / scale;
            for (const auto& [i, a] : e.facts) {
                for (const auto& [j, b] : e.facts) m[i][j] += curve * a * b;
                m[i][n] -= slope * a;
            }
        }
        for (size_t c = 0; c < n; c++)
            for (size_t r = 0; r < n; r++) {
                if (r == c || m[r][c] == 0) continue;
                const double f = m[r][c] / m[c][c];
                for (size_t k = c; k <= n; k++) m[r][k] -= f * m[c][k];
            }
        double biggest = 0;
        for (size_t i = 0; i < n; i++) {
            const double step = m[i][n] / m[i][i];
            points[i] += step;
            biggest = std::max(biggest, std::abs(step));
        }
        if (biggest < 0.01) break;
    }
    return points;
}

std::vector<double> sum(std::vector<double> a, const std::vector<double>& b) {
    for (size_t i = 0; i < a.size(); i++) a[i] += b[i];
    return a;
}
std::vector<double> difference(std::vector<double> a, const std::vector<double>& b) {
    for (size_t i = 0; i < a.size(); i++) a[i] -= b[i];
    return a;
}

// A battle's positions share five votes, because they all have the same result. A turning point
// that was studied has its own answer, so it gets a vote of its own.
constexpr float kBattleVotes = 5, kLessonVotes = 1;

}  // namespace

std::vector<std::pair<std::string, float>> factsOf(const Dex& dex, const State& s, const Weights& general) {
    std::vector<std::string> mine;
    std::set<std::string> foes;
    for (const Mon& m : s.sides[0].mons) if (m.species >= 0) mine.push_back(dex.species(m.species).base);
    for (const Mon& m : s.sides[1].mons) if (m.species >= 0) foes.insert(dex.species(m.species).base);
    const Unknowns unknowns(mine, foes);
    std::vector<std::pair<std::string, float>> out;
    for (const auto& [index, times] : unknowns.describe(dex, s, general)) out.push_back({unknowns.name(index), times});
    return out;
}

void correct(Mastery& mastery, const std::vector<LossLesson>& lessons, const Weights& general, double scale) {
    std::set<std::string> foes;
    for (const auto& [name, value] : mastery.foes) foes.insert(name);
    std::vector<const LossLesson*> ours;
    for (const LossLesson& l : lessons) if (l.team == mastery.species) ours.push_back(&l);
    if (ours.empty()) return;
    for (const LossLesson* l : ours)
        for (const auto& [name, times] : l->facts)
            if (name.rfind("foe.", 0) == 0 && name.rfind('.') > 4) foes.insert(name.substr(4, name.rfind('.') - 4));
    const Unknowns unknowns(mastery.species, foes);
    std::map<std::string, uint16_t> numbers;
    for (size_t i = 0; i < unknowns.count(); i++) numbers[unknowns.name(i)] = static_cast<uint16_t>(i);
    std::vector<Example> examples;
    for (const LossLesson* l : ours) {
        Example& e = examples.emplace_back();
        e.result = static_cast<float>(l->truth);
        e.importance = kLessonVotes;
        for (const auto& [name, times] : l->facts) if (const auto it = numbers.find(name); it != numbers.end()) e.facts.push_back({it->second, times});
    }
    const std::vector<double> before = unknowns.generalPoints(general);
    unknowns.write(difference(fit(examples, sum(before, unknowns.read(mastery)), unknowns.stray(), scale), before), mastery);
    mastery.lessons += static_cast<long>(ours.size());
}

// ---------------------------------------------------------------- practice

static State flipped(State s) {
    std::swap(s.sides[0], s.sides[1]);
    if (s.pendingSide >= 0) s.pendingSide = static_cast<int8_t>(1 - s.pendingSide);
    return s;
}

// What one player has seen of the other team, by slot. A simpler version of BattleView for practice.
class Fog {
public:
    Fog(const Dex& dex, const SetPredictor& sets) : dex_(dex), sets_(sets) {}

    // Call with every choice of the watched side, before it happens.
    void watch(const Side& side, Choice c) {
        if (side.active < 0 || !c.isMove() || c.code == Choice::kStruggle) return;
        used_[static_cast<size_t>(side.active)][static_cast<size_t>(c.slot())] = true;
    }
    // The position as it might be: moves we saw, HP and status are real, the rest is a guess.
    State guess(State s, Rng& rng) const {
        for (size_t i = 0; i < 6; i++) {
            Mon& m = s.sides[1].mons[i];
            if (m.species < 0 || !m.alive()) continue;
            Evidence seen;
            seen.species = dex_.species(m.species).id;
            for (size_t k = 0; k < 4; k++) if (used_[i][k] && m.moves[k].id >= 0) seen.moves.push_back(dex_.move(m.moves[k].id).id);
            seen.itemGone = m.item == Item::None;
            if (m.terastallized) seen.tera = m.teraType;
            const Mon guess = buildMon(dex_, sets_.sample(seen, rng));
            if (guess.species != m.species) continue;           // it has changed its forme
            m.hp = static_cast<int16_t>(std::max(1, m.hp * guess.maxhp / m.maxhp));
            m.maxhp = guess.maxhp;
            m.stats = guess.stats;
            m.ability = guess.ability;
            if (m.item != Item::None) { m.item = guess.item; m.berry = guess.berry; }
            if (!m.terastallized) m.teraType = guess.teraType;
            size_t next = 0;
            for (size_t k = 0; k < 4; k++) {
                if (used_[i][k]) continue;
                while (next < 4 && std::any_of(m.moves.begin(), m.moves.end(), [&](const MoveSlot& x) { return &x != &m.moves[k] && used_[i][static_cast<size_t>(&x - m.moves.data())] && x.id == guess.moves[next].id; })) next++;
                m.moves[k] = next < 4 ? guess.moves[next++] : MoveSlot{};
            }
        }
        return s;
    }

private:
    const Dex& dex_;
    const SetPredictor& sets_;
    std::array<std::array<bool, 4>, 6> used_{};
};

// How many separate searches share the steps of one choice. When scouting, one search holds all the
// guesses at the other team. Otherwise each guess gets its own, unless nothing is hidden.
static int searchesPerChoice(const SearchOptions& search, bool hidden) {
    constexpr int kGuesses = 4;
    if (search.scout > 0) return std::max(1, search.scoutTrees);
    return hidden ? kGuesses : 1;
}

double masteryGame(const Simulator& sim, const std::vector<FullSet>& ours, const std::vector<FullSet>& theirs, const Mastery* mastery, SearchOptions search,
                   uint64_t seed, const SetPredictor* sets, std::vector<State>* positions, std::vector<Moment>* moments) {
    Rng rng(seed);
    State s;
    for (size_t i = 0; i < ours.size(); i++) s.sides[0].mons[i] = buildMon(sim.dex(), ours[i]);
    for (size_t i = 0; i < theirs.size(); i++) s.sides[1].mons[i] = buildMon(sim.dex(), theirs[i]);
    if (!sets) search.scout = 0;                     // when nothing is hidden, there is nothing to find out
    search.threads = 1;
    search.worldsPerThread = searchesPerChoice(search, sets);
    search.iterations /= search.worldsPerThread;
    std::array<std::optional<Fog>, 2> fog;           // what we, and they, have seen
    if (sets) for (auto& f : fog) f.emplace(sim.dex(), *sets);
    const auto learned = mastery ? mastery->judge(sim.dex(), search.weights) : nullptr;
    auto choose = [&](const State& view, bool us) {
        const ChoiceList options = sim.legalChoices(view, 0);
        if (options.count == 1) return options.list[0];
        search.seed = rng.next();
        search.team = us ? learned : nullptr;
        search.rootChoices.assign(options.begin(), options.end());
        const auto& seen = fog[us ? 0 : 1];
        std::vector<State> worlds;
        const ActionResult best = ::search(sim, [&](Rng& r) { worlds.push_back(seen ? seen->guess(view, r) : view); return worlds.back(); }, search).actions.at(0);
        if (us && moments && view.sides[0].active >= 0) moments->push_back({worlds, best.choice, best.value, 0});
        return best.choice;
    };
    for (int step = 0; step < 400 && !s.over(); step++) {
        if (positions && step > 0) positions->push_back(s);
        const Choice a = choose(s, true), b = choose(flipped(s), false);
        if (sets) { fog[0]->watch(s.sides[1], b); fog[1]->watch(s.sides[0], a); }
        sim.step(s, a, b, rng);
    }
    return s.over() ? s.result() : 0.5;   // still going after 400 steps: call it a draw
}

// Plays with one team or with several in turn. result: says which, and gets what was learned.
static Mastery practice(const Simulator& sim, Mastery result, const std::vector<std::vector<FullSet>>& teams, const std::vector<std::vector<FullSet>>& field,
                        const SearchOptions& search, const PracticeOptions& o) {
    const Dex& dex = sim.dex();
    // Rare Pokemon teach too little to be worth a number: fewer than 1 in 100 teams.
    auto common = [&](const std::vector<std::vector<FullSet>>& from) {
        std::map<std::string, size_t> count;
        for (const auto& team : from) for (const std::string& species : speciesOf(dex, team)) count[species]++;
        std::set<std::string> out;
        for (const auto& [species, times] : count) if (times * 100 >= from.size()) out.insert(species);
        return out;
    };
    const std::set<std::string> mine = common(teams), foes = common(field);
    const Unknowns unknowns({mine.begin(), mine.end()}, foes);
    const std::vector<double> start = unknowns.generalPoints(search.weights);
    std::vector<Example> examples;
    for (int round = 0; round < o.rounds; round++) {
        std::mutex mutex;
        std::atomic<int> next{0};
        double wins = 0;
        int played = 0;
        long studied = 0;
        const Mastery soFar = result;
        auto worker = [&] {
            for (int game; !(o.stopping && o.stopping()) && (game = next++) < o.games;) {
                const uint64_t seed = o.seed * 1000003 + static_cast<uint64_t>(round) * 100000007 + static_cast<uint64_t>(game);
                Rng rng(seed);
                std::vector<State> positions;
                std::vector<Moment> moments;
                const double won = masteryGame(sim, teams[static_cast<size_t>(game) % teams.size()], field[static_cast<size_t>(rng.below(static_cast<int>(field.size())))], round ? &soFar : nullptr, search, seed, o.sets, &positions, &moments);
                if (o.sets) {
                    // In a real battle the judge sees guesses, so it must learn to work with those.
                    positions.clear();
                    for (const Moment& m : moments) positions.push_back(m.worlds.back());
                }
                const bool heldOut = game % 5 == 0;       // whole battles, never half of one
                std::vector<Example> seen;
                for (const State& s : positions)
                    seen.push_back({unknowns.describe(dex, s, search.weights), static_cast<float>(won), kBattleVotes / static_cast<float>(positions.size()), heldOut});
                long lessons = 0;
                if (won == 0 && !heldOut && o.study.turns > 0) {
                    SearchOptions deep = search;
                    deep.seed = rng.next();
                    if (!o.sets) deep.scout = 0;
                    deep.iterations /= searchesPerChoice(deep, o.sets);
                    if (round) deep.team = soFar.judge(dex, search.weights);
                    for (const Finding& f : studyLoss(sim, moments, deep, o.study)) {
                        seen.push_back({unknowns.describe(dex, moments[f.moment].worlds[0], search.weights), static_cast<float>(f.truth), kLessonVotes, false});
                        lessons++;
                    }
                }
                std::lock_guard<std::mutex> lock(mutex);
                wins += won;
                played++;
                studied += lessons;
                examples.insert(examples.end(), std::make_move_iterator(seen.begin()), std::make_move_iterator(seen.end()));
            }
        };
        std::vector<std::thread> threads;
        for (int i = 1; i < o.threads; i++) threads.emplace_back(worker);
        worker();
        for (std::thread& t : threads) t.join();
        if (played < o.games) break;                 // stopped: keep what the earlier rounds taught

        const std::vector<double> points = fit(examples, start, unknowns.stray(), search.evalScale);
        unknowns.write(difference(points, start), result);
        result.games += played;
        result.lessons += studied;
        if (o.say) {
            char text[240];
            std::snprintf(text, sizeof text, "%s, round %d: won %.1f%% of %d practice games, studied %ld turning points. Error when predicting winners: %.4f before, %.4f after.",
                          result.name.c_str(), round + 1, 100 * wins / played, played, studied, errorOf(examples, start, search.evalScale), errorOf(examples, points, search.evalScale));
            o.say(text);
        }
    }
    return result;
}

Mastery practiceTeam(const Simulator& sim, const std::string& name, const std::vector<FullSet>& team, const std::vector<std::vector<FullSet>>& field,
                     const SearchOptions& search, const PracticeOptions& options) {
    Mastery fresh;
    fresh.name = name;
    fresh.species = speciesOf(sim.dex(), team);
    return practice(sim, fresh, {team}, field, search, options);
}

Mastery practiceStyle(const Simulator& sim, Playstyle style, const std::vector<std::vector<FullSet>>& teams, const std::vector<std::vector<FullSet>>& field,
                      const SearchOptions& search, const PracticeOptions& options) {
    Mastery fresh;
    fresh.name = playstyleId(style);
    fresh.style = style;
    return practice(sim, fresh, teams, field, search, options);
}
