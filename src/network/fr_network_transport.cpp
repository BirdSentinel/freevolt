#include "network/fr_network_transport.h"
#include "network/fr_network_protocol.h"
#include <steam/steamnetworkingsockets.h>
#include <steam/isteamnetworkingutils.h>
#include <set>
#include <algorithm>
#include <stdexcept>
#include <cstdio>
#include <cstdlib>
#include <ws2tcpip.h>
namespace fr_net {
struct Transport::Impl {
    ISteamNetworkingSockets* api = nullptr;
    HSteamNetPollGroup group = 0;
    HSteamListenSocket listenIP = 0;
    bool hosting = false;
    std::set<Connection> connections;
    std::vector<Event> events;
    static Impl* current;
    static void changed(SteamNetConnectionStatusChangedCallback_t* e) {
        auto* p = current;
        if (!p || !p->api)
            return;
        auto c = e->m_hConn;
        if (e->m_info.m_eState == k_ESteamNetworkingConnectionState_Connecting) {
            if (p->connections.count(c))
                return;
            if (!p->hosting || p->connections.size() >= MaxPlayers) {
                p->api->CloseConnection(c, 0, "Room unavailable", false);
                return;
            }
            if (p->api->AcceptConnection(c) != k_EResultOK) {
                p->api->CloseConnection(c, 0, "Accept failed", false);
                return;
            }
            p->connections.insert(c);
            p->api->SetConnectionPollGroup(c, p->group);
        } else if (e->m_info.m_eState == k_ESteamNetworkingConnectionState_Connected) {
            p->events.push_back({Event::Connected, c, {}, {}});
        } else if (e->m_info.m_eState == k_ESteamNetworkingConnectionState_ClosedByPeer ||
                   e->m_info.m_eState == k_ESteamNetworkingConnectionState_ProblemDetectedLocally) {
            if (p->connections.erase(c))
                p->events.push_back({Event::Disconnected, c, {}, e->m_info.m_szEndDebug});
            p->api->CloseConnection(c, 0, nullptr, false);
        }
    }
};
Transport::Impl* Transport::Impl::current = nullptr;
Transport::Transport() : p(new Impl) {}
Transport::~Transport() {
    shutdown();
}
void Transport::initialize(const std::string& name) {
    if (p->api)
        return;
    if (Impl::current)
        throw std::runtime_error("Only one transport per process is supported");
    SteamNetworkingIdentity id{};
    if (!id.SetGenericString(name.c_str()))
        throw std::runtime_error("Invalid network identity");
    SteamDatagramErrMsg err;
    if (!GameNetworkingSockets_Init(&id, err))
        throw std::runtime_error(err);
    p->api = SteamNetworkingSockets();
    Impl::current = p.get();
    p->group = p->api->CreatePollGroup();
    auto* u = SteamNetworkingUtils();
    u->SetGlobalCallback_SteamNetConnectionStatusChanged(Impl::changed);
    if (std::getenv("FREEVOLT_NET_DEBUG"))
        u->SetDebugOutputFunction(k_ESteamNetworkingSocketsDebugOutputType_Verbose,
                                  [](ESteamNetworkingSocketsDebugOutputType, const char* text) {
                                      fprintf(stderr, "GNS: %s\n", text);
                                  });
    u->SetGlobalConfigValueInt32(k_ESteamNetworkingConfig_TimeoutInitial, 12000);
    u->SetGlobalConfigValueInt32(k_ESteamNetworkingConfig_TimeoutConnected, 10000);
    u->SetGlobalConfigValueInt32(k_ESteamNetworkingConfig_SendBufferSize, 512 * 1024);
    if (const char* lag = std::getenv("FREEVOLT_NET_TEST_LAG_MS"))
        u->SetGlobalConfigValueInt32(k_ESteamNetworkingConfig_FakePacketLag_Send,
                                     (std::max)(0, (std::min)(500, atoi(lag))));
    if (const char* loss = std::getenv("FREEVOLT_NET_TEST_LOSS_PERCENT"))
        u->SetGlobalConfigValueFloat(k_ESteamNetworkingConfig_FakePacketLoss_Send,
                                     (std::max)(0.f, (std::min)(20.f, float(atof(loss)))));
}
void Transport::listen() {
    SteamNetworkingIPAddr a{};
    a.Clear();
    a.m_port = GamePort;
    p->listenIP = p->api->CreateListenSocketIP(a, 0, nullptr);
    if (!p->listenIP)
        throw std::runtime_error("Cannot open host UDP port");
    p->hosting = true;
}
bool validAddress(const std::string& address) {
    IN_ADDR ipv4{};
    IN6_ADDR ipv6{};
    if (InetPtonA(AF_INET, address.c_str(), &ipv4) == 1 ||
        InetPtonA(AF_INET6, address.c_str(), &ipv6) == 1)
        return true;
    if (address.empty() || address.size() > 253 ||
        address.find_first_not_of("0123456789.") == std::string::npos)
        return false;
    size_t begin = 0;
    while (begin < address.size()) {
        const auto dot = address.find('.', begin);
        const auto end = dot == std::string::npos ? address.size() : dot;
        if (end == begin || end - begin > 63 || address[begin] == '-' || address[end - 1] == '-')
            return false;
        for (size_t i = begin; i < end; ++i) {
            const char c = address[i];
            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  (c >= '0' && c <= '9') || c == '-'))
                return false;
        }
        begin = end + 1;
    }
    return true;
}
Connection Transport::connect(const std::string& address) {
    if (!validAddress(address))
        throw std::runtime_error("Enter a valid IP address or hostname without a port");
    SteamNetworkingIPAddr a{};
    const std::string endpoint = address.find(':') == std::string::npos ? address : "[" + address + "]";
    if (!a.ParseString(endpoint.c_str())) {
        addrinfo hints{};
        hints.ai_family = AF_UNSPEC;
        hints.ai_socktype = SOCK_DGRAM;
        hints.ai_protocol = IPPROTO_UDP;
        addrinfo* addresses = nullptr;
        if (getaddrinfo(address.c_str(), nullptr, &hints, &addresses) != 0)
            throw std::runtime_error("Could not resolve hostname: " + address);
        bool found = false;
        // Prefer IPv4 when both families exist, while retaining IPv6-only hosts.
        for (int family : {AF_INET, AF_INET6}) {
            for (auto* entry = addresses; entry && !found; entry = entry->ai_next) {
                if (entry->ai_family != family) continue;
                char numeric[INET6_ADDRSTRLEN]{};
                const void* ip = family == AF_INET
                    ? static_cast<const void*>(&reinterpret_cast<sockaddr_in*>(entry->ai_addr)->sin_addr)
                    : static_cast<const void*>(&reinterpret_cast<sockaddr_in6*>(entry->ai_addr)->sin6_addr);
                if (InetNtopA(family, ip, numeric, sizeof(numeric))) {
                    const std::string resolved = family == AF_INET ? numeric : "[" + std::string(numeric) + "]";
                    found = a.ParseString(resolved.c_str());
                }
            }
            if (found) break;
        }
        freeaddrinfo(addresses);
        if (!found) throw std::runtime_error("Hostname has no usable IP address: " + address);
    }
    a.m_port = GamePort;
    auto c = p->api->ConnectByIPAddress(a, 0, nullptr);
    if (!c)
        throw std::runtime_error("Connection failed");
    p->connections.insert(c);
    p->api->SetConnectionPollGroup(c, p->group);
    return c;
}
std::vector<Event> Transport::poll() {
    if (!p->api)
        return {};
    p->api->RunCallbacks();
    SteamNetworkingMessage_t* m[32];
    int count;
    int budget = 256;
    while (budget > 0 && (count = p->api->ReceiveMessagesOnPollGroup(p->group, m, 32)) > 0) {
        budget -= count;
        for (int i = 0; i < count; ++i) {
            auto* msg = m[i];
            if (msg->m_cbSize > 0 && msg->m_cbSize <= MaxMessage)
                p->events.push_back(
                    {Event::Message,
                     msg->m_conn,
                     std::vector<uint8_t>(static_cast<uint8_t*>(msg->m_pData),
                                          static_cast<uint8_t*>(msg->m_pData) + msg->m_cbSize),
                     {}});
            else
                close(msg->m_conn, "Invalid packet size");
            msg->Release();
        }
    }
    std::vector<Event> out;
    out.swap(p->events);
    return out;
}
bool Transport::send(Connection c, const void* data, size_t n, bool reliable) {
    return p->api && n <= MaxMessage &&
           p->api->SendMessageToConnection(c, data, uint32_t(n),
                                           reliable ? k_nSteamNetworkingSend_Reliable
                                                    : k_nSteamNetworkingSend_UnreliableNoDelay,
                                           nullptr) == k_EResultOK;
}
void Transport::close(Connection c, const char* reason) {
    if (p->api) {
        p->api->CloseConnection(c, 0, reason, false);
        if (p->connections.erase(c))
            p->events.push_back({Event::Disconnected, c, {}, reason});
    }
}
void Transport::shutdown() {
    if (!p->api)
        return;
    for (auto c : p->connections)
        p->api->CloseConnection(c, 0, "Leaving", false);
    p->connections.clear();
    if (p->listenIP)
        p->api->CloseListenSocket(p->listenIP);
    p->api->DestroyPollGroup(p->group);
    GameNetworkingSockets_Kill();
    p->api = nullptr;
    p->listenIP = 0;
    p->hosting = false;
    p->events.clear();
    Impl::current = nullptr;
}
int Transport::ping(Connection c) const {
    SteamNetConnectionRealTimeStatus_t s{};
    return p->api && p->api->GetConnectionRealTimeStatus(c, &s, 0, nullptr) == k_EResultOK ? s.m_nPing : -1;
}
} // namespace fr_net
