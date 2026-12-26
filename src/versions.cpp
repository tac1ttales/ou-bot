#include "versions.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <stdexcept>

namespace fs = std::filesystem;

// Everything the bot can learn is in these folders.
static const char* const kLearned[] = {"data", "teams", "training"};

static std::string readAll(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

static std::set<std::string> filesIn(const std::string& root) {
    std::set<std::string> out;
    for (const char* folder : kLearned) {
        const fs::path start = fs::path(root) / folder;
        if (!fs::exists(start)) continue;
        for (const auto& entry : fs::recursive_directory_iterator(start))
            if (entry.is_regular_file()) out.insert(fs::relative(entry.path(), root).generic_string());
    }
    return out;
}

Versions::Versions(std::string live, std::string home) : live_(std::move(live)), home_(std::move(home)) { fs::create_directories(home_); }

void Versions::makeWorkshop(const std::string& workshop) const {
    fs::remove_all(workshop);
    fs::create_directories(workshop);
    for (const char* folder : kLearned)
        if (fs::exists(fs::path(live_) / folder)) fs::copy(fs::path(live_) / folder, fs::path(workshop) / folder, fs::copy_options::recursive);
    // The scripts find their files from where they are themselves, so they need to be real copies.
    if (fs::exists(fs::path(live_) / "scripts")) fs::copy(fs::path(live_) / "scripts", fs::path(workshop) / "scripts", fs::copy_options::recursive);
    for (const char* folder : {"build", "logs"}) {
        fs::create_directories(fs::path(live_) / folder);
        fs::create_directory_symlink(fs::absolute(fs::path(live_) / folder), fs::path(workshop) / folder);
    }
}

std::vector<std::string> Versions::changes(const std::string& workshop) const {
    const auto ours = filesIn(live_), theirs = filesIn(workshop);
    std::vector<std::string> out;
    for (const std::string& file : ours) if (!theirs.count(file) || readAll(fs::path(live_) / file) != readAll(fs::path(workshop) / file)) out.push_back(file);
    for (const std::string& file : theirs) if (!ours.count(file)) out.push_back(file);
    std::sort(out.begin(), out.end());
    return out;
}

std::vector<std::string> Versions::important(const std::vector<std::string>& files) {
    static const std::set<std::string> notes{"masters.txt", "pool.json", "updated.txt", "idea.txt", "idea-tested.txt", "history.csv", "games-learned-from.txt",
                                             "candidate.txt", "exam-score.txt", "shipped.txt", "mistakes.csv", "hunter-1.txt", "hunter-2.txt", "hunter-3.txt", "hunter-4.txt"};
    std::vector<std::string> out;
    for (const std::string& file : files) {
        bool aside = notes.count(fs::path(file).filename().string()) > 0;
        for (const fs::path& folder : fs::path(file).parent_path()) aside = aside || folder == "former" || folder == "retired" || folder == "ideas" || folder == "built" || folder == "advisor" || folder == "strongest";
        if (!aside) out.push_back(file);
    }
    return out;
}

std::vector<int> Versions::numbers() const {
    std::vector<int> out;
    for (const auto& entry : fs::directory_iterator(home_)) {
        const std::string name = entry.path().filename().string();
        if (!name.empty() && name.find_first_not_of("0123456789") == std::string::npos) out.push_back(std::stoi(name));
    }
    std::sort(out.begin(), out.end());
    return out;
}

int Versions::latest() const {
    const auto all = numbers();
    return all.empty() ? 0 : all.back();
}

static std::vector<std::string> linesOf(const fs::path& path) {
    std::vector<std::string> out;
    std::ifstream in(path);
    for (std::string line; std::getline(in, line);) if (!line.empty()) out.push_back(line);
    return out;
}

int Versions::promote(const std::string& workshop, const std::string& what) {
    const std::vector<std::string> files = changes(workshop);
    // The number also counts versions that were taken back, so that it never means two things.
    const auto counted = linesOf(fs::path(home_) / "count.txt");
    const int version = std::max(latest(), counted.empty() ? 0 : std::stoi(counted[0])) + 1;
    const fs::path folder = fs::path(home_) / std::to_string(version);
    fs::remove_all(fs::path(home_) / "next");
    // First everything is copied next to the live files. Only then comes the exchange, which takes no time.
    const fs::path next = fs::path(home_) / "next";
    fs::create_directories(next);
    std::ofstream list(next / "files.txt"), removed(next / "removed.txt");
    for (const std::string& file : files) {
        list << file << "\n";
        if (!fs::exists(fs::path(workshop) / file)) { removed << file << "\n"; continue; }
        fs::create_directories((next / "new" / file).parent_path());
        fs::copy_file(fs::path(workshop) / file, next / "new" / file);
    }
    list.close();
    removed.close();
    std::ofstream(next / "what.txt") << what << "\n";
    std::ofstream(fs::path(home_) / "count.txt") << version << "\n";
    fs::rename(next, folder);
    std::ofstream(fs::path(home_) / "moving.txt") << version << " forward\n";
    finish(version, false);
    rememberOwn(files);
    for (const int old : numbers()) if (old <= version - kKept) fs::remove_all(fs::path(home_) / std::to_string(old));
    return version;
}

// Each file is exchanged in one step. After a crash the job does this again.
void Versions::takeNotes(const std::string& workshop) {
    const std::vector<std::string> files = changes(workshop);
    for (const std::string& file : files) {
        const fs::path from = fs::path(workshop) / file, live = fs::path(live_) / file;
        if (!fs::exists(from)) { fs::remove(live); continue; }
        fs::create_directories(live.parent_path());
        fs::copy_file(from, live.string() + ".note", fs::copy_options::overwrite_existing);
        fs::rename(live.string() + ".note", live);
    }
    rememberOwn(files);
}

// Moves the files of one version. After a crash in the middle it simply runs again, so every step
// has to do no harm the second time.
void Versions::finish(int version, bool back) {
    const fs::path folder = fs::path(home_) / std::to_string(version);
    const auto removed = linesOf(folder / "removed.txt");
    auto move = [](const fs::path& from, const fs::path& to) {
        fs::create_directories(to.parent_path());
        fs::rename(from, to);
    };
    for (const std::string& file : linesOf(folder / "files.txt")) {
        const fs::path live = fs::path(live_) / file, old = folder / "old" / file, fresh = folder / "new" / file;
        if (back) {
            // A copy goes in, so that the old file is still there if we have to do this again.
            if (fs::exists(old)) {
                fs::create_directories(live.parent_path());
                fs::copy_file(old, live.string() + ".back", fs::copy_options::overwrite_existing);
                fs::rename(live.string() + ".back", live);      // replaces the live file in one step
            } else {
                fs::remove(live);                               // the change had added it
            }
        } else if (std::find(removed.begin(), removed.end(), file) != removed.end()) {
            if (fs::exists(live)) move(live, old);
        } else if (fs::exists(fresh)) {
            if (fs::exists(live) && !fs::exists(old)) move(live, old);
            move(fresh, live);
        }
    }
    if (back) fs::remove_all(folder);
    fs::remove(fs::path(home_) / "moving.txt");
}

void Versions::recover() {
    const auto moving = linesOf(fs::path(home_) / "moving.txt");
    if (moving.empty()) return;
    int version = 0;
    std::string way;
    std::istringstream(moving[0]) >> version >> way;
    if (!fs::exists(fs::path(home_) / std::to_string(version))) { fs::remove(fs::path(home_) / "moving.txt"); return; }
    const auto files = linesOf(fs::path(home_) / std::to_string(version) / "files.txt");
    finish(version, way == "back");
    rememberOwn(files);
}

std::string Versions::undo() {
    const int version = latest();
    if (!version) return "";
    const fs::path folder = fs::path(home_) / std::to_string(version);
    const auto what = linesOf(folder / "what.txt"), files = linesOf(folder / "files.txt");
    std::ofstream(fs::path(home_) / "moving.txt") << version << " back\n";
    finish(version, true);
    rememberOwn(files);
    return what.empty() ? "a change" : what[0];
}

// Keeps a second copy of the files we changed ourselves. A download that is unzipped over the
// folder replaces the live ones.
void Versions::rememberOwn(const std::vector<std::string>& parts) const {
    for (const std::string& file : parts) {
        const fs::path live = fs::path(live_) / file, own = fs::path(home_) / "own" / file, gone = fs::path(home_) / "own-gone" / file;
        fs::remove(own);
        fs::remove(gone);
        const fs::path to = fs::exists(live) ? own : gone;
        fs::create_directories(to.parent_path());
        if (fs::exists(live)) fs::copy_file(live, to); else std::ofstream(to) << "";
    }
}

bool Versions::restoreOwn(const std::string& workshop) const {
    bool any = false;
    for (const char* kind : {"own", "own-gone"}) {
        const fs::path from = fs::path(home_) / kind;
        if (!fs::exists(from)) continue;
        for (const auto& entry : fs::recursive_directory_iterator(from)) {
            if (!entry.is_regular_file()) continue;
            const fs::path to = fs::path(workshop) / fs::relative(entry.path(), from);
            fs::remove(to);
            if (std::string(kind) == "own") { fs::create_directories(to.parent_path()); fs::copy_file(entry.path(), to); }
            any = true;
        }
    }
    return any;
}
