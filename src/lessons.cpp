#include "lessons.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "mastery.h"

// ---------------------------------------------------------------- studying

std::vector<size_t> turningPoints(const std::vector<Moment>& moments, int count) {
    constexpr double kSmall = 0.02;
    // The last moment counts as a drop to zero: the battle was lost.
    auto drop = [&](size_t i) { return moments[i].winChance - (i + 1 < moments.size() ? moments[i + 1].winChance : 0); };
    std::vector<size_t> order;
    for (size_t i = 0; i < moments.size(); i++) if (drop(i) > kSmall) order.push_back(i);
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return drop(a) > drop(b); });
    if (order.size() > static_cast<size_t>(count)) order.resize(static_cast<size_t>(count));
    return order;
}

std::vector<Finding> studyLoss(const Simulator& sim, const std::vector<Moment>& moments, SearchOptions search, const StudyOptions& options) {
    search.threads = 1;                             // in the background, so leave the rest for the next battle
    search.askTheirs = false;
    search.expected = nullptr;
    search.rootChoices.clear();
    search.theirCareless = search.theirBold = 0;    // what is right against someone who makes no mistakes
    const double longer = options.timesLonger, usual = search.milliseconds, perWorld = usual / std::max(1, search.worldsPerThread);
    if (search.iterations) search.iterations = static_cast<int>(search.iterations * longer);
    std::vector<Finding> out;
    for (const size_t at : turningPoints(moments, options.turns)) {
        const Moment& m = moments[at];
        if (m.worlds.empty()) continue;
        search.worldsPerThread = static_cast<int>(m.worlds.size());
        // When scouting, one search holds all the worlds, so their number doesn't matter.
        search.milliseconds = static_cast<int>(search.scout > 0 ? usual * longer : perWorld * longer * static_cast<double>(m.worlds.size()));
        search.seed++;
        size_t next = 0;
        const SearchResult result = ::search(sim, [&](Rng&) { return m.worlds[next++ % m.worlds.size()]; }, search);
        if (result.actions.empty()) continue;
        const ActionResult& best = result.actions[0];
        Finding& f = out.emplace_back(Finding{at, best.choice, 0, 0});
        for (const ActionResult& a : result.actions) {
            f.truth += a.share * a.value;
            if (a.choice == m.played) f.cost = std::max(0.0, best.value - a.value);
        }
        if (f.cost == 0) f.better = m.played;    // at least as good, so there was nothing better
    }
    return out;
}

// ---------------------------------------------------------------- the notebook

// One line: turn 14 kingambit greattusk swordsdance suckerpunch 0.7200 0.5400 0.0610 | six species | name=number ... .
void appendLessons(const std::string& path, const std::vector<LossLesson>& lessons) {
    if (lessons.empty()) return;
    const auto folder = std::filesystem::path(path).parent_path();
    if (!folder.empty()) std::filesystem::create_directories(folder);
    std::ostringstream text;
    for (const LossLesson& l : lessons) {
        char numbers[80];
        std::snprintf(numbers, sizeof numbers, "%.4f %.4f %.4f", l.before, l.truth, l.cost);
        text << "turn " << l.turn << ' ' << l.mine << ' ' << l.theirs << ' ' << l.played << ' ' << l.better << ' ' << numbers << " |";
        for (const std::string& species : l.team) text << ' ' << species;
        text << " |";
        for (const auto& [name, times] : l.facts) text << ' ' << name << '=' << times;
        text << " .\n";               // the dot shows that the line is complete
    }
    std::ofstream(path, std::ios::app) << text.str();
}

std::vector<LossLesson> loadLessons(const std::string& path) {
    std::vector<LossLesson> out;
    std::ifstream in(path);
    for (std::string line; std::getline(in, line);) {
        std::istringstream words(line);
        LossLesson l;
        std::string word;
        if (!(words >> word >> l.turn >> l.mine >> l.theirs >> l.played >> l.better >> l.before >> l.truth >> l.cost >> word) || word != "|") continue;
        while (words >> word && word != "|") l.team.push_back(word);
        bool complete = false;
        while (words >> word) {
            if (word == ".") { complete = true; break; }
            const size_t equals = word.find('=');
            if (equals == std::string::npos) break;
            l.facts.push_back({word.substr(0, equals), static_cast<float>(std::atof(word.c_str() + equals + 1))});
        }
        if (complete && l.truth >= 0 && l.truth <= 1) out.push_back(std::move(l));
    }
    return out;
}

// ---------------------------------------------------------------- after a battle

static std::string activeName(const Dex& dex, const Side& side) {
    return side.active < 0 ? "-" : dex.species(side.mon().species).base;
}

static std::string nameOf(const Dex& dex, const Side& side, Choice c) {
    if (c.isSwitch()) return "switch:" + dex.species(side.mons[static_cast<size_t>(c.slot())].species).base;
    if (!c.isMove() || c.code == Choice::kStruggle || side.active < 0) return "-";
    const int move = side.mon().moves[static_cast<size_t>(c.slot())].id;
    return move < 0 ? "-" : dex.move(move).id + (c.gimmick() ? "+tera" : "");
}

LossCoach::LossCoach(const Simulator& sim, std::string path, const SearchOptions& search, const StudyOptions& options)
    : sim_(sim), path_(std::move(path)), search_(search), options_(options) {}

LossCoach::~LossCoach() { wait(); }

void LossCoach::wait() { if (studying_.joinable()) studying_.join(); }

void LossCoach::decided(const BattleView& view, const SearchResult& result, const ActionResult& picked) {
    constexpr size_t kWorlds = 4;
    if (view.preview()) return;       // nothing has happened yet that could teach something
    Moment m;
    m.played = picked.choice;
    m.winChance = picked.value;
    m.turn = view.turn();
    for (const WorldResult& w : result.theirs) if (m.worlds.size() < kWorlds) m.worlds.push_back(w.world);
    moments_.push_back(std::move(m));
}

void LossCoach::finished(double result) {
    std::vector<Moment> moments = std::move(moments_);
    moments_.clear();
    if (result != 0) return;
    wait();                           // for the battle before
    studying_ = std::thread([this, moments = std::move(moments)] {
        try {
            const Dex& dex = sim_.dex();
            std::vector<LossLesson> lessons;
            for (const Finding& f : studyLoss(sim_, moments, search_, options_)) {
                const Moment& m = moments[f.moment];
                const Side& us = m.worlds[0].sides[0];
                LossLesson& l = lessons.emplace_back();
                for (const Mon& mon : us.mons) if (mon.species >= 0) l.team.push_back(dex.species(mon.species).base);
                std::sort(l.team.begin(), l.team.end());
                l.turn = m.turn;
                l.mine = activeName(dex, us);
                l.theirs = activeName(dex, m.worlds[0].sides[1]);
                l.played = nameOf(dex, us, m.played);
                l.better = nameOf(dex, us, f.better);
                l.before = m.winChance;
                l.truth = f.truth;
                l.cost = f.cost;
                l.facts = factsOf(dex, m.worlds[0], search_.weights);
            }
            appendLessons(path_, lessons);
        } catch (const std::exception& e) {
            std::fprintf(stderr, "could not study the lost battle: %s\n", e.what());
        }
    });
}
