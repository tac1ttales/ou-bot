#include "teambuilder.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <thread>

// ---------------------------------------------------------------- settings
// Hand-picked numbers. Change one, rebuild, and see how the teams change.

constexpr int kThreats = 40;                // how many of the most used Pokemon to prepare for
constexpr double kOffMeta = 0.02;           // on fewer than 2% of teams = unexpected
constexpr int kWackyPicks = 3;              // unexpected Pokemon on a wacky team
constexpr int kDuelThinking = 128;          // search steps per duel
constexpr int kPracticeThinking = 256;      // search steps per move in practice battles
constexpr double kRareStyle = 0.005;        // playstyles on fewer than 0.5% of teams are not drafted
constexpr int kDraftsPerStyle = 3;          // at least this many drafts for every other playstyle
constexpr double kTrustInWins = 5;          // a style that wins 2 more in 100 gets 10% more drafts
constexpr double kWeatherPartners = 0.06;   // on weather teams: how much a usual partner of the setter is worth
constexpr double kPaperTrust = 60;          // when changing a team: +0.01 score makes a change 1.8 times as likely
constexpr double kMismatch = 0.15;          // costs this much score for every part that does not fit the team
constexpr double kTrustedMeetings = 300;    // ladder meetings that count as much as our own duel

// Runs work(0) ... work(count - 1) on several threads.
static void parallelFor(int count, int threads, const std::function<void(int)>& work) {
    std::atomic<int> next{0};
    std::vector<std::thread> pool;
    for (int i = 0; i < threads; i++)
        pool.emplace_back([&] { for (int job; (job = next++) < count;) work(job); });
    for (std::thread& t : pool) t.join();
}

// ---------------------------------------------------------------- battles in the simulator

static State makeState(const Dex& dex, const std::vector<FullSet>& ours, const std::vector<FullSet>& theirs) {
    State s;
    for (size_t i = 0; i < ours.size(); i++) s.sides[0].mons[i] = buildMon(dex, ours[i]);
    for (size_t i = 0; i < theirs.size(); i++) s.sides[1].mons[i] = buildMon(dex, theirs[i]);
    return s;
}

// The same battle seen from the other chair, because search() thinks for side 0.
static State flipped(State s) {
    std::swap(s.sides[0], s.sides[1]);
    if (s.pendingSide >= 0) s.pendingSide = static_cast<int8_t>(1 - s.pendingSide);
    return s;
}

static ActionResult think(const Simulator& sim, const State& s, int steps, uint64_t seed) {
    SearchOptions options;
    options.threads = 1;
    options.worldsPerThread = 1;   // nothing is hidden, so there is only one world
    options.iterations = steps;
    options.seed = seed;
    return search(sim, [&s](Rng&) { return s; }, options).actions.at(0);
}

double practiceBattle(const Simulator& sim, const std::vector<FullSet>& ours, const std::vector<FullSet>& theirs, int thinking, uint64_t seed) {
    Rng rng(seed);
    State s = makeState(sim.dex(), ours, theirs);
    auto choose = [&](const State& view) {
        const ChoiceList options = sim.legalChoices(view, 0);
        return options.count == 1 ? options.list[0] : think(sim, view, thinking, rng.next()).choice;
    };
    for (int step = 0; step < 400 && !s.over(); step++) {
        const Choice a = choose(s), b = choose(flipped(s));
        sim.step(s, a, b, rng);
    }
    return s.over() ? s.result() : 0.5;   // still going after 400 steps: call it a draw
}

// ---------------------------------------------------------------- step 1: duels

// Expected damage of the strongest hit side 1 can land on side 0.
static int strongestHit(const Dex& dex, const State& s) {
    int most = 0;
    for (const MoveSlot& slot : s.sides[1].mon().moves)
        if (slot.id >= 0 && dex.move(slot.id).damaging()) most = std::max(most, calcDamage(dex, s, 1, dex.move(slot.id)).at(92));
    return most;
}

// Win chance of one Pokemon against another. Two situations count equally: both
// start fresh, or ours has to switch into the opponent's best attack first.
double TeamBuilder::duel(const FullSet& ours, const FullSet& theirs, uint64_t seed) const {
    Rng rng(seed);
    State s = makeState(sim_.dex(), {ours}, {theirs});
    // Each team has one Terastallization to share between six Pokemon, so a duel is fought without it.
    for (Side& side : s.sides) side.mons[0].teraType = Type::None;
    sim_.step(s, Choice::switchTo(0), Choice::switchTo(0), rng);
    if (s.over()) return s.result();
    const double fresh = think(sim_, s, kDuelThinking, rng.next()).value;

    Mon& mon = s.sides[0].mon();
    mon.hp = static_cast<int16_t>(mon.hp - strongestHit(sim_.dex(), s));
    const double switchingIn = mon.hp <= 0 ? 0 : think(sim_, s, kDuelThinking, rng.next()).value;
    return (fresh + switchingIn) / 2;
}

// Mixes our duel with what happened on the ladder. The more often the two met
// in real games, the more the real games count.
double TeamBuilder::withEvidence(double duelResult, const Candidate& c, const Threat& t) const {
    auto seen = t.stats->counters.find(c.usageId);
    if (seen == t.stats->counters.end()) return duelResult;
    // Being forced out is normal: some Pokemon switch all the time. So compare
    // this rate with the average rate for the same threat.
    double meetings = 0, sum = 0;
    for (const auto& [id, other] : t.stats->counters) { meetings += other.meetings; sum += other.meetings * other.rate; }
    const double real = std::clamp(0.5 + 1.5 * (seen->second.rate - sum / meetings), 0.0, 1.0);
    const double trust = seen->second.meetings / (seen->second.meetings + kTrustedMeetings);
    return (1 - trust) * duelResult + trust * real;
}

TeamBuilder::TeamBuilder(const Simulator& sim, const Meta& meta, int threads) : sim_(sim), meta_(meta), threads_(std::max(1, threads)) {
    double total = 0;
    std::vector<const PokemonStats*> ranking;
    for (const PokemonStats& p : meta.ranking()) ranking.push_back(&p);
    std::stable_sort(ranking.begin(), ranking.end(), [](auto* a, auto* b) { return a->weight > b->weight; });
    for (const PokemonStats* each : ranking) {
        const PokemonStats& p = *each;
        if (threats_.size() >= kThreats) break;
        const Candidate* set = meta.typicalSet(p.id);
        if (!set) continue;
        threats_.push_back({&p, set->set, p.weight});
        total += p.weight;
    }
    for (Threat& t : threats_) t.weight /= total;

    prepareOpponents();
    learnNewSets();
}

void TeamBuilder::learnNewSets() {
    for (size_t c = traits_.size(); c < meta_.candidates().size(); c++) traits_.push_back(describe(meta_.candidates()[c]));
    const int perCandidate = static_cast<int>(threats_.size()), known = static_cast<int>(matchups_.size());
    matchups_.resize(meta_.candidates().size() * threats_.size());
    parallelFor(static_cast<int>(matchups_.size()) - known, threads_, [&](int number) {
        const int job = known + number;
        const Candidate& c = meta_.candidates()[job / perCandidate];
        const Threat& t = threats_[job % perCandidate];
        matchups_[job] = withEvidence(duel(c.set, t.set, static_cast<uint64_t>(job) + 1), c, t);
    });
}

// ---------------------------------------------------------------- scoring

TeamBuilder::Traits TeamBuilder::describe(const Candidate& c) const {
    const Dex& dex = sim_.dex();
    const SpeciesData& species = dex.species(dex.speciesIndex(c.set.species));
    Traits t;
    t.base = species.base;
    if (const PokemonStats* p = meta_.find(c.usageId)) { t.weight = p->weight; t.popularity = std::max(p->now, p->tournament); }
    t.sturdy = isSturdy(c.set);
    t.role = roleOf(dex, c.set);
    const Weather weather = weatherBroughtBy(dex, c.set);
    t.bringsWeather = weather != Weather::None && weather != Weather::Sand;   // sand alone does not make a sand team
    t.mega = c.usageId != c.set.species;
    const ItemData* item = dex.item(c.set.item);
    t.choice = item && item->choice;
    for (const std::string& id : c.set.moves) {
        const MoveData& move = dex.move(dex.moveIndex(id));
        t.stealthRock |= move.sideCond == SideCond::StealthRock;
        t.hazardRemoval |= id == "rapidspin" || id == "defog" || id == "mortalspin" || id == "tidyup" || id == "courtchange";
        // Weak utility moves such as Rapid Spin do not make an attacker.
        t.physical |= move.category == Category::Physical && move.bp >= 65;
        t.special |= move.category == Category::Special && move.bp >= 65;
    }
    // Investment decides which of the two it really is.
    if (c.set.evs[rules::ATK] > c.set.evs[rules::SPA]) t.special = false;
    if (c.set.evs[rules::SPA] > c.set.evs[rules::ATK]) t.physical = false;

    auto speedOf = [&](const FullSet& set) { return buildMon(dex, set).stats[SPE] * (set.item == "choicescarf" ? 1.5 : 1.0); };
    for (const Threat& threat : threats_) if (speedOf(c.set) > speedOf(threat.set)) t.outspeeds += threat.weight;
    for (int attack = 0; attack < static_cast<int>(Type::Stellar); attack++) {
        double effect = 1;
        for (Type own : species.types) if (own != Type::None) effect *= dex.effectiveness(static_cast<Type>(attack), own);
        t.weakness[attack] = effect > 1 ? 1 : effect < 1 ? -1 : 0;
    }
    return t;
}

bool TeamBuilder::offMeta(int candidate) const { return traits_[candidate].popularity < kOffMeta; }

double TeamBuilder::answer(const std::vector<int>& members, int t) const {
    double best = 0, second = 0;
    for (int c : members) {
        const double value = matchup(c, t);
        if (value > best) { second = best; best = value; } else second = std::max(second, value);
    }
    return 0.65 * best + 0.35 * second;
}

// 1 when the two are partners exactly as often as chance predicts, 2 when twice as often.
double TeamBuilder::partnership(int a, int b) const {
    const std::string& other = meta_.candidates()[b].usageId;
    const PokemonStats* p = meta_.find(meta_.candidates()[a].usageId);
    const double usage = meta_.usage(other);
    if (!p || usage <= 0) return 1;
    auto together = p->teammates.find(other);
    return together == p->teammates.end() ? 0 : std::min(3.0, together->second / usage);
}

std::vector<std::string> TeamBuilder::mismatches(const std::vector<int>& members) const {
    std::vector<const TeamRole*> roles;
    for (int c : members) roles.push_back(&traits_[c].role);
    return ::mismatches(roles);
}

TeamScore TeamBuilder::score(const std::vector<int>& members, Style style, bool explain) const {
    TeamScore out;
    for (size_t t = 0; t < threats_.size(); t++) out.coverage += threats_[t].weight * answer(members, static_cast<int>(t));

    auto penalty = [&](double points, const char* what, const char* detail = "") {
        out.structure -= points;
        if (explain) out.problems.push_back(std::string(what) + detail);
    };
    int rocks = 0, removal = 0, physical = 0, special = 0, choice = 0, fast = 0;
    for (int c : members) {
        const Traits& t = traits_[c];
        rocks += t.stealthRock;
        removal += t.hazardRemoval;
        physical += t.physical;
        special += t.special;
        choice += t.choice;
        fast += t.outspeeds >= 0.6;
    }
    if (!rocks) penalty(0.04, "nobody sets Stealth Rock");
    if (!removal) penalty(0.04, "nobody removes entry hazards");
    if (physical < 2) penalty(0.02 * (2 - physical), "few physical attackers");
    if (special < 2) penalty(0.02 * (2 - special), "few special attackers");
    if (fast < 2) penalty(0.03 * (2 - fast), "slow team");
    if (choice > 2) penalty(0.02 * (choice - 2), "many Choice items");
    for (int attack = 0; attack < static_cast<int>(Type::Stellar); attack++) {
        int weak = 0, resist = 0;
        for (int c : members) { weak += traits_[c].weakness[attack] > 0; resist += traits_[c].weakness[attack] < 0; }
        if (weak >= 2 && resist == 0) penalty(0.02 * weak, "nobody resists ", typeName(static_cast<Type>(attack)));
        else if (weak >= 3) penalty(0.015 * (weak - 2), "several weak to ", typeName(static_cast<Type>(attack)));
    }

    for (const std::string& what : mismatches(members)) penalty(kMismatch, what.c_str());

    if (style == Style::Strong) {
        double proven = 0, partners = 0;
        for (size_t i = 0; i < members.size(); i++) {
            proven += std::min(1.0, traits_[members[i]].weight / 0.10) / members.size();
            for (size_t j = 0; j < i; j++) partners += partnership(members[i], members[j]) / (members.size() * (members.size() - 1) / 2.0);
        }
        out.popularity = 0.06 * proven + 0.04 * partners;
    }
    out.total = out.coverage + out.structure + out.popularity;
    return out;
}

// ---------------------------------------------------------------- steps 2 and 3: building

// May this candidate take this slot? Checks the rules of the format.
bool TeamBuilder::legal(const std::vector<int>& members, int slot, int candidate) const {
    const Traits& t = traits_[candidate];
    const int sameItemLimit = sim_.dex().rules().max_same_item;
    int sameItem = 0;
    for (int i = 0; i < static_cast<int>(members.size()); i++) {
        if (i == slot) continue;
        const Traits& other = traits_[members[i]];
        if (other.base == t.base) return false;       // Species Clause
        if (other.mega && t.mega) return false;       // only one can Mega Evolve
        sameItem += meta_.candidates()[members[i]].set.item == meta_.candidates()[candidate].set.item;
    }
    return !sameItemLimit || sameItem < sameItemLimit;
}

// The same, and does it suit the plan?
bool TeamBuilder::fits(const std::vector<int>& members, int slot, int candidate, const Plan& plan) const {
    const Traits& t = traits_[candidate];
    if (t.bringsWeather && (plan.noWeather || (plan.setter >= 0 && candidate != plan.setter))) return false;
    int unexpected = offMeta(candidate), sturdy = t.sturdy;
    for (int i = 0; i < static_cast<int>(members.size()); i++) {
        if (i == slot) continue;
        unexpected += offMeta(members[i]);
        sturdy += traits_[members[i]].sturdy;
    }
    const int slotsLeft = 6 - std::max(static_cast<int>(members.size()), slot + 1);
    if (sturdy > plan.mostSturdy || sturdy + slotsLeft < plan.fewestSturdy) return false;
    if (plan.style == Style::Strong ? offMeta(candidate) && slot >= plan.core : unexpected + slotsLeft < kWackyPicks) return false;
    return legal(members, slot, candidate);
}

// The score, plus a bonus on weather teams for whoever people like to put next to the setter. The
// duels are fought without the team's weather, so they cannot tell who profits from it.
double TeamBuilder::value(const std::vector<int>& members, const Plan& plan) const {
    double total = score(members, plan.style, false).total;
    if (plan.setter < 0) return total;
    for (int c : members) if (c != plan.setter) total += kWeatherPartners * partnership(plan.setter, c) / 5;
    return total;
}

// Tries every candidate in every slot, takes the best single swap, and repeats
// until no swap helps ("hill climbing"). The core always stays.
void TeamBuilder::improve(std::vector<int>& members, const Plan& plan) const {
    double current = value(members, plan);
    while (true) {
        int bestSlot = -1, bestCandidate = -1;
        double best = current + 1e-9;
        for (int slot = plan.core; slot < static_cast<int>(members.size()); slot++) {
            const int before = members[slot];
            for (int c = 0; c < static_cast<int>(traits_.size()); c++) {
                if (!fits(members, slot, c, plan)) continue;
                members[slot] = c;
                const double total = value(members, plan);
                if (total > best) { best = total; bestSlot = slot; bestCandidate = c; }
            }
            members[slot] = before;
        }
        if (bestSlot < 0) return;
        members[bestSlot] = bestCandidate;
        current = best;
    }
}

// Draws an index; each one's chance is its share of the sum. -1 when everything is 0.
static int draw(const std::vector<double>& chance, Rng& rng) {
    double total = 0;
    for (double w : chance) total += w;
    if (total <= 0) return -1;
    double r = rng.unit() * total;
    int pick = 0;
    while (pick + 1 < static_cast<int>(chance.size()) && r >= chance[pick]) r -= chance[pick++];
    return pick;
}

std::vector<int> TeamBuilder::change(const std::vector<int>& members, const std::vector<int>& ideas, Rng& rng, int slot) const {
    if (slot < 0) slot = rng.below(static_cast<int>(members.size()));
    const bool samePokemon = rng.unit() < 0.4;
    const bool useIdeas = !samePokemon && !ideas.empty() && rng.unit() < 0.5;
    std::vector<double> chance(traits_.size(), 0);
    std::vector<int> team = members;
    const auto consider = [&](int c) {
        if (c == members[slot] || (samePokemon != (traits_[c].base == traits_[members[slot]].base))) return;
        if (!legal(members, slot, c)) return;
        team[slot] = c;
        if (!mismatches(team).empty()) return;
        // Better on paper means a better chance to be tried, but paper is often wrong.
        chance[c] = std::exp(kPaperTrust * score(team, Style::Strong, false).total);
    };
    if (useIdeas) for (int c : ideas) consider(c);
    else for (int c = 0; c < static_cast<int>(traits_.size()); c++) consider(c);
    const int pick = draw(chance, rng);
    team = members;
    if (pick >= 0) team[slot] = pick;
    return team;
}

// Splits the drafts over the playstyles: more for what people bring and for what wins, and a few
// for every other style, because the practice battles may like it.
std::vector<Playstyle> TeamBuilder::stylesToDraft(int count) const {
    const StyleStats& stats = meta_.styles();
    std::array<double, kPlaystyles> share{};
    double total = 0;
    for (int i = 0; i < kPlaystyles; i++) {
        if (stats.expected(i) < kRareStyle) continue;
        share[i] = stats.expected(i) * std::max(0.0, 1 + kTrustInWins * stats.wins[i].trusted());
        total += share[i];
    }
    std::vector<Playstyle> out;
    for (int round = 0; round < kDraftsPerStyle; round++)
        for (int i = 0; i < kPlaystyles; i++) if (share[i] > 0) out.push_back(static_cast<Playstyle>(i));
    std::array<int, kPlaystyles> have{};
    for (Playstyle p : out) have[static_cast<int>(p)]++;
    while (static_cast<int>(out.size()) < count) {
        // Next comes the style that is furthest behind its share.
        int next = 0;
        auto behind = [&](int i) { return share[i] / total * count - have[i]; };
        for (int i = 1; i < kPlaystyles; i++) if (behind(i) > behind(next)) next = i;
        have[next]++;
        out.push_back(static_cast<Playstyle>(next));
    }
    out.resize(static_cast<size_t>(count));
    return out;
}

// Picks the star, and for a weather team also the Pokemon that brings the weather.
bool TeamBuilder::startCore(std::optional<Playstyle> target, Plan& plan, std::vector<int>& members, std::vector<double>& starChance, Rng& rng) const {
    static const std::map<Playstyle, Weather> weathers = {
        {Playstyle::Sun, Weather::Sun}, {Playstyle::Rain, Weather::Rain}, {Playstyle::Sand, Weather::Sand}, {Playstyle::Snow, Weather::Snow}};
    if (target) switch (*target) {
        case Playstyle::HyperOffense: plan.mostSturdy = 1; break;
        case Playstyle::BulkyOffense: plan.fewestSturdy = plan.mostSturdy = 2; break;
        case Playstyle::Balance:      plan.fewestSturdy = 3; plan.mostSturdy = 4; break;
        case Playstyle::Stall:        plan.fewestSturdy = 5; break;
        default: break;
    }
    const auto weather = target ? weathers.find(*target) : weathers.end();
    plan.noWeather = target && weather == weathers.end();
    std::vector<double> chance = starChance;
    if (plan.noWeather) for (size_t c = 0; c < chance.size(); c++) if (traits_[c].bringsWeather) chance[c] = 0;
    int setter = -1;
    if (weather != weathers.end()) {
        const std::vector<Candidate>& all = meta_.candidates();
        std::vector<double> setters(all.size(), 0);
        for (size_t c = 0; c < all.size(); c++)
            if (weatherBroughtBy(sim_.dex(), all[c].set) == weather->second) setters[c] = traits_[c].weight;
        setter = draw(setters, rng);
        if (setter < 0) return false;
        // The star should profit from the weather, or at least often stand next to its setter.
        // Half of the time it must be one that likes the weather.
        const bool mustLike = target == Playstyle::Sand || rng.unit() < 0.5;
        for (size_t c = 0; c < all.size(); c++) {
            const bool likes = likesWeather(sim_.dex(), all[c].set, weather->second);
            const bool taken = starChance[c] < 0;
            const double together = partnership(setter, static_cast<int>(c));
            chance[c] = taken || traits_[c].base == traits_[setter].base ? 0 : traits_[c].weight * together * (likes || !mustLike);
        }
    }
    for (double& c : chance) c = std::max(0.0, c);
    const int star = draw(chance, rng);
    if (star < 0) return false;
    members = {star};
    if (setter >= 0) {
        plan.core = 2;
        plan.setter = setter;
        if (!fits(members, 1, setter, plan)) return false;
        members.push_back(setter);
    }
    for (size_t c = 0; c < traits_.size(); c++) if (traits_[c].base == traits_[star].base) starChance[c] = -1;   // taken
    return true;
}

std::vector<BuiltTeam> TeamBuilder::build(Style style, int count, uint64_t seed) const {
    Rng rng(seed);
    const int n = static_cast<int>(traits_.size());

    // A star's chance to be drawn: usage for strong teams. For wacky teams, how
    // well it does against the threats, so that they are odd but not hopeless.
    std::vector<double> chance(n, 0);
    for (int c = 0; c < n; c++) {
        double value = 0;
        for (size_t t = 0; t < threats_.size(); t++) value += threats_[t].weight * matchup(c, static_cast<int>(t));
        if (style == Style::Strong && !offMeta(c)) chance[c] = traits_[c].weight;
        if (style == Style::Wacky && offMeta(c)) chance[c] = std::pow(value, 6);
    }

    // Strong teams aim for a playstyle, once we know which ones people bring. Wacky teams are free.
    std::vector<Playstyle> targets;
    if (style == Style::Strong && meta_.styles().known()) targets = stylesToDraft(count);
    std::vector<std::vector<int>> starts;
    std::vector<Plan> plans;
    for (int failed = 0; static_cast<int>(starts.size()) < count && failed < 40;) {
        Plan plan{style};
        std::vector<int> team;
        std::optional<Playstyle> target;     // none = any style will do, also when a style runs out of stars
        if (!targets.empty() && failed < 20) target = targets[starts.size()];
        if (!startCore(target, plan, team, chance, rng)) { failed++; continue; }
        for (int partner = 0; team.size() < 6 && partner < 100000; partner++) {
            const int c = rng.below(n);
            if (fits(team, static_cast<int>(team.size()), c, plan)) team.push_back(c);
        }
        if (team.size() < 6) { failed++; continue; }
        starts.push_back(team);
        plans.push_back(plan);
        failed = 0;
    }

    std::vector<BuiltTeam> teams(starts.size());
    parallelFor(static_cast<int>(starts.size()), threads_, [&](int i) {
        improve(starts[i], plans[i]);
        teams[i].members = starts[i];
        teams[i].score = score(starts[i], style, true);
    });
    std::erase_if(teams, [&](const BuiltTeam& team) { return !mismatches(team.members).empty(); });
    std::sort(teams.begin(), teams.end(), [](const auto& a, const auto& b) { return a.score.total > b.score.total; });
    return teams;
}

// ---------------------------------------------------------------- step 4: practice

std::vector<FullSet> TeamBuilder::sets(const BuiltTeam& team) const {
    std::vector<FullSet> out;
    for (int c : team.members) out.push_back(meta_.candidates()[c].set);
    return out;
}

// The real teams, mixed the way people bring playstyles. We know fewer rain and snow teams than
// we should meet, so those come around more often.
// Whole days from one date to another, both like "2026-12-24"
static double daysBetween(const std::string& from, const std::string& to) {
    auto dayNumber = [](const std::string& date) {
        int year = 0, month = 1, day = 1;
        std::sscanf(date.c_str(), "%d-%d-%d", &year, &month, &day);
        return std::chrono::sys_days(std::chrono::year(year) / month / day).time_since_epoch().count();
    };
    return static_cast<double>(dayNumber(to) - dayNumber(from));
}

constexpr double kTeamHalfLife = 14;    // days
constexpr double kLadderShare = 0.6;    // of the opponents come from the ladder, the others from tournaments and Smogon

void TeamBuilder::prepareOpponents() {
    std::array<std::vector<Opponent>, kPlaystyles> byStyle;
    std::vector<Opponent> all;
    std::string today;      // the day of the newest team
    // We play on the ladder, but know far more tournament teams. So the teams that we met there and those of
    // strong ladder players take part several times.
    double ladder = 0;
    for (const auto* list : {&meta_.facedTeams(), &meta_.recentTeams()}) for (const SampleTeam& t : *list) ladder += t.weight;
    const double others = static_cast<double>(meta_.sampleTeams().size() + meta_.tournamentTeams().size());
    const double copies = ladder > 0 ? std::max(1.0, kLadderShare / (1 - kLadderShare) * others / ladder) : 1;
    for (const auto* list : {&meta_.sampleTeams(), &meta_.recentTeams(), &meta_.facedTeams(), &meta_.tournamentTeams()}) {
        const bool fromLadder = list == &meta_.recentTeams() || list == &meta_.facedTeams();
        for (const SampleTeam& t : *list) {
            const Opponent opponent{&t, static_cast<int>(playstyleOf(sim_.dex(), t.pokemon))};
            for (int i = static_cast<int>(std::lround(fromLadder ? copies * t.weight : 1)); i > 0; i--) all.push_back(opponent);
            today = std::max(today, t.date);
        }
    }
    // Shuffled, so that the short early rounds also meet a fair mix. Always the same order. New teams tend
    // to come first: this is a draw where a team from two weeks ago has half as many tickets as one from
    // today. Smogon keeps its sample teams up to date, so those and others without a date count as new.
    Rng draw(1);
    std::vector<std::pair<double, size_t>> order;
    for (size_t i = 0; i < all.size(); i++) {
        const std::string& date = all[i].team->date;
        const double tickets = date.empty() ? 1 : std::pow(0.5, daysBetween(date, today) / kTeamHalfLife);
        order.push_back({std::log(draw.unit() + 1e-12) / tickets, i});
    }
    std::sort(order.rbegin(), order.rend());
    std::vector<Opponent> drawn;
    for (const auto& [ticket, i] : order) drawn.push_back(all[i]);
    all = std::move(drawn);
    if (!meta_.styles().known()) { opponents_ = all; return; }

    for (const Opponent& o : all) byStyle[o.style].push_back(o);
    std::array<double, kPlaystyles> share{};
    for (int s = 0; s < kPlaystyles; s++) if (!byStyle[s].empty()) share[s] = meta_.styles().expected(s);
    std::array<size_t, kPlaystyles> used{};
    for (size_t i = 0; i < all.size(); i++) {
        // Next comes the style that is furthest behind its share.
        int next = 0;
        auto behind = [&](int s) { return share[s] * static_cast<double>(i + 1) - static_cast<double>(used[s]); };
        for (int s = 1; s < kPlaystyles; s++) if (share[s] > 0 && behind(s) > behind(next)) next = s;
        opponents_.push_back(byStyle[next][used[next]++ % byStyle[next].size()]);
    }
}

std::string TeamBuilder::record(const BuiltTeam& team) const {
    int best = -1, worst = -1;
    auto rate = [&](int s) { return team.against[s].wins / team.against[s].games; };
    for (int s = 0; s < kPlaystyles; s++) {
        if (team.against[s].games < 10) continue;   // too few to say anything
        if (best < 0 || rate(s) > rate(best)) best = s;
        if (worst < 0 || rate(s) < rate(worst)) worst = s;
    }
    if (best < 0 || best == worst) return "";
    char text[160];
    std::snprintf(text, sizeof text, "best against %s (%.0f%%), worst against %s (%.0f%%)", playstyleName(static_cast<Playstyle>(best)), 100 * rate(best),
                  playstyleName(static_cast<Playstyle>(worst)), 100 * rate(worst));
    return text;
}

void TeamBuilder::practice(std::vector<BuiltTeam>& teams, int games, uint64_t seed) const {
    if (teams.empty() || opponents_.empty() || games <= 0) return;
    std::vector<double> results(teams.size() * games);
    parallelFor(static_cast<int>(results.size()), threads_, [&](int job) {
        const int team = job / games, game = job % games;
        // Every team meets the same opponents, which makes the comparison fair.
        results[job] = practiceBattle(sim_, sets(teams[team]), opponents_[game % opponents_.size()].team->pokemon, kPracticeThinking, seed * 1000003 + job);
    });
    for (size_t i = 0; i < results.size(); i++) {
        BuiltTeam& team = teams[i / games];
        Tally& tally = team.against[opponents_[i % games % opponents_.size()].style];
        team.practiceWins += results[i];
        tally.wins += results[i];
        tally.games++;
    }
    for (BuiltTeam& t : teams) t.practiceGames += games;
    std::stable_sort(teams.begin(), teams.end(), [](const auto& a, const auto& b) { return a.practiceWins / a.practiceGames > b.practiceWins / b.practiceGames; });
}

std::vector<BuiltTeam> TeamBuilder::buildBest(Style style, int count, int drafts, int games, uint64_t seed, const std::function<void(int, int, int)>& onRound) const {
    std::vector<BuiltTeam> teams = build(style, std::max(count, drafts), seed);
    // Two stars can end up with the same six Pokemon. Keep the better draft of the two.
    std::set<std::set<std::string>> seen;
    std::erase_if(teams, [&](const BuiltTeam& team) {
        std::set<std::string> six;
        for (int c : team.members) six.insert(traits_[c].base);
        return !seen.insert(six).second;
    });
    for (int round = 1; games > 0; round++, games *= 2) {
        if (onRound) onRound(round, static_cast<int>(teams.size()), games);
        practice(teams, games, seed * 100 + round);
        if (static_cast<int>(teams.size()) <= count) break;
        teams.resize(std::max<size_t>(count, teams.size() / 2));
    }
    if (static_cast<int>(teams.size()) > count) teams.resize(count);
    return teams;
}
