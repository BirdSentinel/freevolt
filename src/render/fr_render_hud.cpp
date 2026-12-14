#include "render/fr_render_frontend_scene.h"
#include "race/fr_replay_archive.h"
#include "race/fr_race_split_screen.h"
#include <algorithm>
#include "render/fr_render_hud_settings.h"
#include "nav/fr_nav_route_guide.h"
#include "platform/fr_platform_bitmap_loader.h"
#include "render/fr_render_fx_atlas.h"
#include "nav/fr_nav_battle_bots.h"
#include "network/fr_network_session.h"
#include "render/fr_render_canvas.h"
//-----------------------------------------------------------------------------
// File: fr_render_hud.cpp
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------

//$TODO(cprince): I think there are lots more places in this file where they
/// use screen-space coords, but they don't do the necessary half-pixel offset.
/// Need to look into this.
#include "system/fr_system_engine.h"
#include "render/fr_render_hud.h"
#include "vehicle/fr_vehicle_controls.h"
#include "object/fr_object_registry.h"
#include "race/fr_race_players.h"
#include "system/fr_system_timing.h"
#include "math/fr_math_geometry.h"
#include "object/fr_object_triggers.h"
#include "ui/fr_ui_text.h"
#include "input/fr_input_device.h"
#include "camera/fr_camera_camera.h"
#include "nav/fr_nav_progress_nodes.h"
#include "object/fr_object_factory.h"
#include "race/fr_race_ghost.h"
#include "nav/fr_nav_dispatch.h"
#include "object/fr_object_pickups.h"
#include "race/fr_race_start_grid.h"
#include "system/fr_system_settings.h"
#include "race/fr_race_cheats.h"
#include "ui/fr_ui_menu_draw.h"
#include "ui/fr_ui_menu_text.h"
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_state_engine.h"
#include "ui/fr_ui_waiting_room.h"
#include "race/fr_race_boat.h"

// globals

void DrawChampionshipTable(void);
static void DrawChampionshipFailed(void);

#if USE_DEBUG_ROUTINES
extern FrVector3 DEBUG_DownForce;
extern long DBG_CtrlCurrent;
extern long DBG_PosCurrent;
extern unsigned long ReplayBufferBytesStores, ReplayDataBufSize;
extern REAL time0, time1, time2, timeNow;
#endif

extern unsigned long NPhysicsLoops;
extern int COL_NBodyBodyTests;

extern long SpeedUnits;
long PracticeStarFlash;
long WrongWayFlag;
float WrongWayTimer;

static long RevLit[REV_LIT_MAX];
static MODEL CountdownModels[4];
static MODEL DrumModel;
static void DrawFinishDigit(long digit, float x, float y, float width, float height, long color) {
    auto* texture = TexInfo[TPAGE_FONT].Texture;
    if (texture && texture->width == 1254 && texture->height == 1254) {
        static unsigned sourceId = ~0u;
        static std::vector<FrTexture*> digits;
        if (sourceId != texture->id) {
            for (auto* old : digits)
                old->Release();
            digits = FrLoadFinishDigits("gfx/fr_font.bmp");
            sourceId = texture->id;
        }
        if (digits.size() == 10) {
            auto* glyph = digits[digit];
            auto& state = fr::canvasState();
            auto* savedTexture = state.texture;
            state.texture = glyph;
            DrawPanelSprite(x, y, width, height, 4.f / glyph->width, 4.f / glyph->height,
                            (glyph->width - 8.f) / glyph->width, (glyph->height - 8.f) / glyph->height, color);
            state.texture = savedTexture;
            return;
        }
    }
    // Original/replacement atlases keep the normalized legacy grid.
    DrawPanelSprite(x, y, width, height, (digit % 8 * 32.f + 1.f) / 256.f,
                    (digit / 8 * 64.f + 129.f) / 256.f, 30.f / 256.f, 62.f / 256.f, color);
}
static const WCHAR* RacePositionSuffix(long position) {
    const long lastTwo = position % 100;
    if (lastTwo >= 11 && lastTwo <= 13)
        return L"th";
    switch (position % 10) {
        case 1:
            return L"st";
        case 2:
            return L"nd";
        case 3:
            return L"rd";
        default:
            return L"th";
    }
}

// Scripted visual regression: all glyphs at enlarged and settled HUD sizes.
void FrDrawFinishDigitTest(long places) {
    const auto saved = fr::canvasState();
    const float sx = g_pFont->m_fXScaleFactor, sy = g_pFont->m_fYScaleFactor;
    DrawNewSpruBox(10, 55, 620, 370);
    BeginTextState();
    if (!places) {
        for (int digit = 0; digit < 10; ++digit) {
            const float x = 20.f + (digit % 5) * 125.f, y = 65.f + (digit / 5) * 180.f;
            DrawFinishDigit(digit, x, y, 78, 156, 0xffffffff);
            DrawFinishDigit(digit, x + 82, y + 100, 24, 48, 0xffffffff);
        }
    } else {
        const int positions[] = {4, 10, 12, 24, 30};
        for (int i = 0; i < 5; ++i) {
            float x = 25.f + i * 122.f;
            const int position = positions[i];
            if (position >= 10) {
                DrawFinishDigit(position / 10, x, 155, 42, 84, 0xffffffff);
                x += 42;
            }
            DrawFinishDigit(position % 10, x, 155, 42, 84, 0xffffffff);
            g_pFont->SetScaleFactors(1, 1);
            g_pFont->DrawText(x + 40, 155, 0xffe4d590, RacePositionSuffix(position));
        }
    }
    g_pFont->SetScaleFactors(sx, sy);
    fr::canvasState() = saved;
}
static long LocalRacePos;
static float LocalRacePosScale;
static float ConsoleTimer, ConsoleStartTime;
static long ConsolePri;
static long ConsoleRGB1;
static long ConsoleRGB2;
static WCHAR ConsoleMessage1[CONSOLE_MESSAGE_MAX];
static WCHAR ConsoleMessage2[CONSOLE_MESSAGE_MAX];
static float ChampionshipTableOffset, RaceTableOffset;
static float neighboursProgress = 0;
struct SplitHudState {
    long revs[REV_LIT_MAX]{}, position = 0, wrongWay = 0;
    float positionScale = 300, tableOffset = -480, wrongWayTime = 0;
    float neighboursSlide = 0;
    void read() {
        std::copy(std::begin(RevLit), std::end(RevLit), revs);
        position = LocalRacePos; positionScale = LocalRacePosScale;
        tableOffset = RaceTableOffset; wrongWay = WrongWayFlag; wrongWayTime = WrongWayTimer;
        neighboursSlide = neighboursProgress;
    }
    void apply() const {
        std::copy(std::begin(revs), std::end(revs), RevLit);
        LocalRacePos = position; LocalRacePosScale = positionScale;
        RaceTableOffset = tableOffset; WrongWayFlag = wrongWay; WrongWayTimer = wrongWayTime;
        neighboursProgress = neighboursSlide;
    }
};
static SplitHudState splitHud[4];
struct SplitHudScope {
    SplitHudState saved;
    int slot = -1;
    SplitHudScope() {
        if (!FrSplitInput.racing) return;
        slot = FrSplitPlayerIndex(PLR_LocalPlayer);
        saved.read(); splitHud[slot].apply();
    }
    ~SplitHudScope() {
        if (slot < 0) return;
        splitHud[slot].read(); saved.apply();
    }
};

static int SpeedUnitText[SPEED_NTYPES] = {
    TEXT_MPH, TEXT_MPH, TEXT_FPM, TEXT_KPH, TEXT_KPH,
};

static FLOAT SpeedUnitScale[SPEED_NTYPES] = {
    OGU2MPH_SPEED, OGU2MPH_SPEED * 10, OGU2FPM_SPEED, OGU2KPH_SPEED, OGU2KPH_SPEED * 10,
};

// static char CongratsText[] = "CONGRATULATIONS!  YOU QUALIFIED FOR THE NEXT RACE!";
// static char CongratsText2[] = "CONGRATULATIONS!  YOU FINISHED THIS CHAMPIONSHIP!";
// static char FailedText[] = "YOU FAILED TO QUALIFY!";

// champ table sizes

#define CHAMP_TABLE_NAME_WIDTH 128
#define CHAMP_TABLE_POS_WIDTH 56
#define CHAMP_TABLE_PTS_WIDTH 56

// countdown pos offset

static FrVector3 CountdownOffset = {0, -32.0f, 256.0f};

// challenge shit

#define CHALLENGE_FLASH_TIME 2000

long ChallengeFlash;

// drum shit

#define DRUM_XRES 30
#define DRUM_YRES 66
#define DRUM_POLY_NUM (DRUM_XRES * DRUM_YRES)
#define DRUM_ONE_ROT (1.0f / DRUM_YRES)

struct CREDIT {
    long rgb1;
    long rgb2;
    long len;
    char text[4];
};

static float DrumRot, DrumRotNext;
static FrVector3 DrumPos = {0, 0.0f, 283.0f};
static char* DrumCredits;
static long DrumCreditNum, DrumCurrentCreditNum, DrumRotPos;
CREDIT* DrumCurrentCredit;

// track dir UV's

static float TrackDirUV[] = {
    127, 1,  -62, 62, // chicane left
    63,  1,  -62, 62, // 180 left
    126, 65, -61, 62, // 90 left
    255, 1,  -62, 62, // 45 left
    65,  1,  62,  62, // chicane right
    1,   1,  62,  62, // 180 right
    65,  65, 62,  62, // 90 right
    193, 1,  62,  62, // 45 right
    1,   65, 62,  62, // ahead
    129, 1,  62,  62, // danger
    193, 65, 62,  62, // fork
};

// rev light UV's

static float RevsUV[] = {
    143, 128, 15, 14,  119, 128, 16, 16,  95, 128, 19, 18,  71, 128,
    19,  19,  47, 128, 21,  21,  23, 128, 22, 22,  0,  128, 22, 24,
};

// rev light positions

static float RevsPositions[] = {
    492, 466, 504, 449, 521, 435, 542, 424, 566, 416, 591, 410, 618, 408,
};

// pickup UV's
static float PickupUV[] = {
    0,   224, // Shockwave
    64,  225, // Firework
    96,  224, // Firework pack
    32,  224, // Putty bomb
    128, 224, // Water bomb
    224, 224, // Electro pulse
    192, 224, // Oil slick
    0,   192, // Chrome ball
    32,  192, // Turbo
    160, 224, // Clone
    96,  192, // Global
    192, 224, // Whirlpool (placeholder: oil slick art)
};

static void DrawHudPickup(int pickup, float x, float y, unsigned color) {
    static const int helpIndex[] = {0, 1, 2, 4, 6, 3, 5, 7, 9, 8, 10, 11};
    if (pickup < 0 || pickup >= 12)
        return;
    // Legacy sprites faded RGB over a black background using additive blending.
    // RGBA artwork must fade coverage instead: dimming RGB leaves an opaque
    // black silhouette that hides the preceding icon during the roulette.
    const bool cycling = PLR_LocalPlayer->PickupCycleSpeed != 0;
    const unsigned opacity = cycling
                                 ? (color & 0xff) * 255 / 128
                                 : 255;
    // Readiness brightness is independent of the crossfade: keep the original
    // half-bright roulette, then show full brightness when the pickup is ready.
    const unsigned tint = cycling ? 0x00808080 : 0x00ffffff;
    if (FrDrawFxPickup(TexInfo[TPAGE_FX2].Texture, helpIndex[pickup],
                       (x + 16) * RenderSettings.GeomScaleX + ScreenLeftClip - .5f,
                       (y + 16) * RenderSettings.GeomScaleY + ScreenTopClip - .5f,
                       32 * RenderSettings.GeomScaleY, tint | (opacity << 24)))
        return;
    DrawPanelSprite(x, y, 32, 32, PickupUV[pickup * 2] / 256.f,
                    PickupUV[pickup * 2 + 1] / 256.f, 32.f / 256.f, 32.f / 256.f, color);
}

// Multiplayer colors
// Note: These colors are now NTSC-safe, so please keep 'em that way
long MultiPlayerColours[MAX_NUM_PLAYERS] = {
    0x00eb1010, 0x0010eb10, 0x001010eb,

    0x00eb10eb, 0x0010ebeb, 0x00ebeb10,

    0x00eb107d, 0x007deb10, 0x00107deb,

    0x00eb7deb, 0x007debeb, 0x00ebeb7d, 0x007d10eb, 0x0010eb7d, 0x00eb7d10, 0x007d7deb,
};

///////////////////
// split trigger //
///////////////////

void TriggerSplit(FrPlayer* player, long flag, long n, PLANE* planes) {
    FrCar* car = &player->car;

    // quit if not time trial

    if (GameSettings.GameType != GAMETYPE_TRIAL)
        return;

    // special end of lap split?

    if (n == -1) {
        if (GHO_GhostDataExists && GHO_BestGhostInfo) {
            player->DisplaySplitCount = SPLIT_COUNT;
            //          player->DisplaySplitTime = car->CurrentLapTime - TrackRecords.RecordLap[0].Time;
            player->DisplaySplitTime = car->CurrentLapTime - GHO_BestGhostInfo->Time[MAX_SPLIT_TIMES];
        }
        return;
    }

    // ignore if gay number

    if (n >= MAX_SPLIT_TIMES)
        return;

    // ignore if wrong split

    if (n != car->NextSplit)
        return;

    // set car split time

    car->SplitTime[n] = car->CurrentLapTime;

    // display split time

    if (GHO_GhostDataExists && GHO_BestGhostInfo) {
        player->DisplaySplitCount = SPLIT_COUNT;
        //      player->DisplaySplitTime = car->SplitTime[n] - TrackRecords.SplitTime[n];
        player->DisplaySplitTime = car->SplitTime[n] - GHO_BestGhostInfo->Time[n];
    }
    car->NextSplit++;
}

///////////////////////
// trigger track dir //
///////////////////////

void TriggerTrackDir(FrPlayer* player, long flag, long n, PLANE* planes) {
    FrCar* car = &player->car;

    // ignore if wrong track dir

    if ((n >> 16) != car->NextTrackDir)
        return;

    // set track dir flags

    if ((n & 0xffff) != 11) {
        player->TrackDirType = (n & 0xffff);
        player->TrackDirCount = TRACK_DIR_COUNT;
    }

    // inc next track dir count

    car->NextTrackDir++;
}

/////////////////////
// revs pos editor //
/////////////////////

////////////////////////
// draw control panel //
////////////////////////

static bool raceStandings = false;
static float standingsProgress = 0;
void FrToggleRaceStandings() {
    if (FrSplitInput.racing || (PLR_LocalPlayer && PLR_LocalPlayer->RaceFinishTime)) return;
    if (GameSettings.GameType != GAMETYPE_TESTDRIVE && GameSettings.GameType != GAMETYPE_PRACTICE && GameSettings.GameType != GAMETYPE_TRAINING)
        raceStandings = !raceStandings;
}
long FrRaceStandingsVisible() { return raceStandings; }
static float hudPauseProgress = 0;
static float championshipSlide = 0;
static bool championshipLeaving = false;
void FrResetHudSlide() {
    for (auto& state : splitHud) state = {};
    raceStandings = false;
    standingsProgress = 0;
    neighboursProgress = 0;
    hudPauseProgress = 0;
    championshipSlide = 0;
    championshipLeaving = false;
}
void FrLeaveChampionshipTable() { championshipLeaving = true; }
long FrChampionshipTableLeaving() { return championshipLeaving; }
long FrChampionshipTableOffscreen() { return championshipLeaving && championshipSlide <= 0.f; }
void FrUpdateHudSlide() {
    // Close the live standings through the usual slide when the player finishes.
    if (PLR_LocalPlayer && PLR_LocalPlayer->RaceFinishTime)
        raceStandings = false;
    const float delta = Max(0.f, RealTimeStep) / .25f;
    standingsProgress = Max(0.f, Min(1.f, standingsProgress + (raceStandings ? delta : -delta)));
    hudPauseProgress = Max(0.f, Min(1.f, hudPauseProgress + (GameSettings.Paws || FrReplayResultsOpen() ? delta : -delta)));
}
static float HudSlide() {
    return FrHudSettingsPreviewActive() ? 0.f : hudPauseProgress * hudPauseProgress * (3 - 2 * hudPauseProgress);
}
namespace {
struct HudLayout {
    const fr::CanvasTransform saved = fr::canvasTransform();
    const float scale = FrHudScale / 100.f;
    const bool splitView = FrSplitInput.racing && FrSplitHudPlayer >= 0;
    const float center = splitView ? 0.f : FrHudCenter / 100.f;
    const float edge = splitView && FrSplitInput.count == 2 && !FrSplitVertical && FrSplitHudLayout
        ? Min(FrWideOffset(), FrSplitHudLayout == 2 ? 0.f : 480.f * (16.f / 9.f) / 2.f - 320.f) : FrWideOffset();
    const float wide = (320.f + edge * (1 - center)) / scale - 320.f;
    const float tall = (240.f + FrTallOffset() * (1 - center)) / scale - 240.f;
    HudLayout() { fr::canvasTransform() = {scale, 319.5f * (1 - scale), 239.5f * (1 - scale)}; }
    ~HudLayout() { fr::canvasTransform() = saved; }
};
}
static void DrawHudRevs(float wide, float sideSlide, float SafeAreaBottom, FrTexture* texture, bool preview) {
    long i, col;
    float *p, tu, tv, twidth, theight, x, y, xsize, ysize;
    p = RevsUV;

    for (i = 0; i < REV_LIT_NUM; i++) {
        tu = *p++ / 256.0f;
        tv = *p++ / 256.0f;
        twidth = *p++ / 256.0f;
        theight = *p++ / 256.0f;

        x = RevsPositions[i * 2];
        y = RevsPositions[i * 2 + 1];

        xsize = twidth * 256;
        ysize = theight * 256;

        // Preserve each lamp's centre and progressive size, but make its
        // screen-space diameter identical on both axes at every aspect ratio.
        const float diameter = (xsize + ysize) * .5f;
        x += xsize * .5f;
        y += ysize * .5f;
        xsize = diameter * RenderSettings.GeomScaleY / RenderSettings.GeomScaleX;
        ysize = diameter;
        x -= xsize * .5f;
        y -= ysize * .5f;

        auto drawLamp = [&](bool lit, unsigned color) {
            float u = tu, v = tv + (lit ? 25.f / 256.f : 0.f), uw = twidth, vh = theight;
            if (texture && texture->width == 1024 && texture->height == 1024) {
                // Bounds of the opaque silhouettes, separately for unlit/lit.
                // The restored artwork has different margins and slightly oval
                // silhouettes; normalize both to a circle with a soft-edge border.
                static const float lamps[2][7][4] = {
                    {{570, 513, 630, 574}, {476, 515, 538, 578}, {383, 515, 452, 585},
                     {288, 515, 358, 587}, {192, 515, 265, 591}, {98, 514, 174, 592}, {6, 514, 83, 593}},
                    {{568, 614, 630, 675}, {476, 617, 538, 678}, {383, 617, 450, 683},
                     {288, 617, 358, 686}, {193, 617, 264, 688}, {95, 616, 173, 693}, {4, 615, 83, 695}}
                };
                const auto& bounds = lamps[lit ? 1 : 0][i];
                const float width = bounds[2] - bounds[0], height = bounds[3] - bounds[1];
                // Proportional padding keeps the visible diameters equal too.
                constexpr float border = .025f;
                u = (bounds[0] - width * border) / 1024.f;
                v = (bounds[1] - height * border) / 1024.f;
                uw = width * (1 + 2 * border) / 1024.f;
                vh = height * (1 + 2 * border) / 1024.f;
            }
            DrawPanelSprite(x - 16 + wide + sideSlide, y + SafeAreaBottom, xsize, ysize,
                            u, v, uw, vh, color);
        };
        if (!(preview ? 0 : RevLit[i]))
            drawLamp(false, 0xc0ffffff);
        else if ((preview ? 0 : RevLit[i]) == REV_LIT_MAX)
            drawLamp(true, 0xc0ffffff);
        else {
            col = (preview ? 0 : RevLit[i]) * 0xc0 / REV_LIT_MAX;
            drawLamp(false, ((0xc0 - col) << 24) | 0xffffff);
            drawLamp(true, (col << 24) | 0xffffff);
        }
    }

}

void FrDrawFrontendHudPreview() {
    if (!FrHudSettingsPreviewActive() || !g_pFont) return;
    const HudLayout layout;
    const auto savedCanvas = fr::canvasState();
    const auto savedUi = FrIsUiRendering();
    const float sx = g_pFont->m_fXScaleFactor, sy = g_pFont->m_fYScaleFactor;
    const float slant = g_pFont->m_fSlantFactor;
    const float cx = g_pFont->m_fCursorX, cy = g_pFont->m_fCursorY;
    FrSetUiRendering(1);
    const float left = 16 - layout.wide, right = 624 + layout.wide;
    DrawNewSpruBox(8 - layout.wide, 408 + layout.tall, 228, 64);
    BeginTextState();
    g_pFont->SetScaleFactors(1, 1);
    g_pFont->SetSlantFactor(0);
    g_pFont->DrawText(left, 16 - layout.tall, 0xff000000 | FrHudRgb(), L"Lap");
    g_pFont->DrawText(left, 36 - layout.tall, 0xffffffff, L"1/3");
    const WCHAR* titles[] = {L"Last Lap", L"Best Lap", L"Lap", L"Race"};
    for (int row = 0; row < 4; ++row) {
        g_pFont->DrawText(right, 16 + row * 40 - layout.tall, 0xff000000 | FrHudRgb(), titles[row], MENU_FONT_RIGHT);
        g_pFont->DrawText(right, 36 + row * 40 - layout.tall, 0xffffffff, L"00:00:000", MENU_FONT_RIGHT);
    }
    g_pFont->SetScaleFactors(1.5f, 1.5f);
    g_pFont->DrawText(left, 374 + layout.tall, 0xffffffff, L"2nd");
    g_pFont->SetScaleFactors(1, 1);
    g_pFont->DrawText(90 - layout.wide, 418 + layout.tall, 0xffff8000, L"-12m ", MENU_FONT_RIGHT);
    g_pFont->DrawText(90 - layout.wide, 418 + layout.tall, 0xffffffff, L"Player 1");
    g_pFont->DrawText(90 - layout.wide, 438 + layout.tall, 0xff80ff00, L"+24m ", MENU_FONT_RIGHT);
    g_pFont->DrawText(90 - layout.wide, 438 + layout.tall, 0xffffffff, L"Player 3");
    g_pFont->DrawText(right, 444 + layout.tall, 0xff000000 | FrHudRgb(),
                      SpeedUnits == SPEED_MPH ? L"0 MPH" : L"0 KPH", MENU_FONT_RIGHT);
    // Frontend texture slots belong to the showroom; use a separate HUD atlas.
    static auto* texture = FrLoadBitmapTexture("gfx/fxpage2.bmp", nullptr, false);
    if (texture) {
        auto& state = fr::canvasState();
        state.texture = texture;
        state.blend = true;
        state.alphaModulate = true;
        state.alphaTest = false;
        DrawHudRevs(layout.wide, 0, -26 + layout.tall, texture, true);
        if (texture->width == 1024 && texture->height == 1024) {
            DrawPanelSprite(left, 60 - layout.tall, 64, 64, 750.f / 1024, 617.f / 1024,
                            274.f / 1024, 277.f / 1024, 0xffffffff);
        }
        DrawPanelSprite(80 - layout.wide, 338 + layout.tall, 64, 64,
                        2.f / 256, 66.f / 256, 60.f / 256, 60.f / 256, 0xc0ffffff);
    }
    g_pFont->SetScaleFactors(sx, sy);
    g_pFont->SetSlantFactor(slant);
    g_pFont->m_fCursorX = cx;
    g_pFont->m_fCursorY = cy;
    fr::canvasState() = savedCanvas;
    FrSetUiRendering(savedUi);
    RenderTP = -1;
}

void FrDrawRaceResultsTable(float offset) {
    const HudLayout layout;
    const float wide = layout.wide;
    long i, pos;
    WCHAR buf[128];
    const float tableWidth = NumPlayers > 12 ? 608.f + 2.f * wide : 560.f;
    const float tableLeft = (640.f - tableWidth) * .5f;
    const float columnWidth = NumPlayers > 12 ? tableWidth * .5f : tableWidth;
    const float boxHeight = NumPlayers > 12 ? 45.f + 15.f * ((NumPlayers + 1) / 2) : 48.f + 20.f * StartData.PlayerNum;
    DrawNewSpruBox(tableLeft, (NumPlayers > 12 ? 116.f : 150.f) + offset, tableWidth, boxHeight);
    FLOAT sx = tableLeft + 16.f;
    FLOAT sy;

    if (NumPlayers > 12) {
        sy = 154.0f + offset;
    } else {
        sy = 190.0f + offset;
    }

    FrPlayer* resultPlayers[MAX_NUM_PLAYERS]{};
    for (long row = 0; row < StartData.PlayerNum; ++row)
        resultPlayers[row] = FinishTable[row].Time ? FinishTable[row].Player : nullptr;
    if (FrSplitStuntActive())
        std::stable_sort(resultPlayers, resultPlayers + StartData.PlayerNum, [](const auto* a, const auto* b) {
            if (!a || !b) return a != nullptr && b == nullptr;
            return FrSplitStuntRank(a) < FrSplitStuntRank(b);
        });
    for (i = pos = 0; i < StartData.PlayerNum; i++) {
        auto* resultPlayer = resultPlayers[i];
        if (resultPlayer) {
            if (!pos) {
                g_pFont->SetScaleFactors(1.5f, 1.5f);
                g_pFont->DrawText(320.0f, sy - 35, MENU_COLOR_OPAQUE | FrHudRgb(),
                                  GameSettings.GameType == GAMETYPE_NETWORK_BATTLETAG
                                      ? TEXT_TABLE(TEXT_PANEL_BATTLE_RESULTS)
                                      : TEXT_TABLE(TEXT_PANEL_RACE_RESULTS),
                                  MENU_FONT_CENTER_X);
                g_pFont->SetScaleFactors(1.0f, 1.0f);
            }

            DWORD dwAlpha = 0xff000000;

            if (resultPlayer == PLR_LocalPlayer) {
                LocalRacePos = FrSplitStuntActive() ? FrSplitStuntRank(resultPlayer) : pos + 1;

                if (!FrSplitInput.active)
                    dwAlpha = ((long)(sinf((FLOAT)TIME2MS(TimerCurrent) / 200.0f) * 64.0f + 192.0f)) << 24L;
            }

            const long globalPos = pos;
            if (NumPlayers > 12) {
                sx = tableLeft + 16.f + (pos / ((NumPlayers + 1) / 2)) * columnWidth;
                pos %= (NumPlayers + 1) / 2;
                g_pFont->SetScaleFactors(0.8f, 0.8f);
            }
            swprintf(buf, L"%2.2ld", FrSplitStuntActive() ? FrSplitStuntRank(resultPlayer) : long(i + 1));
            g_pFont->DrawText(sx, sy + (NumPlayers > 12 ? 15 : 20) * pos, dwAlpha | MENU_COLOR_WHITE,
                              buf);
            const float rowScale = NumPlayers > 12 ? .8f : 1.f;
            const float rowY = sy + (NumPlayers > 12 ? 15 : 20) * pos;
            const float timeRight = sx + columnWidth - 32.f;
            if (FrSplitStuntActive())
                swprintf(buf, L"%ld / %ld stars", FrSplitStuntScore(resultPlayer), TotalStarNum);
            else
                swprintf(buf, L"%02d:%02d:%03d", MINUTES(resultPlayer->RaceFinishTime), SECONDS(resultPlayer->RaceFinishTime),
                         THOUSANDTHS(resultPlayer->RaceFinishTime));
            const float timeWidth = g_pFont->GetTextWidth(buf);
            g_pFont->DrawText(timeRight, rowY, dwAlpha | MENU_COLOR_WHITE, buf, MENU_FONT_RIGHT);
            swprintf(buf, L"%0.16S", resultPlayer->PlayerName);
            const float nameLeft = sx + 28.f;
            const float nameSpace = timeRight - timeWidth - 12.f - nameLeft;
            const float nameWidth = g_pFont->GetTextWidth(buf);
            // Keep all sixteen characters, scaling both axes equally only
            // for unusually wide names or the compact two-column layout.
            const float nameScale = rowScale * (nameWidth > nameSpace ? nameSpace / nameWidth : 1.f);
            g_pFont->SetScaleFactors(nameScale, nameScale);
            const unsigned nameColor = FrSplitInput.active
                ? FrSplitHudRgb(resultPlayer->type == PLAYER_LOCAL ? FrSplitPlayerIndex(resultPlayer) : -1)
                : FrHudRgb();
            g_pFont->DrawText(nameLeft, rowY + (rowScale - nameScale) * 10.f, dwAlpha | nameColor,
                              buf);
            pos = globalPos + 1;
            g_pFont->SetScaleFactors(1.0f, 1.0f);
        }
    }

}

void DrawControlPanel(void) {
    SplitHudScope splitScope;
    if ((hudPauseProgress >= 1.f || (FrSplitInput.racing && GameSettings.Paws)) &&
        !FrHudSettingsPreviewActive()) return;
    float x, y, xsize, ysize, tu, tv, twidth, theight, *p, frevs, dist, nearestdistahead, nearestdistbehind,
        localdist, f;
    long i, j, col, speed, revs, revdest, revper, revadd, pickup, pickup2, pos, time;
    unsigned long lastping;
    WCHAR buf[128];
    FrPlayer *player, *playerahead, *playerbehind;
    FrVector3 vec, vec2;
    // to support safe areas
    // Desktop edge margins; retain the aspect-ratio anchors without TV overscan.

    // are these the correct values?
    // should these values change depending on resolution, regular-vs-HDTV, etc?
    const HudLayout layout;
    const float wide = layout.wide, tall = layout.tall;
    const float standingsSlide = standingsProgress * standingsProgress * (3 - 2 * standingsProgress);
    // Keep the entire neighbours panel below the screen after finishing,
    // independently of the full standings sliding back to the left.
    const bool hideNeighbours = raceStandings || PLR_LocalPlayer->RaceFinishTime;
    const float neighboursDelta = Max(0.f, RealTimeStep) / .25f;
    neighboursProgress = Max(0.f, Min(1.f, neighboursProgress + (hideNeighbours ? neighboursDelta : -neighboursDelta)));
    const float neighboursSlide = neighboursProgress * neighboursProgress * (3 - 2 * neighboursProgress);
    const float neighboursDrop = 90.f * neighboursSlide;
    const float rankDrop = 64.f * neighboursSlide;
    const float sideSlide = (360.f + wide) * HudSlide();
    const float bottomSlide = (240.f + tall) * HudSlide();
    const float topSlide = (480.f + tall) * HudSlide();
    FLOAT fSafeAreaLeft = +16.0f - wide - sideSlide;
    FLOAT fSafeAreaRight = -16.0f + wide + sideSlide;
    FLOAT fSafeAreaTop = -tall;
    FLOAT fSafeAreaBottom = -26.0f + tall;
    FLOAT fSafeAreaCenter =
        0.0f; // should check things that are using this value (or using none of these values)
    int SafeAreaLeft = +16 - (int)wide - (int)sideSlide;
    int SafeAreaRight = -16 + (int)wide + (int)sideSlide;
    float SafeAreaTop = -tall;
    float SafeAreaBottom = -26 + tall;
    int SafeAreaCenter = 0; // should check things that are using this value (or using none of these values)
                            //$END_ADDITION

    // skip if editing

    if (CAM_MainCamera->Type == CAM_EDIT)
        return;

    // zbuffer off

    ZBUFFER_OFF();

    // draw spru boxes

    if (GameSettings.GameType != GAMETYPE_TESTDRIVE && GameSettings.GameType != GAMETYPE_PRACTICE && GameSettings.GameType != GAMETYPE_TRAINING)
        // Original engine frame with its full soft shadow; rank stays above it.
        DrawNewSpruBox(8 - wide - sideSlide, 408 + tall + neighboursDrop,
                        GameSettings.GameType == GAMETYPE_NETWORK_BATTLETAG ? 200 : 228, 64);

    if (GameSettings.GameType == GAMETYPE_CHAMPIONSHIP &&
        (ChampionshipEndMode == CHAMPIONSHIP_END_FAILED || ChampionshipEndMode == CHAMPIONSHIP_END_MENU) &&
        PLR_LocalPlayer->RaceFinishPos >= CUP_QUALIFY_POS && Players[0].RaceFinishPos != CRAZY_FINISH_POS) {
        DrawSpruBox(
            ((640 - wcslen(TEXT_TABLE(TEXT_CHAMP_FAILURE)) * 8.0f) / 2 - 4.0f - ChampionshipTableOffset + 8) *
                RenderSettings.GeomScaleX,
            96 * RenderSettings.GeomScaleY,
            (wcslen(TEXT_TABLE(TEXT_CHAMP_FAILURE)) * 8.0f + 8.0f) * RenderSettings.GeomScaleX,
            24.0f * RenderSettings.GeomScaleY, 0, 0);
    }

    // alpha

    BLEND_ALPHA();
    BLEND_SRC(fr::SourceAlpha);
    BLEND_DEST(fr::InverseSourceAlpha);

    // fx 1

    SET_TPAGE(TPAGE_FX1);

    // stunt arena stars

    if (GameSettings.GameType == GAMETYPE_TRAINING && !FrSplitStuntActive()) {
        for (i = 0; i < StarList.NumTotal; i++) {
            for (j = 0; j < StarList.NumFound; j++) {
                if (StarList.ID[j] == i)
                    break;
            }
            if (j == StarList.NumFound)
                DrawPanelSprite((float)i * 20 + 16 + SafeAreaLeft, 16 + (float)SafeAreaTop, 16, 16,
                                65.0f / 256.0f, 241.0f / 256.0f, 14.0f / 256.0f, 14.0f / 256.0f, 0xc0ffffff);
            else
                DrawPanelSprite((float)i * 20 + 16 + SafeAreaLeft, 16 + (float)SafeAreaTop, 16, 16,
                                81.0f / 256.0f, 241.0f / 256.0f, 14.0f / 256.0f, 14.0f / 256.0f, 0xc0ffffff);
        }
    }

    // position ring

    /*  DrawPanelSprite(16, 368, 96, 96, 1.0f / 256.0f, 129.0f / 256.0f, 62.0f / 256.0f, 62.0f / 256.0f,
       0xc0ffffff); for (player = PLR_PlayerHead ; player ; player = player->next)
        {
            dist = player->CarAI.FinishDistPanel * RAD;

            x = -(float)sin(dist) * 46.0f + 58.0f;
            y = -(float)cos(dist) * 46.0f + 412.0f;

            tu = 193.0f / 256.0f;
            tv = 49.0f / 256.0f;

            DrawPanelSprite(x, y, 10.0f, 10.0f, tu, tv, 8.0f / 256.0f, 8.0f / 256.0f,
       MultiPlayerColours[player->Slot] | 0xf0000000);
        }*/

    // fx 2

    SET_TPAGE(TPAGE_FX2);

    // wrong way?

    if (GameSettings.GameType != GAMETYPE_TESTDRIVE && GameSettings.GameType != GAMETYPE_PRACTICE && GameSettings.GameType != GAMETYPE_TRAINING) {
        if (WrongWayFlag != PLR_LocalPlayer->driverState.WrongWay)
            WrongWayTimer += TimeStep;
        else
            WrongWayTimer = 0.0f;

        if (WrongWayTimer >= WRONG_WAY_TOLERANCE)
            WrongWayFlag = !WrongWayFlag;

        if (WrongWayFlag && TIME2MS(TimerCurrent) & 256 &&
            !PLR_LocalPlayer->RaceFinishTime && !CountdownTime) {
            DrawPanelSprite(288 + (float)SafeAreaCenter, 16 + (float)SafeAreaTop - topSlide, 64, 64, 129.0f / 256.0f,
                            65.0f / 256.0f, 62.0f / 256.0f, 62.0f / 256.0f, 0xc0ffffff);

            //          if (!(TIME2MS(TimerLast) & 256))
            //              PlaySfx(SFX_WRONGWAY, SFX_MAX_VOL, SFX_CENTRE_PAN, 16384, 2);
        }
    }

    // track dir?

    if (GameSettings.GameType != GAMETYPE_TESTDRIVE && GameSettings.GameType != GAMETYPE_PRACTICE && GameSettings.GameType != GAMETYPE_TRAINING &&
        PLR_LocalPlayer->TrackDirCount && (PLR_LocalPlayer->RaceFinishTime == 0)) {
        if (!WrongWayFlag) {
            p = &TrackDirUV[PLR_LocalPlayer->TrackDirType * 4];
            tu = *p++ / 256.0f;
            tv = *p++ / 256.0f;
            twidth = *p++ / 256.0f;
            theight = *p++ / 256.0f;

            if (PLR_LocalPlayer->TrackDirCount > TRACK_DIR_COUNT - TRACK_DIR_FADE_COUNT)
                col = (unsigned long)(TRACK_DIR_COUNT - PLR_LocalPlayer->TrackDirCount) << 25;
            else if (PLR_LocalPlayer->TrackDirCount < TRACK_DIR_FADE_COUNT)
                col = (unsigned long)(PLR_LocalPlayer->TrackDirCount) << 25;
            else
                col = 255 << 24;
            col |= 0xffffff;

            if (GameSettings.Mirrored) {
                tu += twidth;
                twidth = -twidth;
            }

            DrawPanelSprite(288 + (float)SafeAreaCenter, 16 + (float)SafeAreaTop - topSlide, 64, 64, tu, tv, twidth,
                            theight, col);
        }

        if ((PLR_LocalPlayer->TrackDirCount -= TimeStep * 720.0f) < 0)
            PLR_LocalPlayer->TrackDirCount = 0;
    }

    // The floor route guide replaces the rotating race HUD arrow.
    // Split screen always enables the floor guide, independent of the saved setting.
    if (!FrRouteGuideEnabled && !FrSplitInput.racing &&
        GameSettings.GameType != GAMETYPE_TESTDRIVE && GameSettings.GameType != GAMETYPE_PRACTICE && GameSettings.GameType != GAMETYPE_TRAINING &&
        GameSettings.GameType != GAMETYPE_NETWORK_BATTLETAG) {
        for (i = 0; i < 4; i++) {
            DrawVertsTEX1[i].sx =
                (16 - wide - sideSlide) +
                (-(float)sin(PLR_LocalPlayer->driverState.AngleToNextNode + ((float)i / 4.0f * RAD)) * 32.0f *
                     (GameSettings.Mirrored ? -1.0f : 1.0f) +
                 96.0f) *
                    RenderSettings.GeomScaleX +
                ScreenLeftClip;
            DrawVertsTEX1[i].sy =
                SafeAreaBottom +
                ((float)cos(PLR_LocalPlayer->driverState.AngleToNextNode + ((float)i / 4.0f * RAD)) * 32.0f +
                 (396.0f + rankDrop)) *
                    RenderSettings.GeomScaleY +
                ScreenTopClip;
            DrawVertsTEX1[i].sz = 0; // explicitly set z (even though z-buffer off) to avoid near/far clipping
            DrawVertsTEX1[i].rhw = 1.0f;
            DrawVertsTEX1[i].color = 0xc0ffffff;
        }

        DrawVertsTEX1[0].tu = DrawVertsTEX1[3].tu = 2.0f / 256.0f;
        DrawVertsTEX1[1].tu = DrawVertsTEX1[2].tu = 62.0f / 256.0f;
        DrawVertsTEX1[0].tv = DrawVertsTEX1[1].tv = 66.0f / 256.0f;
        DrawVertsTEX1[2].tv = DrawVertsTEX1[3].tv = 126.0f / 256.0f;

        fr::drawScreen(fr::Primitive::Fan, DrawVertsTEX1, 4);
    }

    // bomb tag dir arrow

    OBJECT* battleTarget = GameSettings.GameType == GAMETYPE_NETWORK_BATTLETAG
                               ? (FoxObj ? FoxObj : FrGetActiveBattleStar())
                               : nullptr;
    if (battleTarget && battleTarget->player != PLR_LocalPlayer) {
        const FrVector3* targetPos = battleTarget->player ? &battleTarget->player->car.Body->Centre.Pos
                                                          : &battleTarget->body.Centre.Pos;
        SubVector(targetPos, &PLR_LocalPlayer->car.Body->Centre.Pos, &vec);
        TransposeRotVector(&PLR_LocalPlayer->car.Body->Centre.WMatrix, &vec, &vec2);
        f = (float)atan2(vec2.v[X], vec2.v[Z]) + RAD * 3.0f / 8.0f;

        for (i = 0; i < 4; i++) {
            DrawVertsTEX1[i].sx =
                (-(float)sin(f + ((float)i / 4.0f * RAD)) * 32.0f * (GameSettings.Mirrored ? -1.0f : 1.0f) +
                 320.0f) *
                    RenderSettings.GeomScaleX +
                ScreenLeftClip;
            DrawVertsTEX1[i].sy =
                ((float)cos(f + ((float)i / 4.0f * RAD)) * 32.0f + (380.0f + tall + bottomSlide)) * RenderSettings.GeomScaleY +
                ScreenTopClip;
            DrawVertsTEX1[i].sz = 0; // explicitly set z (even though z-buffer off) to avoid near/far clipping
            DrawVertsTEX1[i].rhw = 1.0f;
            DrawVertsTEX1[i].color = 0xffffffff;
        }

        DrawVertsTEX1[0].tu = DrawVertsTEX1[3].tu = 2.0f / 256.0f;
        DrawVertsTEX1[1].tu = DrawVertsTEX1[2].tu = 62.0f / 256.0f;
        DrawVertsTEX1[0].tv = DrawVertsTEX1[1].tv = 66.0f / 256.0f;
        DrawVertsTEX1[2].tv = DrawVertsTEX1[3].tv = 126.0f / 256.0f;

        fr::drawScreen(fr::Primitive::Fan, DrawVertsTEX1, 4);
    }

    // revs

    frevs = abs(PLR_LocalPlayer->car.Revs / PLR_LocalPlayer->car.MaxRevs);
    FTOL(frevs, revs);
    FTOL((frevs - (float)revs) * REV_LIT_MAX, revper);
    FTOL(TimeStep * 1024, revadd);

    for (i = 0; i < REV_LIT_NUM; i++) {
        if (revs > i)
            revdest = REV_LIT_MAX;
        else if (revs < i)
            revdest = 0;
        else
            revdest = revper;

        if (RevLit[i] < revdest) {
            RevLit[i] += revadd * 4;
            if (RevLit[i] > REV_LIT_MAX)
                RevLit[i] = REV_LIT_MAX;
        } else if (RevLit[i] > revdest) {
            RevLit[i] -= revadd;
            if (RevLit[i] < 0)
                RevLit[i] = 0;
        }
    }

    DrawHudRevs(wide, sideSlide, SafeAreaBottom, TexInfo[TPAGE_FX2].Texture, false);

    // pickup

    if (GameSettings.GameType != GAMETYPE_TRIAL && GameSettings.GameType != GAMETYPE_TESTDRIVE && GameSettings.GameType != GAMETYPE_PRACTICE &&
        GameSettings.GameType != GAMETYPE_TRAINING && GameSettings.AllowPickups) {
        const auto* fxTexture = TexInfo[TPAGE_FX2].Texture;
        const bool restoredFx = fxTexture && fxTexture->width == 1024 && fxTexture->height == 1024;
        DrawPanelSprite(0 + (float)SafeAreaLeft, 60 + (float)SafeAreaTop, 64, 64,
                        restoredFx ? 750.f / 1024.f : 190.f / 256.f,
                        restoredFx ? 617.f / 1024.f : 157.f / 256.f,
                        restoredFx ? 274.f / 1024.f : 64.f / 256.f,
                        restoredFx ? 277.f / 1024.f : 64.f / 256.f, 0xffffffff);

        if (PLR_LocalPlayer->PickupNum) {
            pickup = PLR_LocalPlayer->PickupType;
            col = 0;
        } else if (PLR_LocalPlayer->PickupCycleSpeed && FrBoatRacingActive()) {
            // Boat Racing never hands out chrome balls, so the roulette
            // leaves them out too. The spin is re-spread over the
            // remaining icons so that it still stops on the rolled pickup.
            static const long boatPickups[] = {
                PICKUP_TYPE_SHOCKWAVE, PICKUP_TYPE_FIREWORK, PICKUP_TYPE_FIREWORKPACK,
                PICKUP_TYPE_PUTTYBOMB, PICKUP_TYPE_WATERBOMB, PICKUP_TYPE_ELECTROPULSE,
                PICKUP_TYPE_OILSLICK,  PICKUP_TYPE_TURBO,    PICKUP_TYPE_CLONE,
                PICKUP_TYPE_WHIRLPOOL, PICKUP_TYPE_GLOBAL,
            };
            const long count = sizeof(boatPickups) / sizeof(boatPickups[0]);
            const long dest = NearestInt(PLR_LocalPlayer->PickupCycleDest);
            long destSlot = 0;
            for (long i = 0; i < count; ++i)
                if (boatPickups[i] == dest)
                    destSlot = i;
            float ahead = PLR_LocalPlayer->PickupCycleType - (float)dest;
            ahead = fmodf(ahead, (float)PICKUP_NTYPES);
            if (ahead < 0)
                ahead += (float)PICKUP_NTYPES;
            float slot = fmodf((float)destSlot + ahead * (float)count / (float)PICKUP_NTYPES, (float)count);
            const long index = (long)slot;
            pickup = boatPickups[index % count];
            pickup2 = boatPickups[(index + 1) % count];

            FTOL((slot - (float)index) * Real(0x80), col);
            col |= (col << 8) | (col << 16);
        } else if (PLR_LocalPlayer->PickupCycleSpeed) {
            pickup = (long)PLR_LocalPlayer->PickupCycleType;
            pickup2 = (pickup + 1) % PICKUP_NTYPES;

            FTOL((PLR_LocalPlayer->PickupCycleType - (float)pickup) * Real(0x80), col);
            col |= (col << 8) | (col << 16);
        } else {
            pickup = -1;
        }

        if (pickup != -1) {
            BLEND_ON();
            BLEND_SRC(fr::One);
            BLEND_DEST(fr::One);

            tu = (PickupUV[pickup * 2]) / 256.0f;
            tv = (PickupUV[pickup * 2 + 1]) / 256.0f;
            if (PLR_LocalPlayer->PickupCycleSpeed) {
                DrawHudPickup(pickup, 16 + (float)SafeAreaLeft, 76 + (float)SafeAreaTop, 0x808080 - col);
            } else {
                DrawHudPickup(pickup, 16 + (float)SafeAreaLeft, 76 + (float)SafeAreaTop, 0xffffff - col);
            }

            if (col) {
                tu = (PickupUV[pickup2 * 2]) / 256.0f;
                tv = (PickupUV[pickup2 * 2 + 1]) / 256.0f;
                DrawHudPickup(pickup2, 16 + (float)SafeAreaLeft, 76 + (float)SafeAreaTop, col);
            }

            BLEND_ALPHA();
            BLEND_SRC(fr::SourceAlpha);
            BLEND_DEST(fr::InverseSourceAlpha);
        }
    }

    // lag

    if (IsMultiPlayer() && !CountdownTime) {
        for (player = PLR_PlayerHead; player; player = player->next)
            if (player->type == PLAYER_REMOTE) {
                lastping = TotalRacePhysicsTime - player->car.RemoteData[player->car.NewDat].Time;
                if (lastping >= 1000 && !(lastping & 0x80000000)) {
                    DrawPanelSprite(20 + (float)SafeAreaLeft, 128 + (float)SafeAreaTop, 32.0f, 32.0f,
                                    64.0f / 256.0f, 192.0f / 256.0f, 32.0f / 256.0f, 32.0f / 256.0f,
                                    0xc0ffffff);
                    break;
                }
            }
    }

    // normal font

    SET_TPAGE(TPAGE_FONT);

    if (FrSplitStuntActive()) {
        const auto sx = g_pFont->m_fXScaleFactor, sy = g_pFont->m_fYScaleFactor;
        g_pFont->SetScaleFactors(1.f, 1.f);
        const long remaining = FrSplitStuntMilliseconds();
        const float left = 16 - wide - sideSlide;
        const float right = 624 + wide + sideSlide;
        const float top = 16 + fSafeAreaTop;
        BeginTextState();
        g_pFont->DrawText(left, top, MENU_COLOR_OPAQUE | FrHudRgb(), TEXT_TABLE(TEXT_PROGRESS_STARS));
        swprintf(buf, L"%ld / %ld", FrSplitStuntScore(PLR_LocalPlayer), TotalStarNum);
        g_pFont->DrawText(left, top + 20, MENU_TEXT_RGB_NORMAL, buf);
        g_pFont->DrawText(right, top, MENU_COLOR_OPAQUE | FrHudRgb(), L"Time Left", MENU_FONT_RIGHT);
        swprintf(buf, L"%02ld:%02ld:%03ld", remaining / 60000, (remaining / 1000) % 60,
                 remaining % 1000);
        g_pFont->DrawText(right, top + 20, MENU_TEXT_RGB_NORMAL, buf, MENU_FONT_RIGHT);
        const long rank = FrSplitStuntRank(PLR_LocalPlayer);
        g_pFont->SetScaleFactors(1.5f, 1.5f);
        swprintf(buf, L"%ld%s", rank, RacePositionSuffix(rank));
        g_pFont->DrawText(left, 424 + tall + bottomSlide, MENU_TEXT_RGB_NORMAL, buf);
        g_pFont->SetScaleFactors(sx, sy);
        RenderTP = -1;
        SET_TPAGE(TPAGE_FONT);
    }
    // stunt arena star count

    if (GameSettings.GameType == GAMETYPE_TRAINING && !FrSplitStuntActive()) {
        // The engine font is proportional: position each part by its measured
        // width instead of overlaying a slash on PC fixed-width spaces.
        const float oldX = g_pFont->m_fXScaleFactor;
        const float oldY = g_pFont->m_fYScaleFactor;
        g_pFont->SetScaleFactors(1.0f, 1.0f);
        float right = 640.0f + SafeAreaRight - 16.0f;
        const float top = 16.0f + SafeAreaTop;
        swprintf(buf, L"%02ld", StarList.NumTotal);
        g_pFont->DrawText(right, top, MENU_TEXT_RGB_NORMAL, buf, MENU_FONT_RIGHT);
        right -= g_pFont->GetTextWidth(buf) + 6.0f;
        g_pFont->DrawText(right, top, MENU_COLOR_OPAQUE | FrHudRgb(), L"/", MENU_FONT_RIGHT);
        right -= g_pFont->GetTextWidth(L"/") + 6.0f;
        swprintf(buf, L"%02ld", StarList.NumFound);
        g_pFont->DrawText(right, top, MENU_TEXT_RGB_NORMAL, buf, MENU_FONT_RIGHT);
        g_pFont->SetScaleFactors(oldX, oldY);
    }

    // pickup num

    if (GameSettings.GameType != GAMETYPE_TRIAL && GameSettings.GameType != GAMETYPE_TESTDRIVE && GameSettings.GameType != GAMETYPE_PRACTICE &&
        GameSettings.GameType != GAMETYPE_TRAINING && GameSettings.AllowPickups &&
        PLR_LocalPlayer->PickupNum &&
        (PLR_LocalPlayer->PickupNum > 1 || (PLR_LocalPlayer->PickupType == PICKUP_TYPE_FIREWORKPACK) ||
         (PLR_LocalPlayer->PickupType == PICKUP_TYPE_WATERBOMB))) {
        swprintf(buf, L"%d", PLR_LocalPlayer->PickupNum);
        // Match the lap counter font and keep the count inside the icon's
        // lower-right corner, including when the count has multiple digits.
        g_pFont->DrawText(54.0f + SafeAreaLeft, 94.0f + SafeAreaTop, MENU_COLOR_OPAQUE | MENU_COLOR_YELLOW,
                          buf, MENU_FONT_RIGHT);
    }

    // console

    if (ConsoleTimer && !FrSplitInput.racing) {
        ConsoleTimer -= TimeStep;
        if (ConsoleTimer < 0.0f)
            ConsoleTimer = 0.0f;

        if (ConsoleTimer > ConsoleStartTime - 0.5f) // 1.5f)
        {
            // FTOL((2.0f - ConsoleTimer) * 511.0f, i);
            FTOL((ConsoleStartTime - ConsoleTimer) * 511.0f, i);
        } else if (ConsoleTimer < 0.5f) {
            FTOL(ConsoleTimer * 511.0f, i);
        } else {
            i = 255;
        }

        if (PLR_LocalPlayer->RaceFinishTime &&
            (!wcscmp(ConsoleMessage1, TEXT_TABLE(TEXT_PRESS_START_TO_CONTINUE)) ||
             (GameSettings.GameType == GAMETYPE_CHAMPIONSHIP &&
              !wcscmp(ConsoleMessage1, TEXT_TABLE(TEXT_PRESS_ANY_BUTTON))))) {
            const float tableBottom = NumPlayers > 12
                ? 116.f + 45.f + 15.f * ((NumPlayers + 1) / 2)
                : 150.f + 48.f + 20.f * StartData.PlayerNum;
            const float promptY = Max(369.f + tall, tableBottom + 16.f);
            g_pFont->DrawText(320, promptY + bottomSlide, ConsoleRGB1 | i << 24,
                              ConsoleMessage1, MENU_FONT_CENTER_X);
        } else if (ConsoleMessage2) {
            // Display a 2-line message
            g_pFont->DrawText(320, 349 + tall + bottomSlide, ConsoleRGB1 | i << 24, ConsoleMessage1, MENU_FONT_CENTER_X);
            g_pFont->DrawText(320, 369 + tall + bottomSlide, ConsoleRGB2 | i << 24, ConsoleMessage2, MENU_FONT_CENTER_X);
        } else {
            // Display a 1-line message
            g_pFont->DrawText(320, 369 + tall + bottomSlide, ConsoleRGB1 | i << 24, ConsoleMessage1, MENU_FONT_CENTER_X);
        }

        // Restore tpage setting which got obliterated by the new font code
        RenderTP = -1;
        SET_TPAGE(TPAGE_FONT);
    }

    // split time?

    if (PLR_LocalPlayer->DisplaySplitCount && GameSettings.GameType != GAMETYPE_TESTDRIVE && GameSettings.GameType != GAMETYPE_PRACTICE &&
        GameSettings.GameType != GAMETYPE_TRAINING) {
        PLR_LocalPlayer->DisplaySplitCount -= TimeStep;
        if (PLR_LocalPlayer->DisplaySplitCount < 0)
            PLR_LocalPlayer->DisplaySplitCount = 0;

        g_pFont->DrawText(320, 128 + SafeAreaTop - topSlide, MENU_COLOR_OPAQUE | FrHudRgb(),
                          TEXT_TABLE(TEXT_PANEL_GHOSTSPLIT), MENU_FONT_CENTER_X);
        if (PLR_LocalPlayer->DisplaySplitTime > 0)
            swprintf(buf, L"+%02d:%02d:%03d", MINUTES(PLR_LocalPlayer->DisplaySplitTime),
                     SECONDS(PLR_LocalPlayer->DisplaySplitTime),
                     THOUSANDTHS(PLR_LocalPlayer->DisplaySplitTime));
        else
            swprintf(buf, L"-%02d:%02d:%03d", MINUTES(-PLR_LocalPlayer->DisplaySplitTime),
                     SECONDS(-PLR_LocalPlayer->DisplaySplitTime),
                     THOUSANDTHS(-PLR_LocalPlayer->DisplaySplitTime));
        g_pFont->DrawText(320, 148 + SafeAreaTop - topSlide, MENU_TEXT_RGB_NORMAL, buf, MENU_FONT_CENTER_X);
        RenderTP = -1;
        SET_TPAGE(TPAGE_FONT);
    }

    // lap time

    if (PLR_LocalPlayer->RaceFinishTime == 0 && GameSettings.GameType != GAMETYPE_NETWORK_BATTLETAG &&
        GameSettings.GameType != GAMETYPE_TESTDRIVE && GameSettings.GameType != GAMETYPE_PRACTICE && GameSettings.GameType != GAMETYPE_TRAINING) {
        g_pFont->DrawText(624 + wide + sideSlide, 96 + fSafeAreaTop, MENU_COLOR_OPAQUE | FrHudRgb(),
                          TEXT_TABLE(TEXT_PANEL_LAPTIME), MENU_FONT_RIGHT);
        swprintf(buf, L"%02d:%02d:%03d", MINUTES(PLR_LocalPlayer->car.CurrentLapTime),
                 SECONDS(PLR_LocalPlayer->car.CurrentLapTime),
                 THOUSANDTHS(PLR_LocalPlayer->car.CurrentLapTime));
        g_pFont->DrawText(624 + wide + sideSlide, 116 + fSafeAreaTop, MENU_TEXT_RGB_NORMAL, buf, MENU_FONT_RIGHT);

        // Restore tpage setting which got obliterated by the new font code
        RenderTP = -1;
        SET_TPAGE(TPAGE_FONT);
    }

    // DEBUG - Timestep and Number of physics loops

    // bomb tag timer

    if (GameSettings.GameType == GAMETYPE_NETWORK_BATTLETAG) {
        g_pFont->DrawText(624 + wide + sideSlide, 16 + fSafeAreaTop, MENU_COLOR_OPAQUE | FrHudRgb(),
                          L"Time left", MENU_FONT_RIGHT);
        swprintf(buf, L"%02d:%02d:%03d", MINUTES(PLR_LocalPlayer->BombTagTimer),
                 SECONDS(PLR_LocalPlayer->BombTagTimer), THOUSANDTHS(PLR_LocalPlayer->BombTagTimer));
        g_pFont->DrawText(624 + wide + sideSlide, 36 + fSafeAreaTop, MENU_TEXT_RGB_NORMAL, buf, MENU_FONT_RIGHT);

        // Restore tpage setting which got obliterated by the new font code
        RenderTP = -1;
        SET_TPAGE(TPAGE_FONT);

        const float starLabelY = 420.f + tall + bottomSlide;
        if (FoxObj && FoxObj->player) {
            g_pFont->DrawText(320, starLabelY, MENU_COLOR_OPAQUE | FrHudRgb(),
                              L"Current star holder:", MENU_FONT_CENTER_X);
            swprintf(buf, L"%S - %02d:%02d:%03d", FoxObj->player == PLR_LocalPlayer ? "You" : FoxObj->player->PlayerName,
                     MINUTES(FoxObj->player->BombTagTimer), SECONDS(FoxObj->player->BombTagTimer),
                     THOUSANDTHS(FoxObj->player->BombTagTimer));
            g_pFont->DrawText(320, starLabelY + 20, MENU_TEXT_RGB_NORMAL, buf, MENU_FONT_CENTER_X);
        } else {
            g_pFont->DrawText(320, starLabelY, MENU_COLOR_OPAQUE | FrHudRgb(),
                              L"Star location", MENU_FONT_CENTER_X);
        }
        RenderTP = -1;
        SET_TPAGE(TPAGE_FONT);
    }

    // race time

    if (GameSettings.GameType != GAMETYPE_TRIAL && GameSettings.GameType != GAMETYPE_NETWORK_BATTLETAG &&
        GameSettings.GameType != GAMETYPE_TESTDRIVE && GameSettings.GameType != GAMETYPE_PRACTICE && GameSettings.GameType != GAMETYPE_TRAINING) {
        if (PLR_LocalPlayer->RaceFinishTime == 0) {
            g_pFont->DrawText(624 + wide + sideSlide, 136 + fSafeAreaTop, MENU_COLOR_OPAQUE | FrHudRgb(),
                              TEXT_TABLE(TEXT_PANEL_RACETIME), MENU_FONT_RIGHT);
            swprintf(buf, L"%02d:%02d:%03d", MINUTES(TotalRaceTime), SECONDS(TotalRaceTime),
                     THOUSANDTHS(TotalRaceTime));
            g_pFont->DrawText(624 + wide + sideSlide, 156 + fSafeAreaTop, MENU_TEXT_RGB_NORMAL, buf, MENU_FONT_RIGHT);
        } else {
            g_pFont->DrawText(624 + wide + sideSlide, 96 + fSafeAreaTop, MENU_COLOR_OPAQUE | FrHudRgb(),
                              TEXT_TABLE(TEXT_PANEL_RACETIME), MENU_FONT_RIGHT);
            swprintf(buf, L"%02d:%02d:%03d", MINUTES(PLR_LocalPlayer->RaceFinishTime),
                     SECONDS(PLR_LocalPlayer->RaceFinishTime), THOUSANDTHS(PLR_LocalPlayer->RaceFinishTime));
            g_pFont->DrawText(624 + wide + sideSlide, 116 + fSafeAreaTop, MENU_TEXT_RGB_NORMAL, buf, MENU_FONT_RIGHT);
        }

        // Restore tpage setting which got obliterated by the new font code
        RenderTP = -1;
        SET_TPAGE(TPAGE_FONT);
    }

    // record lap

    if (GameSettings.GameType == GAMETYPE_TRIAL && TrackRecords.RecordLap[0].Time != MAX_LAP_TIME) {
        g_pFont->DrawText(624 + wide + sideSlide, 136 + fSafeAreaTop, MENU_COLOR_OPAQUE | MENU_COLOR_YELLOW,
                          TEXT_TABLE(TEXT_RECORD), MENU_FONT_RIGHT);
        swprintf(buf, L"%02d:%02d:%03d", MINUTES(TrackRecords.RecordLap[0].Time),
                 SECONDS(TrackRecords.RecordLap[0].Time), THOUSANDTHS(TrackRecords.RecordLap[0].Time));
        g_pFont->DrawText(624 + wide + sideSlide, 156 + fSafeAreaTop, MENU_TEXT_RGB_NORMAL, buf, MENU_FONT_RIGHT);

        // Restore tpage setting which got obliterated by the new font code
        RenderTP = -1;
        SET_TPAGE(TPAGE_FONT);
    }

    // ghost lap

    if (GameSettings.GameType == GAMETYPE_TRIAL && GHO_GhostDataExists) {
        g_pFont->DrawText(624 + wide + sideSlide, 176 + fSafeAreaTop, MENU_COLOR_OPAQUE | MENU_COLOR_YELLOW,
                          TEXT_TABLE(TEXT_PANEL_GHOSTTIME), MENU_FONT_RIGHT);
        swprintf(buf, L"%02d:%02d:%03d", MINUTES(GHO_BestGhostInfo->Time[MAX_SPLIT_TIMES]),
                 SECONDS(GHO_BestGhostInfo->Time[MAX_SPLIT_TIMES]),
                 THOUSANDTHS(GHO_BestGhostInfo->Time[MAX_SPLIT_TIMES]));
        g_pFont->DrawText(624 + wide + sideSlide, 196 + fSafeAreaTop, MENU_TEXT_RGB_NORMAL, buf, MENU_FONT_RIGHT);

        // Restore tpage setting which got obliterated by the new font code
        RenderTP = -1;
        SET_TPAGE(TPAGE_FONT);
    }

    // challenge time

    if (GameSettings.GameType == GAMETYPE_TRIAL && FrIsProgressTrack(GameSettings.Level)) {
        i = 0;
        time = 0;
        LEVELINFO* levinfo = GetLevelInfo(GameSettings.Level);

        if (!GameSettings.Mirrored && !GameSettings.Reversed) {
            i = IsSecretBeatTimeTrial(GameSettings.Level);
            time = levinfo->ChallengeTimeNormal;
        }

        else if (!GameSettings.Mirrored && GameSettings.Reversed) {
            i = IsSecretBeatTimeTrialReverse(GameSettings.Level);
            time = levinfo->ChallengeTimeReversed;
        }

        else if (GameSettings.Mirrored && !GameSettings.Reversed) {
            i = IsSecretBeatTimeTrialMirror(GameSettings.Level);
            time = levinfo->ChallengeTimeNormal;
        }

        if (time) {
            if (i) {
                ChallengeFlash -= (long)(TimeStep * 1000.0f);
                if (ChallengeFlash < 0)
                    ChallengeFlash = 0;
            } else {
                ChallengeFlash = CHALLENGE_FLASH_TIME;
            }

            if (!i || (ChallengeFlash & 128)) {
                g_pFont->DrawText(624 + wide + sideSlide, 216 + fSafeAreaTop, MENU_COLOR_OPAQUE | MENU_COLOR_YELLOW,
                                  TEXT_TABLE(TEXT_PANEL_CHALLENGETIME), MENU_FONT_RIGHT);
                swprintf(buf, L"%02d:%02d:%03d", MINUTES(time), SECONDS(time), THOUSANDTHS(time));
                g_pFont->DrawText(624 + wide + sideSlide, 236 + fSafeAreaTop, MENU_TEXT_RGB_NORMAL, buf, MENU_FONT_RIGHT);

                // Restore tpage setting which got obliterated by the new font code
                RenderTP = -1;
                SET_TPAGE(TPAGE_FONT);
            }
            if (ChallengeFlash != CHALLENGE_FLASH_TIME && ChallengeFlash & 128) {
                // Use the same engine font metrics and logical centre for the
                // frame and text. Draw both after updating the flash timer.
                const WCHAR* message = TEXT_TABLE(TEXT_PANEL_CHALLENGE_BEATEN);
                const float width = g_pFont->GetTextWidth(message) + 40.f;
                DrawNewSpruBox(320.f - width * .5f, 218.f - topSlide, width, 44.f);
                g_pFont->DrawText(320.f, 230.f - topSlide, MENU_TEXT_RGB_NORMAL, message, MENU_FONT_CENTER_X);
                RenderTP = -1;
                SET_TPAGE(TPAGE_FONT);
            }
        } else {
        }
    }

    // Reserve the second line only for scaled speed units.
    const bool scaledSpeed = SpeedUnits == SPEED_SCALEDMPH || SpeedUnits == SPEED_SCALEDKPH;
    const float speedY = (scaledSpeed ? 424.f : 444.f) + tall;

    g_pFont->DrawText(624 + wide + sideSlide, speedY, MENU_COLOR_OPAQUE | FrHudRgb(),
                      TEXT_TABLE(SpeedUnitText[SpeedUnits]), MENU_FONT_RIGHT);
    FLOAT fUnitsStringWidth = g_pFont->GetTextWidth(TEXT_TABLE(SpeedUnitText[SpeedUnits]));

    speed = (long)(SpeedUnitScale[SpeedUnits] * VecLen(&PLR_LocalPlayer->car.Body->Centre.Vel));
    swprintf(buf, L"%4d ", speed);
    g_pFont->DrawText(624 + wide + sideSlide - fUnitsStringWidth, speedY, MENU_TEXT_RGB_NORMAL, buf, MENU_FONT_RIGHT);

    if (scaledSpeed)
        g_pFont->DrawText(624 + wide + sideSlide, speedY + 20.f, MENU_COLOR_SEETHROUGH | FrHudRgb(),
                          TEXT_TABLE(TEXT_SCALED), MENU_FONT_RIGHT);

    // Restore tpage setting which got obliterated by the new font code
    RenderTP = -1;
    SET_TPAGE(TPAGE_FONT);

    // best acc
    //  swprintf(buf, L"0-15: %3dms", (PLR_LocalPlayer->car.Best0to15 > ZERO)? (int)(1000 *
    //  PLR_LocalPlayer->car.Best0to15): 0); DumpText(100, 50, 12, 16, 0xc0ffffff, buf); swprintf(buf, L"0-25:
    //  %3dms", (PLR_LocalPlayer->car.Best0to25 > ZERO)? (int)(1000 * PLR_LocalPlayer->car.Best0to25): 0);
    //  DumpText(100, 70, 12, 16, 0xc0ffffff, buf);
    //  swprintf(buf, L"ValidNode: %d (%d)", PLR_LocalPlayer->ValidRailCamNode,
    //  (PLR_LocalPlayer->ValidRailCamNode == -1)? -1: CAM_CameraNode[PLR_LocalPlayer->ValidRailCamNode].ID);
    //  DumpText(100, 50, 12, 16, MENU_COLOR_OPAQUE|MENU_COLOR_RED, buf);
    //  swprintf(buf, L"BangMag: %d", (int)(100 * PLR_LocalPlayer->car.Body->BangMag));
    //  DumpText(100, 50, 12, 16, MENU_COLOR_OPAQUE|MENU_COLOR_RED, buf);
    //  swwprintf(buf,L "Down: %8d %8d %8d (%8d)", (int)(100 * DEBUG_DownForce.v[X]), (int)(100 *
    //  DEBUG_DownForce.v[Y]), (int)(100 * DEBUG_DownForce.v[Z]), (int)(100 *
    //  PLR_LocalPlayer->car.DownForceMod)); DumpText(100, 50, 8, 12, MENU_COLOR_OPAQUE|MENU_COLOR_RED, buf);
    //  swprintf(buf, L"StuckTime: %8d", (int)(1000.0f * PLR_LocalPlayer->CarAI.StuckCnt));
    //  DumpText(100, 70, 8, 12, MENU_COLOR_OPAQUE|MENU_COLOR_RED, buf);
    //  swprintf(buf, L"RPL Buffer %8d (%8d)", ReplayBufferBytesStored, ReplayDataBufSize);
    //  DumpText(100, 50, 8, 12, MENU_COLOR_OPAQUE|MENU_COLOR_RED, buf);
    //  swprintf(buf, L"RaceTime: %8d   OverlapTime: %8d", TotalRacePhysicsTime, OverlapTime);
    //  DumpText(100, 70, 8, 12, MENU_COLOR_OPAQUE|MENU_COLOR_RED, buf);
    //  swprintf(buf, L"Timeout: %s", (PLR_LocalPlayer->car.RemoteTimeout)? l"TRUE": l"FALSE");
    //  DumpText(100, 70, 8, 12, MENU_COLOR_OPAQUE|MENU_COLOR_RED, buf);
    //  swprintf(buf, L"%f %f %f %f", time0, time1, time2, timeNow);
    //  DumpText(100, 70, 8, 16, MENU_COLOR_OPAQUE|MENU_COLOR_RED, buf);
    //  swprintf(buf, L"%d", ServerID);
    //  DumpText(100, 70, 8, 16, MENU_COLOR_OPAQUE|MENU_COLOR_RED, buf);
    //  swprintf(buf, L"%f", PLR_LocalPlayer->car.LastHitTimer);
    //  DumpText(100, 70, 8, 16, MENU_COLOR_OPAQUE|MENU_COLOR_RED, buf);

    //  swprintf(buf, L"Tests: %4d Passes: %4d (Max: %4d)", COL_NCollsTested, COL_NCollsPassed,
    //  PosToCollGrid(&PLR_LocalPlayer->car.Body->Centre.Pos)->NCollPolys); DumpText(100, 70, 8, 16,
    //  MENU_COLOR_OPAQUE|MENU_COLOR_RED, buf);

    //  swprintf(buf, L"Body-Body: %4d", COL_NBodyBodyTests);
    //  DumpText(100, 90, 8, 16, MENU_COLOR_OPAQUE|MENU_COLOR_RED, buf);

    /*  // Wheel contact information
        swprintf(buf, L"Floor: %3s;  Wall: %3s;  Side: %3s  Other: %3s",
            (IsWheelInFloorContact(&PLR_LocalPlayer->car.Wheel[0]))? L"Yes": L"No",
            (IsWheelInWallContact(&PLR_LocalPlayer->car.Wheel[0]))? L"Yes": L"No",
            (IsWheelInSideContact(&PLR_LocalPlayer->car.Wheel[0]))? L"Yes": L"No",
            (IsWheelInOtherContact(&PLR_LocalPlayer->car.Wheel[0]))? L"Yes": L"No");
        DumpText(50, 50, 8, 12, MENU_COLOR_OPAQUE|MENU_COLOR_YELLOW, buf);

        swprintf(buf, L"Floor: %3s;  Wall: %3s;  Side: %3s  Other: %3s",
            (IsWheelInFloorContact(&PLR_LocalPlayer->car.Wheel[1]))? L"Yes": L"No",
            (IsWheelInWallContact(&PLR_LocalPlayer->car.Wheel[1]))? L"Yes": L"No",
            (IsWheelInSideContact(&PLR_LocalPlayer->car.Wheel[1]))? L"Yes": L"No",
            (IsWheelInOtherContact(&PLR_LocalPlayer->car.Wheel[1]))? L"Yes": L"No");
        DumpText(50, 70, 8, 12, MENU_COLOR_OPAQUE|MENU_COLOR_YELLOW, buf);

        swprintf(buf, L"Floor: %3s;  Wall: %3s;  Side: %3s  Other: %3s",
            (IsWheelInFloorContact(&PLR_LocalPlayer->car.Wheel[2]))? L"Yes": L"No",
            (IsWheelInWallContact(&PLR_LocalPlayer->car.Wheel[2]))? L"Yes": L"No",
            (IsWheelInSideContact(&PLR_LocalPlayer->car.Wheel[2]))? L"Yes": L"No",
            (IsWheelInOtherContact(&PLR_LocalPlayer->car.Wheel[2]))? L"Yes": L"No");
        DumpText(50, 90, 8, 12, MENU_COLOR_OPAQUE|MENU_COLOR_YELLOW, buf);

        swprintf(buf, L"Floor: %3s;  Wall: %3s;  Side: %3s  Other: %3s",
            (IsWheelInFloorContact(&PLR_LocalPlayer->car.Wheel[3]))? L"Yes": L"No",
            (IsWheelInWallContact(&PLR_LocalPlayer->car.Wheel[3]))? L"Yes": L"No",
            (IsWheelInSideContact(&PLR_LocalPlayer->car.Wheel[3]))? L"Yes": L"No",
            (IsWheelInOtherContact(&PLR_LocalPlayer->car.Wheel[3]))? L"Yes": L"No");
        DumpText(50, 110, 8, 12, MENU_COLOR_OPAQUE|MENU_COLOR_YELLOW, buf);
    */

    if (GameSettings.Level == GetLevelNum("frontend")) {
        FrVector3 look;
        swprintf(buf, L"Pos:  %f %f %f", CAM_MainCamera->WPos.v[X], CAM_MainCamera->WPos.v[Y],
                 CAM_MainCamera->WPos.v[Z]);
        DumpText(100 + SafeAreaLeft, 70 + SafeAreaTop, 8, 16, MENU_TEXT_RGB_NORMAL, buf);
        VecPlusScalarVec(&CAM_MainCamera->WPos, 1000, &CAM_MainCamera->WMatrix.mv[L], &look);
        swprintf(buf, L"Look: %f %f %f", look.v[X], look.v[Y], look.v[Z]);
        DumpText(100 + SafeAreaLeft, 90 + SafeAreaTop, 8, 16, MENU_TEXT_RGB_NORMAL, buf);
    }

    // laps

    if (GameSettings.GameType != GAMETYPE_TRIAL && GameSettings.GameType != GAMETYPE_NETWORK_BATTLETAG &&
        GameSettings.GameType != GAMETYPE_TESTDRIVE && GameSettings.GameType != GAMETYPE_PRACTICE && GameSettings.GameType != GAMETYPE_TRAINING) {
        g_pFont->DrawText(16 - wide - sideSlide, 16 - tall, MENU_COLOR_OPAQUE | FrHudRgb(),
                          TEXT_TABLE(TEXT_PANEL_LAPCOUNTER));
        if (PLR_LocalPlayer->car.Laps < GameSettings.NumberOfLaps)
            swprintf(buf, L"%d/%d", PLR_LocalPlayer->car.Laps + 1, GameSettings.NumberOfLaps);
        else
            swprintf(buf, TEXT_TABLE(TEXT_FINISHED));
        g_pFont->DrawText(16 - wide - sideSlide, 36 - tall, MENU_TEXT_RGB_NORMAL, buf);

        // Restore tpage setting which got obliterated by the new font code
        RenderTP = -1;
        SET_TPAGE(TPAGE_FONT);
    }

    // calc position, ahead, behind players

    if (GameSettings.GameType != GAMETYPE_TESTDRIVE && GameSettings.GameType != GAMETYPE_PRACTICE && GameSettings.GameType != GAMETYPE_TRAINING) {
        pos = 1;
        nearestdistahead = FLT_MAX;
        nearestdistbehind = -FLT_MAX;

        if (GameSettings.GameType == GAMETYPE_TRIAL)
            localdist = -PLR_LocalPlayer->driverState.FinishDistPanel -
                        (float)PLR_LocalPlayer->driverState.BackTracking;
        else if (GameSettings.GameType == GAMETYPE_NETWORK_BATTLETAG)
            localdist =
                (float)((fr_online::active() ? fr_online::roomBattleSeconds() * 1000 : BOMBTAG_MAX_TIME) -
                        PLR_LocalPlayer->BombTagTimer) /
                1000.0f;
        else
            localdist = (float)PLR_LocalPlayer->car.Laps - PLR_LocalPlayer->driverState.FinishDistPanel -
                        (float)PLR_LocalPlayer->driverState.BackTracking;

        // $STATISTICS: following vars added to clarify stat games states
        // $SINGLEPAYER: check to make sure all local players are finished (perhaps) then update stats.
        int nOpponentPlayers = 0;
        int nOpponentPlayersStillRacing = 0;
        bool bLocalPlayerFinished = (bool)PLR_LocalPlayer->RaceFinishTime;

        AllPlayersFinished = (long)PLR_LocalPlayer->RaceFinishTime;

        for (player = PLR_PlayerHead; player; player = player->next)
            if (player != PLR_LocalPlayer && player->type != PLAYER_NONE) {
                nOpponentPlayers++;

                if (GameSettings.GameType == GAMETYPE_NETWORK_BATTLETAG)
                    dist = (float)((fr_online::active() ? fr_online::roomBattleSeconds() * 1000
                                                        : BOMBTAG_MAX_TIME) -
                                   player->BombTagTimer) /
                           1000.0f;
                else
                    dist = (float)player->car.Laps - player->driverState.FinishDistPanel -
                           (float)player->driverState.BackTracking;

                if (dist > localdist) {
                    pos++;
                    if (dist < nearestdistahead) {
                        nearestdistahead = dist;
                        playerahead = player;
                    }
                } else {
                    if (dist > nearestdistbehind) {
                        nearestdistbehind = dist;
                        playerbehind = player;
                    }
                }

                if (!player->RaceFinishTime) {
                    nOpponentPlayersStillRacing++;
                    AllPlayersFinished = FALSE;
                }
            }

        if (PLR_LocalPlayer->RaceFinishTime)
            LocalRacePos = PLR_LocalPlayer->RaceFinishPos + 1;
        else
            LocalRacePos = pos;

        // Full field, ordered by finished position then live track progress.
        if (standingsProgress > 0.f) {
            std::vector<FrPlayer*> field;
            for (auto* p = PLR_PlayerHead; p; p = p->next)
                if (p->type != PLAYER_NONE)
                    field.push_back(p);
            auto progress = [](const FrPlayer* p) {
                if (GameSettings.GameType == GAMETYPE_NETWORK_BATTLETAG)
                    return -float(p->BombTagTimer);
                return (GameSettings.GameType == GAMETYPE_TRIAL ? 0.f : float(p->car.Laps)) -
                       p->driverState.FinishDistPanel - float(p->driverState.BackTracking);
            };
            std::stable_sort(field.begin(), field.end(), [&](const FrPlayer* a, const FrPlayer* b) {
                if (!!a->RaceFinishTime != !!b->RaceFinishTime)
                    return !!a->RaceFinishTime;
                if (a->RaceFinishTime && b->RaceFinishTime)
                    return a->RaceFinishPos < b->RaceFinishPos;
                if (progress(a) != progress(b)) return progress(a) > progress(b);
                return a->Slot < b->Slot;
            });
            // A full 30-car field uses two columns to stay below the pickup slot
            // and above the rank/arrow without reducing names to tiny text.
            const size_t columns = field.size() > 12 ? 2 : 1;
            const size_t rows = (field.size() + columns - 1) / columns;
            constexpr float panelScale = .75f;
            const float availableTop = 132.f - tall;
            const float availableBottom = 402.f + tall;
            const float rowHeight = Min(panelScale * Min(20.f, 200.f / Max(1.f, float(rows))),
                                        (availableBottom - availableTop - 16.f * panelScale) /
                                            Max(1.f, float(rows)));
            const float columnWidth = panelScale * (columns == 1 ? 264.f : 204.f);
            constexpr float horizontalPadding = 10.f;
            const float panelWidth = columnWidth * columns + 2 * horizontalPadding;
            const float panelHeight = rowHeight * rows + 16.f * panelScale;
            const float panelX = 8 - wide - sideSlide - (panelWidth + 26.f) * (1 - standingsSlide);
            const float panelY = Max(availableTop, Min(240.f - panelHeight * .5f,
                                                       availableBottom - panelHeight));
            DrawNewSpruBox(panelX, panelY, panelWidth, panelHeight);
            g_pFont->SetScaleFactors(rowHeight / 20.f, rowHeight / 20.f);
            for (size_t index = 0; index < field.size(); ++index) {
                auto* p = field[index];
                const float rowY = panelY + 5 * panelScale + (index % rows) * rowHeight;
                const float rowX = panelX + horizontalPadding + (index / rows) * columnWidth;
                const long nameColor = p == PLR_LocalPlayer ? 0xffffff00 : 0xffffffff;
                swprintf(buf, L"%ld.", long(index + 1));
                g_pFont->DrawText(rowX + 8 * panelScale, rowY, nameColor, buf);
                float gap = (progress(p) - progress(PLR_LocalPlayer)) * PosTotalDist / 200.f;
                // Battle arenas have no lap distance; show physical separation in metres.
                if (GameSettings.GameType == GAMETYPE_NETWORK_BATTLETAG) {
                    FrVector3 delta;
                    SubVector(&p->car.Body->Centre.Pos, &PLR_LocalPlayer->car.Body->Centre.Pos, &delta);
                    gap = (float)sqrt(delta.v[X] * delta.v[X] + delta.v[Y] * delta.v[Y] +
                                      delta.v[Z] * delta.v[Z]) / 200.f;
                    if (index >= size_t(LocalRacePos - 1)) gap = -gap;
                }
                const float metres = (float)fabs(gap);
                const long shade = Min(511L, (long)(metres * 10.24f));
                long gapColor;
                if (gap > 0)
                    gapColor = shade < 256 ? (shade << 16) | 0xff00ff00 : ((511 - shade) << 8) | 0xffff0000;
                else
                    gapColor = shade < 256 ? (shade << 8) | 0xffff0000 : ((511 - shade) << 16) | 0xff00ff00;
                if (p == PLR_LocalPlayer) gapColor = 0xffffff00;
                if (p == PLR_LocalPlayer)
                    swprintf(buf, L"-");
                else
                    swprintf(buf, L"%s%ld%s", gap > 0 ? L"-" : L"+",
                             (long)metres, TEXT_TABLE(TEXT_METERS_ABREV));
                g_pFont->DrawText(rowX + 94 * panelScale, rowY, gapColor, buf, MENU_FONT_RIGHT);
                swprintf(buf, L"%S", p->PlayerName);
                g_pFont->DrawText(rowX + 102 * panelScale, rowY, nameColor, buf, MENU_FONT_TRUNCATED,
                                  columnWidth - 114.f * panelScale);
            }
            g_pFont->SetScaleFactors(1.f, 1.f);
        }

        // show pos, ahead, behind players
        g_pFont->SetScaleFactors(1.5f, 1.5f);
        swprintf(buf, L"%ld%s", LocalRacePos, RacePositionSuffix(LocalRacePos));
        g_pFont->DrawText(16 - wide - sideSlide, 374 + tall + rankDrop, MENU_TEXT_RGB_NORMAL, buf);
        g_pFont->SetScaleFactors(1.0f, 1.0f);

        // Restore tpage setting which got obliterated by the new font code
        RenderTP = -1;
        SET_TPAGE(TPAGE_FONT);

        if (GameSettings.GameType == GAMETYPE_NETWORK_BATTLETAG) {
            if (nearestdistahead != FLT_MAX) {
                dist = (nearestdistahead - localdist);
                FTOL(dist * 12.75f, col);
                if (col > 511)
                    col = 511;
                if (col < 256)
                    col = col << 16 | (MENU_COLOR_OPAQUE | MENU_COLOR_GREEN);
                else
                    col = (511 - col) << 8 | (MENU_COLOR_OPAQUE | MENU_COLOR_RED);

                swprintf(buf, L"-%lds ", (long)dist);
                g_pFont->DrawText(90 - wide - sideSlide, 418 + tall + neighboursDrop, col, buf, MENU_FONT_RIGHT);
                swprintf(buf, L"%0.12S", playerahead->PlayerName);
                g_pFont->DrawText(90 - wide - sideSlide, 418 + tall + neighboursDrop, MENU_TEXT_RGB_NORMAL, buf, MENU_FONT_TRUNCATED,
                                  98.0f);
            }

            if (nearestdistbehind != -FLT_MAX) {
                dist = (localdist - nearestdistbehind);
                FTOL(dist * 12.75f, col);
                if (col > 511)
                    col = 511;
                if (col < 256)
                    col = col << 8 | (MENU_COLOR_OPAQUE | MENU_COLOR_RED);
                else
                    col = (511 - col) << 16 | (MENU_COLOR_OPAQUE | MENU_COLOR_GREEN);

                swprintf(buf, L"+%lds ", (long)dist);
                g_pFont->DrawText(90 - wide - sideSlide, 438 + tall + neighboursDrop, col, buf, MENU_FONT_RIGHT);
                swprintf(buf, L"%0.12S", playerbehind->PlayerName);
                g_pFont->DrawText(90 - wide - sideSlide, 438 + tall + neighboursDrop, MENU_TEXT_RGB_NORMAL, buf, MENU_FONT_TRUNCATED,
                                  98.0f);
            }
        } else {
            if (nearestdistahead != FLT_MAX) {
                dist = (nearestdistahead - localdist) * PosTotalDist / 200.0f;
                FTOL(dist * 10.24f, col);
                if (col > 511)
                    col = 511;
                if (col < 256)
                    col = col << 16 | (MENU_COLOR_OPAQUE | MENU_COLOR_GREEN);
                else
                    col = (511 - col) << 8 | (MENU_COLOR_OPAQUE | MENU_COLOR_RED);

                swprintf(buf, L"-%ld%s ", (long)dist, TEXT_TABLE(TEXT_METERS_ABREV));
                g_pFont->DrawText(90 - wide - sideSlide, 418 + tall + neighboursDrop, col, buf, MENU_FONT_RIGHT);
                swprintf(buf, L"%0.12S", playerahead->PlayerName);
                g_pFont->DrawText(90 - wide - sideSlide, 418 + tall + neighboursDrop, MENU_TEXT_RGB_NORMAL, buf, MENU_FONT_TRUNCATED,
                                  126.0f);
            }

            if (nearestdistbehind != -FLT_MAX) {
                dist = (localdist - nearestdistbehind) * PosTotalDist / 200.0f;
                FTOL(dist * 10.24f, col);
                if (col > 511)
                    col = 511;
                if (col < 256)
                    col = col << 8 | (MENU_COLOR_OPAQUE | MENU_COLOR_RED);
                else
                    col = (511 - col) << 16 | (MENU_COLOR_OPAQUE | MENU_COLOR_GREEN);

                swprintf(buf, L"+%ld%s ", (long)dist, TEXT_TABLE(TEXT_METERS_ABREV));
                g_pFont->DrawText(90 - wide - sideSlide, 438 + tall + neighboursDrop, col, buf, MENU_FONT_RIGHT);
                swprintf(buf, L"%0.12S", playerbehind->PlayerName);
                g_pFont->DrawText(90 - wide - sideSlide, 438 + tall + neighboursDrop, MENU_TEXT_RGB_NORMAL, buf, MENU_FONT_TRUNCATED,
                                  126.0f);
            }
        }
    }

    // Restore tpage setting which got obliterated by the new font code
    RenderTP = -1;
    SET_TPAGE(TPAGE_FONT);

    // final position
    if (PLR_LocalPlayer->RaceFinishTime && !FrSplitStuntActive()) {
        LocalRacePosScale -= TimeStep * 500.0f;
        if (LocalRacePosScale < 32.0f)
            LocalRacePosScale = 32.0f;

        if (LocalRacePosScale < 300.0f - 256.0f)
            col = MENU_TEXT_RGB_NORMAL;
        else
            col = (long)((300.0f - LocalRacePosScale)) << 24 | MENU_COLOR_WHITE;

        xsize = LocalRacePosScale;
        ysize = xsize * 2.0f;
        x = 320.0f - xsize * 0.5f;
        y = 36.0f - tall - topSlide;

        if (LocalRacePos >= 10) {
            x -= xsize * 0.5f;
            DrawFinishDigit((LocalRacePos / 10) % 10, x, y, xsize, ysize, col);
            x += xsize;
        }

        DrawFinishDigit(LocalRacePos % 10, x, y, xsize, ysize, col);
        x += xsize;
        y += ysize * 0.08f;
        ysize *= 0.5f;

        if (LocalRacePos <= 2)
            tu = 64.0f / 256.0f;
        else
            tu = 96.0f / 256.0f;

        if (LocalRacePos <= 4 && LocalRacePos & 1)
            tv = 192.0f / 256.0f;
        else
            tv = 224.0f / 256.0f;

        g_pFont->SetScaleFactors(1.5f, 1.5f);
        g_pFont->SetSlantFactor(10.0f);
        g_pFont->DrawText(x - 2, y - 6, 0xffe4d590, RacePositionSuffix(LocalRacePos));
        g_pFont->SetScaleFactors(1.0f, 1.0f);
        g_pFont->SetSlantFactor(0.0f);

        // Remove the rearview and other player camera

        if (CAM_RearCamera != NULL) {
            RemoveCamera(CAM_RearCamera);
            CAM_RearCamera = NULL;
        }
        if (CAM_OtherCamera != NULL && GameSettings.GameType != GAMETYPE_NETWORK_BATTLETAG) {
            RemoveCamera(CAM_OtherCamera);
            CAM_OtherCamera = NULL;
        }
    } else {
        LocalRacePosScale = 300.0f;
    }

    // last lap

    if (GameSettings.GameType != GAMETYPE_NETWORK_BATTLETAG && GameSettings.GameType != GAMETYPE_TESTDRIVE && GameSettings.GameType != GAMETYPE_PRACTICE &&
        GameSettings.GameType != GAMETYPE_TRAINING) {
        g_pFont->DrawText(624 + wide + sideSlide, 16 + fSafeAreaTop, MENU_COLOR_OPAQUE | FrHudRgb(),
                          TEXT_TABLE(TEXT_PANEL_LASTLAP), MENU_FONT_RIGHT);
        swprintf(buf, L"%02d:%02d:%03d", MINUTES(PLR_LocalPlayer->car.LastLapTime),
                 SECONDS(PLR_LocalPlayer->car.LastLapTime), THOUSANDTHS(PLR_LocalPlayer->car.LastLapTime));
        g_pFont->DrawText(624 + wide + sideSlide, 36 + fSafeAreaTop, MENU_TEXT_RGB_NORMAL, buf, MENU_FONT_RIGHT);
    }

    // best lap

    if (GameSettings.GameType != GAMETYPE_NETWORK_BATTLETAG && GameSettings.GameType != GAMETYPE_TESTDRIVE && GameSettings.GameType != GAMETYPE_PRACTICE &&
        GameSettings.GameType != GAMETYPE_TRAINING) {
        g_pFont->DrawText(624 + wide + sideSlide, 56 + fSafeAreaTop, MENU_COLOR_OPAQUE | FrHudRgb(),
                          TEXT_TABLE(TEXT_PANEL_BESTLAP), MENU_FONT_RIGHT);
        swprintf(buf, L"%02d:%02d:%03d", MINUTES(PLR_LocalPlayer->car.BestLapTime),
                 SECONDS(PLR_LocalPlayer->car.BestLapTime), THOUSANDTHS(PLR_LocalPlayer->car.BestLapTime));
        g_pFont->DrawText(624 + wide + sideSlide, 76 + fSafeAreaTop, MENU_TEXT_RGB_NORMAL, buf, MENU_FONT_RIGHT);
    }

    // finish times

    if (!FrSplitChampionshipTableVisible() && PLR_LocalPlayer->RaceFinishTime && (ChampionshipEndMode == CHAMPIONSHIP_END_FINISHED ||
                                            ChampionshipEndMode == CHAMPIONSHIP_END_WAITING_FOR_FINISH ||
                                            ChampionshipEndMode == CHAMPIONSHIP_END_QUALIFIED ||
                                            ChampionshipEndMode == CHAMPIONSHIP_END_FAILED)) {
        if (!FrSplitInput.racing) FrDrawRaceResultsTable(RaceTableOffset - topSlide);

        if (g_pMenuHeader->activeMenu || ChampionshipEndMode == CHAMPIONSHIP_END_QUALIFIED ||
            ChampionshipEndMode == CHAMPIONSHIP_END_FAILED) {
            RaceTableOffset -= TimeStep * MENU_MOVE_VEL;
            if (RaceTableOffset < -480.0f)
                RaceTableOffset = -480.0f;
        } else {
            RaceTableOffset += TimeStep * MENU_MOVE_VEL;
            if (RaceTableOffset > 0.0f)
                RaceTableOffset = 0.0f;
        }
    } else {
        RaceTableOffset = -480.0f;
    }

    // Restore tpage setting which got obliterated by the new font code
    RenderTP = -1;
    SET_TPAGE(TPAGE_FONT);

    // Standings are independent of the sliding race HUD.
    if (GameSettings.GameType == GAMETYPE_CHAMPIONSHIP &&
        (ChampionshipEndMode == CHAMPIONSHIP_END_FAILED || ChampionshipEndMode == CHAMPIONSHIP_END_MENU) &&
        PLR_LocalPlayer->RaceFinishPos >= CUP_QUALIFY_POS && Players[0].RaceFinishPos != CRAZY_FINISH_POS)
        DrawChampionshipFailed();
    else
        ChampionshipTableOffset = -640.0f;
    // waiting for network players?
    if (IsMultiPlayer() && !AllPlayersReady) {
        FLOAT sy = 84.0f - tall;
        for (player = PLR_PlayerHead; player; player = player->next) {
            if (player->type != PLAYER_NONE && !player->Ready) {
                swprintf(buf, L"%S", player->PlayerName);
                g_pFont->DrawText(320, sy, MENU_TEXT_RGB_NORMAL, buf, MENU_FONT_CENTER_X);
                sy += 20.0f;
            }
        }

        if (sy == 84.0f - tall && !IsServer())
            g_pFont->DrawText(320, 52 - tall, MENU_COLOR_OPAQUE | FrHudRgb(),
                              TEXT_TABLE(TEXT_WAITINGFORHOST), MENU_FONT_CENTER_X);
        else
            g_pFont->DrawText(320, 52 - tall, MENU_COLOR_OPAQUE | FrHudRgb(),
                              TEXT_TABLE(TEXT_WAITINGFOR), MENU_FONT_CENTER_X);

        if (IsServer()) {
            swprintf(buf, L"%ld", (long)AllReadyTimeout);
            g_pFont->DrawText(320 + g_pFont->GetTextWidth(TEXT_TABLE(TEXT_WAITINGFOR)) / 2 + 8, 52 - tall,
                              MENU_COLOR_OPAQUE | MENU_COLOR_RED, buf);
        }
    }

    // host quit?
    if (HostQuit && IsMultiPlayer()) {
        if (!(TIME2MS(TimerCurrent) & 256)) {
            g_pFont->DrawText(320, 160 + fSafeAreaTop, MENU_COLOR_OPAQUE | MENU_COLOR_GREEN,
                              TEXT_TABLE(TEXT_MULTIGAMETERMINATED), MENU_FONT_CENTER_X);
        }
    }

    // show fps?
    if (RegistrySettings.ShowFPS) {
        g_pFont->SetScaleFactors(0.7f, 0.7f);
        g_pFont->DrawText(144 + fSafeAreaLeft, 392 + fSafeAreaBottom, MENU_COLOR_OPAQUE | FrHudRgb(),
                          L"fps");
        //
        //        swprintf(buf, L"%d", FrameRate);
        swprintf(buf, L"%d", (int)FrameRate_GetFPS());
        //$END_MODIFICATIONS
        g_pFont->DrawText(144 + fSafeAreaLeft, 404 + fSafeAreaBottom, MENU_TEXT_RGB_NORMAL, buf);
        g_pFont->SetScaleFactors(1.0f, 1.0f);
    }

    // Restore tpage setting which got obliterated by the new font code
    RenderTP = -1;
    SET_TPAGE(TPAGE_FONT);

    // multiplayer info?

#if MULTIPLAYER_DEBUG
    static long ShowMultiDebug = false;
    if (Keys[DIK_NUMPADENTER] && !LastKeys[DIK_NUMPADENTER])
        ShowMultiDebug = !ShowMultiDebug;

    if (IsMultiPlayer() && ShowMultiDebug) {
        swprintf(buf, L"Send %ld", GetSendQueue(0));
        DumpText(0, 128, 8, 16, MENU_COLOR_OPAQUE | FrHudRgb(), buf);

        swprintf(buf, L"PPS %ld", (long)PacketsPerSecond);
        DumpText(0, 144, 8, 16, MENU_COLOR_OPAQUE | FrHudRgb(), buf);

        //
        //        swprintf(buf, L"Data Sent %ld - Per Sec %ld", TotalDataSent, TotalDataSent / (TotalRaceTime
        //        / 1000));
        swprintf(buf, L"Data Sent %s - Per Sec %s", L"???", L"???");
        //$END_MODIFICATIONS
        DumpText(0, 160, 8, 16, MENU_COLOR_OPAQUE | FrHudRgb(), buf);

        i = 192;
        for (player = PLR_PlayerHead; player; player = player->next)
            if (player->type == PLAYER_REMOTE) {
                unsigned long remtime = (unsigned long)player->car.RemoteData[player->car.NewDat].Time;

                //
                //            swprintf(buf, L"%S = %02d:%02d:%03d, ping %ld, packets %ld", player->PlayerName,
                //            MINUTES(remtime), SECONDS(remtime), THOUSANDTHS(remtime), player->LastPing,
                //            player->CarPacketCount);
                swprintf(buf, L"%S = %02d:%02d:%03d, ping %s, packets %ld", player->PlayerName,
                         MINUTES(remtime), SECONDS(remtime), THOUSANDTHS(remtime), L"???",
                         player->CarPacketCount);
                //$END_MODIFICATIONS
                DumpText(0, i, 8, 16, 0xc0ffff00, buf);
                i += 16;
            }
    }
#endif

    // bump test
    return;
    static FrVector3 light = {0, 0, -128};
    static FrVector3 tl = {-64, -64, 0};
    static FrVector3 tr = {64, -64, 0};
    static FrVector3 br = {64, 64, 0};
    static FrVector3 bl = {-64, 64, 0};
    static float tu0, tv0, tu1, tv1, tu2, tv2, tu3, tv3;

    if (Keys[DIK_LEFT])
        light.v[X] -= TimeStep * 100.0f;
    if (Keys[DIK_RIGHT])
        light.v[X] += TimeStep * 100.0f;
    if (Keys[DIK_UP])
        light.v[Y] -= TimeStep * 100.0f;
    if (Keys[DIK_DOWN])
        light.v[Y] += TimeStep * 100.0f;

    SubVector(&tl, &light, &vec);
    NormalizeVector(&vec);
    tu0 = 0.0f / 256.0f + vec.v[X] / 64.0f;
    tv0 = 0.0f / 256.0f + vec.v[Y] / 64.0f;

    SubVector(&tr, &light, &vec);
    NormalizeVector(&vec);
    tu1 = 256.0f / 256.0f + vec.v[X] / 64.0f;
    tv1 = 0.0f / 256.0f + vec.v[Y] / 64.0f;

    SubVector(&br, &light, &vec);
    NormalizeVector(&vec);
    tu2 = 256.0f / 256.0f + vec.v[X] / 64.0f;
    tv2 = 256.0f / 256.0f + vec.v[Y] / 64.0f;

    SubVector(&bl, &light, &vec);
    NormalizeVector(&vec);
    tu3 = 0.0f / 256.0f + vec.v[X] / 64.0f;
    tv3 = 256.0f / 256.0f + vec.v[Y] / 64.0f;

    DrawVertsTEX2[0].sx = 192;
    DrawVertsTEX2[0].sy = 112;
    DrawVertsTEX2[0].sz = 0.01f;
    DrawVertsTEX2[0].rhw = 1;
    DrawVertsTEX2[0].color = 0x808080;
    DrawVertsTEX2[0].tu = 0.0f / 256.0f;
    DrawVertsTEX2[0].tv = 0.0f / 256.0f;

    DrawVertsTEX2[1].sx = 192 + 256;
    DrawVertsTEX2[1].sy = 112;
    DrawVertsTEX2[1].sz = 0.01f;
    DrawVertsTEX2[1].rhw = 1;
    DrawVertsTEX2[1].color = 0x808080;
    DrawVertsTEX2[1].tu = 256.0f / 256.0f;
    DrawVertsTEX2[1].tv = 0.0f / 256.0f;

    DrawVertsTEX2[2].sx = 192 + 256;
    DrawVertsTEX2[2].sy = 112 + 256;
    DrawVertsTEX2[2].sz = 0.01f;
    DrawVertsTEX2[2].rhw = 1;
    DrawVertsTEX2[2].color = 0x808080;
    DrawVertsTEX2[2].tu = 256.0f / 256.0f;
    DrawVertsTEX2[2].tv = 256.0f / 256.0f;

    DrawVertsTEX2[3].sx = 192;
    DrawVertsTEX2[3].sy = 112 + 256;
    DrawVertsTEX2[3].sz = 0.01f;
    DrawVertsTEX2[3].rhw = 1;
    DrawVertsTEX2[3].color = 0x808080;
    DrawVertsTEX2[3].tu = 0.0f / 256.0f;
    DrawVertsTEX2[3].tv = 256.0f / 256.0f;

    DrawVertsTEX2[0].tu2 = tu0;
    DrawVertsTEX2[0].tv2 = tv0;

    DrawVertsTEX2[1].tu2 = tu1;
    DrawVertsTEX2[1].tv2 = tv1;

    DrawVertsTEX2[2].tu2 = tu2;
    DrawVertsTEX2[2].tv2 = tv2;

    DrawVertsTEX2[3].tu2 = tu3;
    DrawVertsTEX2[3].tv2 = tv3;

    BLEND_OFF();
    SET_TPAGE(TPAGE_FX1);
    SET_TPAGE2(TPAGE_FX2);
    fr::drawScreen(fr::Primitive::Fan, DrawVertsTEX2, 4);
    BLEND_ON();
    BLEND_SRC(fr::One);
    BLEND_DEST(fr::One);

    DrawPanelSprite(light.v[X] - 16 + 320, light.v[Y] - 16 + 240, 16, 16, 0, 0, 1, 1, 0xffffff);
}

/////////////////////////////////
// draw a control panel sprite //
/////////////////////////////////

// are values passed-in for x/y/width/height always whole numbers (seemed to be).  If so, maybe modify
// argument types here...
void DrawPanelSprite(float x, float y, float width, float height, float tu, float tv, float twidth,
                     float theight, long rgba) {
    long i;
    float xstart, ystart, xsize, ysize;

    // scale

    xstart = x * RenderSettings.GeomScaleX + ScreenLeftClip;
    ystart = y * RenderSettings.GeomScaleY + ScreenTopClip;

    xsize = width * RenderSettings.GeomScaleX;
    ysize = height * RenderSettings.GeomScaleY;

    // init vert misc

    for (i = 0; i < 4; i++) {
        DrawVertsTEX1[i].color = rgba;
        DrawVertsTEX1[i].sz = 0; // explicitly set z (even though z-buffer off) to avoid near/far clipping
        DrawVertsTEX1[i].rhw = 1;
    }

    // set screen coors

    //
    //    DrawVertsTEX1[0].sx = DrawVertsTEX1[3].sx = xstart;
    //    DrawVertsTEX1[1].sx = DrawVertsTEX1[2].sx = xstart + xsize;
    //    DrawVertsTEX1[0].sy = DrawVertsTEX1[1].sy = ystart;
    //    DrawVertsTEX1[2].sy = DrawVertsTEX1[3].sy = ystart + ysize;
    DrawVertsTEX1[0].sx = DrawVertsTEX1[3].sx = xstart - 0.5f;
    DrawVertsTEX1[1].sx = DrawVertsTEX1[2].sx = xstart - 0.5f + xsize;
    DrawVertsTEX1[0].sy = DrawVertsTEX1[1].sy = ystart - 0.5f;
    DrawVertsTEX1[2].sy = DrawVertsTEX1[3].sy = ystart - 0.5f + ysize;
    //$TODO(cprince): need to look at rest of codebase, and see whether this screenspace coord shift is
    // necessary anywhere else!! (Also, should verify that tex coords don't already account for shift, here
    // and elsewhere.) $END_MODIFICATIONS

    // set uv's

    DrawVertsTEX1[0].tu = DrawVertsTEX1[3].tu = tu;
    DrawVertsTEX1[1].tu = DrawVertsTEX1[2].tu = tu + twidth;
    DrawVertsTEX1[0].tv = DrawVertsTEX1[1].tv = tv;
    DrawVertsTEX1[2].tv = DrawVertsTEX1[3].tv = tv + theight;

    // draw

    fr::drawScreen(fr::Primitive::Fan, DrawVertsTEX1, 4);
}

/////////////////////////
// load and setup drum //
/////////////////////////

void LoadDrum(void) {
    long i;
    FILE* fp;
    long size;

    // load model

    if (!LoadModel("D:\\models\\drum.m", &DrumModel, TPAGE_FONT, 1, LOADMODEL_FORCE_TPAGE,
                   100)) // added "D:\\" at start
        return;

    // set up polys

    for (i = 0; i < DrumModel.PolyNum; i++) {
        DrumModel.PolyPtr[i].Tpage = TPAGE_FONT;
    }

    // load credit list

    fp = fopen("D:\\models\\mt.bin", "rb"); // added "D:\\" at start
    if (!fp) {
        DrumCredits = 0;
        return;
    }

    // alloc credit space

    fseek(fp, -4, SEEK_END);
    size = ftell(fp);
    fread(&DrumCreditNum, sizeof(long), 1, fp);
    DrumCredits = (char*)malloc(size);

    // read credits

    fseek(fp, 0, SEEK_SET);
    fread(DrumCredits, size, 1, fp);
    fclose(fp);

    // set vars

    DrumRot = 0.0f;
    DrumRotNext = 0.0f;
    DrumRotPos = DRUM_YRES / 4;
    DrumCurrentCredit = (CREDIT*)DrumCredits;
    DrumCurrentCreditNum = 0;
}

/////////////////////
// free drum model //
/////////////////////

void FreeDrum(void) {
    FreeModel(&DrumModel, 1);
    free(DrumCredits);
}

/////////////////
// update drum //
/////////////////

void UpdateDrum(void) {
    long i, off;
    MODEL_POLY* mp;
    long lu, lv;
    float tu, tv;
    POLY_RGB* mrgb;
    char ch;

    // um?

    if (!AllowCredits)
        return;

    // timers

    DrumRot += TimeStep * 0.02f;
    DrumRotNext += TimeStep * 0.02f;

    // next line

    if (DrumRotNext >= DRUM_ONE_ROT) {
        DrumRotNext -= DRUM_ONE_ROT;
        DrumRotPos = (DrumRotPos + 1) % DRUM_YRES;

        mp = &DrumModel.PolyPtr[DrumRotPos];
        mrgb = &DrumModel.PolyRGB[DrumRotPos];
        off = (DRUM_XRES - DrumCurrentCredit->len) / 2;

        for (i = 0; i < DRUM_XRES; i++, mp += DRUM_YRES, mrgb += DRUM_YRES) {
            if (i < off || i > off + DrumCurrentCredit->len)
                ch = 100;
            else
                ch = (DrumCurrentCredit->text[i - off] ^ 255) - 33;

            lu = ch % FONT_PER_ROW;
            lv = ch / FONT_PER_ROW;

            tu = (float)lu * FONT_WIDTH + 1.0f;
            tv = (float)lv * FONT_HEIGHT + 1.0f;

            mp->tu1 = tu / 256.0f;
            mp->tv1 = tv / 256.0f;

            mp->tu2 = (tu + FONT_UWIDTH - 1.0f) / 256.0f;
            mp->tv2 = tv / 256.0f;

            mp->tu3 = (tu + FONT_UWIDTH - 1.0f) / 256.0f;
            mp->tv3 = (tv + FONT_VHEIGHT) / 256.0f;

            mp->tu0 = tu / 256.0f;
            mp->tv0 = (tv + FONT_VHEIGHT) / 256.0f;

            *(long*)&mrgb->rgb[1] = DrumCurrentCredit->rgb1;
            *(long*)&mrgb->rgb[2] = DrumCurrentCredit->rgb1;
            *(long*)&mrgb->rgb[3] = DrumCurrentCredit->rgb2;
            *(long*)&mrgb->rgb[0] = DrumCurrentCredit->rgb2;
        }

        DrumCurrentCredit = (CREDIT*)((char*)DrumCurrentCredit + sizeof(CREDIT) + DrumCurrentCredit->len - 4);
        DrumCurrentCreditNum++;
        if (DrumCurrentCreditNum == DrumCreditNum) {
            DrumCurrentCreditNum = 0;
            DrumCurrentCredit = (CREDIT*)DrumCredits;
        }
    }
}

///////////////
// draw drum //
///////////////

void DrawDrum(void) {
    FrMatrix3 wmat;

    // um?

    if (!AllowCredits)
        return;

    // draw

    SetViewport(Camera[CameraCount].X, Camera[CameraCount].Y, Camera[CameraCount].Xsize,
                Camera[CameraCount].Ysize, 640.0f);
    SetCameraView(&Identity, &ZeroVector, 0.0f);

    RotMatrixX(&wmat, DrumRot);

    ZBUFFER_OFF();
    BLEND_ALPHA();
    BLEND_SRC(fr::SourceAlpha);
    BLEND_DEST(fr::InverseSourceAlpha);
    DrawModel(&DrumModel, &wmat, &DrumPos, 0);
    BLEND_OFF();
    ZBUFFER_ON();

    SetViewport(Camera[CameraCount].X, Camera[CameraCount].Y, Camera[CameraCount].Xsize,
                Camera[CameraCount].Ysize, BaseGeomPers + Camera[CameraCount].Lens);
    SetCameraView(&Camera[CameraCount].WMatrix, &Camera[CameraCount].WPos, Camera[CameraCount].Shake);
}

///////////////////////////
// load countdown models //
///////////////////////////

void LoadCountdownModels(void) {
    long i;

    i = LoadModel("D:\\models\\go3.m", &CountdownModels[0], -1, 1, LOADMODEL_FORCE_TPAGE,
                  100); // added "D:\\" at start
    i += LoadModel("D:\\models\\go2.m", &CountdownModels[1], -1, 1, LOADMODEL_FORCE_TPAGE,
                   100); // added "D:\\" at start
    i += LoadModel("D:\\models\\go1.m", &CountdownModels[2], -1, 1, LOADMODEL_FORCE_TPAGE,
                   100); // added "D:\\" at start
    i += LoadModel("D:\\models\\gogo.m", &CountdownModels[3], -1, 1, LOADMODEL_FORCE_TPAGE,
                   100); // added "D:\\" at start

    if (i < 4) {
        QuitGame();
    }
}

///////////////////////////
// free countdown models //
///////////////////////////

void FreeCountdownModels(void) {
    FreeModel(&CountdownModels[0], 1);
    FreeModel(&CountdownModels[1], 1);
    FreeModel(&CountdownModels[2], 1);
    FreeModel(&CountdownModels[3], 1);
}

////////////////////
// draw countdown //
////////////////////

void DrawCountdown(void) {
    long count, spin;
    REAL f;
    FrMatrix3 wmat;
    FrVector3 wpos;

    // skip if not ready

    if ((!CountdownTime && TotalRaceTime > 1000) || !AllPlayersReady || CountdownTime >= 3000)
        return;

    // get counter

    if (CountdownTime)
        count = CountdownTime + 1000;
    else
        count = 1000 - TotalRaceTime;

    // set mat + pos

    if (count > 3500 || count < 500)
        spin = 500;
    else
        spin = count % 1000;

    if (spin < 100)
        f = (float)(spin - 100) / 400.0f;
    else if (spin > 900)
        f = (float)(spin - 900) / 400.0f;
    else
        f = 0.0f;

    RotMatrixY(&wmat, f);

    CopyVec(&CountdownOffset, &wpos);
    wpos.v[Y] -= HudSlide() * (wpos.v[Z] * 2.f + 1000.f);
    if (count > 3800)
        wpos.v[Z] += (3800 - count);
    else if (count < 200)
        wpos.v[Z] -= (200 - count);

    // draw

    SetViewport(Camera[CameraCount].X, Camera[CameraCount].Y, Camera[CameraCount].Xsize,
                Camera[CameraCount].Ysize, 640.0f);
    SetCameraView(&Identity, &ZeroVector, 0.0f);

    SetEnvStatic(&wpos, &wmat, 0x404040, 0.0f, 0.0f, 1.0f);
    {
        FrUnmirrorModelScope unmirror(&Identity, &wpos);
        DrawModel(&CountdownModels[3 - (count / 1000)], &wmat, &wpos, MODEL_ENV);
    }

    SetViewport(Camera[CameraCount].X, Camera[CameraCount].Y, Camera[CameraCount].Xsize,
                Camera[CameraCount].Ysize, BaseGeomPers + Camera[CameraCount].Lens);
    SetCameraView(&Camera[CameraCount].WMatrix, &Camera[CameraCount].WPos, Camera[CameraCount].Shake);
}

///////////////
// draw drum //
///////////////

void DrawPracticeStars(void) {
    FrMatrix3 wmat;
    FrVector3 wpos;
    long i;
    MODEL* model = &LevelModel[StarModelNum].Model;

    // any?

    if (!IsSecretFoundPractiseStars(GameSettings.Level))
        return;

    PracticeStarFlash -= (long)(TimeStep * 1000.0f);
    if (PracticeStarFlash < 0)
        PracticeStarFlash = 0;
    if (PracticeStarFlash & 64)
        return;

    // draw

    for (i = 0; i < model->PolyNum; i++) {
        model->PolyPtr[i].Type |= POLY_SEMITRANS;
        model->PolyRGB[i].rgb[0].a = 128;
        model->PolyRGB[i].rgb[1].a = 128;
        model->PolyRGB[i].rgb[2].a = 128;
        model->PolyRGB[i].rgb[3].a = 128;
    }

    SetViewport(Camera[CameraCount].X, Camera[CameraCount].Y, Camera[CameraCount].Xsize,
                Camera[CameraCount].Ysize, 640.0f);
    SetCameraView(&Identity, &ZeroVector, 0.0f);

    RotMatrixY(&wmat, (float)TIME2MS(TimerCurrent) / 2000.0f);

    ResetSemiList();

    SetVector(&wpos, 0.0f, -30.0f, 200.0f);
    SetEnvStatic(&wpos, &wmat, 0xffff00, 0.0f, 0.0f, 1.0f);
#ifdef FREEVOLT_OFFLINE
    // Submit this camera-space model immediately, without world fog/depth.
    void FrDrawOverlayModel(MODEL*, FrMatrix3*, FrVector3*, short);
    FrDrawOverlayModel(model, &wmat, &wpos, MODEL_ENV | MODEL_GLARE);
#else
    DrawModel(model, &wmat, &wpos, MODEL_ENV | MODEL_GLARE);

    ZBUFFER_OFF();
    DrawSemiList();
    FlushEnvBuckets();
    ZBUFFER_ON();
#endif

    SetViewport(Camera[CameraCount].X, Camera[CameraCount].Y, Camera[CameraCount].Xsize,
                Camera[CameraCount].Ysize, BaseGeomPers + Camera[CameraCount].Lens);
    SetCameraView(&Camera[CameraCount].WMatrix, &Camera[CameraCount].WPos, Camera[CameraCount].Shake);
}

//////////////////////////
// display player names //
//////////////////////////

//////////////////
// init console //
//////////////////

void InitConsole(void) {
    ConsoleTimer = 0.0f;
}

/////////////////////////
// set console message //
/////////////////////////

void SetConsoleMessage(WCHAR* message1, WCHAR* message2, long rgb1, long rgb2, long pri, REAL time) {
    if (!ConsoleTimer || pri >= ConsolePri) {
        ConsoleRGB1 = rgb1;
        ConsoleRGB2 = rgb2;
        ConsolePri = pri;
        ConsoleTimer = time; // 2.0f;
        ConsoleStartTime = time;
        if (message1 != NULL)
            wcsncpy(ConsoleMessage1, message1, CONSOLE_MESSAGE_MAX);
        else
            ConsoleMessage1[0] = L'\0';
        if (message2 != NULL)
            wcsncpy(ConsoleMessage2, message2, CONSOLE_MESSAGE_MAX);
        else
            ConsoleMessage2[0] = L'\0';
        ConsoleMessage1[CONSOLE_MESSAGE_MAX - 1] = 0;
        ConsoleMessage2[CONSOLE_MESSAGE_MAX - 1] = 0;
    }
}

/////////////////////////////
// draw championship table //
/////////////////////////////

void DrawChampionshipTable(void) {
    // Original CupTable ordering and award animation, presented with engine UI.
    if (ChampionshipEndMode != CHAMPIONSHIP_END_QUALIFIED)
        return;
    WCHAR buf[128];
    const float delta = Max(0.f, RealTimeStep) / .35f;
    championshipSlide = Max(0.f, Min(1.f, championshipSlide + (championshipLeaving ? -delta : delta)));
    extern float FrWideOffset();
    const float eased = championshipSlide * championshipSlide * (3.f - 2.f * championshipSlide);
    const bool split = FrSplitChampionshipTableVisible() != 0;
    const float offset = split ? 0 : -(640.f + FrWideOffset()) * (1.f - eased);
    const float vertical = split ? (480.f - (44.f + 20.f * StartData.PlayerNum)) * .5f - 146.f +
        (480.f + FrTallOffset()) * (1.f - eased) : 0;
    // Share the persistent title with the following championship menu.
    // Only the tables leave here; the sign stays up across that transition.
    FrRequestMenuTitle(split ? L"Championship results" : TEXT_TABLE(TEXT_CHAMPIONSHIP));
    if (!split) DrawNewSpruBox(48 + offset, 86 + vertical, 544, 52);
    DrawNewSpruBox(48 + offset, 146 + vertical, 544, 44 + 20 * StartData.PlayerNum);
    BeginTextState();
    const float oldX = g_pFont->m_fXScaleFactor, oldY = g_pFont->m_fYScaleFactor;
    g_pFont->SetScaleFactors(1.0f, 1.0f);
    if (!split) {
    const bool finalRace = CupTable.RaceNum == CupData[CupTable.CupType].NRaces - 1;
    g_pFont->DrawText(320 + offset, 90 + vertical, MENU_TEXT_RGB_NORMAL,
                      TEXT_TABLE(finalRace ? TEXT_CHAMP_FINISHED1 : TEXT_CHAMP_QUALIFIED1),
                      MENU_FONT_CENTER_X | MENU_FONT_TRUNCATED, 512);
    g_pFont->DrawText(320 + offset, 111 + vertical, MENU_TEXT_RGB_NORMAL,
                      TEXT_TABLE(finalRace ? TEXT_CHAMP_FINISHED2 : TEXT_CHAMP_QUALIFIED2),
                      MENU_FONT_CENTER_X | MENU_FONT_TRUNCATED, 512);
    }
    g_pFont->DrawText(72 + offset, 151 + vertical, MENU_COLOR_OPAQUE | FrHudRgb(), TEXT_TABLE(TEXT_PLAYER));
    const int rounds = CupTable.RaceNum + 1;
    const float columnWidth = 210.0f / rounds;
    for (int j = 0; j < rounds; ++j) {
        swprintf(buf, L"%d", j + 1);
        g_pFont->DrawText(252 + offset + (j + .5f) * columnWidth, 151 + vertical, MENU_COLOR_OPAQUE | FrHudRgb(),
                          buf, MENU_FONT_CENTER_X);
    }
    g_pFont->DrawText(528 + offset, 151 + vertical, MENU_COLOR_OPAQUE | FrHudRgb(),
                      TEXT_TABLE(TEXT_CHAMP_ROWTITLE_POINTS), MENU_FONT_CENTER_X | MENU_FONT_TRUNCATED, 100);
    for (int i = 0; i < StartData.PlayerNum; ++i) {
        const auto& entry = CupTable.PlayerOrder[i];
        const float y = 179 + vertical + i * 20.0f;
        swprintf(buf, L"%S", Players[entry.PlayerSlot].PlayerName);
        const auto* resultPlayer = &Players[entry.PlayerSlot];
        const unsigned nameColor = FrSplitInput.active
            ? MENU_COLOR_OPAQUE | FrSplitHudRgb(resultPlayer->type == PLAYER_LOCAL ? FrSplitPlayerIndex(resultPlayer) : -1)
            : MENU_TEXT_RGB_NORMAL;
        g_pFont->DrawText(72 + offset, y, nameColor, buf, MENU_FONT_TRUNCATED, 170);
        for (int j = 0; j < rounds; ++j) {
            swprintf(buf, L"%ld", entry.FinishPos[j] + 1);
            g_pFont->DrawText(252 + offset + (j + .5f) * columnWidth, y, MENU_COLOR_OPAQUE | MENU_COLOR_GREEN,
                              rounds > 5 ? buf : TEXT_TABLE(TEXT_1ST + entry.FinishPos[j]),
                              MENU_FONT_CENTER_X | MENU_FONT_TRUNCATED, columnWidth - 4);
        }
        swprintf(buf, L"%02ld", entry.Points);
        g_pFont->DrawText(525 + offset, y, MENU_COLOR_OPAQUE | MENU_COLOR_YELLOW, buf, MENU_FONT_RIGHT);
        if (entry.NewPoints) {
            swprintf(buf, L"+%ld", entry.NewPoints);
            g_pFont->DrawText(533 + offset, y, MENU_COLOR_OPAQUE | MENU_COLOR_RED, buf);
        }
    }
    g_pFont->SetScaleFactors(oldX, oldY);

}
/////////////////////////////
// draw championship table //
/////////////////////////////

static void DrawChampionshipFailed(void) {
    float offmax;

    // draw 'failed' message

    DumpText((640 - wcslen(TEXT_TABLE(TEXT_CHAMP_FAILURE)) * 8) / 2 - (int)ChampionshipTableOffset + 8, 100,
             8, 16, MENU_TEXT_RGB_NORMAL, TEXT_TABLE(TEXT_CHAMP_FAILURE));

    // set offset

    if (ChampionshipEndMode == CHAMPIONSHIP_END_FAILED)
        offmax = 0.0f;
    else
        offmax = 640.0f;

    ChampionshipTableOffset += TimeStep * MENU_MOVE_VEL;
    if (ChampionshipTableOffset > offmax)
        ChampionshipTableOffset = offmax;
}
