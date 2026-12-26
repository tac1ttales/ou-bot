// Plays a tiny made-up battle through BattleRoom, with a connection loss in the middle,
// and checks the record and the saved data.
#include <chrono>
#include <cstdio>
#include <stdexcept>
#include <thread>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "game_data.h"
#include "search.h"
#include "settings.h"

static int failures = 0;
static void check(bool ok, const char* what) {
    if (ok) return;
    std::printf("FAILED: %s\n", what);
    failures++;
}

class FirstBot : public Bot {
public:
    FirstBot() { reply = 90; }
    std::string name() const override { return "first"; }
    size_t choose(BattleView&, const std::vector<BattleView::Option>& options) override {
        lastIdeas = {{options[0].label, 1.0, 0.25}};
        return 0;
    }
};

static size_t count(const std::string& text, const std::string& part) {
    size_t n = 0;
    for (size_t at = 0; (at = text.find(part, at)) != std::string::npos; at += part.size()) n++;
    return n;
}

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".";
    const Dex dex(root + "/data/gen9");
    FirstBot bot;
    std::vector<std::string> sent;
    auto send = [&](const std::string& text) { sent.push_back(text); };
    auto lines = [](const std::string& text) { return splitString(text, '\n'); };

    BattleRoom room(dex, bot, "battle-gen9ou-1", "My Bot", loadTeam(root + "/teams/balance.txt"), true);
    const std::string opening =
        ">battle-gen9ou-1\n|init|battle\n|player|p1|A \"quoted\" name|1|1234\n|player|p2|My Bot|2|1100\n"
        "|poke|p1|Garchomp, F|\n|poke|p1|Dragapult|\n|start\n|switch|p1a: Chomp|Garchomp, F|100/100\n|switch|p2a: Great Tusk|Great Tusk|371/371\n|turn|1";
    const std::string request =
        ">battle-gen9ou-1\n|request|{\"rqid\":3,\"active\":[{\"moves\":[{\"move\":\"Earthquake\",\"id\":\"earthquake\",\"pp\":16,\"maxpp\":16,\"target\":\"allAdjacent\",\"disabled\":false},"
        "{\"move\":\"Rapid Spin\",\"id\":\"rapidspin\",\"pp\":64,\"maxpp\":64,\"target\":\"normal\",\"disabled\":false}]}],"
        "\"side\":{\"name\":\"My Bot\",\"id\":\"p2\",\"pokemon\":[{\"ident\":\"p2: Great Tusk\",\"details\":\"Great Tusk\",\"condition\":\"371/371\",\"active\":true,"
        "\"stats\":{\"atk\":361,\"def\":300,\"spa\":127,\"spd\":142,\"spe\":300},\"moves\":[\"earthquake\",\"rapidspin\"],\"baseAbility\":\"protosynthesis\",\"item\":\"leftovers\",\"ability\":\"protosynthesis\"}]}}";
    room.handle(lines(request), send);
    check(sent.size() == 1 && sent[0].rfind("battle-gen9ou-1|/choose move ", 0) == 0 && sent[0].substr(sent[0].size() - 2) == "|3", "answers a request with its number");
    room.handle(lines(opening), send);
    room.handle(lines(opening), send);            // the same again, as after a reconnection
    check(count(room.record().log, "|turn|1\n") == 1, "repeated lines are logged once");
    room.handle(lines(">battle-gen9ou-1\n|error|[Invalid choice] There's nothing to choose"), send);
    room.handle(lines(">battle-gen9ou-1\n|error|The timer is already off."), send);
    check(room.record().rejected == 0 && sent.size() == 1, "an answer that arrived twice is not an illegal choice");
    room.handle(lines(">battle-gen9ou-1\n|move|p1a: Chomp|Earthquake|p2a: Great Tusk\n|c|stranger|hello\n|-message|A \"quoted\" name forfeited.\n|win|My Bot"), send);
    check(room.finished() && room.record().result == 1 && room.record().ending == "forfeit", "knows how the battle ended");
    check(room.record().log.find("hello") == std::string::npos, "chat is not saved");
    room.handle(lines(">battle-gen9ou-1\n|raw|A \"quoted\" name's rating: 1234 &rarr; <strong>1210</strong><br />\n|raw|My Bot's rating: 1100 &rarr; <strong>1124</strong><br />"), send);
    check(room.record().ratingBefore == 1100 && room.record().ratingAfter == 1124 && room.record().opponentRating == 1234, "reads the ratings");

    // The next battle against the same player: the memory has to be used at the first decision.
    OpponentMemory memory(dex);
    OpponentMemory::Game earlier{"2026-01-01", "", {}, {}};
    for (const SeenMon& mon : room.record().theirs) earlier.team.push_back(mon.seen);
    memory.add("a QUOTED name", earlier);
    BattleRoom next(dex, bot, "battle-gen9ou-1", "My Bot", loadTeam(root + "/teams/balance.txt"));
    next.useMemory(&memory);
    next.handle(lines(opening), send);
    next.handle(lines(request), send);
    check(next.record().log.find("1 earlier games against this player") != std::string::npos, "recognizes the player and the team");

    const std::string dir = (std::filesystem::temp_directory_path() / "oubot_test_data").string();
    std::filesystem::remove_all(dir);
    room.record().room = "battle/../x";           // a server must not choose where we write
    saveGame(dir, dex, room.record(), {"test", "first", room.record().opponent, 5, "", 50});
    check(std::filesystem::exists(dir + "/battle____x.log"), "file names are made safe");
    std::stringstream saved;
    saved << std::ifstream(dir + "/games.jsonl").rdbuf();
    const Json game = Json::parse(saved.str());
    check(game["opponent"].asString() == "A \"quoted\" name", "names survive the trip through JSON");
    check(game["rating_after"].asInt() == 1124 && game["result"].asInt() == 1 && game["side"].asString() == "p2", "result and rating are saved");
    check(game["opponent_seen"][0]["moves"][0].asString() == "earthquake", "seen moves are saved");
    check(game["reply_trial"].asInt() == 50 && game["reply"].asInt() == 90, "whether the prediction was used is saved");
    int chosen = 0, repeats = 0;
    for (int i = 0; i < 4000; i++) {
        const std::string name = "battle-gen9ou-" + std::to_string(2500000 + i), next = "battle-gen9ou-" + std::to_string(2500001 + i);
        chosen += chosenForTrial(name, 50);
        repeats += chosenForTrial(name, 50) == chosenForTrial(next, 50);
        if (chosenForTrial(name, 50) != chosenForTrial(name + "-abcpw", 50)) check(false, "a battle stays in its half when it gets a password");
    }
    check(chosen > 1850 && chosen < 2150 && repeats > 1850 && repeats < 2150, "the trial chooses half of the battles, without a pattern");
    check(!chosenForTrial("battle-gen9ou-1", 0) && chosenForTrial("battle-gen9ou-1", 100), "0% is never and 100% is always");
    check(game["decisions"][0]["ideas"][0][2].asNumber() == 0.25, "win estimates are saved");
    std::filesystem::remove_all(dir);
    // Registered bots, as Showdown's user page shows them.
    check(botFromUserPage(R"({"username":"A Bot","userid":"abot","group":10,"ratings":{}})") == true, "group 10 is a registered bot");
    check(botFromUserPage(R"({"username":"Someone","userid":"someone","group":1,"ratings":{}})") == false, "anybody else is not");
    check(!botFromUserPage("null") && !botFromUserPage(R"({"userid":"guest1","group":0})"), "an account that doesn't exist is unknown");
    {
        BotCheck quick, broken, hanging, none;
        quick.start([](const std::string& name) { return std::optional<bool>(name == "abot"); }, "abot");
        broken.start([](const std::string&) -> std::optional<bool> { throw std::runtime_error("offline"); }, "abot");
        hanging.start([](const std::string&) { std::this_thread::sleep_for(std::chrono::seconds(2)); return std::optional<bool>(true); }, "abot");
        check(quick.answer(2000) == true, "the answer arrives");
        check(!broken.answer(2000) && !none.answer(2000), "no answer means unknown");
        const auto start = std::chrono::steady_clock::now();
        check(!hanging.answer(50) && std::chrono::steady_clock::now() - start < std::chrono::seconds(1), "a slow website doesn't hold the battle up");
    }
    // --- a Pokemon that comes back with Revival Blessing is alive again ---
    BattleView revived(dex);
    for (const char* line : {"|poke|p2|Rabsca, F|", "|poke|p2|Kingambit, M|", "|switch|p2a: Kingambit|Kingambit, M|100/100", "|-damage|p2a: Kingambit|0 fnt",
                             "|faint|p2a: Kingambit", "|switch|p2a: Rabsca|Rabsca, F|100/100", "|-heal|p2: Kingambit|50/100|[from] move: Revival Blessing"})
        revived.handleLine(line);
    check(!revived.side(1).mons[1].fainted && revived.side(1).mons[1].hp == 0.5, "Revival Blessing brings a Pokemon back");

    // --- a screen that lasts longer than five turns means Light Clay, and then the other one lasts longer too ---
    BattleView screens(dex);
    for (const char* line : {"|poke|p1|Klefki|", "|poke|p2|Zapdos|", "|start", "|switch|p1a: Klefki|Klefki|100/100", "|switch|p2a: Zapdos|Zapdos|100/100", "|turn|1",
                             "|move|p1a: Klefki|Light Screen|p1a: Klefki", "|-sidestart|p1: A|move: Light Screen", "|upkeep", "|turn|2",
                             "|move|p1a: Klefki|Reflect|p1a: Klefki", "|-sidestart|p1: A|Reflect", "|upkeep", "|turn|3", "|upkeep", "|turn|4", "|upkeep", "|turn|5"})
        screens.handleLine(line);
    const SideView& klefki = screens.side(0);
    check(klefki.live.lightScreen == 1 && klefki.live.reflect == 2 && klefki.mons[0].seen.item.empty(), "screens are expected to last five turns");
    for (const char* line : {"|upkeep", "|turn|6"}) screens.handleLine(line);
    check(klefki.live.lightScreen == 3 && klefki.live.reflect == 4 && klefki.mons[0].seen.item == "lightclay", "both screens last longer once one of them did");

    // --- a guess where the battle is already over must not stop the search ---
    const Simulator sim(dex);
    SearchOptions options;
    options.milliseconds = 5;
    options.threads = 1;
    check(search(sim, [](Rng&) { return State{}; }, options).actions.empty(), "nothing to choose, and no crash");

    if (!failures) std::printf("battle room: all checks passed\n");
    return failures ? 1 : 0;
}
