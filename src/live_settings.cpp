#include "live_settings.h"

#include <algorithm>
#include <sstream>

#ifndef _WIN32
#include <poll.h>
#include <unistd.h>
#endif

static std::string describe(const ClickSettings& clicks) {
    return "click-delay " + std::to_string(clicks.percent) + ", long-pause " + std::to_string(clicks.longPercent);
}

// 0 to 100, also written as "20%". Nothing for anything else.
static std::optional<int> percentFrom(std::string text) {
    if (!text.empty() && text.back() == '%') text.pop_back();
    if (text.empty() || text.size() > 3 || !std::all_of(text.begin(), text.end(), [](char c) { return c >= '0' && c <= '9'; })) return {};
    const int n = std::stoi(text);
    if (n > 100) return {};
    return n;
}

std::string changeClicks(const std::string& line, ClickSettings& clicks) {
    std::string easy = line;                       // "--Click-Delay=20" is as good as "click-delay 20"
    for (char& c : easy) c = c == '=' ? ' ' : c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    std::istringstream words(easy);
    std::string name, value;
    if (!(words >> name)) return "";
    const std::string help = "Now: " + describe(clicks) + ". To change them, type for example: click-delay 20   or: long-pause 0   (0 to 100, in % of the choices)";
    ClickSettings changed = clicks;
    do {
        name.erase(0, std::min(name.find_first_not_of('-'), name.size()));
        int* setting = name == "click-delay" ? &changed.percent : name == "long-pause" ? &changed.longPercent : nullptr;
        const auto percent = setting && words >> value ? percentFrom(value) : std::nullopt;
        if (!percent) return "Nothing changed. " + help;
        *setting = *percent;
    } while (words >> name);
    clicks = changed;
    return "Changed, from the next choice on in all games: " + describe(clicks);
}

#ifdef _WIN32
bool TypedLines::possible() { return false; }
std::optional<std::string> TypedLines::next() { return {}; }
#else
// A program in the background that reads from the terminal is stopped by the system, so then we don't.
bool TypedLines::possible() { return isatty(0) && tcgetpgrp(0) == getpgrp(); }

std::optional<std::string> TypedLines::next() {
    pollfd keyboard{0, POLLIN, 0};
    if (possible() && ::poll(&keyboard, 1, 0) > 0 && (keyboard.revents & POLLIN)) {
        char some[256];
        const ssize_t n = read(0, some, sizeof some);      // the terminal hands over whole lines
        if (n > 0) typed_.append(some, static_cast<size_t>(n));
    }
    const size_t end = typed_.find('\n');
    if (end == std::string::npos) return {};
    const std::string line = typed_.substr(0, end);
    typed_.erase(0, end + 1);
    return line;
}
#endif
