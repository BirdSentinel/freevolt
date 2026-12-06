#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
namespace fr_net {
inline constexpr uint16_t GamePort = 1997;
bool validAddress(const std::string& address);
using Connection = uint32_t;
struct Event {
    enum Kind { Connected, Disconnected, Message } kind;
    Connection connection;
    std::vector<uint8_t> data;
    std::string detail;
};
class Transport {
  public:
    Transport();
    ~Transport();
    Transport(const Transport&) = delete;
    Transport& operator=(const Transport&) = delete;
    void initialize(const std::string& identity);
    void listen();
    Connection connect(const std::string& address);
    std::vector<Event> poll();
    bool send(Connection, const void*, size_t, bool reliable);
    void close(Connection, const char* reason);
    void shutdown();
    int ping(Connection) const;

  private:
    struct Impl;
    std::unique_ptr<Impl> p;
};
} // namespace fr_net
