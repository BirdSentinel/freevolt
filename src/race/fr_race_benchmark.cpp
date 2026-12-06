#include "race/fr_race_benchmark.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>
#include "system/fr_system_engine_headers.h"
#include "race/fr_race_replay.h"
#include "race/fr_race_start_grid.h"
#include "object/fr_object_pickups.h"
#undef bool
extern REPLAY_DATA *ReplayDataStart, *ReplayDataEnd, *ReplayDataPtr;

namespace {
struct PlayerInput { unsigned id; long grid; std::string car, skin, name; };
struct Input {
    std::string hash, track;
    unsigned count = 0, local = 0, type = 0, laps = 0, mirror = 0, reverse = 0, seed = 0, pickups = 0, mode = 0;
    std::vector<PlayerInput> players;
    std::vector<unsigned char> events;
};
Input input;
bool configured = false, installed = false, completed = false;
unsigned finalStamp = 0;
size_t consumedBytes = 0, consumedEvents = 0;
std::map<unsigned, unsigned> installedIds;
uint64_t totalFrames = 0, measuredFrames = 0;
std::chrono::steady_clock::time_point started, measuredStart;
bool warmed = false;
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
unsigned word(const std::vector<unsigned char>& bytes, size_t offset) {
    require(offset + 4 <= bytes.size(), "Truncated benchmark event");
    uint32_t value; memcpy(&value, bytes.data() + offset, 4); return value;
}
size_t eventSize(unsigned kind) {
    switch (kind) {
        case 1: case 2: return 8;
        case 3: case 8: return 16;
        case 4: return 64;
        case 10: return 12;
        default: throw std::runtime_error("Unsupported benchmark event");
    }
}
int hex(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    throw std::runtime_error("Invalid benchmark hex data");
}
}

void FrBenchmarkReplayConfigure(const char* path) {
    require(std::filesystem::file_size(path) <= 16 * 1024 * 1024, "Benchmark input is too large");
    std::ifstream file(path);
    Input parsed;
    std::string magic, encoded, extra;
    file >> magic >> parsed.hash >> std::quoted(parsed.track);
    require(magic == "FVGAUGE1" && parsed.hash.size() == 64, "Invalid benchmark header");
    file >> parsed.count >> parsed.local >> parsed.type >> parsed.laps >> parsed.mirror >> parsed.reverse
         >> parsed.seed >> parsed.pickups >> parsed.mode;
    require(parsed.count > 0 && parsed.count <= MAX_RACE_CARS && parsed.local < parsed.count,
            "Invalid benchmark player count");
    require(parsed.type == GAMETYPE_SINGLE && parsed.laps > 0 && parsed.laps <= 100 &&
            parsed.mirror <= 1 && parsed.reverse <= 1 && parsed.pickups <= 1 && parsed.mode <= 2,
            "Unsupported benchmark race settings");
    std::set<unsigned> ids;
    for (unsigned slot = 0; slot < parsed.count; ++slot) {
        PlayerInput player{};
        file >> player.id >> player.grid >> std::quoted(player.car) >> std::quoted(player.skin) >> std::quoted(player.name);
        require(file.good() && player.grid >= 0 && player.grid < long(parsed.count) &&
                player.car.size() < 64 && player.name.size() < MAX_PLAYER_NAME && player.skin.empty() &&
                ids.insert(player.id).second, "Invalid benchmark player or unsupported custom skin");
        parsed.players.push_back(std::move(player));
    }
    size_t bytes = 0;
    file >> bytes >> encoded;
    require(file.good() && bytes >= 16 && bytes <= 4 * 1024 * 1024 && encoded.size() == bytes * 2,
            "Invalid benchmark stream length");
    require(!(file >> extra), "Trailing benchmark input");
    parsed.events.resize(bytes);
    for (size_t i = 0; i < bytes; ++i)
        parsed.events[i] = static_cast<unsigned char>((hex(encoded[2 * i]) << 4) | hex(encoded[2 * i + 1]));
    unsigned previous = 0;
    for (size_t at = 0; at < bytes;) {
        const unsigned stamp = word(parsed.events, at), kind = word(parsed.events, at + 4);
        const size_t length = eventSize(kind);
        require(at + length <= bytes && stamp >= previous, "Invalid benchmark event boundary/time");
        require((at == 0) == (kind == 1) && (at + length == bytes) == (kind == 2),
                "Invalid benchmark startup/termination");
        if (kind == 3 || kind == 4 || kind == 8)
            require(ids.count(word(parsed.events, at + 8)) != 0, "Unmapped benchmark player event");
        if (kind == 8)
            require(word(parsed.events, at + 12) < PICKUP_NTYPES, "Invalid benchmark pickup type");
        if (kind == 4)
            for (size_t component = 0; component < 13; ++component) {
                float value; memcpy(&value, parsed.events.data() + at + 12 + component * 4, 4);
                require(std::isfinite(value), "Non-finite benchmark pose");
            }
        previous = stamp; at += length;
    }
    require(word(parsed.events, 0) == 0 && previous > 1000, "Benchmark must start at zero and exceed one second");
    finalStamp = previous;
    input = std::move(parsed); configured = true;
}
bool FrBenchmarkReplayActive() { return configured; }
bool FrBenchmarkReplayCompleted() { return completed; }
bool FrBenchmarkReplayPrepare() {
    if (!configured) return false;
    StartData = {};
    StartData.PlayerNum = input.count; StartData.LocalPlayerNum = input.local; StartData.LocalNum = 1;
    StartData.GameType = input.type; StartData.Laps = input.laps; StartData.Seed = input.seed;
    StartData.Mirrored = input.mirror; StartData.Reversed = input.reverse; StartData.AllowPickups = input.pickups;
    require(input.track.size() < sizeof(StartData.LevelDir), "Benchmark track name too long");
    strcpy(StartData.LevelDir, input.track.c_str());
    for (unsigned slot = 0; slot < input.count; ++slot) {
        const auto& source = input.players[slot]; auto& player = StartData.PlayerData[slot];
        long car = -1;
        for (long i = 0; i < NCarTypes; ++i)
            if (!_stricmp(CarInfo[i].Name, source.car.c_str())) { car = i; break; }
        require(car >= 0, "Benchmark car is missing");
        player.PlayerType = slot == input.local ? PLAYER_LOCAL : PLAYER_CPU;
        player.CtrlType = slot == input.local ? CTRL_TYPE_LOCAL : CTRL_TYPE_CPU_AI;
        player.CarType = car; player.GridNum = source.grid; player.SkinNum = 0;
        strcpy(player.Name, source.name.c_str());
    }
    StartDataStorage = StartData;
    GameSettings.GameType = GAMETYPE_REPLAY; GameSettings.Level = GetLevelNum(StartData.LevelDir);
    require(GameSettings.Level >= 0, "Benchmark track is missing");
    GameSettings.PlayMode = input.mode; GameSettings.Mirrored = input.mirror; GameSettings.Reversed = input.reverse;
    GameSettings.NumberOfLaps = input.laps; GameSettings.AllowPickups = input.pickups;
    GameSettings.DrawRearView = GameSettings.DrawFollowView = FALSE;
    srand(0); // Deterministic benchmark setup seed.
    return true;
}
void FrBenchmarkReplayInstall() {
    if (!configured) return;
    std::map<unsigned, unsigned> remap;
    for (auto* player = PLR_PlayerHead; player; player = player->next) {
        require(player->Slot >= 0 && unsigned(player->Slot) < input.count, "Unexpected benchmark player slot");
        const auto oldId = input.players[player->Slot].id;
        const unsigned newId = player->ownedObject->ReplayStoreInfo.ID;
        remap.emplace(oldId, newId);
        printf("GAUGE_MAP slot=%ld source=%u runtime=%u car=%s\n", long(player->Slot), oldId, newId,
               input.players[player->Slot].car.c_str());
    }
    require(remap.size() == input.count, "Benchmark player mapping is incomplete");
    installedIds = remap;
    auto events = input.events;
    for (size_t at = 0; at < events.size();) {
        const unsigned kind = word(events, at + 4);
        if (kind == 3 || kind == 4 || kind == 8) {
            const uint32_t id = remap.at(word(events, at + 8));
            memcpy(events.data() + at + 8, &id, 4);
        } else if (kind == 10) {
            require(word(events, at + 8) < unsigned(NPickups), "Benchmark pickup index is missing from this track");
        }
        at += eventSize(kind);
    }
    RPL_DestroyReplayBuffer();
    RPL_CreateReplayBuffer(static_cast<unsigned long>(events.size() + 4));
    require(ReplayDataBuffer != nullptr, "Cannot allocate benchmark replay");
    memcpy(ReplayDataBuffer, events.data(), events.size());
    ReplayDataStart = ReplayDataPtr = ReplayDataBuffer;
    ReplayDataEnd = ReplayDataBuffer + events.size() - 8;
    RPL_RecordReplay = FALSE; ReachedEndOfReplay = FALSE;
    installed = true; completed = false; totalFrames = measuredFrames = 0; warmed = false;
    consumedBytes = consumedEvents = 0;
    started = std::chrono::steady_clock::now();
    printf("GAUGE_BEGIN source=%s track=%s players=%u endMs=%u bytes=%zu\n",
           input.hash.c_str(), input.track.c_str(), input.count, finalStamp, events.size());
}
void FrBenchmarkReplayRecordEvent(unsigned long stamp, unsigned long kind) {
    if (!installed || completed) return;
    require(word(input.events, consumedBytes) == stamp && word(input.events, consumedBytes + 4) == kind,
            "Replay consumed a different event sequence");
    require(ReplayDataPtr == ReplayDataBuffer + (consumedBytes + 8) % input.events.size(),
            "Replay handler did not consume the expected payload size");
    if (kind == 3 || kind == 4 || kind == 8) {
        uint32_t runtimeId; memcpy(&runtimeId, ReplayDataPtr, 4);
        require(runtimeId == installedIds.at(word(input.events, consumedBytes + 8)),
                "Replay player mapping changed during playback");
        const auto* object = OBJ_GetObjectWithReplayID(runtimeId);
        require(object && object->Type == OBJECT_TYPE_CAR && object->player,
                "Replay event would be silently dropped for a missing car");
    }
    consumedBytes += eventSize(kind); ++consumedEvents;
}
bool FrBenchmarkReplayFrame() {
    if (!installed || completed) return false;
    const auto now = std::chrono::steady_clock::now();
    ++totalFrames;
    if (!warmed && std::chrono::duration<double>(now - started).count() >= 1.) {
        warmed = true; measuredStart = now;
    } else if (warmed) ++measuredFrames;
    if (!ReachedEndOfReplay) return false;
    require(TotalRacePhysicsTime >= finalStamp && warmed, "Benchmark terminated before all events");
    require(consumedBytes == input.events.size(), "Benchmark did not consume its complete event stream");
    const double seconds = std::chrono::duration<double>(now - measuredStart).count();
    printf("PASS benchmark replay: frames=%llu measured=%llu seconds=%.6f fps=%.3f physicsMs=%lu\n",
           static_cast<unsigned long long>(totalFrames), static_cast<unsigned long long>(measuredFrames),
           seconds, measuredFrames / seconds, TotalRacePhysicsTime);
    printf("GAUGE_EVENTS consumed=%zu bytes=%zu\n", consumedEvents, consumedBytes);
    completed = true; return true;
}
