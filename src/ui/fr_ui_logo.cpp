#include "render/fr_render_canvas.h"
#include "system/fr_system_engine.h"
#include "ui/fr_ui_text.h"
#include "ui/fr_ui_menu.h"
#include "ui/fr_ui_menu_draw.h"

// Share the same scalable branding on the splash and loading screens.
void FrDrawBrand(float centerX, float centerY, float scale, unsigned color) {
    const auto saved = fr::canvasState();
    const float sx = g_pFont->m_fXScaleFactor, sy = g_pFont->m_fYScaleFactor;
    BeginTextState();
    g_pFont->SetScaleFactors(scale, scale);
    g_pFont->DrawText(centerX, centerY, color, L"Free-Volt", MENU_FONT_CENTER_X | MENU_FONT_CENTER_Y);
    g_pFont->SetScaleFactors(sx, sy);
    fr::canvasState() = saved;
}

void FrDrawBrandLogo(float centerX, float centerY, float width, float alphaMod) {
    static FrTexture* logo = FrLoadBitmapTexture("gfx/free-volt-logo.png", nullptr, false);
    const unsigned alpha = unsigned(fmaxf(0.f, fminf(1.f, alphaMod)) * 255.f);
    const auto saved = fr::canvasState();
    auto& state = fr::canvasState();
    state.texture = logo;
    state.blend = true;
    state.source = fr::SourceAlpha;
    state.destination = fr::InverseSourceAlpha;
    state.alphaModulate = true;
    state.alphaTest = false;
    state.depthTest = false;
    state.depthWrite = false;
    state.fog = false;
    state.wrap = false;
    // Preserve the original title position and fit the full transparent image
    // inside the 640x480 UI area without stretching the badge.
    const float height = width * float(logo->height) / float(logo->width);
    fr::ScreenVertex vertices[4]{};
    for (int i = 0; i < 4; ++i) {
        const bool right = i == 1 || i == 2, bottom = i >= 2;
        vertices[i].sx = centerX + (right ? width : -width) * .5f;
        vertices[i].sy = centerY + (bottom ? height : -height) * .5f;
        vertices[i].rhw = 1.f;
        vertices[i].color = (alpha << 24) | 0xffffff;
        vertices[i].tu = right ? 1.f : 0.f;
        vertices[i].tv = bottom ? 1.f : 0.f;
    }
    fr::drawScreen(fr::Primitive::Fan, vertices, 4);
    state = saved;
}

void DrawDemoLogo(REAL alphaMod, int posIndex) {
    FrDrawBrandLogo(320.f, posIndex == 0 ? 395.f : 105.f, 560.f, alphaMod);
}
