#include "legal.h"

#include <algorithm>
#include <filesystem>

#include "json.h"
#include "set_predictor.h"

Legal::Legal(const std::string& metaFolder) {
    const std::string file = metaFolder + "/legal.json";
    if (!std::filesystem::exists(file)) return;
    const Json all = Json::parseFile(file);
    const auto read = [&](const char* kind, Ids& ids) { for (const char* why : {"banned", "absent"}) for (const Json& id : all[why][kind].items()) ids.insert(id.asString()); };
    read("pokemon", pokemon_);
    read("moves", moves_);
    read("items", items_);
    read("abilities", abilities_);
}

bool Legal::set(const FullSet& set) const {
    return pokemon(set.species) && item(set.item) && ability(set.ability)
        && std::all_of(set.moves.begin(), set.moves.end(), [&](const std::string& m) { return move(m); });
}
