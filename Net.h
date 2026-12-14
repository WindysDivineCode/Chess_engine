#ifndef NET_H
#define NET_H

#include <cstdint>
#include <string>

// A two-player TCP link that exchanges short text lines.
// Deliberately includes no system headers, so it is safe next to raylib.h.
class NetLink {
public:
    ~NetLink();
    bool host(int port);                        // Start waiting for a friend.
    bool join(const std::string& ip, int port); // Connect to a host (IPv4 address).
    void send(const std::string& line);
    // Call once per frame. Never waits. Returns true when a line has arrived.
    bool poll(std::string& line);
    bool connected() const { return peer_ >= 0; }
    bool lost() const { return lost_; }

private:
    void drop();
    std::intptr_t listener_ = -1;
    std::intptr_t peer_ = -1;
    bool lost_ = false;
    std::string buffer_;
};

#endif
