//-----------------------------------------------------------------------------
// File: fr_input_gamepad.h
//
// Desc: Input functions for engine controllers.
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_INPUT_GAMEPAD_H
#define FR_INPUT_GAMEPAD_H

#include "platform/fr_platform_sdk_compat.h"

//-----------------------------------------------------------------------------
// Menu input enum
//-----------------------------------------------------------------------------
enum MenuInputType {
    MENU_INPUT_CODE_NONE = -1,

    MENU_INPUT_CODE_UP = 0,
    MENU_INPUT_CODE_DOWN,
    MENU_INPUT_CODE_LEFT,
    MENU_INPUT_CODE_RIGHT,

    MENU_INPUT_CODE_BACK_BUTTON,
    MENU_INPUT_CODE_START_BUTTON,

    MENU_INPUT_CODE_A_BUTTON,
    MENU_INPUT_CODE_B_BUTTON,
    MENU_INPUT_CODE_X_BUTTON,
    MENU_INPUT_CODE_Y_BUTTON,
    MENU_INPUT_CODE_BLACK_BUTTON,
    MENU_INPUT_CODE_WHITE_BUTTON,
    MENU_INPUT_CODE_LEFT_TRIGGER,
    MENU_INPUT_CODE_RIGHT_TRIGGER,

    MENU_INPUT_CODE_NUM_INPUT_TYPES
};

// Time values for repeating input
#define MENU_INPUT_CODE_REPEAT_1ST_DELAY 0.5f
#define MENU_INPUT_CODE_REPEAT_NEXT_DELAY 0.1f

//-----------------------------------------------------------------------------
// Controller types
//-----------------------------------------------------------------------------
enum {
    MENU_INPUT_CODE_CONTROLLER_UNSUPPORTED = 0, // Unsupported controller type
    MENU_INPUT_CODE_CONTROLLER_GAMEPAD,         // Controller is a gamepad
    MENU_INPUT_CODE_CONTROLLER_ARCADESTICK,     // Controller is an arcade stick
    MENU_INPUT_CODE_CONTROLLER_WHEEL,           // Controller is a steering wheel
};

//-----------------------------------------------------------------------------
// Name: struct GamepadState
// Desc: Structure for input controllers (gamepads, steering wheels, etc.)
//-----------------------------------------------------------------------------
struct MENU_INPUT_CODE_CONTROLLER {
    // Note that the first part of this structure mimics the XINPUT_STATE
    // structure so that we can conveniently call:
    //    XInputGetState( hDevice, &controller );

    DWORD dwPacketNumber;   // Input packet number
    WORD wButtons;          // Current state of the digital buttons
    BYTE bAnalogButtons[8]; // Current state of the analog buttons
    SHORT sThumbLX;         // Current state of the thumbsticks
    SHORT sThumbLY;
    SHORT sThumbRX;
    SHORT sThumbRY;

    // Thumb stick values converted to range [-1,+1]
    FLOAT fX1;
    FLOAT fY1;
    FLOAT fX2;
    FLOAT fY2;

    // State of buttons tracked since last poll
    WORD wLastButtons;
    BOOL bLastAnalogButtons[8];
    WORD wPressedButtons;
    BOOL bPressedAnalogButtons[8];

    // Translation of input as a menu input event
    DWORD dwMenuInput;
    DWORD dwLastMenuInput;
    FLOAT fTimeUntilRepeat;

    /*
        // Rumble properties
        XINPUT_RUMBLE   Rumble;
        XINPUT_FEEDBACK Feedback;
    */

    // Device properties
    XINPUT_CAPABILITIES caps; // Capability bits of the device
    HANDLE hDevice;           // Device handle
    DWORD dwDeviceType;       // Whether this a gamepad or wheel

    /*
        // Flags for whether gamepad was just inserted or removed
        BOOL       bInserted;
        BOOL       bRemoved;
    */
};

// Global variable containing state for all controllers (max of 4)
extern MENU_INPUT_CODE_CONTROLLER g_Controllers[4];

// Global flag that indicates whether any input occured on any gamepad
extern BOOL g_bAnyButtonPressed;

// Global flag to control thumbstick behavior
extern BOOL g_bMapThumbstickToDpadControls;

// Function prototypes
HRESULT GamepadInput_InitControllers();
HRESULT GamepadInput_ReadControllers();
void GamepadInput_GetInput();

#endif // FR_INPUT_GAMEPAD_H
