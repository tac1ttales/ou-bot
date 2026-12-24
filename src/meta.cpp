#include "meta.h"

#include <algorithm>
#include <set>
#include <stdexcept>

#include "json.h"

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

Meta::Meta(const Dex& dex, const std::string& dir) {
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

    static const PokemonStats noStats;
    std::set<std::string> seen;   // different write-ups often settle on the same set
    const Json sets = Json::parseFile(dir + "/sets.json");
    for (const auto& [id, list] : sets.fields()) {
        const int index = dex.speciesIndex(id);
        if (index < 0) continue;
        // The statistics list "Golisopod-Mega", but a team holds a Golisopod with the right stone.
        const std::string species = dex.species(index).isMega ? dex.species(index).megaFrom : id;
        for (const Json& j : list.items()) {
            Candidate c;
            c.usageId = id;
            if (const ItemData* item = dex.item(toId(j["items"][size_t{0}].asString())))
                for (const auto& [from, to] : item->megas) if (from == species) c.usageId = to;
            const PokemonStats* stats = find(c.usageId);
            c.set = settle(dex, species, j, stats ? *stats : noStats);
            c.label = j["label"].asString();
            c.source = j["source"].asString();
            std::vector<std::string> moves = c.set.moves;
            std::sort(moves.begin(), moves.end());
            std::string key = species + c.set.item + c.set.ability + c.set.nature;
            for (const std::string& m : moves) key += "," + m;
            if (c.set.moves.size() == 4 && seen.insert(key).second) candidates_.push_back(std::move(c));
        }
    }

    const Json teams = Json::parseFile(dir + "/teams.json");
    for (const Json& t : teams.items()) {
        SampleTeam team{t["name"].asString(), t["author"].asString(), {}};
        for (const Json& p : t["pokemon"].items()) team.pokemon.push_back(settle(dex, p["species"].asString(), p, noStats));
        sampleTeams_.push_back(std::move(team));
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
