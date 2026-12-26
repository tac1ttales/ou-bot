#include "process.h"

#include <cerrno>
#include <chrono>
#include <cstring>
#include <stdexcept>

static double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
double Program::seconds() const { return now() - started_; }

#ifdef _WIN32
Program::~Program() {}
bool Program::start(const ProgramPlan&) { throw std::runtime_error("this command needs Linux, for example Ubuntu inside Windows"); }
bool Program::running() { return false; }
void Program::askToStop() {}
void Program::stopNow() {}
bool holdLock(const std::string&) { return true; }
#else
#include <csignal>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif

// Opens the lock file and takes the lock, or returns -1. The system frees it when the last program
// that has the file open ends, however that happens. So a lock can't be forgotten after a crash.
static int takeLock(const std::string& path) {
    const int file = open(path.c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0644);
    if (file < 0) throw std::runtime_error("cannot open " + path + ": " + std::strerror(errno));
    if (flock(file, LOCK_EX | LOCK_NB) == 0) return file;
    close(file);
    return -1;
}

bool holdLock(const std::string& path) { return takeLock(path) >= 0; }

Program::~Program() { stopNow(); }

bool Program::start(const ProgramPlan& plan) {
    stopNow();
    const int lock = plan.lock.empty() ? -1 : takeLock(plan.lock);
    if (!plan.lock.empty() && lock < 0) return false;
    // Everything that needs memory happens before the split.
    std::vector<char*> words;
    for (const std::string& word : plan.command) words.push_back(const_cast<char*>(word.c_str()));
    words.push_back(nullptr);
    const int output = open(plan.output.empty() ? "/dev/null" : plan.output.c_str(), O_CREAT | O_WRONLY | O_APPEND | O_CLOEXEC, 0644);
    if (output < 0) throw std::runtime_error("cannot write to " + plan.output);
    const pid_t parent = getpid();
    // From here on there are two of us. fork() returns 0 in the new one, which then becomes the program.
    const pid_t id = fork();
    if (id < 0) throw std::runtime_error(std::string("cannot start a program: ") + std::strerror(errno));
    if (id == 0) {
        setpgid(0, 0);                             // Ctrl+C in the terminal only reaches us, and we decide what to do
#ifdef __linux__
        prctl(PR_SET_PDEATHSIG, SIGINT);           // if we crash, it finishes what it does and stops
        if (getppid() != parent) _exit(1);
#else
        (void)parent;
#endif
        std::signal(SIGINT, SIG_DFL);
        std::signal(SIGTERM, SIG_DFL);
        std::signal(SIGHUP, SIG_IGN);
        const int nothing = open("/dev/null", O_RDONLY);
        dup2(nothing, 0);
        dup2(output, 1);
        dup2(output, 2);
        if (lock >= 0) fcntl(lock, F_SETFD, 0);    // the program inherits the lock
        if (plan.gentle && nice(10) == -1) {}      // no harm if that is not allowed
        if (!plan.folder.empty() && chdir(plan.folder.c_str()) != 0) _exit(127);
        for (const auto& [key, value] : plan.environment) setenv(key.c_str(), value.c_str(), 1);
        execvp(words[0], words.data());
        _exit(127);                                // only when the program does not exist
    }
    setpgid(id, id);                               // both do it, because either can be first
    close(output);
    if (lock >= 0) close(lock);
    id_ = id;
    code_ = 0;
    started_ = now();
    return true;
}

bool Program::running() {
    if (!id_) return false;
    int status = 0;
    const pid_t done = waitpid(id_, &status, WNOHANG);
    if (done == 0 || (done < 0 && errno == EINTR)) return true;
    code_ = done < 0 ? 1 : WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
    id_ = 0;
    return false;
}

// A minus means the whole group: a script and everything it started.
void Program::askToStop() { if (id_) kill(-id_, SIGINT); }

void Program::stopNow() {
    if (!id_) return;
    kill(-id_, SIGKILL);
    int status = 0;
    while (waitpid(id_, &status, 0) < 0 && errno == EINTR) {}
    id_ = 0;
    code_ = 128 + SIGKILL;
}
#endif
