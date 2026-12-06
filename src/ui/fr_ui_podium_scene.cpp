#include "race/fr_race_split_screen.h"
#include <stdexcept>
#include "race/fr_race_backdrop.h"
#include "system/fr_system_engine_headers.h"
#include "ui/fr_ui_scene_objects.h"
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_state_engine.h"
#include "ui/fr_ui_top_level_menu.h"
#include "ui/fr_ui_podium.h"
#include "object/fr_object_instances.h"
#include "race/fr_race_replay.h"
#include "level/fr_level_multiplayer_catalogue.h"
void FrReleaseScenePhysics();
void FrBeginPodium() {
    GameSettings.Paws = FALSE;
    RPL_RecordReplay = FALSE;
    void FrRegisterRaceObjects();
    FrRegisterRaceObjects();
    // Scene loading owns world/instance collision. Never replace a custom
    // frontend's instances or grids with those from the shipped frontend.
    while (PLR_PlayerHead)
        PLR_KillPlayer(PLR_PlayerHead);
    PLR_InitPlayers(); // Restore original slot order before populating the podium.
    PLR_LocalPlayer = nullptr;
    for (int i = 0; i < ((CupTable.LocalPlayerPos <= 3 || FrSplitInput.active) ? 3 : 4); ++i) {
        PLAYER_START_DATA start{};
        start.PlayerType = PLAYER_DISPLAY;
        start.CtrlType = CTRL_TYPE_NONE;
        start.CarType = CupTable.WinLoseCarType[i];
        int sourceSlot = i < 3 ? int(CupTable.PlayerOrder[i].PlayerSlot) : 0;
        if (!CupTable.CupCompleted && !FrSplitInput.active && i < 3) {
            for (int j = 0; j < StartData.PlayerNum && j < DEFAULT_RACE_CARS; ++j)
                if (CupTable.Player[j].FinishPos[CupTable.RaceNum] == i &&
                    CupTable.Player[j].CarType == start.CarType)
                    sourceSlot = int(CupTable.Player[j].PlayerSlot);
        }
        const char* name = sourceSlot >= 0 && sourceSlot < StartData.PlayerNum
            ? StartData.PlayerData[sourceSlot].Name : CarInfo[start.CarType].Name;
        strncpy(start.Name, name, MAX_PLAYER_NAME - 1);
        if (FrSplitInput.active) {
            const int rank = i < StartData.PlayerNum ? i : 0;
            start.SkinNum = StartData.PlayerData[CupTable.PlayerOrder[rank].PlayerSlot].SkinNum;
        }
        start.GridNum = i;
        InitOneStartingPlayer(&start);
    }
    for (int i = 0; i < 3; ++i) {
        char path[128];
        sprintf(path, "gfx/fxpage%d.bmp", i + 1);
        LoadTextureClever(path, TPAGE_FX1 + i, 256, 256, 0, 1, FALSE);
    }
    g_pActiveStateEngine = nullptr;
    g_pMenuHeader->ClearMenuHeader();
    InitPodiumVars();
    SetCameraFreedom(g_pTitleScreenCamera->m_pCamera, nullptr, 0);
    g_pTitleScreenCamera->m_pOldCamPos = nullptr;
    g_pTitleScreenCamera->SetMoveTime(TS_CAMERA_MOVE_TIME);
    g_pTitleScreenCamera->SetInitalPos(TITLESCREEN_CAMPOS_PODIUMSTART);
    g_pTitleScreenCamera->SetNewPos(TITLESCREEN_CAMPOS_PODIUM);
    g_pTitleScreenCamera->m_fTimer = -.5f;
}
void FrEndPodium() {
    g_bShowWinLoseSequence = FALSE;
    FrFreeFrontendObjects();
    FrReleaseScenePhysics();
    FrLoadFrontendObjects();
    for (int i = 0; i < 3; ++i) {
        char path[128];
        sprintf(path, "cars/misc/carbox%d.bmp", i + 1);
        LoadTextureClever(path, TPAGE_FX1 + i, 256, 256, 0, 1, FALSE);
    }
    g_pTitleScreenCamera->SetInitalPos(TITLESCREEN_CAMPOS_START);
    g_pTitleScreenCamera->SetNewPos(TITLESCREEN_CAMPOS_RACE);
    g_TopLevelMenuStateEngine.MakeActive(nullptr);
    FrSplitReturnFrontend();
    SetFadeEffect(FADE_UP);
    void FrPlayFrontendMusic();
    FrPlayFrontendMusic();
    if (FrBackdropWantsRace())
        FrFrontendReload = TRUE;
}
void FrCheckPodium() {
    long rendered = 0;
    for (auto* p = PLR_PlayerHead; p; p = p->next) {
        if (p->car.CarType != CupTable.WinLoseCarType[p->Slot])
            throw std::runtime_error("Podium car order differs from cup results");
        rendered += p->car.Rendered;
        if (p->Slot < 3 && p->Slot >= 3 - PodiumVars.CarDropCount &&
            (p->car.Body->Centre.Pos.v[Y] < PodiumCarDropPos[p->Slot].v[Y] - 500.f ||
             p->car.Body->Centre.Pos.v[Y] > PodiumCarDropPos[p->Slot].v[Y] + 2000.f))
            throw std::runtime_error("Podium car escaped its stage vertically");
        printf("PODIUM car %ld pos %.1f %.1f %.1f rendered %ld\n", p->Slot, p->car.Body->Centre.Pos.v[0],
               p->car.Body->Centre.Pos.v[1], p->car.Body->Centre.Pos.v[2], p->car.Rendered);
    }
    if (!rendered || !COL_NWorldCollPolys)
        throw std::runtime_error("Podium cars or instance collision missing");
}
