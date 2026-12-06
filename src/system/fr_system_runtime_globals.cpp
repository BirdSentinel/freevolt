#include "platform/fr_platform_engine_compat.h"
#include "render/fr_render_frame.h"
#include "system/fr_system_engine.h"
#include "system/fr_system_globals.h"
#include "render/fr_render_textures.h"
#include "ui/fr_ui_title_screen.h"
#include "ui/fr_ui_state_engine.h"
#include "input/fr_input_gamepad.h"
short RenderFog = 1, RenderBlend = 0, RenderBlendSrc = 0, RenderBlendDest = 0;
short RenderZcmp = 0, RenderZwrite = 1, RenderZbuffer = 1;
long RenderStateChange = 0, TextureStateChange = 0;
int RenderTP = -1, RenderTP2 = -1;
long AlphaRef = 128;
static TEXINFO desktopTextures[256]{};
TEXINFO* TexInfo = desktopTextures;
D3DTexture* g_pBoxTexture = nullptr;
D3DTexture* g_pTitleBoxTexture = nullptr;
D3DTexture* g_pTitleSocketTexture = nullptr;

RENDER_SETTINGS RenderSettings{};
GAME_SETTINGS GameSettings{};
REAL TimeStep = 1.f / 60.f, RealTimeStep = 1.f / 60.f;
DWORD ScreenXsize = 640, ScreenYsize = 480;
XGMATRIX g_Proj{};
XGVECTOR4 g_vScale{}, g_vOffset{};
TITLESCREENVARS gTitleScreenVars{};
CTitleScreenCamera* g_pTitleScreenCamera = nullptr;
long FrBackdropRacing = FALSE; // menu background race (race/fr_race_backdrop.cpp)
CStateEngine* g_pActiveStateEngine = nullptr;
BOOL g_bSplitScreen = FALSE;
FLOAT g_fTitleScreenTimer = 0;
MENU_INPUT_CODE_CONTROLLER g_Controllers[4]{};
REAL ModelScale = 1;
