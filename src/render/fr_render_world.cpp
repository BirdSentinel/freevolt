#include <memory>
#include <vector>
#include <stdexcept>
#include <cmath>
//-----------------------------------------------------------------------------
// File: fr_render_world.cpp
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include "system/fr_system_engine.h"
#include "physics/fr_physics_collision.h"
#include "render/fr_render_world.h"
#include "math/fr_math_geometry.h"
#include "system/fr_system_graphics_device.h"
#include "render/fr_render_lighting.h"
#include "system/fr_system_globals.h"
#include "render/fr_render_pipeline.h"
#include "camera/fr_camera_camera.h"
#include "input/fr_input_device.h"
#include "render/fr_render_visibility.h"
#include "level/fr_level_loader.h"
#include "render/fr_render_mirrors.h"
#include "system/fr_system_settings.h"
#include "render/fr_render_hud.h"

// globals

WORLD World;
extern long Wireframe;
short WorldBigCubeCount, WorldCubeCount, WorldPolyCount;
long TexAnimNum;
static std::vector<TEXANIM_HEADER> TexAnim;
static std::vector<std::vector<TEXANIM_FRAME>> TexAnimFrames;

static short WorldFog;
static BUCKET_TEX0 *WorldBucketHeadRGB, *WorldBucketHeadClipRGB;
static BUCKET_TEX1 *WorldBucketHead, *WorldBucketHeadClip;
static BUCKET_ENV *WorldBucketHeadEnv, *WorldBucketHeadEnvClip;
static short WorldEnvMask;

// shell sort gaps

static long ShellGap[] = {13, 4, 1};

// - first pass at world exporting / reloading as compiled resources

//-----------------------------------------------------------------------------
// Name: LoadWorldGPU
// Desc: Loads a world from an FrGraphicsResource.
//-----------------------------------------------------------------------------

//$END_ADDITION

//////////////////
// load a world //
//////////////////

bool LoadWorld(char* file) {
    FILE* fp;
    WORLD_HEADER wh;
    CUBE_HEADER_LOAD chl;
    BIG_CUBE_HEADER_LOAD bchl;
    WORLD_POLY* mp;
    WORLD_POLY_LOAD mpl;
    WORLD_VERTEX_LOAD mvl;
    WORLD_POLY wp;
    WORLD_VERTEX **vert, **vert2;
    long size, i, j, k, l, idx, a, b, rgb;
    char buf[128];
    float vf, rad, maxrad;

    // open file for reading

    fp = fopen(file, "rb");
    if (!fp) {
        sprintf(buf, "Can't load world file: '%s'", file);
        DumpMessage("ERROR", buf);
        return FALSE;
    }

    std::unique_ptr<FILE, decltype(&fclose)> worldFile(fp, &fclose);

    // get header info, alloc cube header memory

    fread(&wh, sizeof(wh), 1, fp);
    World.CubeNum = wh.CubeNum;
    World.Cube = (CUBE_HEADER*)calloc(World.CubeNum, sizeof(CUBE_HEADER));
    if (!World.Cube) {
        DumpMessage("ERROR", "Can't alloc memory for world cubes!");
        QuitGame();
        return FALSE;
    }

    // loop thru each cube

    maxrad = 0;
    OutOfBoundsBox.XMin = OutOfBoundsBox.YMin = OutOfBoundsBox.ZMin = FLT_MAX;
    OutOfBoundsBox.XMax = OutOfBoundsBox.YMax = OutOfBoundsBox.ZMax = -FLT_MAX;

    for (i = 0; i < World.CubeNum; i++) {

        // read load header

        fread(&chl, sizeof(chl), 1, fp);

        // update out of bounds box

        AddPosRadToBBox(&OutOfBoundsBox, (FrVector3*)&chl.CentreX, chl.Radius + Real(20000));

        // setup header

        World.Cube[i].CentreY = chl.CentreY;
        World.Cube[i].CentreX = chl.CentreX;
        World.Cube[i].CentreZ = chl.CentreZ;
        World.Cube[i].Radius = chl.Radius;
        World.Cube[i].Xmin = chl.Xmin;
        World.Cube[i].Xmax = chl.Xmax;
        World.Cube[i].Ymin = chl.Ymin;
        World.Cube[i].Ymax = chl.Ymax;
        World.Cube[i].Zmin = chl.Zmin;
        World.Cube[i].Zmax = chl.Zmax;

        World.Cube[i].Model.PolyNum = chl.PolyNum;
        World.Cube[i].Model.VertNum = chl.VertNum;

        // alloc memory for polys / verts

        size = sizeof(WORLD_POLY) * World.Cube[i].Model.PolyNum;
        size += sizeof(WORLD_VERTEX) * World.Cube[i].Model.VertNum;

        World.Cube[i].Model.AllocPtr = malloc(size);
        if (World.Cube[i].Model.AllocPtr == NULL) {
            DumpMessage("ERROR", "Can't alloc memory for world mesh!");
            QuitGame();
            return FALSE;
        }
        World.Cube[i].Model.PolyPtr = (WORLD_POLY*)World.Cube[i].Model.AllocPtr;
        World.Cube[i].Model.VertPtr =
            (WORLD_VERTEX*)(World.Cube[i].Model.PolyPtr + World.Cube[i].Model.PolyNum);

        // load polys - count textured / rgb + quads / tris's

        mp = World.Cube[i].Model.PolyPtr;

        World.Cube[i].Model.QuadNumTex = 0;
        World.Cube[i].Model.TriNumTex = 0;
        World.Cube[i].Model.QuadNumRGB = 0;
        World.Cube[i].Model.TriNumRGB = 0;

        for (j = 0; j < World.Cube[i].Model.PolyNum; j++, mp++) {
            fread(&mpl, sizeof(mpl), 1, fp);

            mp->Type = mpl.Type;
            mp->Tpage = mpl.Tpage;

            if (GameSettings.Mirrored) {
                if (mp->Type & POLY_QUAD) {
                    mp->rgb0 = mpl.c3;
                    mp->rgb1 = mpl.c2;
                    mp->rgb2 = mpl.c1;
                    mp->rgb3 = mpl.c0;

                    mp->tu0 = mpl.u3;
                    mp->tv0 = mpl.v3;
                    mp->tu1 = mpl.u2;
                    mp->tv1 = mpl.v2;
                    mp->tu2 = mpl.u1;
                    mp->tv2 = mpl.v1;
                    mp->tu3 = mpl.u0;
                    mp->tv3 = mpl.v0;

                    mp->v0 = World.Cube[i].Model.VertPtr + mpl.vi3;
                    mp->v1 = World.Cube[i].Model.VertPtr + mpl.vi2;
                    mp->v2 = World.Cube[i].Model.VertPtr + mpl.vi1;
                    mp->v3 = World.Cube[i].Model.VertPtr + mpl.vi0;
                } else {
                    mp->rgb0 = mpl.c2;
                    mp->rgb1 = mpl.c1;
                    mp->rgb2 = mpl.c0;

                    mp->tu0 = mpl.u2;
                    mp->tv0 = mpl.v2;
                    mp->tu1 = mpl.u1;
                    mp->tv1 = mpl.v1;
                    mp->tu2 = mpl.u0;
                    mp->tv2 = mpl.v0;

                    mp->v0 = World.Cube[i].Model.VertPtr + mpl.vi2;
                    mp->v1 = World.Cube[i].Model.VertPtr + mpl.vi1;
                    mp->v2 = World.Cube[i].Model.VertPtr + mpl.vi0;
                }
            } else {
                mp->rgb0 = mpl.c0;
                mp->rgb1 = mpl.c1;
                mp->rgb2 = mpl.c2;
                mp->rgb3 = mpl.c3;

                mp->tu0 = mpl.u0;
                mp->tv0 = mpl.v0;
                mp->tu1 = mpl.u1;
                mp->tv1 = mpl.v1;
                mp->tu2 = mpl.u2;
                mp->tv2 = mpl.v2;
                mp->tu3 = mpl.u3;
                mp->tv3 = mpl.v3;

                mp->v0 = World.Cube[i].Model.VertPtr + mpl.vi0;
                mp->v1 = World.Cube[i].Model.VertPtr + mpl.vi1;
                mp->v2 = World.Cube[i].Model.VertPtr + mpl.vi2;
                mp->v3 = World.Cube[i].Model.VertPtr + mpl.vi3;
            }

            ModelChangeGouraud((MODEL_RGB*)&mp->rgb0, CurrentLevelInfo.WorldRGBper);
            ModelChangeGouraud((MODEL_RGB*)&mp->rgb1, CurrentLevelInfo.WorldRGBper);
            ModelChangeGouraud((MODEL_RGB*)&mp->rgb2, CurrentLevelInfo.WorldRGBper);
            ModelChangeGouraud((MODEL_RGB*)&mp->rgb3, CurrentLevelInfo.WorldRGBper);

            if (RenderSettings.Sepia) {
                Grayscale(&mp->rgb0);
                Grayscale(&mp->rgb1);
                Grayscale(&mp->rgb2);
                Grayscale(&mp->rgb3);
            }

            if (mp->Type & POLY_MIRROR) {
                mp->rgb0 |= MirrorAlpha;
                mp->rgb1 |= MirrorAlpha;
                mp->rgb2 |= MirrorAlpha;
                mp->rgb3 |= MirrorAlpha;
            }

            if (mp->Tpage == -1) {
                mp->Tpage = TPAGE_FX1;

                mp->tu0 = 220.0f / 256.0f;
                mp->tv0 = 156.0f / 256.0f;
                mp->tu1 = 228.0f / 256.0f;
                mp->tv1 = 156.5f / 256.0f;
                mp->tu2 = 228.0f / 256.0f;
                mp->tv2 = 164.5f / 256.0f;
                mp->tu3 = 220.0f / 256.0f;
                mp->tv3 = 164.5f / 256.0f;
            }

            if (mp->Tpage != -1) {
                if (mp->Type & POLY_QUAD)
                    World.Cube[i].Model.QuadNumTex++;
                else
                    World.Cube[i].Model.TriNumTex++;
            } else {
                if (mp->Type & POLY_QUAD)
                    World.Cube[i].Model.QuadNumRGB++;
                else
                    World.Cube[i].Model.TriNumRGB++;
            }
        }

        // sort polys into textured / untextured + quads / tri's

        mp = World.Cube[i].Model.PolyPtr;

        j = World.Cube[i].Model.PolyNum;
        if (j > 1) // can only sort a list with more than one entry
        {
            while (--j) // pre-decrement because we only need to scan j - 1 times
            {
                for (k = 0; k < j; k++) {
                    a = mp[k].Type & POLY_QUAD;
                    if (mp[k].Tpage != -1)
                        a += 256;

                    b = mp[k + 1].Type & POLY_QUAD;
                    if (mp[k + 1].Tpage != -1)
                        b += 256;

                    if (b > a) {
                        wp = mp[k];
                        mp[k] = mp[k + 1];
                        mp[k + 1] = wp;
                    }
                }
            }
        }

        // load verts

        for (j = 0; j < World.Cube[i].Model.VertNum; j++) {
            fread(&mvl, sizeof(mvl), 1, fp);

            World.Cube[i].Model.VertPtr[j].x = mvl.x;
            World.Cube[i].Model.VertPtr[j].y = mvl.y;
            World.Cube[i].Model.VertPtr[j].z = mvl.z;

            World.Cube[i].Model.VertPtr[j].nx = mvl.nx;
            World.Cube[i].Model.VertPtr[j].ny = mvl.ny;
            World.Cube[i].Model.VertPtr[j].nz = mvl.nz;

            vf = (mvl.y - RenderSettings.VertFogStart) * RenderSettings.VertFogMul;
            vf -= (float)(rand() & 31);
            if (vf < 0)
                vf = 0;
            if (vf > 255)
                vf = 255;
            (World.Cube[i].Model.VertPtr + j)->VertFog = vf;

            rad = (float)sqrt(mvl.x * mvl.x + mvl.y * mvl.y + mvl.z * mvl.z);
            if (rad > maxrad)
                maxrad = rad;
        }

        // build poly planes

        mp = World.Cube[i].Model.PolyPtr;
        for (j = 0; j < World.Cube[i].Model.PolyNum; j++, mp++) {
            if (GameSettings.Mirrored)
                BuildPlane((FrVector3*)&mp->v2->x, (FrVector3*)&mp->v1->x, (FrVector3*)&mp->v0->x,
                           &mp->Plane);
            else
                BuildPlane((FrVector3*)&mp->v0->x, (FrVector3*)&mp->v1->x, (FrVector3*)&mp->v2->x,
                           &mp->Plane);
        }

        // setup tex anim poly list

        World.Cube[i].Model.AnimPolyNum = 0;
        mp = World.Cube[i].Model.PolyPtr;

        for (j = World.Cube[i].Model.PolyNum; j; j--, mp++)
            if (mp->Type & POLY_TEXANIM) {
                World.Cube[i].Model.AnimPolyNum++;
            }

        if (!World.Cube[i].Model.AnimPolyNum) {
            World.Cube[i].Model.AnimPolyPtr = NULL;
        } else {
            World.Cube[i].Model.AnimPolyPtr =
                (WORLD_ANIM_POLY*)malloc(sizeof(WORLD_ANIM_POLY) * World.Cube[i].Model.AnimPolyNum);
            if (!World.Cube[i].Model.AnimPolyPtr)
                World.Cube[i].Model.AnimPolyNum = 0;
        }

        if (World.Cube[i].Model.AnimPolyNum) {
            mp = World.Cube[i].Model.PolyPtr;
            for (j = 0; j < World.Cube[i].Model.AnimPolyNum; j++) {
                while (!(mp->Type & POLY_TEXANIM))
                    mp++;
                World.Cube[i].Model.AnimPolyPtr[j].Poly = mp;
                World.Cube[i].Model.AnimPolyPtr[j].Anim = NULL; // Bound after reading the animation table.
                mp++;
            }
        }

        // setup env vert list

        World.Cube[i].Model.EnvVertNum = 0;
        World.Cube[i].Model.EnvVertPtr = NULL;

        vert = (WORLD_VERTEX**)malloc(sizeof(WORLD_VERTEX*) * World.Cube[i].Model.VertNum);
        if (vert) {
            mp = World.Cube[i].Model.PolyPtr;

            for (j = 0; j < World.Cube[i].Model.PolyNum; j++)
                if (mp[j].Type & POLY_ENV) {
                    vert2 = &mp[j].v0;
                    for (k = 0; k < 3 + (mp[j].Type & 1); k++) {
                        for (l = 0; l < World.Cube[i].Model.EnvVertNum; l++) {
                            if (vert[l] == vert2[k])
                                break;
                        }
                        if (l == World.Cube[i].Model.EnvVertNum) {
                            vert[l] = vert2[k];
                            World.Cube[i].Model.EnvVertNum++;
                        }
                    }
                }

            if (World.Cube[i].Model.EnvVertNum) {
                World.Cube[i].Model.EnvVertPtr =
                    (WORLD_VERTEX**)malloc(sizeof(WORLD_VERTEX*) * World.Cube[i].Model.EnvVertNum);
                if (!World.Cube[i].Model.EnvVertPtr)
                    World.Cube[i].Model.EnvVertNum = 0;
                else
                    memcpy(World.Cube[i].Model.EnvVertPtr, vert,
                           sizeof(WORLD_VERTEX*) * World.Cube[i].Model.EnvVertNum);
            }

            free(vert);
        }
    }

    // PSX warning

    /*  if (maxrad > 32767)
        {
            sprintf(buf, "'%s' is not PSX friendly by %ld pixels!", file, (long)maxrad - 32767);
            DumpMessage("Warning!", buf);
        }*/

    // get big cube header, alloc big cube header memory

    if (!fread(&wh, sizeof(wh), 1, fp)) {
        DumpMessage("ERROR", "World file has no big cube info!");
        QuitGame();
        return FALSE;
    }

    World.BigCubeNum = wh.CubeNum;
    World.BigCube = (BIG_CUBE_HEADER*)malloc(World.BigCubeNum * sizeof(BIG_CUBE_HEADER));
    if (!World.BigCube) {
        DumpMessage("ERROR", "Can't alloc memory for world big cubes!");
        QuitGame();
        return FALSE;
    }

    // loop thru each big cube

    for (i = 0; i < World.BigCubeNum; i++) {

        // setup header

        fread(&bchl, sizeof(bchl), 1, fp);

        World.BigCube[i].x = bchl.x;
        World.BigCube[i].y = bchl.y;
        World.BigCube[i].z = bchl.z;
        World.BigCube[i].Radius = bchl.Radius;
        World.BigCube[i].CubeNum = bchl.CubeNum;

        // alloc memory for CUBE_HEADER pointers

        World.BigCube[i].Cubes = (CUBE_HEADER**)malloc(sizeof(CUBE_HEADER*) * World.BigCube[i].CubeNum);
        if (!World.BigCube[i].Cubes) {
            DumpMessage("ERROR", "Can't alloc memory for a cube list!");
            return FALSE;
        }

        // setup CUBE_HEADER pointers

        for (j = 0; j < World.BigCube[i].CubeNum; j++) {
            fread(&idx, sizeof(idx), 1, fp);
            World.BigCube[i].Cubes[j] = &World.Cube[idx];
        }
    }

    // alloc sort space

    World.CubeList = (CUBE_HEADER**)malloc(sizeof(CUBE_HEADER*) * World.CubeNum);
    if (!World.CubeList) {
        DumpMessage(NULL, "Can't alloc memory for world cube list!");
        QuitGame();
        return FALSE;
    }

    // get texture anim num

    if (!fread(&TexAnimNum, sizeof(TexAnimNum), 1, fp)) {
        TexAnimNum = 0;
    }

    // load texture anims

    // Bound allocations by the bytes actually remaining in the file.
    const long animStart = ftell(fp);
    fseek(fp, 0, SEEK_END);
    const long animEnd = ftell(fp);
    fseek(fp, animStart, SEEK_SET);
    if (TexAnimNum < 0 || TexAnimNum > (animEnd - animStart) / long(sizeof(long)))
        throw std::runtime_error("Invalid texture animation count");
    TexAnim.clear();
    TexAnimFrames.clear();
    TexAnim.resize(TexAnimNum);
    TexAnimFrames.resize(TexAnimNum);

    for (i = 0; i < TexAnimNum; i++) {
        if (fread(&TexAnim[i].FrameNum, sizeof(long), 1, fp) != 1 || TexAnim[i].FrameNum <= 0 ||
            TexAnim[i].FrameNum > (animEnd - ftell(fp)) / long(sizeof(TEXANIM_FRAME)))
            throw std::runtime_error("Invalid texture animation frame count");
        TexAnimFrames[i].resize(TexAnim[i].FrameNum);
        TexAnim[i].Frame = TexAnimFrames[i].data();
        if (fread(TexAnim[i].Frame, sizeof(TEXANIM_FRAME), TexAnim[i].FrameNum, fp) !=
            size_t(TexAnim[i].FrameNum))
            throw std::runtime_error("Truncated texture animation");
        for (const auto& frame : TexAnimFrames[i])
            if (!std::isfinite(frame.Time) || frame.Time < 0 || frame.Tpage < 0 ||
                frame.Tpage >= TPAGE_WORLD_NUM)
                throw std::runtime_error("Invalid texture animation frame");

        TexAnim[i].FrameTime = 0;
        TexAnim[i].CurrentFrameNum = 0;
        TexAnim[i].CurrentFrame = TexAnim[i].Frame;

        if (GameSettings.Mirrored) {
            for (j = 0; j < TexAnim[i].FrameNum; j++) {
                float f;

                f = TexAnim[i].Frame[j].u0;
                TexAnim[i].Frame[j].u0 = TexAnim[i].Frame[j].u3;
                TexAnim[i].Frame[j].u3 = f;

                f = TexAnim[i].Frame[j].u1;
                TexAnim[i].Frame[j].u1 = TexAnim[i].Frame[j].u2;
                TexAnim[i].Frame[j].u2 = f;

                f = TexAnim[i].Frame[j].v0;
                TexAnim[i].Frame[j].v0 = TexAnim[i].Frame[j].v3;
                TexAnim[i].Frame[j].v3 = f;

                f = TexAnim[i].Frame[j].v1;
                TexAnim[i].Frame[j].v1 = TexAnim[i].Frame[j].v2;
                TexAnim[i].Frame[j].v2 = f;
            }
        }
    }

    // Resolve animation indices only after storage is stable; never form an
    // out-of-bounds pointer from a polygon's page field.
    for (i = 0; i < World.CubeNum; ++i)
        for (j = 0; j < World.Cube[i].Model.AnimPolyNum; ++j) {
            auto& animated = World.Cube[i].Model.AnimPolyPtr[j];
            const int index = animated.Poly->Tpage;
            if (index < 0 || index >= TexAnimNum)
                throw std::runtime_error("Invalid polygon texture animation index");
            animated.Anim = &TexAnim[index];
        }

    // load env rgb's

    for (i = 0; i < World.CubeNum; i++) {
        mp = World.Cube[i].Model.PolyPtr;
        for (j = 0; j < World.Cube[i].Model.PolyNum; j++, mp++)
            if (mp->Type & POLY_ENV) {
                fread(&rgb, sizeof(long), 1, fp);

                mp->v0->EnvRGB = rgb;
                mp->v1->EnvRGB = rgb;
                mp->v2->EnvRGB = rgb;

                if (mp->Type & POLY_QUAD)
                    mp->v3->EnvRGB = rgb;
            }
    }

    // close file

    worldFile.reset();

    // return OK

    return TRUE;
}

//////////////////
// free a world //
//////////////////

void FreeWorld(void) {
    long i;

    for (i = 0; World.Cube && i < World.CubeNum; i++) {
        free(World.Cube[i].Model.AllocPtr);
        free(World.Cube[i].Model.MirrorPolyPtr);
        free(World.Cube[i].Model.AnimPolyPtr);
        free(World.Cube[i].Model.EnvVertPtr);
    }

    for (i = 0; World.BigCube && i < World.BigCubeNum; i++)
        free(World.BigCube[i].Cubes);

    free(World.Cube);
    free(World.BigCube);
    free(World.CubeList);

    World.Cube = NULL;
    World.BigCube = NULL;
    World.CubeList = NULL;
    World.BigCubeNum = 0;
    World.CubeNum = 0;

    TexAnim.clear();
    TexAnimFrames.clear();
    TexAnimNum = 0;
}

////////////////////////
// mirror world polys //
////////////////////////

void MirrorWorldPolys(void) {
    short mpolynum, mvertnum;
    long i, j, k, l, vnum, flag, size;
    intptr_t offset;
    CUBE_HEADER* cube;
    WORLD_POLY* p;
    WORLD_VERTEX** v;
    WORLD_MIRROR_POLY* mpolys;
    WORLD_MIRROR_VERTEX *mverts, **mv;
    MIRROR_PLANE *mplane, *plane;

    // loop thru all world cubes

    cube = World.Cube;
    for (i = 0; i < World.CubeNum; i++, cube++) {

        // zero misc

        cube->Model.MirrorPolyNum = 0;
        cube->Model.MirrorVertNum = 0;

        cube->Model.MirrorQuadNumTex = 0;
        cube->Model.MirrorTriNumTex = 0;
        cube->Model.MirrorQuadNumRGB = 0;
        cube->Model.MirrorTriNumRGB = 0;

        cube->Model.MirrorPolyPtr = NULL;

        cube->MirrorHeight = -99999;

        // skip if no planes

        if (!MirrorPlaneNum)
            continue;

        // alloc max polys + verts

        mpolys = (WORLD_MIRROR_POLY*)malloc(sizeof(WORLD_MIRROR_POLY) * cube->Model.PolyNum);
        if (!mpolys) {
            continue;
        }
        mverts = (WORLD_MIRROR_VERTEX*)malloc(sizeof(WORLD_MIRROR_VERTEX) * cube->Model.VertNum);
        if (!mverts) {
            free(mpolys);
            continue;
        }

        mpolynum = 0;
        mvertnum = 0;

        // loop thru cube polys

        p = cube->Model.PolyPtr;
        for (j = 0; j < cube->Model.PolyNum; j++, p++) {

            // skip if a 'mirror' poly

            if (p->Type & POLY_MIRROR)
                continue;

            // loop thru poly verts checking for a valid reflection against each mirror plane

            v = &p->v0;
            vnum = p->Type & POLY_QUAD ? 4 : 3;
            plane = NULL;
            mplane = MirrorPlanes;

            for (l = 0; l < MirrorPlaneNum; l++, mplane++) {
                for (k = 0; k < vnum; k++) {
                    if (v[k]->y < mplane->Height + MIRROR_OVERLAP_TOL &&
                        v[k]->y > mplane->Height - MirrorDist && v[k]->x >= mplane->Xmin &&
                        v[k]->x <= mplane->Xmax && v[k]->z >= mplane->Zmin && v[k]->z <= mplane->Zmax) {
                        plane = mplane;
                        break;
                    }
                }
                if (plane)
                    break;
            }

            // check lowest vert if got a reflection

            if (plane) {
                for (k = 0; k < vnum; k++) {
                    if (v[k]->y >= plane->Height + MIRROR_OVERLAP_TOL) {
                        plane = NULL;
                        break;
                    }
                }
            }

            // add mirror poly if any verts sucessfully mirrored

            if (plane) {

                // lowest mirror plane for this cube?

                if (plane->Height > cube->MirrorHeight)
                    cube->MirrorHeight = plane->Height;

                // loop thru each vertex

                mv = &mpolys[mpolynum].v0;
                for (k = 0; k < vnum; k++) {

                    // look for existing mirrored vertex match

                    flag = FALSE;
                    for (l = 0; l < mvertnum; l++) {
                        if (v[k] == mverts[l].RealVertex) {
                            mv[k] = &mverts[l];
                            flag = TRUE;
                            break;
                        }
                    }

                    // no match, create new mirrored vertex

                    if (!flag) {
                        mverts[mvertnum].x = v[k]->x;
                        mverts[mvertnum].y = plane->Height + (plane->Height - v[k]->y);
                        mverts[mvertnum].z = v[k]->z;
                        mverts[mvertnum].VertFog = GET_MIRROR_FOG(mverts[mvertnum].y - plane->Height);
                        mverts[mvertnum].RealVertex = v[k];
                        mv[k] = &mverts[mvertnum];
                        mvertnum++;
                    }
                }

                // create mirrored poly

                mpolys[mpolynum].Type = p->Type;
                mpolys[mpolynum].Tpage = p->Tpage;
                mpolys[mpolynum].VisiMask = p->VisiMask;
                mpolys[mpolynum].rgb0 = p->rgb0;
                mpolys[mpolynum].rgb1 = p->rgb1;
                mpolys[mpolynum].rgb2 = p->rgb2;
                mpolys[mpolynum].rgb3 = p->rgb3;
                mpolys[mpolynum].tu0 = p->tu0;
                mpolys[mpolynum].tv0 = p->tv0;
                mpolys[mpolynum].tu1 = p->tu1;
                mpolys[mpolynum].tv1 = p->tv1;
                mpolys[mpolynum].tu2 = p->tu2;
                mpolys[mpolynum].tv2 = p->tv2;
                mpolys[mpolynum].tu3 = p->tu3;
                mpolys[mpolynum].tv3 = p->tv3;

                if (GameSettings.Mirrored)
                    BuildPlane((FrVector3*)&mpolys[mpolynum].v0->x, (FrVector3*)&mpolys[mpolynum].v1->x,
                               (FrVector3*)&mpolys[mpolynum].v2->x, &mpolys[mpolynum].Plane);
                else
                    BuildPlane((FrVector3*)&mpolys[mpolynum].v2->x, (FrVector3*)&mpolys[mpolynum].v1->x,
                               (FrVector3*)&mpolys[mpolynum].v0->x, &mpolys[mpolynum].Plane);

                mpolynum++;
            }
        }

        // alloc + copy mirrored verts + polys to real position

        if (mpolynum) {
            size = sizeof(WORLD_MIRROR_POLY) * mpolynum;
            size += sizeof(WORLD_MIRROR_VERTEX) * mvertnum;
            cube->Model.MirrorPolyPtr = (WORLD_MIRROR_POLY*)malloc(size);

            if (cube->Model.MirrorPolyPtr) {
                cube->Model.MirrorVertPtr = (WORLD_MIRROR_VERTEX*)(cube->Model.MirrorPolyPtr + mpolynum);
                cube->Model.MirrorPolyNum = mpolynum;
                cube->Model.MirrorVertNum = mvertnum;

                offset = ((intptr_t)cube->Model.MirrorVertPtr) - ((intptr_t)mverts);
                for (j = 0; j < mpolynum; j++) {
                    cube->Model.MirrorPolyPtr[j] = mpolys[j];
                    cube->Model.MirrorPolyPtr[j].v0 =
                        (WORLD_MIRROR_VERTEX*)(((intptr_t)cube->Model.MirrorPolyPtr[j].v0) + offset);
                    cube->Model.MirrorPolyPtr[j].v1 =
                        (WORLD_MIRROR_VERTEX*)(((intptr_t)cube->Model.MirrorPolyPtr[j].v1) + offset);
                    cube->Model.MirrorPolyPtr[j].v2 =
                        (WORLD_MIRROR_VERTEX*)(((intptr_t)cube->Model.MirrorPolyPtr[j].v2) + offset);
                    if (mpolys[j].Type & POLY_QUAD)
                        cube->Model.MirrorPolyPtr[j].v3 =
                            (WORLD_MIRROR_VERTEX*)(((intptr_t)cube->Model.MirrorPolyPtr[j].v3) + offset);

                    if (mpolys[j].Tpage != -1) {
                        if (mpolys[j].Type & POLY_QUAD)
                            cube->Model.MirrorQuadNumTex++;
                        else
                            cube->Model.MirrorTriNumTex++;
                    } else {
                        if (mpolys[j].Type & POLY_QUAD)
                            cube->Model.MirrorQuadNumRGB++;
                        else
                            cube->Model.MirrorTriNumRGB++;
                    }
                }

                for (j = 0; j < mvertnum; j++) {
                    cube->Model.MirrorVertPtr[j] = mverts[j];
                }
            }
        }

        // free temp poly + vert ram

        free(mpolys);
        free(mverts);
    }
}

/////////////////////////////
// set world mirror poly's //
/////////////////////////////

void SetWorldMirror(void) {
    long i, j;
    CUBE_HEADER* cube;
    WORLD_POLY* p;

    // loop thru all world cubes

    cube = World.Cube;
    for (i = 0; i < World.CubeNum; i++, cube++) {
        p = cube->Model.PolyPtr;
        for (j = 0; j < cube->Model.PolyNum; j++, p++) {
            if (p->Type & POLY_MIRROR) {
                if (RenderSettings.Mirror) {
                    if (MirrorType) {
                        p->Type |= (POLY_SEMITRANS | POLY_SEMITRANS_ONE);
                    } else {
                        p->Type |= POLY_SEMITRANS;
                    }
                } else {
                    p->Type &= ~(POLY_SEMITRANS | POLY_SEMITRANS_ONE);
                }
            }
        }
    }
}

// - New world rendering pipeline. First pass: no visiboxes. Just render the whole damn thing and let the GPU
// handle it. $TODO: Bring back visiboxes.  Add mirrors, lights, and effects.

//-----------------------------------------------------------------------------
// Name: DrawWorldGPU
// Desc: Render the world using the GPU
//       ($$ AS OPPOSED TO THE CPU-SIDE TRANSFORMS/ETC DONE IN THE OLD PC VERSION OF RE-VOLT $$)
//-----------------------------------------------------------------------------

// $TODO: Get rid of these global variables, or move to the right place.  The communication
//        between the app and the effects is not yet worked out.

//$END_ADDITION

//////////////////
// draw a world //
//////////////////

//////////////////////////
// draw world wireframe //
//////////////////////////

///////////////////////
// draw a world cube //
///////////////////////

///////////////////////
// draw a world cube //
///////////////////////

///////////////////////
// draw a world cube //
///////////////////////

///////////////////////
// trans world verts //
///////////////////////

///////////////////////
// trans world verts //
///////////////////////

///////////////////////
// trans world verts //
///////////////////////

///////////////////////
// trans world verts //
///////////////////////

///////////////////////
// trans world verts //
///////////////////////

///////////////////////
// trans world verts //
///////////////////////

///////////////////////
// trans world verts //
///////////////////////

///////////////////////
// trans world verts //
///////////////////////

///////////////////////
// trans world verts //
///////////////////////

///////////////////////
// trans world verts //
///////////////////////

//////////////////////
// draw world polys //
//////////////////////

//////////////////////
// draw world polys //
//////////////////////

//////////////////////
// draw world polys //
//////////////////////

//////////////////////
// draw world polys //
//////////////////////

////////////////////////////////
// process texture animations //
////////////////////////////////

void ProcessTextureAnimations(void) {
    long i;

    for (i = 0; i < TexAnimNum; i++) {
        TexAnim[i].FrameTime += TimeStep;
        if (TexAnim[i].FrameTime >= TexAnim[i].CurrentFrame->Time) {
            TexAnim[i].FrameTime -= TexAnim[i].CurrentFrame->Time;
            TexAnim[i].CurrentFrameNum = (TexAnim[i].CurrentFrameNum + 1) % TexAnim[i].FrameNum;
            TexAnim[i].CurrentFrame = &TexAnim[i].Frame[TexAnim[i].CurrentFrameNum];
        }
    }
}
int FrCaptureTextureAnimationState(float* values) {
    if (values) for (int i = 0; i < TexAnimNum; ++i) {
        values[i*2] = float(TexAnim[i].CurrentFrameNum); values[i*2+1] = TexAnim[i].FrameTime;
    }
    return TexAnimNum*2;
}
void FrRestoreTextureAnimationState(const float* values, int count) {
    if (count != TexAnimNum*2) return;
    for (int i = 0; i < TexAnimNum; ++i) {
        const int frame = int(values[i*2]);
        if (frame < 0 || frame >= TexAnim[i].FrameNum) continue;
        TexAnim[i].CurrentFrameNum = frame; TexAnim[i].CurrentFrame = &TexAnim[i].Frame[frame];
        TexAnim[i].FrameTime = values[i*2+1];
    }
}
