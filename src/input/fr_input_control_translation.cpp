// Shared gamepad input translation. Only device polling,
// engine analog-button indices, and the offline sign-in guard are adapted.
#include "input/fr_input_desktop.h"
#include "input/fr_input_gamepad.h"
#include "platform/fr_platform_sdl_platform.h"
#include <chrono>
extern FLOAT TimeStep;
BOOL g_bAnyButtonPressed = FALSE;
BOOL g_bMapThumbstickToDpadControls = TRUE;
const FLOAT MENU_INPUT_CODE_DEADZONE = .24f;
VOID FrTranslateControllerInputs() {
    // Clear the global flag that indicates whether any input occured on any
    // gamepad
    g_bAnyButtonPressed = FALSE;

    // Read input from the controller
    // Device polling is performed by FVReadDesktopControllers before this call.

    for (DWORD i = 0; i < 4; i++) {
        // Offline desktop build: no online controller ownership.
        // Convenient access to the i'th controller
        MENU_INPUT_CODE_CONTROLLER* pController = &g_Controllers[i];

        // Determine menu input
        long input = MENU_INPUT_CODE_NONE;

        if (g_bMapThumbstickToDpadControls) {
            // Use gamepad left thumbstick to mimic DPad
            if (pController->dwDeviceType == MENU_INPUT_CODE_CONTROLLER_GAMEPAD) {
                // Check thumbstick values for menu input
                if (pController->fY1 > +MENU_INPUT_CODE_DEADZONE)
                    input = MENU_INPUT_CODE_UP;
                if (pController->fY1 < -MENU_INPUT_CODE_DEADZONE)
                    input = MENU_INPUT_CODE_DOWN;
                if (pController->fX1 < -MENU_INPUT_CODE_DEADZONE)
                    input = MENU_INPUT_CODE_LEFT;
                if (pController->fX1 > +MENU_INPUT_CODE_DEADZONE)
                    input = MENU_INPUT_CODE_RIGHT;
            }

            // Use steering wheel to mimic DPad
            if (pController->dwDeviceType == MENU_INPUT_CODE_CONTROLLER_WHEEL) {
                // Check wheel values for menu input
                if (pController->fX1 < -MENU_INPUT_CODE_DEADZONE)
                    input = MENU_INPUT_CODE_UP;
                if (pController->fX1 > +MENU_INPUT_CODE_DEADZONE)
                    input = MENU_INPUT_CODE_DOWN;
            }
        }

        // Check DPAD values for menu input
        if (pController->wButtons & XINPUT_GAMEPAD_DPAD_UP)
            input = MENU_INPUT_CODE_UP;
        if (pController->wButtons & XINPUT_GAMEPAD_DPAD_DOWN)
            input = MENU_INPUT_CODE_DOWN;
        if (pController->wButtons & XINPUT_GAMEPAD_DPAD_LEFT)
            input = MENU_INPUT_CODE_LEFT;
        if (pController->wButtons & XINPUT_GAMEPAD_DPAD_RIGHT)
            input = MENU_INPUT_CODE_RIGHT;

        // Check other buttons
        if (pController->bAnalogButtons[FV_GAMEPAD_LEFT_TRIGGER] > 30)
            input = MENU_INPUT_CODE_LEFT_TRIGGER;
        if (pController->bAnalogButtons[FV_GAMEPAD_RIGHT_TRIGGER] > 30)
            input = MENU_INPUT_CODE_RIGHT_TRIGGER;
        if (pController->bAnalogButtons[FV_GAMEPAD_WHITE] > 30)
            input = MENU_INPUT_CODE_WHITE_BUTTON;
        if (pController->bAnalogButtons[FV_GAMEPAD_BLACK] > 30)
            input = MENU_INPUT_CODE_BLACK_BUTTON;
        if (pController->bAnalogButtons[FV_GAMEPAD_X] > 30)
            input = MENU_INPUT_CODE_X_BUTTON;
        if (pController->bAnalogButtons[FV_GAMEPAD_Y] > 30)
            input = MENU_INPUT_CODE_Y_BUTTON;
        if (pController->bAnalogButtons[FV_GAMEPAD_B] > 30)
            input = MENU_INPUT_CODE_B_BUTTON;
        if (pController->bAnalogButtons[FV_GAMEPAD_A] > 30)
            input = MENU_INPUT_CODE_A_BUTTON;

        // Check START and BACK buttons
        if (pController->wButtons & XINPUT_GAMEPAD_START)
            input = MENU_INPUT_CODE_START_BUTTON;
        if (pController->wButtons & XINPUT_GAMEPAD_BACK)
            input = MENU_INPUT_CODE_BACK_BUTTON;

        static std::chrono::steady_clock::time_point heldSince[4];
        const auto now = std::chrono::steady_clock::now();
        const bool fastRepeat = FrVideoCustomFpsActive() &&
            (input == MENU_INPUT_CODE_LEFT || input == MENU_INPUT_CODE_RIGHT);
        if (!fastRepeat || input != pController->dwLastMenuInput)
            heldSince[i] = now;
        const float heldSeconds = std::chrono::duration<float>(now - heldSince[i]).count();
        const float repeatDelay = fastRepeat && heldSeconds >= 1.5f ? .01f :
                                  fastRepeat && heldSeconds >= .75f ? .03f : MENU_INPUT_CODE_REPEAT_NEXT_DELAY;
        switch (input) {
            // Handle buttons that have auto-repeat
            case MENU_INPUT_CODE_UP:
            case MENU_INPUT_CODE_DOWN:
            case MENU_INPUT_CODE_LEFT:
            case MENU_INPUT_CODE_RIGHT: {
                if (input != pController->dwLastMenuInput) {
                    // If a button was pressed since last time, report it
                    pController->dwLastMenuInput = input;
                    pController->fTimeUntilRepeat = MENU_INPUT_CODE_REPEAT_1ST_DELAY;
                    pController->dwMenuInput = input;
                } else if (input == MENU_INPUT_CODE_NONE) {
                    // No input to report
                    pController->fTimeUntilRepeat = 0.0f;
                    pController->dwMenuInput = MENU_INPUT_CODE_NONE;
                } else {
                    // Countdown the repeat timer
                    pController->fTimeUntilRepeat -= TimeStep;

                    if (pController->fTimeUntilRepeat < 0.0f) {
                        // Button is held down long enough, so repeat it
                        pController->fTimeUntilRepeat += repeatDelay;
                        pController->dwMenuInput = input;
                    } else {
                        // Button is held down, but not long enough to repeat yet
                        pController->dwMenuInput = MENU_INPUT_CODE_NONE;
                    }
                }
                break;
            }

            // Handle non-repeating buttons
            default: {
                if (input != pController->dwLastMenuInput) {
                    // If a button was pressed since last time, report it
                    pController->dwLastMenuInput = input;
                    pController->dwMenuInput = input;
                } else {
                    // Either there's no input, or the button did not change
                    // (i.e. the button is held down) so don't report it
                    pController->dwMenuInput = MENU_INPUT_CODE_NONE;
                }
                break;
            }
        }

        // If any input occurred on any joystick, set a global flag
        if (input != MENU_INPUT_CODE_NONE)
            g_bAnyButtonPressed = TRUE;
    }
}
