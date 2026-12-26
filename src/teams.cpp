#include "teams.h"

#include <cctype>
#include <fstream>
#include <sstream>
#include <stdexcept>

#include "battle_view.h"
#include "mastery.h"

static std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) a++;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) b--;
    return s.substr(a, b - a);
}

// "252 HP / 4 Atk" -> numbers in hp atk def spa spd spe order
static void readSpread(const std::string& text, std::array<int, 6>& out) {
    static const char* const names[] = {"hp", "atk", "def", "spa", "spd", "spe"};
    std::stringstream in(text);
    for (std::string part; std::getline(in, part, '/');) {
        std::stringstream one(part);
        int value = 0;
        std::string stat;
        one >> value >> stat;
        for (int i = 0; i < 6; i++) if (toId(stat) == names[i]) out[i] = value;
    }
}

std::vector<FullSet> parseTeam(const std::string& text) {
    std::vector<FullSet> team;
    bool open = false;
    std::stringstream in(text);
    for (std::string line; std::getline(in, line);) {
        line = trim(line);
        if (line.empty()) { open = false; continue; }
        if (!open) {
            open = true;
            FullSet s;
            const size_t at = line.rfind(" @ ");
            if (at != std::string::npos) { s.item = toId(line.substr(at + 3)); line = trim(line.substr(0, at)); }
            if (line.size() > 4 && (line.substr(line.size() - 4) == " (M)" || line.substr(line.size() - 4) == " (F)")) line = line.substr(0, line.size() - 4);
            const size_t bracket = line.rfind(" (");   // "Nickname (Species)"
            if (bracket != std::string::npos && line.back() == ')') line = line.substr(bracket + 2, line.size() - bracket - 3);
            s.species = toId(line);
            team.push_back(s);
            continue;
        }
        FullSet& s = team.back();
        if (line.rfind("Ability: ", 0) == 0) s.ability = toId(line.substr(9));
        else if (line.rfind("Level: ", 0) == 0) s.level = std::stoi(line.substr(7));
        else if (line.rfind("Tera Type: ", 0) == 0) s.tera = typeFromName(line.substr(11));
        else if (line.rfind("EVs: ", 0) == 0) readSpread(line.substr(5), s.evs);
        else if (line.rfind("IVs: ", 0) == 0) readSpread(line.substr(5), s.ivs);
        else if (line.rfind("- ", 0) == 0) s.moves.push_back(toId(line.substr(2)));
        else if (line.size() > 7 && line.substr(line.size() - 7) == " Nature") s.nature = toId(line.substr(0, line.size() - 7));
        else if (line.find(": ") == std::string::npos) throw std::runtime_error("team line not understood: " + line);
    }
    return team;
}

std::vector<FullSet> loadTeam(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot open team " + path);
    std::stringstream text;
    text << in.rdbuf();
    return parseTeam(text.str());
}

std::string packTeam(const Dex& dex, const std::vector<FullSet>& team) {
    std::string out;
    for (const FullSet& s : team) {
        if (!out.empty()) out += "]";
        const int index = dex.speciesIndex(s.species);
        if (index < 0) throw std::runtime_error("unknown species in team: " + s.species);
        out += dex.species(index).name + "||" + s.item + "|" + s.ability + "|";
        for (size_t i = 0; i < s.moves.size(); i++) out += (i ? "," : "") + s.moves[i];
        out += "|" + s.nature + "|";
        for (int i = 0; i < 6; i++) out += (i ? "," : "") + (s.evs[i] ? std::to_string(s.evs[i]) : std::string());
        out += "||";
        for (int i = 0; i < 6; i++) out += (i ? "," : "") + (s.ivs[i] != 31 ? std::to_string(s.ivs[i]) : std::string());
        out += "||" + (s.level != 100 ? std::to_string(s.level) : std::string()) + "|,,,,," + (s.tera == Type::None ? "" : typeName(s.tera));
    }
    return out;
}

// "252,,4,,," -> numbers; an empty place keeps what it was
static void readNumbers(const std::string& text, std::array<int, 6>& out) {
    const auto parts = splitString(text, ',');
    for (size_t i = 0; i < parts.size() && i < out.size(); i++) if (!parts[i].empty()) out[i] = std::stoi(parts[i]);
}

std::vector<FullSet> unpackTeam(const std::string& packed) {
    std::vector<FullSet> team;
    for (const std::string& one : splitString(packed, ']')) {
        // name | species | item | ability | moves | nature | EVs | gender | IVs | shiny | level | happiness and more, tera type last
        const auto p = splitString(one, '|');
        if (p.size() < 12) throw std::runtime_error("packed team not understood: " + one);
        FullSet s;
        s.species = toId(p[1].empty() ? p[0] : p[1]);
        s.item = p[2];
        s.ability = p[3];
        s.moves = splitString(p[4], ',');
        s.nature = p[5];
        readNumbers(p[6], s.evs);
        readNumbers(p[8], s.ivs);
        if (!p[10].empty()) s.level = std::stoi(p[10]);
        const std::string tera = splitString(p[11], ',').back();
        if (!tera.empty()) s.tera = typeFromName(tera);
        team.push_back(s);
    }
    return team;
}

uint64_t fingerprint(const std::string& text) {
    uint64_t h = 1469598103934665603ull;
    for (const char c : text) h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ull;
    return h;
}

bool keptForExams(const Dex& dex, const std::vector<FullSet>& team) {
    std::string six;
    for (const std::string& species : speciesOf(dex, team)) six += species + " ";
    return fingerprint(six) / 7 % 4 == 0;
}
