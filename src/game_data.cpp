#include "game_data.h"

#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>

#include "version.h"

// Text in JSON: quotes around it, and a backslash before signs with a special meaning.
static std::string quoted(const std::string& text) {
    std::string out = "\"";
    for (const char c : text) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (static_cast<unsigned char>(c) < 32) {
            char code[8];
            std::snprintf(code, sizeof code, "\\u%04x", c);
            out += code;
        } else {
            out += c;
        }
    }
    return out + "\"";
}

// The same for a CSV file, where a quote is written twice.
static std::string csv(const std::string& text) {
    std::string out = "\"";
    for (const char c : text) out += c == '"' ? "\"\"" : c == '\n' ? " " : std::string(1, c);
    return out + "\"";
}

static std::string timeNow() {
    const std::time_t now = std::time(nullptr);
    char text[32];
    std::strftime(text, sizeof text, "%Y-%m-%dT%H:%M:%SZ", std::gmtime(&now));
    return text;
}

static std::string round3(double x) {
    char text[32];
    std::snprintf(text, sizeof text, "%.3f", x);
    return text;
}

static std::string toJson(const Dex& dex, const BattleRecord& r, const GameInfo& info, const std::string& date) {
    std::ostringstream out;
    auto numberOrNull = [](int n) { return n ? std::to_string(n) : std::string("null"); };
    out << "{\"battle\":" << quoted(r.room) << ",\"date\":" << quoted(date) << ",\"format\":" << quoted(std::string(dex.rules().format))
        << ",\"source\":" << quoted(info.source) << ",\"bot\":" << quoted(info.bot) << ",\"version\":" << quoted(kVersion) << ",\"ms\":" << info.milliseconds
        << ",\"reply\":" << r.reply << ",\"reply_trial\":" << info.replyTrial
        << ",\"side\":" << quoted(r.me == 1 ? "p2" : "p1") << ",\"result\":" << r.result << ",\"ending\":" << quoted(r.ending) << ",\"turns\":" << r.turns
        << ",\"rating_before\":" << numberOrNull(r.ratingBefore) << ",\"rating_after\":" << numberOrNull(r.ratingAfter)
        << ",\"opponent\":" << quoted(r.opponent) << ",\"opponent_rating\":" << numberOrNull(r.opponentRating)
        << ",\"opponent_bot\":" << (r.opponentIsBot ? *r.opponentIsBot ? "true" : "false" : "null") << ",\"team\":" << quoted(r.ourTeam);
    if (!info.opponentTeam.empty()) out << ",\"opponent_team\":" << quoted(info.opponentTeam);

    // How carefully the opponent chose; see skill.h.
    out << ",\"opponent_skill\":{\"temperature\":" << round3(r.skill.temperature()) << ",\"loss\":" << round3(r.skill.averageLoss()) << ",\"choices\":" << r.skill.choices() << ",\"bold\":" << round3(r.skill.bold()) << ",\"evidence\":[";
    for (size_t i = 0; i < r.skill.evidence().size(); i++) out << (i ? "," : "") << round3(r.skill.evidence()[i]);
    out << "]";
    for (const auto& [name, counts] : {std::pair{"did", r.skill.habits().did}, std::pair{"expected", r.skill.habits().expected}}) {
        out << ",\"" << name << "\":[";       // switches, attacks, status moves, terastallizing
        for (size_t k = 0; k < counts.size(); k++) out << (k ? "," : "") << round3(counts[k]);
        out << "]";
    }
    out << "},\"opponent_traits\":{\"choices\":" << r.traits.choices << ",\"care\":[";
    for (size_t k = 0; k < r.traits.care.size(); k++) out << (k ? "," : "") << round3(r.traits.care[k]);
    out << "],\"more\":[";
    for (size_t i = 0; i < r.traits.more.size(); i++) out << (i ? "," : "") << round3(r.traits.more[i]);
    out << "]}";
    // Only what the battle showed. The item is the one that it started with. An empty item or ability means it was never seen.
    out << ",\"opponent_seen\":[";
    for (size_t i = 0; i < r.theirs.size(); i++) {
        const SeenMon& mon = r.theirs[i];
        out << (i ? "," : "") << "{\"species\":" << quoted(mon.seen.species) << ",\"came_in\":" << (mon.revealed ? "true" : "false") << ",\"moves\":[";
        for (size_t m = 0; m < mon.seen.moves.size(); m++) out << (m ? "," : "") << quoted(mon.seen.moves[m]);
        out << "],\"first_item\":true,\"item\":" << quoted(mon.seen.item) << ",\"ability\":" << quoted(mon.seen.ability)
            << ",\"tera\":" << quoted(mon.seen.tera == Type::None ? "" : std::string(typeName(mon.seen.tera)))
            << ",\"min_speed\":" << mon.seen.minSpeed << ",\"max_speed\":" << mon.seen.maxSpeed << "}";
    }

    // Each idea is [name, share of the search, estimated win chance].
    out << "],\"decisions\":[";
    for (size_t i = 0; i < r.choices.size(); i++) {
        const Decision& d = r.choices[i];
        out << (i ? "," : "") << "{\"turn\":" << d.turn << ",\"chosen\":" << quoted(d.chosen) << ",\"ideas\":[";
        for (size_t k = 0; k < d.ideas.size(); k++)
            out << (k ? "," : "") << "[" << quoted(d.ideas[k].label) << "," << round3(d.ideas[k].share) << "," << round3(d.ideas[k].winChance) << "]";
        out << "]}";
    }
    out << "]}\n";
    return out.str();
}

void saveGame(const std::string& dir, const Dex& dex, const BattleRecord& r, const GameInfo& info) {
    if (dir.empty()) return;
    std::filesystem::create_directories(dir);
    // The name comes from the server, so keep only what a file name should have.
    std::string file;
    for (const char c : r.room) file += (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' ? c : '_';
    std::ofstream(dir + "/" + file + ".log") << "## bot version " << kVersion << "\n" << r.log;

    const std::string table = dir + "/battles.csv", date = timeNow();
    const bool isNew = !std::filesystem::exists(table);
    std::ofstream out(table, std::ios::app);
    if (isNew) out << "battle,result,turns,bot,opponent,ms_per_decision,rejected_choices,bot_team,opponent_team\n";
    out << r.room << ',' << (r.result == 1 ? "win" : r.result == 0 ? "loss" : "tie") << ',' << r.turns << ',' << info.bot << ',' << csv(info.opponent) << ','
        << info.milliseconds << ',' << r.rejected << ',' << csv(r.ourTeam) << ',' << csv(info.opponentTeam) << '\n';

    std::ofstream data(dir + "/games.jsonl", std::ios::app);
    data << toJson(dex, r, info, date);
    if (!out || !data) throw std::runtime_error("cannot save the battle in " + dir);
}
