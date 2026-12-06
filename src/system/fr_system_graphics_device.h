#ifndef FR_SYSTEM_GRAPHICS_DEVICE_H
#define FR_SYSTEM_GRAPHICS_DEVICE_H
#include "system/fr_system_engine.h"
#include "system/fr_system_globals.h"
#include "render/fr_render_canvas.h"
#define MAX_DISPLAY_MODES 64
#define MAX_DISPLAY_MODE_TEXT 32
enum { GAMMA_UNAVAILABLE, GAMMA_AVAILABLE, GAMMA_AUTO };
// Gameplay-facing material helpers. These write typed native canvas state;
// there is no state-number table, texture-stage interpreter or graphics API shim.
#define FOG_ON()                                                                                             \
    {                                                                                                        \
        RenderFog = TRUE;                                                                                    \
        fr::canvasState().fog = true;                                                                        \
    }
#define FOG_OFF()                                                                                            \
    {                                                                                                        \
        RenderFog = FALSE;                                                                                   \
        fr::canvasState().fog = false;                                                                       \
    }
#define BLEND_SRC(a)                                                                                         \
    {                                                                                                        \
        RenderBlendSrc = (a);                                                                                \
        fr::canvasState().source = static_cast<fr::BlendFactor>(a);                                          \
    }
#define BLEND_DEST(a)                                                                                        \
    {                                                                                                        \
        RenderBlendDest = (a);                                                                               \
        fr::canvasState().destination = static_cast<fr::BlendFactor>(a);                                     \
    }
#define BLEND_OFF()                                                                                          \
    {                                                                                                        \
        if (RenderBlend) {                                                                                   \
            fr::canvasState().blend = false;                                                                 \
            if (RenderBlend == 2) {                                                                          \
                fr::canvasState().alphaModulate = false;                                                     \
                fr::canvasState().alphaReference = AlphaRef;                                                 \
            }                                                                                                \
            RenderBlend = 0;                                                                                 \
        }                                                                                                    \
    }
#define BLEND_ON()                                                                                           \
    {                                                                                                        \
        if (RenderBlend != 1) {                                                                              \
            if (!RenderBlend)                                                                                \
                fr::canvasState().blend = true;                                                              \
            if (RenderBlend == 2) {                                                                          \
                fr::canvasState().alphaModulate = false;                                                     \
                fr::canvasState().alphaReference = AlphaRef;                                                 \
            }                                                                                                \
            RenderBlend = 1;                                                                                 \
        }                                                                                                    \
    }
#define BLEND_ALPHA()                                                                                        \
    {                                                                                                        \
        if (RenderBlend != 2) {                                                                              \
            if (!RenderBlend)                                                                                \
                fr::canvasState().blend = true;                                                              \
            fr::canvasState().alphaModulate = true;                                                          \
            fr::canvasState().alphaReference = 0;                                                            \
            RenderBlend = 2;                                                                                 \
        }                                                                                                    \
    }
#define ZWRITE_ON()                                                                                          \
    {                                                                                                        \
        RenderZwrite = TRUE;                                                                                 \
        fr::canvasState().depthWrite = true;                                                                 \
    }
#define ZWRITE_OFF()                                                                                         \
    {                                                                                                        \
        RenderZwrite = FALSE;                                                                                \
        fr::canvasState().depthWrite = false;                                                                \
    }
#define ZBUFFER_ON()                                                                                         \
    {                                                                                                        \
        RenderZbuffer = TRUE;                                                                                \
        fr::canvasState().depthTest = true;                                                                  \
    }
#define ZBUFFER_OFF()                                                                                        \
    {                                                                                                        \
        RenderZbuffer = FALSE;                                                                               \
        fr::canvasState().depthTest = false;                                                                 \
    }
#define FOG_COLOR(c) (fr::canvasState().fogColor = (c))
#define TEXTURE_ADDRESS(w) (fr::canvasState().wrap = ((w) == D3DTADDRESS_WRAP))
#define SET_TPAGE(tp)                                                                                        \
    {                                                                                                        \
        RenderTP = (tp);                                                                                     \
        fr::canvasState().texture = RenderTP == -1 ? nullptr : TexInfo[RenderTP].Texture;                    \
    }
#define SET_TPAGE2(tp)                                                                                       \
    {                                                                                                        \
        RenderTP2 = (tp);                                                                                    \
    }
// Sampler/pipeline configuration is fixed by the Vulkan material pipelines.
#define MIPMAP_LODBIAS(n) ((void)0)
#define ZCMP(c) ((void)0)
#define DITHER_ON() ((void)0)
#define DITHER_OFF() ((void)0)
#define COLORKEY_ON() ((void)0)
#define COLORKEY_OFF() ((void)0)
#define ANTIALIAS_ON() ((void)0)
#define ANTIALIAS_OFF() ((void)0)
#define CULL_ON() ((void)0)
#define CULL_OFF() ((void)0)
#define SPECULAR_ON() ((void)0)
#define SPECULAR_OFF() ((void)0)
#define WIREFRAME_ON() ((void)0)
#define WIREFRAME_OFF() ((void)0)
#define TEXTUREFILTER_ON() ((void)0)
#define TEXTUREFILTER_OFF() ((void)0)
#define MIPMAP_ON() ((void)0)
#define MIPMAP_OFF() ((void)0)
#define SORT_INDEPENDENT_ON() ((void)0)
#define SORT_INDEPENDENT_OFF() ((void)0)
// structs

typedef struct {
    long WireframeEnabled, Wireframe;
    long TextureFilterFlag, TextureFilter;
    long MipMapFlag;
    long MipMap;
    long FogEnabled, Fog;
    long DitherEnabled, Dither;
    long ColorKeyEnabled, ColorKey;
    D3DCOLOR ColorKeyColor; //
} DX_STATE;

typedef struct {
    DWORD Width, Height, Bpp, Refresh;
    char DisplayText[MAX_DISPLAY_MODE_TEXT];
} DISPLAY_MODE;
// typedef struct {
//     char Name[MAX_DRAW_DEVICE_NAME];
//     long DisplayModeNum, BestDisplayMode;
//     DISPLAY_MODE DisplayMode[MAX_DISPLAY_MODES];
// } DRAW_DEVICE;
//$END_REMOVAL

// prototypes

//$TODO(cprince): these are sucky names for the D3D-init functions.  Fix them someday, and perhaps merge them.
extern BOOL InitD3D(DWORD width, DWORD height, DWORD bpp, DWORD refresh);
extern void ReleaseD3D(void);
extern void SetGamma(long brightness, long contrast);
extern void ErrorDX(HRESULT r, char* mess);
extern void SetBackgroundColor(long col);
extern void FlipBuffers(void);
extern void ClearBuffers(void);
extern void SetupDxState(void);

// globals

extern DX_STATE DxState;
extern IDirect3DDevice3* D3Ddevice;
extern DDPIXELFORMAT ZedBufferFormat;
extern DWORD ScreenXsize;
extern DWORD ScreenYsize;
extern DWORD ScreenBpp;
extern long GammaFlag;
extern long NoColorKey;
extern long RenderStateChange, TextureStateChange;
extern long BackBufferCount;
extern long BlendSubtract;
extern DWORD BackgroundColor;
extern int RenderTP, RenderTP2;
extern short RenderFog, RenderBlend, RenderBlendSrc, RenderBlendDest;
extern short RenderZcmp, RenderZwrite, RenderZbuffer;

#endif // FR_SYSTEM_GRAPHICS_DEVICE_H
