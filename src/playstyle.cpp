#include "playstyle.h"

#include <algorithm>

struct Names { const char* id; const char* name; };
static constexpr Names kNames[kPlaystyles] = {
    {"sun", "sun"}, {"rain", "rain"}, {"sand", "sand"}, {"snow", "snow"}, {"trickroom", "Trick Room"},
    {"hyperoffense", "hyper offense"}, {"bulkyoffense", "bulky offense"}, {"balance", "balance"}, {"stall", "stall"},
};
const char* playstyleName(Playstyle p) { return kNames[static_cast<int>(p)].name; }
const char* playstyleId(Playstyle p) { return kNames[static_cast<int>(p)].id; }
int playstyleFromId(std::string_view id) {
    int i = 0;
    while (i < kPlaystyles && id != kNames[i].id) i++;
    return i;
}

// Its ability in battle. A Pokemon that holds its Mega Stone gets the ability of its Mega Evolution.
static std::string abilityInBattle(const Dex& dex, const FullSet& set) {
    if (const ItemData* item = dex.item(set.item))
        for (const auto& [from, to] : item->megas)
            if (from == set.species && dex.speciesIndex(to) >= 0) return dex.species(dex.speciesIndex(to)).abilities.at(0);
    return set.ability;
}

static bool oneOf(const std::string& id, std::initializer_list<const char*> list) {
    return std::any_of(list.begin(), list.end(), [&](const char* each) { return id == each; });
}

bool isSturdy(const FullSet& set) {
    return set.evs[rules::HP] + set.evs[rules::DEF] + set.evs[rules::SPD] > set.evs[rules::ATK] + set.evs[rules::SPA] + set.evs[rules::SPE];
}

Weather weatherBroughtBy(const Dex& dex, const FullSet& set) {
    const std::string ability = abilityInBattle(dex, set);
    if (oneOf(ability, {"drought", "orichalcumpulse"})) return Weather::Sun;
    if (ability == "drizzle") return Weather::Rain;
    if (oneOf(ability, {"sandstream", "sandspit"})) return Weather::Sand;
    if (ability == "snowwarning") return Weather::Snow;
    return Weather::None;
}

bool likesWeather(const Dex& dex, const FullSet& set, Weather w) {
    const std::string ability = abilityInBattle(dex, set);
    switch (w) {
        case Weather::Sun:  return oneOf(ability, {"chlorophyll", "solarpower", "protosynthesis", "flowergift", "harvest"});
        case Weather::Rain: return oneOf(ability, {"swiftswim", "raindish", "dryskin", "hydration"});
        case Weather::Sand: return oneOf(ability, {"sandrush", "sandforce", "sandveil"});
        case Weather::Snow: return oneOf(ability, {"slushrush", "icebody", "snowcloak"});
        default: return false;
    }
}

// ---------------------------------------------------------------- from habits to a style

constexpr Weather kWeathers[] = {Weather::Sun, Weather::Rain, Weather::Sand, Weather::Snow};   // in the order of Playstyle

void StyleReader::Habit::add(const Dex& dex, const FullSet& set, double share) {
    if (isSturdy(set)) sturdy += share;
    if (std::find(set.moves.begin(), set.moves.end(), "trickroom") != set.moves.end()) trickRoom += share;
    if (likesWeather(dex, set, Weather::Sand)) sandLover += share;
    const Weather w = weatherBroughtBy(dex, set);
    for (int i = 0; i < 4; i++) if (w == kWeathers[i]) brings[i] += share;
}

// chances: for each Pokemon, the chance that something is true. Returns how likely it is that
// it is true for exactly 0, 1, 2 ... of them.
static std::vector<double> howMany(const std::vector<double>& chances) {
    std::vector<double> out{1};
    for (double chance : chances) {
        out.push_back(0);
        for (size_t n = out.size() - 1; n > 0; n--) out[n] = out[n] * (1 - chance) + out[n - 1] * chance;
        out[0] *= 1 - chance;
    }
    return out;
}

StyleShares StyleReader::combine(const std::vector<Habit>& team) {
    StyleShares out{};
    auto counts = [&](auto property) {
        std::vector<double> chances;
        for (const Habit& h : team) chances.push_back(property(h));
        return howMany(chances);
    };
    // `left` is the chance that none of the styles so far fits. Weather comes first, because it
    // decides how the whole team plays.
    double left = 1;
    for (int w = 0; w < 4; w++) {
        double chance = 1 - counts([w](const Habit& h) { return h.brings[w]; })[0];
        // Tyranitar and Hippowdon are good without a sand team, so somebody has to profit from it.
        if (kWeathers[w] == Weather::Sand) chance *= 1 - counts([](const Habit& h) { return h.sandLover; })[0];
        out[w] = left * chance;
        left -= out[w];
    }
    const std::vector<double> trickRoom = counts([](const Habit& h) { return h.trickRoom; });
    double two = 0;   // two or more of them
    for (size_t n = 2; n < trickRoom.size(); n++) two += trickRoom[n];
    out[static_cast<int>(Playstyle::TrickRoom)] = left * two;
    left -= left * two;

    const std::vector<double> sturdy = counts([](const Habit& h) { return h.sturdy; });
    for (int n = 0; n < static_cast<int>(sturdy.size()); n++) {
        const Playstyle style = n <= 1 ? Playstyle::HyperOffense : n == 2 ? Playstyle::BulkyOffense : n <= 4 ? Playstyle::Balance : Playstyle::Stall;
        out[static_cast<int>(style)] += left * sturdy[n];
    }
    return out;
}

Playstyle mostLikely(const StyleShares& shares) {
    return static_cast<Playstyle>(std::max_element(shares.begin(), shares.end()) - shares.begin());
}

Playstyle playstyleOf(const Dex& dex, const std::vector<FullSet>& team) {
    std::vector<StyleReader::Habit> habits(team.size());
    for (size_t i = 0; i < team.size(); i++) habits[i].add(dex, team[i], 1);   // nothing to guess
    return mostLikely(StyleReader::combine(habits));
}

// ---------------------------------------------------------------- team preview

StyleReader::Habit StyleReader::guess(const Evidence& seen, int guesses) const {
    Rng rng(1);   // always the same guesses, so the same team always gets the same answer
    Habit out;
    for (int i = 0; i < guesses; i++) out.add(dex_, sets_.sample(seen, rng), 1.0 / guesses);
    return out;
}

StyleReader::StyleReader(const Dex& dex, const SetPredictor& sets, bool withHabits) : dex_(dex), sets_(sets) {
    if (!withHabits) return;
    for (int i = 0; i < static_cast<int>(dex.speciesCount()); i++) {
        Evidence nothing;
        nothing.species = dex.species(i).id;
        habits_[nothing.species] = guess(nothing, 200);
    }
}

StyleShares StyleReader::read(const std::vector<std::string>& species) const {
    std::vector<Habit> team;
    for (const std::string& id : species)
        if (auto known = habits_.find(id); known != habits_.end()) team.push_back(known->second);
    return combine(team);
}

StyleShares StyleReader::read(const std::vector<Evidence>& seen) const {
    std::vector<Habit> team;
    for (const Evidence& e : seen) team.push_back(guess(e, 60));   // this happens during a battle, so it has to be quick
    return combine(team);
}
