// "oubot run": plays, studies, tests its own changes and reports, for as long as you let it.
// See docs/run.md.
//
// It doesn't play or learn itself. It starts the bot's other commands at the right time, each as a
// program of its own, so a crash in one of them stops nothing else:
//   - exactly one program is logged in to Showdown: `ladder` while playing, `accept` while studying
//   - a study job (new data, practice, ...) works in a copy of the bot's files
//   - the copy has to win an exam before its files replace the ones the bot plays with
#pragma once
#include <map>
#include <string>

using RunOptions = std::map<std::string, std::string>;     // option without the dashes -> value

int runManager(const RunOptions& options);
int printReport(const RunOptions& options);     // "oubot report"
int undoChange(const RunOptions& options);      // "oubot undo"
