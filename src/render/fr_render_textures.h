//-----------------------------------------------------------------------------
// File: fr_render_textures.h
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_RENDER_TEXTURES_H
#define FR_RENDER_TEXTURES_H

#include "race/fr_race_championship.h"

#include "platform/fr_platform_resources.h" // - graphics resources

// macros

#define MAX_MIPMAPS 2 // this seems bad; we should fix this!
#define MAX_TPAGE_FILENAME 128
#define MAX_TEXTURE_TEST 1024

#define TPAGE_WORLD_NUM 64
#define TPAGE_SCALE_NUM 6
#define TPAGE_FIXED_NUM 6

enum {
    TPAGE_WORLD_START,
    TPAGE_CAR_START = TPAGE_WORLD_NUM,
    TPAGE_FONT = TPAGE_WORLD_NUM + MAX_RACE_CARS, // fixed
    TPAGE_SPRU,                                   // fixed
    TPAGE_ENVSTILL,                               // scale
    TPAGE_ENVROLL,                                // scale
    TPAGE_SHADOW,                                 // scale
    TPAGE_FX1,                                    // fixed
    TPAGE_FX2,                                    // fixed
    TPAGE_FX3,                                    // fixed
    TPAGE_LOADING,                                // fixed
    TPAGE_MISC1,                                  // scale
    TPAGE_MISC2,                                  // scale
    TPAGE_MISC3,                                  // scale
    TPAGE_MISC4,                                  // scale
    TPAGE_MISC5,                                  // scale
    TPAGE_MISC6,                                  // scale
    TPAGE_MISC7,                                  // scale
    TPAGE_MISC8,                                  // scale

    FV_FRONTEND_AERIAL_PAGE, // Dedicated PC aerial atlas; frontend FX pages contain car boxes.
    FV_OBJECT_DRAGON_PAGE, FV_OBJECT_WATER_PAGE, FV_OBJECT_SUN_PAGE,
    FV_OBJECT_STREAM_PAGE, FV_OBJECT_POOL_PAGE, FV_OBJECT_GARDEN1_PAGE,
    FV_OBJECT_GARDEN2_PAGE, FV_OBJECT_GARDEN3_PAGE, FV_OBJECT_GARDEN4_PAGE,
    TPAGE_NUM
};

typedef struct {
    BOOL Active; // this should be a bool or BOOL (bActive)
    long Width;
    long Height;
    char File[MAX_TPAGE_FILENAME]; // - this is here to allow easier export

    IDirect3DTexture2* Texture;

    IDirect3DTexture2* SourceTexture; // - do we really need this guy?
} TEXINFO;

// prototypes

extern bool CreateTPages(int nPages);
extern void DestroyTPages();
extern void PickTextureFormat(void); //$RENAMED(cprince): was originally GetTextureFormat
extern void PickTextureSets(long playernum, long worldnum, long scalenum, long fixednum);
extern long MipSize(long size, long set, long count, long mip);
extern bool LoadTextureClever(char* tex, int tpage, long width, long height, long stage, long set, long mip);
extern bool LoadMipTexture(char* tex, int tpage, long width, long height, long stage, long mipcount,
                           long second);
extern bool CreateProceduralTexture(int tpage, long width, long height);
extern HRESULT LoadTextureGPU(char* strIdentifier, char* tex, int tpage, GraphicsResource* pXBR);
extern void InitTextures(void);
extern void FreeTextures(void);
extern void FreeOneTexture(int tpage);

// globals

extern DDPIXELFORMAT TexFormat, TexFormatProcedural;
extern TEXINFO* TexInfo;
extern int TEX_NTPages;
extern long WorldTextureSet, CarTextureSet, FxTextureSet;

#endif // FR_RENDER_TEXTURES_H
