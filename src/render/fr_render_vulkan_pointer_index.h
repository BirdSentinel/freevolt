#pragma once
#include <cstdint>
#include <vector>
#include <utility>
namespace fr {
// Frame-local identities without frame-local node allocations. Values never
// survive clear(), even when an allocator reuses an object's address.
class PointerIndex {
    struct Slot {
        const void* key = nullptr;
        uint32_t value = 0, epoch = 0;
    };
    std::vector<Slot> slots;
    uint32_t epoch = 1;
    size_t count = 0;
    size_t hash(const void* key) const {
        uintptr_t x = reinterpret_cast<uintptr_t>(key);
        x >>= 3;
        x ^= x >> 16;
        x *= 0x7feb352dU;
        x ^= x >> 15;
        return size_t(x) & (slots.size() - 1);
    }
    void grow() {
        auto previous = std::move(slots);
        slots.resize(previous.empty() ? 1024 : previous.size() * 2);
        count = 0;
        for (const auto& slot : previous)
            if (slot.epoch == epoch)
                intern(slot.key, slot.value);
    }

  public:
    void clear() {
        count = 0;
        if (++epoch == 0) {
            for (auto& slot : slots)
                slot.epoch = 0;
            epoch = 1;
        }
    }
    std::pair<uint32_t, bool> intern(const void* key, uint32_t value) {
        if (slots.empty() || (count + 1) * 2 >= slots.size())
            grow();
        size_t index = hash(key);
        while (slots[index].epoch == epoch) {
            if (slots[index].key == key)
                return {slots[index].value, false};
            index = (index + 1) & (slots.size() - 1);
        }
        slots[index] = {key, value, epoch};
        ++count;
        return {value, true};
    }
};
} // namespace fr
