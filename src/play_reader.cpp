#include "play_reader.h"

#include <cstdlib>
#include <sstream>

#include "battle_view.h"

void PlayReader::read(const std::vector<std::string>& p) {
    if (p.size() < 3) return;
    const std::string& cmd = p[1];
    if (cmd == "turn") {
        now_ = {active_[1 - side_], active_[side_], "", "", std::atoi(p[2].c_str()), false};
        waiting_ = true;
        return;
    }
    if (p[2].size() < 3 || p[2][0] != 'p' || (p[2][1] != '1' && p[2][1] != '2')) return;
    const int who = p[2][1] - '1';
    if ((cmd == "switch" || cmd == "drag") && p.size() > 3) active_[who] = toId(splitString(p[3], ',')[0]);
    if (who != side_) return;
    if (cmd == "switch" && play_.lead.empty()) play_.lead = active_[side_];
    if (!waiting_) return;
    if (cmd == "-terastallize" || cmd == "-mega") now_.gimmick = true;
    // Being dragged out, fainting or being unable to move hides what they wanted to do.
    if (cmd == "drag" || cmd == "faint" || cmd == "cant") waiting_ = false;
    if (cmd != "switch" && (cmd != "move" || p.size() < 4)) return;
    now_.action = cmd == "switch" ? "switch" : toId(p[3]);
    if (cmd == "switch") now_.into = active_[side_];
    bool called = false;               // a move that another move or ability used for them
    for (const std::string& part : p) called |= part.rfind("[from]", 0) == 0;
    if (!called) play_.actions.push_back(now_);
    waiting_ = false;
}

SeenPlay readPlay(const std::string& log, int side) {
    PlayReader reader(side);
    std::istringstream in(log);
    for (std::string line; std::getline(in, line);) reader.read(splitString(line, '|'));
    return reader.play();
}
