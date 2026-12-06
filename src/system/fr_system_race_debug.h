#pragma once
#include <string>
struct PlayerStruct;
long FrRaceDebugCommand(const std::string& command, long racing);
long FrDebugDrivingSuppressed();
void FrUpdateDebugMovement();
void FrApplyDebugCamera();
void FrDrawRaceDebug();
void FrResetRaceDebug();
long FrDebugBotRemoved(int slot);
long FrDebugIsBot(int slot);
PlayerStruct* FrDebugAddBot(int car, int slot = -1);
void FrDebugRemoveBot(int slot);
int FrDebugBotRoute(int slot, float* points);
void FrDebugSetBotRoute(int slot, int count, const float* points);
