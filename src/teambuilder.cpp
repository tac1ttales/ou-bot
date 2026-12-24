#include "teambuilder.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <functional>
#include <set>
#include <thread>

// ---------------------------------------------------------------- settings
// Hand-picked numbers. Change one, rebuild, and see how the teams change.

constexpr int kThreats = 40;                // how many of the most used Pokemon to prepare for
constexpr double kOffMeta = 0.02;           // on fewer than 2% of teams = unexpected
constexpr int kWackyPicks = 3;              // unexpected Pokemon on a wacky team
constexpr int kDuelThinking = 128;          // search steps per duel
constexpr int kPracticeThinking = 256;      // search steps per move in practice battles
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

    for (const SampleTeam& t : meta.sampleTeams()) opponents_.push_back(&t);
    for (const SampleTeam& t : meta.tournamentTeams()) opponents_.push_back(&t);
    // Shuffled, so that the short early rounds also meet a fair mix. Always the same order.
    Rng order(1);
    for (size_t i = opponents_.size(); i > 1; i--) std::swap(opponents_[i - 1], opponents_[order.below(static_cast<int>(i))]);

    for (const Candidate& c : meta.candidates()) traits_.push_back(describe(c));
    const int perCandidate = static_cast<int>(threats_.size());
    matchups_.resize(meta.candidates().size() * threats_.size());
    parallelFor(static_cast<int>(matchups_.size()), threads_, [&](int job) {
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
    if (const PokemonStats* p = meta_.find(c.usageId)) { t.weight = p->weight; t.popularity = std::max(p->usage, p->tournament); }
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

// May this candidate take this slot? Checks the rules of the format and the style.
bool TeamBuilder::fits(const std::vector<int>& members, int slot, int candidate, Style style) const {
    const Traits& t = traits_[candidate];
    const int sameItemLimit = sim_.dex().rules().max_same_item;
    int sameItem = 0, unexpected = offMeta(candidate);
    for (int i = 0; i < static_cast<int>(members.size()); i++) {
        if (i == slot) continue;
        const Traits& other = traits_[members[i]];
        if (other.base == t.base) return false;       // Species Clause
        if (other.mega && t.mega) return false;       // only one can Mega Evolve
        sameItem += meta_.candidates()[members[i]].set.item == meta_.candidates()[candidate].set.item;
        unexpected += offMeta(members[i]);
    }
    if (sameItemLimit && sameItem >= sameItemLimit) return false;
    if (style == Style::Strong) return !offMeta(candidate);
    const int slotsLeft = 6 - std::max(static_cast<int>(members.size()), slot + 1);
    return unexpected + slotsLeft >= kWackyPicks;
}

// Tries every candidate in every slot, takes the best single swap, and repeats
// until no swap helps ("hill climbing"). The star in slot 0 always stays.
void TeamBuilder::improve(std::vector<int>& members, Style style) const {
    double current = score(members, style, false).total;
    while (true) {
        int bestSlot = -1, bestCandidate = -1;
        double best = current + 1e-9;
        for (int slot = 1; slot < static_cast<int>(members.size()); slot++) {
            const int before = members[slot];
            for (int c = 0; c < static_cast<int>(traits_.size()); c++) {
                if (!fits(members, slot, c, style)) continue;
                members[slot] = c;
                const double total = score(members, style, false).total;
                if (total > best) { best = total; bestSlot = slot; bestCandidate = c; }
            }
            members[slot] = before;
        }
        if (bestSlot < 0) return;
        members[bestSlot] = bestCandidate;
        current = best;
    }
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

    std::vector<std::vector<int>> starts;
    while (static_cast<int>(starts.size()) < count) {
        double total = 0;
        for (double w : chance) total += w;
        if (total <= 0) break;   // ran out of different stars
        double r = rng.unit() * total;
        int star = 0;
        while (star + 1 < n && r >= chance[star]) r -= chance[star++];
        std::vector<int> team{star};
        for (int tries = 0; team.size() < 6 && tries < 100000; tries++) {
            const int c = rng.below(n);
            if (fits(team, static_cast<int>(team.size()), c, style)) team.push_back(c);
        }
        if (team.size() == 6) starts.push_back(team);
        for (int c = 0; c < n; c++) if (traits_[c].base == traits_[star].base) chance[c] = 0;
    }

    std::vector<BuiltTeam> teams(starts.size());
    parallelFor(static_cast<int>(starts.size()), threads_, [&](int i) {
        improve(starts[i], style);
        teams[i].members = starts[i];
        teams[i].score = score(starts[i], style, true);
    });
    std::sort(teams.begin(), teams.end(), [](const auto& a, const auto& b) { return a.score.total > b.score.total; });
    return teams;
}

// ---------------------------------------------------------------- step 4: practice

std::vector<FullSet> TeamBuilder::sets(const BuiltTeam& team) const {
    std::vector<FullSet> out;
    for (int c : team.members) out.push_back(meta_.candidates()[c].set);
    return out;
}

void TeamBuilder::practice(std::vector<BuiltTeam>& teams, int games, uint64_t seed) const {
    if (teams.empty() || opponents_.empty() || games <= 0) return;
    std::vector<double> results(teams.size() * games);
    parallelFor(static_cast<int>(results.size()), threads_, [&](int job) {
        const int team = job / games, game = job % games;
        // Every team meets the same opponents, which makes the comparison fair.
        results[job] = practiceBattle(sim_, sets(teams[team]), opponents_[game % opponents_.size()]->pokemon, kPracticeThinking, seed * 1000003 + job);
    });
    for (size_t i = 0; i < results.size(); i++) teams[i / games].practiceWins += results[i];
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
