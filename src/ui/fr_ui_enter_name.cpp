
#include <filesystem>
#include "level/fr_level_multiplayer_catalogue.h"
#include "system/fr_system_asset_scope.h"
#include "race/fr_race_split_screen.h"
#include "network/fr_network_session.h"
#include "platform/fr_platform_engine_compat.h"
#include "render/fr_render_frame.h"
#include "platform/fr_platform_sdl_platform.h"
#include "race/fr_race_backdrop.h"
//-----------------------------------------------------------------------------
// File: fr_ui_enter_name.cpp
//
// Desc:
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include "system/fr_system_engine.h"
#include "sound/fr_sound_effect_engine.h"
#include "system/fr_system_globals.h"
#include "render/fr_render_lighting.h"
#include "render/fr_render_mirrors.h"
#include "camera/fr_camera_camera.h"
#include "object/fr_object_factory.h"
#include "system/fr_system_timing.h"
#include "ui/fr_ui_text.h"
#include "race/fr_race_cheats.h"
#include "system/fr_system_settings.h"
#include "ui/fr_ui_menu.h"
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_state_engine.h"
#include "ui/fr_ui_menu_text.h"
#include "ui/fr_ui_menu_draw.h"
#include "ui/fr_ui_select_car.h"
#include "ui/fr_ui_select_track.h"
#include "ui/fr_ui_show_message.h"
#include "ui/fr_ui_waiting_room.h"
#include "ui/fr_ui_race_overview.h"
#include "ui/fr_ui_enter_name.h"
#ifndef FREEVOLT_OFFLINE
#include "network/fr_network_service_compat.h"
#endif

#define MENU_NAMESELECT_XPOS 320.0f
#define MENU_NAMESELECT_YPOS 130.0f

static VOID CreatePlayerNameMenu(FrMenuHeader* menuHeader, MENU* pMenu);
static BOOL HandlePlayerNameMenu(FrMenuHeader* menuHeader, DWORD dwInput);
static BOOL PlayerNamePrevChar();
static BOOL PlayerNameNextChar();
static BOOL PlayerNameSelectChar();
static VOID DrawPlayerName(FrMenuHeader* menuHeader, MENU* pMenu, FrMenuItem* menuItem, int itemIndex);

static BOOL g_bNameEntered = FALSE;
static int nameKeyboardKey = NAMESELECT_END;
struct TextEntryRequest {
    char text[254]{};
    bool ipAddress = false;
    int position = 0, selection = NAMESELECT_END, limit = 24;
    const wchar_t* title = nullptr;
    void (*accept)(const char*) = nullptr;
} textEntry;
long FrNameEnteringAddress() { return textEntry.accept && textEntry.ipAddress; }
static bool textEntryPending = false;
static char* entryText() { return textEntry.accept ? textEntry.text : gTitleScreenVars.pCurrentPlayer->nameEnter; }
static int& entryPosition() { return textEntry.accept ? textEntry.position : gTitleScreenVars.pCurrentPlayer->nameEnterPos; }
static int& entrySelection() { return textEntry.accept ? textEntry.selection : gTitleScreenVars.pCurrentPlayer->nameSelectPos; }
static int entryLimit() { return textEntry.accept ? textEntry.limit : MAX_PLAYER_NAME - 1; }
static long nameWheelHasSeparatePages = TRUE;
long FrNameUsesPanel() {
    return textEntry.accept || FrBackdropRacing || FrSplitInput.active ||
           (!nameWheelHasSeparatePages && FrLastInputDevice() != FV_PROMPT_KEYBOARD);
}
void FrEnterText(const wchar_t* title, const char* initial, int limit, void (*accept)(const char*), bool ipAddress) {
    textEntry = {};
    textEntry.title = title;
    textEntry.limit = limit < 1 ? 1 : limit > 253 ? 253 : limit;
    textEntry.ipAddress = ipAddress;
    strncpy(textEntry.text, initial, textEntry.limit);
    textEntry.accept = accept;
    textEntryPending = true;
    g_EnterNameStateEngine.MakeActive();
}

// Object init functions
static long InitNameWheel(OBJECT* obj, FrObjectInitArg* flags);
static void UpdateNameWheel(OBJECT* obj);
static void FreeNameWheel(OBJECT* obj);
static void RenderNameWheel(OBJECT* obj);

extern void InitNameWheelStuff();

static OBJECT* gNameWheel = NULL;
static BYTE g_NameWheelUpperCaseLetters[MAX_NAMESELECTCHARS + 1] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ .\x081\x080";
static BYTE g_NameWheelLowerCaseLetters[MAX_NAMESELECTCHARS + 1] = "abcdefghijklmnopqrstuvwxyz ?\x081\x080";
static BYTE g_NameWheelSymbols[MAX_NAMESELECTCHARS + 1] = "0123456789()@#$%^&*-+=:;'\"[]\x081\x080";
static BYTE* g_pNameWheelLetters = g_NameWheelUpperCaseLetters;

static D3DTexture* g_pNameWheelTexture_LowerCase = NULL;
static D3DTexture* g_pNameWheelTexture_UpperCase = NULL;
static D3DTexture* g_pNameWheelTexture_Symbols = NULL;

// Register the object init data
REGISTER_OBJECT(OBJECT_TYPE_NAMEWHEEL, InitNameWheel, sizeof(NAMEWHEEL_OBJ));

////////////////////////////////////////////////////////////////
//
// InitNameWheel:
//
////////////////////////////////////////////////////////////////
static long InitNameWheel(OBJECT* obj, FrObjectInitArg* flags) {
    NAMEWHEEL_OBJ* data = (NAMEWHEEL_OBJ*)obj->Data;

    // Models
    data->StandModel = LoadOneLevelModel(LEVEL_MODEL_NAMESTAND, TRUE, obj->renderflag, 0);
    data->WheelModel = LoadOneLevelModel(LEVEL_MODEL_NAMEWHEEL, TRUE, obj->renderflag, 0);

    // No collision
    obj->CollType = COLL_TYPE_NONE;
    obj->body.CollSkin.AllowObjColls = FALSE;
    obj->body.CollSkin.AllowWorldColls = FALSE;

    // handlers
    obj->renderhandler = (RENDER_HANDLER)RenderNameWheel;
    obj->aihandler = (AI_HANDLER)UpdateNameWheel;
    obj->freehandler = (FREE_HANDLER)FreeNameWheel;

    // Init Data
    //    data->Angle = 0;
    //    data->DestAngle = 0;
    gTitleScreenVars.pCurrentPlayer->nameWheelAngle = 0;
    gTitleScreenVars.pCurrentPlayer->nameWheelDestAngle = 0;
    SetVec(&data->WheelPos, 0, -490, -80);

#ifdef FREEVOLT_OFFLINE
    const std::string base = FrFrontendDirectory() + "/" + FrFrontendName + "d";
    bool separatePages = true;
    for (int page = 0; page < 3; ++page) {
        const auto path = base + std::to_string(page) + ".bmp";
        if (!std::filesystem::is_regular_file(FrResolveAsset(path.c_str())))
            separatePages = false;
    }
    nameWheelHasSeparatePages = separatePages;
    auto loadPage = [&](int page) {
        const auto path = base + (separatePages ? std::to_string(page) : "") + ".bmp";
        return FrLoadBitmapTexture(path.c_str(), nullptr, false);
    };
    g_pNameWheelTexture_UpperCase = loadPage(0);
    g_pNameWheelTexture_LowerCase = loadPage(1);
    g_pNameWheelTexture_Symbols = loadPage(2);
#else
    if (World.m_pXBR != NULL) {
        // Get the textures for the namewheel
        g_pNameWheelTexture_UpperCase = World.m_pXBR->GetTexture("FrontEndd0");
        g_pNameWheelTexture_LowerCase = World.m_pXBR->GetTexture("FrontEndd1");
        g_pNameWheelTexture_Symbols = World.m_pXBR->GetTexture("FrontEndd2");

        // $TODO: there's an unnecessary release on textures when the level
        // is exitted, so we have a temporary AddRef here as a workaround
        g_pNameWheelTexture_UpperCase->AddRef();
        g_pNameWheelTexture_LowerCase->AddRef();
        g_pNameWheelTexture_Symbols->AddRef();
    }

#endif
    return TRUE;
}

////////////////////////////////////////////////////////////////
//
// FreeNameWheel
//
////////////////////////////////////////////////////////////////
void FreeNameWheel(OBJECT* obj) {
    NAMEWHEEL_OBJ* data = (NAMEWHEEL_OBJ*)obj->Data;
    // FreeModel(&data->StandModel, 1);
    // FreeModel(&data->WheelModel, 1);
}

void InitNameWheelStuff() {
    gNameWheel = NextObjectOfType(OBJ_ObjectHead, OBJECT_TYPE_NAMEWHEEL);
    if (!gNameWheel)
        nameWheelHasSeparatePages = FALSE;
}

////////////////////////////////////////////////////////////////
//
// UpdateNameWheel:
//
////////////////////////////////////////////////////////////////
void UpdateNameWheel(OBJECT* obj) {
    NAMEWHEEL_OBJ* data = (NAMEWHEEL_OBJ*)obj->Data;

    gTitleScreenVars.pCurrentPlayer->nameWheelDestAngle =
        (FLOAT)(entrySelection()) / (MAX_NAMESELECTCHARS);

    // Update wheel angle
    FLOAT angle =
        gTitleScreenVars.pCurrentPlayer->nameWheelDestAngle - gTitleScreenVars.pCurrentPlayer->nameWheelAngle;
    GoodWrap(&angle, -HALF, HALF);
    gTitleScreenVars.pCurrentPlayer->nameWheelAngle += (angle / 6);
}

////////////////////////////////////////////////////////////////
//
// RenderNameWheel:
//
////////////////////////////////////////////////////////////////
void RenderNameWheel(OBJECT* obj) {
    FrVector3 wheelPos;
    FrMatrix3 matZ, wheelMat;
    NAMEWHEEL_OBJ* data = (NAMEWHEEL_OBJ*)obj->Data;
    BBOX bBox;

    // Custom frontends also use page 3 for car box sides. Keep the
    // name wheel binding local to this draw, including reflected geometry.
    const TEXINFO savedNameWheelPage = TexInfo[3];

    // Set the namewheel's texture page to use the correct case letters
    if (g_pNameWheelLetters == g_NameWheelUpperCaseLetters)
        TexInfo[3].Texture = g_pNameWheelTexture_UpperCase;
    else if (g_pNameWheelLetters == g_NameWheelLowerCaseLetters)
        TexInfo[3].Texture = g_pNameWheelTexture_LowerCase;
    else
        TexInfo[3].Texture = g_pNameWheelTexture_Symbols;

    // Render  Stand
    SetEnvStatic(&obj->body.Centre.Pos, &obj->body.Centre.WMatrix, 0xffffff, 0, 0, 2);
    short standFlags = MODEL_ENV | MODEL_STATIC_CACHE;
    if (RenderSettings.Mirror && GetMirrorPlane(&obj->body.Centre.Pos) && ViewCameraPos.v[Y] < MirrorHeight)
        standFlags |= MODEL_MIRROR;
    DrawModel(&LevelModel[data->StandModel].Model, &obj->body.Centre.WMatrix, &obj->body.Centre.Pos,
              standFlags);

    // Render Wheel Stand
    //    RotMatrixZ(&matZ, data->Angle);
    RotMatrixZ(&matZ, gTitleScreenVars.pCurrentPlayer->nameWheelAngle);
    MatMulMat(&matZ, &obj->body.Centre.WMatrix, &wheelMat);
    VecMulMat(&data->WheelPos, &obj->body.Centre.WMatrix, &wheelPos);
    VecPlusEqVec(&wheelPos, &obj->body.Centre.Pos);
    SetEnvGood(0x888888, 0, 0, 1);
    SetBBox(&bBox, -LevelModel[data->WheelModel].Model.Radius, LevelModel[data->WheelModel].Model.Radius,
            -LevelModel[data->WheelModel].Model.Radius, LevelModel[data->WheelModel].Model.Radius,
            -LevelModel[data->WheelModel].Model.Radius, LevelModel[data->WheelModel].Model.Radius);
    short wheelFlags = MODEL_ENVGOOD | MODEL_STATIC_CACHE;
    if (RenderSettings.Mirror && GetMirrorPlane(&wheelPos) && ViewCameraPos.v[Y] < MirrorHeight)
        wheelFlags |= MODEL_MIRROR;
    if (CheckObjectLight(&wheelPos, (BOUNDING_BOX*)&bBox, LevelModel[data->WheelModel].Model.Radius)) {
        AddModelLight(&LevelModel[data->WheelModel].Model, &wheelPos, &wheelMat);
        wheelFlags |= MODEL_LIT;
    }
    DrawModel(&LevelModel[data->WheelModel].Model, &wheelMat, &wheelPos, wheelFlags);
    TexInfo[3] = savedNameWheelPage;
}

/////////////////////////////////////////////////////////////////////
//
// Name Select Menu
//
/////////////////////////////////////////////////////////////////////
extern MENU Menu_EnterName = {
    TEXT_ENTERNICKNAME,
    MENU_DEFAULT | MENU_NOBOX, // Menu type
    CreatePlayerNameMenu,      // Create menu function
    HandlePlayerNameMenu,      // Input handler function
    NULL,                      // Menu draw function
    MENU_NAMESELECT_XPOS,      // X coord
    MENU_NAMESELECT_YPOS,      // Y Coord
};

// Name Select -
FrMenuItem MenuItem_EnterName = {
    TEXT_NONE,            // Text label index
    MENU_DATA_WIDTH_NAME, // Space needed to draw item data
    NULL,                 // Data
    DrawPlayerName,       // Draw Function
};

// Create
void CreatePlayerNameMenu(FrMenuHeader* menuHeader, MENU* menu) {
    menu->dwFlags = MENU_NOBOX | (FrNameUsesPanel() ? MENU_ENTER_BOTTOM | MENU_EXIT_BOTTOM : MENU_DEFAULT);
    nameKeyboardKey = NAMESELECT_END;
    g_pNameWheelLetters = g_NameWheelUpperCaseLetters;
    menu->TextIndex = textEntry.accept ? (intptr_t)textEntry.title : TEXT_ENTERNICKNAME;
    // Add the menu items
    menuHeader->AddMenuItem(&MenuItem_EnterName);
}

BOOL HandlePlayerNameMenu(FrMenuHeader* menuHeader, DWORD dwInput) {
    if (g_bNameEntered)
        return FALSE;

    if (FrNameUsesPanel()) {
        if ((FrSplitInput.active ? FrSplitInput.devices[FrSplitInput.owner] == 0 : FrLastInputDevice() == FV_PROMPT_KEYBOARD)) {
            if (dwInput == MENU_INPUT_SELECT) {
                entrySelection() = NAMESELECT_END;
                return PlayerNameSelectChar();
            }
            if (dwInput != MENU_INPUT_BACK)
                return FALSE;
        } else {
            const int row = nameKeyboardKey / 10, column = nameKeyboardKey % 10;
            switch (dwInput) {
                case MENU_INPUT_LEFT: nameKeyboardKey = row * 10 + (column + 9) % 10; return TRUE;
                case MENU_INPUT_RIGHT: nameKeyboardKey = row * 10 + (column + 1) % 10; return TRUE;
                case MENU_INPUT_UP: nameKeyboardKey = ((row + 2) % 3) * 10 + column; return TRUE;
                case MENU_INPUT_DOWN: nameKeyboardKey = ((row + 1) % 3) * 10 + column; return TRUE;
                case MENU_INPUT_X:
                    entrySelection() = NAMESELECT_DELETE;
                    return PlayerNameSelectChar();
                case MENU_INPUT_SELECT:
                    entrySelection() = nameKeyboardKey;
                    return PlayerNameSelectChar();
            }
        }
    }

    switch (dwInput) {
        case MENU_INPUT_LEFT:
            return PlayerNamePrevChar();

        case MENU_INPUT_RIGHT:
            return PlayerNameNextChar();

        case MENU_INPUT_Y:
            // Toggle between lower and upper case letters
            if (g_pNameWheelLetters == g_NameWheelUpperCaseLetters)
                g_pNameWheelLetters = g_NameWheelLowerCaseLetters;
            else if (g_pNameWheelLetters == g_NameWheelLowerCaseLetters)
                g_pNameWheelLetters = g_NameWheelSymbols;
            else
                g_pNameWheelLetters = g_NameWheelUpperCaseLetters;

            return TRUE;

        case MENU_INPUT_BACK:
            entryText()[entryPosition()] = '\0';

            // Return to caller
            g_EnterNameStateEngine.Return(STATEENGINE_TERMINATED);
            return TRUE;

        case MENU_INPUT_SELECT:
            return PlayerNameSelectChar();
    }
    return FALSE;
}

BOOL PlayerNamePrevChar() {
    // Choose the previous character
    if (--entrySelection() < 0)
        entrySelection() = MAX_NAMESELECTCHARS - 1;

    // Don't let last char be anything other than end or delete
    if (entryPosition() == entryLimit()) {
        if (entrySelection() < NAMESELECT_DELETE) {
            entrySelection() = NAMESELECT_DELETE;

            g_SoundEngine.Play2DSound(SFX_MENU_LEFTRIGHT, FALSE);
            return FALSE;
        }
    }
    return TRUE;
}

BOOL PlayerNameNextChar() {
    // Choose the previous character
    if (++entrySelection() == MAX_NAMESELECTCHARS)
        entrySelection() = 0;

    // Don't let last char be anything other than end or delete
    if (entryPosition() == entryLimit()) {
        if (entrySelection() < NAMESELECT_END) {
            entrySelection() = NAMESELECT_END;

            g_SoundEngine.Play2DSound(SFX_MENU_LEFTRIGHT, FALSE);
            return FALSE;
        }
    }
    return TRUE;
}

BOOL PlayerNameSelectChar() {
    if (entrySelection() == NAMESELECT_END) {
        // END

        if (0 == entryPosition()) {
            g_SoundEngine.Play2DSound(SFX_MENU_LEFTRIGHT, FALSE);
            return FALSE;
        }

        // Remove trailing spaces
        while (
            entryPosition() > 0 &&
            entryText()[entryPosition() - 1] ==
                L' ')
            entryPosition()--;

        entryText()[entryPosition()] = '\0';
        g_bNameEntered = TRUE;

        return TRUE;
    } else if (entrySelection() == NAMESELECT_DELETE) {
        // DELETE

        if (0 == entryPosition()) {
            g_SoundEngine.Play2DSound(SFX_MENU_LEFTRIGHT, FALSE);
            return FALSE;
        }

        if (--entryPosition() < 0)
            entryPosition() = 0;

        // entryText()[entryPosition()] = '_';
        entryText()[entryPosition()] = '\0';

        return TRUE;
    } else {
        // CHARACTER
        if (entryPosition() < entryLimit()) {
            // Make exceptions for spaces (can't begin with space, or have multiple spaces in a row)
            if (g_pNameWheelLetters[entrySelection()] == L' ') {
                // Don't allow names to begin with a space
                if (0 == entryPosition()) {
                    g_SoundEngine.Play2DSound(SFX_MENU_LEFTRIGHT, FALSE);
                    return FALSE;
                }

                // Don't allow names to have mulitple adjacent spaces
                else if (entryText()[entryPosition() - 1] == L' ') {
                    g_SoundEngine.Play2DSound(SFX_MENU_LEFTRIGHT, FALSE);
                    return FALSE;
                }
            }

            entryText()[entryPosition()] =
                g_pNameWheelLetters[entrySelection()];
            entryPosition()++;
            // entryText()[entryPosition()] =
            // '_';
            entryText()[entryPosition()] = '\0';
            if (entryPosition() == entryLimit())
                entrySelection() = NAMESELECT_END;

            return TRUE;
        }
    }

    return FALSE;
}

/////////////////////////////////////////////////////////////////////
//
// Draw Player Name
//
/////////////////////////////////////////////////////////////////////
void DrawPlayerName(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem, int itemIndex) {
    FLOAT fTextWidth;

    // Determine max width
    swprintf(MenuBuffer, L"%s 4: MMMMMMMMMMMMMMMM",
             TEXT_TABLE(TEXT_PLAYER)); // should this use a more reliable method?  (Note that other chars --
                                       // eg, "W" or Japanese Kanji -- might be larger.)
    fTextWidth = textEntry.accept ? 430.f : g_pFont->GetTextWidth(MenuBuffer);

    FLOAT xPos = menuHeader->m_XPos - fTextWidth / 2;
    FLOAT yPos = menuHeader->m_YPos + (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * itemIndex;

    DrawNewSpruBox(gMenuWidthScale * (xPos - MENU_LEFT_PAD), gMenuHeightScale * (yPos - MENU_TOP_PAD),
                   gMenuWidthScale * (fTextWidth + MENU_LEFT_PAD + MENU_RIGHT_PAD),
                   gMenuHeightScale * (MENU_TEXT_HEIGHT + MENU_TOP_PAD + MENU_BOTTOM_PAD));

    // Device-specific name-entry actions are displayed in the menu footer.

#ifndef FREEVOLT_OFFLINE
    if (IsMultiPlayer() && gTitleScreenVars.bUseXOnline && IsLoggedIn(0) && g_bNameEntered) {
        DrawNewSpruBox(gMenuWidthScale * (menuHeader->m_XPos - 150 - MENU_LEFT_PAD),
                       gMenuHeightScale * (yPos + 100 - MENU_TOP_PAD),
                       gMenuWidthScale * (300 + MENU_LEFT_PAD + MENU_RIGHT_PAD),
                       gMenuHeightScale * (MENU_TEXT_HEIGHT + MENU_TOP_PAD + MENU_BOTTOM_PAD));
        g_pFont->DrawText(menuHeader->m_XPos - 150, menuHeader->m_YPos + 100, MENU_TEXT_RGB_NORMAL,
                          TEXT_TABLE(TEXT_ENTERNAME_NAMEBEINGVERIFIED));
    }

#endif
    swprintf(MenuBuffer, L"%s %d: ", TEXT_TABLE(TEXT_PLAYER), gTitleScreenVars.iCurrentPlayer + 1);

    if (textEntry.accept) wcscpy(MenuBuffer, textEntry.ipAddress ? L"Address: " : L"Name: ");
    DrawMenuText(xPos, yPos, MENU_TEXT_RGB_HILITE, MenuBuffer, menuHeader->m_ItemDataWidth);

    fTextWidth = g_pFont->GetTextWidth(MenuBuffer);
    xPos += fTextWidth;

    // Draw player name with caret
    if (g_bNameEntered || !(TIME2MS(TimerCurrent) & 128))
        swprintf(MenuBuffer, L"%S", entryText());
    else
        swprintf(MenuBuffer, L"%S_", entryText());
    const float oldXScale = g_pFont->m_fXScaleFactor;
    if (textEntry.ipAddress) {
        const float width = g_pFont->GetTextWidth(MenuBuffer);
        const float available = 430.f - fTextWidth;
        if (width > available) g_pFont->SetScaleFactors(oldXScale * available / width, g_pFont->m_fYScaleFactor);
    }
    DrawMenuText(xPos, yPos, MENU_TEXT_RGB_CHOICE, MenuBuffer);
    g_pFont->SetScaleFactors(oldXScale, g_pFont->m_fYScaleFactor);

    if (FrNameUsesPanel() && (FrSplitInput.active ? FrSplitInput.devices[FrSplitInput.owner] != 0 : FrLastInputDevice() != FV_PROMPT_KEYBOARD)) {
        const float left = menuHeader->m_XPos - 240.f;
        const float top = yPos + 56.f;
        DrawNewSpruBox(gMenuWidthScale * (left - MENU_LEFT_PAD),
                       gMenuHeightScale * (top - MENU_TOP_PAD),
                       gMenuWidthScale * (480 + MENU_LEFT_PAD + MENU_RIGHT_PAD),
                       gMenuHeightScale * (120 + MENU_TOP_PAD + MENU_BOTTOM_PAD));
        for (int key = 0; key < MAX_NAMESELECTCHARS; ++key) {
            const float keyX = left + (key % 10) * 48.f;
            const float keyY = top + (key / 10) * 40.f;
            if (key == nameKeyboardKey)
                DrawNewSpruBox(gMenuWidthScale * (keyX + 1), gMenuHeightScale * (keyY + 1),
                               gMenuWidthScale * 46, gMenuHeightScale * 38);
            WCHAR glyph[2] = {WCHAR(g_pNameWheelLetters[key]), 0};
            const WCHAR* caption = key == NAMESELECT_END ? L"OK"
                                   : key == NAMESELECT_DELETE ? L"Del"
                                   : glyph[0] == L' ' ? L"SPC" : glyph;
            BeginTextState();
            g_pFont->DrawText(keyX + 24, keyY + 20,
                             key == nameKeyboardKey ? MENU_TEXT_RGB_CHOICE : MENU_TEXT_RGB_NORMAL,
                             caption, MENU_FONT_CENTER_X | MENU_FONT_CENTER_Y | MENU_FONT_TRUNCATED, 44);
        }
    }

    // host started?
    //$WARNING: this code assumes 'bGameStarted' has already been cleared (b/c
    /// assumes this UI screen will only be called *after* client has joined
    /// session, and 'bGameStarted' gets cleared by the UI code when you start
    /// to join a session.  Ugly, ugly...)
#ifndef FREEVOLT_OFFLINE
    if (IsMultiPlayer()) {
        GetRemoteMessages();
        if (bGameStarted) {
            // SetRaceData(menuHeader, menu, menuItem);
            g_bTitleScreenRunGame = TRUE;
        }
    }
#endif
}

CEnterNameStateEngine g_EnterNameStateEngine;

//-----------------------------------------------------------------------------
// Name: Process()
// Desc: Main control function for the state engine
//-----------------------------------------------------------------------------
HRESULT CEnterNameStateEngine::Process() {
#ifndef FREEVOLT_OFFLINE
    static XONLINETASK_HANDLE hNameVerifyTask = NULL;
#endif

    enum {
        ENTERNAME_STATE_BEGIN = STATEENGINE_STATE_BEGIN,
        ENTERNAME_STATE_MAINLOOP,
        ENTERNAME_STATE_NAMEENTERED,
        ENTERNAME_STATE_VERIFYNG_NAME,
        ENTERNAME_STATE_NAME_ACCEPTED,
    };

    switch (m_State) {
        case ENTERNAME_STATE_BEGIN: {
            if (!textEntryPending) textEntry = {};
            textEntryPending = false;
            g_bNameEntered = FALSE;

            //$HACK(Apr02_GameBash) - to default name to gamerID
#ifndef FREEVOLT_OFFLINE
            if (IsLoggedIn(0)) {
                if (!_stricmp(entryText(), "Player")) {
                    strncpy(entryText(),
                            Players[0].XOnlineInfo.pXOnlineUser->szGamertag, MAX_PLAYER_NAME);
                }
            }

#endif
            // Get current name entry character position
            entryPosition() =
                strlen(entryText());

            // Set initial character choice
            entrySelection() = NAMESELECT_END;
            // entryText()[entryPosition()] =
            // '_';
            entryText()[entryPosition()] = '\0';

            // Set the enter name menu and camera position
            g_pMenuHeader->SetNextMenu(&Menu_EnterName);
            g_pTitleScreenCamera->SetNewPos(TITLESCREEN_CAMPOS_NAME_SELECT);

            m_State = ENTERNAME_STATE_MAINLOOP;
            break;
        }

        case ENTERNAME_STATE_MAINLOOP:
            if (g_bNameEntered)
                m_State = ENTERNAME_STATE_NAMEENTERED;
            // Fall through to next state
            else
                // Nothing to do, as control is in the menus
                break;

        case ENTERNAME_STATE_NAMEENTERED:
            if (textEntry.accept) {
                textEntry.accept(textEntry.text);
                g_EnterNameStateEngine.Return(STATEENGINE_COMPLETED); return S_FALSE;
            }
            // Check for cheats that are triggered from special player names
            CheckNameCheats(entryText());

#ifdef FREEVOLT_OFFLINE
            m_State = ENTERNAME_STATE_NAME_ACCEPTED;
            break;
#else
            // Check for inappropriate online names

            //$BUGBUG: The IsMultiPlayer() check fails when doing OptiMatch, since the
            //         GameSettings.GameType variable is set to GAMETYPE_NONE. Perhaps we
            //         should add a GAMETYPE_NETWORK_ANY enum to replace this. For consumer
            //         beta, I have little choice but to temporarily remove the
            //         IsMultiPlayer() check.
            //
            //          if( IsMultiPlayer() && gTitleScreenVars.bUseXOnline && IsLoggedIn(0) )
            if (gTitleScreenVars.bUseXOnline && IsLoggedIn(0))
            //$END_BUGBUG
            {
                WCHAR strPlayerName[64];
                swprintf(strPlayerName, L"%S", entryText());
                HRESULT hr = XOnlineVerifyNickname(strPlayerName, NULL, &hNameVerifyTask);

                m_State = ENTERNAME_STATE_VERIFYNG_NAME;
            } else
                m_State = ENTERNAME_STATE_NAME_ACCEPTED;
            break;

        case ENTERNAME_STATE_VERIFYNG_NAME: {
            HRESULT hr = XOnlineTaskContinue(hNameVerifyTask);

            if (XONLINETASK_S_RUNNING == hr)
                break;

            XOnlineTaskClose(hNameVerifyTask);

            if (XONLINETASK_S_SUCCESS == hr) {
                // The name was accepted so adavance states
                m_State = ENTERNAME_STATE_NAME_ACCEPTED;
            } else {
                // Tell the user his name was inappropiate
                g_ShowSimpleMessage.Begin(TEXT_TABLE(TEXT_ENTERNAME_NICKNAME),
                                          TEXT_TABLE(TEXT_ENTERNAME_NICKNAMEINAPPROPRIATE), NULL,
                                          TEXT_TABLE(TEXT_BUTTON_B_BACK));

                // After the displaying the message, send the player back to
                // entering a name
                NextState(ENTERNAME_STATE_MAINLOOP);
                g_bNameEntered = FALSE;
            }
            break;
        }

#endif
        case ENTERNAME_STATE_NAME_ACCEPTED:
            // Copy the name to the registry settings
            // TODO: There should be multiple registry entries for multiple players
            if (!FrSplitInput.active || FrSplitInput.owner == 0) strncpy(RegistrySettings.PlayerName, entryText(), MAX_PLAYER_NAME);

            // Return to caller
            g_EnterNameStateEngine.Return(STATEENGINE_COMPLETED);
            break;
    }

    // Handle the menus
    g_pMenuHeader->HandleMenus();

    return S_FALSE;
}

// Desktop typing feeds the original name-wheel editing and confirmation logic.
long FrNameKeyboardActive() {
    extern long FrTrackEditorTextActive();
    if (FrTrackEditorTextActive()) return TRUE;
    if (FrSplitNameKeyboardActive()) return TRUE;
    if (fr_online::textActive())
        return TRUE;
    return g_pMenuHeader && g_pMenuHeader->activeMenu == &Menu_EnterName &&
           g_pActiveStateEngine == &g_EnterNameStateEngine && !g_bNameEntered;
}
void FrNameChar(unsigned ch) {
    extern long FrTrackEditorTextActive();
    extern void FrTrackEditorChar(unsigned);
    if (FrTrackEditorTextActive()) { FrTrackEditorChar(ch); return; }
    if (FrSplitNameKeyboardActive()) { FrSplitNameChar(ch); return; }
    if (FrSplitInput.active && FrSplitInput.devices[FrSplitInput.owner] != 0) return;
    if (fr_online::textActive()) {
        fr_online::textChar(ch);
        return;
    }
    if (!FrNameKeyboardActive() || !gTitleScreenVars.pCurrentPlayer)
        return;
    if (ch == 1 || ch == 8) {
        entrySelection() = NAMESELECT_DELETE;
        if (ch == 1) {
            while (entryPosition())
                PlayerNameSelectChar();
        } else
            PlayerNameSelectChar();
    } else if (ch >= 32 && ch < 127) {
        BYTE* alphabets[] = {g_NameWheelUpperCaseLetters, g_NameWheelLowerCaseLetters, g_NameWheelSymbols};
        for (auto* alphabet : alphabets)
            for (int i = 0; i < NAMESELECT_END; ++i)
                if (alphabet[i] == ch) {
                    g_pNameWheelLetters = alphabet;
                    entrySelection() = i;
                    PlayerNameSelectChar();
                    entrySelection() = NAMESELECT_END;
                    return;
                }
    }
    entrySelection() = NAMESELECT_END;
}
