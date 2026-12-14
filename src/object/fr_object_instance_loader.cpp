#include "render/fr_render_scene_visibility.h"
#include "render/fr_render_cpu_profile.h"
#include "render/fr_render_frontend_scene.h"
#include <cstdlib>
#include "system/fr_system_engine_headers.h"
#include "object/fr_object_instances.h"
#include "system/fr_system_graphics_device.h"
#include "render/fr_render_mirrors.h"
#include "render/fr_render_distance.h"
void DrawInstances(void) {
    static fr::CpuProfile<3> timing("instances", {"visibility", "lighting", "draw"});
    timing.begin();
    short flag;
    long i, lod, visflag, lit;
    float z;
    MODEL* model;
    INSTANCE* inst;
    POLY_RGB* savergb;

    // loop thru all instances

    static fr::VisibilityTree hierarchy;
    static std::vector<unsigned> candidates;
    static size_t revision = 0;
    static long count = -1;
    struct LightingSelection {
        size_t revision = 0, instances = 0;
        BOUNDING_BOX box{};
        FrVector3 position{};
        float radius = 0;
        std::vector<LIGHT*> lights;
    };
    static std::vector<LightingSelection> lighting;
    lighting.resize(InstanceNum);
    static const bool flat = std::getenv("FREEVOLT_FLAT_VISIBILITY") != nullptr;
    if (EditMode || flat) {
        candidates.resize(InstanceNum);
        std::iota(candidates.begin(), candidates.end(), 0u);
        revision = 0;
    } else {
        if (revision != FrStaticInstanceRevision() || count != InstanceNum) {
            std::vector<fr::VisibilityTree::Sphere> bounds;
            bounds.reserve(InstanceNum);
            for (long n = 0; n < InstanceNum; ++n) {
                const auto& item = Instances[n];
                bounds.push_back({{item.WorldPos.v[0], item.WorldPos.v[1], item.WorldPos.v[2]},
                                  InstanceModels[item.Model].Models[0].Radius});
            }
            hierarchy.build(bounds);
            revision = FrStaticInstanceRevision();
            count = InstanceNum;
        }
        hierarchy.query(
            [](const fr::VisibilityTree::Sphere& sphere) {
                FrVector3 centre{{sphere.centre[0], sphere.centre[1], sphere.centre[2]}};
                float depth;
                return TestSphereToFrustum(&centre, sphere.radius, &depth) != SPHERE_OUT;
            },
            candidates);
    }
    for (unsigned candidate : candidates) {
        i = long(candidate);
        inst = &Instances[i];

        // skip if mirror hide and mirrors off

        if ((inst->Flag & INSTANCE_HIDE) && !RenderSettings.Mirror)
            continue;

        // skip if turned off

        if (!RenderSettings.Instance && !inst->Priority && !(inst->Flag & INSTANCE_HIDE))
            continue;

        // skip if 'no object collision' flag set

        if (inst->Flag & INSTANCE_NO_OBJECT_COLLISION && !EditMode)
            continue;

        // visicube reject?

        if (inst->VisiMask & CamVisiMask)
            continue;

        // reset draw flag

        flag = MODEL_PLAIN;

        // skip if offscreen

        model = InstanceModels[inst->Model].Models;

        visflag = TestSphereToFrustum(&inst->WorldPos, model->Radius, &z);
        if (visflag == SPHERE_OUT)
            continue;
        if (z > 16000 && model->Radius * 64 < z && FrDistantDetailsActive() &&
            !inst->Priority && !(inst->Flag & INSTANCE_HIDE) && !inst->MirrorFlag)
            continue;
        if (visflag == SPHERE_IN)
            flag |= MODEL_DONOTCLIP;
        if (z - model->Radius < RenderSettings.NearClip)
            flag |= MODEL_NEARCLIP;

        // calc lod

        //      flod = z / inst->LodBias - 1;
        //      if (flod < 0) flod = 0;
        //      FTOL(flod, lod);
        //      if (lod > InstanceModels[inst->Model].Count - 1) lod = InstanceModels[inst->Model].Count - 1;
        lod = 0;

        // calc model

        model += lod;

        // re-point model rgb

        savergb = model->PolyRGB;
        model->PolyRGB = inst->rgb[lod];

        // in fog?

        if (z + model->Radius > RenderSettings.FogStart && DxState.Fog) {
            ModelVertFog = (inst->WorldPos.v[1] - RenderSettings.VertFogStart) * RenderSettings.VertFogMul;
            if (ModelVertFog < 0)
                ModelVertFog = 0;
            if (ModelVertFog > 255)
                ModelVertFog = 255;

            flag |= MODEL_FOG;
            FOG_ON();
        }

        timing.mark(0);
        // in light?

        if (!(inst->Flag & INSTANCE_HIDE)) {
            auto& selection = lighting[candidate];
            if (!EditMode && selection.revision == FrFixedLightsRevision() &&
                selection.instances == FrStaticInstanceRevision() && selection.radius == model->Radius &&
                !memcmp(&selection.box, &inst->Box, sizeof(inst->Box)) &&
                !memcmp(&selection.position, &inst->WorldPos, sizeof(inst->WorldPos))) {
                extern short AffectObjectLightCount;
                extern LIGHT* AffectObjectLights[LIGHT_MAX];
                AffectObjectLightCount = short(selection.lights.size());
                std::copy(selection.lights.begin(), selection.lights.end(), AffectObjectLights);
                lit = AffectObjectLightCount;
            } else {
                lit = CheckInstanceLight(inst, model->Radius);
                extern LIGHT* AffectObjectLights[LIGHT_MAX];
                selection.lights.assign(AffectObjectLights, AffectObjectLights + lit);
                selection.revision = FrFixedLightsRevision();
                selection.instances = FrStaticInstanceRevision();
                selection.radius = model->Radius;
                selection.box = inst->Box;
                selection.position = inst->WorldPos;
            }

            if (lit) {
                flag |= MODEL_LIT;
            }
        }

        // env map?

        if (inst->Flag & INSTANCE_ENV) {
            flag |= MODEL_ENV;
            SetEnvStatic(&inst->WorldPos, &inst->WorldMatrix, inst->EnvRGB, 0.0f, 0.0f, 1.0f);
        }

        // reflect?

        if (!(inst->Flag & INSTANCE_NO_MIRROR) && inst->MirrorFlag && RenderSettings.Mirror) {
            if (ViewCameraPos.v[Y] < inst->MirrorHeight) {
                MirrorHeight = inst->MirrorHeight;
                flag |= MODEL_MIRROR;
            }
        }

        // PC level assets use the level's mirror distance for every instance.
        // The engine fluorescent-lamp override (1100) exposes ceiling geometry
        // that should already have faded out on the PC Supermarket tracks.
        if ((flag & MODEL_LIT) && !FrPrepareInstanceLighting(inst, &inst->WorldMatrix, &inst->WorldPos, flag))
            AddModelLight(model, &inst->WorldPos, &inst->WorldMatrix);
        timing.mark(1);
        DrawModel(model, &inst->WorldMatrix, &inst->WorldPos, flag);
        timing.mark(2);
        FrClearInstanceLighting();
        // reset render states?

        if (flag & MODEL_FOG)
            FOG_OFF();

        // restore model rgb

        model->PolyRGB = savergb;
    }
    timing.end();
}
