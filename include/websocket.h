// Minimal WebSocket client (RFC 6455) on top of a Connection.
#pragma once
#include <chrono>
#include <optional>
#include <random>
#include <string>

#include "connection.h"

class WebSocket {
public:
    WebSocket(const std::string& host, int port, const std::string& path, bool tls = false);

    void send(const std::string& text);
    // The next text message, or nothing when none arrives within this time. Throws ConnectionLost
    // when the connection closed, and also when it went dead without closing: a laptop that slept
    // or a router that forgot us. To notice that, it pings the server whenever it is quiet.
    std::optional<std::string> poll(int milliseconds);
    // Waits for the next text message, however long it takes.
    std::string receive();

private:
    using Clock = std::chrono::steady_clock;
    void sendFrame(int opcode, const std::string& payload);
    void ping();
    void checkAlive();
    Connection connection_;
    std::string partial_;                        // the frames so far of a message sent in pieces
    Clock::time_point heard_ = Clock::now();     // when the server last sent anything
    std::optional<Clock::time_point> pinged_;    // since when we wait for an answer
    bool answersPings_ = false;
    std::mt19937 random_{std::random_device{}()};
};
