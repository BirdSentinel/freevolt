#pragma once
#ifndef FR_PLATFORM_ENGINE_COMPAT_H
#define FR_PLATFORM_ENGINE_COMPAT_H
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <Windows.h>
#include <d3d9.h>
#include <mmsystem.h>
#include <dsound.h>
#include <float.h>
#include <vector>
#include <map>
#include <algorithm>
#include <list>
using IDirect3D8 = IDirect3D9;
using IDirect3DDevice8 = IDirect3DDevice9;
class FrTexture;
using IDirect3DTexture8 = FrTexture;
using IDirect3DSurface8 = IDirect3DSurface9;
using LPDIRECT3DRESOURCE8 = IDirect3DResource9*;
using LPDIRECT3DTEXTURE8 = FrTexture*;
using LPDIRECT3DCUBETEXTURE8 = IDirect3DCubeTexture9*;
using LPDIRECT3DVOLUMETEXTURE8 = IDirect3DVolumeTexture9*;
using LPDIRECT3DVERTEXBUFFER8 = IDirect3DVertexBuffer9*;
using LPDIRECT3DINDEXBUFFER8 = IDirect3DIndexBuffer9*;
using LPDIRECT3DDEVICE8 = IDirect3DDevice9*;
using IDirect3DTexture2 = FrTexture;
using IDirectDrawSurface4 = IDirect3DSurface9;
using IDirect3DDevice3 = IDirect3DDevice9;
using IDirect3D3 = IDirect3D9;
using D3DVIEWPORT8 = D3DVIEWPORT9;
using D3DVIEWPORT2 = D3DVIEWPORT9;
using DDGAMMARAMP = D3DGAMMARAMP;
using DPID = DWORD;
using D3DVertexBuffer = IDirect3DVertexBuffer9;
using D3DIndexBuffer = IDirect3DIndexBuffer9;
using D3DBaseTexture = FrTexture;
using D3DSurface = IDirect3DSurface9;
struct D3DPIXELSHADERDEF; // engine packed shaders require explicit conversion.
using DDPIXELFORMAT = D3DFORMAT;
// Retained identifiers in offline player data. No networking is initialized.
using XUID = unsigned __int64;
struct XNADDR {
    IN_ADDR ina, inaOnline;
    WORD wPortOnline;
    BYTE abEnet[6], abOnline[20];
};
struct XNKID {
    BYTE ab[8];
};
struct XNKEY {
    BYTE ab[16];
};
struct XONLINE_SESSION;
struct XONLINE_MATCH_SEARCHRESULT;
struct XNQOS;
using D3DTexture = FrTexture;
#include <Xinput.h>
using D3DMATERIAL8 = D3DMATERIAL9;
using D3DLIGHT8 = D3DLIGHT9;
using LPDIRECT3DSURFACE8 = IDirect3DSurface9*;
struct D3DXVECTOR2 {
    float x, y;
    D3DXVECTOR2(float a, float b) : x(a), y(b) {}
};
struct D3DXVECTOR3 {
    float x, y, z;
};
struct D3DXVECTOR4 {
    float x, y, z, w;
    D3DXVECTOR4() = default;
    D3DXVECTOR4(float a, float b, float c, float d) : x(a), y(b), z(c), w(d) {}
};
struct D3DXMATRIX {
    float m[4][4];
};
#define MAX_FVF_DECL_SIZE 65
#define D3DFMT_LIN_A8R8G8B8 D3DFMT_A8R8G8B8
using XGMATRIX = D3DMATRIX;
struct XGVECTOR4 {
    float x, y, z, w;
    XGVECTOR4() = default;
    XGVECTOR4(float a, float b, float c, float d) : x(a), y(b), z(c), w(d) {}
};
#define D3DZ_MAX_D24S8 16777215.0f

#include "platform/fr_platform_graphics_compat.h"

#define D3DPT_LINELOOP static_cast<D3DPRIMITIVETYPE>(0x102)

// engine logarithmic DirectSound pitch units (4096 per octave).
#ifndef DSBPITCH_MIN
#define DSBPITCH_MIN (-8192)
#define DSBPITCH_MAX 8191
#endif
