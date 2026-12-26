// Checks that a network learns from the battles against one player, and only after a few of them.
#include "regulars.h"

#include <cmath>
#include <cstdio>
#include <fstream>

#include "json.h"
#include "replay_reader.h"
#include "settings.h"

static int failures = 0;
static void check(bool ok, const std::string& what) {
    if (ok) return;
    std::printf("FAILED: %s\n", what.c_str());
    failures++;
}

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".";
    const Dex dex(root + "/data/gen9");
    const Simulator sim(dex);
    const SetPredictor sets(dex);
    auto people = loadPeople(dex, root + "/data");
    if (!people) {          // the repository comes without the networks, so start with one that knows nothing
        auto fresh = std::make_shared<PeopleModels>();
        fresh->replies.reset(dex, 1);
        people = fresh;
    }
    std::string line;
    std::getline(std::ifstream(root + "/tests/replay.jsonl"), line);
    const std::string log = Json::parse(line)["log"].asString();

    Regulars regulars(sim, sets, people);
    regulars.add("Some One", 0, log);
    regulars.add("some-one", 0, log);
    regulars.finish();
    check(!regulars.of("someone"), "two battles are too few");
    for (int i = 0; i < 10; i++) regulars.add("SomeOne", 0, log);
    regulars.add("Other", 1, log);
    regulars.finish();
    const auto network = regulars.of("Some One");
    check(network != nullptr, "twelve battles are enough");
    check(!regulars.of("other") && !regulars.of("nobody"), "others have no network");
    if (network) {
        // Having seen this battle twelve times, it should expect the choices in it more.
        Rng rng(1);
        const Replay replay = readReplay(dex, sets, line, rng);
        double before = 0, after = 0;
        int count = 0;
        for (const ReplayTurn& t : replay.turns) {
            const ChoiceList choices = sim.legalChoices(t.state, 0);
            if (!t.known[0] || choices.count < 2) continue;
            const auto question = ReplyModel::describe(sim, t.state, 0, choices, {&replay.plays[0], &replay.plays[1], t.turn}, replay.ratings[0]);
            for (int c = 0; c < choices.count; c++) {
                if (!(choices.list[c] == t.chosen[0])) continue;
                before -= std::log(people->replies.chances(question)[static_cast<size_t>(c)]);
                after -= std::log(network->chances(question)[static_cast<size_t>(c)]);
                count++;
            }
        }
        std::printf("surprise about a known battle: %.3f before, %.3f after studying it (%d choices)\n", before / count, after / count, count);
        check(count > 5 && after < before - 0.05 * count, "it learns");
    }
    if (!failures) std::printf("studying regular opponents works\n");
    return failures != 0;
}
