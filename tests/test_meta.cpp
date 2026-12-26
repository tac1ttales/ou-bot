// Checks the metagame data and the rules that every generated team must follow.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>

#include "teambuilder.h"
#include "teams.h"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAILED line %d: %s\n", __LINE__, #cond); failures++; } } while (0)

// Smogon's sample teams whose names say what they are, and a few invented cases.
static void checkPlaystyles(const std::string& root) {
    const Dex dex(root + "/data/gen9");
    const Meta meta(dex, root + "/data/meta/gen9ou");
    const SetPredictor sets(dex);
    const StyleReader reader(dex, sets);
    const std::vector<std::vector<std::string>> teams = {
        {"pelipper", "barraskewda", "archaludon", "ogerponwellspring", "greattusk", "kingambit"},
        {"ninetales", "walkingwake", "greattusk", "hatterene", "ragingbolt", "cinderace"},
        {"tyranitar", "excadrill", "gholdengo", "moltres", "zamazenta", "hydrapple"},
        {"ninetalesalola", "darkrai", "kyurem", "gholdengo", "greattusk", "dragonite"},
        {"blissey", "dondozo", "toxapex", "corviknight", "gliscor", "clodsire"},
        {"deoxysspeed", "enamorus", "darkrai", "irontreads", "ragingbolt", "ironvaliant"},
    };
    const Playstyle expected[] = {Playstyle::Rain, Playstyle::Sun, Playstyle::Sand, Playstyle::Snow, Playstyle::Stall, Playstyle::HyperOffense};
    for (size_t i = 0; i < teams.size(); i++) {
        const StyleShares shares = reader.read(teams[i]);
        double total = 0;
        for (double share : shares) { CHECK(share >= -1e-9 && share <= 1 + 1e-9); total += share; }
        CHECK(std::abs(total - 1) < 1e-9);
        CHECK(mostLikely(shares) == expected[i]);
    }
    // Tyranitar alone does not make a sand team, and a revealed ability counts.
    CHECK(reader.read(std::vector<std::string>{"tyranitar", "kingambit", "dragapult", "gholdengo", "kyurem", "dragonite"})[static_cast<int>(Playstyle::Sand)] < 0.01);
    Evidence ninetales;
    ninetales.species = "ninetales";
    ninetales.ability = "flashfire";
    CHECK(reader.read(std::vector<Evidence>{ninetales})[static_cast<int>(Playstyle::Sun)] < 0.01);
    for (const SampleTeam& t : meta.sampleTeams()) {
        const Playstyle style = playstyleOf(dex, t.pokemon);
        if (t.name.ends_with(" HO")) CHECK(style == Playstyle::HyperOffense);
        if (t.name.ends_with(" BO")) CHECK(style == Playstyle::BulkyOffense);
        if (t.name.ends_with(" Sun")) CHECK(style == Playstyle::Sun);
        if (t.name.ends_with(" Sand")) CHECK(style == Playstyle::Sand);
    }
    for (int i = 0; i < kPlaystyles; i++) CHECK(playstyleFromId(playstyleId(static_cast<Playstyle>(i))) == i);
}

static void checkFormat(const std::string& root, const rules::Rules& ruleset, const std::string& format) {
    const Dex dex(root + "/data/" + std::string(ruleset.mod), ruleset);
    const Meta meta(dex, root + "/data/meta/" + format);
    const Simulator sim(dex);

    // --- the statistics ---
    CHECK(meta.ranking().size() > 100);
    CHECK(meta.ranking()[0].usage >= meta.ranking()[1].usage);
    CHECK(meta.usage("notapokemon") == 0);
    // change() must agree with the usage in the newest month
    CHECK(std::abs(meta.usage(meta.ranking()[0].id) - meta.ranking()[0].usage) < 1e-9);
    for (const std::string& id : meta.bannedSince()) {
        CHECK(meta.find(id) == nullptr);
        CHECK(meta.typicalSet(id) == nullptr);
    }

    // --- the teams we met ourselves ---
    for (const SampleTeam& t : meta.facedTeams()) {
        CHECK(t.pokemon.size() == 6);
        CHECK(t.weight >= 1 && t.weight <= 3);
        CHECK(t.rating >= 1400);
    }

    if (meta.styles().known()) {
        double shares = 0;
        for (int i = 0; i < kPlaystyles; i++) shares += meta.styles().expected(i);
        CHECK(std::abs(shares - 1) < 0.01);
    }

    // --- the builder ---
    const TeamBuilder builder(sim, meta, 4);
    double weight = 0;
    for (const Threat& t : builder.threats()) weight += t.weight;
    CHECK(std::abs(weight - 1) < 1e-9);
    for (size_t c = 0; c < meta.candidates().size(); c++) CHECK(builder.matchup(static_cast<int>(c), 0) >= 0 && builder.matchup(static_cast<int>(c), 0) <= 1);

    for (Style style : {Style::Strong, Style::Wacky}) {
        const std::vector<BuiltTeam> teams = builder.build(style, 8, 5);
        CHECK(teams.size() == 8);
        std::set<std::string> stars;
        for (const BuiltTeam& team : teams) {
            const std::vector<FullSet> sets = builder.sets(team);
            CHECK(sets.size() == 6);
            stars.insert(sets[0].species);
            std::set<std::string> bases;
            std::multiset<std::string> items;
            int unexpected = 0, megas = 0;
            for (size_t i = 0; i < sets.size(); i++) {
                bases.insert(dex.species(dex.speciesIndex(sets[i].species)).base);
                items.insert(sets[i].item);
                unexpected += builder.offMeta(team.members[i]);
                megas += dex.species(dex.speciesIndex(meta.candidates()[team.members[i]].usageId)).isMega;
                int training = 0;
                for (int e : sets[i].evs) { CHECK(e <= ruleset.max_training_per_stat); training += e; }
                CHECK(training <= ruleset.max_training_total);
                CHECK(sets[i].moves.size() == 4);
            }
            CHECK(bases.size() == 6);   // Species Clause
            CHECK(megas <= 1);
            if (ruleset.max_same_item) for (const std::string& item : items) CHECK(static_cast<int>(items.count(item)) <= ruleset.max_same_item);
            // A strong team may hold a rare pair that makes its weather work, such as Torkoal and Venusaur.
            const bool weatherTeam = builder.playstyle(team) <= Playstyle::Snow;
            CHECK(style == Style::Strong ? unexpected <= (weatherTeam ? 2 : 0) : unexpected >= 3);
            CHECK(std::abs(team.score.total - team.score.coverage - team.score.structure - team.score.popularity) < 1e-9);

            // Writing a team and reading it back must not lose anything.
            const std::vector<FullSet> again = parseTeam(exportTeam(dex, meta, sets));
            CHECK(again.size() == 6);
            for (size_t i = 0; i < again.size(); i++)
                CHECK(again[i].species == toId(dex.species(dex.speciesIndex(sets[i].species)).name) && again[i].moves == sets[i].moves && again[i].item == sets[i].item &&
                      again[i].ability == sets[i].ability && again[i].evs == sets[i].evs && again[i].ivs == sets[i].ivs && again[i].nature == sets[i].nature && again[i].tera == sets[i].tera);
        }
        CHECK(stars.size() == teams.size());
        // The same seed must give the same teams.
        const std::vector<BuiltTeam> repeat = builder.build(style, 8, 5);
        for (size_t i = 0; i < teams.size(); i++) CHECK(repeat[i].members == teams[i].members);
    }
    std::printf("%s: %zu sets, %zu threats checked\n", format.c_str(), meta.candidates().size(), builder.threats().size());
}

// With a small invented recent.json next to the real statistics: the last days must count, but how much
// depends on how many teams there are, and old battles must not count at all.
static void checkRecent(const std::string& root) {
    const Dex dex(root + "/data/gen9");
    const auto folder = std::filesystem::temp_directory_path() / "oubot_test_recent";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    for (const char* file : {"latest.json", "usage.json", "sets.json", "teams.json"})
        std::filesystem::copy_file(root + "/data/meta/gen9ou/" + file, folder / file);
    auto metaWith = [&](const std::string& until, int teams) {
        std::ofstream(folder / "recent.json") << "{\"from\":\"2000-01-01\",\"to\":\"" << until << "\",\"sides\":" << teams << ",\"weight\":" << teams
            << ",\"usage\":{\"greattusk\":1.0},\"teams\":[]}";
        return Meta(dex, folder.string());
    };
    const Meta many = metaWith("2099-01-01", 9900), few = metaWith("2099-01-01", 100), old = metaWith("2001-01-01", 9900);
    const PokemonStats *a = many.find("greattusk"), *b = few.find("greattusk"), *c = old.find("greattusk");
    CHECK(a && b && c);
    if (!a || !b || !c) return;
    CHECK(a->now > 0.98 && a->weight == a->now);
    CHECK(std::abs(b->now - (1 + b->usage) / 2) < 1e-9);       // a hundred teams count half
    CHECK(c->now == c->usage && old.recentSides() == 0);
    CHECK(many.find("gholdengo")->now < 0.01);                 // nobody in the invented battles had one
    std::filesystem::remove_all(folder);
}

int main(int argc, char** argv) {
    if (argc > 1) std::filesystem::current_path(argv[1]);   // the ladder statistics are looked up from here
    const std::string root = ".";
    checkPlaystyles(root);
    checkRecent(root);
    checkFormat(root, rules::kGen9OU, "gen9ou");
    checkFormat(root, rules::kChampionsOU, "gen9championsou");
    std::printf("%s\n", failures ? "FAILED" : "all passed");
    return failures ? 1 : 0;
}
