// Checks that themes are found on teams that have them, and only there.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <set>

#include "themes.h"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAILED line %d: %s\n", __LINE__, #cond); failures++; } } while (0)

static FullSet mon(const char* species, const char* ability, const char* item, std::vector<std::string> moves) {
    FullSet s;
    s.species = species;
    s.ability = ability;
    s.item = item;
    s.moves = std::move(moves);
    s.nature = "serious";
    s.ivs.fill(31);
    return s;
}

int main(int argc, char** argv) {
    if (argc > 1) std::filesystem::current_path(argv[1]);
    const Dex dex("data/gen9");

    // Every theme has its own id, and the id leads back to it.
    std::set<std::string> ids;
    for (int i = 0; i < kThemes; i++) {
        const Theme t = static_cast<Theme>(i);
        ids.insert(themeId(t));
        CHECK(themeFromId(themeId(t)) == t);
        CHECK(themeProgress(dex, t, {}) == 0);
    }
    CHECK(static_cast<int>(ids.size()) == kThemes);
    CHECK(!themeFromId("nonsense"));

    const FullSet alomomola = mon("alomomola", "regenerator", "heavydutyboots", {"wish", "protect", "flipturn", "scald"});
    const FullSet slowking = mon("slowkinggalar", "regenerator", "heavydutyboots", {"futuresight", "chillyreception", "sludgebomb", "toxic"});
    const FullSet greatTusk = mon("greattusk", "protosynthesis", "leftovers", {"headlongrush", "stealthrock", "rapidspin", "knockoff"});
    const FullSet samurott = mon("samurotthisui", "sharpness", "focussash", {"ceaselessedge", "razorshell", "suckerpunch", "encore"});
    const FullSet rillaboom = mon("rillaboom", "grassysurge", "choiceband", {"grassyglide", "woodhammer", "knockoff", "uturn"});
    const auto has = [&](const std::vector<FullSet>& team, Theme t) { const auto all = themesOf(dex, team); return std::find(all.begin(), all.end(), t) != all.end(); };

    // One Pokemon can give Wish and Regenerator, but the theme takes a second one that heals by switching.
    CHECK(!has({alomomola}, Theme::WishRegenerator) && !has({alomomola}, Theme::Regenerator));
    CHECK(has({alomomola, slowking}, Theme::WishRegenerator) && has({alomomola, slowking}, Theme::Regenerator));
    CHECK(has({slowking}, Theme::FutureSight));

    // Two kinds of hazards count, the same kind twice doesn't. Ceaseless Edge leaves Spikes.
    CHECK(has({greatTusk, samurott}, Theme::HazardStack));
    CHECK(!has({greatTusk, greatTusk}, Theme::HazardStack));
    CHECK(has({rillaboom}, Theme::GrassyTerrain) && !has({rillaboom}, Theme::PsychicTerrain));

    // Half of the way: two of four pairs of boots, and two of three with Knock Off.
    CHECK(std::abs(themeProgress(dex, Theme::Boots, {alomomola, slowking}) - 0.5) < 1e-9);
    CHECK(std::abs(themeProgress(dex, Theme::KnockOff, {greatTusk, rillaboom}) - 2.0 / 3) < 1e-9);

    // With hidden sets the counts are guesses.
    SignCounts guess{};
    guess[static_cast<size_t>(Sign::Paralyzes)] = 1.5;
    CHECK(std::abs(themeProgress(Theme::Paralysis, guess) - 0.75) < 1e-9);

    std::printf("themes: %s\n", failures ? "FAILED" : "all checks passed");
    return failures ? 1 : 0;
}
