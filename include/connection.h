// A network connection to a server, encrypted (TLS) or not. The rest of the program
// only sees "write these bytes" and "read this many bytes".
#pragma once
#include <memory>
#include <stdexcept>
#include <string>

// The other side is gone. Trying again may help, unlike with other errors.
struct ConnectionLost : std::runtime_error { using std::runtime_error::runtime_error; };

class Connection {
public:
    // Throws when it cannot connect. With tls the server must prove who it is with a
    // certificate this computer trusts; there is no way to switch that check off.
    Connection(const std::string& host, int port, bool tls);
    ~Connection();
    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;

    void write(const std::string& data);            // sends everything or throws
    bool readExact(char* data, size_t size);        // false when the connection closed or stalled halfway
    bool ready(int milliseconds);                   // is there something to read? waits at most this long

private:
    struct Tls;                                     // OpenSSL's objects, hidden from this header
    int readSome(char* data, int size);
    long long socket_ = -1;
    std::unique_ptr<Tls> tls_;
    std::string buffer_;                            // received but not asked for yet
};

// Sends a form to https://host:port/path and returns the body of the answer.
std::string httpsPost(const std::string& host, int port, const std::string& path, const std::string& form);
// Asks for https://host:port/path and returns the body of the answer.
std::string httpsGet(const std::string& host, int port, const std::string& path);
