#include "system/fr_system_engine_headers.h"
#include "render/fr_render_pipeline.h"
char gGazzasAICar = FALSE, gGazzasOvertake = FALSE, gGazzasRouteChoice = FALSE;
int giGazzaForceRoute = LONG_MAX;
long ModifiedCarInfo = FALSE, ReplayMode = FALSE, LEV_StartGrid = 0;
FrVector3 LEV_StartPos{}, *LEV_LevelFieldPos = nullptr;
FrMatrix3* LEV_LevelFieldMat = nullptr;
REAL LEV_StartRot = 0;
unsigned long CountdownTime = 0, NPhysicsLoops = 0, TotalRacePhysicsTime = 0;
long OilSlickCount = 0;
OILSLICK_LIST OilSlickList[OILSLICK_LIST_MAX]{};
long FadeEffect = FADE_UP_DONE;
REAL FadeTime = 1;
// No transport is instantiated in this offline build.
void SendHonka() {}
void SendTargetStatus(unsigned long, long) {}
void SendWeaponNew(FrVector3*, FrMatrix3*, unsigned long, long, unsigned short) {}
unsigned short GetGlobalID(unsigned long) {
    return INVALID_GLOBAL_ID;
}
void CRD_ReplayInput(FrPlayer* player);
void CRD_TitleScreenTraining(FrPlayer* player);
void FrReadRaceControl(FrPlayer* player);
void CRD_InitPlayerControl(FrPlayer* player, CTRL_TYPE type) {
    // Car selection previews have no input; the three Dinky cars use engine training control.
    assert(type == CTRL_TYPE_REPLAY || type == CTRL_TYPE_LOCAL || type == CTRL_TYPE_NONE ||
           type == CTRL_TYPE_CPU_AI || type == CTRL_TYPE_TS_TRAINING);
    player->controlHandler = type == CTRL_TYPE_REPLAY        ? (CTRL_HANDLER)CRD_ReplayInput
                             : type == CTRL_TYPE_TS_TRAINING ? (CTRL_HANDLER)CRD_TitleScreenTraining
                             : type == CTRL_TYPE_LOCAL       ? (CTRL_HANDLER)FrReadRaceControl
                                                             : NULL;
    CON_InitControls(&player->controls);
}
void SetFadeEffect(long effect) {
    FadeEffect = effect;

    switch (effect) {
        case FADE_UP:
            FadeTime = 0.0f;
            break;

        case FADE_DOWN:
            FadeTime = 1.0f;
            break;
    }
}
long GetFadeEffect(void) {
    return FadeEffect;
}
