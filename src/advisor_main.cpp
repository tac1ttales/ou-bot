// The advisor program: paste a battle, get a suggestion. See docs/advisor.md.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>

#ifndef _WIN32
#include <csignal>
#include <poll.h>
#include <termios.h>
#include <unistd.h>
#endif

#include "advisor.h"
#include "settings.h"

static const char* const kHelp = R"(usage: advisor [options]

Suggests moves for a battle that you play yourself in the browser. It only reads what
you paste and never connects to Showdown. docs/advisor.md explains how to use it.

  --team FILE     your team as text [the one you pasted last time, or it asks]
  --ms N          thinking time per suggestion [3000]
  --threads N     search threads [4]
  --data DIR      the bot's data folder [data]
)";

static const char* const kCommands = R"(Paste text at any time. You can also type:
  me 62      your active Pokemon really has 62% HP
  them 45    the same for theirs
  again      think again about the same turn
  new        start another battle with the same team
  team       paste another team
  quit
)";

// Reads the keyboard so that a pasted text arrives as one piece, however many lines it has.
class Input {
public:
    Input() {
#ifndef _WIN32
        terminal_ = isatty(0) && isatty(1);
        if (!terminal_) return;
        tcgetattr(0, &saved_);
        termios now = saved_;
        now.c_lflag &= ~static_cast<tcflag_t>(ICANON | ECHO);
        tcsetattr(0, TCSANOW, &now);
        // Asks the terminal to mark where a paste begins and ends. That also stops Windows
        // Terminal from warning about pasting several lines.
        std::printf("\x1b[?2004h");
        std::fflush(stdout);
        active_ = this;
        std::signal(SIGINT, [](int) { if (active_) active_->restore(); std::_Exit(130); });
#endif
    }
    ~Input() { restore(); }

    // One typed line or one paste. False at the end of the input.
    bool next(std::string& out) {
        out.clear();
#ifndef _WIN32
        if (terminal_) return nextFromTerminal(out);
#endif
        // Not a keyboard: a line with only --- separates the texts.
        bool any = false;
        for (std::string line; std::getline(std::cin, line); any = true) {
            if (line == "---") return true;
            out += line + "\n";
        }
        return any;
    }

private:
#ifndef _WIN32
    bool nextFromTerminal(std::string& out) {
        static const std::string kStart = "\x1b[200~", kEnd = "\x1b[201~";
        while (true) {
            // Terminals without those marks just send the text very fast. So when a line is
            // complete, wait a moment to see if more follows.
            const bool complete = out.find('\n') != std::string::npos;
            pollfd p{0, POLLIN, 0};
            if (complete && ::poll(&p, 1, 150) == 0) return true;
            char chunk[4096];
            const ssize_t n = ::read(0, chunk, sizeof chunk);
            if (n <= 0) return false;
            for (ssize_t i = 0; i < n; i++) {
                const char c = chunk[i];
                if (pasting_) {
                    out += c == '\r' ? '\n' : c;
                    if (out.size() >= kEnd.size() && out.compare(out.size() - kEnd.size(), kEnd.size(), kEnd) == 0) {
                        out.erase(out.size() - kEnd.size());
                        pasting_ = false;
                        std::printf("(pasted)\n");
                        std::fflush(stdout);
                        return true;
                    }
                } else if (c == 127 || c == 8) {
                    if (!out.empty()) { out.pop_back(); std::printf("\b \b"); }
                } else {
                    out += c == '\r' ? '\n' : c;
                    if (out.size() >= kStart.size() && out.compare(out.size() - kStart.size(), kStart.size(), kStart) == 0) {
                        out.clear();
                        pasting_ = true;
                    } else if (n < 16 && (static_cast<unsigned char>(c) >= 32 || c == '\n')) {
                        std::putchar(c);                 // typed by hand, so show it
                    }
                }
            }
            std::fflush(stdout);
        }
    }
    void restore() {
        if (!terminal_) return;
        tcsetattr(0, TCSANOW, &saved_);
        const char off[] = "\x1b[?2004l";
        [[maybe_unused]] const ssize_t n = ::write(1, off, sizeof off - 1);
        terminal_ = false;
    }
    termios saved_{};
    static inline Input* active_ = nullptr;
#else
    void restore() {}
#endif
    bool terminal_ = false, pasting_ = false;
};

static std::string firstWord(const std::string& text, std::string& rest) {
    std::stringstream in(text);
    std::string word;
    in >> word;
    std::getline(in, rest);
    return word;
}

int main(int argc, char** argv) try {
    std::map<std::string, std::string> options;
    for (int i = 1; i < argc; i++) {
        const std::string key = argv[i];
        if (key.rfind("--", 0) != 0 || i + 1 >= argc || key == "--help") { std::fputs(kHelp, stdout); return key == "--help" ? 0 : 2; }
        options[key.substr(2)] = argv[++i];
    }
    auto get = [&](const char* key, const char* fallback) { return options.count(key) ? options[key] : std::string(fallback); };

    const std::string data = get("data", "data");
    const Dex dex(data + "/gen9");
    const Simulator sim(dex);
    const SetPredictor sets(dex);
    const BattleText sentences(data + "/battle_text.txt");
    SearchOptions search;
    search.milliseconds = std::max(100, std::stoi(get("ms", "3000")));
    search.threads = std::max(1, std::stoi(get("threads", "4")));
    search.weights = chooseWeights("learned", std::string(dex.rules().format));
    search.lateWeights = loadLateWeights(std::string(dex.rules().format));
    HumanModel people;
    useHumanGuide(search, sim, people, data);
    search.exploration = kExplorePercent / 100.0;
    search.scout = kScoutTeams;
    search.frameworks = loadFrameworks(dex, sets, data);
    search.expectPeople = loadPeople(dex, data);
    search.replyShare = kReplyPercent / 100.0;
    search.seed = static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());

    const std::filesystem::path saved = "teams/advisor/last-team.txt";   // stays on this computer
    Input input;
    std::printf("ou-bot's advisor for [Gen 9] OU. It reads what you paste and never connects to Showdown.\n"
                "For games against a friend who knows you use it. Never for the ladder.\n\n");

    auto readTeam = [&](bool ask) {
        std::string text, path = get("team", "");
        if (!ask && path.empty() && std::filesystem::exists(saved)) path = saved.string();
        if (!ask && !path.empty()) {
            std::ifstream in(path);
            if (!in) throw std::runtime_error("cannot open " + path);
            std::stringstream all;
            all << in.rdbuf();
            return readPastedTeam(dex, all.str());
        }
        while (true) {
            std::printf("Paste your team. In Showdown: Teambuilder, your team, Import/Export, copy everything.\n");
            std::fflush(stdout);
            if (!input.next(text)) throw std::runtime_error("no team given");
            try {
                std::vector<FullSet> team = readPastedTeam(dex, text);
                std::filesystem::create_directories(saved.parent_path());
                std::ofstream(saved) << text;
                return team;
            } catch (const std::exception& e) {
                std::printf("I can't use that: %s.\n\n", e.what());
            }
        }
    };
    auto start = [&](bool ask) {
        std::vector<FullSet> team = readTeam(ask);
        std::printf("Your team:");
        for (const FullSet& set : team) std::printf(" %s%s", dex.species(dex.speciesIndex(set.species)).name.c_str(), &set == &team.back() ? "\n\n" : ",");
        std::printf("%s\nNow paste the battle. In the browser: double-click a word in the battle's text, then Ctrl+A and Ctrl+C.\n", kCommands);
        return std::make_unique<Advisor>(sim, sets, sentences, std::move(team), search);
    };
    std::unique_ptr<Advisor> advisor = start(false);

    for (std::string text;;) {
        std::printf("> ");
        std::fflush(stdout);
        if (!input.next(text)) break;
        std::string rest, problem;
        const std::string word = firstWord(text, rest);
        if (word.empty()) continue;
        if (text.size() < 20) {                          // too short for a paste
            if (word == "quit" || word == "exit") break;
            if (word == "help") { std::printf("%s", kCommands); continue; }
            if (word == "new") { advisor->forget(); std::printf("Ready for another battle.\n"); continue; }
            if (word == "team") { advisor = start(true); continue; }
            if (word == "me" || word == "them") problem = advisor->setHp(word == "them", std::atof(rest.c_str()));
            else if (word != "again") problem = advisor->paste(text);
        } else {
            problem = advisor->paste(text);
        }
        if (!problem.empty()) std::printf("! %s\n", problem.c_str());
        const std::string situation = advisor->situation();
        if (!situation.empty()) std::printf("%s\n", situation.c_str());
        switch (advisor->waiting()) {
            case LogReader::Waiting::Over: std::printf("The battle is over. Type new for another one.\n"); break;
            case LogReader::Waiting::Nothing: std::printf("Nothing to decide yet. Copy again when Showdown asks for your move.\n"); break;
            default:
                try { std::printf("%s", advisor->advise().text().c_str()); }
                catch (const std::exception& e) { std::printf("! No suggestion: %s.\n", e.what()); }
        }
        std::printf("\n");
    }
    return 0;
} catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 1;
}
