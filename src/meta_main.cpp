// The metagame tool: shows what people play and builds teams around it.
// Run without arguments for help.
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <stdexcept>
#include <string>

#include "teambuilder.h"

static const char* const kHelp = R"(usage: metatool <command> [options]

commands
  report     the most used Pokemon, what is rising and falling, and what beats them
  build      build teams and save them as files for oubot's --team option
  samples    save sample and tournament teams as files, to use as opponents

options (defaults in brackets)
  --format NAME     gen9ou or gen9championsou [gen9ou]
  --style NAME      strong or wacky [strong]
  --count N         teams to save [3]
  --drafts N        teams to draft before choosing the best ones [32]
  --practice N      practice battles per draft in the first round, 0 = skip [40]
  --out DIR         where to save teams [teams/generated]
  --top N           rows in the report [20]
  --threads N       processor threads to use [4]
  --seed N          change this to get different teams [1]

The statistics are in data/meta. scripts/update_meta.js downloads new ones.
)";

static void report(const Meta& meta, int rows) {
    std::printf("Usage in %s, with the change since the month before and since three months before\n", meta.month().c_str());
    if (meta.tournamentSides()) std::printf("\"tourn.\" is the share of %d teams in the tournaments we follow\n", meta.tournamentSides());
    std::printf("\n");
    std::printf("  #  %-22s %6s %7s %8s %8s   most often forced out or knocked out by\n", "Pokemon", "ladder", "tourn.", "1 month", "3 months");
    int rank = 0;
    for (const PokemonStats& p : meta.ranking()) {
        if (++rank > rows) break;
        std::vector<std::pair<double, std::string>> best;
        for (const auto& [id, c] : p.counters)
            if (const PokemonStats* other = meta.find(id); other && c.meetings >= 300) best.push_back({c.rate, other->name});
        std::sort(best.rbegin(), best.rend());
        std::string names, tournament = "-";
        if (meta.tournamentSides()) { char buffer[16]; std::snprintf(buffer, sizeof buffer, "%.1f%%", 100 * p.tournament); tournament = buffer; }
        for (size_t i = 0; i < best.size() && i < 3; i++) names += (i ? ", " : "") + best[i].second;
        std::printf("%3d  %-22s %5.1f%% %6s %+7.1f%% %+7.1f%%   %s\n", rank, p.name.c_str(), 100 * p.usage, tournament.c_str(), 100 * meta.change(p.id, 1), 100 * meta.change(p.id, 3), names.c_str());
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
        std::sort(apart.begin(), apart.end(), [](const auto& a, const auto& b) { return a.tournament - a.usage > b.tournament - b.usage; });
        std::printf("\nStrong players use more:");
        for (int i = 0; i < 6; i++) std::printf("%s %s %+.1f%%", i ? "," : "", apart[i].name.c_str(), 100 * (apart[i].tournament - apart[i].usage));
        std::printf("\nStrong players use less:");
        for (int i = 0; i < 6; i++) { const auto& p = apart[apart.size() - 1 - i]; std::printf("%s %s %+.1f%%", i ? "," : "", p.name.c_str(), 100 * (p.tournament - p.usage)); }
        std::printf("\n");
    }
    if (!meta.bannedSince().empty()) {
        std::printf("Banned since %s, so left out:", meta.month().c_str());
        for (const std::string& id : meta.bannedSince()) std::printf(" %s", id.c_str());
        std::printf("\n");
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
    if (team.practiceGames) std::printf("  practice battles: %.1f of %d won\n", team.practiceWins, team.practiceGames);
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
