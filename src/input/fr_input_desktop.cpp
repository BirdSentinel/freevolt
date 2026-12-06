#include "race/fr_custom_championship.h"
#include "editor/fr_editor_track_ui.h"
#include <SDL3/SDL.h>
#include "race/fr_race_split_screen.h"
#include "race/fr_replay_archive.h"
#include <algorithm>
#include <cmath>
#include <array>
#include <stdexcept>
#include <string>
#include "input/fr_input_desktop.h"
#include "platform/fr_platform_sdl_platform.h"
#include "input/fr_input_gamepad.h"
#undef bool
long FrNameKeyboardActive();
static bool driving = false;
static bool escapeHeld = false;
void FrSetDrivingInput(long enabled) {
    driving = enabled != 0 && !FrReplayPlaying();
}
namespace {
// Menu ownership is independent of the player's saved driving bindings.
void readControllers(SDL_Gamepad* const* pads, const bool* down, SDL_Keymod modifiers, bool nameEntry,
                     bool enabled, SDL_JoystickID menuPad, bool ownerChanged) {
    static bool enterHeld = false;
    static SDL_JoystickID heldStart[4]{};
    const bool enter = down[SDL_SCANCODE_RETURN] && !(modifiers & SDL_KMOD_ALT);
    if (enabled && enter && !enterHeld) FrSplitJoin(0);
    enterHeld = enter;
    for (int j = 0; j < 4; ++j) {
        const auto held = pads[j] && SDL_GetGamepadButton(pads[j], SDL_GAMEPAD_BUTTON_START)
                              ? SDL_GetGamepadID(pads[j]) : 0;
        if (enabled && held && held != heldStart[j]) FrSplitJoin(held);
        heldStart[j] = held;
    }
    // Pause and Back are different logical buttons. Track the physical key
    // across that mode switch so holding Escape cannot repeatedly toggle pause.
    const bool escapePressed = down[SDL_SCANCODE_ESCAPE] && !escapeHeld;
    escapeHeld = down[SDL_SCANCODE_ESCAPE];
    SDL_Gamepad* selected = nullptr;
    const bool splitAssigned = FrSplitInput.active && FrSplitInput.count > 0;
    if (!driving && menuPad)
        for (int i = 0; i < 4; ++i)
            if (pads[i] && SDL_GetGamepadID(pads[i]) == menuPad)
                selected = pads[i];
    for (int i = 0; i < 4; ++i) {
        auto& c = g_Controllers[i];
        c.wLastButtons = c.wButtons;
        c.wButtons = 0;
        c.fX1 = c.fY1 = 0;
        c.fX2 = c.fY2 = 0;
        c.dwDeviceType = MENU_INPUT_CODE_CONTROLLER_GAMEPAD;
        std::fill(std::begin(c.bAnalogButtons), std::end(c.bAnalogButtons), 0);
        if (!driving && ownerChanged && !splitAssigned) {
            c.dwLastMenuInput = MENU_INPUT_CODE_NONE;
            c.fTimeUntilRepeat = 0;
        }
        if (!enabled)
            continue;
        SDL_Gamepad* assigned = nullptr;
        if (splitAssigned) {
            for (auto padIndex = 0; padIndex < 4; ++padIndex)
                if (pads[padIndex] && SDL_GetGamepadID(pads[padIndex]) == FrSplitInput.devices[i])
                    assigned = pads[padIndex];
            FrSplitInput.connected[i] = FrSplitInput.devices[i] == 0 || assigned;
        }
        if (auto p = splitAssigned ? assigned : driving ? pads[i] : (i == 0 ? selected : nullptr)) {
            c.fX2 = SDL_GetGamepadAxis(p, SDL_GAMEPAD_AXIS_RIGHTX) / 32767.f;
            c.fY2 = -SDL_GetGamepadAxis(p, SDL_GAMEPAD_AXIS_RIGHTY) / 32767.f;
            auto value = [&](int action) {
                int binding = int(FrActionButton(action));
                if (binding >= 0)
                    return SDL_GetGamepadButton(p, SDL_GamepadButton(binding)) ? 1.f : 0.f;
                int code = -binding - 1;
                float f = SDL_GetGamepadAxis(p, SDL_GamepadAxis(code / 2)) / 32767.f;
                if (!(code & 1))
                    f = -f;
                return std::clamp((f - .24f) / .76f, 0.f, 1.f);
            };
            if (!driving) {
                c.fX1 = SDL_GetGamepadAxis(p, SDL_GAMEPAD_AXIS_LEFTX) / 32767.f;
                c.fY1 = -SDL_GetGamepadAxis(p, SDL_GAMEPAD_AXIS_LEFTY) / 32767.f;
            }
            const int actions[] = {4, -1, 6, 5, 7, FV_ACTION_RIGHT_CAR};
            for (int k = 0; k < 6; ++k) {
                c.bAnalogButtons[k] = actions[k] < 0 ? 0 : Uint8(value(actions[k]) * 255);
            }
            c.bAnalogButtons[FV_GAMEPAD_LEFT_TRIGGER] = Uint8(value(1) * 255);
            c.bAnalogButtons[FV_GAMEPAD_RIGHT_TRIGGER] = Uint8(value(0) * 255);
            c.fX1 = value(3) - value(2);
            c.fY1 = 0;
            if (!driving) {
                const SDL_GamepadButton fixed[] = {
                    SDL_GAMEPAD_BUTTON_SOUTH,          SDL_GAMEPAD_BUTTON_EAST,
                    SDL_GAMEPAD_BUTTON_WEST,           SDL_GAMEPAD_BUTTON_NORTH,
                    SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER};
                for (int k = 0; k < 6; ++k)
                    c.bAnalogButtons[k] = SDL_GetGamepadButton(p, fixed[k]) ? 255 : 0;
                c.fX1 = SDL_GetGamepadAxis(p, SDL_GAMEPAD_AXIS_LEFTX) / 32767.f;
                c.fY1 = -SDL_GetGamepadAxis(p, SDL_GAMEPAD_AXIS_LEFTY) / 32767.f;
            }
            if (!driving) {
                c.bAnalogButtons[FV_GAMEPAD_LEFT_TRIGGER] = 0;
                c.bAnalogButtons[FV_GAMEPAD_RIGHT_TRIGGER] = 0;
            }
            if (driving && value(FV_ACTION_STANDINGS) > .5f)
                c.wButtons |= XINPUT_GAMEPAD_BACK;
            if (driving && value(8) > .5f)
                c.wButtons |= XINPUT_GAMEPAD_START;
            const SDL_GamepadButton digital[] = {SDL_GAMEPAD_BUTTON_DPAD_UP,   SDL_GAMEPAD_BUTTON_DPAD_DOWN,
                                                 SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
                                                 SDL_GAMEPAD_BUTTON_START,     SDL_GAMEPAD_BUTTON_BACK};
            const WORD flags[] = {XINPUT_GAMEPAD_DPAD_UP,   XINPUT_GAMEPAD_DPAD_DOWN,
                                  XINPUT_GAMEPAD_DPAD_LEFT, XINPUT_GAMEPAD_DPAD_RIGHT,
                                  XINPUT_GAMEPAD_START,     XINPUT_GAMEPAD_BACK};
            for (int k = 0; !driving && k < 6; ++k)
                if (SDL_GetGamepadButton(p, digital[k]))
                    c.wButtons |= flags[k];
        }
        if (splitAssigned ? FrSplitInput.devices[i] == 0 : i == 0 && (driving || menuPad == 0)) {
            const bool editorShift = !driving && FrTrackEditorAdjusting() && (modifiers & SDL_KMOD_SHIFT);
            if (!editorShift && down[driving ? FrActionKey(0) : SDL_SCANCODE_UP])
                c.wButtons |= XINPUT_GAMEPAD_DPAD_UP;
            if (!editorShift && down[driving ? FrActionKey(1) : SDL_SCANCODE_DOWN])
                c.wButtons |= XINPUT_GAMEPAD_DPAD_DOWN;
            if (!editorShift && down[driving ? FrActionKey(2) : SDL_SCANCODE_LEFT])
                c.wButtons |= XINPUT_GAMEPAD_DPAD_LEFT;
            if (!editorShift && down[driving ? FrActionKey(3) : SDL_SCANCODE_RIGHT])
                c.wButtons |= XINPUT_GAMEPAD_DPAD_RIGHT;
            if (!driving && down[SDL_SCANCODE_RETURN] && !(modifiers & SDL_KMOD_ALT))
                c.bAnalogButtons[FV_GAMEPAD_A] = 255;
            if (!driving && escapePressed)
                c.bAnalogButtons[FV_GAMEPAD_B] = 255;
            if (driving && !nameEntry) {
                if (down[FrActionKey(FV_ACTION_STANDINGS)])
                    c.wButtons |= XINPUT_GAMEPAD_BACK;
                if (down[FrActionKey(6)])
                    c.bAnalogButtons[FV_GAMEPAD_X] = 255;
                if (down[FrActionKey(5)])
                    c.bAnalogButtons[FV_GAMEPAD_Y] = 255;
                if (down[FrActionKey(FV_ACTION_RIGHT_CAR)])
                    c.bAnalogButtons[FV_GAMEPAD_WHITE] = 255;
                if (down[FrActionKey(7)])
                    c.bAnalogButtons[FV_GAMEPAD_BLACK] = 255;
                // Escape always opens the pause menu; the configurable pause
                // binding remains available alongside this menu shortcut.
                if ((FrActionKey(8) != SDL_SCANCODE_ESCAPE && down[FrActionKey(8)]) || escapePressed)
                    c.wButtons |= XINPUT_GAMEPAD_START;
                if (down[FrActionKey(4)])
                    c.bAnalogButtons[FV_GAMEPAD_A] = 255;
            }
            if (!driving && !nameEntry && !FrTrackEditorActive() && down[SDL_SCANCODE_SPACE])
                c.bAnalogButtons[FV_GAMEPAD_A] = 255;
            if (!driving && !nameEntry) {
                if ((!FrTrackEditorActive() && down[SDL_SCANCODE_X]) ||
                    (FrCustomCanRemoveTrack() && down[SDL_SCANCODE_BACKSPACE]))
                    c.bAnalogButtons[FV_GAMEPAD_X] = 255;
                if (down[SDL_SCANCODE_Y])
                    c.bAnalogButtons[FV_GAMEPAD_Y] = 255;
            }
        }
    }
}
} // namespace
void FrReadDesktopControllers(HWND) {
    static SDL_Gamepad* pads[4]{};
    static SDL_JoystickID previousMenuPad = 0;
    int count = 0;
    auto ids = SDL_GetGamepads(&count);
    for (int i = 0; i < 4; ++i) {
        if (pads[i] && !SDL_GamepadConnected(pads[i])) {
            SDL_CloseGamepad(pads[i]);
            pads[i] = nullptr;
        }
        if (!pads[i])
            for (int j = 0; j < count; ++j) {
                bool used = false;
                for (auto p : pads)
                    if (p && SDL_GetGamepadID(p) == ids[j])
                        used = true;
                if (!used) {
                    pads[i] = SDL_OpenGamepad(ids[j]);
                    break;
                }
            }
    }
    SDL_free(ids);
    const auto menuPad = FrActiveMenuGamepad();
    readControllers(pads, SDL_GetKeyboardState(nullptr), SDL_GetModState(), FrNameKeyboardActive() != 0,
                    SDL_GetKeyboardFocus() && !FrInputSuppressed(), menuPad, menuPad != previousMenuPad);
    previousMenuPad = menuPad;
}

void FrTestReplayInput() {
    if (!FrReplayPlaying()) throw std::runtime_error("Replay input test requires playback");
    const bool savedDriving = driving;
    std::array<MENU_INPUT_CODE_CONTROLLER, 4> saved;
    std::copy(g_Controllers, g_Controllers + 4, saved.begin());
    SDL_Gamepad* pads[4]{};
    std::array<bool, SDL_SCANCODE_COUNT> keys{};
    FrSetDrivingInput(TRUE); // Even a racing caller must use menu bindings in replay.
    const int keyCodes[] = {SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_RETURN, SDL_SCANCODE_ESCAPE};
    const long expected[] = {MENU_INPUT_CODE_LEFT, MENU_INPUT_CODE_RIGHT, MENU_INPUT_CODE_A_BUTTON, MENU_INPUT_CODE_B_BUTTON};
    for (int i = 0; i < 4; ++i) {
        keys.fill(false);
        readControllers(pads, keys.data(), SDL_KMOD_NONE, false, true, 0, true);
        FrTranslateControllerInputs();
        keys[keyCodes[i]] = true;
        readControllers(pads, keys.data(), SDL_KMOD_NONE, false, true, 0, true);
        FrTranslateControllerInputs();
        if (g_Controllers[0].dwMenuInput != expected[i]) throw std::runtime_error("Replay keyboard uses driving bindings");
    }
    keys.fill(false); readControllers(pads, keys.data(), SDL_KMOD_NONE, false, true, 0, true);
    driving = savedDriving;
    std::copy(saved.begin(), saved.end(), g_Controllers);
    puts("PASS replay keyboard: arrows, Enter and Escape use menu bindings");
}

// Exercise the same sampler as interactive play, with two real SDL virtual pads
// and a keyboard snapshot, without requiring a focused test window.
void FrTestMixedInput() {
    struct BackgroundInput {
        std::string old = SDL_GetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS)
                              ? SDL_GetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS)
                              : "";
        BackgroundInput() {
            SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
        }
        ~BackgroundInput() {
            if (old.empty())
                SDL_ResetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS);
            else
                SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, old.c_str());
        }
    } backgroundInput;
    auto require = [](bool ok, const char* message) {
        if (!ok)
            throw std::runtime_error(message);
    };
    struct VirtualPad {
        SDL_JoystickID id = 0;
        SDL_Gamepad* pad = nullptr;
        VirtualPad() {
            SDL_VirtualJoystickDesc desc{};
            SDL_INIT_INTERFACE(&desc);
            desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
            desc.name = "Free-Volt input test";
            desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
            desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
            desc.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1;
            desc.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1;
            id = SDL_AttachVirtualJoystick(&desc);
            pad = SDL_OpenGamepad(id);
            if (!pad)
                throw std::runtime_error(SDL_GetError());
        }
        ~VirtualPad() {
            SDL_CloseGamepad(pad);
            SDL_DetachVirtualJoystick(id);
        }
        void button(SDL_GamepadButton b, bool held) {
            SDL_SetJoystickVirtualButton(SDL_GetGamepadJoystick(pad), b, held);
            SDL_UpdateGamepads();
        }
    } first, second;
    SDL_Gamepad* pads[] = {first.pad, nullptr, second.pad, nullptr};
    std::array<bool, SDL_SCANCODE_COUNT> keys{};
    const bool savedDriving = driving;
    const bool savedEscapeHeld = escapeHeld;
    escapeHeld = false;
    std::array<MENU_INPUT_CODE_CONTROLLER, 4> saved;
    std::copy(g_Controllers, g_Controllers + 4, saved.begin());
    driving = false;
    first.button(SDL_GAMEPAD_BUTTON_SOUTH, true);
    second.button(SDL_GAMEPAD_BUTTON_EAST, true);
    keys[SDL_SCANCODE_DOWN] = true;
    auto sample = [&](unsigned owner) {
        readControllers(pads, keys.data(), SDL_KMOD_NONE, false, true, owner, true);
    };
    sample(0);
    require(g_Controllers[0].wButtons == XINPUT_GAMEPAD_DPAD_DOWN &&
                !g_Controllers[0].bAnalogButtons[FV_GAMEPAD_A],
            "Keyboard must ignore held controller buttons");
    sample(second.id);
    require(g_Controllers[0].bAnalogButtons[FV_GAMEPAD_B] == 255 && !g_Controllers[0].wButtons &&
                !g_Controllers[0].bAnalogButtons[FV_GAMEPAD_A],
            "Active second pad must own menu slot zero exclusively");
    require(!g_Controllers[2].bAnalogButtons[FV_GAMEPAD_B], "Inactive menu slots must be empty");
    sample(first.id);
    require(g_Controllers[0].bAnalogButtons[FV_GAMEPAD_A] == 255 &&
                !g_Controllers[0].bAnalogButtons[FV_GAMEPAD_B],
            "Controller ownership switch failed");
    SDL_SetJoystickVirtualAxis(SDL_GetGamepadJoystick(first.pad), SDL_GAMEPAD_AXIS_RIGHTX, 20000);
    SDL_SetJoystickVirtualAxis(SDL_GetGamepadJoystick(first.pad), SDL_GAMEPAD_AXIS_RIGHTY, -16000);
    SDL_UpdateGamepads();
    sample(first.id);
    require(g_Controllers[0].fX2 > .6f && g_Controllers[0].fY2 > .48f,
            "Active menu pad lost its preview rotation axes");
    sample(0);
    require(g_Controllers[0].fX2 == 0 && g_Controllers[0].fY2 == 0,
            "Preview rotation axes survived a switch back to keyboard");
    g_Controllers[0].dwLastMenuInput = MENU_INPUT_CODE_DOWN;
    g_Controllers[0].fTimeUntilRepeat = 10;
    sample(0);
    FrTranslateControllerInputs();
    require(g_Controllers[0].dwMenuInput == MENU_INPUT_CODE_DOWN,
            "First keyboard direction must not inherit controller repeat delay");
    keys.fill(false);
    keys[FrActionKey(8)] = true;
    sample(0);
    require(!(g_Controllers[0].wButtons & XINPUT_GAMEPAD_START),
            "Driving pause binding must not act as menu Start");
    first.button(SDL_GamepadButton(FrActionButton(4)), true);
    driving = true;
    sample(0);
    const auto before = g_Controllers[0];
    sample(second.id);
    require(g_Controllers[0].wButtons == before.wButtons && g_Controllers[0].fX1 == before.fX1 &&
                std::equal(std::begin(before.bAnalogButtons), std::end(before.bAnalogButtons),
                           std::begin(g_Controllers[0].bAnalogButtons)),
            "UI device change altered driving input");
    require(g_Controllers[0].wButtons & XINPUT_GAMEPAD_START, "Saved driving pause binding stopped working");
    require(g_Controllers[0].bAnalogButtons[FV_GAMEPAD_A] == 255,
            "Saved controller fire binding stopped working");
    keys.fill(false);
    keys[FrActionKey(FV_ACTION_RIGHT_CAR)] = true;
    sample(0);
    require(g_Controllers[0].bAnalogButtons[FV_GAMEPAD_WHITE] == 255,
            "Keyboard right-car binding stopped working");
    keys.fill(false);
    first.button(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, true);
    sample(0);
    require(g_Controllers[0].bAnalogButtons[FV_GAMEPAD_WHITE] == 255,
            "Controller right-car binding stopped working");
    // Sample every keyboard key with no gamepad attached. In particular Enter
    // must not fire unless explicitly bound. Escape is always a pause shortcut.
    SDL_Gamepad* noPads[4]{};
    const WORD directionFlags[] = {XINPUT_GAMEPAD_DPAD_UP, XINPUT_GAMEPAD_DPAD_DOWN,
                                    XINPUT_GAMEPAD_DPAD_LEFT, XINPUT_GAMEPAD_DPAD_RIGHT};
    const int actionSlots[] = {FV_GAMEPAD_A, FV_GAMEPAD_Y, FV_GAMEPAD_X, FV_GAMEPAD_BLACK,
                              -1, FV_GAMEPAD_WHITE, -1};
    for (int key = 1; key < SDL_SCANCODE_COUNT; ++key) {
        keys.fill(false);
        keys[key] = true;
        readControllers(noPads, keys.data(), SDL_KMOD_NONE, false, true, 0, false);
        WORD expected = 0;
        for (int action = 0; action < 4; ++action)
            if (FrActionKey(action) == key)
                expected |= directionFlags[action];
        if (FrActionKey(8) == key || key == SDL_SCANCODE_ESCAPE)
            expected |= XINPUT_GAMEPAD_START;
        if (FrActionKey(FV_ACTION_STANDINGS) == key)
            expected |= XINPUT_GAMEPAD_BACK;
        require(g_Controllers[0].wButtons == expected, "Keyboard bypassed configured driving bindings");
        require(!g_Controllers[0].bAnalogButtons[FV_GAMEPAD_B], "Menu Back leaked into driving input");
        for (int action = 4; action < FV_ACTION_COUNT; ++action)
            if (actionSlots[action - 4] >= 0)
                require((g_Controllers[0].bAnalogButtons[actionSlots[action - 4]] != 0) ==
                            (FrActionKey(action) == key),
                        "Keyboard action has an unconfigured shortcut or lost its binding");
    }
    keys.fill(false);
    for (int button = 0; button < SDL_GAMEPAD_BUTTON_COUNT; ++button)
        first.button(SDL_GamepadButton(button), false);
    for (auto button : {SDL_GAMEPAD_BUTTON_START, SDL_GAMEPAD_BUTTON_DPAD_UP,
                        SDL_GAMEPAD_BUTTON_DPAD_DOWN, SDL_GAMEPAD_BUTTON_DPAD_LEFT,
                        SDL_GAMEPAD_BUTTON_DPAD_RIGHT, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_BACK}) {
        first.button(button, true);
        sample(0);
        require(g_Controllers[0].wButtons ==
                    ((FrActionButton(8) == button ? XINPUT_GAMEPAD_START : 0) |
                     (FrActionButton(FV_ACTION_STANDINGS) == button ? XINPUT_GAMEPAD_BACK : 0)),
                "Controller digital shortcut bypassed saved pause/steering bindings");
        require(!g_Controllers[0].bAnalogButtons[FV_GAMEPAD_B],
                "Controller menu Back leaked into driving input");
        first.button(button, false);
    }
    keys[SDL_SCANCODE_RETURN] = true;
    driving = false;
    readControllers(noPads, keys.data(), SDL_KMOD_NONE, false, true, 0, true);
    require(g_Controllers[0].bAnalogButtons[FV_GAMEPAD_A] == 255,
            "Enter must still confirm in menus");
    keys.fill(false);
    keys[SDL_SCANCODE_ESCAPE] = true;
    readControllers(noPads, keys.data(), SDL_KMOD_NONE, false, true, 0, true);
    require(g_Controllers[0].bAnalogButtons[FV_GAMEPAD_B] == 255,
            "Escape must be available after leaving driving mode for results");
    for (auto button : {SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_START}) {
        first.button(button, true);
        sample(first.id);
        require(button == SDL_GAMEPAD_BUTTON_START
                    ? (g_Controllers[0].wButtons & XINPUT_GAMEPAD_START) != 0
                    : g_Controllers[0].bAnalogButtons[button == SDL_GAMEPAD_BUTTON_SOUTH
                                                          ? FV_GAMEPAD_A : FV_GAMEPAD_X] == 255,
                "Results confirmation must use fixed A/X/Start menu buttons");
        first.button(button, false);
    }
    // Simulate opening pause and resuming while holding the same physical key,
    // including menu owner changes which reset logical button repeat tracking.
    keys.fill(false);
    readControllers(noPads, keys.data(), SDL_KMOD_NONE, false, true, 0, false);
    FrTranslateControllerInputs();
    for (bool fromRace : {true, false}) {
        driving = fromRace;
        keys[SDL_SCANCODE_ESCAPE] = true;
        readControllers(noPads, keys.data(), SDL_KMOD_NONE, false, true, 0, false);
        FrTranslateControllerInputs();
        require(g_Controllers[0].dwMenuInput == (fromRace ? MENU_INPUT_CODE_START_BUTTON
                                                       : MENU_INPUT_CODE_B_BUTTON),
                "Fresh Escape must pause or resume");
        driving = !fromRace;
        for (int frame = 0; frame < 240; ++frame) {
            readControllers(noPads, keys.data(), SDL_KMOD_NONE, false, true, 0, frame == 0);
            FrTranslateControllerInputs();
            require(g_Controllers[0].dwMenuInput == MENU_INPUT_CODE_NONE,
                    "Held Escape repeated across pause/menu transition");
        }
        keys[SDL_SCANCODE_ESCAPE] = false;
        readControllers(noPads, keys.data(), SDL_KMOD_NONE, false, true, 0, false);
        FrTranslateControllerInputs();
    }
    // A controller can join before the keyboard; sampling must then follow
    // device identities, not SDL's enumeration slots or the last menu device.
    const auto savedSplit = FrSplitInput;
    FrSplitInput = {};
    FrSplitInput.active = FrSplitInput.joining = true;
    keys.fill(false); driving = false;
    first.button(SDL_GAMEPAD_BUTTON_START, false);
    second.button(SDL_GAMEPAD_BUTTON_START, false);
    sample(0);
    first.button(SDL_GAMEPAD_BUTTON_START, true); sample(0);
    keys[SDL_SCANCODE_RETURN] = true; sample(first.id);
    second.button(SDL_GAMEPAD_BUTTON_START, true); sample(second.id);
    require(FrSplitInput.count == 3 && FrSplitInput.devices[0] == first.id &&
            FrSplitInput.devices[1] == 0 && FrSplitInput.devices[2] == second.id,
            "Split join did not bind independent devices in join order");
    sample(0);
    require(FrSplitInput.count == 3, "Held Start joined more than once");
    first.button(SDL_GAMEPAD_BUTTON_START, false); second.button(SDL_GAMEPAD_BUTTON_START, false);
    keys.fill(false); keys[FrActionKey(0)] = true;
    driving = true; FrSplitInput.joining = false;
    sample(second.id);
    require((g_Controllers[1].wButtons & XINPUT_GAMEPAD_DPAD_UP) &&
            !(g_Controllers[0].wButtons & XINPUT_GAMEPAD_DPAD_UP) &&
            !(g_Controllers[2].wButtons & XINPUT_GAMEPAD_DPAD_UP),
            "Split keyboard accelerated another player's car");
    SDL_Gamepad* reordered[] = {second.pad, first.pad, nullptr, nullptr};
    first.button(SDL_GamepadButton(FrActionButton(4)), true);
    readControllers(reordered, keys.data(), SDL_KMOD_NONE, false, true, second.id, true);
    require(g_Controllers[0].bAnalogButtons[FV_GAMEPAD_A] && !g_Controllers[2].bAnalogButtons[FV_GAMEPAD_A],
            "Split device assignment changed after enumeration reorder");
    first.button(SDL_GamepadButton(FrActionButton(4)), false);
    FrSplitInput = savedSplit;
    puts("PASS split input: join order, held Start, keyboard isolation, stable device identity");
    escapeHeld = savedEscapeHeld;
    driving = savedDriving;
    std::copy(saved.begin(), saved.end(), g_Controllers);
    puts("PASS mixed menu input: keyboard, two controllers, held buttons, repeat reset, independent driving "
         "bindings");
}
