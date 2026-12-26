#include "dex.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>

#include "json.h"

std::string toId(std::string_view text) {
    std::string out;
    for (unsigned char c : text)
        if (std::isalnum(c)) out += static_cast<char>(std::tolower(c));
    return out;
}

static const char* const kTypeNames[kTypeCount] = {
    "Normal", "Fire", "Water", "Electric", "Grass", "Ice", "Fighting", "Poison", "Ground", "Flying",
    "Psychic", "Bug", "Rock", "Ghost", "Dragon", "Dark", "Steel", "Fairy", "Stellar", "None"};

Type typeFromName(std::string_view name) {
    std::string id = toId(name);
    for (int i = 0; i < kTypeCount; i++)
        if (toId(kTypeNames[i]) == id) return static_cast<Type>(i);
    return Type::None;
}
const char* typeName(Type t) { return kTypeNames[int(t)]; }

Status statusFromId(std::string_view id) {
    if (id == "brn") return Status::Burn;
    if (id == "par") return Status::Paralysis;
    if (id == "psn") return Status::Poison;
    if (id == "tox") return Status::Toxic;
    if (id == "slp") return Status::Sleep;
    if (id == "frz") return Status::Freeze;
    return Status::None;
}
Weather weatherFromId(std::string_view id) {
    if (id == "sunnyday") return Weather::Sun;
    if (id == "raindance") return Weather::Rain;
    if (id == "sandstorm") return Weather::Sand;
    if (id == "snowscape" || id == "snow" || id == "hail") return Weather::Snow;
    if (id == "deltastream") return Weather::StrongWinds;
    if (id == "desolateland") return Weather::HarshSun;
    if (id == "primordialsea") return Weather::HeavyRain;
    return Weather::None;
}
Terrain terrainFromId(std::string_view id) {
    if (id == "electricterrain") return Terrain::Electric;
    if (id == "grassyterrain") return Terrain::Grassy;
    if (id == "mistyterrain") return Terrain::Misty;
    if (id == "psychicterrain") return Terrain::Psychic;
    return Terrain::None;
}

#define X(name) #name,
static const char* const kAbilityIds[] = {"none", "other", OUBOT_ABILITIES(X)};
static const char* const kItemIds[] = {"none", "other", OUBOT_ITEMS(X)};
static const char* const kSpecialIds[] = {"none", OUBOT_SPECIAL_MOVES(X)};
#undef X

template <typename E, size_t N>
static E lookup(const char* const (&names)[N], std::string_view id, E fallback) {
    static const auto table = [&] {
        std::unordered_map<std::string, E> t;
        for (size_t i = 0; i < N; i++) t[names[i]] = static_cast<E>(i);
        return t;
    }();
    auto it = table.find(std::string(id));
    return it == table.end() ? fallback : it->second;
}

Ability abilityFromId(std::string_view id) {
    if (id.empty()) return Ability::None;
    if (id == "static") return Ability::static_;   // "static" is a C++ keyword
    return lookup(kAbilityIds, id, Ability::Other);
}
Item itemFromId(std::string_view id) {
    if (id.empty()) return Item::None;
    // Items that do the same share one code. A Plate works like the older item of its type, for example
    // Earth Plate and Soft Sand. The five berries that heal a third differ only in who dislikes the taste.
    static const std::unordered_map<std::string_view, Item> twins = {
        {"flameplate", Item::charcoal}, {"splashplate", Item::mysticwater}, {"zapplate", Item::magnet}, {"meadowplate", Item::miracleseed},
        {"icicleplate", Item::nevermeltice}, {"fistplate", Item::blackbelt}, {"toxicplate", Item::poisonbarb}, {"earthplate", Item::softsand},
        {"skyplate", Item::sharpbeak}, {"mindplate", Item::twistedspoon}, {"insectplate", Item::silverpowder}, {"stoneplate", Item::hardstone},
        {"spookyplate", Item::spelltag}, {"dracoplate", Item::dragonfang}, {"dreadplate", Item::blackglasses}, {"ironplate", Item::metalcoat},
        {"pixieplate", Item::fairyfeather},
        {"aguavberry", Item::figyberry}, {"iapapaberry", Item::figyberry}, {"magoberry", Item::figyberry}, {"wikiberry", Item::figyberry},
        {"poweranklet", Item::powerweight}, {"powerband", Item::powerweight}, {"powerbelt", Item::powerweight}, {"powerbracer", Item::powerweight},
        {"powerlens", Item::powerweight}, {"razorfang", Item::kingsrock}};
    if (const auto twin = twins.find(id); twin != twins.end()) return twin->second;
    return lookup(kItemIds, id, Item::Other);
}
const char* abilityId(Ability a) { return a == Ability::static_ ? "static" : kAbilityIds[int(a)]; }
const char* itemId(Item i) { return kItemIds[int(i)]; }

Vol volFromId(std::string_view id) {
    static const std::unordered_map<std::string, Vol> table = {
        {"substitute", Vol::Substitute}, {"leechseed", Vol::LeechSeed}, {"confusion", Vol::Confusion}, {"taunt", Vol::Taunt},
        {"encore", Vol::Encore}, {"disable", Vol::Disable}, {"yawn", Vol::Yawn}, {"lockedmove", Vol::LockedMove},
        {"mustrecharge", Vol::MustRecharge}, {"protect", Vol::Protect}, {"spikyshield", Vol::SpikyShield},
        {"banefulbunker", Vol::BanefulBunker}, {"burningbulwark", Vol::BurningBulwark}, {"silktrap", Vol::SilkTrap}, {"kingsshield", Vol::KingsShield},
        {"endure", Vol::Endure}, {"flinch", Vol::Flinch}, {"partiallytrapped", Vol::PartialTrap}, {"saltcure", Vol::SaltCure},
        {"flashfire", Vol::FlashFire}, {"noretreat", Vol::NoRetreat}, {"glaiverush", Vol::GlaiveRush},
        {"destinybond", Vol::DestinyBond}, {"charge", Vol::Charge}, {"focusenergy", Vol::FocusEnergy}, {"dragoncheer", Vol::FocusEnergy},
        {"magnetrise", Vol::MagnetRise}, {"healblock", Vol::HealBlock}, {"throatchop", Vol::ThroatChop}, {"tarshot", Vol::TarShot},
        {"syrupbomb", Vol::SyrupBomb}, {"ingrain", Vol::Ingrain}, {"aquaring", Vol::AquaRing}, {"curse", Vol::Curse},
        {"smackdown", Vol::SmackDown}, {"torment", Vol::Torment}, {"roost", Vol::Roost}, {"micleberry", Vol::Micle}, {"gastroacid", Vol::GastroAcid}, {"trapped", Vol::Trapped}, {"attract", Vol::Attract}};
    auto it = table.find(std::string(id));
    return it == table.end() ? Vol::None : it->second;
}

static SideCond sideCondFromId(const std::string& id) {
    static const std::unordered_map<std::string, SideCond> table = {
        {"stealthrock", SideCond::StealthRock}, {"spikes", SideCond::Spikes}, {"toxicspikes", SideCond::ToxicSpikes},
        {"stickyweb", SideCond::StickyWeb}, {"reflect", SideCond::Reflect}, {"lightscreen", SideCond::LightScreen},
        {"auroraveil", SideCond::AuroraVeil}, {"tailwind", SideCond::Tailwind}, {"safeguard", SideCond::Safeguard}, {"mist", SideCond::Mist}};
    auto it = table.find(id);
    return it == table.end() ? SideCond::None : it->second;
}

static bool readBoosts(const Json& j, Boosts& out) {
    static const char* const names[kBoosts] = {"atk", "def", "spa", "spd", "spe", "accuracy", "evasion"};
    if (!j.isObject()) return false;
    for (int i = 0; i < kBoosts; i++) out[i] = static_cast<int8_t>(j[names[i]].asInt());
    return true;
}

static double fraction(const Json& j) {   // [1, 2] -> 0.5
    return j.isArray() && j.size() == 2 ? j[size_t{0}].asNumber() / j[size_t{1}].asNumber(1) : 0;
}

static uint32_t flagFromId(const std::string& f) {
    static const std::unordered_map<std::string, uint32_t> table = {
        {"contact", F_CONTACT}, {"protect", F_PROTECT}, {"bypasssub", F_BYPASSSUB}, {"sound", F_SOUND}, {"bullet", F_BULLET},
        {"punch", F_PUNCH}, {"bite", F_BITE}, {"slicing", F_SLICING}, {"wind", F_WIND}, {"pulse", F_PULSE}, {"powder", F_POWDER},
        {"reflectable", F_REFLECTABLE}, {"heal", F_HEAL}, {"charge", F_CHARGE}, {"futuremove", F_FUTURE},
        {"cantusetwice", F_CANTUSETWICE}, {"defrost", F_DEFROST}, {"gravity", F_GRAVITY}, {"dance", F_DANCE}};
    auto it = table.find(f);
    return it == table.end() ? 0 : it->second;
}

static MoveData readMove(const Json& j, const rules::Rules& ruleset) {
    MoveData m;
    m.id = j["id"].asString();
    m.name = j["name"].asString();
    m.special = lookup(kSpecialIds, m.id, Special::None);
    m.type = typeFromName(j["type"].asString());
    const std::string& cat = j["category"].asString();
    m.category = cat == "Physical" ? Category::Physical : cat == "Special" ? Category::Special : Category::Status;
    m.bp = j["bp"].asInt();
    m.accuracy = j["acc"].asInt();
    m.priority = j["prio"].asInt();
    m.pp = ruleset.max_pp(j["pp"].asInt(5), !j["noPPBoosts"].asBool());
    m.critStage = j["crit"].asInt(1);
    m.willCrit = j["willCrit"].asBool();
    for (const Json& f : j["flags"].items()) m.flags |= flagFromId(f.asString());
    const std::string& target = j["target"].asString();
    m.targetsSelf = target == "self" || target == "allySide" || target == "allies" || target == "allyTeam" ||
                    target == "adjacentAlly" || target == "adjacentAllyOrSelf";
    m.targetsFoeSide = target == "foeSide";
    m.targetsField = target == "all";
    m.forceSwitch = j["forceSwitch"].asBool();
    m.stalling = j["stalling"].asBool();
    m.breaksProtect = j["breaksProtect"].asBool();
    m.ignoreAbility = j["ignoreAbility"].asBool();
    m.ignoreDefBoosts = j["ignoreDef"].asBool();
    m.sleepUsable = j["sleepUsable"].asBool();
    m.crash = j["crash"].asBool();
    m.mindBlown = j["mindBlown"].asBool();
    m.sheerForce = j["sheerForce"].asBool();
    m.thaws = j["thaws"].asBool();
    m.bodyPress = j["offStat"].asString() == "def";
    m.foulPlay = j["offMon"].asString() == "target";
    m.hitsDefense = j["defStat"].asString() == "def" && m.category == Category::Special;
    m.selfdestruct = j["selfdestruct"].isString();
    auto oneOf = [&](std::initializer_list<std::string_view> ids) { return std::find(ids.begin(), ids.end(), m.id) != ids.end(); };
    m.sureInRain = oneOf({"thunder", "hurricane", "bleakwindstorm", "wildboltstorm", "sandsearstorm"});
    m.hidesIn = oneOf({"fly", "bounce"}) ? 1 : m.id == "dig" ? 2 : m.id == "dive" ? 4 : oneOf({"phantomforce", "shadowforce"}) ? 8 : 0;
    m.reaches = oneOf({"thunder", "hurricane", "gust", "twister", "skyuppercut", "smackdown", "thousandarrows"}) ? 1 :
                oneOf({"earthquake", "magnitude"}) ? 2 : oneOf({"surf", "whirlpool"}) ? 4 : 0;
    m.doubledThere = oneOf({"gust", "twister", "earthquake", "magnitude", "surf", "whirlpool"});
    m.multiAccuracy = j["multiacc"].asBool();
    if (j["damage"].asString() == "level") m.levelDamage = 1;
    if (j["selfSwitch"].asBool()) m.pivot = 1;
    if (j["selfSwitch"].asString() == "shedtail") m.pivot = 2;
    if (j["selfSwitch"].asString() == "copyvolatile") m.pivot = 3;
    if (j["hits"].isNumber()) m.minHits = m.maxHits = j["hits"].asInt(1);
    if (j["hits"].isArray()) {
        m.minHits = j["hits"][size_t{0}].asInt(1);
        m.maxHits = j["hits"][size_t{1}].asInt(1);
    }
    m.drain = fraction(j["drain"]);
    m.recoil = fraction(j["recoil"]);
    m.heal = fraction(j["heal"]);
    m.status = statusFromId(j["status"].asString());
    m.vol = volFromId(j["volatile"].asString());
    if (oneOf({"block", "meanlook"})) m.vol = Vol::Trapped;
    m.selfVol = volFromId(j["selfVolatile"].asString());
    m.sideCond = sideCondFromId(j["side"].asString());
    m.weather = weatherFromId(j["weather"].asString());
    m.terrain = terrainFromId(j["terrain"].asString());
    m.trickRoom = j["pseudoWeather"].asString() == "trickroom";
    m.gravity = j["pseudoWeather"].asString() == "gravity";
    m.magicRoom = j["pseudoWeather"].asString() == "magicroom";
    m.healingWish = j["slot"].asString() == "healingwish" || j["slot"].asString() == "lunardance";
    m.hasBoosts = readBoosts(j["boosts"], m.boosts);
    m.hasSelfBoosts = readBoosts(j["selfBoosts"], m.selfBoosts);
    for (const Json& s : j["secondaries"].items()) {
        SecondaryEffect e;
        e.chance = s["chance"].asInt(100);
        e.status = statusFromId(s["status"].asString());
        e.vol = volFromId(s["volatile"].asString());
        e.hasBoosts = readBoosts(s["boosts"], e.boosts);
        e.hasSelfBoosts = readBoosts(s["selfBoosts"], e.selfBoosts);
        m.secondaries.push_back(e);
    }
    return m;
}

Dex::Dex(const std::string& dataDir, const rules::Rules& ruleset) : dataDir_(dataDir), rules_(ruleset) {
    // Each file is stored in a named variable first: looping over a temporary's
    // items() would leave the loop reading freed memory.
    const Json movesJson = Json::parseFile(dataDir + "/moves.json");
    for (const Json& j : movesJson.items()) {
        moveIndex_[j["id"].asString()] = static_cast<int>(moves_.size());
        moves_.push_back(readMove(j, rules_));
    }
    const Json speciesJson = Json::parseFile(dataDir + "/species.json");
    for (const Json& j : speciesJson.items()) {
        SpeciesData s;
        s.id = j["id"].asString();
        s.name = j["name"].asString();
        s.base = j["base"].asString();
        s.tier = j["tier"].asString();
        for (size_t i = 0; i < 2 && i < j["types"].size(); i++) s.types[i] = typeFromName(j["types"][i].asString());
        for (size_t i = 0; i < 6; i++) s.stats[i] = j["stats"][i].asInt();
        s.weight = j["weight"].asNumber();
        for (const Json& a : j["abilities"].items()) s.abilities.push_back(a.asString());
        s.nfe = j["nfe"].asBool();
        s.isMega = j["isMega"].asBool();
        const std::string& gender = j["gender"].asString();
        s.absent = !j["absent"].asString().empty();
        s.gender = gender == "M" ? 1 : gender == "F" ? 2 : gender == "N" ? 3 : 0;
        speciesIndex_[s.id] = static_cast<int>(species_.size());
        species_.push_back(std::move(s));
    }
    const Json itemsJson = Json::parseFile(dataDir + "/items.json");
    for (const Json& j : itemsJson.items()) {
        ItemData it;
        it.id = j["id"].asString();
        it.name = j["name"].asString();
        it.code = itemFromId(it.id);
        it.berry = j["berry"].asBool();
        it.choice = j["choice"].asBool();
        it.fling = j["fling"].asInt();
        it.absent = !j["absent"].asString().empty();
        for (const Json& u : j["users"].items()) it.users.push_back(u.asString());
        for (const auto& [from, to] : j["megaStone"].fields()) {
            it.megas.push_back({toId(from), toId(to.asString())});
            const int mega = speciesIndex(it.megas.back().second);
            if (mega >= 0) { species_[mega].megaFrom = it.megas.back().first; species_[mega].megaStone = it.id; }
        }
        itemIndex_[it.id] = static_cast<int>(items_.size());
        items_.push_back(std::move(it));
    }
    for (auto& row : chart_) row.fill(1.0f);
    // Champions has no such file yet.
    if (const std::string path = dataDir + "/learnsets.json"; std::ifstream(path)) {
        const Json learnsets = Json::parseFile(path);
        for (const auto& [species, moves] : learnsets.fields()) {
            std::istringstream words(moves.asString());
            std::vector<int>& known = learnable_[species];
            for (std::string move; words >> move;) known.push_back(moveIndex(move));
            std::sort(known.begin(), known.end());
        }
    }

    const Json chart = Json::parseFile(dataDir + "/typechart.json");
    for (const auto& [defender, attackers] : chart.fields())
        for (const auto& [attacker, value] : attackers.fields())
            chart_[int(typeFromName(attacker))][int(typeFromName(defender))] = static_cast<float>(value.asNumber(1));
    for (auto& row : chart_) row[int(Type::None)] = 1.0f;
}

int Dex::moveIndex(std::string_view id) const {
    auto it = moveIndex_.find(std::string(id));
    return it == moveIndex_.end() ? -1 : it->second;
}
int Dex::speciesIndex(std::string_view id) const {
    auto it = speciesIndex_.find(std::string(id));
    return it == speciesIndex_.end() ? -1 : it->second;
}
const ItemData* Dex::item(std::string_view id) const {
    auto it = itemIndex_.find(std::string(id));
    return it == itemIndex_.end() ? nullptr : &items_[it->second];
}
bool Dex::canLearn(const std::string& species, const std::string& move) const {
    const auto found = learnable_.find(species);
    const int index = moveIndex(move);
    return found == learnable_.end() || index < 0 || std::binary_search(found->second.begin(), found->second.end(), index);
}
rules::Nature Dex::nature(std::string_view id) const {
    for (const rules::Nature& n : rules::kNatures)
        if (toId(n.name) == id) return n;
    return {"Serious"};
}
