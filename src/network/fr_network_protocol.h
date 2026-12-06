#pragma once
#include <cstdint>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>
#include <stdexcept>
namespace fr_net {
constexpr uint32_t Protocol = 17;
constexpr uint32_t DirectoryProtocol = 2;
constexpr unsigned MaxPlayers = 16;
constexpr size_t MaxMessage = 128 * 1024;
struct Writer {
    std::vector<uint8_t> data;
    void u8(uint8_t x) {
        data.push_back(x);
    }
    void u32(uint32_t x) {
        for (int i = 0; i < 4; ++i)
            u8(uint8_t(x >> (i * 8)));
    }
    void f32(float x) {
        uint32_t n;
        std::memcpy(&n, &x, 4);
        u32(n);
    }
    void str(const std::string& x) {
        if (x.size() > 4096)
            throw std::runtime_error("Network string too long");
        u32(uint32_t(x.size()));
        data.insert(data.end(), x.begin(), x.end());
    }
};
struct Reader {
    const uint8_t* data;
    size_t size, pos = 0;
    Reader(const void* p, size_t n) : data(static_cast<const uint8_t*>(p)), size(n) {
        if (n > MaxMessage)
            throw std::runtime_error("Network packet too large");
    }
    uint8_t u8() {
        if (pos >= size)
            throw std::runtime_error("Truncated network packet");
        return data[pos++];
    }
    uint32_t u32() {
        uint32_t n = 0;
        for (int i = 0; i < 4; ++i)
            n |= uint32_t(u8()) << (8 * i);
        return n;
    }
    float f32() {
        auto n = u32();
        float x;
        std::memcpy(&x, &n, 4);
        if (!std::isfinite(x) || std::abs(x) > 1e9f)
            throw std::runtime_error("Invalid network number at byte " + std::to_string(pos - 4));
        return x;
    }
    std::string str(size_t limit = 4096) {
        auto n = u32();
        if (n > limit || n > size - pos)
            throw std::runtime_error("Invalid network string");
        std::string s(reinterpret_cast<const char*>(data + pos), n);
        pos += n;
        for (unsigned char c : s)
            if (c < 32 || c > 126)
                throw std::runtime_error("Invalid network text");
        return s;
    }
    void end() {
        if (pos != size)
            throw std::runtime_error("Unexpected network payload");
    }
};
} // namespace fr_net
