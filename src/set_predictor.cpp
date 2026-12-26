#include "set_predictor.h"
#include "legal.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>

#include "json.h"

// How often a guess follows a set that somebody wrote down, instead of the statistics alone.
constexpr double kWrittenShare = 0.6, kWrittenSpread = 0.5, kWrittenTera = 0.5;
// The statistics count for as much as this many teams that we saw Terastallize.
constexpr double kBuiltTeras = 60;

static bool contains(const std::vector<std::string>& v, const std::string& x) { return std::find(v.begin(), v.end(), x) != v.end(); }
template <typename T>
static const T& pick(const std::vector<T>& v, Rng& rng) { return v[rng.below(static_cast<int>(v.size()))]; }

bool Evidence::mayHold(const ItemData& item) const {
    return !(notChoice && item.choice) && !(notBoots && item.id == "heavydutyboots") && !(notVest && item.id == "assaultvest") && !(notBalloon && item.id == "airballoon") && !notItems.count(item.id);
}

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
    m.gender = sp.gender;
    m.weight = static_cast<uint16_t>(sp.weight * 10 + 0.5);
    m.ability = abilityFromId(set.ability);
    if (const ItemData* item = dex.item(set.item)) {
        m.item = item->code;
        m.berry = item->berry;
        for (const auto& [from, to] : item->megas)
            if (from == sp.id) m.altSpecies = static_cast<int16_t>(dex.speciesIndex(to));
        m.itemLocked = contains(item->users, set.species) || contains(item->users, sp.base) ||
                       (sp.base == "ogerpon" && set.item.ends_with("mask")) ||
                       (m.item == Item::boosterenergy && (contains(sp.abilities, "protosynthesis") || contains(sp.abilities, "quarkdrive")));
    }
    // The other forme of Pokemon that change during a battle.
    static const std::map<std::string, std::string> others = {
        {"aegislash", "aegislashblade"}, {"aegislashblade", "aegislash"}, {"eiscue", "eiscuenoice"}, {"eiscuenoice", "eiscue"}, {"palafin", "palafinhero"},
        {"miniormeteor", "minior"}, {"wishiwashi", "wishiwashischool"}, {"wishiwashischool", "wishiwashi"}, {"terapagos", "terapagosterastal"},
        {"terapagosterastal", "terapagosstellar"}, {"darmanitan", "darmanitanzen"}, {"darmanitanzen", "darmanitan"}, {"darmanitangalar", "darmanitangalarzen"}, {"darmanitangalarzen", "darmanitangalar"}};
    if (const auto other = others.find(sp.id); other != others.end()) m.altSpecies = static_cast<int16_t>(dex.speciesIndex(other->second));
    if (sp.base == "minior" && sp.id != "miniormeteor") m.altSpecies = static_cast<int16_t>(dex.speciesIndex("miniormeteor"));
    if (m.ability == Ability::powerconstruct && sp.id != "zygardecomplete") m.altSpecies = static_cast<int16_t>(dex.speciesIndex("zygardecomplete"));
    if ((sp.id == "groudon" && set.item == "redorb") || (sp.id == "kyogre" && set.item == "blueorb")) m.altSpecies = static_cast<int16_t>(dex.speciesIndex(sp.id + "primal"));
    if (m.altSpecies >= 0) {
        const SpeciesData& other = dex.species(m.altSpecies);
        m.altStats = statsOf(other);
        if (other.stats[0] != sp.stats[0]) m.altMaxhp = static_cast<int16_t>(dex.rules().stat(rules::HP, other.stats[0], set.evs[0], nature, set.ivs[0]));
    }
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

SetPredictor::Template SetPredictor::readTemplate(const Json& j) {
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
    const Json& evs = j["evs"][size_t{0}].isArray() ? j["evs"][size_t{0}] : j["evs"];   // some files list several spreads
    for (size_t i = 0; i < 6; i++) { t.evs[i] = evs[i].asInt(); t.ivs[i] = j["ivs"][i].asInt(31); }
    for (const Json& slot : j["moves"].items()) t.slots.push_back(strings(slot));
    return t;
}

SetPredictor::Template SetPredictor::withoutBanned(Template t, const Legal& legal) {
    const auto banned = [&](const std::string& move) { return !legal.move(move); };
    std::erase_if(t.pool, banned);
    for (auto& slot : t.slots) std::erase_if(slot, banned);
    std::erase_if(t.slots, [](const auto& slot) { return slot.empty(); });
    return t;
}

SetPredictor::SetPredictor(const Dex& dex, bool useLadder) : dex_(dex) {
    const Json sets = Json::parseFile(dex.dataDir() + "/sets.json");
    const Legal legal("data/meta/" + std::string(dex.rules().format));
    for (const auto& [id, list] : sets.fields()) {
        if (!legal.pokemon(id)) continue;
        for (const Json& j : list.items()) templates_[id].push_back(withoutBanned(readTemplate(j), legal));
        // Greninja-Bond is an event Pokemon with fixed IVs that these sets do not follow.
        if (templates_[id][0].fromOu && id != "greninjabond") ouSpecies_.push_back(id);
    }
    if (useLadder) loadLadder("data/meta/" + std::string(dex.rules().format));
}

// ---------------------------------------------------------------- ladder statistics

static double shareOf(const std::map<std::string, double, std::less<>>& shares, std::string_view id) {
    auto it = shares.find(id);
    return it == shares.end() ? 0 : it->second;
}

static double liftOf(const std::map<std::string, double, std::less<>>& lifts, std::string_view id) {
    auto it = lifts.find(id);
    return it == lifts.end() ? 1 : it->second;
}

// Draws an index with the given chances. The chances need not add up to 1.
static size_t drawIndex(const std::vector<double>& chances, Rng& rng) {
    double total = 0;
    for (double c : chances) total += c;
    double r = rng.unit() * total;
    size_t i = 0;
    while (i + 1 < chances.size() && r >= chances[i]) r -= chances[i++];
    return i;
}

void mixTeraTypes(ChoiceShares& built, const std::map<std::string, double>& used) {
    double shares = 0, teams = 0;
    for (const auto& [type, share] : built) shares += share;
    for (const auto& [type, n] : used) teams += n;
    if (teams <= 0) return;
    for (auto& [type, share] : built) share = shares > 0 ? kBuiltTeras * share / shares : 0;
    for (const auto& [type, n] : used) built[type] += n;
    const double total = teams + (shares > 0 ? kBuiltTeras : 0);
    for (auto& [type, share] : built) share /= total;
}

void SetPredictor::loadLadder(const std::string& dir) {
    if (!std::filesystem::exists(dir + "/latest.json")) return;
    const Json latest = Json::parseFile(dir + "/latest.json");
    const Json written = std::filesystem::exists(dir + "/sets.json") ? Json::parseFile(dir + "/sets.json") : Json();
    std::unordered_map<std::string, std::map<std::string, double>> usedTeras;
    std::ifstream teras(dir + "/tera.txt");
    for (std::string line; std::getline(teras, line);) {
        std::istringstream words(line);
        std::string species, type;
        words >> species;
        for (double n; words >> type >> n;) usedTeras[species][type] = n;
    }
    for (const auto& [id, j] : latest["pokemon"].fields()) {
        Ladder& ladder = ladder_[id];
        auto read = [&](const char* key, Shares& out) { for (const auto& [name, share] : j[key].fields()) out[name] = share.asNumber(); };
        read("items", ladder.items);
        read("abilities", ladder.abilities);
        read("moves", ladder.moves);
        read("tera", ladder.tera);
        if (const auto used = usedTeras.find(id); used != usedTeras.end()) mixTeraTypes(ladder.tera, used->second);
        for (const auto& [text, share] : j["spreads"].fields()) {   // "Jolly:0/252/4/0/0/252"
            Spread spread;
            spread.nature = toId(text.substr(0, text.find(':')));
            size_t at = text.find(':') + 1;
            for (int& ev : spread.evs) { ev = std::atoi(text.c_str() + at); at = text.find('/', at) + 1; }
            spread.share = share.asNumber();
            ladder.spreads.push_back(spread);
        }
        // Smogon's sample teams are left out: we test against them, and knowing them would be cheating.
        for (const Json& set : written[id].items())
            if (set["source"].asString() != "sample team") ladder.templates.push_back(readTemplate(set));
        if (auto known = templates_.find(id); known != templates_.end())
            for (const Template& t : known->second) if (t.fromOu) ladder.templates.push_back(t);
        for (const Template& t : ladder.templates) {
            // The share of players who made each of the set's choices, multiplied together.
            double score = 1, items = 0;
            for (const auto& slot : t.slots) {
                double best = 0;
                for (const std::string& m : slot) best += shareOf(ladder.moves, m);
                score *= std::min(1.0, best) + 0.02;
            }
            for (const std::string& i : t.items) items += shareOf(ladder.items, i);
            ladder.popularity.push_back(score * (items + 0.02));
        }
    }
    std::map<std::string, int> users;
    for (const auto& [id, ladder] : ladder_)
        for (const auto& [move, share] : ladder.moves) {
            const int index = dex_.moveIndex(move);
            if (index < 0 || !dex_.move(index).damaging() || dex_.move(index).bp < 60 || share < 0.02) continue;
            commonMoves_[move] += share;
            users[move]++;
        }
    // A move that only a few Pokemon use is probably one that only they can learn.
    for (const auto& [move, count] : users) if (count < 4) commonMoves_.erase(move);
}

SetPredictor::Template SetPredictor::plainTemplate(const std::string& species) const {
    Template t;
    t.species = species;
    const int index = dex_.speciesIndex(species);
    if (index < 0) return t;
    const SpeciesData& sp = dex_.species(index);
    t.abilities = sp.abilities;
    const Category better = sp.stats[rules::ATK] >= sp.stats[rules::SPA] ? Category::Physical : Category::Special;
    std::vector<std::pair<double, std::string>> own, others;
    for (const auto& [id, share] : commonMoves_) {
        const MoveData& move = dex_.move(dex_.moveIndex(id));
        if (move.category != better) continue;
        const bool sameType = move.type == sp.types[0] || move.type == sp.types[1];
        (sameType ? own : others).push_back({share, id});
    }
    std::sort(own.rbegin(), own.rend());
    std::sort(others.rbegin(), others.rend());
    for (size_t i = 0; i < own.size() && i < 2; i++) t.slots.push_back({own[i].second});
    for (size_t i = 0; i < others.size() && i < 6; i++) t.pool.push_back(others[i].second);
    return t;
}

const SetPredictor::Ladder* SetPredictor::ladderFor(const std::string& species) const {
    auto it = ladder_.find(species);
    return it == ladder_.end() || it->second.moves.empty() ? nullptr : &it->second;
}

// Two ways to guess, mixed by chance. A written set has moves and an item that belong together.
// The statistics on their own also cover the sets that nobody wrote down.
FullSet SetPredictor::drawFromLadder(const Ladder& ladder, const Evidence& seen, Rng& rng) const {
    static const Template none;
    const Template* written = &none;
    std::vector<double> chances;
    if (!ladder.templates.empty() && rng.unit() < kWrittenShare) {
        // Not weighed when the Pokemon has changed its forme since.
        const bool weighed = seen.hints && seen.hints->written.size() == ladder.templates.size();
        double total = 0;
        for (size_t i = 0; i < ladder.templates.size(); i++) { chances.push_back(ladder.popularity[i] * (weighed ? seen.hints->written[i] : 1) * fit(ladder.templates[i], seen) / ladder.templates[i].weight); total += chances.back(); }
        if (total > 0) written = &ladder.templates[drawIndex(chances, rng)];
    }
    // One of the options, by how common each is on the ladder. "" when nothing is left.
    static const Shares noHints;
    const SetHints* hints = seen.hints.get();
    auto choose = [&](const Shares& shares, const Shares& lifts, const std::vector<std::string>& options, auto&& allowed) -> std::string {
        std::vector<std::string> ids;
        chances.clear();
        for (const std::string& id : options) if (allowed(id)) { ids.push_back(id); chances.push_back((shareOf(shares, id) + 0.01) * liftOf(lifts, id)); }
        if (ids.empty()) for (const auto& [id, share] : shares) if (allowed(id)) { ids.push_back(id); chances.push_back(share * liftOf(lifts, id)); }
        return ids.empty() ? "" : ids[drawIndex(chances, rng)];
    };
    auto anything = [](const std::string&) { return true; };

    FullSet out;
    out.species = seen.species;
    out.level = dex_.rules().level;
    out.moves = seen.moves;
    if (out.moves.size() > 4) out.moves.resize(4);
    auto newMove = [&](const std::string& m) { return !contains(out.moves, m) && dex_.moveIndex(m) >= 0; };
    for (const auto& slot : written->slots) {
        if (out.moves.size() >= 4) break;
        if (std::any_of(slot.begin(), slot.end(), [&](const std::string& m) { return contains(seen.moves, m); })) continue;
        if (std::none_of(slot.begin(), slot.end(), newMove)) continue;
        out.moves.push_back(choose(ladder.moves, hints ? hints->moves : noHints, slot, newMove));
    }
    while (out.moves.size() < 4) {
        const std::string m = choose(ladder.moves, hints ? hints->moves : noHints, {}, newMove);
        if (m.empty()) break;
        out.moves.push_back(m);
    }
    out.ability = !seen.ability.empty() ? seen.ability : choose(ladder.abilities, noHints, written->abilities, [&](const std::string& a) { return !seen.notAbilities.count(a); });
    if (out.ability.empty()) out.ability = choose(ladder.abilities, noHints, written->abilities, anything);
    if (seen.tera != Type::None) {
        out.tera = seen.tera;
    } else {
        std::vector<std::string> types;
        for (Type t : written->tera) types.push_back(toId(typeName(t)));
        const std::string type = choose(ladder.tera, hints ? hints->tera : noHints, rng.unit() < kWrittenTera ? types : std::vector<std::string>{}, anything);
        for (int t = 0; t < kTypeCount; t++) if (toId(typeName(static_cast<Type>(t))) == type) out.tera = static_cast<Type>(t);
    }

    int statusMoves = 0;
    for (const std::string& m : out.moves) statusMoves += dex_.move(dex_.moveIndex(m)).category == Category::Status && m != "trick" && m != "switcheroo";
    if (seen.itemGone) {
        out.item.clear();
    } else if (!seen.item.empty()) {
        out.item = seen.item;
    } else {
        out.item = choose(ladder.items, hints ? hints->items : noHints, written->items, [&](const std::string& i) {
            const ItemData* data = dex_.item(i);
            if (!data) return false;
            if ((data->choice && statusMoves > 1) || (i == "assaultvest" && statusMoves > 0)) return false;
            return seen.mayHold(*data);
        });
    }

    // EVs: the written set's, or a common spread that raises the attack its moves use.
    if (!written->natures.empty() && rng.unit() < kWrittenSpread) {
        out.nature = pick(written->natures, rng);
        out.evs = written->evs;
        out.ivs = written->ivs;
    } else if (!ladder.spreads.empty()) {
        int physical = 0, special = 0;
        for (const std::string& m : out.moves) {
            const MoveData& move = dex_.move(dex_.moveIndex(m));
            physical += move.category == Category::Physical;
            special += move.category == Category::Special;
        }
        chances.clear();
        for (const Spread& s : ladder.spreads) {
            const bool mismatch = (s.evs[rules::ATK] > s.evs[rules::SPA] + 100 && special > physical) || (s.evs[rules::SPA] > s.evs[rules::ATK] + 100 && physical > special);
            chances.push_back(mismatch ? s.share * 0.05 : s.share);
        }
        const Spread& s = ladder.spreads[drawIndex(chances, rng)];
        out.nature = s.nature;
        out.evs = s.evs;
    }
    return out;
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
    if (seen.ability.empty() && seen.notAbilities.count(out.ability)) {
        const int species = dex_.speciesIndex(seen.species);
        if (species >= 0) for (const std::string& a : dex_.species(species).abilities) if (!seen.notAbilities.count(a)) { out.ability = a; break; }
    }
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
            if (data && seen.mayHold(*data)) options.push_back(i);
        }
        if (options.empty()) {
            for (const char* common : {"leftovers", "lifeorb"}) if (!seen.notItems.count(common)) options.push_back(common);
            if (options.empty()) options.push_back("expertbelt");
            if (!seen.notBoots && dex_.item("heavydutyboots")) options.push_back("heavydutyboots");
            if (!seen.notChoice) options.push_back(t.role.find("Support") == std::string::npos ? "choicescarf" : "leftovers");
        }
        out.item = pick(options, rng);
    }
    return out;
}

double SetPredictor::moveShare(const std::string& species, const std::string& move) const {
    const Ladder* ladder = ladderFor(species);
    if (!ladder) return 0;
    const auto it = ladder->moves.find(move);
    return it == ladder->moves.end() ? 0 : it->second;
}

double SetPredictor::choiceShare(const std::string& species, const std::string& choice) const {
    const Ladder* ladder = ladderFor(species);
    if (!ladder) return 0;
    return shareOf(choice[0] == 'i' ? ladder->items : choice[0] == 'm' ? ladder->moves : ladder->tera, choice.substr(5));
}

double SetPredictor::abilityShare(const std::string& species, const std::string& ability) const {
    const Ladder* ladder = ladderFor(species);
    return ladder ? shareOf(ladder->abilities, ability) : 0;
}

void SetPredictor::weighWritten(const std::string& species, SetHints& hints) const {
    hints.written.clear();
    const Ladder* ladder = ladderFor(species);
    if (!ladder) return;
    // One slot often lists several moves: what counts is their average, by how common each is.
    auto average = [](const std::vector<std::string>& options, const Shares& shares, const Shares& lifts) {
        double total = 0, lifted = 0;
        for (const std::string& id : options) { const double share = shareOf(shares, id) + 0.01; total += share; lifted += share * liftOf(lifts, id); }
        return total > 0 ? lifted / total : 1;
    };
    for (const Template& t : ladder->templates) {
        double lift = average(t.items, ladder->items, hints.items);
        for (const auto& slot : t.slots) lift *= average(slot, ladder->moves, hints.moves);
        hints.written.push_back(lift);
    }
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
        before.hints = nullptr;
        before.minSpeed = 0;
        before.maxSpeed = 100000;
        FullSet set = sample(before, rng, handPickedOnly);
        set.species = mega.id;
        set.ability = mega.abilities[0];
        return set;
    }
    if (const Ladder* ladder = handPickedOnly ? nullptr : ladderFor(seen.species)) return fitSpeed(seen, [&] { return drawFromLadder(*ladder, seen, rng); });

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
    std::vector<Template> plain;
    if (it == templates_.end()) plain.push_back(plainTemplate(seen.species));
    const std::vector<Template>& list = it == templates_.end() ? plain : it->second;

    std::vector<double> weights;
    for (const Template& t : list) weights.push_back(handPickedOnly && !t.fromOu ? 0 : fit(t, seen));
    return fitSpeed(seen, [&] { return draw(list[drawIndex(weights, rng)], seen, rng); });
}

// The speed that decides who moves first, Choice Scarf included.
static int speedOf(const Dex& dex, const FullSet& set) { return buildMon(dex, set).stats[SPE] * (set.item == "choicescarf" ? 3 : 2) / 2; }

// Draws again when a set contradicts who moved first, up to a limit. People also train their
// Pokemon in ways that no list of common sets has, so after that the last set is changed to fit.
FullSet SetPredictor::fitSpeed(const Evidence& seen, const std::function<FullSet()>& drawOne) const {
    FullSet set;
    for (int attempt = 0; attempt < 12; attempt++) {
        set = drawOne();
        const int speed = speedOf(dex_, set);
        if (speed >= seen.minSpeed && speed <= seen.maxSpeed) return set;
    }
    matchSpeed(set, seen);
    return set;
}

void SetPredictor::matchSpeed(FullSet& set, const Evidence& seen) const {
    const rules::Rules& rules = dex_.rules();
    const bool faster = speedOf(dex_, set) < seen.minSpeed;
    const bool physical = set.evs[rules::ATK] >= set.evs[rules::SPA];
    const int step = rules.max_training_per_stat > 100 ? 4 : 1;   // 4 EVs make a point of a stat, or 1 stat point
    std::vector<std::string> natures{set.nature}, items{set.item};
    if (faster) natures.push_back(physical ? "jolly" : "timid");
    else for (const char* slower : {"serious", physical ? "brave" : "quiet"}) natures.push_back(slower);
    if (seen.item.empty() && !seen.itemGone) {
        if (faster && !seen.notChoice) items.push_back("choicescarf");
        if (!faster && set.item == "choicescarf") items.push_back(seen.notItems.count("leftovers") ? "lifeorb" : "leftovers");
    }
    // The smallest change that works: first only the training, then the nature, then the item.
    for (const std::string& item : items) {
        for (const std::string& nature : natures) {
            FullSet changed = set;
            changed.item = item;
            changed.nature = nature;
            for (int training = set.evs[rules::SPE]; training >= 0 && training <= rules.max_training_per_stat; training += faster ? step : -step) {
                changed.evs[rules::SPE] = training;
                const int speed = speedOf(dex_, changed);
                if (speed < seen.minSpeed || speed > seen.maxSpeed) continue;
                // More speed has to come from somewhere: the stats with the least training go first.
                int extra = -rules.max_training_total;
                for (int ev : changed.evs) extra += ev;
                while (extra > 0) {
                    int least = -1;
                    for (int i = 0; i < rules::SPE; i++)
                        if (changed.evs[i] > 0 && (least < 0 || changed.evs[i] < changed.evs[least])) least = i;
                    if (least < 0) break;
                    const int taken = std::min(extra, changed.evs[least]);
                    changed.evs[least] -= taken;
                    extra -= taken;
                }
                set = changed;
                return;
            }
        }
    }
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
