#include "connection.h"

#include <algorithm>
#include <csignal>
#include <cstring>
#include <stdexcept>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
static void closeSocket(long long s) { closesocket(static_cast<SOCKET>(s)); }
static void startNetwork() { static WSADATA data; static int once = WSAStartup(MAKEWORD(2, 2), &data); (void)once; }
static int waitSocket(long long s, int ms) { WSAPOLLFD p{static_cast<SOCKET>(s), POLLIN, 0}; return WSAPoll(&p, 1, ms); }
constexpr int kSendFlags = 0;
#else
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
static void closeSocket(long long s) { ::close(static_cast<int>(s)); }
static void startNetwork() {}
static int waitSocket(long long s, int ms) { pollfd p{static_cast<int>(s), POLLIN, 0}; return ::poll(&p, 1, ms); }
#ifdef MSG_NOSIGNAL
constexpr int kSendFlags = MSG_NOSIGNAL;   // report a closed connection as an error, not a signal
#else
constexpr int kSendFlags = 0;
#endif
#endif

#ifdef OUBOT_TLS
#include <openssl/err.h>
#include <openssl/ssl.h>
struct Connection::Tls {
    SSL_CTX* context = nullptr;
    SSL* ssl = nullptr;
    ~Tls() {
        if (ssl) SSL_free(ssl);
        if (context) SSL_CTX_free(context);
    }
};
#else
struct Connection::Tls {};
#endif

Connection::Connection(const std::string& host, int port, bool tls) {
    startNetwork();
#ifndef OUBOT_TLS
    if (tls) throw std::runtime_error("this build has no encryption. Install OpenSSL (sudo apt install libssl-dev), then run cmake and build again");
#endif
    addrinfo hints{}, *list = nullptr;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &list) != 0) throw std::runtime_error("cannot resolve " + host);
    for (addrinfo* a = list; a && socket_ < 0; a = a->ai_next) {
        const long long s = static_cast<long long>(::socket(a->ai_family, a->ai_socktype, a->ai_protocol));
        if (s < 0) continue;
        if (::connect(s, a->ai_addr, static_cast<int>(a->ai_addrlen)) == 0) socket_ = s;
        else closeSocket(s);
    }
    freeaddrinfo(list);
    if (socket_ < 0) throw std::runtime_error("cannot connect to " + host + ":" + std::to_string(port) + ". Is the Showdown server running?");
    int on = 1;
    setsockopt(socket_, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&on), sizeof on);

#ifdef OUBOT_TLS
    if (tls) {
#ifndef _WIN32
        std::signal(SIGPIPE, SIG_IGN);   // OpenSSL writes without MSG_NOSIGNAL
#endif
        tls_ = std::make_unique<Tls>();
        tls_->context = SSL_CTX_new(TLS_client_method());
        if (tls_->context) tls_->ssl = SSL_new(tls_->context);
        bool ok = tls_->ssl != nullptr;
        if (ok) {
            SSL_CTX_set_min_proto_version(tls_->context, TLS1_2_VERSION);
            SSL_CTX_set_default_verify_paths(tls_->context);      // the certificates this computer trusts
            SSL_set_verify(tls_->ssl, SSL_VERIFY_PEER, nullptr);  // refuse a server without a valid one
            ok = SSL_set1_host(tls_->ssl, host.c_str()) == 1      // and one that belongs to another name
                 && SSL_set_tlsext_host_name(tls_->ssl, host.c_str()) == 1
                 && SSL_set_fd(tls_->ssl, static_cast<int>(socket_)) == 1 && SSL_connect(tls_->ssl) == 1;
        }
        if (!ok) {
            const long verify = tls_->ssl ? SSL_get_verify_result(tls_->ssl) : X509_V_OK;
            tls_.reset();
            closeSocket(socket_);
            throw std::runtime_error("no safe connection to " + host + (verify == X509_V_OK ? "" : std::string(": ") + X509_verify_cert_error_string(verify)));
        }
    }
#endif
}

Connection::~Connection() {
    tls_.reset();
    if (socket_ >= 0) closeSocket(socket_);
}

void Connection::write(const std::string& data) {
    size_t sent = 0;
    while (sent < data.size()) {
        const int left = static_cast<int>(std::min<size_t>(data.size() - sent, 1 << 20));
#ifdef OUBOT_TLS
        const int n = tls_ ? SSL_write(tls_->ssl, data.data() + sent, left) : static_cast<int>(::send(socket_, data.data() + sent, left, kSendFlags));
#else
        const int n = static_cast<int>(::send(socket_, data.data() + sent, left, kSendFlags));
#endif
        if (n <= 0) throw ConnectionLost("connection lost while sending");
        sent += static_cast<size_t>(n);
    }
}

int Connection::readSome(char* data, int size) {
#ifdef OUBOT_TLS
    if (tls_) return SSL_read(tls_->ssl, data, size);
#endif
    return static_cast<int>(::recv(socket_, data, size, 0));
}

bool Connection::readExact(char* data, size_t size) {
    while (size > 0) {
        if (buffer_.empty()) {
            char chunk[65536];
            const int n = readSome(chunk, sizeof chunk);
            if (n <= 0) return false;
            buffer_.assign(chunk, static_cast<size_t>(n));
        }
        const size_t n = std::min(size, buffer_.size());
        std::memcpy(data, buffer_.data(), n);
        buffer_.erase(0, n);
        data += n;
        size -= n;
    }
    return true;
}

bool Connection::ready(int milliseconds) {
    if (!buffer_.empty()) return true;
#ifdef OUBOT_TLS
    if (tls_ && SSL_pending(tls_->ssl) > 0) return true;   // decrypted, but not handed over yet
#endif
    return waitSocket(socket_, milliseconds) > 0;
}

static std::string httpsAsk(const std::string& host, int port, const std::string& request) {
    Connection connection(host, port, true);
    connection.write(request);
    std::string answer;
    for (char c; answer.size() < (1u << 20) && connection.readExact(&c, 1);) answer += c;
    const size_t body = answer.find("\r\n\r\n");
    if (body == std::string::npos) throw std::runtime_error(host + " sent no answer");
    const std::string status = answer.substr(0, answer.find('\r'));
    if (status.find(" 200") == std::string::npos) throw std::runtime_error(host + " answered: " + status);
    return answer.substr(body + 4);
}

static std::string headers(const std::string& host) { return " HTTP/1.0\r\nHost: " + host + "\r\nUser-Agent: oubot\r\nConnection: close\r\n"; }

std::string httpsPost(const std::string& host, int port, const std::string& path, const std::string& form) {
    return httpsAsk(host, port, "POST " + path + headers(host) + "Content-Type: application/x-www-form-urlencoded\r\nContent-Length: " + std::to_string(form.size()) + "\r\n\r\n" + form);
}

std::string httpsGet(const std::string& host, int port, const std::string& path) { return httpsAsk(host, port, "GET " + path + headers(host) + "\r\n"); }
