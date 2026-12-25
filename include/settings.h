// The settings the bot plays with, in one place, so that every program uses the same ones.
#pragma once
#include <string>

#include "human_model.h"
#include "expectation.h"
#include "search.h"

// Turns on what people would do as a guide for the search. The model comes from
// training/<format>/human/ when this computer learned its own, otherwise from data/human/.
// Returns false, and changes nothing, when there is no model for this format.
// `sim` and `people` must live at least as long as the options.
bool useHumanGuide(SearchOptions& options, const Simulator& sim, HumanModel& people, const std::string& dataFolder = "data");

// The models of what the opponent will do this turn, from the same two places; null when there are none.
std::shared_ptr<const PeopleModels> loadPeople(const Dex& dex, const std::string& dataFolder = "data");

constexpr int kStrongRating = 1800;     // whose example the search follows

// Measured in matches against the settings before, see docs/experiments/.
constexpr int kGuidePercent = 30;       // --guide
constexpr int kExplorePercent = 30;     // --explore
constexpr int kScoutTeams = 8;          // --scout
constexpr int kReplyPercent = 0;        // --reply
constexpr int kReplyTrialPercent = 90;  // --reply in the games that --reply-trial chooses

// Does this battle belong to the `percent` of all battles that try something out? Looks random, but
// depends only on the battle's number, so a restarted program gives the same answer.
bool chosenForTrial(const std::string& room, int percent);
