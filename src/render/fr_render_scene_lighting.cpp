#include "system/fr_system_engine.h"
#include "system/fr_system_globals.h"
#include "math/fr_math_geometry.h"
#include "render/fr_render_models.h"
#include "render/fr_render_lighting.h"
#include "render/fr_render_pipeline.h"
#include "camera/fr_camera_camera.h"
#include "sound/fr_sound_effect_engine.h"
#include "render/fr_render_flicker_clock.h"
static FrLightFlickerClock FlickerClock;
FrVector3 LightDelta;
short AffectFixedLightCount, AffectMovingLightCount, AffectObjectLightCount;
LIGHT* AffectFixedLights[LIGHT_MAX];
LIGHT* AffectMovingLights[LIGHT_MAX];
LIGHT* AffectObjectLights[LIGHT_MAX];
static char InsideShadowFlags[LIGHT_MAX];
short TotalLightCount;
LIGHT Light[LIGHT_MAX];
long ShadowRgb;
void InitLights(void) {
    short i;
    FlickerClock.reset();

    for (i = 0; i < LIGHT_MAX; i++)
        Light[i].Flag = 0;
}
LIGHT* AllocLight(void) {
    short i;

    // find free slot

    for (i = 0; i < LIGHT_MAX; i++)
        if (!Light[i].Flag) {
            return &Light[i];
        }

    // no slots

    return NULL;
}
void ProcessLights(void) {
    short i;
    LIGHT* l;

    // not if lights off

    if (!RenderSettings.Light)
        return;

    // zero fixed / moving / total count

    AffectFixedLightCount = 0;
    AffectMovingLightCount = 0;
    TotalLightCount = 0;

    // loop thru active

    // Run random trials at the original 60 Hz cadence, including catch-up at low FPS.
    // Keep tick order outside the light loop so batching frames preserves the sequence.
    const unsigned flickerTicks = FlickerClock.advance(TimeStep);
    for (unsigned tick = 0; tick < flickerTicks; ++tick) {
        for (i = 0; i < LIGHT_MAX; ++i) {
            l = &Light[i];
            if (!(l->Flag & LIGHT_FLICKER)) continue;
            const unsigned speed = l->Speed ? l->Speed : 1;
            if (rand() % speed == 0) {
                l->Flag ^= LIGHT_OFF;
#ifdef OLD_AUDIO
                PlaySfx3D(SFX_LIGHT_FLICKER, SFX_MAX_VOL, SFX_SAMPLE_RATE, (FrVector3*)&l->x, 0);
#else
                g_SoundEngine.Play3DSound(EFFECT_LightFlk, FALSE, l->x, l->y, l->z);
#endif
            }
        }
    }
    l = Light;

    for (i = 0; i < LIGHT_MAX; i++, l++)
        if (l->Flag) {

            // inc total count

            TotalLightCount++;

            // off?

            if (l->Flag & LIGHT_OFF)
                continue;

            // update tables

            if (l->Flag & LIGHT_FIXED)
                AffectFixedLights[AffectFixedLightCount++] = l;

            if (l->Flag & LIGHT_MOVING)
                AffectMovingLights[AffectMovingLightCount++] = l;

            // update square reach / bounding box / cone mul

            ProcessOneLight(l);
        }
}
void ProcessOneLight(LIGHT* l) {

    // set square reach

    l->SquareReach = l->Reach * l->Reach;

    // set bounding box

    l->Xmin = l->x - l->Reach;
    l->Xmax = l->x + l->Reach;
    l->Ymin = l->y - l->Reach;
    l->Ymax = l->y + l->Reach;
    l->Zmin = l->z - l->Reach;
    l->Zmax = l->z + l->Reach;

    // set cone mul

    l->ConeMul = 180 / l->Cone;
}
short CheckObjectLight(FrVector3* pos, BOUNDING_BOX* box, float rad) {
    long i;
    LIGHT* l;
    float dist, cone, conemul, dx, dy, dz, x, y, z;
    FrVector3 vec;

    // not if lights off

    if (!RenderSettings.Light)
        return FALSE;

    // zero affecting lights list

    AffectObjectLightCount = 0;

    // loop thru all active lights

    for (i = 0; i < AffectMovingLightCount; i++) {
        l = AffectMovingLights[i];

        // bounding box test

        if (box->Xmin > l->Xmax || box->Xmax < l->Xmin || box->Ymin > l->Ymax || box->Ymax < l->Ymin ||
            box->Zmin > l->Zmax || box->Zmax < l->Zmin)
            continue;

        // radius test

        LightDelta.v[X] = pos->v[X] - l->x;
        LightDelta.v[Y] = pos->v[Y] - l->y;
        LightDelta.v[Z] = pos->v[Z] - l->z;
        dist = Length(&LightDelta);

        if (dist > l->Reach + rad)
            continue;

        // cone test if spot

        if ((l->Type == LIGHT_SPOT || l->Type == LIGHT_SPOTNORMAL) && dist > rad) {
            conemul = 1 / (rad / dist + l->Cone / 180);
            cone = (DotProduct(&l->DirMatrix.mv[Z], &LightDelta) / dist - 1) * conemul + 1;
            if (cone <= 0)
                continue;
        }

        // hull test if shadow

        if (l->Type == LIGHT_SHADOW) {
            SubVector(pos, (FrVector3*)&l->x, &vec);

            x = (float)l->r + rad;
            dx = DotProduct(&vec, &l->DirMatrix.mv[X]);
            if (dx < -x || dx > x)
                continue;

            y = (float)l->b + rad;
            dy = DotProduct(&vec, &l->DirMatrix.mv[Z]);
            if (dy < -y || dy > y)
                continue;

            z = (float)l->g + rad;
            dz = DotProduct(&vec, &l->DirMatrix.mv[Y]);
            if (dz < -z || dz > z)
                continue;

            x -= rad * 2;
            y -= rad * 2;
            z -= rad * 2;

            InsideShadowFlags[AffectObjectLightCount] =
                (dx > -x && dx < x && dy > -y && dy < y && dz > -z && dz < z);
        }

        // ok, add light to list

        AffectObjectLights[AffectObjectLightCount++] = l;
    }

    // return affecting count

    return AffectObjectLightCount;
}
void AddModelLight(MODEL* model, FrVector3* pos, FrMatrix3* mat) {
    long i, shadowcount;
    LIGHT* l;
    FrVector3 vec, out, dir;
    FrMatrix3 mat2;

    // loop thru all affecting lights

    l = Light;
    shadowcount = 0;
    for (i = 0; i < AffectObjectLightCount; i++) {
        l = AffectObjectLights[i];

        // get relative position

        SubVector((FrVector3*)&l->x, pos, &vec);
        TransposeRotVector(mat, &vec, &out);

        // set or add

        switch (l->Type) {
            case LIGHT_OMNI:
                if (i)
                    AddModelLightOmni(model, l, &out);
                else
                    SetModelLightOmni(model, l, &out);
                break;
            case LIGHT_OMNINORMAL:
                if (i)
                    AddModelLightOmniNormal(model, l, &out);
                else
                    SetModelLightOmniNormal(model, l, &out);
                break;
            case LIGHT_SPOT:
                TransposeRotVector(mat, &l->DirMatrix.mv[Z], &dir);
                if (i)
                    AddModelLightSpot(model, l, &out, &dir);
                else
                    SetModelLightSpot(model, l, &out, &dir);
                break;
            case LIGHT_SPOTNORMAL:
                TransposeRotVector(mat, &l->DirMatrix.mv[Z], &dir);
                if (i)
                    AddModelLightSpotNormal(model, l, &out, &dir);
                else
                    SetModelLightSpotNormal(model, l, &out, &dir);
                break;
            case LIGHT_SHADOW:
                MatMulTransMat(&l->DirMatrix, mat, &mat2);
                if (i)
                    AddModelLightShadow(model, l, &out, &mat2, shadowcount, InsideShadowFlags[i]);
                else
                    SetModelLightShadow(model, l, &out, &mat2, InsideShadowFlags[i]);
                shadowcount++;
                break;
        }
    }
}
void SetModelLightOmni(MODEL* model, LIGHT* light, FrVector3* pos) {
    MODEL_VERTEX* v;
    float squaredist;
    long mul;
    short i;

    // loop thru verts

    v = model->VertPtr;
    for (i = 0; i < model->VertNum; i++, v++) {
        LightDelta.v[X] = pos->v[X] - v->x;
        LightDelta.v[Y] = pos->v[Y] - v->y;
        LightDelta.v[Z] = pos->v[Z] - v->z;

        squaredist = DotProduct(&LightDelta, &LightDelta);
        if (squaredist >= light->SquareReach) {
            v->r = v->g = v->b = 0;
            continue;
        }

        FTOL((1 - squaredist / light->SquareReach) * 256, mul);

        v->r = (light->r * mul) >> 8;
        v->g = (light->g * mul) >> 8;
        v->b = (light->b * mul) >> 8;
    }
}
void AddModelLightOmni(MODEL* model, LIGHT* light, FrVector3* pos) {
    MODEL_VERTEX* v;
    float squaredist;
    long mul;
    short i;

    // loop thru verts

    v = model->VertPtr;
    for (i = 0; i < model->VertNum; i++, v++) {
        LightDelta.v[X] = pos->v[X] - v->x;
        LightDelta.v[Y] = pos->v[Y] - v->y;
        LightDelta.v[Z] = pos->v[Z] - v->z;

        squaredist = DotProduct(&LightDelta, &LightDelta);
        if (squaredist >= light->SquareReach)
            continue;

        FTOL((1 - squaredist / light->SquareReach) * 256, mul);

        v->r += (light->r * mul) >> 8;
        v->g += (light->g * mul) >> 8;
        v->b += (light->b * mul) >> 8;
    }
}
void SetModelLightOmniNormal(MODEL* model, LIGHT* light, FrVector3* pos) {
    MODEL_VERTEX* v;
    float squaredist, dist, ang;
    long mul;
    short i;

    // loop thru verts

    v = model->VertPtr;
    for (i = 0; i < model->VertNum; i++, v++) {
        LightDelta.v[X] = pos->v[X] - v->x;
        LightDelta.v[Y] = pos->v[Y] - v->y;
        LightDelta.v[Z] = pos->v[Z] - v->z;

        ang = DotProduct(&LightDelta, (FrVector3*)&v->nx);
        if (ang <= 0) {
            v->r = v->g = v->b = 0;
            continue;
        }

        squaredist = DotProduct(&LightDelta, &LightDelta);
        if (squaredist >= light->SquareReach) {
            v->r = v->g = v->b = 0;
            continue;
        }

        dist = (float)sqrt(squaredist);
        FTOL(((1 - squaredist / light->SquareReach) * (ang / dist)) * 256, mul);

        v->r = (light->r * mul) >> 8;
        v->g = (light->g * mul) >> 8;
        v->b = (light->b * mul) >> 8;
    }
}
void AddModelLightOmniNormal(MODEL* model, LIGHT* light, FrVector3* pos) {
    MODEL_VERTEX* v;
    float squaredist, dist, ang;
    long mul;
    short i;

    // loop thru verts

    v = model->VertPtr;
    for (i = 0; i < model->VertNum; i++, v++) {
        LightDelta.v[X] = pos->v[X] - v->x;
        LightDelta.v[Y] = pos->v[Y] - v->y;
        LightDelta.v[Z] = pos->v[Z] - v->z;

        ang = DotProduct(&LightDelta, (FrVector3*)&v->nx);
        if (ang <= 0)
            continue;

        squaredist = DotProduct(&LightDelta, &LightDelta);
        if (squaredist >= light->SquareReach)
            continue;

        dist = (float)sqrt(squaredist);
        FTOL(((1 - squaredist / light->SquareReach) * (ang / dist)) * 256, mul);

        v->r += (light->r * mul) >> 8;
        v->g += (light->g * mul) >> 8;
        v->b += (light->b * mul) >> 8;
    }
}
void SetModelLightSpot(MODEL* model, LIGHT* light, FrVector3* pos, FrVector3* dir) {
    MODEL_VERTEX* v;
    float squaredist, dist, cone;
    long mul;
    short i;

    // loop thru verts

    v = model->VertPtr;
    for (i = 0; i < model->VertNum; i++, v++) {
        LightDelta.v[X] = pos->v[X] - v->x;
        LightDelta.v[Y] = pos->v[Y] - v->y;
        LightDelta.v[Z] = pos->v[Z] - v->z;

        squaredist = DotProduct(&LightDelta, &LightDelta);
        if (squaredist >= light->SquareReach) {
            v->r = v->g = v->b = 0;
            continue;
        }

        dist = (float)sqrt(squaredist);

        cone = (-DotProduct(dir, &LightDelta) / dist - 1) * light->ConeMul + 1;
        if (cone <= 0) {
            v->r = v->g = v->b = 0;
            continue;
        }

        FTOL(((1 - squaredist / light->SquareReach) * cone) * 256, mul);

        v->r = (light->r * mul) >> 8;
        v->g = (light->g * mul) >> 8;
        v->b = (light->b * mul) >> 8;
    }
}
void AddModelLightSpot(MODEL* model, LIGHT* light, FrVector3* pos, FrVector3* dir) {
    MODEL_VERTEX* v;
    float squaredist, dist, cone;
    long mul;
    short i;

    // loop thru verts

    v = model->VertPtr;
    for (i = 0; i < model->VertNum; i++, v++) {
        LightDelta.v[X] = pos->v[X] - v->x;
        LightDelta.v[Y] = pos->v[Y] - v->y;
        LightDelta.v[Z] = pos->v[Z] - v->z;

        squaredist = DotProduct(&LightDelta, &LightDelta);
        if (squaredist >= light->SquareReach)
            continue;

        dist = (float)sqrt(squaredist);

        cone = (-DotProduct(dir, &LightDelta) / dist - 1) * light->ConeMul + 1;
        if (cone <= 0)
            continue;

        FTOL(((1 - squaredist / light->SquareReach) * cone) * 256, mul);

        v->r += (light->r * mul) >> 8;
        v->g += (light->g * mul) >> 8;
        v->b += (light->b * mul) >> 8;
    }
}
void SetModelLightSpotNormal(MODEL* model, LIGHT* light, FrVector3* pos, FrVector3* dir) {
    MODEL_VERTEX* v;
    float squaredist, dist, ang, cone;
    long mul;
    short i;

    // loop thru verts

    v = model->VertPtr;
    for (i = 0; i < model->VertNum; i++, v++) {
        LightDelta.v[X] = pos->v[X] - v->x;
        LightDelta.v[Y] = pos->v[Y] - v->y;
        LightDelta.v[Z] = pos->v[Z] - v->z;

        ang = DotProduct(&LightDelta, (FrVector3*)&v->nx);
        if (ang <= 0) {
            v->r = v->g = v->b = 0;
            continue;
        }

        squaredist = DotProduct(&LightDelta, &LightDelta);
        if (squaredist >= light->SquareReach) {
            v->r = v->g = v->b = 0;
            continue;
        }

        dist = (float)sqrt(squaredist);

        cone = (-DotProduct(dir, &LightDelta) / dist - 1) * light->ConeMul + 1;
        if (cone <= 0) {
            v->r = v->g = v->b = 0;
            continue;
        }

        FTOL(((1 - squaredist / light->SquareReach) * (ang / dist) * cone) * 256, mul);

        v->r = (light->r * mul) >> 8;
        v->g = (light->g * mul) >> 8;
        v->b = (light->b * mul) >> 8;
    }
}
void AddModelLightSpotNormal(MODEL* model, LIGHT* light, FrVector3* pos, FrVector3* dir) {
    MODEL_VERTEX* v;
    float squaredist, dist, ang, cone;
    long mul;
    short i;

    // loop thru verts

    v = model->VertPtr;
    for (i = 0; i < model->VertNum; i++, v++) {
        LightDelta.v[X] = pos->v[X] - v->x;
        LightDelta.v[Y] = pos->v[Y] - v->y;
        LightDelta.v[Z] = pos->v[Z] - v->z;

        ang = DotProduct(&LightDelta, (FrVector3*)&v->nx);
        if (ang <= 0)
            continue;

        squaredist = DotProduct(&LightDelta, &LightDelta);
        if (squaredist >= light->SquareReach)
            continue;

        dist = (float)sqrt(squaredist);

        cone = (-DotProduct(dir, &LightDelta) / dist - 1) * light->ConeMul + 1;
        if (cone <= 0)
            continue;

        FTOL(((1 - squaredist / light->SquareReach) * (ang / dist) * cone) * 256, mul);

        v->r += (light->r * mul) >> 8;
        v->g += (light->g * mul) >> 8;
        v->b += (light->b * mul) >> 8;
    }
}
void SetModelLightShadow(MODEL* model, LIGHT* light, FrVector3* pos, FrMatrix3* mat, char inside) {
    MODEL_VERTEX* v;
    float dist, x, y, z;
    long i;

    // set xyz sizes

    x = (float)light->r;
    y = (float)light->g;
    z = (float)light->b;

    // inside job?

    if (inside) {
        v = model->VertPtr;
        for (i = 0; i < model->VertNum; i++, v++) {
            v->r = ShadowRgb;
            v->g = ShadowRgb;
            v->b = ShadowRgb;
            v->Clip = TRUE;
        }
        return;
    }

    // loop thru verts

    v = model->VertPtr;
    for (i = 0; i < model->VertNum; i++, v++) {

        // inside?

        v->r = v->g = v->b = 0;
        v->Clip = FALSE;

        LightDelta.v[X] = v->x - pos->v[X];
        LightDelta.v[Y] = v->y - pos->v[Y];
        LightDelta.v[Z] = v->z - pos->v[Z];

        dist = DotProduct(&LightDelta, &mat->mv[X]);
        if (dist < -x || dist > x)
            continue;

        dist = DotProduct(&LightDelta, &mat->mv[Z]);
        if (dist < -z || dist > z)
            continue;

        dist = DotProduct(&LightDelta, &mat->mv[Y]);
        if (dist < -y || dist > y)
            continue;

        // yep

        v->r = ShadowRgb;
        v->g = ShadowRgb;
        v->b = ShadowRgb;
        v->Clip = TRUE;
    }
}
void AddModelLightShadow(MODEL* model, LIGHT* light, FrVector3* pos, FrMatrix3* mat, long shadowcount,
                         char inside) {
    MODEL_VERTEX* v;
    float dist, x, y, z;
    long i;

    // set xyz sizes

    x = (float)light->r;
    y = (float)light->g;
    z = (float)light->b;

    // inside job?

    if (inside) {
        v = model->VertPtr;
        for (i = 0; i < model->VertNum; i++, v++) {
            if (shadowcount && v->Clip)
                continue;

            v->r += ShadowRgb;
            v->g += ShadowRgb;
            v->b += ShadowRgb;
            v->Clip = TRUE;
        }
        return;
    }

    // loop thru verts

    v = model->VertPtr;
    for (i = 0; i < model->VertNum; i++, v++) {

        // skip if already done by overlapping shadow

        if (shadowcount && v->Clip)
            continue;

        // inside?

        if (!shadowcount)
            v->Clip = FALSE;

        LightDelta.v[X] = v->x - pos->v[X];
        LightDelta.v[Y] = v->y - pos->v[Y];
        LightDelta.v[Z] = v->z - pos->v[Z];

        dist = DotProduct(&LightDelta, &mat->mv[X]);
        if (dist < -x || dist > x)
            continue;

        dist = DotProduct(&LightDelta, &mat->mv[Z]);
        if (dist < -z || dist > z)
            continue;

        dist = DotProduct(&LightDelta, &mat->mv[Y]);
        if (dist < -y || dist > y)
            continue;

        // yep

        v->r += ShadowRgb;
        v->g += ShadowRgb;
        v->b += ShadowRgb;
        v->Clip = TRUE;
    }
}
void FreeLight(LIGHT* light) {
    light->Flag = 0;
}
void AddModelLightSimple(MODEL* model, FrVector3* pos) {
    long i, j, mul, shadowflag;
    LIGHT* l;
    float squaredist, dist, cone, f;
    long r, g, b;
    MODEL_VERTEX* v;
    FrVector3 vec;

    // loop thru all affecting lights

    shadowflag = FALSE;
    l = Light;
    for (i = 0; i < AffectObjectLightCount; i++) {
        l = AffectObjectLights[i];

        // get light rgb

        r = g = b = 0;

        LightDelta.v[X] = l->x - pos->v[X];
        LightDelta.v[Y] = l->y - pos->v[Y];
        LightDelta.v[Z] = l->z - pos->v[Z];

        squaredist = DotProduct(&LightDelta, &LightDelta);
        if (squaredist < l->SquareReach) {
            if (l->Type == LIGHT_OMNI || l->Type == LIGHT_OMNINORMAL) {
                FTOL((1 - squaredist / l->SquareReach) * 256, mul);

                r = (l->r * mul) >> 8;
                g = (l->g * mul) >> 8;
                b = (l->b * mul) >> 8;
            } else if (l->Type == LIGHT_SPOT || l->Type == LIGHT_SPOTNORMAL) {
                dist = (float)sqrt(squaredist);

                cone = (-DotProduct(&l->DirMatrix.mv[Z], &LightDelta) / dist - 1) * l->ConeMul + 1;
                if (cone > 0) {
                    FTOL(((1 - squaredist / l->SquareReach) * cone) * 256, mul);

                    r = (l->r * mul) >> 8;
                    g = (l->g * mul) >> 8;
                    b = (l->b * mul) >> 8;
                }
            } else if (l->Type == LIGHT_SHADOW) {
                if (!shadowflag) {
                    SetVector(&vec, -LightDelta.v[X], -LightDelta.v[Y], -LightDelta.v[Z]);

                    f = (float)l->r;
                    dist = DotProduct(&vec, &l->DirMatrix.mv[X]);
                    if (dist > -f && dist < f) {
                        f = (float)l->b;
                        dist = DotProduct(&vec, &l->DirMatrix.mv[Z]);
                        if (dist > -f && dist < f) {
                            f = (float)l->g;
                            dist = DotProduct(&vec, &l->DirMatrix.mv[Y]);
                            if (dist > -f && dist < f) {
                                r = g = b = ShadowRgb;
                                shadowflag = TRUE;
                            }
                        }
                    }
                }
            }
        }

        // set rgb

        if (!i) {
            v = model->VertPtr;
            for (j = 0; j < model->VertNum; j++, v++) {
                v->r = r;
                v->g = g;
                v->b = b;
            }
        }

        // add to rgb

        else if (r | g | b) {
            v = model->VertPtr;
            for (j = 0; j < model->VertNum; j++, v++) {
                v->r += r;
                v->g += g;
                v->b += b;
            }
        }
    }
}

void FrApplyFileLight(MODEL* model, LIGHT* light) {
    FrMatrix3 identity;
    SetMatUnit(&identity);
    FrVector3 origin = {};
    AffectObjectLightCount = 1;
    AffectObjectLights[0] = light;
    AddModelLight(model, &origin, &identity);
    AffectObjectLightCount = 0;
}
