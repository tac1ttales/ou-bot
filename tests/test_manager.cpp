// Checks the parts of "oubot run" that must not go wrong: exchanging files, exams and programs.
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <random>
#include <thread>

#include "exam.h"
#include "process.h"
#include "versions.h"

namespace fs = std::filesystem;

static int failures = 0;
static void check(bool ok, const std::string& what) {
    if (ok) return;
    std::printf("FAILED: %s\n", what.c_str());
    failures++;
}
static void write(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path) << text;
}
static std::string read(const fs::path& path) {
    std::ifstream in(path);
    std::string text;
    std::getline(in, text);
    return fs::exists(path) ? text : "(missing)";
}
static void pause(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

static void testVersions(const fs::path& root) {
    const std::string live = (root / "bot").string(), home = live + "/run/versions", shop = live + "/run/workshop";
    write(root / "bot/data/masters/a.txt", "a1");
    write(root / "bot/data/masters/b.txt", "b1");
    write(root / "bot/teams/c.txt", "c1");
    write(root / "bot/scripts/x.sh", "x");
    Versions versions(live, home);
    check(versions.undo().empty(), "nothing to undo at first");
    auto state = [&] { return read(live + "/data/masters/a.txt") + read(live + "/data/masters/b.txt") + read(live + "/data/masters/new.txt") + read(live + "/teams/c.txt"); };
    const std::string before = "a1b1(missing)c1", after = "a2(missing)n1c1";
    auto change = [&] {
        versions.makeWorkshop(shop);
        write(shop + "/data/masters/a.txt", "a2");
        fs::remove(shop + "/data/masters/b.txt");
        write(shop + "/data/masters/new.txt", "n1");
    };
    change();
    check(state() == before, "work in the workshop changes nothing");
    check(versions.changes(shop) == std::vector<std::string>{"data/masters/a.txt", "data/masters/b.txt", "data/masters/new.txt"}, "changed, removed and new files");
    check(Versions::important({"data/masters/x/masters.txt", "training/x/best.txt", "teams/pool/x/retired/a.txt", "teams/strongest/x/a.txt"}) == std::vector<std::string>{"training/x/best.txt"}, "notes don't count");
    check(versions.promote(shop, "a better bot") == 1 && state() == after, "promote");
    check(versions.undo() == "a better bot" && state() == before, "undo brings everything back");
    change();
    check(versions.promote(shop, "again") == 2, "a number is never used twice");

    // Notes come in without a version, so "undo" still takes back the latest real change.
    versions.makeWorkshop(shop);
    write(shop + "/data/masters/masters.txt", "scores");
    write(shop + "/teams/strongest/x/s.txt", "s1");
    fs::remove(shop + "/teams/c.txt");
    versions.takeNotes(shop);
    check(versions.latest() == 2 && versions.changes(shop).empty(), "notes come in without a version");
    check(read(live + "/data/masters/masters.txt") == "scores" && read(live + "/teams/strongest/x/s.txt") == "s1" && read(live + "/teams/c.txt") == "(missing)", "new and removed notes");
    write(root / "bot/teams/c.txt", "c1");
    check(versions.undo() == "again" && state() == before && read(live + "/data/masters/masters.txt") == "scores", "undo takes back the change, not the notes");

    // A crash at any moment: the note of the exchange is there, and some files have moved.
    for (int crash = 0; crash < 6; crash++) {
        fs::remove_all(root / "bot");
        write(root / "bot/data/masters/a.txt", "a1");
        write(root / "bot/data/masters/b.txt", "b1");
        write(root / "bot/teams/c.txt", "c1");
        Versions again(live, home);
        change();
        again.promote(shop, "x");
        const fs::path v = fs::path(home) / "1";
        auto toNew = [&](const std::string& file) { fs::create_directories((v / "new" / file).parent_path()); fs::rename(fs::path(live) / file, v / "new" / file); };
        auto toLive = [&](const std::string& file) { fs::rename(v / "old" / file, fs::path(live) / file); };
        // Walk back step by step to what the disk looks like when it stops early.
        if (crash >= 1) toNew("data/masters/new.txt");
        if (crash >= 2) toLive("data/masters/b.txt");
        if (crash >= 3) toNew("data/masters/a.txt");
        if (crash >= 4) toLive("data/masters/a.txt");
        write(fs::path(home) / "moving.txt", "1 forward");
        Versions(live, home).recover();
        check(state() == after, "a promote that crashed at step " + std::to_string(crash) + " is finished");
        // The same for undo.
        if (crash >= 1) write(root / "bot/data/masters/a.txt", "a1");
        if (crash >= 2) write(root / "bot/data/masters/b.txt", "b1");
        if (crash >= 3) fs::remove(root / "bot/data/masters/new.txt");
        write(fs::path(home) / "moving.txt", "1 back");
        Versions(live, home).recover();
        check(state() == before, "an undo that crashed at step " + std::to_string(crash) + " is finished");
    }

    // A download replaces our files, but what we learned is not lost.
    change();
    Versions mine(live, home);
    mine.promote(shop, "learned");
    write(root / "bot/data/masters/a.txt", "download");
    write(root / "bot/data/masters/b.txt", "download");
    mine.makeWorkshop(shop);
    check(mine.restoreOwn(shop) && read(shop + "/data/masters/a.txt") == "a2" && read(shop + "/data/masters/b.txt") == "(missing)", "our own files after a download");
    for (int i = 0; i < 6; i++) { mine.makeWorkshop(shop); write(shop + "/teams/c.txt", std::to_string(i)); mine.promote(shop, "x"); }
    int undone = 0;
    while (!mine.undo().empty()) undone++;
    check(undone == Versions::kKept, "the last three can be taken back, not " + std::to_string(undone));
}

static void testExam() {
    check(judgeExam({60, 40, 0}, ExamKind::Change, 200, 600) == ExamResult::GoOn, "100 games are too few");
    check(judgeExam({130, 70, 0}, ExamKind::Change, 200, 600) == ExamResult::Keep, "a very clear lead ends the exam early");
    check(judgeExam({95, 105, 0}, ExamKind::Change, 200, 600) == ExamResult::Reject, "behind after the first part");
    check(judgeExam({315, 285, 0}, ExamKind::Change, 200, 600) == ExamResult::Reject, "a small lead is not enough");
    check(judgeExam({330, 270, 0}, ExamKind::Change, 200, 600) == ExamResult::Keep, "a clear lead at the end");
    check(judgeExam({140, 160, 0}, ExamKind::FreshFacts, 100, 300) == ExamResult::Keep, "fresh facts may lose a little");
    check(judgeExam({120, 180, 0}, ExamKind::FreshFacts, 100, 300) == ExamResult::Reject, "but not much");
    check(judgeExam({301, 299, 0}, ExamKind::Majority, 200, 600) == ExamResult::Keep, "the one that wins more");
    // How often does each kind of bot pass? Rounds of 40 games, as on a laptop.
    std::mt19937 rng(5);
    auto passes = [&](double chance, ExamKind kind) {
        int kept = 0;
        for (int i = 0; i < 2000; i++) {
            MatchScore s;
            ExamResult r;
            while ((r = judgeExam(s, kind, 200, 600)) == ExamResult::GoOn)
                for (int g = 0; g < 40; g++) (std::uniform_real_distribution<>(0, 1)(rng) < chance ? s.wins : s.losses)++;
            kept += r == ExamResult::Keep;
        }
        return kept / 2000.0;
    };
    const double equal = passes(0.5, ExamKind::Change), better = passes(0.55, ExamKind::Change), much = passes(0.6, ExamKind::Change), worse = passes(0.47, ExamKind::Change);
    std::printf("kept: %.1f%% of useless changes, %.1f%% of slightly bad ones, %.0f%% of those that win 55%%, %.0f%% of those that win 60%%\n", 100 * equal, 100 * worse, 100 * better, 100 * much);
    check(equal < 0.035 && worse < 0.005 && better > 0.5 && much > 0.98, "exam error rates");
}

static void testPrograms(const fs::path& root) {
#ifndef _WIN32
    const std::string out = (root / "out.txt").string(), lock = (root / "lock").string();
    Program p;
    check(p.start({{"sh", "-c", "echo $WORD; pwd; exit 3"}, "/", out, {{"WORD", "hello"}}, "", false}), "start");
    while (p.running()) pause(10);
    check(p.exitCode() == 3 && read(out) == "hello", "exit code, environment and output");
    p.start({{"no-such-program-here"}, "", out, {}, "", false});
    while (p.running()) pause(10);
    check(p.exitCode() == 127, "a program that doesn't exist");

    // Asking to stop reaches a script and what it started, and lets it finish properly.
    fs::remove(out);
    p.start({{"bash", "-c", "trap 'echo saved; exit 0' INT; echo ready; while true; do sleep 0.05; done"}, "", out, {}, lock, true});
    while (read(out) != "ready") pause(10);
    Program second;
    check(!second.start({{"true"}, "", "", {}, lock, false}), "the lock keeps a second one out");
    check(p.running(), "still running");
    p.askToStop();
    for (int i = 0; i < 300 && p.running(); i++) pause(10);
    check(!p.running() && p.exitCode() == 0, "asked to stop, it stops by itself");
    check(second.start({{"true"}, "", "", {}, lock, false}), "then the lock is free");
    p.start({{"sleep", "100"}, "", "", {}, "", false});
    p.stopNow();
    check(!p.running() && p.exitCode() == 137, "stopped at once");
#else
    (void)root;
#endif
}

int main() {
    const fs::path root = fs::temp_directory_path() / "oubot_manager_test";
    fs::remove_all(root);
    fs::create_directories(root);
    testVersions(root);
    testExam();
    testPrograms(root);
    fs::remove_all(root);
    std::printf(failures ? "%d checks failed\n" : "all checks passed\n", failures);
    return failures ? 1 : 0;
}
