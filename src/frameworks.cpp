#include "frameworks.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <stdexcept>

// So many Pokemon (`needed`) with any of these moves, abilities or items. How many a plan takes was
// counted on teams of good players: with one less, most teams would have it by accident.
struct Frameworks::Part {
    int needed;
    std::vector<std::string> moves, abilities, items;
};
struct Frameworks::PlanInfo {
    const char* id;
    const char* name;
    std::vector<Part> parts;
    int partsNeeded;                // of `parts`
};

static const std::vector<std::string> kParalyze = {"thunderwave", "nuzzle", "glare", "stunspore", "bodyslam", "discharge"};
static const std::vector<std::string> kSpreadStatus = {"thunderwave", "nuzzle", "glare", "stunspore", "bodyslam", "discharge", "willowisp", "toxic", "toxicspikes", "scald", "malignantchain", "lavaplume", "sacredfire", "barbbarrage"};

const std::vector<Frameworks::PlanInfo>& Frameworks::plans() {        // in the order of enum Plan
    static const std::vector<PlanInfo> all = {
        {"stickyweb", "Sticky Web", {{1, {"stickyweb"}, {}, {}}}, 1},
        {"screens", "Reflect and Light Screen", {{1, {"lightscreen", "reflect"}, {}, {}}}, 1},
        {"auroraveil", "Aurora Veil", {{1, {"auroraveil"}, {}, {}}}, 1},
        {"spikes", "Spikes", {{1, {"spikes", "toxicspikes", "ceaselessedge"}, {"toxicdebris"}, {}}}, 1},
        {"hazardstack", "hazard stack", {{1, {"stealthrock", "stoneaxe"}, {}, {}}, {1, {"spikes", "ceaselessedge"}, {}, {}}, {1, {"toxicspikes"}, {"toxicdebris"}, {}}}, 2},
        {"regenerator", "Regenerator", {{2, {}, {"regenerator"}, {}}}, 1},
        {"wish", "Wish", {{1, {"wish"}, {}, {}}}, 1},
        {"wishregenerator", "Wish and Regenerator", {{1, {"wish"}, {}, {}}, {2, {}, {"regenerator"}, {}}}, 2},
        {"paralysis", "paralysis", {{2, kParalyze, {}, {}}}, 1},
        {"toxic", "Toxic", {{2, {"toxic"}, {}, {}}}, 1},
        {"hex", "Hex and status", {{1, {"hex", "infernalparade", "barbbarrage", "venoshock"}, {}, {}}, {2, kSpreadStatus, {}, {}}}, 2},
        {"boots", "Heavy-Duty Boots", {{4, {}, {}, {"heavydutyboots"}}}, 1},
        {"fatcore", "fat core", {{4, {"recover", "roost", "slackoff", "softboiled", "milkdrink", "moonlight", "morningsun", "synthesis", "shoreup", "strengthsap", "wish", "junglehealing", "lunarblessing", "healorder"}, {}, {}}}, 1},
        {"electricterrain", "Electric Terrain", {{1, {"electricterrain"}, {"electricsurge", "hadronengine"}, {}}}, 1},
        {"grassyterrain", "Grassy Terrain", {{1, {"grassyterrain"}, {"grassysurge"}, {}}}, 1},
        {"mistyterrain", "Misty Terrain", {{1, {"mistyterrain"}, {"mistysurge"}, {}}}, 1},
        {"psychicterrain", "Psychic Terrain", {{1, {"psychicterrain"}, {"psychicsurge"}, {}}}, 1},
        {"pivots", "pivots", {{4, {"uturn", "voltswitch", "flipturn", "partingshot", "teleport", "chillyreception"}, {}, {}}}, 1},
        {"knockoff", "Knock Off", {{3, {"knockoff"}, {}, {}}}, 1},
        {"setup", "setup", {{4, {"swordsdance", "dragondance", "nastyplot", "calmmind", "quiverdance", "bulkup", "shellsmash", "agility", "rockpolish", "bellydrum", "tailglow", "victorydance", "clangoroussoul", "filletaway", "shiftgear", "trailblaze", "growth", "irondefense", "tidyup", "takeheart", "curse", "coil"}, {}, {}}}, 1},
        {"trapping", "trapping", {{1, {"whirlpool", "magmastorm", "infestation", "block", "meanlook", "spiritshackle", "jawlock", "thousandwaves"}, {"magnetpull", "arenatrap", "shadowtag"}, {}}}, 1},
        {"futuresight", "Future Sight", {{1, {"futuresight", "doomdesire"}, {}, {}}}, 1},
        {"tailwind", "Tailwind", {{1, {"tailwind"}, {}, {}}}, 1},
        {"passing", "Baton Pass or Shed Tail", {{1, {"batonpass", "shedtail"}, {}, {}}}, 1},
    };
    return all;
}

const char* frameworkId(int f) { return f < kPlaystyles ? playstyleId(static_cast<Playstyle>(f)) : Frameworks::plans()[static_cast<size_t>(f - kPlaystyles)].id; }
const char* frameworkName(int f) { return f < kPlaystyles ? playstyleName(static_cast<Playstyle>(f)) : Frameworks::plans()[static_cast<size_t>(f - kPlaystyles)].name; }

std::string describe(const FrameworkChances& chances) {
    std::vector<std::pair<double, int>> likely;
    const int style = static_cast<int>(std::max_element(chances.begin(), chances.begin() + kPlaystyles) - chances.begin());
    likely.push_back({chances[style], style});
    for (int f = kPlaystyles; f < kFrameworks; f++) if (chances[f] >= 0.5) likely.push_back({chances[f], f});
    std::sort(likely.begin() + 1, likely.end(), std::greater<>());
    std::string out;
    for (const auto& [chance, f] : likely) {
        char text[64];
        std::snprintf(text, sizeof text, "%s%s %.0f%%", out.empty() ? "" : ", ", frameworkName(f), 100 * chance);
        out += text;
    }
    return out;
}

static bool contains(const std::vector<std::string>& v, const std::string& x) { return std::find(v.begin(), v.end(), x) != v.end(); }

Frameworks::Frameworks(const Dex& dex, const SetPredictor& sets) : dex_(dex), sets_(sets), reader_(dex, sets, false) {}

// Some Pokemon change their forme in battle. Their habits are kept under the forme they started in.
std::string startingForme(const Dex& dex, const std::string& id) {
    if (id == "ogerpontealtera") return "ogerpon";
    if (id == "palafinhero") return "palafin";
    const int index = dex.speciesIndex(id);
    if (index >= 0 && dex.species(index).isMega) return dex.species(index).megaFrom;
    if (id.starts_with("ogerpon") && id.ends_with("tera")) return id.substr(0, id.size() - 4);
    return id;
}

// ---------------------------------------------------------------- recognizing

// The chance that this Pokemon is one of those that a plan needs.
double Frameworks::hasPart(const Evidence& seen, const Part& part) const {
    double without = 1;
    for (const std::string& move : part.moves) {
        if (contains(seen.moves, move)) return 1;
        // Every move that turns out to be something else makes it less likely. After four it is out.
        const double share = sets_.moveShare(seen.species, move), left = 1 - std::min<size_t>(4, seen.moves.size()) / 4.0;
        without *= 1 - share * left / std::max(1e-9, 1 - share * (1 - left));
    }
    for (const std::string& ability : part.abilities)
        without *= seen.ability.empty() ? 1 - sets_.abilityShare(seen.species, ability) : seen.ability == ability ? 0 : 1;
    for (const std::string& item : part.items)
        without *= !seen.item.empty() ? (seen.item == item ? 0 : 1) : seen.itemGone ? 1 : 1 - sets_.choiceShare(seen.species, "item " + item);
    return std::clamp(1 - without, 0.0, 1.0);
}

// How likely it is that at least `needed` of these things are true.
static double atLeast(int needed, const std::vector<double>& chances) {
    std::vector<double> exactly{1};
    for (const double chance : chances) {
        exactly.push_back(0);
        for (size_t n = exactly.size() - 1; n > 0; n--) exactly[n] = exactly[n] * (1 - chance) + exactly[n - 1] * chance;
        exactly[0] *= 1 - chance;
    }
    double fewer = 0;
    for (size_t n = 0; n < static_cast<size_t>(needed) && n < exactly.size(); n++) fewer += exactly[n];
    return std::clamp(1 - fewer, 0.0, 1.0);
}

FrameworkChances Frameworks::recognize(const std::vector<Evidence>& team) const {
    FrameworkChances out{};
    const StyleShares styles = reader_.read(team);
    for (int i = 0; i < kPlaystyles; i++) out[i] = std::clamp(styles[i], 0.0, 1.0);
    for (int p = 0; p < kPlans; p++) {
        const PlanInfo& plan = plans()[static_cast<size_t>(p)];
        std::vector<double> parts;
        for (const Part& part : plan.parts) {
            std::vector<double> chances;
            for (const Evidence& seen : team) chances.push_back(hasPart(seen, part));
            parts.push_back(atLeast(part.needed, chances));
        }
        out[kPlaystyles + p] = atLeast(plan.partsNeeded, parts);
    }
    return out;
}

// ---------------------------------------------------------------- from frameworks to sets

FrameworkChances Frameworks::study(std::vector<Evidence*> team) const {
    std::vector<Evidence> plain;
    std::vector<std::string> names;
    for (Evidence* seen : team) {
        seen->hints = nullptr;                    // judge the team by what it showed, not by earlier hints
        plain.push_back(*seen);
        names.push_back(startingForme(dex_, seen->species));
    }
    const FrameworkChances chances = recognize(plain);
    std::vector<double> total(choices_.size());
    for (size_t i = 0; i < team.size(); i++) {
        const auto found = habits_.find(names[i]);
        if (found == habits_.end()) continue;
        const SpeciesHabits& habits = found->second;
        std::fill(total.begin(), total.end(), 0.0);
        auto fact = [&](const std::string& name, double trust) {
            if (const auto known = habits.known.find(name); known != habits.known.end())
                for (const auto& [choice, lift] : known->second) total[choice] += trust * lift;
        };
        for (size_t k = 0; k < plain.size(); k++) if (k != i) fact("mate " + names[k], mates);
        for (const std::string& move : plain[i].moves) fact("move " + move, own);
        if (!plain[i].item.empty()) fact("item " + plain[i].item, own);
        if (plain[i].tera != Type::None) fact("tera " + toId(typeName(plain[i].tera)), own);
        for (int f = 0; f < kFrameworks; f++) {
            // Not sure about the framework? Then both cases count, each as often as it is likely.
            // The two lists have the same choices in the same order.
            const Lifts &with = habits.with[f], &without = habits.without[f];
            for (size_t c = 0; c < with.size(); c++)
                total[with[c].first] += frameworks * std::log(chances[f] * std::exp(with[c].second) + (1 - chances[f]) * std::exp(without[c].second));
        }
        auto hints = std::make_shared<SetHints>();
        for (size_t c = 0; c < choices_.size(); c++) {
            if (total[c] == 0) continue;
            const std::string& name = choices_[c];
            auto& shares = name[0] == 'i' ? hints->items : name[0] == 'm' ? hints->moves : hints->tera;
            shares[name.substr(5)] = std::exp(std::clamp(total[c], -3.0, 3.0));
        }
        sets_.weighWritten(plain[i].species, *hints);
        team[i]->hints = std::move(hints);
    }
    return chances;
}

std::vector<Frameworks::Change> Frameworks::changes(int framework, const std::map<std::string, double>& usage) const {
    std::vector<std::pair<double, Change>> found;
    for (const auto& [species, popular] : usage) {
        const auto at = habits_.find(species);
        if (at == habits_.end()) continue;
        const Lifts &with = at->second.with[framework], &without = at->second.without[framework];
        // A lift moves one choice, and the others have to make room for it: a Pokemon holds one item.
        // By how much, for items, moves and Tera types separately ('i', 'm' and 't').
        std::map<char, std::pair<double, double>> room;
        for (size_t c = 0; c < with.size(); c++) {
            const std::string& choice = choices_[with[c].first];
            const double share = sets_.choiceShare(species, choice) / (choice[0] == 'm' ? 4 : 1);
            room[choice[0]].first += share * (std::exp(without[c].second) - 1);
            room[choice[0]].second += share * (std::exp(with[c].second) - 1);
        }
        for (size_t c = 0; c < with.size(); c++) {
            const std::string& choice = choices_[with[c].first];
            const double share = sets_.choiceShare(species, choice);
            const auto [others, these] = room[choice[0]];
            Change change{species, choice, std::min(1.0, share * std::exp(without[c].second) / (1 + others)), std::min(1.0, share * std::exp(with[c].second) / (1 + these))};
            found.push_back({std::sqrt(popular) * std::abs(change.with - change.without), change});
        }
    }
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    std::vector<Change> out;
    for (auto& [score, change] : found) out.push_back(std::move(change));
    return out;
}

// ---------------------------------------------------------------- the file

int Frameworks::choiceNumber(const std::string& choice) {
    const auto [at, added] = numbers_.try_emplace(choice, static_cast<int>(choices_.size()));
    if (added) choices_.push_back(choice);
    return at->second;
}

// One line per fact: "mate glimmora|item custapberry 41|move endure 35". The numbers are lifts times 100.
static std::string lineOf(const std::string& fact, const Lifts& lifts, const std::vector<std::string>& choices) {
    std::string out = fact;
    for (const auto& [choice, lift] : lifts) out += "|" + choices[choice] + " " + std::to_string(std::lround(100 * lift));
    return out + "\n";
}

void Frameworks::save(const std::string& path) const {
    std::ofstream out(path);
    const std::map<std::string, SpeciesHabits> sorted(habits_.begin(), habits_.end());
    for (const auto& [species, habits] : sorted) {
        out << "pokemon " << species << "\n";
        const std::map<std::string, Lifts> known(habits.known.begin(), habits.known.end());
        for (const auto& [fact, lifts] : known) out << lineOf(fact, lifts, choices_);
        for (int f = 0; f < kFrameworks; f++) {
            if (habits.with[f].empty()) continue;
            out << lineOf(std::string("with ") + frameworkId(f), habits.with[f], choices_);
            out << lineOf(std::string("without ") + frameworkId(f), habits.without[f], choices_);
        }
    }
    if (!out.flush()) throw std::runtime_error("cannot write " + path);
}

Frameworks::Frameworks(const Dex& dex, const SetPredictor& sets, const std::string& path) : Frameworks(dex, sets) {
    std::unordered_map<std::string, int> byId;
    for (int f = 0; f < kFrameworks; f++) byId[frameworkId(f)] = f;
    std::ifstream in(path);
    SpeciesHabits* habits = nullptr;
    for (std::string line; std::getline(in, line);) {
        std::stringstream parts(line);
        std::string fact, part;
        std::getline(parts, fact, '|');
        const std::string kind = fact.substr(0, fact.find(' ')), name = fact.substr(fact.find(' ') + 1);
        if (kind == "pokemon") { habits = &habits_[name]; continue; }
        if (!habits) throw std::runtime_error("not a file with frameworks: " + path);
        Lifts lifts;
        while (std::getline(parts, part, '|')) {
            const size_t at = part.rfind(' ');
            lifts.push_back({choiceNumber(part.substr(0, at)), std::atoi(part.c_str() + at) / 100.0f});
        }
        if (kind != "with" && kind != "without") { habits->known[fact] = std::move(lifts); continue; }
        if (const auto f = byId.find(name); f != byId.end()) (kind == "with" ? habits->with : habits->without)[f->second] = std::move(lifts);
    }
    for (const auto& [species, h] : habits_)
        for (int f = 0; f < kFrameworks; f++) if (h.with[f].size() != h.without[f].size()) throw std::runtime_error("damaged file: " + path);
}

std::shared_ptr<const Frameworks> loadFrameworks(const Dex& dex, const SetPredictor& sets, const std::string& dataDir) {
    const std::string path = dataDir + "/meta/" + std::string(dex.rules().format) + "/frameworks.txt";
    if (!std::filesystem::exists(path)) return nullptr;
    return std::make_shared<const Frameworks>(dex, sets, path);
}
