// should remove this file when the app can use gamepad input
//-----------------------------------------------------------------------------
// File: fr_input_device.h
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_INPUT_DEVICE_H
#define FR_INPUT_DEVICE_H
//// macros
//
// #define MAX_JOYSTICKS 4
// #define MAX_AXIS 6
// #define MAX_BUTTONS 16
//$END_REMOVAL
#include "input/fr_input_gamepad.h" //

// - might actually want some of this code, depending on how we implement vibration
/* $REMOVED
// Force feedback types
enum
{
    FORCEFEEDBACK_ConstantForce = 0x0001,
    FORCEFEEDBACK_RampForce     = 0x0002,
    FORCEFEEDBACK_Square        = 0x0004,
    FORCEFEEDBACK_Sine          = 0x0008,
    FORCEFEEDBACK_Triangle      = 0x0010,
    FORCEFEEDBACK_SawtoothUp    = 0x0020,
    FORCEFEEDBACK_SawtoothDown  = 0x0040,
    FORCEFEEDBACK_Spring        = 0x0080,
    FORCEFEEDBACK_Damper        = 0x0100,
    FORCEFEEDBACK_Inertia       = 0x0200,
    FORCEFEEDBACK_Friction      = 0x0400,
    FORCEFEEDBACK_CustomForce   = 0x0800,
};

// Force feedback structure
typedef struct s_ForceFeedback
{
    long                flags;      // Flags

    IDirectInputEffect* pVibration;
    IDirectInputEffect* pConstant;
    IDirectInputEffect* pSpring;
    IDirectInputEffect* pFriction;

    REAL                durVibration;

} t_ForceFeedback;
$END_REMOVAL */
// typedef struct {
//     IDirectInputDevice2 *Device;
//     long AxisNum, ButtonNum;
//     long AxisDisable[MAX_AXIS];
//     DWORD AxisID[MAX_AXIS];
//     DWORD AxisIndex[MAX_AXIS];
//     char AxisName[MAX_AXIS][MAX_PATH];
//     char ButtonName[MAX_BUTTONS][MAX_PATH];
//     char Name[MAX_PATH];
//     DIDEVCAPS Caps;
//
//     t_ForceFeedback forceFeedback; // - might actually want this var, depending on how we implement
//     vibration
//
// } JOYSTICK;
//$END_REMOVAL
// enum {
//     X_AXIS,
//     Y_AXIS,
//     Z_AXIS,
//     ROTX_AXIS,
//     ROTY_AXIS,
//     ROTZ_AXIS,
// };
//
//// prototypes
//
// extern long InitInput(void);  // used to take a param "HINSTANCE hThisInst"
////$REMOVEDextern BOOL CALLBACK EnumJoystickCallback(DIDEVICEINSTANCE *inst, void *user);
////$REMOVEDextern BOOL CALLBACK EnumObjectsCallback(DIDEVICEOBJECTINSTANCE *inst, void *user);
////$REMOVEDextern BOOL CALLBACK EnumEffectsCallback(DIDEVICEOBJECTINSTANCE *pdei, void *user);
////$REMOVEDextern void SetAxisProperties(long axis, long dz, long sat);
// extern void KillInput(void);
// extern void FlushKeyboard(void);
// extern void ReadKeyboard(void);
// extern void ReadMouse(void);
////$REMOVEDextern void SetMouseExclusive(long flag);
//$END_REMOVAL(mwetzel)
extern void ReadJoystick(void);
extern unsigned char GetKeyPress(void);

// - might actually want some of this code, depending on how we implement vibration
// extern HRESULT InitForceFeedbackJoystick(JOYSTICK* pJoy);
// extern HRESULT FreeForceFeedbackJoystick(JOYSTICK* pJoy);
// extern void SetSafeAllJoyForces(void);
// extern void SetSafeJoyForces(JOYSTICK* pJoy);
// extern HRESULT SetJoyVibration(JOYSTICK* pJoy, int force, float pan, int period, int duration);
// extern void SetJoyConstant(JOYSTICK* pJoy, REAL force, REAL dur);
// extern void SetJoyFriction(JOYSTICK* pJoy, REAL friction);
//$END_REMOVAL

// globals

extern char Keys[256];
extern char LastKeys[256];
extern long JoystickNum;
extern DIJOYSTATE JoystickState, LastJoystickState;

#endif // FR_INPUT_DEVICE_H
