#include "render/fr_render_canvas.h"
//-----------------------------------------------------------------------------
// File: fr_ui_controller_help.cpp
//
// Desc: Support class for rendering a help image, which is an image of an engine
//       gamepad, with labelled callouts to each of the gamepad's controls.
//
// Hist: 11.01.00 - New for November XDK release
//       12.15.00 - Changes for December XDK release
//       03.06.01 - Changes for April XDK release
//       04.15.01 - Using packed resources for May XDK
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include "platform/fr_platform_engine_compat.h"
#include "render/fr_render_frame.h"

#include "ui/fr_ui_controller_help.h"

//-----------------------------------------------------------------------------
// Constants for rendering callouts on the help screen. The order of these
// callouts is in agreement with the enum structure in fr_ui_controller_help.h
//-----------------------------------------------------------------------------
static D3DXVECTOR2 g_vHelpCallouts[] = {
    // Order:
    // Button position (start of line),
    // End of line for placement one, Start of text for placement one
    // End of line for placement two, Start of text for placement two

    // Left thumbstick
    D3DXVECTOR2(255.0f, 149.0f),
    D3DXVECTOR2(141.0f, 99.0f),
    D3DXVECTOR2(108.0f, 77.0f),
    D3DXVECTOR2(145.0f, 124.0f),
    D3DXVECTOR2(108.0f, 77.0f),

    // Right thumbstick
    D3DXVECTOR2(370.0f, 191.0f),
    D3DXVECTOR2(370.0f, 363.0f),
    D3DXVECTOR2(352.0f, 364.0f),
    D3DXVECTOR2(370.0f, 363.0f),
    D3DXVECTOR2(352.0f, 364.0f),

    // D-pad
    D3DXVECTOR2(254.0f, 194.0f),
    D3DXVECTOR2(117.0f, 223.0f),
    D3DXVECTOR2(78.0f, 222.0f),
    D3DXVECTOR2(117.0f, 223.0f),
    D3DXVECTOR2(78.0f, 222.0f),

    // Back button
    D3DXVECTOR2(288.0f, 221.0f),
    D3DXVECTOR2(185.0f, 284.0f),
    D3DXVECTOR2(145.0f, 282.0f),
    D3DXVECTOR2(185.0f, 284.0f),
    D3DXVECTOR2(145.0f, 282.0f),

    // Start button
    D3DXVECTOR2(322.0f, 223.0f),
    D3DXVECTOR2(262.0f, 343.0f),
    D3DXVECTOR2(217.0f, 340.0f),
    D3DXVECTOR2(262.0f, 343.0f),
    D3DXVECTOR2(217.0f, 340.0f),

    // X button
    D3DXVECTOR2(394.0f, 176.0f),
    D3DXVECTOR2(295.0f, 124.0f),
    D3DXVECTOR2(268.0f, 101.0f),
    D3DXVECTOR2(300.0f, 149.0f),
    D3DXVECTOR2(268.0f, 101.0f),

    // Y button
    D3DXVECTOR2(405.0f, 164.0f),
    D3DXVECTOR2(416.0f, 99.0f),
    D3DXVECTOR2(404.0f, 76.0f),
    D3DXVECTOR2(416.0f, 99.0f),
    D3DXVECTOR2(404.0f, 51.0f),

    // A button
    D3DXVECTOR2(411.0f, 189.0f),
    D3DXVECTOR2(431.0f, 298.0f),
    D3DXVECTOR2(424.0f, 298.0f),
    D3DXVECTOR2(431.0f, 298.0f),
    D3DXVECTOR2(424.0f, 298.0f),

    // B button
    D3DXVECTOR2(422.0f, 175.0f),
    D3DXVECTOR2(443.0f, 244.0f),
    D3DXVECTOR2(435.0f, 243.0f),
    D3DXVECTOR2(443.0f, 244.0f),
    D3DXVECTOR2(435.0f, 243.0f),

    // White button
    D3DXVECTOR2(424.0f, 158.0f),
    D3DXVECTOR2(458.0f, 124.0f),
    D3DXVECTOR2(444.0f, 102.0f),
    D3DXVECTOR2(448.0f, 148.0f),
    D3DXVECTOR2(444.0f, 102.0f),

    // Black button
    D3DXVECTOR2(443.0f, 170.0f),
    D3DXVECTOR2(456.0f, 183.0f),
    D3DXVECTOR2(442.0f, 182.0f),
    D3DXVECTOR2(456.0f, 183.0f),
    D3DXVECTOR2(442.0f, 182.0f),

    // Left trigger button
    D3DXVECTOR2(230.0f, 173.0f),
    D3DXVECTOR2(164.0f, 160.0f),
    D3DXVECTOR2(66.0f, 150.0f),
    D3DXVECTOR2(164.0f, 160.0f),
    D3DXVECTOR2(66.0f, 150.0f),

    // Right trigger button
    D3DXVECTOR2(440.0f, 156.0f),
    D3DXVECTOR2(445.0f, 130.0f),
    D3DXVECTOR2(447.0f, 118.0f),
    D3DXVECTOR2(445.0f, 130.0f),
    D3DXVECTOR2(447.0f, 118.0f),

    // Misc callout
    D3DXVECTOR2(64.0f, 380.0f),
    D3DXVECTOR2(64.0f, 380.0f),
    D3DXVECTOR2(64.0f, 405.0f),
    D3DXVECTOR2(64.0f, 380.0f),
    D3DXVECTOR2(64.0f, 380.0f),
};

//-----------------------------------------------------------------------------
// Name: CXBHelp()
// Desc: Help class constructor
//-----------------------------------------------------------------------------
ControllerHelp::ControllerHelp() {
    m_pGamepadTexture = NULL;
}

//-----------------------------------------------------------------------------
// Name: ~CXBHelp()
// Desc: Help class destructor
//-----------------------------------------------------------------------------
ControllerHelp::~ControllerHelp() {
    Destroy();
}

//-----------------------------------------------------------------------------
// Name: Create()
// Desc: Creates the help class' internal objects
//-----------------------------------------------------------------------------
HRESULT ControllerHelp::Create(CHAR* strResource) {
    Destroy();
    // The unused legacy controller illustration has been removed.
    return E_FAIL;
}

//-----------------------------------------------------------------------------
// Name: Destroy()
// Desc: Destroys the help class' internal objects/
//-----------------------------------------------------------------------------
HRESULT ControllerHelp::Destroy() {
    if (m_pGamepadTexture) {
        m_pGamepadTexture->Release();
        m_pGamepadTexture = nullptr;
    }
    return S_OK;
}

//-----------------------------------------------------------------------------
// Name: Render()
// Desc: Renders the gamepad help image, and it's labelled callouts.
//-----------------------------------------------------------------------------
HRESULT ControllerHelp::Render(FrMenuFont* pFont, CONTROLLER_HELP_CALLOUT* tags, DWORD dwNumCallouts,
                               FLOAT fOffsetX, FLOAT fOffsetY) {
    using VERTEX = fr::ScreenVertex;
    VERTEX v[4]{};
    for (auto& vertex : v)
        vertex.color = 0xffffffff;
    v[0].p = {0 - 0.5f, 0 - 0.5f, 0, 0};
    v[0].tu = 0;
    v[0].tv = 0;
    v[1].p = {640 - 0.5f, 0 - 0.5f, 0, 0};
    v[1].tu = 640;
    v[1].tv = 0;
    v[2].p = {640 - 0.5f, 480 - 0.5f, 0, 0};
    v[2].tu = 640;
    v[2].tv = 480;
    v[3].p = {0 - 0.5f, 480 - 0.5f, 0, 0};
    v[3].tu = 0;
    v[3].tv = 480;

    v[0].p.x += fOffsetX;
    v[0].p.y += fOffsetY;
    v[1].p.x += fOffsetX;
    v[1].p.y += fOffsetY;
    v[2].p.x += fOffsetX;
    v[2].p.y += fOffsetY;
    v[3].p.x += fOffsetX;
    v[3].p.y += fOffsetY;

    // Set state to render the gamepad image
    (fr::canvasState().texture = m_pGamepadTexture);
    (fr::canvasState().alphaModulate = false);
    (fr::canvasState().wrap = false);
    (fr::canvasState().depthTest = FALSE);
    (fr::canvasState().fog = FALSE);
    (fr::canvasState().blend = TRUE);
    (fr::canvasState().source = fr::SourceAlpha);
    (fr::canvasState().destination = fr::InverseSourceAlpha);
    // Render the gamepad image

    fr::drawScreen(fr::Primitive::Quads, v, 4);

    // Set state to draw the lines
    (fr::canvasState().texture = NULL);
    (fr::canvasState().blend = FALSE);
    for (DWORD i = 0; i < dwNumCallouts; i++) {
        // Determine the line start and end positions
        WORD wLineStartIndex = tags[i].wControl;
        WORD wLineEndIndex = tags[i].wControl + 2 * (tags[i].wPlacement - 1) + 1;
        FLOAT line1x = g_vHelpCallouts[wLineStartIndex].x;
        FLOAT line1y = g_vHelpCallouts[wLineStartIndex].y;
        FLOAT line2x = g_vHelpCallouts[wLineEndIndex].x;
        FLOAT line2y = g_vHelpCallouts[wLineEndIndex].y;

        // Draw the callout line
        fr::ScreenVertex v[2]{};
        for (auto& vertex : v)
            vertex.color = 0xffffffff;
        v[0].p = {line1x + fOffsetX, line1y + fOffsetY, 0.0f, 0.0f};
        v[1].p = {line2x + fOffsetX, line2y + fOffsetY, 0.0f, 0.0f};

        fr::drawScreen(fr::Primitive::Lines, v, 2);
    }

    // Prepare font for rendering
    pFont->Begin();

    // Render the callouts
    for (DWORD i = 0; i < dwNumCallouts; i++) {
        // Determine the text position
        WORD wTextPosIndex = tags[i].wControl + 2 * (tags[i].wPlacement - 1) + 2;
        FLOAT textx = g_vHelpCallouts[wTextPosIndex].x + fOffsetX;
        FLOAT texty = g_vHelpCallouts[wTextPosIndex].y + fOffsetY;

        // Draw the callout text
        pFont->DrawText(textx, texty, 0xffffffff, tags[i].strText);
    }

    // Flush the text drawing
    pFont->End();

    return S_OK;
}
