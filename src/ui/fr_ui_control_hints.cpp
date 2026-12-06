#include "race/fr_race_split_screen.h"
#include "race/fr_custom_championship.h"
#include "editor/fr_editor_track_ui.h"
#include "ui/fr_ui_control_hints.h"
#include "ui/fr_ui_car_preview.h"
#include "nav/fr_nav_route_guide.h"
#include "input/fr_input_yaw_settings.h"
#include "camera/fr_camera_weapon_view.h"
#include "network/fr_network_session.h"
#include "render/fr_render_canvas.h"
#include "platform/fr_platform_sdl_platform.h"
#include "race/fr_race_backdrop.h"
#include <array>
#include <fstream>
#include <map>
#include <regex>
#include <string>
#include <vector>
#include <algorithm>
#include <stdexcept>
#include "system/fr_system_engine.h"
#include "system/fr_system_globals.h"
#include "ui/fr_ui_menu.h"
#include "ui/fr_ui_menu_text.h"
#include "ui/fr_ui_menu_draw.h"
#include "ui/fr_ui_font.h"
#include "ui/fr_ui_text.h"
#include "ui/fr_ui_show_message.h"
#include "level/fr_level_loader.h"
#include "render/fr_render_hud.h"
#undef bool
extern long FrNameUsesPanel();
extern long FrNameEnteringAddress();
extern MENU Menu_TopLevel, Menu_CarSelect, Menu_CarSelected, Menu_TrackSelect, Menu_EnterName, HelpWeapons;
extern MENU FrVideoMenu, FrControlsMenu, Menu_InGame, Menu_GameSettings, Menu_SplashScreen;
extern MENU FrNewRaceMenu;
const WCHAR* FrNextRaceVariantLabel(long reverse);
extern MENU Menu_WaitingRoom;
namespace {
struct Rect {
    float x, y, w, h;
};
struct Atlas {
    FrTexture* texture = nullptr;
    std::map<std::string, Rect> sprites;
};
std::array<Atlas, 4> atlases;
const char* files[] = {"keyboard-mouse", "xbox-series", "playstation-series", "steam-deck"};
const char* prefixes[] = {"keyboard_", "xbox_", "playstation_", "steamdeck_"};
enum Icon { Select, Back, Navigate, Horizontal, Up, Down, Letters, Delete, Car, Mirror };
struct Hint {
    Icon icon;
    const wchar_t* text;
};
std::string sprite(long device, Icon icon) {
    if (device == FV_PROMPT_KEYBOARD) {
        if (icon == Letters)
            return "keyboard";
        const char* keys[] = {"enter",    "escape",     "arrows_vertical", "arrows_horizontal",
                              "arrow_up", "arrow_down", "shift",           "backspace",
                              "y", "x"};
        // The keyboard atlas calls the single-arrow keys 'arrow_up/down'.
        return std::string("keyboard_") + keys[icon];
    }
    if (icon == Car)
        icon = Letters;
    if (icon == Mirror)
        icon = Delete;
    const char* names[] = {"button_a", "button_b",  "dpad_vertical", "dpad_horizontal",
                           "dpad_up",  "dpad_down", "button_y",      "button_x"};
    const char* name = names[icon];
    if (device == FV_PROMPT_XBOX) {
        if (icon == Select)
            name = "button_color_a";
        if (icon == Back)
            name = "button_color_b";
        if (icon == Letters)
            name = "button_color_y";
        if (icon == Delete)
            name = "button_color_x";
    }
    if (device == FV_PROMPT_PLAYSTATION) {
        if (icon == Select)
            name = "button_cross";
        if (icon == Back)
            name = "button_circle";
        if (icon == Letters)
            name = "button_triangle";
        if (icon == Delete)
            name = "button_square";
    }
    return std::string(prefixes[device]) + name;
}
void quad(FrTexture* texture, float x, float y, float w, float h, Rect uv, unsigned color) {
    auto& state = fr::canvasState();
    state.texture = texture;
    state.blend = true;
    state.alphaTest = false;
    state.alphaModulate = true;
    state.depthTest = state.depthWrite = state.fog = false;
    state.wrap = false;
    state.source = fr::SourceAlpha;
    state.destination = fr::InverseSourceAlpha;
    fr::ScreenVertex v[4]{};
    v[0].p = {x, y, 0, 1};
    v[1].p = {x + w, y, 0, 1};
    v[2].p = {x + w, y + h, 0, 1};
    v[3].p = {x, y + h, 0, 1};
    for (auto& vertex : v)
        vertex.color = color;
    v[0].tu = v[3].tu = uv.x;
    v[1].tu = v[2].tu = uv.x + uv.w;
    v[0].tv = v[1].tv = uv.y;
    v[2].tv = v[3].tv = uv.y + uv.h;
    fr::drawScreen(fr::Primitive::Quads, v, 4);
}
std::vector<Hint> hints(FrMenuHeader* header, long device) {
    std::vector<Hint> out;
    auto* menu = header->activeMenu;
    if (menu == &Menu_SplashScreen)
        return out;
    if (FrBindingPending())
        return {{Back, TEXT_TABLE(TEXT_CANCEL)}};
    if (fr_online::lanBrowserVisible())
        return {{Navigate, L"Choose"}, {Select, L"Join / Select"}, {Delete, L"Refresh"}, {Back, TEXT_TABLE(TEXT_BACK)}};
    if (fr_online::multiplayerOptionsVisible()) {
        if (fr_online::host())
            return {
                {Navigate, TEXT_TABLE(TEXT_SCROLL)}, {Horizontal, L"Change"}, {Back, TEXT_TABLE(TEXT_BACK)}};
        return {{Back, TEXT_TABLE(TEXT_BACK)}};
    }
    if (menu == &Menu_Message) {
        // The old message menu can remain visible during a state transition.
        auto* message = dynamic_cast<CShowSimpleMessage*>(g_pActiveStateEngine);
        if (!message)
            return out;
        auto label = [](const wchar_t* text) {
            if (text && *text >= 0x80 && *text <= 0x8f)
                ++text;
            while (text && *text == L' ')
                ++text;
            return text;
        };
        if (message->m_strForward)
            out.push_back({Select, label(message->m_strForward)});
        if (message->m_strBackward)
            out.push_back({Back, label(message->m_strBackward)});
        return out;
    }
    if (menu->TextIndex == TEXT_WAITINGROOM) {
        if (fr_online::hostClosing())
            return {{Select, fr_online::host() ? L"Close session" : L"Leave session"},
                    {Back, TEXT_TABLE(TEXT_CANCEL)}};
        return {{Navigate, TEXT_TABLE(TEXT_SCROLL)},
                {Select, TEXT_TABLE(TEXT_SELECT)},
                {Back, fr_online::host() ? L"Close session" : L"Leave session"}};
    }
    if (menu->TextIndex == TEXT_JOININGGAME)
        return {{Back, TEXT_TABLE(TEXT_BACK)}};
    if (menu->TextIndex == TEXT_JOINGAME) {
        if (device == FV_PROMPT_KEYBOARD)
            out = {{Letters, L"Type IP"}, {Delete, L"Delete"}};
        out.push_back({Select, TEXT_TABLE(TEXT_JOINGAME)});
        out.push_back({Back, TEXT_TABLE(TEXT_BACK)});
        return out;
    }
    if (menu == &Menu_TrackSelect) {
        out = {{Horizontal, TEXT_TABLE(TEXT_SELECTTRACK)}};
        out.push_back({Up, L"Mirror"}); out.push_back({Down, L"Reverse"});
    }
    else if (menu == &Menu_CarSelect || menu == &Menu_CarSelected)
        out = {{Horizontal, menu == &Menu_CarSelect && !FrCarSelectorSkinMode() ? TEXT_TABLE(TEXT_SELECTCAR) : L"Paint"}};
    else if (menu == &Menu_EnterName) {
        if ((FrNameUsesPanel() ? FrLastInputDevice() : device) == FV_PROMPT_KEYBOARD)
            out = {{Letters, FrNameEnteringAddress() ? L"Type address" : L"Type name"}, {Delete, L"Delete"}};
        else if (FrNameUsesPanel())
            out = {{Navigate, L"Character"}, {Letters, TEXT_TABLE(TEXT_ENTERNAME_MORELETTERS)}, {Delete, L"Delete"}};
        else
            out = {{Horizontal, L"Character"}, {Letters, TEXT_TABLE(TEXT_ENTERNAME_MORELETTERS)}};
    } else if (menu == &HelpWeapons)
        out = {{Horizontal, TEXT_TABLE(TEXT_SCROLL)}};
    else if (header->menuItemCount > 1)
        out = {{Navigate, TEXT_TABLE(TEXT_SCROLL)}};
    if (menu->TextIndex == TEXT_PROGRESSTABLE) return {{Back, TEXT_TABLE(TEXT_BACK)}};
    // Input may have moved the selection this frame; m_pCurrentItem still
    // refers to the row that received input until the following update.
    const int index = menu->CurrentItemIndex;
    auto* item = index >= 0 && index < header->menuItemCount ? header->menuItems[index] : nullptr;
    if (menu == &Menu_GameSettings && item) {
        switch (item->TextIndex) {
            case TEXT_NUMBEROFCARS:
            case TEXT_NUMBEROFLAPS:
            case TEXT_UNITS:
            case TEXT_RANDOM_CARS:
            case TEXT_RANDOM_TRACK:
            case TEXT_PICKUPS:
                out.push_back({Horizontal, L"Change"});
                break;
        }
    }
    if (FrIsRouteGuideSetting(item) || FrIsWeaponCameraSetting(item) || FrIsYawSteeringSetting(item) ||
        menu == &FrVideoMenu ||
        (menu == &FrControlsMenu &&
         (menu->CurrentItemIndex == 0 || menu->CurrentItemIndex == FV_ACTION_COUNT + 1)) ||
        (menu == &FrNewRaceMenu && menu->CurrentItemIndex < 5) ||
        (menu == &Menu_InGame && item && item->TextIndex == TEXT_STARTNEXTRACE && item->DataWidth > 0))
        out.push_back({Horizontal, L"Change"});
    if (!menu->InputFunc && item &&
        (item->InputAction[MENU_INPUT_LEFT] || item->InputAction[MENU_INPUT_RIGHT]))
        out.push_back({Horizontal, L"Change"});
    if (FrMenuItemIsValueSelector(item) ||
        (menu == &FrNewRaceMenu && index < header->menuItemCount - 1))
        out.push_back({Select, L"Next"});
    else if (FrIsYawSteeringSetting(item) ||
        (menu->InputFunc ? (menu != &HelpWeapons && menu != &Menu_GameSettings)
                         : item && item->InputAction[MENU_INPUT_SELECT]))
        out.push_back({Select, TEXT_TABLE(TEXT_SELECT)});
    if (FrCustomCanRemoveTrack(header)) out.push_back({Delete, L"Remove track"});
    if (menu == &FrNewRaceMenu && index == 0) {
        out.push_back({Mirror, FrNextRaceVariantLabel(false)});
        out.push_back({Car, FrNextRaceVariantLabel(true)});
    }
    if (menu != &Menu_TopLevel && (menu->InputFunc || (item && item->InputAction[MENU_INPUT_BACK])))
        out.push_back({Back, TEXT_TABLE(TEXT_BACK)});
    return out;
}
} // namespace
void FrLoadMenuHints() {
    const std::regex entry(
        R"xml(<SubTexture\s+name="([^"]+)"\s+x="([0-9]+)"\s+y="([0-9]+)"\s+width="([0-9]+)"\s+height="([0-9]+)"\s*/>)xml");
    for (int i = 0; i < 4; ++i) {
        auto& atlas = atlases[i];
        if (atlas.texture)
            continue;
        const std::string base = std::string("gfx/") + files[i] + "_sheet_double";
        atlas.texture = FrLoadBitmapTexture((base + ".png").c_str(), nullptr, true);
        std::ifstream input(base + ".xml");
        if (!input)
            throw std::runtime_error("Missing prompt atlas: " + base);
        const std::string xml((std::istreambuf_iterator<char>(input)), {});
        for (std::sregex_iterator it(xml.begin(), xml.end(), entry), end; it != end; ++it) {
            const auto& m = *it;
            Rect r{std::stof(m[2]), std::stof(m[3]), std::stof(m[4]), std::stof(m[5])};
            if (r.w <= 0 || r.h <= 0 || r.x + r.w > atlas.texture->width || r.y + r.h > atlas.texture->height)
                throw std::runtime_error("Invalid prompt atlas rectangle");
            // Supplied sheets use a bottom-left XML origin; PNG pixels are top-down.
            r.y = atlas.texture->height - r.y - r.h;
            atlas.sprites.emplace(m[1].str(), r);
        }
        for (int k = Select; k <= Mirror; ++k)
            if (!atlas.sprites.count(sprite(i, Icon(k))))
                throw std::runtime_error("Missing prompt icon: " + sprite(i, Icon(k)));
    }
}
void FrFreeMenuHints() {
    for (auto& a : atlases) {
        if (a.texture)
            a.texture->Release();
        a.texture = nullptr;
        a.sprites.clear();
    }
}
void FrDrawMenuHints(FrMenuHeader* header, long animatePause) {
    if (FrSplitLobbyVisible() || FrTrackEditorVisible()) return;
    static float pauseProgress = 0;
    const bool standings = animatePause && (GameSettings.GameType == GAMETYPE_CHAMPIONSHIP || FrSplitChampionshipTableVisible()) &&
                           ChampionshipEndMode == CHAMPIONSHIP_END_QUALIFIED;
    if (!header || !g_pFont || (!standings &&
        (!header->activeMenu || header->m_State == MENU_STATE_OFFSCREEN))) {
        pauseProgress = 0;
        return;
    }
    if (animatePause) {
        const bool leaving = standings ? FrChampionshipTableLeaving() != 0 :
            header->m_State == MENU_STATE_LEAVING && !header->pendingMenu;
        const float step = (std::max)(0.f, RealTimeStep) / .2f;
        pauseProgress = (std::clamp)(pauseProgress + (leaving ? -step : step), 0.f, 1.f);
    } else {
        pauseProgress = 0;
    }
    const long device = FrBindingPending() && !FrPromptStyle() ? FV_PROMPT_KEYBOARD : FrActivePromptDevice();
    auto items = standings ? std::vector<Hint>{{Select, L"Continue"}} : hints(header, device);
    if (items.empty())
        return;
    const auto saved = fr::canvasState();
    const float sx = g_pFont->m_fXScaleFactor, sy = g_pFont->m_fYScaleFactor, slant = g_pFont->m_fSlantFactor;
    const float cx = g_pFont->m_fCursorX, cy = g_pFont->m_fCursorY;
    g_pFont->SetScaleFactors(.58f, .58f);
    g_pFont->SetSlantFactor(0);
    // Leave room for the shared dialog frame and its four-pixel soft shadow.
    const float right = 640 + FrWideOffset() - 16, bottom = 480 + FrTallOffset() - 14;
    // Keep the waiting-room controls beside the full-height player list.
    const float available =
        header->activeMenu == &Menu_WaitingRoom ? 220.f : (std::min)(600.f, 640 + 2 * FrWideOffset() - 40);
    struct Row {
        size_t begin, end;
        float width;
    };
    std::vector<Row> rows;
    size_t first = 0;
    float width = 0;
    for (size_t i = 0; i < items.size(); ++i) {
        const float w = 30 + g_pFont->GetTextWidth(items[i].text) + 16;
        if (i > first && width + w > available) {
            rows.push_back({first, i, width});
            first = i;
            width = 0;
        }
        width += w;
    }
    rows.push_back({first, items.size(), width});
    float y = bottom - rows.size() * 30;
    if (animatePause) {
        const float eased = pauseProgress * pauseProgress * (3.f - 2.f * pauseProgress);
        y += (float(rows.size()) * 30 + 24.f) * (1.f - eased);
    }
    float boxWidth = 0;
    for (const auto& row : rows)
        boxWidth = (std::max)(boxWidth, row.width);
    DrawNewSpruBox(right - boxWidth - 8, y - 4, boxWidth + 12, float(rows.size()) * 30 + 8);
    auto& atlas = atlases[device];
    for (const auto& row : rows) {
        float x = right - row.width;
        for (size_t i = row.begin; i < row.end; ++i) {
            const Rect r = atlas.sprites.at(sprite(device, items[i].icon));
            const float w = 24 * r.w / r.h;
            quad(atlas.texture, x + (24 - w) / 2, y + 2, w, 24, r, 0xffffffff);
            float tw = 0, th = 0;
            g_pFont->GetTextExtent(items[i].text, &tw, &th);
            g_pFont->Begin();
            g_pFont->DrawText(x + 30, y + (28 - th) * .5f, 0xffffffff, items[i].text);
            g_pFont->End();
            x += 30 + tw + 16;
        }
        y += 30;
    }
    g_pFont->SetScaleFactors(sx, sy);
    g_pFont->SetSlantFactor(slant);
    g_pFont->m_fCursorX = cx;
    g_pFont->m_fCursorY = cy;
    fr::canvasState() = saved;
}

// Photo controls share the menu atlases, frame and font, but stay anchored to
// the bottom edge and wrap whole icon/label groups on narrower displays.
static float DrawSceneHints(int editorMode, bool hasVariants = false, bool hasAlternate = false) {
    const long device = FrLastInputDevice() == FV_PROMPT_KEYBOARD ? FV_PROMPT_KEYBOARD
        : (FrActivePromptDevice() == FV_PROMPT_KEYBOARD ? FrLastInputDevice() : FrActivePromptDevice());
    struct PhotoHint { std::vector<std::string> icons; const wchar_t* label; float width = 0; };
    std::vector<PhotoHint> items;
    if(device == FV_PROMPT_KEYBOARD) {
        items = {{{"keyboard_w","keyboard_a","keyboard_s","keyboard_d"},L"Move"},
                 {{"mouse_right"},L"Hold to look"}, {{"keyboard_q","keyboard_e"},L"Up / down"},
                 {{"keyboard_z","keyboard_c"},L"Roll"}, {{"mouse_scroll"},L"FOV"},
                 {{"keyboard_shift"},L"Faster"}, {{"mouse_left"},L"Save photo"}, {{"keyboard_h"},L"Hide HUD"}, {{"keyboard_escape"},L"Back"}};
    } else {
        const std::string prefix = prefixes[device];
        const bool ps = device == FV_PROMPT_PLAYSTATION, steam = device == FV_PROMPT_STEAMDECK;
        items = {{{prefix+"stick_l"},L"Move"}, {{prefix+"stick_r"},L"Look"},
                 {{prefix+(ps?"trigger_r2":steam?"button_r2":"rt"),prefix+(ps?"trigger_l2":steam?"button_l2":"lt")},L"Up / down"},
                 {{prefix+(ps?"trigger_l1":steam?"button_l1":"lb"),prefix+(ps?"trigger_r1":steam?"button_r1":"rb")},L"Roll"},
                 {{prefix+"dpad_vertical"},L"FOV"}, {{sprite(device,Select)},L"Save photo"}, {{prefix+(ps?"button_square":"button_x")},L"Hide HUD"}, {{sprite(device,Back)},L"Back"}};
    }
    const int objectRotationMode = editorMode;
    if (editorMode >= 7 && editorMode <= 9) editorMode = 2;
    if (editorMode >= 0) {
        const bool keyboard = device == FV_PROMPT_KEYBOARD;
        items = {{{sprite(device, Select)}, editorMode == 2 ? L"Place" : L"Select"},
                 {{sprite(device, Back)}, editorMode == 2 ? L"Menu" : L"Back"}};
        if (editorMode == 6) {
            items.insert(items.begin(), {{sprite(device, Horizontal)}, L"Object"});
            items.insert(items.begin()+1, {{sprite(device, Navigate)}, L"Category"});
            items.push_back({{keyboard ? "keyboard_x" : sprite(device, Delete)}, L"Search"});
        } else if (editorMode == 1) {
            items.insert(items.begin(), {{sprite(device, Horizontal)}, L"Module"});
            if (hasVariants)
                items.insert(items.begin() + 1, {{sprite(device, Navigate)}, L"Variant"});
            if (hasAlternate)
                items.push_back({{keyboard ? "keyboard_x" : sprite(device, Delete)}, L"Style"});
        } else if (editorMode == 2) {
            items.insert(items.begin(), {{keyboard ? "keyboard_arrows" : std::string(prefixes[device]) + "dpad"}, L"Move"});
            if (objectRotationMode != 9)
                items.push_back({{keyboard ? "keyboard_space" : sprite(device, Delete)},
                    objectRotationMode == 7 ? L"Rotate horizontal" : objectRotationMode == 8 ? L"Rotate vertical" : L"Rotate"});
            if (objectRotationMode == 7 || objectRotationMode == 8)
                items.push_back({{"keyboard_r"}, L"Rotation axis"});
            items.push_back({{keyboard ? "keyboard_delete" : sprite(device, Letters)}, L"Erase"});
            items.push_back({{"keyboard_page_up","keyboard_page_down"}, L"Height"});
            if (hasVariants)
                items.push_back({{"keyboard_z", "keyboard_c"}, L"Variant"});
            if (hasAlternate)
                items.push_back({{"keyboard_x"}, L"Style"});
        } else if (editorMode == 5) {
            items.insert(items.begin(), {{"keyboard"}, L"Track name"});
        } else if (editorMode == 4) {
            items.insert(items.begin(), {{keyboard ? "keyboard_arrows" : std::string(prefixes[device]) + "dpad"}, L"Navigate / change"});
        } else if (editorMode == 0 || editorMode == 3) {
            items.insert(items.begin(), {{sprite(device, Navigate)}, L"Navigate"});
        }
        if (editorMode == 0 || editorMode == 2) {
            items.push_back({{"mouse_right"}, L"Orbit"});
            items.push_back({{"keyboard_w","keyboard_a","keyboard_s","keyboard_d"}, L"Pan"});
            items.push_back({{"mouse_scroll"}, L"Zoom"});
            items.push_back({{"keyboard_g"}, L"Grid"});
            items.push_back({{"keyboard_f5"}, L"Test drive"});
        }
    }
    const auto saved = fr::canvasState();
    const float sx=g_pFont->m_fXScaleFactor, sy=g_pFont->m_fYScaleFactor, slant=g_pFont->m_fSlantFactor;
    const float cx=g_pFont->m_fCursorX, cy=g_pFont->m_fCursorY;
    g_pFont->SetScaleFactors(.58f,.58f); g_pFont->SetSlantFactor(0);
    const float available=640+2*FrWideOffset()-48;
    struct Row { size_t first,last; float width; };
    std::vector<Row> rows;
    size_t first=0; float width=0;
    for(size_t i=0;i<items.size();++i) {
        items[i].width=26.f*items[i].icons.size()+6+g_pFont->GetTextWidth(items[i].label)+20;
        if(i>first && width+items[i].width>available) { rows.push_back({first,i,width}); first=i; width=0; }
        width+=items[i].width;
    }
    rows.push_back({first,items.size(),width});
    const float top=480+FrTallOffset()-16-32*rows.size();
    float boxWidth=0;
    for(const auto& row:rows) boxWidth=(std::max)(boxWidth,row.width);
    const float boxLeft = editorMode >= 0 ? 640 + FrWideOffset() - 24 - boxWidth : 320 - boxWidth*.5f;
    DrawNewSpruBox(boxLeft-8,top-4,boxWidth+16,32.f*rows.size()+8);
    auto& atlas=atlases[device];
    float y=top;
    for(const auto& row:rows) {
        float x=editorMode >= 0 ? 640 + FrWideOffset() - 24 - row.width : 320-row.width*.5f;
        for(size_t i=row.first;i<row.last;++i) {
            for(const auto& name:items[i].icons) {
                auto& iconAtlas = (name.rfind("keyboard_", 0) == 0 || name.rfind("mouse_", 0) == 0) ? atlases[FV_PROMPT_KEYBOARD] : atlas;
                const auto found = iconAtlas.sprites.find(name);
                if (found == iconAtlas.sprites.end()) continue;
                const auto r=found->second;
                const float w=24*r.w/r.h;
                quad(iconAtlas.texture,x+(24-w)*.5f,y+2,w,24,r,0xffffffff); x+=26;
            }
            float tw,th; g_pFont->GetTextExtent(items[i].label,&tw,&th);
            g_pFont->Begin(); g_pFont->DrawText(x+6,y+(28-th)*.5f,0xffffffff,items[i].label); g_pFont->End();
            x+=6+tw+20;
        }
        y+=32;
    }
    g_pFont->SetScaleFactors(sx,sy); g_pFont->SetSlantFactor(slant);
    g_pFont->m_fCursorX=cx; g_pFont->m_fCursorY=cy;
    fr::canvasState()=saved;
    return top;
}

float FrDrawPhotoHints() { return DrawSceneHints(-1); }
void FrDrawEditorHints(int mode, bool hasVariants, bool hasAlternate) {
    DrawSceneHints(mode, hasVariants, hasAlternate);
}

void FrDrawReplayBinding(int action, float x, float y) {
    const long device = FrLastInputDevice() == FV_PROMPT_KEYBOARD ? FV_PROMPT_KEYBOARD
        : (FrActivePromptDevice() == FV_PROMPT_KEYBOARD ? FrLastInputDevice() : FrActivePromptDevice());
    std::string name;
    if(device==FV_PROMPT_KEYBOARD) {
        const char* names[]={"keyboard_space","keyboard_arrow_left","keyboard_arrow_right","keyboard_s","keyboard_p","keyboard_c","keyboard_escape","keyboard_f","keyboard_h"};
        name=names[action];
    } else {
        const bool ps=device==FV_PROMPT_PLAYSTATION, steam=device==FV_PROMPT_STEAMDECK;
        const std::string prefix=prefixes[device];
        const std::string names[]={sprite(device,Select),prefix+(ps?"trigger_l2":steam?"button_l2":"lt"),
            prefix+(ps?"trigger_r2":steam?"button_r2":"rt"),prefix+"dpad_up",
            prefix+(ps?"trigger_l1":steam?"button_l1":"lb"),prefix+(ps?"trigger_r1":steam?"button_r1":"rb"),
            sprite(device,Back),prefix+(ps?"button_triangle":"button_y"),prefix+(ps?"button_square":"button_x")};
        name=names[action];
    }
    auto& atlas=atlases[device];
    auto found=atlas.sprites.find(name);
    if(found==atlas.sprites.end()) return;
    const auto r=found->second;
    const float width=22*r.w/r.h;
    const auto saved=fr::canvasState();
    quad(atlas.texture,x-width*.5f,y,width,22,r,0xffffffff);
    fr::canvasState()=saved;
}
