#include "login.h"

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

#include "connection.h"
#include "json.h"

#ifdef _WIN32
#include <windows.h>
// Switches the terminal's habit of showing what is typed off, and back on at the end.
struct HiddenTyping {
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    DWORD before = 0;
    HiddenTyping() { if (GetConsoleMode(in, &before)) SetConsoleMode(in, before & ~static_cast<DWORD>(ENABLE_ECHO_INPUT)); }
    ~HiddenTyping() { if (before) SetConsoleMode(in, before); }
};
#else
#include <csignal>
#include <termios.h>
#include <unistd.h>
static termios before;
// Ctrl+C at the prompt must not leave a terminal behind that hides what you type.
static void restoreAndQuit(int) {
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &before);
    _exit(130);
}
struct HiddenTyping {
    bool terminal = tcgetattr(STDIN_FILENO, &before) == 0;
    HiddenTyping() {
        if (terminal) std::signal(SIGINT, restoreAndQuit);
        termios hidden = before;
        hidden.c_lflag &= ~static_cast<tcflag_t>(ECHO);
        if (terminal) tcsetattr(STDIN_FILENO, TCSAFLUSH, &hidden);
    }
    ~HiddenTyping() {
        if (!terminal) return;
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &before);
        std::signal(SIGINT, SIG_DFL);
    }
};
#endif

std::string askPassword(const std::string& account) {
    if (const char* fromEnvironment = std::getenv("SHOWDOWN_PASSWORD")) return fromEnvironment;
    std::printf("Showdown password for %s (nothing shows while you type): ", account.c_str());
    std::fflush(stdout);
    std::string password;
    {
        HiddenTyping hidden;
        std::getline(std::cin, password);
    }
    std::printf("\n");
    if (password.empty()) throw std::runtime_error("no password given");
    return password;
}

// Forms only allow letters, digits and a few signs; everything else is written as %XX.
static std::string formEncode(const std::string& text) {
    std::string out;
    for (const unsigned char c : text) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.') {
            out += static_cast<char>(c);
        } else {
            char code[4];
            std::snprintf(code, sizeof code, "%%%02X", c);
            out += code;
        }
    }
    return out;
}

std::string getAssertion(const std::string& host, int port, const std::string& name, const std::string& password, const std::string& challenge) {
    const std::string body = httpsPost(host, port, "/api/login", "name=" + formEncode(name) + "&pass=" + formEncode(password) + "&challstr=" + formEncode(challenge));
    // The answer is a ']' followed by JSON.
    if (body.empty() || body[0] != ']') throw std::runtime_error("the login server sent something unexpected");
    const Json answer = Json::parse(body.substr(1));
    const std::string assertion = answer["assertion"].asString();
    if (!answer["actionsuccess"].asBool()) {
        const std::string& reason = answer["actionerror"].asString();
        throw std::runtime_error("login refused: " + (reason.empty() ? "wrong name or password" : reason));
    }
    // Two semicolons in front mean that the rest is an error message.
    if (assertion.empty() || assertion.rfind(";;", 0) == 0) throw std::runtime_error("login refused: " + (assertion.size() > 2 ? assertion.substr(2) : "no reason given"));
    return assertion;
}
