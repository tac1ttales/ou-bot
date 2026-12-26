#include "advisor.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

#include "teams.h"

using Waiting = LogReader::Waiting;

static std::string percent(double part) { return std::to_string(static_cast<int>(std::lround(100 * part))) + "%"; }

static std::string trimmed(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) a++;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) b--;
    return s.substr(a, b - a);
}
static bool endsWith(const std::string& s, const std::string& end) { return s.size() > end.size() && s.compare(s.size() - end.size(), end.size(), end) == 0; }
// "Turn 12" -> 12, anything else -> 0
static int turnOf(const std::string& line) {
    if (line.rfind("Turn ", 0) != 0 || line.size() > 9 || line.find_first_not_of("0123456789", 5) != std::string::npos) return 0;
    return std::atoi(line.c_str() + 5);
}

std::vector<FullSet> readPastedTeam(const Dex& dex, const std::string& text) {
    std::string clean;
    for (const std::string& raw : splitString(text, '\n')) {
        const std::string line = trimmed(raw);
        if (line.rfind("===", 0) != 0) clean += line + "\n";      // "=== [gen9ou] My team ==="
    }
    std::vector<FullSet> team = parseTeam(clean);
    if (team.empty() || team.size() > 6) throw std::runtime_error("that doesn't look like a team");
    for (FullSet& set : team) {
        const int species = dex.speciesIndex(set.species);
        if (species < 0) throw std::runtime_error("unknown Pokemon in the team: " + set.species);
        if (set.moves.empty()) throw std::runtime_error(dex.species(species).name + " has no moves. Copy the whole team with Import/Export in the Teambuilder");
        for (const std::string& move : set.moves) if (dex.moveIndex(move) < 0) throw std::runtime_error("unknown move on " + dex.species(species).name + ": " + move);
        if (set.tera == Type::None) set.tera = dex.species(species).types[0];   // what Showdown does
        if (set.ability.empty()) set.ability = dex.species(species).abilities[0];
    }
    return team;
}

Advisor::Advisor(const Simulator& sim, const SetPredictor& sets, const BattleText& text, std::vector<FullSet> team, const SearchOptions& options)
    : sim_(sim), sets_(sets), text_(text), team_(std::move(team)), options_(options), rng_(options.seed) { forget(); }

void Advisor::forget() {
    lines_.clear();
    hp_.clear();
    replay();
}

// ---------------------------------------------------------------- pasted text

std::string Advisor::paste(const std::string& text) {
    std::vector<std::string> fresh;
    for (const std::string& raw : splitString(text, '\n')) {
        const std::string line = trimmed(raw);
        if (!line.empty()) fresh.push_back(line);
    }
    if (fresh.empty()) return "";

    // Everything on the page: the battle's log starts at the last pair of team lists.
    const std::vector<std::string> all = fresh;
    std::vector<size_t> headers;
    for (size_t i = 0; i < fresh.size(); i++) if (endsWith(fresh[i], "'s team:")) headers.push_back(i);
    std::string warning;
    if (headers.size() >= 2) {
        const size_t start = headers[headers.size() - 2];
        // Another battle than the one before? Then the old HP values mean nothing.
        const std::vector<std::string> log(fresh.begin() + static_cast<long>(start), fresh.end());
        if (lines_.size() < 4 || log.size() < 4 || !std::equal(lines_.begin(), lines_.begin() + 4, log.begin())) hp_.clear();
        lines_ = log;
        const std::vector<std::string> before(fresh.begin(), fresh.begin() + static_cast<long>(start));
        replay();
        useScreen(before, all);
    } else {
        // Only a part. It may repeat lines that we have.
        int first = 0, position = 0;
        for (size_t i = 0; i < fresh.size() && !first; i++) if ((first = turnOf(fresh[i])) > 0) position = static_cast<int>(i);
        const auto known = std::find_if(lines_.begin(), lines_.end(), [&](const std::string& line) { return first > 0 && turnOf(line) == first; });
        if (known != lines_.end() && position <= known - lines_.begin() && std::equal(fresh.begin(), fresh.begin() + position, known - position)) {
            lines_.erase(known - position, lines_.end());
        } else if (fresh.size() >= 2 && lines_.size() >= fresh.size() && std::equal(fresh.begin(), fresh.end(), lines_.end() - static_cast<long>(fresh.size()))) {
            fresh.clear();                               // the same text twice
        }
        const int before = reader_->turn();
        if (first > before + 1 && !fresh.empty()) warning = "Something is missing between turn " + std::to_string(before) + " and turn " + std::to_string(first) + ". Copy the whole page to fix that.";
        lines_.insert(lines_.end(), fresh.begin(), fresh.end());
        replay();
    }
    if (!reader_->ownTeamFits()) warning = "This battle shows another team than the one you gave me. Type team to paste the right one.";
    return warning;
}

// The page also shows the real HP of the two active Pokemon. A copy of the whole page has it.
void Advisor::useScreen(const std::vector<std::string>& before, const std::vector<std::string>& all) {
    if (waiting() != Waiting::Move) return;              // otherwise the picture may still be moving
    std::array<double, 2> real{};
    for (int side = 0; side < 2; side++) {
        const LogReader::Team& team = reader_->team(side);
        const LogReader::Team& other = reader_->team(1 - side);
        if (team.active < 0 || other.active < 0) return;
        const std::string& name = team.mons[static_cast<size_t>(team.active)].name;
        if (name == other.mons[static_cast<size_t>(other.active)].name) continue;   // can't tell them apart
        for (size_t i = 0; i + 1 < before.size(); i++)
            if (before[i] == name && before[i + 1].size() <= 4 && before[i + 1].back() == '%') real[side] = std::atof(before[i + 1].c_str());
    }
    // "What will Great Tusk do? HP 291/434"
    for (const std::string& line : all) {
        const size_t at = line.rfind("? HP ");
        int hp = 0, max = 0;
        if (line.rfind("What will ", 0) == 0 && at != std::string::npos && std::sscanf(line.c_str() + at + 5, "%d/%d", &hp, &max) == 2 && max > 0) real[0] = 100.0 * hp / max;
    }
    if (real[0] <= 0 && real[1] <= 0) return;
    hp_[reader_->turn()] = real;
    replay();
}

std::string Advisor::setHp(int side, double value) {
    if (waiting() != Waiting::Move) return "HP can only be corrected at the start of a turn.";
    if (value <= 0 || value > 100) return "Use a percentage from 1 to 100.";
    hp_[reader_->turn()][static_cast<size_t>(side)] = value;
    replay();
    return "";
}

void Advisor::replay() {
    reader_ = std::make_unique<LogReader>(sim_.dex(), text_, team_);
    view_ = std::make_unique<BattleView>(sim_.dex());
    view_->setOwnTeam(team_);
    refreshRequest();
    for (const std::string& line : lines_) {
        for (const std::string& said : reader_->read(line)) view_->handleLine(said);
        if (waiting() != Waiting::Move || !turnOf(line)) continue;
        const auto real = hp_.find(reader_->turn());
        if (real != hp_.end())
            for (int side = 0; side < 2; side++)
                if (real->second[static_cast<size_t>(side)] > 0) view_->handleLine(reader_->setHp(side, real->second[static_cast<size_t>(side)]));
        // Who moves first next turn then says something about their speed.
        refreshRequest();
        if (reader_->team(0).active >= 0 && reader_->team(1).active >= 0) view_->rememberSpeeds(view_->sampleWorld(sets_, rng_));
    }
    refreshRequest();
}

// BattleView wants the server's description of our own side, so write one. The names of moves
// and Pokemon come from our own data, except nicknames, which need care with quotes.
static std::string quoted(const std::string& text) {
    std::string out = "\"";
    for (const char c : text) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out + "\"";
}

void Advisor::refreshRequest() {
    const Dex& dex = sim_.dex();
    const LogReader::Team& own = reader_->team(0);
    const Waiting now = waiting();
    static const char* const names[] = {"atk", "def", "spa", "spd", "spe"};
    std::string pokemon, active;
    bool gimmickUsed = false;
    // The active one comes first, as in the server's own requests.
    std::vector<size_t> order;
    if (own.active >= 0) order.push_back(static_cast<size_t>(own.active));
    for (size_t i = 0; i < own.mons.size(); i++) if (static_cast<int>(i) != own.active) order.push_back(i);
    for (const size_t i : order) {
        const LogReader::Pokemon& p = own.mons[i];
        FullSet set;
        for (const FullSet& s : team_) if (dex.species(dex.speciesIndex(s.species)).base == dex.species(dex.speciesIndex(p.species)).base) set = s;
        if (set.species.empty()) continue;               // not in the team they gave us
        set.species = p.species;
        // Its item may have been used, knocked off or swapped.
        for (const SeenMon& seen : view_->side(0).mons)
            if (seen.revealed && seen.name == p.name) set.item = seen.seen.itemGone ? "" : seen.seen.item.empty() ? set.item : seen.seen.item;
        const Mon mon = buildMon(dex, set);
        gimmickUsed |= p.tera != Type::None;
        const int hp = p.fainted ? 0 : std::max(1, static_cast<int>(std::lround(p.hp / 100 * mon.maxhp)));
        pokemon += (pokemon.empty() ? "" : ",") + std::string("{\"ident\":") + quoted("p1: " + p.name) + ",\"details\":" + quoted(dex.species(dex.speciesIndex(p.species)).name) +
                   ",\"condition\":\"" + (p.fainted ? "0 fnt" : std::to_string(hp) + "/" + std::to_string(mon.maxhp) + (p.status.empty() ? "" : " " + p.status)) + "\",\"active\":" +
                   (static_cast<int>(i) == own.active ? "true" : "false") + ",\"stats\":{";
        for (int k = 0; k < 5; k++) pokemon += (k ? ",\"" : "\"") + std::string(names[k]) + "\":" + std::to_string(mon.stats[static_cast<size_t>(k)]);
        pokemon += "},\"moves\":[";
        for (size_t k = 0; k < set.moves.size(); k++) pokemon += (k ? "," : "") + quoted(set.moves[k]);
        pokemon += "],\"baseAbility\":" + quoted(set.ability) + ",\"ability\":" + quoted(set.ability) + ",\"item\":" + quoted(set.item) + ",\"teraType\":" + quoted(typeName(set.tera)) +
                   ",\"terastallized\":" + quoted(p.tera == Type::None ? "" : typeName(p.tera)) + "}";
        if (static_cast<int>(i) == own.active)
            for (size_t k = 0; k < set.moves.size(); k++) {
                const MoveData& move = dex.move(dex.moveIndex(set.moves[k]));
                active += (k ? ",{\"move\":" : "{\"move\":") + quoted(move.name) + ",\"id\":" + quoted(move.id) + "}";
            }
    }
    std::string json = "{\"side\":{\"id\":\"p1\",\"pokemon\":[" + pokemon + "]}";
    if (now == Waiting::Lead) json += ",\"teamPreview\":true";
    if (now == Waiting::Replacement || now == Waiting::Pivot) json += ",\"forceSwitch\":[true]";
    if (now == Waiting::Move && !active.empty()) {
        json += ",\"active\":[{\"moves\":[" + active + "]";
        for (const FullSet& s : team_) if (!gimmickUsed && own.active >= 0 && dex.species(dex.speciesIndex(s.species)).base == dex.species(dex.speciesIndex(own.mons[static_cast<size_t>(own.active)].species)).base) json += ",\"canTerastallize\":" + quoted(typeName(s.tera));
        json += "}]";
    }
    view_->setRequest(Json::parse(json + "}"));
}

// ---------------------------------------------------------------- advice

std::string Advisor::situation() const {
    std::string out;
    for (int side = 0; side < 2; side++) {
        const LogReader::Team& team = reader_->team(side);
        if (team.active < 0) return "";
        const LogReader::Pokemon& p = team.mons[static_cast<size_t>(team.active)];
        out += (side ? "   Them: " : "You: ") + p.name + (p.fainted ? " (fainted)" : (p.confirmedHp ? " " : " about ") + percent(p.hp / 100)) + (p.status.empty() || p.fainted ? "" : " " + p.status);
        out += ", " + std::to_string(std::count_if(team.mons.begin(), team.mons.end(), [](const LogReader::Pokemon& m) { return !m.fainted; })) + " left";
    }
    return out;
}

// The server would leave out moves that are blocked, by a Choice item or Encore for example.
// We have no server here, so ask our own simulator.
std::vector<BattleView::Option> Advisor::options() {
    const std::vector<BattleView::Option> all = view_->options();
    if (waiting() != Waiting::Move) return all;
    std::array<bool, Choice::kCodes> legal{};
    // Whether we are trapped can depend on their hidden ability, so ask in several worlds.
    for (int i = 0; i < 8; i++) for (const Choice c : sim_.legalChoices(view_->sampleWorld(sets_, rng_), 0)) legal[c.code] = true;
    std::vector<BattleView::Option> out;
    for (const auto& option : all) if (legal[option.choice.code]) out.push_back(option);
    return out.empty() ? all : out;
}

Advice Advisor::advise() {
    const Waiting now = waiting();
    if (now == Waiting::Nothing || now == Waiting::Over) throw std::runtime_error("there is nothing to decide now");
    if (reader_->team(1).mons.empty()) throw std::runtime_error("the other team isn't in the text. Copy the whole page");
    const auto choices = options();
    Advice advice;
    advice.title = now == Waiting::Lead ? "Before the battle" : now == Waiting::Move ? "Turn " + std::to_string(reader_->turn()) : "Who comes in";
    if (choices.size() == 1) {
        advice.ideas.push_back({choices[0].label, 0.5, 1});
        advice.reasons.push_back("It is the only choice you have.");
        return advice;
    }
    SearchOptions o = options_;
    o.seed = rng_.next();
    for (const auto& option : choices) o.rootChoices.push_back(option.choice);
    if (options_.frameworks) view_->studyTeam(*options_.frameworks);
    if (now == Waiting::Move) {                  // only when both choose at the same time
        view_->expectation().update(options_, view_->theirPlay());
        view_->expectation().guide(o, sim_, view_->theirPast());
    }
    view_->followHabits = options_.surprises;
    view_->studyClues(sets_, rng_, {options_.readDamage, options_.surprises});
    const SearchResult result = search(sim_, [&](Rng& rng) { return view_->sampleWorld(sets_, rng); }, o);
    if (now == Waiting::Move) view_->expectation().expect(o, sim_, view_->theirPast(), result);
    for (const ActionResult& action : result.actions)
        for (const auto& option : choices)
            if (option.choice == action.choice) { advice.ideas.push_back({option.label, action.value, action.share}); break; }
    if (advice.ideas.empty()) throw std::runtime_error("the search found nothing to do");
    advice.reasons = explain(result, result.actions[0].choice);
    return advice;
}

// What a move without damage is for, in a few words. "" when there is nothing simple to say.
static std::string purpose(const MoveData& move) {
    switch (move.sideCond) {
        case SideCond::StealthRock: case SideCond::Spikes: return "damages Pokemon that switch in later";
        case SideCond::ToxicSpikes: return "poisons Pokemon on the ground that switch in later";
        case SideCond::StickyWeb: return "slows Pokemon on the ground that switch in later";
        case SideCond::Reflect: return "weakens their physical moves for some turns";
        case SideCond::LightScreen: return "weakens their special moves for some turns";
        case SideCond::AuroraVeil: return "weakens all their attacks for some turns";
        case SideCond::Tailwind: return "doubles your team's speed for some turns";
        default: break;
    }
    if (move.stalling) return "protects you this turn";
    if (move.healingWish) return "gives up this Pokemon to heal the next one";
    if (move.heal > 0) return "restores your HP";
    if (move.status == Status::Burn) return "burns the target, which halves its physical damage";
    if (move.status == Status::Paralysis) return "paralyzes the target, which halves its speed";
    if (move.status == Status::Poison || move.status == Status::Toxic) return "poisons the target, so it loses HP every turn";
    if (move.vol == Vol::Taunt) return "stops the target from using moves without damage";
    if (move.vol == Vol::Encore) return "forces the target to repeat its last move";
    if (move.vol == Vol::Substitute) return "makes a decoy that takes hits for you";
    if (move.vol == Vol::LeechSeed) return "drains the target's HP every turn";
    if (move.forceSwitch) return "forces the target out";
    if (move.trickRoom) return "lets the slower Pokemon move first for some turns";
    const Boosts& boosts = move.targetsSelf ? move.boosts : move.selfBoosts;
    if (std::any_of(boosts.begin(), boosts.end(), [](int b) { return b > 0; })) return "raises your stats";
    return "";
}

namespace {
// Damage of one move in many worlds, as fractions of the target's full HP.
struct Damage {
    std::vector<double> rolls;
    int knockouts = 0;          // how many of them take all the HP that is left
    double total = 0;

    void add(const Dex& dex, const State& s, int attacker, const MoveData& move) {
        const Mon& target = s.sides[1 - attacker].mon();
        const DamageResult result = calcDamage(dex, s, attacker, move);
        const double hits = (move.minHits + move.maxHits) / 2.0;
        for (const int roll : {85, 89, 93, 96, 100}) {
            const double damage = result.at(roll) * hits;
            rolls.push_back(std::min(1.0, damage / target.maxhp));
            total += rolls.back();
            knockouts += damage >= target.hp;
        }
    }
    double average() const { return rolls.empty() ? 0 : total / static_cast<double>(rolls.size()); }
    // The middle 80%, so that one odd guess doesn't stretch the range.
    std::string range() const {
        if (rolls.empty()) return "nothing";
        std::vector<double> sorted = rolls;
        std::sort(sorted.begin(), sorted.end());
        const std::string low = percent(sorted[sorted.size() / 10]), high = percent(sorted[sorted.size() - 1 - sorted.size() / 10]);
        return low == high ? low : low.substr(0, low.size() - 1) + "-" + high;
    }
};
}  // namespace

std::vector<std::string> Advisor::explain(const SearchResult& result, Choice best) {
    std::vector<std::string> out;
    if (waiting() == Waiting::Lead) return {"This is mostly a guess: nothing about their plan is known yet."};
    const Dex& dex = sim_.dex();
    auto nameOf = [&](const Mon& mon) { return dex.species(mon.species).name; };

    // The other team is partly hidden, so look at many teams that fit what we have seen.
    constexpr int kWorlds = 60;
    std::vector<State> worlds;
    for (int i = 0; i < kWorlds; i++) worlds.push_back(view_->sampleWorld(sets_, rng_));
    if (worlds[0].sides[1].active < 0 || !worlds[0].sides[1].mon().alive() || worlds[0].sides[0].active < 0) return out;
    const Mon us = worlds[0].sides[0].mon();
    const std::string target = nameOf(worlds[0].sides[1].mon());

    if (best.isMove() && best.code != Choice::kStruggle) {
        const MoveData& move = dex.move(us.moves[static_cast<size_t>(best.slot())].id);
        Damage ours;
        double first = 0;
        for (State s : worlds) {
            if (best.gimmick()) s.sides[0].mon().terastallized = true;
            if (move.damaging()) ours.add(dex, s, 0, move);
            const int a = effectiveSpeed(s, 0), b = effectiveSpeed(s, 1);
            first += a == b ? 0.5 : (a > b) != (s.trickRoom > 0);
        }
        first /= kWorlds;
        if (move.damaging()) {
            const double knockout = ours.knockouts / static_cast<double>(ours.rolls.size());
            std::string text = move.name;
            if (ours.average() < 0.005) text += " does nothing to " + target + ", so it is aimed at a switch.";
            else {
                text += " does about " + ours.range() + " to " + target;
                if (knockout >= 0.995) text += ", which knocks it out";
                else if (knockout >= 0.05) text += ", and has a chance of " + percent(knockout) + " to knock it out";
                text += ".";
            }
            if (move.accuracy && move.accuracy < 100) text += " It misses " + std::to_string(100 - move.accuracy) + "% of the time.";
            out.push_back(text);
        } else if (const std::string why = purpose(move); !why.empty()) {
            out.push_back(move.name + " " + why + ".");
        }
        if (move.pivot == 1) out.push_back(move.name + " also brings in a teammate right after it hits.");
        if (move.priority > 0 && !move.stalling) out.push_back(move.name + " goes before normal moves, whoever is faster.");
        else if (first >= 0.995) out.push_back("You are faster than " + target + ".");
        else if (first <= 0.005) out.push_back("You are slower than " + target + ".");
        else out.push_back("You are faster than " + target + " in " + percent(first) + " of the sets it could have.");
        if (best.gimmick())
            for (const ActionResult& action : result.actions)
                if (action.choice == Choice::move(best.slot()))
                    out.push_back("Without Terastallizing, the same move gives you " + percent(action.value) + " instead of " + percent(result.actions[0].value) + ".");
    }

    // The move of theirs that hurts most, counting how likely they are to have it.
    std::map<int, Damage> threats;
    for (const State& world : worlds) {
        State s = world;
        // After a knockout nobody of ours is standing there, so ask about the one that comes in.
        auto send = [&](int slot) { Side& side = s.sides[0]; side.active = static_cast<int8_t>(slot); side.boosts = {}; side.vols = 0; };
        if (!s.sides[0].mon().alive() && best.isSwitch()) send(best.slot());
        s.sides[0].needSwitch = s.sides[1].needSwitch = false;
        for (const Choice c : sim_.legalChoices(s, 1)) {
            if (!c.isMove() || c.gimmick() || c.code == Choice::kStruggle) continue;
            const int id = s.sides[1].mon().moves[static_cast<size_t>(c.slot())].id;
            if (dex.move(id).damaging()) threats[id].add(dex, s, 1, dex.move(id));
        }
    }
    int worst = -1;
    for (const auto& [id, damage] : threats) if (damage.total > 0.5 && (worst < 0 || damage.total > threats[worst].total)) worst = id;
    if (worst < 0) return out;
    const MoveData& threat = dex.move(worst);
    const SideView& seen = view_->side(1);
    const auto& known = seen.mons[static_cast<size_t>(seen.active)].seen.moves;
    const bool revealed = std::find(known.begin(), known.end(), threat.id) != known.end();
    const double likely = static_cast<double>(threats[worst].rolls.size()) / 5 / kWorlds;   // five rolls per world that has it
    const std::string sure = revealed ? "already seen" : "not seen yet, " + percent(likely) + " likely";
    if (us.alive() || !best.isSwitch()) out.push_back("Its biggest threat to " + nameOf(us) + " is " + threat.name + ": " + threats[worst].range() + " (" + sure + ").");
    if (best.isSwitch()) {
        Damage next;
        for (State s : worlds) {
            Side& side = s.sides[0];
            side.active = static_cast<int8_t>(best.slot());
            side.boosts = {};
            side.vols = 0;
            const auto& moves = s.sides[1].mon().moves;
            if (std::any_of(moves.begin(), moves.end(), [&](const MoveSlot& m) { return m.id == worst; })) next.add(dex, s, 1, threat);
        }
        const std::string name = nameOf(worlds[0].sides[0].mons[static_cast<size_t>(best.slot())]);
        out.push_back(name + " takes " + next.range() + " from " + threat.name + (us.alive() ? "." : ", its biggest threat (" + sure + ")."));
    }
    return out;
}

std::string Advice::text() const {
    std::string out = title + ": " + ideas[0].label;
    if (ideas.size() > 1) out += "  (" + percent(ideas[0].winChance) + " to win)";
    out += "\n";
    for (const std::string& reason : reasons) out += "  - " + reason + "\n";
    for (size_t i = 1; i < ideas.size() && i < 3; i++) out += (i == 1 ? "  Next best: " : ", ") + ideas[i].label + " (" + percent(ideas[i].winChance) + ")";
    if (ideas.size() > 1) out += "\n";
    return out;
}
