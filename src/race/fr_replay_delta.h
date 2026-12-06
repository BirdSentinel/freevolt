#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <unordered_map>
#include <vector>

namespace fr_replay_delta {
struct Block { uint64_t key; uint32_t offset, size; };
inline void number(std::vector<char>& out, uint32_t n) {
    do { out.push_back(char((n & 127) | (n >= 128 ? 128 : 0))); n >>= 7; } while (n);
}
inline uint32_t number(const std::vector<char>& in, size_t& pos) {
    uint32_t result = 0;
    for (unsigned shift = 0; shift <= 28; shift += 7) {
        if (pos == in.size()) throw std::runtime_error("Truncated replay delta");
        const auto c = uint8_t(in[pos++]);
        if (shift == 28 && (c & 240)) throw std::runtime_error("Invalid replay delta integer");
        result |= uint32_t(c & 127) << shift;
        if (!(c & 128)) return result;
    }
    throw std::runtime_error("Invalid replay delta integer");
}
// Match semantic records, not byte offsets: inserting an effect must not make
// every subsequent object, pickup and tyre mark appear to have changed.
inline std::vector<char> encode(const std::vector<char>& data, const std::vector<Block>& blocks,
                               const std::vector<char>& base, const std::vector<Block>& oldBlocks,
                               const std::vector<char>& original = {}) {
    std::unordered_map<uint64_t, Block> old;
    for (const auto& b : oldBlocks) old.emplace(b.key, b);
    std::vector<char> out, delta;
    uint32_t copyOffset = 0, copySize = 0, copyMode = 0;
    auto flush = [&] {
        if (copySize) { number(out, (copySize << 2) | copyMode); number(out, copyOffset); copySize = 0; }
    };
    for (const auto& block : blocks) {
        const auto found = old.find(block.key);
        const uint32_t oldSize = found == old.end() ? 0 : (std::min)(block.size, found->second.size);
        const uint32_t oldOffset = oldSize ? found->second.offset : 0;
        const bool same = oldSize == block.size && !memcmp(data.data() + block.offset, base.data() + oldOffset, oldSize);
        const bool unchanged = !same && oldSize == block.size && oldOffset + oldSize <= original.size() &&
            !memcmp(data.data() + block.offset, original.data() + oldOffset, oldSize);
        if (same || unchanged) {
            const uint32_t mode = unchanged ? 2 : 0;
            if (copySize && (copyOffset + copySize != oldOffset || copyMode != mode)) flush();
            if (!copySize) { copyOffset = oldOffset; copyMode = mode; }
            copySize += block.size;
            continue;
        }
        flush();
        if (!(block.size % 4) && !(oldSize % 4)) {
            number(out, (block.size << 2) | 3);
            number(out, oldSize);
            if (oldSize) number(out, oldOffset);
            for (size_t group = 0; group < block.size; group += 128) {
                const auto end = (std::min)(size_t(block.size), group + 128);
                uint32_t mask = 0; delta.clear();
                for (size_t i = group; i < end; i += 4) {
                    uint32_t value = 0, prior = 0;
                    memcpy(&value, data.data() + block.offset + i, 4);
                    if (i < oldSize) memcpy(&prior, base.data() + oldOffset + i, 4);
                    const uint32_t difference = value - prior;
                    if (!difference) continue;
                    mask |= 1u << ((i - group) / 4);
                    number(delta, (difference << 1) ^ (0u - (difference >> 31)));
                }
                number(out, mask);
                out.insert(out.end(), delta.begin(), delta.end());
            }
            continue;
        }
        number(out, (block.size << 2) | 1);
        number(out, oldSize);
        if (oldSize) number(out, oldOffset);
        delta.assign(data.begin() + block.offset, data.begin() + block.offset + block.size);
        for (size_t i = 0; i < oldSize; ++i) delta[i] ^= base[oldOffset + i];
        size_t i = 0;
        while (i < delta.size()) {
            const size_t start = i;
            const bool literal = delta[i] != 0;
            while (i < delta.size() && (delta[i] != 0) == literal) ++i;
            number(out, uint32_t((i - start) << 1) | unsigned(literal));
            if (literal) out.insert(out.end(), delta.begin() + start, delta.begin() + i);
        }
    }
    flush();
    return out;
}
inline std::vector<char> decode(const std::vector<char>& packet, const std::vector<char>& base, size_t size,
                                const std::vector<char>& original = {}) {
    std::vector<char> out;
    out.reserve(size);
    size_t pos = 0;
    while (out.size() < size) {
        const auto command = number(packet, pos), length = command >> 2, mode = command & 3;
        if (!length || length > size - out.size()) throw std::runtime_error("Invalid replay delta length");
        if (mode == 0 || mode == 2) {
            const auto& source = mode == 2 ? original : base;
            const auto offset = number(packet, pos);
            if (offset > source.size() || length > source.size() - offset) throw std::runtime_error("Invalid replay copy");
            out.insert(out.end(), source.begin() + offset, source.begin() + offset + length);
        } else {
            const auto shared = number(packet, pos);
            const auto offset = shared ? number(packet, pos) : 0;
            if (shared > length || offset > base.size() || shared > base.size() - offset)
                throw std::runtime_error("Invalid replay delta reference");
            const size_t start = out.size(), end = start + length;
            if (mode == 3) {
                if (length % 4 || shared % 4) throw std::runtime_error("Invalid replay word delta");
                out.resize(end);
                for (size_t group = 0; group < length; group += 128) {
                    auto mask = number(packet, pos);
                    const auto groupEnd = (std::min)(size_t(length), group + 128);
                    for (size_t i = group; i < groupEnd; i += 4, mask >>= 1) {
                        const auto word = (mask & 1) ? number(packet, pos) : 0;
                        uint32_t value = (word >> 1) ^ (0u - (word & 1)), prior = 0;
                        if (i < shared) memcpy(&prior, base.data() + offset + i, 4);
                        value += prior; memcpy(out.data() + start + i, &value, 4);
                    }
                    if (mask) throw std::runtime_error("Invalid replay word mask");
                }
                continue;
            }
            if (mode != 1) throw std::runtime_error("Invalid replay delta operation");
            while (out.size() < end) {
                const auto run = number(packet, pos), count = run >> 1;
                if (!count || count > end - out.size()) throw std::runtime_error("Invalid replay delta run");
                if (run & 1) {
                    if (count > packet.size() - pos) throw std::runtime_error("Truncated replay delta run");
                    out.insert(out.end(), packet.begin() + pos, packet.begin() + pos + count); pos += count;
                } else out.resize(out.size() + count, 0);
            }
            for (size_t i = 0; i < shared; ++i) out[start + i] ^= base[offset + i];
        }
    }
    if (pos != packet.size()) throw std::runtime_error("Unexpected replay delta data");
    return out;
}
} // namespace fr_replay_delta
