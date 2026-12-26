#include "exam.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>

#include "json.h"
#include "process.h"

namespace fs = std::filesystem;

double MatchScore::lead() const { return games() ? (rate() - 0.5) / std::sqrt(0.25 / games()) : 0; }

ExamResult judgeExam(const MatchScore& score, ExamKind kind, int least, int most) {
    // Looking many times gives luck many chances, so stopping early needs a much clearer lead.
    constexpr double kClear = 2, kVeryClear = 3.3;
    const int n = score.games();
    const double lead = score.lead();
    if (n < std::min(least, most)) return ExamResult::GoOn;
    const bool last = n >= most;
    if (kind == ExamKind::Change) {
        if (lead > (last ? kClear : kVeryClear)) return ExamResult::Keep;
        return last || lead < 0 ? ExamResult::Reject : ExamResult::GoOn;
    }
    if (kind == ExamKind::FreshFacts) {
        if (lead < -(last ? kClear : kVeryClear)) return ExamResult::Reject;
        return last || lead >= 0 ? ExamResult::Keep : ExamResult::GoOn;
    }
    if (std::abs(lead) > kVeryClear || last) return lead > 0 ? ExamResult::Keep : ExamResult::Reject;
    return ExamResult::GoOn;
}

static bool contains(const std::string& path, const std::string& text) {
    std::ifstream in(path);
    for (std::string line; std::getline(in, line);) if (line.find(text) != std::string::npos) return true;
    return false;
}

// Our results in one folder of saved games.
static void count(const std::string& folder, MatchScore& score) {
    std::ifstream in(folder + "/games.jsonl");
    for (std::string line; std::getline(in, line);) {
        if (line.empty() || line.back() != '}') continue;
        const double result = Json::parse(line)["result"].asNumber(0.5);
        (result == 1 ? score.wins : result == 0 ? score.losses : score.ties)++;
    }
}

void playRound(const MatchPlan& plan, MatchScore& score, const std::function<void()>& rest) {
    using Clock = std::chrono::steady_clock;
    fs::remove_all(plan.logs);
    fs::create_directories(plan.logs);
    const std::string logs = fs::absolute(plan.logs).string();
    // Nobody may have these names yet, also not from the round before.
    std::string tag;
    for (long long n = std::chrono::system_clock::now().time_since_epoch() / std::chrono::milliseconds(100) % 60466176; n > 0; n /= 36) tag += "0123456789abcdefghijklmnopqrstuvwxyz"[n % 36];

    struct Pair {
        Program host, guest;
        ProgramPlan guestPlan;
        std::string hostOutput, changedLogs;
        bool invited = false, over = false;
        Clock::time_point aloneSince = Clock::now();
    };
    std::vector<std::unique_ptr<Pair>> pairs;
    for (int i = 0; i < plan.pairs; i++) {
        auto pair = std::make_unique<Pair>();
        const std::string number = std::to_string(i);
        // Every other pair swaps seats, because one seat may have a small advantage. With a single pair, every other round.
        const bool changedHosts = plan.pairs > 1 ? i % 2 == 0 : score.games() / std::max(1, plan.games) % 2 == 0;
        auto planFor = [&](bool changed, bool host) {
            const std::string us = (changed ? "New" : "Now") + number + tag, them = (changed ? "Now" : "New") + number + tag;
            ProgramPlan p;
            p.folder = changed ? plan.changed : plan.current;
            p.output = logs + "/" + us + ".txt";
            p.gentle = true;
            p.command = {"build/oubot", host ? "accept" : "challenge", "--name", us, "--user", them, "--format", plan.format, "--port", std::to_string(plan.port),
                         "--games", std::to_string(plan.games), "--ms", std::to_string(plan.milliseconds), "--threads", "1", "--memory", "off", "--known-teams", "off",
                         "--logs", logs + "/" + us};
            for (const std::string& word : changed ? plan.changedOptions : plan.currentOptions) p.command.push_back(word);
            if (changed) pair->changedLogs = logs + "/" + us;
            if (host) pair->hostOutput = p.output;
            return p;
        };
        pair->host.start(planFor(changedHosts, true));
        pair->guestPlan = planFor(!changedHosts, false);
        pairs.push_back(std::move(pair));
    }
    const auto addUp = [&] { for (const auto& pair : pairs) { pair->host.stopNow(); pair->guest.stopNow(); count(pair->changedLogs, score); } };
    const auto start = Clock::now();
    try {
        for (bool busy = true; busy;) {
            rest();
            busy = false;
            for (const auto& pair : pairs) {
                if (pair->over) continue;
                if (!pair->invited && contains(pair->hostOutput, "Ready.")) { pair->guest.start(pair->guestPlan); pair->invited = true; }
                const bool host = pair->host.running(), guest = pair->guest.running();
                // When one of the two is gone, the other one gets a moment to save the last game.
                if (host && (guest || !pair->invited)) pair->aloneSince = Clock::now();
                pair->over = (!host && !guest) || Clock::now() - pair->aloneSince > std::chrono::seconds(20);
                busy = busy || !pair->over;
            }
            // A game takes well under a minute per side here. If something hangs, the round ends.
            if (Clock::now() - start > std::chrono::minutes(5 * plan.games)) break;
        }
    } catch (...) {
        addUp();
        throw;
    }
    addUp();
}
