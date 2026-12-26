// Starts other programs and keeps an eye on them. "oubot run" uses it to start the bot's own commands.
// Linux and macOS only, which includes Ubuntu on Windows.
#pragma once
#include <map>
#include <string>
#include <vector>

struct ProgramPlan {
    std::vector<std::string> command;              // the program and its options
    std::string folder;                            // where it runs; empty = here
    std::string output;                            // the file that gets everything it prints
    std::map<std::string, std::string> environment;   // on top of ours
    std::string lock;                              // a file that says "still running", also after we are gone; empty = none
    bool gentle = false;                           // let everything else on the computer go first
};

class Program {
public:
    Program() = default;
    ~Program();                                    // stops it at once if it still runs
    Program(const Program&) = delete;
    Program& operator=(const Program&) = delete;

    // False when the program that holds the lock still runs. Throws when nothing can be started.
    bool start(const ProgramPlan& plan);
    bool running();
    int exitCode() const { return code_; }         // 128 and more: a signal ended it
    void askToStop();                              // like Ctrl+C
    void stopNow();
    double seconds() const;                        // since the start

private:
    int id_ = 0;                                   // 0 = not running
    int code_ = 0;
    double started_ = 0;
};

// Holds a lock file for as long as this program lives. False when somebody else has it.
bool holdLock(const std::string& path);
