#include "render/fr_render_canvas.h"
#include "render/fr_render_frontend_scene.h"
#include <cmath>
#include <stdexcept>
#include "platform/fr_platform_engine_compat.h"
#include "render/fr_render_frame.h"
#include "system/fr_system_engine_headers.h"
#include "render/fr_render_mirrors.h"
void RenderPickup(PICKUP*);
DRAW_SEMI_POLY SemiPoly[MAX_SEMI_POLYS];
long SemiCount;
static DRAW_SEMI_POLY* SemiOT[SEMI_POLY_OTSIZE];
static long Poly3dCount;
static DRAW_3D_POLY Poly3d[MAX_3D_POLYS];
long FrPianoOverlayCount() {
    long count = 0;
    for (long i = 0; i < Poly3dCount; ++i)
        if (Poly3d[i].Tpage == 5 && (Poly3d[i].Verts[0].color >> 24))
            ++count;
    return count;
}
static FrVector3 JumpSparkOffset[JUMPSPARK_OFFSET_NUM];
void InitJumpSparkOffsets(void) {
    long i;

    for (i = 0; i < JUMPSPARK_OFFSET_NUM; i++) {
        SetVector(&JumpSparkOffset[i], frand(4.0f) - 2.0f, frand(4.0f) - 2.0f, frand(4.0f) - 2.0f);
    }
}
void Reset3dPolyList(void) {
    Poly3dCount = 0;
}
DRAW_3D_POLY* Get3dPoly(void) {

    // ret if full

    if (Poly3dCount == MAX_3D_POLYS)
        return NULL;

    // ret ptr to poly

    auto* poly = &Poly3d[Poly3dCount++];
    poly->SurfaceOverlay = false;
    return poly;
}
void Draw3dPolyList(void) {
    long i, j;
    DRAW_3D_POLY* poly;
    VERTEX_TEX1* verts;

    // skip if none

    if (0 == Poly3dCount)
        return;

    // leap thru polys

    poly = Poly3d;

    for (i = Poly3dCount; i; i--, poly++) {

        // Surface colour belongs below tyres, oil and shadows. Do not defer
        // it into the effect list that is composited after those decals.
        if (poly->SurfaceOverlay) {
            VERTEX_TEX1 surface[4];
            for (j = 0; j < poly->VertNum; ++j) {
                surface[j] = poly->Verts[j];
                RotTransPersVector(&ViewMatrixScaled, &ViewTransScaled, &poly->Pos[j],
                                   (REAL*)&surface[j]);
            }
            SET_TPAGE((short)poly->Tpage);
            const auto saved = fr::canvasState();
            auto& state = fr::canvasState();
            state.blend = true;
            state.source = fr::SourceAlpha;
            state.destination = fr::InverseSourceAlpha;
            state.alphaModulate = true;
            state.depthWrite = false;
            state.depthTest = true;
            state.fog = poly->Fog != 0;
            state.alphaTest = false;
            fr::drawScreen(fr::Primitive::Fan, surface, poly->VertNum);
            fr::canvasState() = saved;
            continue;
        }

        // semi

        if (poly->SemiType != -1) {
            if (SEMI_POLY_FREE()) {
                SEMI_POLY_SETUP(verts, poly->Fog, poly->VertNum, poly->Tpage, TRUE, poly->SemiType);
                for (j = 0; j < poly->VertNum; j++) {
                    RotTransPersVector(&ViewMatrixScaled, &ViewTransScaled, &poly->Pos[j], (REAL*)&verts[j]);
                    verts[j].color = poly->Verts[j].color;
                    verts[j].specular = poly->Verts[j].specular;
                    verts[j].tu = poly->Verts[j].tu;
                    verts[j].tv = poly->Verts[j].tv;
                }
            }
        }

        // opaque

        else {
            for (j = 0; j < poly->VertNum; j++)
                RotTransPersVector(&ViewMatrixScaled, &ViewTransScaled, &poly->Pos[j],
                                   (REAL*)&poly->Verts[j]);

            SET_TPAGE((short)poly->Tpage);

            if (poly->Fog) {
                FOG_ON();
            } else {
                FOG_OFF();
            }

            fr::drawScreen(fr::Primitive::Fan, poly->Verts, poly->VertNum);
        }
    }

    // fog off

    FOG_OFF();
}
void ResetSemiList(void) {
    SemiCount = 0;
}
void DrawSemiList(void) {
    long i, j, lz;
    float z, otmul;
    DRAW_SEMI_POLY* poly;

    // skip if none

    if (0 == SemiCount)
        return;

    // setup misc render states

    BLEND_ON();
    ZWRITE_OFF();

    // setup ot list + spacing

    otmul = SEMI_POLY_OTSIZE / RenderSettings.FarClip;

    for (i = 0; i < SEMI_POLY_OTSIZE; i++) {
        SemiOT[i] = NULL;
    }

    // insert each poly into OT slot

    poly = SemiPoly;

    for (i = SemiCount; i; i--, poly++) {
        z = 0.0f;

        if (poly->Tpage == -1)
            for (j = 0; j < poly->VertNum; j++)
                z += 1.0f / poly->VertsRGB[j].rhw;
        else
            for (j = 0; j < poly->VertNum; j++)
                z += 1.0f / poly->Verts[j].rhw;

        lz = (SEMI_POLY_OTSIZE - 1) - (long)((z / j + poly->z) * otmul);
        if (lz > (SEMI_POLY_OTSIZE - 1))
            lz = (SEMI_POLY_OTSIZE - 1);
        if (lz >= 0) {
            poly->Next = SemiOT[lz];
            SemiOT[lz] = poly;
        }
    }

    // draw

    for (i = 0; i < SEMI_POLY_OTSIZE; i++)
        for (poly = SemiOT[i]; poly; poly = poly->Next) {

            // set render states

            SET_TPAGE((short)poly->Tpage);

            if (poly->Fog) {
                FOG_ON();
            } else {
                FOG_OFF();
            }

            if (!poly->SemiType) {
                BLEND_ALPHA();
                BLEND_SRC(fr::SourceAlpha);
                BLEND_DEST(fr::InverseSourceAlpha);
            } else if (poly->SemiType == 1) {
                BLEND_ON();
                BLEND_SRC(fr::One);
                BLEND_DEST(fr::One);
            } else {
                BLEND_ON();
                BLEND_SRC(fr::Zero);
                BLEND_DEST(fr::InverseSourceColor);
            }

            // draw

            if (poly->Tpage == -1) {
                (fr::canvasState().alphaTest = FALSE);
                fr::drawScreen(fr::Primitive::Fan, poly->VertsRGB, poly->VertNum);
                (fr::canvasState().alphaTest = TRUE);
            } else {
                fr::drawScreen(fr::Primitive::Fan, poly->Verts, poly->VertNum);
            }
        }

    // fog off

    FOG_OFF();
}
void DrawFacingPolyRotMirror(FrVector3* pos, FrMatrix3* mat, FACING_POLY* poly, long semi, float zbias) {
    float fog, mirrorfog;
    FrVector3 trans;
    FrVector3 v0, v1, v2, v3;
    FrMatrix3 mat2, mat3, mat4;
    VERTEX_TEX1* vert;
    float mirroradd, mirrory;

    // draw original

    DrawFacingPolyRot(pos, mat, poly, semi, zbias);

    // reflect?

    if (!RenderSettings.Mirror)
        return;

    if (!GetMirrorPlane(pos))
        return;

    if (ViewCameraPos.v[Y] >= MirrorHeight)
        return;

    mirroradd = MirrorHeight - pos->v[Y];
    if (mirroradd <= -MIRROR_OVERLAP_TOL)
        return;

    // yep

    mirrory = MirrorHeight + mirroradd;

    // get vector translation

    trans.v[Z] = pos->v[X] * ViewMatrixScaled.m[RZ] + mirrory * ViewMatrixScaled.m[UZ] +
                 pos->v[Z] * ViewMatrixScaled.m[LZ] + ViewTransScaled.v[Z];
    if (trans.v[Z] < RenderSettings.NearClip - 128 || trans.v[Z] >= RenderSettings.FarClip + 128)
        return;

    trans.v[X] = pos->v[X] * ViewMatrixScaled.m[RX] + mirrory * ViewMatrixScaled.m[UX] +
                 pos->v[Z] * ViewMatrixScaled.m[LX] + ViewTransScaled.v[X];
    trans.v[Y] = pos->v[X] * ViewMatrixScaled.m[RY] + mirrory * ViewMatrixScaled.m[UY] +
                 pos->v[Z] * ViewMatrixScaled.m[LY] + ViewTransScaled.v[Y];

    // get verts

    if (semi == -1) {
        vert = DrawVertsTEX1;
    } else {
        if (!SEMI_POLY_FREE())
            return;
        SEMI_POLY_SETUP(vert, TRUE, 4, poly->Tpage, TRUE, semi);
    }

    // set mat

    CopyMat(mat, &mat4);
    mat4.m[UX] = -mat4.m[UX];
    mat4.m[UY] = -mat4.m[UY];
    mat4.m[UZ] = -mat4.m[UZ];

    BuildLookMatrixForward(pos, &ViewCameraPos, &mat2);
    MulMatrix(&ViewMatrixScaled, &mat2, &mat3);
    MulMatrix(&mat3, &mat4, &mat2);

    // setup 4 vectors

    SetVector(&v0, -poly->Xsize, -poly->Ysize, 0);
    SetVector(&v1, poly->Xsize, -poly->Ysize, 0);
    SetVector(&v2, poly->Xsize, poly->Ysize, 0);
    SetVector(&v3, -poly->Xsize, poly->Ysize, 0);

    // get screen coors

    RotTransPersVectorZbias(&mat2, &trans, &v0, &vert[0].sx, zbias);
    RotTransPersVectorZbias(&mat2, &trans, &v1, &vert[1].sx, zbias);
    RotTransPersVectorZbias(&mat2, &trans, &v2, &vert[2].sx, zbias);
    RotTransPersVectorZbias(&mat2, &trans, &v3, &vert[3].sx, zbias);

    // set RGB's

    vert[0].color = vert[1].color = vert[2].color = vert[3].color = poly->RGB;

    // set UV's

    vert[0].tu = vert[3].tu = poly->U;
    vert[1].tu = vert[2].tu = poly->U + poly->Usize;

    vert[0].tv = vert[1].tv = poly->V;
    vert[2].tv = vert[3].tv = poly->V + poly->Vsize;

    // set fog

    mirrorfog = GET_MIRROR_FOG(mirroradd);
    if (mirrorfog < 0)
        mirrorfog = 0;

    fog = (RenderSettings.FarClip - 1 / vert[0].rhw) * RenderSettings.FogMul;
    if (fog > 255)
        fog = 255;
    fog -= mirrorfog;
    if (fog < 0)
        fog = 0;
    vert[0].specular = FTOL3(fog) << 24;

    fog = (RenderSettings.FarClip - 1 / vert[1].rhw) * RenderSettings.FogMul;
    if (fog > 255)
        fog = 255;
    fog -= mirrorfog;
    if (fog < 0)
        fog = 0;
    vert[1].specular = FTOL3(fog) << 24;

    fog = (RenderSettings.FarClip - 1 / vert[2].rhw) * RenderSettings.FogMul;
    if (fog > 255)
        fog = 255;
    fog -= mirrorfog;
    if (fog < 0)
        fog = 0;
    vert[2].specular = FTOL3(fog) << 24;

    fog = (RenderSettings.FarClip - 1 / vert[3].rhw) * RenderSettings.FogMul;
    if (fog > 255)
        fog = 255;
    fog -= mirrorfog;
    if (fog < 0)
        fog = 0;
    vert[3].specular = FTOL3(fog) << 24;

    // draw

    if (semi == -1) {
        SET_TPAGE(poly->Tpage);
        fr::drawScreen(fr::Primitive::Fan, vert, 4);
    }
}
// Clip in camera space before dividing by Z. Clamping behind-camera corners to
// Z=1 produces huge triangles when the camera enters steam or a splash.
void FrDrawClippedEffectQuad(const FrVector3* corners, FrMatrix3* matrix, FrVector3* translation,
                             FACING_POLY* poly, long semi, float zbias, long fogEnabled) {
    struct Vertex {
        FrVector3 p;
        float u, v;
    } a[10], b[10];
    for (int i = 0; i < 4; ++i) {
        RotTransVector(matrix, translation, const_cast<FrVector3*>(&corners[i]), &a[i].p);
        a[i].u = poly->U + ((i == 1 || i == 2) ? poly->Usize : 0);
        a[i].v = poly->V + (i >= 2 ? poly->Vsize : 0);
    }
    int count = 4;
    for (int plane = 0; plane < 2; ++plane) {
        float limit = plane ? RenderSettings.FarClip : RenderSettings.NearClip;
        int inside = 0;
        for (int i = 0; i < count; ++i)
            inside += plane ? a[i].p.v[Z] <= limit : a[i].p.v[Z] >= limit;
        if (!inside)
            return;
        if (inside == count)
            continue;
        int n = 0;
        for (int i = 0; i < count; ++i) {
            const auto& from = a[(i + count - 1) % count];
            const auto& to = a[i];
            bool fi = plane ? from.p.v[Z] <= limit : from.p.v[Z] >= limit;
            bool ti = plane ? to.p.v[Z] <= limit : to.p.v[Z] >= limit;
            if (fi != ti) {
                float t = (limit - from.p.v[Z]) / (to.p.v[Z] - from.p.v[Z]);
                auto& out = b[n++];
                for (int axis = 0; axis < 3; ++axis)
                    out.p.v[axis] = from.p.v[axis] + t * (to.p.v[axis] - from.p.v[axis]);
                out.p.v[Z] = limit;
                out.u = from.u + t * (to.u - from.u);
                out.v = from.v + t * (to.v - from.v);
            }
            if (ti)
                b[n++] = to;
        }
        count = n;
        for (int i = 0; i < count; ++i)
            a[i] = b[i];
        if (count < 3)
            return;
    }
    // Project each clipped corner once, rather than again for every triangle
    // sharing it. A single fan also avoids repeating canvas material lookup and
    // transient submission for the common immediate particle path.
    VERTEX_TEX1 projected[10]{};
    for (int j = 0; j < count; ++j) {
        const auto& in = a[j];
        const float z = in.p.v[Z];
        auto& out = projected[j];
        out.sx = in.p.v[X] / z + RenderSettings.GeomCentreX;
        out.sy = in.p.v[Y] / z + RenderSettings.GeomCentreY;
        out.rhw = 1 / z;
        out.sz = GET_ZBUFFER(z + zbias);
        out.tu = in.u;
        out.tv = in.v;
        out.color = poly->RGB;
        float fog = (RenderSettings.FarClip - z) * RenderSettings.FogMul;
        if (fog > 255)
            fog = 255;
        if (fog < 0)
            fog = 0;
        out.specular = FTOL3(fog) << 24;
    }
    if (semi == -1) {
        SET_TPAGE(poly->Tpage);
        fr::drawScreen(fr::Primitive::Fan, projected, count);
        return;
    }
    for (int triangle = 1; triangle < count - 1; ++triangle) {
        VERTEX_TEX1* vert;
        if (!SEMI_POLY_FREE())
            return;
        SEMI_POLY_SETUP(vert, fogEnabled, 3, poly->Tpage, TRUE, semi);
        int indices[] = {0, triangle, triangle + 1};
        for (int j = 0; j < 3; ++j)
            vert[j] = projected[indices[j]];
    }
}

void DrawFacingPolyRot(FrVector3* pos, FrMatrix3* mat, FACING_POLY* poly, long semi, float zbias) {
    FrVector3 trans;
    FrMatrix3 facing, viewFacing, rotation;
    RotTransVector(&ViewMatrixScaled, &ViewTransScaled, pos, &trans);
    BuildLookMatrixForward(pos, &ViewCameraPos, &facing);
    MulMatrix(&ViewMatrixScaled, &facing, &viewFacing);
    MulMatrix(&viewFacing, mat, &rotation);
    FrVector3 corners[] = {{{-poly->Xsize, -poly->Ysize, 0}},
                           {{poly->Xsize, -poly->Ysize, 0}},
                           {{poly->Xsize, poly->Ysize, 0}},
                           {{-poly->Xsize, poly->Ysize, 0}}};
    FrDrawClippedEffectQuad(corners, &rotation, &trans, poly, semi, zbias, TRUE);
}

void DrawFacingPolyMirror(FrVector3* pos, FACING_POLY* poly, long semi, float zbias) {
    float screen[4];
    float xadd, yadd;
    float z, fog, mirrorfog;
    VERTEX_TEX1* vert;
    float mirroradd, mirrory;

    // draw original

    DrawFacingPoly(pos, poly, semi, zbias);

    // reflect?

    if (!RenderSettings.Mirror)
        return;

    if (!GetMirrorPlane(pos))
        return;

    if (ViewCameraPos.v[Y] >= MirrorHeight)
        return;

    mirroradd = MirrorHeight - pos->v[Y];
    if (mirroradd <= -MIRROR_OVERLAP_TOL)
        return;

    // yep

    mirrory = MirrorHeight + mirroradd;

    // get screen coors

    z = pos->v[X] * ViewMatrixScaled.m[RZ] + mirrory * ViewMatrixScaled.m[UZ] +
        pos->v[Z] * ViewMatrixScaled.m[LZ] + ViewTransScaled.v[Z];
    if (z < RenderSettings.NearClip || z >= RenderSettings.FarClip)
        return;

    screen[0] = (pos->v[X] * ViewMatrixScaled.m[RX] + mirrory * ViewMatrixScaled.m[UX] +
                 pos->v[Z] * ViewMatrixScaled.m[LX] + ViewTransScaled.v[X]) /
                    z +
                RenderSettings.GeomCentreX;
    screen[1] = (pos->v[X] * ViewMatrixScaled.m[RY] + mirrory * ViewMatrixScaled.m[UY] +
                 pos->v[Z] * ViewMatrixScaled.m[LY] + ViewTransScaled.v[Y]) /
                    z +
                RenderSettings.GeomCentreY;

    screen[3] = 1 / z;
    screen[2] = GET_ZBUFFER(z + zbias);

    // get verts

    if (semi == -1) {
        vert = DrawVertsTEX1;
    } else {
        if (!SEMI_POLY_FREE())
            return;
        SEMI_POLY_SETUP(vert, TRUE, 4, poly->Tpage, TRUE, semi);
    }

    // get xy adds

    xadd = (poly->Xsize * RenderSettings.MatScaleX) / z;
    yadd = (poly->Ysize * RenderSettings.MatScaleY) / z;

    // build 4 from one

    vert[0].sx = vert[3].sx = screen[0] - xadd;
    vert[1].sx = vert[2].sx = screen[0] + xadd;

    vert[0].sy = vert[1].sy = screen[1] + yadd;
    vert[2].sy = vert[3].sy = screen[1] - yadd;

    vert[0].sz = vert[1].sz = vert[2].sz = vert[3].sz = screen[2];
    vert[0].rhw = vert[1].rhw = vert[2].rhw = vert[3].rhw = screen[3];

    // set RGB's

    vert[0].color = vert[1].color = vert[2].color = vert[3].color = poly->RGB;

    // set UV's

    vert[0].tu = vert[3].tu = poly->U;
    vert[1].tu = vert[2].tu = poly->U + poly->Usize;

    vert[0].tv = vert[1].tv = poly->V;
    vert[2].tv = vert[3].tv = poly->V + poly->Vsize;

    // set fog

    mirrorfog = GET_MIRROR_FOG(mirroradd);
    if (mirrorfog < 0)
        mirrorfog = 0;

    fog = (RenderSettings.FarClip - z) * RenderSettings.FogMul;
    if (fog > 255)
        fog = 255;
    fog -= mirrorfog;
    if (fog < 0)
        fog = 0;
    vert[0].specular = vert[1].specular = vert[2].specular = vert[3].specular = FTOL3(fog) << 24;

    // draw

    if (semi == -1) {
        SET_TPAGE(poly->Tpage);
        fr::drawScreen(fr::Primitive::Fan, vert, 4);
    }
}
void DrawFacingPoly(FrVector3* pos, FACING_POLY* poly, long semi, float zbias) {
    float screen[4];
    float xadd, yadd;
    float z, fog;
    VERTEX_TEX1* vert;

    // get screen coors

    z = pos->v[X] * ViewMatrixScaled.m[RZ] + pos->v[Y] * ViewMatrixScaled.m[UZ] +
        pos->v[Z] * ViewMatrixScaled.m[LZ] + ViewTransScaled.v[Z];
    if (z < RenderSettings.NearClip || z >= RenderSettings.FarClip)
        return;

    screen[0] = (pos->v[X] * ViewMatrixScaled.m[RX] + pos->v[Y] * ViewMatrixScaled.m[UX] +
                 pos->v[Z] * ViewMatrixScaled.m[LX] + ViewTransScaled.v[X]) /
                    z +
                RenderSettings.GeomCentreX;
    screen[1] = (pos->v[X] * ViewMatrixScaled.m[RY] + pos->v[Y] * ViewMatrixScaled.m[UY] +
                 pos->v[Z] * ViewMatrixScaled.m[LY] + ViewTransScaled.v[Y]) /
                    z +
                RenderSettings.GeomCentreY;

    screen[3] = 1 / z;
    screen[2] = GET_ZBUFFER(z + zbias);

    // get verts

    if (semi == -1) {
        vert = DrawVertsTEX1;
    } else {
        if (!SEMI_POLY_FREE())
            return;
        SEMI_POLY_SETUP(vert, TRUE, 4, poly->Tpage, TRUE, semi);
    }

    // get xy adds

    xadd = (poly->Xsize * RenderSettings.MatScaleX) / z;
    yadd = (poly->Ysize * RenderSettings.MatScaleY) / z;

    // build 4 from one

    vert[0].sx = vert[3].sx = screen[0] - xadd;
    vert[1].sx = vert[2].sx = screen[0] + xadd;

    vert[0].sy = vert[1].sy = screen[1] - yadd;
    vert[2].sy = vert[3].sy = screen[1] + yadd;

    vert[0].sz = vert[1].sz = vert[2].sz = vert[3].sz = screen[2];
    vert[0].rhw = vert[1].rhw = vert[2].rhw = vert[3].rhw = screen[3];

    // set RGB's

    vert[0].color = vert[1].color = vert[2].color = vert[3].color = poly->RGB;

    // set UV's

    vert[0].tu = vert[3].tu = poly->U;
    vert[1].tu = vert[2].tu = poly->U + poly->Usize;

    vert[0].tv = vert[1].tv = poly->V;
    vert[2].tv = vert[3].tv = poly->V + poly->Vsize;

    // set fog

    fog = (RenderSettings.FarClip - z) * RenderSettings.FogMul;
    if (fog > 255)
        fog = 255;
    else if (fog < 0)
        fog = 0;
    vert[0].specular = vert[1].specular = vert[2].specular = vert[3].specular = FTOL3(fog) << 24;

    // draw

    if (semi == -1) {
        SET_TPAGE(poly->Tpage);
        fr::drawScreen(fr::Primitive::Fan, vert, 4);
    }
}
void DrawAllPickups() {
    int iPickup;

    for (iPickup = 0; iPickup < MAX_PICKUPS; iPickup++) {
        if (PickupArray[iPickup].Mode != PICKUP_STATE_FREE) {
            RenderPickup(&PickupArray[iPickup]);
        }
    }
}
void RenderPickup(PICKUP* pickup) {
    FrUnmirrorModelScope unmirror(&pickup->WMatrix, &pickup->Pos);
    long col, i, alpha;
    MODEL* model = &LevelModel[pickup->DefaultModel].Model;
    FACING_POLY poly;
    FrMatrix3 mat;
    REAL size;

    // Overall BBox
    if (CAR_DrawCarBBoxes) {
        DrawBoundingBox(pickup->BBox.XMin, pickup->BBox.XMax, pickup->BBox.YMin, pickup->BBox.YMax,
                        pickup->BBox.ZMin, pickup->BBox.ZMax, 0x33ff0000, 0x3300ff00, 0x330000ff, 0x33ff0000,
                        0x3300ff00, 0x330000ff);
    }

    // act on mode

    switch (pickup->Mode) {

            // waiting to gen

        case PICKUP_STATE_GENERATING:
            return;

            // waiting to be picked up

        case PICKUP_STATE_ACTIVE:

            // draw model?

            if (pickup->Timer > 0.5f) {
                if (model->PolyPtr->Type & POLY_SEMITRANS) {
                    for (i = 0; i < model->PolyNum; i++) {
                        model->PolyPtr[i].Type &= ~POLY_SEMITRANS;
                    }
                }

                if (pickup->DefaultModel != -1)
                    pickup->RenderFlags.visible |= RenderObjectModel(
                        &pickup->WMatrix, &pickup->Pos, &LevelModel[pickup->DefaultModel].Model,
                        pickup->EnvRGB, pickup->EnvOffsetX, pickup->EnvOffsetY, pickup->EnvScale,
                        pickup->RenderFlags, TRUE);
            }

            // draw 'generation'

            if (pickup->Timer < 0.75f) {
                FTOL((float)sin(pickup->Timer * 4.0f / 3.0f * PI) * 255.0f, col);

                size = (float)sin(pickup->Timer * 4.0f / 3.0f * PI) * 64.0f + 32;

                poly.Xsize = poly.Ysize = size;

                poly.Usize = poly.Vsize = 64.0f / 256.0f;
                poly.Tpage = TPAGE_FX1;

                poly.U = 193.0f / 256.0f;
                poly.V = 64.0f / 256.0f;
                poly.RGB = (col >> 1) | (col << 8) | (col << 16);

                RotMatrixZ(&mat, pickup->Timer / 4.0f);
                DrawFacingPolyRotMirror(&pickup->Pos, &mat, &poly, 1, -256);

                RotMatrixZ(&mat, pickup->Timer / 2.0f + 0.5f);
                DrawFacingPolyRotMirror(&pickup->Pos, &mat, &poly, 1, -256);

                poly.U = 128.0f / 256.0f;
                poly.V = 0.0f / 256.0f;
                poly.RGB = (col) | (col << 8) | (col << 16);

                RotMatrixZ(&mat, 0.0f);
                DrawFacingPolyRotMirror(&pickup->Pos, &mat, &poly, 1, -256);
            }

            break;

            // disappearing

        case PICKUP_STATE_DYING:

            // set alpha

            FTOL(-pickup->Timer * 255.0f + 255.0f, alpha);

            for (i = 0; i < model->PolyNum; i++) {
                model->PolyPtr[i].Type |= POLY_SEMITRANS;
                model->PolyRGB[i].rgb[0].a = (unsigned char)alpha;
                model->PolyRGB[i].rgb[1].a = (unsigned char)alpha;
                model->PolyRGB[i].rgb[2].a = (unsigned char)alpha;
                model->PolyRGB[i].rgb[3].a = (unsigned char)alpha;
            }

            // draw model

            if (pickup->DefaultModel != -1)
                pickup->RenderFlags.visible |= RenderObjectModel(
                    &pickup->WMatrix, &pickup->Pos, &LevelModel[pickup->DefaultModel].Model, pickup->EnvRGB,
                    pickup->EnvOffsetX, pickup->EnvOffsetY, pickup->EnvScale, pickup->RenderFlags, TRUE);

            break;

        default:
            break;
    }
}
void ResetOilSlickList(void) {
    OilSlickCount = 0;
}

WORLD_MESH_FX WorldMeshFx[MAX_WORLD_MESH_FX];
MODEL_MESH_FX ModelMeshFx[MAX_MODEL_MESH_FX];
long WorldMeshFxCount, ModelMeshFxCount;
static long JumpSparkTime, JumpSparkOff, JumpSparkSinTime;
static float JumpSparkSinDiv;
MODEL* ModelMeshModel;
FrMatrix3* ModelMeshMat;
FrVector3* ModelMeshPos;
short* ModelMeshFlag;
void DrawJumpSpark(FrVector3* v1, FrVector3* v2, FrVector3* dir1, FrVector3* dir2, long tex) {
    long i, steps, offset;
    FrVector3 delta, pos, vec, svec;
    REAL len, fsteps, mul, dx1, dy1, dx2, dy2, s, sadd, smul, tu, tv;
    REAL dx[JUMPSPARK_STEP_MAX], dy[JUMPSPARK_STEP_MAX];
    VERTEX_TEX0 points[JUMPSPARK_STEP_MAX + 1];
    VERTEX_TEX1* verts;
    long rgb, sparkSize;
    REAL scale;
    FrVector3 bezier[4];
    REAL t, Dt;
    REAL t0, t1, t2, t3, a, b;

    // get tu / tv

    if (!tex) {
        tu = 216.0f;
        tv = 33.0f;
    } else {
        tu = 209.0f;
        tv = 33.0f;
    }

    // calc steps

    SubVector(v2, v1, &delta);
    len = Length(&delta);
    fsteps = len / JUMPSPARK_STEP_LEN;
    if (fsteps > JUMPSPARK_STEP_MAX)
        fsteps = JUMPSPARK_STEP_MAX;

    FTOL(fsteps, steps);
    fsteps = (float)steps;

    // build screen xyz's

    CopyVec(v1, &pos);
    mul = 1.0f / fsteps;
    VecMulScalar(&delta, mul);

    i = TIME2MS(TimerCurrent) / 20;
    if (i != JumpSparkTime) {
        JumpSparkTime = i;
        JumpSparkOff = rand() % JUMPSPARK_OFFSET_NUM;
    }

    offset = JumpSparkOff;

    CrossProduct(&delta, &ViewCameraMatrix.mv[U], &vec);
    CrossProduct(&vec, &delta, &svec);
    NormalizeVector(&svec);

    s = (float)TIME2MS(TimerCurrent) / 100.0f;

    i = TIME2MS(TimerCurrent) / 500;
    if (i != JumpSparkSinTime) {
        JumpSparkSinTime = i;
        JumpSparkSinDiv = frand(6.0f) + 9.0f;
    }
    sadd = len / fsteps / JumpSparkSinDiv;

    smul = (float)sin((float)TIME2MS(TimerCurrent) / 300.0f) + 3.0f;

    // Create Bezier Curve
    CopyVec(v1, &bezier[0]);
    CopyVec(v2, &bezier[3]);
    CopyVec(v1, &bezier[1]);
    CopyVec(v2, &bezier[2]);
    VecPlusEqVec(&bezier[1], dir1);
    VecPlusEqVec(&bezier[2], dir2);

    offset = JumpSparkOff;

    sparkSize = rand() & 7;
    if (!sparkSize)
        scale = frand(2.0f) + 3.0f;
    else
        scale = frand(4.0f) + 6.0f;

    Dt = Real(1.0) / fsteps;
    for (i = 0, t = 0; i < steps + 1; i++, t += Dt) {
        BEZIER_SETUP(t, t0, t1, t2, t3, a, b);

        BEZIER_INTERP(&vec, &bezier[0], &bezier[1], &bezier[2], &bezier[3], t0, t1, t2, t3);

        vec.v[X] += JumpSparkOffset[offset].v[X] * scale;
        vec.v[Y] += JumpSparkOffset[offset].v[Y] * scale;
        vec.v[Z] += JumpSparkOffset[offset].v[Z] * scale;
        mul = (float)sin(s) * smul;
        VecPlusEqScalarVec(&vec, mul, &svec);

        offset++;
        offset %= JUMPSPARK_OFFSET_NUM;

        RotTransPersVector(&ViewMatrixScaled, &ViewTransScaled, &vec, (float*)&points[i]);
    }

    // calc delta's for each step

    for (i = 0; i < steps; i++) {
        dx1 = points[i + 1].sx - points[i].sx;
        dy1 = points[i + 1].sy - points[i].sy;
        mul = 4.0f / (float)sqrt(dx1 * dx1 + dy1 * dy1) * points[i].rhw * RenderSettings.GeomPers;
        dy[i] = dx1 * mul * RenderSettings.GeomScaleX;
        dx[i] = -dy1 * mul * RenderSettings.GeomScaleY;
    }

    // create each poly

    i = (rand() & 255) | 31;
    rgb = i | (i << 8) | (i << 16);

    if (!sparkSize)
        scale = frand(5.0f) + 10.0f;
    else
        scale = frand(4.0f) + 2.0f;

    for (i = 0; i < steps; i++) {

        // get semi slot

        if (!SEMI_POLY_FREE())
            return;
        SEMI_POLY_SETUP_ZBIAS(verts, FALSE, 4, TPAGE_FX1, TRUE, 1, -128.0f);

        // calc dx1, dy1

        if (!i) {
            dx1 = dx[i] * 0.75f;
            dy1 = dy[i] * 0.75f;
        } else {
            dx1 = dx2;
            dy1 = dy2;
        }

        // calc dx2, dy2

        if (i == steps - 1) {
            dx2 = dx[i] * 0.75f;
            dy2 = dy[i] * 0.75f;
        } else {
            dx2 = dx[i] + dx[i + 1];
            dy2 = dy[i] + dy[i + 1];
            //          mul = 4.0f / (float)sqrt(dx2 * dx2 + dy2 * dy2) * points[i + 1].rhw *
            //          RenderSettings.GeomPers;
            mul = scale / (float)sqrt(dx2 * dx2 + dy2 * dy2) * points[i + 1].rhw * RenderSettings.GeomPers;
            dx2 *= mul * RenderSettings.GeomScaleX;
            dy2 *= mul * RenderSettings.GeomScaleY;
        }

        // build poly

        verts[0].sx = points[i].sx - dx1;
        verts[0].sy = points[i].sy - dy1;

        verts[1].sx = points[i + 1].sx - dx2;
        verts[1].sy = points[i + 1].sy - dy2;

        verts[2].sx = points[i + 1].sx + dx2;
        verts[2].sy = points[i + 1].sy + dy2;

        verts[3].sx = points[i].sx + dx1;
        verts[3].sy = points[i].sy + dy1;

        verts[0].sz = verts[3].sz = points[i].sz;
        verts[1].sz = verts[2].sz = points[i + 1].sz;
        verts[0].rhw = verts[3].rhw = points[i].rhw;
        verts[1].rhw = verts[2].rhw = points[i + 1].rhw;

        verts[0].tu = verts[3].tu = tu / 256.0f;
        verts[1].tu = verts[2].tu = (tu + 6.0f) / 256.0f;
        verts[0].tv = verts[1].tv = tv / 256.0f;
        verts[2].tv = verts[3].tv = (tv + 14.0f) / 256.0f;

        if (i == 0) {
            verts[0].color = verts[3].color = 0x000000;
            verts[1].color = verts[2].color = rgb;
        } else if (i == steps - 1) {
            verts[1].color = verts[2].color = 0x000000;
            verts[0].color = verts[3].color = rgb;
        } else
            verts[0].color = verts[1].color = verts[2].color = verts[3].color = rgb;
    }

    // draw 'end' flares
}
void DrawJumpSpark2(FrVector3* v1, FrVector3* v2) {
    long i, steps, offset;
    FrVector3 delta, pos, vec, start, end, svec;
    REAL len, fsteps, mul, dx1, dy1, dx2, dy2, s, sadd, smul;
    REAL dx[JUMPSPARK_STEP_MAX], dy[JUMPSPARK_STEP_MAX];
    VERTEX_TEX0 points[JUMPSPARK_STEP_MAX + 1];
    VERTEX_TEX1* verts;

    // calc steps

    SubVector(v2, v1, &delta);
    len = Length(&delta);
    fsteps = len / JUMPSPARK_STEP_LEN;
    if (fsteps > JUMPSPARK_STEP_MAX)
        fsteps = JUMPSPARK_STEP_MAX;

    FTOL(fsteps, steps);
    fsteps = (float)steps;

    // build screen xyz's

    CopyVec(v1, &pos);
    mul = 1.0f / fsteps;
    VecMulScalar(&delta, mul);

    i = TIME2MS(TimerCurrent) / 20;
    if (i != JumpSparkTime) {
        JumpSparkTime = i;
        JumpSparkOff = rand() % JUMPSPARK_OFFSET_NUM;
    }

    offset = JumpSparkOff;

    CrossProduct(&delta, &ViewCameraMatrix.mv[U], &vec);
    CrossProduct(&vec, &delta, &svec);
    NormalizeVector(&svec);

    s = (float)TIME2MS(TimerCurrent) / 100.0f;

    i = TIME2MS(TimerCurrent) / 500;
    if (i != JumpSparkSinTime) {
        JumpSparkSinTime = i;
        JumpSparkSinDiv = frand(6.0f) + 9.0f;
    }
    sadd = len / fsteps / JumpSparkSinDiv;

    smul = (float)sin((float)TIME2MS(TimerCurrent) / 300.0f) + 3.0f;

    for (i = 0; i < steps + 1; i++) {
        CopyVec(&pos, &vec);

        //      if (i && i < steps)
        {
            vec.v[X] += JumpSparkOffset[offset].v[X];
            vec.v[Y] += JumpSparkOffset[offset].v[Y];
            vec.v[Z] += JumpSparkOffset[offset].v[Z];

            mul = (float)sin(s) * smul;
            VecPlusEqScalarVec(&vec, mul, &svec);
        }

        if (!i)
            CopyVec(&vec, &start)

                if (i == steps) CopyVec(&vec, &end)

                    RotTransPersVector(&ViewMatrixScaled, &ViewTransScaled, &vec, (float*)&points[i]);
        AddVector(&pos, &delta, &pos);

        offset++;
        offset %= JUMPSPARK_OFFSET_NUM;

        s += sadd;
    }

    // calc delta's for each step

    for (i = 0; i < steps; i++) {
        dx1 = points[i + 1].sx - points[i].sx;
        dy1 = points[i + 1].sy - points[i].sy;
        mul = 4.0f / (float)sqrt(dx1 * dx1 + dy1 * dy1) * points[i].rhw * RenderSettings.GeomPers;
        dy[i] = dx1 * mul * RenderSettings.GeomScaleX;
        dx[i] = -dy1 * mul * RenderSettings.GeomScaleY;
    }

    // create each poly

    for (i = 0; i < steps; i++) {

        // get semi slot

        if (!SEMI_POLY_FREE())
            return;
        SEMI_POLY_SETUP_ZBIAS(verts, FALSE, 4, TPAGE_FX1, TRUE, 1, -128.0f);

        // calc dx1, dy1

        if (!i) {
            dx1 = 0;
            dy1 = 0;
        } else {
            dx1 = dx2;
            dy1 = dy2;
        }

        // calc dx2, dy2

        if (i == steps - 1) {
            dx2 = 0;
            dy2 = 0;
        } else {
            dx2 = dx[i] + dx[i + 1];
            dy2 = dy[i] + dy[i + 1];
            mul = 4.0f / (float)sqrt(dx2 * dx2 + dy2 * dy2) * points[i + 1].rhw * RenderSettings.GeomPers;
            dx2 *= mul * RenderSettings.GeomScaleX;
            dy2 *= mul * RenderSettings.GeomScaleY;
        }

        // build poly

        verts[0].sx = points[i].sx - dx1;
        verts[0].sy = points[i].sy - dy1;

        verts[1].sx = points[i + 1].sx - dx2;
        verts[1].sy = points[i + 1].sy - dy2;

        verts[2].sx = points[i + 1].sx + dx2;
        verts[2].sy = points[i + 1].sy + dy2;

        verts[3].sx = points[i].sx + dx1;
        verts[3].sy = points[i].sy + dy1;

        verts[0].sz = verts[3].sz = points[i].sz;
        verts[1].sz = verts[2].sz = points[i + 1].sz;
        verts[0].rhw = verts[3].rhw = points[i].rhw;
        verts[1].rhw = verts[2].rhw = points[i + 1].rhw;

        verts[0].tu = verts[3].tu = 216.0f / 256.0f;
        verts[1].tu = verts[2].tu = 223.0f / 256.0f;
        verts[0].tv = verts[1].tv = 33.0f / 256.0f;
        verts[2].tv = verts[3].tv = 47.0f / 256.0f;

        verts[0].color = verts[1].color = verts[2].color = verts[3].color = 0xffffff;
    }
}
void AddWorldMeshFx(void (*checker)(void* data), void* data) {

    // quit if full

    if (WorldMeshFxCount >= MAX_WORLD_MESH_FX)
        return;

    // add

    WorldMeshFx[WorldMeshFxCount].Checker = checker;
    WorldMeshFx[WorldMeshFxCount].Data = data;
    WorldMeshFxCount++;
}
void AddModelMeshFx(void (*checker)(void* data), void* data) {

    // quit if full

    if (ModelMeshFxCount >= MAX_MODEL_MESH_FX)
        return;

    // add

    ModelMeshFx[ModelMeshFxCount].Checker = checker;
    ModelMeshFx[ModelMeshFxCount].Data = data;
    ModelMeshFxCount++;
}
void SetModelFrames(MODEL* model, char** files, long count) {
    long i, j;
    FILE* fp;
    MODEL_HEADER mh;
    MODEL_POLY_LOAD mpl;
    MODEL_VERTEX_LOAD mvl;
    MODEL_VERTEX_MORPH* mvm;
    char buf[128];

    // alloc morph ram

    model->VertPtrMorph = (MODEL_VERTEX_MORPH*)malloc(sizeof(MODEL_VERTEX_MORPH) * model->VertNum * count);
    if (!model->VertPtrMorph)
        return;

    // load in each frame

    for (i = 0; i < count; i++) {
        fp = fopen(files[i], "rb");
        if (fp == NULL) {
            sprintf(buf, "Can't load morph frame %s", files[i]);
            DumpMessage("ERROR", buf);
            continue;
        }

        // read header

        fread(&mh, sizeof(mh), 1, fp);

        // skip polys

        for (j = 0; j < mh.PolyNum; j++)
            fread(&mpl, sizeof(mpl), 1, fp);

        // load verts

        mvm = &model->VertPtrMorph[model->VertNum * i];

        for (j = 0; j < model->VertNum; j++) {
            fread(&mvl, sizeof(mvl), 1, fp);

            mvm[j].x = mvl.x;
            mvm[j].y = mvl.y;
            mvm[j].z = mvl.z;

            mvm[j].nx = mvl.nx;
            mvm[j].ny = mvl.ny;
            mvm[j].nz = mvl.nz;
        }

        // close file

        fclose(fp);
    }
}
void SetModelMorph(MODEL* m, long frame1, long frame2, float time) {
    long i;
    MODEL_VERTEX* mv;
    MODEL_VERTEX_MORPH *v1, *v2;

    // quit if no morph frames

    if (!m->VertPtrMorph)
        return;

    // loop thru each vert

    v1 = &m->VertPtrMorph[m->VertNum * frame1];
    v2 = &m->VertPtrMorph[m->VertNum * frame2];
    mv = m->VertPtr;

    if (time == 0.0f) {
        for (i = m->VertNum; i; i--, v1++, v2++, mv++) {
            mv->x = v1->x;
            mv->y = v1->y;
            mv->z = v1->z;

            mv->nx = v1->nx;
            mv->ny = v1->ny;
            mv->nz = v1->nz;
        }
    }

    else {
        for (i = m->VertNum; i; i--, v1++, v2++, mv++) {
            mv->x = v1->x + (v2->x - v1->x) * time;
            mv->y = v1->y + (v2->y - v1->y) * time;
            mv->z = v1->z + (v2->z - v1->z) * time;

            mv->nx = v1->nx + (v2->nx - v1->nx) * time;
            mv->ny = v1->ny + (v2->ny - v1->ny) * time;
            mv->nz = v1->nz + (v2->nz - v1->nz) * time;

            NormalizeVector((FrVector3*)&mv->nx);
        }
    }
}
void CheckModelMeshFx(MODEL* model, FrMatrix3* mat, FrVector3* pos, short* flag) {
    long i;

    // set checker params

    ModelMeshModel = model;
    ModelMeshMat = mat;
    ModelMeshPos = pos;
    ModelMeshFlag = flag;

    // loop thru all

    for (i = 0; i < ModelMeshFxCount; i++)
        ModelMeshFx[i].Checker(ModelMeshFx[i].Data);
}
void ResetMeshFxList(void) {
    WorldMeshFxCount = 0;
    ModelMeshFxCount = 0;
}
void DrawHorizontalPoly(FrVector3* pos, FACING_POLY* fpoly, long semi, float zbias) {

    /*DRAW_3D_POLY *poly;


    poly = Get3dPoly();
    if (poly == NULL) return;

    poly->VertNum = 4;
    poly->Tpage = fpoly->Tpage;
    poly->Fog = FALSE;
    poly->SemiType = 0;

    poly->Verts[0].color = fpoly->RGB;
    poly->Verts[1].color = fpoly->RGB;
    poly->Verts[2].color = fpoly->RGB;
    poly->Verts[3].color = fpoly->RGB;

    poly->Verts[0].tu = fpoly->U;
    poly->Verts[0].tv = fpoly->V;
    poly->Verts[1].tu = fpoly->U + fpoly->Usize;
    poly->Verts[1].tv = fpoly->V;
    poly->Verts[2].tu = fpoly->U + fpoly->Usize;
    poly->Verts[2].tv = fpoly->V + fpoly->Vsize;
    poly->Verts[3].tu = fpoly->U;
    poly->Verts[3].tv = fpoly->V + fpoly->Vsize;

    poly->Pos[0].v[X] = poly->Pos[3].v[X] = pos->v[X] - fpoly->Xsize / 2;
    poly->Pos[1].v[X] = poly->Pos[2].v[X] = pos->v[X] + fpoly->Xsize / 2;

    poly->Pos[0].v[Y] = poly->Pos[1].v[Y] = pos->v[Y];

    poly->Pos[0].v[Z] = poly->Pos[1].v[Z] = pos->v[Z] + fpoly->Ysize / 2;
    poly->Pos[2].v[Z] = poly->Pos[3].v[Z] = pos->v[Z] - fpoly->Ysize / 2;
    */

    VERTEX_TEX1* vert;
    FrVector3 vertpos[4];

    vertpos[0].v[X] = vertpos[3].v[X] = pos->v[X] - fpoly->Xsize / 2;
    vertpos[1].v[X] = vertpos[2].v[X] = pos->v[X] + fpoly->Xsize / 2;

    vertpos[0].v[Y] = vertpos[1].v[Y] = pos->v[Y];

    vertpos[0].v[Z] = vertpos[1].v[Z] = pos->v[Z] + fpoly->Ysize / 2;
    vertpos[2].v[Z] = vertpos[3].v[Z] = pos->v[Z] - fpoly->Ysize / 2;

    vert = DrawVertsTEX1;

    RotTransPersVector(&ViewMatrixScaled, &ViewTransScaled, &vertpos[0], (REAL*)&vert[0].sx);
    RotTransPersVector(&ViewMatrixScaled, &ViewTransScaled, &vertpos[1], (REAL*)&vert[1].sx);
    RotTransPersVector(&ViewMatrixScaled, &ViewTransScaled, &vertpos[2], (REAL*)&vert[2].sx);
    RotTransPersVector(&ViewMatrixScaled, &ViewTransScaled, &vertpos[3], (REAL*)&vert[3].sx);

    vert[0].color = fpoly->RGB;
    vert[1].color = fpoly->RGB;
    vert[2].color = fpoly->RGB;
    vert[3].color = fpoly->RGB;

    vert[0].tu = fpoly->U;
    vert[0].tv = fpoly->V;
    vert[1].tu = fpoly->U + fpoly->Usize;
    vert[1].tv = fpoly->V;
    vert[2].tu = fpoly->U + fpoly->Usize;
    vert[2].tv = fpoly->V + fpoly->Vsize;
    vert[3].tu = fpoly->U;
    vert[3].tv = fpoly->V + fpoly->Vsize;

    vert[0].specular = vert[1].specular = vert[2].specular = vert[3].specular = 0;

    SET_TPAGE(fpoly->Tpage);
    fr::drawScreen(fr::Primitive::Fan, vert, 4);
}

void SetFogVars(REAL fogstart, REAL vertstart, REAL vertend) {

    // set fog vars

    RenderSettings.FogStart = fogstart;
    RenderSettings.FogDist = RenderSettings.FarClip - RenderSettings.FogStart;
    if (RenderSettings.FogDist <= 0.0f)
        RenderSettings.FogMul = 256.0f, RenderSettings.FogStart += 65535.0f;
    else
        RenderSettings.FogMul = 256.0f / RenderSettings.FogDist;

    RenderSettings.VertFogStart = vertstart;
    RenderSettings.VertFogEnd = vertend;
    if (RenderSettings.VertFogStart == RenderSettings.VertFogEnd)
        RenderSettings.VertFogMul = 0;
    else
        RenderSettings.VertFogMul = 256.0f / (RenderSettings.VertFogEnd - RenderSettings.VertFogStart);
    if (RenderSettings.VertFogMul)
        RenderSettings.FogStart = 0.0f;
}

void FrTestEffectClipping() {
    const long savedCount = SemiCount;
    SemiCount = 0;
    FACING_POLY poly = {};
    poly.Usize = poly.Vsize = 1;
    poly.RGB = 0xffffff;
    poly.Tpage = TPAGE_FX1;
    float nearZ = RenderSettings.NearClip;
    FrVector3 corners[] = {
        {{-10, -10, nearZ * .5f}}, {{10, -10, nearZ * 2}}, {{10, 10, nearZ * 2}}, {{-10, 10, nearZ * 2}}};
    FrDrawClippedEffectQuad(corners, &IdentityMatrix, &ZeroVector, &poly, 1, 0, FALSE);
    if (SemiCount != 3)
        throw std::runtime_error("Near-clipped effect did not retain visible pentagon");
    for (int i = 0; i < SemiCount; ++i)
        for (int j = 0; j < 3; ++j) {
            auto& v = SemiPoly[i].Verts[j];
            if (!std::isfinite(v.sx) || !std::isfinite(v.sy) || v.rhw > 1 / nearZ + .0001f || v.rhw <= 0 ||
                v.tu < 0 || v.tu > 1 || v.tv < 0 || v.tv > 1)
                throw std::runtime_error("Invalid clipped effect projection or UV");
        }
    SemiCount = 0;
    for (auto& v : corners)
        v.v[Z] = -10;
    FrDrawClippedEffectQuad(corners, &IdentityMatrix, &ZeroVector, &poly, 1, 0, FALSE);
    if (SemiCount)
        throw std::runtime_error("Behind-camera effect was projected");
    // Exercise the no-clipping fast path and shared fan corners explicitly.
    const float z = (RenderSettings.NearClip + RenderSettings.FarClip) * .5f;
    for (auto& v : corners)
        v.v[Z] = z;
    FrDrawClippedEffectQuad(corners, &IdentityMatrix, &ZeroVector, &poly, 1, 0, FALSE);
    if (SemiCount != 2)
        throw std::runtime_error("Unclipped effect lost its quad topology");
    const int fan[] = {0, 1, 2, 0, 2, 3};
    for (int i = 0; i < 6; ++i) {
        const auto& vertex = SemiPoly[i / 3].Verts[i % 3];
        const auto& corner = corners[fan[i]];
        if (vertex.sx != corner.v[X] / z + RenderSettings.GeomCentreX ||
            vertex.sy != corner.v[Y] / z + RenderSettings.GeomCentreY || vertex.rhw != 1 / z)
            throw std::runtime_error("Effect fan projection changed shared corners");
    }
    SemiCount = 0;
    corners[0].v[Z] = RenderSettings.FarClip * 2;
    FrDrawClippedEffectQuad(corners, &IdentityMatrix, &ZeroVector, &poly, 1, 0, FALSE);
    if (SemiCount != 3)
        throw std::runtime_error("Far-clipped effect did not retain visible pentagon");
    SemiCount = 0;
    for (auto& v : corners)
        v.v[Z] = RenderSettings.FarClip * 2;
    FrDrawClippedEffectQuad(corners, &IdentityMatrix, &ZeroVector, &poly, 1, 0, FALSE);
    if (SemiCount)
        throw std::runtime_error("Beyond-far-plane effect was projected");
    SemiCount = savedCount;
    puts("PASS effect near/far clipping, shared fan projection, UVs and invisible rejection");
}
