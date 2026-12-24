// Minimal WebSocket client (RFC 6455) over plain TCP. No TLS: it is meant for a
// Showdown server on this machine.
#pragma once
#include <random>
#include <string>

class WebSocket {
public:
    WebSocket(const std::string& host, int port, const std::string& path);
    ~WebSocket();
    WebSocket(const WebSocket&) = delete;
    WebSocket& operator=(const WebSocket&) = delete;

    void send(const std::string& text);
    // Waits for the next text message. Returns false when the connection closed.
    bool receive(std::string& out);

private:
    void sendFrame(int opcode, const std::string& payload);
    void writeAll(const char* data, size_t size);
    bool readExact(char* data, size_t size);
    long long socket_ = -1;
    std::string buffer_;
    std::mt19937 random_{std::random_device{}()};
};
