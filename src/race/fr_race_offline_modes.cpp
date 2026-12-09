#include "system/fr_system_content.h"
#include <vector>
#include "race/fr_custom_championship.h"
#include "vehicle/fr_vehicle_catalogue.h"
#include <algorithm>
#include "system/fr_system_engine_headers.h"
#include "race/fr_race_offline_modes.h"
#include "race/fr_race_boat.h"
#include "race/fr_race_progression.h"
#include "ui/fr_ui_menu_text.h"
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_menu_draw.h"
#include "ui/fr_ui_text.h"
#include "vehicle/fr_vehicle_options.h"
// Desktop bindings for the original SelectRaceMode/SelectCup menus. Drawing,
// input translation, navigation sounds and camera movement use the engine UI.
COfflineModeStateEngine g_OfflineModeStateEngine;
COfflineCupStateEngine g_OfflineCupStateEngine;
static const long modes[] = {GAMETYPE_SINGLE, GAMETYPE_CHAMPIONSHIP, GAMETYPE_TRIAL,
                             GAMETYPE_PRACTICE, GAMETYPE_TRAINING, GAMETYPE_CLOCKWORK,
                             FR_MENU_MODE_BOAT};
static std::vector<long> visibleModes, visibleCups;
static void CreateModes(FrMenuHeader* h, MENU*) {
    const long labels[] = {TEXT_SINGLERACE, TEXT_CHAMPIONSHIP, TEXT_TIMETRIAL,
                           TEXT_PRACTICE, TEXT_TRAINING, TEXT_CLOCKWORKRACE};
    visibleModes.clear();
    for (int i=0; i<6; ++i) if (FrModeInstalled(modes[i]) &&
        (i!=5 || !FrStockContentComplete || FrTrainingCompleted() || Version==VERSION_DEV)) {
        visibleModes.push_back(modes[i]); h->AddMenuItem(labels[i]);
    }
    if (FrModeInstalled(FR_MENU_MODE_BOAT)) {
        visibleModes.push_back(FR_MENU_MODE_BOAT); h->AddMenuItem(L"Boat Racing");
    }
}
static BOOL HandleModes(FrMenuHeader* h, DWORD input) {
    if (input == MENU_INPUT_UP)
        return SelectPreviousMenuItem(h, h->activeMenu, NULL);
    if (input == MENU_INPUT_DOWN)
        return SelectNextMenuItem(h, h->activeMenu, NULL);
    if (input == MENU_INPUT_BACK) {
        g_OfflineModeStateEngine.Return(STATEENGINE_TERMINATED);
        return TRUE;
    }
    if (input == MENU_INPUT_SELECT) {
        const long selected = visibleModes.at(h->activeMenu->CurrentItemIndex);
        // Boat Racing is a single race restricted to boats and boat tracks.
        FrBoatRacing = selected == FR_MENU_MODE_BOAT;
        GameSettings.GameType = FrBoatRacing ? GAMETYPE_SINGLE : selected;
        GameSettings.RandomCars =
            FALSE;
        // Random track picks from shipped race tracks only, never from boat tracks.
        GameSettings.RandomTrack =
            !FrBoatRacing && (GameSettings.GameType == GAMETYPE_SINGLE || GameSettings.GameType == GAMETYPE_CLOCKWORK)
                ? gTitleScreenVars.RandomTrack
                : FALSE;
        if (GameSettings.GameType == GAMETYPE_TRAINING) {
            gTrackScreenLevelNum = gTitleScreenVars.iLevelNum = FrFirstTrackForMode(GAMETYPE_TRAINING);
        }
        g_OfflineModeStateEngine.Return(STATEENGINE_COMPLETED);
        return TRUE;
    }
    return FALSE;
}
static MENU modesMenu = {
    TEXT_SELECTRACE, MENU_DEFAULT | MENU_CENTRE_X, CreateModes, HandleModes, NULL, 100, 150};
HRESULT COfflineModeStateEngine::Process() {
    if (m_State == STATEENGINE_STATE_BEGIN) {
        g_pMenuHeader->SetNextMenu(&modesMenu);
        g_pTitleScreenCamera->SetNewPos(TITLESCREEN_CAMPOS_RACE);
        m_State = 1;
    }
    g_pMenuHeader->HandleMenus();
    return S_FALSE;
}
static void CreateCups(FrMenuHeader* h, MENU*) {
    const long labels[] = {TEXT_BRONZECUP, TEXT_SILVERCUP, TEXT_GOLDCUP, TEXT_PLATINUMCUP};
    visibleCups.clear();
    for (int i=0; i<4; ++i) if (FrCupInstalled(i+1)) {
        visibleCups.push_back(i+1);
        h->AddMenuItem(labels[i], MENU_ITEM_SELECTABLE |
            ((!FrStockContentComplete || AllTracks || IsCupCompleted(i)) ? MENU_ITEM_ACTIVE : 0));
    }
    FrCustomAddSelector(h);
}
static BOOL HandleCups(FrMenuHeader* h, DWORD input) {
    if (FrCustomCycle(h, input)) return TRUE;
    if (input == MENU_INPUT_SELECT && FrCustomSelectorSelected(h)) {
        if (!FrCustomSelect()) return FALSE; gTitleScreenVars.CupType = CUSTOM_CUP;
        g_OfflineCupStateEngine.Return(STATEENGINE_COMPLETED); return TRUE;
    }
    if (input == MENU_INPUT_UP || input == MENU_INPUT_LEFT) {
        SelectPreviousMenuItem(h, h->activeMenu, NULL);
        g_pTitleScreenCamera->SetNewPos(TITLESCREEN_CAMPOS_TROPHY1 + (h->activeMenu->CurrentItemIndex < 4 ? h->activeMenu->CurrentItemIndex : 0));
        return TRUE;
    }
    if (input == MENU_INPUT_DOWN || input == MENU_INPUT_RIGHT) {
        SelectNextMenuItem(h, h->activeMenu, NULL);
        g_pTitleScreenCamera->SetNewPos(TITLESCREEN_CAMPOS_TROPHY1 + (h->activeMenu->CurrentItemIndex < 4 ? h->activeMenu->CurrentItemIndex : 0));
        return TRUE;
    }
    if (input == MENU_INPUT_BACK) {
        g_OfflineCupStateEngine.Return(STATEENGINE_TERMINATED);
        return TRUE;
    }
    if (input == MENU_INPUT_SELECT) {
        if (FrStockContentComplete && !AllTracks && !IsCupCompleted(visibleCups.at(h->activeMenu->CurrentItemIndex)-1))
            return FALSE;
        gTitleScreenVars.CupType = visibleCups.at(h->activeMenu->CurrentItemIndex);
        g_OfflineCupStateEngine.Return(STATEENGINE_COMPLETED);
        return TRUE;
    }
    return FALSE;
}
static MENU cupsMenu = {TEXT_CHOOSECUP, MENU_DEFAULT, CreateCups, HandleCups, NULL, 100, 150};
HRESULT COfflineCupStateEngine::Process() {
    if (m_State == STATEENGINE_STATE_BEGIN) {
        g_pMenuHeader->SetNextMenu(&cupsMenu);
        g_pTitleScreenCamera->SetNewPos(TITLESCREEN_CAMPOS_TROPHY1);
        m_State = 1;
    }
    g_pMenuHeader->HandleMenus();
    return S_FALSE;
}

long FrSingleSameCar = 0, FrSingleBotRating = FR_BOT_RATING_PLAYER;
CSingleRaceSettingsStateEngine g_SingleRaceSettingsStateEngine;
namespace {
int singleRows() { return FrSingleSameCar ? 6 : 7; }
void drawSingleSetting(FrMenuHeader* h, MENU* m, FrMenuItem*, int row) {
    const float y=h->m_YPos+row*(MENU_TEXT_HEIGHT+MENU_TEXT_VSKIP);
    const bool selected=row==m->CurrentItemIndex;
    if(row==singleRows()-2) return;
    WCHAR value[64]; WCHAR* label;
    if(row==singleRows()-1) {
        DrawMenuText(h->m_XPos,y,selected?MENU_TEXT_RGB_HILITE:MENU_TEXT_RGB_NORMAL,L"Continue",420);
        return;
    }
    if(row==0) { label=L"Number of Vehicles"; swprintf(value,L"%ld",gTitleScreenVars.numberOfCars); }
    else if(row==1) { label=L"Number of Laps"; swprintf(value,L"%ld",gTitleScreenVars.numberOfLaps); }
    else if(row==2) { label=L"Pickups"; wcscpy(value,gTitleScreenVars.pickUps?L"On":L"Off"); }
    else if(row==3) { label=L"Bots use player vehicle"; wcscpy(value,FrSingleSameCar?L"On":L"Off"); }
    else { label=L"Bot vehicle rating"; wcscpy(value,FrBotRatingLabel(FrSingleBotRating)); }
    DrawMenuText(h->m_XPos,y,selected?MENU_TEXT_RGB_HILITE:MENU_TEXT_RGB_NORMAL,label,255);
    DrawMenuTextWithArrows(selected,h->m_XPos+270,y,MENU_TEXT_RGB_NORMAL,value,210);
}
void layoutSingle(FrMenuHeader* h, MENU* m) {
    h->menuItemCount=short(singleRows());
    for(int i=0;i<singleRows();++i) h->menuItems[i]->ActiveFlags=i==singleRows()-2?0:MENU_ITEM_SELECTABLE|MENU_ITEM_ACTIVE|
        (i<singleRows()-2?MENU_ITEM_VALUE_SELECTOR:0);
    m->fWidth=520; m->fHeight=singleRows()*(MENU_TEXT_HEIGHT+MENU_TEXT_VSKIP);
    h->CalcMenuDimensions(m);
    h->m_XSize=h->m_DestXSize; h->m_YSize=h->m_DestYSize;
}
void createSingle(FrMenuHeader* h, MENU* m) {
    for(int i=0;i<7;++i) { h->AddMenuItem(L" "); h->menuItems[i]->DrawFunc=drawSingleSetting; }
    m->CurrentItemIndex=singleRows()-1;
    layoutSingle(h,m);
}
BOOL inputSingle(FrMenuHeader* h,DWORD input) {
    if(input==MENU_INPUT_BACK) { g_SingleRaceSettingsStateEngine.Return(STATEENGINE_TERMINATED); return TRUE; }
    if(input==MENU_INPUT_UP) return SelectPreviousMenuItem(h,h->activeMenu,nullptr);
    if(input==MENU_INPUT_DOWN) return SelectNextMenuItem(h,h->activeMenu,nullptr);
    if(input!=MENU_INPUT_LEFT && input!=MENU_INPUT_RIGHT && input!=MENU_INPUT_SELECT) return FALSE;
    const int row=h->activeMenu->CurrentItemIndex, step=input==MENU_INPUT_LEFT?-1:1;
    if(row==singleRows()-1) {
        if(input!=MENU_INPUT_SELECT) return FALSE;
        g_SingleRaceSettingsStateEngine.Return(STATEENGINE_COMPLETED); return TRUE;
    }
    if(row==0) gTitleScreenVars.numberOfCars=std::clamp(gTitleScreenVars.numberOfCars+step,2L,long(MAX_RACE_CARS));
    if(row==1) gTitleScreenVars.numberOfLaps=std::clamp(gTitleScreenVars.numberOfLaps+step,long(MIN_RACE_LAPS),long(MAX_RACE_LAPS));
    if(row==2) gTitleScreenVars.pickUps=!gTitleScreenVars.pickUps;
    if(row==3) { FrSingleSameCar=!FrSingleSameCar; layoutSingle(h,h->activeMenu); }
    if(row==4 && !FrSingleSameCar) {
        FrSingleBotRating=FrCycleBotRating(FrSingleBotRating,step);
    }
    return TRUE;
}
MENU singleSettings={ (intptr_t)L"Race Settings", MENU_DEFAULT|MENU_CENTRE_X,createSingle,inputSingle,nullptr,100,150 };
}
HRESULT CSingleRaceSettingsStateEngine::Process() {
    if(m_State==STATEENGINE_STATE_BEGIN) {
        g_pMenuHeader->SetNextMenu(&singleSettings);
        g_pTitleScreenCamera->SetNewPos(TITLESCREEN_CAMPOS_TRACK_SELECT);
        m_State=1;
    }
    g_pMenuHeader->HandleMenus(); return S_FALSE;
}
