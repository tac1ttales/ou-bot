// The part of BattleView that asks whether the Pokemon in front of us is really a disguised Zoroark.
// See docs/disguise.md.
#include <algorithm>
#include <cmath>
#include <numeric>

#include "battle_view.h"
#include "log_text.h"

constexpr double kImpossible = 0.0001;    // something that a Pokemon can't do; not 0, because we may have misread it
constexpr double kWrongHp = 0.000001;     // coming in with HP that it can't have
constexpr double kRare = 0.002;           // chance of a move or item that nobody in the statistics has
constexpr double kUnknown = 0.05;         // the same for a Pokemon that is too rare to have statistics
constexpr double kImitates = 0.1;         // how often people give Zoroark an item because the Pokemon it copies often has it
constexpr double kMisread = 0.0001;       // when no set explains a result this well, we have misunderstood it
constexpr size_t kStories = 6;             // how many stories we follow
constexpr double kOften = 1.5;            // how often people send in Zoroark, compared with each other Pokemon

// Who has fainted, one bit each.
static unsigned faintedOf(const std::vector<SeenMon>& mons) {
    unsigned out = 0;
    for (size_t i = 0; i < mons.size(); i++) if (mons[i].fainted) out |= 1u << i;
    return out;
}

// Illusion always copies the last Pokemon of the party that hasn't fainted. The party's order is hidden, but whoever comes in
// trades places with the one that leaves. So we go through every order that fits the disguises we have already seen through.
double BattleView::chanceOfLook(const std::vector<Arrival>& parties, int look, unsigned fainted) const {
    const int size = static_cast<int>(sides_[1 - me_].mons.size());
    if (size < 2 || size > 6) return 0;
    std::vector<int> start(static_cast<size_t>(size));
    std::iota(start.begin(), start.end(), 0);
    // If nobody has come in yet, the first one is Zoroark itself.
    const int lead = parties.empty() ? zoroark_ : parties[0].who;
    std::rotate(start.begin(), start.begin() + lead, start.begin() + lead + 1);
    std::sort(start.begin() + 1, start.end());
    int fits = 0, matches = 0;
    do {
        std::vector<int> order = start;
        auto copied = [&](unsigned out) { for (size_t i = order.size(); i-- > 1;) if (!(out >> order[i] & 1)) return order[i]; return -1; };
        auto comesIn = [&](int who) { std::iter_swap(order.begin(), std::find(order.begin(), order.end(), who)); };
        bool possible = true;
        for (const Arrival& a : parties) {
            comesIn(a.who);
            if (a.look >= 0 && copied(a.fainted) != a.look) { possible = false; break; }
        }
        if (!possible) continue;
        comesIn(zoroark_);
        fits++;
        matches += copied(fainted) == look;
    } while (std::next_permutation(start.begin() + 1, start.end()));
    // A little room for a mistake about who came in before.
    const double any = 1.0 / (size - 1);
    return fits ? 0.95 * matches / fits + 0.05 * any : any;
}

// Whether this Pokemon can come in with so much HP and this status.
bool BattleView::couldLookLike(const SeenMon& mon, double hp, Status status) const {
    if (mon.fainted) return false;
    if (!mon.revealed) return hp >= 1 && status == Status::None;
    const int species = dex_.speciesIndex(mon.seen.species);
    auto may = [&](const char* ability) { return species >= 0 && contains(dex_.species(species).abilities, ability) && (mon.seen.ability.empty() || mon.seen.ability == ability); };
    if (status != mon.status && !(status == Status::None && may("naturalcure"))) return false;
    return std::abs(hp - mon.hp) < 0.015 || (mon.rested && may("regenerator") && std::abs(hp - std::min(1.0, mon.hp + 1.0 / 3)) < 0.025);
}

// Pokemon `mon` as it is if everything that we saw during this stay was done by it.
SeenMon BattleView::afterStay(const SeenMon& mon, const SeenMon& now) const {
    const SeenMon& before = mask_.before;
    SeenMon out = mon;
    out.revealed = true;
    out.rested = false;
    out.fainted = now.fainted;
    out.terastallized = now.terastallized;
    out.hp = now.hp;
    out.hpSlack = now.hpSlack;
    out.status = now.status;
    out.statusTurns = now.statusTurns;
    out.resting = now.resting;
    out.timesHit += now.timesHit - before.timesHit;
    out.tempTypes = now.tempTypes;
    out.tempSpecies = now.tempSpecies;
    out.tempAbility = now.tempAbility;
    out.movesThisStay = now.movesThisStay;
    for (const std::string& move : now.movesThisStay) if (!contains(out.seen.moves, move)) out.seen.moves.push_back(move);
    for (const auto& [move, times] : now.ppUsed) {
        const auto old = before.ppUsed.find(move);
        if (const int more = times - (old == before.ppUsed.end() ? 0 : old->second); more > 0) out.ppUsed[move] += more;
    }
    // What this stay taught us about its set.
    Evidence& seen = out.seen;
    const Evidence &later = now.seen, &earlier = before.seen;
    if (later.item != earlier.item || later.itemGone != earlier.itemGone) {
        seen.item = later.item;
        seen.itemGone = later.itemGone;
        if (out.firstItem.empty() && !out.tradedOn && before.firstItem.empty()) out.firstItem = now.firstItem;
        if (now.tradedOn != before.tradedOn) out.tradedOn = now.tradedOn;
    }
    if (later.tera != earlier.tera) seen.tera = later.tera;
    seen.notChoice |= later.notChoice && !earlier.notChoice;
    seen.notBoots |= later.notBoots && !earlier.notBoots;
    seen.notVest |= later.notVest && !earlier.notVest;
    seen.notBalloon |= later.notBalloon && !earlier.notBalloon;
    for (const std::string& item : later.notItems) if (!earlier.notItems.count(item)) seen.notItems.insert(item);
    if (later.minSpeed > earlier.minSpeed) seen.minSpeed = std::max(seen.minSpeed, later.minSpeed);
    if (later.maxSpeed < earlier.maxSpeed) seen.maxSpeed = std::min(seen.maxSpeed, later.maxSpeed);
    if (seen.minSpeed > seen.maxSpeed) { seen.minSpeed = later.minSpeed; seen.maxSpeed = later.maxSpeed; }
    // The clues of this stay, told again with this Pokemon in the picture.
    auto itemThen = [&](const std::optional<std::string>& item) -> std::optional<std::string> {
        const bool known = earlier.itemGone || !earlier.item.empty();
        if (item && !(known && *item == earlier.item)) return item;                 // this stay showed it
        if (mon.seen.itemGone || !mon.seen.item.empty()) return mon.seen.item;
        return std::nullopt;
    };
    for (DamageClue clue : now.clues) {
        if (clue.stay != stay_) continue;
        clue.species = seen.species;
        clue.item = itemThen(clue.item);
        out.clues.push_back(std::move(clue));
    }
    for (const auto& clue : now.outcomes)
        if (clue->stay == stay_) out.outcomes.push_back(std::make_shared<OutcomeClue>(clue->about(seen.species, itemThen(clue->item))));
    return out;
}

// How likely a story is together with the one on the field being Zoroark, or being what it looks like.
double BattleView::Story::part(bool disguised) const { return chance * (disguised ? odds : 1) / (1 + odds); }
const BattleView::Story* BattleView::likeliest(bool disguised) const {
    const Story* best = nullptr;
    for (const Story& story : stories_) if (story.part(disguised) > (best ? best->part(disguised) : 0)) best = &story;
    return best;
}

// The other view of the battle: Zoroark is on the field, and the Pokemon that it looks like still sits on the bench.
SideView BattleView::unmasked() const {
    SideView out = sides_[1 - me_];
    const Story* story = likeliest(true);
    if (!story) return out;
    const SeenMon& now = sides_[1 - me_].mons[mask_.shown];
    for (int i : {mask_.shown, zoroark_}) out.mons[i] = story->mons[i];
    out.mons[zoroark_] = afterStay(story->mons[zoroark_], now);
    out.active = zoroark_;
    return out;
}

// The disguise broke, and it was `species`. From now on it is that one in our view as well.
void BattleView::takeOffMask(const std::string& species) {
    SideView& theirs = sides_[1 - me_];
    for (size_t i = 0; i < theirs.mons.size(); i++)      // a team can have both a Zorua and a Zoroark
        if (theirs.mons[i].seen.species == species && !theirs.mons[i].fainted) zoroark_ = static_cast<int>(i);
    if (zoroark_ < 0 || zoroark_ == mask_.shown || !likeliest(true)) return;
    theirs = unmasked();
    if (rockCheck_[1 - me_] == mask_.shown) rockCheck_[1 - me_] = zoroark_;
    mask_.before = likeliest(true)->mons[zoroark_];
    mask_.possible = false;
    mask_.broke = true;
}

// Somebody of theirs leaves, and we may never learn who it was. So every story about this battle splits into two: it was what
// it looked like, or it was Zoroark. In each of them, whoever it was gets everything that we saw.
void BattleView::settleDisguise() {
    SideView& theirs = sides_[1 - me_];
    if (theirs.active < 0 || zoroark_ < 0 || stories_.empty()) return;
    const SeenMon& now = theirs.mons[theirs.active];
    const int shown = mask_.shown;
    const double evidence = mask_.broke ? 1 : mask_.real || !mask_.possible ? 0 : mask_.chance / (1 - mask_.chance) / mask_.odds;
    std::vector<Story> next;
    for (size_t i = 0; i < stories_.size(); i++) {
        const Story& old = stories_[i];
        for (const bool disguised : {false, true}) {
            const double chance = old.part(disguised) * (disguised ? evidence : mask_.broke ? 0 : 1);
            if (chance <= 0) continue;
            const int who = disguised ? zoroark_ : shown;
            Story story = old;
            story.chance = chance;
            story.mons[who] = afterStay(old.mons[who], now);
            if (who == theirs.active) story.mons[who].name = now.name;
            SeenMon& left = story.mons[who];
            left.tempTypes.clear();
            left.movesThisStay.clear();
            left.tempSpecies.clear();
            left.tempAbility.clear();
            if (left.status == Status::Toxic) left.statusTurns = 0;
            left.rested = !left.fainted && knownAbility(me_) != "neutralizinggas";
            story.parties.push_back({who, disguised ? shown : -1, faintedOf(old.mons)});
            next.push_back(std::move(story));
        }
    }
    keepLikely(next);
}

// Revival Blessing brings back one of theirs that isn't on the field.
void BattleView::revived(int side, const SeenMon& mon) {
    if (side == me_) return;
    const size_t at = static_cast<size_t>(&mon - sides_[side].mons.data());
    for (Story& story : stories_)
        if (at < story.mons.size() && story.mons[at].fainted) { story.mons[at].fainted = false; story.mons[at].hp = mon.hp; story.mons[at].status = Status::None; }
    if (static_cast<int>(at) == zoroark_) mask_.zoroarkBefore = mon;
}

// Keeps the most likely stories, best first, and makes their chances add up to 1.
void BattleView::keepLikely(std::vector<Story>& stories) {
    std::stable_sort(stories.begin(), stories.end(), [](const Story& a, const Story& b) { return a.chance > b.chance; });
    double total = 0;
    size_t kept = 0;
    while (kept < stories.size() && kept < kStories && stories[kept].chance > kImpossible * 0.1 * stories[0].chance) total += stories[kept++].chance;
    stories.resize(kept);
    for (Story& story : stories) story.chance /= total;
    stories_ = std::move(stories);
}

// Somebody of theirs comes in and looks like Pokemon `shown`.
void BattleView::arrives(int shown, double hp, Status status) {
    SideView& theirs = sides_[1 - me_];
    stay_++;
    mask_ = {};
    for (size_t i = 0; i < theirs.mons.size(); i++) {
        const int species = dex_.speciesIndex(theirs.mons[i].seen.species);
        if (species < 0 || !contains(dex_.species(species).abilities, "illusion")) continue;
        if (zoroark_ < 0 || theirs.mons[zoroark_].fainted) zoroark_ = static_cast<int>(i);
    }
    if (zoroark_ < 0) return;
    if (stories_.empty() || stories_[0].mons.size() != theirs.mons.size()) stories_ = {{theirs.mons, {}, 1, 0}};
    // How well does each story fit with somebody who looks like this, and has this HP?
    std::vector<Story> next = std::move(stories_);
    for (Story& story : next) {
        const double real = couldLookLike(story.mons[shown], hp, status) ? 1 : kWrongHp;
        const double masked = shown == zoroark_ || story.mons[zoroark_].fainted ? 0 :
            kOften * chanceOfLook(story.parties, shown, faintedOf(story.mons)) * (couldLookLike(story.mons[zoroark_], hp, status) ? 1 : kWrongHp);
        story.odds = masked / real;
        story.chance *= real + masked;
    }
    keepLikely(next);
    // The rest of the bot sees the best story in which it is what it looks like. For the best one in which it isn't, see unmasked().
    double masked = 0;
    for (const Story& story : stories_) masked += story.part(true);
    const Story* best = likeliest(false);
    theirs.mons = best->mons;
    mask_.shown = shown;
    mask_.before = best->mons[shown];
    if (!likeliest(true)) return;
    mask_.zoroarkBefore = likeliest(true)->mons[zoroark_];
    mask_.odds = masked / (1 - masked);
    mask_.chance = masked;
    mask_.possible = true;
}

// Things that a disguised Zoroark can't do: show the ability of the Pokemon that it looks like, or take a hit and stay disguised.
void BattleView::watchMask(const std::vector<std::string>& p) {
    if (!mask_.possible || mask_.real) return;
    const std::string& cmd = p[1];
    static const std::set<std::string> next = {"move", "switch", "drag", "cant", "turn", "upkeep", ""};
    if (mask_.wasHit && next.count(cmd)) mask_.real = true;
    const bool theirs = arg(p, 2).size() > 2 && arg(p, 2)[0] == 'p' && sideOf(arg(p, 2)) != me_;
    if (cmd == "-damage" && theirs && lastMover_ == me_ && tagged(p, "[from] ").empty()) mask_.wasHit = true;
    if (cmd == "replace" && theirs) mask_.wasHit = false;
    std::string ability;
    const std::string of = tagged(p, "[of] ");
    if (cmd == "-ability" && theirs && tagged(p, "[from] ").empty()) ability = toId(arg(p, 3));
    else if ((cmd == "-activate" || cmd == "-start") && theirs && startsWith(arg(p, 3), "ability: ")) ability = effectId(arg(p, 3));
    else if (const std::string from = tagged(p, "[from] ability: "); !from.empty() && (of.empty() || cmd == "-heal" ? theirs : sideOf(of) != me_)) ability = toId(from);
    const SeenMon& mon = sides_[1 - me_].mons[mask_.shown];
    const int species = dex_.speciesIndex(mon.seen.species);
    if (!ability.empty() && ability != "illusion" && mon.tempAbility.empty() && species >= 0 && contains(dex_.species(species).abilities, ability)) mask_.real = true;
    if (cmd == "-mega" && theirs) mask_.real = true;
    if (mask_.real) mask_.chance = 0;
}

// Compares the two stories: it is what it looks like, or it is Zoroark. How well does each explain this stay?
void BattleView::studyMask(const SetPredictor& sets, Rng& rng, Study what) {
    if (!what.surprises) mask_.possible = false;         // switched off: everybody is what they look like
    if (!mask_.possible) return;
    if (mask_.real) { mask_.chance = 0; return; }
    SideView& theirs = sides_[1 - me_];
    mask_.other = unmasked();
    SeenMon& now = theirs.mons[mask_.shown];
    SeenMon& zoroark = mask_.other.mons[zoroark_];
    double odds = mask_.odds;             // of Zoroark against the real one

    // How likely it is that a Pokemon has something, given what it had shown before.
    auto rare = [&](const std::string& species) { return sets.knowsHabits(species) ? kRare : kUnknown; };
    auto knows = [&](const SeenMon& before, const std::string& move) {
        const std::string& species = before.seen.species;
        if (contains(before.seen.moves, move)) return 1.0;
        if (before.seen.moves.size() >= 4 || !dex_.canLearn(species, move)) return kImpossible;
        return std::max(rare(species), sets.moveShare(species, move));
    };
    for (const std::string& move : now.movesThisStay)
        if (move != "struggle") odds *= knows(mask_.zoroarkBefore, move) / knows(mask_.before, move);

    if (const std::string& item = now.seen.item; !item.empty() && item != mask_.before.seen.item && !now.tradedOn) {
        auto holds = [&](const SeenMon& before) {
            if (before.seen.itemGone || !before.seen.item.empty()) return before.seen.item == item ? 1.0 : kImpossible;
            return std::max(rare(before.seen.species), sets.choiceShare(before.seen.species, "item " + item));
        };
        const double real = holds(mask_.before);
        double own = holds(mask_.zoroarkBefore);
        if (own > kImpossible) own = std::max(own, kImitates * sets.choiceShare(now.seen.species, "item " + item));
        odds *= own / real;
    }
    if (mask_.quietItem) odds /= 0.01;
    if (now.terastallized && !mask_.before.terastallized) {
        const std::string tera = "tera " + toId(std::string(typeName(now.seen.tera)));
        odds *= std::max(kRare, sets.choiceShare(zoroark.seen.species, tera)) / std::max(kRare, sets.choiceShare(now.seen.species, tera));
    }
    // Intimidate, Drought and the like are announced. Nothing was said, so it doesn't have them.
    double silent = 1;
    const std::string& ability = mask_.before.seen.ability;
    for (const std::string& loud : mask_.quiet) silent -= ability.empty() ? sets.abilityShare(now.seen.species, loud) : ability == loud;
    odds /= std::max(0.02, silent);

    // Who moved first says something about its speed.
    if (now.seen.minSpeed != mask_.before.seen.minSpeed || now.seen.maxSpeed != mask_.before.seen.maxSpeed) {
        auto rightSpeed = [&](const Evidence& before) {
            constexpr int kTries = 60;
            int right = 0;
            for (int i = 0; i < kTries; i++) {
                const FullSet set = sets.sample(before, rng);
                const double speed = buildMon(dex_, set).stats[SPE] * (set.item == "choicescarf" ? 1.5 : 1);
                right += speed >= now.seen.minSpeed && speed <= now.seen.maxSpeed;
            }
            return (right + 0.5) / (kTries + 1);
        };
        odds *= rightSpeed(mask_.zoroarkBefore.seen) / rightSpeed(mask_.before.seen);
    }

    // What moves did, and how much they hurt.
    auto explains = [&](SeenMon& mon) { return hasClues(mon, what) ? study(mon, sets, rng, what) : 1.0; };
    const std::vector<std::string> said = findings_;
    SeenMon shownOnce = mask_.other.mons[mask_.shown], realOnce = mask_.before, zoroarkOnce = mask_.zoroarkBefore, asItLooks = now;
    const double real = explains(asItLooks) / explains(realOnce), masked = explains(zoroark) / explains(zoroarkOnce);
    explains(shownOnce);
    findings_ = said;
    odds *= std::max(kMisread, masked) / std::max(kMisread, real);

    mask_.chance = odds / (1 + odds);
    // The Pokemon on the bench keeps what it had shown before.
    SeenMon& bench = mask_.other.mons[mask_.shown];
    bench.likelySets = shownOnce.likelySets;
    bench.likelyOdd = shownOnce.likelyOdd;
    for (size_t i = 0; i < theirs.mons.size(); i++) {
        if (static_cast<int>(i) == mask_.shown || static_cast<int>(i) == zoroark_) continue;
        mask_.other.mons[i] = theirs.mons[i];
    }
    if (mask_.chance >= 0.3) findings_.push_back("this " + now.seen.species + " may be " + zoroark.seen.species + " in disguise (" + std::to_string(static_cast<int>(std::lround(100 * mask_.chance))) + "%)");
}
