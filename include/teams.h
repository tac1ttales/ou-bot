// Reading teams in Showdown's export format and packing them for the server.
#pragma once
#include <string>
#include <vector>

#include "set_predictor.h"

std::vector<FullSet> parseTeam(const std::string& exportText);   // throws when a line makes no sense
std::vector<FullSet> loadTeam(const std::string& path);
std::string packTeam(const Dex& dex, const std::vector<FullSet>& team);
std::vector<FullSet> unpackTeam(const std::string& packed);     // reads what packTeam wrote
