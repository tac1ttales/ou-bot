#include "meta.h"

#include <algorithm>
#include <filesystem>
#include <stdexcept>

static double shareOf(const Shares& shares, std::string_view id) {
    auto it = shares.find(id);
    return it == shares.end() ? 0 : it->second;
}

static Shares readShares(const Json& json) {
    Shares out;
    for (const auto& [id, share] : json.fields()) out[id] = share.asNumber();
    return out;
}

// Of several options, the one people choose most; the first one on a tie.
static std::string mostUsed(const Json& options, const Shares& shares, const std::vector<std::string>& taken = {}) {
    std::string best;
    double bestShare = -1;
    for (const Json& option : options.items()) {
        const std::string id = toId(option.asString());
        if (std::find(taken.begin(), taken.end(), id) != taken.end()) continue;
        if (shareOf(shares, id) > bestShare) { best = id; bestShare = shareOf(shares, id); }
    }
    return best;
}

// Smogon writes sets with choices in them ("Leftovers or Rocky Helmet").
// This settles each choice by what is most common on the ladder.
static const PokemonStats noStats;
static FullSet settle(const Dex& dex, const std::string& species, const Json& j, const PokemonStats& stats) {
    FullSet s;
    s.species = species;
    s.level = dex.rules().level;
    for (const Json& slot : j["moves"].items()) {
        const std::string move = mostUsed(slot, stats.moves, s.moves);
        if (!move.empty()) s.moves.push_back(move);
    }
    s.ability = mostUsed(j["abilities"], stats.abilities);
    s.item = mostUsed(j["items"], stats.items);
    s.tera = typeFromName(mostUsed(j["tera"], stats.tera));
    if (j["natures"].size()) s.nature = j["natures"][size_t{0}].asString();
    for (size_t i = 0; i < 6; i++) {
        s.evs[i] = j["evs"][size_t{0}][i].asInt();
        s.ivs[i] = j["ivs"][i].asInt(31);
    }
    return s;
}

// One entry of tournament.json or recent.json
static SampleTeam readTeam(const Dex& dex, const Json& t) {
    SampleTeam team{t["event"].asString(), t["player"].asString(), t["exact"].asBool(), {}, t["date"].asString()};
    for (const Json& p : t["pokemon"].items()) team.pokemon.push_back(settle(dex, p["species"].asString(), p, noStats));
    return team;
}

Meta::Meta(const Dex& dex, const std::string& dir) : legal_(dir) {
    const Json latest = Json::parseFile(dir + "/latest.json");
    month_ = latest["month"].asString();
    for (const Json& id : latest["banned"].items()) banned_.push_back(id.asString());
    for (const auto& [id, name] : latest["abilityNames"].fields()) abilityNames_[id] = name.asString();
    for (const auto& [id, j] : latest["pokemon"].fields()) {
        PokemonStats p;
        p.id = id;
        p.name = j["name"].asString();
        p.usage = j["usage"].asNumber();
        p.abilities = readShares(j["abilities"]);
        p.items = readShares(j["items"]);
        p.moves = readShares(j["moves"]);
        p.tera = readShares(j["tera"]);
        p.teammates = readShares(j["teammates"]);
        for (const auto& [other, c] : j["counters"].fields()) p.counters[other] = {c[size_t{0}].asNumber(), c[size_t{1}].asNumber()};
        ranking_.push_back(std::move(p));
    }
    std::sort(ranking_.begin(), ranking_.end(), [](const auto& a, const auto& b) { return a.usage > b.usage; });

    // Months are named "2026-11", so alphabetical order is also time order.
    const Json usage = Json::parseFile(dir + "/usage.json");
    for (const auto& [month, table] : usage.fields()) history_.push_back(readShares(table));

    styles_ = loadStyles(dir + "/playstyles.json");
    loadRecent(dex, dir + "/recent.json");
    loadFaced(dex, dir + "/faced.json");
    loadTournaments(dex, dir + "/tournament.json");
    const Json sets = Json::parseFile(dir + "/sets.json");
    for (const auto& [id, list] : sets.fields())
        for (const Json& j : list.items()) addCandidate(dex, id, j);

    const Json teams = Json::parseFile(dir + "/teams.json");
    for (const Json& t : teams.items()) {
        SampleTeam team{t["name"].asString(), t["author"].asString(), true, {}, ""};
        for (const Json& p : t["pokemon"].items()) team.pokemon.push_back(settle(dex, p["species"].asString(), p, noStats));
        sampleTeams_.push_back(std::move(team));
    }
    // Every list has its own download, and one that failed can still hold what was banned since.
    const auto illegal = [&](const SampleTeam& t) { return !std::all_of(t.pokemon.begin(), t.pokemon.end(), [&](const FullSet& set) { return legal_.set(set); }); };
    for (std::vector<SampleTeam>* teams : {&sampleTeams_, &recentTeams_, &facedTeams_, &tournamentTeams_}) std::erase_if(*teams, illegal);
}

// Its name in the statistics, which count a Pokemon with its Mega Stone separately.
static std::string usageIdOf(const Dex& dex, const std::string& species, const std::string& item, const std::string& otherwise) {
    if (const ItemData* data = dex.item(item))
        for (const auto& [from, to] : data->megas) if (from == species) return to;
    return otherwise;
}

void Meta::addCandidate(const Dex& dex, const std::string& id, const Json& j) {
    const int index = dex.speciesIndex(id);
    if (index < 0) return;
    // The statistics list "Golisopod-Mega", but a team holds a Golisopod with the right stone.
    const std::string species = dex.species(index).isMega ? dex.species(index).megaFrom : id;
    Candidate c;
    c.usageId = usageIdOf(dex, species, toId(j["items"][size_t{0}].asString()), id);
    const PokemonStats* stats = find(c.usageId);
    c.set = settle(dex, species, j, stats ? *stats : noStats);
    c.label = j["label"].asString();
    if (c.label.empty()) c.label = "from a tournament player";
    c.source = j["source"].asString();
    if (c.set.moves.size() == 4 && legal_.set(c.set)) addSet(std::move(c));
}

// Different write-ups often settle on the same set; one copy is enough.
int Meta::addSet(Candidate c) {
    std::vector<std::string> moves = c.set.moves;
    std::sort(moves.begin(), moves.end());
    std::string key = c.set.species + c.set.item + c.set.ability + c.set.nature;
    for (const std::string& m : moves) key += "," + m;
    const auto [it, isNew] = knownSets_.try_emplace(key, static_cast<int>(candidates_.size()));
    if (isNew) candidates_.push_back(std::move(c));
    return it->second;
}

int Meta::candidateFor(const Dex& dex, const FullSet& set, const std::string& source) {
    Candidate c;
    c.set = set;
    c.usageId = usageIdOf(dex, set.species, set.item, set.species);
    c.label = c.source = source;
    return addSet(std::move(c));
}

// Last month's statistics are always about a metagame that is over. The battles of the last days are
// fewer but fresh. Until there are many of them, the monthly numbers still have a say.
constexpr double kDoubt = 100;    // so many recent teams weigh as much as the whole last month

void Meta::loadRecent(const Dex& dex, const std::string& path) {
    for (PokemonStats& p : ranking_) p.now = p.usage;
    if (!std::filesystem::exists(path)) return;
    const Json json = Json::parseFile(path);
    // "2026-12-24" is newer than the statistics of "2026-11". Old recent battles know less than new statistics.
    const std::string until = json["to"].asString();
    if (until.substr(0, 7) < month_) return;
    recentUntil_ = until;
    recentSides_ = json["sides"].asInt();
    const double teams = json["weight"].asNumber();

    // Team preview shows "Golisopod", with or without its Mega Stone. The monthly statistics
    // count the two apart, so they tell how to split what we saw.
    auto shownAs = [&](const std::string& id) {
        const int index = dex.speciesIndex(id);
        return index >= 0 && dex.species(index).isMega ? dex.species(index).megaFrom : id;
    };
    Shares together;
    for (const PokemonStats& p : ranking_) together[shownAs(p.id)] += p.usage;
    for (PokemonStats& p : ranking_) {
        const std::string shown = shownAs(p.id);
        const double part = together[shown] > 0 ? p.usage / together[shown] : 1;
        const double seen = json["usage"][shown].asNumber() * part;
        p.now = (seen * teams + p.usage * kDoubt) / (teams + kDoubt);
    }
    for (const Json& t : json["teams"].items()) recentTeams_.push_back(readTeam(dex, t));
}

// Somebody we meet all day is not the whole ladder, so a team counts at most three times.
constexpr double kMostMeetings = 3;

void Meta::loadFaced(const Dex& dex, const std::string& path) {
    if (!std::filesystem::exists(path)) return;
    const Json json = Json::parseFile(path);
    for (const Json& t : json["teams"].items()) {
        facedTeams_.push_back(readTeam(dex, t));
        facedTeams_.back().weight = std::min(kMostMeetings, t["met"].asNumber());
        facedTeams_.back().rating = t["rating"].asInt();
    }
}

// Tournament battles are few but well played, ladder battles are many but mixed.
// Each source gets half the say, once there are enough tournament teams to trust.
void Meta::loadTournaments(const Dex& dex, const std::string& path) {
    for (PokemonStats& p : ranking_) p.weight = p.now;
    if (!std::filesystem::exists(path)) return;
    const Json json = Json::parseFile(path);
    tournamentSides_ = json["sides"].asInt();
    for (PokemonStats& p : ranking_) {
        p.tournament = tournamentSides_ ? json["usage"][p.id]["teams"].asNumber() / tournamentSides_ : 0;
        if (tournamentSides_ >= 100) p.weight = (p.now + p.tournament) / 2;
    }
    for (const Json& t : json["teams"].items()) {
        tournamentTeams_.push_back(readTeam(dex, t));
        // Only sets that players published whole are good enough to copy.
        if (tournamentTeams_.back().exact) for (const Json& p : t["pokemon"].items()) addCandidate(dex, p["species"].asString(), p);
    }
}

const PokemonStats* Meta::find(std::string_view id) const {
    for (const PokemonStats& p : ranking_) if (p.id == id) return &p;
    return nullptr;
}

double Meta::usage(std::string_view id) const {
    const PokemonStats* p = find(id);
    return p ? p->usage : 0;
}

double Meta::change(std::string_view id, int months) const {
    if (history_.size() < 2) return 0;
    const size_t back = std::min<size_t>(static_cast<size_t>(months), history_.size() - 1);
    return shareOf(history_.back(), id) - shareOf(history_[history_.size() - 1 - back], id);
}

double Meta::howCommon(const Candidate& c) const {
    const PokemonStats* p = find(c.usageId);
    if (!p) return 0;
    double score = shareOf(p->items, c.set.item);
    for (const std::string& m : c.set.moves) score += shareOf(p->moves, m);
    return score;
}

const Candidate* Meta::typicalSet(std::string_view id) const {
    const Candidate* best = nullptr;
    for (const Candidate& c : candidates_)
        if (c.usageId == id && (!best || howCommon(c) > howCommon(*best))) best = &c;
    return best;
}

std::string Meta::abilityName(const std::string& id) const {
    auto it = abilityNames_.find(id);
    return it == abilityNames_.end() ? id : it->second;
}

std::string exportTeam(const Dex& dex, const Meta& meta, const std::vector<FullSet>& team) {
    static const char* const statNames[] = {"HP", "Atk", "Def", "SpA", "SpD", "Spe"};
    // "252 HP / 4 Def", leaving out the stats that hold the default value
    auto spread = [](const std::array<int, 6>& values, int usual) {
        std::string line;
        for (int i = 0; i < 6; i++)
            if (values[i] != usual) line += (line.empty() ? "" : " / ") + std::to_string(values[i]) + " " + statNames[i];
        return line;
    };
    std::string out;
    for (const FullSet& s : team) {
        const ItemData* item = dex.item(s.item);
        out += dex.species(dex.speciesIndex(s.species)).name;
        if (item) out += " @ " + item->name;
        out += "\nAbility: " + meta.abilityName(s.ability) + "\n";
        if (s.level != 100) out += "Level: " + std::to_string(s.level) + "\n";
        if (s.tera != Type::None) out += std::string("Tera Type: ") + typeName(s.tera) + "\n";
        if (const std::string evs = spread(s.evs, 0); !evs.empty()) out += "EVs: " + evs + "\n";
        std::string nature = s.nature;
        if (!nature.empty()) nature[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(nature[0])));
        out += nature + " Nature\n";
        if (const std::string ivs = spread(s.ivs, 31); !ivs.empty()) out += "IVs: " + ivs + "\n";
        for (const std::string& m : s.moves) out += "- " + dex.move(dex.moveIndex(m)).name + "\n";
        out += "\n";
    }
    return out;
}
