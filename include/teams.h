// Reading teams in Showdown's export format and packing them for the server.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "set_predictor.h"

std::vector<FullSet> parseTeam(const std::string& exportText);   // throws when a line makes no sense
std::vector<FullSet> loadTeam(const std::string& path);
std::string packTeam(const Dex& dex, const std::vector<FullSet>& team);
// Every fourth team that people bring is only used for exams, never for practice, so that a team cannot
// be good at the exam only because it knows the opponents. Players copy each other, so the six Pokemon
// decide. The builder and the master teams must agree on this, on every computer.
bool keptForExams(const Dex& dex, const std::vector<FullSet>& team);
uint64_t fingerprint(const std::string& text);   // a number for a text, the same on every computer, unlike std::hash
std::vector<FullSet> unpackTeam(const std::string& packed);     // reads what packTeam wrote
