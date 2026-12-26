// Trains and tests the small neural networks. See docs/network.md.
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <thread>

#include "battle_view.h"
#include "mastery.h"
#include "meta.h"
#include "move_network.h"
#include "network_trainer.h"
#include "settings.h"

static const char* const kHelp = R"(usage: nettool <command> [options]

commands
  practice   play practice battles with hidden sets; saves OUT.positions and OUT.choices
  learn      make a network from the files in --from and save it in --out
  moves      make a move network from the files in --from and save it in --out
  rounds     all of the above, again and again: each round plays with the networks of the one before
  duel       --network and --moves against --vs-network and --vs-moves in the simulator, with hidden sets

options (defaults in brackets)
  --games N         battles to play; for rounds, in each round [3000]
  --rounds N        rounds: how many [4]
  --thinking N      practice: search steps per choice [800]
  --study N         practice: search steps for every third choice, which is kept to learn from [5000]
  --surprise N      practice: percent of moves picked at random [10]
  --ms N            duel: thinking time per choice [20]
  --network WHAT    "off", "on" (the one that came with the code) or a file [off]
  --moves WHAT      "human", "on" or a file [human]
  --vs-network, --vs-moves   the same for the opponent in a duel [off, human]
  --weights WHAT    the formula, as in oubot [learned]
  --from A,B,...    learn: .positions files; moves: .choices files
  --stall A,B,...   learn: more .positions files, in which side 0 plays a stall team (docs/stall.md)
  --passes N        times to go through everything [12]
  --result N        learn: how much the winner counts next to the search, percent [30]
  --step N          step size in 1/100000 [200]
  --out FILE        where to save; for rounds, a folder
  --threads N       [all]
  --seed N          [1]
  --format NAME     [gen9ou]
)";

namespace {

struct Tool {
    std::map<std::string, std::string> values;
    std::string format;
    const Dex& dex;
    const Simulator& sim;
    const Weights weights;
    std::shared_ptr<const Weights> late;
    int threads;
    uint64_t seed;

    std::string get(const char* key, const std::string& fallback) const { const auto it = values.find(key); return it == values.end() ? fallback : it->second; }
    int number(const char* key, int fallback) const { return values.count(key) ? std::stoi(values.at(key)) : fallback; }

    void learn(const std::vector<std::string>& ordinary, const std::vector<std::string>& stall, const std::string& out) const {
        std::vector<Example> examples;
        for (const std::string& path : stall) loadExamples(path, examples);
        const size_t stallCount = examples.size();
        for (const std::string& path : ordinary) loadExamples(path, examples);
        std::shared_ptr<const TeamJudge> judge;
        if (stallCount) judge = loadMastery("data/mastery/" + format + "/styles/stall.txt").judge(dex, weights);
        Network net;
        net.setFormula(weights, late.get());
        net.knowsLocks = true;
        LearnOptions options;
        options.passes = number("passes", options.passes);
        options.trustResult = number("result", 30) / 100.0;
        options.step = number("step", 200) / 100000.0;
        options.threads = threads;
        options.seed = seed;
        options.teamOf = [&](const Example& e) { return static_cast<size_t>(&e - examples.data()) < stallCount ? judge.get() : nullptr; };
        std::printf("%zu positions, %zu numbers to learn\n", examples.size(), Network::kNumbers);
        learnNetwork(dex, examples, net, options, [](int pass, const Mistakes& m) {
            std::printf("pass %d: error %.4f, the formula has %.4f, %.4f is the least possible\n", pass, m.network, m.formula, m.least);
            std::fflush(stdout);
        });
        net.save(out, "made by nettool learn");
    }

    void learnChoices(const std::vector<std::string>& files, const std::string& out) const {
        std::vector<MoveLesson> lessons;
        for (const std::string& path : files) loadMoveLessons(path, lessons);
        std::printf("%zu choices, %zu numbers to learn\n", lessons.size(), MoveNetwork::kNumbers);
        MoveNetwork net;
        learnMoves(lessons, net, number("passes", 12), number("step", 200) / 100000.0, threads, seed, [](int pass, const MoveMistakes& m) {
            std::printf("pass %d: error %.4f, the human guide has %.4f, %.4f is the least possible\n", pass, m.network, m.human, m.least);
            std::fflush(stdout);
        });
        net.save(out, "made by nettool moves");
    }

    // Battles between random teams from the metagame. out: where to save what they teach; empty = a duel,
    // in which every pair of teams is played twice with swapped sides.
    void play(const std::array<SearchOptions, 2>& players, const HumanModel& people, int games, uint64_t firstSeed, const std::string& out) const {
        const Meta meta(dex, "data/meta/" + format);
        const SetPredictor sets(dex);
        std::vector<Team> teams;
        for (const auto* list : {&meta.sampleTeams(), &meta.tournamentTeams()})
            for (const SampleTeam& team : *list) if (team.pokemon.size() == 6) teams.push_back(team.pokemon);
        if (teams.empty()) throw std::runtime_error("no teams for " + format);
        const bool practice = !out.empty();
        NetworkPractice settings;
        settings.surprise = number("surprise", 10) / 100.0;
        settings.studySteps = number("study", settings.studySteps);

        std::atomic<int> next{0};
        std::mutex mutex;
        Harvest harvest;
        int played = 0, wins = 0, losses = 0, ties = 0;
        auto save = [&] { saveExamples(out + ".positions", harvest.positions); saveMoveLessons(out + ".choices", harvest.choices); };
        auto worker = [&] {
            for (int game; (game = next++) < games;) {
                const uint64_t number = static_cast<uint64_t>(game);
                Rng rng(firstSeed * 1000003 + (practice ? number : number / 2));
                const Team &a = teams[static_cast<size_t>(rng.below(static_cast<int>(teams.size())))], &b = teams[static_cast<size_t>(rng.below(static_cast<int>(teams.size())))];
                const bool swapped = !practice && game % 2;
                Harvest mine;
                double result = hiddenBattle(sim, sets, people, a, b, swapped ? std::array{players[1], players[0]} : players, settings,
                                             static_cast<uint32_t>(firstSeed * 1000000 + number), firstSeed * 7777777 + number, practice ? &mine : nullptr);
                if (swapped) result = 1 - result;
                std::lock_guard<std::mutex> lock(mutex);
                harvest.positions.insert(harvest.positions.end(), mine.positions.begin(), mine.positions.end());
                harvest.choices.insert(harvest.choices.end(), mine.choices.begin(), mine.choices.end());
                (result == 1 ? wins : result == 0 ? losses : ties)++;
                // Now and then to the disk, so that stopping early loses little.
                if (++played % 500 == 0) {
                    if (practice) save();
                    std::printf("%d battles\n", played);
                    std::fflush(stdout);
                }
            }
        };
        std::vector<std::thread> pool;
        for (int i = 1; i < threads; i++) pool.emplace_back(worker);
        worker();
        for (std::thread& t : pool) t.join();
        if (practice) {
            save();
            std::printf("%d battles, %zu positions, %zu choices\n", games, harvest.positions.size(), harvest.choices.size());
        } else {
            const double rate = (wins + 0.5 * ties) / games;
            std::printf("won %d, lost %d, tied %d: %.1f%% (give or take %.1f)\n", wins, losses, ties, 100 * rate, 196 * std::sqrt(rate * (1 - rate) / games));
        }
    }

    // How a player thinks, with the same settings as in real battles. `people` must live as long as this.
    SearchOptions player(const HumanModel& people, const std::string& network, const std::string& moves, bool practice) const {
        SearchOptions o;
        o.threads = 1;
        o.scout = kScoutTeams;
        o.exploration = kExplorePercent / 100.0;
        o.guideWeight = kGuidePercent / 100.0;
        o.weights = weights;
        o.lateWeights = late;
        o.judgeFor = judgeWith(dex, chooseNetwork(network, format));
        chooseGuide(o, sim, people, moves);
        o.iterations = number("thinking", 800);
        if (practice && !o.judgeFor) {      // to begin with: a network without any corrections, so that practice can look over its shoulder
            auto blank = std::make_shared<Network>();
            blank->setFormula(weights, late.get());
            o.judgeFor = judgeWith(dex, blank);
        }
        return o;
    }
};

}  // namespace

int main(int argc, char** argv) try {
    if (argc < 2) { std::fputs(kHelp, stdout); return 0; }
    const std::string command = argv[1];
    std::map<std::string, std::string> values;
    for (int i = 2; i < argc; i += 2) {
        const std::string key = argv[i];
        if (key.rfind("--", 0) != 0 || i + 1 >= argc) { std::fprintf(stderr, "option not understood: %s\n", key.c_str()); return 2; }
        values[key.substr(2)] = argv[i + 1];
    }
    const std::string format = values.count("format") ? values["format"] : "gen9ou";
    const auto ruleset = rules::find_rules(format);
    if (!ruleset) { std::fputs("unknown format\n", stderr); return 2; }
    const Dex dex("data/" + std::string(ruleset->mod), *ruleset);
    const Simulator sim(dex);
    Tool tool{values, format, dex, sim, chooseWeights(values.count("weights") ? values["weights"] : "learned", format), loadLateWeights(format), 0, 0};
    tool.threads = std::max(1, tool.number("threads", static_cast<int>(std::thread::hardware_concurrency())));
    tool.seed = static_cast<uint64_t>(tool.number("seed", 1));
    auto files = [&](const char* key) { std::vector<std::string> all; for (const std::string& path : splitString(tool.get(key, ""), ',')) if (!path.empty()) all.push_back(path); return all; };

    if (command == "learn") { tool.learn(files("from"), files("stall"), tool.get("out", "network.txt")); return 0; }
    if (command == "moves") { tool.learnChoices(files("from"), tool.get("out", "moves.txt")); return 0; }
    if (command != "practice" && command != "duel" && command != "rounds") { std::fputs(kHelp, stdout); return 2; }

    HumanModel people;
    people.load(dex, "data/human/" + format + "/human_model.txt");
    const int games = tool.number("games", 3000);
    if (command == "duel") {
        std::array<SearchOptions, 2> players{tool.player(people, tool.get("network", "off"), tool.get("moves", "human"), false), tool.player(people, tool.get("vs-network", "off"), tool.get("vs-moves", "human"), false)};
        for (SearchOptions& o : players) { o.iterations = 0; o.milliseconds = tool.number("ms", 20); }
        tool.play(players, people, games, tool.seed, "");
        return 0;
    }
    if (command == "practice") {
        const SearchOptions both = tool.player(people, tool.get("network", "off"), tool.get("moves", "human"), true);
        tool.play({both, both}, people, games, tool.seed, tool.get("out", "practice"));
        return 0;
    }
    // rounds
    const std::string folder = tool.get("out", "rounds");
    std::filesystem::create_directories(folder);
    std::string network = tool.get("network", "off"), moves = tool.get("moves", "human");
    std::vector<std::string> positions, choices;
    for (int round = 1; round <= tool.number("rounds", 4); round++) {
        const std::string name = folder + "/" + std::to_string(round);
        std::printf("round %d\n", round);
        const SearchOptions both = tool.player(people, network, moves, true);
        tool.play({both, both}, people, games, tool.seed + static_cast<uint64_t>(round), name);
        positions.push_back(name + ".positions");
        choices.push_back(name + ".choices");
        // Older rounds were played by weaker networks, and the memory is needed.
        if (positions.size() > 3) { positions.erase(positions.begin()); choices.erase(choices.begin()); }
        network = name + "-network.txt";
        moves = name + "-moves.txt";
        tool.learn(positions, {}, network);
        tool.learnChoices(choices, moves);
    }
    return 0;
} catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 1;
}
