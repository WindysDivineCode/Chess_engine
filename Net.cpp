#include "Net.h"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace {
#ifdef _WIN32
using Socket = SOCKET;
const int sendFlags = 0;
void closeSocket(std::intptr_t s) { closesocket(static_cast<Socket>(s)); }
bool startNetwork() {
    WSADATA data;
    return WSAStartup(MAKEWORD(2, 2), &data) == 0;
}
#else
using Socket = int;
const int sendFlags = MSG_NOSIGNAL;
void closeSocket(std::intptr_t s) { close(static_cast<Socket>(s)); }
bool startNetwork() { return true; }
#endif

// True if reading or accepting on this socket would not block.
bool ready(std::intptr_t s) {
    fd_set set;
    FD_ZERO(&set);
    FD_SET(static_cast<Socket>(s), &set);
    timeval noWait = {0, 0};
    return select(static_cast<int>(s) + 1, &set, nullptr, nullptr, &noWait) > 0;
}

sockaddr_in makeAddress(int port) {
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<unsigned short>(port));
    return address;
}
}

NetLink::~NetLink() {
    if (peer_ >= 0) closeSocket(peer_);
    if (listener_ >= 0) closeSocket(listener_);
}

bool NetLink::host(int port) {
    if (!startNetwork()) return false;
    listener_ = static_cast<std::intptr_t>(socket(AF_INET, SOCK_STREAM, 0));
    if (listener_ < 0) return false;
    sockaddr_in address = makeAddress(port);
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    // Listen on every local interface so another machine can connect to this host.
    return bind(static_cast<Socket>(listener_),
                reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0 &&
           listen(static_cast<Socket>(listener_), 1) == 0;
}

bool NetLink::join(const std::string& address, int port) {
    if (!startNetwork()) return false;
    // Accepts an IPv4 address or a server name such as chess.example.com.
    addrinfo hints = {};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* found = nullptr;
    if (getaddrinfo(address.c_str(), std::to_string(port).c_str(), &hints, &found) != 0)
        return false;
    peer_ = static_cast<std::intptr_t>(socket(AF_INET, SOCK_STREAM, 0));
    const bool ok = peer_ >= 0 &&
        connect(static_cast<Socket>(peer_), found->ai_addr,
                static_cast<int>(found->ai_addrlen)) == 0;
    freeaddrinfo(found);
    if (!ok && peer_ >= 0) {
        closeSocket(peer_);
        peer_ = -1;
    }
    return ok;
}

void NetLink::drop() {
    if (peer_ >= 0) closeSocket(peer_);
    peer_ = -1;
    lost_ = true;
}

void NetLink::send(const std::string& line) {
    if (peer_ < 0) return;
    // Newline-delimited messages let poll() reconstruct messages across TCP packets.
    const std::string data = line + "\n";
    std::size_t sent = 0;
    while (sent < data.size()) {
        const int n = static_cast<int>(::send(static_cast<Socket>(peer_), data.data() + sent,
                                              static_cast<int>(data.size() - sent), sendFlags));
        if (n <= 0) { drop(); return; }
        sent += static_cast<std::size_t>(n);
    }
}

bool NetLink::poll(std::string& line) {
    // The host picks up the friend's connection here.
    if (peer_ < 0 && !lost_ && listener_ >= 0 && ready(listener_))
        peer_ = static_cast<std::intptr_t>(
            accept(static_cast<Socket>(listener_), nullptr, nullptr));

    if (peer_ >= 0 && ready(peer_)) {
        char chunk[128];
        const int n = static_cast<int>(recv(static_cast<Socket>(peer_), chunk, sizeof(chunk), 0));
        if (n <= 0) drop();
        else buffer_.append(chunk, static_cast<std::size_t>(n));
        // Bound memory use if a peer sends an oversized or unterminated message.
        if (buffer_.size() > 1024) { buffer_.clear(); drop(); }
    }

    // TCP may split or merge messages, so hand out one complete line at a time.
    const std::size_t end = buffer_.find('\n');
    if (end == std::string::npos) return false;
    line = buffer_.substr(0, end);
    buffer_.erase(0, end + 1);
    return true;
}
