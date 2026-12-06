#pragma once
extern long FrRouteGuideEnabled;
extern long FrRouteGuideColor;
constexpr long FrRouteGuideColorCount = 6;
extern long FrHudColor;
constexpr long FrHudColorCount = FrRouteGuideColorCount + 1;
unsigned FrHudRgb();
unsigned FrSplitHudRgb(int playerIndex);
void FrDrawRouteGuide();
void FrResetRouteGuide();
void FrCheckRouteGuideStability();
class FrMenuHeader;
struct FrMenuItem;
int FrIsRouteGuideSetting(const FrMenuItem* item);
int FrIsSplitHudSetting(const FrMenuItem* item);
void FrAddRouteGuideSettings(FrMenuHeader* menu);
void FrAddSplitLayoutSetting(FrMenuHeader* menu);
int FrHandleRouteGuideSettings(FrMenuHeader* menu, unsigned long input);
