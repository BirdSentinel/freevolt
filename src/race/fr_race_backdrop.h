#pragma once
// Menu background ("Frontend" option): a frontend scene, or an AI race shown behind the menus.
#include <string>

enum {
    FR_BACKDROP_FRONTEND,        // the chosen frontend scene
    FR_BACKDROP_RANDOM_FRONTEND, // a random frontend scene, picked at every start
    FR_BACKDROP_TRACK,           // an endless AI race on the chosen track
    FR_BACKDROP_RANDOM_TRACK,    // an endless AI race on a random track
    FR_BACKDROP_MODES
};

extern long FrBackdropMode;            // persisted
extern std::string FrBackdropTrack;    // persisted level szName for FR_BACKDROP_TRACK
extern long FrBackdropMirror, FrBackdropReverse; // persisted
extern long FrSelectingBackdropTrack;  // track selector is choosing the background track
extern long FrBackdropRacing;          // a background race is loaded and owns the world
extern long FrBackdropKeepMenus;       // race load/unload must leave the menu state alone

const wchar_t* FrBackdropModeName(long mode);
const wchar_t* FrBackdropTrackLabel();
const wchar_t* FrBackdropFrontendLabel();
bool FrBackdropWantsRace();
// Identifies what is currently shown; a reload is needed when it changes.
std::string FrBackdropKey();
extern std::string FrBackdropLoadedKey;
// Pick the frontend scene for the frontend modes (random mode picks a new one when asked).
void FrResolveBackdropFrontend(bool pickNewRandom);
bool FrResolvePodiumFrontend();

void FrBeginBackdropTrackSelection();
void FrFinishBackdropTrackSelection();

// Stashes the menu's GameSettings and prepares StartData/GameSettings for the background race.
void FrPrepareBackdropRace();
// After FrLoadRace: no countdown, endless laps, replay-like camera. Restores menu GameSettings.
void FrStartBackdropRace();
// The simulation and the menus each see their own GameSettings while a background race runs.
void FrBackdropUseRaceSettings();
void FrBackdropUseMenuSettings();
void FrUpdateBackdropCamera();
void FrDrawBackdropRace();
float FrBackdropCameraCutGap();
