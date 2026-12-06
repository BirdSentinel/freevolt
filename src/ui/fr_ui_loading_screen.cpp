#include "render/fr_render_canvas.h"
#include "system/fr_system_asset_scope.h"
// Offline single-race drawing blocks from engine main.cpp::EnableLoadThread.
// Window presentation is handled by the desktop Vulkan host.
#include "platform/fr_platform_engine_compat.h"
#include "render/fr_render_frame.h"
#include "system/fr_system_engine_headers.h"
#include "system/fr_system_graphics_device.h"
#include "ui/fr_ui_text.h"
#include "ui/fr_ui_menu.h"
#include "ui/fr_ui_menu_draw.h"
#include "ui/fr_ui_menu_text.h"
#include "ui/fr_ui_title_screen.h"
extern long GameModeTextIndex[];
VERTEX_TEX1 DrawVertsTEX1[256]{};
VERTEX_TEX2 DrawVertsTEX2[8]{};
void FrLoadRaceLoadingTextures() {
    FrSetAssetScope(GetLevelInfo(GameSettings.Level)->szDir, GameSettings.Reversed);
    FrRefreshAssetTextures();
    LoadTextureClever("gfx/spru.bmp", TPAGE_SPRU, 256, 256, 0, 1, FALSE);
    for (int i = 0; i < 4; ++i) {
        char path[128];
        sprintf(path, "gfx/loadlevel%d.bmp", i + 1);
        LoadTextureClever(path, TPAGE_MISC1 + i, 256, 256, 0, 1, FALSE);
    }
}
void FrDrawRaceLoadingScreen(long frontendLoading) {
    // Race effects use the global DrawVertsTEX1 scratch buffer, including its
    // projected depth. Depth clipping still applies when depth testing is off.
    // Keep the loading quads independent of the last rendered race effect.
    VERTEX_TEX1 DrawVertsTEX1[4]{};
    long j;
    short y;
    WCHAR buf[128];
    LEVELINFO* li = GetLevelInfo(GameSettings.Level);
    // Menu drawing also sets device states directly; synchronize both caches here.
    (fr::canvasState().depthTest = FALSE);
    RenderZbuffer = FALSE;
    (fr::canvasState().blend = FALSE);
    RenderBlend = FALSE;
    (fr::canvasState().fog = FALSE);
    RenderFog = FALSE;
    RenderTP = -2;
    TEXTURE_ADDRESS(D3DTADDRESS_CLAMP);
    // Text/fades leave alpha reference at zero. Restore the original cutout
    // stage on every loading frame, including the frame after its own text.
    (fr::canvasState().alphaModulate = false);
    (fr::canvasState().alphaTest = TRUE);
    (fr::canvasState().alphaReference = AlphaRef);
    const float frameX = floorf(48.f * RenderSettings.GeomScaleX);
    const float frameY = floorf(36.f * RenderSettings.GeomScaleY);
    const float frameWidth = floorf(544.f * RenderSettings.GeomScaleX);
    const float frameHeight = floorf(408.f * RenderSettings.GeomScaleY);
    // Match the outline atlas's inner edge, including its diagonal corners.
    // Scene scissors use logical target coordinates, while UI drawing is
    // aspect-scaled about the centre by the canvas renderer.
    const float aspect = FrHorizontalScale();
    const float sx = aspect < 1.f ? aspect : 1.f;
    const float sy = aspect > 1.f ? 1.f / aspect : 1.f;
    FrSetSceneScissor(320.f + (frameX + 5.f - 320.f) * sx,
                      240.f + (frameY + 5.f - 240.f) * sy,
                      320.f + (frameX + frameWidth - 5.f - 320.f) * sx,
                      240.f + (frameY + frameHeight - 5.f - 240.f) * sy, 7.f * sx, 7.f * sy);
    // draw pic

    for (j = 0; j < 4; j++) {
        // (mwetzel) - To keep in engine safe area
        DrawVertsTEX1[0].sx = DrawVertsTEX1[3].sx =
            (48.0f + 272.0f * (REAL)(j & 1)) * RenderSettings.GeomScaleX;
        DrawVertsTEX1[1].sx = DrawVertsTEX1[2].sx =
            (48.0f + 272.0f * (REAL)((j & 1) + 1)) * RenderSettings.GeomScaleX;

        DrawVertsTEX1[0].sy = DrawVertsTEX1[1].sy =
            (36.0f + 102.0f * (REAL)(j & 2)) * RenderSettings.GeomScaleY;
        DrawVertsTEX1[2].sy = DrawVertsTEX1[3].sy =
            (36.0f + 102.0f * (REAL)((j & 2) + 2)) * RenderSettings.GeomScaleY;
        //$END_MODIFICATIONS
        DrawVertsTEX1[0].tu = DrawVertsTEX1[3].tu = 0.0f;
        DrawVertsTEX1[1].tu = DrawVertsTEX1[2].tu = 1.0f;

        DrawVertsTEX1[0].tv = DrawVertsTEX1[1].tv = 0.0f;
        DrawVertsTEX1[2].tv = DrawVertsTEX1[3].tv = 1.0f;

        DrawVertsTEX1[0].color = DrawVertsTEX1[1].color = DrawVertsTEX1[2].color = DrawVertsTEX1[3].color =
            0xffffffff;
        DrawVertsTEX1[0].rhw = DrawVertsTEX1[1].rhw = DrawVertsTEX1[2].rhw = DrawVertsTEX1[3].rhw = 1.0f;

        SET_TPAGE(TPAGE_MISC1 + (char)j);
        fr::drawScreen(fr::Primitive::Fan, DrawVertsTEX1, 4);
    }

    extern void FrDrawBrandLogo(float, float, float, float);
    FrDrawBrandLogo(320.f, 84.5f, 480.f, 1.f);
    FrClearSceneScissor();
    DrawNewSpruOutlineBox(frameX, frameY, frameWidth, frameHeight);

    BeginTextState();
    if (frontendLoading == 2) {
        g_pFont->DrawText(320, 224, MENU_TEXT_RGB_NORMAL, L"Loading track editor...", MENU_FONT_CENTER_X);
        return;
    }
    if (frontendLoading || GameSettings.GameType == GAMETYPE_FRONTEND) {
        g_pFont->DrawText(320, 224, MENU_TEXT_RGB_NORMAL, TEXT_TABLE(TEXT_LOADINGFRONTEND), MENU_FONT_CENTER_X);
        return;
    }
    y = 160;

    g_pFont->DrawText(312, y, MENU_TEXT_RGB_NORMAL, TEXT_TABLE(TEXT_LOADSCREEN_GAMEMODE), MENU_FONT_RIGHT);
    if (GameSettings.GameType == GAMETYPE_TESTDRIVE) {
        g_pFont->DrawText(328, y, MENU_TEXT_RGB_CHOICE, L"Test Drive");
    } else if (GameModeTextIndex[GameSettings.GameType] != TEXT_NONE) {
        g_pFont->DrawText(328, y, MENU_TEXT_RGB_CHOICE, TEXT_TABLE(GameModeTextIndex[GameSettings.GameType]));
    }
    y += 32;

    if (GameSettings.GameType != GAMETYPE_TRAINING) {
        g_pFont->DrawText(312, y, MENU_TEXT_RGB_NORMAL, TEXT_TABLE(TEXT_LOADSCREEN_TRACK), MENU_FONT_RIGHT);
        swprintf(buf, L"%s %s%s", li->strName, GameSettings.Reversed ? TEXT_TABLE(TEXT_REVERSE_ABREV) : L"",
                 GameSettings.Mirrored ? TEXT_TABLE(TEXT_MIRROR_ABREV) : L"");
        g_pFont->DrawText(328, y, MENU_TEXT_RGB_CHOICE, buf);
        y += 32;
    }

    if (GameSettings.GameType != GAMETYPE_TRAINING && GameSettings.GameType != GAMETYPE_NETWORK_BATTLETAG) {
        g_pFont->DrawText(304, y, MENU_TEXT_RGB_NORMAL, TEXT_TABLE(TEXT_LENGTH), MENU_FONT_RIGHT);
        g_pFont->DrawText(304, y, MENU_TEXT_RGB_NORMAL, L":");
        swprintf(buf, L"%ld%s", (long)li->Length, TEXT_TABLE(TEXT_METERS_ABREV));
        g_pFont->DrawText(328, y, MENU_TEXT_RGB_CHOICE, buf);
        y += 32;
    }

    if (GameSettings.GameType == GAMETYPE_CHAMPIONSHIP || GameSettings.GameType == GAMETYPE_SINGLE ||
        GameSettings.GameType == GAMETYPE_CLOCKWORK || GameSettings.GameType == GAMETYPE_NETWORK_RACE) {
        g_pFont->DrawText(304, y, MENU_TEXT_RGB_NORMAL, TEXT_TABLE(TEXT_NUMLAPS), MENU_FONT_RIGHT);
        g_pFont->DrawText(304, y, MENU_TEXT_RGB_NORMAL, L":");
        swprintf(buf, L"%ld", GameSettings.NumberOfLaps);
        g_pFont->DrawText(328, y, MENU_TEXT_RGB_CHOICE, buf);
        y += 32;
    }
}
