// Original engine world/instance lighting, shared with the Vulkan model path.
#include "system/fr_system_engine_headers.h"
#include "render/fr_render_world.h"
#include "render/fr_render_frontend_scene.h"
#include "object/fr_object_instances.h"
extern FrVector3 LightDelta;
extern short AffectFixedLightCount, AffectMovingLightCount, AffectObjectLightCount;
extern LIGHT* AffectFixedLights[LIGHT_MAX];
extern LIGHT* AffectMovingLights[LIGHT_MAX];
extern LIGHT* AffectObjectLights[LIGHT_MAX];
static bool collectCubeLights = false;
void AddCubeLightOmni(CUBE_HEADER* cube, LIGHT* light);
void AddCubeLightOmniNormal(CUBE_HEADER* cube, LIGHT* light);
void AddCubeLightPermOmni(CUBE_HEADER* cube, LIGHT* light);
void AddCubeLightPermOmniNormal(CUBE_HEADER* cube, LIGHT* light);
void AddCubeLightPermSpot(CUBE_HEADER* cube, LIGHT* light);
void AddCubeLightPermSpotNormal(CUBE_HEADER* cube, LIGHT* light);
void AddCubeLightSpot(CUBE_HEADER* cube, LIGHT* light);
void AddCubeLightSpotNormal(CUBE_HEADER* cube, LIGHT* light);
void AddModelLightPermOmni(MODEL* model, LIGHT* light, FrVector3* pos);
void AddModelLightPermOmniNormal(MODEL* model, LIGHT* light, FrVector3* pos);
void AddModelLightPermSpot(MODEL* model, LIGHT* light, FrVector3* pos, FrVector3* dir);
void AddModelLightPermSpotNormal(MODEL* model, LIGHT* light, FrVector3* pos, FrVector3* dir);
void AddPermLight(LIGHT* light);
void AddPermLightInstance(LIGHT* light);
char CheckCubeLight(CUBE_HEADER* cube);
short CheckInstanceLight(INSTANCE* inst, float rad);
void SetCubeLightOmni(CUBE_HEADER* cube, LIGHT* light);
void SetCubeLightOmniNormal(CUBE_HEADER* cube, LIGHT* light);
void SetCubeLightSpot(CUBE_HEADER* cube, LIGHT* light);
void SetCubeLightSpotNormal(CUBE_HEADER* cube, LIGHT* light);
void AddCubeLightOmni(CUBE_HEADER* cube, LIGHT* light) {
    WORLD_VERTEX* v;
    float squaredist;
    long mul;
    short i;

    // loop thru verts

    v = cube->Model.VertPtr;
    for (i = cube->Model.VertNum; i; i--, v++) {
        LightDelta.v[X] = light->x - v->x;
        LightDelta.v[Y] = light->y - v->y;
        LightDelta.v[Z] = light->z - v->z;

        squaredist = DotProduct(&LightDelta, &LightDelta);
        if (squaredist >= light->SquareReach)
            continue;

        FTOL((1 - squaredist / light->SquareReach) * 256, mul);

        v->r += (light->r * mul) >> 8;
        v->g += (light->g * mul) >> 8;
        v->b += (light->b * mul) >> 8;
    }
}
void AddCubeLightOmniNormal(CUBE_HEADER* cube, LIGHT* light) {
    WORLD_VERTEX* v;
    float squaredist, ang, dist;
    long mul;
    short i;

    // loop thru verts

    v = cube->Model.VertPtr;
    for (i = cube->Model.VertNum; i; i--, v++) {
        LightDelta.v[X] = light->x - v->x;
        LightDelta.v[Y] = light->y - v->y;
        LightDelta.v[Z] = light->z - v->z;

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
void AddCubeLightPermOmni(CUBE_HEADER* cube, LIGHT* light) {
    WORLD_POLY* p;
    WORLD_VERTEX** v;
    float squaredist;
    long mul;
    short i, j;
    long rgb[3];
    MODEL_RGB* col;

    // loop thru polys

    p = cube->Model.PolyPtr;
    for (i = 0; i < cube->Model.PolyNum; i++, p++) {
        v = &p->v0;
        col = (MODEL_RGB*)&p->rgb0;

        for (j = (p->Type & POLY_QUAD) ? 4 : 3; j; j--, v++, col++) {
            LightDelta.v[X] = light->x - (*v)->x;
            LightDelta.v[Y] = light->y - (*v)->y;
            LightDelta.v[Z] = light->z - (*v)->z;

            squaredist = DotProduct(&LightDelta, &LightDelta);
            if (squaredist < light->SquareReach) {
                FTOL((1 - squaredist / light->SquareReach) * 256, mul);

                rgb[0] = (light->r * mul) >> 8;
                rgb[1] = (light->g * mul) >> 8;
                rgb[2] = (light->b * mul) >> 8;

                ModelAddGouraud(col, rgb, col);
            }
        }
    }
}
void AddCubeLightPermOmniNormal(CUBE_HEADER* cube, LIGHT* light) {
    WORLD_POLY* p;
    WORLD_VERTEX** v;
    float squaredist, ang, dist;
    long mul;
    short i, j;
    long rgb[3];
    MODEL_RGB* col;

    // loop thru polys

    p = cube->Model.PolyPtr;
    for (i = 0; i < cube->Model.PolyNum; i++, p++) {
        v = &p->v0;
        col = (MODEL_RGB*)&p->rgb0;

        for (j = (p->Type & POLY_QUAD) ? 4 : 3; j; j--, v++, col++) {
            LightDelta.v[X] = light->x - (*v)->x;
            LightDelta.v[Y] = light->y - (*v)->y;
            LightDelta.v[Z] = light->z - (*v)->z;

            ang = DotProduct(&LightDelta, (FrVector3*)&(*v)->nx);
            if (ang > 0) {
                squaredist = DotProduct(&LightDelta, &LightDelta);
                if (squaredist < light->SquareReach) {
                    dist = (float)sqrt(squaredist);
                    FTOL(((1 - squaredist / light->SquareReach) * (ang / dist)) * 256, mul);

                    rgb[0] = (light->r * mul) >> 8;
                    rgb[1] = (light->g * mul) >> 8;
                    rgb[2] = (light->b * mul) >> 8;

                    ModelAddGouraud(col, rgb, col);
                }
            }
        }
    }
}
void AddCubeLightPermSpot(CUBE_HEADER* cube, LIGHT* light) {
    WORLD_POLY* p;
    WORLD_VERTEX** v;
    float squaredist, cone, dist;
    long mul;
    short i, j;
    long rgb[3];
    MODEL_RGB* col;

    // loop thru polys

    p = cube->Model.PolyPtr;
    for (i = 0; i < cube->Model.PolyNum; i++, p++) {
        v = &p->v0;
        col = (MODEL_RGB*)&p->rgb0;

        for (j = (p->Type & POLY_QUAD) ? 4 : 3; j; j--, v++, col++) {
            LightDelta.v[X] = light->x - (*v)->x;
            LightDelta.v[Y] = light->y - (*v)->y;
            LightDelta.v[Z] = light->z - (*v)->z;

            squaredist = DotProduct(&LightDelta, &LightDelta);
            if (squaredist < light->SquareReach) {
                dist = (float)sqrt(squaredist);
                cone = (-DotProduct(&light->DirMatrix.mv[Z], &LightDelta) / dist - 1) * light->ConeMul + 1;
                if (cone > 0) {
                    FTOL(((1 - squaredist / light->SquareReach) * cone) * 256, mul);

                    rgb[0] = (light->r * mul) >> 8;
                    rgb[1] = (light->g * mul) >> 8;
                    rgb[2] = (light->b * mul) >> 8;

                    ModelAddGouraud(col, rgb, col);
                }
            }
        }
    }
}
void AddCubeLightPermSpotNormal(CUBE_HEADER* cube, LIGHT* light) {
    WORLD_POLY* p;
    WORLD_VERTEX** v;
    float squaredist, ang, cone, dist;
    long mul;
    short i, j;
    long rgb[3];
    MODEL_RGB* col;

    // loop thru polys

    p = cube->Model.PolyPtr;
    for (i = 0; i < cube->Model.PolyNum; i++, p++) {
        v = &p->v0;
        col = (MODEL_RGB*)&p->rgb0;

        for (j = (p->Type & POLY_QUAD) ? 4 : 3; j; j--, v++, col++) {
            LightDelta.v[X] = light->x - (*v)->x;
            LightDelta.v[Y] = light->y - (*v)->y;
            LightDelta.v[Z] = light->z - (*v)->z;

            ang = DotProduct(&LightDelta, (FrVector3*)&(*v)->nx);
            if (ang > 0) {
                squaredist = DotProduct(&LightDelta, &LightDelta);
                if (squaredist < light->SquareReach) {
                    dist = (float)sqrt(squaredist);
                    cone =
                        (-DotProduct(&light->DirMatrix.mv[Z], &LightDelta) / dist - 1) * light->ConeMul + 1;
                    if (cone > 0) {
                        FTOL(((1 - squaredist / light->SquareReach) * (ang / dist) * cone) * 256, mul);

                        rgb[0] = (light->r * mul) >> 8;
                        rgb[1] = (light->g * mul) >> 8;
                        rgb[2] = (light->b * mul) >> 8;

                        ModelAddGouraud(col, rgb, col);
                    }
                }
            }
        }
    }
}
void AddCubeLightSpot(CUBE_HEADER* cube, LIGHT* light) {
    WORLD_VERTEX* v;
    float squaredist, cone, dist;
    long mul;
    short i;

    // loop thru verts

    v = cube->Model.VertPtr;
    for (i = cube->Model.VertNum; i; i--, v++) {
        LightDelta.v[X] = light->x - v->x;
        LightDelta.v[Y] = light->y - v->y;
        LightDelta.v[Z] = light->z - v->z;

        squaredist = DotProduct(&LightDelta, &LightDelta);
        if (squaredist >= light->SquareReach)
            continue;

        dist = (float)sqrt(squaredist);

        cone = (-DotProduct(&light->DirMatrix.mv[Z], &LightDelta) / dist - 1) * light->ConeMul + 1;
        if (cone <= 0)
            continue;

        FTOL(((1 - squaredist / light->SquareReach) * cone) * 256, mul);

        v->r += (light->r * mul) >> 8;
        v->g += (light->g * mul) >> 8;
        v->b += (light->b * mul) >> 8;
    }
}
void AddCubeLightSpotNormal(CUBE_HEADER* cube, LIGHT* light) {
    WORLD_VERTEX* v;
    float squaredist, ang, cone, dist;
    long mul;
    short i;

    // loop thru verts

    v = cube->Model.VertPtr;
    for (i = cube->Model.VertNum; i; i--, v++) {
        LightDelta.v[X] = light->x - v->x;
        LightDelta.v[Y] = light->y - v->y;
        LightDelta.v[Z] = light->z - v->z;

        ang = DotProduct(&LightDelta, (FrVector3*)&v->nx);
        if (ang <= 0)
            continue;

        squaredist = DotProduct(&LightDelta, &LightDelta);
        if (squaredist >= light->SquareReach)
            continue;

        dist = (float)sqrt(squaredist);

        cone = (-DotProduct(&light->DirMatrix.mv[Z], &LightDelta) / dist - 1) * light->ConeMul + 1;
        if (cone <= 0)
            continue;

        FTOL(((1 - squaredist / light->SquareReach) * (ang / dist) * cone) * 256, mul);

        v->r += (light->r * mul) >> 8;
        v->g += (light->g * mul) >> 8;
        v->b += (light->b * mul) >> 8;
    }
}
void AddModelLightPermOmni(MODEL* model, LIGHT* light, FrVector3* pos) {
    MODEL_POLY* p;
    MODEL_VERTEX** v;
    float squaredist;
    long mul, vcount;
    short i, j;
    long rgb[3];
    POLY_RGB* col;

    // loop thru polys

    col = model->PolyRGB;
    p = model->PolyPtr;

    for (i = 0; i < model->PolyNum; i++, p++, col++) {
        v = &p->v0;

        vcount = (p->Type & POLY_QUAD) ? 4 : 3;
        for (j = 0; j < vcount; j++, v++) {
            LightDelta.v[X] = pos->v[X] - (*v)->x;
            LightDelta.v[Y] = pos->v[Y] - (*v)->y;
            LightDelta.v[Z] = pos->v[Z] - (*v)->z;

            squaredist = DotProduct(&LightDelta, &LightDelta);
            if (squaredist < light->SquareReach) {
                FTOL((1 - squaredist / light->SquareReach) * 256, mul);

                rgb[0] = (light->r * mul) >> 8;
                rgb[1] = (light->g * mul) >> 8;
                rgb[2] = (light->b * mul) >> 8;

                ModelAddGouraud(&col->rgb[j], rgb, &col->rgb[j]);
            }
        }
    }
}
void AddModelLightPermOmniNormal(MODEL* model, LIGHT* light, FrVector3* pos) {
    MODEL_POLY* p;
    MODEL_VERTEX** v;
    float squaredist, ang, dist;
    long mul, vcount;
    short i, j;
    long rgb[3];
    POLY_RGB* col;

    // loop thru polys

    col = model->PolyRGB;
    p = model->PolyPtr;

    for (i = 0; i < model->PolyNum; i++, p++, col++) {
        v = &p->v0;

        vcount = (p->Type & POLY_QUAD) ? 4 : 3;
        for (j = 0; j < vcount; j++, v++) {
            LightDelta.v[X] = pos->v[X] - (*v)->x;
            LightDelta.v[Y] = pos->v[Y] - (*v)->y;
            LightDelta.v[Z] = pos->v[Z] - (*v)->z;

            ang = DotProduct(&LightDelta, (FrVector3*)&(*v)->nx);
            if (ang > 0) {
                squaredist = DotProduct(&LightDelta, &LightDelta);
                if (squaredist < light->SquareReach) {
                    dist = (float)sqrt(squaredist);
                    FTOL(((1 - squaredist / light->SquareReach) * (ang / dist)) * 256, mul);

                    rgb[0] = (light->r * mul) >> 8;
                    rgb[1] = (light->g * mul) >> 8;
                    rgb[2] = (light->b * mul) >> 8;

                    ModelAddGouraud(&col->rgb[j], rgb, &col->rgb[j]);
                }
            }
        }
    }
}
void AddModelLightPermSpot(MODEL* model, LIGHT* light, FrVector3* pos, FrVector3* dir) {
    MODEL_POLY* p;
    MODEL_VERTEX** v;
    float squaredist, dist, cone;
    long mul, vcount;
    short i, j;
    long rgb[3];
    POLY_RGB* col;

    // loop thru polys

    col = model->PolyRGB;
    p = model->PolyPtr;

    for (i = 0; i < model->PolyNum; i++, p++, col++) {
        v = &p->v0;

        vcount = (p->Type & POLY_QUAD) ? 4 : 3;
        for (j = 0; j < vcount; j++, v++) {
            LightDelta.v[X] = pos->v[X] - (*v)->x;
            LightDelta.v[Y] = pos->v[Y] - (*v)->y;
            LightDelta.v[Z] = pos->v[Z] - (*v)->z;

            squaredist = DotProduct(&LightDelta, &LightDelta);
            if (squaredist < light->SquareReach) {
                dist = (float)sqrt(squaredist);
                cone = (-DotProduct(dir, &LightDelta) / dist - 1) * light->ConeMul + 1;
                if (cone > 0) {
                    FTOL(((1 - squaredist / light->SquareReach) * cone) * 256, mul);

                    rgb[0] = (light->r * mul) >> 8;
                    rgb[1] = (light->g * mul) >> 8;
                    rgb[2] = (light->b * mul) >> 8;

                    ModelAddGouraud(&col->rgb[j], rgb, &col->rgb[j]);
                }
            }
        }
    }
}
void AddModelLightPermSpotNormal(MODEL* model, LIGHT* light, FrVector3* pos, FrVector3* dir) {
    MODEL_POLY* p;
    MODEL_VERTEX** v;
    float squaredist, ang, dist, cone;
    long mul, vcount;
    short i, j;
    long rgb[3];
    POLY_RGB* col;

    // loop thru polys

    col = model->PolyRGB;
    p = model->PolyPtr;

    for (i = 0; i < model->PolyNum; i++, p++, col++) {
        v = &p->v0;

        vcount = (p->Type & POLY_QUAD) ? 4 : 3;
        for (j = 0; j < vcount; j++, v++) {
            LightDelta.v[X] = pos->v[X] - (*v)->x;
            LightDelta.v[Y] = pos->v[Y] - (*v)->y;
            LightDelta.v[Z] = pos->v[Z] - (*v)->z;

            ang = DotProduct(&LightDelta, (FrVector3*)&(*v)->nx);
            if (ang > 0) {
                squaredist = DotProduct(&LightDelta, &LightDelta);
                if (squaredist < light->SquareReach) {
                    dist = (float)sqrt(squaredist);
                    cone = (-DotProduct(dir, &LightDelta) / dist - 1) * light->ConeMul + 1;
                    if (cone > 0) {
                        FTOL(((1 - squaredist / light->SquareReach) * (ang / dist) * cone) * 256, mul);

                        rgb[0] = (light->r * mul) >> 8;
                        rgb[1] = (light->g * mul) >> 8;
                        rgb[2] = (light->b * mul) >> 8;

                        ModelAddGouraud(&col->rgb[j], rgb, &col->rgb[j]);
                    }
                }
            }
        }
    }
}
void AddPermLight(LIGHT* light) {
    short i;
    float dx, dy, dz;
    CUBE_HEADER* cube;

    // valid light?

    if (!light->Flag)
        return;

    // make sure all vars up to date

    ProcessOneLight(light);

    // loop thru cubes

    cube = World.Cube;

    for (i = 0; i < World.CubeNum; i++, cube++) {

        // bounding boxes qualify?

        if (cube->Xmin > light->Xmax || cube->Xmax < light->Xmin || cube->Ymin > light->Ymax ||
            cube->Ymax < light->Ymin || cube->Zmin > light->Zmax || cube->Zmax < light->Zmin)
            continue;

        // radius test qualify?

        dx = cube->CentreX - light->x;
        dy = cube->CentreY - light->y;
        dz = cube->CentreZ - light->z;
        if ((float)sqrt(dx * dx + dy * dy + dz * dz) > light->Reach + cube->Radius)
            continue;

        // yep, do it

        switch (light->Type) {
            case LIGHT_OMNI:
                AddCubeLightPermOmni(cube, light);
                break;
            case LIGHT_OMNINORMAL:
                AddCubeLightPermOmniNormal(cube, light);
                break;
            case LIGHT_SPOT:
                AddCubeLightPermSpot(cube, light);
                break;
            case LIGHT_SPOTNORMAL:
                AddCubeLightPermSpotNormal(cube, light);
                break;
        }
    }
}
void AddPermLightInstance(LIGHT* light) {
    FrInvalidateStaticInstances();
    short i, j;
    INSTANCE* inst;
    FrVector3 vec, pos, dir;
    MODEL* model;
    POLY_RGB* savergb;

    // valid light?

    if (!light->Flag)
        return;

    // make sure all vars up to date

    ProcessOneLight(light);

    // loop thru instances

    inst = Instances;

    for (i = 0; i < InstanceNum; i++, inst++) {

        // skip if 'mirror hide' instance

        if (inst->Flag & INSTANCE_HIDE)
            continue;

        // skip if not file lit

        if (inst->Flag & INSTANCE_NO_FILE_LIGHTS)
            continue;

        // loop thru LOD's for instance

        for (j = 0; j < InstanceModels[inst->Model].Count; j++) {

            // bounding boxes qualify?

            if (inst->Box.Xmin > light->Xmax || inst->Box.Xmax < light->Xmin ||
                inst->Box.Ymin > light->Ymax || inst->Box.Ymax < light->Ymin ||
                inst->Box.Zmin > light->Zmax || inst->Box.Zmax < light->Zmin)
                continue;

            // yep, go!

            model = &InstanceModels[inst->Model].Models[j];
            savergb = model->PolyRGB;
            model->PolyRGB = inst->rgb[j];

            SubVector((FrVector3*)&light->x, &inst->WorldPos, &vec);
            TransposeRotVector(&inst->WorldMatrix, &vec, &pos);

            switch (light->Type) {
                case LIGHT_OMNI:
                    AddModelLightPermOmni(model, light, &pos);
                    break;
                case LIGHT_OMNINORMAL:
                    AddModelLightPermOmniNormal(model, light, &pos);
                    break;
                case LIGHT_SPOT:
                    TransposeRotVector(&inst->WorldMatrix, &light->DirMatrix.mv[Z], &dir);
                    AddModelLightPermSpot(model, light, &pos, &dir);
                    break;
                case LIGHT_SPOTNORMAL:
                    TransposeRotVector(&inst->WorldMatrix, &light->DirMatrix.mv[Z], &dir);
                    AddModelLightPermSpotNormal(model, light, &pos, &dir);
                    break;
            }
            model->PolyRGB = savergb;
        }
    }
}
char CheckCubeLight(CUBE_HEADER* cube) {
    long i, flag;
    float dist, cone, conemul;
    LIGHT* l;

    // not if lights off

    if (!RenderSettings.Light)
        return FALSE;

    // loop thru all fixed lights

    flag = 0;

    for (i = 0; i < AffectFixedLightCount; i++) {
        l = AffectFixedLights[i];

        // bounding box test

        if (cube->Xmin > l->Xmax || cube->Xmax < l->Xmin || cube->Ymin > l->Ymax || cube->Ymax < l->Ymin ||
            cube->Zmin > l->Zmax || cube->Zmax < l->Zmin)
            continue;

        // radius test

        LightDelta.v[X] = cube->CentreX - l->x;
        LightDelta.v[Y] = cube->CentreY - l->y;
        LightDelta.v[Z] = cube->CentreZ - l->z;

        dist = Length(&LightDelta);
        if (dist > l->Reach + cube->Radius)
            continue;

        // cone test if spot

        if ((l->Type == LIGHT_SPOT || l->Type == LIGHT_SPOTNORMAL) && dist > cube->Radius) {
            conemul = 1 / (cube->Radius / dist + l->Cone / 180);
            cone = (DotProduct(&l->DirMatrix.mv[Z], &LightDelta) / dist - 1) * conemul + 1;
            if (cone <= 0)
                continue;
        }

        // yep, do it

        if (collectCubeLights) {
            AffectObjectLights[AffectObjectLightCount++] = l;
            flag++;
            continue;
        }
        switch (l->Type) {
            case LIGHT_OMNI:
                if (flag)
                    AddCubeLightOmni(cube, l);
                else
                    SetCubeLightOmni(cube, l);
                break;
            case LIGHT_OMNINORMAL:
                if (flag)
                    AddCubeLightOmniNormal(cube, l);
                else
                    SetCubeLightOmniNormal(cube, l);
                break;
            case LIGHT_SPOT:
                if (flag)
                    AddCubeLightSpot(cube, l);
                else
                    SetCubeLightSpot(cube, l);
                break;
            case LIGHT_SPOTNORMAL:
                if (flag)
                    AddCubeLightSpotNormal(cube, l);
                else
                    SetCubeLightSpotNormal(cube, l);
                break;
        }
        flag++;
    }

    // return result

    return (char)flag;
}
short FrCollectCubeLightList(CUBE_HEADER* cube) {
    AffectObjectLightCount = 0;
    collectCubeLights = true;
    CheckCubeLight(cube);
    collectCubeLights = false;
    return AffectObjectLightCount;
}
short CheckInstanceLight(INSTANCE* inst, float rad) {
    long i;
    LIGHT* l;
    float dist, cone, conemul;
    BOUNDING_BOX* box = &inst->Box;
    FrVector3* pos = &inst->WorldPos;

    // not if lights off

    if (!RenderSettings.Light)
        return FALSE;

    // zero affecting lights list

    AffectObjectLightCount = 0;

    // loop thru 'affect fixed' lights

    for (i = 0; i < AffectFixedLightCount; i++) {
        l = AffectFixedLights[i];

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

        // yep, add light to list

        AffectObjectLights[AffectObjectLightCount++] = l;
    }

    // return affecting count

    return AffectObjectLightCount;
}
void SetCubeLightOmni(CUBE_HEADER* cube, LIGHT* light) {
    WORLD_VERTEX* v;
    float squaredist;
    long mul;
    short i;

    // loop thru verts

    v = cube->Model.VertPtr;
    for (i = cube->Model.VertNum; i; i--, v++) {
        LightDelta.v[X] = light->x - v->x;
        LightDelta.v[Y] = light->y - v->y;
        LightDelta.v[Z] = light->z - v->z;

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
void SetCubeLightOmniNormal(CUBE_HEADER* cube, LIGHT* light) {
    WORLD_VERTEX* v;
    float squaredist, ang, dist;
    long mul;
    short i;

    // loop thru verts

    v = cube->Model.VertPtr;
    for (i = cube->Model.VertNum; i; i--, v++) {
        LightDelta.v[X] = light->x - v->x;
        LightDelta.v[Y] = light->y - v->y;
        LightDelta.v[Z] = light->z - v->z;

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
void SetCubeLightSpot(CUBE_HEADER* cube, LIGHT* light) {
    WORLD_VERTEX* v;
    float squaredist, cone, dist;
    long mul;
    short i;

    // loop thru verts

    v = cube->Model.VertPtr;
    for (i = cube->Model.VertNum; i; i--, v++) {
        LightDelta.v[X] = light->x - v->x;
        LightDelta.v[Y] = light->y - v->y;
        LightDelta.v[Z] = light->z - v->z;

        squaredist = DotProduct(&LightDelta, &LightDelta);
        if (squaredist >= light->SquareReach) {
            v->r = v->g = v->b = 0;
            continue;
        }

        dist = (float)sqrt(squaredist);

        cone = (-DotProduct(&light->DirMatrix.mv[Z], &LightDelta) / dist - 1) * light->ConeMul + 1;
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
void SetCubeLightSpotNormal(CUBE_HEADER* cube, LIGHT* light) {
    WORLD_VERTEX* v;
    float squaredist, ang, cone, dist;
    long mul;
    short i;

    // loop thru verts

    v = cube->Model.VertPtr;
    for (i = cube->Model.VertNum; i; i--, v++) {
        LightDelta.v[X] = light->x - v->x;
        LightDelta.v[Y] = light->y - v->y;
        LightDelta.v[Z] = light->z - v->z;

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

        cone = (-DotProduct(&light->DirMatrix.mv[Z], &LightDelta) / dist - 1) * light->ConeMul + 1;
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
