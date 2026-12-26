// Changing how long the bot waits while it plays: type "click-delay 20" in its window and press Enter.
#pragma once
#include <optional>
#include <string>

struct ClickSettings {
    int percent = 0;       // of the choices that wait a moment before they are sent, see click_delay.h
    int longPercent = 0;   // of the choices with a pause of 10 to 30 seconds, when the clock allows it
};

// Reads a typed line such as "click-delay 20" or "--click-delay 20 --long-pause 0" and changes the
// settings. A line with a mistake changes nothing. Returns what to tell the person, "" for an empty line.
std::string changeClicks(const std::string& line, ClickSettings& clicks);

// What somebody types in our window. It never waits for them.
class TypedLines {
public:
    std::optional<std::string> next();   // the next complete line, if there is one
    static bool possible();              // false when nobody can type, such as when `oubot run` started us

private:
    std::string typed_;
};
