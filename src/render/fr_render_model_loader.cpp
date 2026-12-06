#include "system/fr_system_engine.h"
#include "system/fr_system_globals.h"
#include "math/fr_math_geometry.h"
#include "render/fr_render_models.h"
#include "render/fr_render_frontend_scene.h"
#include "render/fr_render_pipeline.h"
#include "system/fr_system_settings.h"
// Original PC-format model reader retained from the engine source.
long LoadModel(char* file, MODEL* m, char tpage, char prmlevel, char loadflag, long RgbPer) {
    // In-place car replacement can reuse both the MODEL and allocator address.
    // A generation change prevents an immutable GPU cache from surviving it.
    FrInvalidateStaticInstances();
    // - Eventually all the loader code will go away. For
    // now, we keep it around to do a visual comparison with the
    // exported and then re-imported resource drawing.
    m->m_pEffect = NULL;
    //$END_ADDITION

    FILE* fp;
    MODEL_HEADER mh;
    MODEL_POLY_LOAD mpl;
    MODEL_VERTEX_LOAD mvl;
    POLY_RGB *mrgb, rgb;
    MODEL_POLY *mp, poly;
    float rad;
    long size, i, j, k, a, b, count;
    char buf[128];
    char prm;

    // open file for reading

    if (file == NULL || file[0] == '\0')
        return FALSE;

    fp = fopen(file, "rb");
    if (fp == NULL) {
        fp = fopen("models/error.mdl", "rb");
        if (!fp) {
            // Even an incomplete Free-Volt asset package must not leave stale pointers.
            memset(m, 0, sizeof(MODEL) * prmlevel);
            return 1;
        }
    }

    // loop thru prm count

    count = 0;

    for (prm = 0; prm < prmlevel; prm++, m++, count++) {

        // get header info

        fread(&mh, sizeof(mh), 1, fp);

        // NULL remaining models if end of file

        if (feof(fp)) {
            for (; prm < prmlevel; prm++, m++) {
                m->PolyNum = 0;
                m->VertNum = 0;
                m->AllocPtr = NULL;
                m->VertPtrMorph = NULL;
            }
            break;
        }

        // alloc model memory

        m->PolyNum = mh.PolyNum;
        m->VertNum = mh.VertNum;

        size = sizeof(POLY_RGB) * m->PolyNum;
        size += sizeof(MODEL_POLY) * m->PolyNum;
        size += sizeof(MODEL_VERTEX) * m->VertNum;

        SetMallocString(file);

        m->AllocPtr = malloc(size);
        if (m->AllocPtr == NULL) {
            sprintf(buf, "Can't alloc memory for %s (%d)", file, prm);
            DumpMessage("ERROR", buf);
            return FALSE;
        }

        SetMallocString("");

        m->PolyRGB = (POLY_RGB*)(m->AllocPtr);
        m->PolyPtr = (MODEL_POLY*)(m->PolyRGB + m->PolyNum);
        m->VertPtr = (MODEL_VERTEX*)(m->PolyPtr + m->PolyNum);
        m->VertPtrMorph = NULL;

        // load polys - count textured / rgb + quads / tris's

        mrgb = m->PolyRGB;
        mp = m->PolyPtr;

        m->QuadNumTex = 0;
        m->TriNumTex = 0;
        m->QuadNumRGB = 0;
        m->TriNumRGB = 0;

        for (i = 0; i < m->PolyNum; i++, mrgb++, mp++) {
            fread(&mpl, sizeof(mpl), 1, fp);

            mp->Type = mpl.Type;

            if ((mp->Tpage = mpl.Tpage) != -1) {
                if (loadflag & LOADMODEL_FORCE_TPAGE)
                    mp->Tpage = tpage;
                if (loadflag & LOADMODEL_OFFSET_TPAGE)
                    mp->Tpage += tpage;
            }

            if (mp->Tpage < -1 || mp->Tpage > MAX_POLY_BUCKETS - 1) {
                sprintf(buf, "Dodgy poly texture num %d in %s", mp->Tpage, file);
                DumpMessage(NULL, buf);
                mp->Tpage = -1;
            }

            if (GameSettings.Mirrored) {
                if (mp->Type & POLY_QUAD) {
                    *(long*)&mrgb->rgb[0] = mpl.c3;
                    *(long*)&mrgb->rgb[1] = mpl.c2;
                    *(long*)&mrgb->rgb[2] = mpl.c1;
                    *(long*)&mrgb->rgb[3] = mpl.c0;

                    mp->tu0 = mpl.u3;
                    mp->tv0 = mpl.v3;
                    mp->tu1 = mpl.u2;
                    mp->tv1 = mpl.v2;
                    mp->tu2 = mpl.u1;
                    mp->tv2 = mpl.v1;
                    mp->tu3 = mpl.u0;
                    mp->tv3 = mpl.v0;

                    mp->v0 = m->VertPtr + mpl.vi3;
                    mp->v1 = m->VertPtr + mpl.vi2;
                    mp->v2 = m->VertPtr + mpl.vi1;
                    mp->v3 = m->VertPtr + mpl.vi0;
                } else {
                    *(long*)&mrgb->rgb[0] = mpl.c2;
                    *(long*)&mrgb->rgb[1] = mpl.c1;
                    *(long*)&mrgb->rgb[2] = mpl.c0;

                    mp->tu0 = mpl.u2;
                    mp->tv0 = mpl.v2;
                    mp->tu1 = mpl.u1;
                    mp->tv1 = mpl.v1;
                    mp->tu2 = mpl.u0;
                    mp->tv2 = mpl.v0;

                    mp->v0 = m->VertPtr + mpl.vi2;
                    mp->v1 = m->VertPtr + mpl.vi1;
                    mp->v2 = m->VertPtr + mpl.vi0;
                }
            } else {
                *(long*)&mrgb->rgb[0] = mpl.c0;
                *(long*)&mrgb->rgb[1] = mpl.c1;
                *(long*)&mrgb->rgb[2] = mpl.c2;
                *(long*)&mrgb->rgb[3] = mpl.c3;

                mp->tu0 = mpl.u0;
                mp->tv0 = mpl.v0;
                mp->tu1 = mpl.u1;
                mp->tv1 = mpl.v1;
                mp->tu2 = mpl.u2;
                mp->tv2 = mpl.v2;
                mp->tu3 = mpl.u3;
                mp->tv3 = mpl.v3;

                mp->v0 = m->VertPtr + mpl.vi0;
                mp->v1 = m->VertPtr + mpl.vi1;
                mp->v2 = m->VertPtr + mpl.vi2;
                mp->v3 = m->VertPtr + mpl.vi3;
            }

            ModelChangeGouraud(&mrgb->rgb[0], RgbPer);
            ModelChangeGouraud(&mrgb->rgb[1], RgbPer);
            ModelChangeGouraud(&mrgb->rgb[2], RgbPer);
            ModelChangeGouraud(&mrgb->rgb[3], RgbPer);

            if (RenderSettings.Sepia) {
                Grayscale((long*)&mrgb->rgb[0]);
                Grayscale((long*)&mrgb->rgb[1]);
                Grayscale((long*)&mrgb->rgb[2]);
                Grayscale((long*)&mrgb->rgb[3]);
            }

            // Preserve untextured RGB polygons; custom FX atlases have no white patch.
            if (mp->Tpage != -1) {
                if (mp->Type & POLY_QUAD)
                    m->QuadNumTex++;
                else
                    m->TriNumTex++;
            } else {
                if (mp->Type & POLY_QUAD)
                    m->QuadNumRGB++;
                else
                    m->TriNumRGB++;
            }
        }

        // sort polys into textured / untextured + quads / tri's

        mp = m->PolyPtr;

        for (j = m->PolyNum - 1; j > 0; j--) // a model may have no polygons
            for (k = 0; k < j; k++) {
                a = mp[k].Type & POLY_QUAD;
                if (mp[k].Tpage != -1)
                    a += 256;

                b = mp[k + 1].Type & POLY_QUAD;
                if (mp[k + 1].Tpage != -1)
                    b += 256;

                if (b > a) {
                    poly = mp[k];
                    mp[k] = mp[k + 1];
                    mp[k + 1] = poly;

                    rgb = m->PolyRGB[k];
                    m->PolyRGB[k] = m->PolyRGB[k + 1];
                    m->PolyRGB[k + 1] = rgb;
                }
            }

        // load verts, set radius / bounding box

        m->Radius = 0;
        m->Xmin = m->Ymin = m->Zmin = 999999;
        m->Xmax = m->Ymax = m->Zmax = -999999;

        for (i = 0; i < m->VertNum; i++) {
            fread(&mvl, sizeof(mvl), 1, fp);

            m->VertPtr[i].x = mvl.x;
            m->VertPtr[i].y = mvl.y;
            m->VertPtr[i].z = mvl.z;

            m->VertPtr[i].nx = mvl.nx;
            m->VertPtr[i].ny = mvl.ny;
            m->VertPtr[i].nz = mvl.nz;

            rad = Length((FrVector3*)&m->VertPtr[i].x);
            if (rad > m->Radius)
                m->Radius = rad;

            if (m->VertPtr[i].x < m->Xmin)
                m->Xmin = m->VertPtr[i].x;
            if (m->VertPtr[i].x > m->Xmax)
                m->Xmax = m->VertPtr[i].x;
            if (m->VertPtr[i].y < m->Ymin)
                m->Ymin = m->VertPtr[i].y;
            if (m->VertPtr[i].y > m->Ymax)
                m->Ymax = m->VertPtr[i].y;
            if (m->VertPtr[i].z < m->Zmin)
                m->Zmin = m->VertPtr[i].z;
            if (m->VertPtr[i].z > m->Zmax)
                m->Zmax = m->VertPtr[i].z;
        }

        // build poly planes

        mp = m->PolyPtr;
        for (i = 0; i < m->PolyNum; i++, mp++) {
            if (GameSettings.Mirrored)
                BuildPlane((FrVector3*)&mp->v2->x, (FrVector3*)&mp->v1->x, (FrVector3*)&mp->v0->x,
                           &mp->Plane);
            else
                BuildPlane((FrVector3*)&mp->v0->x, (FrVector3*)&mp->v1->x, (FrVector3*)&mp->v2->x,
                           &mp->Plane);
        }
    }

    // close file

    fclose(fp);
    return count;
}
void FreeModel(MODEL* m, long prmlevel) {
    FrInvalidateStaticInstances();
    long i;

    for (i = 0; i < prmlevel; i++, m++) {
        if (m->VertPtrMorph)
            free(m->VertPtrMorph);

        if (m->AllocPtr)
            free(m->AllocPtr);

        m->AllocPtr = NULL;
        m->VertPtrMorph = NULL;
    }
}
REAL GoodWrap(REAL* var, REAL min, REAL max) {
    int n;
    REAL diff, range;
    if (*var < min) {
        range = max - min;
        diff = min - *var;
        n = (int)(diff / range);
        *var += range * (n + 1);
    } else if (*var > max) {
        range = max - min;
        diff = *var - max;
        n = (int)(diff / range);
        *var -= range * (n + 1);
    }
    return *var;
}
