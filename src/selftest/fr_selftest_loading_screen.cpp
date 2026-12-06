#include "render/fr_render_canvas.h"
#include "platform/fr_platform_engine_compat.h"
#include "render/fr_render_frame.h"
#include "system/fr_system_engine_headers.h"
#include "system/fr_system_graphics_device.h"
#include <stdexcept>
extern void FrLoadRaceLoadingTextures();
extern void FrDrawRaceLoadingScreen(long frontendLoading = false);
extern VERTEX_TEX1 DrawVertsTEX1[];

void FrTestLoadingScreen(fr::VulkanRenderer& renderer) {
    FrLoadRaceLoadingTextures();
    auto render = [&]() {
        FrBeginGraphics(renderer);
        FrSetUiRendering(TRUE);
        FrDrawRaceLoadingScreen();
        FrFlushGraphics();
        return renderer.readback();
    };
    auto reference = render();
    const auto savedType = GameSettings.GameType;
    GameSettings.GameType = GAMETYPE_FRONTEND;
    auto frontend = render();
    GameSettings.GameType = GAMETYPE_DEMO;
    FrBeginGraphics(renderer);
    FrSetUiRendering(TRUE);
    FrDrawRaceLoadingScreen(true);
    FrFlushGraphics();
    if (renderer.readback() != frontend)
        throw std::runtime_error("Backdrop loading does not match the frontend loading screen");
    GameSettings.GameType = savedType;
    for (int pass = 0; pass < 8; ++pass) {
        // Emulate offscreen race sprites and stale direct font/texture bindings.
        for (int i = 0; i < 4; ++i) {
            DrawVertsTEX1[i].sz = (i & 1) ? -2.f : 2.f;
            DrawVertsTEX1[i].rhw = .01f;
            DrawVertsTEX1[i].specular = 0xffffffff;
        }
        (fr::canvasState().texture = TexInfo[TPAGE_FONT].Texture);
        RenderTP = TPAGE_MISC1;
        TEXTURE_ADDRESS(D3DTADDRESS_WRAP);
        (fr::canvasState().alphaReference = 0);
        if (render() != reference)
            throw std::runtime_error("Loading screen depends on previous race render state");
        if (render() != reference)
            throw std::runtime_error("Second loading frame differs after font rendering");
        FrLoadRaceLoadingTextures();
    }
    puts("PASS loading screen: 16 identical GPU frames after poisoned race vertices/state and repeated "
         "texture reloads");
}
