#include "manager.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <sstream>
#include <thread>
#include <vector>

#include "exam.h"
#include "ladder_stats.h"
#include "login.h"
#include "process.h"
#include "settings.h"
#include "teams.h"
#include "version.h"
#include "versions.h"
#include "websocket.h"

namespace fs = std::filesystem;

namespace {

constexpr long long kDay = 24 * 60 * 60;
constexpr int kTrialGames = 400;                 // when the trial of the prediction is judged
constexpr int kWatchLooks[] = {100, 200, 300};   // games after a change at which the ladder is asked about it
constexpr int kMostBlocks = 10;                  // study times that one job may take
constexpr int kFixTries = 3;                     // which places of a losing team are tried

long long now() { return static_cast<long long>(std::time(nullptr)); }

std::string timeText(long long when, const char* shape, bool utc = false) {
    const std::time_t t = static_cast<std::time_t>(when);
    char text[40];
    std::strftime(text, sizeof text, shape, utc ? std::gmtime(&t) : std::localtime(&t));
    return text;
}
std::string dateFor(long long when) { return timeText(when, "%Y-%m-%dT%H:%M:%SZ", true); }   // as in games.jsonl

std::string print(const char* shape, auto... values) {
    char text[600];
    std::snprintf(text, sizeof text, shape, values...);
    return text;
}

std::string option(const RunOptions& o, const std::string& key, const std::string& fallback) {
    const auto it = o.find(key);
    return it == o.end() ? fallback : it->second;
}
double number(const RunOptions& o, const std::string& key, double fallback) {
    const auto it = o.find(key);
    return it == o.end() ? fallback : std::stod(it->second);
}

// Small facts that must survive a restart: lines of "key value".
class Notebook {
public:
    explicit Notebook(std::string path) : path_(std::move(path)) {
        std::ifstream in(path_);
        for (std::string line; std::getline(in, line);)
            if (const size_t space = line.find(' '); space != std::string::npos) facts_[line.substr(0, space)] = line.substr(space + 1);
    }
    std::string get(const std::string& key, const std::string& fallback = "") const { return option(facts_, key, fallback); }
    long long number(const std::string& key, long long fallback = 0) const {
        const auto it = facts_.find(key);
        return it == facts_.end() ? fallback : std::atoll(it->second.c_str());
    }
    void set(const std::string& key, const std::string& value) { facts_[key] = value; save(); }
    void set(const std::string& key, long long value) { set(key, std::to_string(value)); }
    void drop(const std::string& key) { if (facts_.erase(key)) save(); }

private:
    // A new file takes the old one's place in one step, so a crash never leaves half a file.
    void save() const {
        { std::ofstream out(path_ + ".new"); for (const auto& [key, value] : facts_) out << key << ' ' << value << '\n'; }
        fs::rename(path_ + ".new", path_);
    }
    std::string path_;
    std::map<std::string, std::string> facts_;
};

struct Folders {
    std::string format, home;
    explicit Folders(const RunOptions& o) : format(option(o, "format", "gen9ou")), home(option(o, "home", "run/" + format)) {}
    std::string in(const std::string& name) const { return home + "/" + name; }
};

// ---------------------------------------------------------------- the report

struct Record {
    int wins = 0, losses = 0, ties = 0;
    double expected = 0;
    void add(const LadderGame& g) { (g.result == 1 ? wins : g.result == 0 ? losses : ties)++; expected += g.expected; }
    int games() const { return wins + losses + ties; }
};

std::string speciesOf(const std::string& team) {
    std::string out;
    std::istringstream in(team);
    for (std::string mon; std::getline(in, mon, ']');) out += (out.empty() ? "" : ", ") + mon.substr(0, mon.find('|'));
    return out;
}

std::string gamesFolder(const RunOptions& o) {
    const std::string logs = option(o, "logs", "logs/ladder");
    return logs.rfind("logs", 0) == 0 ? "logs" : logs;
}

std::string makeReport(const RunOptions& o) {
    const Folders place(o);
    const Notebook notes(place.in("state.txt"));
    const auto games = loadLadderGames(gamesFolder(o), place.format, dateFor(now() - 30 * kDay));
    std::string out = "ou-bot's report, " + timeText(now(), "%A %Y-%m-%d %H:%M") + "\n\n";

    const std::string yesterday = dateFor(now() - kDay), lastWeek = dateFor(now() - 7 * kDay);
    Record day, week, month;
    for (const LadderGame& g : games) {
        month.add(g);
        if (g.date >= lastWeek) week.add(g);
        if (g.date >= yesterday) day.add(g);
    }
    out += "RATED GAMES\n";
    if (games.empty()) out += "  None in the last 30 days.\n";
    for (const auto& [name, r] : {std::pair{"Last 24 hours", day}, std::pair{"Last 7 days", week}, std::pair{"Last 30 days", month}})
        if (r.games()) out += print("  %-14s %d won, %d lost%s. The ratings predicted %.0f wins.\n", name, r.wins, r.losses, r.ties ? print(", %d tied", r.ties).c_str() : "", r.expected);
    if (!games.empty() && games.back().ratingAfter) out += print("  Rating now: %d\n", games.back().ratingAfter);

    out += "\nTEAMS (last 30 days, at least 10 games; one opponent counts for 15% at most)\n";
    bool any = false;
    for (const TeamRecord& t : judgeTeams(games)) {
        if (t.games < 10) continue;
        any = true;
        out += print("  %d won, %d lost, %.0f points %s than our other teams (give or take %.0f): ", t.wins, t.losses, std::abs(100 * t.behind), t.behind > 0 ? "worse" : "better", 200 * t.doubt)
             + speciesOf(t.team) + "\n";
        if (t.losing) out += "    It keeps losing, by more than bad luck explains. First suspect: " + t.sets[0].name + ". Practice games decide.\n";
    }
    if (!any) out += "  No team has 10 games yet.\n";

    out += "\nPOSSIBLE MISTAKES (choices after which our chance to win often fell; bad luck does that too)\n";
    int shown = 0;
    for (const Doubt& d : possibleMistakes(games)) {
        if (d.used < 10 || shown++ >= 6) continue;
        out += "  " + d.pokemon + ", " + d.action + print(": after %d of %d times, %d of those in games we lost\n", d.fell, d.used, d.fellInLosses);
    }
    if (!shown) out += "  Nothing stands out yet.\n";

    out += "\nWHAT IT DID (last 7 days)\n";
    std::ifstream journal(place.in("journal.txt"));
    std::vector<std::string> lines;
    const std::string from = timeText(now() - 7 * kDay, "%Y-%m-%d %H:%M");
    for (std::string line; std::getline(journal, line);) if (line >= from) lines.push_back(line);
    for (size_t i = lines.size() > 40 ? lines.size() - 40 : 0; i < lines.size(); i++) out += "  " + lines[i] + "\n";
    if (lines.empty()) out += "  Nothing yet.\n";

    out += "\nNOW\n  " + std::string(notes.get("phase", "play") == "play" ? "Playing rated games" : "Studying") + ".";
    if (const std::string job = notes.get("job"); !job.empty()) out += " Unfinished job: " + notes.get("job-title", job) + ".";
    out += "\n";
    if (const std::string reply = notes.get("reply", "trial"); reply == "trial") out += "  Trial: predicting opponents with machine learning, in half of the games, until " + std::to_string(kTrialGames) + " games.\n";
    else out += "  Predicting opponents with machine learning: " + reply + ", decided by the trial.\n";
    if (const std::string watched = notes.get("watch-what"); !watched.empty()) out += "  The ladder is checking the latest change: " + watched + ".\n";
    return out;
}

// ---------------------------------------------------------------- stopping

volatile std::sig_atomic_t stops = 0;
void onStop(int) { stops = stops + 1; }

struct StopNow {};         // the user wants to stop
struct TimeIsUp {};        // the study time is over; the job goes on next time
struct NoLogin { std::string words; };     // the very first login failed

// ---------------------------------------------------------------- the manager

class Manager {
public:
    explicit Manager(const RunOptions& o)
        : o_(o), place_(o), notes_((fs::create_directories(place_.home), place_.in("state.txt"))), versions_(".", place_.in("versions")),
          cores_(std::max(1, static_cast<int>(number(o, "cores", std::max(1u, std::thread::hardware_concurrency()) * 5 / 8)))),
          examPort_(static_cast<int>(number(o, "exam-port", 8123))), examGames_(static_cast<int>(number(o, "exam-games", 600))) {
        const double study = number(o, "study-hours", 6), day = number(o, "day-hours", 24);
        if (study < 0 || study >= day) throw std::runtime_error("--study-hours must be at least 0 and below 24");
        // Two blocks of each per day: a job of a few hours fits into one, and neither has to wait long.
        studySeconds_ = study * 3600 / 2;
        playSeconds_ = (day - study) * 3600 / 2;
        challenges_ = option(o, "challenges", "yes") != "no";
        needsPassword_ = option(o, "public", "no") == "yes" || o.count("login-host");
    }

    int run() {
        if (!holdLock(place_.in("manager.lock"))) throw std::runtime_error("\"oubot run\" is already running in another window");
        if (needsPassword_) password_ = askPassword(option(o_, "name", "playboiconnie"));
        for (const int sign : {SIGINT, SIGTERM}) std::signal(sign, onStop);
#ifndef _WIN32
        // Closing the window also ends it properly, unless it was started with "nohup" to survive that.
        if (std::signal(SIGHUP, onStop) == SIG_IGN) std::signal(SIGHUP, SIG_IGN);
#endif
        versions_.recover();
        noticeDownload();
        say("Started, version " + std::string(kVersion) + print(". It plays for %.2g hours, then studies for up to %.2g. Press Ctrl+C once to stop after the running games.", playSeconds_ / 3600, studySeconds_ / 3600));
        lastTick_ = std::chrono::steady_clock::now();
        try {
            while (true) {
                if (notes_.get("phase", "play") == "play") playBlock();
                studyBlock();
            }
        } catch (const NoLogin& e) {
            helper_.askToStop();
            throw std::runtime_error("the bot could not log in, so it stops here. This is what the game program said:\n" + e.words);
        } catch (const StopNow&) {
            std::printf("Stopping. It finishes the running games first, which can take a while. Ctrl+C again stops at once and may lose them.\n");
            std::fflush(stdout);
        }
        helper_.askToStop();
        server_.stopNow();
        online_.askToStop();
        while (online_.running() || helper_.running()) {
            if (stops > 1) { online_.stopNow(); helper_.stopNow(); }
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
        }
        writeReport();
        say("Stopped. The same command goes on from here.");
        return 0;
    }

private:
    // ---------------------------------------------------------------- telling

    void say(const std::string& text) {
        const std::string line = timeText(now(), "%Y-%m-%d %H:%M") + "  " + text;
        std::ofstream(place_.in("journal.txt"), std::ios::app) << line << "\n";
        std::printf("%s\n", line.c_str());
        std::fflush(stdout);
    }

    void writeReport() {
        try {
            const std::string text = makeReport(o_);
            fs::create_directories(place_.in("reports"));
            std::ofstream(place_.in("reports/" + timeText(now(), "%Y-%m-%d") + ".txt")) << text;
            std::ofstream("report.txt") << text;
        } catch (const std::exception& e) { say(std::string("Could not write the report: ") + e.what()); }
    }

    // ---------------------------------------------------------------- the program that is logged in to Showdown

    enum class Online { Nothing, Playing, Accepting };

    std::vector<std::string> onlineCommand() const {
        std::vector<std::string> out{"build/oubot", mode_ == Online::Playing ? "ladder" : "accept", "--refresh", "no"};
        // These are ours. The rest belongs to the ladder.
        static const std::vector<std::string> ours{"home", "study-hours", "day-hours", "cores", "exam-port", "exam-games", "refresh", "games", "jobs"};
        static const std::vector<std::string> forAccepting{"format", "public", "name", "host", "port", "login-host", "login-port", "logs", "memory", "team", "click-delay", "long-pause", "status"};
        for (const auto& [key, value] : o_) {
            const auto& list = mode_ == Online::Playing ? ours : forAccepting;
            const bool listed = std::find(list.begin(), list.end(), key) != list.end();
            if (listed == (mode_ == Online::Playing)) continue;
            out.insert(out.end(), {"--" + key, value});
        }
        auto add = [&](const std::string& key, const std::string& value) { if (!o_.count(key)) out.insert(out.end(), {"--" + key, value}); };
        if (mode_ == Online::Playing) {
            out.insert(out.end(), {"--games", "0"});
            add("challenges", "yes");
            const std::string reply = notes_.get("reply", "trial");
            if (!o_.count("reply") && reply == "trial") add("reply-trial", "50");
            if (!o_.count("reply-trial") && reply == "on") add("reply", std::to_string(kReplyTrialPercent));
        } else {
            // Next to the studying there is less to think with.
            out.insert(out.end(), {"--parallel", "1", "--threads", "2", "--ms", "3000"});
            add("logs", "logs/ladder");
        }
        return out;
    }

    // Starts the online program when it should run and doesn't. After a crash it waits longer every time.
    void keepOnline() {
        if (online_.running()) {
            wasOnline_ = true;
            if (online_.seconds() > 600) crashes_ = 0;
            return;
        }
        if (wasOnline_) {
            wasOnline_ = false;
            static constexpr int kWaits[] = {10, 30, 60, 300, 900};
            const int wait = kWaits[std::min(crashes_++, 4)];
            nextStart_ = now() + wait;
            // A wrong password will not get better, and trying it again and again looks like an attack.
            if (!everOnline_ && !loggedIn()) throw NoLogin{tail(place_.in("online.txt"))};
            say(print("The game program stopped by itself (code %d). It starts again in %d seconds. Its last words are in ", online_.exitCode(), wait) + place_.in("online-crash.txt") + ".");
            fs::copy_file(place_.in("online.txt"), place_.in("online-crash.txt"), fs::copy_options::overwrite_existing);
        }
        if (mode_ == Online::Nothing || now() < nextStart_) return;
        ProgramPlan plan;
        plan.command = onlineCommand();
        plan.output = place_.in("online.txt");
        plan.lock = place_.in("online.lock");
        if (needsPassword_) plan.environment["SHOWDOWN_PASSWORD"] = password_;
        fs::remove(plan.output);
        if (online_.start(plan)) return;
        // Our own earlier run crashed, and its games are not over yet. Two logins would throw each other out.
        nextStart_ = now() + 5;
        if (!saidWaiting_) say("The game program of an earlier run is still finishing its games. Waiting for it.");
        saidWaiting_ = true;
    }
    bool loggedIn() const {
        std::ifstream in(place_.in("online.txt"));
        for (std::string line; std::getline(in, line);) if (line.find("logged in as") != std::string::npos) return true;
        return false;
    }

    // Lets the running games end first, because an account can't be logged in twice.
    void goOnline(Online mode) {
        if (mode == mode_) return;
        mode_ = Online::Nothing;
        const double block = block_;                  // waiting for the last games doesn't use up the next block
        if (online_.running()) {
            everOnline_ = everOnline_ || loggedIn();
            online_.askToStop();
            while (online_.running()) {
                if (stops) throw StopNow();       // run() waits for the games
                pass();
            }
        }
        block_ = block;
        wasOnline_ = false;
        crashes_ = 0;
        nextStart_ = 0;
        mode_ = mode;
    }

    static std::string tail(const std::string& path, size_t most = 12) {
        std::ifstream in(path);
        std::vector<std::string> lines;
        for (std::string line; std::getline(in, line);) lines.push_back(line);
        std::string out;
        for (size_t i = lines.size() > most ? lines.size() - most : 0; i < lines.size(); i++) out += lines[i] + "\n";
        return out;
    }

    // ---------------------------------------------------------------- time

    // One moment passes. Adds it to the running block; a sleeping laptop doesn't count.
    void pass() {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        const auto time = std::chrono::steady_clock::now();
        const double gone = std::chrono::duration<double>(time - lastTick_).count();
        lastTick_ = time;
        block_ += std::min(gone, 5.0);
        if (block_ - savedBlock_ > 30 || block_ < savedBlock_) { savedBlock_ = block_; notes_.set("block", static_cast<long long>(block_)); }
    }

    // Everything that waits calls this, so the games go on whatever else happens.
    void rest() {
        pass();
        keepOnline();
        if (stops) throw StopNow();
        if (studying_ && block_ >= studySeconds_) throw TimeIsUp();
    }

    void beginBlock(const std::string& phase) {
        if (notes_.get("phase") != phase) { notes_.set("phase", phase); notes_.set("block", 0LL); }
        block_ = savedBlock_ = static_cast<double>(notes_.number("block"));
    }

    void playBlock() {
        beginBlock("play");
        while (block_ < playSeconds_) {
            // The game program reads the settings when it starts, so after a change it has to start again.
            if (reload_) goOnline(Online::Nothing);
            reload_ = false;
            goOnline(Online::Playing);
            rest();
            if (now() - lastLook_ > 3600) { lastLook_ = now(); askLadder(); }
        }
        everOnline_ = everOnline_ || loggedIn();
        notes_.set("phase", std::string("study"));
        notes_.set("block", 0LL);
    }

    void studyBlock() {
        beginBlock("study");
        askLadder();
        writeReport();
        if (studySeconds_ <= 0) {
            // --study-hours 0
        } else if (nextJob().empty()) {
            std::printf("%s  Nothing to study right now, so it goes on playing.\n", timeText(now(), "%Y-%m-%d %H:%M").c_str());
            std::fflush(stdout);
        } else {
            goOnline(challenges_ ? Online::Accepting : Online::Nothing);
            studying_ = true;
            try {
                for (std::string job; !(job = nextJob()).empty();) { study(job); writeReport(); rest(); }
            } catch (const TimeIsUp&) {
                tooLong();
                say("Study time is over" + (notes_.get("job").empty() ? std::string(".") : ". Next time it goes on with: " + notes_.get("job-title") + "."));
            }
            studying_ = false;
            stopServer();
        }
        notes_.set("phase", std::string("play"));
        notes_.set("block", 0LL);
    }

    // ---------------------------------------------------------------- choosing a job

    bool due(const std::string& job, double days) const {
        return now() >= notes_.number("hold-" + job) && now() - notes_.number("done-" + job) >= days * kDay;
    }
    bool wanted(const std::string& job) const {       // --jobs refresh,grow: only these
        return !o_.count("jobs") || ("," + option(o_, "jobs", "") + ",").find("," + job + ",") != std::string::npos;
    }

    std::string nextJob() {
        if (const std::string job = notes_.get("job"); !job.empty() && fs::exists(place_.in("workshop"))) return job;
        const bool server = fs::exists("build/showdown/pokemon-showdown") && fs::exists("build/showdown/dist");
        // The refresh also brings the server that every exam needs.
        if (wanted("refresh") && (due("refresh", 7) || (!server && now() >= notes_.number("hold-refresh")))) return "refresh";
        if (!server) return "";
        if (wanted("own") && notes_.number("download") && now() >= notes_.number("hold-own")) return "own";
        if (wanted("fix") && now() >= notes_.number("hold-fix") && knowsFix() && !losingTeam().first.empty()) return "fix";
        if (wanted("masters") && now() >= notes_.number("hold-masters") && notes_.number("done-masters") < notes_.number("new-teams")) return "masters";
        if (wanted("learn") && due("learn", 7)) return "learn";
        if (wanted("grow") && due("grow", 7)) return "grow";
        if (wanted("strongest") && due("strongest", 7) && fs::exists("scripts/find_strongest.sh") && teamsIn("data/masters/" + place_.format + "/teams")) return "strongest";
        if (wanted("train") && due("train", 3)) return "train";
        return "";
    }

    void study(const std::string& job) {
        static const std::map<std::string, std::string> titles{
            {"refresh", "new battles, usage and teams"}, {"own", "comparing what it learned itself with the new download"}, {"fix", "a better version of a losing team"},
            {"masters", "practice for the master teams"}, {"learn", "learning from battles between people"}, {"grow", "looking for better teams of its own"}, {"strongest", "a stronger team against what the ladder plays"}, {"train", "training against itself"}};
        const bool resumed = notes_.get("job") == job && fs::exists(place_.in("workshop"));
        if (!resumed) {
            versions_.makeWorkshop(place_.in("workshop"));
            notes_.set("job", job);
            notes_.set("job-title", titles.at(job));
            notes_.set("job-blocks", 0LL);
        }
        constexpr double kSpace = 2e9;                // bytes; downloads and copies need some
        say((resumed ? "Goes on with: " : "Studies: ") + titles.at(job) + ".");
        try {
            if (static_cast<double>(fs::space(".").available) < kSpace) throw std::runtime_error("the disk is almost full, less than 2 GB are free.");
            if (job == "refresh") refresh();
            else if (job == "own") compareOwn();
            else if (job == "fix") fixTeam();
            else if (job == "masters") masters();
            else if (job == "learn") learn();
            else if (job == "grow") grow();
            else if (job == "strongest") strongest();
            else train();
            notes_.set("done-" + job, now());
            notes_.drop("failed-" + job);
        } catch (const std::exception& e) {
            // Something is broken: try again tomorrow, and after three failures next week.
            const long long failed = notes_.number("failed-" + job) + 1;
            notes_.set("failed-" + job, failed);
            notes_.set("hold-" + job, now() + (failed < 3 ? kDay : 7 * kDay));
            say("That didn't work: " + std::string(e.what()) + (failed < 3 ? " It tries again tomorrow." : " It failed three times, so it waits a week."));
        }
        notes_.drop("job");
        notes_.drop("job-title");
        fs::remove_all(place_.in("workshop"));
    }

    // On a slow computer a job may never come to an end, and must not keep the others waiting forever.
    void tooLong() {
        const std::string job = notes_.get("job");
        if (job.empty()) return;
        const long long blocks = notes_.number("job-blocks") + 1;
        notes_.set("job-blocks", blocks);
        if (blocks < kMostBlocks) return;
        say(print("After %lld study times it is still not done, so something else gets a turn: ", blocks) + notes_.get("job-title") + ". More hours with --study-hours can help.");
        notes_.set("hold-" + job, now() + 7 * kDay);
        notes_.drop("job");
        notes_.drop("job-title");
        fs::remove_all(place_.in("workshop"));
    }

    // ---------------------------------------------------------------- the parts of a job

    // Runs something only once per job, also when the job continues on another day.
    void once(const std::string& name, const std::function<void()>& part) {
        const std::string mark = place_.in("workshop/done-" + name);
        if (fs::exists(mark)) return;
        part();
        std::ofstream(mark) << "";
    }

    // One of the bot's commands, in the workshop. Returns its exit code.
    int command(const std::vector<std::string>& words) {
        ProgramPlan plan;
        plan.command = words;
        plan.folder = place_.in("workshop");
        plan.output = place_.in("study.txt");
        plan.lock = place_.in("study.lock");
        plan.gentle = true;
        fs::remove(plan.output);
        while (!helper_.start(plan)) rest();          // one from before a crash is still saving its work
        try {
            while (helper_.running()) rest();
        } catch (...) {
            // Like Ctrl+C: the commands save what they have. Then they get some time to do that.
            helper_.askToStop();
            const long long until = now() + 600;
            while (helper_.running() && now() < until && stops < 2) { pass(); keepOnline(); }
            helper_.stopNow();
            throw;
        }
        return helper_.exitCode();
    }
    void mustWork(const std::vector<std::string>& words) {
        if (const int code = command(words)) throw std::runtime_error(words[0] + " " + words[1] + " ended with code " + std::to_string(code) + ". Its last words: " + tail(place_.in("study.txt"), 3));
    }
    std::vector<std::string> bot(const std::string& name, const std::vector<std::string>& more = {}) const {
        std::vector<std::string> out{"build/oubot", name, "--format", place_.format};
        out.insert(out.end(), more.begin(), more.end());
        return out;
    }

    void startServer() {
        if (server_.running()) return;
        ProgramPlan plan;
        plan.command = {"node", "pokemon-showdown", "start", "--no-security", std::to_string(examPort_)};
        plan.folder = "build/showdown";
        plan.output = fs::absolute(place_.in("server.txt")).string();
        plan.gentle = true;
        fs::remove(plan.output);
        server_.start(plan);
        for (int i = 0; i < 600; i++) {
            rest();
            if (!server_.running()) break;
            try { WebSocket test("localhost", examPort_, "/showdown/websocket"); return; } catch (const std::exception&) {}
        }
        throw std::runtime_error("the test server did not start: " + tail(place_.in("server.txt"), 3));
    }
    void stopServer() { server_.stopNow(); }

    using Words = std::vector<std::string>;

    // The workshop against the live folder. The score is kept, so an exam can take several days.
    MatchScore exam(const std::string& name, ExamKind kind, const Words& options, const Words& currentOptions, int most, ExamResult& result) {
        const std::string file = place_.in("workshop/exam-" + name);
        MatchScore score;
        std::ifstream(file) >> score.wins >> score.losses >> score.ties;
        const int least = std::min(most, std::max(20, most / 3));
        int empty = 0;
        while ((result = judgeExam(score, kind, least, most)) == ExamResult::GoOn) {
            startServer();
            MatchPlan plan;
            plan.changed = place_.in("workshop");
            plan.current = ".";
            plan.changedOptions = options;
            plan.currentOptions = currentOptions;
            plan.format = place_.format;
            plan.logs = place_.in("exam");
            plan.port = examPort_;
            plan.pairs = std::max(1, cores_ / 2);
            const int before = score.games();
            const auto save = [&] { std::ofstream(file) << score.wins << ' ' << score.losses << ' ' << score.ties << '\n'; };
            try { playRound(plan, score, [this] { rest(); }); } catch (...) { save(); throw; }
            save();
            empty = score.games() == before ? empty + 1 : 0;
            if (empty == 3) {
                std::string words;
                for (const auto& entry : fs::directory_iterator(place_.in("exam")))
                    if (const std::string last = tail(entry.path().string(), 1); last.rfind("error", 0) == 0) words = last;
                throw std::runtime_error("no exam game came to an end. " + words);
            }
        }
        return score;
    }

    // The same teams for both sides, so that only the change makes a difference.
    Words sameTeams() {
        const std::string teams = place_.in("workshop/exam-teams");
        if (place_.format != "gen9ou") return {};
        once("exam-teams", [&] {
            fs::remove_all(teams);
            fs::copy("teams/smogon", teams);
            mustWork({"node", "scripts/drop_banned.js", "build/showdown", place_.format, "exam-teams"});
        });
        int left = 0;
        for (const auto& entry : fs::directory_iterator(teams)) left += entry.path().extension() == ".txt";
        return left >= 3 ? Words{"--team", fs::absolute(teams).string()} : Words{};
    }

    void put(const std::string& what, bool watch = true) {
        const int version = versions_.promote(place_.in("workshop"), what);
        say("Kept as version " + std::to_string(version) + ": " + what + ".");
        if (!watch) return;
        notes_.set("watch-what", what);
        notes_.set("watch-version", version);
        notes_.set("watch-from", dateFor(now()));
        notes_.set("watch-looked", 0LL);
        // How strong the bot was before: the mean of its last 50 ratings.
        const auto games = loadLadderGames(gamesFolder(o_), place_.format, dateFor(now() - 14 * kDay));
        const size_t first = games.size() > 50 ? games.size() - 50 : 0;
        double sum = 0;
        for (size_t i = first; i < games.size(); i++) sum += games[i].rating;
        notes_.set("watch-rating", games.size() < 20 ? 0LL : std::llround(sum / static_cast<double>(games.size() - first)));
    }

    // The usual end of a job: an exam if anything important changed, and then in or out.
    bool decide(const std::string& what, ExamKind kind, const Words& options, int most) {
        const auto changed = versions_.changes(place_.in("workshop"));
        if (Versions::important(changed).empty()) {
            if (!changed.empty()) versions_.takeNotes(place_.in("workshop"));
            say("Nothing better turned up: " + what + ".");
            return false;
        }
        ExamResult result;
        const MatchScore score = exam("main", kind, options, options, most, result);
        const std::string numbers = print("%d won, %d lost in the exam", score.wins, score.losses);
        if (result == ExamResult::Keep) { put(what + " (" + numbers + ")"); return true; }
        say("Not kept: " + what + ". The changed bot was not " + (kind == ExamKind::FreshFacts ? "good enough" : "clearly better") + " (" + numbers + ").");
        return false;
    }

    // ---------------------------------------------------------------- the jobs

    static int teamsIn(const std::string& folder) {
        int n = 0;
        if (fs::is_directory(folder)) for (const auto& entry : fs::directory_iterator(folder)) n += entry.path().extension() == ".txt";
        return n;
    }

    void refresh() {
        stopServer();                                 // the script may replace it
        once("data", [&] {
            const int code = command({"bash", "scripts/weekly.sh", place_.format, "--data-only"});
            if (!fs::exists("build/showdown/dist/sim")) throw std::runtime_error("the download is incomplete: " + tail(place_.in("study.txt"), 3));
            if (code) say("Part of the data could not be downloaded. The rest is used, and next week it tries again.");
        });
        const std::string masters = "data/masters/" + place_.format + "/teams", pool = "teams/pool/" + place_.format, shop = place_.in("workshop/");
        const bool banned = teamsIn(shop + masters) < teamsIn(masters) || teamsIn(shop + pool) < teamsIn(pool);
        bool kept = banned;
        // No exam, and the ladder can't take this back either: Showdown refuses those teams anyway.
        if (banned) put("new data. Some of its teams are not allowed any more and left", false);
        else kept = decide("new battles, usage and teams", ExamKind::FreshFacts, sameTeams(), examGames_ / 2);
        if (kept) notes_.set("new-teams", now());
    }

    void learn() {
        once("learn", [&] { mustWork(bot("learn", {"--threads", std::to_string(cores_)})); });
        decide("what people do, learned from new battles", ExamKind::FreshFacts, sameTeams(), examGames_ / 2);
    }

    void train() {
        once("train", [&] { startServer(); mustWork(bot("train", {"--rounds", "1", "--port", std::to_string(examPort_), "--cores", std::to_string(cores_)})); });
        decide("new numbers for judging positions, from training against itself", ExamKind::Change, sameTeams(), examGames_);
    }

    void masters() {
        once("masters", [&] { mustWork(bot("masters", {"--cores", std::to_string(cores_)})); });
        decide("master teams and their practice", ExamKind::Change, {}, examGames_);
    }

    void grow() {
        const std::string pool = "teams/pool/" + place_.format;
        once("grow", [&] { mustWork(bot("grow", {"--rounds", "4", "--cores", std::to_string(cores_)})); });
        once("legal", [&] { mustWork({"node", "scripts/drop_banned.js", "build/showdown", place_.format, pool}); });
        if (decide("new teams of its own", ExamKind::Change, {"--team", pool}, examGames_)) notes_.set("new-teams", now());
    }

    // Searches for a team that beats the ladder's teams more often than our masters do. The script plays
    // the proof itself, against teams that nobody practiced against.
    void strongest() {
        const std::string found = "teams/strongest/" + place_.format, shop = place_.in("workshop/"), result = shop + "strongest.txt";
        once("legal", [&] { if (teamsIn(shop + found)) mustWork({"node", "scripts/drop_banned.js", "build/showdown", place_.format, found}); });
        once("search", [&] {
            mustWork({"bash", "scripts/find_strongest.sh", place_.format, "200", std::to_string(cores_)});
            fs::copy_file(shop + "build/strongest-result.txt", result, fs::copy_options::overwrite_existing);
        });
        std::string verdict;
        int wins = 0, games = 0, mastersWins = 0, mastersGames = 0;
        if (!(std::ifstream(result) >> verdict >> wins >> games >> mastersWins >> mastersGames)) throw std::runtime_error("the search for a stronger team left no result.");
        const std::string numbers = games && mastersGames ? print(" It won %.0f%% of %d games, the master teams %.0f%%.", 100.0 * wins / games, games, 100.0 * mastersWins / mastersGames) : "";
        // The next search starts from this team too, whether it becomes a master or not.
        once("notes", [&] {
            versions_.takeNotes(place_.in("workshop"));
            say(verdict == "kept" ? "Found a team that is stronger than the master teams." + numbers + " Now it applies for a place among them."
                                  : "No team was clearly stronger than the master teams this time." + numbers);
        });
        if (verdict != "kept") return;
        once("masters", [&] { mustWork(bot("masters", {"--from", found, "--cores", std::to_string(cores_)})); });
        // One new team among several changes the bot's results too little for a clear lead. It has proved
        // itself already, so this exam only has to show that it does no harm.
        decide("a stronger team among the master teams", ExamKind::FreshFacts, {}, examGames_);
    }

    // A download was unzipped over our files. What we had learned ourselves may be better, or not.
    void noticeDownload() {
        const std::string before = notes_.get("code");
        if (before == kVersion) return;
        notes_.set("code", std::string(kVersion));
        if (before.empty()) return;
        say("New version of the bot: " + std::string(kVersion) + ", before " + before + ".");
        notes_.set("download", now());
        notes_.drop("job");                           // it worked on the old files
        notes_.drop("watch-what");
    }
    void compareOwn() {
        once("own", [&] { versions_.restoreOwn(place_.in("workshop")); });
        decide("what it had learned itself, instead of what came with the download", ExamKind::Majority, {}, examGames_);
        notes_.drop("download");
    }

    // ---------------------------------------------------------------- a losing team

    // Can the bot's program do "grow --fix"? It ignores options it doesn't know, and would then grow the
    // pool without end. So we ask the program itself, because the source code can be newer than it.
    bool knowsFix() {
        if (!knowsFix_) {
            ProgramPlan plan;
            plan.command = {"build/oubot"};
            plan.output = place_.in("help.txt");
            fs::remove(plan.output);
            Program help;
            help.start(plan);
            while (help.running() && help.seconds() < 10) rest();
            help.stopNow();
            knowsFix_ = tail(plan.output, 1000).find("  --fix ") != std::string::npos;
        }
        return *knowsFix_;
    }

    static uint64_t codeOf(const std::string& text) {
        uint64_t code = 1469598103934665603u;
        for (const unsigned char c : text) code = (code ^ c) * 1099511628211u;
        return code;
    }

    // The file and the record of a team that keeps losing and that we didn't try to fix lately.
    std::pair<std::string, TeamRecord> losingTeam() {
        const auto records = judgeTeams(loadLadderGames(gamesFolder(o_), place_.format, dateFor(now() - 30 * kDay)));
        for (const TeamRecord& record : records) {
            if (!record.losing || now() - notes_.number("fixed-" + std::to_string(codeOf(record.team))) < 14 * kDay) continue;
            const Dex dex("data/" + std::string(rules::find_rules(place_.format)->mod), *rules::find_rules(place_.format));
            for (const std::string& folder : {"data/masters/" + place_.format + "/teams", "teams/pool/" + place_.format}) {
                if (!fs::is_directory(folder)) continue;
                for (const auto& entry : fs::directory_iterator(folder))
                    if (entry.path().extension() == ".txt" && packTeam(dex, loadTeam(entry.path().string())) == record.team) return {folder + "/" + entry.path().filename().string(), record};
            }
        }
        return {"", {}};
    }

    // Did the best idea win more practice games than the old team? A line: "fix_1.txt set 158 154 200",
    // with the wins of the idea and of the old team.
    static bool promising(const std::string& list) {
        std::ifstream in(list);
        for (std::string line; std::getline(in, line);) {
            std::string file, kind;
            int wins = 0, old = 0;
            if (!line.empty() && line[0] != '#' && std::istringstream(line) >> file >> kind >> wins >> old) return wins > old;
        }
        return false;
    }

    void fixTeam() {
        // What it works on stays the same, even if the ladder says something else meanwhile.
        const std::string plan = place_.in("workshop/fix-plan");
        once("plan", [&] {
            const auto [file, record] = losingTeam();
            if (file.empty()) return;
            std::ofstream out(plan);
            out << file << "\n" << codeOf(record.team) << "\n";
            for (int i = 0; i < kFixTries && i < static_cast<int>(record.sets.size()); i++) out << record.sets[i].name << "\n";
            say(fs::path(file).stem().string() + print(" keeps losing on the ladder (%d won, %d lost). It looks for a better set for ", record.wins, record.losses) + record.sets[0].name + " first.");
        });
        std::vector<std::string> lines;
        std::ifstream in(plan);
        for (std::string line; std::getline(in, line);) lines.push_back(line);
        if (lines.size() < 3) return;
        const std::string team = lines[0], shop = place_.in("workshop/"), name = fs::path(team).stem().string();
        const bool master = team.rfind("data/masters", 0) == 0;
        const std::string practice = "data/masters/" + place_.format + "/practice";
        Words options{"--team", team};
        if (master) options.insert(options.end(), {"--mastery", practice});
        for (size_t i = 2; i < lines.size(); i++) {
            const std::string slot = lines[i], folder = "fix-" + std::to_string(i - 1), candidate = folder + "/fix_1.txt";   // the best one
            once("grow-" + folder, [&] { mustWork(bot("grow", {"--fix", team, "--slot", toId(slot), "--save", folder, "--cores", std::to_string(cores_)})); });
            if (!promising(shop + folder + "/fixes.txt") || fs::exists(shop + "done-failed-" + folder)) continue;
            once("take-" + folder, [&] { fs::copy_file(shop + candidate, shop + team, fs::copy_options::overwrite_existing); });
            ExamResult result;
            MatchScore score = exam(folder, ExamKind::Change, options, options, examGames_, result);
            if (result == ExamResult::Keep) {
                // The best of several tries was partly lucky, so it plays again in new games, now with practice.
                if (master) once("practice-" + folder, [&] { mustWork(bot("master", {"--team", team, "--save", practice, "--study", "0", "--cores", std::to_string(cores_)})); });
                score = exam(folder + "-again", ExamKind::Change, options, options, examGames_, result);
            }
            if (result == ExamResult::Keep) {
                put("a new version of " + name + " with another choice for " + slot + print(" (%d won, %d lost against the old one)", score.wins, score.losses));
                notes_.set("fixed-" + lines[1], now());
                return;
            }
            say("Not kept: another choice for " + slot + " on " + name + print(" (%d won, %d lost).", score.wins, score.losses));
            fs::copy_file(team, shop + team, fs::copy_options::overwrite_existing);
            if (master && fs::exists(practice + "/" + name + ".txt")) fs::copy_file(practice + "/" + name + ".txt", shop + practice + "/" + name + ".txt", fs::copy_options::overwrite_existing);
            std::ofstream(shop + "done-failed-" + folder) << "";
        }
        notes_.set("fixed-" + lines[1], now());
        say("No better version of " + name + " found. It stays as it is and is looked at again in two weeks.");
    }

    // ---------------------------------------------------------------- what the ladder says

    void askLadder() {
        judgeWatch();
        judgeTrial();
    }

    // Did the rating fall clearly since the latest change? Then it goes back. This only catches big
    // mistakes: a few hundred games can't show a small one.
    void judgeWatch() {
        const std::string what = notes_.get("watch-what");
        const double before = static_cast<double>(notes_.number("watch-rating"));
        if (what.empty() || before <= 0) return;
        const auto games = loadLadderGames(gamesFolder(o_), place_.format, notes_.get("watch-from"));
        const int looked = static_cast<int>(notes_.number("watch-looked")), n = static_cast<int>(games.size());
        int look = 0;
        for (const int at : kWatchLooks) if (n >= at) look = at;
        if (look <= looked) return;
        notes_.set("watch-looked", look);
        const auto weights = opponentWeights(games);
        double surprise = 0, luck = 0, slope = 0;
        for (size_t i = 0; i < games.size(); i++) {
            const double expected = 1 / (1 + std::pow(10, (games[i].opponentRating - before) / 400));
            surprise += weights[i] * (games[i].result - expected);
            luck += weights[i] * weights[i] * expected * (1 - expected);
            slope += weights[i] * expected * (1 - expected) * std::log(10) / 400;
        }
        // We don't know the strength from before exactly either: about 30 rating points of doubt.
        const double lead = surprise / std::sqrt(luck + std::pow(30 * slope, 2));
        if (lead < -2.5) {
            if (versions_.latest() == notes_.number("watch-version")) say("The ladder says that the latest change made the bot weaker, so it goes back. Taken back: " + versions_.undo() + ".");
            reload_ = true;
            notes_.drop("job");                       // an unfinished job started from what just left
            notes_.drop("watch-what");
        } else if (look == kWatchLooks[2]) {
            say(print("The ladder checked the latest change for %d games and saw no harm: ", n) + what + ".");
            notes_.drop("watch-what");
        }
    }

    void judgeTrial() {
        if (notes_.get("reply", "trial") != "trial" || o_.count("reply") || o_.count("reply-trial")) return;
        const auto games = loadLadderGames(gamesFolder(o_), place_.format, notes_.get("trial-from"));
        struct Half { int n = 0; double surprise = 0, luck = 0; } with, without;
        for (const LadderGame& g : games) {
            if (!g.replyTrial) continue;
            Half& half = g.reply ? with : without;
            half.n++;
            half.surprise += g.result - g.expected;
            half.luck += g.expected * (1 - g.expected);
        }
        if (with.n + without.n < kTrialGames || !with.n || !without.n) return;
        const double difference = with.surprise / with.n - without.surprise / without.n;
        const double doubt = std::sqrt(with.luck / with.n / with.n + without.luck / without.n / without.n);
        const bool helps = difference > 2 * doubt;
        notes_.set("reply", std::string(helps ? "on" : "off"));
        reload_ = true;
        say(print("The trial of predicting opponents is over after %d games: %.1f points %s with it, give or take %.1f. ", with.n + without.n, std::abs(100 * difference), difference < 0 ? "worse" : "better", 200 * doubt)
            + (helps ? "It is always on from now on." : "That is no clear gain, so it is off."));
    }

    const RunOptions o_;
    const Folders place_;
    Notebook notes_;
    Versions versions_;
    int cores_, examPort_, examGames_;
    double studySeconds_ = 0, playSeconds_ = 0;
    bool challenges_ = true, needsPassword_ = false, studying_ = false;
    std::string password_;                             // only in memory, and given to the game program

    Program online_, helper_, server_;
    Online mode_ = Online::Nothing;
    bool wasOnline_ = false, everOnline_ = false, saidWaiting_ = false, reload_ = false;
    int crashes_ = 0;
    long long nextStart_ = 0, lastLook_ = 0;
    std::chrono::steady_clock::time_point lastTick_;
    double block_ = 0, savedBlock_ = 0;               // seconds of the running block
    std::optional<bool> knowsFix_;
};

} // namespace

int runManager(const RunOptions& options) { return Manager(options).run(); }

int printReport(const RunOptions& options) {
    std::printf("%s", makeReport(options).c_str());
    return 0;
}

int undoChange(const RunOptions& options) {
    const Folders place(options);
    if (!fs::exists(place.home)) throw std::runtime_error("there is nothing to undo: \"oubot run\" has not run here yet");
    if (!holdLock(place.in("manager.lock"))) throw std::runtime_error("stop \"oubot run\" first, with Ctrl+C in its window");
    Versions versions(".", place.in("versions"));
    versions.recover();
    const std::string what = versions.undo();
    if (what.empty()) { std::printf("There is no change left to undo.\n"); return 1; }
    Notebook notes(place.in("state.txt"));
    for (const char* key : {"watch-what", "job", "job-title"}) notes.drop(key);
    std::ofstream(place.in("journal.txt"), std::ios::app) << timeText(now(), "%Y-%m-%d %H:%M") << "  You took back: " << what << ".\n";
    std::printf("Taken back: %s\n", what.c_str());
    return 0;
}
