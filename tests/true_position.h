// Reads a true position, as scripts/make_turn_cases.js writes it down. Shared by test_turns and test_views.
#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>

#include "json.h"
#include "set_predictor.h"
#include "simulator.h"

inline Vol volByName(const std::string& id) {
    static const std::map<std::string, Vol> more = {{"twoturnmove", Vol::Charging}, {"protosynthesis", Vol::Paradox}, {"quarkdrive", Vol::Paradox},
                                                    {"perishsong", Vol::Perish}, {"unburden", Vol::Unburden}, {"proteanused", Vol::ProteanUsed}};
    const auto it = more.find(id);
    return it != more.end() ? it->second : volFromId(id);
}

inline Type typeAt(const Json& types, size_t i) { return i < types.size() ? typeFromName(types[i].asString()) : Type::None; }

// The parts of a Side that are plain numbers, with their names in the file.
struct Field { const char* name; int value; Vol onlyWith; };
inline std::vector<Field> fieldsOf(const Side& s) {
    return {{"subHp", s.subHp, Vol::Substitute}, {"confusionTurns", s.confusionTurns, Vol::Confusion}, {"tauntTurns", s.tauntTurns, Vol::Taunt},
            {"encoreTurns", s.encoreTurns, Vol::Encore}, {"encoreMove", s.encoreMove, Vol::Encore}, {"disableTurns", s.disableTurns, Vol::Disable},
            {"disabledMove", s.disabledMove, Vol::Disable}, {"yawnTurns", s.yawnTurns, Vol::Yawn}, {"lockedTurns", s.lockedTurns, Vol::LockedMove},
            {"trapTurns", s.trapTurns, Vol::PartialTrap}, {"perishTurns", s.perishTurns, Vol::Perish}, {"healBlockTurns", s.healBlockTurns, Vol::HealBlock},
            {"throatChopTurns", s.throatChopTurns, Vol::ThroatChop}, {"magnetRiseTurns", s.magnetRiseTurns, Vol::MagnetRise}, {"syrupTurns", s.syrupTurns, Vol::SyrupBomb},
            {"paradoxStat", s.paradoxStat, Vol::Paradox}, {"active", s.active, Vol::None}, {"choiceLock", s.choiceLock, Vol::None}, {"lastMove", s.lastMove, Vol::None},
            {"protectStreak", s.protectStreak, Vol::None}, {"turnsActive", s.turnsActive, Vol::None}, {"actions", s.actions, Vol::None},
            {"stealthRock", s.stealthRock, Vol::None}, {"spikes", s.spikes, Vol::None}, {"toxicSpikes", s.toxicSpikes, Vol::None}, {"stickyWeb", s.stickyWeb, Vol::None},
            {"reflect", s.reflect, Vol::None}, {"lightScreen", s.lightScreen, Vol::None}, {"auroraVeil", s.auroraVeil, Vol::None}, {"tailwind", s.tailwind, Vol::None},
            {"safeguard", s.safeguard, Vol::None}, {"mist", s.mist, Vol::None}, {"futureTurns", s.futureTurns, Vol::None}, {"wishTurns", s.wishTurns, Vol::None}};
}

inline State readState(const Dex& dex, const Json& j, const Json& sets, std::set<std::string>& unknown) {
    State s;
    for (size_t side = 0; side < 2; side++) {
        Side& out = s.sides[side];
        const Json& in = j["sides"][side];
        for (size_t i = 0; i < in["mons"].size(); i++) {
            const Json &m = in["mons"][i], &set = sets[side][i];
            FullSet full;
            full.species = m["species"].asString();
            full.item = m["item"].asString();
            full.ability = m["ability"].asString();
            full.nature = set["nature"].asString();
            full.tera = typeFromName(m["tera"].asString());
            for (size_t k = 0; k < 6; k++) { full.evs[k] = set["evs"][k].asInt(); full.ivs[k] = set["ivs"][k].asInt(31); }
            for (const Json& move : set["moves"].items()) full.moves.push_back(move.asString());
            Mon& mon = out.mons[i];
            mon = buildMon(dex, full);
            mon.maxhp = static_cast<int16_t>(m["maxhp"].asInt());
            mon.hp = static_cast<int16_t>(m["hp"].asInt());
            for (size_t k = 0; k < 2; k++) mon.types[k] = typeAt(m["types"], k);
            for (size_t k = 0; k < 5; k++) mon.stats[k] = static_cast<int16_t>(m["stats"][k].asInt());
            mon.terastallized = m["terastallized"].asBool();
            for (const Json& type : m["stellarUsed"].items()) mon.stellarUsed |= 1u << static_cast<int>(typeFromName(type.asString()));
            mon.status = statusFromId(m["status"].asString());
            mon.statusTurns = static_cast<uint8_t>(m["statusTurns"].asInt());
            mon.resting = m["resting"].asBool();
            mon.timesHit = static_cast<uint8_t>(m["timesHit"].asInt());
            if (m["ownAbility"].asString() != m["ability"].asString()) mon.ownAbility = abilityFromId(m["ownAbility"].asString());
            mon.abilityUsed = m["abilityUsed"].asBool();
            mon.stage = static_cast<uint8_t>(m["stage"].asInt());
            const std::string& gender = m["gender"].asString();
            mon.gender = gender == "M" ? 1 : gender == "F" ? 2 : 3;
            if (const ItemData* last = dex.item(m["lastItem"].asString())) { mon.lastItem = last->code; mon.lastBerry = last->berry; }
            for (size_t k = 0; k < 4; k++) mon.moves[k].pp = static_cast<int8_t>(m["pp"][k].asInt());
        }
        for (size_t k = 0; k < kBoosts; k++) out.boosts[k] = static_cast<int8_t>(in["boosts"][k].asInt());
        for (const Json& v : in["vols"].items()) {
            const Vol vol = volByName(v.asString());
            if (vol == Vol::None) unknown.insert(v.asString());
            else out.add(vol);
        }
        auto num = [&](const char* name) { return in[name].asInt(); };
        out.active = static_cast<int8_t>(num("active"));
        out.subHp = static_cast<int16_t>(num("subHp"));
#define READ(field) out.field = static_cast<decltype(out.field)>(num(#field))
        READ(confusionTurns); READ(tauntTurns); READ(encoreTurns); READ(disableTurns); READ(yawnTurns); READ(lockedTurns); READ(trapTurns); READ(perishTurns);
        READ(healBlockTurns); READ(throatChopTurns); READ(magnetRiseTurns); READ(syrupTurns); READ(encoreMove); READ(disabledMove); READ(lastMove); READ(choiceLock);
        READ(paradoxStat); READ(protectStreak); READ(turnsActive); READ(actions); READ(fallen); READ(sameMoves); READ(stealthRock); READ(spikes); READ(toxicSpikes); READ(stickyWeb);
        READ(reflect); READ(lightScreen); READ(auroraVeil); READ(tailwind); READ(safeguard); READ(mist); READ(futureTurns); READ(futureSource); READ(wishTurns); READ(wishHp);
#undef READ
        out.usedItem = in["usedItem"].asBool();
        if (const ItemData* cud = dex.item(in["cudBerry"].asString())) { out.cudBerry = cud->code; out.cudTurns = static_cast<uint8_t>(num("cudTurns")); }
        out.lastMoveFailed = in["lastMoveFailed"].asBool();
        out.healingWish = in["healingWish"].asBool();
        out.gimmickUsed = in["teraUsed"].asBool();
    }
    s.weather = weatherFromId(j["weather"].asString());
    s.terrain = terrainFromId(j["terrain"].asString());
    s.weatherTurns = static_cast<uint8_t>(j["weatherTurns"].asInt());
    s.terrainTurns = static_cast<uint8_t>(j["terrainTurns"].asInt());
    s.trickRoom = static_cast<uint8_t>(j["trickRoom"].asInt());
    s.gravity = static_cast<uint8_t>(j["gravity"].asInt());
    s.magicRoom = static_cast<uint8_t>(j["magicRoom"].asInt());
    for (const Json& x : j["otherField"].items()) unknown.insert(x.asString());
    settleItems(s);
    return s;
}
