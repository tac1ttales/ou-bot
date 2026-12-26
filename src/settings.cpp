#include "settings.h"

#include <cstdio>
#include <filesystem>
#include <stdexcept>

#include "battle_view.h"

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

std::shared_ptr<const PeopleModels> loadPeople(const Dex& dex, const std::string& dataFolder) {
    const std::string format(dex.rules().format);
    for (const std::string& folder : {"training/" + format + "/human/", dataFolder + "/human/" + format + "/"}) {
        if (!std::filesystem::exists(folder + "reply_model.txt")) continue;
        auto models = std::make_shared<PeopleModels>();
        // One that you trained with an older version may have another size. Then take the one that came with the code.
        try { models->replies.load(dex, folder + "reply_model.txt"); }
        catch (const std::runtime_error& e) { std::printf("%s\n", e.what()); continue; }
        if (std::filesystem::exists(folder + "habit_model.txt")) {      // learned together, so from the same folder
            auto habits = std::make_shared<HabitModel>();
            habits->load(folder + "habit_model.txt");
            models->habits = habits;
        }
        return models;
    }
    return nullptr;
}

bool chosenForTrial(const std::string& room, int percent) {
    // "battle-gen9ou-123" may become "battle-gen9ou-123-password", so only the number counts.
    const auto parts = splitString(room, '-');
    const std::string& number = parts.size() < 3 ? room : parts[2];
    uint64_t mix = 14695981039346656037ull;                       // FNV-1a, then a stir for the last digits
    for (const char c : number) mix = (mix ^ static_cast<unsigned char>(c)) * 1099511628211ull;
    mix = (mix ^ (mix >> 33)) * 0xff51afd7ed558ccdull;
    return static_cast<int>((mix ^ (mix >> 33)) % 100) < percent;
}
