#include "race/fr_replay_archive.h"
#include "vehicle/fr_vehicle_options.h"
#include "sound/fr_sound_audio.h"
#include <map>
#include <cmath>
#include <cfloat>
#include <algorithm>
#include <stdexcept>
#include "system/fr_system_engine.h"
#include "sound/fr_sound_effect_engine.h"
#include "camera/fr_camera_camera.h"
#include "math/fr_math_geometry.h"
#include "object/fr_object_registry.h"
#include "race/fr_race_players.h"
#include "race/fr_race_split_screen.h"
struct VoiceState {
    bool looping = false;
    unsigned id = 0, effect = 0;
    float gain = 1, attenuation = 1, pan = 0, pitch = 1, doppler = 1;
    float scale = 1; // FrSoundEffectScale when the voice started
    long spatial = FALSE;
    long skid = FALSE;
    float skidHz = 0;
    OBJECT* owner = nullptr;
    FrVector3 position{}, velocity{};
};
static std::map<CSoundEffectInstance*, VoiceState> voices;
static int replaySoundDepth = 0;
static float replayAudioRate = 1;
struct ReplaySoundScope {
    ReplaySoundScope() { ++replaySoundDepth; }
    ~ReplaySoundScope() { --replaySoundDepth; }
};
// Gain for voices started from now on (a menu background race plays its effects quieter).
float FrSoundEffectScale = 1;
struct SoundEvent {
    unsigned effect;
    long hz, volume, loop;
};
static std::vector<SoundEvent> soundEvents;
static long traceSounds = FALSE;
void FrEnableSoundTrace() {
    traceSounds = TRUE;
    soundEvents.clear();
}
void FrResetSoundTrace() {
    soundEvents.clear();
}
void FrExpectSound(unsigned effect, long hz, long volume, long loop, long count) {
    long found = 0;
    for (const auto& e : soundEvents)
        if (e.effect == effect && (hz < 0 || e.hz == hz) && (volume < 0 || e.volume == volume) &&
            (loop < 0 || e.loop == loop))
            ++found;
    if (found != count) {
        printf("Sound %u / %ld Hz: expected %ld, got %ld\n", effect, hz, count, found);
        throw std::runtime_error("PC sound event mismatch");
    }
    printf("PASS sound %u: %ld Hz, volume %ld, loop %ld, count %ld\n", effect, hz, volume, loop, found);
}
static CAMERA* soundListener(const VoiceState& v) {
    auto* listener = CAM_MainCamera;
    if (!FrSplitInput.racing) return listener;
    float nearest = FLT_MAX;
    for (int i = 0; i < FrSplitInput.count; ++i) {
        auto* candidate = FrSplitAudioCameras[i];
        if (!candidate) continue;
        FrVector3 delta;
        SubVector(&v.position, &candidate->WPos, &delta);
        const float distance = Length(&delta);
        if (distance < nearest) {
            nearest = distance;
            listener = candidate;
        }
    }
    return listener;
}
static void apply(CSoundEffectInstance* p) {
    auto& v = voices[p];
    const auto* listener = soundListener(v);
    // A following camera's spring/rotation velocity is not relative motion of
    // the driver's own tyres. Keep their pitch stable while steering; other
    // cars and trackside cameras retain their spatial Doppler effect.
    const bool following = v.skid && v.owner && listener && listener->Object == v.owner &&
                           (listener->Type == CAM_FOLLOW || listener->Type == CAM_NEWFOLLOW ||
                            listener->Type == CAM_ATTACHED);
    if (g_DesktopAudio && v.id)
        g_DesktopAudio->changeEffect(v.id, v.gain * v.attenuation * v.scale, v.pan,
                                     v.pitch * (following ? 1.f : v.doppler) *
                                     ((v.effect == EFFECT_MenuUpDown || v.effect == EFFECT_MenuLeftRight ||
                                       v.effect == EFFECT_MenuNext || v.effect == EFFECT_MenuPrev) ? 1.f : replayAudioRate));
}
void FrSetReplayAudioRate(float rate) {
    const float next = std::isfinite(rate) ? std::copysign(std::clamp(std::fabs(rate), .25f, 16.f), rate) : 1.f;
    if (next == replayAudioRate) return;
    replayAudioRate = next;
    for (const auto& voice : voices) apply(voice.first);
}
// PC source/sfx.cpp: GetSfxSettings3D + MaintainAllSfx, constants from inc/sfx.h.
// Keep dry gain separate: SetVolume must never overwrite distance attenuation.
static void spatialize(VoiceState& v, float dt) {
    auto* listener = soundListener(v);
    if (!v.spatial || !listener)
        return;
    FrVector3 delta, local;
    SubVector(&v.position, &listener->WPos, &delta);
    TransposeRotVector(&listener->WMatrix, &delta, &local);
    float distance = Length(&local);
    if (!std::isfinite(distance)) {
        v.attenuation = 0;
        v.doppler = 1;
        return;
    }
    float attenuation = distance > 0 ? 600.f / distance - 8.f / 127.f : 1.f;
    v.attenuation = long(std::clamp(attenuation, 0.f, 1.f) * 256) / 256.f;
    float x = local.v[X] * RenderSettings.GeomPers / (std::max)(std::fabs(local.v[Z]), .001f);
    long pan = long(std::clamp(x * 64.f / REAL_SCREEN_XSIZE + 64.f, 1.f, 126.f));
    v.pan = (pan - 64) / 64.f;
    // Use source/listener velocity rather than differentiating positions.
    // Physics can run less often than rendering; a per-frame difference would
    // alternate between zero and exaggerated speeds, warbling rocket sounds.
    float radial = 0;
    if (distance > .001f && dt > 0 && !GameSettings.Paws) {
        // Follow-camera motion includes spring settling, collision corrections
        // and discrete physics steps divided by a render timestep. Those are
        // visual offsets, not listener motion. Use the followed body's physical
        // velocity for every source (including passing rockets and other cars).
        const bool following = listener->Object &&
            (listener->Type == CAM_FOLLOW || listener->Type == CAM_NEWFOLLOW ||
             listener->Type == CAM_ATTACHED);
        const auto& listenerVelocity = following ? listener->Object->body.Centre.Vel : listener->Vel;
        for (int axis = 0; axis < 3; ++axis)
            radial += (v.velocity.v[axis] - listenerVelocity.v[axis]) * delta.v[axis] / distance;
        radial *= .005f;
    }
    if (!std::isfinite(radial))
        radial = 0;
    const float ratio = 1024.f / (std::max)(256.f, 1024.f + radial);
    v.doppler = long(std::clamp(ratio, .25f, 4.f) * 256) / 256.f;
}
CSoundEffectEngine g_SoundEngine;
CSoundEffectEngine::CSoundEffectEngine() {
    ZeroMemory(m_aInstances, sizeof(m_aInstances));
    m_dwLastReturnedInstance = 0;
    m_dwNumEffects = 0;
    m_dwNumAssets = 0;
    m_pAssets = nullptr;
    m_lDSVolume = 0;
}
CSoundEffectEngine::~CSoundEffectEngine() {}
CSoundEffectInstance* CSoundEffectEngine::GetFreeInstance() {
    for (auto& i : m_aInstances)
        if (!i.m_bInUse && !i.m_bReserved) {
            ZeroMemory(&i, sizeof(i));
            i.m_bInUse = TRUE;
            voices[&i] = {};
            voices[&i].scale = FrSoundEffectScale;
            return &i;
        }
    return nullptr;
}
HRESULT CSoundEffectEngine::Play2DSound(DWORD index, BOOL looping, CSoundEffectInstance** instance,
                                        LONG frequency, LONG volume) {
    if (!looping && !replaySoundDepth) FrReplaySound(index, frequency, volume, 0, 0, 0, -1, 0);
    if (instance)
        *instance = nullptr;
    // Recorded one-shot events own replay audio; rebuilding the scene must not
    // play constructors/weapon sounds a second time (especially during seeks).
    if (FrReplaySimulatingEffects() && !looping) return E_ABORT;
    if (!g_DesktopAudio)
        return E_UNEXPECTED;
    // UI callers inherited fixed 22050/44100 Hz overrides. Menu navigation
    // should play the source recording unchanged, including replacement WAVs.
    if (index == EFFECT_MenuUpDown || index == EFFECT_MenuLeftRight || index == EFFECT_MenuNext ||
        index == EFFECT_MenuPrev)
        frequency = g_DesktopAudio->effectRate(index);
    auto* p = GetFreeInstance();
    if (!p)
        return E_OUTOFMEMORY;
    auto id = g_DesktopAudio->playEffect(index, looping != FALSE, FrSoundEffectScale);
    if (!id) {
        ReturnInstance(p);
        return E_OUTOFMEMORY;
    }
    p->m_bReserved = instance != nullptr;
    p->m_dwEffect = index;
    voices[p].id = id;
    voices[p].effect = index;
    voices[p].looping = looping != FALSE;
    p->SetSampleParameters(frequency, volume);
    if (traceSounds && soundEvents.size() < 4096) {
        auto actual = g_DesktopAudio->effectState(id);
        soundEvents.push_back({index, long(std::lround(actual.pitch * g_DesktopAudio->effectRate(index))),
                               volume, looping != FALSE});
    }
    if (instance)
        *instance = p;
    if (FrReplaySimulatingEffects()) g_DesktopAudio->pauseEffects(true);
    return S_OK;
}
HRESULT CSoundEffectEngine::SetVolume(LONG percent) {
    if (!g_DesktopAudio)
        return E_UNEXPECTED;
    g_DesktopAudio->setEffectsVolume(percent / 100.f);
    return S_OK;
}
HRESULT CSoundEffectEngine::Play3DSound(DWORD index, BOOL looping, FLOAT x, FLOAT y, FLOAT z,
                                        CSoundEffectInstance** instance, LONG frequency, LONG volume) {
    if (!looping && !replaySoundDepth) FrReplaySound(index, frequency, volume, x, y, z, -1, 1);
    ReplaySoundScope replayScope;
    if (instance)
        *instance = nullptr;
    if (!instance && !looping) {
        // Fire-and-forget world sounds (e.g. every flickering light of a track) that are out of
        // hearing range start no voice, as the PC original's PlaySfx3D skipped them; otherwise they
        // exhaust the voice pool and menu sounds fail. Also cap repeats of one effect.
        VoiceState probe;
        probe.spatial = TRUE;
        probe.position = {{x, y, z}};
        spatialize(probe, 0);
        if (CAM_MainCamera && probe.attenuation <= 0)
            return S_FALSE;
        long same = 0;
        for (const auto& entry : voices)
            same += entry.second.effect == index && entry.second.id && entry.first->IsActive() &&
                    !entry.second.owner;
        if (same >= 16)
            return S_FALSE;
    }
    CSoundEffectInstance* p = nullptr;
    auto result = Play2DSound(index, looping, &p, frequency, volume);
    if (instance)
        *instance = p;
    if (SUCCEEDED(result) && p) {
        p->m_bReserved = instance != nullptr;
        auto& v = voices[p];
        v.spatial = TRUE;
        v.position = {{x, y, z}};
        spatialize(v, 0);
        apply(p);
    }
    return result;
}
HRESULT CSoundEffectEngine::Play3DSound(DWORD index, BOOL looping, OBJECT* obj,
                                        CSoundEffectInstance** instance, LONG frequency, LONG volume) {
    if (!obj)
        return E_INVALIDARG;
    if (!looping && !replaySoundDepth) FrReplaySound(index, frequency, volume,
        obj->body.Centre.Pos.v[0], obj->body.Centre.Pos.v[1], obj->body.Centre.Pos.v[2],
        obj->player ? int(obj->player->Slot) : -1, 1);
    ReplaySoundScope replayScope;
    unsigned effect = index;
    if (obj->player && g_DesktopAudio) {
        const auto& opt = FrCarOptionsFor(obj->player->car.CarType);
        const char* path = nullptr;
        if (index == EFFECT_Motor || index == EFFECT_Petrol || index == EFFECT_Clockwork ||
            index == EFFECT_UFO)
            path = opt.engine;
        else if (index == EFFECT_Servo)
            path = opt.servo;
        else if (index == EFFECT_Honka)
            path = opt.honk;
        effect = g_DesktopAudio->loadCustomEffect(path, index);
    }
    CSoundEffectInstance* played = nullptr;
    HRESULT r = Play3DSound(effect, looping, obj->body.Centre.Pos.v[0], obj->body.Centre.Pos.v[1],
                            obj->body.Centre.Pos.v[2], &played, frequency, volume);
    if (instance)
        *instance = played;
    if (SUCCEEDED(r) && played) {
        played->m_dwEffect = index;
        played->m_bReserved = instance != nullptr;
    }

    // Owned voices follow objects until the object's normal ReturnInstance cleanup.
    // Unowned impact/explosion voices retain their world position, not a dying object pointer.
    if (SUCCEEDED(r) && instance && *instance) {
        (*instance)->m_pObject = obj;
        auto& v = voices[*instance];
        v.owner = obj;
        v.velocity = obj->body.Centre.Vel;
        spatialize(v, TimeStep);
        apply(*instance);
    }
    return r;
}
HRESULT CSoundEffectEngine::CreateSoundSource(OBJECT* obj, CSoundEffectInstance** instance) {
    *instance = GetFreeInstance();
    if (!*instance)
        return E_OUTOFMEMORY;
    (*instance)->m_pObject = obj;
    (*instance)->m_bSource = TRUE;
    return S_OK;
}
HRESULT CSoundEffectEngine::PlaySubmixedSound(DWORD id, BOOL loop, CSoundEffectInstance* source,
                                              CSoundEffectInstance** instance, LONG frequency, LONG volume) {
    if (source && source->m_pObject)
        return Play3DSound(id, loop, source->m_pObject, instance, frequency, volume);
    return Play2DSound(id, loop, instance, frequency, volume);
}
HRESULT CSoundEffectEngine::ReturnInstance(CSoundEffectInstance* instance) {
    if (!instance)
        return S_OK;
    auto v = voices.find(instance);
    if (v != voices.end()) {
        if (g_DesktopAudio && v->second.id)
            g_DesktopAudio->stopEffect(v->second.id);
        voices.erase(v);
    }
    instance->m_bInUse = FALSE;
    instance->m_bReserved = FALSE;
    return S_OK;
}
HRESULT CSoundEffectEngine::StopAll() {
    if (g_DesktopAudio)
        g_DesktopAudio->stopEffects();
    for (auto& i : m_aInstances) {
        i.m_bInUse = FALSE;
        i.m_bReserved = FALSE;
    }
    voices.clear();
    return S_OK;
}
HRESULT CSoundEffectEngine::StopOneShots() {
    // Seeking discards old events, but car-owned loops and source handles
    // must remain valid for the next engine/tyre parameter update.
    for (auto it = voices.begin(); it != voices.end();) {
        auto current = it++;
        if (!current->second.looping && !current->first->m_bSource) ReturnInstance(current->first);
    }
    return S_OK;
}
HRESULT CSoundEffectInstance::SetVolume(LONG volume) {
    m_lVolume = volume;
    voices[this].gain = volume <= -10000 ? 0 : std::pow(10.f, (std::min)(volume, 0L) / 2000.f);
    apply(this);
    return S_OK;
}
HRESULT CSoundEffectInstance::SetPitch(LONG pitch) {
    voices[this].pitch = std::pow(2.f, pitch / 4096.f);
    apply(this);
    return S_OK;
}
HRESULT CSoundEffectInstance::SetFrequency(LONG hz) {
    if (!g_DesktopAudio)
        return E_UNEXPECTED;
    voices[this].pitch = float(hz) / g_DesktopAudio->effectRate(voices[this].effect);
    apply(this);
    return S_OK;
}
void CSoundEffectInstance::SetSampleParameters(long hz, long volume, long fadeStep) {
    auto& v = voices[this];
    v.gain = (std::min)(std::clamp(volume / 127.f, 0.f, 1.f), v.gain + (std::max)(0L, fadeStep) / 127.f);
    SetFrequency(hz);
}
BOOL CSoundEffectInstance::SetSkidParameters(float speed, BOOL sliding, float seconds) {
    auto& v = voices[this];
    const float dt = std::isfinite(seconds) ? std::clamp(seconds, 0.f, .1f) : 0.f;
    speed = std::isfinite(speed) ? (std::max)(speed, 0.f) : 0.f;
    // The skid curve is a pitch ratio relative to 22050 Hz, independent
    // of a replacement recording's sample rate. Filter physics-tick changes,
    // but start a new voice directly at the required pitch (no startup chirp).
    const float hz = 15000.f + speed * 2.f;
    if (!v.skid) {
        v.skid = TRUE;
        v.skidHz = hz;
        v.gain = 0;
    }
    if (sliding)
        v.skidHz += (hz - v.skidHz) * (1.f - std::exp(-dt / .04f));
    v.pitch = v.skidHz / 22050.f;
    const float target = sliding ? std::clamp(speed / 1270.f, 0.f, 1.f) : 0.f;
    const float step = dt * (target > v.gain ? 600.f / 127.f : 1.f / .06f);
    v.gain += std::clamp(target - v.gain, -step, step);
    apply(this);
    return sliding || v.gain > 0;
}
// PC-compatible OLD_AUDIO branch of engine ai.cpp::UpdateCarSfx. Revs are already
// converted to the engine physics units by the original caller (car->Revs / 9).
void CSoundEffectInstance::SetEngineRevs(long revs) {
    long hz = 10000 + revs * 8;
    float volume = (std::min)(127L, revs / 20) / 127.f;
    if (m_dwEffect == EFFECT_Petrol) {
        hz = (std::min)(70000L, 7000 + revs * 15);
        volume = 1;
    } else if (m_dwEffect == EFFECT_Clockwork || m_dwEffect == EFFECT_UFO) {
        hz = 20000 + revs * 5;
        volume = 1;
    }
    voices[this].gain = volume;
    // Express engine curves against SFX_SAMPLE_RATE (22050), not
    // the WAV's encoding rate. A 44.1/48 kHz replacement must not play an
    // octave lower/slower than the same recording encoded at 22.05 kHz.
    voices[this].pitch = hz / 22050.f;
    apply(this);
}
HRESULT CSoundEffectEngine::PauseAll() {
    if (g_DesktopAudio)
        g_DesktopAudio->pauseEffects(true);
    return S_OK;
}
HRESULT CSoundEffectEngine::ResumeAll() {
    if (g_DesktopAudio)
        g_DesktopAudio->pauseEffects(false);
    return S_OK;
}
HRESULT CSoundEffectEngine::UpdateAll() {
    for (auto& i : m_aInstances)
        if (i.m_bInUse) {
            auto it = voices.find(&i);
            if (it == voices.end())
                continue;
            if (it->second.id && g_DesktopAudio && !g_DesktopAudio->effectActive(it->second.id)) {
                if (i.m_bReserved) { /* Keep the handle until its object releases it. */
                    i.m_bInUse = FALSE;
                    it->second.id = 0;
                } else
                    ReturnInstance(&i);
                continue;
            }
            if (i.m_pObject) {
                it->second.position = i.m_pObject->body.Centre.Pos;
                it->second.velocity = i.m_pObject->body.Centre.Vel;
            }
            spatialize(it->second, TimeStep);
            apply(&i);
        }
    return S_OK;
}

// Silent integration checks exercise the real voice bridge and decoded PC samples.
void FrTestSpatialAudio() {
    auto require = [](bool ok, const char* message) {
        if (!ok)
            throw std::runtime_error(message);
    };
    auto savedVelocity = CAM_MainCamera->Vel;
    auto savedPos = CAM_MainCamera->WPos;
    auto savedMatrix = CAM_MainCamera->WMatrix;
    auto savedStep = TimeStep;
    auto savedPause = GameSettings.Paws;
    CAM_MainCamera->Vel = {};
    CAM_MainCamera->WPos = {};
    SetMatUnit(&CAM_MainCamera->WMatrix);
    TimeStep = .1f;
    GameSettings.Paws = FALSE;
    g_SoundEngine.StopAll();
    OBJECT car{};
    car.body.Centre.Pos = {{0, 0, 100}};
    // Exercise decoded custom clips through the object-aware playback path.
    FrPlayer customPlayer{};
    customPlayer.car.CarType = 0;
    const auto savedOptions = FrCarOptionsFor(0);
    auto& options = FrCarOptionsFor(0);
    strcpy(options.engine, "wavs/petrol.wav");
    strcpy(options.servo, "wavs/servo.wav");
    strcpy(options.honk, "wavs/honka.wav");
    car.player = &customPlayer;
    for (unsigned effect : {EFFECT_Petrol, EFFECT_Servo, EFFECT_Honka}) {
        CSoundEffectInstance* custom = nullptr;
        require(SUCCEEDED(g_SoundEngine.Play3DSound(effect, FALSE, &car, &custom)), "Custom sound failed");
        require(voices[custom].effect >= 65536 && custom->m_dwEffect == effect,
                "Custom sound or engine identity lost");
        if (effect == EFFECT_Petrol) {
            custom->SetEngineRevs(1000);
            require(std::fabs(voices[custom].pitch -
                              22000.f / 22050.f) < .0001f,
                    "Custom engine pitch curve lost");
        }
        g_SoundEngine.ReturnInstance(custom);
    }
    strcpy(options.engine, "cars/ryu/glow.wav");
    for (unsigned effect : {EFFECT_Motor, EFFECT_Petrol, EFFECT_Clockwork, EFFECT_UFO}) {
        CSoundEffectInstance* custom = nullptr;
        require(SUCCEEDED(g_SoundEngine.Play3DSound(effect, TRUE, &car, &custom)),
                "Cannot create 48 kHz replacement engine");
        require(g_DesktopAudio->effectRate(voices[custom].effect) == 48000,
                "Replacement engine fixture is not 48 kHz");
        custom->SetEngineRevs(1000);
        const float expectedHz = effect == EFFECT_Motor ? 18000.f :
                                 effect == EFFECT_Petrol ? 22000.f : 25000.f;
        require(std::fabs(voices[custom].pitch - expectedHz / 22050.f) < .00001f,
                "Replacement engine pitch depends on WAV encoding rate");
        g_SoundEngine.ReturnInstance(custom);
    }
    puts("PASS 48 kHz custom engines: electric, petrol, clockwork and UFO pitch curves");
    require(g_DesktopAudio->loadCustomEffect("", EFFECT_Motor) == EFFECT_Motor, "NONE sound fallback failed");
    const auto missing = g_DesktopAudio->loadCustomEffect("tests/absent-car-sound.wav", EFFECT_Motor);
    require(!g_DesktopAudio->playEffect(missing, true, 1, 0), "Missing sound was not silent");
    require(g_DesktopAudio->loadCustomEffect("tests/absent-car-sound.wav", EFFECT_Servo) == missing,
            "Cached missing sound changed its silent clip");
    FrCarOptionsFor(0) = savedOptions;
    car.player = nullptr;

    CSoundEffectInstance* motor = nullptr;
    require(SUCCEEDED(g_SoundEngine.Play3DSound(EFFECT_Motor, TRUE, &car, &motor)),
            "Cannot create audio test motor");
    auto state = [&](CSoundEffectInstance* p) { return g_DesktopAudio->effectState(voices.at(p).id); };
    CSoundEffectInstance* source = nullptr;
    CSoundEffectInstance* transient = nullptr;
    require(SUCCEEDED(g_SoundEngine.CreateSoundSource(&car, &source)), "Cannot create replay audio source");
    require(SUCCEEDED(g_SoundEngine.PlaySubmixedSound(EFFECT_Honka, FALSE, source, &transient)), "Cannot create replay event");
    const auto motorId = voices.at(motor).id;
    const auto transientId = voices.at(transient).id;
    g_SoundEngine.StopOneShots();
    require(voices.count(source) != 0,
            "Replay seeking freed the car sound source");
    require(voices.count(motor) && g_DesktopAudio->effectActive(motorId),
            "Replay seeking invalidated engine handle");
    require(!g_DesktopAudio->effectActive(transientId), "Replay seeking retained an old sound event");
    require(SUCCEEDED(g_SoundEngine.PlaySubmixedSound(EFFECT_Honka, FALSE, source, &transient)) &&
                voices.at(transient).owner == &car, "Replay seeking invalidated source handle");
    g_SoundEngine.ReturnInstance(transient);
    g_SoundEngine.ReturnInstance(source);
    puts("PASS replay seek audio: engine loops and sources survive, old events stop");
    motor->SetFrequency(g_DesktopAudio->effectRate(voices.at(motor).effect));
    for (float rate : {.25f, .5f, 1.f, 2.f, 4.f, -2.f}) {
        FrSetReplayAudioRate(rate);
        require(std::fabs(state(motor).pitch - rate) < .001f, "Replay speed did not change sound pitch/direction");
    }
    FrSetReplayAudioRate(1);
    auto savedObject = CAM_MainCamera->Object;
    auto savedType = CAM_MainCamera->Type;
    CAM_MainCamera->Object = &car;
    CAM_MainCamera->Type = CAM_FOLLOW;
    for (unsigned effect : {EFFECT_SkidNormal, EFFECT_SkidRough}) {
        CSoundEffectInstance* skid = nullptr;
        require(SUCCEEDED(g_SoundEngine.Play3DSound(effect, TRUE, &car, &skid, 17000, 0)),
                "Cannot create skid sound");
        skid->SetSkidParameters(1000, TRUE, 1.f / 60);
        require(std::fabs(state(skid).pitch - 17000.f / 22050) < .00001f,
                "Skid startup pitch differs from expected curve");
        for (float cameraSpeed : {-10000.f, 0.f, 10000.f}) {
            CAM_MainCamera->Vel.v[Z] = cameraSpeed;
            g_SoundEngine.UpdateAll();
            require(std::fabs(state(skid).pitch - 17000.f / 22050) < .00001f,
                    "Following camera bends own tyre pitch");
        }
        CAM_MainCamera->Type = CAM_RAIL;
        g_SoundEngine.UpdateAll();
        require(state(skid).pitch > 17000.f / 22050, "Trackside skid lost Doppler");
        CAM_MainCamera->Type = CAM_FOLLOW;
        CAM_MainCamera->Vel = {};
        skid->SetSkidParameters(3000, TRUE, 1.f / 60);
        require(state(skid).pitch > 17000.f / 22050 && state(skid).pitch < 21000.f / 22050,
                "Skid pitch transition is not smoothed");
        for (int frame = 0; frame < 60; ++frame)
            skid->SetSkidParameters(3000, TRUE, 1.f / 60);
        require(std::fabs(state(skid).pitch - 21000.f / 22050) < .00001f,
                "Skid pitch failed to reach target");
        const auto id = voices.at(skid).id;
        require(skid->SetSkidParameters(3000, FALSE, 1.f / 120), "One missed contact ended skid loop");
        skid->SetSkidParameters(3000, TRUE, 1.f / 120);
        require(voices.at(skid).id == id, "Skid loop restarted on brief contact loss");
        for (int frame = 0; frame < 8; ++frame)
            skid->SetSkidParameters(3000, FALSE, .01f);
        require(!skid->SetSkidParameters(3000, FALSE, .01f) && state(skid).volume == 0,
                "Released skid did not fade to silence");
        g_SoundEngine.ReturnInstance(skid);
    }
    CAM_MainCamera->Object = savedObject;
    CAM_MainCamera->Type = savedType;
    printf("PASS tyre pitch: reference curve, both surfaces, following/trackside cameras, smooth pitch, contact "
           "loss and release\n");
    // Exercise the actual car update, including voice ownership and cleanup.
    void FrUpdateCarSoundForTest(FrPlayer*);
    FrPlayer driver{};
    driver.car.Body = &car.body;
    car.body.ScrapeMaterial = MATERIAL_NONE;
    auto savedLevel = GameSettings.Level;
    GameSettings.Level = LEVEL_FRONTEND + 1;
    car.body.Centre.Vel = {{1000, 0, 0}};
    TimeStep = 1.f / 120;
    g_SoundEngine.CreateSoundSource(&car, &driver.car.pSourceMix);
    auto& wheel = driver.car.Wheel[0];
    wheel.Status = WHEEL_PRESENT | WHEEL_CONTACT_FLOOR | WHEEL_SLIDE;
    wheel.SkidMaterial = MATERIAL_DEFAULT;
    FrUpdateCarSoundForTest(&driver);
    require(driver.car.pScreechSound != nullptr, "Sliding wheel did not create skid voice");
    auto skidId = voices.at(driver.car.pScreechSound).id;
    for (int frame = 0; frame < 30; ++frame)
        FrUpdateCarSoundForTest(&driver);
    wheel.Status &= ~WHEEL_SLIDE;
    FrUpdateCarSoundForTest(&driver);
    require(driver.car.pScreechSound && voices.at(driver.car.pScreechSound).id == skidId,
            "Brief contact recovery restarted car skid");
    wheel.Status |= WHEEL_SLIDE;
    FrUpdateCarSoundForTest(&driver);
    require(voices.at(driver.car.pScreechSound).id == skidId, "Resumed skid discarded loop phase");
    wheel.SkidMaterial = MATERIAL_NTYPES + 5;
    for (int frame = 0; frame < 12; ++frame)
        FrUpdateCarSoundForTest(&driver);
    require(!driver.car.pScreechSound, "Invalid/no skid material did not release voice");
    g_SoundEngine.ReturnInstance(driver.car.pSourceMix);
    GameSettings.Level = savedLevel;
    car.body.Centre.Vel = {};
    TimeStep = .1f;
    printf(
        "PASS car skid integration: contact recovery, persistent loop phase, invalid material and cleanup\n");
    for (unsigned effect : {EFFECT_MenuUpDown, EFFECT_MenuLeftRight, EFFECT_MenuNext, EFFECT_MenuPrev}) {
        for (long frequency : {22050L, 44100L}) {
            CSoundEffectInstance* navigation = nullptr;
            require(SUCCEEDED(g_SoundEngine.Play2DSound(effect, FALSE, &navigation, frequency)),
                    "Cannot create menu sound");
            require(std::fabs(state(navigation).pitch - 1.f) < .00001f,
                    "Menu navigation changed source pitch");
            g_SoundEngine.ReturnInstance(navigation);
        }
    }
    motor->SetVolume(0);
    g_SoundEngine.UpdateAll();
    float nearVolume = state(motor).volume;
    car.body.Centre.Pos.v[Z] = 3000;
    g_SoundEngine.UpdateAll();
    float distantVolume = state(motor).volume;
    motor->SetVolume(0);
    require(state(motor).volume == distantVolume, "SetVolume erased distance attenuation");
    require(nearVolume > .99f && distantVolume > 0 && distantVolume < .15f, "PC distance curve failed");
    car.body.Centre.Pos.v[Z] = 20000;
    g_SoundEngine.UpdateAll();
    require(state(motor).volume == 0, "Distant engine is still audible");
    car.body.Centre.Pos.v[Z] = 1000;
    g_SoundEngine.UpdateAll();
    g_SoundEngine.UpdateAll();
    motor->SetPitch(0);
    car.body.Centre.Vel.v[Z] = -1000;
    car.body.Centre.Pos.v[Z] = 900;
    g_SoundEngine.UpdateAll();
    float approaching = state(motor).pitch;
    car.body.Centre.Vel.v[Z] = 1000;
    car.body.Centre.Pos.v[Z] = 1000;
    g_SoundEngine.UpdateAll();
    float receding = state(motor).pitch;
    require(approaching > 1 && receding < 1, "PC Doppler did not change playback rate");
    // A rocket moving on fixed physics ticks must retain pitch between ticks.
    CSoundEffectInstance* rocket = nullptr;
    car.body.Centre.Vel.v[Z] = 6000;
    car.body.Centre.Pos = {{0, 0, 1000}};
    g_SoundEngine.Play3DSound(EFFECT_FireworkFire, FALSE, &car, &rocket);
    TimeStep = 1.f / 600;
    g_SoundEngine.UpdateAll();
    const float rocketPitch = state(rocket).pitch;
    for (int frame = 0; frame < 60; ++frame) {
        if (frame % 6 == 0)
            car.body.Centre.Pos.v[Z] += 60;
        g_SoundEngine.UpdateAll();
        require(std::fabs(state(rocket).pitch - rocketPitch) < .00001f,
                "Rocket pitch depends on render/physics cadence");
    }
    CAM_MainCamera->Vel = car.body.Centre.Vel;
    g_SoundEngine.UpdateAll();
    require(std::fabs(state(rocket).pitch - 1) < .00001f, "Co-moving listener changes rocket pitch");
    OBJECT listener{};
    listener.body.Centre.Vel.v[Z] = 2000;
    CAM_MainCamera->Object = &listener;
    for (long cameraType : {CAM_FOLLOW, CAM_NEWFOLLOW, CAM_ATTACHED}) {
        CAM_MainCamera->Type = cameraType;
        g_SoundEngine.UpdateAll();
        const float expected = state(rocket).pitch;
        require(expected < 1, "Receding rocket lost physical Doppler in follow view");
        for (float renderStep : {1.f / 60, 1.f / 600, 1.f / 1200}) {
            TimeStep = renderStep;
            for (float cameraSpeed : {-100000.f, 0.f, 100000.f}) {
                CAM_MainCamera->Vel.v[Z] = cameraSpeed;
                g_SoundEngine.UpdateAll();
                require(std::fabs(state(rocket).pitch - expected) < .00001f,
                        "Camera corrections modulate rocket audio");
            }
        }
        CAM_MainCamera->Object = &car;
        motor->SetEngineRevs(1000);
        g_SoundEngine.UpdateAll();
        require(std::fabs(state(motor).pitch - 18000.f / 22050) < .00001f,
                "Follow camera modulates driver's engine revs");
        CAM_MainCamera->Object = &listener;
    }
    CAM_MainCamera->Object = savedObject;
    CAM_MainCamera->Type = savedType;
    puts("PASS rocket/engine Doppler: physical listener velocity, all follow views, 60-1200 FPS");
    g_SoundEngine.ReturnInstance(rocket);
    CAM_MainCamera->Vel = {};
    car.body.Centre.Vel = {};
    TimeStep = .1f;
    car.body.Centre.Pos = {{1000, 0, 1000}};
    g_SoundEngine.UpdateAll();
    float right = state(motor).pan;
    CAM_MainCamera->WMatrix.m[0] = -1;
    CAM_MainCamera->WMatrix.m[8] = -1;
    g_SoundEngine.UpdateAll();
    require(right > 0 && state(motor).pan < 0, "Listener rotation did not reverse stereo pan");
    SetMatUnit(&CAM_MainCamera->WMatrix);
    CSoundEffectInstance* fixed = nullptr;
    g_SoundEngine.Play3DSound(EFFECT_Hit2, FALSE, 0, 0, 1000, &fixed);
    float fixedNear = state(fixed).volume;
    CAM_MainCamera->WPos.v[Z] = -20000;
    g_SoundEngine.UpdateAll();
    require(state(fixed).volume == 0 && fixedNear > 0, "Fixed source did not follow listener distance");
    CAM_MainCamera->WPos = {};
    car.body.Centre.Pos = {{0, 0, 100}};
    // Distant local players must hear their own events, with no duplicate voices
    // when several viewports can hear the same source.
    const auto savedSplitInput = FrSplitInput;
    g_SoundEngine.UpdateAll();
    const float localEngineVolume = state(motor).volume;
    require(localEngineVolume > 0, "Split engine fixture is silent");
    CAMERA splitListeners[4]{};
    CAMERA* savedListeners[4]{};
    FrSplitInput.racing = true;
    FrSplitInput.count = 4;
    for (int i = 0; i < 4; ++i) {
        savedListeners[i] = FrSplitAudioCameras[i];
        splitListeners[i].WPos.v[X] = i * 30000.f;
        SetMatUnit(&splitListeners[i].WMatrix);
        FrSplitAudioCameras[i] = &splitListeners[i];
    }
    for (int i = 0; i < 4; ++i) {
        car.body.Centre.Pos = {{i * 30000.f, 0, 100}};
        g_SoundEngine.UpdateAll();
        require(std::fabs(state(motor).volume - localEngineVolume) < .00001f,
                "Split player engine inaudible away from player one");
        CSoundEffectInstance* pickup = nullptr;
        g_SoundEngine.Play3DSound(EFFECT_Pickup, FALSE, car.body.Centre.Pos.v[X], 0, 100, &pickup);
        require(pickup && state(pickup).volume > .99f, "Split player pickup inaudible");
        g_SoundEngine.ReturnInstance(pickup);
        require(g_SoundEngine.Play3DSound(EFFECT_Pickup, FALSE, car.body.Centre.Pos.v[X], 0, 100) == S_OK,
                "Split player event culled by player one's distance");
        splitListeners[i].Object = &car;
        splitListeners[i].Type = CAM_FOLLOW;
        car.body.Centre.Vel.v[Z] = 2000;
        g_SoundEngine.UpdateAll();
        require(std::fabs(voices[motor].doppler - 1.f) < .00001f,
                "Split driver engine has incorrect listener Doppler");
        splitListeners[i].Object = nullptr;
        car.body.Centre.Vel = {};
    }
    FrSplitInput = savedSplitInput;
    for (int i = 0; i < 4; ++i) FrSplitAudioCameras[i] = savedListeners[i];
    car.body.Centre.Pos = {{0, 0, 100}};
    puts("PASS split-screen audio: all four distant listeners, engines, pickups and Doppler");
    g_SoundEngine.UpdateAll();
    g_SoundEngine.UpdateAll();
    for (DWORD effect :
         {DWORD(EFFECT_Motor), DWORD(EFFECT_Petrol), DWORD(EFFECT_Clockwork), DWORD(EFFECT_UFO)}) {
        CSoundEffectInstance* engine = nullptr;
        g_SoundEngine.Play3DSound(effect, TRUE, &car, &engine);
        engine->SetEngineRevs(300);
        float low = state(engine).pitch;
        engine->SetEngineRevs(1200);
        float high = state(engine).pitch;
        require(high > low, "Engine sample rate does not respond to revs");
        printf("PASS motor %lu: playback %.3f -> %.3f\n", effect, low, high);
        g_SoundEngine.ReturnInstance(engine);
    }
    motor->SetEngineRevs(0);
    require(state(motor).volume == 0, "Stopped electric motor should be silent");
    motor->SetEngineRevs(2000);
    float low = state(motor).pitch;
    motor->SetEngineRevs(3000);
    require(state(motor).pitch > low, "Engine revs still clamped at 1500");
    for (int i = 0; i < 80; ++i)
        g_SoundEngine.Play2DSound(EFFECT_Hit1, FALSE);
    require(g_DesktopAudio->effectActive(voices.at(motor).id), "Effect burst stole persistent motor voice");
    double before = state(motor).position;
    g_DesktopAudio->update();
    require(state(motor).position != before, "Mixer did not advance resampled motor audio");
    g_SoundEngine.PauseAll();
    auto paused = state(motor).position;
    g_DesktopAudio->update();
    require(state(motor).position == paused, "Paused motor advanced");
    CSoundEffectInstance* menu = nullptr;
    g_SoundEngine.Play2DSound(EFFECT_MenuNext, FALSE, &menu, 44100);
    for (int wait = 0; wait < 50 && state(menu).position == 0; ++wait) {
        Sleep(10);
        g_DesktopAudio->update();
    }
    require(state(menu).position > 0, "Pause menu sound did not advance");
    require(state(motor).position == paused, "Menu sound resumed race audio");
    g_SoundEngine.ReturnInstance(menu);
    g_SoundEngine.ResumeAll();
    printf("PASS PC spatial audio: near %.3f, distant %.3f, far 0; Doppler %.3f/%.3f; stereo, fixed sources, "
           "volume isolation, 80-effect burst, resampling, mute\n",
           nearVolume, distantVolume, approaching, receding);
    g_DesktopAudio->stopEffect(voices.at(fixed).id);
    g_SoundEngine.UpdateAll();
    require(!fixed->IsActive(), "Finished owned sound remains active");
    CSoundEffectInstance* replacement = nullptr;
    g_SoundEngine.Play2DSound(EFFECT_Hit2, FALSE, &replacement);
    require(replacement != fixed, "Finished owned sound handle reused before owner cleanup");
    g_SoundEngine.ReturnInstance(fixed);
    require(g_DesktopAudio->effectActive(voices.at(replacement).id), "Owner cleanup stopped another sound");
    printf("PASS finished owned sound handles remain reserved until cleanup\n");
    g_SoundEngine.StopAll();
    CAM_MainCamera->Vel = savedVelocity;
    CAM_MainCamera->WPos = savedPos;
    CAM_MainCamera->WMatrix = savedMatrix;
    TimeStep = savedStep;
    GameSettings.Paws = savedPause;
}
// Integration check: background race voices are scaled down, a menu sound is not.
void FrCheckBackdropSoundScale(float raceScale) {
    long raceVoices = 0;
    for (const auto& entry : voices)
        if (entry.second.owner && entry.second.id) {
            ++raceVoices;
            if (entry.second.scale != raceScale)
                throw std::runtime_error("Background race sound is not scaled down");
        }
    CSoundEffectInstance* menu = nullptr;
    g_SoundEngine.Play2DSound(EFFECT_MenuUpDown, FALSE, &menu);
    const float menuScale = menu ? voices[menu].scale : 0;
    if (!menu)
    {
        printf("BACKDROP sound: no voice for the menu sound (%zu voices tracked)\n", voices.size());
        std::map<unsigned, int> byEffect;
        for (auto& [inst, v] : voices)
            ++byEffect[v.effect * 4 + (v.owner ? 2 : 0) + (v.id ? 1 : 0)];
        for (auto& [k, n] : byEffect)
            printf("  effect %u reserved %u active %u: %d\n", k / 4, (k >> 1) & 1, k & 1, n);
    }
    g_SoundEngine.ReturnInstance(menu);
    printf("BACKDROP sound: %ld race voices at %.2f, menu sound at %.2f\n", raceVoices, raceScale, menuScale);
    if (!raceVoices || menuScale != 1)
        throw std::runtime_error("Menu sound volume was affected by the background race");
}
