// The metagame tool: shows what people play and builds teams around it.
// Run without arguments for help.
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <stdexcept>
#include <string>

#include "framework_learner.h"
#include "replay_reader.h"
#include "style_stats.h"
#include "teambuilder.h"
#include "tera_types.h"

static const char* const kHelp = R"(usage: metatool <command> [options]

commands
  report     the most used Pokemon, what is rising and falling, and what beats them
  styles     which playstyles (sun, rain, stall, ...) people bring, and which of them win
  frameworks learn how a team's plan (Sticky Web, rain, stall, ...) changes what each Pokemon carries
  tera       count which Tera types people really use, to guess hidden ones better; needs --replays
  build      build teams and save them as files for oubot's --team option
  samples    save sample and tournament teams as files, to use as opponents

options (defaults in brackets)
  --format NAME     gen9ou or gen9championsou [gen9ou]
  --style NAME      strong or wacky [strong]
  --count N         teams to save [3]
  --drafts N        teams to draft before choosing the best ones [32]
  --practice N      practice battles per draft in the first round, 0 = skip [40]
  --out DIR         where to save teams [teams/generated]
  --top N           rows in the report [20], and for each framework [6]
  --replays DIR     styles, frameworks, tera: measure again from these battles, and save the result
                    [without it: show what was measured last time]
  --days N          styles: how many days of battles to count [60]
  --threads N       processor threads to use [4]
  --seed N          change this to get different teams [1]

The statistics are in data/meta. scripts/update_meta.js downloads new ones.
)";

static void report(const Meta& meta, int rows) {
    std::printf("Usage in %s, with the change since the month before and since three months before\n", meta.month().c_str());
    if (meta.tournamentSides()) std::printf("\"tourn.\" is the share of %d teams in the tournaments we follow\n", meta.tournamentSides());
    if (meta.recentSides()) std::printf("\"now\" is the share of %d teams that good ladder players used up to %s, the last week counting most\n", meta.recentSides(), meta.recentUntil().c_str());
    std::printf("\n");
    std::printf("  #  %-22s %6s %6s %7s %8s %8s   most often forced out or knocked out by\n", "Pokemon", "now", "month", "tourn.", "1 month", "3 months");
    int rank = 0;
    auto ranking = meta.ranking();
    std::stable_sort(ranking.begin(), ranking.end(), [](const auto& a, const auto& b) { return a.now > b.now; });
    for (const PokemonStats& p : ranking) {
        if (++rank > rows) break;
        std::vector<std::pair<double, std::string>> best;
        for (const auto& [id, c] : p.counters)
            if (const PokemonStats* other = meta.find(id); other && c.meetings >= 300) best.push_back({c.rate, other->name});
        std::sort(best.rbegin(), best.rend());
        std::string names, tournament = "-";
        if (meta.tournamentSides()) { char buffer[16]; std::snprintf(buffer, sizeof buffer, "%.1f%%", 100 * p.tournament); tournament = buffer; }
        for (size_t i = 0; i < best.size() && i < 3; i++) names += (i ? ", " : "") + best[i].second;
        std::printf("%3d  %-22s %5.1f%% %5.1f%% %7s %+7.1f%% %+7.1f%%   %s\n", rank, p.name.c_str(), 100 * p.now, 100 * p.usage, tournament.c_str(), 100 * meta.change(p.id, 1), 100 * meta.change(p.id, 3), names.c_str());
    }
    auto movers = meta.ranking();
    std::sort(movers.begin(), movers.end(), [&](const auto& a, const auto& b) { return meta.change(a.id, 1) > meta.change(b.id, 1); });
    auto line = [&](const char* title, auto begin, auto end) {
        std::printf("\n%s:", title);
        for (auto it = begin; it != end; ++it) std::printf("%s %s %+.1f%%", it == begin ? "" : ",", it->name.c_str(), 100 * meta.change(it->id, 1));
    };
    const auto few = std::min<std::ptrdiff_t>(6, static_cast<std::ptrdiff_t>(movers.size()));
    line("Rising", movers.begin(), movers.begin() + few);
    line("Falling", movers.rbegin(), movers.rbegin() + few);
    std::printf("\n");
    if (meta.tournamentSides()) {
        auto apart = meta.ranking();
        std::sort(apart.begin(), apart.end(), [](const auto& a, const auto& b) { return a.tournament - a.now > b.tournament - b.now; });
        std::printf("\nStrong players use more:");
        for (int i = 0; i < 6; i++) std::printf("%s %s %+.1f%%", i ? "," : "", apart[i].name.c_str(), 100 * (apart[i].tournament - apart[i].now));
        std::printf("\nStrong players use less:");
        for (int i = 0; i < 6; i++) { const auto& p = apart[apart.size() - 1 - i]; std::printf("%s %s %+.1f%%", i ? "," : "", p.name.c_str(), 100 * (p.tournament - p.now)); }
        std::printf("\n");
    }
    if (!meta.bannedSince().empty()) {
        std::printf("Banned since %s, so left out:", meta.month().c_str());
        for (const std::string& id : meta.bannedSince()) std::printf(" %s", id.c_str());
        std::printf("\n");
    }
}

// "+2.1" or "-0.4": wins per 100 battles above or below what the ratings predict
static std::string edgeText(double edge) {
    char text[16];
    std::snprintf(text, sizeof text, "%+.1f", 100 * edge);
    return text;
}

static void showStyles(const StyleStats& s) {
    if (!s.known()) { std::printf("No playstyles measured yet. Run: metatool styles --replays build/replays/<format>\n"); return; }
    std::printf("Playstyles in %d battles between people, %s to %s\n", s.battles, s.from.c_str(), s.to.c_str());
    std::printf("\"wins\" is wins per 100 battles above what the players' ratings predict; in brackets, how much luck alone moves it.\n\n");
    std::printf("%-15s %8s %8s %8s   %s\n", "", "everyone", "strong", "trend", "wins");
    std::vector<int> order;
    for (int i = 0; i < kPlaystyles; i++) order.push_back(i);
    std::sort(order.begin(), order.end(), [&](int a, int b) { return s.expected(a) > s.expected(b); });
    auto name = [](int i) { return playstyleName(static_cast<Playstyle>(i)); };
    for (int i : order)
        std::printf("%-15s %7.1f%% %7.1f%% %+7.1f%%   %s (%.1f)\n", name(i), 100 * s.ladder[i], 100 * s.strong[i], 100 * s.trend[i],
                    edgeText(s.wins[i].edge).c_str(), 100 * s.wins[i].luck());
    std::printf("\nMeetings that clearly favor one side:\n");
    for (int i : order) for (int k : order)
        if (const auto& r = s.against[i][k]; r.battles >= 50 && r.edge > 2 * r.luck())
            std::printf("  %s beats %s: %s in %.0f battles\n", name(i), name(k), edgeText(r.edge).c_str(), r.battles);
}

static void showScores(const GuessScores& without, const GuessScores& with) {
    std::printf("Chance given to what turned out to be true, without and with frameworks:\n");
    std::printf("%-14s %18s %18s %18s\n", "", "item", "each hidden move", "Tera type");
    for (size_t k = 0; k < kScoredTurns.size(); k++) {
        std::printf("%-14s", k ? ("turn " + std::to_string(kScoredTurns[k])).c_str() : "team preview");
        for (auto part : {&GuessScore::items, &GuessScore::moves, &GuessScore::tera}) {
            const auto &a = without[k].*part, &b = with[k].*part;
            std::printf("    %5.1f%% -> %4.1f%%", 100 * a.chance / std::max(1L, a.count), 100 * b.chance / std::max(1L, b.count));
        }
        std::printf("\n");
    }
}

// Learns from the older battles and checks on the newer ones, which it has never seen. The file is only
// replaced when frameworks make those guesses better. It then learns from all battles.
static void learnFrameworks(const Dex& dex, const std::string& replays, const std::string& file, int threads) {
    const SetPredictor sets(dex);
    const std::vector<std::string> lines = loadReplayLines(replays);
    if (lines.size() < 2000) { std::printf("Only %zu battles, too few to learn from. Keeping the old file.\n", lines.size()); return; }
    const size_t cut = lines.size() * 4 / 5;
    const std::vector<std::string> older(lines.begin(), lines.begin() + static_cast<long>(cut)), newer(lines.begin() + static_cast<long>(cut), lines.end());
    std::printf("Learning from %zu battles, checking on the %zu after them...\n", older.size(), newer.size());
    std::fflush(stdout);
    const Frameworks trial = FrameworkLearner::learn(dex, sets, shownTeams(dex, older, threads), threads);
    const GuessScores without = scoreGuesses(dex, sets, nullptr, newer, threads), with = scoreGuesses(dex, sets, &trial, newer, threads);
    showScores(without, with);
    double gain = 0;
    for (size_t k = 0; k < kScoredTurns.size(); k++)
        for (auto part : {&GuessScore::items, &GuessScore::moves, &GuessScore::tera})
            gain += (with[k].*part).logarithm - (without[k].*part).logarithm;
    if (gain <= 0) { std::printf("No better than without frameworks. Keeping the old file.\n"); return; }
    const Frameworks all = FrameworkLearner::learn(dex, sets, shownTeams(dex, lines, threads), threads);
    all.save(file);
    std::printf("Saved the habits of %d Pokemon in %s\n", all.species(), file.c_str());
}

// Counts which Tera types people use. Like the frameworks, the file is only replaced when the older battles
// help to predict the newer ones.
static void learnTeraTypes(const Dex& dex, const std::string& replays, const std::string& folder, int threads) {
    const std::vector<std::string> lines = loadReplayLines(replays);
    if (lines.size() < 2000) { std::printf("Only %zu battles, too few to learn from. Keeping the old file.\n", lines.size()); return; }
    const auto cut = lines.begin() + static_cast<long>(lines.size() * 4 / 5);
    const TeraCounts older = countTeraTypes(shownTeams(dex, {lines.begin(), cut}, threads)), newer = countTeraTypes(shownTeams(dex, {cut, lines.end()}, threads));
    const TeraScore without = scoreTeraTypes(folder, {}, newer), with = scoreTeraTypes(folder, older, newer);
    std::printf("Tera type guessed right in the newest %d cases: %.1f%% with the statistics alone, %.1f%% with battles too (surprise %.3f and %.3f)\n",
                with.count, 100 * without.right, 100 * with.right, without.surprise, with.surprise);
    if (with.surprise >= without.surprise) { std::printf("No better than the statistics alone. Keeping the old file.\n"); return; }
    const TeraCounts all = countTeraTypes(shownTeams(dex, lines, threads));
    saveTeraCounts(all, folder + "/tera.txt");
    std::printf("Saved the Tera types of %zu Pokemon in %s/tera.txt\n", all.size(), folder.c_str());
}

static void showFrameworks(const Dex& dex, const Meta& meta, const std::string& file, int rows) {
    if (!std::filesystem::exists(file)) { std::printf("Nothing learned yet. Run: metatool frameworks --replays build/replays/<format>\n"); return; }
    const SetPredictor sets(dex);
    const Frameworks frameworks(dex, sets, file);
    std::map<std::string, double> usage;
    for (const PokemonStats& p : meta.ranking()) usage[p.id] = p.usage;
    std::printf("What changes most when a team follows a framework: how often on other teams -> on these\n");
    for (int f = 0; f < kFrameworks; f++) {
        std::printf("\n%s\n", frameworkName(f));
        const auto changes = frameworks.changes(f, usage);
        for (size_t i = 0; i < changes.size() && i < static_cast<size_t>(rows); i++) {
            const auto& c = changes[i];
            std::printf("  %-20s %-24s %3.0f%% -> %3.0f%%\n", dex.species(dex.speciesIndex(c.species)).name.c_str(), c.choice.c_str(), 100 * c.without, 100 * c.with);
        }
    }
}

static void describe(const Dex& dex, const Meta& meta, const TeamBuilder& builder, const BuiltTeam& team) {
    for (int c : team.members) {
        const Candidate& candidate = meta.candidates()[c];
        const std::string& name = dex.species(dex.speciesIndex(candidate.usageId)).name;
        std::printf("  %-20s %-36s %5.1f%% usage%s\n", name.c_str(), candidate.label.c_str(),
                    100 * meta.usage(candidate.usageId), builder.offMeta(c) ? "  (unexpected)" : "");
    }
    std::vector<std::pair<double, std::string>> hardest;
    for (size_t t = 0; t < builder.threats().size(); t++) hardest.push_back({builder.answer(team.members, static_cast<int>(t)), builder.threats()[t].stats->name});
    std::sort(hardest.begin(), hardest.end());
    std::printf("  answers the metagame: %.2f   hardest to face:", team.score.coverage);
    for (size_t i = 0; i < hardest.size() && i < 3; i++) std::printf("%s %s", i ? "," : "", hardest[i].second.c_str());
    std::printf("\n");
    for (const std::string& p : team.score.problems) std::printf("  note: %s\n", p.c_str());
    std::printf("  playstyle: %s\n", playstyleName(builder.playstyle(team)));
    if (!team.practiceGames) return;
    std::printf("  practice battles: %.1f of %d won\n", team.practiceWins, team.practiceGames);
    for (int s = 0; s < kPlaystyles; s++)
        if (const Tally& t = team.against[s]; t.games) std::printf("    against %-14s %5.1f of %d\n", playstyleName(static_cast<Playstyle>(s)), t.wins, t.games);
}

int main(int argc, char** argv) try {
    if (argc < 2) { std::fputs(kHelp, stdout); return 0; }
    const std::string command = argv[1];
    std::map<std::string, std::string> options;
    for (int i = 2; i < argc; i += 2) {
        const std::string key = argv[i];
        if (key.rfind("--", 0) != 0 || i + 1 >= argc) throw std::runtime_error("option not understood: " + key);
        options[key.substr(2)] = argv[i + 1];
    }
    auto text = [&](const char* key, const char* fallback) { return options.count(key) ? options[key] : std::string(fallback); };
    auto number = [&](const char* key, int fallback) { return options.count(key) ? std::stoi(options[key]) : fallback; };

    const std::string format = text("format", "gen9ou");
    if (format != "gen9ou" && format != "gen9championsou") throw std::runtime_error("unknown format: " + format);
    const rules::Rules& ruleset = format == "gen9ou" ? rules::kGen9OU : rules::kChampionsOU;
    const Dex dex("data/" + std::string(ruleset.mod), ruleset);
    const Meta meta(dex, "data/meta/" + format);
    if (command == "report") { report(meta, number("top", 20)); return 0; }
    if (command == "styles") {
        const std::string file = "data/meta/" + format + "/playstyles.json";
        if (options.count("replays")) {
            const StyleStats fresh = measureStyles(dex, SetPredictor(dex), loadReplayLines(options["replays"]), number("days", 60));
            if (fresh.battles >= 1000) saveStyles(fresh, file);
            else std::printf("Only %d battles, too few to judge. Keeping the old numbers.\n\n", fresh.battles);
        }
        showStyles(loadStyles(file));
        return 0;
    }
    if (command == "frameworks") {
        const std::string file = "data/meta/" + format + "/frameworks.txt";
        if (options.count("replays")) learnFrameworks(dex, options["replays"], file, number("threads", 4));
        showFrameworks(dex, meta, file, number("top", 6));
        return 0;
    }
    if (command == "tera") {
        if (!options.count("replays")) throw std::runtime_error("say where the battles are: metatool tera --replays build/replays/" + format);
        learnTeraTypes(dex, options["replays"], "data/meta/" + format, number("threads", 4));
        return 0;
    }
    if (command == "samples") {
        const std::string dir = text("out", "teams/samples");
        std::filesystem::create_directories(dir);
        int index = 0;
        std::vector<SampleTeam> all = meta.sampleTeams();
        all.insert(all.end(), meta.tournamentTeams().begin(), meta.tournamentTeams().end());
        for (const SampleTeam& t : all) {
            index++;
            const std::string path = dir + "/" + format + (index < 10 ? "_0" : "_") + std::to_string(index) + ".txt";
            std::ofstream(path) << exportTeam(dex, meta, t.pokemon);
            std::printf("%s  %s, by %s%s\n", path.c_str(), t.name.c_str(), t.author.c_str(), t.exact ? "" : " (partly guessed)");
        }
        return 0;
    }
    if (command != "build") throw std::runtime_error("unknown command: " + command);

    const std::string styleName = text("style", "strong");
    if (styleName != "strong" && styleName != "wacky") throw std::runtime_error("--style must be strong or wacky");
    const Style style = styleName == "strong" ? Style::Strong : Style::Wacky;
    const int count = number("count", 3), seed = number("seed", 1);

    const Simulator sim(dex);
    std::printf("Duelling %zu sets against the most used Pokemon of %s...\n", meta.candidates().size(), meta.month().c_str());
    std::fflush(stdout);
    const TeamBuilder builder(sim, meta, number("threads", 4));
    const std::vector<BuiltTeam> teams = builder.buildBest(style, count, number("drafts", 32), number("practice", 40), static_cast<uint64_t>(seed), [](int round, int left, int games) {
        std::printf("Round %d: %d teams, %d practice battles each\n", round, left, games);
        std::fflush(stdout);
    });

    const std::string dir = text("out", "teams/generated");
    std::filesystem::create_directories(dir);
    for (int i = 0; i < count && i < static_cast<int>(teams.size()); i++) {
        const std::string star = meta.candidates()[teams[i].members[0]].set.species;
        const std::string path = dir + "/" + (format == "gen9ou" ? "" : "champions_") + styleName + "_" + star + ".txt";
        std::ofstream(path) << exportTeam(dex, meta, builder.sets(teams[i]));
        std::printf("\n%s\n", path.c_str());
        describe(dex, meta, builder, teams[i]);
    }
    return 0;
} catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 1;
}
