#include "websocket.h"

#include <cstdint>
#include <stdexcept>
#include <utility>

WebSocket::WebSocket(const std::string& host, int port, const std::string& path, bool tls) : connection_(host, port, tls) {
    // The key only has to be 16 random bytes in base64.
    static const char* const alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string key;
    for (int i = 0; i < 21; i++) key += alphabet[random_() % 64];
    key += alphabet[(random_() % 4) * 16];
    key += "==";
    const std::string request = "GET " + path + " HTTP/1.1\r\nHost: " + host + ":" + std::to_string(port) +
        "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: " + key + "\r\nSec-WebSocket-Version: 13\r\n\r\n";
    connection_.write(request);
    std::string head;
    char c;
    while (head.size() < 4 || head.compare(head.size() - 4, 4, "\r\n\r\n") != 0) {
        if (!connection_.readExact(&c, 1) || head.size() > 16384) throw std::runtime_error("WebSocket handshake failed");
        head += c;
    }
    if (head.find(" 101") == std::string::npos) throw std::runtime_error("server refused the WebSocket: " + head.substr(0, head.find('\r')));
    ping();   // shows right away whether this server answers pings
}

void WebSocket::sendFrame(int opcode, const std::string& payload) {
    std::string frame;
    frame += static_cast<char>(0x80 | opcode);   // a complete message in one frame
    const uint64_t n = payload.size();
    if (n < 126) {
        frame += static_cast<char>(0x80 | n);
    } else if (n < 65536) {
        frame += static_cast<char>(0x80 | 126);
        for (int shift = 8; shift >= 0; shift -= 8) frame += static_cast<char>(n >> shift & 0xFF);
    } else {
        frame += static_cast<char>(0x80 | 127);
        for (int shift = 56; shift >= 0; shift -= 8) frame += static_cast<char>(n >> shift & 0xFF);
    }
    // Clients must XOR what they send with a random mask.
    char mask[4];
    for (char& m : mask) m = static_cast<char>(random_());
    frame.append(mask, 4);
    for (size_t i = 0; i < payload.size(); i++) frame += static_cast<char>(payload[i] ^ mask[i % 4]);
    connection_.write(frame);
}

void WebSocket::send(const std::string& text) { sendFrame(1, text); }

constexpr std::chrono::seconds kQuiet{25}, kNoAnswer{30};

void WebSocket::ping() {
    pinged_ = Clock::now();
    sendFrame(9, "");
}

void WebSocket::checkAlive() {
    const auto now = Clock::now();
    if (!pinged_) {
        if (now - heard_ > kQuiet) ping();
    } else if (now - *pinged_ > kNoAnswer && !connection_.ready(0)) {
        // Something waiting to be read would be an answer; we were just busy thinking.
        if (answersPings_) throw ConnectionLost("the server went silent");
        pinged_.reset();
        heard_ = now;
    }
}

std::optional<std::string> WebSocket::poll(int milliseconds) {
    checkAlive();
    if (!connection_.ready(milliseconds)) return std::nullopt;
    auto read = [&](void* to, size_t size) {
        if (size && !connection_.readExact(static_cast<char*>(to), size)) throw ConnectionLost("the server closed the connection");
    };
    unsigned char head[2];
    read(head, 2);
    const bool last = head[0] & 0x80;
    const int opcode = head[0] & 0x0F;
    uint64_t n = head[1] & 0x7F;
    if (const size_t extra = n == 126 ? 2 : n == 127 ? 8 : 0) {
        unsigned char bytes[8];
        read(bytes, extra);
        n = 0;
        for (size_t i = 0; i < extra; i++) n = n << 8 | bytes[i];
    }
    if (n > (64u << 20) || partial_.size() + n > (64u << 20)) throw std::runtime_error("WebSocket message too large");
    std::string payload(n, '\0');
    read(payload.data(), n);
    heard_ = Clock::now();
    pinged_.reset();
    if (opcode == 8) throw ConnectionLost("the server closed the connection");
    if (opcode == 9) sendFrame(10, payload);     // ping -> pong
    if (opcode == 10) answersPings_ = true;
    if (opcode >= 8) return std::nullopt;
    partial_ += payload;
    if (!last) return std::nullopt;
    return std::exchange(partial_, {});
}

std::string WebSocket::receive() {
    while (true)
        if (auto message = poll(1000)) return *message;
}
