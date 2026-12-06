#include "camera/fr_camera_photo.h"
#include "sound/fr_sound_audio.h"
#include <SDL3/SDL.h>
#include "race/fr_replay_archive.h"
#include "race/fr_replay_delta.h"
#include "platform/fr_platform_sdl_platform.h"
#include "race/fr_race_split_screen.h"
#include "race/fr_race_backdrop.h"
#include "network/fr_network_session.h"
#include "network/fr_network_effects.h"
#include "vehicle/fr_vehicle_catalogue.h"
#include "vehicle/fr_vehicle_skins.h"
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <vector>
#include <set>
#include <map>
#include <chrono>
#include <cstring>
#include <stdexcept>
#include <cmath>
#include "system/fr_system_engine_headers.h"
#include "race/fr_race_loop.h"
#include "ui/fr_ui_text.h"
#include "render/fr_render_sparks.h"
#include "render/fr_render_world.h"
#include "ui/fr_ui_state_engine.h"
#include "ui/fr_ui_show_message.h"
#include "ui/fr_ui_menu_draw.h"
#include "ui/fr_ui_control_hints.h"
#include "ui/fr_ui_menu_text.h"
#include "ui/fr_ui_in_game_menu.h"
#include "input/fr_input_gamepad.h"
#include <compressapi.h>
#undef bool
#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

extern SPARK_DATA SparkData[SPARK_NTYPES];
extern TRAIL_DATA TrailData[TRAIL_NTYPES];
void FrUpdateReplicatedCarSound(FrPlayer*);
void BuildAllCarWorldMatrices();

namespace {
// Fixed-size values only: no engine pointers or function addresses enter the file.
// Bump the version whenever any disk structure changes.
constexpr unsigned ReplayVersion = 11, MaxFrame = 4 * 1024 * 1024;
constexpr unsigned CaptureRate = 8, KeyframeInterval = 48, MaxPacket = MaxFrame * 3;
constexpr unsigned ParticleCorrectionInterval = 8;
static_assert(KeyframeInterval % ParticleCorrectionInterval == 0, "Seek checkpoints must include particle corrections");
constexpr unsigned ChunkBytes = 512 * 1024;
// Windows 7 has Cabinet.dll, but not the Windows 8 Compression API.
// Resolve it optionally so the loader can start the game on older systems.
struct Compression {
    HMODULE library = nullptr;
    COMPRESSOR_HANDLE compressor = nullptr;
    DECOMPRESSOR_HANDLE decompressor = nullptr;
    decltype(&Compress) pack = nullptr;
    decltype(&Decompress) unpack = nullptr;
    decltype(&CloseCompressor) closeCompressor = nullptr;
    decltype(&CloseDecompressor) closeDecompressor = nullptr;
    Compression() {
        if (GetEnvironmentVariableW(L"FREEVOLT_TEST_NO_COMPRESSION", nullptr, 0)) return;
        wchar_t directory[MAX_PATH]{};
        const UINT length = GetSystemDirectoryW(directory, MAX_PATH);
        if (!length || length >= MAX_PATH) return;
        const std::wstring path = std::wstring(directory) + L"\\cabinet.dll";
        library = LoadLibraryW(path.c_str());
        if (!library) return;
        const auto createCompressor = reinterpret_cast<decltype(&CreateCompressor)>(GetProcAddress(library, "CreateCompressor"));
        const auto createDecompressor = reinterpret_cast<decltype(&CreateDecompressor)>(GetProcAddress(library, "CreateDecompressor"));
        pack = reinterpret_cast<decltype(pack)>(GetProcAddress(library, "Compress"));
        unpack = reinterpret_cast<decltype(unpack)>(GetProcAddress(library, "Decompress"));
        closeCompressor = reinterpret_cast<decltype(closeCompressor)>(GetProcAddress(library, "CloseCompressor"));
        closeDecompressor = reinterpret_cast<decltype(closeDecompressor)>(GetProcAddress(library, "CloseDecompressor"));
        if (createDecompressor && unpack && closeDecompressor)
            createDecompressor(COMPRESS_ALGORITHM_LZMS, nullptr, &decompressor);
        if (decompressor && createCompressor && pack && closeCompressor)
            createCompressor(COMPRESS_ALGORITHM_LZMS, nullptr, &compressor);
    }
    ~Compression() {
        if (compressor) closeCompressor(compressor);
        if (decompressor) closeDecompressor(decompressor);
        if (library) FreeLibrary(library);
    }
} compression;
#pragma pack(push, 4)
struct Header {
    char magic[8] = {'F','V','R','E','P','L','A','Y'};
    unsigned version = ReplayVersion, bytes = sizeof(Header), frames = 0, duration = 0;
    START_DATA start{};
    long physics = 0;
    char cars[MAX_NUM_PLAYERS][MAX_PATH]{}, skins[MAX_NUM_PLAYERS][MAX_PATH]{};
    uint64_t geometryOffset = 0;
    unsigned geometryCount = 0;
    uint64_t frameBytes = 0;
};
#pragma pack(pop)
struct Body {
    FrVector3 pos{}, vel{}, ang{};
    FrMatrix3 matrix{};
};
struct Car {
    Body body;
    long slot = 0, lap = 0, rank = 0, finishRank = 0, pickup = 0, ammo = 0, bomb = 0, fox = 0;
    unsigned finish = 0, lapTime = 0, best = 0, last = 0, tag = 0;
    float steer = 0, revs = 0, scale = 1, power = 0, engine = 0, cycle = 0, cycleSpeed = 0;
    float wheelPos[4]{}, wheelAngle[4]{};
    float wheelVel[4]{}, wheelAngVel[4]{}, wheelImpulse[4]{};
    long wheelStatus[4]{}, wheelMaterial[4]{}, scrape = 0, dx = 0, dy = 0;

    float reposition = 0;
    long renderFlag = CAR_RENDER_NORMAL, addLit = 0;
    FrMatrix3 spinner{};
};
struct Object {
    unsigned id = 0;
    long type = 0, owner = -1, draw = 0;
    Body body;
    long envRGB = 0;
};
struct Pickup { long mode; float timer; FrVector3 pos; long clone = 0, model = -1; };
struct Particle {
    long index = 0, type = 0, trail = -1;
    VISIMASK mask{};
    FrVector3 pos{}, vel{};
    float spin = 0, spinRate = 0, grow = 0, growRate = 0, trailTime = 0, age = 0;
};
struct Trail {
    long index = 0, type = 0, first = 0, max = 0, count = 0;
    FrVector3 pos[TRAIL_MAX_BITS]{};
};
struct Sound { unsigned effect; long frequency, volume; FrVector3 pos; int owner, spatial; };
struct Star { int slot; long id; float age; float velocity[3]; };
struct Skid { FrVector3 corners[4], centre; long rgb[4]; VISIMASK mask; };
struct SkidGeometry { FrVector3 corners[4], centre; VISIMASK mask; };
struct SkidReference { unsigned id; long rgb[4]; };
std::vector<SkidGeometry> recordedGeometry;
std::unordered_map<std::string, unsigned> geometryIds;
struct Frame {
    unsigned stamp = 0, time = 0, countdown = 0;
    unsigned visualTime = 0;
    unsigned physicsTime = 0;
    float pickupFlash = 0;
    std::vector<Car> cars;
    std::vector<Object> objects;
    std::vector<std::vector<float>> effects;
    std::vector<Pickup> pickups;
    std::vector<Particle> particles;
    std::vector<unsigned> particleGenerations; // Capture-only identities; never serialized.
    std::array<uint32_t, (MAX_SPARKS + 31) / 32> particleUpdates{};
    std::vector<Trail> trails;
    std::vector<Sound> sounds;
    std::vector<Star> stars;
    std::vector<Skid> skids;
    std::vector<SkidReference> skidReferences;
    std::vector<std::vector<char>> animations;
    std::vector<float> textures;
    std::vector<LIGHT> lights;
};
// Fixed-point visual fields have bounded absolute error; IDs, race times and
// results stay exact. Out-of-range values use an IEEE escape, never saturation.
void visualFloat(float& value, unsigned scale, bool packing) {
    uint32_t bits = 0; memcpy(&bits, &value, 4);
    if (packing) {
        const double fixed = std::round(double(value) * scale);
        if (std::isfinite(fixed) && fabs(fixed) <= 1073741823.) {
            const auto v = int32_t(fixed);
            bits = (uint32_t(v) << 1) ^ (0u - (uint32_t(v) >> 31));
        } else bits = 0x80000000u | ((bits & 0x80000000u) >> 1) | (bits & 0x3fffffffu);
        memcpy(&value, &bits, 4);
    } else if (bits & 0x80000000u) {
        bits = 0x40000000u | ((bits & 0x40000000u) << 1) | (bits & 0x3fffffffu);
        memcpy(&value, &bits, 4);
    } else value = float(int32_t((bits >> 1) ^ (0u - (bits & 1)))) / scale;
}
void visualBody(Body& body, bool packing) {
    for (auto& v : body.pos.v) visualFloat(v, 16, packing);
    for (auto& v : body.vel.v) visualFloat(v, 8, packing);
    for (auto& v : body.ang.v) visualFloat(v, 256, packing);
    for (auto& v : body.matrix.m) visualFloat(v, 4096, packing);
}
void splashCodes(SPLASH_OBJ& splash, bool packing) {
    for (auto& poly : splash.Poly) {
        for (auto& pos : poly.Pos) for (auto& v : pos.v) visualFloat(v, 2, packing);
        for (auto& vel : poly.Vel) for (auto& v : vel.v) visualFloat(v, 4, packing);
        // Keep the active/inactive texture-frame boundary exact after rounding.
        if (packing && poly.Frame < 16) poly.Frame = std::floor(poly.Frame * 128) / 128;
        visualFloat(poly.Frame, 128, packing); visualFloat(poly.FrameAdd, 128, packing);
    }
}
void visualFrame(Frame& f, bool packing) {
    for (size_t i = 0; i < f.objects.size(); ++i) if (f.objects[i].type == OBJECT_TYPE_SPLASH) {
        SPLASH_OBJ splash; memcpy(&splash, f.animations[i].data(), sizeof(splash));
        auto origin = f.objects[i].body;
        if (packing) { visualBody(origin, true); visualBody(origin, false); }
        else visualBody(origin, false);
        if (packing) for (auto& poly : splash.Poly) for (auto& pos : poly.Pos)
            for (int axis = 0; axis < 3; ++axis) pos.v[axis] -= origin.pos.v[axis];
        splashCodes(splash, packing);
        if (!packing) for (auto& poly : splash.Poly) for (auto& pos : poly.Pos)
            for (int axis = 0; axis < 3; ++axis) pos.v[axis] += origin.pos.v[axis];
        memcpy(f.animations[i].data(), &splash, sizeof(splash));
    }
    for (auto& light : f.lights) {
        if (!light.Flag) { light = {}; continue; }
        for (auto* value : {&light.x, &light.y, &light.z, &light.Reach}) visualFloat(*value, 64, packing);
        for (auto& value : light.DirMatrix.m) visualFloat(value, 16384, packing);
        visualFloat(light.Cone, 4096, packing);
        if (packing) light.SquareReach = light.Xmin = light.Xmax = light.Ymin = light.Ymax = light.Zmin = light.Zmax = light.ConeMul = 0;
        else ProcessOneLight(&light);
    }
    for (auto& c : f.cars) {
        visualBody(c.body, packing);
        visualFloat(c.steer, 1024, packing); visualFloat(c.scale, 4096, packing);
        visualFloat(c.revs, 16, packing);
        for (auto* value : {&c.power, &c.engine, &c.cycle, &c.cycleSpeed, &c.reposition}) visualFloat(*value, 1024, packing);
        for (int i = 0; i < 4; ++i) {
            visualFloat(c.wheelPos[i], 32, packing); visualFloat(c.wheelAngle[i], 1024, packing);
            visualFloat(c.wheelVel[i], 32, packing); visualFloat(c.wheelAngVel[i], 64, packing);
            visualFloat(c.wheelImpulse[i], 8, packing);
        }
        for (auto& v : c.spinner.m) visualFloat(v, 16384, packing);
    }
    for (auto& o : f.objects) visualBody(o.body, packing);
    for (auto& pickup : f.pickups) {
        visualFloat(pickup.timer, 1024, packing);
        for (auto& v : pickup.pos.v) visualFloat(v, 64, packing);
    }
    for (auto& p : f.particles) {
        for (auto& v : p.pos.v) visualFloat(v, 4, packing);
        for (auto& v : p.vel.v) visualFloat(v, 4, packing);
        for (auto* v : {&p.spin, &p.spinRate, &p.grow, &p.growRate, &p.trailTime, &p.age}) visualFloat(*v, 128, packing);
    }
    for (auto& t : f.trails) for (auto& p : t.pos) for (auto& v : p.v) visualFloat(v, 16, packing);

}
struct Bytes {
    std::vector<char> data;
    size_t cursor = 0;
    template<class T> void put(const T& v) {
        const auto* p = reinterpret_cast<const char*>(&v);
        data.insert(data.end(), p, p + sizeof(v));
    }
    template<class T> T get() {
        if (sizeof(T) > data.size() - cursor) throw std::runtime_error("Truncated replay frame");
        T v; memcpy(&v, data.data() + cursor, sizeof(v)); cursor += sizeof(v); return v;
    }
};
unsigned checksum(const std::vector<char>& bytes);
// Expand independently checked chunks to a private file. Playback keeps only one
// bounded chunk in memory and can seek directly in the expanded snapshot stream.
class ReplayStream : public std::ifstream {
    std::filesystem::path expanded;
public:
    ReplayStream() = default;
    explicit ReplayStream(const std::filesystem::path& path) {
        std::ifstream source(path, std::ios::binary); Header h;
        source.read(reinterpret_cast<char*>(&h), sizeof(h));
        if (!source || memcmp(h.magic, "FVREPLAY", 8) || h.version != ReplayVersion || h.bytes != sizeof(Header) ||
            !h.frames || h.frames > 2000000 || h.frameBytes < uint64_t(h.frames) * 32 ||
            h.frameBytes > uint64_t(h.frames) * (MaxPacket + 32)) throw std::runtime_error("Unsupported or damaged replay");
        const auto geometryOffset = h.geometryOffset;
        source.seekg(0, std::ios::end); const auto fileSize = source.tellg();
        if (geometryOffset < sizeof(Header) || geometryOffset > uint64_t(std::streamoff(fileSize)))
            throw std::runtime_error("Invalid replay chunks");
        source.seekg(sizeof(Header));
        std::filesystem::create_directories("cache");
        static unsigned serial = 0;
        expanded = std::filesystem::path("cache") / ("replay-expanded-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(++serial) + ".tmp");
        try {
            std::ofstream target(expanded, std::ios::binary | std::ios::trunc);
            h.geometryOffset = sizeof(Header) + h.frameBytes;
            target.write(reinterpret_cast<const char*>(&h), sizeof(h));
            uint64_t bytes = 0;
            while (uint64_t(std::streamoff(source.tellg())) < geometryOffset) {
                unsigned size = 0, rawSize = 0, hash = 0, packedHash = 0;
                source.read(reinterpret_cast<char*>(&size), 4); source.read(reinterpret_cast<char*>(&rawSize), 4);
                source.read(reinterpret_cast<char*>(&hash), 4);
                source.read(reinterpret_cast<char*>(&packedHash), 4);
                if (!source || !size || size > rawSize || rawSize > ChunkBytes || rawSize > h.frameBytes - bytes ||
                    uint64_t(std::streamoff(source.tellg())) + size > geometryOffset) throw std::runtime_error("Invalid replay chunk size");
                std::vector<char> packed(size), raw(rawSize); source.read(packed.data(), size);
                if (!source || checksum(packed) != packedHash) throw std::runtime_error("Damaged replay chunk payload");
                if (size == rawSize) raw.swap(packed);
                else {
                    SIZE_T written = 0;
                    if (!compression.decompressor || !compression.unpack(compression.decompressor, packed.data(), size,
                        raw.data(), rawSize, &written) || written != rawSize) throw std::runtime_error("Damaged replay chunk compression");
                }
                if (checksum(raw) != hash) throw std::runtime_error("Damaged replay chunk");
                target.write(raw.data(), raw.size()); bytes += rawSize;
                if (!target) throw std::runtime_error("Could not expand replay (check free disk space)");
            }
            if (bytes != h.frameBytes) throw std::runtime_error("Incomplete replay chunks");
            target << source.rdbuf(); target.close();
            if (!target || !source) throw std::runtime_error("Could not expand replay geometry");
            open(expanded, std::ios::binary);
            if (!*this) throw std::runtime_error("Could not open expanded replay");
        } catch (...) { std::error_code ec; std::filesystem::remove(expanded, ec); throw; }
    }
    void close() {
        if (is_open()) std::ifstream::close();
        if (!expanded.empty()) { std::error_code ec; std::filesystem::remove(expanded, ec); expanded.clear(); }
    }
    ~ReplayStream() { close(); }
    ReplayStream& operator=(ReplayStream&& other) {
        close(); std::ifstream::operator=(std::move(other)); expanded = std::move(other.expanded); other.expanded.clear(); return *this;
    }
};
Header recording, playback;
std::ofstream output;
ReplayStream input;
std::filesystem::path temporary, lastSaved;
std::vector<std::streamoff> offsets;
std::vector<unsigned> stamps;
std::vector<std::vector<unsigned>> lapMarks;
std::vector<std::filesystem::path> files;
std::wstring prompt;
bool playing = false, pending = false, paused = false, postRace = false;
bool continuousScrub = false;
float previousAudioRate = 1;
float testScrubRate = 0;
std::filesystem::path queuedReplay, previewReplay;
std::atomic<bool> recordingFailed{false};
bool recordingActive = false;
bool continuationSent = false;
bool mouseHeld = false, timelineDragging = false, hudHidden = false;
unsigned transportHeld = ~0u;
double timelinePosition(float x, unsigned duration) {
    return std::clamp((x-38.)/564.,0.,1.)*duration;
}
float triggerRate(float v) {
    v = std::clamp((v-.05f)/.95f,0.f,1.f);
    return v > 0 ? .25f+15.75f*v*v : 0.f;
}

bool archiveTesting = false;
bool simulatingEffects = false;
double sceneTime = -1;
unsigned recordingPhysicsStart = 0;
long firstSyntheticObjectId = 0;
double captureDueAt = 0;
std::filesystem::path archiveDirectory() { return archiveTesting ? "build/test-replays" : "replays"; }
double recordClock = 0, position = 0;
float resultSlide = 0;
void (*continueResult)() = nullptr;
std::vector<Sound> pendingSounds;
std::vector<Star> replayStars;
unsigned lastCapture = 0;
double captureMilliseconds = 0;
unsigned captureSamples = 0;
unsigned replayVisualTime = 0;
int viewed = 0, cameraMode = 0, speedIndex = 2, button = 0, browserOffset = 0;
constexpr int browserVisible = 10;
std::vector<std::wstring> browserLabels;
float browserWheel = 0;
size_t appliedFrame = size_t(-1);
Frame currentFrame, nextFrame, displayedFrame;
constexpr double speeds[] = {.25, .5, 1, 2, 4};
MENU browser{}, resultMenu{};

unsigned checksum(const std::vector<char>& bytes) {
    unsigned hash = 2166136261u;
    for (unsigned char c : bytes) hash = (hash ^ c) * 16777619u;
    return hash;
}
Body captureBody(OBJECT* o) {
    return {o->body.Centre.Pos, o->body.Centre.Vel, o->body.AngVel, o->body.Centre.WMatrix};
}
void restoreBody(OBJECT* o, const Body& b) {
    o->body.Centre.OldPos = o->body.Centre.Pos = b.pos; o->body.Centre.Vel = b.vel;
    o->body.AngVel = b.ang; o->body.Centre.WMatrix = b.matrix;
    o->body.Centre.OldWMatrix = b.matrix;
    MatToQuat(&o->body.Centre.WMatrix, &o->body.Centre.Quat);
}
bool replayEffect(long type) {
    return fr_online::replicatedEffect(type) || type == OBJECT_TYPE_SPLASH;
}
size_t animationSize(long type) {
    // These original animation records contain only values, never addresses.
    switch (type) {
        case OBJECT_TYPE_SPLASH: return sizeof(SPLASH_OBJ);
        case OBJECT_TYPE_PLANE: return sizeof(PLANE_OBJ);
        case OBJECT_TYPE_COPTER: return sizeof(COPTER_OBJ);
        case OBJECT_TYPE_DRAGON: return sizeof(DRAGON_OBJ);
        case OBJECT_TYPE_BOAT: return sizeof(BOAT_OBJ);
        case OBJECT_TYPE_RADAR: return sizeof(RADAR_OBJ);
        case OBJECT_TYPE_BALLOON: return sizeof(BALLOON_OBJ);
        case OBJECT_TYPE_HORSE: return sizeof(HORSE_OBJ);
        case OBJECT_TYPE_TRAIN: return sizeof(TRAIN_OBJ);
        case OBJECT_TYPE_PLANET: return sizeof(PLANET_OBJ);
        case OBJECT_TYPE_STROBE: return sizeof(STROBE_OBJ);
        default: return 0;
    }
}
void message(const std::wstring& value) {
    prompt = value;
    g_ShowSimpleMessage.Begin(L"Replays", prompt.c_str(), L"OK", nullptr);
}
std::vector<float> objectState(OBJECT* o) {
    if (o->Type == OBJECT_TYPE_STAR) {
        const auto& s = *static_cast<STAR_OBJ*>(o->Data);
        return {float(s.Mode), float(s.ID), s.Timer, s.Pos.v[0], s.Pos.v[1], s.Pos.v[2], s.Vel.v[0], s.Vel.v[1], s.Vel.v[2]};
    }
    if (o->Type == OBJECT_TYPE_PICKUP) {
        const auto& s = *static_cast<PICKUP_OBJ*>(o->Data);
        return {float(s.Mode), float(s.Clone), s.Timer, s.Pos.v[0], s.Pos.v[1], s.Pos.v[2], s.Vel.v[0], s.Vel.v[1], s.Vel.v[2]};
    }
    return fr_online::readEffectState(o);
}
void restoreObjectState(OBJECT* o, const std::vector<float>& v) {
    if (o->Type == OBJECT_TYPE_STAR) {
        auto& s = *static_cast<STAR_OBJ*>(o->Data);
        s.Mode = long(v[0]); s.ID = long(v[1]); s.Timer = v[2];
        for (int i = 0; i < 3; ++i) { s.Pos.v[i] = v[3+i]; s.Vel.v[i] = v[6+i]; }
    } else if (o->Type == OBJECT_TYPE_PICKUP) {
        auto& s = *static_cast<PICKUP_OBJ*>(o->Data);
        s.Mode = long(v[0]); s.Clone = long(v[1]); s.Timer = v[2];
        for (int i = 0; i < 3; ++i) { s.Pos.v[i] = v[3+i]; s.Vel.v[i] = v[6+i]; }
    } else fr_online::applyEffectState(o, v);
}
void captureParticles(Frame& f) {
    for (int i = 0; i < MAX_SPARKS; ++i) if (!Sparks[i].Free) {
        const auto& s = Sparks[i]; Particle p;
        p.index = i; p.type = long(s.Data - SparkData); p.trail = s.Trail ? long(s.Trail - SparkTrail) : -1;
        p.mask = s.VisiMask; p.pos = s.Pos; p.vel = s.Vel; p.spin = s.Spin; p.spinRate = s.SpinRate;
        p.grow = s.Grow; p.growRate = s.GrowRate; p.trailTime = s.TrailTime; p.age = s.Age;
        f.particles.push_back(p);
        f.particleGenerations.push_back(FrSparkGeneration(i));
    }
    for (int i = 0; i < MAX_TRAILS; ++i) if (!SparkTrail[i].Free) {
        auto& s = SparkTrail[i]; Trail t; t.index = i; t.type = long(s.Data - TrailData);
        t.first = s.FirstTrail; t.max = s.MaxTrails; t.count = s.NTrails;
        memcpy(t.pos, s.Pos, sizeof(t.pos)); f.trails.push_back(t);
    }
}
Frame capture() {
    Frame f; f.stamp = unsigned(recordClock); f.time = TotalRaceTime; f.countdown = CountdownTime;
    f.visualTime = TimerCurrent;
    f.physicsTime = TotalRacePhysicsTime;
    f.pickupFlash = GlobalPickupFlash;
    f.textures.resize(FrCaptureTextureAnimationState(nullptr));
    FrCaptureTextureAnimationState(f.textures.data());
    f.lights.assign(Light, Light + LIGHT_MAX);
    for (int i = 0; i < recording.start.PlayerNum; ++i) {
        auto& p = Players[i]; if (!p.ownedObject) continue;
        Car c; c.slot = i; c.body = captureBody(p.ownedObject);
        c.reposition = p.car.RepositionTimer; c.renderFlag = p.car.RenderFlag;
        c.addLit = p.car.AddLit; c.spinner = p.car.Spinner.Matrix;
        c.lap = p.car.Laps; c.rank = p.RacePosition; c.finishRank = p.RaceFinishPos;
        c.finish = p.RaceFinishTime; c.lapTime = p.car.CurrentLapTime; c.best = p.car.BestLapTime;
        c.last = p.car.LastLapTime; c.tag = p.BombTagTimer;
        c.pickup = p.PickupType; c.ammo = p.PickupNum; c.bomb = p.car.IsBomb; c.fox = p.car.IsFox;
        c.steer = p.car.SteerAngle; c.revs = p.car.Revs; c.scale = p.car.DrawScale;
        c.power = p.car.PowerTimer; c.engine = p.car.EngineVolt; c.cycle = p.PickupCycleType;
        c.cycleSpeed = p.PickupCycleSpeed;
        c.scrape = p.car.Body->ScrapeMaterial; c.dx = p.controls.lastdx; c.dy = p.controls.lastdy;
        for (int j = 0; j < 4; ++j) {
            const auto& w = p.car.Wheel[j]; c.wheelPos[j] = w.Pos; c.wheelAngle[j] = w.AngPos;
            c.wheelVel[j] = w.Vel; c.wheelAngVel[j] = w.AngVel; c.wheelImpulse[j] = w.Impulse;
            c.wheelStatus[j] = w.Status; c.wheelMaterial[j] = w.SkidMaterial;
        }
        f.cars.push_back(c);
    }
    for (auto* o = OBJ_ObjectHead; o; o = o->next) if (o->Type != OBJECT_TYPE_CAR) {
        Object s; s.id = o->ReplayStoreInfo.ID; s.type = o->Type;
        s.owner = o->player ? o->player->Slot : -1; s.draw = o->flag.Draw; s.body = captureBody(o); s.envRGB = o->EnvRGB;
        f.objects.push_back(s); f.effects.push_back(objectState(o));
        std::vector<char> animation(animationSize(o->Type));
        if (!animation.empty()) memcpy(animation.data(), o->Data, animation.size());
        f.animations.push_back(std::move(animation));
    }
    for (auto& p : PickupArray) {
        Pickup state; state.mode = p.Mode; state.timer = p.Timer; state.pos = p.Pos;
        state.clone = p.Clone; state.model = p.DefaultModel; f.pickups.push_back(state);
    }
    captureParticles(f);
    f.sounds.swap(pendingSounds);
    for (int i = 0; i < WHL_NSkids; ++i) {
        const auto& source = WHL_SkidMark[(WHL_SkidHead - WHL_NSkids + i + SKID_MAX_SKIDS) % SKID_MAX_SKIDS];
        if (!(source.RGB[0] | source.RGB[1] | source.RGB[2] | source.RGB[3])) continue;
        Skid s; memcpy(s.corners, source.Corner, sizeof(s.corners)); s.centre = source.Centre;
        memcpy(s.rgb, source.RGB, sizeof(s.rgb)); s.mask = source.VisiMask; f.skids.push_back(s);
    }
    if (FrSplitStuntActive()) for (int i = 0; i < recording.start.PlayerNum; ++i)
        for (long id = 0; id < TotalStarNum; ++id) {
            Star star{}; star.slot = i; star.id = id;
            star.age = FrSplitStuntStarAge(&Players[i], id, star.velocity);
            if (star.age >= 0) f.stars.push_back(star);
        }
    return f;
}
template<class T> void putList(Bytes& b, const std::vector<T>& list) {
    b.put(unsigned(list.size())); for (auto& x : list) b.put(x);
}
template<class T> std::vector<T> getList(Bytes& b, unsigned limit) {
    auto n = b.get<unsigned>(); if (n > limit) throw std::runtime_error("Invalid replay count");
    std::vector<T> v; v.reserve(n); while (n--) v.push_back(b.get<T>()); return v;
}
Bytes encode(const Frame& f, std::vector<fr_replay_delta::Block>* blocks = nullptr) {
    Bytes b;
    auto block = [&](unsigned kind, uint64_t id, auto write) {
        const auto start = unsigned(b.data.size()); write();
        if (blocks && b.data.size() != start)
            blocks->push_back({(uint64_t(kind) << 56) | (id & 0x00ffffffffffffffull), start, unsigned(b.data.size()) - start});
    };
    block(0, 0, [&] { b.put(f.stamp); b.put(f.time); b.put(f.countdown); b.put(f.visualTime);
                     b.put(f.physicsTime); b.put(f.pickupFlash); b.put(f.particleUpdates); });
    block(1, 0, [&] { b.put(unsigned(f.lights.size())); });
    for (size_t i = 0; i < f.lights.size(); ++i) block(1, i + 1, [&] { b.put(f.lights[i]); });
    block(2, 0, [&] { putList(b, f.textures); });
    block(3, 0, [&] { b.put(unsigned(f.cars.size())); });
    for (const auto& c : f.cars) block(3, uint64_t(c.slot) + 1, [&] { b.put(c); });
    block(4, 0, [&] { b.put(unsigned(f.objects.size())); });
    for (const auto& o : f.objects) block(4, uint64_t(o.id) + 1, [&] { b.put(o); });
    for (size_t i = 0; i < f.effects.size(); ++i)
        block(5, f.objects[i].id, [&] { putList(b, f.effects[i]); });
    for (size_t i = 0; i < f.animations.size(); ++i)
        block(6, f.objects[i].id, [&] { putList(b, f.animations[i]); });
    block(7, 0, [&] { b.put(unsigned(f.pickups.size())); });
    for (size_t i = 0; i < f.pickups.size(); ++i) block(7, i + 1, [&] { b.put(f.pickups[i]); });
    block(8, 0, [&] { b.put(unsigned(f.skidReferences.size())); });
    unsigned previousSkid = 0;
    for (const auto& skid : f.skidReferences) {
        auto relative = skid; relative.id -= previousSkid; previousSkid = skid.id;
        block(8, uint64_t(skid.id) + 1, [&] { b.put(relative); });
    }
    block(9, 0, [&] { b.put(unsigned(f.particles.size())); });
    for (const auto& p : f.particles) block(9, uint64_t(p.index) + 1, [&] { b.put(p); });
    block(10, 0, [&] { b.put(unsigned(f.trails.size())); });
    for (const auto& t : f.trails) block(10, uint64_t(t.index) + 1, [&] { b.put(t); });
    block(11, 0, [&] { putList(b, f.sounds); });
    block(12, 0, [&] { putList(b, f.stars); });
    return b;
}
void registerGeometry(Frame& f) {
    f.skidReferences.reserve(f.skids.size());
    for (const auto& skid : f.skids) {
        SkidGeometry geometry{};
        memcpy(geometry.corners, skid.corners, sizeof(geometry.corners));
        geometry.centre = skid.centre; geometry.mask = skid.mask;
        const std::string key(reinterpret_cast<const char*>(&geometry), sizeof(geometry));
        auto inserted = geometryIds.emplace(key, unsigned(recordedGeometry.size()));
        if (inserted.second) {
            if (recordedGeometry.size() >= 1000000) throw std::runtime_error("Replay geometry limit exceeded");
            recordedGeometry.push_back(geometry);
        }
        SkidReference reference{}; reference.id = inserted.first->second;
        memcpy(reference.rgb, skid.rgb, sizeof(reference.rgb)); f.skidReferences.push_back(reference);
    }
}
void geometryCodes(SkidGeometry& geometry, bool packing) {
    if (packing) {
        for (int i = 1; i < 4; ++i) for (int axis = 0; axis < 3; ++axis)
            geometry.corners[i].v[axis] -= geometry.corners[0].v[axis];
        geometry.centre = {};
    }
    for (auto& p : geometry.corners) for (auto& v : p.v) visualFloat(v, 64, packing);
    for (auto& v : geometry.centre.v) visualFloat(v, 64, packing);
    if (!packing) {
        for (int i = 1; i < 4; ++i) for (int axis = 0; axis < 3; ++axis)
            geometry.corners[i].v[axis] += geometry.corners[0].v[axis];
        for (int axis = 0; axis < 3; ++axis)
            geometry.centre.v[axis] = (geometry.corners[0].v[axis] + geometry.corners[2].v[axis]) * .5f;
    }
}
void writeGeometry(std::ofstream& target) {
    Bytes raw;
    std::array<uint32_t, sizeof(SkidGeometry) / 4> previous{};
    for (auto geometry : recordedGeometry) {
        geometryCodes(geometry, true);
        std::array<uint32_t, sizeof(SkidGeometry) / 4> words{};
        memcpy(words.data(), &geometry, sizeof(geometry));
        for (size_t i = 0; i < words.size(); ++i) { const auto value = words[i]; words[i] -= previous[i]; previous[i] = value; }
        raw.put(words);
    }
    auto delta = raw.data.empty() ? std::vector<char>{} : fr_replay_delta::encode(raw.data,
        {{0, 0, unsigned(raw.data.size())}}, {}, {});
    const unsigned deltaSize = unsigned(delta.size()), rawSize = unsigned(raw.data.size()), hash = checksum(raw.data);
    if (compression.compressor && !delta.empty()) {
        std::vector<char> packed(delta.size()); SIZE_T written = 0;
        if (compression.pack(compression.compressor, delta.data(), delta.size(), packed.data(), packed.size(), &written) && written < delta.size()) {
            packed.resize(written); delta.swap(packed);
        }
    }
    const unsigned size = unsigned(delta.size());
    for (unsigned value : {size, deltaSize, rawSize, hash, checksum(delta)}) target.write(reinterpret_cast<const char*>(&value), 4);
    target.write(delta.data(), delta.size());
}
std::vector<SkidGeometry> readGeometry(std::ifstream& stream, const Header& h) {
    const auto resume = stream.tellg();
    stream.seekg(0, std::ios::end); const auto fileSize = stream.tellg();
    if (h.geometryCount > 1000000 || h.geometryOffset < sizeof(Header) ||
        h.geometryOffset > uint64_t(std::streamoff(fileSize))) throw std::runtime_error("Invalid replay geometry index");
    stream.seekg(std::streamoff(h.geometryOffset));
    unsigned size = 0, deltaSize = 0, rawSize = 0, hash = 0, packedHash = 0;
    stream.read(reinterpret_cast<char*>(&size), 4); stream.read(reinterpret_cast<char*>(&deltaSize), 4);
    stream.read(reinterpret_cast<char*>(&rawSize), 4); stream.read(reinterpret_cast<char*>(&hash), 4);
    stream.read(reinterpret_cast<char*>(&packedHash), 4);
    const uint64_t expected = uint64_t(h.geometryCount) * sizeof(SkidGeometry);
    if (!stream || rawSize != expected || deltaSize > expected * 3 + 32 || size > deltaSize ||
        h.geometryOffset + 20 + size != uint64_t(std::streamoff(fileSize))) throw std::runtime_error("Invalid replay geometry size");
    std::vector<char> delta(size); stream.read(delta.data(), size);
    if (!stream || checksum(delta) != packedHash) throw std::runtime_error("Damaged replay geometry payload");
    if (size != deltaSize) {
        std::vector<char> unpacked(deltaSize); SIZE_T written = 0;
        if (!compression.decompressor || !compression.unpack(compression.decompressor, delta.data(), size,
            unpacked.data(), unpacked.size(), &written) || written != deltaSize) throw std::runtime_error("Damaged replay geometry compression");
        delta.swap(unpacked);
    }
    auto raw = fr_replay_delta::decode(delta, {}, rawSize);
    if (checksum(raw) != hash) throw std::runtime_error("Damaged replay geometry");
    std::vector<SkidGeometry> result(h.geometryCount);
    if (rawSize) memcpy(result.data(), raw.data(), rawSize);
    std::array<uint32_t, sizeof(SkidGeometry) / 4> previous{};
    for (auto& geometry : result) {
        std::array<uint32_t, sizeof(SkidGeometry) / 4> words{};
        memcpy(words.data(), &geometry, sizeof(geometry));
        for (size_t i = 0; i < words.size(); ++i) { words[i] += previous[i]; previous[i] = words[i]; }
        memcpy(&geometry, words.data(), sizeof(geometry));
        geometryCodes(geometry, false);
        for (const auto& p : geometry.corners) for (float v : p.v)
            if (!std::isfinite(v)) throw std::runtime_error("Invalid replay geometry position");
    }
    stream.clear(); stream.seekg(resume); return result;
}
Frame decode(Bytes& b, const Header& h, bool unpackVisual = true);
Bytes predictBytes(const std::vector<char>& raw, const Header& h, unsigned stamp);
// Only immutable snapshots cross this boundary. The worker never reads engine state.
class RecorderWorker {
    std::thread thread;
    std::mutex mutex;
    std::condition_variable changed;
    std::deque<Frame> queue;
    bool stopping = false, busy = false;
    std::vector<char> chunk;
    void flushChunk(size_t count) {
        std::vector<char> raw(chunk.begin(), chunk.begin() + count), packed(count);
        SIZE_T written = 0;
        if (!compression.compressor || !compression.pack(compression.compressor, raw.data(), count,
            packed.data(), packed.size(), &written) || written >= count) packed = raw;
        else packed.resize(written);
        const unsigned size = unsigned(packed.size()), rawSize = unsigned(count), hash = checksum(raw);
        for (auto value : {size, rawSize, hash, checksum(packed)}) output.write(reinterpret_cast<const char*>(&value), 4);
        output.write(packed.data(), packed.size());
        if (!output) throw std::runtime_error("Replay chunk write failed");
        chunk.erase(chunk.begin(), chunk.begin() + count);
    }
    void run() {
        std::vector<char> base;
        std::vector<fr_replay_delta::Block> baseBlocks;
        uint64_t baseOffset = 0;
        const std::vector<fr_replay_delta::Block> noBlocks;
        unsigned frame = 0;
        std::array<unsigned, MAX_SPARKS> generations{};
        std::array<Particle, MAX_SPARKS> particles{};
        for (;;) {
            Frame snapshot;
            {
                std::unique_lock<std::mutex> lock(mutex);
                changed.wait(lock, [&] { return stopping || !queue.empty(); });
                if (queue.empty()) break;
                snapshot = std::move(queue.front()); queue.pop_front(); busy = true;
            }
            try {
                // Births/deaths remain at capture cadence. Native visual physics
                // advances surviving particles; full corrections bound drift.
                for (size_t i = 0; i < snapshot.particles.size(); ++i) {
                    auto& p = snapshot.particles[i]; const auto slot = p.index;
                    const auto generation = snapshot.particleGenerations[i];
                    if (frame % ParticleCorrectionInterval == 0 || generations[slot] != generation) {
                        snapshot.particleUpdates[slot / 32] |= 1u << (slot % 32);
                        particles[slot] = p; generations[slot] = generation;
                    } else p = particles[slot];
                }
                registerGeometry(snapshot);
                visualFrame(snapshot, true);
                std::vector<fr_replay_delta::Block> blocks;
                auto b = encode(snapshot, &blocks);
                const unsigned rawSize = unsigned(b.data.size());
                if (rawSize > MaxFrame) throw std::runtime_error("Replay frame too large");
                // Periodic checkpoints bound seek work. Deltas match stable object identities,
                // including captured particle, sound and persistent tyre-mark state.
                const bool keyframe = frame++ % KeyframeInterval == 0;
                uint64_t reference = keyframe ? 0 : baseOffset;
                const unsigned rawHash = checksum(b.data);
                auto raw = std::move(b.data);
                auto predicted = keyframe ? Bytes{} : predictBytes(base, recording, snapshot.stamp);
                b.data = fr_replay_delta::encode(raw, blocks, predicted.data,
                                                keyframe ? noBlocks : baseBlocks, keyframe ? predicted.data : base);
                base = std::move(raw); baseBlocks = std::move(blocks);
                baseOffset = recording.frameBytes + sizeof(Header);
                const unsigned deltaSize = unsigned(b.data.size());
                if (deltaSize > MaxPacket) throw std::runtime_error("Replay delta too large");
                const unsigned size = deltaSize, hash = checksum(b.data);
                Bytes envelope;
                envelope.put(size); envelope.put(hash); envelope.put(rawSize); envelope.put(reference);
                envelope.put(rawHash); envelope.put(deltaSize); envelope.put(snapshot.stamp);
                chunk.insert(chunk.end(), envelope.data.begin(), envelope.data.end());
                chunk.insert(chunk.end(), b.data.begin(), b.data.end());
                recording.frameBytes += envelope.data.size() + b.data.size();
                while (chunk.size() >= ChunkBytes) flushChunk(ChunkBytes);
            } catch (...) { recordingFailed = true; }
            {
                std::lock_guard<std::mutex> lock(mutex);
                busy = false;
                if (recordingFailed) queue.clear();
            }
            changed.notify_all();
        }
    }
public:
    ~RecorderWorker() { stop(); }
    void start() { stopping = false; chunk.clear(); thread = std::thread([this] { run(); }); }
    bool hasCapacity() {
        std::lock_guard<std::mutex> lock(mutex);
        return queue.size() < 8;
    }
    void submit(Frame&& frame) {
        { std::lock_guard<std::mutex> lock(mutex); queue.push_back(std::move(frame)); }
        changed.notify_one();
    }
    void drain() {
        std::unique_lock<std::mutex> lock(mutex);
        changed.wait(lock, [&] { return queue.empty() && !busy; });
        if (!chunk.empty() && !recordingFailed) flushChunk(chunk.size());
    }
    void stop() {
        { std::lock_guard<std::mutex> lock(mutex); stopping = true; }
        changed.notify_one();
        if (thread.joinable()) thread.join();
    }
} recorderWorker;

Frame decode(Bytes& b, const Header& h, bool unpackVisual) {
    Frame f; f.stamp = b.get<unsigned>(); f.time = b.get<unsigned>(); f.countdown = b.get<unsigned>(); f.visualTime = b.get<unsigned>();
    f.physicsTime = b.get<unsigned>();
    f.pickupFlash = b.get<float>();
    f.particleUpdates = b.get<decltype(f.particleUpdates)>();
    f.lights = getList<LIGHT>(b, LIGHT_MAX); f.textures = getList<float>(b, 65536);
    f.cars = getList<Car>(b, MAX_NUM_PLAYERS);
    f.objects = getList<Object>(b, MAX_OBJECTS);
    std::set<long> slots; std::set<unsigned> ids;
    for (const auto& c : f.cars) {
        if (c.slot < 0 || c.slot >= h.start.PlayerNum || !slots.insert(c.slot).second || c.lap < 0 || c.lap > 10000)
            throw std::runtime_error("Invalid replay player");
    }
    for (auto& o : f.objects) {
        if (o.type < 0 || o.type >= OBJECT_TYPE_MAX || o.type == OBJECT_TYPE_CAR ||
            o.owner < -1 || o.owner >= h.start.PlayerNum || !ids.insert(o.id).second)
            throw std::runtime_error("Invalid replay object");
        auto v = getList<float>(b, 1024);
        if (o.type == OBJECT_TYPE_STAR || o.type == OBJECT_TYPE_PICKUP) {
            if (v.size() != 9) throw std::runtime_error("Invalid collectible state");
        } else fr_online::validateEffectState(o.type, v, h.start.PlayerNum);
        f.effects.push_back(std::move(v));
    }
    for (const auto& o : f.objects) {
        auto v = getList<char>(b, 65536);
        if (v.size() != animationSize(o.type)) throw std::runtime_error("Invalid animation state");
        if (o.type == OBJECT_TYPE_SPLASH) {
            SPLASH_OBJ splash; memcpy(&splash, v.data(), sizeof(splash));
            splashCodes(splash, false);
            int active = 0;
            for (const auto& poly : splash.Poly) {
                if (!std::isfinite(poly.Frame) || !std::isfinite(poly.FrameAdd) || poly.Frame < 0 || poly.FrameAdd <= 0)
                    throw std::runtime_error("Invalid replay splash animation");
                active += poly.Frame < 16;
                for (int j = 0; j < 4; ++j) for (int axis = 0; axis < 3; ++axis)
                    if (!std::isfinite(poly.Pos[j].v[axis]) || !std::isfinite(poly.Vel[j].v[axis]))
                        throw std::runtime_error("Invalid replay splash geometry");
            }
            if (splash.Count != active) throw std::runtime_error("Invalid replay splash lifetime");
        }
        f.animations.push_back(std::move(v));
    }
    f.pickups = getList<Pickup>(b, MAX_PICKUPS);
    if (f.pickups.size() != MAX_PICKUPS) throw std::runtime_error("Invalid replay pickups");
    f.skidReferences = getList<SkidReference>(b, SKID_MAX_SKIDS);
    unsigned previousSkid = 0;
    for (auto& reference : f.skidReferences) { reference.id += previousSkid; previousSkid = reference.id; }
    f.particles = getList<Particle>(b, MAX_SPARKS); f.trails = getList<Trail>(b, MAX_TRAILS);
    std::set<long> particleSlots, trailSlots;
    for (auto& p : f.particles) if (p.index < 0 || p.index >= MAX_SPARKS || p.type < 0 || p.type >= SPARK_NTYPES || p.trail < -1 || p.trail >= MAX_TRAILS || !particleSlots.insert(p.index).second)
        throw std::runtime_error("Invalid replay particle");
    for (auto& t : f.trails) if (t.index < 0 || t.index >= MAX_TRAILS || t.type < 0 || t.type >= TRAIL_NTYPES || t.first < 0 || t.first >= TRAIL_MAX_BITS || t.count < 0 || t.count > TRAIL_MAX_BITS || t.max < 0 || t.max > TRAIL_MAX_BITS || !trailSlots.insert(t.index).second)
        throw std::runtime_error("Invalid replay trail");
    f.sounds = getList<Sound>(b, 2048); f.stars = getList<Star>(b, MAX_NUM_PLAYERS * 10000);
    for (auto& s : f.sounds) if (s.effect > 65535 || s.owner < -1 || s.owner >= h.start.PlayerNum)
        throw std::runtime_error("Invalid replay sound");
    for (auto& s : f.stars) if (s.slot < 0 || s.slot >= h.start.PlayerNum || s.id < 0 || s.id >= 10000)
        throw std::runtime_error("Invalid replay star");
    for (float v : f.textures) if (!std::isfinite(v)) throw std::runtime_error("Invalid texture animation");
    if (f.lights.size() != LIGHT_MAX) throw std::runtime_error("Invalid replay lights");
    if (unpackVisual) visualFrame(f, false);
    if (b.cursor != b.data.size()) throw std::runtime_error("Unexpected replay data");
    return f;
}
// Prediction uses integer arithmetic on disk codes, so x86/x64 and compiler
// floating-point choices cannot cause drift or mismatched reconstructed hashes.
void predictField(float& field, const float& rate, int scale, int rateScale, unsigned ms) {
    uint32_t a, b; memcpy(&a, &field, 4); memcpy(&b, &rate, 4);
    if ((a | b) & 0x80000000u) return;
    int64_t value = int32_t((a >> 1) ^ (0u - (a & 1)));
    const int64_t velocity = int32_t((b >> 1) ^ (0u - (b & 1)));
    value += velocity * ms * scale / (int64_t(rateScale) * 1000);
    if (value < -1073741823 || value > 1073741823) return;
    const auto v = uint32_t(int32_t(value));
    a = (v << 1) ^ (0u - (v >> 31)); memcpy(&field, &a, 4);
}
Bytes predictBytes(const std::vector<char>& raw, const Header& h, unsigned stamp) {
    Bytes source{raw, 0}; auto f = decode(source, h, false);
    const auto ms = stamp >= f.stamp ? stamp - f.stamp : 0;
    // Long pauses and corrupt timestamps must never overflow the predictor.
    if (ms > 10000) return Bytes{raw, 0};
    for (auto& c : f.cars) {
        for (int i = 0; i < 3; ++i) predictField(c.body.pos.v[i], c.body.vel.v[i], 16, 8, ms);
        for (int i = 0; i < 4; ++i) predictField(c.wheelAngle[i], c.wheelAngVel[i], 1024, 64, ms);
    }
    for (auto& o : f.objects)
        for (int i = 0; i < 3; ++i) predictField(o.body.pos.v[i], o.body.vel.v[i], 16, 8, ms);
    for (size_t i = 0; i < f.objects.size(); ++i) if (f.objects[i].type == OBJECT_TYPE_SPLASH) {
        SPLASH_OBJ splash; memcpy(&splash, f.animations[i].data(), sizeof(splash));
        for (auto& poly : splash.Poly) {
            for (int j = 0; j < 4; ++j) for (int axis = 0; axis < 3; ++axis)
                predictField(poly.Pos[j].v[axis], poly.Vel[j].v[axis], 2, 4, ms);
            float gravity = 384; visualFloat(gravity, 4, true);
            for (auto& vel : poly.Vel) predictField(vel.v[Y], gravity, 4, 4, ms);
            predictField(poly.Frame, poly.FrameAdd, 128, 128, ms);
        }
        memcpy(f.animations[i].data(), &splash, sizeof(splash));
    }
    float one = 1; visualFloat(one, 128, true);
    for (auto& p : f.particles) {
        for (int i = 0; i < 3; ++i) predictField(p.pos.v[i], p.vel.v[i], 4, 4, ms);
        predictField(p.age, one, 128, 128, ms);
        predictField(p.spin, p.spinRate, 128, 128, ms);
        predictField(p.grow, p.growRate, 128, 128, ms);
    }
    return encode(f);
}
struct FrameReadCache {
    std::streamoff offset = -1;
    std::vector<char> bytes;
    unsigned chainLength = 0;
    bool geometryLoaded = false;
    std::vector<SkidGeometry> geometry;
    struct Entry { std::vector<char> bytes; std::streamoff end; unsigned chain; };
    std::map<std::streamoff, Entry> recent;
    std::deque<std::streamoff> insertionOrder;
    size_t recentBytes = 0;
    bool keepRecent = false;
};
FrameReadCache playbackCache;
constexpr size_t PlaybackCacheBytes = 32 * 1024 * 1024;
std::vector<std::vector<Sound>> playbackSounds;
struct ParticleCheckpoint { std::vector<Particle> particles; std::vector<Trail> trails; };
std::map<size_t, ParticleCheckpoint> particleCheckpoints;
std::deque<size_t> particleCheckpointOrder;
size_t particleCheckpointBytes = 0;
uint64_t sceneRebuilds = 0;
void rememberParticles(size_t index) {
    if (particleCheckpoints.count(index)) return;
    Frame snapshot; captureParticles(snapshot);
    const size_t bytes = snapshot.particles.capacity()*sizeof(Particle) + snapshot.trails.capacity()*sizeof(Trail);
    while (!particleCheckpointOrder.empty() &&
           (particleCheckpointBytes + bytes > 8*1024*1024 || particleCheckpointOrder.size() >= 128)) {
        auto old = particleCheckpoints.find(particleCheckpointOrder.front());
        particleCheckpointBytes -= old->second.particles.capacity()*sizeof(Particle) + old->second.trails.capacity()*sizeof(Trail);
        particleCheckpoints.erase(old); particleCheckpointOrder.pop_front();
    }
    particleCheckpoints.emplace(index, ParticleCheckpoint{std::move(snapshot.particles), std::move(snapshot.trails)});
    particleCheckpointOrder.push_back(index); particleCheckpointBytes += bytes;
}
void clearParticleCheckpoints() {
    particleCheckpoints.clear(); particleCheckpointOrder.clear(); particleCheckpointBytes = 0;
}
Bytes readFrameBytes(std::ifstream& stream, const Header& h, FrameReadCache& cache, unsigned depth = 0) {
    const auto frameOffset = stream.tellg();
    if (cache.keepRecent) {
        const auto found = cache.recent.find(std::streamoff(frameOffset));
        if (found != cache.recent.end()) {
            cache.offset = std::streamoff(frameOffset); cache.bytes = found->second.bytes;
            cache.chainLength = found->second.chain; stream.seekg(found->second.end);
            return Bytes{cache.bytes, 0};
        }
    }
    unsigned size = 0, hash = 0, rawSize = 0;
    stream.read(reinterpret_cast<char*>(&size), 4); stream.read(reinterpret_cast<char*>(&hash), 4);
    stream.read(reinterpret_cast<char*>(&rawSize), 4);
    uint64_t baseOffset = 0;
    unsigned rawHash = 0;
    stream.read(reinterpret_cast<char*>(&baseOffset), sizeof(baseOffset));
    stream.read(reinterpret_cast<char*>(&rawHash), sizeof(rawHash));
    unsigned deltaSize = 0, stamp = 0;
    stream.read(reinterpret_cast<char*>(&deltaSize), sizeof(deltaSize));
    stream.read(reinterpret_cast<char*>(&stamp), sizeof(stamp));
    if (baseOffset && (depth >= KeyframeInterval - 1 || baseOffset < sizeof(Header) || baseOffset >= uint64_t(std::streamoff(frameOffset))))
        throw std::runtime_error("Invalid replay keyframe");
    if (!stream || !size || size > MaxPacket || !deltaSize || size != deltaSize || deltaSize > MaxPacket || rawSize > MaxFrame || rawSize < 12 ||
        uint64_t(std::streamoff(frameOffset)) + 32 + size > h.geometryOffset)
        throw std::runtime_error("Invalid replay frame size");
    Bytes b; b.data.resize(size); stream.read(b.data.data(), size);
    if (!stream || checksum(b.data) != hash) throw std::runtime_error("Damaged replay frame");
    if (cache.offset == std::streamoff(frameOffset)) return Bytes{cache.bytes, 0};
    unsigned chainLength = 0;
    if (baseOffset) {
        const auto resume = stream.tellg();
        if (cache.offset != std::streamoff(baseOffset)) {
            stream.seekg(std::streamoff(baseOffset));
            readFrameBytes(stream, h, cache, depth + 1);
            stream.seekg(resume);
        }
        chainLength = cache.chainLength + 1;
        if (chainLength >= KeyframeInterval) throw std::runtime_error("Replay delta chain too long");
    }
    auto predicted = baseOffset ? predictBytes(cache.bytes, h, stamp) : Bytes{};
    b.data = fr_replay_delta::decode(b.data, predicted.data, rawSize, baseOffset ? cache.bytes : predicted.data);
    if (checksum(b.data) != rawHash) throw std::runtime_error("Damaged replay state");
    cache.offset = std::streamoff(frameOffset); cache.bytes = b.data; cache.chainLength = chainLength;
    if (cache.keepRecent) {
        constexpr size_t budget = PlaybackCacheBytes;
        while (!cache.insertionOrder.empty() && cache.recentBytes + b.data.size() > budget) {
            auto old = cache.recent.find(cache.insertionOrder.front());
            cache.recentBytes -= old->second.bytes.size(); cache.recent.erase(old); cache.insertionOrder.pop_front();
        }
        cache.recent.emplace(cache.offset, FrameReadCache::Entry{b.data, stream.tellg(), chainLength});
        cache.insertionOrder.push_back(cache.offset); cache.recentBytes += b.data.size();
    }
    return b;
}
Frame readFrame(std::ifstream& stream, const Header& h, FrameReadCache& cache) {
    if (!cache.geometryLoaded) { cache.geometry = readGeometry(stream, h); cache.geometryLoaded = true; }
    auto b = readFrameBytes(stream, h, cache);
    auto f = decode(b, h);
    f.skids.reserve(f.skidReferences.size());
    for (const auto& reference : f.skidReferences) {
        if (reference.id >= cache.geometry.size()) throw std::runtime_error("Invalid replay geometry reference");
        const auto& geometry = cache.geometry[reference.id]; Skid skid{};
        memcpy(skid.corners, geometry.corners, sizeof(skid.corners));
        skid.centre = geometry.centre; skid.mask = geometry.mask;
        memcpy(skid.rgb, reference.rgb, sizeof(skid.rgb)); f.skids.push_back(skid);
    }
    return f;
}
void prefetchReverseFrames() {
    const size_t block = appliedFrame / KeyframeInterval * KeyframeInterval;
    if (!block || playbackCache.bytes.size() * (2 * KeyframeInterval) > PlaybackCacheBytes) return;
    const auto start = std::chrono::steady_clock::now();
    unsigned count = 0;
    for (size_t i = block - KeyframeInterval; i < block; ++i) {
        if (playbackCache.recent.count(offsets[i])) continue;
        input.clear(); input.seekg(offsets[i]); readFrameBytes(input, playback, playbackCache);
        if (++count == 3 || std::chrono::steady_clock::now()-start >= std::chrono::milliseconds(1)) break;
    }
}
FrVector3 blendVector(const FrVector3& a, const FrVector3& b, float t) {
    FrVector3 result;
    for (int i = 0; i < 3; ++i) result.v[i] = a.v[i] + (b.v[i] - a.v[i]) * t;
    return result;
}
FrVector3 sampleMotion(const FrVector3& a, const FrVector3& va, const FrVector3& b, const FrVector3& vb, float t, float seconds) {
    const float t2 = t*t, t3 = t2*t;
    FrVector3 result, linear = blendVector(a, b, t), span, tangentA, tangentB;
    SubVector(&b, &a, &span);
    for (int i = 0; i < 3; ++i) {
        tangentA.v[i] = seconds * va.v[i] - span.v[i];
        tangentB.v[i] = seconds * vb.v[i] - span.v[i];
    }
    // Bound the Hermite deviation for the entire interval. Choosing the
    // fallback from the current sample's error caused mid-interval jumps.
    if ((Length(&tangentA) + Length(&tangentB)) * (4.f / 27.f) > 1.f + Length(&span)*.25f)
        return linear;
    for (int i = 0; i < 3; ++i)
        result.v[i] = (2*t3-3*t2+1)*a.v[i] + (t3-2*t2+t)*seconds*va.v[i] +
                      (-2*t3+3*t2)*b.v[i] + (t3-t2)*seconds*vb.v[i];
    return result;
}
FrMatrix3 blendRotation(FrMatrix3 a, FrMatrix3 b, float t) {
    QUATERNION qa, qb, q;
    MatToQuat(&a, &qa); MatToQuat(&b, &qb);
    NormalizeQuat(&qa); NormalizeQuat(&qb);
    ConstrainQuat2(&qa, &qb);
    const float dot = std::clamp(float(QuatDotQuat(&qa, &qb)), 0.f, 1.f);
    if (dot > .9995f) LerpQuat(&qa, &qb, t, &q);
    else {
        const float angle = acosf(dot), inverseSin = 1.f / sinf(angle);
        const float wa = sinf((1-t)*angle)*inverseSin, wb = sinf(t*angle)*inverseSin;
        for (int i = 0; i < 4; ++i) q.v[i] = wa*qa.v[i] + wb*qb.v[i];
    }
    NormalizeQuat(&q);
    FrMatrix3 result; QuatToMat(&q, &result); return result;
}
Body blendBody(const Body& a, const Body& b, float t, float seconds) {
    FrVector3 delta; SubVector(&b.pos, &a.pos, &delta);
    // Reposition/teleport events must snap, never sweep through the track.
    if (Length(&delta) > 100.f + (Length(&a.vel) + Length(&b.vel)) * seconds * 2.f) return a;
    Body result = a;
    result.pos = sampleMotion(a.pos, a.vel, b.pos, b.vel, t, seconds);
    result.vel = blendVector(a.vel, b.vel, t);
    result.ang = blendVector(a.ang, b.ang, t);
    result.matrix = blendRotation(a.matrix, b.matrix, t);
    return result;
}
Frame interpolateFrame(const Frame& a, const Frame& b, double at, bool carsOnly = false) {
    Frame result;
    result.stamp = a.stamp; result.time = a.time; result.countdown = a.countdown;
    result.visualTime = a.visualTime; result.physicsTime = a.physicsTime; result.cars = a.cars;
    if (!carsOnly) { result.objects = a.objects; result.effects = a.effects; }
    if (b.stamp <= a.stamp) return result;
    const float t = std::clamp(float((at - a.stamp) / (b.stamp - a.stamp)), 0.f, 1.f);
    const float seconds = (b.stamp - a.stamp) * .001f;
    result.visualTime = a.visualTime + unsigned(float(b.visualTime - a.visualTime) * t);
    result.physicsTime = a.physicsTime + unsigned(float(b.physicsTime - a.physicsTime) * t);
    result.time = a.time + unsigned(float(b.time - a.time) * t);
    result.countdown = unsigned((1-t)*a.countdown + t*b.countdown);
    for (auto& car : result.cars) for (const auto& other : b.cars) if (car.slot == other.slot) {
        car.body = blendBody(car.body, other.body, t, seconds);
        car.steer += (other.steer - car.steer) * t;
        car.revs += (other.revs - car.revs) * t;
        car.scale += (other.scale - car.scale) * t;
        car.power += (other.power - car.power) * t;
        if (car.reposition > 0 && other.reposition > 0) car.reposition += (other.reposition - car.reposition) * t;
        car.spinner = blendRotation(car.spinner, other.spinner, t);
        for (int i = 0; i < 4; ++i) {
            car.wheelPos[i] += (other.wheelPos[i] - car.wheelPos[i]) * t;
            const float expected = .5f * (car.wheelAngVel[i] + other.wheelAngVel[i]) * seconds;
            float delta = std::remainder(other.wheelAngle[i] - car.wheelAngle[i], float(FULL_CIRCLE));
            delta += std::round((expected-delta) / float(FULL_CIRCLE)) * float(FULL_CIRCLE);
            car.wheelAngle[i] += delta * t;
        }
        break;
    }
    if (carsOnly) return result;
    std::map<unsigned, const Object*> objects;
    for (const auto& o : b.objects) objects[o.id] = &o;
    for (auto& o : result.objects) {
        const auto found = objects.find(o.id);
        if (found != objects.end() && found->second->type == o.type)
            o.body = blendBody(o.body, found->second->body, t, seconds);
    }
    for (size_t i = 0; i < result.objects.size(); ++i) {
        if (result.objects[i].type != OBJECT_TYPE_STAR && result.objects[i].type != OBJECT_TYPE_PICKUP) continue;
        const auto found = objects.find(result.objects[i].id);
        if (found == objects.end()) continue;
        const size_t j = size_t(found->second-b.objects.data());
        auto& values = result.effects[i]; const auto& other = b.effects[j];
        if (values.size() == 9 && other.size() == 9 && values[0] == other[0] && values[1] == other[1])
            for (size_t k = 2; k < values.size(); ++k) values[k] += (other[k]-values[k])*t;
    }
    return result;
}
void applyCars(const Frame& f, bool reset) {
    replayVisualTime = f.visualTime;
    TotalRacePhysicsTime = f.physicsTime;
    TotalRaceTime = f.time; CountdownTime = f.countdown;
    for (auto& c : f.cars) {
        auto& p = Players[c.slot]; if (!p.ownedObject) continue;
        FrVector3 jump; SubVector(&c.body.pos, &p.car.Body->Centre.Pos, &jump);
        const bool teleported = Length(&jump) > 100.f + Length(&c.body.vel)*.05f;
        restoreBody(p.ownedObject, c.body);
        p.car.Laps = c.lap; p.RacePosition = c.rank; p.RaceFinishPos = c.finishRank;
        p.RaceFinishTime = c.finish; p.car.CurrentLapTime = c.lapTime;
        p.car.BestLapTime = c.best; p.car.LastLapTime = c.last; p.BombTagTimer = c.tag;
        p.PickupType = c.pickup; p.PickupNum = c.ammo; p.car.IsBomb = c.bomb; p.car.IsFox = c.fox;
        p.car.SteerAngle = c.steer; p.car.Revs = c.revs; p.car.DrawScale = c.scale;
        p.car.PowerTimer = c.power; p.car.EngineVolt = c.engine;
        p.car.RepositionTimer = c.reposition; p.car.RenderFlag = c.renderFlag; p.car.AddLit = c.addLit;
        p.car.Spinner.Matrix = c.spinner;
        p.PickupCycleType = c.cycle; p.PickupCycleSpeed = c.cycleSpeed;
        p.car.Body->ScrapeMaterial = c.scrape; p.controls.lastdx = c.dx; p.controls.lastdy = c.dy;
        for (int j = 0; j < 4; ++j) {
            auto& w = p.car.Wheel[j]; w.Pos = c.wheelPos[j]; w.AngPos = c.wheelAngle[j];
            w.Vel = c.wheelVel[j]; w.AngVel = c.wheelAngVel[j]; w.Impulse = c.wheelImpulse[j];
            w.Status = c.wheelStatus[j]; w.SkidMaterial = c.wheelMaterial[j];
            FrVector3 offset = p.car.WheelOffset[j]; offset.v[Y] += w.Pos;
            RotTransVector(&p.car.Body->Centre.WMatrix, &p.car.Body->Centre.Pos, &offset, &w.WPos);
            w.OldWPos = w.WPos;
            offset = p.car.WheelCentre[j]; offset.v[Y] += w.Pos;
            RotTransVector(&p.car.Body->Centre.WMatrix, &p.car.Body->Centre.Pos, &offset, &w.CentrePos);
            w.OldCentrePos = w.CentrePos;
            FrMatrix3 turn, spin;
            w.TurnAngle = IsWheelTurnable(&w) ? p.car.SteerAngle * w.SteerRatio : 0;
            RotationY(&turn, w.TurnAngle);
            MatMulMat(&turn, &p.car.Body->Centre.WMatrix, &w.Axes);
            RotationX(&spin, w.AngPos); MatMulMat(&spin, &w.Axes, &w.WMatrix);
        }
        InitWorldSkin(&p.car.Body->CollSkin, &p.car.Body->Centre.Pos, &p.car.Body->Centre.WMatrix);
        p.car.BBox = p.car.Body->CollSkin.BBox;
        UpdateObjectGrid(p.ownedObject);
        if ((reset || teleported) && CarHasAerial(&p.car)) SetCarAerialPos(&p.car);
    }
}
void apply(const Frame& f, bool reset) {
    applyCars(f, reset);
    replayStars = f.stars;
    FrRestoreTextureAnimationState(f.textures.data(), int(f.textures.size()));
    std::set<unsigned> present;
    for (size_t i = 0; i < f.objects.size(); ++i) {
        const auto& s = f.objects[i]; present.insert(s.id);
        auto* o = OBJ_GetObjectWithReplayID(s.id);
        if (!o && (replayEffect(s.type) || s.type == OBJECT_TYPE_FOX)) {
            FrObjectInitArg flags[4]{s.owner >= 0 ? FrObjectInitArg(&Players[s.owner]) : FrObjectInitArg(PLR_LocalPlayer), 128, 0, 0};
            if (s.type == OBJECT_TYPE_PUTTYBOMB) flags[1] = 1;
            auto body = s.body;
            o = CreateObject(&body.pos, &body.matrix, s.type, flags);
            if (o) o->ReplayStoreInfo.ID = s.id;
        }
        if (!o || o->Type != s.type) continue;
        o->flag.Draw = s.draw; o->EnvRGB = s.envRGB; restoreBody(o, s.body);
        o->player = s.owner >= 0 ? &Players[s.owner] : nullptr;
        restoreObjectState(o, f.effects[i]);
        if (o->Type == OBJECT_TYPE_FIREWORK && static_cast<FIREWORK_OBJ*>(o->Data)->Exploded)
            o->DefaultModel = -1;
        if (o->Type == OBJECT_TYPE_PUTTYBOMB)
            o->aihandler = o->renderhandler == (RENDER_HANDLER)RenderPuttyBombBang ? (AI_HANDLER)PuttyBombBang : (AI_HANDLER)PuttyBombHandler;
        if (!f.animations[i].empty()) {
            // Model slots belong to this loaded scene, not to the recording's
            // process. Preserve these bindings while restoring animation values.
            long* first = nullptr; long* second = nullptr;
            if (o->Type == OBJECT_TYPE_PLANE) first = &static_cast<PLANE_OBJ*>(o->Data)->PropModel;
            if (o->Type == OBJECT_TYPE_COPTER) {
                first = &static_cast<COPTER_OBJ*>(o->Data)->BladeModel1;
                second = &static_cast<COPTER_OBJ*>(o->Data)->BladeModel2;
            }
            if (o->Type == OBJECT_TYPE_DRAGON) {
                first = &static_cast<DRAGON_OBJ*>(o->Data)->BodyModel;
                second = &static_cast<DRAGON_OBJ*>(o->Data)->HeadModel;
            }
            if (o->Type == OBJECT_TYPE_TRAIN) {
                first = &static_cast<TRAIN_OBJ*>(o->Data)->FrontWheel;
                second = &static_cast<TRAIN_OBJ*>(o->Data)->BackWheel;
            }
            const long firstModel = first ? *first : 0, secondModel = second ? *second : 0;
            memcpy(o->Data, f.animations[i].data(), f.animations[i].size());
            if (first) *first = firstModel;
            if (second) *second = secondModel;
        }
    }
    for (auto* o = OBJ_ObjectHead; o;) {
        auto* next = o->next;
        if (o->Type != OBJECT_TYPE_CAR && !present.count(o->ReplayStoreInfo.ID)) {
            if (replayEffect(o->Type) || o->Type == OBJECT_TYPE_FOX) OBJ_FreeObject(o);
            else o->flag.Draw = FALSE;
        }
        o = next;
    }
    for (size_t i = 0; i < f.pickups.size(); ++i) {
        PickupArray[i].Mode = f.pickups[i].mode; PickupArray[i].Timer = f.pickups[i].timer;
        PickupArray[i].Pos = f.pickups[i].pos;
        PickupArray[i].Clone = f.pickups[i].clone;
    }
    std::array<bool, MAX_SPARKS> activeParticles{};
    for (const auto& p : f.particles) activeParticles[p.index] = true;
    for (int i = 0; i < MAX_SPARKS; ++i) if (!activeParticles[i]) Sparks[i].Free = TRUE;
    // A trail and its emitter must advance on the same timeline. Restoring
    // recorded trail vertices while retaining a simulated particle connects
    // two different trajectories and produces long streaks after collisions.
    std::array<bool, MAX_TRAILS> preserveTrails{};
    for (const auto& p : f.particles)
        if (!reset && !Sparks[p.index].Free && p.trail >= 0 &&
            !(f.particleUpdates[p.index / 32] & (1u << (p.index % 32))))
            preserveTrails[p.trail] = true;
    for (auto& t : SparkTrail) t.Free = TRUE;
    for (const auto& t : f.trails) {
        if (preserveTrails[t.index]) { SparkTrail[t.index].Free = FALSE; continue; }
        auto& s = SparkTrail[t.index]; s.Free = FALSE; s.Data = &TrailData[t.type];
        s.FirstTrail = t.first; s.MaxTrails = t.max; s.NTrails = t.count; memcpy(s.Pos, t.pos, sizeof(t.pos));
    }
    for (const auto& p : f.particles) {
        if (!reset && !Sparks[p.index].Free && !(f.particleUpdates[p.index / 32] & (1u << (p.index % 32)))) continue;
        auto& s = Sparks[p.index]; s.Free = FALSE; s.Data = &SparkData[p.type];
        s.Trail = p.trail < 0 ? nullptr : &SparkTrail[p.trail]; s.VisiMask = p.mask;
        s.Pos = p.pos; s.Vel = p.vel; s.Spin = p.spin; s.SpinRate = p.spinRate;
        s.Grow = p.grow; s.GrowRate = p.growRate; s.TrailTime = p.trailTime; s.Age = p.age;
    }
    NActiveSparks = int(f.particles.size()); NActiveTrails = int(f.trails.size());
    std::copy(f.lights.begin(), f.lights.end(), Light);
    WHL_NSkids = int(f.skids.size()); WHL_SkidHead = WHL_NSkids % SKID_MAX_SKIDS;
    for (size_t i = 0; i < f.skids.size(); ++i) {
        auto& s = WHL_SkidMark[i]; const auto& source = f.skids[i]; s.Support = nullptr;
        memcpy(s.Corner, source.corners, sizeof(source.corners)); s.Centre = source.centre;
        memcpy(s.RGB, source.rgb, sizeof(source.rgb)); s.VisiMask = source.mask;
    }
}
struct SceneScope {
    REAL step = TimeStep;
    unsigned long timer = TimerCurrent;
    bool previous = simulatingEffects;
    long particleMode = FrSetRecordedSparkPlayback(TRUE);
    SceneScope() { simulatingEffects = true; }
    ~SceneScope() { TimeStep = step; TimerCurrent = timer; simulatingEffects = previous; FrSetRecordedSparkPlayback(particleMode); }
};
void readSceneFrame(size_t index) {
    input.clear(); input.seekg(offsets[index]); currentFrame = readFrame(input, playback, playbackCache);
    nextFrame = index + 1 < offsets.size() ? readFrame(input, playback, playbackCache) : currentFrame;
    appliedFrame = index;
}
void playSounds(const std::vector<Sound>& sounds) {
    for (const auto& s : sounds) {
        if (s.owner >= 0 && s.effect == EFFECT_Honka) g_SoundEngine.Play3DSound(s.effect, FALSE, Players[s.owner].ownedObject, nullptr, s.frequency, s.volume);
        else if (s.spatial) g_SoundEngine.Play3DSound(s.effect, FALSE, s.pos.v[0], s.pos.v[1], s.pos.v[2], nullptr, s.frequency, s.volume);
        else g_SoundEngine.Play2DSound(s.effect, FALSE, nullptr, s.frequency, s.volume);
    }
}
void advanceSceneEffects(float seconds) {
    TimeStep = seconds;
    ++FrameCount;
    // These registries describe one update, not the whole seek interval.
    ResetMeshFxList(); ResetOilSlickList();
    // Keep the normal object/effect update alive during replay. Use the
    // recorded trajectory for cars, while running the same native visual
    // handlers as a race. Never run driver AI, pickup awards or race scoring.
    std::vector<unsigned> ids;
    for (auto* o = OBJ_ObjectHead; o; o = o->next)
        if (replayEffect(o->Type) || animationSize(o->Type) ||
            (seconds > 0 && (o->Type == OBJECT_TYPE_WATER || o->Type == OBJECT_TYPE_STREAM ||
             o->Type == OBJECT_TYPE_RIPPLE || o->Type == OBJECT_TYPE_FLAG ||
             o->Type == OBJECT_TYPE_DOLPHIN || o->Type == 76))) ids.push_back(o->ReplayStoreInfo.ID);
    for (auto id : ids) {
        auto* o = OBJ_GetObjectWithReplayID(id);
        // Rocket motion, explosions and smoke trails are already recorded.
        // Running local flight physics can mutate a recorded trail slot and
        // detonate again at a different point on a reverse seek.
        if (o && o->Type == OBJECT_TYPE_FIREWORK) continue;
        if (o && o->aihandler) o->aihandler(o);
        o = OBJ_GetObjectWithReplayID(id); // The AI handler may destroy the object.
        if (o && o->movementHandler && o->flag.Move) o->movementHandler(o);
    }
    if (seconds > 0) {
        const auto mask = CamVisiMask; CamVisiMask = 0;
        ProcessSparks(); CamVisiMask = mask;
        for (int i = 0; i < playback.start.PlayerNum; ++i)
            if (CarHasAerial(&Players[i].car)) UpdateCarAerial2(&Players[i].car, seconds);
        ProcessTextureAnimations();
        UpdateWindField();
    }
}
void resetScene(size_t target) {
    ++sceneRebuilds;
    SceneScope scope;
    // Rebuild from a nearby full checkpoint, then replay the intervening events.
    // This clears stale explosions, trails and object-owned animation meshes.
    std::vector<unsigned> ids;
    for (auto* o = OBJ_ObjectHead; o; o = o->next)
        if (replayEffect(o->Type) || o->Type == OBJECT_TYPE_FOX) ids.push_back(o->ReplayStoreInfo.ID);
    for (auto id : ids) if (auto* o = OBJ_GetObjectWithReplayID(id)) OBJ_FreeObject(o);
    // Reuse already simulated particle checkpoints when reversing through a
    // sample, instead of re-running up to a second of physics every render.
    const auto cached = particleCheckpoints.find(target);
    readSceneFrame(cached != particleCheckpoints.end() ? target : target - target % ParticleCorrectionInterval);
    sceneTime = currentFrame.stamp;
    TimeStep = 0; TimerCurrent = currentFrame.visualTime;
    if (cached != particleCheckpoints.end()) {
        Frame restored = currentFrame;
        restored.particles = cached->second.particles; restored.trails = cached->second.trails;
        apply(restored, true);
    } else apply(currentFrame, true);
    advanceSceneEffects(0);
}
void sampleCollectibles(double at) {
    const float t = nextFrame.stamp > currentFrame.stamp ? std::clamp(float((at-currentFrame.stamp)/(nextFrame.stamp-currentFrame.stamp)), 0.f, 1.f) : 0;
    for (size_t i = 0; i < currentFrame.pickups.size(); ++i) {
        auto& p = PickupArray[i]; const auto& a = currentFrame.pickups[i];
        p.Mode = a.mode; p.Timer = a.timer; p.Pos = a.pos;
        p.Clone = a.clone;
        if (i < nextFrame.pickups.size() && nextFrame.pickups[i].mode == a.mode) {
            const auto& b = nextFrame.pickups[i]; p.Timer += (b.timer-a.timer)*t; p.Pos = blendVector(a.pos, b.pos, t);
        }
        FrUpdatePickupVisual(&p, replayVisualTime);
    }
    replayStars = currentFrame.stars;
    for (auto& s : replayStars) s.age += float(at-currentFrame.stamp)*.001f;
    GlobalPickupFlash = (std::max)(0.f, currentFrame.pickupFlash - float(at-currentFrame.stamp)*.001f);
}
MODEL* carEffectModel(OBJECT* o) {
    switch (o->Type) {
        case OBJECT_TYPE_TURBO: return &static_cast<TURBO2_OBJ*>(o->Data)->Model;
        case OBJECT_TYPE_ELECTROZAPPED: return &static_cast<ELECTROZAPPED_OBJ*>(o->Data)->Model;
        case OBJECT_TYPE_ELECTROPULSE: return &static_cast<ELECTROPULSE_OBJ*>(o->Data)->Model;
        case OBJECT_TYPE_BOMBGLOW: return &static_cast<BOMBGLOW_OBJ*>(o->Data)->Model;
        default: return nullptr;
    }
}
void sampleCarEffectMeshes(double at) {
    SceneScope scope;
    TimeStep = 0;
    // Stable per-object/vertex phases retain the native animation rates.
    // Sampling absolute replay time makes direction changes and repeated seeks
    // independent of constructor randomness and the number of rebuild steps.
    for (auto* o = OBJ_ObjectHead; o;) {
        auto* next = o->next;
        const bool turbo = o->Type == OBJECT_TYPE_TURBO;
        if (auto* mesh = carEffectModel(o)) {
            MODEL& model = *mesh;
            uint32_t seed = o->ReplayStoreInfo.ID ^ 0x9e3779b9u;
            auto random = [&]() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return float(seed & 0xffffu) / 65536.f; };
            for (long i = 0; i < model.VertNum; ++i) {
                const float phase = random() * RAD;
                const float rate = (1.f + random() * (turbo ? 2.f : 5.f)) * (random() < .5f ? -1.f : 1.f);
                const float time = float(std::remainder(double(phase) + at * .001 * rate, double(RAD)));
                if (turbo) {
                    auto& v = reinterpret_cast<TURBO2_VERT*>(model.VertPtr + model.VertNum)[i];
                    v.Time = time; v.TimeAdd = rate;
                } else if (o->Type == OBJECT_TYPE_ELECTROZAPPED) {
                    auto& v = reinterpret_cast<ELECTROZAPPED_VERT*>(model.VertPtr + model.VertNum)[i];
                    v.Time = time; v.TimeAdd = rate;
                } else if (o->Type == OBJECT_TYPE_BOMBGLOW) {
                    auto& v = reinterpret_cast<BOMBGLOW_VERT*>(model.VertPtr + model.VertNum)[i];
                    v.Time = time; v.TimeAdd = rate;
                } else {
                    auto& v = reinterpret_cast<ELECTROPULSE_VERT*>(model.VertPtr + model.VertNum)[i];
                    v.Time = time; v.TimeAdd = rate;
                    model.VertPtr[i].tu = sinf(time) * (24.f / 256.f) + (96.f / 256.f);
                    model.VertPtr[i].tv = cosf(time) * (24.f / 256.f) + (96.f / 256.f);
                }
            }
            if (turbo) Turbo2Handler(o);
            else if (o->Type == OBJECT_TYPE_ELECTROZAPPED) ElectroZappedHandler(o);
            else if (o->Type == OBJECT_TYPE_BOMBGLOW) BombGlowHandler(o);
            else {
                // Refresh only render UVs; the pulse gameplay handler can zap
                // cars and create objects even with a zero time step.
                for (long i = 0; i < model.PolyNum; ++i) {
                    auto& p = model.PolyPtr[i];
                    p.tu0 = p.v0->tu; p.tv0 = p.v0->tv;
                    p.tu1 = p.v1->tu; p.tv1 = p.v1->tv;
                    p.tu2 = p.v2->tu; p.tv2 = p.v2->tv;
                    if (p.Type & POLY_QUAD) { p.tu3 = p.v3->tu; p.tv3 = p.v3->tv; }
                }
            }
        }
        o = next;
    }
}
void updateScene(double target, bool seek) {
    const auto it = std::upper_bound(stamps.begin(), stamps.end(), unsigned(target));
    const size_t index = it == stamps.begin() ? 0 : size_t(it-stamps.begin()-1);
    seek = seek || sceneTime < 0 || appliedFrame == size_t(-1) || target < sceneTime || target-sceneTime > 250;
    if (seek) { if (!continuousScrub) g_SoundEngine.StopOneShots(); resetScene(index); }
    NPhysicsLoops = 0;
    while (sceneTime < target) {
        if (appliedFrame + 1 < offsets.size() && sceneTime >= nextFrame.stamp) {
            readSceneFrame(appliedFrame + 1);
            { SceneScope scope; TimeStep = 0; TimerCurrent = currentFrame.visualTime; apply(currentFrame, false); advanceSceneEffects(0); }
            rememberParticles(appliedFrame);
            if (!seek && !paused && !continuousScrub) playSounds(currentFrame.sounds);
            continue;
        }
        const double end = (std::min)(sceneTime + PHYSICSTIMESTEP, double(nextFrame.stamp));
        if (end <= sceneTime || end > target) break;
        SceneScope scope;
        auto pose = interpolateFrame(currentFrame, nextFrame, end, true);
        applyCars(pose, false); TimerCurrent = pose.visualTime;
        TimeStep = 0;
        BuildAllCarWorldMatrices();
        UpdateGravityField(pose.physicsTime*.001f, CurrentLevelInfo.RockX, CurrentLevelInfo.RockZ, CurrentLevelInfo.RockTimeX, CurrentLevelInfo.RockTimeZ);
        advanceSceneEffects(float(end-sceneTime)*.001f);
        sceneTime = end; ++NPhysicsLoops;
    }
    // Boundary events also apply when the transport lands exactly on a sample.
    if (appliedFrame + 1 < offsets.size() && nextFrame.stamp <= target && nextFrame.stamp <= sceneTime) {
        readSceneFrame(appliedFrame + 1);
        { SceneScope scope; TimeStep = 0; TimerCurrent = currentFrame.visualTime; apply(currentFrame, false); advanceSceneEffects(0); }
        rememberParticles(appliedFrame);
        if (!seek && !paused && !continuousScrub) playSounds(currentFrame.sounds);
    }
    displayedFrame = interpolateFrame(currentFrame, nextFrame, target);
    applyCars(displayedFrame, false);
    for (size_t i = 0; i < displayedFrame.objects.size(); ++i) {
        const auto& state = displayedFrame.objects[i];
        auto* o = OBJ_GetObjectWithReplayID(state.id);
        if (!o || o->Type != state.type) continue;
        restoreBody(o, state.body);
        if (state.type == OBJECT_TYPE_STAR || state.type == OBJECT_TYPE_PICKUP)
            restoreObjectState(o, displayedFrame.effects[i]);
    }
    sampleCollectibles(target);
    sampleCarEffectMeshes(target);
    const auto step = TimeStep; TimeStep = 0; BuildAllCarWorldMatrices(); TimeStep = step;
    if (seek && !continuousScrub) InitCamPos(CAM_MainCamera);
}
void prepareEffects() {
    for (auto* o = OBJ_ObjectHead; o; o = o->next) {
        if (o->Type == OBJECT_TYPE_SHOCKWAVE) {
            auto& s = *static_cast<SHOCKWAVE_OBJ*>(o->Data); auto& p = o->body.Centre.Pos;
            SetBBox(&s.Box, p.v[0]-s.Reach, p.v[0]+s.Reach, p.v[1]-s.Reach, p.v[1]+s.Reach, p.v[2]-s.Reach, p.v[2]+s.Reach);
            AddWorldMeshFx(ShockwaveWorldMeshFxChecker, o); AddModelMeshFx(ShockwaveModelMeshFxChecker, o);
        } else if (o->Type == OBJECT_TYPE_PUTTYBOMB && o->renderhandler == (RENDER_HANDLER)RenderPuttyBombBang) {
            auto& s = *static_cast<PUTTYBOMB_OBJ*>(o->Data); const float reach = s.SphereRadius + PUTTYBOMB_PUSH_RANGE;
            SetBBox(&s.Box, s.Pos.v[0]-reach, s.Pos.v[0]+reach, s.Pos.v[1]-reach, s.Pos.v[1]+reach, s.Pos.v[2]-reach, s.Pos.v[2]+reach);
            if (s.Timer < PUTTYBOMB_SPHERE_TIME) { AddWorldMeshFx(PuttyBombWorldMeshFxChecker, o); AddModelMeshFx(PuttyBombModelMeshFxChecker, o); }
        }
    }
}
void selectCamera() {
    PLR_LocalPlayer = &Players[viewed];
    if (cameraMode < 3) FrSetDrivingCameraView(CAM_MainCamera, PLR_LocalPlayer->ownedObject,
                                             cameraMode == 1 ? 2 : cameraMode == 2 ? 1 : 0);
    else SetCameraRail(CAM_MainCamera, PLR_LocalPlayer->ownedObject, CAM_RAIL_DYNAMIC_MONO);
}
void load(const std::filesystem::path& path, bool metadataOnly = false) {
    std::ifstream metadata(path, std::ios::binary); Header h;
    metadata.read(reinterpret_cast<char*>(&h), sizeof(h));
    if (!metadata || memcmp(h.magic, "FVREPLAY", 8) || h.version != ReplayVersion || h.bytes != sizeof(Header) ||
        !h.frames || h.frames > 2000000 || h.start.PlayerNum < 1 || h.start.PlayerNum > MAX_NUM_PLAYERS ||
        h.physics < 0 || h.physics >= MODE_NMODES ||
        h.start.LocalPlayerNum < 0 || h.start.LocalPlayerNum >= h.start.PlayerNum ||
        !memchr(h.start.LevelDir, 0, MAX_PATH)) throw std::runtime_error("Unsupported or damaged replay");
    const long level = GetLevelNum(h.start.LevelDir);
    if (level < 0 || !DoesLevelExist(level)) throw std::runtime_error("Replay track is not installed");
    for (int i = 0; i < h.start.PlayerNum; ++i) {
        if (!memchr(h.cars[i], 0, MAX_PATH) || !memchr(h.skins[i], 0, MAX_PATH) || !memchr(h.start.PlayerData[i].Name, 0, MAX_PLAYER_NAME))
            throw std::runtime_error("Invalid replay identity");
        long car = -1;
        for (long j = 0; j < NCarTypes; ++j) if (!_stricmp(FrCarParameters(j), h.cars[i])) { car = j; break; }
        if (car < 0) throw std::runtime_error("A replay car is not installed");
        int skin = -1;
        for (int j = 0; j < FrCarSkinCount(car); ++j) if (!_stricmp(FrCarSkinTexture(car, j), h.skins[i])) { skin = j; break; }
        if (skin < 0) throw std::runtime_error("A replay skin is not installed");
        h.start.PlayerData[i].CarType = car; h.start.PlayerData[i].SkinNum = skin;
        h.start.PlayerData[i].PlayerType = PLAYER_REPLAY; h.start.PlayerData[i].GridNum = i;
    }
    if (metadataOnly) {
        playback = h; pending = true; queuedReplay = path;
        return;
    }
    ReplayStream candidate(path); Header expandedHeader;
    candidate.read(reinterpret_cast<char*>(&expandedHeader), sizeof(expandedHeader));
    h.geometryOffset = expandedHeader.geometryOffset;
    FrameReadCache validationCache;
    long syntheticId = h.start.PlayerNum;
    std::vector<std::streamoff> index;
    std::vector<unsigned> times;
    std::vector<std::vector<unsigned>> marks(h.start.PlayerNum);
    std::vector<std::vector<Sound>> sounds;
    sounds.reserve(h.frames);
    std::vector<long> previousLap(h.start.PlayerNum, -1);
    for (unsigned i = 0; i < h.frames; ++i) {
        index.push_back(candidate.tellg()); auto f = readFrame(candidate, h, validationCache);
        sounds.push_back(std::move(f.sounds));
        // Negative IDs belong to track instances. Reserve every positive ID in
        // the archive before native effect handlers can spawn their own objects.
        for (const auto& o : f.objects) if (o.id < 0x80000000u) {
            if (o.id >= 0x40000000u) throw std::runtime_error("Invalid replay object identity");
            syntheticId = (std::max)(syntheticId, long(o.id) + 1);
        }
        if ((i && f.stamp < times.back()) || f.stamp > h.duration) throw std::runtime_error("Invalid replay timeline");
        times.push_back(f.stamp);
        for (auto& c : f.cars) {
            if (previousLap[c.slot] >= 0 && c.lap > previousLap[c.slot]) marks[c.slot].push_back(f.stamp);
            previousLap[c.slot] = c.lap;
        }
    }
    if (uint64_t(std::streamoff(candidate.tellg())) != h.geometryOffset) throw std::runtime_error("Unexpected replay frame trailer");
    playbackCache = {}; playbackCache.geometry = std::move(validationCache.geometry); playbackCache.geometryLoaded = true;
    playbackCache.keepRecent = true; playbackSounds = std::move(sounds);
    clearParticleCheckpoints();
    candidate.clear(); input = std::move(candidate); playback = h;
    firstSyntheticObjectId = syntheticId;
    offsets = std::move(index); stamps = std::move(times); lapMarks = std::move(marks);
    pending = true; playing = false;
}
void launch(const std::filesystem::path& path) {
    try {
        load(path, true);
        g_bTitleScreenRunGame = TRUE; g_pMenuHeader->ClearMenuHeader(); g_pActiveStateEngine = nullptr;
    } catch (const std::exception& e) { message(std::wstring(e.what(), e.what() + strlen(e.what()))); }
}
void refreshBrowserRows(FrMenuHeader* h) {
    const int count = (std::min)(browserVisible, int(files.size()));
    for (int row = 0; row < count; ++row)
        h->menuItems[row]->Data = (void*)browserLabels[browserOffset + row].c_str();
}
void createBrowser(FrMenuHeader* h, MENU* menu) {
    files.clear(); std::error_code ec;
    for (auto& e : std::filesystem::directory_iterator(archiveDirectory(), ec)) if (e.is_regular_file() && e.path().extension() == ".fvr") files.push_back(e.path());
    std::sort(files.rbegin(), files.rend());
    browserOffset = std::clamp(browserOffset, 0, (std::max)(0, int(files.size()) - browserVisible));
    browserLabels.clear(); browserLabels.reserve(files.size());
    for (const auto& file : files) {
        auto label = file.stem().wstring().substr(0, 19);
        Header metadata; std::ifstream info(file, std::ios::binary); info.read(reinterpret_cast<char*>(&metadata), sizeof(metadata));
        if (info && !memcmp(metadata.magic, "FVREPLAY", 8) && memchr(metadata.start.LevelDir, 0, MAX_PATH)) {
            const auto level = GetLevelNum(metadata.start.LevelDir);
            if (level >= 0) label += L"  " + std::wstring(GetLevelInfo(level)->strName);
        }
        browserLabels.push_back(std::move(label));
    }
    const int count = (std::min)(browserVisible, int(files.size()));
    if (!count) h->AddMenuItem(L"No saved replays", MENU_ITEM_INACTIVE);
    for (int row = 0; row < count; ++row) h->AddMenuItem(browserLabels[browserOffset + row].c_str());
    h->AddMenuItem(TEXT_NONE, MENU_ITEM_INACTIVE);
    h->AddMenuItem(L"Back");
    menu->CurrentItemIndex = count ? std::clamp(int(menu->CurrentItemIndex), 0, count + 1) : 2;
    if (count && menu->CurrentItemIndex == count) menu->CurrentItemIndex = count + 1;
}
BOOL handleBrowser(FrMenuHeader* h, DWORD action);
bool scrollBrowserWheel(FrMenuHeader* h, float delta) {
    browserWheel += delta;
    const int steps = std::clamp(int(browserWheel), -100, 100);
    browserWheel -= steps;
    bool moved = false;
    for (int i = 0; i < (std::abs)(steps); ++i)
        moved |= handleBrowser(h, steps > 0 ? MENU_INPUT_UP : MENU_INPUT_DOWN) != FALSE;
    return moved;
}

class BrowserEngine : public CUIStateEngine {
    void HandleEnterFromChild() override { m_State = 0; }
public:
    WCHAR* DebugGetName() override { return L"Replays"; }
    HRESULT Process() override {
        if (!m_State) { g_pMenuHeader->SetNextMenu(&browser); m_State = 1; }
        if (g_pMenuHeader->activeMenu == &browser && g_pMenuHeader->m_State == MENU_STATE_PROCESSING && !FrInputSuppressed()) {
            const bool moved = scrollBrowserWheel(g_pMenuHeader, FrDesktopMouseWheel());
            if (moved) g_SoundEngine.Play2DSound(gMenuInputSFXIndex[MENU_INPUT_DOWN], FALSE, nullptr, 44100);
        }
        g_pMenuHeader->HandleMenus(); return S_FALSE;
    }
} browserEngine;
BOOL handleBrowser(FrMenuHeader* h, DWORD action) {
    const int count = (std::min)(browserVisible, int(files.size()));
    const int back = count ? count + 1 : 2;
    const int row = h->activeMenu->CurrentItemIndex;
    if (action == MENU_INPUT_UP || action == MENU_INPUT_DOWN) {
        if (count && row == back) {
            browserOffset = action == MENU_INPUT_UP ? (std::max)(0, int(files.size()) - browserVisible) : 0;
            h->activeMenu->CurrentItemIndex = action == MENU_INPUT_UP ? count - 1 : 0;
            refreshBrowserRows(h);
            return TRUE;
        }
        if (count && ((action == MENU_INPUT_UP && row == 0 && browserOffset > 0) ||
                      (action == MENU_INPUT_DOWN && row == count - 1 && browserOffset + count < int(files.size())))) {
            browserOffset += action == MENU_INPUT_UP ? -1 : 1;
            refreshBrowserRows(h);
            return TRUE;
        }
        return action == MENU_INPUT_UP ? SelectPreviousMenuItem(h, h->activeMenu, nullptr)
                                       : SelectNextMenuItem(h, h->activeMenu, nullptr);
    }
    if (action == MENU_INPUT_BACK || (action == MENU_INPUT_SELECT && row == back)) { browserEngine.Return(); return TRUE; }
    if (action != MENU_INPUT_SELECT) return FALSE;
    if (row < count) launch(files[browserOffset + row]);
    return TRUE;
}
void createResults(FrMenuHeader* h, MENU*) {
    h->AddMenuItem(L"Save replay");
    h->AddMenuItem(continuationSent ? L"Waiting for other players" : continueResult ? L"Continue championship" : fr_online::active() ? L"Return to waiting room" : L"Return to game mode selection",
        continuationSent ? MENU_ITEM_INACTIVE : MENU_ITEM_ACTIVE | MENU_ITEM_SELECTABLE);
    if (fr_online::championshipInProgress()) h->AddMenuItem(L"Leave online");
}
class ResultEngine : public CStateEngine {
    void HandleEnterFromChild() override { m_State = 0; }
public:
    WCHAR* DebugGetName() override { return L"Race finished"; }
    HRESULT Process() override {
        if (!m_State) {
            resultSlide = (std::min)(1.f, resultSlide + (std::max)(0.f, float(RealTimeStep)) / .3f);
            if (resultSlide < 1.f) return S_FALSE;
            g_pMenuHeader->SetNextMenu(&resultMenu); m_State = 1;
        }
        g_pMenuHeader->HandleMenus(); return S_FALSE;
    }
} resultEngine;
BOOL handleResults(FrMenuHeader* h, DWORD action) {
    if (action == MENU_INPUT_UP) return SelectPreviousMenuItem(h, h->activeMenu, nullptr);
    if (action == MENU_INPUT_DOWN) return SelectNextMenuItem(h, h->activeMenu, nullptr);
    if (action != MENU_INPUT_SELECT) return action == MENU_INPUT_BACK;
    if (!h->activeMenu->CurrentItemIndex) FrReplaySavePrompt();
    else if (h->activeMenu->CurrentItemIndex == 2 && fr_online::active()) {
        fr_online::leave(); GameLoopQuit = GAMELOOP_QUIT_FRONTEND;
    } else if (continueResult) {
        continueResult();
        if (GameLoopQuit == GAMELOOP_QUIT_OFF) { continuationSent = true; h->SetNextMenu(&resultMenu); }
    }
    else if (fr_online::active()) fr_online::returnWaitingRoom();
    else GameLoopQuit = GAMELOOP_QUIT_FRONTEND;
    return TRUE;
}
void initMenus() {
    browser = {(intptr_t)L"Replays", MENU_DEFAULT | MENU_CENTRE_X | MENU_CENTRE_Y, createBrowser, handleBrowser, nullptr, 0, 0};
    resultMenu = {(intptr_t)L"Race finished", MENU_DEFAULT | MENU_CENTRE_X | MENU_CENTRE_Y, createResults, handleResults, nullptr, 0, 0};
}
void save(const std::filesystem::path& preview = {}) {
    if (!FrReplayCanSave()) throw std::runtime_error(recordingFailed ? "Replay recording failed (check free disk space)." : "No recorded race is available.");
    recorderWorker.drain();
    if (recordingFailed) throw std::runtime_error("Replay recording failed (check free disk space).");
    output.flush(); if (!output) throw std::runtime_error("Could not flush replay recording.");
    std::filesystem::create_directories(archiveDirectory());
    SYSTEMTIME t; GetLocalTime(&t); wchar_t name[128];
    swprintf(name, L"%04u-%02u-%02u %02u-%02u-%02u-%03u-%lu.fvr", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, GetCurrentProcessId());
    auto dest = preview.empty() ? archiveDirectory() / name : preview; auto part = dest; part += L".tmp";
    try {
        std::ifstream source(temporary, std::ios::binary); std::ofstream target(part, std::ios::binary | std::ios::trunc);
        auto header = recording;
        header.geometryOffset = sizeof(Header) + std::filesystem::file_size(temporary);
        header.geometryCount = unsigned(recordedGeometry.size());
        target.write(reinterpret_cast<const char*>(&header), sizeof(header));
        target << source.rdbuf(); writeGeometry(target); target.flush();
        if (!source || !target) throw std::runtime_error("Could not write replay (check free disk space).");
        target.close(); std::filesystem::rename(part, dest);
        if (preview.empty()) lastSaved = dest;
        printf("Replay recording: %u frames, %llu bytes, main thread %.3f ms/sample (%u samples), %u ms, %ld players\n", recording.frames,
            static_cast<unsigned long long>(std::filesystem::file_size(dest)), captureMilliseconds / (std::max)(1u, captureSamples), captureSamples, recording.duration, recording.start.PlayerNum);
    } catch (...) { std::error_code ec; std::filesystem::remove(part, ec); throw; }
}
}

bool FrReplayPlaying() { return playing; }
bool FrReplaySimulatingEffects() { return simulatingEffects; }
unsigned long FrReplayVisualTime() { return replayVisualTime; }
bool FrReplayResultsOpen() { return postRace; }
float FrReplayResultsOffset() { return -600.f * resultSlide * resultSlide * (3 - 2 * resultSlide); }
bool FrReplayCanSave() { return recordingActive && !playing && !recordingFailed && recording.frames; }
bool FrReplayRecordingAllowed() {
    if (FrSplitInput.racing || fr_online::active()) return true;
    return GameSettings.GameType != GAMETYPE_TRIAL && GameSettings.GameType != GAMETYPE_TESTDRIVE && GameSettings.GameType != GAMETYPE_PRACTICE &&
           GameSettings.GameType != GAMETYPE_TRAINING;
}
bool FrReplayPrepareLaunch() {
    if (!pending) return false;
    void FrApplyRaceRenderSettings();
    FrApplyRaceRenderSettings();
    pending = false; playing = true; FrSplitInput = {};
    StartData = playback.start; StartDataStorage = StartData;
    GameSettings.GameType = GAMETYPE_REPLAY; GameSettings.MultiType = MULTITYPE_NONE;
    GameSettings.Level = GetLevelNum(StartData.LevelDir); GameSettings.PlayMode = playback.physics;
    GameSettings.Mirrored = StartData.Mirrored; GameSettings.Reversed = StartData.Reversed;
    GameSettings.AllowPickups = StartData.AllowPickups; GameSettings.NumberOfLaps = StartData.Laps;
    return true;
}
bool FrReplayFinishLaunch() {
    if (queuedReplay.empty()) return true;
    const auto path = queuedReplay; queuedReplay.clear();
    try {
        load(path);
        FrReplayPrepareLaunch();
    } catch (const std::exception& e) {
        pending = playing = false;
        message(std::wstring(e.what(), e.what() + strlen(e.what())));
        return false;
    }
    return true;
}
void FrReplayViewCurrent() {
    try {
        previewReplay = temporary; previewReplay += L".view.fvr";
        std::error_code ec; std::filesystem::remove(previewReplay, ec);
        save(previewReplay);
        load(previewReplay, true);
        GameLoopQuit = GAMELOOP_QUIT_REPLAY;
        g_pMenuHeader->SetNextMenu(nullptr);
        SetFadeEffect(FADE_DOWN);
    } catch (const std::exception& e) {
        message(std::wstring(e.what(), e.what() + strlen(e.what())));
    }
}
void FrReplayRaceLoaded() {
    if (FrBackdropRacing || FrBackdropKeepMenus) return;
    postRace = false; resultSlide = 0;
    if (playing) {
        ReplayID = (std::max)(ReplayID, firstSyntheticObjectId);
        position = 0; paused = false; speedIndex = 2; viewed = playback.start.LocalPlayerNum; cameraMode = 0; button = 0;
        appliedFrame = size_t(-1); sceneTime = -1; hudHidden = false; mouseHeld = true; timelineDragging = false; transportHeld = ~0u; selectCamera(); return;
    }
    if (ReplayMode) return;
    recordingActive = false;
    recorderWorker.stop();
    recordedGeometry.clear(); geometryIds.clear();
    output.close(); output.clear(); recording = Header{}; recording.start = StartData; recording.physics = GameSettings.PlayMode;
    recordingFailed = false; recordClock = 0; lastCapture = 0; pendingSounds.clear();
    if (!FrReplayRecordingAllowed()) return;
    recordingActive = true;
    recordingPhysicsStart = TotalRacePhysicsTime;
    captureDueAt = 0;
    captureMilliseconds = 0; captureSamples = 0;
    for (int i = 0; i < StartData.PlayerNum; ++i) {
        strncpy(recording.cars[i], FrCarParameters(StartData.PlayerData[i].CarType), MAX_PATH-1);
        strncpy(recording.skins[i], FrCarSkinTexture(StartData.PlayerData[i].CarType, int(StartData.PlayerData[i].SkinNum)), MAX_PATH-1);
    }
    try {
        std::filesystem::create_directories("cache");
        temporary = std::filesystem::path("cache") / ("replay-recording-" + std::to_string(GetCurrentProcessId()) + ".tmp");
        output.open(temporary, std::ios::binary | std::ios::trunc);
        if (!output) recordingFailed = true;
        else recorderWorker.start();
    } catch (...) { recordingFailed = true; }
    FrReplayRecordFrame();
}
void FrReplayUnload() {
    clearParticleCheckpoints();
    FrSetReplayAudioRate(1); previousAudioRate = 1; continuousScrub = false;
    if (playing && !FrBackdropRacing) { playing = false; input.close(); offsets.clear(); stamps.clear(); playbackCache = {}; playbackSounds.clear(); }
    if (!FrBackdropRacing && queuedReplay.empty() && !previewReplay.empty()) {
        std::error_code ec; std::filesystem::remove(previewReplay, ec); previewReplay.clear();
    }
    if (!FrBackdropRacing) {
        recordingActive = false; recorderWorker.stop(); output.close(); postRace = false; resultSlide = 0;
        if (!temporary.empty()) { std::error_code ec; std::filesystem::remove(temporary, ec); }
    }
}
void FrReplayRecordFrame() {
    if (!recordingActive || playing || ReplayMode || FrBackdropRacing || recordingFailed || postRace) return;
    // Pose timestamps must follow the physics clock, not render-frame timing.
    // Otherwise an 8 ms physics tick is assigned a different time at each FPS.
    if (!GameSettings.Paws || fr_online::active()) recordClock = unsigned(TotalRacePhysicsTime - recordingPhysicsStart);
    if (recording.frames && recordClock < captureDueAt) return;
    // Keep sound events pending and try again next tick if storage falls behind.
    // Gameplay never waits for compression or disk writes.
    if (!recorderWorker.hasCapacity()) return;
    const auto captureStart = std::chrono::steady_clock::now();
    try {
        recorderWorker.submit(capture());
        ++recording.frames; recording.duration = lastCapture = unsigned(recordClock);
        captureDueAt = (std::floor(recordClock / (1000. / CaptureRate)) + 1) * (1000. / CaptureRate);
    } catch (...) { recordingFailed = true; }
    captureMilliseconds += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - captureStart).count();
    ++captureSamples;
}
void FrReplaySavePrompt() {
    try { save(); message(L"Replay saved successfully.\n" + lastSaved.filename().wstring()); }
    catch (const std::exception& e) { message(L"Replay could not be saved.\n" + std::wstring(e.what(), e.what()+strlen(e.what()))); }
}
void FrReplayOpenBrowser() { initMenus(); browserOffset = 0; browserWheel = 0; browser.CurrentItemIndex = 0; browserEngine.MakeActive(); }
void FrReplayOpenResults(void (*continueRace)()) {
    continueResult = continueRace; continuationSent = false;
    FrReplayRecordFrame(); postRace = true; initMenus();
    g_pMenuHeader->ClearMenuHeader(); resultEngine.MakeActive(nullptr);
    g_Controllers[0].dwMenuInput = MENU_INPUT_CODE_NONE;
}
void FrReplayUpdate() {
    Reset3dPolyList(); ResetSemiList(); ResetMeshFxList();
    auto key = g_Controllers[0].dwMenuInput;
    bool seek = appliedFrame == size_t(-1);
    const bool wasPaused = paused;
    const double oldPosition = position;
    float scrub = archiveTesting ? testScrubRate : 0;
    if (!archiveTesting) {
        key = MENU_INPUT_CODE_NONE;
        float x = 0, y = 0;
        const bool down = (SDL_GetMouseState(&x, &y) & SDL_BUTTON_LMASK) != 0;
        auto* window = SDL_GetKeyboardFocus();
        if (window && !FrInputSuppressed()) {
            const auto* keys = SDL_GetKeyboardState(nullptr);
            auto* pad = SDL_GetGamepadFromID(FrActiveMenuGamepad());
            const auto pb = [&](SDL_GamepadButton b) { return pad && SDL_GetGamepadButton(pad,b); };
            const bool actions[] = {
                keys[SDL_SCANCODE_SPACE] || pb(SDL_GAMEPAD_BUTTON_SOUTH) || pb(SDL_GAMEPAD_BUTTON_START), false, false,
                keys[SDL_SCANCODE_S] || pb(SDL_GAMEPAD_BUTTON_DPAD_UP),
                keys[SDL_SCANCODE_P] || pb(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER),
                keys[SDL_SCANCODE_C] || pb(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER),
                keys[SDL_SCANCODE_ESCAPE] || pb(SDL_GAMEPAD_BUTTON_EAST),
                keys[SDL_SCANCODE_F] || pb(SDL_GAMEPAD_BUTTON_NORTH),
                keys[SDL_SCANCODE_H] || pb(SDL_GAMEPAD_BUTTON_WEST)};
            unsigned held=0;
            for(int i=0;i<9;++i) if(actions[i]) {
                held |= 1u<<i;
                if(!(transportHeld & (1u<<i))) { button=i; key=MENU_INPUT_CODE_A_BUTTON; }
            }
            transportHeld=held;
            if(pad) scrub=triggerRate(SDL_GetGamepadAxis(pad,SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)/32767.f)
                -triggerRate(SDL_GetGamepadAxis(pad,SDL_GAMEPAD_AXIS_LEFT_TRIGGER)/32767.f);
            if(keys[SDL_SCANCODE_LEFT] || keys[SDL_SCANCODE_RIGHT])
                scrub=(int(keys[SDL_SCANCODE_RIGHT])-int(keys[SDL_SCANCODE_LEFT]))*(keys[SDL_SCANCODE_LSHIFT]?16.f:2.f);
            int w,h; SDL_GetWindowSize(window,&w,&h);
            x=320+(x*640.f/(std::max)(1,w)-320)/(std::min)(1.f,FrHorizontalScale());
            y=240+(y*480.f/(std::max)(1,h)-240)/(std::min)(1.f,1.f/FrHorizontalScale());
            if(!down) timelineDragging=false;
            if(!hudHidden && SDL_GetMouseFocus()==window && down && !mouseHeld) {
                if(y>=378 && y<=402 && x>=38 && x<=602) timelineDragging=true;
                else if(y>=405 && y<=457 && x>=18 && x<=618) {
                    button=std::clamp(int((x-18)/(600.f/9)),0,8);
                    if(button!=1 && button!=2) key=MENU_INPUT_CODE_A_BUTTON;
                }
            }
            if(timelineDragging) { position=timelinePosition(x,playback.duration); seek=true; scrub=0; }
            else if(!hudHidden && down && y>=405 && y<=457 && x>=18+600.f/9 && x<218) scrub=x<18+1200.f/9?-2.f:2.f;
        } else { timelineDragging=false; transportHeld=~0u; }
        mouseHeld=down;
    }
    if (key == MENU_INPUT_CODE_LEFT) button = (button+8)%9;
    if (key == MENU_INPUT_CODE_RIGHT) button = (button+1)%9;
    if (key == MENU_INPUT_CODE_START_BUTTON) paused = !paused;
    if (key == MENU_INPUT_CODE_B_BUTTON) GameLoopQuit = GAMELOOP_QUIT_FRONTEND;
    if (key == MENU_INPUT_CODE_A_BUTTON) {
        if (button == 0) { if (position >= playback.duration) position = 0; paused = !paused; }

        if (button == 3) speedIndex = (speedIndex+1)%5;
        if (button == 4) { viewed = (viewed+1)%playback.start.PlayerNum; selectCamera(); }
        if (button == 5) { cameraMode = (cameraMode+1)%4; selectCamera(); }
        if (button == 6) GameLoopQuit = GAMELOOP_QUIT_FRONTEND;
        if (button == 7) { FrPhotoEnter(); return; }
        if (button == 8) { hudHidden = !hudHidden; timelineDragging = false; }
    }
    if(scrub!=0) { position+=(std::max)(0.f,float(TimeStep))*1000*scrub; seek = seek || scrub < 0; }
    else if (!paused && !timelineDragging) position += (std::max)(0.f, float(TimeStep)) * 1000 * speeds[speedIndex];
    position = std::clamp(position, 0., double(playback.duration));
    if (position >= playback.duration) paused = true;
    if (seek || paused != wasPaused) {
        if (paused) g_SoundEngine.PauseAll();
        else g_SoundEngine.ResumeAll();
    }
    const bool audible = !timelineDragging && position != oldPosition && (!paused || scrub != 0);
    const float audioRate = scrub != 0 ? scrub : float(speeds[speedIndex]);
    if ((audioRate < 0) != (previousAudioRate < 0)) g_SoundEngine.StopOneShots();
    previousAudioRate = audioRate;
    FrSetReplayAudioRate(audioRate);
    continuousScrub = scrub != 0 && std::fabs(position-oldPosition) <= 500;
    updateScene(position, seek);
    if (continuousScrub && audible) {
        const double lo = (std::min)(oldPosition, position), hi = (std::max)(oldPosition, position);
        auto first = std::upper_bound(stamps.begin(), stamps.end(), unsigned(lo));
        auto last = std::upper_bound(stamps.begin(), stamps.end(), unsigned(hi));
        if (audioRate < 0) {
            while (last != first) { --last; playSounds(playbackSounds[size_t(last-stamps.begin())]); }
        } else {
            for (; first != last; ++first) playSounds(playbackSounds[size_t(first-stamps.begin())]);
        }
    }
    if (!audible) g_SoundEngine.PauseAll(); else g_SoundEngine.ResumeAll();
    GameSettings.Paws = FALSE;
    if (audible) for (int i = 0; i < playback.start.PlayerNum; ++i) FrUpdateReplicatedCarSound(&Players[i]);
    if (!paused || seek || scrub != 0) {
        const auto step = TimeStep;
        TimeStep = (std::min)(.05f, TimeStep * std::fabs(audioRate));
        UpdateCamera(CAM_MainCamera); TimeStep = step;
    }
    continuousScrub = false;
    if (scrub < 0) prefetchReverseFrames();
    WorldCubeCount = short(World.CubeNum);
    for (int i = 0; i < WorldCubeCount; ++i) {
        World.CubeList[i] = &World.Cube[i]; World.Cube[i].MeshFxFlag = 0; World.Cube[i].Lit = 0;
    }
    ResetMeshFxList(); prepareEffects(); ProcessLights();
    for (int i = 0; i < WorldMeshFxCount; ++i) WorldMeshFx[i].Checker(WorldMeshFx[i].Data);
    SetViewport(0, 0, 640, 480, BaseGeomPers + CAM_MainCamera->Lens);
    SetCameraVisiMask(&CAM_MainCamera->WPos);
    SetCameraView(&CAM_MainCamera->WMatrix, &CAM_MainCamera->WPos, CAM_MainCamera->Shake);
    g_Controllers[0].dwMenuInput = MENU_INPUT_CODE_NONE;
}
void FrReplaySound(unsigned effect, long frequency, long volume, float x, float y, float z, int owner, int spatial) {
    if (!recordingActive || playing || FrBackdropRacing || postRace || recordingFailed || pendingSounds.size() >= 2048 ||
        GameSettings.Paws || effect == EFFECT_MenuUpDown || effect == EFFECT_MenuLeftRight || effect == EFFECT_MenuNext || effect == EFFECT_MenuPrev) return;
    pendingSounds.push_back({effect, frequency, volume, {{x,y,z}}, owner, spatial});
}
bool FrReplayStunt() { return playing && playback.start.GameType == GAMETYPE_TRAINING; }
float FrReplayStarAge(int slot, long id, float velocity[3]) {
    for (const auto& s : replayStars) if (s.slot == slot && s.id == id) {
        std::copy(std::begin(s.velocity), std::end(s.velocity), velocity); return s.age;
    }
    return -1;
}
bool FrReplayHudHidden() { return playing && hudHidden; }
void FrReplayDraw() {
    if (hudHidden) return;
    DrawNewSpruBox(18, 350, 604, 118);
    wchar_t title[180];
    const unsigned at = unsigned(position), end = playback.duration;
    swprintf(title, L"Replay   %02u:%02u.%03u / %02u:%02u.%03u   %S", at/60000, at/1000%60, at%1000, end/60000, end/1000%60, end%1000, Players[viewed].PlayerName);
    g_pFont->DrawText(320, 357, MENU_COLOR_OPAQUE | MENU_COLOR_CYAN, title, MENU_FONT_CENTER_X);
    DrawScale(end ? float(100 * position/end) : 0, 38, 388, 564, 10);
    for (auto stamp : lapMarks[viewed]) {
        const float x = 38 + 564.f * stamp / (std::max)(1u,end);
        g_pFont->DrawText(x, 381, MENU_TEXT_RGB_NORMAL, L"|", MENU_FONT_CENTER_X);
    }
    wchar_t speed[32]; swprintf(speed, L"%.2gx", speeds[speedIndex]);
    const wchar_t* labels[] = {paused ? L"Play" : L"Pause", L"Rewind", L"Forward", speed, L"Player", L"Camera", L"Exit", L"Photo", L"Hide HUD"};
    const float buttonScaleX = g_pFont->m_fXScaleFactor, buttonScaleY = g_pFont->m_fYScaleFactor;
    g_pFont->SetScaleFactors(buttonScaleX * .72f, buttonScaleY * .72f);
    for (int i = 0; i < 9; ++i) {
        const float x = 18 + (i+.5f)*(600.f/9);
        FrDrawReplayBinding(i,x,432);
        g_pFont->DrawText(x, 409, i == button ? MENU_TEXT_RGB_HILITE : MENU_TEXT_RGB_NORMAL, const_cast<wchar_t*>(labels[i]), MENU_FONT_CENTER_X);
    }
    g_pFont->SetScaleFactors(buttonScaleX, buttonScaleY);

}
void FrReplayTestAction(const char* action) {
    if (!strcmp(action, "ARCHIVE_SIZE_BEGIN")) {
        archiveTesting = true;
        StartData.Laps = GameSettings.NumberOfLaps = recording.start.Laps = 99;
    }
    if (!strcmp(action, "ARCHIVE_SIZE_CHECK")) {
        if (recording.duration < 590000 || recording.start.PlayerNum != 8 ||
            std::filesystem::file_size(lastSaved) > 8 * 1024 * 1024)
            throw std::runtime_error("Ten-minute eight-car replay exceeded the 8 MiB regression budget");
        for (int i = 0; i < 8; ++i) if (Players[i].RaceFinishTime)
            throw std::runtime_error("Replay size fixture stopped racing before ten minutes");
        puts("PASS replay size: ten minutes, eight cars, below 8 MiB");
    }
    if (!strcmp(action, "ARCHIVE_FORMAT_CHECK")) {
        for (unsigned scale : {4u, 8u, 16u, 32u, 64u, 128u, 256u, 512u, 1024u, 2048u, 4096u, 8192u, 16384u})
            for (float value : {0.f, -0.f, .123456f, -.123456f, 20000.123f, -20000.123f, 1.e20f, -1.e20f}) {
                auto restored = value; visualFloat(restored, scale, true); const auto code = restored;
                visualFloat(restored, scale, false);
                if (fabs(double(restored) - value) > .5001 / scale)
                    throw std::runtime_error("Replay visual precision exceeded its error bound");
                visualFloat(restored, scale, true);
                if (memcmp(&restored, &code, 4)) throw std::runtime_error("Replay visual quantization is not stable");
            }
        puts("PASS replay numeric format: bounded visual precision, full range and stable encoding");
    }
    archiveTesting = true;
    if (!strcmp(action, "ARCHIVE_DIRTY_RENDER")) {
        RenderSettings.Instance = !gTitleScreenVars.instances;
        RenderSettings.Env = !gTitleScreenVars.shinyness;
        RenderSettings.Mirror = !gTitleScreenVars.reflections;
    }
    if (!strncmp(action, "ARCHIVE_FILE:", 13)) launch(action + 13);
    if (!strncmp(action, "ARCHIVE_VIEW_FILE:", 18)) {
        load(action + 18, true);
        GameLoopQuit = GAMELOOP_QUIT_REPLAY;
        g_pMenuHeader->SetNextMenu(nullptr);
        SetFadeEffect(FADE_DOWN);
    }
    if (!strncmp(action, "ARCHIVE_AT:", 11)) {
        position = std::clamp(atof(action + 11), 0., double(playback.duration));
        paused = true; updateScene(position, true);
    }
    if (!strcmp(action, "ARCHIVE_OBJECT_AUDIT")) {
        unsigned flips = 0, invalidDots = 0;
        FrameReadCache auditCache;
        input.clear(); input.seekg(offsets.front());
        auto a = readFrame(input, playback, auditCache);
        for (size_t i = 1; i < offsets.size(); ++i) {
            auto b = readFrame(input, playback, auditCache);
            for (size_t j = 0; j < a.cars.size(); ++j) {
                QUATERNION qa, qb; MatToQuat(&a.cars[j].body.matrix, &qa); MatToQuat(&b.cars[j].body.matrix, &qb);
                const auto dot = QuatDotQuat(&qa, &qb);
                flips += dot < 0; invalidDots += fabs(dot) > 1;
                for (float t : {.25f, .5f, .75f}) {
                    auto rotation = blendRotation(a.cars[j].body.matrix, b.cars[j].body.matrix, t);
                    QUATERNION sample; MatToQuat(&rotation, &sample); NormalizeQuat(&sample);
                    NormalizeQuat(&qa); NormalizeQuat(&qb);
                    for (float value : sample.v)
                        if (!std::isfinite(value)) throw std::runtime_error("Replay rotation became non-finite");
                    if (fabs(QuatDotQuat(&qa, &sample)) + .0001f < fabs(QuatDotQuat(&qa, &qb)))
                        throw std::runtime_error("Replay rotation took the long arc");
                }
            }
            a = std::move(b);
        }
        printf("REPLAY rotation audit: %u hemisphere flips, %u out-of-range dots\n", flips, invalidDots);
        for (const auto& state : currentFrame.objects) {
            auto* object = OBJ_GetObjectWithReplayID(state.id);
            if (!object || object->Type != state.type)
                throw std::runtime_error("Replay environment object is missing or has the wrong type");
        }
        puts("PASS replay archive audit: all car rotation intervals finite and shortest arc, environment objects present");
        unsigned ripples = 0;
        for (auto* object = OBJ_ObjectHead; object; object = object->next) {
            if (object->Type != OBJECT_TYPE_RIPPLE) continue;
            auto* ripple = static_cast<RIPPLE_OBJ*>(object->Data);
            const auto timer = ripple->Timer;
            const auto visible = object->renderflag.visible;
            ripple->Timer = .1f; object->renderflag.visible = TRUE;
            { SceneScope scope; advanceSceneEffects(.008f); }
            if (fabs(ripple->Timer - .092f) > .00001f)
                throw std::runtime_error("Replay did not advance the native water animation");
            ripple->Timer = timer; object->renderflag.visible = visible; ++ripples;
        }
        if (ripples) printf("PASS replay environment: %u native water surfaces update at replay timestep\n", ripples);
    }
    if (!strcmp(action, "ARCHIVE_CHECK_DISABLED")) {
        if (FrReplayRecordingAllowed() || recordingActive || output.is_open() || recording.frames || FrReplayCanSave())
            throw std::runtime_error("Replay recording active in an excluded single-player mode");
        if (!g_pMenuHeader || !g_pMenuHeader->activeMenu) throw std::runtime_error("Replay exclusion test needs pause menu");
        for (int i = 0; i < g_pMenuHeader->menuItemCount; ++i)
            if (g_pMenuHeader->menuItems[i]->TextIndex == TEXT_SAVE_REPLAY || g_pMenuHeader->menuItems[i]->TextIndex == TEXT_VIEW_REPLAY)
                throw std::runtime_error("Replay option visible in an excluded single-player mode");
        puts("PASS replay excluded: no recording, output stream or replay menu options");
    }
    if (!strcmp(action, "ARCHIVE_INPUT_CHECK")) { void FrTestReplayInput(); FrTestReplayInput(); }
    if (!strcmp(action, "ARCHIVE_CONTROLS_CHECK")) {
        const auto oldPosition = position; const auto oldPaused = paused;
        const auto oldSpeed = speedIndex; const auto oldButton = button; const auto oldStep = TimeStep;
        TimeStep = 0;
        auto press = [&](long key) { g_Controllers[0].dwMenuInput = key; FrReplayUpdate(); };
        button = 0; press(MENU_INPUT_CODE_A_BUTTON);
        if (paused == oldPaused) throw std::runtime_error("Replay play/pause button failed");
        press(MENU_INPUT_CODE_START_BUTTON);
        if (paused != oldPaused) throw std::runtime_error("Replay Start button failed");
        if(triggerRate(0)!=0 || triggerRate(.04f)!=0 || triggerRate(1)!=16 ||
           triggerRate(.2f)>=triggerRate(.5f) || triggerRate(.5f)>=triggerRate(1))
            throw std::runtime_error("Replay analog transport response failed");
        if(timelinePosition(-50,10000)!=0 || timelinePosition(900,10000)!=10000 ||
           timelinePosition(320,10000)!=5000 || timelinePosition(38,0)!=0)
            throw std::runtime_error("Replay timeline dragging bounds failed");
        const bool oldHud = hudHidden;
        button = 8; press(MENU_INPUT_CODE_A_BUTTON);
        if (hudHidden == oldHud) throw std::runtime_error("Replay hide HUD failed");
        press(MENU_INPUT_CODE_A_BUTTON);
        if (hudHidden != oldHud) throw std::runtime_error("Replay restore HUD failed");
        button = 3; press(MENU_INPUT_CODE_A_BUTTON);
        if (speedIndex != (oldSpeed + 1) % 5) throw std::runtime_error("Replay speed button failed");
        position = oldPosition; paused = oldPaused; speedIndex = oldSpeed; button = oldButton; TimeStep = oldStep;
        appliedFrame = size_t(-1);
        puts("PASS replay transport: play, pause, analog speed, timeline bounds and playback speed");
    }
    if (!strcmp(action, "ARCHIVE_SAVE")) save();
    if (!strcmp(action, "ARCHIVE_VERIFY_SAVED")) {
        ReplayStream file(lastSaved); Header h;
        file.read(reinterpret_cast<char*>(&h), sizeof(h));
        if (!file || !h.frames || h.start.PlayerNum != StartData.PlayerNum) throw std::runtime_error("Saved replay roster mismatch");
        for (int i = 0; i < h.start.PlayerNum; ++i)
            if (strcmp(h.start.PlayerData[i].Name, StartData.PlayerData[i].Name) ||
                strcmp(h.cars[i], FrCarParameters(StartData.PlayerData[i].CarType)) ||
                strcmp(h.skins[i], FrCarSkinTexture(StartData.PlayerData[i].CarType, int(StartData.PlayerData[i].SkinNum))))
                throw std::runtime_error("Saved replay identity mismatch");
        unsigned objects = 0, sounds = 0;
        std::set<long> priorParticles;
        FrameReadCache validationCache;
        for (unsigned i = 0; i < h.frames; ++i) {
            auto f = readFrame(file, h, validationCache); objects += unsigned(f.objects.size()); sounds += unsigned(f.sounds.size());
            std::set<long> active;
            for (const auto& particle : f.particles) {
                const bool update = (f.particleUpdates[particle.index / 32] & (1u << (particle.index % 32))) != 0;
                if ((!priorParticles.count(particle.index) || i % ParticleCorrectionInterval == 0) && !update)
                    throw std::runtime_error("Replay lost a particle birth or correction");
                active.insert(particle.index);
            }
            priorParticles = std::move(active);
        }
        if (!objects) throw std::runtime_error("Replay lost world objects");
        printf("PASS replay archive: %u frames, %ld players, %u objects, %u sound events\n", h.frames, h.start.PlayerNum, objects, sounds);
    }
    if (!strcmp(action, "ARCHIVE_BROWSER_SCROLL_CHECK")) {
        auto* h = g_pMenuHeader;
        if (h->activeMenu != &browser || files.size() <= browserVisible || h->menuItemCount != browserVisible + 2)
            throw std::runtime_error("Scrolling replay fixture requires more than ten files");
        browserOffset = 0; browser.CurrentItemIndex = 0; refreshBrowserRows(h);
        auto check = [&](int expected) {
            if (browserOffset + browser.CurrentItemIndex != expected || h->menuItemCount != browserVisible + 2)
                throw std::runtime_error("Replay selection skipped a file or exceeded ten visible rows");
            for (int row = 0; row < browserVisible; ++row)
                if (h->menuItems[row]->TextIndex != TEXT_NONE ||
                    wcscmp((const wchar_t*)h->menuItems[row]->Data, browserLabels[browserOffset + row].c_str()))
                    throw std::runtime_error("Visible replay label does not match selected file");
        };
        for (int i = 1; i < int(files.size()); ++i) { handleBrowser(h, MENU_INPUT_DOWN); check(i); }
        handleBrowser(h, MENU_INPUT_DOWN);
        if (browser.CurrentItemIndex != browserVisible + 1) throw std::runtime_error("Back is unreachable after last replay");
        handleBrowser(h, MENU_INPUT_UP); check(int(files.size()) - 1);
        for (int i = int(files.size()) - 2; i >= 0; --i) { handleBrowser(h, MENU_INPUT_UP); check(i); }
        browserWheel = 0;
        if (scrollBrowserWheel(h, -.4f)) throw std::runtime_error("Fractional replay wheel input moved too early");
        scrollBrowserWheel(h, -.7f); check(1);
        browserWheel = 0;
        scrollBrowserWheel(h, -11.f); check(12);
        scrollBrowserWheel(h, 10.f); check(2);
        scrollBrowserWheel(h, -10.f); check(12);
        browserWheel = 0;
        puts("PASS replay scrolling: ten visible rows, every file reachable in both directions, Back reachable");
    }
    if (!strcmp(action, "ARCHIVE_OPEN")) FrReplayOpenBrowser();
    if (!strcmp(action, "ARCHIVE_EFFECT_FIXTURE")) {
        const long types[] = {OBJECT_TYPE_SHOCKWAVE, OBJECT_TYPE_FIREWORK, OBJECT_TYPE_PUTTYBOMB,
            OBJECT_TYPE_WATERBOMB, OBJECT_TYPE_ELECTROPULSE, OBJECT_TYPE_OILSLICK, OBJECT_TYPE_CHROMEBALL,
            OBJECT_TYPE_TURBO, OBJECT_TYPE_ELECTROZAPPED, OBJECT_TYPE_BOMBGLOW};
        for (auto type : types) {
            PLR_LocalPlayer->car.PowerTimer = 0;
            FrObjectInitArg flags[4]{FrObjectInitArg(PLR_LocalPlayer), type == OBJECT_TYPE_PUTTYBOMB ? 1 : 128, 0, 0};
            auto pos = PLR_LocalPlayer->car.Body->Centre.Pos; auto matrix = PLR_LocalPlayer->car.Body->Centre.WMatrix;
            auto* obj = CreateObject(&pos, &matrix, type, flags);
            if (!obj) throw std::runtime_error("Cannot create replay effect fixture");
            if (type == OBJECT_TYPE_WATERBOMB) {
                static_cast<WATERBOMB_OBJ*>(obj->Data)->BangTol = -1;
                SetPlane(&obj->body.BangPlane, 0, -1, 0, pos.v[Y]);
                WaterBombHandler(obj);
                if (!CreateObject(&pos, &matrix, type, flags)) throw std::runtime_error("Cannot create replay water balloon");
            }
        }
        PLR_LocalPlayer->car.PowerTimer = 2;
        captureDueAt = 0; FrReplayRecordFrame();
    }
    if (!strcmp(action, "ARCHIVE_REVERSE_EFFECT_CHECK")) {
        std::set<long> checked;
        FrameReadCache audit;
        for (size_t frame = 0; frame < offsets.size() && checked.size() < 5; ++frame) {
            input.clear(); input.seekg(offsets[frame]); const auto sample = readFrame(input, playback, audit);
            for (const auto& state : sample.objects) {
                const bool turbo = state.type == OBJECT_TYPE_TURBO;
                if (checked.count(state.type) || (!turbo && state.type != OBJECT_TYPE_ELECTROZAPPED &&
                    state.type != OBJECT_TYPE_ELECTROPULSE && state.type != OBJECT_TYPE_BOMBGLOW && state.type != OBJECT_TYPE_FIREWORK)) continue;
                position = sample.stamp; paused = true; updateScene(position, true);
                auto* obj = OBJ_GetObjectWithReplayID(state.id);
                if (!obj) throw std::runtime_error("Missing reverse effect fixture");
                if (state.type == OBJECT_TYPE_FIREWORK) {
                    if (static_cast<FIREWORK_OBJ*>(obj->Data)->Trail)
                        throw std::runtime_error("Replay rocket owns a recorded particle trail slot");
                    const auto pos = obj->body.Centre.Pos;
                    { SceneScope scope; advanceSceneEffects(.008f); }
                    obj = OBJ_GetObjectWithReplayID(state.id);
                    if (!obj || memcmp(&pos, &obj->body.Centre.Pos, sizeof(pos)))
                        throw std::runtime_error("Replay rocket ran local flight physics");
                } else {
                    auto phases = [&]() {
                        auto* effect = OBJ_GetObjectWithReplayID(state.id);
                        if (!effect) throw std::runtime_error("Reverse animation disappeared");
                        MODEL& model = *carEffectModel(effect);
                        std::vector<std::array<float, 4>> result;
                        for (long i = 0; i < model.VertNum; ++i) {
                            const auto* t = reinterpret_cast<TURBO2_VERT*>(model.VertPtr + model.VertNum);
                            const auto* e = reinterpret_cast<ELECTROZAPPED_VERT*>(model.VertPtr + model.VertNum);
                            const auto* p = reinterpret_cast<ELECTROPULSE_VERT*>(model.VertPtr + model.VertNum);
                            const auto* g = reinterpret_cast<BOMBGLOW_VERT*>(model.VertPtr + model.VertNum);
                            const float time = turbo ? t[i].Time : state.type == OBJECT_TYPE_ELECTROPULSE ? p[i].Time :
                                state.type == OBJECT_TYPE_BOMBGLOW ? g[i].Time : e[i].Time;
                            const float rate = turbo ? t[i].TimeAdd : state.type == OBJECT_TYPE_ELECTROPULSE ? p[i].TimeAdd :
                                state.type == OBJECT_TYPE_BOMBGLOW ? g[i].TimeAdd : e[i].TimeAdd;
                            result.push_back({time, rate,
                                              model.VertPtr[i].tu, model.VertPtr[i].tv});
                        }
                        // The renderer consumes polygon UVs, not vertex phases.
                        for (long i = 0; i < model.PolyNum; ++i) {
                            const auto& p = model.PolyPtr[i];
                            if (p.tu0 != p.v0->tu || p.tv0 != p.v0->tv || p.tu1 != p.v1->tu || p.tv1 != p.v1->tv ||
                                p.tu2 != p.v2->tu || p.tv2 != p.v2->tv ||
                                ((p.Type & POLY_QUAD) && (p.tu3 != p.v3->tu || p.tv3 != p.v3->tv)))
                                throw std::runtime_error("Replay render polygons have stale effect UVs");
                        }
                        return result;
                    };
                    const auto start = phases();
                    // Four milliseconds exercises slow playback below the physics
                    // step, then alternate forward/reverse and forced rebuilds.
                    for (int repeat = 0; repeat < 6; ++repeat) {
                        updateScene(position + 4, repeat % 2 == 0);
                        const auto after = phases();
                        if (after.size() != start.size()) throw std::runtime_error("Replay effect mesh changed");
                        for (size_t i = 0; i < start.size(); ++i)
                            if (fabs(std::remainder(after[i][0] - start[i][0], float(RAD)) - start[i][1] * .004f) > .00001f)
                                throw std::runtime_error("Replay effect animation rate differs from replay time");
                        updateScene(position, true);
                        if (phases() != start) throw std::runtime_error("Replay effect phase changed after reversing");
                    }
                }
                checked.insert(state.type);
            }
        }
        if (checked.size() != 5) throw std::runtime_error("Reverse effect fixture requires rocket, turbo, both electrical effects and bomb glow");
        updateScene(position, true);
        puts("PASS replay reverse effects: rocket, turbo, pulse, zapped and bomb glow; polygon UVs, slow reverse rate and repeatable seeks");
    }
    if (!strcmp(action, "ARCHIVE_EFFECT_AUDIT")) {
        std::set<long> checked;
        FrameReadCache audit;
        unsigned splashes = 0;
        for (size_t frame = 0; frame < offsets.size(); ++frame) {
            input.clear(); input.seekg(offsets[frame]); const auto sample = readFrame(input, playback, audit);
            bool needed = false;
            for (const auto& obj : sample.objects) if (replayEffect(obj.type) && !checked.count(obj.type)) needed = true;
            if (!needed) continue;
            position = sample.stamp; paused = true; updateScene(position, true);
            for (size_t i = 0; i < sample.objects.size(); ++i) {
                const auto& state = sample.objects[i]; if (!replayEffect(state.type)) continue;
                auto* obj = OBJ_GetObjectWithReplayID(state.id);
                if (!obj || obj->Type != state.type) throw std::runtime_error("Recorded replay effect is missing");
                checked.insert(state.type);
                if (state.type == OBJECT_TYPE_SPLASH) {
                    if (obj->renderhandler != (RENDER_HANDLER)RenderSplash ||
                        memcmp(obj->Data, sample.animations[i].data(), sizeof(SPLASH_OBJ)))
                        throw std::runtime_error("Replay splash geometry or animation was not restored");
                    const auto before = *static_cast<SPLASH_OBJ*>(obj->Data);
                    { SceneScope scope; TimeStep = .008f; obj->aihandler(obj); }
                    if (static_cast<SPLASH_OBJ*>(obj->Data)->Poly[0].Frame <= before.Poly[0].Frame)
                        throw std::runtime_error("Replay splash animation is frozen");
                    updateScene(position, true); obj = OBJ_GetObjectWithReplayID(state.id);
                    if (!obj || memcmp(obj->Data, &before, sizeof(before)))
                        throw std::runtime_error("Rewinding did not restore the splash");
                    ++splashes;
                }
            }
        }
        if (checked.size() != 11 || !splashes) throw std::runtime_error("Replay effect coverage is incomplete");
        position = playback.duration; updateScene(position, true);
        for (auto* obj = OBJ_ObjectHead; obj; obj = obj->next)
            if (obj->Type == OBJECT_TYPE_SPLASH) throw std::runtime_error("Expired replay splash survived seeking");
        printf("PASS replay effects: %zu weapon/effect types, water splash geometry, animation, rewind and expiration\n", checked.size());
    }
    if (!strcmp(action, "ARCHIVE_TRANSPORT_BENCH")) {
        const auto savedPosition = position; const auto savedPause = paused;
        const auto savedStep = TimeStep; const auto savedSpeed = speedIndex;
        for (int mode = 0; mode < 9; ++mode) {
            position = playback.duration * .5; paused = false;
            speedIndex = mode < 5 ? mode : 2;
            testScrubRate = mode < 5 ? 0 : mode == 5 ? 2 : mode == 6 ? -2 : mode == 7 ? 16 : -16;
            updateScene(position, true);
            const auto initialRebuilds = sceneRebuilds;
            std::vector<double> samples;
            for (int tick = 0; tick < 120; ++tick) {
                TimeStep = 1.f / 120; g_Controllers[0].dwMenuInput = MENU_INPUT_CODE_NONE;
                auto start = std::chrono::steady_clock::now(); FrReplayUpdate();
                samples.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now()-start).count());
            }
            double total = 0; for (auto ms : samples) total += ms;
            std::sort(samples.begin(), samples.end());
            if ((mode == 5 || mode == 7) && sceneRebuilds != initialRebuilds)
                throw std::runtime_error("Forward scrubbing rebuilt the scene");
            if (playbackCache.recentBytes > PlaybackCacheBytes || particleCheckpointBytes > 8*1024*1024)
                throw std::runtime_error("Replay transport cache exceeded its memory budget");
            printf("REPLAY BENCH mode=%d mean=%.3f p95=%.3f max=%.3f ms raw=%zu cache=%zu\n", mode, total/samples.size(), samples[114], samples.back(), playbackCache.bytes.size(), playbackCache.recentBytes);
        }
        testScrubRate = 0; position = savedPosition; paused = savedPause; speedIndex = savedSpeed; TimeStep = savedStep;
        updateScene(position, true); FrSetReplayAudioRate(float(speeds[speedIndex]));
        previousAudioRate = float(speeds[speedIndex]);
    }
    if (!strcmp(action, "ARCHIVE_AUDIO_SCRUB")) {
        const auto savedPosition = position;
        const auto savedPause = paused;
        const auto savedStep = TimeStep;
        const auto savedButton = g_Controllers[0].dwMenuInput;
        position = playback.duration * .5; paused = true; updateScene(position, true);
        for (float rate : {2.f, -2.f}) {
            const auto start = position;
            testScrubRate = rate;
            for (int tick = 0; tick < 30; ++tick) {
                TimeStep = 1.f / 60;
                g_Controllers[0].dwMenuInput = MENU_INPUT_CODE_NONE;
                FrReplayUpdate();
            }
            if (std::fabs(position - start - rate * 500) > .1 || !paused || continuousScrub)
                throw std::runtime_error("Paused replay scrubbing failed or left transport state active");
        }
        testScrubRate = 0; position = savedPosition; paused = savedPause;
        TimeStep = savedStep; g_Controllers[0].dwMenuInput = savedButton;
        updateScene(position, true); FrSetReplayAudioRate(float(speeds[speedIndex]));
        previousAudioRate = float(speeds[speedIndex]);
        if (paused) g_SoundEngine.PauseAll(); else g_SoundEngine.ResumeAll();
        puts("PASS replay audio transport: continuous forward/reverse scrubbing while paused");
    }
    if (!strcmp(action, "ARCHIVE_CAMERA_VIEWS")) {
        const auto saved = cameraMode;
        for (cameraMode = 0; cameraMode < 4; ++cameraMode) {
            selectCamera();
            const auto* c = CAM_MainCamera;
            if (c->Object != Players[viewed].ownedObject ||
                (cameraMode == 0 && (c->Type != CAM_FOLLOW || c->SubType != CAM_FOLLOW_BEHIND)) ||
                (cameraMode == 1 && (c->Type != CAM_ATTACHED || c->SubType != CAM_ATTACHED_INCAR)) ||
                (cameraMode == 2 && (c->Type != CAM_FOLLOW || c->SubType != CAM_FOLLOW_CLOSE)) ||
                (cameraMode == 3 && c->Type != CAM_RAIL))
                throw std::runtime_error("Replay does not use the driving camera views");
            if ((cameraMode == 0 || cameraMode == 2) &&
                memcmp(&c->PosOffset, &c->DestOffset, sizeof(c->PosOffset)))
                throw std::runtime_error("Replay driving camera inherited a stale offset");
        }
        cameraMode = saved; selectCamera();
        puts("PASS replay cameras: native far, close, cockpit and replay rail views");
    }
    if (!strcmp(action, "ARCHIVE_EXPLOSION_CHECK")) {
        unsigned checked = 0;
        unsigned countdowns = 0;
        FrameReadCache auditCache;
        for (size_t frame = 0; frame < offsets.size(); ++frame) {
            input.clear(); input.seekg(offsets[frame]);
            const auto sample = readFrame(input, playback, auditCache);
            for (size_t i = 0; i < sample.objects.size(); ++i) {
                if (!countdowns && sample.objects[i].type == OBJECT_TYPE_PUTTYBOMB && sample.effects[i][5] == 0) {
                    position = sample.stamp; paused = true; updateScene(position, true);
                    auto* obj = OBJ_GetObjectWithReplayID(sample.objects[i].id);
                    if (!obj || !obj->player) throw std::runtime_error("Missing replay bomb owner");
                    auto* bomb = static_cast<PUTTYBOMB_OBJ*>(obj->Data);
                    const auto handler = obj->renderhandler;
                    const auto detonate = obj->player->car.WillDetonate;
                    bomb->Timer = -.001f; obj->player->car.WillDetonate = TRUE;
                    { SceneScope scope; TimeStep = .008f; PuttyBombHandler(obj); }
                    obj->player->car.WillDetonate = detonate;
                    if (obj->renderhandler != handler || obj->aihandler != (AI_HANDLER)PuttyBombHandler)
                        throw std::runtime_error("Replay countdown triggered an unrecorded explosion");
                    ++countdowns;
                }
                if (sample.objects[i].type != OBJECT_TYPE_PUTTYBOMB || sample.effects[i][5] == 0 ||
                    sample.effects[i][0] <= PUTTYBOMB_SPHERE_TIME) continue;
                position = sample.stamp; paused = true; updateScene(position, true);
                auto* obj = OBJ_GetObjectWithReplayID(sample.objects[i].id);
                if (!obj) throw std::runtime_error("Restored explosion is missing");
                auto* bomb = static_cast<PUTTYBOMB_OBJ*>(obj->Data);
                // Replay smoke is recorded. Native emission must not even inspect
                // model vertices, including after a seek into a late explosion.
                bomb->SmokeTime = .2f;
                for (auto& vertex : bomb->SmokeVert) vertex = -1;
                const auto count = NActiveSparks;
                { SceneScope scope; TimeStep = 0; PuttyBombBang(obj); }
                if (bomb->SmokeTime != .2f || NActiveSparks != count)
                    throw std::runtime_error("Replay explosion ran native smoke emission");
                updateScene(position + 16, false);
                ++checked;
                break;
            }
        }
        if (!checked) throw std::runtime_error("Replay fixture has no late explosions");
        if (!countdowns) throw std::runtime_error("Replay fixture has no bomb countdown");
        printf("PASS replay explosions: %u late explosion seeks and native smoke suppression\n", checked);
    }
    if (!strcmp(action, "ARCHIVE_SCENE_CHECK")) {
        bool trailChecked = false;
        FrameReadCache trailCache;
        for (size_t frame = 0; frame < offsets.size() && !trailChecked; ++frame) {
            input.clear(); input.seekg(offsets[frame]);
            auto sample = readFrame(input, playback, trailCache);
            for (const auto& particle : sample.particles) {
                if (particle.trail < 0) continue;
                apply(sample, true);
                auto& spark = Sparks[particle.index];
                auto& trail = SparkTrail[particle.trail];
                spark.Pos.v[0] += 1000.f;
                trail.Pos[trail.FirstTrail] = spark.Pos;
                const auto expected = trail.Pos[trail.FirstTrail];
                sample.particleUpdates[particle.index / 32] &= ~(1u << (particle.index % 32));
                apply(sample, false);
                if (memcmp(&trail.Pos[trail.FirstTrail], &expected, sizeof(expected)))
                    throw std::runtime_error("Replay mixed recorded trails with simulated emitters");
                sample.particleUpdates[particle.index / 32] |= 1u << (particle.index % 32);
                apply(sample, false);
                if (memcmp(&spark.Pos, &particle.pos, sizeof(particle.pos)) ||
                    !memcmp(&trail.Pos[trail.FirstTrail], &expected, sizeof(expected)))
                    throw std::runtime_error("Replay did not correct emitter and trail together");
                trailChecked = true; break;
            }
        }
        if (!trailChecked) throw std::runtime_error("Replay fixture has no particle trails");
        updateScene(position, true);
        FrVector3 zero{}, end{{1,0,0}}, velocity{{2,0,0}};
        const auto sparks = NActiveSparks;
        {
            SceneScope scope;
            ReserveWeaponSparks(MAX_SPARKS);
            if (CreateSpark(SPARK_TYPE(0), &zero, &zero, 0, 0) || NActiveSparks != sparks)
                throw std::runtime_error("Replay emitted duplicate particles or evicted recorded ones");
        }
        auto midpoint = sampleMotion(zero, zero, end, velocity, .5f, 1.f);
        if (fabs(midpoint.v[0] - .25f) > .0001f) throw std::runtime_error("Replay acceleration is not continuous");
        FrVector3 impulse{{100, 0, 0}};
        auto previous = zero;
        for (int i = 1; i <= 1000; ++i) {
            auto sample = sampleMotion(zero, impulse, end, impulse, i / 1000.f, 1.f);
            FrVector3 delta; SubVector(&sample, &previous, &delta);
            if (Length(&delta) > .01f) throw std::runtime_error("Replay collision interpolation jumps within a sample interval");
            previous = sample;
        }
        Frame a, b; a.stamp = 0; b.stamp = 100; a.cars.resize(1); b.cars.resize(1);
        SetMatUnit(&a.cars[0].body.matrix); SetMatUnit(&b.cars[0].body.matrix);
        SetMatUnit(&a.cars[0].spinner); SetMatUnit(&b.cars[0].spinner);
        a.cars[0].wheelAngVel[0] = b.cars[0].wheelAngVel[0] = (2*float(FULL_CIRCLE)+1)/.1f;
        b.cars[0].wheelAngle[0] = 1;
        if (fabs(interpolateFrame(a, b, 50).cars[0].wheelAngle[0] - (float(FULL_CIRCLE)+.5f)) > .001f)
            throw std::runtime_error("Fast replay wheels alias backwards");
        std::set<long> verified;
        for (size_t frame = 0; frame + 1 < offsets.size(); ++frame) {
            input.clear(); input.seekg(offsets[frame]); auto sample = readFrame(input, playback, playbackCache);
            for (size_t i = 0; i < sample.objects.size(); ++i) {
                const auto& object = sample.objects[i]; const auto& effect = sample.effects[i];
                const bool turbo = object.type == OBJECT_TYPE_TURBO && effect[0] > .25f && effect[0] < effect[1] - .5f;
                const bool explosion = object.type == OBJECT_TYPE_PUTTYBOMB && effect[5] != 0 && effect[0] > .1f && effect[0] < .5f;
                if ((!turbo && !explosion) || verified.count(object.type) || stamps[frame+1] - sample.stamp < 24) continue;
                position = sample.stamp; paused = true; updateScene(position, true);
                auto* obj = OBJ_GetObjectWithReplayID(object.id);
                if (!obj) throw std::runtime_error("Replay effect creation event was lost");
                float before = 0;
                if (turbo) before = static_cast<TURBO2_OBJ*>(obj->Data)->Model.VertPtr[0].tu;
                else if (obj->aihandler != (AI_HANDLER)PuttyBombBang) throw std::runtime_error("Replay explosion kept countdown handler");
                position += 16; updateScene(position, false);
                obj = OBJ_GetObjectWithReplayID(object.id);
                if (!obj) throw std::runtime_error("Replay effect vanished between samples");
                if (turbo && fabs(before - static_cast<TURBO2_OBJ*>(obj->Data)->Model.VertPtr[0].tu) < .000001f)
                    throw std::runtime_error("Native replay effect UV animation is frozen");
                const auto particleCount = NActiveSparks;
                float frozenAge = turbo ? static_cast<TURBO2_OBJ*>(obj->Data)->Age : static_cast<PUTTYBOMB_OBJ*>(obj->Data)->Timer;
                updateScene(position, false);
                float age = turbo ? static_cast<TURBO2_OBJ*>(obj->Data)->Age : static_cast<PUTTYBOMB_OBJ*>(obj->Data)->Timer;
                if (frozenAge != age || particleCount != NActiveSparks) throw std::runtime_error("Paused replay effects keep advancing");
                position = sample.stamp; updateScene(position, true);
                position += 8; updateScene(position, false);
                position += 8; updateScene(position, false);
                obj = OBJ_GetObjectWithReplayID(object.id);
                if (!obj) throw std::runtime_error("Rewinding lost a replay effect");
                age = turbo ? static_cast<TURBO2_OBJ*>(obj->Data)->Age : static_cast<PUTTYBOMB_OBJ*>(obj->Data)->Timer;
                if (fabs(frozenAge-age) > .00001f) throw std::runtime_error("Effect timing depends on render FPS");
                verified.insert(object.type);
            }
            if (verified.size() == 2) break;
        }
        if (verified.size() != 2) throw std::runtime_error("Replay fixture did not cover turbo and explosion");
        puts("PASS replay scene: acceleration, wheel revolutions, native animated turbo, explosion, pause and seek");
    }
    if (!strcmp(action, "ARCHIVE_CONTINUE") && continueResult) continueResult();
    if (!strcmp(action, "ARCHIVE_PLAY_LAST")) launch(lastSaved);
    if (!strcmp(action, "ARCHIVE_MIDPOINT")) {
        bool found = false;
        for (size_t i = 1; i + 1 < offsets.size(); ++i) {
            input.clear(); input.seekg(offsets[i]); auto a = readFrame(input, playback, playbackCache), b = readFrame(input, playback, playbackCache);
            if (a.cars.empty() || b.cars.empty()) continue;
            FrVector3 delta; SubVector(&b.cars[0].body.pos, &a.cars[0].body.pos, &delta);
            if (Length(&delta) < 1 || Length(&delta) > 50) continue;
            position = (double(a.stamp) + b.stamp) / 2; paused = true; found = true; break;
        }
        if (!found) throw std::runtime_error("No moving interval to test interpolation");
    }
    if (!strcmp(action, "ARCHIVE_CHECK_MIDPOINT")) {
        const auto expected = sampleMotion(currentFrame.cars[0].body.pos, currentFrame.cars[0].body.vel,
            nextFrame.cars[0].body.pos, nextFrame.cars[0].body.vel, .5f, (nextFrame.stamp-currentFrame.stamp)*.001f);
        FrVector3 error; SubVector(&Players[0].car.Body->Centre.Pos, &expected, &error);
        if (Length(&error) > .001f) throw std::runtime_error("Replay did not interpolate between recorded frames");
    }
    if (!strcmp(action, "ARCHIVE_CHECK")) {
        if (RenderSettings.Instance != gTitleScreenVars.instances ||
            RenderSettings.Env != gTitleScreenVars.shinyness || RenderSettings.Mirror != gTitleScreenVars.reflections)
            throw std::runtime_error("Replay inherited stale render settings");
        if (!playing || appliedFrame == size_t(-1) || strcmp(Players[0].PlayerName, playback.start.PlayerData[0].Name)) throw std::runtime_error("Replay did not restore players");
        const auto& f = displayedFrame;
        for (const auto& c : f.cars) {
            auto& p = Players[c.slot];
            for (int j = 0; j < 4; ++j) {
                auto offset = p.car.WheelOffset[j]; offset.v[Y] += p.car.Wheel[j].Pos;
                FrVector3 expected, delta;
                RotTransVector(&p.car.Body->Centre.WMatrix, &p.car.Body->Centre.Pos, &offset, &expected);
                SubVector(&p.car.Wheel[j].WPos, &expected, &delta);
                if (Length(&delta) > .001f) throw std::runtime_error("Replay wheel detached from car");
            }
            if (p.car.CarType != playback.start.PlayerData[c.slot].CarType ||
                strcmp(p.PlayerName, playback.start.PlayerData[c.slot].Name) ||
                memcmp(&p.car.Body->Centre.Pos, &c.body.pos, sizeof(FrVector3)) ||
                p.car.Laps != c.lap || p.RaceFinishTime != c.finish || p.PickupNum != c.ammo)
                throw std::runtime_error("Replay state does not match recording");
        }
        int active = 0;
        for (const auto& spark : Sparks) if (!spark.Free) {
            ++active;
            if (!std::isfinite(spark.Age) || spark.Age < 0 || !std::isfinite(spark.Pos.v[0]) || !std::isfinite(spark.Pos.v[1]) || !std::isfinite(spark.Pos.v[2]))
                throw std::runtime_error("Invalid simulated replay particle");
        }
        if (active != NActiveSparks || WHL_NSkids != int(currentFrame.skids.size()))
            throw std::runtime_error("Replay effects bookkeeping does not match scene");
        printf("PASS replay: %zu players, frame %zu/%zu, %zu objects, %d particles\n", f.cars.size(), appliedFrame, offsets.size(), f.objects.size(), NActiveSparks);
    }
    if (!strcmp(action, "ARCHIVE_CORRUPT_CHECK")) {
        const auto path = std::filesystem::path("build/replay-corrupt-test.fvr");
        std::ofstream bad(path, std::ios::binary); bad << "FVREPLAY"; bad.close();
        bool rejected = false;
        try { load(path); } catch (const std::exception&) { rejected = true; }
        if (!rejected) throw std::runtime_error("Truncated replay was accepted");
        std::filesystem::copy_file(lastSaved, path, std::filesystem::copy_options::overwrite_existing);
        {
            std::fstream obsolete(path, std::ios::binary | std::ios::in | std::ios::out);
            const unsigned version = ReplayVersion - 1;
            obsolete.seekp(8); obsolete.write(reinterpret_cast<const char*>(&version), sizeof(version));
        }
        rejected = false;
        try { load(path); } catch (const std::exception&) { rejected = true; }
        if (!rejected) throw std::runtime_error("Obsolete replay format was accepted");
        std::filesystem::copy_file(lastSaved, path, std::filesystem::copy_options::overwrite_existing);
        std::fstream corrupt(path, std::ios::binary | std::ios::in | std::ios::out);
        corrupt.seekg(-1, std::ios::end); char byte = 0; corrupt.read(&byte, 1); byte ^= 0x40;
        corrupt.seekp(-1, std::ios::end); corrupt.write(&byte, 1); corrupt.close();
        rejected = false;
        try { load(path); } catch (const std::exception&) { rejected = true; }
        if (!rejected) throw std::runtime_error("Damaged replay frame was accepted");
        auto rejectInnerFrame = [&](bool cycle) {
            {
                ReplayStream source(lastSaved);
                std::ofstream target(path, std::ios::binary | std::ios::trunc);
                target << source.rdbuf();
            }
            std::fstream changed(path, std::ios::binary | std::ios::in | std::ios::out);
            if (cycle) {
                const uint64_t selfReference = sizeof(Header);
                changed.seekp(sizeof(Header) + 12); changed.write(reinterpret_cast<const char*>(&selfReference), sizeof(selfReference));
            } else {
                changed.seekg(sizeof(Header) + 20); char value = 0; changed.read(&value, 1); value ^= 0x40;
                changed.seekp(sizeof(Header) + 20); changed.write(&value, 1);
            }
            changed.close();
            bool refused = false;
            try {
                std::ifstream candidate(path, std::ios::binary); Header header;
                candidate.read(reinterpret_cast<char*>(&header), sizeof(header));
                FrameReadCache cache; readFrame(candidate, header, cache);
            } catch (const std::exception&) { refused = true; }
            if (!refused) throw std::runtime_error("Damaged replay delta was accepted");
        };
        rejectInnerFrame(true); rejectInnerFrame(false);
        std::filesystem::copy_file(lastSaved, path, std::filesystem::copy_options::overwrite_existing);
        corrupt.open(path, std::ios::binary | std::ios::in | std::ios::out);
        const unsigned excessiveSize = ChunkBytes + 1;
        corrupt.seekp(sizeof(Header) + 4); corrupt.write(reinterpret_cast<const char*>(&excessiveSize), 4); corrupt.close();
        rejected = false;
        try { load(path); } catch (const std::exception&) { rejected = true; }
        if (!rejected) throw std::runtime_error("Oversized replay chunk was accepted");
        std::filesystem::remove(path);
    }
    if (!strcmp(action, "ARCHIVE_CHECK_PLAYER") && viewed == playback.start.LocalPlayerNum)
        throw std::runtime_error("Replay player button did not switch player");
    if (!strcmp(action, "ARCHIVE_CHECK_CAMERA") && cameraMode != 1)
        throw std::runtime_error("Replay camera button did not switch camera");
    if (!strcmp(action, "ARCHIVE_SEEK")) { position = playback.duration * .75; paused = true; }
    if (!strcmp(action, "ARCHIVE_REWIND")) { position = 0; paused = true; }
    if (!strcmp(action, "ARCHIVE_EXIT")) GameLoopQuit = GAMELOOP_QUIT_FRONTEND;
}
