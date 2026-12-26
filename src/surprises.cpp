// The part of BattleView that notices when something didn't happen as expected, looks for reasons,
// and remembers what keeps going wrong. See docs/surprises.md.
#include <cmath>

#include "battle_view.h"
#include "log_text.h"

constexpr size_t kMostOutcomes = 12;     // per Pokemon; the newest ones
constexpr int kFewGuesses = 200, kManyGuesses = 1000;   // sets to compare with what happened
constexpr double kEnoughFit = 20;        // stop once about this many different guesses fit
constexpr int kKeptGuesses = 60;         // how many the search draws from
constexpr double kExplains = 0.02;       // a set explains something when its chance is at least this
constexpr double kSurprising = 0.1;      // fewer than this share of the guesses explain it: look further
constexpr double kUnusual = 0.02;        // chance that somebody plays something that our lists don't have
constexpr double kExpected = 0.8;        // we counted on the effect
constexpr double kFarOff = 0.25;         // damage that is this far from what we expect

// --- One move, from its message to the next one ---

void BattleView::openMove(int side, int move, const std::vector<std::string>& p) {
    watched_.reset();
    itemLost_ = {};
    ateBerry_ = false;
    targetDamaged_ = false;
    if (me_ < 0 || !outcomeIsClear(dex_.move(move)) || contains(p, "[miss]") || contains(p, "[notarget]")) return;
    const SideView& target = sides_[1 - side];
    if (target.live.has(Vol::Substitute) || target.active < 0 || target.mons[target.active].fainted) return;
    const SideView &ours = sides_[me_], &foes = sides_[1 - me_];
    if (ours.active < 0 || foes.active < 0) return;
    if (sides_[side].mons[sides_[side].active].seen.tera == Type::Stellar) return;
    auto clue = std::make_shared<OutcomeClue>();
    if (!takePhoto(*clue, ours.mons[ours.active].hp, foes.mons[foes.active].hp)) return;
    clue->theyMoved = side != me_;
    clue->move = move;
    clue->movedLast = target.acted;
    clue->turn = turn_;
    watchedMons_ = {sides_[0].active, sides_[1].active};
    watched_ = clue;
}

void BattleView::closeMove() {
    const std::shared_ptr<OutcomeClue> clue = std::move(watched_);
    watched_.reset();
    if (!clue || watchedMons_ != std::array<int, 2>{sides_[0].active, sides_[1].active}) return;
    SeenMon &our = sides_[me_].mons[sides_[me_].active], &their = sides_[1 - me_].mons[sides_[1 - me_].active];
    ClueScene now;
    if (!takePhoto(now, our.hp, their.hp)) return;
    State after = *now.before;
    if (our.fainted) after.sides[0].mon().hp = 0;
    if (their.fainted) after.sides[1].mon().hp = 0;
    const int user = clue->theyMoved ? 1 : 0;
    clue->seen = outcomeOf(*clue->before, after, user, dex_.move(clue->move).drain > 0);
    // The messages tell these better than the photos: HP is rounded, and an unknown item looks like none.
    clue->seen.damaged |= targetDamaged_ && after.sides[static_cast<size_t>(1 - user)].mon().hp >= clue->before->sides[static_cast<size_t>(1 - user)].mon().hp && !ateBerry_;
    const int userSide = clue->theyMoved ? 1 - me_ : me_;
    clue->seen.userItemGone = !clue->seen.userFainted && itemLost_[static_cast<size_t>(userSide)];
    clue->seen.targetItemGone = !clue->seen.targetFainted && itemLost_[static_cast<size_t>(1 - userSide)];
    if (their.outcomes.size() >= kMostOutcomes) their.outcomes.erase(their.outcomes.begin());
    their.outcomes.push_back(clue);
}

// Looks at each message before the rest of the view does.
void BattleView::followMove(const std::vector<std::string>& p) {
    const std::string& cmd = p[1];
    static const std::set<std::string> ends = {"move", "switch", "replace", "cant", "upkeep", "turn", "", "-terastallize", "-mega"};
    static const std::set<std::string> residual = {"psn", "tox", "brn", "Sandstorm", "Leech Seed", "Grassy Terrain", "item: Leftovers", "item: Black Sludge", "move: Wish", "Salt Cure", "ability: Rain Dish", "ability: Ice Body", "ability: Dry Skin"};
    if (cmd == "t:") { residual_ = false; return; }      // the blank line belonged to a new part of the turn
    const bool restBegins = cmd.empty() || (cmd == "-weather" && contains(p, "[upkeep]")) || ((cmd == "-damage" || cmd == "-heal") && residual.count(tagged(p, "[from] ")));
    if (cmd == "move" && effectId(tagged(p, "[from]")) == "magicbounce") watched_.reset();     // it was sent back
    if (ends.count(cmd) || restBegins) closeMove();
    if (restBegins) startResidual();
    if (cmd == "turn" || cmd == "move" || cmd == "switch") residual_ = false;
    if (!watched_) return;
    const bool ofFoe = sideOf(arg(p, 2)) != (watched_->theyMoved ? 1 - me_ : me_);
    if (cmd == "drag" || cmd == "-miss" || cmd == "-block" || cmd == "-item" || cmd == "-notarget") { watched_.reset(); return; }
    if (cmd == "-activate") {
        const int move = dex_.moveIndex(effectId(arg(p, 3)));
        if (move >= 0 && dex_.move(move).stalling) watched_.reset();       // Protect
    } else if (cmd == "-enditem") {
        itemLost_[static_cast<size_t>(sideOf(arg(p, 2)))] = true;
        ateBerry_ = contains(p, "[eat]");
        if (sideOf(arg(p, 2)) != me_ && !watched_->item) watched_->item = toId(arg(p, 3));
    } else if (cmd == "-damage" && ofFoe) {
        targetDamaged_ = true;
        ateBerry_ = false;
    }
}

// --- The end of the turn: items that would have done something by now ---

void BattleView::startResidual() {
    if (residual_ || me_ < 0) return;
    residual_ = true;
    healedFull_ = statusHurt_ = restHealed_ = false;
    const SideView& theirs = sides_[1 - me_];
    healBlocked_ = theirs.live.has(Vol::HealBlock);        // it may end before the turn does
    restMon_ = theirs.active;
    if (restMon_ >= 0) { restHp_ = theirs.mons[restMon_].hp; restStatus_ = theirs.mons[restMon_].status; }
}

void BattleView::quietItems() {
    if (!residual_) return;
    residual_ = false;
    quietAbilities();
    SideView& theirs = sides_[1 - me_];
    if (restMon_ < 0 || restMon_ != theirs.active || !theirs.mons[restMon_].tempSpecies.empty()) return;
    SeenMon& mon = theirs.mons[restMon_];
    if (mask_.possible && mask_.before.seen.item == "leftovers" && mon.seen.item == "leftovers" && !mon.fainted && !restHealed_ && restHp_ > 0 && restHp_ < 1 && !healedFull_ && !healBlocked_) mask_.quietItem = true;
    const int species = dex_.speciesIndex(mon.seen.species);
    if (mon.fainted || restHp_ <= 0 || !mon.seen.item.empty() || mon.seen.itemGone || species < 0 || contains(dex_.species(species).abilities, "klutz")) return;
    auto isNot = [&](std::initializer_list<const char*> items) { for (const char* item : items) mon.seen.notItems.insert(item); };
    if (restHp_ < 1 && !healedFull_ && !healBlocked_) isNot({"leftovers", "blacksludge"});
    if (mon.status == Status::None && terrain_ != Terrain::Misty && !theirs.live.safeguard) isNot({"flameorb", "toxicorb"});
    isNot({"airballoon"});                                   // announced when it comes in
    if (weather_ != Weather::Sun && terrain_ != Terrain::Electric && !theirs.live.has(Vol::Paradox)) isNot({"boosterenergy"});
    const std::string ours = knownAbility(me_);
    if (ours == "unnerve" || startsWith(ours, "asone")) return;     // no berries near us
    if (mon.status != Status::None) isNot({"lumberry"});
    if (mon.hp < 0.49) isNot({"sitrusberry", "oranberry"});
    if (mon.hp < 0.24) isNot({"figyberry", "aguavberry", "iapapaberry", "magoberry", "wikiberry", "liechiberry", "salacberry", "petayaberry", "ganlonberry", "apicotberry", "lansatberry", "starfberry"});
}

// Poison and burns hurt at the end of every turn. When nothing happens, the ability is the reason.
void BattleView::quietAbilities() {
    SideView& theirs = sides_[1 - me_];
    if (restMon_ < 0 || restMon_ != theirs.active || statusHurt_ || !ownAbilityWorks(1 - me_)) return;
    SeenMon& mon = theirs.mons[restMon_];
    if (mon.fainted || restHp_ <= 0 || mon.status != restStatus_ || !mon.seen.ability.empty()) return;
    const bool poisoned = mon.status == Status::Poison || mon.status == Status::Toxic;
    const int species = dex_.speciesIndex(mon.seen.species);
    if (species < 0 || (!poisoned && mon.status != Status::Burn)) return;
    const auto& can = dex_.species(species).abilities;
    if (contains(can, "magicguard")) mon.seen.ability = "magicguard";
    else if (poisoned && contains(can, "poisonheal") && mon.hp >= 1) mon.seen.ability = "poisonheal";     // at full HP it heals without a message
}

// --- Looking for reasons ---

void BattleView::studyClues(const SetPredictor& sets, Rng& rng, Study what) {
    findings_.clear();
    if (me_ < 0) return;
    for (SeenMon& mon : sides_[1 - me_].mons) {
        mon.likelySets.clear();
        mon.likelyOdd.clear();
        if (!what.surprises) mon.seen.notItems.clear();
        if (hasClues(mon, what)) study(mon, sets, rng, what);
    }
    studyMask(sets, rng, what);
    studied_ = true;
}

double BattleView::study(SeenMon& mon, const SetPredictor& sets, Rng& rng, Study what) {
    Simulator sim(dex_);
    sim.neverMisses = true;             // the messages say when a move misses, and then there is no clue
    struct Guess { FullSet set; double fit, damageFit; };
    std::vector<Guess> guesses;
    // One number per clue: how many of the guesses explain it.
    const size_t damages = what.damage ? mon.clues.size() : 0, outcomes = what.surprises ? mon.outcomes.size() : 0;
    std::vector<int> explained(damages + outcomes);
    double total = 0, squares = 0;
    auto add = [&](FullSet set, double weight) {
        double fit = weight, damageFit = 1;
        for (size_t i = 0; i < damages + outcomes; i++) {
            double chance = 1;
            if (i < damages) chance = mon.clues[i].chance(dex_, set);
            else if (const auto e = mon.outcomes[i - damages]->expect(sim, set); e.useful) chance = e.chance;
            explained[i] += chance >= kExplains;
            fit *= chance;
            if (i < damages) damageFit *= chance;
        }
        guesses.push_back({std::move(set), fit, damageFit});
        total += fit;
        squares += fit * fit;
    };
    // A rare set needs more tries. total * total / squares counts the guesses that matter:
    // 20 equally good ones give 20, and one good one among many bad ones gives 1.
    for (int i = 0; i < kFewGuesses || (i < kManyGuesses && total * total < kEnoughFit * squares); i++)
        add(sets.sample(recall_.sets.empty() ? mon.seen : withRecall(mon.seen, rng), rng), 1);

    const size_t usual = guesses.size();
    std::vector<bool> surprising;
    for (int n : explained) surprising.push_back(n < kSurprising * static_cast<double>(usual));
    if (what.surprises && std::count(surprising.begin(), surprising.end(), true)) {
        // The usual sets hardly explain it. So try every item, and every ability it can have.
        // Each idea changes a guess that already fits the damage, so that the damage doesn't speak against the idea.
        std::vector<double> reach;
        double sum = 0;
        for (const Guess& guess : guesses) reach.push_back(sum += guess.damageFit);
        std::vector<FullSet> ideas;
        std::vector<double> fits;
        auto idea = [&]() -> FullSet& {
            const size_t base = std::min(usual - 1, static_cast<size_t>(std::lower_bound(reach.begin(), reach.end(), rng.unit() * sum) - reach.begin()));
            fits.push_back(guesses[base].damageFit);
            return ideas.emplace_back(guesses[base].set);
        };
        if (mon.seen.item.empty() && !mon.seen.itemGone) {
            for (const ItemData& item : dex_.items()) if (!item.absent && mon.seen.mayHold(item)) idea().item = item.id;
            idea().item.clear();
        }
        const int species = dex_.speciesIndex(mon.seen.species);
        if (mon.seen.ability.empty() && species >= 0) for (const std::string& ability : dex_.species(species).abilities) idea().ability = ability;
        for (size_t i = 0; i < ideas.size(); i++) add(std::move(ideas[i]), kUnusual / static_cast<double>(ideas.size()) * sum / fits[i]);
    }

    // Keep each guess as often as it deserves: evenly spaced marks along the running total.
    const double start = rng.unit();
    size_t at = 0;
    double reached = guesses[0].fit;
    for (int k = 0; k < kKeptGuesses; k++) {
        while (at + 1 < guesses.size() && reached < (k + start) * total / kKeptGuesses) reached += guesses[++at].fit;
        mon.likelySets.push_back(guesses[at].set);
        mon.likelyOdd.push_back(what.surprises ? oddMoves(mon, guesses[at].set, sim, what) : OddMoves{});
    }
    const double explains = total / static_cast<double>(usual);
    if (!what.surprises) return explains;

    // Tell a person about the last turn.
    for (size_t i = outcomes; i-- > 0;) {
        const OutcomeClue& clue = *mon.outcomes[i];
        if (clue.turn < turn_ - 1) break;
        if (!surprising[damages + i]) continue;
        // The reason is what became much more likely than it was.
        std::map<std::string, double> more;
        for (const FullSet& set : mon.likelySets) { more["item " + set.item] += 1.0 / kKeptGuesses; more["ability " + set.ability] += 1.0 / kKeptGuesses; }
        std::map<std::string, double> now = more;
        for (size_t g = 0; g < usual; g++) { more["item " + guesses[g].set.item] -= 1.0 / static_cast<double>(usual); more["ability " + guesses[g].set.ability] -= 1.0 / static_cast<double>(usual); }
        std::string reason;
        for (const auto& [name, by] : more) if (by > 0.2 && now[name] >= 0.5 && (reason.empty() || by > more[reason])) reason = name;
        int odd = 0, times = 0;
        for (const OddMoves& set : mon.likelyOdd) if (const auto it = set.find(clue.move); it != set.end() && it->second.effect != Mon::Odd::No) { odd++; times = it->second.times; }
        const std::string text = (clue.theyMoved ? "their " : "our ") + dex_.move(clue.move).id + (clue.theyMoved ? " by " : " into ") + mon.seen.species + " did something unexpected: ";
        if (odd > kKeptGuesses / 2) findings_.push_back(text + "no reason found, so expect it again (" + std::to_string(times) + " in a row)");
        else if (!reason.empty()) findings_.push_back(text + "probably " + reason + " (" + std::to_string(static_cast<int>(std::lround(100 * now[reason]))) + "%)");
        else continue;
        break;          // one is enough
    }
    return explains;
}

// If their set really is this one, then something that we don't know about keeps our moves from working,
// and it will probably happen again. Counts how often, move by move, until the move works.
OddMoves BattleView::oddMoves(const SeenMon& mon, const FullSet& set, const Simulator& sim, Study what) const {
    OddMoves out;
    for (const auto& clue : mon.outcomes) {
        if (clue->theyMoved || clue->seen.targetFainted) continue;
        const auto e = clue->expect(sim, set);
        const bool counted = e.affects >= kExpected || e.damages >= kExpected;       // we counted on something
        const bool noDamage = e.damages >= kExpected && !clue->seen.damaged, noExtras = e.affects >= kExpected && !clue->seen.affectsTarget();
        if (!e.useful || !counted) continue;
        if (!noDamage && !noExtras) { out.erase(clue->move); continue; }
        OddMove& odd = out[clue->move];
        odd.times++;
        odd.effect = noDamage || !dex_.move(clue->move).damaging() ? Mon::Odd::NoEffect : Mon::Odd::NoExtras;
    }
    if (what.damage) for (const DamageClue& clue : mon.clues) {
        if (clue.theyHit || clue.crit || clue.most > 1.5) continue;       // a knockout only says "at least"
        const double expected = clue.expected(dex_, set), ratio = expected > 0 ? (clue.least + clue.most) / 2 / expected : 1;
        if (std::abs(ratio - 1) < kFarOff || clue.chance(dex_, set) >= kExplains) continue;
        OddMove& odd = out[clue.move];
        odd.times = std::max(1, odd.times);
        odd.damage = std::clamp(ratio, 0.1, 4.0);
    }
    return out;
}

// --- Going around in circles ---

// Everything that matters about the position, except what only counts down.
std::string BattleView::place() const {
    std::string out = std::to_string(static_cast<int>(weather_)) + "," + std::to_string(static_cast<int>(terrain_)) + "," + std::to_string(trickRoom_ > 0);
    for (const SideView& side : sides_) {
        out += "|" + std::to_string(side.active) + "," + std::to_string(side.live.vols);
        for (int8_t b : side.live.boosts) out += "," + std::to_string(b);
        const Side& l = side.live;
        for (int x : {int(l.stealthRock), int(l.spikes), int(l.toxicSpikes), int(l.stickyWeb), int(l.reflect > 0), int(l.lightScreen > 0), int(l.auroraVeil > 0), int(l.tailwind > 0)}) out += "," + std::to_string(x);
        for (const SeenMon& mon : side.mons)
            out += ";" + std::to_string(static_cast<int>(std::lround(100 * mon.hp))) + "," + std::to_string(static_cast<int>(mon.status)) + (mon.status == Status::Sleep ? std::to_string(mon.statusTurns) : "") + (mon.terastallized ? "t" : "") + (mon.seen.itemGone ? "g" : "");
    }
    return out;
}

void BattleView::nextPlace() {
    for (size_t s = 0; s < 2; s++) if (!here_.empty() && !did_[s].empty()) beenHere_[here_][s][did_[s]]++;
    did_ = {};
    here_ = place();
}

std::string BattleView::nameOf(const State& world, int side, Choice c) const {
    const Side& s = world.sides[static_cast<size_t>(side)];
    if (c.isSwitch()) return "switch " + dex_.species(s.mons[c.slot()].species).base;
    if (!c.isMove() || c.code == Choice::kStruggle || c.gimmick() || s.active < 0) return "";
    const int id = s.mon().moves[c.slot()].id;
    return id < 0 ? "" : dex_.move(id).id;
}

int BattleView::timesTried(const State& world, int side, Choice c) const {
    const auto it = beenHere_.find(here_);
    if (it == beenHere_.end() || me_ < 0) return 0;
    const auto& tried = it->second[static_cast<size_t>(side ? 1 - me_ : me_)];
    const auto times = tried.find(nameOf(world, side, c));
    return times == tried.end() ? 0 : times->second;
}

Choice BattleView::usualHere(const State& world, const ChoiceList& legal, Rng& rng) const {
    const auto it = beenHere_.find(here_);
    if (it == beenHere_.end() || me_ < 0) return Choice::pass();
    const auto& theirs = it->second[static_cast<size_t>(1 - me_)];
    int total = 0;
    for (const auto& [name, times] : theirs) total += times;
    int pick = rng.below(total + std::max(2, total));      // at least half of the time anything else, because people get bored too
    for (const auto& [name, times] : theirs) {
        if ((pick -= times) >= 0) continue;
        for (Choice c : legal) if (nameOf(world, 1, c) == name) return c;
        break;
    }
    return Choice::pass();
}
