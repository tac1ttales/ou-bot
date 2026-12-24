// Checks that careful and careless opponents are told apart, and nobody else is accused.
#include <cmath>
#include <cstdio>

#include "skill.h"
#include "state.h"

static int failures = 0;
static void check(bool ok, const char* what) {
    if (ok) return;
    std::printf("FAILED: %s\n", what);
    failures++;
}

// Watches `choices` choices of a player with this temperature.
static SkillEstimate watch(double temperature, int choices, int rating, const SkillEstimate::Evidence& earlier = {}, int earlierChoices = 0) {
    SkillEstimate skill;
    skill.begin(rating, earlier, earlierChoices);
    Rng rng(4);
    for (int turn = 1; turn <= choices; turn++) {
        SkillEstimate::World world;
        double total = 0;
        for (const char* move : {"a", "b", "c", "d", "e", "f"}) {
            world.options.push_back({move, "", false, 0.3 + 0.4 * rng.unit()});
            total += std::exp(world.options.back().value / temperature);
        }
        double left = rng.unit() * total;
        size_t pick = 0;
        while (pick + 1 < world.options.size() && (left -= std::exp(world.options[pick].value / temperature)) >= 0) pick++;
        skill.expect(turn, {world});
        SeenPlay play;
        play.actions.push_back({"x", "y", world.options[pick].action, "", turn, false});
        skill.update(play);
        skill.update(play);             // seeing the same turn twice must not count twice
    }
    return skill;
}

int main() {
    const SkillEstimate careful = watch(0.02, 30, 0), careless = watch(0.30, 30, 0);
    check(careful.choices() == 30, "counts each choice once");
    check(careful.temperature() < 0.04 && careless.temperature() > 0.15, "tells careful and careless players apart");
    check(careful.averageLoss() < careless.averageLoss(), "careless players give away more");
    check(watch(0.1, 0, 1000).temperature() > watch(0.1, 0, 1900).temperature(), "a low rating is the starting point for a careless player");
    check(watch(0.1, 0, 1000).trust() == 0, "but the rating alone is not relied on");
    check(careful.mistakes() == 0, "no mistakes are expected from a careful player");
    check(careful.trust() > 0.6 && watch(0.02, 3, 0).trust() < 0.2, "trust grows with what we have seen");
    check(watch(0.1, 0, 0, careless.evidence(), 30).temperature() > 0.12, "remembers it from earlier games");
    // Somebody who never switches, although it is as good as attacking.
    SkillEstimate stubborn;
    stubborn.begin(0, {}, 0);
    for (int turn = 1; turn <= 20; turn++) {
        stubborn.expect(turn, {{{{"tackle", "", false, 0.5, Kind::Attack}, {"switch", "gengar", false, 0.5, Kind::Switch}}}});
        SeenPlay play;
        play.actions.push_back({"x", "y", "tackle", "", turn, false});
        stubborn.update(play);
    }
    check(stubborn.lean()[0] < 0.5 && stubborn.lean()[1] > 1.4, "notices what a player avoids");
    // "read" is worse against most replies, but the best against the likely switch. "slip" is never
    // the best. Everybody mixes in the solid choice.
    auto habit = [](const char* other) {
        SkillEstimate skill;
        skill.begin(0, {}, 0);
        for (int turn = 1; turn <= 30; turn++) {
            SkillEstimate::World world{{{"solid", "", false, 0.60, Kind::Attack, {0.60, 0.60}}, {"read", "", false, 0.52, Kind::Attack, {0.40, 0.80}}, {"slip", "", false, 0.50, Kind::Attack, {0.50, 0.50}}}, {0.7, 0.3}};
            for (const char* poor : {"a", "b", "c", "d"}) world.options.push_back({poor, "", false, 0.42, Kind::Attack, {0.42, 0.42}});
            skill.expect(turn, {world});
            SeenPlay play;
            play.actions.push_back({"x", "y", turn % 3 ? "solid" : other, "", turn, false});
            skill.update(play);
        }
        return skill;
    };
    const SkillEstimate solid = habit("solid"), daring = habit("read"), sloppy = habit("slip");
    check(daring.bold() > solid.bold() + 0.15 && daring.bold() > sloppy.bold() + 0.1, "tells bold predictions from safe choices and mistakes");
    check(daring.temperature() < sloppy.temperature() && daring.averageLoss() < sloppy.averageLoss() / 2, "a bold prediction doesn't count as a mistake");
    // The same odd choice, but one of two possible sets makes it right.
    SkillEstimate trapped;
    trapped.begin(1800, {}, 0);
    for (int turn = 1; turn <= 5; turn++) {
        trapped.expect(turn, {{{{"stay", "", false, 0.3}, {"leave", "", false, 0.6}}, {}, {"boots"}}, {{{"stay", "", false, 0.7}, {"leave", "", false, 0.6}}, {}, {"balloon"}}});
        SeenPlay play;
        play.actions.push_back({"x", "y", "stay", "", turn, false});
        trapped.update(play);
    }
    check(trapped.averageLoss() < 0.05, "a surprise set is the better explanation than a mistake");
    check(trapped.clues().at("balloon") > 0.3 && trapped.clues().at("boots") < -0.3, "and we expect that set from now on");
    SkillEstimate later;                // the next game, whatever team they bring
    later.begin(0, stubborn.evidence(), stubborn.choices(), stubborn.habits());
    check(later.lean()[0] < 0.5, "and expects it in the next game");
    if (!failures) std::printf("skill: all checks passed\n");
    return failures ? 1 : 0;
}
