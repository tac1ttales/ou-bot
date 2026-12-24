#include "log_reader.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <stdexcept>

#include "battle_view.h"

// ---------------------------------------------------------------- sentences

BattleText::BattleText(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot open " + path);
    for (std::string line; std::getline(in, line);) {
        const auto p = splitString(line, '\t');
        if (p.size() < 3) continue;
        Sentence s;
        s.kind = p[0];
        s.id = p[1];
        const std::string& text = p[2];
        for (size_t at = 0; at < text.size();) {
            const size_t open = text.find('{', at);
            if (open > at) s.parts.push_back({false, text.substr(at, open == std::string::npos ? open : open - at)});
            if (open == std::string::npos) break;
            const size_t close = text.find('}', open);
            s.parts.push_back({true, text.substr(open + 1, close - open - 1)});
            at = close + 1;
        }
        for (const Part& part : s.parts) if (!part.gap) s.fixed += part.text.size();
        sentences_.push_back(std::move(s));
    }
    std::stable_sort(sentences_.begin(), sentences_.end(), [](const Sentence& a, const Sentence& b) { return a.fixed > b.fixed; });
}

// Tries every way to divide the rest of the line over the rest of the parts.
static bool fits(const std::vector<BattleText::Part>& parts, size_t part, const std::string& line, size_t at, const BattleText::Accept& accept, BattleText::Gaps& gaps) {
    if (part == parts.size()) return at == line.size();
    const BattleText::Part& now = parts[part];
    if (!now.gap) return line.compare(at, now.text.size(), now.text) == 0 && fits(parts, part + 1, line, at + now.text.size(), accept, gaps);
    if (part + 1 == parts.size()) {
        gaps[now.text] = line.substr(at);
        return at < line.size() && accept(now.text, gaps[now.text]);
    }
    const std::string& next = parts[part + 1].text;          // gaps never follow each other directly
    for (size_t end = line.find(next, at + 1); end != std::string::npos; end = line.find(next, end + 1)) {
        const std::string text = line.substr(at, end - at);
        if (!accept(now.text, text) || !fits(parts, part + 1, line, end, accept, gaps)) continue;
        gaps[now.text] = text;
        return true;
    }
    return false;
}

const BattleText::Sentence* BattleText::match(const std::string& line, const Accept& accept, Gaps& gaps) const {
    // The page starts every line with a capital, also where the sentence has "the opposing ...".
    for (const Sentence& s : sentences_) {
        gaps.clear();
        if (fits(s.parts, 0, line, 0, accept, gaps)) return &s;
    }
    return nullptr;
}

// ---------------------------------------------------------------- names

static std::string upperFirst(std::string s) {
    if (!s.empty()) s[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
    return s;
}
static bool sameName(const std::string& a, const std::string& b) { return upperFirst(a) == upperFirst(b); }

static const std::map<std::string, std::string> kStats = {{"Attack", "atk"}, {"Defense", "def"}, {"Sp. Atk", "spa"}, {"Sp. Def", "spd"},
                                                          {"Speed", "spe"}, {"accuracy", "accuracy"}, {"evasiveness", "evasion"}};

LogReader::LogReader(const Dex& dex, const BattleText& text, const std::vector<FullSet>& ownTeam) : dex_(dex), text_(text) {
    for (const FullSet& set : ownTeam) {
        Pokemon p;
        p.species = set.species;
        p.name = dex.species(dex.speciesIndex(set.species)).name;
        p.maxHp = buildMon(dex, set).maxhp;
        p.ability = set.ability;
        teams_[0].mons.push_back(p);
    }
}

std::string LogReader::baseOf(const std::string& species) const {
    const int i = dex_.speciesIndex(species);
    return i >= 0 ? dex_.species(i).base : species;
}

LogReader::Who LogReader::named(const std::string& nickname, int side) const {
    const Team& team = teams_[side];
    // Nearly every sentence is about the active one, and two may share a nickname.
    if (team.active >= 0 && sameName(team.mons[static_cast<size_t>(team.active)].name, nickname)) return {side, team.active};
    for (size_t i = 0; i < team.mons.size(); i++)
        if (team.mons[i].seen && sameName(team.mons[i].name, nickname)) return {side, static_cast<int>(i)};
    return {};
}

LogReader::Who LogReader::find(const std::string& text) const {
    static const std::string foe = "the opposing ";
    if (text.size() > foe.size() && (text[0] == 't' || text[0] == 'T') && text.compare(1, foe.size() - 1, foe, 1) == 0) {
        const Who who = named(text.substr(foe.size()), 1);
        if (who.ok()) return who;
    }
    return named(text, 0);
}

// "Ogerpon-Teal" -> "ogerpon": the page names some formes that everybody else calls by the plain name.
std::string LogReader::speciesId(const std::string& name) const {
    const std::string id = toId(name);
    if (dex_.speciesIndex(id) >= 0) return id;
    const std::string plain = toId(name.substr(0, name.rfind('-')));
    return dex_.speciesIndex(plain) >= 0 ? plain : "";
}

std::pair<std::string, std::string> LogReader::splitFullName(const std::string& text) const {
    if (!speciesId(text).empty()) return {text, speciesId(text)};
    const size_t open = text.rfind(" (");
    if (open == std::string::npos || text.back() != ')') return {};
    const std::string species = speciesId(text.substr(open + 2, text.size() - open - 3));
    if (species.empty()) return {};
    return {text.substr(0, open), species};
}

bool LogReader::acceptable(const std::string& gap, const std::string& text) const {
    if (gap == "POKEMON" || gap == "SOURCE" || gap == "TARGET") return find(text).ok();
    if (gap == "NICKNAME") return named(text, 0).ok() || named(text, 1).ok();
    if (gap == "FULLNAME") return !splitFullName(text).second.empty();
    if (gap == "MOVE") return dex_.moveIndex(toId(text)) >= 0;
    if (gap == "ITEM") return dex_.item(toId(text)) != nullptr;
    if (gap == "TEAM") return sameName(text, "your team") || sameName(text, "the opposing team");
    if (gap == "STAT") return kStats.count(text) > 0;
    if (gap == "TYPE") return typeFromName(text) != Type::None;
    if (gap == "NUMBER" || gap == "PERCENTAGE") return text.find_first_not_of("0123456789.") == std::string::npos;
    return text.size() <= 60;
}

std::string LogReader::ident(Who who) const {
    const Team& team = teams_[who.side];
    return std::string(who.side ? "p2" : "p1") + (team.active == who.mon ? "a: " : ": ") + team.mons[static_cast<size_t>(who.mon)].name;
}

std::string LogReader::condition(Who who) const {
    const Pokemon& p = teams_[who.side].mons[static_cast<size_t>(who.mon)];
    if (p.fainted) return "0 fnt";
    char text[32];
    std::snprintf(text, sizeof text, "%.1f/100", p.hp);
    return text + (p.status.empty() ? "" : " " + p.status);
}

// ---------------------------------------------------------------- HP

// exact: the log said how much. Otherwise the change is our own calculation.
void LogReader::change(Who who, double percent, const std::string& tail, bool exact) {
    Pokemon& p = mon(who);
    if (p.fainted) return;
    // It is alive until the log says that it fainted.
    p.hp = std::clamp(p.hp + percent, 0.4, 100.0);
    if (!exact) p.confirmedHp = p.hp >= 100;
    say(std::string(percent < 0 ? "|-damage|" : "|-heal|") + ident(who) + "|" + condition(who) + tail);
}

std::string LogReader::setHp(int side, double percent) {
    const Who who = activeOf(side);
    if (who.mon < 0 || mon(who).fainted) return "";
    mon(who).hp = std::clamp(percent, 0.4, 100.0);
    mon(who).confirmedHp = true;
    return "|-sethp|" + ident(who) + "|" + condition(who);
}

// Damage that the log mentions without a number.
void LogReader::damage(const std::string& id, Who who) {
    Pokemon& p = mon(who);
    const Who foe = activeOf(1 - who.side);
    auto isType = [&](Type t) {
        if (p.tera != Type::None) return p.tera == t;
        const SpeciesData& s = dex_.species(dex_.speciesIndex(p.species));
        return s.types[0] == t || s.types[1] == t;
    };
    const std::string of = foe.mon >= 0 ? "|[of] " + ident(foe) : "";
    if (id == "psn") {
        if (p.status == "tox") change(who, -100.0 / 16 * std::min(15, ++p.toxicTurns), "|[from] psn");
        else change(who, -100.0 / 8, "|[from] psn");
    } else if (id == "brn") change(who, -100.0 / 16, "|[from] brn");
    else if (id == "sandstorm" || id == "hail") change(who, -100.0 / 16, "|[from] " + id);
    else if (id == "stealthrock") {
        double times = 1;
        if (p.tera != Type::None && p.tera != Type::Stellar) times = dex_.effectiveness(Type::Rock, p.tera);
        else for (const Type t : dex_.species(dex_.speciesIndex(p.species)).types) if (t != Type::None) times *= dex_.effectiveness(Type::Rock, t);
        change(who, -12.5 * times, "|[from] Stealth Rock");
    } else if (id == "spikes") {
        static constexpr double kSpikes[] = {12.5, 12.5, 100.0 / 6, 25};
        change(who, -kSpikes[std::clamp(teams_[who.side].spikes, 0, 3)], "|[from] Spikes");
    } else if (id == "leechseed") {
        change(who, -12.5, "|[from] Leech Seed");
        if (foe.mon >= 0) change(foe, 12.5 * p.maxHp / mon(foe).maxHp, "|[silent]");
    } else if (id == "saltcure") change(who, isType(Type::Water) || isType(Type::Steel) ? -25 : -12.5, "|[from] Salt Cure");
    else if (id == "lifeorb") change(who, -10, "|[from] item: Life Orb");
    else if (id == "rockyhelmet") change(who, -100.0 / 6, "|[from] item: Rocky Helmet" + of);
    else if (id == "roughskin") {
        // The same sentence serves several abilities, and Spiky Shield. The line before it tells which.
        if (bracket_ == "aftermath") change(who, -25, "|[from] ability: Aftermath");
        else change(who, -12.5, bracket_.empty() ? "|[from] move: Spiky Shield" : "|[from] ability: " + bracket_ + of);
    } else if (id == "recoil") {
        const int move = dex_.moveIndex(teams_[who.side].lastMove);
        if (teams_[who.side].lastMove == "struggle") change(who, -25, "|[from] recoil");
        else if (foe.mon >= 0) change(who, -teams_[foe.side].lastLoss * mon(foe).maxHp / p.maxHp * (move >= 0 && dex_.move(move).recoil > 0 ? dex_.move(move).recoil : 1.0 / 3), "|[from] Recoil");
    } else if (id == "crash" || id == "mindblown") change(who, -50, "|[from] " + id);
    else if (id == "curse" || id == "nightmare") change(who, -25, "|[from] " + id);
    else if (id == "confusion") change(who, -10, "|[from] confusion");
    else change(who, -12.5, "|[from] " + id);
}

void LogReader::heal(const std::string& id, Who who) {
    Pokemon& p = mon(who);
    const std::string& move = teams_[who.side].lastMove;
    if (id == "leftovers" || id == "blacksludge") change(who, 100.0 / 16, "|[from] item: " + id);
    else if (id == "grassyterrain" || id == "ingrain" || id == "aquaring" || id == "shellbell") change(who, 100.0 / 16, "|[from] " + id);
    else if (id == "sitrusberry") change(who, 25);
    else if (id == "healingwish" || id == "lunardance") { p.status.clear(); change(who, 100, "|[from] move: Healing Wish"); }
    else if (id != "default") change(who, 25);
    // "X had its HP restored." After an ability in brackets it is that ability, otherwise the move.
    else if (bracket_ == "poisonheal") { p.toxicTurns++; change(who, 12.5, "|[from] ability: Poison Heal"); }
    else if (bracket_ == "icebody" || bracket_ == "raindish") change(who, 100.0 / 16, "|[from] ability: " + bracket_);
    else if (!bracket_.empty()) change(who, 25, "|[from] ability: " + bracket_);
    else if (move == "moonlight" || move == "morningsun" || move == "synthesis") change(who, weather_ == "sunnyday" ? 200.0 / 3 : weather_.empty() ? 50 : 25);
    else if (move == "shoreup") change(who, weather_ == "sandstorm" ? 200.0 / 3 : 50);
    else if (move == "lifedew" || move == "junglehealing") change(who, 25);
    else if (move == "rest") change(who, 100);
    else change(who, 50);
}

// ---------------------------------------------------------------- coming and going

void LogReader::upkeep() {
    if (upkeepDone_ || turn_ == 0) return;
    say("|upkeep");
    upkeepDone_ = true;
}

void LogReader::leave(int side) {
    const Who who = activeOf(side);
    if (who.mon < 0) return;
    Pokemon& p = mon(who);
    p.toxicTurns = 0;
    if (p.fainted) return;
    // Regenerator and Natural Cure work without a word. In OU, everybody who can have one of them does.
    std::string ability = p.ability;
    const int species = dex_.speciesIndex(p.species);
    if (ability.empty() && species >= 0)
        for (const std::string& a : dex_.species(species).abilities) if (a == "regenerator" || a == "naturalcure") ability = a;
    const Who foe = activeOf(1 - side);
    if (foe.mon >= 0 && !mon(foe).fainted && mon(foe).ability == "neutralizinggas") return;
    if (ability == "naturalcure") p.status.clear();
    if (ability == "regenerator" && p.hp < 100) { p.hp = std::min(100.0, p.hp + 100.0 / 3); p.confirmedHp = p.hp >= 100; }
}

void LogReader::switchIn(int side, const std::string& fullName, bool dragged) {
    if (!teamsDone_) finishTeams();
    const auto [nickname, species] = splitFullName(fullName);
    Team& team = teams_[side];
    if (team.active >= 0 && team.mons[static_cast<size_t>(team.active)].fainted) upkeep();   // replacements come after the end of the turn
    leave(side);
    int found = -1;
    for (size_t i = 0; i < team.mons.size() && found < 0; i++) if (baseOf(team.mons[i].species) == baseOf(species)) found = static_cast<int>(i);
    if (found < 0) {
        if (side == 0) teamFits_ = false;
        team.mons.emplace_back();
        found = static_cast<int>(team.mons.size()) - 1;
    }
    Pokemon& p = team.mons[static_cast<size_t>(found)];
    if (side == 1) {
        // Typical training: some points in HP.
        const SpeciesData& data = dex_.species(dex_.speciesIndex(species));
        p.maxHp = 2 * data.stats[0] + 31 + 110 + 32;
    }
    p.name = nickname;
    p.species = species;
    p.seen = true;
    team.active = found;
    team.lastMove.clear();
    charging_[side] = false;
    choppedTurn_[side] = 0;
    if (side == 0) pivot_ = false;
    started_ = true;
    say(std::string(dragged ? "|drag|" : "|switch|") + ident({side, found}) + "|" + dex_.species(dex_.speciesIndex(species)).name + "|" + condition({side, found}));
}

void LogReader::teamLine(const std::string& line) {
    teamNext_ = false;
    header_.push_back(line);
    if (header_.size() == 2) finishTeams();
}

// Which of the two teams is the player's? The one that fits the team they gave us.
void LogReader::finishTeams() {
    teamsDone_ = true;
    if (header_.size() < 2) return;                     // no team preview in the text: learn the others as they appear
    std::array<std::vector<std::string>, 2> lists;
    std::array<int, 2> common{};
    for (int i = 0; i < 2; i++)
        for (const std::string& name : splitString(header_[static_cast<size_t>(i)], '/')) {
            const std::string id = speciesId(name);     // "Zamazenta-*" hides which forme it is
            if (id.empty()) continue;
            lists[i].push_back(id);
            for (const Pokemon& own : teams_[0].mons) common[i] += baseOf(own.species) == baseOf(id);
        }
    const int mine = common[1] > common[0] ? 1 : 0;
    if (common[mine] < static_cast<int>(teams_[0].mons.size()) || lists[mine].size() != teams_[0].mons.size()) teamFits_ = false;
    for (const Pokemon& own : teams_[0].mons) say("|poke|p1|" + own.species + "|");
    for (const std::string& id : lists[1 - mine]) {
        Pokemon p;
        p.species = id;
        p.name = id;
        teams_[1].mons.push_back(p);
        say("|poke|p2|" + id + "|");
    }
}

// ---------------------------------------------------------------- lines

std::vector<std::string> LogReader::read(const std::string& original) {
    out_.clear();
    std::string line = original;
    while (!line.empty() && std::isspace(static_cast<unsigned char>(line.back()))) line.pop_back();
    size_t start = 0;
    while (start < line.size() && std::isspace(static_cast<unsigned char>(line[start]))) start++;
    line.erase(0, start);
    if (line.empty() || over_) return {};

    if (teamNext_) { teamLine(line); return out_; }
    static const std::string teamHeader = "'s team:";
    if (!started_ && line.size() > teamHeader.size() && line.compare(line.size() - teamHeader.size(), teamHeader.size(), teamHeader) == 0) { teamNext_ = true; return {}; }

    Gaps gaps;
    const BattleText::Sentence* sentence = text_.match(line, [this](const std::string& gap, const std::string& text) { return acceptable(gap, text); }, gaps);
    if (!sentence) {
        if (started_) unknown_.push_back(line);
        return {};
    }
    atTurn_ = false;
    const std::string bracket = bracket_;
    apply(*sentence, gaps);
    if (bracket == bracket_ && sentence->kind != "abilityActivation") bracket_.clear();   // it only explains one line
    return out_;
}

void LogReader::apply(const BattleText::Sentence& sentence, const Gaps& gaps) {
    const std::string &kind = sentence.kind, &id = sentence.id;
    auto gap = [&](const char* name) { auto it = gaps.find(name); return it == gaps.end() ? std::string() : it->second; };
    const Who who = find(gap("POKEMON")), source = find(gap("SOURCE")), target = find(gap("TARGET"));
    const std::string subject = who.ok() ? ident(who) : "", item = gap("ITEM"), move = gap("MOVE");
    auto starts = [&](const char* text) { return kind.rfind(text, 0) == 0; };

    // --- the course of the battle
    if (kind == "turn") {
        upkeep();
        turn_ = std::atoi(gap("NUMBER").c_str());
        atTurn_ = true;
        upkeepDone_ = pivot_ = stalled_[0] = stalled_[1] = false;
        mover_ = -1;
        for (int side = 0; side < 2; side++)          // it lasts two turns and ends without a word
            if (choppedTurn_[side] && turn_ >= choppedTurn_[side] + 2) { choppedTurn_[side] = 0; say("|-end|" + ident(activeOf(side)) + "|Throat Chop"); }
        say("|turn|" + gap("NUMBER"));
        return;
    }
    if (kind == "startBattle") { if (!teamsDone_) finishTeams(); return; }
    if (kind == "winBattle" || kind == "tieBattle") { over_ = true; return; }
    if (kind == "switchIn" || kind == "switchInOwn") { switchIn(kind == "switchIn" ? 1 : 0, gap("FULLNAME"), false); return; }
    if (kind == "drag") {
        // The sentence doesn't say whose it is. Usually the last move did it, to the other side.
        const std::string base = baseOf(splitFullName(gap("FULLNAME")).second);
        auto has = [&](int side) { return std::any_of(teams_[side].mons.begin(), teams_[side].mons.end(), [&](const Pokemon& p) { return baseOf(p.species) == base && !p.fainted; }); };
        int side = mover_ >= 0 ? 1 - mover_ : 0;
        if (!has(side) && has(1 - side)) side = 1 - side;
        switchIn(side, gap("FULLNAME"), true);
        return;
    }
    if (kind == "switchOut" || kind == "switchOutOwn") return;     // the arrival that follows says it all
    if (kind == "faint") {
        if (who.side == 0) pivot_ = false;
        say("|faint|" + subject);
        mon(who).fainted = true;
        mon(who).hp = 0;
        return;
    }
    if (kind == "abilityActivation") {
        bracket_ = toId(gap("ABILITY"));
        bracketOwner_ = who;
        const int species = dex_.speciesIndex(mon(who).species);
        const auto& own = dex_.species(species).abilities;
        if (std::find(own.begin(), own.end(), bracket_) != own.end()) mon(who).ability = bracket_;
        say("|-ability|" + subject + "|" + gap("ABILITY"));
        return;
    }

    // --- moves
    if (kind == "move") {
        if (move.empty()) return;
        mover_ = who.ok() ? who.side : mover_;
        const int index = dex_.moveIndex(toId(move));
        if (id != "default") {                          // called by another move or ability
            if (who.ok()) say("|move|" + subject + "|" + move + "||[from] " + id);
            return;
        }
        const MoveData& data = dex_.move(index);
        // The page doesn't say when Sleep Talk picked the move, or when it is the second half of one
        // that began last turn. Neither costs PP.
        Team& team = teams_[who.side];
        const std::string before = team.lastMove;
        if (before == "sleeptalk" && slept_ && team.lastTurn == turn_) { say("|move|" + subject + "|" + move + "||[from] move: Sleep Talk"); return; }
        const bool goesOn = before == data.id && (charging_[who.side] || data.selfVol == Vol::LockedMove);
        charging_[who.side] = false;
        team.lastTurn = turn_;
        slept_ = data.id == "sleeptalk";
        team.lastMove = data.id;
        teams_[1 - who.side].lastLoss = 0;
        if (toId(move) == "wish") teams_[who.side].wish = true;
        if (who.side == 0) pivot_ = data.pivot > 0;
        say("|move|" + subject + "|" + move + (goesOn ? "||[from] lockedmove" : ""));
        return;
    }
    if (kind == "cant" || kind == "cantNoMove") { if (who.ok()) say("|cant|" + subject + "|" + id); return; }
    if (kind == "prepare") { if (who.ok()) { charging_[who.side] = true; say("|-prepare|" + subject + "|" + id); } return; }
    if (starts("fail") || starts("miss") || starts("immune") || kind == "noTarget") {
        // The move did nothing, so a U-turn doesn't bring anybody back either.
        if (mover_ == 0 && !starts("failNoStat") && id == "default") pivot_ = false;
        return;
    }
    if (starts("terastallize")) {
        mon(who).tera = typeFromName(gap("TYPE"));
        // Ogerpon changes forme at the same time, and the log doesn't mention it.
        const std::string masked = mon(who).species + "tera";
        say("|-terastallize|" + subject + "|" + gap("TYPE"));
        if (dex_.speciesIndex(masked) >= 0) { mon(who).species = masked; say("|detailschange|" + subject + "|" + dex_.species(dex_.speciesIndex(masked)).name); }
        return;
    }

    // --- HP
    if (kind == "damagePercentage") {
        const double lost = std::atof(gap("PERCENTAGE").c_str());
        teams_[who.side].lastLoss = std::min(lost, mon(who).hp);
        change(who, -lost, "", true);
        if (mover_ == 1 - who.side && teams_[mover_].lastMove == "throatchop") { say("|-start|" + subject + "|Throat Chop"); choppedTurn_[who.side] = turn_; }
        return;
    }
    if (kind == "damageFromPartialTrapping") { change(who, -12.5, "|[from] move: " + move + "|[partiallytrapped]"); return; }
    if (starts("damageFrom")) { damage("item", who); return; }
    if (kind == "damage") {
        if (id == "confusion") { if (confused_.ok()) damage(id, confused_); }
        else if (who.ok()) damage(id, who);
        return;
    }
    if (kind == "healFromEffect") { heal(toId(gap("EFFECT")), who); return; }
    if (kind == "heal") {
        if (id == "drain") {                            // {SOURCE} lost the HP, the other one gains it
            const Who gains = activeOf(1 - source.side);
            const int index = dex_.moveIndex(teams_[gains.side].lastMove);
            const double part = index >= 0 && dex_.move(index).drain > 0 ? dex_.move(index).drain : 0.5;
            if (gains.mon >= 0) change(gains, teams_[source.side].lastLoss * part * mon(source).maxHp / mon(gains).maxHp, "|[from] drain|[of] " + ident(source));
        } else if (id == "wish") {
            Who wisher = named(gap("NICKNAME"), 0);
            if (!wisher.ok() || (!teams_[0].wish && teams_[1].wish)) wisher = named(gap("NICKNAME"), 1);
            if (!wisher.ok()) return;
            teams_[wisher.side].wish = false;
            const Who gains = activeOf(wisher.side);
            change(gains, 50 * mon(wisher).maxHp / mon(gains).maxHp, "|[from] move: Wish");
        } else if (id == "revivalblessing") {
            mon(who).fainted = false;
            mon(who).hp = 50;
            say("|-heal|" + ident(who) + "|50/100");
        } else if (who.ok()) heal(id, who);
        return;
    }

    // --- status
    static const char* const statuses[] = {"brn", "par", "psn", "tox", "slp", "frz"};
    if (std::find(std::begin(statuses), std::end(statuses), id) != std::end(statuses) && who.ok()) {
        if (starts("start")) {
            mon(who).status = id;
            mon(who).toxicTurns = 0;
            say("|-status|" + subject + "|" + id + (kind == "startFromRest" ? "|[from] move: Rest" : kind == "startFromItem" ? "|[from] item: " + item : ""));
            if (kind == "startFromRest") { mon(who).hp = 100; mon(who).confirmedHp = true; say("|-heal|" + subject + "|" + condition(who) + "|[silent]"); }
        } else if (starts("end")) {
            say("|-curestatus|" + subject + "|" + id);
            mon(who).status.clear();
        }
        return;
    }
    if (id == "naturalcure" && who.ok()) { say("|-curestatus|" + subject + "|" + mon(who).status + "|[from] ability: Natural Cure"); mon(who).status.clear(); return; }
    if ((id == "healbell" || id == "aromatherapy") && mover_ >= 0) {
        for (Pokemon& p : teams_[mover_].mons) p.status.clear();
        say("|-cureteam|" + ident(activeOf(mover_)));
        return;
    }

    // --- stat changes
    if (starts("boost") || starts("unboost")) {
        if (!who.ok() || starts("unboost") ? !who.ok() || gap("STAT").empty() : false) return;
        if (id == "bellydrum") { say("|-setboost|" + subject + "|atk|6"); return; }
        if (id == "angerpoint") { say("|-setboost|" + subject + "|atk|6"); return; }
        static const std::map<std::string, std::string> masks = {{"embodyaspectcornerstone", "def"}, {"embodyaspecthearthflame", "atk"}, {"embodyaspectteal", "spe"}, {"embodyaspectwellspring", "spd"}};
        const auto mask = masks.find(id);
        if (mask != masks.end()) { say("|-boost|" + subject + "|" + mask->second + "|1"); return; }
        if (gap("STAT").empty()) return;
        const std::string by = kind.find('0') != std::string::npos ? "0" : kind.find('2') != std::string::npos ? "2" : kind.find('3') != std::string::npos ? "3" : "1";
        say(std::string(starts("un") ? "|-unboost|" : "|-boost|") + subject + "|" + kStats.at(gap("STAT")) + "|" + by);
        return;
    }
    if (kind == "clearAllBoost" || id == "haze") { say("|-clearallboost"); return; }
    if (kind == "clearBoost") { say("|-clearboost|" + ident(who.ok() ? who : activeOf(source.ok() ? 1 - source.side : 0))); return; }
    if (kind == "invertBoost") { say("|-invertboost|" + subject); return; }
    if (kind == "copyBoost") { say("|-copyboost|" + subject + "|" + ident(target)); return; }
    if (kind == "swapBoost") { say("|-swapboost|" + subject); return; }

    // --- items
    if (kind == "takeItem") {
        if (source.ok()) say("|-enditem|" + ident(source) + "|" + item);
        say("|-item|" + subject + "|" + item);
        return;
    }
    if (kind == "addItem") { say("|-item|" + subject + "|" + item); return; }
    if (kind == "eatItem" || kind == "eatItemWeaken" || kind == "activateItem" || kind == "activateWeaken" || kind == "removeItem" || kind == "useGem") {
        const Who loser = who.ok() ? who : source.ok() ? activeOf(1 - source.side) : activeOf(std::max(0, mover_));
        say("|-enditem|" + ident(loser) + "|" + item);
        return;
    }
    if (starts("endFromItem") && who.ok()) say("|-enditem|" + subject + "|" + item);
    if (id == "frisk" && target.ok()) { say("|-item|" + ident(target) + "|" + item + "|[from] ability: Frisk"); return; }
    if (id == "poltergeist" && who.ok()) { say("|-item|" + subject + "|" + item); return; }
    static const char* const usedUp[] = {"airballoon", "focussash", "whiteherb", "ejectbutton", "ejectpack", "redcard", "powerherb"};
    if (std::find(std::begin(usedUp), std::end(usedUp), id) != std::end(usedUp) && who.ok()) {
        say(std::string(starts("start") ? "|-item|" : "|-enditem|") + subject + "|" + id);
        if (id == "whiteherb") say("|-clearnegativeboost|" + subject);
        if (id == "ejectbutton" && who.side == 0) pivot_ = true;
        return;
    }

    // --- both sides of the field
    if (weatherFromId(id) != Weather::None) {
        if (starts("start")) { weather_ = id; say("|-weather|" + id); }
        else if (starts("end")) { weather_.clear(); say("|-weather|none"); }
        return;
    }
    if (terrainFromId(id) != Terrain::None || id == "trickroom") {
        if (starts("start")) say("|-fieldstart|" + id);
        else if (starts("end")) say("|-fieldend|" + id);
        return;
    }
    if (id == "courtchange") { std::swap(teams_[0].spikes, teams_[1].spikes); say("|-swapsideconditions"); return; }
    if (!gap("TEAM").empty() && (starts("start") || starts("end"))) {
        const int side = sameName(gap("TEAM"), "your team") ? 0 : 1;
        if (id == "spikes") teams_[side].spikes = starts("start") ? std::min(3, teams_[side].spikes + 1) : 0;
        say(std::string(starts("start") ? "|-sidestart|" : "|-sideend|") + (side ? "p2: x|" : "p1: x|") + id);
        return;
    }

    if (id == "painsplit") {
        const Who a = activeOf(0), b = activeOf(1);
        if (a.mon < 0 || b.mon < 0) return;
        const double each = (mon(a).hp * mon(a).maxHp + mon(b).hp * mon(b).maxHp) / 200;   // points
        for (const Who x : {a, b}) {
            mon(x).hp = std::clamp(100 * each / mon(x).maxHp, 0.4, 100.0);
            mon(x).confirmedHp = false;
            say("|-sethp|" + ident(x) + "|" + condition(x));
        }
        return;
    }

    // --- conditions of one Pokemon
    if (id == "confusion") confused_ = who.ok() ? who : confused_;
    if (id == "futuresight" || id == "doomdesire") {
        if (who.ok()) say("|-start|" + subject + "|" + id);
        else if (target.ok()) { say("|-end|" + ident(target) + "|" + id); teams_[target.side].lastLoss = 0; }
        return;
    }
    if (id == "stancechange") {
        for (int side = 0; side < 2; side++) {
            const Who active = activeOf(side);
            if (active.mon >= 0 && baseOf(mon(active).species) == "aegislash") say("|-formechange|" + ident(active) + "|" + (kind == "transform" ? "Aegislash-Blade" : "Aegislash"));
        }
        return;
    }
    if (kind == "transform" && id == "transform" && who.ok()) { say("|-transform|" + subject + "|" + ident(activeOf(1 - who.side))); return; }
    if (id == "illusion" && who.ok()) {
        // The one we saw was a Zoroark. What it lost belongs to Zoroark.
        Team& team = teams_[who.side];
        for (size_t i = 0; i < team.mons.size(); i++) {
            Pokemon& p = team.mons[i];
            if (p.species.rfind("zoroark", 0) != 0) continue;
            std::swap(p.hp, mon(who).hp);
            std::swap(p.status, mon(who).status);
            if (!p.seen) p.name = dex_.species(dex_.speciesIndex(p.species)).name;
            p.seen = true;
            team.active = static_cast<int>(i);
            say("|replace|" + ident(activeOf(who.side)) + "|" + dex_.species(dex_.speciesIndex(p.species)).name + "|" + condition(activeOf(who.side)));
            break;
        }
        return;
    }
    if (!who.ok()) {
        if (id == "bugbite" || id == "perishsong") return;
        return;
    }
    if (id == "supremeoverlord") {
        const auto& mons = teams_[who.side].mons;
        const long fallen = std::count_if(mons.begin(), mons.end(), [](const Pokemon& p) { return p.fainted; });
        say("|-start|" + subject + "|fallen" + std::to_string(std::min(5L, fallen)));
        return;
    }
    if (kind == "typeChange" || kind == "typeChangeFromEffect") {
        if (!gap("TYPE").empty()) say("|-start|" + subject + "|typechange|" + gap("TYPE"));
        return;
    }
    if (id == "perishsong") { say("|-start|" + subject + "|perish" + gap("NUMBER")); return; }
    if (id == "protosynthesis" || id == "quarkdrive") {
        if (kind == "activateFromItem") { say("|-enditem|" + subject + "|Booster Energy"); }
        else if (starts("start")) say("|-start|" + subject + "|" + id + kStats.at(gap("STAT")));
        else if (starts("end")) say("|-end|" + subject + "|" + id);
        return;
    }
    if (id == "protect" || id == "endure") {
        // Said when it goes up and again for each move it stops. Only the first counts.
        if (mover_ == who.side && !stalled_[who.side]) {
            stalled_[who.side] = true;
            say("|-singleturn|" + subject + "|" + teams_[who.side].lastMove);
        } else if (mover_ == 0) pivot_ = false;
        return;
    }
    const int asMove = dex_.moveIndex(id);
    const bool traps = asMove >= 0 && dex_.move(asMove).vol == Vol::PartialTrap;
    if (id == "shedtail" && kind == "start") { say("|-start|" + subject + "|substitute"); return; }
    if (starts("start")) say(std::string(traps ? "|-activate|" : id == "roost" ? "|-singleturn|" : "|-start|") + subject + "|" + id + (move.empty() ? "" : "|" + move));
    else if (starts("end")) {
        const std::string effect = id == "default" ? toId(gap("EFFECT")) : id;
        const int trap = dex_.moveIndex(effect);
        say("|-end|" + subject + "|" + effect + (trap >= 0 && dex_.move(trap).vol == Vol::PartialTrap ? "|[partiallytrapped]" : ""));
    } else if (kind == "activate" && id != "default") say("|-activate|" + subject + "|" + id);
}

LogReader::Waiting LogReader::waiting() const {
    if (over_) return Waiting::Over;
    if (!started_) return teamsDone_ && header_.size() == 2 ? Waiting::Lead : Waiting::Nothing;
    const Team& own = teams_[0];
    if (own.active >= 0 && own.mons[static_cast<size_t>(own.active)].fainted) return Waiting::Replacement;
    if (atTurn_) return Waiting::Move;
    if (pivot_) return Waiting::Pivot;
    return Waiting::Nothing;
}
