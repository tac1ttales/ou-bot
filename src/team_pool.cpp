#include "team_pool.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <numeric>
#include <set>
#include <thread>

#include "mastery.h"
#include "teambuilder.h"
#include "teams.h"

// ---------------------------------------------------------------- settings

constexpr size_t kMostShared = 3;       // Pokemon that two teams of the pool may have in common
constexpr size_t kMostWithOne = 4;      // teams of the pool that may have the same Pokemon
constexpr double kProof = 2;            // how sure we must be that a change helps, in standard errors
constexpr double kTooFarBehind = 0.08;  // a team this much weaker than the best one leaves
constexpr double kHelperUsage = 0.003;  // for a theme, only take Pokemon that at least 0.3% of teams use
constexpr size_t kFewestTeams = 6;      // but this many always stay, because fewer are easy to predict
constexpr size_t kMostVariants = 3;     // per team
constexpr double kRealDoubt = 100;      // real games before we believe half of what they say
constexpr double kNewTeams = 0.25;      // share of completely new teams among the ones we try
constexpr double kNewSets = 0.3;        // share of changes that make up a set nobody has written down

constexpr int kVersionsEvery = 4;       // rounds: one in four looks for new versions of a team, starting with the second
constexpr size_t kVersionsTried = 12;   // sets to try in such a round
constexpr size_t kVersionsExamined = 3; // how many of them take the exam

// For finding the strongest teams.
constexpr size_t kParents = 16;         // teams that survive each generation
constexpr size_t kChildren = 32;        // changed copies per generation
constexpr long kFamily = 3;             // survivors that may share five or six Pokemon
constexpr size_t kExamined = 8;
constexpr double kDoubtGames = 80;      // average games to start with; good teams differ by about five points

// For replacing one Pokemon of a team, or its set.
constexpr size_t kFixesTried = 24;
constexpr size_t kFixesKept = 3;

// For inventing original teams.
constexpr int kInventEvery = 4;         // rounds; the others improve the pool
constexpr size_t kIdeas = 32;           // teams per generation
constexpr size_t kAimedIdeas = 600;      // with a playstyle or theme most of them are of another kind
constexpr size_t kSurvivors = 8;        // that go on to the next one
constexpr int kGenerations = 6;
constexpr int kIdeaGames = 60;          // per team and generation
constexpr size_t kMostKnown = 3;        // Pokemon an original team may share with any team we know, ours included

double PoolTeam::luck() const { return games ? std::sqrt(practice() * (1 - practice()) / games) : 0.5; }
double PoolTeam::strength() const { return practice() + realSurprise / (realGames + kRealDoubt); }

// ---------------------------------------------------------------- the folder

static std::string quoted(const std::string& text) {
    std::string out = "\"";
    for (const char c : text) if (c != '"' && c != '\\' && static_cast<unsigned char>(c) >= 32) out += c;
    return out + "\"";
}

static std::string variantName(const std::string& name, size_t i) { return name + "_" + static_cast<char>('b' + i); }

std::vector<PoolTeam> loadPool(const std::string& folder) {
    std::vector<PoolTeam> pool;
    if (!std::filesystem::exists(folder + "/pool.json")) return pool;
    const Json json = Json::parseFile(folder + "/pool.json");
    for (const Json& j : json["teams"].items()) {
        PoolTeam t;
        t.name = j["name"].asString();
        t.origin = j["origin"].asString();
        t.games = j["games"].asInt();
        t.wins = j["wins"].asNumber();
        const std::string file = folder + "/" + t.name + ".txt";
        if (!std::filesystem::exists(file)) continue;      // somebody deleted this team
        t.sets = loadTeam(file);
        for (size_t i = 0; i < kMostVariants; i++)
            if (const std::string other = folder + "/" + variantName(t.name, i) + ".txt"; std::filesystem::exists(other)) t.variants.push_back(loadTeam(other));
        pool.push_back(std::move(t));
    }
    return pool;
}

// field: a short text that changes when the opponents do, so that old results can be thrown away.
static void savePool(const std::string& folder, const std::vector<PoolTeam>& pool, const std::string& field, const Dex& dex, const Meta& meta) {
    std::filesystem::create_directories(folder);
    std::set<std::string> written;
    auto write = [&](const std::string& name, const Team& team) {
        std::ofstream(folder + "/" + name + ".txt") << exportTeam(dex, meta, team);
        written.insert(name + ".txt");
    };
    // First under another name: a stop in the middle must not leave half a file.
    std::ofstream out(folder + "/pool.new");
    out << "{\"field\":" << quoted(field) << ",\n\"teams\":[";
    for (size_t i = 0; i < pool.size(); i++) {
        const PoolTeam& t = pool[i];
        write(t.name, t.sets);
        for (size_t v = 0; v < t.variants.size(); v++) write(variantName(t.name, v), t.variants[v]);
        char numbers[64];
        std::snprintf(numbers, sizeof numbers, ",\"games\":%d,\"wins\":%.1f", t.games, t.wins);
        out << (i ? ",\n" : "\n") << "{\"name\":" << quoted(t.name) << ",\"origin\":" << quoted(t.origin) << numbers << "}";
    }
    out << "\n]}\n";
    out.close();
    std::filesystem::rename(folder + "/pool.new", folder + "/pool.json");
    // Teams that left the pool are kept, in case you miss one.
    std::vector<std::filesystem::path> gone;
    for (const auto& entry : std::filesystem::directory_iterator(folder))
        if (entry.path().extension() == ".txt" && !written.count(entry.path().filename().string())) gone.push_back(entry.path());
    std::filesystem::create_directories(folder + "/retired");
    for (const auto& path : gone) std::filesystem::rename(path, folder + "/retired/" + path.filename().string());
}

// ---------------------------------------------------------------- real games

void countRealGames(const Dex& dex, const std::string& folder, std::vector<PoolTeam>& pool) {
    for (PoolTeam& t : pool) { t.realGames = 0; t.realSurprise = 0; }
    if (folder.empty() || !std::filesystem::exists(folder)) return;
    std::map<std::vector<std::string>, PoolTeam*> bySpecies;
    for (PoolTeam& t : pool) bySpecies[speciesOf(dex, t.sets)] = &t;
    struct Game { PoolTeam* team; double result, expected; };
    std::vector<Game> games;
    double results = 0, unrated = 0;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(folder)) {
        if (entry.path().filename() != "games.jsonl") continue;
        std::ifstream in(entry.path());
        for (std::string line; std::getline(in, line);) {
            if (line.empty() || line.back() != '}') continue;       // cut off by a stop
            const Json j = Json::parse(line);
            // In the arena the bot plays itself, which practice already covers.
            if (j["format"].asString() != dex.rules().format || j["source"].asString().starts_with("arena")) continue;
            std::vector<std::string> species;
            for (const std::string& mon : splitString(j["team"].asString(), ']')) {   // packed: name|species|item|...
                const auto parts = splitString(mon, '|');
                const int index = parts.size() < 2 ? -1 : dex.speciesIndex(toId(parts[1].empty() ? parts[0] : parts[1]));
                if (index >= 0) species.push_back(dex.species(index).base);
            }
            std::sort(species.begin(), species.end());
            const auto found = bySpecies.find(species);
            if (found == bySpecies.end()) continue;
            const double ours = j["rating_before"].asNumber(), theirs = j["opponent_rating"].asNumber(), result = j["result"].asNumber(0.5);
            const double expected = ours > 0 && theirs > 0 ? 1 / (1 + std::pow(10, (theirs - ours) / 400)) : -1;
            if (expected < 0) { results += result; unrated++; }
            games.push_back({found->second, result, expected});
        }
    }
    for (const Game& g : games) {
        g.team->realGames++;
        g.team->realSurprise += g.result - (g.expected >= 0 ? g.expected : results / unrated);
    }
}

// ---------------------------------------------------------------- growing

namespace {

// A team that wants to join. `rival` is the pool team whose place it would take.
struct Entrant {
    std::vector<int> members;     // candidates of the metagame
    std::string origin;
    int rival = -1;
    double wins = 0, rivalWins = 0;
    int games = 0;
    bool onlyOneSet = false;      // the same six Pokemon as the rival
    bool mayJoin = true;          // false: too much like several teams of the pool, so this is only a test
    double lead() const { return games ? (wins - rivalWins) / games : 0; }
};

class Grower {
public:
    Grower(const Simulator& sim, const GrowOptions& o)
        : sim_(sim), o_(o), rng_(o.seed), meta_(sim.dex(), "data/meta/" + std::string(sim.dex().rules().format)), pool_(loadPool(o.folder)) {
        if (pool_.empty() && std::filesystem::exists(o.folder) && !std::filesystem::is_empty(o.folder))
            throw std::runtime_error(o.folder + " has files but no pool in it. Choose an empty or new folder");
        // The builder only knows the sets that exist when it starts, so add ours and the published ones first.
        for (PoolTeam& t : pool_) membersOf(t.sets, "our pool");
        for (size_t i = 1; i <= kSurvivors; i++)
            if (const std::string file = o.folder + "/ideas/idea_" + std::to_string(i) + ".txt"; std::filesystem::exists(file)) inventions_.push_back(membersOf(loadTeam(file), "our own idea"));
        for (const SampleTeam& t : meta_.sampleTeams()) published_.push_back({membersOf(t.pokemon, "sample team"), "published by " + (t.author.empty() ? "a good player" : t.author)});
        for (const SampleTeam& t : meta_.tournamentTeams())
            if (t.exact) published_.push_back({membersOf(t.pokemon, "tournament"), "published by " + (t.author.empty() ? "a tournament player" : t.author)});
        say("Duelling " + std::to_string(meta_.candidates().size()) + " sets against the most used Pokemon...");
        builder_ = std::make_unique<TeamBuilder>(sim, meta_, o.threads);
        std::set<const SampleTeam*> different;
        for (const auto& opponent : builder_->opponents()) {
            (keptForExams(sim.dex(), opponent.team->pokemon) ? examField_ : practiceField_).push_back(opponent.team);
            different.insert(opponent.team);
        }
        if (!o.against.empty()) addOpponents();
        if (examField_.empty()) throw std::runtime_error("no teams to play against in data/meta/" + std::string(sim.dex().rules().format));
        field_ = meta_.month() + ", " + std::to_string(different.size()) + " different teams, playstyles until " + meta_.styles().to + ", usage until " + meta_.recentUntil();
    }

    void run() {
        dropMisfits();
        if (pool_.empty()) start();
        else if (Json::parseFile(o_.folder + "/pool.json")["field"].asString() != field_) {
            say("The metagame has moved on, so every team takes a new exam.");
            std::vector<Team> teams;
            for (const PoolTeam& t : pool_) teams.push_back(t.sets);
            const std::vector<double> wins = play(teams, o_.examGames, examField_);
            if (stopped()) return;
            for (size_t i = 0; i < pool_.size(); i++) { pool_[i].games = o_.examGames; pool_[i].wins = wins[i]; }
        }
        // A ban can take several teams at once. One new team per round would leave us with too few for weeks.
        if (!pool_.empty() && pool_.size() < kFewestTeams) start();
        for (int round = 1; !stopped() && (!o_.rounds || round <= o_.rounds); round++) {
            countRealGames(sim_.dex(), o_.games, pool_);
            const bool versions = o_.onlyVersions || (!o_.onlyInvent && !hasAim() && round % kVersionsEvery == 2);
            const bool done = versions ? addVersions(round) : o_.onlyInvent || hasAim() || round % kInventEvery == 0 ? invent(round) : tryChanges(round);
            if (done) cleanUp();
            if (!pool_.empty()) savePool(o_.folder, pool_, field_, sim_.dex(), meta_);
        }
    }

    StrongTeams strongest(const std::vector<std::pair<std::string, Team>>& known) {
        struct Entry { std::vector<int> members; std::string origin; double wins = 0; int games = 0; double rate() const { return games ? wins / games : 0; } };
        double average = 0.5;       // win rate of the whole field in the last round
        // Of many newcomers, a few win a lot by luck. So everybody starts with some average games.
        const auto careful = [&](const Entry& e) { return (e.wins + kDoubtGames * average) / (e.games + kDoubtGames); };
        std::vector<Entry> field;
        std::set<std::string> seen;
        const auto add = [&](const std::vector<int>& members, const std::string& origin) {
            const Team sets = setsOf(members);
            if (hasAim() && towardsAim(sets) < 1) return false;
            const auto species = speciesOf(sim_.dex(), sets);
            if (std::count(species.begin(), species.end(), o_.without)) return false;
            if (meshes(members) && seen.insert(packTeam(sim_.dex(), sets)).second) { field.push_back({members, origin}); return true; }
            return false;
        };
        for (const auto& [name, team] : known) add(membersOf(team, "our own team"), name);
        for (const PoolTeam& t : pool_) add(membersOf(t.sets, "our pool"), t.name);
        for (const auto* list : {&meta_.recentTeams(), &meta_.facedTeams()})
            for (const SampleTeam& t : *list) if (!keptForExams(sim_.dex(), t.pokemon)) add(membersOf(t.pokemon, "a good player's team"), "a team from the ladder");
        for (const auto& [members, origin] : published_) if (!keptForExams(sim_.dex(), setsOf(members))) add(members, origin);
        builder_->learnNewSets();
        const size_t published = field.size();
        for (const BuiltTeam& t : builder_->build(Style::Strong, static_cast<int>(hasAim() ? kAimedIdeas : kIdeas), rng_.next()))
            if (field.size() < published + kIdeas) add(t.members, "built");
        if (field.empty()) throw std::runtime_error("found no " + aimName() + " team to start from");
        say("Starting with " + std::to_string(field.size()) + " teams.");

        // Plays, then keeps the best. Copies of one team would soon be all that is left, so at most
        // kFamily survivors share five or six Pokemon.
        const auto round = [&](int games, size_t survivors) {
            std::vector<Team> teams;
            for (const Entry& e : field) teams.push_back(setsOf(e.members));
            const std::vector<double> wins = play(teams, games, practiceField_);
            if (stopped()) return false;
            for (size_t i = 0; i < field.size(); i++) { field[i].wins += wins[i]; field[i].games += games; }
            average = std::accumulate(wins.begin(), wins.end(), 0.0) / static_cast<double>(games * static_cast<int>(teams.size()));
            std::stable_sort(field.begin(), field.end(), [&](const Entry& a, const Entry& b) { return careful(a) > careful(b); });
            std::vector<Entry> best;
            for (const Entry& e : field) {
                const Team sets = setsOf(e.members);
                const auto family = std::count_if(best.begin(), best.end(), [&](const Entry& b) { return shared(setsOf(b.members), sets) >= 5; });
                if (best.size() < survivors && family < kFamily) best.push_back(e);
            }
            field = std::move(best);
            return true;
        };
        for (size_t left = field.size() / 2; field.size() > kParents; left /= 2) if (!round(o_.practiceGames, std::max(kParents, left))) return {};
        for (int generation = 1; generation <= o_.generations; generation++) {
            std::vector<int> good;
            for (const Entry& e : field) good.insert(good.end(), e.members.begin(), e.members.end());
            const size_t parents = field.size();
            for (int attempt = 0; attempt < 5000 && field.size() < parents + kChildren; attempt++) {
                const Entry parent = field[static_cast<size_t>(rng_.below(static_cast<int>(parents)))];
                std::vector<int> child = changed(parent.members, good);
                if (rng_.unit() < 0.3) child = changed(child, good);
                add(child, parent.origin.starts_with("from ") ? parent.origin : "from " + parent.origin);
            }
            // Newcomers have played less than their parents, and the best of many was also lucky. The parents
            // play on in every generation, so luck wears off.
            if (!round(2 * o_.practiceGames, kParents)) return {};
            say("Generation " + std::to_string(generation) + ": the best team won " + std::to_string(static_cast<int>(std::lround(100 * field[0].rate()))) + "% of " + std::to_string(field[0].games) + " practice battles.");
        }

        StrongTeams out;
        std::vector<Team> teams;
        for (const auto& [name, team] : known) { out.known.push_back({team, name}); teams.push_back(team); }
        for (const Entry& e : field) {
            const Team sets = setsOf(e.members);
            const bool copy = std::any_of(out.found.begin(), out.found.end(), [&](const StrongTeam& t) { return shared(t.sets, sets) >= 5; })
                || std::any_of(known.begin(), known.end(), [&](const auto& k) { return k.first == e.origin; });      // one of them, unchanged
            if (!copy && out.found.size() < kExamined) out.found.push_back({sets, e.origin});
        }
        for (const StrongTeam& t : out.found) teams.push_back(t.sets);
        o_.search.iterations = o_.examSteps;
        o_.search.guideWeight = o_.examGuide;
        const std::vector<double> wins = play(teams, o_.examGames, examField_);
        if (stopped()) return {};
        for (size_t i = 0; i < teams.size(); i++) {
            StrongTeam& t = i < known.size() ? out.known[i] : out.found[i - known.size()];
            t.games = o_.examGames;
            t.wins = wins[i];
        }
        for (auto* list : {&out.found, &out.known}) std::stable_sort(list->begin(), list->end(), [](const StrongTeam& a, const StrongTeam& b) { return a.wins > b.wins; });
        for (const SampleTeam* opponent : examField_) out.opponents.push_back(opponent->pokemon);
        return out;
    }

    // Tries other sets and other Pokemon in one place of a team. Half of the first ones keep the Pokemon.
    std::vector<Fix> fix(const Team& team, int slot) {
        const std::vector<int> members = membersOf(team, "our own team");
        builder_->learnNewSets();
        const size_t place = static_cast<size_t>(slot);
        struct Try { Team sets; bool samePokemon; double wins = 0; };
        std::vector<Try> tries;
        std::set<std::string> known{packTeam(sim_.dex(), team)};
        std::array<size_t, 2> found{};
        for (int attempt = 0; attempt < 2000 && tries.size() < kFixesTried; attempt++) {
            std::vector<int> other = members;
            if (rng_.unit() < kNewSets) {
                const FullSet before = team[place], after = newSet(before);
                if (sim_.dex().rules().max_same_item && before.item != after.item) continue;     // could break the item clause
                other[place] = meta_.candidateFor(sim_.dex(), after, "our own idea");
                builder_->learnNewSets();
            } else {
                other = builder_->change(members, {}, rng_, slot);
            }
            const Team sets = setsOf(other);
            const bool same = sets[place].species == team[place].species;
            if (found[same] >= kFixesTried / 2 || !meshes(other) || !known.insert(packTeam(sim_.dex(), sets)).second) continue;
            found[same]++;
            tries.push_back({sets, same});
        }
        say("Trying " + std::to_string(found[1]) + " other sets and " + std::to_string(found[0]) + " other Pokemon...");
        const auto battles = [&](int games, const std::vector<const SampleTeam*>& field) {
            std::vector<Team> teams{team};
            for (const Try& t : tries) teams.push_back(t.sets);
            return play(teams, games, field);
        };
        for (int games = o_.practiceGames; tries.size() > kFixesKept; games *= 2) {
            const std::vector<double> wins = battles(games, practiceField_);
            if (stopped()) return {};
            for (size_t i = 0; i < tries.size(); i++) tries[i].wins += wins[i + 1];
            std::stable_sort(tries.begin(), tries.end(), [](const Try& a, const Try& b) { return a.wins > b.wins; });
            tries.resize(std::max(kFixesKept, tries.size() / 2));
        }
        // New battles, because the best of many was also lucky.
        const std::vector<double> wins = battles(o_.examGames, examField_);
        if (stopped()) return {};
        std::vector<Fix> out;
        for (size_t i = 0; i < tries.size(); i++) out.push_back({tries[i].sets, tries[i].samePokemon, difference(team, tries[i].sets), o_.examGames, wins[i + 1], wins[0]});
        std::stable_sort(out.begin(), out.end(), [](const Fix& a, const Fix& b) { return a.wins > b.wins; });
        return out;
    }

private:
    bool stopped() const { return o_.stopping && o_.stopping(); }
    void say(const std::string& text) const { if (o_.say) o_.say(text); }

    std::vector<int> membersOf(const Team& team, const std::string& source) {
        std::vector<int> out;
        for (const FullSet& set : team) out.push_back(meta_.candidateFor(sim_.dex(), set, source));
        return out;
    }
    Team setsOf(const std::vector<int>& members) const {
        Team out;
        for (int c : members) out.push_back(meta_.candidates()[c].set);
        return out;
    }

    bool meshes(const std::vector<int>& members) const { return builder_->mismatches(members).empty(); }

    // Teams from before we had these rules, or whose rules changed, make room for better ones.
    void dropMisfits() {
        std::erase_if(pool_, [&](PoolTeam& t) {
            std::erase_if(t.variants, [&](const Team& v) { return !mismatches(sim_.dex(), v).empty(); });
            const std::vector<std::string> problems = mismatches(sim_.dex(), t.sets);
            if (!problems.empty()) say("Retired: " + t.name + " does not fit together: " + problems[0] + ".");
            return !problems.empty();
        });
        // Too many teams with the same Pokemon look like one team to the opponent. The weakest of them leaves.
        for (bool again = true; again;) {
            again = false;
            std::map<std::string, std::vector<size_t>> with;
            for (size_t i = 0; i < pool_.size(); i++) for (const std::string& species : speciesOf(sim_.dex(), pool_[i].sets)) with[species].push_back(i);
            for (const auto& [species, teams] : with) {
                if (teams.size() <= kMostWithOne) continue;
                const size_t last = *std::min_element(teams.begin(), teams.end(), [&](size_t a, size_t b) { return pool_[a].strength() < pool_[b].strength(); });
                say("Retired: " + pool_[last].name + ", because " + std::to_string(teams.size()) + " teams have " + sim_.dex().species(sim_.dex().speciesIndex(species)).name + ".");
                pool_.erase(pool_.begin() + static_cast<std::ptrdiff_t>(last));
                again = true;
                break;
            }
        }
    }

    // Each team plays the same battles: the same opponents and the same luck of the draw. Returns the wins.
    // Adds the teams of a folder to both fields, so often that they are againstShare of it. Then shuffles, because
    // `play` takes the opponents in order.
    void addOpponents() {
        for (const auto& entry : std::filesystem::directory_iterator(o_.against)) {
            if (entry.path().extension() != ".txt") continue;
            SampleTeam team;
            team.pokemon = loadTeam(entry.path().string());
            extra_.push_back(std::move(team));
        }
        for (auto* field : {&practiceField_, &examField_}) {
            std::vector<const SampleTeam*> mine;
            for (const SampleTeam& team : extra_) if (keptForExams(sim_.dex(), team.pokemon) == (field == &examField_)) mine.push_back(&team);
            if (mine.empty()) throw std::runtime_error(o_.against + " needs more teams: some for practice and others for the exam");
            const double wanted = static_cast<double>(field->size()) * o_.againstShare / (1 - o_.againstShare);
            for (size_t i = 0; static_cast<double>(i) < wanted; i++) field->push_back(mine[i % mine.size()]);
            for (size_t i = field->size(); i > 1; i--) std::swap((*field)[i - 1], (*field)[static_cast<size_t>(rng_.below(static_cast<int>(i)))]);
        }
    }

    std::vector<double> play(const std::vector<Team>& teams, int games, const std::vector<const SampleTeam*>& field) {
        const uint64_t seed = rng_.next();
        const size_t first = static_cast<size_t>(rng_.below(static_cast<int>(field.size())));
        std::vector<double> results(teams.size() * static_cast<size_t>(games));
        std::atomic<size_t> next{0};
        auto work = [&] {
            for (size_t job; !stopped() && (job = next++) < results.size();) {
                const size_t game = job % static_cast<size_t>(games);
                results[job] = masteryGame(sim_, teams[job / static_cast<size_t>(games)], field[(first + game) % field.size()]->pokemon, nullptr, o_.search, seed + game, o_.sets);
            }
        };
        std::vector<std::thread> threads;
        for (int i = 1; i < o_.threads; i++) threads.emplace_back(work);
        work();
        for (std::thread& t : threads) t.join();
        std::vector<double> wins(teams.size(), 0);
        for (size_t job = 0; job < results.size(); job++) wins[job / static_cast<size_t>(games)] += results[job];
        return wins;
    }

    // How many Pokemon two teams share.
    size_t shared(const Team& a, const Team& b) const {
        const auto x = speciesOf(sim_.dex(), a), y = speciesOf(sim_.dex(), b);
        std::vector<std::string> both;
        std::set_intersection(x.begin(), x.end(), y.begin(), y.end(), std::back_inserter(both));
        return both.size();
    }

    // Would some Pokemon be on too many teams? leaving: the team that makes room, or -1.
    bool tooCommon(const Team& team, int leaving) const {
        std::map<std::string, size_t> teams;
        for (size_t i = 0; i < pool_.size(); i++)
            if (static_cast<int>(i) != leaving) for (const std::string& species : speciesOf(sim_.dex(), pool_[i].sets)) teams[species]++;
        const auto ours = speciesOf(sim_.dex(), team);
        return std::any_of(ours.begin(), ours.end(), [&](const std::string& species) { return teams[species] >= kMostWithOne; });
    }

    std::string newName(const Team& team) const {
        const std::string star = team[0].species;
        for (int number = 1;; number++) {
            const std::string name = number == 1 ? star : star + "_" + std::to_string(number);
            const bool taken = std::any_of(pool_.begin(), pool_.end(), [&](const PoolTeam& t) { return t.name == name; });
            if (!taken && !std::filesystem::exists(o_.folder + "/" + name + ".txt") && !std::filesystem::exists(o_.folder + "/retired/" + name + ".txt")) return name;
        }
    }

    // The first pool: built and published teams play a knockout, and the best different ones stay.
    void start() {
        std::vector<Entrant> field;
        for (const BuiltTeam& t : builder_->build(Style::Strong, 48, rng_.next())) field.push_back({t.members, "built"});
        for (const auto& [members, origin] : published_) if (meshes(members)) field.push_back({members, origin});
        say(std::string(pool_.empty() ? "Starting a new pool from " : "Filling the empty places from ") + std::to_string(field.size()) + " teams: 48 built, the rest published by good players.");
        for (int games = o_.practiceGames; field.size() > 3 * static_cast<size_t>(o_.size); games *= 2) {
            std::vector<Team> teams;
            for (const Entrant& e : field) teams.push_back(setsOf(e.members));
            const std::vector<double> wins = play(teams, games, practiceField_);
            if (stopped()) return;
            for (size_t i = 0; i < field.size(); i++) { field[i].wins += wins[i]; field[i].games += games; }
            std::stable_sort(field.begin(), field.end(), [](const Entrant& a, const Entrant& b) { return a.wins > b.wins; });
            field.resize(std::max<size_t>(3 * static_cast<size_t>(o_.size), field.size() / 2));
        }
        std::vector<Team> teams;
        for (const Entrant& e : field) teams.push_back(setsOf(e.members));
        const std::vector<double> wins = play(teams, o_.examGames, examField_);
        if (stopped()) return;
        std::vector<size_t> order(field.size());
        std::iota(order.begin(), order.end(), size_t{0});
        std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return wins[a] > wins[b]; });
        for (size_t i : order) {
            if (pool_.size() >= static_cast<size_t>(o_.size)) break;
            if (std::any_of(pool_.begin(), pool_.end(), [&](const PoolTeam& t) { return shared(t.sets, teams[i]) > kMostShared; }) || tooCommon(teams[i], -1)) continue;
            PoolTeam t;
            t.name = newName(teams[i]);
            t.origin = field[i].origin;
            t.sets = teams[i];
            t.games = o_.examGames;
            t.wins = wins[i];
            pool_.push_back(std::move(t));
        }
        for (const PoolTeam& t : pool_) say("  " + describe(t));
        savePool(o_.folder, pool_, field_, sim_.dex(), meta_);
    }

    std::string describe(const PoolTeam& t) const {
        char text[160];
        std::snprintf(text, sizeof text, "%s (%s, %s): won %.1f%% of %d exam battles", t.name.c_str(), playstyleName(playstyleOf(sim_.dex(), t.sets)), t.origin.c_str(), 100 * t.practice(), t.games);
        std::string out = text;
        if (t.realGames) { std::snprintf(text, sizeof text, ", %+.1f wins above what we expected in %d real ones", t.realSurprise, t.realGames); out += text; }
        return out;
    }

    // "Zapdos instead of Kyurem", or "Zapdos with another set"
    std::string difference(const Team& before, const Team& after) const {
        const Dex& dex = sim_.dex();
        auto name = [&](const FullSet& s) { return dex.species(dex.speciesIndex(s.species)).name; };
        for (size_t i = 0; i < before.size(); i++)
            if (packTeam(dex, {before[i]}) != packTeam(dex, {after[i]}))
                return before[i].species == after[i].species ? name(after[i]) + " with another set" : name(after[i]) + " instead of " + name(before[i]);
        return "nothing changed";
    }

    int weakest() const {
        return static_cast<int>(std::min_element(pool_.begin(), pool_.end(), [](const PoolTeam& a, const PoolTeam& b) { return a.strength() < b.strength(); }) - pool_.begin());
    }

    // Could it join without taking anybody's place?
    bool hasOwnPlace(const Team& team) const {
        return pool_.size() < static_cast<size_t>(o_.size) && !tooCommon(team, -1) && std::none_of(pool_.begin(), pool_.end(), [&](const PoolTeam& t) { return shared(t.sets, team) > kMostShared; });
    }

    // Sets `rival` to the place this team could take. False when it is too much like several others.
    bool findPlace(Entrant& e) const {
        const Team sets = setsOf(e.members);
        for (size_t i = 0; i < pool_.size(); i++) {
            if (static_cast<int>(i) == e.rival || shared(pool_[i].sets, sets) <= kMostShared) continue;
            if (e.rival >= 0) return false;
            e.rival = static_cast<int>(i);
        }
        if (e.rival < 0) e.rival = weakest();
        return !tooCommon(sets, e.rival);
    }

    // ---------------------------------------------------------------- new ideas

    // A set nobody has written down: another item, move or Tera type that some players do use.
    FullSet newSet(FullSet set) {
        const FullSet old = set;
        const PokemonStats* stats = meta_.find(set.species);
        if (!stats) return set;
        const Dex& dex = sim_.dex();
        // Rare choices get a fair chance too, so the square root of how often people take them.
        auto pick = [&](const Shares& shares, auto allowed) {
            double total = 0;
            for (const auto& [id, share] : shares) if (allowed(id)) total += std::sqrt(share);
            double left = rng_.unit() * total;
            for (const auto& [id, share] : shares) if (allowed(id) && (left -= std::sqrt(share)) <= 0) return id;
            return std::string();
        };
        const int part = rng_.below(3);
        if (part == 0) {
            // Masks and Mega Stones belong to their Pokemon.
            const ItemData* now = dex.item(set.item);
            if (now && (!now->users.empty() || !now->megas.empty())) return set;
            const std::string item = pick(stats->items, [&](const std::string& id) { const ItemData* i = dex.item(id); return id != set.item && i && i->users.empty() && i->megas.empty(); });
            if (!item.empty()) set.item = item;
        } else if (part == 1) {
            const std::string move = pick(stats->moves, [&](const std::string& id) { return dex.moveIndex(id) >= 0 && std::find(set.moves.begin(), set.moves.end(), id) == set.moves.end(); });
            if (!move.empty()) set.moves[static_cast<size_t>(rng_.below(static_cast<int>(set.moves.size())))] = move;
        } else {
            const std::string tera = pick(stats->tera, [&](const std::string& id) { return typeFromName(id) != Type::None && typeFromName(id) != set.tera; });
            if (!tera.empty()) set.tera = typeFromName(tera);
        }
        // An Assault Vest forbids status moves.
        if (set.item == "assaultvest")
            for (const std::string& id : set.moves) if (dex.move(dex.moveIndex(id)).category == Category::Status) set.item = "leftovers";
        // With a Choice item, a status move locks its user into doing next to nothing. Trick gives the item away.
        const ItemData* held = dex.item(set.item);
        if (held && held->choice)
            for (const std::string& id : set.moves)
                if (dex.move(dex.moveIndex(id)).category == Category::Status && id != "trick" && id != "switcheroo" && id != "healingwish") return old;
        return set;
    }

    // One set or Pokemon different. Sometimes the new set is one that nobody has written down.
    std::vector<int> changed(const std::vector<int>& members, const std::vector<int>& ideas) {
        if (rng_.unit() >= kNewSets) return builder_->change(members, ideas, rng_);
        std::vector<int> out = members;
        int& member = out[static_cast<size_t>(rng_.below(static_cast<int>(out.size())))];
        const FullSet before = meta_.candidates()[static_cast<size_t>(member)].set, after = newSet(before);
        if (packTeam(sim_.dex(), {before}) == packTeam(sim_.dex(), {after})) return members;
        if (sim_.dex().rules().max_same_item && before.item != after.item) return members;     // could break the item clause
        member = meta_.candidateFor(sim_.dex(), after, "our own idea");
        builder_->learnNewSets();
        return out;
    }

    // The most Pokemon this team shares with any team that people brought or published, or with
    // our own pool. An idea that joined the pool is not a new idea any more.
    size_t mostKnown(const Team& team) const {
        size_t most = 0;
        for (const auto* field : {&practiceField_, &examField_}) for (const SampleTeam* known : *field) most = std::max(most, shared(team, known->pokemon));
        for (const PoolTeam& t : pool_) most = std::max(most, shared(team, t.sets));
        return most;
    }

    // With --playstyle or --theme, a round looks for teams of that kind only.
    bool hasAim() const { return o_.playstyle || o_.theme; }
    std::string aimName() const { return o_.playstyle ? playstyleName(*o_.playstyle) : themeName(*o_.theme); }
    std::string aimId() const { return o_.playstyle ? playstyleId(*o_.playstyle) : themeId(*o_.theme); }
    // How close a team is to the aim, from 0 to 1.
    double towardsAim(const Team& team) const {
        return o_.playstyle ? playstyleOf(sim_.dex(), team) == *o_.playstyle : themeProgress(sim_.dex(), *o_.theme, team);
    }

    // The pool's own team of that kind, whose place a new one would take. -1 = none.
    int sameStyle() const {
        for (size_t i = 0; hasAim() && i < pool_.size(); i++) if (towardsAim(pool_[i].sets) >= 1) return static_cast<int>(i);
        return -1;
    }

    // Hardly any team has three Pokemon with Regenerator by chance. So swap in sets that bring the team
    // closer to the theme, one at a time, until it is there. The caller checks whether it got there.
    std::vector<int> steered(std::vector<int> members) {
        double before = towardsAim(setsOf(members));
        const std::vector<Candidate>& all = meta_.candidates();
        if (helpers_.empty())
            for (size_t c = 0; c < all.size(); c++) {
                // Six copies of a helpful set are closer to the theme than nobody. The duplicate only exists for this question.
                const PokemonStats* stats = meta_.find(all[c].usageId);
                if (stats && stats->weight >= kHelperUsage && themeProgress(sim_.dex(), *o_.theme, Team(6, all[c].set)) > 0) helpers_.push_back(static_cast<int>(c));
            }
        for (int attempt = 0; !helpers_.empty() && before < 1 && attempt < 200; attempt++) {
            const std::vector<int> next = builder_->change(members, helpers_, rng_);
            const double now = towardsAim(setsOf(next));
            if (now > before) { members = next; before = now; }
        }
        return members;
    }

    // Looks for a strong team that nobody has thought of. Changing a good team step by step rarely
    // gets there, because the first steps away from it lose. So original teams grow up among
    // themselves: many start around unusual Pokemon, the best ones have changed copies, and only
    // the best team after several generations is compared with the pool.
    // With --playstyle or --theme it does the same for teams of one kind. Those need not be original, unless
    // --invent yes asks for that too.
    bool invent(int round) {
        struct Idea { std::vector<int> members; double wins = 0; int games = 0; double rate() const { return games ? wins / games : 0; } };
        std::vector<Idea> ideas;
        const bool original = !hasAim() || o_.onlyInvent;
        const auto wanted = [&](const std::vector<int>& members) {
            Entrant place;
            place.members = members;
            place.rival = sameStyle();
            if (!meshes(members) || !findPlace(place)) return false;
            const Team team = setsOf(members);
            return (!hasAim() || towardsAim(team) >= 1) && (!original || mostKnown(team) <= kMostKnown);
        };
        const Style style = original ? Style::Wacky : Style::Strong;
        for (const std::vector<int>& members : inventions_) if (wanted(members)) ideas.push_back({members});      // go on where we stopped
        const auto isNew = [&](const std::vector<int>& members) { return std::none_of(ideas.begin(), ideas.end(), [&](const Idea& i) { return i.members == members; }); };
        // Good players have built teams around the same theme, so half of the first ideas are theirs.
        if (o_.theme && !original) {
            for (const SampleTeam* known : practiceField_)
                if (ideas.size() < kIdeas / 2 && towardsAim(known->pokemon) >= 1)
                    if (const std::vector<int> members = membersOf(known->pokemon, "a good player's team"); wanted(members) && isNew(members)) ideas.push_back({members});
            builder_->learnNewSets();
        }
        for (int attempt = 0; attempt < 16 && ideas.size() < kIdeas; attempt++)
            for (const BuiltTeam& t : builder_->build(style, static_cast<int>(kIdeas), rng_.next())) {
                const std::vector<int> members = o_.theme ? steered(t.members) : t.members;
                if (ideas.size() < kIdeas && wanted(members) && isNew(members)) ideas.push_back({members});
            }

        for (int generation = 1; !ideas.empty(); generation++) {
            std::vector<Team> teams;
            for (const Idea& i : ideas) teams.push_back(setsOf(i.members));
            const std::vector<double> wins = play(teams, kIdeaGames, practiceField_);
            if (stopped()) return false;
            for (size_t i = 0; i < ideas.size(); i++) { ideas[i].wins += wins[i]; ideas[i].games += kIdeaGames; }
            std::stable_sort(ideas.begin(), ideas.end(), [](const Idea& a, const Idea& b) { return a.rate() > b.rate(); });
            ideas.resize(std::min(ideas.size(), kSurvivors));
            if (generation == kGenerations) break;
            std::vector<int> good;      // sets that work on other original teams
            for (const Idea& i : ideas) good.insert(good.end(), i.members.begin(), i.members.end());
            for (int attempt = 0; attempt < 400 && ideas.size() < kIdeas; attempt++) {
                const std::vector<int>& parent = ideas[static_cast<size_t>(rng_.below(static_cast<int>(std::min(ideas.size(), kSurvivors))))].members;
                std::vector<int> child = changed(parent, good);
                if (rng_.unit() < 0.3) child = changed(child, good);       // two changes at once can work where one alone does not
                if (isNew(child) && wanted(child)) ideas.push_back({child});
            }
        }
        if (ideas.empty()) { say("Round " + std::to_string(round) + ": found no team."); return true; }
        inventions_.clear();
        for (const Idea& i : ideas) inventions_.push_back(i.members);
        if (!hasAim()) saveInventions();
        // The best team of its kind is worth a look even when it doesn't get into the pool.
        else {
            std::filesystem::create_directories(o_.folder + "/ideas");
            for (size_t i = 0; i < std::min<size_t>(2, ideas.size()); i++)
                std::ofstream(o_.folder + "/ideas/" + aimId() + (original ? "_original_" : "_") + std::to_string(i + 1) + ".txt") << exportTeam(sim_.dex(), meta_, setsOf(ideas[i].members));
        }

        Entrant best;
        best.members = ideas[0].members;
        best.origin = hasAim() ? std::string(original ? "our own idea" : "our own team") + " for " + aimName() : "our own idea";
        const Team sets = setsOf(best.members);
        std::string names;
        for (const FullSet& set : sets) names += (names.empty() ? "" : ", ") + sim_.dex().species(sim_.dex().speciesIndex(set.species)).name;
        say((hasAim() ? std::string(original ? "Best original team" : "Best team") + " for " + aimName() + ": " : std::string("Best original team: ")) + names + ". It shares at most " + std::to_string(mostKnown(sets)) + " Pokemon with any team we know.");
        best.rival = sameStyle();
        best.mayJoin = findPlace(best);
        if (best.rival < 0) best.rival = weakest();
        return exam(best, round);
    }

    // The best original teams so far, also the ones that are not good enough for the pool yet.
    void saveInventions() const {
        const std::string folder = o_.folder + "/ideas";
        std::filesystem::create_directories(folder);
        for (size_t i = 0; i < inventions_.size(); i++) std::ofstream(folder + "/idea_" + std::to_string(i + 1) + ".txt") << exportTeam(sim_.dex(), meta_, setsOf(inventions_[i]));
    }

    // Steps 1 to 3 of a round. False when it was stopped halfway.
    bool tryChanges(int round) {
        std::vector<int> ideas;
        for (const PoolTeam& t : pool_) for (int c : membersOf(t.sets, "our pool")) ideas.push_back(c);
        for (const auto& [members, origin] : published_) ideas.insert(ideas.end(), members.begin(), members.end());

        // While there is room, every other round looks for one more team instead of better copies.
        const bool small = pool_.size() < kFewestTeams || (pool_.size() < static_cast<size_t>(o_.size) && round % 2 == 1);
        const double newTeams = small ? 1 : kNewTeams;
        std::vector<Entrant> entrants;
        std::set<std::vector<int>> tried;
        for (int attempt = 0; attempt < 20 * o_.changes && static_cast<int>(entrants.size()) < o_.changes; attempt++) {
            Entrant e;
            if (rng_.unit() < newTeams) {
                if (rng_.unit() < 0.5) {
                    const auto& [members, origin] = published_[static_cast<size_t>(rng_.below(static_cast<int>(published_.size())))];
                    e.members = members;
                    e.origin = origin;
                } else {
                    // One draft for each playstyle, and any of them may be the one.
                    const std::vector<BuiltTeam> built = builder_->build(Style::Strong, kPlaystyles, rng_.next());
                    if (built.empty()) continue;
                    e.members = built[static_cast<size_t>(rng_.below(static_cast<int>(built.size())))].members;
                    e.origin = "built";
                }
            } else {
                e.rival = rng_.below(static_cast<int>(pool_.size()));
                const PoolTeam& parent = pool_[static_cast<size_t>(e.rival)];
                const std::vector<int> before = membersOf(parent.sets, "our pool");
                e.members = changed(before, ideas);
                if (e.members == before) continue;
                e.onlyOneSet = speciesOf(sim_.dex(), setsOf(e.members)) == speciesOf(sim_.dex(), parent.sets);
                e.origin = "from " + parent.name + ": " + difference(parent.sets, setsOf(e.members));
            }
            const bool hasRoom = !small || hasOwnPlace(setsOf(e.members));
            if (hasRoom && meshes(e.members) && findPlace(e) && tried.insert(e.members).second) entrants.push_back(std::move(e));
        }

        // Practice. A team only has to beat its own rival, so what counts is the lead over that one.
        for (int games = o_.practiceGames; entrants.size() > 1; games *= 2) {
            std::vector<Team> teams;
            for (const Entrant& e : entrants) teams.push_back(setsOf(e.members));
            for (const PoolTeam& t : pool_) teams.push_back(t.sets);
            const std::vector<double> wins = play(teams, games, practiceField_);
            if (stopped()) return false;
            for (size_t i = 0; i < entrants.size(); i++) {
                entrants[i].wins += wins[i];
                entrants[i].rivalWins += wins[entrants.size() + static_cast<size_t>(entrants[i].rival)];
                entrants[i].games += games;
            }
            std::stable_sort(entrants.begin(), entrants.end(), [](const Entrant& a, const Entrant& b) { return a.lead() > b.lead(); });
            entrants.resize(entrants.size() / 2);
        }
        if (entrants.empty()) return true;

        return exam(entrants[0], round);
    }

    // Looks for other versions of the team that has the fewest: the same six Pokemon with one other
    // set. The bot switches between them, so that knowing the team does not tell an opponent the sets.
    bool addVersions(int round) {
        PoolTeam& team = *std::min_element(pool_.begin(), pool_.end(), [](const PoolTeam& a, const PoolTeam& b) { return a.variants.size() < b.variants.size(); });
        if (team.variants.size() >= kMostVariants) return o_.onlyVersions || tryChanges(round);
        const std::vector<int> members = membersOf(team.sets, "our pool");
        struct Version { Team sets; double wins = 0; };
        std::vector<Version> versions;
        std::set<std::string> known{packTeam(sim_.dex(), team.sets)};
        for (const Team& v : team.variants) known.insert(packTeam(sim_.dex(), v));
        for (int attempt = 0; attempt < 2000 && versions.size() < kVersionsTried; attempt++) {
            const std::vector<int> other = changed(members, {});
            const Team sets = setsOf(other);
            // The same formes too, because the opponent sees those before the battle.
            const bool same = std::equal(sets.begin(), sets.end(), team.sets.begin(), [](const FullSet& a, const FullSet& b) { return a.species == b.species; });
            if (same && meshes(other) && known.insert(packTeam(sim_.dex(), sets)).second) versions.push_back({sets});
        }
        const auto battles = [&](int games, const std::vector<const SampleTeam*>& field) {
            std::vector<Team> teams;
            for (const Version& v : versions) teams.push_back(v.sets);
            teams.push_back(team.sets);
            return play(teams, games, field);
        };
        for (int games = o_.practiceGames; versions.size() > kVersionsExamined; games *= 2) {
            const std::vector<double> wins = battles(games, practiceField_);
            if (stopped()) return false;
            for (size_t i = 0; i < versions.size(); i++) versions[i].wins += wins[i];
            std::stable_sort(versions.begin(), versions.end(), [](const Version& a, const Version& b) { return a.wins > b.wins; });
            versions.resize(std::max(kVersionsExamined, versions.size() / 2));
        }
        const std::vector<double> wins = battles(o_.examGames, examField_);
        if (stopped()) return false;
        team.games += o_.examGames;
        team.wins += wins.back();
        const double n = o_.examGames, theirs = wins.back() / n, luck = std::sqrt(2 * theirs * (1 - theirs) / n);
        for (size_t i = 0; i < versions.size(); i++) {
            const bool good = wins[i] / n > theirs - luck && team.variants.size() < kMostVariants;
            char text[320];
            std::snprintf(text, sizeof text, "Round %d: %s, %s. In the exam it won %.1f%%, the usual version %.1f%%. %s", round, team.name.c_str(), difference(team.sets, versions[i].sets).c_str(),
                          100 * wins[i] / n, 100 * theirs, good ? "The bot now sometimes plays it that way." : "Not good enough.");
            say(text);
            if (good) team.variants.push_back(versions[i].sets);
        }
        return true;
    }

    // Step 3. The rival takes part too, so that both meet the same opponents.
    bool exam(const Entrant& best, int round) {
        PoolTeam& rival = pool_[static_cast<size_t>(best.rival)];
        const Team sets = setsOf(best.members);
        const std::vector<double> wins = play({sets, rival.sets}, o_.examGames, examField_);
        if (stopped()) return false;
        rival.games += o_.examGames;
        rival.wins += wins[1];
        const double n = o_.examGames, ours = wins[0] / n, theirs = wins[1] / n;
        const double luck = std::sqrt((ours * (1 - ours) + theirs * (1 - theirs)) / n);
        const bool room = hasOwnPlace(sets) && ours > (pool_.size() < kFewestTeams ? pool_[0].strength() - kTooFarBehind : rival.practice());
        const bool better = ours - theirs > kProof * luck;
        char text[320];
        std::snprintf(text, sizeof text, "Round %d: %s. In the exam it won %.1f%%, %s won %.1f%%. ", round, best.origin.c_str(), 100 * ours, rival.name.c_str(), 100 * theirs);
        std::string verdict = "Not clearly better, so nothing changes.";
        if (!best.mayJoin) {
            verdict = "It is too much like several teams of the pool to join.";
        } else if (better || room) {
            PoolTeam t;
            t.name = newName(sets);
            t.origin = best.origin;
            t.sets = sets;
            t.games = o_.examGames;
            t.wins = wins[0];
            verdict = better ? "It takes that team's place." : "There was room, so it joins.";
            if (better) rival = std::move(t); else pool_.push_back(std::move(t));
        } else if (best.onlyOneSet && ours > theirs - luck && rival.variants.size() < kMostVariants) {
            rival.variants.push_back(sets);
            verdict = "About as strong, so the bot now sometimes plays it that way.";
        }
        say(text + verdict);
        return true;
    }

    // Step 4.
    void cleanUp() {
        std::stable_sort(pool_.begin(), pool_.end(), [](const PoolTeam& a, const PoolTeam& b) { return a.strength() > b.strength(); });
        while (pool_.size() > kFewestTeams && pool_.back().strength() < pool_.front().strength() - kTooFarBehind) {
            say("  Retired: " + describe(pool_.back()));
            pool_.pop_back();
        }
    }

    const Simulator& sim_;
    GrowOptions o_;
    Rng rng_;
    Meta meta_;
    std::vector<PoolTeam> pool_;
    std::vector<std::pair<std::vector<int>, std::string>> published_;     // members and origin
    std::unique_ptr<TeamBuilder> builder_;
    std::vector<const SampleTeam*> practiceField_, examField_;
    std::deque<SampleTeam> extra_;           // from the folder `against`; a deque never moves what is in it
    std::vector<std::vector<int>> inventions_;      // original teams, best first
    std::vector<int> helpers_;                      // sets that bring a team closer to --theme
    std::string field_;
};

}  // namespace

void growPool(const Simulator& sim, const GrowOptions& options) { Grower(sim, options).run(); }
std::vector<Fix> findFixes(const Simulator& sim, const GrowOptions& options, const Team& team, int slot) { return Grower(sim, options).fix(team, slot); }
StrongTeams findStrongest(const Simulator& sim, const GrowOptions& options, const std::vector<std::pair<std::string, Team>>& known) { return Grower(sim, options).strongest(known); }
