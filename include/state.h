// The complete state of a battle as the search sees it. Everything is a plain
// value, so copying a State is one memcpy: the search copies it for each try.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>

#include "dex.h"

#ifdef OUBOT_FIXED_DICE
// Loaded dice, only for tests/test_turns.cpp: scripts/make_turn_cases.js loads Showdown's dice in
// the same way, so both must reach exactly the same position.
class Rng {
public:
    enum class Way { Quiet, Wild, Unlucky };
    explicit Rng(uint64_t) {}
    static inline Way way = Way::Quiet;
    uint64_t next() { return 0; }
    int below(int n) { return way == Way::Wild ? 0 : n - 1; }
    bool chance(int percent) { return percent >= 100 || (way == Way::Wild ? percent > 0 : way == Way::Quiet && percent >= 90); }
    double unit() { return way == Way::Wild ? 0 : way == Way::Quiet ? 0.5 : 0.9999; }
};
#else
// xorshift: tiny and fast; quality is ample for sampling dice rolls.
class Rng {
public:
    explicit Rng(uint64_t seed) : state_(seed * 0x9E3779B97F4A7C15ull | 1) { for (int i = 0; i < 4; i++) next(); }
    uint64_t next() {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 7;
        state_ ^= state_ << 17;
        return state_;
    }
    int below(int n) { return static_cast<int>((next() >> 32) * static_cast<uint64_t>(n) >> 32); }   // 0 .. n-1
    bool chance(int percent) { return percent >= 100 || below(100) < percent; }
    double unit() { return static_cast<double>(next() >> 11) * 0x1.0p-53; }

private:
    uint64_t state_;
};
#endif

struct MoveSlot {
    int16_t id = -1;          // index into Dex moves, -1 = empty or unknown
    int8_t pp = 0;
    bool disabled = false;    // the server said it cannot be used this turn
};

struct Mon {
    int16_t species = -1;
    Type types[2] = {Type::None, Type::None};       // current types
    Type baseTypes[2] = {Type::None, Type::None};   // restored when it switches out
    Type teraType = Type::None;
    bool terastallized = false;
    uint32_t stellarUsed = 0;     // Tera Stellar strengthens each type once: one bit for each type that was
    bool canEvolve = false;       // for Eviolite
    bool itemLocked = false;      // Knock Off and Trick cannot remove it
    int16_t hp = 0, maxhp = 1;
    std::array<int16_t, 5> stats{};   // unboosted, indexed by ATK..SPE
    Ability ability = Ability::None;
    Ability ownAbility = Ability::None;   // the one it gets back when it leaves, after Skill Swap or Trace
    Item item = Item::None;
    Item sleepingItem = Item::None;   // held, but Magic Room or Klutz keeps it from working; `item` is None meanwhile
    Item heldItem() const { return sleepingItem != Item::None ? sleepingItem : item; }
    bool berry = false;
    Item lastItem = Item::None;   // what it used up last; Harvest and Pickup bring it back
    bool lastBerry = false;
    Status status = Status::None;
    uint8_t statusTurns = 0;      // toxic counter, or turns already slept
    bool resting = false;         // Rest always sleeps for exactly two turns
    uint8_t timesHit = 0;         // Rage Fist
    bool abilityUsed = false;     // once-per-battle abilities
    // How far an ability that works in stages has got. Cramorant: 1 has a small fish in its mouth, 2 a Pikachu.
    // Morpeko: 1 is Hangry. Truant: 1 loafs around on its next turn.
    uint8_t stage = 0;
    uint8_t gender = 0;           // 0 unknown, 1 male, 2 female, 3 neither
    uint16_t weight = 0;          // hectograms, so 0.1 kg fits
    std::array<MoveSlot, 4> moves{};
    // The other forme this Pokemon can change into: its Mega Evolution, or the
    // second stance of Aegislash. -1 = none. See changeForme().
    int16_t altSpecies = -1;
    std::array<int16_t, 5> altStats{};
    int16_t altMaxhp = 0;         // 0 = the same
    // A move that has turned out weaker against this Pokemon than our rules say, and we don't know why; see surprises.md.
    enum class Odd : uint8_t { No, NoExtras, NoEffect };
    int16_t oddMove = -1;
    Odd odd = Odd::No;
    uint16_t oddDamage = 4096;    // in 1/4096ths of what we expect
    bool alive() const { return hp > 0; }
};

// Switches a Pokemon to its other forme. The damage it has taken stays the same. A Mega Evolution
// brings a new ability and is final; Aegislash can change back.
void changeForme(const Dex& dex, Mon& mon);
// Whether it holds its Mega Stone and has not used it. Its team may have used up its one Mega Evolution.
bool canMegaEvolve(const Dex& dex, const Mon& mon);

struct Side {
    std::array<Mon, 6> mons{};
    int8_t active = -1;           // -1 before a lead is chosen
    Boosts boosts{};
    uint64_t vols = 0;            // bit set of Vol
    int16_t subHp = 0;
    uint8_t confusionTurns = 0, tauntTurns = 0, encoreTurns = 0, disableTurns = 0, yawnTurns = 0, lockedTurns = 0, trapTurns = 0,
            perishTurns = 0, healBlockTurns = 0, throatChopTurns = 0, magnetRiseTurns = 0, syrupTurns = 0;
    int8_t encoreMove = -1, disabledMove = -1;   // slots
    int8_t lastMove = -1;         // slot used most recently since switching in
    int8_t choiceLock = -1;       // slot
    int8_t paradoxStat = -1;
    uint8_t protectStreak = 0;
    uint8_t sameMoves = 0;        // how often in a row it repeated its last move, for the item Metronome
    uint8_t turnsActive = 0;
    uint8_t actions = 0;          // turns it has acted since entering; Fake Out needs the first
    uint8_t fallen = 0;           // Supreme Overlord count, fixed on entry
    // Side-wide conditions
    uint8_t stealthRock = 0, spikes = 0, toxicSpikes = 0, stickyWeb = 0;
    uint8_t reflect = 0, lightScreen = 0, auroraVeil = 0, tailwind = 0, safeguard = 0, mist = 0;   // turns left
    uint8_t futureTurns = 0;      // Future Sight about to hit this side
    int8_t futureSource = -1;     // slot on the other side
    uint8_t wishTurns = 0;
    int16_t wishHp = 0;
    bool healingWish = false;
    bool gimmickUsed = false;
    bool needSwitch = false;      // must pick a replacement now
    bool movedThisTurn = false, wasHitThisTurn = false, lastMoveFailed = false;
    bool statDropped = false;     // Eject Pack is about to react
    bool usedItem = false;        // this turn, for Pickup
    Item cudBerry = Item::None;   // Cud Chew eats this once more, when cudTurns is over
    uint8_t cudTurns = 0;
    bool statRaised = false;      // this turn; Alluring Voice and Burning Jealousy punish it
    int16_t damageTaken = 0;      // for Counter and Mirror Coat
    Category damageTakenKind = Category::Status;

    bool has(Vol v) const { return vols >> int(v) & 1; }
    void add(Vol v) { vols |= 1ull << int(v); }
    void remove(Vol v) { vols &= ~(1ull << int(v)); }
    Mon& mon() { return mons[active]; }
    const Mon& mon() const { return mons[active]; }
    int aliveCount() const {
        int n = 0;
        for (const Mon& m : mons) n += m.alive();
        return n;
    }
    int faintedCount() const {
        int n = 0;
        for (const Mon& m : mons) n += m.species >= 0 && !m.alive();
        return n;
    }
    bool canSwitchSomewhere() const { return aliveCount() - (active >= 0 && mon().alive() ? 1 : 0) > 0; }
};

// What one player does. Stored in a byte so it can key the search tree.
struct Choice {
    uint8_t code = kPass;
    static constexpr uint8_t kPass = 14, kStruggle = 15, kCodes = 16;
    static Choice move(int slot, bool gimmick = false) { return {static_cast<uint8_t>(slot + (gimmick ? 4 : 0))}; }
    static Choice switchTo(int slot) { return {static_cast<uint8_t>(8 + slot)}; }
    static Choice pass() { return {kPass}; }
    static Choice struggle() { return {kStruggle}; }
    bool isMove() const { return code < 8 || code == kStruggle; }
    bool isSwitch() const { return code >= 8 && code < 14; }
    bool gimmick() const { return code >= 4 && code < 8; }      // Terastallize (or Mega Evolve)
    int slot() const { return isSwitch() ? code - 8 : code & 3; }
    bool operator==(const Choice&) const = default;
};

struct State {
    std::array<Side, 2> sides{};
    Weather weather = Weather::None;
    Terrain terrain = Terrain::None;
    uint8_t weatherTurns = 0, terrainTurns = 0, trickRoom = 0, gravity = 0, magicRoom = 0;   // turns left
    // Set when a U-turn style switch interrupts a turn.
    bool turnOpen = false;
    bool turnEnding = false;      // the effects at the end of the turn are happening
    int8_t pendingSide = -1;
    Choice pending{};

    bool over() const { return sides[0].aliveCount() == 0 || sides[1].aliveCount() == 0; }
    // 1 = side 0 won, 0 = side 1 won, 0.5 = both ran out together
    double result() const {
        int a = sides[0].aliveCount(), b = sides[1].aliveCount();
        return a && !b ? 1.0 : b && !a ? 0.0 : 0.5;
    }
};

struct ChoiceList {
    std::array<Choice, 14> list{};
    int count = 0;
    void add(Choice c) { list[count++] = c; }
    const Choice* begin() const { return list.data(); }
    const Choice* end() const { return list.data() + count; }
};
