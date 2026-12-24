// Trains and tests the small neural network. See docs/network.md.
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <mutex>
#include <thread>

#include "battle_view.h"
#include "meta.h"
#include "move_network.h"
#include "network_trainer.h"

static const char* const kHelp = R"(usage: nettool <command> [options]

commands
  practice   play practice battles and save the positions in --out
  learn      make a network from the positions in --from and save it in --out
  moves      think long about the positions in --from and learn from that which choices to
             try first; saves a move network in --out
  duel       --network against --vs-network in the simulator, same teams for both

options (defaults in brackets)
  --games N         battles to play [2000]
  --thinking N      search steps per choice [1000]
  --ms N            duel: thinking time per choice instead of steps
  --network WHAT    "off", "on" (the one that came with the code) or a file [off]
  --vs-network WHAT the same for the opponent [off]
  --weights WHAT    the formula, as in oubot [learned]
  --explore N, --vs-explore N   duel: search exploration constant x100 [30]
  --surprise N      practice: percent of moves picked at random [12]
  --from A,B,...    learn: files with positions
  --positions N     moves: how many positions to think about, picked at random [200000]
  --answers FILE    moves: keep what the searches answered there, or use it if it exists
  --passes N        learn: times to go through all positions [12]
  --result N        learn: how much the winner counts next to the search, percent [30]
  --step N          learn: step size in 1/100000 [200]
  --out FILE        where to save
  --threads N       [all]
  --seed N          [1]
  --format NAME     [gen9ou]
)";

int main(int argc, char** argv) try {
    if (argc < 2) { std::fputs(kHelp, stdout); return 0; }
    const std::string command = argv[1];
    std::map<std::string, std::string> values;
    for (int i = 2; i < argc; i += 2) {
        const std::string key = argv[i];
        if (key.rfind("--", 0) != 0 || i + 1 >= argc) { std::fprintf(stderr, "option not understood: %s\n", key.c_str()); return 2; }
        values[key.substr(2)] = argv[i + 1];
    }
    auto get = [&](const char* key, const std::string& fallback) { return values.count(key) ? values[key] : fallback; };
    auto number = [&](const char* key, int fallback) { return values.count(key) ? std::stoi(values[key]) : fallback; };

    const std::string format = get("format", "gen9ou");
    const auto ruleset = rules::find_rules(format);
    if (!ruleset) { std::fputs("unknown format\n", stderr); return 2; }
    const Dex dex("data/" + std::string(ruleset->mod), *ruleset);
    const Simulator sim(dex);
    const int threads = std::max(1, number("threads", static_cast<int>(std::thread::hardware_concurrency())));
    const uint64_t seed = static_cast<uint64_t>(number("seed", 1));
    const Weights weights = chooseWeights(get("weights", "learned"), format);

    if (command == "learn") {
        std::vector<Example> examples;
        for (const std::string& path : splitString(get("from", ""), ',')) loadExamples(path, examples);
        Network net;
        if (get("network", "off") != "off") net = *chooseNetwork(get("network", ""), format);
        else for (size_t i = 0; i < kWeights; i++) net.formula.points[i] = i < kFirstFact + kFormulaFacts ? weights.points[i] : 0;
        net.knowsLocks = true;
        LearnOptions options;
        options.passes = number("passes", options.passes);
        options.trustResult = number("result", 30) / 100.0;
        options.step = number("step", 200) / 100000.0;
        options.threads = threads;
        options.seed = seed;
        std::printf("%zu positions, %zu numbers to learn\n", examples.size(), Network::kNumbers);
        learnNetwork(dex, examples, net, options, [](int pass, const Mistakes& m) {
            std::printf("pass %d: error %.4f, the formula has %.4f, %.4f is the least possible\n", pass, m.network, m.formula, m.least);
            std::fflush(stdout);
        });
        net.save(get("out", "network.txt"), "made by nettool learn");
        return 0;
    }
    if (command == "moves") {
        std::vector<Example> examples;
        for (const std::string& path : splitString(get("from", ""), ',')) loadExamples(path, examples);
        Rng rng(seed);
        for (size_t i = examples.size(); i > 1; i--) std::swap(examples[i - 1], examples[rng.next() % i]);
        examples.resize(std::min(examples.size(), static_cast<size_t>(number("positions", 200000))));
        examples.shrink_to_fit();
        HumanModel people;
        people.load(dex, "data/human/" + format + "/human_model.txt");
        SearchOptions search;
        search.threads = search.worldsPerThread = 1;
        search.iterations = number("thinking", 3000);
        search.exploration = number("explore", 10) / 100.0;
        search.weights = weights;
        search.judgeFor = judgeWith(dex, chooseNetwork(get("network", "off"), format));
        search.askTheirs = true;           // one search answers for both sides
        std::vector<MoveLesson> lessons;
        std::mutex mutex;
        std::atomic<size_t> next{0};
        auto think = [&] {
            for (size_t i; (i = next++) < examples.size();) {
                const State& s = examples[i].state;
                SearchOptions o = search;
                o.seed = seed + i;
                const SearchResult r = ::search(sim, [&](Rng&) { return s; }, o);
                for (int side = 0; side < 2; side++) {
                    const ChoiceList choices = sim.legalChoices(s, side);
                    if (choices.count < 2) continue;
                    MoveLesson lesson{MoveNetwork::ask(sim, people, s, side, choices), {}, examples[i].battle % 10 == 9};
                    for (const ActionResult& a : side ? r.theirs.at(0).actions : r.actions)
                        for (int c = 0; c < choices.count; c++) if (choices.list[static_cast<size_t>(c)] == a.choice) lesson.share[static_cast<size_t>(c)] = static_cast<float>(a.share);
                    std::lock_guard<std::mutex> lock(mutex);
                    lessons.push_back(lesson);
                }
            }
        };
        // The thinking takes most of the time, so the answers can be kept for another try at learning.
        const std::string kept = get("answers", "");
        if (std::ifstream in(kept, std::ios::binary); in) {
            for (MoveLesson lesson; in.read(reinterpret_cast<char*>(&lesson), sizeof lesson);) lessons.push_back(lesson);
        } else {
            std::vector<std::thread> thinkers;
            for (int i = 1; i < threads; i++) thinkers.emplace_back(think);
            think();
            for (std::thread& t : thinkers) t.join();
            if (!kept.empty()) std::ofstream(kept, std::ios::binary).write(reinterpret_cast<const char*>(lessons.data()), static_cast<std::streamsize>(lessons.size() * sizeof(MoveLesson)));
        }
        std::printf("%zu positions, %zu answers, %zu numbers to learn\n", examples.size(), lessons.size(), MoveNetwork::kNumbers);
        MoveNetwork net;
        learnMoves(lessons, net, number("passes", 12), number("step", 200) / 100000.0, threads, seed, [](int pass, const MoveMistakes& m) {
            std::printf("pass %d: error %.4f, the human guide has %.4f, %.4f is the least possible\n", pass, m.network, m.human, m.least);
            std::fflush(stdout);
        });
        net.save(get("out", "moves.txt"), "made by nettool moves");
        return 0;
    }
    if (command != "practice" && command != "duel") { std::fputs(kHelp, stdout); return 2; }

    const Meta meta(dex, "data/meta/" + format);
    std::vector<Team> teams;
    for (const auto* list : {&meta.sampleTeams(), &meta.tournamentTeams()})
        for (const SampleTeam& team : *list) if (team.pokemon.size() == 6) teams.push_back(team.pokemon);
    if (teams.empty()) throw std::runtime_error("no teams for " + format);
    const bool practice = command == "practice";
    Player us{weights, chooseNetwork(get("network", "off"), format), number("thinking", 1000), number("explore", 30) / 100.0, practice ? 0 : number("ms", 0)}, them = us;
    if (!practice) {
        them.network = chooseNetwork(get("vs-network", "off"), format);
        them.exploration = number("vs-explore", 30) / 100.0;
        if (values.count("vs-weights")) them.weights = chooseWeights(get("vs-weights", ""), format);
    }

    const int games = number("games", 2000);
    std::atomic<int> next{0};
    std::mutex mutex;
    std::vector<Example> examples;
    int played = 0, wins = 0, losses = 0, ties = 0;
    auto worker = [&] {
        for (int game; (game = next++) < games;) {
            // Games come in pairs with the same teams and swapped sides, so neither gets the better team.
            Rng rng(seed * 1000003 + static_cast<uint64_t>(practice ? game : game / 2));
            const Team &a = teams[static_cast<size_t>(rng.below(static_cast<int>(teams.size())))], &b = teams[static_cast<size_t>(rng.below(static_cast<int>(teams.size())))];
            const bool swapped = !practice && game % 2;
            std::vector<Example> mine;
            double result = duelBattle(sim, a, b, swapped ? them : us, swapped ? us : them, practice ? number("surprise", 12) / 100.0 : 0,
                                           static_cast<uint32_t>(seed * 1000000 + static_cast<uint64_t>(game)), seed * 7777777 + static_cast<uint64_t>(game), practice ? &mine : nullptr);
            if (swapped) result = 1 - result;
            std::lock_guard<std::mutex> lock(mutex);
            examples.insert(examples.end(), mine.begin(), mine.end());
            // Now and then to the disk, so that stopping early loses little.
            if (practice && ++played % 200 == 0) saveExamples(get("out", "positions.bin"), examples);
            (result == 1 ? wins : result == 0 ? losses : ties)++;
        }
    };
    std::vector<std::thread> pool;
    for (int i = 1; i < threads; i++) pool.emplace_back(worker);
    worker();
    for (std::thread& t : pool) t.join();
    if (practice) {
        saveExamples(get("out", "positions.bin"), examples);
        std::printf("%d battles, %zu positions\n", games, examples.size());
    } else {
        const double rate = (wins + 0.5 * ties) / games;
        std::printf("won %d, lost %d, tied %d: %.1f%% (give or take %.1f)\n", wins, losses, ties, 100 * rate, 196 * std::sqrt(rate * (1 - rate) / games));
    }
    return 0;
} catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 1;
}
