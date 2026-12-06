#include "sound/fr_sound_sound_ids.h"
#pragma once
#include <memory>
#include <vector>
#include <cstddef>
class DesktopAudio {
  public:
    DesktopAudio();
    ~DesktopAudio();
    void initialize();
    static void testMixer();
    void loadLevelEffects(const char* level);
    void pauseEffects(bool paused);
    bool effectActive(unsigned voice) const;
    unsigned effectRate(unsigned effect) const;
    unsigned loadCustomEffect(const char* path, unsigned fallback);
    void unloadCustomEffect(unsigned effect);
    struct EffectState {
        float volume, pan, pitch;
        double position;
    };
    EffectState effectState(unsigned voice) const;
    void playMusic(const char* path);
    bool playRedbook(int first, int last, bool loop = true, bool randomStart = true);
    void stopMusic();
    const char* musicSource() const;
    unsigned playEffect(unsigned effect, bool loop = false, float volume = 1, float pan = 0);
    void stopEffect(unsigned voice);
    void changeEffect(unsigned voice, float volume, float pan, float pitch);
    void stopEffects();
    void update();
    void pauseMusic(bool paused);
    void setMusicVolume(float volume);
    void setEffectsVolume(float volume);
    void setOutputMuted(bool muted);
    size_t mixedFrames() const;
    size_t effectCount() const;

  private:
    void advanceMusic();
    void loadCommonEffects();
    struct Data;
    std::unique_ptr<Data> data;
};
extern DesktopAudio* g_DesktopAudio;
void FrSetReplayAudioRate(float rate);
void FrPlayLevelMusic(long frontend);
// Silent integration instrumentation; disabled during normal play.
void FrEnableSoundTrace();
void FrResetSoundTrace();
void FrExpectSound(unsigned effect, long hz, long volume, long loop, long count);
