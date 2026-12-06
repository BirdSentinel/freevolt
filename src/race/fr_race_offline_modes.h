#pragma once
#include "ui/fr_ui_state_engine.h"
class COfflineModeStateEngine : public CUIStateEngine {
  public:
    HRESULT Process() override;
    WCHAR* DebugGetName() override {
        return L"OfflineRaceMode";
    }
};
extern COfflineModeStateEngine g_OfflineModeStateEngine;
class COfflineCupStateEngine : public CUIStateEngine {
  public:
    HRESULT Process() override;
    WCHAR* DebugGetName() override {
        return L"OfflineCup";
    }
};
extern COfflineCupStateEngine g_OfflineCupStateEngine;

extern long FrSingleSameCar, FrSingleBotRating;
class CSingleRaceSettingsStateEngine : public CUIStateEngine {
public:
    HRESULT Process() override;
    WCHAR* DebugGetName() override { return L"SingleRaceSettings"; }
};
extern CSingleRaceSettingsStateEngine g_SingleRaceSettingsStateEngine;
