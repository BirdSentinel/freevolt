#include "sound/fr_sound_audio.h"
#include "race/fr_race_split_screen.h"
#include <algorithm>
#include <filesystem>
#include <string>
#include "system/fr_system_engine_headers.h"
#include "level/fr_level_multiplayer_catalogue.h"
#include "ui/fr_ui_title_screen.h"
#include "system/fr_system_engine.h"
#include "sound/fr_sound_music.h"
#undef bool
CMusicManager g_MusicManager;
CMusicManager::CMusicManager() {
    m_mmOldState = MM_STOPPED;
    m_lVolume = 100;
}
CMusicManager::~CMusicManager() {}
HRESULT CMusicManager::Play() {
    // Audio Settings may request playback while drawing the enabled toggle.
    if (FrSplitInput.racing && GameSettings.Paws) return Pause();
    if (!g_DesktopAudio)
        return E_FAIL;
    g_DesktopAudio->pauseMusic(false);
    m_mmOldState = MM_PLAYING;
    return S_OK;
}
HRESULT CMusicManager::Pause() {
    if (!g_DesktopAudio)
        return E_FAIL;
    g_DesktopAudio->pauseMusic(true);
    m_mmOldState = MM_PAUSED;
    return S_OK;
}
HRESULT CMusicManager::SetVolume(LONG percent) {
    m_lVolume = std::clamp(percent, 0L, 100L);
    if (g_DesktopAudio)
        g_DesktopAudio->setMusicVolume(float(m_lVolume) / 100.f);
    return S_OK;
}

void FrPlayLevelMusic(long frontend) {
    if (!g_DesktopAudio)
        return;
    auto& audio = *g_DesktopAudio;
    audio.stopMusic();
    bool played = false;
    if (frontend && g_bShowWinLoseSequence) {
        const int track = CupTable.LocalPlayerPos > 3 ? 12 : 11;
        played = audio.playRedbook(track, track, false, false);
    } else {
        const int first = CurrentLevelInfo.RedbookStartTrack, last = CurrentLevelInfo.RedbookEndTrack;
        const bool custom =
            frontend ? FrFrontendName != "frontend" : GameSettings.Level >= LEVEL_NSHIPPED_LEVELS;
        // Shipped tracks prefer their CD range. Add-on MUSIC takes precedence.
        if (!custom)
            played = audio.playRedbook(first, last);
        std::string music = CurrentLevelInfo.Mp3;
        if (!played && !music.empty()) {
            if (music.size() > 3 && music[1] == ':')
                music = music.substr(3);
            std::replace(music.begin(), music.end(), '\\', '/');
            const auto path = std::filesystem::path(".") / music;
            if (std::filesystem::is_regular_file(path)) try {
                audio.playMusic(path.string().c_str());
                played = true;
            } catch (const std::exception& error) {
                fprintf(stderr, "[WARNING] Track music fallback: %s\n", error.what());
            }
        }
        if (!played)
            played = audio.playRedbook(first, last);
    }
    if (!played)
        audio.stopMusic();
    audio.pauseMusic(!RegistrySettings.MusicOn);
}
