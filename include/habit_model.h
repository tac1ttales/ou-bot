// Gets to know the player across from us.
//
// ReplyModel (reply_model.h) predicts what people in general would do. HabitModel corrects that for
// one player, from what they did so far: in this battle, and in earlier ones that we saved. After
// every choice it compares what they did with what was expected. Somebody who switches into hits,
// or always takes the knockout, differs from the average in the same way again and again.
//
//   - Within a battle it is a recurrent neural network (a GRU, "gated recurrent unit"). It has a memory
//     of 48 numbers. After every turn, two gates decide how much of it to overwrite with
//     what just happened. What to remember, it learned from replays.
//   - From earlier battles it keeps one sum per number that describes a choice: did - expected.
//
// Both give a "taste": how much this player likes each property of a choice more than others do.
// The method was picked by a test on battles it had not seen: docs/predicting-opponents.md.
#pragma once
#include "reply_model.h"

// How a player's choices differed from what was expected, added up over a number of choices.
struct Traits {
    std::array<float, ReplyModel::kOption> more{};
    double choices = 0;
    // How well each level of care explains their choices, as log likelihood; see expectation.h.
    static constexpr int kCareLevels = 5;
    std::array<double, kCareLevels> care{};
};

class HabitModel {
public:
    static constexpr int kMemory = 48;
    static constexpr int kInput = 2 * ReplyModel::kOption + ReplyModel::kSituation;
    using Memory = std::array<float, kMemory>;
    using Taste = std::array<float, ReplyModel::kOption>;

    void load(const std::string& file);                                 // throws when it cannot be read
    void save(const std::string& file, const std::string& note) const;

    // The chances of ReplyModel, corrected for this player.
    std::vector<double> chances(const ReplyModel::Question& q, const std::vector<double>& usual, const Memory& memory, const Traits& earlier) const;
    // They picked this one: remember it, and add how it differed from `usual` to `game`.
    void remember(const ReplyModel::Question& q, const std::vector<double>& usual, int picked, Memory& memory, Traits& game) const;

    // --- Learning ---
    struct Step { const ReplyModel::Question* question; std::vector<double> usual; int picked; };
    // Adds the slopes for one player's choices in one battle, in order. Returns the surprise, added up.
    double learnFrom(const std::vector<Step>& battle, const Traits& earlier, std::vector<float>& slopes) const;
    void reset(const std::array<float, ReplyModel::kOption>& sizes, uint64_t seed);

    // Where each part begins in `numbers`.
    static constexpr size_t kGate = (kInput + kMemory + 1) * kMemory;   // weights and one bias per memory cell
    static constexpr size_t aForget = 0, aReset = kGate, aNew = 2 * kGate, aTaste = 3 * kGate, aEarlier = aTaste + kMemory * ReplyModel::kOption,
                            aDoubt = aEarlier + ReplyModel::kOption, aTrust = aDoubt + 1, kSize = aTrust + 1;
    std::vector<float> numbers;
    std::array<float, ReplyModel::kOption> scale{};                     // brings all properties to a similar size; not learned

private:
    struct Inside;
    void look(const ReplyModel::Question& q, const std::vector<double>& usual, int picked, std::array<float, kInput>& input) const;
    void next(const std::array<float, kInput>& input, const Memory& memory, Inside& inside) const;
    Taste taste(const Memory& memory, const Traits& earlier) const;
};
