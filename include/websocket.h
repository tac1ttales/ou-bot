// Minimal WebSocket client (RFC 6455) on top of a Connection.
#pragma once
#include <random>
#include <string>

#include "connection.h"

class WebSocket {
public:
    WebSocket(const std::string& host, int port, const std::string& path, bool tls = false);

    void send(const std::string& text);
    // Waits for the next text message. Returns false when the connection closed.
    bool receive(std::string& out);
    // True when a message has started to arrive. Waits at most this long.
    bool ready(int milliseconds) { return connection_.ready(milliseconds); }

private:
    void sendFrame(int opcode, const std::string& payload);
    Connection connection_;
    std::mt19937 random_{std::random_device{}()};
};
