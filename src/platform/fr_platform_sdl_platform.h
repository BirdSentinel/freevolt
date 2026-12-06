#pragma once
// Plain ABI so the original engine's legacy bool macro cannot change signatures.
void* FrCreateDesktopWindow(long interactive, int launchWidth = 0, int launchHeight = 0);
long FrPumpDesktopEvents();
void FrRequestDesktopQuit();
void FrDestroyDesktopWindow();
void FrDesktopPixelSize(unsigned& width, unsigned& height);
enum {
    FV_DISPLAY_RENDERER, FV_DISPLAY_WINDOW_MODE, FV_DISPLAY_RESOLUTION,
    FV_DISPLAY_VSYNC, FV_DISPLAY_FPS_COUNTER, FV_DISPLAY_AA, FV_DISPLAY_FILTER,
    FV_DISPLAY_FPS_LIMIT, FV_DISPLAY_CUSTOM_FPS, FV_DISPLAY_SETTING_COUNT
};
long FrDesktopFpsLimit(); // Zero means unlimited.
long FrDesktopCustomFps();
long FrVideoCustomFpsActive();
void FrLimitDesktopFrame();
void FrChangeDisplaySetting(long row, long direction);
const wchar_t* FrDisplaySettingLabel(long row);
enum { FV_ACTION_RIGHT_CAR = 9, FV_ACTION_STANDINGS = 10, FV_ACTION_COUNT = 11 };
const wchar_t* FrBindingLabel(long action, long gamepad);
void FrStartBinding(long action, long gamepad);
long FrBindingPending();
long FrInputSuppressed();
float FrDesktopMouseWheel(); // Vertical wheel delta in the current event-pump frame.
long FrActionKey(long action);
long FrActionButton(long action);
void FrResetBindings();
long FrDesktopVsync();
long FrDesktopShowFps();
// Renderer capabilities bound the selectable anti-aliasing/filtering modes.
void FrSetGraphicsLimits(unsigned maxSamples, float maxAnisotropy, long fxaa);
long FrDesktopMsaaSamples(); // 1 disables multisampling.
long FrDesktopFxaa();
long FrDesktopTrilinear();
float FrDesktopAnisotropy(); // 1 disables anisotropic filtering.
enum { FV_PROMPT_KEYBOARD, FV_PROMPT_XBOX, FV_PROMPT_PLAYSTATION, FV_PROMPT_STEAMDECK };
long FrActivePromptDevice();
long FrLastInputDevice(); // Actual input device, independent of the chosen icon style.
long FrPromptStyle(); // 0: automatic; 1..4: keyboard, engine, PlayStation, Steam Deck.
void FrChangePromptStyle(long direction);
const wchar_t* FrPromptStyleLabel();
unsigned FrActiveMenuGamepad(); // SDL instance ID; zero selects the keyboard.
void FrDesktopTestAction(const char* action);

long FrDesktopRenderer(); // 0 auto, 1 Vulkan, 2 OpenGL 2.0; applied next launch.
void FrSetActiveRenderer(long backend);
