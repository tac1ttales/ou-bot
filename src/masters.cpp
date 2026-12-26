#include "masters.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <thread>

#include "search.h"
#include "team_pool.h"
#include "teams.h"

namespace fs = std::filesystem;

double ExamScore::error() const {
    // Half a win and half a loss extra, so that 10 out of 10 isn't taken for certain.
    const double p = (won + 0.5) / (games + 1);
    return games ? std::sqrt(p * (1 - p) / games) : 1;
}

bool clearlyBetter(const MasterTeam& a, const MasterTeam& b) { return a.strength() - b.strength() > 2 * std::hypot(a.score.error(), b.score.error()); }

// The same on every computer, unlike std::hash.
static uint64_t fingerprint(const std::string& text) {
    uint64_t h = 1469598103934665603ull;
    for (const char c : text) h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ull;
    return h;
}

MasterField splitField(const Dex& dex, const std::string& name, const std::vector<std::vector<FullSet>>& teams, const std::vector<std::vector<FullSet>>& rivals) {
    MasterField field;
    field.rivals = rivals;
    uint64_t all = 0;
    for (const auto& team : rivals) all += fingerprint("rival " + packTeam(dex, team));
    for (const auto& team : teams) {
        std::string six;
        for (const std::string& species : speciesOf(dex, team)) six += species + " ";
        const uint64_t h = fingerprint(six);
        all += fingerprint(packTeam(dex, team));
        (h / 7 % 4 == 0 ? field.exam : field.practice).push_back(team);
    }
    char mark[24];
    std::snprintf(mark, sizeof mark, "-%08llx", static_cast<unsigned long long>(all & 0xffffffff));
    field.name = name + mark;
    return field;
}

ExamScore takeExam(const Simulator& sim, const std::vector<FullSet>& team, const Mastery* mastery, const MasterField& field,
                   const SearchOptions& search, int games, uint64_t seed, const PracticeOptions& o) {
    std::vector<double> won(static_cast<size_t>(games), 0);
    std::atomic<int> next{0}, played{0};
    const auto opponent = [&](size_t game) -> const std::vector<FullSet>& {
        if (field.rivals.empty()) return field.exam[game % field.exam.size()];
        const auto& side = game % 2 ? field.rivals : field.exam;
        return side[game / 2 % side.size()];
    };
    auto worker = [&] {
        for (int game; !(o.stopping && o.stopping()) && (game = next++) < games; played++)
            won[static_cast<size_t>(game)] = masteryGame(sim, team, opponent(static_cast<size_t>(game)), mastery, search, seed * 1000003 + static_cast<uint64_t>(game), o.sets);
    };
    std::vector<std::thread> threads;
    for (int i = 1; i < o.threads; i++) threads.emplace_back(worker);
    worker();
    for (std::thread& t : threads) t.join();
    ExamScore score;
    if (played < games) return score;            // stopped: half an exam says nothing
    score.games = games;
    for (const double w : won) score.won += w;
    return score;
}

MasterTeams::MasterTeams(const Dex& dex, const Meta& meta, std::string folder) : dex_(dex), meta_(meta), folder_(std::move(folder)) {
    std::ifstream in(folder_ + "/masters.txt");
    for (std::string line; std::getline(in, line);) {
        std::istringstream words(line);
        std::string kind;
        if (!(words >> kind) || kind[0] == '#') continue;
        if (kind == "tried") {
            std::string key;
            if (words >> key) tried_.push_back(key);
        } else if (kind == "master") {
            MasterTeam m;
            std::string won;
            if (!(words >> m.name >> won >> m.score.won >> won >> m.score.games >> won >> m.field)) throw std::runtime_error("cannot read this line in " + folder_ + "/masters.txt: " + line);
            std::string note;
            m.losing = (words >> note) && note == "losing";
            const std::string file = folder_ + "/teams/" + m.name + ".txt";
            if (!fs::exists(file)) continue;      // scripts/drop_banned.js took it out of play
            m.team = loadTeam(file);
            const std::string practice = folder_ + "/practice/" + m.name + ".txt";
            if (fs::exists(practice)) m.practice = loadMastery(practice);
            // Somebody changed the team by hand, so the old practice and score say little.
            if (m.practice.games && m.practice.species != speciesOf(dex, m.team)) { m.practice = {}; m.field.clear(); }
            teams_.push_back(std::move(m));
        }
    }
}

void MasterTeams::save() const {
    for (const char* sub : {"/teams", "/practice"}) fs::create_directories(folder_ + sub);
    // Everything is written first and the list last. Files of former masters go at the end, so that
    // stopping in the middle never leaves a master without its team.
    for (const MasterTeam& m : teams_) {
        std::ofstream(folder_ + "/teams/" + m.name + ".txt") << exportTeam(dex_, meta_, m.team);
        if (m.practice.games) saveMastery(folder_ + "/practice/" + m.name + ".txt", m.practice);
        else fs::remove(folder_ + "/practice/" + m.name + ".txt");
    }
    const std::string path = folder_ + "/masters.txt";
    {
        std::ofstream out(path + ".new");
        out << "# The master teams, written by \"oubot masters\". See docs/masters.md.\n";
        for (const MasterTeam& m : teams_) out << "master " << m.name << " won " << m.score.won << " of " << m.score.games << " against " << (m.field.empty() ? "nobody" : m.field) << (m.losing ? " losing" : "") << "\n";
        for (const std::string& key : tried_) out << "tried " << key << "\n";
        if (!out.flush()) throw std::runtime_error("cannot write " + path);
    }
    fs::rename(path + ".new", path);
    for (const char* sub : {"/teams", "/practice"}) {
        std::vector<fs::path> old;
        for (const auto& entry : fs::directory_iterator(folder_ + sub))
            if (std::none_of(teams_.begin(), teams_.end(), [&](const MasterTeam& m) { return entry.path().filename() == m.name + ".txt"; })) old.push_back(entry.path());
        if (!old.empty()) fs::create_directories(folder_ + "/former" + sub);
        for (const fs::path& file : old) fs::rename(file, folder_ + "/former" + sub + "/" + file.filename().string());
    }
}

// Real games are the best test, but there are few of them and they depend on who was there.
void MasterTeams::countLosses(const std::vector<std::pair<std::string, std::vector<FullSet>>>& challengers, const MasterOptions& o) {
    // The challengers count too: they show how often the bot usually wins against the same people.
    std::vector<PoolTeam> all(teams_.size());
    for (size_t i = 0; i < teams_.size(); i++) all[i].sets = teams_[i].team;
    std::vector<std::vector<std::string>> known;
    for (const MasterTeam& m : teams_) known.push_back(speciesOf(dex_, m.team));
    for (const auto& [name, team] : challengers) {
        if (std::find(known.begin(), known.end(), speciesOf(dex_, team)) != known.end()) continue;
        known.push_back(speciesOf(dex_, team));
        all.emplace_back().sets = team;
    }
    countRealGames(dex_, o.games, all);
    bool changed = false;
    for (size_t i = 0; i < teams_.size(); i++) {
        MasterTeam& m = teams_[i];
        m.realGames = all[i].realGames;
        m.realSurprise = all[i].realSurprise;
        // Two standard errors: the result of one even game moves by about half a win.
        const bool losing = m.realGames >= 20 && m.realSurprise < -std::sqrt(m.realGames);
        if (losing && !m.losing) {
            char text[200];
            std::snprintf(text, sizeof text, "%s won %.1f real games fewer than expected, out of %d. Every other team may try again to take a place.", m.name.c_str(), -m.realSurprise, m.realGames);
            if (o.practice.say) o.practice.say(text);
            tried_.clear();
        }
        changed = changed || losing != m.losing;
        m.losing = losing;
    }
    if (changed) save();
}

int MasterTeams::placeFor(const Dex& dex, const std::vector<MasterTeam>& teams, const MasterTeam& challenger, const MasterOptions& o) {
    const auto species = speciesOf(dex, challenger.team);
    std::vector<std::vector<std::string>> theirs;
    for (const MasterTeam& m : teams) theirs.push_back(speciesOf(dex, m.team));
    // Is the challenger different enough from the others when it takes this place?
    const auto differs = [&](size_t place) {
        std::map<std::string, int> count;
        for (size_t i = 0; i < teams.size(); i++) {
            if (i == place) continue;
            int shared = 0;
            for (const std::string& s : theirs[i]) if (std::find(species.begin(), species.end(), s) != species.end()) { shared++; count[s]++; }
            if (shared > o.maxShared) return false;
        }
        return std::all_of(count.begin(), count.end(), [&](const auto& c) { return c.second < o.perPokemon(); });
    };
    double average = 0;
    for (const MasterTeam& m : teams) average += m.strength() / static_cast<double>(teams.size());
    const bool strongEnough = teams.empty() || challenger.strength() > average - o.maxBehind;
    if (teams.size() < static_cast<size_t>(o.places) && strongEnough && differs(teams.size())) return static_cast<int>(teams.size());
    int place = -1;
    for (size_t i = 0; i < teams.size(); i++)
        if (differs(i) && (place < 0 || teams[i].strength() < teams[static_cast<size_t>(place)].strength())) place = static_cast<int>(i);
    return place >= 0 && clearlyBetter(challenger, teams[static_cast<size_t>(place)]) ? place : -1;
}

void MasterTeams::update(const Simulator& sim, const std::vector<std::pair<std::string, std::vector<FullSet>>>& challengers, const MasterField& field,
                         const SearchOptions& search, const MasterOptions& o) {
    if (field.practice.empty() || field.exam.empty()) throw std::runtime_error("not enough real teams to practice against and to be tested by");
    const auto stopping = [&] { return o.practice.stopping && o.practice.stopping(); };
    const auto say = [&](const std::string& text) { if (o.practice.say) o.practice.say(text); };
    const auto percent = [](const ExamScore& s) {
        char text[60];
        std::snprintf(text, sizeof text, "%.1f%% (give or take %.1f)", 100 * s.rate(), 200 * s.error());
        return std::string(text);
    };
    SearchOptions exam = search;
    exam.iterations = o.examSteps;
    exam.guideWeight = exam.guide ? o.examGuide : 0;
    // Two different sets of battles: the first chooses, the second gives the score. The best of
    // several tries was partly lucky, and only new battles show how good it really is.
    const uint64_t choosing = o.practice.seed * 2 + 1, scoring = o.practice.seed * 2 + 2;
    // Practices, keeps the best version, and gives it a score. False when stopped.
    const auto master = [&](MasterTeam& m, const ExamScore& general) {
        ExamScore best = general;
        Mastery kept;
        if (m.practice.games) {
            const ExamScore old = takeExam(sim, m.team, &m.practice, field, exam, o.examGames, choosing, o.practice);
            if (old.rate() > best.rate()) { best = old; kept = m.practice; }
        }
        const Mastery fresh = practiceTeam(sim, m.name, m.team, field.practice, search, o.practice);
        if (stopping()) return false;
        const ExamScore now = takeExam(sim, m.team, &fresh, field, exam, o.examGames, choosing, o.practice);
        if (now.rate() > best.rate()) { best = now; kept = fresh; }
        const ExamScore score = takeExam(sim, m.team, kept.games ? &kept : nullptr, field, exam, o.examGames, scoring, o.practice);
        if (stopping()) return false;
        say(m.name + ": " + percent(general) + " without practice, " + percent(now) + " with it. In new battles: " + percent(score) + ".");
        m.practice = kept;
        m.score = score;
        m.field = field.name;
        return true;
    };

    countLosses(challengers, o);
    for (MasterTeam& m : teams_) {
        if (stopping()) return;
        if (m.field == field.name && !o.retest) continue;
        say(m.name + ": testing this master again.");
        const ExamScore general = takeExam(sim, m.team, nullptr, field, exam, o.examGames, choosing, o.practice);
        if (!stopping() && master(m, general)) save();
    }
    for (const auto& [name, team] : challengers) {
        if (stopping()) return;
        const std::string packed = packTeam(dex_, team);
        const bool known = std::any_of(teams_.begin(), teams_.end(), [&](const MasterTeam& m) { return packTeam(dex_, m.team) == packed; });
        char mark[24];
        std::snprintf(mark, sizeof mark, "%016llx", static_cast<unsigned long long>(fingerprint(packed)));
        const std::string key = std::string(mark) + "/" + field.name;
        if (known || std::find(tried_.begin(), tried_.end(), key) != tried_.end()) continue;

        MasterTeam m;
        m.name = name;
        std::replace(m.name.begin(), m.name.end(), ' ', '_');    // names are single words in masters.txt
        m.team = team;
        while (std::any_of(teams_.begin(), teams_.end(), [&](const MasterTeam& other) { return other.name == m.name; })) m.name += "_new";
        const std::string misfit = o.misfit ? o.misfit(team) : "";
        if (!misfit.empty()) {
            say(name + " doesn't fit together: " + misfit + ".");
            tried_.push_back(key);
            save();
            continue;
        }
        const ExamScore general = takeExam(sim, team, nullptr, field, exam, o.examGames, choosing, o.practice);
        if (stopping()) return;
        // Practice takes long and has never added more than 12 points, so a team that would need
        // more than that doesn't get to practice.
        constexpr double kMostGain = 0.12;
        m.score = general;
        m.score.won = std::min<double>(general.games, general.won + kMostGain * general.games);
        if (placeFor(dex_, teams_, m, o) < 0) {
            say(name + ": " + percent(general) + " without practice, too far behind to become a master.");
            tried_.push_back(key);
            save();
            continue;
        }
        if (!master(m, general)) return;
        const int place = placeFor(dex_, teams_, m, o);
        if (place < 0) {
            say(name + " isn't strong enough for a place.");
            tried_.push_back(key);
        } else if (place == static_cast<int>(teams_.size())) {
            say(name + " is a new master team.");
            teams_.push_back(m);
        } else {
            say(name + " replaces " + teams_[static_cast<size_t>(place)].name + ".");
            teams_[static_cast<size_t>(place)] = m;
        }
        save();
    }
}
