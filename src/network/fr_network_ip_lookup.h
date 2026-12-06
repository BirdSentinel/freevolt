#pragma once
#include <memory>
#include <mutex>
#include <string>
namespace fr_online {
struct IpLookup {
    std::mutex mutex;
    std::wstring local = L"Loading...", publicAddress = L"Loading...";
};
std::shared_ptr<IpLookup> lookupIpAddresses();
} // namespace fr_online
