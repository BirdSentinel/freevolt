#pragma once
#include <array>
#include <chrono>
#include <cstdlib>
#include <cstdio>
#include <string>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#define FR_PROFILE_UNDEF_LEAN
#endif
#include <Windows.h>
#ifdef FR_PROFILE_UNDEF_LEAN
#undef WIN32_LEAN_AND_MEAN
#undef FR_PROFILE_UNDEF_LEAN
#endif
#endif
namespace fr {
// Optional phase timings. No clock reads unless detail or spike tracing is enabled.
template <size_t N> class CpuProfile {
    using Clock = std::chrono::steady_clock;
    double spikeMs = [] {
        const char* value = std::getenv("FREEVOLT_PROFILE_SPIKE_MS");
        const double parsed = value ? std::strtod(value, nullptr) : 0;
        return parsed > 0 ? parsed : 0;
    }();
    bool enabled = std::getenv("FREEVOLT_PROFILE_DETAIL") != nullptr || spikeMs > 0;
    bool threadTracing = spikeMs > 0 && std::getenv("FREEVOLT_PROFILE_THREAD_TIME") != nullptr;
    struct ThreadTime {
        unsigned long long ticks = 0, cycles = 0;
        bool valid = false;
    };
    static ThreadTime readThreadTime() {
        ThreadTime result;
#ifdef _WIN32
        FILETIME created{}, exited{}, kernel{}, user{};
        const auto thread = GetCurrentThread();
        result.valid = GetThreadTimes(thread, &created, &exited, &kernel, &user) &&
                       QueryThreadCycleTime(thread, &result.cycles);
        result.ticks = (static_cast<unsigned long long>(kernel.dwHighDateTime) << 32) + kernel.dwLowDateTime +
                       (static_cast<unsigned long long>(user.dwHighDateTime) << 32) + user.dwLowDateTime;
#endif
        return result;
    }
    const char* label;
    std::array<const char*, N> names;
    std::array<double, N> sums{};
    std::array<double, N> current{};
    std::array<double, N> currentCpu{};
    std::array<unsigned long long, N> currentCycles{};
    ThreadTime previousThread;
    bool threadValid = false;
    Clock::time_point previous;
    unsigned samples = 0;
    unsigned long long totalSamples = 0;

  public:
    CpuProfile(const char* label, std::array<const char*, N> names) : label(label), names(names) {}
    void begin() {
        if (enabled) {
            if (spikeMs > 0) current = {};
            if (threadTracing) {
                currentCpu = {}; currentCycles = {};
                previousThread = readThreadTime();
                threadValid = previousThread.valid;
            }
            previous = Clock::now();
        }
    }
    void mark(size_t stage) {
        if (enabled) {
            auto now = Clock::now();
            const double elapsed = std::chrono::duration<double, std::milli>(now - previous).count();
            sums[stage] += elapsed;
            if (spikeMs > 0) current[stage] += elapsed;
            if (threadTracing) {
                const auto thread = readThreadTime();
                threadValid = threadValid && thread.valid;
                if (threadValid) {
                    currentCpu[stage] += double(thread.ticks - previousThread.ticks) / 10000.0;
                    currentCycles[stage] += thread.cycles - previousThread.cycles;
                }
                previousThread = thread;
            }
            previous = now;
        }
    }
    void end() {
        if (enabled && spikeMs > 0) {
            ++totalSamples;
            double elapsed = 0;
            for (double value : current) elapsed += value;
            if (elapsed >= spikeMs) {
                // A sample is one invocation of this profiler, not a global
                // frame ID: split views and physics steps can call it more often.
                char summary[96];
                std::snprintf(summary, sizeof(summary), " sample=%llu total=%.4f", totalSamples, elapsed);
                std::string line = std::string("CPU_SPIKE ") + label + summary;
                for (size_t i = 0; i < N; ++i) {
                    char value[64];
                    std::snprintf(value, sizeof(value), "=%.4f", current[i]);
                    line += " "; line += names[i]; line += value;
                }
                if (threadTracing && threadValid) {
                    double cpu = 0;
                    unsigned long long cycles = 0;
                    for (size_t i = 0; i < N; ++i) { cpu += currentCpu[i]; cycles += currentCycles[i]; }
                    char value[96];
                    // Windows thread-time accounting can be coarser than a
                    // frame. Zero ticks do not mean zero work; retain cycles
                    // for each phase rather than converting them using a CPU
                    // frequency that may change under load.
                    std::snprintf(value, sizeof(value), " threadMsQuantized=%.4f threadCycles=%llu", cpu, cycles);
                    line += value;
                    for (size_t i = 0; i < N; ++i) {
                        std::snprintf(value, sizeof(value), "Cycles=%llu", currentCycles[i]);
                        line += " "; line += names[i]; line += value;
                    }
                }
                line += " ms\n";
                std::fputs(line.c_str(), stdout);
            }
        }
        if (enabled && ++samples == 600) {
            // Audio and rendering can report concurrently. Submit a whole line
            // in one stdio call so their fields cannot interleave.
            std::string line = std::string("CPU_DETAIL ") + label;
            for (size_t i = 0; i < N; ++i) {
                char value[64];
                std::snprintf(value, sizeof(value), "=%.4f", sums[i] / samples);
                line += " ";
                line += names[i];
                line += value;
            }
            line += " ms/frame\n";
            std::fputs(line.c_str(), stdout);
            sums = {};
            samples = 0;
        }
    }
};
} // namespace fr
