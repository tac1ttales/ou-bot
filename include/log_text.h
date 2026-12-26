// Small helpers to read the lines of a Showdown battle, such as "|-heal|p2a: Hatterene|80/100|[from] item: Leftovers".
#pragma once
#include <algorithm>
#include <string>
#include <vector>

#include "dex.h"

inline bool startsWith(const std::string& s, const char* prefix) { return s.rfind(prefix, 0) == 0; }
inline bool contains(const std::vector<std::string>& v, const std::string& x) { return std::find(v.begin(), v.end(), x) != v.end(); }
inline std::string arg(const std::vector<std::string>& p, size_t i) { return i < p.size() ? p[i] : ""; }
// "[from] ability: Rough Skin" -> value after the prefix, or "" when absent
inline std::string tagged(const std::vector<std::string>& p, const char* prefix) {
    for (size_t i = 2; i < p.size(); i++)
        if (startsWith(p[i], prefix)) return p[i].substr(std::string(prefix).size());
    return "";
}
// "move: Leech Seed" / "ability: Flash Fire" -> id
inline std::string effectId(const std::string& text) {
    const size_t colon = text.find(": ");
    return toId(colon == std::string::npos ? text : text.substr(colon + 2));
}
