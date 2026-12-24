#include "settings.h"

#include <filesystem>

bool useHumanGuide(SearchOptions& options, const Simulator& sim, HumanModel& people, const std::string& dataFolder) {
    const std::string format(sim.dex().rules().format);
    for (const std::string& file : {"training/" + format + "/human/human_model.txt", dataFolder + "/human/" + format + "/human_model.txt"}) {
        if (!std::filesystem::exists(file)) continue;
        people.load(sim.dex(), file);
        options.guide = [&](const State& s, int side, const ChoiceList& choices) { return people.chances(sim, s, side, choices, kStrongRating); };
        options.guideWeight = kGuidePercent / 100.0;
        return true;
    }
    return false;
}
