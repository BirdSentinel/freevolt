#pragma once

// Preserve the recovered behavior unless the player explicitly disables it.
inline long FrYawSteeringEnabled = 1;

class FrMenuHeader;
struct FrMenuItem;
void FrAddYawSteeringSetting(FrMenuHeader* menu);
int FrIsYawSteeringSetting(const FrMenuItem* item);
int FrHandleYawSteeringSetting(FrMenuHeader* menu, unsigned long input);
