#include "tera_types.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>

TeraCounts countTeraTypes(const std::vector<ShownTeam>& teams) {
    TeraCounts out;
    for (const ShownTeam& team : teams)
        for (const Evidence& e : team.pokemon)
            if (e.tera != Type::None) out[e.species][toId(typeName(e.tera))]++;
    return out;
}

// One line per Pokemon: "zamazenta steel 245 fire 172 dark 102"
void saveTeraCounts(const TeraCounts& counts, const std::string& path) {
    std::ofstream out(path);
    for (const auto& [species, types] : counts) {
        out << species;
        for (const auto& [type, n] : types) out << ' ' << type << ' ' << n;
        out << '\n';
    }
    if (!out.flush()) throw std::runtime_error("cannot write " + path);
}

TeraScore scoreTeraTypes(const std::string& metaFolder, const TeraCounts& learned, const TeraCounts& truth) {
    TeraScore score;
    const Json latest = Json::parseFile(metaFolder + "/latest.json");
    for (const auto& [species, types] : truth) {
        ChoiceShares shares;
        for (const auto& [type, share] : latest["pokemon"][species]["tera"].fields()) shares[type] = share.asNumber();
        if (shares.empty()) continue;
        if (const auto known = learned.find(species); known != learned.end()) mixTeraTypes(shares, known->second);
        double total = 0, most = 0;
        for (const auto& [type, share] : shares) { total += share; most = std::max(most, share); }
        for (const auto& [type, n] : types) {
            const auto at = shares.find(type);
            const double share = at == shares.end() ? 0 : at->second;
            score.right += share == most ? n : 0;
            score.surprise -= n * std::log(0.98 * share / total + 0.02 / 18);    // a little for types that nobody used before
            score.count += static_cast<int>(n);
        }
    }
    score.right /= std::max(1, score.count);
    score.surprise /= std::max(1, score.count);
    return score;
}
