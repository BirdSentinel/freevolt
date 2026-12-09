#include "race/fr_race_split_screen.h"
#include "editor/fr_editor_track_ui.h"
#include "platform/fr_platform_sdl_platform.h"
#include <SDL3/SDL.h>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <stdexcept>
#include <fstream>
#include <filesystem>
#include <vector>
#include <algorithm>
#include <string>
#include <map>
#include <array>
#include <cctype>
void FrNameChar(unsigned);
long FrNameKeyboardActive();
namespace {
SDL_Window* window = nullptr;
bool textActive = false, saveSettings = false;
bool quitRequested = false;
int displayMode = 0, windowWidth = 960, windowHeight = 720;
long vsync = 0, showFps = 0;
constexpr long fpsLimits[] = {30, 60, 90, 120, 144, 165, 180, 240, 0, -1};
long fpsLimitChoice = 8, customFps = 60;
// Anti-aliasing: 0 off, 1 FXAA, 2..4 MSAA 2x/4x/8x. Texture filtering:
// 0 bilinear, 1 trilinear, 2..5 anisotropic 2x/4x/8x/16x. Automated runs
// keep these defaults; saved desktop profiles start from load()'s defaults.
long antialiasing = 0, textureFilter = 1;
// Highest selectable mode of each setting on the active GPU.
long antialiasingLimit = 4, textureFilterLimit = 5;
const wchar_t* antialiasingNames[] = {L"Off", L"FXAA", L"MSAA 2x", L"MSAA 4x", L"MSAA 8x"};
const wchar_t* textureFilterNames[] = {L"Bilinear",       L"Trilinear",      L"Anisotropic 2x",
                                       L"Anisotropic 4x", L"Anisotropic 8x", L"Anisotropic 16x"};
bool fxaaAvailable = true;
long stepSetting(long value, long direction, long limit, bool skipFxaa) {
    do
        value = (value + (direction < 0 ? limit : 1)) % (limit + 1);
    while (skipFxaa && value == 1 && limit > 1);
    return value;
}
int capture = -1;
bool capturePad = false, suppress = false;
long promptDevice = FV_PROMPT_KEYBOARD;
long promptStyle = 0;
SDL_JoystickID promptPad = 0;
std::map<SDL_JoystickID, std::array<int, SDL_GAMEPAD_AXIS_COUNT>> promptAxes;
long promptFamily(SDL_GamepadType type, Uint16 vendor, const char* name) {
    std::string n = name ? name : "";
    for (char& c : n)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    if (n.find("steam deck") != std::string::npos || n.find("steamdeck") != std::string::npos ||
        type == SDL_GAMEPAD_TYPE_STEAM)
        return FV_PROMPT_STEAMDECK;
    if (type == SDL_GAMEPAD_TYPE_PS3 || type == SDL_GAMEPAD_TYPE_PS4 || type == SDL_GAMEPAD_TYPE_PS5 ||
        vendor == 0x054c)
        return FV_PROMPT_PLAYSTATION;
    return FV_PROMPT_XBOX;
}
void promptInput(const SDL_Event& e) {
    if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
        promptDevice = FV_PROMPT_KEYBOARD;
        promptPad = 0;
    }
    SDL_JoystickID used = 0;
    if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN)
        used = e.gbutton.which;
    if (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && e.gaxis.axis < SDL_GAMEPAD_AXIS_COUNT) {
        auto& held = promptAxes[e.gaxis.which][e.gaxis.axis];
        const int direction = std::abs(int(e.gaxis.value)) > 9000 ? (e.gaxis.value > 0 ? 1 : -1) : 0;
        if (direction && direction != held)
            used = e.gaxis.which;
        if (direction || std::abs(int(e.gaxis.value)) < 8000)
            held = direction;
    }
    if (used) {
        promptPad = used;
        promptDevice = promptFamily(SDL_GetRealGamepadTypeForID(used), SDL_GetGamepadVendorForID(used),
                                    SDL_GetGamepadNameForID(used));
    }
    if (e.type == SDL_EVENT_GAMEPAD_REMOVED) {
        promptAxes.erase(e.gdevice.which);
        if (promptPad == e.gdevice.which) {
            promptPad = 0;
            promptDevice = FV_PROMPT_KEYBOARD;
        }
    }
}
const char* actionNames[] = {"Accelerate",  "Brake / reverse", "Steer left", "Steer right",
                             "Fire pickup", "Reposition",      "Horn",       "Camera",
                             "Pause",       "Flip vehicle", "Race standings"};
int keys[] = {SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_LCTRL,
              SDL_SCANCODE_R,  SDL_SCANCODE_X,    SDL_SCANCODE_C,    SDL_SCANCODE_P,     SDL_SCANCODE_HOME, SDL_SCANCODE_L};
int buttons[] = {-12,
                 -10,
                 -1,
                 -2,
                 SDL_GAMEPAD_BUTTON_SOUTH,
                 SDL_GAMEPAD_BUTTON_NORTH,
                 SDL_GAMEPAD_BUTTON_WEST,
                 SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
                 SDL_GAMEPAD_BUTTON_START,
                 SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_BACK};
std::vector<std::pair<int, int>> resolutions;
long rendererChoice = 0, initialRendererChoice = 0, activeRenderer = 1;
std::filesystem::path settingsPath = "saves/desktop.cfg";
// Preserve the original nine binding pairs and video/icon fields. New actions
// are appended so older profiles keep all their existing assignments.
void save() {
    if (!saveSettings)
        return;
    std::filesystem::create_directories(settingsPath.parent_path());
    auto temporary = settingsPath;
    temporary += ".tmp";
    std::ofstream f(temporary);
    f << displayMode << ' ' << windowWidth << ' ' << windowHeight << '\n';
    for (int i = 0; i < 9; ++i)
        f << keys[i] << ' ' << buttons[i] << '\n';
    f << vsync << '\n'
      << showFps << '\n'
      << promptStyle << '\n'
      << keys[FV_ACTION_RIGHT_CAR] << ' ' << buttons[FV_ACTION_RIGHT_CAR] << '\n'
      << antialiasing << ' ' << textureFilter << '\n'
      << keys[FV_ACTION_STANDINGS] << ' ' << buttons[FV_ACTION_STANDINGS] << '\n'
      << rendererChoice << '\n'
      << fpsLimitChoice << ' ' << customFps << '\n';
    f.close();
    if (f) {
        std::error_code ec;
        std::filesystem::rename(temporary, settingsPath, ec);
        if (ec) {
            std::filesystem::copy_file(temporary, settingsPath,
                                       std::filesystem::copy_options::overwrite_existing);
        }
    }
}
void load() {
    // A new installation starts fullscreen at the desktop's native resolution.
    // Valid saved settings below override these defaults on subsequent launches.
    rendererChoice = 0;
    fpsLimitChoice = 8;
    customFps = 60;
    displayMode = 2;
    if (const auto* desktop = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay())) {
        windowWidth = desktop->w;
        windowHeight = desktop->h;
    }
    keys[FV_ACTION_STANDINGS] = SDL_SCANCODE_L;
    buttons[FV_ACTION_STANDINGS] = SDL_GAMEPAD_BUTTON_BACK;
    promptStyle = 0;
    keys[FV_ACTION_RIGHT_CAR] = SDL_SCANCODE_HOME;
    buttons[FV_ACTION_RIGHT_CAR] = SDL_GAMEPAD_BUTTON_LEFT_SHOULDER;
    // Profiles written before these settings existed get MSAA 4x and 8x
    // anisotropic filtering; FrSetGraphicsLimits() lowers them if needed.
    antialiasing = 3;
    textureFilter = 4;
    std::ifstream f(settingsPath);
    int mode, w, h;
    if (f >> mode >> w >> h) {
        if (mode >= 0 && mode <= 2 && w >= 320 && w <= 16384 && h >= 240 && h <= 16384) {
            displayMode = mode;
            windowWidth = w;
            windowHeight = h;
        }
        for (int i = 0; i < 9; ++i) {
            int k, b;
            if (f >> k >> b && k > 0 && k < SDL_SCANCODE_COUNT && b >= -12 && b < SDL_GAMEPAD_BUTTON_COUNT) {
                keys[i] = k;
                buttons[i] = b;
            }
        }
        long sync;
        if (f >> sync)
            vsync = sync == 1;
        long fps;
        if (f >> fps)
            showFps = fps == 1;
        long style;
        if (f >> style && style >= 0 && style <= 4)
            promptStyle = style;
        int k, b;
        if (f >> k >> b && k > 0 && k < SDL_SCANCODE_COUNT && b >= -12 && b < SDL_GAMEPAD_BUTTON_COUNT) {
            keys[FV_ACTION_RIGHT_CAR] = k;
            buttons[FV_ACTION_RIGHT_CAR] = b;
        }
        long aa, filter;
        if (f >> aa >> filter && aa >= 0 && aa <= 4 && filter >= 0 && filter <= 5) {
            antialiasing = aa;
            textureFilter = filter;
        }
        if (f >> k >> b && k > 0 && k < SDL_SCANCODE_COUNT && b >= -12 && b < SDL_GAMEPAD_BUTTON_COUNT) {
            keys[FV_ACTION_STANDINGS] = k;
            buttons[FV_ACTION_STANDINGS] = b;
        }
        long renderer;
        if (f >> renderer && renderer >= 0 && renderer <= 2) rendererChoice = renderer;
        long limit, custom;
        if (f >> limit >> custom) {
            if (limit >= 0 && limit < 10) fpsLimitChoice = limit;
            customFps = std::clamp(custom, 15L, 500L);
        }
    }
}
int actualDisplayMode() {
    if (!window || !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN)) return 0;
    return SDL_GetWindowFullscreenMode(window) ? 2 : 1;
}
void apply() {
    SDL_SetWindowFullscreen(window, false);
    SDL_SetWindowFullscreenMode(window, nullptr);
    SDL_SetWindowSize(window, windowWidth, windowHeight);
    if (displayMode == 2) {
        SDL_DisplayMode mode{};
        if (SDL_GetClosestFullscreenDisplayMode(SDL_GetDisplayForWindow(window), windowWidth, windowHeight, 0,
                                                true, &mode))
            SDL_SetWindowFullscreenMode(window, &mode);
    }
    if (displayMode)
        SDL_SetWindowFullscreen(window, true);
    SDL_SyncWindow(window);
    // Mode selection may fall back on another monitor/driver. Persist what
    // actually took effect, rather than claiming an unsupported exclusive mode.
    displayMode = actualDisplayMode();
    if (displayMode == 2) {
        const auto* mode = SDL_GetWindowFullscreenMode(window);
        windowWidth = mode->w;
        windowHeight = mode->h;
    }
    save();
}
} // namespace
long FrActionKey(long action) {
    return action >= 0 && action < FV_ACTION_COUNT ? keys[action] : SDL_SCANCODE_UNKNOWN;
}
long FrActionButton(long action) {
    return action >= 0 && action < FV_ACTION_COUNT ? buttons[action] : SDL_GAMEPAD_BUTTON_INVALID;
}
long FrBindingPending() {
    return capture >= 0;
}
long FrInputSuppressed() {
    return capture >= 0 || suppress;
}
void FrStartBinding(long action, long gamepad) {
    if (action >= 0 && action < FV_ACTION_COUNT) {
        capture = int(action);
        capturePad = gamepad != 0;
        suppress = true;
    }
}
void FrResetBindings() {
    promptStyle = 0;
    const int defaults[] = {SDL_SCANCODE_UP,    SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT,
                            SDL_SCANCODE_LCTRL, SDL_SCANCODE_R,    SDL_SCANCODE_X,    SDL_SCANCODE_C,
                            SDL_SCANCODE_P,     SDL_SCANCODE_HOME, SDL_SCANCODE_L};
    const int padDefaults[] = {-12,
                               -10,
                               -1,
                               -2,
                               SDL_GAMEPAD_BUTTON_SOUTH,
                               SDL_GAMEPAD_BUTTON_NORTH,
                               SDL_GAMEPAD_BUTTON_WEST,
                               SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
                               SDL_GAMEPAD_BUTTON_START,
                               SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_BACK};
    std::copy(defaults, defaults + FV_ACTION_COUNT, keys);
    std::copy(padDefaults, padDefaults + FV_ACTION_COUNT, buttons);
    save();
}
const wchar_t* FrBindingLabel(long action, long gamepad) {
    static std::wstring labels[FV_ACTION_COUNT];
    if (action < 0 || action >= FV_ACTION_COUNT)
        return L"";
    const char* name = gamepad ? SDL_GetGamepadStringForButton(SDL_GamepadButton(buttons[action]))
                               : SDL_GetScancodeName(SDL_Scancode(keys[action]));
    std::string axisName;
    if (gamepad && buttons[action] < 0) {
        int axis = (-buttons[action] - 1) / 2;
        axisName = std::string(SDL_GetGamepadStringForAxis(SDL_GamepadAxis(axis))) +
                   ((-buttons[action] - 1) % 2 ? " +" : " -");
        name = axisName.c_str();
    }
    std::string text = std::string(actionNames[action]) + ": " +
                       (capture == action ? "Press input (Esc cancels)"
                        : name            ? name
                                          : "Unbound");
    labels[action].assign(text.begin(), text.end());
    return labels[action].c_str();
}
const wchar_t* FrDisplaySettingLabel(long row) {
    static std::wstring labels[FV_DISPLAY_SETTING_COUNT];
    if (row < 0 || row >= FV_DISPLAY_SETTING_COUNT)
        return L"";
    if (row == FV_DISPLAY_RESOLUTION) {
        int width = windowWidth, height = windowHeight;
        if (window) SDL_GetWindowSizeInPixels(window, &width, &height);
        labels[row] = L"Resolution: " + std::to_wstring(width) + L" x " + std::to_wstring(height);
    }
    if (row == FV_DISPLAY_WINDOW_MODE) {
        const int mode = actualDisplayMode();
        labels[row] = std::wstring(L"Window mode: ") + (mode == 0 ? L"Windowed"
                                                        : mode == 1 ? L"Borderless" : L"Fullscreen");
    }
    if (row == FV_DISPLAY_VSYNC)
        labels[row] = vsync ? L"VSync: On" : L"VSync: Off";
    if (row == FV_DISPLAY_FPS_COUNTER)
        labels[row] = showFps ? L"FPS counter: On" : L"FPS counter: Off";
    if (row == FV_DISPLAY_AA)
        labels[row] = std::wstring(L"Anti-aliasing: ") + antialiasingNames[std::min(antialiasing, antialiasingLimit)];
    if (row == FV_DISPLAY_FILTER)
        labels[row] =
            std::wstring(L"Texture filtering: ") + textureFilterNames[std::min(textureFilter, textureFilterLimit)];
    if (row == FV_DISPLAY_RENDERER) {
        static const wchar_t* names[] = {L"Auto", L"Vulkan", L"OpenGL 2.0"};
        labels[row] = std::wstring(L"Renderer: ") + names[rendererChoice];
        if (rendererChoice != initialRendererChoice) labels[row] += L" (restart)";
        else if (rendererChoice == 0) labels[row] += activeRenderer == 2 ? L" (OpenGL)" : L" (Vulkan)";
    }
    if (row == FV_DISPLAY_FPS_LIMIT)
        labels[row] = std::wstring(L"FPS limit: ") + (fpsLimitChoice == 8 ? L"Unlimited" :
            fpsLimitChoice == 9 ? L"Custom" : std::to_wstring(fpsLimits[fpsLimitChoice]));
    if (row == FV_DISPLAY_CUSTOM_FPS)
        labels[row] = L"Custom FPS: " + std::to_wstring(customFps);
    return labels[row].c_str();
}
void FrSetGraphicsLimits(unsigned maxSamples, float maxAnisotropy, long fxaa) {
    antialiasingLimit = maxSamples >= 8 ? 4 : maxSamples >= 4 ? 3 : maxSamples >= 2 ? 2 : fxaa ? 1 : 0;
    textureFilterLimit = maxAnisotropy >= 16 ? 5 : maxAnisotropy >= 8 ? 4 : maxAnisotropy >= 4 ? 3
                         : maxAnisotropy >= 2                         ? 2
                                                                      : 1;
    fxaaAvailable = fxaa != 0;
}
long FrDesktopMsaaSamples() {
    const long mode = std::min(antialiasing, antialiasingLimit);
    return mode >= 2 ? 1L << (mode - 1) : 1;
}
long FrDesktopFxaa() {
    return std::min(antialiasing, antialiasingLimit) == 1 && fxaaAvailable;
}
long FrDesktopTrilinear() {
    return std::min(textureFilter, textureFilterLimit) >= 1;
}
float FrDesktopAnisotropy() {
    const long mode = std::min(textureFilter, textureFilterLimit);
    return mode >= 2 ? float(1 << (mode - 1)) : 1.f;
}
long FrDesktopVsync() {
    return vsync;
}
long FrDesktopShowFps() {
    return showFps;
}
long FrActivePromptDevice() {
    if (FrSplitInput.active && FrSplitInput.count) {
        const auto id = SDL_JoystickID(FrSplitInput.devices[0]);
        if (!id) return FV_PROMPT_KEYBOARD;
        return promptFamily(SDL_GetRealGamepadTypeForID(id), SDL_GetGamepadVendorForID(id), SDL_GetGamepadNameForID(id));
    }
    return promptStyle ? promptStyle - 1 : promptDevice;
}
long FrLastInputDevice() {
    return promptDevice;
}
long FrPromptStyle() {
    return promptStyle;
}
void FrChangePromptStyle(long direction) {
    promptStyle = (promptStyle + (direction < 0 ? 4 : 1)) % 5;
    save();
}
const wchar_t* FrPromptStyleLabel() {
    static const wchar_t* labels[] = {L"UI icons: Automatic", L"UI icons: Keyboard & mouse",
                                      L"UI icons: Xbox", L"UI icons: PlayStation", L"UI icons: Steam Deck"};
    return labels[promptStyle];
}
unsigned FrActiveMenuGamepad() {
    return promptPad;
}
long FrDesktopRenderer() { return rendererChoice; }
void FrSetActiveRenderer(long backend) { activeRenderer = backend; initialRendererChoice = rendererChoice; }
long FrDesktopCustomFps() { return fpsLimitChoice == 9; }
long FrDesktopFpsLimit() { return FrDesktopCustomFps() ? customFps : fpsLimits[fpsLimitChoice]; }
void FrLimitDesktopFrame() {
    static Uint64 previous = 0;
    const auto now = SDL_GetTicksNS();
    const long limit = FrDesktopFpsLimit();
    if (limit && previous) {
        const Uint64 target = previous + 1000000000ULL / limit;
        if (target > now) SDL_DelayPrecise(target - now);
    }
    previous = SDL_GetTicksNS();
}
void FrChangeDisplaySetting(long row, long direction) {
    if (row == FV_DISPLAY_FPS_LIMIT) {
        fpsLimitChoice = (fpsLimitChoice + (direction < 0 ? 9 : 1)) % 10;
        save();
        return;
    }
    if (row == FV_DISPLAY_CUSTOM_FPS) {
        customFps = std::clamp(customFps + (direction < 0 ? -1 : 1), 15L, 500L);
        save();
        return;
    }
    if (row == FV_DISPLAY_RENDERER) { rendererChoice = (rendererChoice + (direction < 0 ? 2 : 1)) % 3; save(); return; }
    if (row == FV_DISPLAY_AA) {
        antialiasing = stepSetting(std::min(antialiasing, antialiasingLimit), direction, antialiasingLimit,
                                   !fxaaAvailable);
        save();
        return;
    }
    if (row == FV_DISPLAY_FILTER) {
        textureFilter = stepSetting(std::min(textureFilter, textureFilterLimit), direction, textureFilterLimit,
                                    false);
        save();
        return;
    }
    if (row == FV_DISPLAY_FPS_COUNTER) {
        showFps = !showFps;
        save();
        return;
    }
    if (row == FV_DISPLAY_VSYNC) {
        vsync = !vsync;
        save();
        return;
    }
    if (row == FV_DISPLAY_WINDOW_MODE)
        displayMode = (displayMode + int(direction) + 3) % 3;
    else if (!resolutions.empty()) {
        size_t index = 0;
        for (size_t i = 0; i < resolutions.size(); ++i)
            if (resolutions[i] == std::make_pair(windowWidth, windowHeight))
                index = i;
        index = (index + resolutions.size() + direction) % resolutions.size();
        windowWidth = resolutions[index].first;
        windowHeight = resolutions[index].second;
    }
    apply();
}
void* FrCreateDesktopWindow(long interactive, int launchWidth, int launchHeight) {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD))
        throw std::runtime_error(SDL_GetError());
    saveSettings = interactive != 0;
    if (interactive)
        load();
    if (!interactive) displayMode = 0;
    if (launchWidth && launchHeight) {
        displayMode = 0;
        windowWidth = launchWidth;
        windowHeight = launchHeight;
    }
    window = SDL_CreateWindow("Free-Volt", (interactive || launchWidth) ? windowWidth : 640,
                              (interactive || launchHeight) ? windowHeight : 480,
                              SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY |
                                  (interactive ? 0 : SDL_WINDOW_HIDDEN));
    if (!window)
        throw std::runtime_error(SDL_GetError());
    // Use the same generated artwork as the executable's multi-size icon.
    const auto module = GetModuleHandleW(nullptr);
    const auto resource = FindResourceW(module, MAKEINTRESOURCEW(102), MAKEINTRESOURCEW(10));
    if (!resource || SizeofResource(module, resource) != 256 * 256 * 4)
        throw std::runtime_error("Missing application icon resource");
    const auto pixels = LockResource(LoadResource(module, resource));
    if (!pixels)
        throw std::runtime_error("Cannot load application icon resource");
    auto* icon = SDL_CreateSurfaceFrom(256, 256, SDL_PIXELFORMAT_RGBA32, const_cast<void*>(pixels), 256 * 4);
    if (!icon)
        throw std::runtime_error(SDL_GetError());
    const bool iconSet = SDL_SetWindowIcon(window, icon);
    SDL_DestroySurface(icon);
    if (!iconSet)
        throw std::runtime_error(SDL_GetError());
    SDL_SetWindowMinimumSize(window, 320, 240);
    resolutions = {{640, 480},  {800, 600},   {960, 720},   {1280, 720}, {1280, 960},
                   {1600, 900}, {1920, 1080}, {2560, 1440}, {3840, 2160}};
    int count = 0;
    auto modes = SDL_GetFullscreenDisplayModes(SDL_GetDisplayForWindow(window), &count);
    for (int i = 0; i < count; ++i)
        resolutions.emplace_back(modes[i]->w, modes[i]->h);
    SDL_free(modes);
    std::sort(resolutions.begin(), resolutions.end());
    resolutions.erase(std::unique(resolutions.begin(), resolutions.end()), resolutions.end());
    if (interactive)
        apply();
    return SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER,
                                  nullptr);
}
void FrRequestDesktopQuit() {
    quitRequested = true;
}
static float mouseWheel = 0;
float FrDesktopMouseWheel() { return mouseWheel; }
long FrPumpDesktopEvents() {
    mouseWheel = 0;
    if (quitRequested)
        return 0;
    const bool wantsText = FrNameKeyboardActive() != 0;
    if (wantsText != textActive) {
        if (wantsText)
            SDL_StartTextInput(window);
        else
            SDL_StopTextInput(window);
        textActive = wantsText;
    }
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_MOUSE_WHEEL && SDL_GetKeyboardFocus() == window)
            mouseWheel += event.wheel.y * (event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1.f : 1.f);
        if (SDL_GetKeyboardFocus() == window && FrTrackEditorCameraActive()) {
            if (event.type == SDL_EVENT_MOUSE_MOTION)
                FrTrackEditorMouse(event.motion.xrel, event.motion.yrel, 0, event.motion.state);
            if (event.type == SDL_EVENT_MOUSE_WHEEL)
                FrTrackEditorMouse(0, 0, event.wheel.y * (event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1.f : 1.f), 0);
        }
        if (SDL_GetKeyboardFocus() == window || event.type == SDL_EVENT_GAMEPAD_REMOVED)
            promptInput(event);
        if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
            return 0;
        if (event.type == SDL_EVENT_WINDOW_RESIZED && event.window.windowID == SDL_GetWindowID(window) &&
            actualDisplayMode() == 0) {
            // Read the current size, not an earlier resize queued during a mode change.
            SDL_GetWindowSize(window, &windowWidth, &windowHeight);
        }
        if (capture >= 0) {
            if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                if (event.key.scancode == SDL_SCANCODE_ESCAPE)
                    capture = -1;
                else if (!capturePad) {
                    keys[capture] = event.key.scancode;
                    capture = -1;
                    save();
                }
            } else if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && capturePad) {
                buttons[capture] = event.gbutton.button;
                capture = -1;
                save();
            } else if (event.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && capturePad &&
                       std::abs(int(event.gaxis.value)) > 24000) {
                buttons[capture] = -(event.gaxis.axis * 2 + (event.gaxis.value > 0 ? 2 : 1));
                capture = -1;
                save();
            }
            continue;
        }
        if (event.type == SDL_EVENT_KEY_UP || event.type == SDL_EVENT_GAMEPAD_BUTTON_UP ||
            (event.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && std::abs(int(event.gaxis.value)) < 8000))
            suppress = false;
        if (event.type == SDL_EVENT_TEXT_INPUT)
            for (const unsigned char* p = reinterpret_cast<const unsigned char*>(event.text.text); *p; ++p)
                if (*p < 128)
                    FrNameChar(*p);
        if (event.type == SDL_EVENT_KEY_DOWN) {
            if (!textActive && SDL_GetKeyboardFocus() == window &&
                (!event.key.repeat || event.key.scancode != SDL_SCANCODE_G))
                FrTrackEditorKey(event.key.scancode, event.key.mod);
            if (textActive && event.key.scancode == SDL_SCANCODE_BACKSPACE)
                FrNameChar(8);
            if (textActive && event.key.scancode == SDL_SCANCODE_A && (event.key.mod & SDL_KMOD_CTRL))
                FrNameChar(1);
            if (textActive && event.key.scancode == SDL_SCANCODE_V && (event.key.mod & SDL_KMOD_CTRL)) {
                char* paste = SDL_GetClipboardText();
                if (paste) {
                    for (const unsigned char* p = reinterpret_cast<const unsigned char*>(paste); *p; ++p)
                        if (*p >= 32 && *p < 127)
                            FrNameChar(*p);
                    SDL_free(paste);
                }
            }
            if (!event.key.repeat && event.key.scancode == SDL_SCANCODE_RETURN &&
                (event.key.mod & SDL_KMOD_ALT)) {
                const SDL_DisplayID display = SDL_GetDisplayForWindow(window);
                displayMode = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) ? 0 : 1;
                if (!displayMode) { windowWidth = 1280; windowHeight = 720; }
                apply();
                if (!displayMode) {
                    SDL_Rect area{};
                    if (SDL_GetDisplayUsableBounds(display, &area)) {
                        int width = 0, height = 0, top = 0, left = 0, bottom = 0, right = 0;
                        SDL_GetWindowSize(window, &width, &height);
                        SDL_GetWindowBordersSize(window, &top, &left, &bottom, &right);
                        // Center the decorated window in the work area, keeping its
                        // title bar reachable even on a display smaller than 720p.
                        SDL_SetWindowPosition(window,
                            area.x + (std::max)(0, (area.w - width - left - right) / 2) + left,
                            area.y + (std::max)(0, (area.h - height - top - bottom) / 2) + top);
                    } else {
                        SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED_DISPLAY(display),
                                              SDL_WINDOWPOS_CENTERED_DISPLAY(display));
                    }
                    SDL_SyncWindow(window);
                }
            }
        }
    }
    return 1;
}
void FrDesktopPixelSize(unsigned& width, unsigned& height) {
    if (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) {
        width = height = 0;
        return;
    }
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(window, &w, &h);
    width = w > 0 ? unsigned(w) : 0;
    height = h > 0 ? unsigned(h) : 0;
}
void FrDestroyDesktopWindow() {
    save();
    SDL_DestroyWindow(window);
    window = nullptr;
    SDL_Quit();
}
void FrDesktopTestAction(const char* action) {
    if (std::string(action) == "CHECK_FPS_SETTINGS") {
        const auto oldPath = settingsPath;
        const auto oldSave = saveSettings;
        const long oldChoice = fpsLimitChoice, oldCustom = customFps;
        settingsPath = "build/test-profile/fps.cfg";
        saveSettings = true;
        for (long choice = 0; choice < 10; ++choice) {
            fpsLimitChoice = choice;
            customFps = 237;
            save();
            fpsLimitChoice = 8; customFps = 60;
            load();
            if (fpsLimitChoice != choice || customFps != 237 ||
                FrDesktopFpsLimit() != (choice == 9 ? 237 : fpsLimits[choice]))
                throw std::runtime_error("FPS limit persistence failed");
        }
        customFps = 15;
        FrChangeDisplaySetting(FV_DISPLAY_CUSTOM_FPS, -1);
        if (customFps != 15) throw std::runtime_error("FPS lower bound failed");
        customFps = 500;
        FrChangeDisplaySetting(FV_DISPLAY_CUSTOM_FPS, 1);
        if (customFps != 500) throw std::runtime_error("FPS upper bound failed");
        FrChangeDisplaySetting(FV_DISPLAY_CUSTOM_FPS, -1);
        if (customFps != 499) throw std::runtime_error("FPS single step failed");
        fpsLimitChoice = 0;
        FrLimitDesktopFrame();
        const auto start = SDL_GetTicksNS();
        for (int i = 0; i < 3; ++i) FrLimitDesktopFrame();
        if (SDL_GetTicksNS() - start < 99000000ULL)
            throw std::runtime_error("30 FPS pacing failed");
        std::ofstream(settingsPath).close();
        load();
        if (fpsLimitChoice != 8 || customFps != 60)
            throw std::runtime_error("Legacy FPS defaults failed");
        std::filesystem::remove(settingsPath);
        settingsPath = oldPath; saveSettings = oldSave;
        fpsLimitChoice = oldChoice; customFps = oldCustom;
        puts("PASS FPS presets, custom bounds, single steps, persistence, legacy defaults, pacing and menu layout");
    }

    if (std::string(action) == "CHECK_RENDERER_SETTINGS") {
        const auto oldPath = settingsPath;
        const auto oldSave = saveSettings;
        const long oldChoice = rendererChoice;
        settingsPath = "build/test-profile/renderer.cfg";
        saveSettings = true;
        for (long mode = 0; mode < 3; ++mode) {
            rendererChoice = mode;
            FrChangeDisplaySetting(FV_DISPLAY_RENDERER, 1);
            if (rendererChoice != (mode + 1) % 3) throw std::runtime_error("Renderer menu cycle failed");
            const long expected = rendererChoice;
            rendererChoice = 99;
            load();
            if (rendererChoice != expected) throw std::runtime_error("Renderer preference not saved");
        }
        // Old profiles have no appended renderer field and must select Auto.
        std::ofstream(settingsPath).close(); rendererChoice = 2; load();
        if (rendererChoice != 0) throw std::runtime_error("Legacy profile did not default to Auto");
        settingsPath = oldPath; saveSettings = oldSave; rendererChoice = oldChoice;
        puts("PASS renderer menu: Auto/Vulkan/OpenGL, saved preference and legacy defaults");
    }

    if (std::string(action) == "CHECK_DISPLAY") {
        int width = 0, height = 0;
        SDL_GetWindowSizeInPixels(window, &width, &height);
        const auto expectedSize = L"Resolution: " + std::to_wstring(width) + L" x " + std::to_wstring(height);
        const bool fullscreen = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0;
        const auto expectedMode = std::wstring(L"Window mode: ") + (!fullscreen ? L"Windowed" :
            SDL_GetWindowFullscreenMode(window) ? L"Fullscreen" : L"Borderless");
        if (expectedSize != FrDisplaySettingLabel(FV_DISPLAY_RESOLUTION) || expectedMode != FrDisplaySettingLabel(FV_DISPLAY_WINDOW_MODE))
            throw std::runtime_error("Display menu does not describe the actual SDL window");
    }
    if (std::string(action) == "CHECK_DISPLAY_DEFAULTS") {
        const auto oldPath = settingsPath;
        const bool oldSave = saveSettings;
        const int oldMode = displayMode, oldWidth = windowWidth, oldHeight = windowHeight;
        const long oldAa = antialiasing, oldFilter = textureFilter;
        settingsPath = std::filesystem::path("build/test-profile") /
            ("display-" + std::to_string(GetCurrentProcessId()) + ".cfg");
        std::filesystem::remove(settingsPath);
        load();
        const auto* desktop = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay());
        if (!desktop || displayMode != 2 || windowWidth != desktop->w || windowHeight != desktop->h)
            throw std::runtime_error("Fresh display defaults are not native fullscreen");
        saveSettings = true;
        for (int mode = 0; mode < 3; ++mode) {
            displayMode = mode; windowWidth = 1280; windowHeight = 720;
            save();
            displayMode = -1; windowWidth = windowHeight = 0;
            load();
            if (displayMode != mode || windowWidth != 1280 || windowHeight != 720)
                throw std::runtime_error("Saved display settings were not restored");
        }
        std::filesystem::remove(settingsPath);
        settingsPath = oldPath; saveSettings = oldSave;
        displayMode = oldMode; windowWidth = oldWidth; windowHeight = oldHeight;
        antialiasing = oldAa; textureFilter = oldFilter;
        puts("PASS native fullscreen defaults and saved window modes/resolutions");
    }

    if (std::string(action) == "CHECK_PROMPTS") {
        auto require = [](bool ok) {
            if (!ok)
                throw std::runtime_error("Input prompt device regression");
        };
        require(promptFamily(SDL_GAMEPAD_TYPE_PS3, 0, nullptr) == FV_PROMPT_PLAYSTATION);
        require(promptFamily(SDL_GAMEPAD_TYPE_PS4, 0, nullptr) == FV_PROMPT_PLAYSTATION);
        require(promptFamily(SDL_GAMEPAD_TYPE_PS5, 0, nullptr) == FV_PROMPT_PLAYSTATION);
        require(promptFamily(SDL_GAMEPAD_TYPE_STANDARD, 0x28de, "Steam Deck") == FV_PROMPT_STEAMDECK);
        require(promptFamily(SDL_GAMEPAD_TYPE_XBOXONE, 0, nullptr) == FV_PROMPT_XBOX);
        SDL_Event e{};
        e.type = SDL_EVENT_KEY_DOWN;
        promptInput(e);
        require(promptDevice == FV_PROMPT_KEYBOARD);
        e = {};
        e.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
        e.gaxis.which = 0x7fffffff;
        e.gaxis.axis = SDL_GAMEPAD_AXIS_LEFTX;
        e.gaxis.value = 3000;
        promptInput(e);
        require(promptDevice == FV_PROMPT_KEYBOARD);
        e.gaxis.value = 24000;
        promptInput(e);
        require(promptDevice == FV_PROMPT_XBOX);
        SDL_Event key{};
        key.type = SDL_EVENT_KEY_DOWN;
        promptInput(key);
        promptInput(e);
        require(promptDevice == FV_PROMPT_KEYBOARD);
        e.gaxis.value = 0;
        promptInput(e);
        e.gaxis.value = -24000;
        promptInput(e);
        require(promptDevice == FV_PROMPT_XBOX);
        require(FrActiveMenuGamepad() == 0x7fffffff);
        promptInput(key);
        e.gaxis.value = 24000;
        promptInput(e);
        require(FrActiveMenuGamepad() == 0x7fffffff);
        e = {};
        e.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
        e.gbutton.which = 0x7ffffffe;
        promptInput(e);
        require(FrActiveMenuGamepad() == 0x7ffffffe);
        e.type = SDL_EVENT_GAMEPAD_REMOVED;
        e.gdevice.which = 0x7ffffffe;
        promptInput(e);
        require(FrActiveMenuGamepad() == 0);
        e.type = SDL_EVENT_GAMEPAD_REMOVED;
        e.gdevice.which = 0x7fffffff;
        promptInput(e);
        require(promptDevice == FV_PROMPT_KEYBOARD);
        const auto oldPath = settingsPath;
        const bool oldSave = saveSettings;
        const long oldStyle = promptStyle;
        settingsPath = "build/test-profile/prompt-style.cfg";
        saveSettings = true;
        for (long style = 0; style <= 4; ++style) {
            promptStyle = style;
            save();
            promptStyle = (style + 1) % 5;
            load();
            require(promptStyle == style);
            promptInput(key);
            require(FrActivePromptDevice() == (style ? style - 1 : FV_PROMPT_KEYBOARD));
            e = {};
            e.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
            e.gbutton.which = 0x7ffffffe;
            promptInput(e);
            require(FrActivePromptDevice() == (style ? style - 1 : FV_PROMPT_XBOX));
            require(FrActiveMenuGamepad() == 0x7ffffffe);
        }
        // Older desktop.cfg files end at the FPS setting; missing/invalid
        // preference must always restore Automatic rather than stale state.
        std::vector<std::string> lines;
        {
            std::ifstream f(settingsPath);
            std::string line;
            while (std::getline(f, line))
                lines.push_back(line);
        }
        for (const char* tail : {"", "99\n", "garbage\n"}) {
            {
                std::ofstream f(settingsPath);
                for (size_t i = 0; i < 12 && i < lines.size(); ++i)
                    f << lines[i] << '\n';
                f << tail;
            }
            promptStyle = 4;
            keys[FV_ACTION_RIGHT_CAR] = SDL_SCANCODE_G;
            load();
            require(promptStyle == 0);
            require(keys[FV_ACTION_RIGHT_CAR] == SDL_SCANCODE_HOME &&
                    buttons[FV_ACTION_RIGHT_CAR] == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
        }
        std::filesystem::remove(settingsPath);
        settingsPath = oldPath;
        saveSettings = oldSave;
        promptStyle = oldStyle;
        promptInput(key);
        puts("PASS prompt families, keyboard switching, stick deadzone/hysteresis and disconnect");
        puts("PASS forced icon families, independent input device, preference persistence and legacy/invalid "
             "settings");
    }
    if (std::string(action) == "CHECK_MIXED_INPUT") {
        // Non-default bindings must affect driving, never menu navigation.
        const int oldPauseKey = keys[8], oldPauseButton = buttons[8], oldFire = buttons[4];
        keys[8] = SDL_SCANCODE_Q;
        buttons[8] = SDL_GAMEPAD_BUTTON_EAST;
        buttons[4] = SDL_GAMEPAD_BUTTON_WEST;
        void FrTestMixedInput();
        FrTestMixedInput();
        keys[8] = oldPauseKey;
        buttons[8] = oldPauseButton;
        buttons[4] = oldFire;
    }
    if (std::string(action).rfind("PROMPT:", 0) == 0) {
        const std::string family = std::string(action).substr(7);
        if (family == "KEYBOARD")
            promptDevice = FV_PROMPT_KEYBOARD;
        else if (family == "XBOX")
            promptDevice = promptFamily(SDL_GAMEPAD_TYPE_XBOXONE, 0x045e, "Xbox controller");
        else if (family == "PLAYSTATION")
            promptDevice = promptFamily(SDL_GAMEPAD_TYPE_PS5, 0x054c, "DualSense");
        else if (family == "STEAMDECK")
            promptDevice = promptFamily(SDL_GAMEPAD_TYPE_STANDARD, 0x28de, "Steam Deck");
        else
            throw std::runtime_error("Unknown prompt test family");
    }
    std::string command(action);
    if (command.rfind("WINDOW:", 0) == 0) {
        int w = 0, h = 0;
        if (sscanf(action + 7, "%dx%d", &w, &h) != 2 || w < 320 || h < 240)
            throw std::runtime_error("Invalid test window size");
        displayMode = 0;
        windowWidth = w;
        windowHeight = h;
        apply();
        SDL_SyncWindow(window);
    }
    if (command.rfind("CHECK_STYLE:", 0) == 0) {
        int style, device;
        if (sscanf(action + 12, "%d:%d", &style, &device) != 2 || FrPromptStyle() != style ||
            FrActivePromptDevice() != device || FrBindingPending())
            throw std::runtime_error("UI icon selection did not match expected style/device");
    }
    if (command.rfind("GRAPHICS:", 0) == 0) {
        long aa = -1, filter = -1;
        if (sscanf(action + 9, "%ld:%ld", &aa, &filter) != 2 || aa < 0 || aa > 4 || filter < 0 || filter > 5)
            throw std::runtime_error("Invalid test graphics settings");
        antialiasing = aa;
        textureFilter = filter;
    }
    if (command.rfind("MODE:", 0) == 0) {
        displayMode = std::stoi(command.substr(5));
        if (displayMode < 0 || displayMode > 2)
            throw std::runtime_error("Invalid test window mode");
        apply();
        SDL_SyncWindow(window);
    }
    if (command == "CHECK_ALT_ENTER") {
        SDL_Event e{};
        e.type = SDL_EVENT_KEY_DOWN;
        e.key.scancode = SDL_SCANCODE_RETURN;
        e.key.mod = SDL_KMOD_ALT;
        SDL_PushEvent(&e);
        FrPumpDesktopEvents();
        int width = 0, height = 0;
        SDL_GetWindowSizeInPixels(window, &width, &height);
        if (actualDisplayMode() != 0 || width != 1280 || height != 720)
            throw std::runtime_error("Alt+Enter did not restore a 720p window");
        SDL_Rect area{};
        int x = 0, y = 0, top = 0, left = 0, bottom = 0, right = 0;
        SDL_GetWindowPosition(window, &x, &y);
        SDL_GetWindowSize(window, &width, &height);
        SDL_GetWindowBordersSize(window, &top, &left, &bottom, &right);
        if (!SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(window), &area) ||
            x != area.x + (std::max)(0, (area.w - width - left - right) / 2) + left ||
            y != area.y + (std::max)(0, (area.h - height - top - bottom) / 2) + top)
            throw std::runtime_error("Alt+Enter window is not centered with a reachable title bar");
    }
    if (command == "CHECK_SDL") {
        FrStartBinding(4, 0);
        SDL_Event e{};
        e.type = SDL_EVENT_KEY_DOWN;
        e.key.scancode = SDL_SCANCODE_F;
        SDL_PushEvent(&e);
        FrPumpDesktopEvents();
        if (FrActionKey(4) != SDL_SCANCODE_F || FrBindingPending())
            throw std::runtime_error("SDL keyboard binding failed");
        FrStartBinding(4, 1);
        e = {};
        e.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
        e.gbutton.button = SDL_GAMEPAD_BUTTON_WEST;
        SDL_PushEvent(&e);
        FrPumpDesktopEvents();
        if (FrActionButton(4) != SDL_GAMEPAD_BUTTON_WEST || FrBindingPending())
            throw std::runtime_error("SDL controller binding failed");
        FrStartBinding(4, 0);
        e = {};
        e.type = SDL_EVENT_KEY_DOWN;
        e.key.scancode = SDL_SCANCODE_ESCAPE;
        SDL_PushEvent(&e);
        FrPumpDesktopEvents();
        if (FrBindingPending() || FrActionKey(4) != SDL_SCANCODE_F)
            throw std::runtime_error("SDL binding cancel failed");
        FrStartBinding(0, 1);
        e = {};
        e.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
        e.gaxis.axis = SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
        e.gaxis.value = 32000;
        SDL_PushEvent(&e);
        FrPumpDesktopEvents();
        if (FrBindingPending() || FrActionButton(0) != -12)
            throw std::runtime_error("SDL trigger binding failed");
        FrStartBinding(FV_ACTION_RIGHT_CAR, 0);
        e = {};
        e.type = SDL_EVENT_KEY_DOWN;
        e.key.scancode = SDL_SCANCODE_G;
        SDL_PushEvent(&e);
        FrPumpDesktopEvents();
        FrStartBinding(FV_ACTION_RIGHT_CAR, 1);
        e = {};
        e.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
        e.gbutton.button = SDL_GAMEPAD_BUTTON_RIGHT_STICK;
        SDL_PushEvent(&e);
        FrPumpDesktopEvents();
        if (FrBindingPending() || keys[FV_ACTION_RIGHT_CAR] != SDL_SCANCODE_G ||
            buttons[FV_ACTION_RIGHT_CAR] != SDL_GAMEPAD_BUTTON_RIGHT_STICK)
            throw std::runtime_error("Right-car rebind failed");
        FrStartBinding(FV_ACTION_STANDINGS, 0);
        e = {};
        e.type = SDL_EVENT_KEY_DOWN;
        e.key.scancode = SDL_SCANCODE_K;
        SDL_PushEvent(&e);
        FrPumpDesktopEvents();
        FrStartBinding(FV_ACTION_STANDINGS, 1);
        e = {};
        e.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
        e.gbutton.button = SDL_GAMEPAD_BUTTON_LEFT_STICK;
        SDL_PushEvent(&e);
        FrPumpDesktopEvents();
        if (FrBindingPending() || keys[FV_ACTION_STANDINGS] != SDL_SCANCODE_K ||
            buttons[FV_ACTION_STANDINGS] != SDL_GAMEPAD_BUTTON_LEFT_STICK)
            throw std::runtime_error("Race standings rebind failed");
        auto oldPath = settingsPath;
        bool oldSave = saveSettings;
        settingsPath = "build/test-profile/desktop-controls.cfg";
        saveSettings = true;
        save();
        keys[4] = SDL_SCANCODE_Q;
        buttons[4] = SDL_GAMEPAD_BUTTON_EAST;
        keys[FV_ACTION_RIGHT_CAR] = SDL_SCANCODE_HOME;
        buttons[FV_ACTION_RIGHT_CAR] = SDL_GAMEPAD_BUTTON_LEFT_SHOULDER;
        keys[FV_ACTION_STANDINGS] = SDL_SCANCODE_L;
        buttons[FV_ACTION_STANDINGS] = SDL_GAMEPAD_BUTTON_BACK;
        load();
        if (keys[FV_ACTION_STANDINGS] != SDL_SCANCODE_K ||
            buttons[FV_ACTION_STANDINGS] != SDL_GAMEPAD_BUTTON_LEFT_STICK)
            throw std::runtime_error("Race standings binding save/load failed");
        if (keys[4] != SDL_SCANCODE_F || buttons[4] != SDL_GAMEPAD_BUTTON_WEST)
            throw std::runtime_error("SDL bindings save/load failed");
        if (keys[FV_ACTION_RIGHT_CAR] != SDL_SCANCODE_G ||
            buttons[FV_ACTION_RIGHT_CAR] != SDL_GAMEPAD_BUTTON_RIGHT_STICK)
            throw std::runtime_error("Right-car binding save/load failed");
        saveSettings = oldSave;
        settingsPath = oldPath;
        FrResetBindings();
        suppress = false;
        puts("PASS SDL keyboard/controller/trigger rebind, cancel, save/load");
    }
}
