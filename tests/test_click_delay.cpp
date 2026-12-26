// Checks the wait before clicking: how often, how long, never when time is short, and that a
// battle sends a choice once, and only while it still answers the current question.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <thread>
#include <vector>

#include "battle_room.h"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAILED line %d: %s\n", __LINE__, #cond); failures++; } } while (0)

class FirstBot : public Bot {
public:
    std::string name() const override { return "first"; }
    size_t choose(BattleView&, const std::vector<BattleView::Option>&) override { return 0; }
};

static std::string request(int id) {
    return "|request|{\"rqid\":" + std::to_string(id) + ",\"active\":[{\"moves\":[{\"move\":\"Earthquake\",\"id\":\"earthquake\",\"pp\":16,\"maxpp\":16,\"target\":\"allAdjacent\",\"disabled\":false},"
        "{\"move\":\"Rapid Spin\",\"id\":\"rapidspin\",\"pp\":64,\"maxpp\":64,\"target\":\"normal\",\"disabled\":false}]}],"
        "\"side\":{\"name\":\"My Bot\",\"id\":\"p2\",\"pokemon\":[{\"ident\":\"p2: Great Tusk\",\"details\":\"Great Tusk\",\"condition\":\"371/371\",\"active\":true,"
        "\"stats\":{\"atk\":361,\"def\":300,\"spa\":127,\"spd\":142,\"spe\":300},\"moves\":[\"earthquake\",\"rapidspin\"],\"baseAbility\":\"protosynthesis\",\"item\":\"leftovers\",\"ability\":\"protosynthesis\"}]}}";
}

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".";
    const Dex dex(root + "/data/gen9");

    {   // How often and how long, with plenty of time.
        ClickDelay clicks(35, 7);
        std::vector<double> waits;
        const int choices = 20000;
        for (int i = 0; i < choices; i++)
            if (const double ms = clicks.next({true, 150, 150}); ms > 0) waits.push_back(ms);
        std::sort(waits.begin(), waits.end());
        CHECK(waits.size() > choices * 0.33 && waits.size() < choices * 0.37);
        CHECK(waits.front() >= 1000 && waits.back() <= 8000);
        CHECK(waits[waits.size() / 2] > 2300 && waits[waits.size() / 2] < 2700);
        CHECK(waits[waits.size() / 10] < 1600 && waits[waits.size() * 9 / 10] > 4000);   // not always about the same
        ClickDelay never(0, 7);
        for (int i = 0; i < 1000; i++) CHECK(never.next({true, 150, 150}) == 0);
    }
    {   // The less time, the shorter, down to nothing. The time for this turn counts too.
        CHECK(longestWait({true, 150, 100}) == 4000);
        CHECK(longestWait({true, 150, 69}) == 0 && longestWait({true, 65, 150}) == 0 && longestWait({true, 0, -5}) == 0);
        ClickDelay always(100, 3);
        for (int i = 0; i < 1000; i++) CHECK(always.next({true, 150, 80}) <= 2000);
        // The clock gives back 10 seconds per turn, then 5, then nothing. Waiting stops long before it runs out.
        double total = 150, lowest = 150;
        for (int turn = 1; turn <= 400; turn++) {
            total -= 8 + always.next({true, total, total}) / 1000;     // 8 seconds for thinking
            lowest = std::min(lowest, total);
            total = std::min(150.0, total + 10);
        }
        CHECK(lowest > 60);
    }

    {   // Long pauses: rare, 10 to 30 seconds, all lengths, and only with a nearly full clock.
        ClickDelay clicks(0, 5, 3);
        int pauses = 0, shortOnes = 0;
        for (int i = 0; i < 20000; i++) {
            const double ms = clicks.next({true, 150, 150});
            if (ms == 0) continue;
            CHECK(ms >= 10000 && ms <= 30000);
            pauses++;
            shortOnes += ms < 20000;
        }
        CHECK(pauses > 500 && pauses < 700);
        CHECK(shortOnes > pauses * 0.4 && shortOnes < pauses * 0.6);
        CHECK(longestPause({true, 150, 150}) == 30000 && longestPause({true, 150, 115}) == 15000);
        CHECK(longestPause({true, 150, 109}) == 0 && longestPause({true, 65, 150}) == 0 && longestPause({true, 0, -5}) == 0);
        // Even with a pause at every chance, and when a long battle gives back less and less time.
        ClickDelay always(100, 3, 100);
        double total = 150, lowest = 150;
        for (int turn = 1; turn <= 400; turn++) {
            const double think = std::max(total / 200, (total - 20) / 8);     // as longestThink
            total -= think;
            total -= always.next({true, total, total}) / 1000;
            lowest = std::min(lowest, total);
            total = std::min(150.0, total + (turn < 60 ? 10 : turn < 120 ? 5 : 0));
        }
        CHECK(lowest > 0);
        ClickDelay both(100, 3, 100);      // no time for a long pause, so an ordinary wait
        for (int i = 0; i < 1000; i++) CHECK(both.next({true, 105, 105}) <= 4500);
    }

    FirstBot bot;
    std::vector<std::string> sent;
    auto send = [&](const std::string& text) { sent.push_back(text); };
    const std::string name = "battle-gen9ou-1";
    const std::string clock = "|inactive|Time left: 150 sec this turn | 150 sec total", low = "|inactive|Time left: 60 sec this turn | 60 sec total";
    auto makeRoom = [&] {
        sent.clear();
        BattleRoom room(dex, bot, name, "My Bot", loadTeam(root + "/teams/balance.txt"), true);
        room.useClickDelay(100, 11);
        return room;
    };
    {   // Held back, then sent once.
        BattleRoom room = makeRoom();
        CHECK(room.waitingFor() == -1);
        room.handle({">" + name, clock, request(3)}, send);
        CHECK(sent.empty() && room.waitingFor() > 900 && room.waitingFor() <= 8000);
        room.sendWaiting(send);
        CHECK(sent.empty());
        std::this_thread::sleep_for(std::chrono::milliseconds(room.waitingFor() + 5));
        room.sendWaiting(send);
        room.sendWaiting(send);
        CHECK(sent.size() == 1 && sent[0].rfind(name + "|/choose move ", 0) == 0 && room.waitingFor() == -1);
        CHECK(room.record().log.find("before clicking") != std::string::npos);
        CHECK(room.record().lowestClock > 100 && room.record().lowestClock <= 149);        // the wait counts as used time
    }
    {   // No time for it.
        BattleRoom room = makeRoom();
        room.handle({">" + name, low, request(3)}, send);
        CHECK(sent.size() == 1 && room.waitingFor() == -1);
    }
    {   // A new question replaces the held answer, and the end of the battle drops it.
        BattleRoom room = makeRoom();
        room.handle({">" + name, clock, request(3)}, send);
        room.handle({">" + name, low, request(4)}, send);
        CHECK(sent.size() == 1 && sent[0].substr(sent[0].size() - 2) == "|4" && room.waitingFor() == -1);
        room.handle({">" + name, clock, request(5)}, send);
        CHECK(room.waitingFor() > 0);
        room.handle({">" + name, "|win|My Bot"}, send);
        CHECK(room.finished() && room.waitingFor() == -1 && sent.size() == 1);
    }
    {   // After a reconnection the clock is unknown and may be low, so answer at once.
        BattleRoom room = makeRoom();
        room.handle({">" + name, "|init|battle", "|player|p1|Rival|1|1234", "|turn|1", clock, request(3)}, send);
        CHECK(sent.empty() && room.waitingFor() > 0);
        room.handle({">" + name, "|init|battle", "|player|p1|Rival|1|1234", "|turn|1"}, send);
        CHECK(room.waitingFor() == -1);
        room.handle({">" + name, request(3)}, send);
        CHECK(sent.size() == 1);
    }
    std::printf(failures ? "%d checks failed\n" : "all click delay checks passed\n", failures);
    return failures != 0;
}
