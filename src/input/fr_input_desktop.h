#pragma once
#include "platform/fr_platform_engine_compat.h"
// SDL3 feeds the original engine input translation and repeat logic.
void FrReadDesktopControllers(HWND window);
void FrTranslateControllerInputs();
enum {
    FV_GAMEPAD_A,
    FV_GAMEPAD_B,
    FV_GAMEPAD_X,
    FV_GAMEPAD_Y,
    FV_GAMEPAD_BLACK,
    FV_GAMEPAD_WHITE,
    FV_GAMEPAD_LEFT_TRIGGER,
    FV_GAMEPAD_RIGHT_TRIGGER
};

void FrSetDrivingInput(long enabled);
