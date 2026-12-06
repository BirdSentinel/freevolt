#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <winhttp.h>
#include "network/fr_network_ip_lookup.h"
#include <thread>
#include <vector>
#include <stdexcept>
namespace fr_online {
namespace {
struct HttpHandle {
    HINTERNET value;
    explicit HttpHandle(HINTERNET h) : value(h) {
        if (!h)
            throw std::runtime_error("HTTP handle failed");
    }
    ~HttpHandle() {
        WinHttpCloseHandle(value);
    }
};
std::wstring localAddress() {
    ULONG size = 16384;
    std::vector<unsigned char> data(size);
    ULONG result = ERROR_BUFFER_OVERFLOW;
    for (int attempt = 0; attempt < 3 && result == ERROR_BUFFER_OVERFLOW; ++attempt) {
        data.resize(size);
        result = GetAdaptersAddresses(
            AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER, nullptr,
            reinterpret_cast<IP_ADAPTER_ADDRESSES*>(data.data()), &size);
    }
    if (result != NO_ERROR)
        return L"Unavailable";
    DWORD preferred = 0;
    GetBestInterface(inet_addr("1.1.1.1"), &preferred);
    std::wstring fallback;
    for (auto* adapter = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(data.data()); adapter;
         adapter = adapter->Next) {
        if (adapter->OperStatus != IfOperStatusUp || adapter->IfType == IF_TYPE_SOFTWARE_LOOPBACK)
            continue;
        for (auto* a = adapter->FirstUnicastAddress; a; a = a->Next) {
            if (a->Address.lpSockaddr->sa_family != AF_INET)
                continue;
            wchar_t text[INET_ADDRSTRLEN]{};
            auto* addr = reinterpret_cast<sockaddr_in*>(a->Address.lpSockaddr);
            if (!InetNtopW(AF_INET, &addr->sin_addr, text, INET_ADDRSTRLEN))
                continue;
            if (adapter->IfIndex == preferred)
                return text;
            if (fallback.empty())
                fallback = text;
        }
    }
    return fallback.empty() ? L"Unavailable" : fallback;
}
std::wstring publicAddress() {
    HttpHandle session(WinHttpOpen(L"Free-Volt/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                   WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    WinHttpSetTimeouts(session.value, 4000, 4000, 4000, 4000);
    HttpHandle connection(WinHttpConnect(session.value, L"ifconfig.me", INTERNET_DEFAULT_HTTPS_PORT, 0));
    HttpHandle request(WinHttpOpenRequest(connection.value, L"GET", L"/ip", nullptr, WINHTTP_NO_REFERER,
                                          WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
    if (!WinHttpSendRequest(request.value, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0,
                            0) ||
        !WinHttpReceiveResponse(request.value, nullptr))
        throw std::runtime_error("IP request failed");
    DWORD status = 0, size = sizeof(status);
    if (!WinHttpQueryHeaders(request.value, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX) ||
        status != 200)
        throw std::runtime_error("IP service unavailable");
    std::string body;
    char buffer[128];
    DWORD read = 0;
    do {
        if (!WinHttpReadData(request.value, buffer, sizeof(buffer), &read))
            throw std::runtime_error("IP read failed");
        body.append(buffer, read);
        if (body.size() > 128)
            throw std::runtime_error("Invalid IP response");
    } while (read);
    const auto first = body.find_first_not_of(" \r\n\t"), last = body.find_last_not_of(" \r\n\t");
    if (first == std::string::npos)
        throw std::runtime_error("Empty IP response");
    body = body.substr(first, last - first + 1);
    IN6_ADDR ipv6{};
    IN_ADDR ipv4{};
    if (InetPtonA(AF_INET, body.c_str(), &ipv4) != 1 && InetPtonA(AF_INET6, body.c_str(), &ipv6) != 1)
        throw std::runtime_error("Invalid IP response");
    return std::wstring(body.begin(), body.end());
}
} // namespace
std::shared_ptr<IpLookup> lookupIpAddresses() {
    auto result = std::make_shared<IpLookup>();
    std::thread([result] {
        try {
            auto local = localAddress();
            std::lock_guard<std::mutex> guard(result->mutex);
            result->local = local;
        } catch (...) {
            std::lock_guard<std::mutex> guard(result->mutex);
            result->local = L"Unavailable";
        }
        std::wstring address;
        try {
            address = publicAddress();
        } catch (...) {
            address = L"Unavailable (request failed)";
        }
        std::lock_guard<std::mutex> guard(result->mutex);
        result->publicAddress = address;
    }).detach();
    return result;
}
} // namespace fr_online
