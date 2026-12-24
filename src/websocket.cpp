#include "websocket.h"

#include <cstdint>
#include <stdexcept>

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

bool WebSocket::receive(std::string& out) {
    out.clear();
    while (true) {
        unsigned char head[2];
        if (!connection_.readExact(reinterpret_cast<char*>(head), 2)) return false;
        const bool last = head[0] & 0x80;
        const int opcode = head[0] & 0x0F;
        uint64_t n = head[1] & 0x7F;
        const int extra = n == 126 ? 2 : n == 127 ? 8 : 0;
        if (extra) {
            unsigned char bytes[8];
            if (!connection_.readExact(reinterpret_cast<char*>(bytes), static_cast<size_t>(extra))) return false;
            n = 0;
            for (int i = 0; i < extra; i++) n = n << 8 | bytes[i];
        }
        if (n > (64u << 20)) throw std::runtime_error("WebSocket message too large");
        std::string payload(n, '\0');
        if (n && !connection_.readExact(payload.data(), n)) return false;
        if (opcode == 8) return false;                       // close
        if (opcode == 9) { sendFrame(10, payload); continue; }   // ping -> pong
        if (opcode == 10) continue;
        out += payload;
        if (last) return true;
    }
}
