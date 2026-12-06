#include "render/fr_render_canvas.h"
#include "system/fr_system_engine_headers.h"
#include "system/fr_system_graphics_device.h"
// Original engine draw.cpp fade animation, called once after the desktop frame.
extern long FadeEffect;
extern REAL FadeTime;
static VERTEX_TEX0 FadeVert[4]{};
static void DrawFadeOverlay();
// Reposition lasts two seconds; black covers the teleport at one second.
// The current scene viewport/scissor confines this overlay to its owner.
void FrDrawResetFade(REAL remaining) {
    float alpha = 0;
    if (remaining > 1.f && remaining < 1.5f)
        alpha = (1.5f - remaining) * 4.f;
    else if (remaining > 0.f && remaining <= 1.f)
        alpha = 1.f - (1.f - remaining) * 4.f;
    if (alpha <= 0) return;
    if (alpha > 1) alpha = 1;
    for (auto& vertex : FadeVert) vertex.color = (unsigned long)(alpha * 255.f) << 24;
    DrawFadeOverlay();
}
void InitFadeShit(void) {

    // Canvas vertices use legacy pixel centres; the shader adds half a
    // logical pixel. Cancel that offset to cover the viewport edges exactly.
    FadeVert[0].sx = -0.5f;
    FadeVert[0].sy = -0.5f;
    FadeVert[0].rhw = 1.0f;

    FadeVert[1].sx = (float)ScreenXsize - 0.5f;
    FadeVert[1].sy = -0.5f;
    FadeVert[1].rhw = 1.0f;

    FadeVert[2].sx = (float)ScreenXsize - 0.5f;
    FadeVert[2].sy = (float)ScreenYsize - 0.5f;
    FadeVert[2].rhw = 1.0f;

    FadeVert[3].sx = -0.5f;
    FadeVert[3].sy = (float)ScreenYsize - 0.5f;
    FadeVert[3].rhw = 1.0f;
}
void DrawFadeShit(void) {
    long i, alpha;

    // effect

    switch (FadeEffect) {

            // quit

        case FADE_NONE:
        case FADE_UP_DONE:
            return;
        case FADE_DOWN_DONE:
            alpha = 255; // Hold black until the host switches scenes.

            for (i = 0; i < 4; i++) {
                FadeVert[i].color = alpha << 24;
            }

            break;

            // fade up / down

        case FADE_UP:
        case FADE_UP_STAY:
        case FADE_DOWN:
        case FADE_DOWN_STAY:

            if (FadeEffect == FADE_UP_STAY) {
                FadeTime += TimeStep * 4.0f;
            } else if (FadeEffect == FADE_UP) {
                FadeTime += TimeStep * 4.0f;
                if (FadeTime > 1.2f) {
                    FadeEffect = FADE_UP_DONE;
                    // return;
                }
            } else if (FadeEffect == FADE_DOWN_STAY) {
                FadeTime -= TimeStep * 4.0f;
            } else {
                FadeTime -= TimeStep * 4.0f;
                if (FadeTime < -0.2f) {
                    FadeEffect = FADE_DOWN_DONE;
                    // return;
                }
            }

            alpha = 255 - (long)(FadeTime * 255.0f);
            if (alpha < 0)
                alpha = 0;
            if (alpha > 255)
                alpha = 255;

            for (i = 0; i < 4; i++) {
                FadeVert[i].color = alpha << 24;
            }

            break;
    }

    DrawFadeOverlay();
}

static void DrawFadeOverlay() {
    // set viewport

    SetViewport(0.0f, 0.0f, (float)ScreenXsize, (float)ScreenYsize, RenderSettings.GeomPers);

    // draw

    // Menu code also writes states directly; invalidate its cached state here.
    RenderFog = TRUE;
    RenderZbuffer = TRUE;
    RenderTP = -2;
    RenderBlend = 0;
    RenderBlendSrc = RenderBlendDest = -1;
    FOG_OFF();
    ZBUFFER_OFF();
    SET_TPAGE(-1);
    BLEND_ALPHA();
    BLEND_SRC(fr::SourceAlpha);
    BLEND_DEST(fr::InverseSourceAlpha);

    (fr::canvasState().alphaTest = FALSE);
    fr::drawScreen(fr::Primitive::Fan, FadeVert, 4);
    (fr::canvasState().alphaTest = TRUE);
}
void RenderGlobalPickupFlash(void) {
    long rgb;

    // set rgb's

    FTOL((float)sin(GlobalPickupFlash * RAD * 12.0f) * 127.0f + 128.0f, rgb);
    //  rgb = rgb | rgb << 8 | rgb << 16;

    FadeVert[0].color = rgb;
    FadeVert[1].color = rgb;
    FadeVert[2].color = rgb;
    FadeVert[3].color = rgb;

    // set viewport

    SetViewport(0.0f, 0.0f, (float)ScreenXsize, (float)ScreenYsize, RenderSettings.GeomPers);

    // render

    FOG_OFF();
    ZBUFFER_OFF();
    SET_TPAGE(-1);
    BLEND_ON();
    BLEND_SRC(fr::One);
    BLEND_DEST(fr::One);

    (fr::canvasState().alphaTest = FALSE);
    fr::drawScreen(fr::Primitive::Fan, FadeVert, 4);
    (fr::canvasState().alphaTest = TRUE);
}
