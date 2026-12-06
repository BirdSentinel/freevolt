#pragma once
#pragma push_macro("bool")
#undef bool
#include <cstdint>
// Device identity is stable across SDL enumeration order changes. Zero is keyboard.
struct FrSplitInputState {
    bool active = false, joining = false, racing = false;
    bool carCollisions = true;
    int carRating = -1; // Same exact rating filter as online; -1 means Any.
    int count = 0, owner = 0;
    int64_t devices[4] = {-1, -1, -1, -1};
    bool connected[4] = {};
};
inline FrSplitInputState FrSplitInput;
inline long FrSplitVertical = 0; // Two players only: 0 top/bottom, 1 left/right.
inline long FrSplitHudLayout = 0; // Two horizontal views: 0 full width, 1 centered 16:9, 2 centered 4:3.
// Only set while drawing one player's viewport; shared screens use default cyan.
inline int FrSplitHudPlayer = -1;
struct CameraStruct;
// Valid only while FrSplitInput.racing; each local viewport is an audio listener.
inline CameraStruct* FrSplitAudioCameras[4]{};
long FrSplitNameKeyboardActive();
void FrSplitNameChar(unsigned ch);
void FrOpenMultiplayerMenu();
void FrSplitPrepareRace();
void FrSplitRaceLoaded();
void FrSplitUpdate();
void FrSplitUpdateCameras();
void FrSplitReturnFrontend();
void FrSplitDrawViews();
inline void FrSplitJoin(int64_t device) {
    if (!FrSplitInput.active) return;
    for (int i = 0; i < FrSplitInput.count; ++i)
        if (FrSplitInput.devices[i] == device) return;
    for (int i = 0; i < FrSplitInput.count; ++i)
        if (FrSplitInput.devices[i] > 0 && !FrSplitInput.connected[i]) {
            FrSplitInput.devices[i] = device; FrSplitInput.connected[i] = true; return;
        }
    if (!FrSplitInput.joining || FrSplitInput.count == 4) return;
    FrSplitInput.devices[FrSplitInput.count++] = device;
    FrSplitInput.connected[FrSplitInput.count - 1] = true;
}
struct PlayerStruct;
int FrSplitPlayerIndex(const PlayerStruct* player);
long FrSplitCarAllowed(int car);
#pragma pop_macro("bool")

long FrSplitLobbyVisible();

long FrSplitChampionshipTableVisible();

long FrSplitStuntActive();
long FrSplitStuntResultsVisible();
long FrSplitRaceResultsVisible();
long FrSplitStuntHasStar(const PlayerStruct*, long);
long FrSplitStuntScore(const PlayerStruct*);
long FrSplitStuntSeconds();
long FrSplitStuntMilliseconds();
float FrSplitStuntStarAge(const PlayerStruct* player, long id, float velocity[3]);
long FrSplitResultsCanContinue();
long FrSplitStuntRank(const PlayerStruct*);
void FrSplitCollectStar(PlayerStruct*, long);
void FrSplitGhostFinished(PlayerStruct*);
