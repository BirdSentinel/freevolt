#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include "network/fr_network_lan.h"
#include "network/fr_network_protocol.h"
#include <algorithm>
#include <map>
#include <random>
namespace fr_net {
namespace {
constexpr unsigned Magic = 0x4e4c5646, DiscoveryVersion = 1;
constexpr size_t MaxPacket = 512, MaxRooms = 128;
struct Link { unsigned address, mask; };
std::vector<Link> links() {
    ULONG size = 16384, result = ERROR_BUFFER_OVERFLOW;
    std::vector<unsigned char> data;
    for (int attempt = 0; attempt < 3 && result == ERROR_BUFFER_OVERFLOW; ++attempt) {
        data.resize(size);
        result = GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST |
            GAA_FLAG_SKIP_DNS_SERVER, nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES*>(data.data()), &size);
    }
    std::vector<Link> out{{0x7f000001, 0xff000000}};
    if (result != NO_ERROR) return out;
    for (auto* a = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(data.data()); a; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK ||
            a->IfType == IF_TYPE_TUNNEL || a->IfType == IF_TYPE_PPP) continue;
        for (auto* u = a->FirstUnicastAddress; u; u = u->Next) {
            if (u->Address.lpSockaddr->sa_family != AF_INET || u->OnLinkPrefixLength < 1 ||
                u->OnLinkPrefixLength > 30) continue;
            const auto ip = ntohl(reinterpret_cast<sockaddr_in*>(u->Address.lpSockaddr)->sin_addr.s_addr);
            out.push_back({ip, 0xffffffffu << (32 - u->OnLinkPrefixLength)});
        }
    }
    return out;
}
bool onLink(unsigned ip, const std::vector<Link>& networks) {
    for (const auto& link : networks)
        if ((ip & link.mask) == (link.address & link.mask) &&
            (ip & ~link.mask) && (ip | link.mask) != 0xffffffffu) return true;
    return false;
}
Writer packet(unsigned type, unsigned nonce) {
    Writer w;
    w.u32(Magic); w.u32(DiscoveryVersion); w.u32(Protocol); w.u32(type); w.u32(nonce);
    return w;
}
std::string clean(std::string text, size_t limit) {
    if (text.size() > limit) text.resize(limit);
    for (auto& c : text) if (static_cast<unsigned char>(c) < 32 || c == 127) c = ' ';
    return text;
}
}
struct LanDiscovery::Impl {
    SOCKET socket = INVALID_SOCKET;
    bool wsa = false, hosting = false;
    unsigned nonce = 0;
    std::uint64_t instance = 0;
    ULONGLONG nextQuery = 0, nextLinks = 0;
    std::vector<Link> networks;
    std::map<std::uint64_t, std::pair<LanGame, ULONGLONG>> found;
    std::map<unsigned, ULONGLONG> replies;
    std::vector<LanGame> rooms;
    std::string failure;
    LanGame advertised;
    void close() {
        if (socket != INVALID_SOCKET) closesocket(socket);
        socket = INVALID_SOCKET;
        if (wsa) WSACleanup();
        wsa = false;
        found.clear(); rooms.clear(); replies.clear(); networks.clear();
        nextLinks = nextQuery = 0;
    }
    bool open(bool host) {
        close(); failure.clear(); hosting = host;
        instance = (std::uint64_t(std::random_device{}()) << 32) | std::random_device{}();
        WSADATA data{};
        if (WSAStartup(MAKEWORD(2, 2), &data)) { failure = "LAN networking unavailable"; return false; }
        wsa = true;
        socket = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (socket == INVALID_SOCKET) { failure = "Cannot open LAN discovery socket"; return false; }
        BOOL yes = TRUE;
        if (host) setsockopt(socket, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<char*>(&yes), sizeof(yes));
        else setsockopt(socket, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<char*>(&yes), sizeof(yes));
        DWORD ttl = 1;
        setsockopt(socket, IPPROTO_IP, IP_TTL, reinterpret_cast<char*>(&ttl), sizeof(ttl));
        sockaddr_in local{};
        local.sin_family = AF_INET;
        local.sin_port = htons(host ? LanDiscoveryPort : 0);
        u_long nonblocking = 1;
        if (bind(socket, reinterpret_cast<sockaddr*>(&local), sizeof(local)) ||
            ioctlsocket(socket, FIONBIO, &nonblocking)) {
            failure = host ? "LAN discovery port 1998 is unavailable" : "Cannot start LAN search";
            close(); return false;
        }
        return true;
    }
    void send(const Writer& w, const sockaddr_in& destination) {
        sendto(socket, reinterpret_cast<const char*>(w.data.data()), int(w.data.size()), 0,
            reinterpret_cast<const sockaddr*>(&destination), sizeof(destination));
    }
};
LanDiscovery::LanDiscovery() : p(new Impl) {}
LanDiscovery::~LanDiscovery() { p->close(); }
void LanDiscovery::stop() { p->close(); p->failure.clear(); }
const std::vector<LanGame>& LanDiscovery::games() const { return p->rooms; }
const std::string& LanDiscovery::error() const { return p->failure; }
void LanDiscovery::advertise(const LanGame& game) {
    if (p->socket == INVALID_SOCKET && p->failure.empty()) p->open(true);
    p->advertised = game;
    poll();
}
void LanDiscovery::search() {
    if (!p->open(false)) return;
    p->nonce = std::random_device{}();
    poll();
}
void LanDiscovery::poll() {
    if (p->socket == INVALID_SOCKET) return;
    const auto now = GetTickCount64();
    if (now >= p->nextLinks) { p->networks = links(); p->nextLinks = now + 5000; }
    if (!p->hosting && now >= p->nextQuery) {
        auto query = packet(1, p->nonce);
        for (const auto& link : p->networks) {
            sockaddr_in target{};
            target.sin_family = AF_INET; target.sin_port = htons(LanDiscoveryPort);
            target.sin_addr.s_addr = htonl(link.address == 0x7f000001 ? link.address : link.address | ~link.mask);
            p->send(query, target);
        }
        p->nextQuery = now + 2000;
    }
    // Bound per-frame work even on a noisy LAN. Packets never name a connection endpoint:
    // only the validated source address can become a join target.
    for (int i = 0; i < 64; ++i) {
        char bytes[MaxPacket]; sockaddr_in from{}; int length = sizeof(from);
        const int count = recvfrom(p->socket, bytes, sizeof(bytes), 0, reinterpret_cast<sockaddr*>(&from), &length);
        if (count < 0) {
            if (WSAGetLastError() == WSAEMSGSIZE) continue;
            break;
        }
        const unsigned ip = ntohl(from.sin_addr.s_addr);
        if (!onLink(ip, p->networks)) continue;
        try {
            Reader r(bytes, size_t(count));
            if (r.u32() != Magic || r.u32() != DiscoveryVersion || r.u32() != Protocol) continue;
            const auto type = r.u32(), nonce = r.u32();
            if (p->hosting && type == 1) {
                r.end();
                auto previous = p->replies.find(ip);
                if (previous != p->replies.end() && now - previous->second < 200) continue;
                if (p->replies.size() >= 256) p->replies.clear();
                p->replies[ip] = now;
                auto reply = packet(2, nonce);
                const auto& g = p->advertised;
                reply.u32(unsigned(p->instance)); reply.u32(unsigned(p->instance >> 32));
                reply.str(clean(g.host, 64)); reply.str(clean(g.track, 128));
                reply.str(clean(g.mode, 32)); reply.str(clean(g.version, 32));
                reply.u32(g.players); reply.u32(g.capacity);
                reply.u8(g.racing); reply.u8(g.joinable);
                p->send(reply, from);
            } else if (!p->hosting && type == 2 && nonce == p->nonce && ntohs(from.sin_port) == LanDiscoveryPort) {
                LanGame game;
                game.id = r.u32(); game.id |= std::uint64_t(r.u32()) << 32;
                game.host = clean(r.str(64), 64); game.track = clean(r.str(128), 128);
                game.mode = clean(r.str(32), 32); game.version = clean(r.str(32), 32);
                game.players = r.u32(); game.capacity = r.u32();
                const auto racing = r.u8(), joinable = r.u8(); r.end();
                if (game.host.empty() || game.track.empty() || game.mode.empty() || !game.capacity ||
                    game.capacity > MaxPlayers || game.players > game.capacity || racing > 1 || joinable > 1) continue;
                game.racing = racing != 0; game.joinable = joinable != 0;
                char address[INET_ADDRSTRLEN]{};
                if (!InetNtopA(AF_INET, &from.sin_addr, address, sizeof(address))) continue;
                game.address = address;
                if (p->found.size() < MaxRooms || p->found.count(game.id)) p->found[game.id] = {game, now};
            }
        } catch (const std::exception&) { /* Ignore malformed or unrelated datagrams. */ }
    }
    p->rooms.clear();
    for (auto it = p->found.begin(); it != p->found.end();) {
        if (now - it->second.second > 6500) it = p->found.erase(it);
        else { p->rooms.push_back(it->second.first); ++it; }
    }
}
}
