#include "system/fr_system_content.h"
#include "race/fr_custom_championship.h"
#include "race/fr_replay_archive.h"
#include "race/fr_race_split_screen.h"
#include "nav/fr_nav_battle_bots.h"
#include "system/fr_system_race_debug.h"
#include "network/fr_network_session.h"
#include "system/fr_system_debug_window.h"
#include "ui/fr_ui_battle_notice.h"
#include "network/fr_network_transport.h"
#include "network/fr_network_lan.h"
#include "network/fr_network_effects.h"
#include "vehicle/fr_vehicle_catalogue.h"
#include "vehicle/fr_vehicle_options.h"
#include "race/fr_race_clockwork_names.h"
#include "network/fr_network_protocol.h"
#include "network/fr_network_timeline.h"
#include "network/fr_network_motion.h"
#include <algorithm>
#include <array>
#include <map>
#include <set>
#include <filesystem>
#include <fstream>
#include <chrono>
#include "platform/fr_platform_engine_compat.h"
#include <bcrypt.h>
#include "system/fr_system_engine_headers.h"
#include "vehicle/fr_vehicle_skins.h"
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_state_engine.h"
#include "race/fr_race_loop.h"
#include "race/fr_race_championship.h"
#include "race/fr_race_boat.h"
#undef bool
void FrReadRaceControl(FrPlayer*);
void FrUpdateReplicatedCarSound(FrPlayer*);
namespace fr_online {
using namespace fr_net;
static_assert(MaxPlayers <= MAX_RACE_CARS, "Online limit must respect the race car limit");
static_assert(MaxPlayers <= MAX_NUM_PLAYERS, "Online player limit exceeds engine storage");
namespace {
enum Message : uint8_t {
    Hello = 1,
    Welcome,
    Lobby,
    Ready,
    Start,
    Loaded,
    Go,
    Input,
    Snapshot,
    Back,
    CarChoice,
    CarMotion,
    Withdraw,
    PickupRequest,
    BotChange,
    CupAdvance,
    ReplayReady
};
LanDiscovery lanHost;
unsigned botRevision = 0;
Transport net;
std::vector<Member> roster;
std::map<Connection, unsigned> peers;
std::string testRole, testFailure, testRoom = "Host";
uint64_t testStarted = 0, testRaceStart = 0;
unsigned testRound = 0, testWeapon = 0;
bool testPassed = false;
FrVector3 testOrigin{};
bool testMoved = false, testBombTransferred = false;
std::set<int> observedEffects;
Connection server = 0;
unsigned me = 0, nextId = 1, epoch = 0, sequence = 0, lastSequence = 0;
std::set<unsigned> withdrawn, disconnected;
bool raceEnding = false;
bool awaitingRaceEnd = false, returnToWaiting = false, testWithdrew = false;
std::string lifecycleTest;
std::vector<FrVector3> testBotOrigins;
bool hosting = false, inRace = false, loaded = false, running = false, enabled = false, welcomed = false;
bool debugMode = false;
bool testDebugRejected = false;
bool testVersionRejected = false;
constexpr const char* DebugJoinError =
    "Debug mode cannot join a normal server. Restart without -debug or join a debug server.";
std::string notice = "Enter an address or create a room.";
std::string hostedName = "Free-Volt game";
unsigned maxPlayers = 8, roomMode = 0, battleSeconds = 120;
unsigned onlineCup = 1, cupRound = 0;
bool roundScored = false, cupComplete = false;
std::set<unsigned> replayReady;
bool championshipStarted = false;
bool cupReloadPending = false;
uint64_t roundFinishedAt = 0;
constexpr const char* ChampionshipJoinError = "Championship is in progress. Please wait until it has finished.";
unsigned testCupRejections = 0;
bool testCupRetry = false;
std::map<unsigned, unsigned> cupPoints;
std::vector<std::set<long>> collectedStars;
int ratingLimit = -1;
bool botsEnabled = false;
std::string track;
unsigned laps = 3, playMode = 0, raceSeed = 0;
bool mirrored = false, reversed = false, pickups = true;
void applyCupTrack() {
    const auto& level = CupData[onlineCup].Level[cupRound];
    track = GetLevelInfo(level.Num)->szDir;
    laps = level.Laps;
    mirrored = level.Mir != 0;
    reversed = level.Rev != 0;
}
struct Control {
    int x = 0, y = 0;
    unsigned buttons = 0, seq = 0, applied = 0, pressed[3]{}, pending = 0;
    uint64_t stamp = 0;
};
constexpr unsigned actionBits[] = {CTRL_FIRE, CTRL_REPOSITION, CTRL_HONKA};
unsigned previousButtons = 0, actionCounts[3]{};
bool testPauseChecked = false, testActionSent = false, testActionDropped = false, testRemoteFireArmed = false,
     testRemoteFireSeen = false;
std::map<unsigned, Control> controls;
std::map<Connection, uint64_t> pending;
uint64_t sent = 0, phaseStart = 0;
uint64_t now() {
    return GetTickCount64();
}
Writer packet(Message t) {
    Writer w;
    w.u32(0x544c5646);
    w.u32(Protocol);
    w.u8(t);
    return w;
}
void send(Connection c, const Writer& w, bool reliable = true) {
    if (!net.send(c, w.data.data(), w.data.size(), reliable) && reliable)
        net.close(c, "Network send queue is full or connection closed");
}
void broadcast(const Writer& w, bool reliable = true) {
    for (auto& p : peers)
        send(p.first, w, reliable);
}
std::string carName(int car) {
    return std::filesystem::path(FrCarParameters(car)).parent_path().filename().string();
}
int carIndex(const std::string& car) {
    for (int i = 0; i < NCarTypes; ++i)
        if (car == carName(i))
            return i;
    throw std::runtime_error("Missing car: " + car);
}
std::string hashFiles(std::vector<std::filesystem::path> paths) {
    std::sort(paths.begin(), paths.end());
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0)
        throw std::runtime_error("SHA256 unavailable");
    if (BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) < 0) {
        BCryptCloseAlgorithmProvider(alg, 0);
        throw std::runtime_error("SHA256 initialization failed");
    }
    std::array<unsigned char, 32> digest{};
    char buffer[16384];
    bool ok = true;
    for (const auto& path : paths) {
        std::ifstream f(path, std::ios::binary);
        if (!f) {
            ok = false;
            break;
        }
        auto name = path.generic_string();
        BCryptHashData(hash, reinterpret_cast<PUCHAR>(name.data()), ULONG(name.size()), 0);
        while (f) {
            f.read(buffer, sizeof(buffer));
            if (f.gcount())
                BCryptHashData(hash, reinterpret_cast<PUCHAR>(buffer), ULONG(f.gcount()), 0);
        }
    }
    BCryptFinishHash(hash, digest.data(), ULONG(digest.size()), 0);
    BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(alg, 0);
    if (!ok)
        throw std::runtime_error("Cannot read multiplayer content");
    std::string out;
    const char* hex = "0123456789abcdef";
    for (auto b : digest) {
        out += hex[b >> 4];
        out += hex[b & 15];
    }
    return out;
}
std::string carHash(const std::string& car) {
    carIndex(car);
    return hashFiles({std::filesystem::path("cars") / car / "parameters.txt"});
}
std::string trackHash(const std::string& dir) {
    int i = GetLevelNum(const_cast<char*>(dir.c_str()));
    if (i < 0)
        throw std::runtime_error("Missing track: " + dir);
    std::vector<std::filesystem::path> files;
    auto root = std::filesystem::path("levels") / GetLevelInfo(i)->szName;
    for (auto& e : std::filesystem::recursive_directory_iterator(root)) {
        if (!e.is_regular_file())
            continue;
        auto ext = e.path().extension().string();
        if (ext == ".ncp" || ext == ".fin" || ext == ".fan" || ext == ".pan" || ext == ".fob" ||
            ext == ".taz" || ext == ".inf" || ext == ".fld" || ext == ".tri")
            files.push_back(e.path());
    }
    if (files.empty())
        throw std::runtime_error("Track physics files are missing");
    return hashFiles(std::move(files));
}
Member local() {
    Member m;
    m.name = gTitleScreenVars.PlayerData[0].nameEnter;
    if (m.name.empty())
        m.name = "Player";
    int car = gTitleScreenVars.PlayerData[0].iCarNum;
    if (car < 0 || car >= NCarTypes)
        car = 0;
    m.car = carName(car);
    m.skin = FrSelectedCarSkin(car);
    return m;
}
void writeMember(Writer& w, const Member& m) {
    w.u32(m.id);
    w.str(m.name);
    w.str(m.car);
    w.u32(m.skin);
    w.u8(m.ready);
    w.u8(m.loaded);
    w.u8(m.bot);
}
Member readMember(Reader& r) {
    Member m;
    m.id = r.u32();
    m.name = r.str(MAX_PLAYER_NAME - 1);
    m.car = r.str(120);
    m.skin = r.u32();
    if (m.skin > 1024)
        throw std::runtime_error("Invalid skin");
    m.ready = r.u8() != 0;
    m.loaded = r.u8() != 0;
    m.bot = r.u8() != 0;
    carIndex(m.car);
    return m;
}
std::vector<int> botCars(int rating) {
    const int playerCar = roster.empty() ? GameSettings.CarType : carIndex(roster.front().car);
    const bool sameRating = rating == FR_BOT_RATING_PLAYER;
    rating = int(FrResolveBotRating(rating, playerCar));
    std::vector<int> cars;
    for (int i = 0; i < NCarTypes; ++i)
        if (carSelectable(i) && FrRaceBotEligible(i) &&
            (rating < 0 || CarInfo[i].Rating == rating))
            cars.push_back(i);
    if (cars.empty() && sameRating) cars.push_back(playerCar);
    return cars;
}
void refreshBots(bool reroll = false) {
    if (!hosting || inRace)
        return;
    std::map<unsigned, Member> previous;
    for (const auto& m : roster)
        if (m.bot)
            previous[m.id] = m;
    roster.erase(std::remove_if(roster.begin(), roster.end(), [](const Member& m) { return m.bot; }),
                 roster.end());
    if (!botsEnabled)
        return;
    const auto cars = botCars(championshipRoom() && onlineCup == CUSTOM_CUP ? FrCustomBotRating(cupRound) : ratingLimit);
    if (cars.empty())
        throw std::runtime_error("No AI cars available for this rating");
    const unsigned count = maxPlayers - unsigned(roster.size());
    for (unsigned i = 0; i < count; ++i) {
        const unsigned id = 0x40000000u + i;
        Member m;
        // Choose only least-used eligible types, counting human cars as well.
        std::vector<int> available;
        unsigned fewest = unsigned(roster.size()) + 1;
        for (int car : cars) {
            unsigned used = 0;
            for (const auto& member : roster) used += carIndex(member.car) == car;
            if (used < fewest) { available.clear(); fewest = used; }
            if (used == fewest) available.push_back(car);
        }
        auto old = previous.find(id);
        if (!reroll && old != previous.end() && memberCarAllowed(old->second) &&
            std::find(available.begin(), available.end(), carIndex(old->second.car)) != available.end())
            m = old->second;
        else {
            m.car = carName(available[rand() % available.size()]);
            m.skin = 0;
        }
        m.id = id;
        m.bot = true;
        m.ready = true;
        m.loaded = false;
        m.name = std::string("[BOT] ") + ClockworkNames[i];
        roster.push_back(m);
    }
}
void lobby() {
    refreshBots();
    auto w = packet(Lobby);
    w.str(track);
    w.u32(laps);
    w.u32(playMode);
    w.u8(mirrored);
    w.u8(reversed);
    w.u8(pickups);
    w.str(hostedName);
    w.u32(maxPlayers);
    w.u32(roomMode);
    w.u32(onlineCup);
    w.str(onlineCup == CUSTOM_CUP ? FrCustomExport() : std::string());
    w.u32(cupRound);
    w.u8(cupComplete);
    w.u32(battleSeconds);
    w.u32(ratingLimit + 1);
    w.u8(botsEnabled);
    w.u32(unsigned(roster.size()));
    for (auto& m : roster) {
        writeMember(w, m);
        w.u32(cupPoints[m.id]);
    }
    broadcast(w);
}
void launch(bool nextRound = false) {
    replayReady.clear();
    roundScored = false;
    roundFinishedAt = 0;
    if (championshipRoom()) championshipStarted = true;
    collectedStars.assign(roster.size(), {});
    botRevision = 0;
    fprintf(stderr, "ONLINE launch epoch %u\n", epoch);
    inRace = true;
    raceEnding = false;
    if (!nextRound) { withdrawn.clear(); disconnected.clear(); }
    awaitingRaceEnd = false;
    loaded = false;
    running = false;
    phaseStart = now();
    sequence = lastSequence = 0;
    controls.clear();
    previousButtons = 0;
    std::fill(std::begin(actionCounts), std::end(actionCounts), 0);
    testPauseChecked = testActionSent = testActionDropped = testRemoteFireArmed = testRemoteFireSeen = false;
    g_bTitleScreenRunGame = !nextRound;
    if (nextRound) {
        cupReloadPending = true;
        for (auto& m : roster) m.loaded = false;
        GameLoopQuit = GAMELOOP_QUIT_RESTART;
    }
    g_pMenuHeader->SetNextMenu(nullptr);
    g_pActiveStateEngine = nullptr;
}
void tryGo() {
    if (!hosting || !loaded || running || raceEnding)
        return;
    for (auto& m : roster)
        if (!m.bot && !m.loaded && !withdrawn.count(m.id))
            return;
    auto w = packet(Go);
    w.u32(epoch);
    broadcast(w);
    running = true;
    InitCountDown();
    AllPlayersReady = TRUE;
    notice = "Race running";
}
void putVec(Writer& w, const FrVector3& v) {
    for (float x : v.v)
        w.f32(x);
}
FrVector3 getVec(Reader& r) {
    FrVector3 v;
    for (float& x : v.v)
        x = r.f32();
    return v;
}
void putBody(Writer& w, const NEWBODY& b) {
    putVec(w, b.Centre.Pos);
    putVec(w, b.Centre.Vel);
    putVec(w, b.AngVel);
    for (float x : b.Centre.Quat.v)
        w.f32(x);
    putVec(w, b.Centre.Impulse);
    putVec(w, b.AngImpulse);
    putVec(w, b.Centre.Shift);
}
struct Body {
    FrVector3 pos, vel, ang;
    QUATERNION q;
    FrVector3 impulse, angImpulse, shift;
};
Body bodyOf(const OBJECT* o) {
    const auto& b = o->body;
    return {b.Centre.Pos,     b.Centre.Vel, b.AngVel,      b.Centre.Quat,
            b.Centre.Impulse, b.AngImpulse, b.Centre.Shift};
}
Body getBody(Reader& r) {
    Body b;
    b.pos = getVec(r);
    b.vel = getVec(r);
    b.ang = getVec(r);
    float norm = 0;
    for (float& x : b.q.v) {
        x = r.f32();
        norm += x * x;
    }
    if (norm < .5f || norm > 1.5f)
        throw std::runtime_error("Invalid orientation");
    for (float& x : b.q.v)
        x /= std::sqrt(norm);
    b.impulse = getVec(r);
    b.angImpulse = getVec(r);
    b.shift = getVec(r);
    return b;
}
void applyBody(OBJECT* o, const Body& b) {
    o->body.Centre.OldPos = o->body.Centre.Pos = b.pos;
    o->body.Centre.Vel = b.vel;
    o->body.AngVel = b.ang;
    o->body.Centre.Quat = b.q;
    o->body.Centre.Impulse = b.impulse;
    o->body.AngImpulse = b.angImpulse;
    o->body.Centre.Shift = b.shift;
    QuatToMat(&o->body.Centre.Quat, &o->body.Centre.WMatrix);
    o->body.Centre.OldWMatrix = o->body.Centre.WMatrix;
}
// Restore collision geometry as well as the visible pose, including swept skins.
void restoreBody(OBJECT* o, const Body& b) {
    applyBody(o, b);
    auto& skin = o->body.CollSkin;
    BuildWorldSkin(&skin, &o->body.Centre.Pos, &o->body.Centre.WMatrix);
    std::swap(skin.WorldConvex, skin.OldWorldConvex);
    std::swap(skin.WorldSphere, skin.OldWorldSphere);
    BuildWorldSkin(&skin, &o->body.Centre.Pos, &o->body.Centre.WMatrix);
    GetFrameInertia(&o->body.BodyInvInertia, &o->body.Centre.WMatrix, &o->body.WorldInvInertia);
    UpdateObjectGrid(o);
}
// Existing mapped objects share stable replay IDs. Runtime weapon objects are
// reconstructed using the original object constructors, never raw memory.
bool dynamicType(int t) {
    return replicatedEffect(t);
}
struct CarState {
    Body body;
    int dx = 0, dy = 0;
    bool collide = true;
    unsigned ack, finish, pos, lap, lapTime, lastLap, bestLap, target, pickup, num, bomb, scrape;
    bool targeting, backtracking, prelap;
    float engine, distance, targetTime, steer, power, scale, revs, cycle, speed;
    float wheelPos[4], wheelAngle[4], wheelVel[4], wheelAngVel[4], wheelImpulse[4], wheelAngImpulse[4];
    unsigned wheelStatus[4], wheelMaterial[4];
};

struct ObjectState {
    unsigned id, owner;
    int type;
    bool draw, stacked;
    Body b;
    std::vector<float> extra;
};
// Network ownership model: only remote bodies are corrected; the local car always
// runs the original offline simulation. Transport uses direct GNS UDP connections.
struct RemoteMotion {
    Body body{};
    uint64_t arrival = 0;
    unsigned sequence = 0, latency = 0;
    bool fresh = false, collide = true, stacked = false;
};
std::map<unsigned, RemoteMotion> remoteMotion;
uint64_t snapshotStamp = 0, motionSent = 0;
unsigned motionSequence = 0;
unsigned localPhysicsSteps = 0, receivedSnapshots = 0, localContactSteps = 0, receivedMotions = 0,
         staleMotions = 0;
unsigned testPropLocalResponses = 0;
constexpr unsigned testPropId = 0x7fff0001;
FrVector3 testPropOrigin{};
bool testPropPlaced = false, testCarPlaced = false, reportedSmoothing = false;
unsigned localCarContacts = 0;
CTRL localFrameControls{};
void resetSmoothing() {
    remoteMotion.clear();
    snapshotStamp = motionSent = 0;
    motionSequence = 0;
    receivedMotions = staleMotions = 0;
    localPhysicsSteps = receivedSnapshots = localContactSteps = testPropLocalResponses = 0;
    reportedSmoothing = false;
    localCarContacts = 0;
    testCarPlaced = false;
    localFrameControls = {};
}
void rememberMotion(OBJECT* o, const Body& b, unsigned seq, bool collide = true, bool stacked = false,
                    unsigned latency = 0) {
    auto& r = remoteMotion[o->ReplayStoreInfo.ID];
    if (seq <= r.sequence)
        return;
    r = {b,    now(),   seq,    hosting ? latency : unsigned((std::clamp)(net.ping(server) / 2, 0, 150)),
         true, collide, stacked};
}
void sendCarMotion() {
    auto& p = *PLR_LocalPlayer;
    auto w = packet(CarMotion);
    w.u32(epoch);
    w.u32(++motionSequence);
    putBody(w, p.ownedObject->body);
    w.u8(p.ownedObject->body.CollSkin.AllowObjColls != 0);
    w.f32(p.car.SteerAngle);
    w.f32(p.car.EngineVolt);
    send(server, w, false);
    if (testing() && motionSequence == 120) {
        auto stale = packet(CarMotion);
        stale.u32(epoch);
        stale.u32(1);
        auto old = p.ownedObject->body;
        old.Centre.Pos.v[X] += 10000;
        putBody(stale, old);
        stale.u8(1);
        stale.f32(0);
        stale.f32(0);
        send(server, stale, true);
    }
}
void receiveCarMotion(Connection c, unsigned id, Reader& r) {
    auto e = r.u32(), seq = r.u32();
    auto b = getBody(r);
    bool collide = r.u8() != 0;
    float steer = r.f32(), engine = r.f32();
    r.end();
    if (!loaded || !running || e != epoch || withdrawn.count(id))
        return;
    for (float x : b.pos.v)
        if ((std::abs)(x) > 1e7f)
            throw std::runtime_error("Car position out of range");
    for (float x : b.vel.v)
        if ((std::abs)(x) > 1e5f)
            throw std::runtime_error("Car speed out of range");
    for (unsigned i = 0; i < roster.size(); ++i)
        if (roster[i].id == id) {
            auto& p = Players[i];
            auto& old = remoteMotion[p.ownedObject->ReplayStoreInfo.ID];
            if (seq <= old.sequence) {
                ++staleMotions;
                return;
            }
            ++receivedMotions;
            rememberMotion(p.ownedObject, b, seq, collide, false,
                           unsigned((std::clamp)(net.ping(c) / 2, 0, 150)));
            p.car.SteerAngle = steer;
            p.car.EngineVolt = engine;
            return;
        }
}
void snapshot() {
    collectedStars.resize(roster.size());
    auto w = packet(Snapshot);
    w.u32(epoch);
    w.u32(++sequence);
    w.u32(botRevision);
    w.u32(unsigned(now() - phaseStart));
    w.u32(TotalRaceTime);
    w.u32(CountdownTime);
    w.u32(unsigned(roster.size()));
    for (unsigned i = 0; i < roster.size(); ++i) {
        w.u32(unsigned(collectedStars[i].size()));
        for (long star : collectedStars[i]) w.u32(unsigned(star));
        auto& p = Players[i];
        // Deliberately contradict the owner's position once in the integration
        // test: consuming this echo would reintroduce rubber-banding.
        auto transmitted = p.ownedObject->body;
        if (testing() && i == 1 && sequence == 60)
            transmitted.Centre.Pos.v[X] += 1500;
        putBody(w, transmitted);
        w.u32(p.controls.lastdx);
        w.u32(p.controls.lastdy);
        w.u8(p.ownedObject->body.CollSkin.AllowObjColls != 0);
        w.u32(controls[roster[i].id].applied);
        w.f32(p.car.EngineVolt);
        w.u32(p.RaceFinishTime);
        w.u32(p.RacePosition);
        w.u32(p.car.Laps);
        w.u32(p.car.CurrentLapTime);
        w.u32(p.car.LastLapTime);
        w.u32(p.car.BestLapTime);
        w.f32(p.driverState.FinishDistPanel);
        w.u8(p.driverState.BackTracking != 0);
        w.u8(p.driverState.PreLap != 0);
        w.u32(p.PickupTarget && p.PickupTarget->player ? unsigned(p.PickupTarget->player->Slot)
                                                       : uint32_t(-1));
        w.u8(p.PickupTargetOn != 0);
        w.f32(p.PickupTargetTime);
        w.u32(p.PickupType);
        w.u32(p.PickupNum);
        w.f32(p.car.SteerAngle);
        w.f32(p.car.PowerTimer);
        w.f32(p.car.DrawScale);
        w.f32(p.car.Revs);
        w.f32(p.PickupCycleType);
        w.f32(p.PickupCycleSpeed);
        w.u32(p.car.IsBomb);
        w.u32(p.car.Body->ScrapeMaterial);
        for (auto& wheel : p.car.Wheel) {
            w.f32(wheel.Pos);
            w.f32(wheel.AngPos);
            w.f32(wheel.Vel);
            w.f32(wheel.AngVel);
            w.f32(wheel.Impulse);
            w.f32(wheel.AngImpulse);
            w.u32(wheel.Status);
            w.u32(wheel.SkidMaterial);
        }
    }
    for (unsigned i = 0; i < roster.size(); ++i) {
        float points[96];
        int n = FrDebugBotRoute(i, points);
        w.u8(n);
        for (int j = 0; j < n * 3; ++j)
            w.f32(points[j]);
    }
    w.u32(MAX_PICKUPS);
    for (auto& p : PickupArray) {
        w.u32(p.Mode);
        w.f32(p.Timer);
        putVec(w, p.Pos);
    }
    w.u32(FoxObj && FoxObj->player ? unsigned(FoxObj->player->Slot) : uint32_t(-1));
    for (unsigned i = 0; i < roster.size(); ++i)
        w.u32(Players[i].BombTagTimer);
    std::vector<OBJECT*> objects;
    for (auto* o = OBJ_ObjectHead; o; o = o->next)
        if (o->Type != OBJECT_TYPE_CAR && (o->body.CollSkin.AllowObjColls || dynamicType(o->Type)))
            objects.push_back(o);
    w.u32(unsigned(objects.size()));
    for (auto* o : objects) {
        w.u32(o->ReplayStoreInfo.ID);
        w.u32(o->Type);
        w.u32(o->player ? unsigned(o->player->Slot) : uint32_t(-1));
        w.u8(o->flag.Draw);
        w.u8(o->body.Stacked != 0);
        putBody(w, o->body);
        auto state = readEffectState(o);
        w.u32(unsigned(state.size()));
        for (float x : state)
            w.f32(x);
    }
    broadcast(w, false);
}
void receiveSnapshot(Reader& r) {
    unsigned e = r.u32(), seq = r.u32();
    if (e != epoch || !loaded || seq <= lastSequence)
        return;
    if (r.u32() != botRevision)
        return; // Reliable roster changes may arrive after a new snapshot.
    auto stamp = r.u32(), time = r.u32(), countdown = r.u32(), count = r.u32();
    if (count != roster.size() || count > MaxPlayers || countdown > 120000)
        throw std::runtime_error("Invalid race snapshot");
    std::vector<CarState> cars;
    std::vector<std::set<long>> stars(count);
    for (unsigned i = 0; i < count; ++i) {
        const auto nstars = r.u32();
        if (nstars > unsigned(TotalStarNum)) throw std::runtime_error("Invalid stunt score");
        for (unsigned j = 0; j < nstars; ++j) {
            auto id = r.u32();
            if (id >= unsigned(TotalStarNum) || !stars[i].insert(long(id)).second)
                throw std::runtime_error("Invalid stunt star");
        }
        CarState s;
        s.body = getBody(r);
        s.dx = int(r.u32());
        s.dy = int(r.u32());
        s.collide = r.u8() != 0;
        if ((std::abs)(int64_t(s.dx)) > CTRL_RANGE_MAX || (std::abs)(int64_t(s.dy)) > CTRL_RANGE_MAX)
            throw std::runtime_error("Invalid remote controls");
        s.ack = r.u32();
        s.engine = r.f32();
        s.finish = r.u32();
        s.pos = r.u32();
        s.lap = r.u32();
        s.lapTime = r.u32();
        s.lastLap = r.u32();
        s.bestLap = r.u32();
        s.distance = r.f32();
        s.backtracking = r.u8() != 0;
        s.prelap = r.u8() != 0;
        s.target = r.u32();
        s.targeting = r.u8() != 0;
        s.targetTime = r.f32();
        if (s.target >= count && s.target != uint32_t(-1))
            throw std::runtime_error("Invalid weapon target");
        s.pickup = r.u32();
        s.num = r.u32();
        s.steer = r.f32();
        s.power = r.f32();
        s.scale = r.f32();
        s.revs = r.f32();
        s.cycle = r.f32();
        s.speed = r.f32();
        s.bomb = r.u32();
        s.scrape = r.u32();
        if (s.scrape >= MATERIAL_NTYPES && s.scrape != uint32_t(MATERIAL_NONE))
            throw std::runtime_error("Invalid scrape material");
        for (int j = 0; j < 4; ++j) {
            s.wheelPos[j] = r.f32();
            s.wheelAngle[j] = r.f32();
            s.wheelVel[j] = r.f32();
            s.wheelAngVel[j] = r.f32();
            s.wheelImpulse[j] = r.f32();
            s.wheelAngImpulse[j] = r.f32();
            s.wheelStatus[j] = r.u32();
            s.wheelMaterial[j] = r.u32();
            if (s.wheelMaterial[j] >= MATERIAL_NTYPES && s.wheelMaterial[j] != uint32_t(MATERIAL_NONE))
                throw std::runtime_error("Invalid wheel material");
        }
        if ((s.pickup >= PICKUP_NTYPES && s.pickup != uint32_t(-1)) || s.num > 100 || s.lap > 10000)
            throw std::runtime_error("Invalid player state");
        cars.push_back(s);
    }
    for (unsigned i = 0; i < count; ++i) {
        float points[96];
        int n = r.u8();
        if (n > 32)
            throw std::runtime_error("Invalid bot path");
        for (int j = 0; j < n * 3; ++j)
            points[j] = r.f32();
        FrDebugSetBotRoute(i, n, points);
    }
    struct P {
        unsigned mode;
        float timer;
        FrVector3 pos;
    };
    std::vector<P> pickupState;
    auto np = r.u32();
    if (np != MAX_PICKUPS)
        throw std::runtime_error("Pickup count mismatch");
    for (unsigned i = 0; i < np; ++i) {
        P p;
        p.mode = r.u32();
        p.timer = r.f32();
        p.pos = getVec(r);
        pickupState.push_back(p);
    }
    const auto foxSlot = r.u32();
    if (foxSlot >= count && foxSlot != uint32_t(-1))
        throw std::runtime_error("Invalid tag owner");
    std::vector<unsigned> tagTimes;
    for (unsigned i = 0; i < count; ++i)
        tagTimes.push_back(r.u32());
    std::vector<ObjectState> objects;
    auto no = r.u32();
    if (no > MAX_OBJECTS)
        throw std::runtime_error("Too many objects");
    for (unsigned i = 0; i < no; ++i) {
        ObjectState o;
        o.id = r.u32();
        o.type = int(r.u32());
        o.owner = r.u32();
        o.draw = r.u8() != 0;
        o.stacked = r.u8() != 0;
        o.b = getBody(r);
        // Custom animated track parts (FOB 76) are created locally, never from packets.
        const auto* localPart = o.type == 76 ? OBJ_GetObjectWithReplayID(o.id) : nullptr;
        const bool customPart = localPart && localPart->Type == 76;
        if (o.type < 0 || (o.type >= OBJECT_TYPE_MAX && !customPart) || (o.owner >= count && o.owner != uint32_t(-1)))
            throw std::runtime_error("Invalid object: type=" + std::to_string(o.type) + " owner=" + std::to_string(o.owner) + " players=" + std::to_string(count));
        auto n = r.u32();
        if (n > 1024)
            throw std::runtime_error("Effect too large");
        while (n--)
            o.extra.push_back(r.f32());
        validateEffectState(o.type, o.extra, count);
        objects.push_back(o);
    }
    r.end();
    ++receivedSnapshots;
    if (stuntActive() && PLR_LocalPlayer && stars[PLR_LocalPlayer->Slot].size() >
        size_t(stuntScore(PLR_LocalPlayer))) g_SoundEngine.Play2DSound(EFFECT_Pickup, FALSE);
    collectedStars = std::move(stars);
    const Body localBefore = bodyOf(PLR_LocalPlayer->ownedObject);
    snapshotStamp = now();
    lastSequence = seq;
    TotalRaceTime = time;
    CountdownTime = countdown;
    AllPlayersReady = TRUE;
    for (unsigned i = 0; i < count; ++i) {
        if (FrDebugBotRemoved(i))
            continue;
        auto& p = Players[i];
        const auto& s = cars[i];
        p.RacePosition = s.pos;
        p.car.Laps = s.lap;
        p.car.CurrentLapTime = s.lapTime;
        p.car.LastLapTime = s.lastLap;
        p.car.BestLapTime = s.bestLap;
        p.driverState.FinishDistPanel = s.distance;
        p.driverState.BackTracking = s.backtracking;
        p.driverState.PreLap = s.prelap;
        p.PickupTarget = s.target < count ? Players[s.target].ownedObject : nullptr;
        p.PickupTargetOn = s.targeting;
        p.PickupTargetTime = s.targetTime;
        p.PickupType = s.pickup;
        p.PickupNum = s.num;
        if (&p != PLR_LocalPlayer)
            p.car.SteerAngle = s.steer;
        p.car.PowerTimer = s.power;
        p.car.DrawScale = s.scale;
        if (&p != PLR_LocalPlayer)
            p.car.Revs = s.revs;
        p.PickupCycleType = s.cycle;
        p.PickupCycleSpeed = s.speed;
        p.car.IsBomb = s.bomb;
        if (s.finish && !p.RaceFinishTime)
            SetPlayerFinished(&p, s.finish);
    }
    if (roomMode == 1) {
        for (unsigned i = 0; i < count; ++i)
            Players[i].BombTagTimer = tagTimes[i];
        if (foxSlot < count) {
            if (!FoxObj || FoxObj->player != &Players[foxSlot])
                TransferFox(FoxObj, FoxObj ? FoxObj->player : nullptr, &Players[foxSlot]);
            for (auto* o = OBJ_ObjectHead; o;) {
                auto* next = o->next;
                if (o->Type == OBJECT_TYPE_STAR)
                    OBJ_FreeObject(o);
                o = next;
            }
        } else if (FoxObj) {
            FoxObj->player->car.IsFox = FALSE;
            OBJ_FreeObject(FoxObj);
            FoxObj = nullptr;
        }
    }
    for (unsigned i = 0; i < count; ++i)
        if (&Players[i] != PLR_LocalPlayer && !FrDebugBotRemoved(i)) {
            auto& p = Players[i];
            rememberMotion(p.ownedObject, cars[i].body, seq, cars[i].collide);
            auto& control = controls[roster[i].id];
            control.x = cars[i].dx;
            control.y = cars[i].dy;
            control.stamp = now();
        }
    for (unsigned i = 0; i < np; ++i) {
        PickupArray[i].Mode = pickupState[i].mode;
        PickupArray[i].Timer = pickupState[i].timer;
        PickupArray[i].Pos = pickupState[i].pos;
    }
    std::set<unsigned> present;
    for (auto& s : objects) {
        const unsigned localId = dynamicType(s.type) ? (s.id | 0x80000000u) : s.id;
        present.insert(localId);
        auto* o = OBJ_GetObjectWithReplayID(localId);
        if (!o && dynamicType(s.type) && s.owner < count) {
            FrMatrix3 mat;
            QuatToMat(&s.b.q, &mat);
            FrObjectInitArg flags[4]{FrObjectInitArg(&Players[s.owner]), 128, 0, 0};
            if (s.type == OBJECT_TYPE_PUTTYBOMB)
                flags[1] = 1;
            o = CreateObject(&s.b.pos, &mat, s.type, flags);
            if (o)
                o->ReplayStoreInfo.ID = localId;
        }
        if (o && o->Type != OBJECT_TYPE_CAR && o->Type == s.type) {
            o->player = s.owner < count ? &Players[s.owner] : nullptr;
            o->flag.Draw = s.draw;
            rememberMotion(o, s.b, seq, true, s.stacked);
            applyEffectState(o, s.extra);
            if (dynamicType(s.type))
                observedEffects.insert(s.type);
            if (s.type == OBJECT_TYPE_PUTTYBOMB && s.owner == 1)
                testBombTransferred = true;
        }
    }
    for (auto* o = OBJ_ObjectHead; o;) {
        auto* next = o->next;
        if (dynamicType(o->Type) && !present.count(o->ReplayStoreInfo.ID)) {
            remoteMotion.erase(o->ReplayStoreInfo.ID);
            OBJ_FreeObject(o);
        }
        o = next;
    }
    // A snapshot must never rewind the owner's car, including during contacts.
    if (testing()) {
        const auto after = bodyOf(PLR_LocalPlayer->ownedObject);
        for (int j = 0; j < 3; ++j)
            if (after.pos.v[j] != localBefore.pos.v[j] || after.vel.v[j] != localBefore.vel.v[j])
                throw std::runtime_error("Snapshot overwrote locally owned car physics");
    }
}
// Keep the race roster and car slots stable until every peer leaves the track.
void withdrawPlayer(unsigned id) {
    withdrawn.insert(id);
    controls.erase(id);
    if (hosting && loaded && roomMode == 1 && FoxObj && FoxObj->player && roster[FoxObj->player->Slot].id == id) {
        FrPlayer* next = nullptr;
        for (unsigned i = 0; i < roster.size(); ++i)
            if (!withdrawn.count(roster[i].id) && !Players[i].RaceFinishTime) {
                next = &Players[i];
                break;
            }
        if (next)
            TransferFox(FoxObj, FoxObj->player, next);
        else {
            FoxObj->player->car.IsFox = FALSE;
            OBJ_FreeObject(FoxObj);
            FoxObj = nullptr;
        }
    }
    for (unsigned i = 0; i < roster.size(); ++i)
        if (roster[i].id == id) {
            roster[i].ready = false;
            if (loaded) {
                auto& p = Players[i];
                p.controls.dx = p.controls.dy = p.controls.digital = 0;
                p.ownedObject->body.CollSkin.AllowObjColls = FALSE;
                remoteMotion.erase(p.ownedObject->ReplayStoreInfo.ID);
            }
        }
}
void removePeer(Connection c) {
    pending.erase(c);
    auto it = peers.find(c);
    if (it == peers.end())
        return;
    const auto id = it->second;
    peers.erase(it);
    if (inRace) {
        disconnected.insert(id);
        withdrawPlayer(id);
        auto w = packet(Withdraw);
        w.u32(epoch);
        w.u32(id);
        broadcast(w);
        notice = "A player left. The race continues.";
        tryGo();
    } else {
        roster.erase(
            std::remove_if(roster.begin(), roster.end(), [&](const Member& m) { return m.id == id; }),
            roster.end());
        lobby();
    }
}
void message(Connection c, Reader& r) {
    if (r.u32() != 0x544c5646 || r.u32() != Protocol)
        throw std::runtime_error("Incompatible Free-Volt protocol");
    auto type = r.u8();
    if (hosting) {
        if (type == Hello) {
            const auto clientVersion = r.str(64);
            if (clientVersion != FV_BUILD_VERSION)
                throw std::runtime_error("Game version mismatch. Host: " FV_BUILD_VERSION "; client: " + clientVersion + ". Use the same game version.");
            if (championshipRoom() && championshipStarted && !cupComplete)
                throw std::runtime_error(ChampionshipJoinError);
            if (inRace || peers.count(c) || roomHumanCount() >= maxPlayers)
                throw std::runtime_error("Room is full or racing");
            auto m = readMember(r);
            auto hash = r.str(64);
            auto clientDebug = r.u8();
            r.end();
            if (clientDebug > 1)
                throw std::runtime_error("Invalid debug mode");
            if (clientDebug && !debugMode)
                throw std::runtime_error(DebugJoinError);
            if (m.bot || m.name.empty() || hash != carHash(m.car))
                throw std::runtime_error("Car data mismatch");
            m.id = nextId++;
            m.ready = m.loaded = false;
            peers[c] = m.id;
            pending.erase(c);
            roster.push_back(m);
            auto w = packet(Welcome);
            w.str(FV_BUILD_VERSION);
            w.u32(m.id);
            w.u8(debugMode);
            send(c, w);
            lobby();
            return;
        }
        auto it = peers.find(c);
        if (it == peers.end())
            throw std::runtime_error("Handshake required for message " + std::to_string(type));
        if (type == PickupRequest) {
            const auto e = r.u32(), pickup = r.u32(), count = r.u32();
            r.end();
            if (pickup >= PICKUP_NTYPES || count < 1 || count > 99)
                throw std::runtime_error("Invalid pickup request");
            if (!inRace || !loaded || !running || raceEnding || e != epoch || withdrawn.count(it->second))
                return;
            // The connection owns the destination: clients cannot grant other players pickups.
            for (unsigned i = 0; i < roster.size(); ++i)
                if (roster[i].id == it->second && !Players[i].RaceFinishTime)
                    GivePickupToPlayer(&Players[i], pickup, count);
            return;
        }
        if (type == Withdraw) {
            auto e = r.u32();
            r.end();
            if (!inRace || e != epoch)
                return;
            withdrawPlayer(it->second);
            auto w = packet(Withdraw);
            w.u32(epoch);
            w.u32(it->second);
            broadcast(w);
            tryGo();
            return;
        }
        if (type == CarMotion) {
            receiveCarMotion(c, it->second, r);
            return;
        }
        if (type == CarChoice) {
            auto choice = readMember(r);
            auto hash = r.str(64);
            r.end();
            if (inRace)
                return;
            if (choice.bot || !memberCarAllowed(choice))
                throw std::runtime_error("Car does not match the room rating");
            if (hash != carHash(choice.car))
                throw std::runtime_error("Car data mismatch");
            for (auto& m : roster)
                if (m.id == it->second) {
                    m.name = choice.name;
                    m.car = choice.car;
                    m.skin = choice.skin;
                    m.ready = false;
                }
            lobby();
            return;
        }
        if (type == Ready) {
            bool value = r.u8() != 0;
            r.end();
            if (inRace)
                return;
            for (auto& m : roster)
                if (m.id == it->second)
                    m.ready = value && memberCarAllowed(m);
            lobby();
        } else if (type == Loaded) {
            auto e = r.u32();
            auto hash = r.str(64);
            r.end();
            if (!inRace || e != epoch)
                return;
            if (hash != trackHash(track))
                throw std::runtime_error("Track data mismatch");
            for (auto& m : roster)
                if (m.id == it->second)
                    m.loaded = true;
            tryGo();
        } else if (type == ReplayReady) {
            const auto e = r.u32(); r.end();
            if (inRace && championshipRoom() && e == epoch && !withdrawn.count(it->second))
                replayReady.insert(it->second);
        } else if (type == Input) {
            auto e = r.u32(), seq = r.u32();
            int x = int(r.u32()), y = int(r.u32());
            auto buttons = r.u32();
            unsigned presses[3];
            for (auto& value : presses)
                value = r.u32();
            r.end();
            if (!inRace || e != epoch || withdrawn.count(it->second))
                return;
            if (abs(int64_t(x)) > CTRL_RANGE_MAX || abs(int64_t(y)) > CTRL_RANGE_MAX ||
                (buttons & ~unsigned(CTRL_FIRE | CTRL_REPOSITION | CTRL_HONKA)))
                throw std::runtime_error("Invalid controls");
            auto& input = controls[it->second];
            if (seq > input.seq) {
                for (int i = 0; i < 3; ++i) {
                    if (unsigned(presses[i] - input.pressed[i]) > 32)
                        throw std::runtime_error("Invalid input action count");
                    if (presses[i] != input.pressed[i])
                        input.pending |= actionBits[i];
                    input.pressed[i] = presses[i];
                }
                input.x = x;
                input.y = y;
                input.buttons = buttons;
                input.seq = seq;
                input.stamp = now();
            }
        } else
            throw std::runtime_error("Unexpected client message");
    } else {
        if (c != server)
            throw std::runtime_error("Unknown server");
        if (type == Welcome) {
            const auto hostVersion = r.str(64);
            if (hostVersion != FV_BUILD_VERSION)
                throw std::runtime_error("Game version mismatch. Host: " + hostVersion + "; client: " FV_BUILD_VERSION ". Use the same game version.");
            me = r.u32();
            auto hostDebug = r.u8();
            r.end();
            if (hostDebug > 1)
                throw std::runtime_error("Invalid debug mode");
            if (debugMode && !hostDebug)
                throw std::runtime_error(DebugJoinError);
            welcomed = true;
            notice = "Connected";
        } else if (type == Lobby) {
            if (inRace)
                return;
            auto t = r.str(240);
            auto l = r.u32(), mode = r.u32();
            bool m = r.u8() != 0, v = r.u8() != 0, p = r.u8() != 0;
            auto name = r.str(64);
            auto limit = r.u32(), gameMode = r.u32();
            auto cup = r.u32();
            auto custom = r.str(4096);
            if (cup == CUSTOM_CUP) FrCustomImport(custom);
            else if (!custom.empty()) throw std::runtime_error("Unexpected custom championship");
            auto round = r.u32();
            bool completed = r.u8() != 0;
            auto seconds = r.u32(), rating = r.u32();
            bool bots = r.u8() != 0;
            auto n = r.u32();
            if (cup < 1 || cup > CUSTOM_CUP || round >= unsigned(CupData[cup].NRaces) ||
                seconds < 30 || seconds > (gameMode == 2 ? 300u : 120u) || seconds % 30 || rating > CAR_NRATINGS || !limit ||
                limit > MaxPlayers || gameMode > FR_ONLINE_MODE_BOAT || !n || n > limit || !l || l > 99 || mode > MODE_KIDS)
                throw std::runtime_error("Invalid room settings");
            std::vector<Member> list;
            std::set<unsigned> ids;
            std::map<unsigned, unsigned> points;
            for (unsigned i = 0; i < n; ++i) {
                auto a = readMember(r);
                points[a.id] = r.u32();
                if (!ids.insert(a.id).second)
                    throw std::runtime_error("Duplicate player ID");
                list.push_back(a);
            }
            r.end();
            if (GetLevelNum(const_cast<char*>(t.c_str())) < 0)
                throw std::runtime_error("Missing track: " + t);
            hostedName = name;
            maxPlayers = limit;
            roomMode = gameMode;
            FrBoatRacing = boatRoom();
            onlineCup = cup;
            cupRound = round;
            cupComplete = completed;
            cupPoints = std::move(points);
            battleSeconds = seconds;
            ratingLimit = int(rating) - 1;
            botsEnabled = bots;
            track = t;
            laps = l;
            playMode = mode;
            mirrored = m;
            reversed = v;
            pickups = p;
            roster = std::move(list);
            notice = "Connected";
        } else if (type == Start && !inRace) {
            epoch = r.u32();
            raceSeed = r.u32();
            auto hash = r.str(64);
            auto n = r.u32();
            if (n != roster.size())
                throw std::runtime_error("Roster mismatch");
            for (auto& m : roster)
                if (r.str(64) != carHash(m.car))
                    throw std::runtime_error("Car data mismatch");
            r.end();
            if (hash != trackHash(track))
                throw std::runtime_error("Track data mismatch");
            launch();
        } else if (type == Go) {
            auto e = r.u32();
            r.end();
            if (inRace && e == epoch && loaded) {
                running = true;
                AllPlayersReady = TRUE;
                notice = "Race running";
            }
        } else if (type == BotChange) {
            const unsigned e = r.u32(), revision = r.u32(), op = r.u8(), slot = r.u32();
            if (!inRace || !loaded || e != epoch)
                return;
            if (revision != botRevision + 1 || slot >= MaxPlayers || op > 1)
                throw std::runtime_error("Invalid bot roster update");
            if (op == 0) {
                auto member = readMember(r);
                auto id = r.u32();
                auto body = getBody(r);
                r.end();
                if (!member.bot || slot > roster.size() || (slot < roster.size() && !FrDebugBotRemoved(slot)))
                    throw std::runtime_error("Invalid bot slot");
                auto* p = FrDebugAddBot(carIndex(member.car), int(slot));
                if (!p)
                    throw std::runtime_error("Cannot create replicated bot");
                if (slot == roster.size())
                    roster.push_back(member);
                else
                    roster[slot] = member;
                p->PlayerID = member.id;
                p->ownedObject->ReplayStoreInfo.ID = id;
                strncpy(p->PlayerName, member.name.c_str(), MAX_PLAYER_NAME - 1);
                restoreBody(p->ownedObject, body);
                p->controlHandler = readRemote;
                p->ownedObject->aihandler = (AI_HANDLER)AI_RemoteAiHandler;
            } else {
                r.end();
                if (slot >= roster.size() || !roster[slot].bot)
                    throw std::runtime_error("Cannot remove a human");
                FrDebugRemoveBot(int(slot));
            }
            remoteMotion.erase(Players[slot].ownedObject->ReplayStoreInfo.ID);
            botRevision = revision;
        } else if (type == Snapshot) {
            if (inRace)
                receiveSnapshot(r);
        } else if (type == Withdraw) {
            auto e = r.u32(), id = r.u32();
            r.end();
            if (inRace && e == epoch)
                withdrawPlayer(id);
        } else if (type == CupAdvance) {
            if (!inRace || !championshipRoom()) throw std::runtime_error("Unexpected championship transition");
            auto round = r.u32(), nextEpoch = r.u32(), seed = r.u32();
            auto hash = r.str(64);
            if (round != cupRound + 1 || round > unsigned(CupData[onlineCup].NRaces) || nextEpoch <= epoch)
                throw std::runtime_error("Invalid championship round");
            std::map<unsigned, unsigned> points;
            std::vector<std::string> nextCars;
            for (const auto& m : roster) { points[m.id] = r.u32(); auto car = r.str(240); carIndex(car);
                if (!m.bot && car != m.car) throw std::runtime_error("Championship changed human car"); nextCars.push_back(car); }
            r.end();
            cupPoints = std::move(points);
            if (round == unsigned(CupData[onlineCup].NRaces)) {
                cupComplete = true;
            } else {
                cupRound = round;
                for (size_t i = 0; i < roster.size(); ++i) if (roster[i].bot) {
                    roster[i].car = nextCars[i]; roster[i].skin = 0;
                }
                applyCupTrack();
                if (hash != trackHash(track)) throw std::runtime_error("Championship track data mismatch");
                epoch = nextEpoch;
                raceSeed = seed;
                launch(true);
            }
        } else if (type == Back) {
            r.end();
            awaitingRaceEnd = false;
            running = false;
            if (inRace) {
                if (championshipRoom() && cupComplete && replayReady.count(me)) GameLoopQuit = GAMELOOP_QUIT_FRONTEND;
                else if (!testing() && PLR_LocalPlayer && PLR_LocalPlayer->RaceFinishTime) {
                    if (!FrReplayResultsOpen()) FrReplayOpenResults();
                }
                else GameLoopQuit = GAMELOOP_QUIT_FRONTEND;
            }
        } else
            throw std::runtime_error("Unexpected server message");
    }
}
} // namespace
// Called before the normal object integrator. Contact normals are still from
// the preceding physics step.
bool remoteObject(object_def* o) {
    return inRace && !hosting && o->Type != OBJECT_TYPE_CAR && remoteMotion.count(o->ReplayStoreInfo.ID) != 0;
}
void syncRemote(object_def* o) {
    if (!inRace || !loaded)
        return;
    if (o->player && withdrawn.count(roster[o->player->Slot].id)) {
        o->body.CollSkin.AllowObjColls = FALSE;
        return;
    }
    if (!running || o == PLR_LocalPlayer->ownedObject)
        return;
    auto it = remoteMotion.find(o->ReplayStoreInfo.ID);
    if (it == remoteMotion.end())
        return;
    auto& r = it->second;
    const auto age = now() - r.arrival;
    if (o->Type == OBJECT_TYPE_CAR)
        o->body.CollSkin.AllowObjColls = remoteContactAllowed(age, r.collide);
    if (age > 500)
        return;
    Body body = bodyOf(o);
    FrVector3 delta{};
    const float advance = remoteAdvance(age + r.latency);
    auto targetRotation = r.body.q;
    QUATERNION rotationDelta;
    VecMulQuat(&r.body.ang, &targetRotation, &rotationDelta);
    QuatPlusEqScalarQuat(&targetRotation, advance * .5f, &rotationDelta);
    NormalizeQuat(&targetRotation);
    float distance2 = 0;
    for (int j = 0; j < 3; ++j) {
        delta.v[j] = r.body.pos.v[j] + r.body.vel.v[j] * advance - body.pos.v[j];
        distance2 += delta.v[j] * delta.v[j];
    }
    const bool teleport = distance2 > 500.f * 500.f;
    if (teleport) {
        body = r.body;
    } else {
        VecMulScalar(&delta, smoothFactor(TimeStep, 12.f));
        for (auto* contact = o->body.BodyCollHead; contact; contact = contact->Next) {
            auto* normal = PlaneNormal(&contact->Plane);
            removeInwardCorrection(delta.v, normal->v);
        }
        if (o->Type == OBJECT_TYPE_CAR)
            for (auto* contact = o->player->car.WheelCollHead; contact; contact = contact->Next) {
                auto* normal = PlaneNormal(&contact->Plane);
                removeInwardCorrection(delta.v, normal->v);
            }
        VecPlusEqVec(&body.pos, &delta);
        interpolateRotation(body.q.v, targetRotation.v, smoothFactor(TimeStep, 18.f), body.q.v);
        if (r.fresh) {
            body.vel = r.body.vel;
            body.ang = r.body.ang;
        }
    }
    if (r.stacked && o->CollType == COLL_TYPE_BODY && o->body.NOtherContacts == 0 && distance2 < 4.f) {
        body = r.body;
        body.impulse = {};
        body.angImpulse = {};
        body.shift = {};
        if (o->movementHandler) {
            o->defaultmovehandler = o->movementHandler;
            o->defaultcollhandler = o->collisionHandler;
        }
        o->movementHandler = nullptr;
        o->collisionHandler = reinterpret_cast<COLL_HANDLER>(COL_WaitForCollision);
        o->body.Stacked = TRUE;
        o->body.CollSkin.AllowWorldColls = FALSE;
        r.fresh = false;
        restoreBody(o, body);
        return;
    }
    r.fresh = false;
    restoreBody(o, body);
    // Sleeping objects must wake when their owner moves them. Never freeze a
    // body that is currently touching the local car merely on a sleep packet.
    if (o->CollType == COLL_TYPE_BODY && !o->movementHandler && (!r.stacked || distance2 > .01f)) {
        o->movementHandler = o->defaultmovehandler;
        o->collisionHandler = o->defaultcollhandler;
        o->body.CollSkin.AllowWorldColls = TRUE;
        o->body.Stacked = FALSE;
        o->body.NoMoveTime = 0;
    }
}
void afterPhysicsStep() {
    if (!inRace || !running || !loaded)
        return;
    ++localPhysicsSteps;
    for (unsigned i = 0; i < roster.size(); ++i)
        if (&Players[i] != PLR_LocalPlayer &&
            HaveCarsCollided(PLR_LocalPlayer->ownedObject, Players[i].ownedObject))
            ++localCarContacts;
    if (PLR_LocalPlayer->ownedObject->body.NOtherContacts > 0)
        ++localContactSteps;
    static uint64_t previousSnapshot = 0;
    if (testing() && !hosting && snapshotStamp == previousSnapshot) {
        auto* prop = OBJ_GetObjectWithReplayID(testPropId);
        if (prop && prop->body.NOtherContacts > 0 &&
            (std::abs)(prop->body.Centre.Impulse.v[X]) + (std::abs)(prop->body.Centre.Impulse.v[Z]) > .01f)
            ++testPropLocalResponses;
    }
    previousSnapshot = snapshotStamp;
}
void readLocal(PlayerStruct* p) {
    if (hosting) {
        FrReadRaceControl(p);
        if (testCarPlaced && now() - testRaceStart < 5000) {
            p->controls.dy = 0;
            p->controls.digital |= CTRL_FULLBRAKE;
        }
        return;
    }
    // Sample once per rendered frame, retain edge state across physics steps.
    p->controls.dx = localFrameControls.dx;
    p->controls.dy = localFrameControls.dy;
    p->controls.digital = localFrameControls.digital;
}
const std::vector<Member>& members() {
    return roster;
}
const std::string& status() {
    return notice;
}
void setStatus(const std::string& s) {
    notice = s;
}
std::string displayTrack() {
    int index = GetLevelNum(const_cast<char*>(track.c_str()));
    if (index < 0)
        return track;
    auto* info = GetLevelInfo(index);
    std::wstring name(info->strName);
    return std::string(name.begin(), name.end());
}
const std::string& roomName() {
    return hostedName;
}
unsigned roomLimit() {
    return maxPlayers;
}
bool battleRoom() {
    return roomMode == 1;
}
unsigned gameMode() { return roomMode; }
bool stuntRoom() { return roomMode == 2; }
bool championshipRoom() { return roomMode == 3; }
bool boatRoom() { return roomMode == FR_ONLINE_MODE_BOAT; }
bool championshipInProgress() { return active() && championshipRoom() && championshipStarted && !cupComplete; }
void prepareRaceTransition() {
    if (cupReloadPending) { cupReloadPending = false; prepareRace(); }
}
std::string modeName() {
    if (championshipRoom()) return (onlineCup == CUSTOM_CUP ?
        std::string(FrCustomCupName(), FrCustomCupName() + wcslen(FrCustomCupName())) + " " : std::string("Championship ")) + (cupComplete ? "complete" :
        std::to_string(cupRound + 1) + "/" + std::to_string(CupData[onlineCup].NRaces));
    return stuntRoom() ? "Stunt Arena" : battleRoom() ? "Battle Tag" : boatRoom() ? "Boat Racing" : "Single Race";
}
unsigned championshipPoints(unsigned id) {
    const auto it = cupPoints.find(id);
    return it == cupPoints.end() ? 0 : it->second;
}
void selectMode(unsigned mode, unsigned cup) {
    if (mode > FR_ONLINE_MODE_BOAT || cup < 1 || cup > CUSTOM_CUP || inRace || (active() && !host()))
        throw std::runtime_error("Invalid online game mode");
    if (mode == 3 && (CupData[cup].NRaces < 1 || CupData[cup].NRaces > MAX_CUP_RACES))
        throw std::runtime_error("Select a valid championship first");
    if (mode == 3)
        for (int i = 0; i < CupData[cup].NRaces; ++i)
            if (!DoesLevelExist(CupData[cup].Level[i].Num))
                throw std::runtime_error("Missing championship track");
    roomMode = mode;
    FrBoatRacing = boatRoom();
    onlineCup = cup;
    cupRound = 0;
    cupComplete = roundScored = false;
    championshipStarted = false;
    cupPoints.clear();
    if (stuntRoom()) botsEnabled = false;
    battleSeconds = (std::min)(battleSeconds, 120u);
}
bool stuntActive() { return inRace && stuntRoom() && GameSettings.GameType == GAMETYPE_TRAINING; }
bool stuntHasStar(const FrPlayer* p, long id) {
    return p && size_t(p->Slot) < collectedStars.size() && collectedStars[p->Slot].count(id);
}
long stuntScore(const FrPlayer* p) {
    return p && size_t(p->Slot) < collectedStars.size() ? long(collectedStars[p->Slot].size()) : 0;
}
long stuntSeconds() { return (std::max)(0L, long(battleSeconds) - long(TotalRaceTime / 1000)); }
long stuntMilliseconds() { return (std::max)(0L, long(battleSeconds) * 1000 - long(TotalRaceTime)); }
long stuntRank(const FrPlayer* p) {
    long rank = 1;
    for (unsigned i = 0; i < roster.size(); ++i) {
        const auto* other = &Players[i];
        if (withdrawn.count(roster[i].id)) continue;
        if (stuntScore(other) > stuntScore(p) ||
            (stuntScore(other) == stuntScore(p) && other->RaceFinishTime &&
             (!p->RaceFinishTime || other->RaceFinishTime < p->RaceFinishTime))) ++rank;
    }
    return rank;
}
void collectStuntStar(FrPlayer* p, long id) {
    if (!stuntActive() || !hosting || !running || CountdownTime || !p || p->RaceFinishTime ||
        !stuntSeconds() || id < 0 || id >= TotalStarNum || size_t(p->Slot) >= collectedStars.size() ||
        withdrawn.count(roster[p->Slot].id)) return;
    if (!collectedStars[p->Slot].insert(id).second) return;
    if (p == PLR_LocalPlayer) g_SoundEngine.Play2DSound(EFFECT_Pickup, FALSE);
    if (stuntScore(p) == TotalStarNum) SetPlayerFinished(p, (std::max)(1UL, TotalRaceTime));
}
void setRoomOptions(const std::string& name, unsigned limit, bool battle) {
    if (name.empty() || name.size() > 64 || limit < 1 || limit > MaxPlayers || limit < roomHumanCount())
        throw std::runtime_error("Invalid room name or player limit");
    hostedName = name;
    maxPlayers = limit;
    roomMode = battle ? 1 : 0;
}
std::string displayCar(const std::string& car) {
    return CarInfo[carIndex(car)].Name;
}
int roomTrack() {
    return GetLevelNum(const_cast<char*>(track.c_str()));
}
unsigned roomLaps() {
    return laps;
}
std::string roomSettings() {
    return modeName() + " | " + displayTrack() +
           (battleRoom() || stuntRoom() ? std::string() : "  |  " + std::to_string(laps) + " laps") +
           (mirrored ? "  Mirror" : "") + (reversed ? "  Reverse" : "") + (pickups ? "  Pickups" : "");
}
void updateRoomSettings() {
    if (!host() || inRace)
        return;
    track = GetLevelInfo(gTitleScreenVars.iLevelNum)->szDir;
    laps = gTitleScreenVars.numberOfLaps;
    playMode = gTitleScreenVars.playMode;
    mirrored = gTitleScreenVars.mirror != 0;
    reversed = gTitleScreenVars.reverse != 0;
    pickups = gTitleScreenVars.pickUps != 0;
    if (championshipRoom()) applyCupTrack();
    if (stuntRoom()) { pickups = false; mirrored = reversed = false; playMode = MODE_ARCADE; }
    for (auto& m : roster)
        m.ready = m.bot || m.id == 0;
    lobby();
}
unsigned roomHumanCount() {
    return unsigned(std::count_if(roster.begin(), roster.end(), [](const Member& m) { return !m.bot; }));
}
bool roomBots() {
    return botsEnabled;
}
void setRoomBots(bool value) {
    if (value && stuntRoom()) throw std::runtime_error("Stunt Arena is for human players");
    if (!host() || inRace)
        throw std::runtime_error("Only the host can change bots");
    if (value && botCars(ratingLimit).empty())
        throw std::runtime_error("No AI cars available for this rating");
    if (botsEnabled == value)
        return;
    botsEnabled = value;
    for (auto& m : roster)
        if (!m.bot)
            m.ready = false;
    refreshBots(true);
    lobby();
}
unsigned roomBattleSeconds() {
    return battleSeconds;
}
int roomRating() {
    return ratingLimit;
}
// Overlay multiplayer access without changing progress-backed catalogue flags.
static bool menuContentAccess = false;
void setMenuContentAccess(bool value) {
    menuContentAccess = value;
}
bool contentUnlocked() {
    return menuContentAccess || active() || FrSplitInput.active;
}
bool carSelectable(int car) {
    return FrCarInstalled(car) && (contentUnlocked() || CarInfo[car].Selectable);
}
bool carAllowed(int car) {
    return car >= 0 && car < NCarTypes &&
           (!active() || ratingLimit < 0 || CarInfo[car].Rating == ratingLimit) &&
           (!active() || FrIsBoatCar(car) == boatRoom());
}
bool memberCarAllowed(const Member& m) {
    if (m.bot && championshipRoom() && onlineCup == CUSTOM_CUP) {
        const int rating = FrCustomResolvedBotRating(cupRound, roster.empty() ? GameSettings.CarType : carIndex(roster.front().car));
        return rating < 0 || CarInfo[carIndex(m.car)].Rating == rating;
    }
    return carAllowed(carIndex(m.car));
}
void changeRoomRules(unsigned limit, unsigned newLaps, unsigned seconds, int rating) {
    if (!host() || inRace)
        throw std::runtime_error("Only the host can change room options");
    if (limit < 1 || limit > MaxPlayers || limit < roomHumanCount())
        throw std::runtime_error("Player limit cannot be below the connected player count");
    if (newLaps < 1 || newLaps > 99 || seconds < 30 || seconds > (stuntRoom() ? 300u : 120u) || seconds % 30 || rating < -1 ||
        rating >= CAR_NRATINGS)
        throw std::runtime_error("Invalid multiplayer options");
    bool available = false;
    for (int i = 0; i < NCarTypes; ++i)
        if (carSelectable(i) && FrIsBoatCar(i) == boatRoom() && (rating < 0 || CarInfo[i].Rating == rating))
            available = true;
    if (!available)
        throw std::runtime_error("No selectable cars in this rating");
    if (botsEnabled && botCars(rating).empty())
        throw std::runtime_error("No AI cars available for this rating");
    if (maxPlayers == limit && laps == newLaps && battleSeconds == seconds && ratingLimit == rating)
        return;
    const bool reroll = ratingLimit != rating;
    maxPlayers = limit;
    laps = newLaps;
    if (championshipRoom()) applyCupTrack();
    battleSeconds = seconds;
    ratingLimit = rating;
    gTitleScreenVars.numberOfLaps = laps;
    for (auto& m : roster)
        m.ready = false;
    refreshBots(reroll);
    notice = "Room options updated";
    lobby();
}
void updateCar() {
    if (!enabled || inRace || awaitingRaceEnd || (!hosting && !welcomed))
        return;
    auto choice = local();
    if (choice.bot || !memberCarAllowed(choice)) {
        notice = "Select a vehicle matching the room rating";
        return;
    }
    if (hosting) {
        roster.front().name = choice.name;
        roster.front().car = choice.car;
        roster.front().skin = choice.skin;
        lobby();
    } else {
        auto w = packet(CarChoice);
        writeMember(w, choice);
        w.str(carHash(choice.car));
        send(server, w);
    }
}
bool waitingForRace() {
    return awaitingRaceEnd;
}
void setDebugMode(bool value) {
    debugMode = value;
}
bool connected() {
    return enabled && (hosting || welcomed);
}
bool active() {
    return enabled;
}
bool host() {
    return hosting && enabled;
}
bool racing() {
    return inRace;
}
bool loading() {
    return inRace && !running;
}
bool simulate() {
    return !inRace || running;
}
unsigned localId() {
    return me;
}
int ping() {
    return server ? net.ping(server) : 0;
}
void leave() {
    lanHost.stop();
    championshipStarted = false;
    cupReloadPending = false;
    cupPoints.clear();
    cupRound = 0;
    cupComplete = roundScored = false;
    setMenuContentAccess(false);
    botsEnabled = false;
    withdrawn.clear();
    disconnected.clear();
    awaitingRaceEnd = returnToWaiting = false;
    net.shutdown();
    peers.clear();
    pending.clear();
    roster.clear();
    controls.clear();
    enabled = hosting = inRace = loaded = running = welcomed = false;
    server = 0;
    me = 0;
    GameSettings.MultiType = MULTITYPE_NONE;
}
void hostRoom() {
    leave();
    ratingLimit = -1;
    battleSeconds = 120;
    net.initialize("FreeVolt");
    net.listen();
    enabled = hosting = true;
    me = 0;
    nextId = 1;
    auto m = local();
    m.id = 0;
    m.ready = true;
    roster.push_back(m);
    track = GetLevelInfo(gTitleScreenVars.iLevelNum)->szDir;
    laps = gTitleScreenVars.numberOfLaps;
    playMode = gTitleScreenVars.playMode;
    mirrored = gTitleScreenVars.mirror != 0;
    reversed = gTitleScreenVars.reverse != 0;
    pickups = gTitleScreenVars.pickUps != 0;
    GameSettings.MultiType = MULTITYPE_SERVER;
    notice = "Hosting on UDP port " + std::to_string(GamePort);
}
bool validAddress(const std::string& address) {
    return fr_net::validAddress(address);
}
void join(const std::string& address) {
    if (!validAddress(address))
        throw std::runtime_error("Enter a valid IP address or hostname without a port");
    leave();
    ratingLimit = -1;
    battleSeconds = 120;
    net.initialize("FreeVolt");
    server = net.connect(address);
    enabled = true;
    GameSettings.MultiType = MULTITYPE_CLIENT;
    notice = "Connecting to " + address;
}
void ready(bool value) {
    if (!enabled || inRace || awaitingRaceEnd || (!hosting && !welcomed))
        return;
    if (value) {
        for (const auto& m : roster)
            if (m.id == me && !memberCarAllowed(m)) {
                notice = "Select a vehicle matching the room rating";
                return;
            }
    }
    if (hosting) {
        roster[0].ready = value;
        lobby();
    } else {
        auto w = packet(Ready);
        w.u8(value);
        send(server, w);
    }
}
bool canStart() {
    return host() && !inRace &&
           std::all_of(roster.begin(), roster.end(), [](const Member& m) { return memberCarAllowed(m); }) &&
           std::any_of(roster.begin(), roster.end(), [](const Member& m) { return m.ready; });
}
bool start() {
    if (!host() || inRace || roster.empty()) {
        notice = "Only the host can start a race.";
        return false;
    }
    if (!canStart()) {
        notice = "Need a ready player and vehicles matching the room rating.";
        return false;
    }
    if (championshipRoom() && cupComplete) {
        cupComplete = false;
        cupRound = 0;
        cupPoints.clear();
        applyCupTrack();
        lobby();
    }
    auto w = packet(Start);
    if (championshipRoom()) championshipStarted = true;
    w.u32(++epoch);
    raceSeed = unsigned(now()) ^ (epoch * 0x9e3779b9u);
    if (testing())
        if (const char* seed = std::getenv("FREEVOLT_TEST_BATTLE_SEED"))
            raceSeed = unsigned(std::stoul(seed));
    w.u32(raceSeed);
    w.str(trackHash(track));
    w.u32(unsigned(roster.size()));
    for (auto& m : roster) {
        w.str(carHash(m.car));
        m.loaded = false;
    }
    broadcast(w);
    launch();
    return true;
}
// Preserve race slots until the frontend has unloaded their objects. Stop all
// network race callbacks immediately, including during the exit fade.
void lostHost() {
    const bool keepResults = !testing() && inRace && PLR_LocalPlayer && PLR_LocalPlayer->RaceFinishTime;
    raceEnding = true;
    running = loaded = false;
    awaitingRaceEnd = returnToWaiting = false;
    g_bTitleScreenRunGame = FALSE;
    if (inRace && !keepResults)
        GameLoopQuit = GAMELOOP_QUIT_FRONTEND;
    net.shutdown();
    enabled = welcomed = false;
    server = 0;
    if (keepResults && !FrReplayResultsOpen()) FrReplayOpenResults();
}
void pump() {
    if (host()) {
        LanGame game;
        game.host = roster.empty() ? "Host" : roster.front().name;
        game.track = displayTrack();
        game.mode = modeName();
        game.version = FV_BUILD_VERSION;
        game.players = roomHumanCount();
        game.capacity = roomLimit();
        game.racing = inRace;
        game.joinable = !inRace && game.players < game.capacity && !championshipInProgress();
        lanHost.advertise(game);
    }

    if (testing() && lifecycleTest == "championship-locked" && testRole == "client" &&
        testCupRejections == 1 && !testCupRetry && now() - testStarted > 10000) {
        testCupRetry = true;
        join("127.0.0.1");
    }
    if (testing() && now() - testStarted > 100000)
        throw std::runtime_error("Online integration timed out: " + notice);
    if (!enabled) {
        if (lifecycleTest == "host-close" && testRole == "client" && testRound && !inRace &&
            GameSettings.GameType == GAMETYPE_FRONTEND && g_pActiveStateEngine) {
            testPassed = true;
            printf("PASS online: client returned to frontend after host process closed\n");
        }
        return;
    }
    for (auto& e : net.poll()) {
        if (!enabled)
            break; // Remaining events belong to the closed session.
        try {
            if (e.kind == Event::Connected) {
                fprintf(stderr, "ONLINE connected %u host=%d\n", e.connection, int(hosting));
                if (hosting) {
                    if (!peers.count(e.connection))
                        pending[e.connection] = now();
                } else {
                    auto w = packet(Hello);
                    w.str(testing() && lifecycleTest == "version-mismatch" ? "0.0.0-test" : FV_BUILD_VERSION);
                    auto m = local();
                    writeMember(w, m);
                    w.str(carHash(m.car));
                    w.u8(debugMode);
                    send(server, w);
                }
            } else if (e.kind == Event::Message) {
                Reader r(e.data.data(), e.data.size());
                message(e.connection, r);
            } else if (hosting) {
                if (testing() && testRound >= 2 && testMoved && now() - testRaceStart > 18000) {
                    testPassed = true;
                    printf("PASS online: client completed second race smoke test\n");
                }
                removePeer(e.connection);
            } else {
                notice = "Disconnected: " + e.detail;
                lostHost();
                if (testing()) {
                    if (lifecycleTest == "championship-locked" && e.detail == ChampionshipJoinError) {
                        if (++testCupRejections == 2) {
                            testPassed = true;
                            puts("PASS online: championship rejects joining during race and between rounds with explicit reason");
                        }
                    } else if (lifecycleTest == "version-mismatch" &&
                               e.detail == "Game version mismatch. Host: " FV_BUILD_VERSION "; client: 0.0.0-test. Use the same game version.") {
                        testPassed = true;
                        puts("PASS online: client received both versions and the mismatch rejection reason");
                    } else if (lifecycleTest == "debug-block" && e.detail == DebugJoinError) {
                        testPassed = true;
                        puts("PASS online: debug client received the normal-server rejection reason");
                    } else if (lifecycleTest == "capacity" && !welcomed &&
                               e.detail.find("Room is full") != std::string::npos) {
                        testPassed = true;
                        printf("PASS online: full room rejected an extra player\n");
                    } else if (lifecycleTest != "host-close")
                        testFailure = notice;
                }
            }
        } catch (const std::exception& ex) {
            fprintf(stderr, "ONLINE protocol error: %s\n", ex.what());
            net.close(e.connection, ex.what());
            if (hosting) {
                if (testing() && lifecycleTest == "championship-locked" && std::string(ex.what()) == ChampionshipJoinError)
                    ++testCupRejections;
                // A rejected peer receives the reason through the disconnect.
                // Its connection error is not the host's lobby status.
                if (testing() && lifecycleTest == "version-mismatch" &&
                    std::string(ex.what()).find("Game version mismatch.") == 0)
                    testVersionRejected = true;
                if (testing() && lifecycleTest == "debug-block" && std::string(ex.what()) == DebugJoinError)
                    testDebugRejected = true;
                removePeer(e.connection);
            } else {
                notice = ex.what();
                lostHost();
            }
        }
    }
    if (!testFailure.empty())
        throw std::runtime_error(testFailure);
    for (auto it = pending.begin(); it != pending.end();)
        if (now() - it->second > 10000) {
            net.close(it->first, "Handshake timeout");
            it = pending.erase(it);
        } else
            ++it;
    if (hosting && inRace && !running && now() - phaseStart > 90000) {
        notice = "Loading timed out.";
        returnLobby();
    }
    if (lifecycleTest == "capacity") {
        if (hosting && now() - testStarted > 12000) {
            if (roster.size() != 1 || !peers.empty())
                throw std::runtime_error("Room capacity was exceeded");
            testPassed = true;
            printf("PASS online: player limit enforced\n");
        }
        return;
    }
    if (lifecycleTest == "version-mismatch") {
        if (hosting && testVersionRejected && pending.empty() && now() - testStarted > 10000) {
            if (roster.size() != 1 || !peers.empty())
                throw std::runtime_error("Different game version entered the lobby");
            testPassed = true;
            puts("PASS online: host rejected a different game version before admission");
        }
        return;
    }
    if (lifecycleTest == "debug-block") {
        if (hosting && testDebugRejected && pending.empty()) {
            if (roster.size() != 1 || !peers.empty())
                throw std::runtime_error("Debug client entered a normal room");
            if (notice.find(DebugJoinError) != std::string::npos)
                throw std::runtime_error("Client rejection leaked into the host waiting room");
            if (now() - testStarted > 10000) {
                testPassed = true;
                puts("PASS online: normal host rejected debug client before lobby admission");
            }
        }
        return;
    }
    if (!testRole.empty()) {
        if (lifecycleTest == "championship-locked") {
            if (hosting && !testRound && !inRace) start();
            if (hosting && testCupRejections == 2 && inRace && cupRound == 1 &&
                now() - testStarted > 15000) {
                testPassed = true;
                puts("PASS online: championship admission stays locked across direct round transitions");
            }
            return;
        }
        if (now() - testStarted > 120000)
            throw std::runtime_error("Online integration timed out: " + notice);
        if ((lifecycleTest == "stunt" || lifecycleTest == "championship") && testRound && !inRace) {
            if (lifecycleTest == "championship" && !cupComplete)
                throw std::runtime_error("Championship returned to lobby before the full cup finished");
            if (lifecycleTest == "stunt" || cupComplete) {
                if (now() - testRaceStart > (hosting ? 12000u : 11000u)) {
                    if (lifecycleTest == "championship" &&
                        (championshipPoints(0) != 10u * CupData[onlineCup].NRaces ||
                         championshipPoints(1) != 6u * CupData[onlineCup].NRaces))
                        throw std::runtime_error("Championship totals lost between rounds");
                    testPassed = true;
                    printf("PASS online: %s results and lobby progression\n", lifecycleTest.c_str());
                }
                return;
            }
        } else if (!lifecycleTest.empty() && testRound && !inRace) {
            if (lifecycleTest == "battle-return" || lifecycleTest == "battle-wait") {
                if (GameSettings.GameType == GAMETYPE_FRONTEND && !awaitingRaceEnd &&
                    now() - testRaceStart > 12000) {
                    if (FoxObj)
                        throw std::runtime_error("Lobby retained a freed Battle Tag star");
                    if (!connected() || !roomBots() || members().size() != 16)
                        throw std::runtime_error("Battle return lost the room or bots");
                    testPassed = true;
                    printf("PASS online: Battle Tag returned safely to lobby with 16 players and cleared "
                           "star reference\n");
                }
                return;
            }
            if (hosting && now() - testRaceStart > 12000) {
                testPassed = true;
                printf("PASS online: lifecycle host continued after departure and returned safely\n");
            }
            if (!hosting && testWithdrew && !awaitingRaceEnd) {
                testPassed = true;
                printf("PASS online: waiting client stayed connected until race ended\n");
            }
            return;
        }
        if (!inRace && (roomHumanCount() == 2 || lifecycleTest == "solo")) {
            if (hosting) {
                // Returning from a race clears every human's Ready flag. The
                // automated host must ready itself again before the next round.
                if (!roster.empty() && !roster.front().ready)
                    ready(true);
                bool all = true;
                for (auto& m : roster)
                    all = all && m.ready;
                if (all)
                    start();
            } else {
                static uint64_t lastReady = 0;
                if (now() - lastReady > 1000) {
                    for (auto& m : roster)
                        if (m.id == me && !m.ready)
                            ready(true);
                    lastReady = now();
                }
            }
        }
    }
}
bool requestPickup(unsigned type, unsigned count) {
    if (type >= PICKUP_NTYPES || count < 1 || count > 99 || !inRace || !loaded || !running || raceEnding ||
        withdrawn.count(me) || !PLR_LocalPlayer || PLR_LocalPlayer->RaceFinishTime)
        return false;
    if (hosting)
        GivePickupToPlayer(PLR_LocalPlayer, type, count);
    else {
        auto w = packet(PickupRequest);
        w.u32(epoch);
        w.u32(type);
        w.u32(count);
        send(server, w);
    }
    return true;
}
bool debugBotPickup(int slot, unsigned type, unsigned count) {
    if (!hosting || !debugMode || !running || !loaded || raceEnding || !FrDebugIsBot(slot) ||
        type >= PICKUP_NTYPES || count < 1 || count > 99)
        return false;
    GivePickupToPlayer(&Players[slot], type, count);
    return true;
}
void debugBots(bool add, int value) {
    if (!hosting || !debugMode || !running || !loaded || raceEnding) {
        puts("[WARNING] Bot changes require a running debug host.");
        return;
    }
    if (add) {
        if (value < 1 || value > 16)
            return;
        for (int n = 0; n < value; ++n) {
            int slot = -1;
            for (unsigned i = 0; i < roster.size(); ++i)
                if (roster[i].bot && FrDebugBotRemoved(i)) {
                    slot = int(i);
                    break;
                }
            if (slot < 0) {
                if (roster.size() >= maxPlayers) {
                    puts("Room vehicle limit reached.");
                    break;
                }
                slot = int(roster.size());
            }
            auto* p = FrDebugAddBot(PLR_LocalPlayer->car.CarType, slot);
            if (!p) {
                puts("No free vehicle slots.");
                break;
            }
            Member m;
            m.id = 0x50000000u + unsigned(slot);
            m.bot = m.ready = m.loaded = true;
            m.car = carName(p->car.CarType);
            m.name = p->PlayerName;
            if (size_t(slot) == roster.size())
                roster.push_back(m);
            else
                roster[slot] = m;
            p->PlayerID = m.id;
            withdrawn.erase(m.id);
            controls.erase(m.id);
            remoteMotion.erase(p->ownedObject->ReplayStoreInfo.ID);
            auto w = packet(BotChange);
            w.u32(epoch);
            w.u32(++botRevision);
            w.u8(0);
            w.u32(slot);
            writeMember(w, m);
            w.u32(p->ownedObject->ReplayStoreInfo.ID);
            putBody(w, p->ownedObject->body);
            broadcast(w);
            printf("Added online bot %d\n", slot);
        }
    } else {
        for (unsigned i = 0; i < roster.size(); ++i)
            if ((value < 0 || i == unsigned(value)) && FrDebugIsBot(int(i))) {
                FrDebugRemoveBot(int(i));
                controls.erase(roster[i].id);
                remoteMotion.erase(Players[i].ownedObject->ReplayStoreInfo.ID);
                auto w = packet(BotChange);
                w.u32(epoch);
                w.u32(++botRevision);
                w.u8(1);
                w.u32(i);
                broadcast(w);
            }
    }
    FrPrepareBattleBots();
}
void prepareRace() {
    FoxObj = nullptr;
    InitStartData();
    StartData.Seed = raceSeed;
    GameSettings.PlayMode = playMode;
    StartData.Mirrored = mirrored;
    StartData.Reversed = reversed;
    GameSettings.GameType = StartData.GameType =
        battleRoom() ? GAMETYPE_NETWORK_BATTLETAG : stuntRoom() ? GAMETYPE_TRAINING : GAMETYPE_NETWORK_RACE;
    GameSettings.Level = GetLevelNum(const_cast<char*>(track.c_str()));
    GameSettings.NumberOfLaps = StartData.Laps = laps;
    GameSettings.AllowPickups = StartData.AllowPickups = pickups;
    GameSettings.Mirrored = mirrored;
    GameSettings.Reversed = reversed;
    GameSettings.RandomCars = GameSettings.RandomTrack = FALSE;
    strncpy(StartData.LevelDir, track.c_str(), MAX_PATH - 1);
    for (unsigned i = 0; i < roster.size(); ++i) {
        auto& m = roster[i];
        AddPlayerToStartData(m.bot ? PLAYER_CPU : PLAYER_LOCAL, i, carIndex(m.car), 0, 0,
                             m.bot ? CTRL_TYPE_CPU_AI : CTRL_TYPE_LOCAL, m.id,
                             const_cast<char*>(m.name.c_str()));
        StartData.PlayerData[i].SkinNum = m.skin;
        if (m.id == me)
            StartData.LocalPlayerNum = i;
    }
    StartData.LocalNum = 1;
    if (testing() && championshipRoom() && onlineCup == CUSTOM_CUP) FrCustomCheckRace(cupRound);
}
void setupPropTest() {
    if (!testing() || !std::getenv("FREEVOLT_TEST_PROPS"))
        return;
    testPropPlaced = false;
    testPropLocalResponses = 0;
    auto& car = Players[1].ownedObject->body;
    FrVector3 offset{};
    offset.v[Z] = 130;
    MatMulVec(&car.Centre.WMatrix, &offset, &testPropOrigin);
    VecPlusEqVec(&testPropOrigin, &car.Centre.Pos);
    FrMatrix3 mat;
    SetMat(&mat, 1, 0, 0, 0, 1, 0, 0, 0, 1);
    FrObjectInitArg flags[4]{};
    auto* prop = CreateObject(&testPropOrigin, &mat, OBJECT_TYPE_CONE, flags);
    if (!prop)
        throw std::runtime_error("Collision fixture could not create cone");
    prop->ReplayStoreInfo.ID = testPropId;
}
void raceLoaded() {
    if (!enabled)
        return;
    resetBattleNotice();
    FrPrepareBattleBots();
    testBotOrigins.clear();
    if (testing())
        for (unsigned i = 0; i < roster.size(); ++i)
            testBotOrigins.push_back(Players[i].ownedObject->body.Centre.Pos);
    if (battleRoom())
        for (unsigned i = 0; i < roster.size(); ++i)
            Players[i].BombTagTimer = battleSeconds * 1000;
    fprintf(stderr, "ONLINE loaded\n");
    if (testing()) {
        ++testRound;
        testWeapon = 0;
        observedEffects.clear();
        testBombTransferred = false;
        testRaceStart = now();
        testOrigin = Players[roster.size() > 1 ? 1 : 0].ownedObject->body.Centre.Pos;
        testMoved = false;
    }
    loaded = true;
    for (unsigned i = 0; i < roster.size(); ++i)
        if (withdrawn.count(roster[i].id)) {
            Players[i].car.RenderFlag = CAR_RENDER_GHOST;
            Players[i].ownedObject->body.CollSkin.AllowObjColls = FALSE;
        }
    resetSmoothing();
    setupPropTest();
    running = false;
    AllPlayersReady = FALSE;
    for (unsigned i = 0; i < roster.size(); ++i)
        if (roster[i].id != me && !(hosting && roster[i].bot)) {
            Players[i].controlHandler = readRemote;
            Players[i].ownedObject->aihandler = reinterpret_cast<AI_HANDLER>(AI_RemoteAiHandler);
        } else if (roster[i].id == me && (!hosting || (testing() && std::getenv("FREEVOLT_TEST_PROPS"))))
            Players[i].controlHandler = readLocal;
    for (auto& m : roster)
        if (m.id == me || (hosting && m.bot))
            m.loaded = true;
    if (hosting)
        tryGo();
    else {
        auto w = packet(Loaded);
        w.u32(epoch);
        w.str(trackHash(track));
        send(server, w);
    }
    notice = "Waiting for players to load";
}
void readRemote(FrPlayer* p) {
    if (withdrawn.count(roster[p->Slot].id)) {
        p->controls.dx = p->controls.dy = p->controls.digital = 0;
        return;
    }
    auto& c = controls[roster[p->Slot].id];
    if (now() - c.stamp > 500) {
        p->controls.dx = p->controls.dy = 0;
        p->controls.digital = 0;
        return;
    }
    p->controls.dx = c.x;
    p->controls.dy = c.y;
    p->controls.digital = (c.buttons | c.pending) & ~CTRL_REPOSITION;
    if (!hosting)
        p->controls.digital = 0;
    p->controls.lastdigital &= ~c.pending;
    c.pending = 0;
    c.applied = c.seq;
}
void raceFrame() {
    if (!enabled || !loaded)
        return;
    if (!hosting) {
        auto saved = PLR_LocalPlayer->controls;
        PLR_LocalPlayer->controls = {};
        if (!GameSettings.Paws)
            FrReadRaceControl(PLR_LocalPlayer);
        auto c = PLR_LocalPlayer->controls;
        PLR_LocalPlayer->controls = saved;
        if (testing() && now() - testRaceStart > 8000 && now() - testRaceStart < 13000)
            c.dx = int(std::sin(float(now() - testRaceStart - 8000) * .002f) * CTRL_RANGE_MAX * .35f);
        if (testing() && !testActionSent && now() - testRaceStart > 7000) {
            c.digital |= CTRL_FIRE;
            testActionSent = true;
        }
        for (int i = 0; i < 3; ++i)
            if ((c.digital & actionBits[i]) && !(previousButtons & actionBits[i]))
                ++actionCounts[i];
        previousButtons = c.digital;
        const bool drop = testing() && !testActionDropped && (c.digital & CTRL_FIRE);
        if (drop) {
            testActionDropped = true;
            sent = now();
        }
        if (!drop && now() - sent >= 16) {
            auto w = packet(Input);
            w.u32(epoch);
            w.u32(++sequence);
            w.u32(c.dx);
            w.u32(c.dy);
            w.u32(c.digital);
            for (auto count : actionCounts)
                w.u32(count);
            send(server, w, false);
            sent = now();
        }
        localFrameControls = c;
        localFrameControls.digital &= ~CTRL_FIRE;
    }
}
void afterRaceFrame() {
    if (hosting && running && loaded && stuntRoom() && !CountdownTime && !stuntSeconds())
        for (unsigned i = 0; i < roster.size(); ++i)
            if (!Players[i].RaceFinishTime && !withdrawn.count(roster[i].id))
                SetPlayerFinished(&Players[i], (std::max)(1UL, TotalRaceTime));
    if (hosting && running && loaded && championshipRoom() && !cupComplete && !roundScored) {
        bool done = true;
        for (unsigned i = 0; i < roster.size(); ++i)
            if (!withdrawn.count(roster[i].id) && !Players[i].RaceFinishTime) done = false;
        if (done) {
            const unsigned awards[] = {10, 6, 4, 3, 2, 1};
            for (unsigned i = 0; i < roster.size(); ++i)
                if (!withdrawn.count(roster[i].id) && Players[i].RaceFinishTime && Players[i].RaceFinishPos < 6)
                    cupPoints[roster[i].id] += awards[Players[i].RaceFinishPos];
            roundScored = true;
            roundFinishedAt = now();
        }
    }
    bool replayMenusReady = true;
    for (const auto& member : roster)
        if (!member.bot && !withdrawn.count(member.id) && !replayReady.count(member.id)) replayMenusReady = false;
    if (hosting && running && loaded && championshipRoom() && !cupComplete && roundScored && now() - roundFinishedAt >= 5000 && ((testing() && !std::getenv("FREEVOLT_TEST_REPLAY")) || replayMenusReady)) {
        const unsigned nextRound = cupRound + 1;
        const bool finalRound = nextRound == unsigned(CupData[onlineCup].NRaces);
        if (!finalRound) {
            cupRound = nextRound; applyCupTrack();
            if (onlineCup == CUSTOM_CUP) for (auto& m : roster) if (m.bot) {
                m.car = carName(FrCustomPickBot(cupRound, m.id - 0x40000000u, carIndex(roster.front().car))); m.skin = 0;
            }
        }
        auto w = packet(CupAdvance);
        w.u32(nextRound);
        w.u32(++epoch);
        raceSeed = unsigned(now()) ^ (epoch * 0x9e3779b9u);
        w.u32(raceSeed);
        w.str(finalRound ? std::string() : trackHash(track));
        for (const auto& m : roster) { w.u32(cupPoints[m.id]); w.str(m.car); }
        broadcast(w);
        if (finalRound) {
            cupComplete = true;
            roundScored = false;
            returnWaitingRoom();
        } else launch(true);
        return;
    }
    if (!hosting && running && loaded && now() - motionSent >= 16) {
        sendCarMotion();
        motionSent = now();
    }
    if (hosting && running && loaded && now() - sent >= 33) {
        snapshot();
        sent = now();
    }
    if (testing() && loaded && running) {
        const auto elapsed = now() - testRaceStart;
        static bool replayChecked = false;
        if (!replayChecked && elapsed > 4000 && std::getenv("FREEVOLT_TEST_REPLAY")) {
            FrReplayTestAction("ARCHIVE_SAVE");
            FrReplayTestAction("ARCHIVE_VERIFY_SAVED");
            replayChecked = true;
        }
        if (lifecycleTest == "championship-locked") {
            if (hosting && elapsed > 5000 && !PLR_LocalPlayer->RaceFinishTime)
                SetPlayerFinished(PLR_LocalPlayer, 60000);
            return;
        }
        if (lifecycleTest == "stunt" || lifecycleTest == "championship") {
            if (lifecycleTest == "championship" && std::getenv("FREEVOLT_TEST_REPLAY") &&
                elapsed > 7500 && !replayReady.count(me) && openFinishedReplayMenu()) {
                FrReplayTestAction("ARCHIVE_SAVE");
                FrReplayTestAction("ARCHIVE_VERIFY_SAVED");
                FrReplayTestAction("ARCHIVE_CONTINUE");
            }
            if (hosting && elapsed > 5500 && !testBombTransferred) {
                if (lifecycleTest == "stunt") {
                    if (!stuntActive() || TotalStarNum < 2 || roomBots())
                        throw std::runtime_error("Invalid online Stunt Arena setup");
                    CountdownTime = 0;
                    collectedStars.assign(roster.size(), {});
                    collectStuntStar(&Players[0], 0);
                    collectStuntStar(&Players[0], 0);
                    collectStuntStar(&Players[1], 0);
                    collectStuntStar(&Players[1], 1);
                    if (stuntScore(&Players[0]) != 1 || stuntScore(&Players[1]) != 2)
                        throw std::runtime_error("Stunt stars are not independent or deduplicated");
                } else {
                    if (!championshipRoom() || cupRound != testRound - 1 ||
                        roomTrack() != CupData[onlineCup].Level[cupRound].Num ||
                        laps != unsigned(CupData[onlineCup].Level[cupRound].Laps))
                        throw std::runtime_error("Championship loaded wrong round");
                    SetPlayerFinished(&Players[0], 60000);
                    SetPlayerFinished(&Players[1], 61000);
                    if (onlineCup == CUSTOM_CUP) {
                        FrCustomCheckRace(cupRound);
                        for (int i = 2; i < NumPlayers; ++i) SetPlayerFinished(&Players[i], 62000+i*1000);
                    }
                }
                testBombTransferred = true;
            }
            if (lifecycleTest == "stunt" && hosting && elapsed > 7000) {
                // Exercise the actual host timeout path on the following frame.
                TotalRaceStartTime = TimerCurrent - MS2TIME(battleSeconds * 1000);
            }
            if (elapsed > 8500 && lifecycleTest == "stunt") {
                if (stuntScore(&Players[0]) != 1 || stuntScore(&Players[1]) != 2 ||
                    !Players[0].RaceFinishTime || !Players[1].RaceFinishTime ||
                    stuntRank(&Players[1]) != 1 || !stuntHasStar(&Players[1], 0))
                    throw std::runtime_error("Stunt scores, timeout or ranking did not replicate");
            }
            if (hosting && elapsed > 9500) returnWaitingRoom();
            return;
        }
        if (lifecycleTest == "debug-tools") {
            static int stage = 0;
            if (hosting) {
                if (stage == 0 && elapsed > 1000) {
                    FrDebugCommand("/addbot 2", true);
                    stage = 1;
                }
                if (stage == 1 && elapsed > 2500) {
                    FrDebugCommand("/botpickup 2 fireworks 99", true);
                    stage = 2;
                }
                if (stage == 2 && elapsed > 5000) {
                    FrDebugCommand("/removebot all", true);
                    stage = 3;
                }
                if (stage == 3 && elapsed > 7500) {
                    FrDebugCommand("/addbot 1", true);
                    FrDebugCommand("/botpickup 2 shockwave 17", true);
                    stage = 4;
                }
            }
            if (elapsed > 3500 && elapsed < 4500 &&
                (NumPlayers != 4 || Players[2].PickupNum != 99 ||
                 Players[2].PickupType != PICKUP_TYPE_FIREWORKPACK))
                throw std::runtime_error("Live bot addition/pickup did not replicate");
            if (elapsed > 6000 && elapsed < 7000 &&
                (NumPlayers != 2 || !FrDebugBotRemoved(2) || !FrDebugBotRemoved(3)))
                throw std::runtime_error("Live bot removal did not replicate");
            if (elapsed > 8500 && (NumPlayers != 3 || !FrDebugIsBot(2) || !FrDebugBotRemoved(3)))
                throw std::runtime_error("Live bot slot reuse did not replicate");
            if (elapsed > (hosting ? 11000 : 10000)) {
                testPassed = true;
                puts("PASS online: host live bot addition, pickup grant, removal and slot reuse replicated");
            }
            return;
        }
        if (lifecycleTest == "pickups") {
            static bool requested = false;
            if (elapsed > 1000 && !requested) {
                requested = true;
                FrDebugCommand(hosting ? "/pickup shockwave 17" : "/pickup fireworks 99", true);
                if (requestPickup(PICKUP_NTYPES, 1) || requestPickup(PICKUP_TYPE_OILSLICK, 100) ||
                    requestPickup(PICKUP_TYPE_OILSLICK, 0))
                    throw std::runtime_error("Invalid online pickup request accepted");
            }
            if (elapsed > 3500) {
                if (Players[0].PickupType != PICKUP_TYPE_SHOCKWAVE || Players[0].PickupNum != 17 ||
                    Players[1].PickupType != PICKUP_TYPE_FIREWORKPACK || Players[1].PickupNum != 99)
                    throw std::runtime_error(
                        "Host/client console pickup grant did not replicate to its owner");
            }
            if (elapsed > (hosting ? 6000 : 5000)) {
                testPassed = true;
                puts("PASS online: host and client console pickup grants, limits and snapshot replication");
            }
            return;
        }
        if (lifecycleTest == "battle-return" || lifecycleTest == "battle-wait") {
            if (hosting && elapsed > 1500 && !testBombTransferred) {
                TransferFox(FoxObj, FoxObj ? FoxObj->player : nullptr, &Players[1]);
                testBombTransferred = true;
            }
            if (lifecycleTest == "battle-wait" && !hosting && elapsed > 4000 && !testWithdrew) {
                testWithdrew = true;
                returnWaitingRoom();
            }
            if (hosting && elapsed > 7500) {
                if (!testBombTransferred || !FoxObj)
                    throw std::runtime_error("Battle return fixture needs a live star");
                returnWaitingRoom();
            }
            return;
        }
        if (lifecycleTest == "bots" || lifecycleTest == "bots-battle") {
            if (hosting && lifecycleTest == "bots-battle" && std::getenv("FREEVOLT_TEST_STAR_START")) {
                if (FoxObj && FoxObj->player && FoxObj->player->type == PLAYER_CPU)
                    testBombTransferred = true;
            }
            if (hosting && lifecycleTest == "bots-battle" && !std::getenv("FREEVOLT_TEST_STAR_START") &&
                elapsed > 1500 && !testBombTransferred) {
                for (unsigned i = 0; i < roster.size(); ++i)
                    if (!roster[i].bot && roster[i].id == me) {
                        FrPlaceBattleBotTest(&Players[i]);
                        TransferFox(FoxObj, FoxObj ? FoxObj->player : nullptr, &Players[i]);
                        if (std::getenv("FREEVOLT_TEST_FINISHED_CARRIER"))
                            Players[i].BombTagTimer = 1;
                        testBombTransferred = true;
                        break;
                    }
            }
            if (!botsEnabled || roster.size() != roomLimit() || roomHumanCount() > 2 ||
                ratingLimit != CAR_RATING_ROOKIE)
                throw std::runtime_error("Bot room did not replicate");
            unsigned bots = 0;
            bool moved = false;
            for (unsigned i = 0; i < roster.size(); ++i)
                if (roster[i].bot) {
                    ++bots;
                    if (!memberCarAllowed(roster[i]) || roster[i].name.rfind("[BOT] ", 0) != 0 ||
                        Players[i].type != PLAYER_CPU)
                        throw std::runtime_error("Invalid bot identity or car");
                    if (hosting && Players[i].controlHandler == readRemote)
                        throw std::runtime_error("Host bot has remote controls instead of AI");
                    FrVector3 delta;
                    VecMinusVec(&Players[i].ownedObject->body.Centre.Pos, &testBotOrigins[i], &delta);
                    moved |= VecLen(&delta) > 100;
                }
            if (bots != roomLimit() - 2)
                throw std::runtime_error("Human did not replace a bot");
            if (elapsed >
                (lifecycleTest == "bots-battle" ? (hosting ? 42000 : 39000) : (hosting ? 11000 : 8000))) {
                if (hosting && lifecycleTest == "bots-battle") {
                    auto ai = FrGetBattleBotStats();
                    fprintf(stderr,
                            "Battle AI result: %u nodes %u edges %u plans %u chase %u flee %u transfers %u "
                            "recoveries\n",
                            ai.nodes, ai.edges, ai.plans, ai.chase, ai.flee, ai.transfers, ai.recoveries);
                    fprintf(stderr, "Battle AI travel: chase %.0f, flee %.0f; steals from humans %u\n",
                            ai.chaseTravel, ai.fleeTravel, ai.humanSteals);
                    fprintf(
                        stderr,
                        "Battle movement seconds: driving %.1f, braking %.1f, slow %.1f, reversing %.1f\n",
                        ai.driveSeconds, ai.brakeSeconds, ai.slowSeconds, ai.reverseSeconds);
                    if (roomLimit() == 16 && !ai.escapeLoops)
                        throw std::runtime_error("Carriers never chose a broad escape circuit");
                    fprintf(stderr, "Battle broad escape loops: %u\n", ai.escapeLoops);
                    fprintf(stderr, "Battle retained routes: %u\n", ai.retainedRoutes);
                    if (!ai.retainedRoutes)
                        throw std::runtime_error("Battle bots never retained a route");
                    if (ai.maxFramePlans > 1)
                        throw std::runtime_error("Battle bots ran simultaneous full route searches");
                    fprintf(stderr, "Battle deferred plans: %u\n", ai.deferredPlans);
                    fprintf(stderr, "Battle planning peak: %.2f ms/plan, %.2f ms/frame, %u plans/frame\n",
                            ai.maxPlanMs, ai.maxFramePlanMs, ai.maxFramePlans);
                    fprintf(stderr, "Battle escape route average length: %.0f (%u routes)\n",
                            ai.fleeRoutes ? ai.fleeRouteLength / ai.fleeRoutes : 0, ai.fleeRoutes);
                    fprintf(stderr, "Battle drift %.1f seconds, orbit recoveries %u\n", ai.driftSeconds,
                            ai.orbitRecoveries);
                    fprintf(stderr,
                            "Battle corner assist %.1f, wall braking %.1f, chase boost %.1f seconds\n",
                            ai.cornerAssistSeconds, ai.wallBrakeSeconds, ai.chaseBoostSeconds);
                    fprintf(stderr, "Battle route assistance: %.1f seconds\n", ai.assistSeconds);
                    if (ai.assistSeconds <= 0)
                        throw std::runtime_error("Battle route assistance never activated");
                    fprintf(stderr, "Battle pickups: %u routes, %u collected, %u weapon uses\n",
                            ai.pickupPlans, ai.pickups, ai.weaponUses);
                    if (std::getenv("FREEVOLT_TEST_FINISHED_CARRIER")) {
                        if (!ai.finishedCarrierSteals)
                            throw std::runtime_error(
                                "Bots abandoned the star carrier after their countdown expired");
                        printf("PASS online: bots stole the star from a finished human carrier\n");
                    }
                    if (roomLimit() == 16 && (!ai.pickupPlans || !ai.pickups || !ai.weaponUses))
                        throw std::runtime_error("Battle bots did not seek, collect and consume pickups");
                    if (std::getenv("FREEVOLT_TEST_STAR_START")) {
                        if (!testBombTransferred)
                            throw std::runtime_error(
                                "Bots did not collect the active star naturally at match start");
                        printf(
                            "PASS online: bot collected the active starting star without forced transfer\n");
                    }
                    if (!ai.nodes || !ai.edges || !ai.chase || !ai.flee || ai.transfers < 1 ||
                        (!std::getenv("FREEVOLT_TEST_STAR_START") && ai.humanSteals < 1) ||
                        ai.chaseTravel < 500 || ai.fleeTravel < 500)
                        throw std::runtime_error(
                            "Battle bots did not pursue the human star carrier, steal the star and evade");
                }
                if (!moved || (!hosting && receivedSnapshots < 20))
                    throw std::runtime_error("Bots did not drive or replicate");
                testPassed = true;
                printf("PASS online: bot filling, human replacement, rating, AI driving and replication\n");
            }
            return;
        }
        if (lifecycleTest == "rules") {
            if (maxPlayers != MaxPlayers || laps != 5 || battleSeconds != 30 ||
                ratingLimit != CAR_RATING_ROOKIE || GameSettings.NumberOfLaps != 5 ||
                GameSettings.GameType != GAMETYPE_NETWORK_BATTLETAG)
                throw std::runtime_error("Room rules did not replicate into the race");
            for (unsigned i = 0; i < roster.size(); ++i)
                if (!memberCarAllowed(roster[i]) || Players[i].BombTagTimer > 30000)
                    throw std::runtime_error("Rating or battle timer not enforced");
            if (elapsed > (hosting ? 6000 : 4000)) {
                testPassed = true;
                printf("PASS online: player limit, laps, rating and 30-second battle timer replicated\n");
            }
            return;
        }
        if (lifecycleTest == "battle") {
            if (GameSettings.GameType != GAMETYPE_NETWORK_BATTLETAG)
                throw std::runtime_error("Battle mode not applied to loaded race");
            // Keep the visual fixture unclaimed long enough to capture both HUD states.
            if (hosting && std::getenv("FREEVOLT_TEST_BATTLE_NOTICES") && elapsed < 6000 && FoxObj) {
                FoxObj->player->car.IsFox = FALSE;
                OBJ_FreeObject(FoxObj);
                FoxObj = nullptr;
            }
            if (hosting && elapsed > (std::getenv("FREEVOLT_TEST_BATTLE_NOTICES") ? 6000 : 3000) &&
                !testBombTransferred) {
                TransferFox(FoxObj, FoxObj ? FoxObj->player : nullptr, &Players[1]);
                if (Players[1].car.FoxReturnTimer != TO_TIME(Real(3.0f)))
                    throw std::runtime_error("New star holder did not receive three-second protection");
                FrVector3 saved = Players[0].car.Body->Centre.Pos;
                FrMatrix3 facing = Players[0].car.Body->Centre.WMatrix;
                FrVector3 close = Players[1].car.Body->Centre.Pos;
                close.v[X] += 100;
                SetCarPos(&Players[0].car, &close, &facing);
                Players[0].car.FoxReturnTimer = 0;
                AI_FoxHandler(FoxObj);
                if (FoxObj->player != &Players[1])
                    throw std::runtime_error("Star stolen during initial protection");
                Players[1].car.FoxReturnTimer = .001f;
                AI_FoxHandler(FoxObj);
                if (FoxObj->player != &Players[1])
                    throw std::runtime_error("Star protection ended early");
                Players[1].car.FoxReturnTimer = 0;
                AI_FoxHandler(FoxObj);
                if (FoxObj->player != &Players[0] || Players[0].car.FoxReturnTimer != TO_TIME(Real(3.0f)))
                    throw std::runtime_error("Star did not transfer and renew protection after expiry");
                SetCarPos(&Players[0].car, &saved, &facing);
                testBombTransferred = true;
                BattleNotice noticeTest;
                noticeTest.update(-1, "", 100);
                if (!noticeTest.visible(10000) || !noticeTest.unclaimed())
                    throw std::runtime_error("Unclaimed star notice did not persist");
                noticeTest.update(1, "First player", 10000);
                noticeTest.update(1, "First player", 12000);
                if (!noticeTest.visible(12999) || noticeTest.visible(13000))
                    throw std::runtime_error("Star notice duration is not three seconds");
                noticeTest.update(0, "Second player", 13000);
                if (!noticeTest.visible(15999) || noticeTest.visible(16000) ||
                    noticeTest.name() != "Second player")
                    throw std::runtime_error("Star notice did not renew on ownership change");
                noticeTest.reset();
                noticeTest.update(-1, "", 20000);
                if (!noticeTest.visible(30000))
                    throw std::runtime_error("Star notice did not reset for next round");
                printf("PASS online: three-second star protection and HUD notification duration, renewal and "
                       "reset\n");
            }
            if (!hosting && elapsed > 8000) {
                bool timer = false;
                for (unsigned i = 0; i < roster.size(); ++i)
                    timer |= Players[i].BombTagTimer < BOMBTAG_MAX_TIME;
                if (!FoxObj || !FoxObj->player->car.IsFox || !timer || receivedSnapshots < 20)
                    throw std::runtime_error("Battle tag owner/timer did not replicate");
                testPassed = true;
                printf("PASS online: Battle Tag mode, owner and countdown replicated\n");
            }
            if (hosting && elapsed > 11000) {
                if (!testBombTransferred)
                    throw std::runtime_error("Battle tag fixture failed");
                testPassed = true;
                printf("PASS online: Battle Tag host simulation continued\n");
            }
            return;
        }
        if (lifecycleTest == "host-close" || lifecycleTest == "client-close") {
            if (elapsed > 6000 && hosting == (lifecycleTest == "host-close")) {
                testPassed = true;
                printf("PASS online: closing only this game process\n");
            }
            if (lifecycleTest == "client-close" && hosting && elapsed > 10000) {
                if (!running || GameLoopQuit || !peers.empty() || disconnected.size() != 1)
                    throw std::runtime_error("Client process closure interrupted host race");
                testPassed = true;
                printf("PASS online: host race continued after client process closed\n");
            }
            return;
        }
        if (!lifecycleTest.empty()) {
            if (!hosting && elapsed > 6000 && !testWithdrew) {
                testWithdrew = true;
                if (lifecycleTest == "disconnect") {
                    leave();
                    testPassed = true;
                    printf("PASS online: client disconnected during race\n");
                } else
                    returnWaitingRoom();
            }
            if (hosting && elapsed > 9500) {
                if (!inRace || !running || GameLoopQuit)
                    throw std::runtime_error("Departure interrupted the host race");
                if (lifecycleTest != "solo" && (roster.size() != 2 || !withdrawn.count(roster[1].id) ||
                                                Players[1].ownedObject->body.CollSkin.AllowObjColls))
                    throw std::runtime_error("Departed car slot or collision state is invalid");
                if (lifecycleTest == "disconnect" && (!peers.empty() || disconnected.size() != 1))
                    throw std::runtime_error("Disconnected peer remained live");
                if (lifecycleTest == "wait" && peers.size() != 1)
                    throw std::runtime_error("Waiting client lost connection");
                if (lifecycleTest == "solo" && (roster.size() != 1 || !AllPlayersReady || CountdownTime))
                    throw std::runtime_error("Solo online did not start");
                returnWaitingRoom();
            }
            return;
        }
        if (hosting && std::getenv("FREEVOLT_TEST_PROPS") && !testPropPlaced && elapsed > 4500) {
            auto* prop = OBJ_GetObjectWithReplayID(testPropId);
            auto& car = Players[1].ownedObject->body;
            FrVector3 direction = car.Centre.Vel;
            direction.v[Y] = 0;
            float speed = VecLen(&direction);
            if (prop && speed > 100) {
                auto b = bodyOf(prop);
                b.pos = car.Centre.Pos;
                VecPlusEqScalarVec(&b.pos, (500.f + speed * .5f) / speed, &direction);
                b.vel = {};
                b.ang = {};
                b.impulse = {};
                b.angImpulse = {};
                b.shift = {};
                restoreBody(prop, b);
                prop->movementHandler = reinterpret_cast<MOVE_HANDLER>(MOV_MoveBodyClever);
                prop->collisionHandler = reinterpret_cast<COLL_HANDLER>(COL_BodyCollHandler);
                prop->body.CollSkin.AllowWorldColls = TRUE;
                prop->body.Stacked = FALSE;
                prop->body.NoMoveTime = 0;
                testPropPlaced = true;
            }
        }
        if (hosting && std::getenv("FREEVOLT_TEST_PROPS") && !testCarPlaced && elapsed > 3500) {
            auto& remote = Players[1].ownedObject->body;
            FrVector3 direction = remote.Centre.Vel;
            direction.v[Y] = 0;
            const float speed = VecLen(&direction);
            if (speed > 100) {
                auto b = bodyOf(PLR_LocalPlayer->ownedObject);
                b.pos = remote.Centre.Pos;
                VecPlusEqScalarVec(&b.pos, (60.f + speed * .25f) / speed, &direction);
                b.q = remote.Centre.Quat;
                b.vel = {};
                b.ang = {};
                b.impulse = {};
                b.angImpulse = {};
                b.shift = {};
                restoreBody(PLR_LocalPlayer->ownedObject, b);
                PLR_LocalPlayer->ownedObject->body.CollSkin.AllowObjColls = TRUE;
                testCarPlaced = true;
            }
        }
        if (hosting && !testPauseChecked && elapsed > 4000 && !CountdownTime) {
            GameSettings.Paws = TRUE;
            CON_DoPlayerControl();
            bool remoteMoving = Players[1].controls.lastdy != 0;
            GameSettings.Paws = FALSE;
            if (!remoteMoving) {
                fprintf(stderr,
                        "ONLINE pause input y=%d age=%llu power=%f finish=%lu local=%u slot=%ld handler=%d\n",
                        controls[roster[1].id].y, now() - controls[roster[1].id].stamp,
                        Players[1].car.PowerTimer, Players[1].RaceFinishTime, me, Players[1].Slot,
                        int(Players[1].controlHandler == readRemote));
                throw std::runtime_error("Host pause stopped remote controls");
            }
            testPauseChecked = true;
        }
        if (hosting && !testRemoteFireArmed && elapsed > 5000) {
            GivePickupToPlayer(&Players[1], PICKUP_TYPE_FIREWORK);
            testRemoteFireArmed = true;
        }
        if (hosting && testRemoteFireArmed && !testRemoteFireSeen)
            for (auto* object = OBJ_ObjectHead; object; object = object->next)
                if (object->Type == OBJECT_TYPE_FIREWORK && object->player == &Players[1])
                    testRemoteFireSeen = true;
        if (hosting && testWeapon < PICKUP_NTYPES && elapsed > 6000 + testWeapon * 700) {
            GivePickupToPlayer(PLR_LocalPlayer, testWeapon++);
            PLR_LocalPlayer->controls.digital |= CTRL_FIRE;
        }
        if (hosting && !testBombTransferred) {
            for (auto* object = OBJ_ObjectHead; object; object = object->next)
                if (object->Type == OBJECT_TYPE_PUTTYBOMB && object->player == &Players[0]) {
                    Players[1].car.NoReturnTimer = 0;
                    SetCarsCollided(Players[0].ownedObject, Players[1].ownedObject);
                    PuttyBombMove(object);
                    if (object->player != &Players[1])
                        throw std::runtime_error("Host bomb transfer failed");
                    testBombTransferred = true;
                    break;
                }
        }
        if (hosting && elapsed > 15500 && !PLR_LocalPlayer->RaceFinishTime) {
            for (unsigned i = 0; i < roster.size(); ++i) {
                Players[i].car.Laps = laps;
                Players[i].car.LastLapTime = Players[i].car.BestLapTime = 60000 + i * 1000;
                SetPlayerFinished(&Players[i], 60000 + i * 1000);
            }
        }
        auto pos = Players[1].ownedObject->body.Centre.Pos;
        if ((std::abs)(pos.v[0] - testOrigin.v[0]) + (std::abs)(pos.v[2] - testOrigin.v[2]) > 100)
            testMoved = true;
        if (now() - testRaceStart > 18000) {
            if (hosting && !testRemoteFireSeen)
                throw std::runtime_error("Client fire edge did not survive a dropped input packet");
            if (!testMoved)
                throw std::runtime_error("Remote car did not move");
            if (!testBombTransferred)
                throw std::runtime_error("Bomb transfer did not replicate");
            if (std::getenv("FREEVOLT_TEST_PROPS")) {
                auto* prop = OBJ_GetObjectWithReplayID(testPropId);
                float distance = 0;
                if (prop)
                    for (int j = 0; j < 3; ++j)
                        distance += (std::abs)(prop->body.Centre.Pos.v[j] - testPropOrigin.v[j]);
                if (!prop || distance < 20)
                    throw std::runtime_error("Collision fixture cone did not move");
                if (!hosting && !testPropLocalResponses)
                    throw std::runtime_error("Client did not produce a local prop contact");
                if (!localCarContacts)
                    throw std::runtime_error("No local car-car collision response");
                if (!hosting && !reportedSmoothing)
                    printf(
                        "COLLISION: %u local impulse responses without a new snapshot, cone displaced %.2f\n",
                        testPropLocalResponses, distance);
            }
            if (hosting && (receivedMotions < 100 || !staleMotions))
                throw std::runtime_error("Owner motion stream or stale packet rejection missing");
            if (!hosting && lastSequence < 20)
                throw std::runtime_error("Missing authoritative snapshots");
            if (!hosting && (localPhysicsSteps < 100 || receivedSnapshots < 20))
                throw std::runtime_error("Local physics or snapshot processing did not run");
            if (!hosting && !reportedSmoothing) {
                printf("OWNER: %u offline physics steps, %u snapshots with zero owner pose/velocity "
                       "overwrites, %u local contact steps, %u car-car contacts\n",
                       localPhysicsSteps, receivedSnapshots, localContactSteps, localCarContacts);
                reportedSmoothing = true;
            }
            if (!hosting && observedEffects.size() < 3)
                throw std::runtime_error("Weapon replication was not observed");
            if (!hosting && (Players[0].RaceFinishTime != 60000 || Players[1].RaceFinishTime != 61000 ||
                             Players[1].car.LastLapTime != 61000 || Players[1].car.BestLapTime != 61000))
                throw std::runtime_error("Finish results did not replicate");
            if (testRound == 1 && hosting)
                returnLobby();
            if (testRound >= 2 && now() - testRaceStart > (hosting ? 22000 : 20000)) {
                testPassed = true;
                printf("PASS online: two players, synchronized start, remote driving, snapshots, lobby and "
                       "second race\n");
            }
        }
    }
}
void returnLobby() {
    if (!enabled)
        return;
    raceEnding = true;
    if (hosting) {
        auto w = packet(Back);
        broadcast(w);
    }
    running = false;
    GameLoopQuit = GAMELOOP_QUIT_FRONTEND;
}
void returnWaitingRoom() {
    if (!enabled)
        return;
    if (championshipInProgress()) return;
    returnToWaiting = true;
    if (hosting)
        returnLobby();
    else {
        auto w = packet(Withdraw);
        w.u32(epoch);
        send(server, w);
        awaitingRaceEnd = true;
        running = false;
        GameLoopQuit = GAMELOOP_QUIT_FRONTEND;
    }
}
void returnFrontend() {
    inRace = loaded = running = false;
    if (hosting) {
        auto w = packet(Back);
        broadcast(w);
        roster.erase(std::remove_if(roster.begin(), roster.end(),
                                    [](const Member& m) { return disconnected.count(m.id) != 0; }),
                     roster.end());
        disconnected.clear();
        withdrawn.clear();
    }
    controls.clear();
    for (auto& m : roster) {
        m.loaded = false;
        m.ready = m.bot || m.id == 0;
    }
    if (enabled) {
        if (hosting) {
            refreshBots(!championshipRoom());
            lobby();
        } else
            ready(false);
        if (returnToWaiting) {
            returnToWaiting = false;
            showWaitingRoom();
        } else
            showLobby();
    } else
        leave();
}
bool openFinishedReplayMenu() {
    if (!active() || !PLR_LocalPlayer || !PLR_LocalPlayer->RaceFinishTime) return false;
    if (!championshipInProgress()) { FrReplayOpenResults(); return true; }
    for (unsigned i = 0; i < roster.size(); ++i)
        if (!withdrawn.count(roster[i].id) && !Players[i].RaceFinishTime) return false;
    FrReplayOpenResults(+[] {
        replayReady.insert(me);
        if (!hosting) { auto w = packet(ReplayReady); w.u32(epoch); send(server, w); }
    });
    return true;
}
bool testing() {
    return !testRole.empty();
}
bool testComplete() {
    return testPassed;
}
void configure(int argc, char** argv) {
    configureUi(argc == 1);
    if (argc > 2 && std::string(argv[1]) == "--test-online") {
        if (const char* mode = std::getenv("FREEVOLT_TEST_LIFECYCLE"))
            lifecycleTest = mode;
        testRole = argv[2];
        if (testRole != "host" && testRole != "client")
            throw std::runtime_error("Use host or client");
        if (lifecycleTest == "version-match") lifecycleTest = "pickups";
        testStarted = now();
        gTitleScreenVars.iLevelNum = FrFirstTrackForMode(GAMETYPE_SINGLE);
        gTitleScreenVars.numberOfLaps = 1;
        if (lifecycleTest == "debug-block")
            setDebugMode(testRole == "client");
        if (lifecycleTest == "debug-tools")
            setDebugMode(true);
        if (lifecycleTest == "debug-allow" || lifecycleTest == "normal-debug-allow") {
            setDebugMode(lifecycleTest == "debug-allow" || testRole == "host");
            lifecycleTest = "pickups";
        }
        if (lifecycleTest == "battle" || lifecycleTest == "rules" || lifecycleTest == "bots-battle" ||
            lifecycleTest == "battle-return" || lifecycleTest == "battle-wait") {
            roomMode = 1;
            GameSettings.GameType = GAMETYPE_NETWORK_BATTLETAG;
            for (int i = 0; i < GameSettings.LevelNum; ++i)
                if (GetLevelInfo(i)->TrackType == TRACK_TYPE_BATTLE) {
                    gTitleScreenVars.iLevelNum = i;
                    break;
                }
        }
        if (const char* name = std::getenv("FREEVOLT_TEST_ROOM"))
            testRoom = std::string(name).substr(0, MAX_PLAYER_NAME - 1);
        if (const char* car = std::getenv("FREEVOLT_TEST_CAR"))
            gTitleScreenVars.PlayerData[0].iCarNum = carIndex(car);
        if (lifecycleTest == "bots-battle")
            if (const char* name = std::getenv("FREEVOLT_TEST_BATTLE_TRACK")) {
                const int level = GetLevelNum(const_cast<char*>(name));
                if (level < 0 || GetLevelInfo(level)->TrackType != TRACK_TYPE_BATTLE ||
                    !DoesLevelExist(level))
                    throw std::runtime_error("Invalid Battle Tag test track");
                gTitleScreenVars.iLevelNum = level;
            }
        if (lifecycleTest == "rules" || lifecycleTest == "bots" || lifecycleTest == "bots-battle")
            gTitleScreenVars.PlayerData[0].iCarNum = carIndex("rc");
        strcpy(gTitleScreenVars.PlayerData[0].nameEnter, testRole == "host" ? testRoom.c_str() : "Client");
        if (testRole == "host") {
            hostedName = testRoom;
            if (lifecycleTest == "capacity")
                maxPlayers = 1;
            hostRoom();
            if (lifecycleTest == "stunt" || lifecycleTest == "championship" || lifecycleTest == "championship-locked") {
                if (lifecycleTest == "championship" && std::getenv("FREEVOLT_TEST_CUSTOM_CUP")) {
                    FrCustomTestNetwork(); selectMode(3, CUSTOM_CUP); setRoomBots(true);
                } else selectMode(lifecycleTest == "stunt" ? 2 : 3);
                if (stuntRoom()) gTitleScreenVars.iLevelNum = LEVEL_STUNT_ARENA;
                updateRoomSettings();
                ready(true);
            }
            if (lifecycleTest == "battle-return" || lifecycleTest == "battle-wait") {
                changeRoomRules(16, 3, 120, CAR_RATING_ROOKIE);
                setRoomBots(true);
                ready(true);
            }
            if (lifecycleTest == "rules") {
                changeRoomRules(MaxPlayers, 5, 30, CAR_RATING_ROOKIE);
                ready(true);
            }
            if (lifecycleTest == "bots" || lifecycleTest == "bots-battle") {
                changeRoomRules(std::getenv("FREEVOLT_TEST_BOT_LIMIT")
                                    ? unsigned(std::stoul(std::getenv("FREEVOLT_TEST_BOT_LIMIT")))
                                    : 4,
                                3, lifecycleTest == "bots-battle" ? 120 : 30, CAR_RATING_ROOKIE);
                setRoomBots(true);
                if (roster.size() != roomLimit() || roomHumanCount() != 1)
                    throw std::runtime_error("Bots did not fill empty slots");
                ready(true);
            }
        } else
            join("127.0.0.1");
        showWaitingRoom();
    }
}
void finishTest() {
    if (testing() && !testPassed)
        throw std::runtime_error("Online integration did not complete: " + notice);
}
} // namespace fr_online
