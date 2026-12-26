// What we expect the opponent to do, and how far to rely on it.
//
// It puts three things together: what people do (ReplyModel), what this player does differently
// (HabitModel), and how good each choice is (the search). After every turn it checks its prediction.
//
// Relying on a prediction is a risk. People make mistakes, and somebody who waits for a mistake that
// never comes plays badly. So after every choice we also ask how careful this player is. Each of five
// levels says how strongly they go for the better choice: from half as careful as is usual at their
// rating to eight times as careful. Every choice makes some levels more likely and others less. Against a
// careful player, the prediction then hardly contains mistakes. See docs/predicting-opponents.md.
#pragma once
#include <string>
#include <vector>

#include "habit_model.h"
#include "search.h"

// Both networks. habits may be missing.
struct PeopleModels {
    ReplyModel replies;
    std::shared_ptr<const HabitModel> habits;
};

class Expectation {
public:
    // rating: 0 = unknown. earlier: from saved battles against this player.
    // personal: a network that studied our earlier battles against them, see regulars.h. May be missing.
    void begin(int rating, const Traits& earlier, std::shared_ptr<const ReplyModel> personal = nullptr) { rating_ = rating; earlier_ = earlier; personal_ = std::move(personal); }

    // Lets the search expect what this player would do now. `past` must stay valid until the search is over.
    void guide(SearchOptions& options, const Simulator& sim, const Past& past) const;
    // The search is done: note what we expected, to compare it with what they do.
    void expect(const SearchOptions& options, const Simulator& sim, const Past& past, const SearchResult& result);
    void update(const SearchOptions& options, const SeenPlay& play);

    double care() const;                         // 1 = as usual at their rating, 2 = twice as careful
    const Traits& game() const { return game_; } // what this battle showed, to save it
    std::string describe() const;

private:
    struct World {                               // one version of their team
        ReplyModel::Question question;
        std::vector<double> usual;               // the chance of each choice, for people in general
        std::array<std::vector<double>, Traits::kCareLevels> chances;     // for this player, at each level of care
        std::vector<SeenAction> options;         // what each choice would look like
    };
    // The chance of each choice before the habits of this battle: people in general, and this player if we know them.
    static std::vector<double> usual(const PeopleModels& models, const ReplyModel* personal, const ReplyModel::Question& question);

    int rating_ = 0;
    std::shared_ptr<const ReplyModel> personal_;
    Traits earlier_, game_;
    HabitModel::Memory memory_{};
    int turn_ = -1;                              // the turn that waiting_ belongs to
    std::vector<World> waiting_;
    double surprise_ = 0;                        // added up over this battle's choices
};
