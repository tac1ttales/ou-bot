// Plays out turns on a State. This is a simplified battle engine: it covers the
// moves, abilities and items that matter in OU, and ignores rare interactions.
#pragma once
#include "damage.h"
#include "state.h"

class Simulator {
public:
    explicit Simulator(const Dex& dex) : dex_(dex) {}

    // Every choice the side may make now. Always at least one (Pass when idle).
    ChoiceList legalChoices(const State& s, int side) const;

    // Advances until the next decision. When a U-turn or a faint asks for a
    // replacement, the step ends there and the next step takes the switch.
    void step(State& s, Choice first, Choice second, Rng& rng) const;

    // Only this move, as if nothing kept the user from making it. Used to compare with what a move really did.
    void performMove(State& s, int side, int moveId, bool movesLast, Rng& rng) const;

    // Hidden costs of leaving: what a switch does to the incoming Pokemon.
    // broken: Mold Breaker dragged it in, so its ability doesn't help against entry hazards.
    void sendOut(State& s, int side, int slot, Rng& rng, bool broken = false) const;

    const Dex& dex() const { return dex_; }

    bool neverMisses = false;       // to see what moves do once they hit

private:
    struct Broken;
    void leave(State& s, int side, bool keepBoosts) const;
    void onEntry(State& s, int side, Rng& rng) const;
    void enterHazards(State& s, int side, Rng& rng) const;
    void act(State& s, int side, Choice c, bool movesLast, Rng& rng) const;
    bool canAct(State& s, int side, int slot, const MoveData& move, Rng& rng) const;
    bool cannotWork(const State& s, int side, const MoveData& move) const;
    bool absorbed(State& s, int side, const MoveData& move, Ability def) const;
    void endLock(State& s, int side, Rng& rng) const;
    void missed(State& s, int side, const MoveData& move, Rng& rng) const;
    void placeOn(State& s, int side, int slot) const;
    void gasGone(State& s, int side, Rng& rng) const;
    void changeTypeToMove(State& s, int side, const MoveData& move) const;
    void swapAbilities(State& s, int side, Rng& rng) const;
    void giveAbility(State& s, int side, Ability to, Rng& rng) const;
    bool outOfReach(const Side& side) const;
    bool knockDown(State& s, int side) const;
    void ejectAfterDrop(State& s) const;
    int fractionalPriority(State& s, int side, Choice c, Rng& rng) const;
    void danceAlong(State& s, int side, int moveId, bool movesLast, Rng& rng) const;
    void shakeOff(State& s, int side) const;
    void soulHeart(State& s, const std::array<bool, 2>& standing) const;
    void exitBelowHalf(State& s, int side, int before) const;
    void catchFish(State& s, int side) const;
    void whenHit(State& s, int side, const MoveData& move, Type type, int damage, bool crit, Rng& rng) const;
    void formeByHp(State& s, int side) const;
    void primalForme(State& s, int side) const;
    bool isMeteor(const Mon& mon) const;
    void useMove(State& s, int side, int moveId, bool movesLast, Rng& rng, bool bounced = false) const;
    void damagingMove(State& s, int side, const MoveData& move, bool movesLast, Rng& rng) const;
    void statusMove(State& s, int side, const MoveData& move, Rng& rng, bool bounced) const;
    void secondaryEffects(State& s, int side, const MoveData& move, bool hitSub, Rng& rng) const;
    bool blocksExtras(const State& s, int side, const MoveData& move) const;
    void contactEffects(State& s, int side, const MoveData& move, Rng& rng) const;
    void endOfTurn(State& s, Rng& rng) const;
    void askForReplacements(State& s) const;
    int priorityOf(const State& s, int side, Choice c) const;

    void hurt(State& s, int side, int amount, bool indirect) const;
    void heal(State& s, int side, int amount) const;
    void checkBerries(State& s, int side) const;
    enum class Gone { Used, Thrown, Taken };
    void loseItem(State& s, int side, Gone how = Gone::Used) const;
    void pickUp(State& s, int side, Item item, bool berry) const;
    void berryWorks(State& s, int side, Item berry) const;
    void settleBerries(State& s, int side) const;
    void useAndBoost(State& s, int side, Boosts by) const;
    void boost(State& s, int side, const Boosts& by, bool fromFoe) const;
    bool setStatus(State& s, int side, Status st, int source, Rng& rng) const;
    void addVol(State& s, int side, Vol v, int source, Rng& rng) const;
    void weatherChanged(State& s) const;
    void terrainChanged(State& s) const;
    void clearTerrain(State& s) const;
    void endStrongWeather(State& s) const;
    void setWeather(State& s, int side, Weather w) const;
    void setTerrain(State& s, int side, Terrain t) const;
    void refreshParadox(State& s, int side) const;
    void useSeed(State& s, int side) const;
    void useGimmick(State& s, int side, Rng& rng) const;
    bool inBladeForme(const Mon& mon) const;
    void forceOut(State& s, int side, Rng& rng, bool breaks = false) const;

    const Dex& dex_;
};
