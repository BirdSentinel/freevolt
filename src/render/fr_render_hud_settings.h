#pragma once

inline long FrHudScale = 100;
inline long FrHudCenter = 0;
class FrMenuHeader;
void FrAddHudSettings(FrMenuHeader* menu);
int FrHandleHudSettings(FrMenuHeader* menu, unsigned long input);

long FrHudSettingsPreviewActive();
void FrDrawFrontendHudPreview();
