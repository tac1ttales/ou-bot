// Suggests a move, with reasons, for a battle that somebody plays in their browser.
// It knows only what they paste: their team once, then the text of the page after each turn.
// It has no connection to any server, so the person makes every move themselves.
#pragma once
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "battle_view.h"
#include "log_reader.h"
#include "search.h"

struct Advice {
    struct Idea { std::string label; double winChance = 0.5, share = 0; };   // share: part of the search spent on it
    std::string title;                  // "Turn 5"
    std::vector<Idea> ideas;            // best first; the first one is the suggestion
    std::vector<std::string> reasons;
    std::string text() const;
};

class Advisor {
public:
    Advisor(const Simulator& sim, const SetPredictor& sets, const BattleText& text, std::vector<FullSet> team, const SearchOptions& options);

    // Text copied from the page: everything, only the new turns, or anything between.
    // Text that it already has is recognized. Returns a warning, or "".
    std::string paste(const std::string& text);
    void forget();                                      // before a new battle

    LogReader::Waiting waiting() const { return reader_->waiting(); }
    std::string situation() const;                      // one line on what it thinks the battle looks like
    std::string setHp(int side, double percent);        // corrects the active Pokemon; returns "" or why not
    Advice advise();                                    // only when waiting for a lead, move or switch

    const LogReader& reader() const { return *reader_; }
    const BattleView& view() const { return *view_; }

private:
    void replay();                                      // reads the whole battle again from the start
    void useScreen(const std::vector<std::string>& before, const std::vector<std::string>& all);
    void refreshRequest();
    std::vector<BattleView::Option> options();
    std::vector<std::string> explain(const SearchResult& result, Choice best);

    const Simulator& sim_;
    const SetPredictor& sets_;
    const BattleText& text_;
    std::vector<FullSet> team_;
    SearchOptions options_;
    Rng rng_;
    std::vector<std::string> lines_;                    // the battle so far, as the page writes it
    std::map<int, std::array<double, 2>> hp_;           // turn -> real HP of both, 0 = not known
    std::unique_ptr<LogReader> reader_;
    std::unique_ptr<BattleView> view_;
};

// Reads a team the way the Teambuilder exports it. Throws with a readable message.
std::vector<FullSet> readPastedTeam(const Dex& dex, const std::string& text);
