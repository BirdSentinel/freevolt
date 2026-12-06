#pragma once
#pragma push_macro("bool")
#undef bool
#include <memory>
#include <cstdint>
#include <string>
#include <vector>
namespace fr_net {
constexpr unsigned LanDiscoveryPort = 1998;
struct LanGame {
    std::uint64_t id = 0;
    std::string address, host, track, mode, version;
    unsigned players = 0, capacity = 0;
    bool racing = false, joinable = false;
};
// IPv4 link-local discovery; no directory, DNS, or Internet lookup.
class LanDiscovery {
public:
    LanDiscovery();
    ~LanDiscovery();
    void advertise(const LanGame& game);
    void search();
    void poll();
    void stop();
    const std::vector<LanGame>& games() const;
    const std::string& error() const;
private:
    struct Impl;
    std::unique_ptr<Impl> p;
};
}
#pragma pop_macro("bool")
