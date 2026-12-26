// Checks that battles of others are found, joined slowly, saved like replays, and left again.
#include "watcher.h"

#include <cstdio>
#include <filesystem>
#include <fstream>

#include "json.h"
#include "replay_reader.h"

static int failures = 0;
static void check(bool ok, const std::string& what) {
    if (ok) return;
    std::printf("FAILED: %s\n", what.c_str());
    failures++;
}

int main() {
    namespace fs = std::filesystem;
    using std::chrono::seconds;
    const fs::path folder = fs::temp_directory_path() / "oubot-test-watcher";
    fs::remove_all(folder);

    std::vector<std::string> sent;
    const auto send = [&](const std::string& text) { sent.push_back(text); };
    WatchPlan plan;
    plan.most = 2;
    plan.format = "gen9ou";
    plan.folder = folder.string();
    Watcher watcher(plan);
    auto now = Watcher::Clock::now();

    watcher.tick(now, send, {});
    check(sent == std::vector<std::string>{"|/cmd roomlist gen9ou,1700"}, "asks for the list");
    watcher.handleList(R"({"rooms":{
        "battle-gen9ou-1":{"p1":"Ann","p2":"Bob","minElo":1810},
        "battle-gen9ou-2":{"p1":"Our Bot","p2":"Cid","minElo":1900},
        "battle-gen9ou-3":{"p1":"Dee","p2":"Eve","minElo":1500},
        "battle-gen9ou-4-secretpw":{"p1":"Fay","p2":"Gus","minElo":1900},
        "battle-gen9ubers-5":{"p1":"Hal","p2":"Ida","minElo":1900},
        "battle-gen9ou-6":{"p1":"Jon","p2":"Kim","minElo":1750},
        "battle-gen9ou-7":{"p1":"Lea","p2":"Mia","minElo":1750}}})");
    sent.clear();
    watcher.tick(now, send, {"ourbot"});
    check(sent.size() == 1, "joins one battle at a time");
    watcher.tick(now + seconds(1), send, {"ourbot"});
    check(sent.size() == 1, "waits before the next one");
    for (int i = 1; i < 10; i++) watcher.tick(now += seconds(11), send, {"ourbot"});
    check(watcher.watching() == 2, "watches no more than two");
    check(sent.size() == 2 && sent[0] == "|/join battle-gen9ou-7" && sent[1] == "|/join battle-gen9ou-6", "never our own, hidden, weaker or other battles");

    const std::string room = "battle-gen9ou-7";
    check(!watcher.handle("battle-gen9ou-99", {">battle-gen9ou-99", "|turn|1"}, now, send), "other rooms are not ours");
    check(watcher.handle(room, {">" + room, "|init|battle", "|title|Lea vs. Mia", "|j|☆Lea", "|player|p1|Lea|1|1790", "|player|p2|Mia|2|1750", "|start", "|turn|1"}, now, send), "the log so far");
    watcher.handle(room, {">" + room, "|c|☆Lea|good \"luck\"", "|", "|move|p1a: Tusk|Earthquake|p2a: \"Q\\", "|win|Lea"}, now, send);
    watcher.handle(room, {">" + room, "|raw|Lea's rating: 1790 &rarr; 1810"}, now, send);
    sent.clear();
    watcher.tick(now + seconds(1), send, {});
    check(watcher.saved() == 0, "waits a moment for the last lines");
    watcher.tick(now += seconds(5), send, {});
    check(watcher.saved() == 1 && !sent.empty() && sent[0] == "|/leave " + room, "saves it and leaves");
    const auto lines = loadReplayLines(folder.string());
    check(lines.size() == 1, "one replay in the folder");
    if (!lines.empty()) {
        const Json replay = Json::parse(lines[0]);
        check(replay["id"].asString() == "gen9ou-7" && replay["rating"].asInt() == 1750, "name and rating");
        check(replay["log"].asString() == "|player|p1|Lea|1|1790\n|player|p2|Mia|2|1750\n|start\n|turn|1\n|\n|move|p1a: Tusk|Earthquake|p2a: \"Q\\\n|win|Lea\n", "the battle without the chat");
    }

    // A battle that its players hide is dropped, and so is one that falls silent.
    watcher.handle("battle-gen9ou-6", {">battle-gen9ou-6", "|init|battle", "|turn|1"}, now, send);
    watcher.handle("battle-gen9ou-6", {">battle-gen9ou-6", "|noinit|rename|battle-gen9ou-6-pw|Jon vs. Kim"}, now, send);
    watcher.handleList("{}");                     // nothing more to join
    watcher.tick(now + std::chrono::minutes(20), send, {});
    check(watcher.watching() == 0 && watcher.saved() == 1, "hidden battles are not kept");
    fs::remove_all(folder);
    if (!failures) std::printf("the watcher works\n");
    return failures != 0;
}
