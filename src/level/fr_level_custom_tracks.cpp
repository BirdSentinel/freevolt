// PC custom animation format, implemented against Free-Volt's engine physics.
#include <array>
#include <map>
#include <vector>
#include <string>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <filesystem>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include "system/fr_system_engine_headers.h"
#include "editor/fr_editor_object.h"
#include "physics/fr_physics_platform_motion.h"
#undef bool
void FrRegisterTrackModel(MODEL*, bool);
void FrCheckTrackModelTextures(MODEL*);
namespace {
struct Pose {
    FrVector3 translation{{0, 0, 0}}, axis{{0, 1, 0}};
    float angle = 0;
    int visible = -1;
};
struct Bone {
    int model = -1, parent = 0;
    bool present = false;
    Pose offset;
};
struct Key {
    float duration = 1;
    int interpolation = 0;
    std::array<Pose, 16> poses;
};
struct Animation {
    int mode = 0;
    bool trigger = false, once = false;
    std::array<Bone, 16> bones;
    std::vector<Key> keys;
};
std::map<int, Animation> animations;
std::map<int, std::string> models;
std::filesystem::path directory;
struct Part {
    MODEL model{};
    Animation* animation = nullptr;
    int bone = 0;
    FrVector3 origin{};
    FrMatrix3 basis{};
    double time = 0;
    bool visible = true;
    bool poseReady = false;
};
std::vector<NEWBODY*> platforms;
int liveParts = 0;
double movement = 0;
bool testView = false;
NEWBODY* ridePlatform = nullptr;
FrMatrix3 rotation(const Pose& pose, float fraction = 1) {
    FrMatrix3 result;
    float len = std::sqrt(DotProduct(&pose.axis, &pose.axis));
    if (len < .00001f) {
        SetMatUnit(&result);
        return result;
    }
    BuildRotation3D(pose.axis.v[0] / len, pose.axis.v[1] / len, pose.axis.v[2] / len,
                    pose.angle * fraction * PI / 180.f, &result);
    return result;
}
void append(FrMatrix3& matrix, FrVector3& pos, Pose pose, float fraction) {
    FrMatrix3 delta = rotation(pose, fraction), combined;
    FrVector3 local = pose.translation, world;
    for (float& v : local.v)
        v *= fraction;
    VecMulMat(&local, &matrix, &world);
    VecPlusEqVec(&pos, &world);
    MatMulMat(&delta, &matrix, &combined);
    matrix = combined;
}
float eased(float t, int type) {
    switch (type) {
        case 1:
            return t * t;
        case 2:
            return 1 - (1 - t) * (1 - t);
        case 3:
            return t * t * (3 - 2 * t);
        case 4:
            return -4 * t * t * t + 6 * t * t - t;
        default:
            return t;
    }
}
void poseAt(const Part& part, int bone, double time, FrMatrix3& matrix, FrVector3& pos, bool& visible) {
    auto& anim = *part.animation;
    auto& b = anim.bones[bone];
    if (bone) {
        poseAt(part, b.parent, time, matrix, pos, visible);
    } else {
        matrix = part.basis;
        pos = part.origin;
        visible = true;
    }
    // Visibility is a per-bone keyframe state, not inherited from its parent
    // or ANDed with every previous frame. Unspecified values retain the last
    // explicit value; a later Visible true must restore a hidden model.
    visible = true;
    append(matrix, pos, b.offset, 1);
    for (auto& k : anim.keys) {
        const float amount = k.duration > 0 ? float((std::min)(time / double(k.duration), 1.0)) : 1.f;
        append(matrix, pos, k.poses[bone], eased(amount, k.interpolation));
        if (k.poses[bone].visible >= 0)
            visible = k.poses[bone].visible != 0;
        time -= k.duration;
        if (time <= 0)
            break;
    }
}
double animationTime(const Animation& anim, double elapsed) {
    double length = 0;
    for (const auto& k : anim.keys)
        length += k.duration;
    double t = (std::max)(0.0, elapsed);
    if (length <= 0)
        return 0; // every keyframe is instant
    if (anim.mode == 2) {
        t = std::fmod(t, 2 * length);
        if (t > length)
            t = 2 * length - t;
    } else if (anim.mode == 1)
        t = (std::min)(t, length);
    else
        t = std::fmod(t, length);
    return t;
}
void transportPoint(NEWBODY* body, FrVector3& point) {
    FrVector3 offset, local, result;
    VecMinusVec(&point, &body->Centre.OldPos, &offset);
    TransposeRotVector(&body->Centre.OldWMatrix, &offset, &local);
    VecMulMat(&local, &body->Centre.WMatrix, &result);
    VecPlusVec(&result, &body->Centre.Pos, &point);
}
void transportDirection(NEWBODY* body, FrVector3& direction) {
    FrVector3 local;
    TransposeRotVector(&body->Centre.OldWMatrix, &direction, &local);
    VecMulMat(&local, &body->Centre.WMatrix, &direction);
}
void moveSkids(NEWBODY* body) {
    // Keep the original skid renderer in world space, updating attached marks
    // once per physics step before new segments extend their moving endpoints.
    // Only the live ring contains drawable marks. Scanning all 8000 slots for
    // every animated part dominated movement even before any tyre marks existed.
    int index = (WHL_SkidHead - WHL_NSkids + SKID_MAX_SKIDS) % SKID_MAX_SKIDS;
    for (int i = 0; i < WHL_NSkids; ++i) {
        auto& skid = WHL_SkidMark[index];
        if (++index == SKID_MAX_SKIDS) index = 0;
        if (skid.Support != body)
            continue;
        for (int j = 0; j < 4; ++j) {
            VecMulMat(&skid.LocalCorner[j], &body->Centre.WMatrix, &skid.Corner[j]);
            VecPlusEqVec(&skid.Corner[j], &body->Centre.Pos);
        }
        for (int j = 0; j < 3; ++j)
            skid.Centre.v[j] = (skid.Corner[0].v[j] + skid.Corner[2].v[j]) * .5f;
        skid.VisiMask = 0;
    }
    for (auto* o = OBJ_ObjectHead; o; o = o->next)
        if (o->player) {
            for (auto& wheel : o->player->car.Wheel)
                if (wheel.Skid.Support == body) {
                    transportPoint(body, wheel.Skid.Pos);
                    transportDirection(body, wheel.Skid.Dir);
                    transportDirection(body, wheel.Skid.Normal);
                }
        }
}
void update(OBJECT* obj, bool advance) {
    auto& part = *static_cast<Part*>(obj->Data);
    auto& anim = *part.animation;
    if (advance && !anim.trigger)
        part.time += TimeStep;
    const double t = animationTime(anim, part.time);
    auto& body = obj->body;
    body.Centre.OldPos = body.Centre.Pos;
    body.Centre.OldWMatrix = body.Centre.WMatrix;
    poseAt(part, part.bone, t, body.Centre.WMatrix, body.Centre.Pos, part.visible);
    SetVecZero(&body.Centre.Vel);
    SetVecZero(&body.AngVel);
    auto& skin = body.CollSkin;
    skin.AllowObjColls = part.visible;
    // Held keys, start delays and completed animations need no mesh transform.
    // Still evaluate visibility and reset velocity/previous pose above. Use exact
    // equality so even very slow platform motion retains full physics accuracy.
    if (part.poseReady &&
        !memcmp(&body.Centre.Pos, &body.Centre.OldPos, sizeof(FrVector3)) &&
        !memcmp(&body.Centre.WMatrix, &body.Centre.OldWMatrix, sizeof(FrMatrix3)))
        return;
    part.poseReady = true;
    if (advance && TimeStep > 0) {
        VecMinusVec(&body.Centre.Pos, &body.Centre.OldPos, &body.Centre.Vel);
        VecDivScalar(&body.Centre.Vel, TimeStep);
        QUATERNION a, b, d;
        MatToQuat(&body.Centre.WMatrix, &a);
        MatToQuat(&body.Centre.OldWMatrix, &b);
        QuatMulInvQuat(&a, &b, &d);
        if (d.v[S] < 0)
            for (float& v : d.v)
                v = -v;
        float sine = std::sqrt(d.v[VX] * d.v[VX] + d.v[VY] * d.v[VY] + d.v[VZ] * d.v[VZ]);
        if (sine > .0000001f) {
            float scale = 2 * std::atan2(sine, d.v[S]) / (sine * TimeStep);
            for (int i = 0; i < 3; ++i)
                body.AngVel.v[i] = d.v[VX + i] * scale;
            movement += sine;
        }
    }
    if (advance)
        moveSkids(&body);
    MatToQuat(&body.Centre.WMatrix, &body.Centre.Quat);
    if (skin.NCollPolys) {
        memcpy(skin.WorldCollPoly, skin.CollPoly, sizeof(NEWCOLLPOLY) * skin.NCollPolys);
        RotTransCollPolys(skin.WorldCollPoly, skin.NCollPolys, &body.Centre.WMatrix, &body.Centre.Pos);
        ClearBBox(&skin.BBox);
        for (int i = 0; i < skin.NCollPolys; ++i) {
            auto& b = skin.WorldCollPoly[i].BBox;
            FrVector3 lo{{b.XMin, b.YMin, b.ZMin}}, hi{{b.XMax, b.YMax, b.ZMax}};
            AddPointToBBox(&skin.BBox, &lo);
            AddPointToBBox(&skin.BBox, &hi);
        }
        // The broad phase must also cover the previous platform pose.
        auto& b = skin.TightBBox;
        for (int mask = 0; mask < 8; ++mask) {
            FrVector3 local{
                {mask & 1 ? b.XMax : b.XMin, mask & 2 ? b.YMax : b.YMin, mask & 4 ? b.ZMax : b.ZMin}},
                world;
            VecMulMat(&local, &body.Centre.OldWMatrix, &world);
            VecPlusEqVec(&world, &body.Centre.OldPos);
            AddPointToBBox(&skin.BBox, &world);
        }
    }
}
void move(void* pointer) {
    update(static_cast<OBJECT*>(pointer), true);
}
void draw(void* pointer) {
    auto* obj = static_cast<OBJECT*>(pointer);
    auto& p = *static_cast<Part*>(obj->Data);
    if (p.visible)
        RenderObjectModel(&obj->body.Centre.WMatrix, &obj->body.Centre.Pos, &p.model, 0x808080, 0, 0, 1,
                          obj->renderflag, FALSE);
}
void release(void* pointer) {
    auto* obj = static_cast<OBJECT*>(pointer);
    auto* p = static_cast<Part*>(obj->Data);
    for (int i = 0; i < SKID_MAX_SKIDS; ++i)
        if (WHL_SkidMark[i].Support == &obj->body) {
            WHL_SkidMark[i].Support = nullptr;
            // A vanished support must not leave a floating decal behind.
            for (auto& corner : WHL_SkidMark[i].Corner)
                SetVecZero(&corner);
            SetVecZero(&WHL_SkidMark[i].Centre);
        }
    for (auto* o = OBJ_ObjectHead; o; o = o->next)
        if (o->player)
            for (auto& w : o->player->car.Wheel)
                if (w.Skid.Support == &obj->body) {
                    w.Skid.Support = nullptr;
                    w.Skid.Started = FALSE;
                }
    if (ridePlatform == &obj->body)
        ridePlatform = nullptr;
    platforms.erase(std::remove(platforms.begin(), platforms.end(), &obj->body), platforms.end());
    FrRegisterTrackModel(&p->model, false);
    FreeModel(&p->model, 1);
    DestroyCollPolys(obj->body.CollSkin.CollPoly);
    obj->body.CollSkin.CollPoly = nullptr;
    delete p;
    obj->Data = nullptr;
    --liveParts;
}
} // namespace
long FrMovingPlatformCount() {
    return static_cast<long>(platforms.size());
}
NEWBODY* FrMovingPlatformAt(long index) {
    return platforms[index];
}
long FrIsMovingPlatform(NEWBODY* body) {
    return std::find(platforms.begin(), platforms.end(), body) != platforms.end();
}
void FrPlatformPreviousPoint(NEWBODY* body, const FrVector3* oldPoint, FrVector3* transported) {
    *transported = *oldPoint;
    if (FrIsMovingPlatform(body))
        transportPoint(body, *transported);
}
void FrPlatformPointVelocity(NEWBODY* body, const FrVector3* worldPoint, FrVector3* velocity) {
    FrVector3 offset, local, previous;
    VecMinusVec(worldPoint, &body->Centre.Pos, &offset);
    if (!FrIsMovingPlatform(body)) {
        BodyPointVel(body, &offset, velocity);
        return;
    }
    if (TimeStep <= 0) {
        SetVecZero(velocity);
        return;
    }
    TransposeRotVector(&body->Centre.WMatrix, &offset, &local);
    VecMulMat(&local, &body->Centre.OldWMatrix, &previous);
    VecPlusEqVec(&previous, &body->Centre.OldPos);
    VecMinusVec(worldPoint, &previous, velocity);
    VecDivScalar(velocity, TimeStep);
}
void FrStorePlatformSkid(SKIDMARK* skid) {
    if (!skid->Support)
        return;
    for (int j = 0; j < 4; ++j) {
        FrVector3 offset;
        VecMinusVec(&skid->Corner[j], &skid->Support->Centre.Pos, &offset);
        TransposeRotVector(&skid->Support->Centre.WMatrix, &offset, &skid->LocalCorner[j]);
    }
}
void FrLoadCustomAnimations(const char* base) {
    if (liveParts)
        throw std::runtime_error("Custom animations still owned by previous level");
    animations.clear();
    models.clear();
    movement = 0;
    testView = false;
    ridePlatform = nullptr;
    directory = std::filesystem::path(base).parent_path() / "custom";
    // Track configuration is stored beside the .inf; keep compatibility with
    // earlier custom-folder packages as a fallback. Models remain in custom/.
    auto config = std::filesystem::path(base).parent_path() / "custom_animations.txt";
    if (!std::filesystem::exists(config))
        config = directory / "custom_animations.txt";
    std::ifstream file(config);
    Animation* anim = nullptr;
    int key = -1, bone = -1;
    std::string line;
    while (std::getline(file, line)) {
        line = line.substr(0, line.find(';'));
        std::istringstream row(line);
        std::string word;
        if (!(row >> word))
            continue;
        if (word == "MODEL") {
            int id;
            std::string name;
            if (row >> id >> std::quoted(name))
                models[id] = name;
            continue;
        }
        if (word == "ANIMATION") {
            anim = nullptr;
            key = bone = -1;
            continue;
        }
        if (word == "Slot") {
            int slot;
            row >> slot;
            if (slot < 0 || slot > 255)
                throw std::runtime_error("Invalid custom animation slot");
            anim = &animations[slot];
            continue;
        }
        if (!anim)
            continue;
        if (word == "KEYFRAME") {
            anim->keys.emplace_back();
            key = int(anim->keys.size()) - 1;
            bone = -1;
            continue;
        }
        if (word == "BONE") {
            bone = -1;
            continue;
        }
        if (word == "BoneID") {
            row >> bone;
            if (bone < 0 || bone >= 16)
                throw std::runtime_error("Invalid animation bone");
            if (key < 0)
                anim->bones[bone].present = true;
            continue;
        }
        if (word == "}") {
            bone = -1;
            continue;
        }
        if (word == "Mode")
            row >> anim->mode;
        if (word == "NeedsTrigger") {
            std::string value;
            row >> value;
            anim->trigger = value == "true";
        }
        if (word == "TriggerOnce") {
            std::string value;
            row >> value;
            anim->once = value == "true";
        }
        if (key >= 0) {
            if (word == "Time")
                row >> anim->keys[key].duration;
            if (word == "Type")
                row >> anim->keys[key].interpolation;
        }
        if (bone < 0)
            continue;
        auto& b = anim->bones[bone];
        auto& p = key < 0 ? b.offset : anim->keys[key].poses[bone];
        if (word == "ModelID")
            row >> b.model;
        if (word == "Parent")
            row >> b.parent;
        if (word == "Translation" || word == "OffsetTranslation")
            row >> p.translation.v[0] >> p.translation.v[1] >> p.translation.v[2];
        if (word == "RotationAxis" || word == "OffsetRotationAxis")
            row >> p.axis.v[0] >> p.axis.v[1] >> p.axis.v[2];
        if (word == "RotationAmount" || word == "OffsetRotationAmount")
            row >> p.angle;
        if (word == "Visible") {
            std::string value;
            row >> value;
            p.visible = value == "true";
        }
    }
    for (auto& [slot, a] : animations) {
        if (a.keys.empty())
            throw std::runtime_error("Custom animation has no keyframes");
        for (auto& k : a.keys)
            // Treat zero-length keyframes as instant steps.
            if (!std::isfinite(k.duration) || k.duration < 0)
                throw std::runtime_error("Invalid custom animation duration");
        for (int i = 1; i < 16; ++i)
            if (a.bones[i].present &&
                (a.bones[i].parent < 0 || a.bones[i].parent >= i || !a.bones[a.bones[i].parent].present))
                throw std::runtime_error("Invalid animation hierarchy");
    }
}
void FrCreateCustomAnimation(FILE_OBJECT* disk) {
    auto found = animations.find(disk->Flag[0]);
    if (found == animations.end())
        throw std::runtime_error("Missing custom animation slot");
    if (disk->Flag[2] && GameSettings.GameType == GAMETYPE_TRIAL)
        return;
    auto& animation = found->second;
    FrMatrix3 basis;
    basis.mv[U] = disk->Up;
    basis.mv[L] = disk->Look;
    CrossProduct(&basis.mv[U], &basis.mv[L], &basis.mv[R]);
    for (int i = 0; i < 16; ++i) {
        auto& bone = animation.bones[i];
        if (!bone.present || bone.model < 0)
            continue;
        auto model = models.find(bone.model);
        if (model == models.end())
            throw std::runtime_error("Missing custom model definition");
        auto path = directory / model->second;
        OBJECT* obj = OBJ_AllocObject();
        if (!obj)
            throw std::runtime_error("Too many custom objects");
        auto* p = new Part;
        obj->Data = p;
        obj->freehandler = release;
        ++liveParts;
        // The FOB offset delays the first frame; it is not a phase advance.
        p->animation = &animation;
        p->bone = i;
        p->basis = basis;
        p->origin = disk->Pos;
        p->time = -disk->Flag[1] * .1;
        obj->Type = 76;
        obj->DefaultModel = -1;
        obj->flag.Draw = obj->flag.Move = TRUE;
        obj->renderflag = {};
        obj->renderflag.light = obj->renderflag.reflect = obj->renderflag.fog = TRUE;
        obj->movementHandler = move;
        obj->renderhandler = draw;
        obj->CollType = COLL_TYPE_BODY;
        platforms.push_back(&obj->body);
        InitBodyDefault(&obj->body);
        SetBodyPos(&obj->body, &disk->Pos, &basis);
        memset(&obj->body.BodyInvInertia, 0, sizeof(FrMatrix3));
        memset(&obj->body.WorldInvInertia, 0, sizeof(FrMatrix3));
        if (!LoadModel(const_cast<char*>((path.string() + ".m").c_str()), &p->model, 0, 1, 0,
                       CurrentLevelInfo.ModelRGBper))
            throw std::runtime_error("Cannot load custom model");
        FrRegisterTrackModel(&p->model, true);
        auto& skin = obj->body.CollSkin;
        skin.CollType = BODY_COLL_POLY;
        skin.AllowWorldColls = FALSE;
        FILE* collision = fopen((path.string() + ".ncp").c_str(), "rb");
        if (collision) {
            skin.CollPoly = LoadNewCollPolys(collision, &skin.NCollPolys);
            fclose(collision);
            skin.WorldCollPoly = CreateCollPolys(skin.NCollPolys);
        }
        ClearBBox(&skin.TightBBox);
        for (int j = 0; j < skin.NCollPolys; ++j) {
            auto& b = skin.CollPoly[j].BBox;
            FrVector3 lo{{b.XMin, b.YMin, b.ZMin}}, hi{{b.XMax, b.YMax, b.ZMax}};
            AddPointToBBox(&skin.TightBBox, &lo);
            AddPointToBBox(&skin.TightBBox, &hi);
        }
        update(obj, false);
        MoveObjectToHead(obj);
    }
}
void FrTestCustomAnimationPoses() {
    FrLoadCustomAnimations("levels/pmt_springvst/pmt_springvst");
    auto found = animations.find(1);
    if (found == animations.end())
        throw std::runtime_error("Spring Visit petal animation missing");
    Part part;
    part.animation = &found->second;
    SetMatUnit(&part.basis);
    FrMatrix3 matrix;
    FrVector3 initial, falling;
    bool visible;
    poseAt(part, 1, .1, matrix, initial, visible);
    if (visible)
        throw std::runtime_error("Petals should be hidden during reset");
    poseAt(part, 1, 1.0, matrix, falling, visible);
    if (!visible || falling.v[Y] <= initial.v[Y] + 100)
        throw std::runtime_error("Spring Visit petals did not reappear and fall");
    poseAt(part, 1, animationTime(*part.animation, 4.35), matrix, initial, visible);
    if (visible)
        throw std::runtime_error("Looping petals did not reset visibility");
    if (animationTime(*part.animation, -3) != 0)
        throw std::runtime_error("Animation start delay advanced the pose");
    Animation sample;
    sample.keys.resize(3);
    sample.bones[1].parent = 0;
    sample.keys[0].poses[0].visible = 0;
    sample.keys[0].poses[1].visible = 0;
    sample.keys[1].poses[1].visible = 1;
    part.animation = &sample;
    poseAt(part, 1, 1.5, matrix, initial, visible);
    if (!visible)
        throw std::runtime_error("Hidden parent incorrectly hid its visible child");
    poseAt(part, 1, 2.5, matrix, initial, visible);
    if (!visible)
        throw std::runtime_error("Unspecified visibility did not retain previous state");
    sample.keys[1].poses[1].visible = -1;
    poseAt(part, 1, 2.5, matrix, initial, visible);
    if (visible)
        throw std::runtime_error("Unspecified visibility incorrectly restored hidden model");
    if ((std::abs)(eased(.25f, 1) - .0625f) > .0001f || (std::abs)(eased(.25f, 2) - .4375f) > .0001f)
        throw std::runtime_error("Animation smooth-start/end curves reversed");
    sample.mode = 2;
    if (animationTime(sample, 4) != 2)
        throw std::runtime_error("Reverse animation timing incorrect");
    sample.mode = 1;
    if (animationTime(sample, 4) != 3)
        throw std::runtime_error("Run-once animation timing incorrect");
    // Exercise an empty, wrapped, then full tyre-mark ring. Inactive slots may
    // retain an old support pointer, but must not be treated as live marks.
    const int savedHead = WHL_SkidHead, savedCount = WHL_NSkids;
    std::vector<SKIDMARK> savedSkids(WHL_SkidMark, WHL_SkidMark + SKID_MAX_SKIDS);
    memset(WHL_SkidMark, 0, sizeof(SKIDMARK) * SKID_MAX_SKIDS);
    NEWBODY support{}, otherSupport{};
    SetMatUnit(&support.Centre.WMatrix);
    support.Centre.Pos.v[X] = 10;
    for (int index : {0, 1, SKID_MAX_SKIDS - 1})
        WHL_SkidMark[index].Support = &support;
    WHL_SkidMark[2].Support = &otherSupport;
    WHL_SkidHead = 1;
    WHL_NSkids = 0;
    moveSkids(&support);
    if (WHL_SkidMark[0].Corner[0].v[X] != 0)
        throw std::runtime_error("Empty platform skid ring was updated");
    WHL_NSkids = 2;
    moveSkids(&support);
    if (WHL_SkidMark[0].Corner[0].v[X] != 10 ||
        WHL_SkidMark[SKID_MAX_SKIDS - 1].Corner[0].v[X] != 10 ||
        WHL_SkidMark[1].Corner[0].v[X] != 0)
        throw std::runtime_error("Wrapped platform skid ring updated the wrong marks");
    WHL_NSkids = SKID_MAX_SKIDS;
    moveSkids(&support);
    if (WHL_SkidMark[1].Corner[0].v[X] != 10 || WHL_SkidMark[2].Corner[0].v[X] != 0)
        throw std::runtime_error("Full platform skid ring lost support ownership");
    memcpy(WHL_SkidMark, savedSkids.data(), sizeof(SKIDMARK) * SKID_MAX_SKIDS);
    WHL_SkidHead = savedHead;
    WHL_NSkids = savedCount;

    Animation held;
    held.keys.resize(2);
    held.keys[0].poses[0].visible = 0;
    held.keys[1].poses[0].visible = 1;
    Part heldPart;
    heldPart.animation = &held;
    SetMatUnit(&heldPart.basis);
    OBJECT heldObject{};
    heldObject.Data = &heldPart;
    NEWCOLLPOLY localPoly{}, worldPoly{};
    localPoly.Plane.v[X] = 1;
    heldObject.body.CollSkin.NCollPolys = 1;
    heldObject.body.CollSkin.CollPoly = &localPoly;
    heldObject.body.CollSkin.WorldCollPoly = &worldPoly;
    update(&heldObject, false);
    const NEWCOLLPOLY initialPoly = worldPoly;
    heldPart.time = 1.5;
    heldObject.body.Centre.Vel.v[X] = 20;
    heldObject.body.AngVel.v[Y] = 1;
    update(&heldObject, false);
    if (!heldObject.body.CollSkin.AllowObjColls || heldObject.body.Centre.Vel.v[X] != 0 ||
        heldObject.body.AngVel.v[Y] != 0 || memcmp(&initialPoly, &worldPoly, sizeof(worldPoly)))
        throw std::runtime_error("Held platform failed to refresh visibility or stop velocity");
    heldPart.origin.v[X] = .000001f;
    update(&heldObject, false);
    if (heldObject.body.Centre.Pos.v[X] != heldPart.origin.v[X] ||
        worldPoly.BBox.XMin != heldPart.origin.v[X] || worldPoly.BBox.XMax != heldPart.origin.v[X])
        throw std::runtime_error("Small platform movement was discarded");
    FrLoadCustomAnimations("levels/frontend/frontend");
    puts("PASS custom animations: real Spring Visit petals, visibility inheritance, delay, loops and easing");
}
void FrCheckSpringPetals() {
    int petals = 0, visible = 0;
    for (auto* obj = OBJ_ObjectHead; obj; obj = obj->next)
        if (obj->Type == 76) {
            auto& part = *static_cast<Part*>(obj->Data);
            if (part.animation == &animations.at(1) && part.bone == 1) {
                ++petals;
                if (part.visible)
                    ++visible;
            }
        }
    if (!petals || !visible)
        throw std::runtime_error("Spring Visit has no visible falling petals");
    printf("PASS Spring Visit: %d of %d petal models visible\n", visible, petals);
}
void FrCheckFairground() {
    if (InstanceNum != 383 || liveParts < 100 || movement < .001)
        throw std::runtime_error("Fairground instances or animations missing");
    printf("PASS fairground: %ld instances, %d animated parts, motion=%f\n", InstanceNum, liveParts,
           movement);
}
void FrCheckCustomAnimations() {
    if (liveParts < 3 || movement < .001)
        throw std::runtime_error("Custom moving geometry did not animate");
    int collisionParts = 0;
    for (auto* o = OBJ_ObjectHead; o; o = o->next)
        if (o->Type == 76 && o->body.CollSkin.NCollPolys && o->body.CollSkin.WorldCollPoly)
            ++collisionParts;
    if (collisionParts != liveParts)
        throw std::runtime_error("Missing custom animation collision meshes");
    for (auto* o = OBJ_ObjectHead; o; o = o->next)
        if (o->Type == 76) {
            bool hit = false;
            for (int i = 0; i < o->body.CollSkin.NCollPolys && !hit; ++i) {
                auto& poly = o->body.CollSkin.WorldCollPoly[i];
                auto& b = poly.BBox;
                for (int x = 1; x < 4 && !hit; ++x)
                    for (int z = 1; z < 4 && !hit; ++z) {
                        FrVector3 from{{b.XMin + (b.XMax - b.XMin) * x / 4, b.YMin - 100,
                                        b.ZMin + (b.ZMax - b.ZMin) * z / 4}},
                            to = from;
                        to.v[Y] = b.YMax + 100;
                        PLANE plane;
                        FrVector3 local, world;
                        float depth, time;
                        hit =
                            SphereCollPoly(&from, &to, 5, &poly, &plane, &local, &world, &depth, &time) != 0;
                    }
            }
            if (!hit)
                throw std::runtime_error("Moving platform has no collidable top surface");
        }
    printf("PASS custom animation: %d moving models with collision, motion=%f\n", liveParts, movement);
}
void FrCheckAnimatedTrackTextures() {
    int count = 0;
    for (auto* obj = OBJ_ObjectHead; obj; obj = obj->next)
        if (obj->Type == 76) {
            auto& part = *static_cast<Part*>(obj->Data);
            FrCheckTrackModelTextures(&part.model);
            ++count;
        }
    if (!count || movement <= 0)
        throw std::runtime_error("Animated track models missing or not moving");
    printf("PASS animated track textures: %d moving models bound to track atlas\n", count);
}
void FrCustomAnimationTestView() {
    testView = true;
}
void FrCustomAnimationTestCamera() {
    if (!testView)
        return;
    for (auto* obj = OBJ_ObjectHead; obj; obj = obj->next)
        if (obj->Type == 76 && (!ridePlatform || ridePlatform == &obj->body)) {
            auto& box = obj->body.CollSkin.BBox;
            FrVector3 target{
                {(box.XMin + box.XMax) * .5f, (box.YMin + box.YMax) * .5f, (box.ZMin + box.ZMax) * .5f}};
            if (!obj->body.CollSkin.NCollPolys) {
                auto& part = *static_cast<Part*>(obj->Data);
                auto& m = part.model;
                FrVector3 centre{{(m.Xmin + m.Xmax) * .5f, (m.Ymin + m.Ymax) * .5f, (m.Zmin + m.Zmax) * .5f}};
                RotTransVector(&obj->body.Centre.WMatrix, &obj->body.Centre.Pos, &centre, &target);
                CAM_MainCamera->WPos = target;
                CAM_MainCamera->WPos.v[X] += 300;
                CAM_MainCamera->WPos.v[Z] -= 500;
                BuildLookMatrixForward(&CAM_MainCamera->WPos, &target, &CAM_MainCamera->WMatrix);
                break;
            }
            if (ridePlatform && PLR_LocalPlayer)
                target = PLR_LocalPlayer->car.Body->Centre.Pos;
            CAM_MainCamera->WPos = target;
            CAM_MainCamera->WPos.v[Y] -= ridePlatform ? 250 : 1500;
            CAM_MainCamera->WPos.v[Z] -= ridePlatform ? 400 : 2300;
            BuildLookMatrixForward(&CAM_MainCamera->WPos, &target, &CAM_MainCamera->WMatrix);
            break;
        }
}

namespace {
FrVector3 rideStart{}, skidLocal{};
SKIDMARK* rideSkid = nullptr;
unsigned long rideShadowCount = 0;
void rideControl(void*) {
    PLR_LocalPlayer->controls.digital = 0;
}
FrVector3 localPoint(NEWBODY* body, FrVector3 point) {
    FrVector3 offset, result;
    VecMinusVec(&point, &body->Centre.Pos, &offset);
    TransposeRotVector(&body->Centre.WMatrix, &offset, &result);
    return result;
}
} // namespace
void FrStartPlatformRideTest(long drop) {
    ridePlatform = nullptr;
    static size_t nextPlatform = 0;
    NEWBODY* selected = drop == 2 ? platforms[nextPlatform++ % platforms.size()] : nullptr;
    float area = 0;
    FrVector3 contact{};
    for (auto* body : platforms)
        for (int i = 0; i < body->CollSkin.NCollPolys; ++i) {
            if (selected && selected != body)
                continue;
            auto& poly = body->CollSkin.WorldCollPoly[i];
            auto& b = poly.BBox;
            if (poly.Plane.v[Y] > -.9999f)
                continue;
            float a = (b.XMax - b.XMin) * (b.ZMax - b.ZMin);
            if (a <= area)
                continue;
            for (int x = 1; x < 4; ++x)
                for (int z = 1; z < 4; ++z) {
                    FrVector3 from{{b.XMin + (b.XMax - b.XMin) * x / 4, b.YMin - 100,
                                    b.ZMin + (b.ZMax - b.ZMin) * z / 4}},
                        to = from;
                    to.v[Y] = b.YMax + 100;
                    PLANE plane;
                    FrVector3 local, world;
                    float depth, time;
                    if (SphereCollPoly(&from, &to, 5, &poly, &plane, &local, &world, &depth, &time)) {
                        area = a;
                        ridePlatform = body;
                        contact = world;
                    }
                }
        }
    if (!ridePlatform)
        throw std::runtime_error("No platform for riding regression");
    auto& car = PLR_LocalPlayer->car;
    FrVector3 position = contact;
    position.v[Y] -= drop == 1 ? 500 : 40;
    SetCarPos(&car, &position, &Identity);
    SetVecZero(&car.Body->AngVel);
    FrPlatformPointVelocity(ridePlatform, &position, &car.Body->Centre.Vel);
    if (drop == 1)
        car.Body->Centre.Vel.v[Y] += 6000;
    PLR_LocalPlayer->controlHandler = (CTRL_HANDLER)rideControl;
    for (auto* o = OBJ_ObjectHead; o; o = o->next)
        if (!o->body.CollSkin.AllowObjColls && !o->player) {
            MoveObjectToHead(o);
            break;
        }
    for (auto* o = OBJ_ObjectHead; o; o = o->next)
        if (&o->body == ridePlatform) {
            MoveObjectToHead(o);
            break;
        }
    car.Body->CollSkin.AllowObjColls = FALSE;
    rideShadowCount = FrPlatformShadowPolygons;
    SKIDMARK_START start{}, end{};
    start.Support = end.Support = ridePlatform;
    start.Pos = contact;
    start.Pos.v[Y] -= SKID_RAISE;
    start.Dir = {{1, 0, 0}};
    start.Normal = {{0, -1, 0}};
    start.Width = 5;
    end = start;
    end.Pos.v[X] += 50;
    rideSkid = AddSkid(&start, &end, 0x808080);
    skidLocal = localPoint(ridePlatform, rideSkid->Corner[0]);
    testView = true;
    printf("Platform ride fixture at %.1f %.1f %.1f\n", position.v[0], position.v[1], position.v[2]);
}
void FrCheckPlatformRide(long baseline) {
    if (!ridePlatform)
        throw std::runtime_error("Platform ride fixture missing");
    auto& car = PLR_LocalPlayer->car;
    auto local = localPoint(ridePlatform, car.Body->Centre.Pos);
    int contacts = 0;
    for (auto* c = car.WheelCollHead; c; c = c->Next)
        if (c->Body2 == ridePlatform)
            ++contacts;
    if (FrPlatformShadowPolygons == rideShadowCount)
        throw std::runtime_error("No shadow polygons projected onto moving platform");
    rideShadowCount = FrPlatformShadowPolygons;
    if (baseline == 1)
        rideStart = local;
    FrVector3 difference;
    VecMinusVec(&local, &rideStart, &difference);
    FrVector3 skid = localPoint(ridePlatform, rideSkid->Corner[0]), skidError;
    VecMinusVec(&skid, &skidLocal, &skidError);
    printf("Platform ride: contacts=%d drift=%.3f height=%.3f skid-error=%.4f\n", contacts,
           Length(&difference), difference.v[Y], Length(&skidError));
    if (baseline == 2) {
        if (Length(&difference) < 150)
            throw std::runtime_error("Driving did not leave the platform's stationary contact");
        return;
    }
    if (contacts < 2 || Length(&difference) > 15)
        throw std::runtime_error("Car lost moving-platform support");
    if (Length(&skidError) > .5f)
        throw std::runtime_error("Skid moved relative to platform");
}
