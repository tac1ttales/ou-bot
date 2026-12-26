// What the bot has learned, in versions, so that a change can be tried on a copy and taken back.
//
// The "live" folder is the one the bot plays from. A change is made in a copy of it, the workshop.
// If it proves itself, its files take the place of the live ones, and those are kept.
#pragma once
#include <string>
#include <vector>

class Versions {
public:
    // live: the bot's folder. home: where to keep the versions, on the same disk.
    Versions(std::string live, std::string home);

    // A fresh copy of everything the bot can learn, with its scripts and a link to its program and games.
    void makeWorkshop(const std::string& workshop) const;

    // Files that differ between the workshop and the live folder, such as "data/masters/gen9ou/teams/stall.txt".
    std::vector<std::string> changes(const std::string& workshop) const;
    // Changed files that the bot plays with, without scores, notes and half-finished training.
    static std::vector<std::string> important(const std::vector<std::string>& files);

    // Puts the workshop's changes in place. Returns the number of the new version.
    int promote(const std::string& workshop, const std::string& what);
    // For changes that don't matter for play, such as scores: puts them in place without making a version.
    // Otherwise "undo" would take back these notes instead of the latest real change.
    void takeNotes(const std::string& workshop);
    // Takes the latest version back. Returns what it was, or "" when there is nothing to take back.
    std::string undo();
    // Finishes a promote or undo that a crash cut off. Call it before anything else.
    void recover();

    int latest() const;                              // 0 = none
    // After a download replaced our files: puts what we learned ourselves into a workshop. False if there is nothing.
    bool restoreOwn(const std::string& workshop) const;
    static constexpr int kKept = 3;                  // versions that can be taken back

private:
    void finish(int version, bool back);
    void rememberOwn(const std::vector<std::string>& parts) const;
    std::vector<int> numbers() const;
    std::string live_, home_;
};
