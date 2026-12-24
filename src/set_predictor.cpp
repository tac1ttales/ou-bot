#include "set_predictor.h"

#include <algorithm>
#include <stdexcept>

#include "json.h"

static bool contains(const std::vector<std::string>& v, const std::string& x) { return std::find(v.begin(), v.end(), x) != v.end(); }
template <typename T>
static const T& pick(const std::vector<T>& v, Rng& rng) { return v[rng.below(static_cast<int>(v.size()))]; }

Mon buildMon(const Dex& dex, const FullSet& set) {
    Mon m;
    m.species = static_cast<int16_t>(dex.speciesIndex(set.species));
    if (m.species < 0) m.species = 0;
    const SpeciesData& sp = dex.species(m.species);
    const rules::Nature nature = dex.nature(set.nature);
    auto statsOf = [&](const SpeciesData& forme) {
        std::array<int16_t, 5> out{};
        for (int i = 0; i < 5; i++) out[i] = static_cast<int16_t>(dex.rules().stat(static_cast<rules::Stat>(i + 1), forme.stats[i + 1], set.evs[i + 1], nature, set.ivs[i + 1]));
        return out;
    };
    m.hp = m.maxhp = static_cast<int16_t>(dex.rules().stat(rules::HP, sp.stats[0], set.evs[0], nature, set.ivs[0]));
    m.stats = statsOf(sp);
    for (int i = 0; i < 2; i++) m.types[i] = m.baseTypes[i] = sp.types[i];
    if (dex.rules().gimmick == rules::Gimmick::Terastallize) m.teraType = set.tera == Type::None ? sp.types[0] : set.tera;
    m.canEvolve = sp.nfe;
    m.weight = static_cast<uint16_t>(sp.weight * 10 + 0.5);
    m.ability = abilityFromId(set.ability);
    if (const ItemData* item = dex.item(set.item)) {
        m.item = item->code;
        m.berry = item->berry;
        for (const auto& [from, to] : item->megas)
            if (from == sp.id) m.altSpecies = static_cast<int16_t>(dex.speciesIndex(to));
        m.itemLocked = contains(item->users, set.species) || contains(item->users, sp.base) ||
                       (m.item == Item::boosterenergy && (m.ability == Ability::protosynthesis || m.ability == Ability::quarkdrive));
    }
    if (sp.id == "aegislash") m.altSpecies = static_cast<int16_t>(dex.speciesIndex("aegislashblade"));
    if (sp.id == "aegislashblade") m.altSpecies = static_cast<int16_t>(dex.speciesIndex("aegislash"));
    if (m.altSpecies >= 0) m.altStats = statsOf(dex.species(m.altSpecies));
    for (size_t i = 0; i < 4 && i < set.moves.size(); i++) {
        const int id = dex.moveIndex(set.moves[i]);
        if (id >= 0) m.moves[i] = {static_cast<int16_t>(id), static_cast<int8_t>(dex.move(id).pp), false};
    }
    return m;
}

static std::vector<std::string> strings(const Json& j) {
    std::vector<std::string> out;
    for (const Json& x : j.items()) out.push_back(x.asString());
    return out;
}

SetPredictor::SetPredictor(const Dex& dex) : dex_(dex) {
    const Json sets = Json::parseFile(dex.dataDir() + "/sets.json");
    for (const auto& [id, list] : sets.fields()) {
        for (const Json& j : list.items()) {
            Template t;
            t.species = j["species"].asString();
            t.weight = std::max(1, j["weight"].asInt(1));
            t.items = strings(j["items"]);
            t.abilities = strings(j["abilities"]);
            t.natures = strings(j["natures"]);
            t.pool = strings(j["pool"]);
            t.role = j["role"].asString();
            t.fromOu = j["source"].asString() == "factory-OU" || j["source"].asString() == "smogon";   // hand-picked sets
            for (const Json& x : j["tera"].items()) t.tera.push_back(typeFromName(x.asString()));
            for (size_t i = 0; i < 6; i++) { t.evs[i] = j["evs"][i].asInt(); t.ivs[i] = j["ivs"][i].asInt(31); }
            for (const Json& slot : j["moves"].items()) t.slots.push_back(strings(slot));
            templates_[id].push_back(std::move(t));
        }
        // Greninja-Bond is an event Pokemon with fixed IVs that these sets do not follow.
        if (templates_[id][0].fromOu && id != "greninjabond") ouSpecies_.push_back(id);
    }
}

// How well a set matches the evidence; 0 = contradicts it badly.
double SetPredictor::fit(const Template& t, const Evidence& seen) const {
    double score = t.weight;
    for (const std::string& m : seen.moves) {
        bool found = contains(t.pool, m);
        for (const auto& slot : t.slots) found |= contains(slot, m);
        if (!found) score *= 0.1;
    }
    if (!seen.item.empty() && !t.items.empty() && !contains(t.items, seen.item)) score *= 0.2;
    if (!seen.ability.empty() && !contains(t.abilities, seen.ability)) score *= 0.3;
    if (seen.tera != Type::None && std::find(t.tera.begin(), t.tera.end(), seen.tera) == t.tera.end()) score *= 0.4;
    return score;
}

FullSet SetPredictor::draw(const Template& t, const Evidence& seen, Rng& rng) const {
    FullSet out;
    out.species = seen.species;
    out.level = dex_.rules().level;
    out.ability = !seen.ability.empty() ? seen.ability : t.abilities.empty() ? "" : pick(t.abilities, rng);
    out.tera = seen.tera != Type::None ? seen.tera : t.tera.empty() ? Type::None : pick(t.tera, rng);
    if (!t.natures.empty()) {
        out.nature = pick(t.natures, rng);
        out.evs = t.evs;
        out.ivs = t.ivs;
    } else {
        // Random Battle sets have no EVs; guess them from the role and stats.
        const SpeciesData& sp = dex_.species(std::max(0, dex_.speciesIndex(seen.species)));
        const bool physical = sp.stats[1] >= sp.stats[3];
        const bool bulky = t.role.find("Bulky") != std::string::npos;
        const int most = dex_.rules().max_training_per_stat;   // 252 EVs or 32 stat points
        out.evs = bulky ? std::array<int, 6>{most, 0, most / 2, 0, most / 2, 0} : std::array<int, 6>{0, physical ? most : 0, 0, physical ? 0 : most, 0, most};
        out.nature = bulky ? (physical ? "impish" : "bold") : (physical ? "jolly" : "timid");
    }
    out.moves = seen.moves;
    if (out.moves.size() > 4) out.moves.resize(4);
    // Slots whose move we have already seen are filled; draw the others in order.
    for (const auto& slot : t.slots) {
        if (out.moves.size() >= 4) break;
        const bool filled = std::any_of(slot.begin(), slot.end(), [&](const std::string& m) { return contains(seen.moves, m); });
        const std::string& m = pick(slot, rng);
        if (!filled && !contains(out.moves, m)) out.moves.push_back(m);
    }
    for (int tries = 0; out.moves.size() < 4 && !t.pool.empty() && tries < 40; tries++) {
        const std::string& m = pick(t.pool, rng);
        if (!contains(out.moves, m)) out.moves.push_back(m);
    }
    if (seen.itemGone) {
        out.item.clear();
    } else if (!seen.item.empty()) {
        out.item = seen.item;
    } else {
        std::vector<std::string> options;
        for (const std::string& i : t.items) {
            const ItemData* data = dex_.item(i);
            if (!data) continue;
            if ((seen.notChoice && data->choice) || (seen.notBoots && i == "heavydutyboots") || (seen.notVest && i == "assaultvest")) continue;
            options.push_back(i);
        }
        if (options.empty()) {
            options = {"leftovers", "lifeorb"};
            if (!seen.notBoots && dex_.item("heavydutyboots")) options.push_back("heavydutyboots");
            if (!seen.notChoice) options.push_back(t.role.find("Support") == std::string::npos ? "choicescarf" : "leftovers");
        }
        out.item = pick(options, rng);
    }
    return out;
}

FullSet SetPredictor::sample(const Evidence& seen, Rng& rng, bool handPickedOnly) const {
    const int seenSpecies = dex_.speciesIndex(seen.species);
    if (seenSpecies >= 0 && dex_.species(seenSpecies).isMega) {
        // Guess the set it had before Mega Evolving, then put the new forme on it.
        // Its speed bounds belong to the new forme, so they cannot filter the old one.
        const SpeciesData& mega = dex_.species(seenSpecies);
        Evidence before = seen;
        before.species = mega.megaFrom;
        before.item = mega.megaStone;
        before.itemGone = false;
        before.ability.clear();
        before.minSpeed = 0;
        before.maxSpeed = 100000;
        FullSet set = sample(before, rng, handPickedOnly);
        set.species = mega.id;
        set.ability = mega.abilities[0];
        return set;
    }
    auto it = templates_.find(seen.species);
    if (it == templates_.end()) {
        // Formes such as "ogerpontealtera" share their base species' sets.
        const int index = dex_.speciesIndex(seen.species);
        if (index >= 0) {
            std::string id = seen.species;
            if (id.size() > 4 && id.substr(id.size() - 4) == "tera") id = id == "ogerpontealtera" ? "ogerpon" : id.substr(0, id.size() - 4);
            it = templates_.find(id);
            if (it == templates_.end()) it = templates_.find(dex_.species(index).base);
        }
    }
    static const std::vector<Template> none(1);
    const std::vector<Template>& list = it == templates_.end() ? none : it->second;

    std::vector<double> weights;
    double total = 0;
    for (const Template& t : list) { weights.push_back(handPickedOnly && !t.fromOu ? 0 : fit(t, seen)); total += weights.back(); }
    FullSet best;
    for (int attempt = 0; attempt < 12; attempt++) {
        double r = rng.unit() * total;
        size_t i = 0;
        while (i + 1 < weights.size() && r >= weights[i]) r -= weights[i++];
        best = draw(list[i], seen, rng);
        // Reject sets that contradict who moved first.
        const Mon m = buildMon(dex_, best);
        const int speed = m.stats[SPE] * (best.item == "choicescarf" ? 3 : 2) / 2;
        if (speed >= seen.minSpeed && speed <= seen.maxSpeed) break;
    }
    return best;
}

std::vector<FullSet> SetPredictor::randomTeam(Rng& rng) const {
    if (ouSpecies_.empty()) throw std::runtime_error("no sets to build a team from in " + dex_.dataDir());
    std::vector<FullSet> team;
    std::vector<std::string> bases;
    for (int tries = 0; team.size() < 6 && tries < 500; tries++) {
        const std::string& id = pick(ouSpecies_, rng);
        const std::string& base = dex_.species(dex_.speciesIndex(id)).base;
        if (contains(bases, base)) continue;   // Species Clause
        Evidence e;
        e.species = id;
        FullSet set = sample(e, rng, true);
        if (const int most = dex_.rules().max_same_item) {   // Item Clause; also keep to one Mega Stone
            auto isStone = [&](const FullSet& x) { const ItemData* item = dex_.item(x.item); return item && !item->megas.empty(); };
            const auto clashes = std::count_if(team.begin(), team.end(), [&](const FullSet& x) { return x.item == set.item || (isStone(x) && isStone(set)); });
            if (clashes >= most) continue;
        }
        bases.push_back(base);
        team.push_back(std::move(set));
    }
    return team;
}
