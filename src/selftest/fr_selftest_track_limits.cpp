#include <filesystem>
#include <stdexcept>
#include <cstdio>
#include <fstream>
#include "render/fr_render_frontend_scene.h"
#include "system/fr_system_engine_headers.h"
#include "render/fr_render_world.h"
#include "object/fr_object_pickups.h"
#include "render/fr_render_visibility.h"
#include "object/fr_object_instances.h"
#include "render/fr_render_sparks.h"

namespace {
void require(bool condition, const char* message) {
    if (!condition)
        throw std::runtime_error(message);
}
template <class T> void write(std::ofstream& f, const T& value) {
    f.write(reinterpret_cast<const char*>(&value), sizeof(value));
    require(!f.fail(), "Cannot write fixture");
}
void makeWorld(const char* path, int count, int index, int frames = 2) {
    std::ofstream f(path, std::ios::binary);
    require(!f.fail(), "Cannot open fixture");
    WORLD_HEADER header{1};
    write(f, header);
    CUBE_HEADER_LOAD cube{};
    cube.Radius = 200;
    cube.PolyNum = 1;
    cube.VertNum = 3;
    write(f, cube);
    WORLD_POLY_LOAD poly{};
    poly.Type = POLY_DOUBLE | POLY_TEXANIM;
    poly.Tpage = short(index);
    poly.vi1 = 1;
    poly.vi2 = 2;
    poly.c0 = poly.c1 = poly.c2 = 0xffffffff;
    write(f, poly);
    WORLD_VERTEX_LOAD v{};
    v.x = -50;
    v.y = -50;
    v.z = 100;
    write(f, v);
    v.x = 50;
    write(f, v);
    v.x = 0;
    v.y = 50;
    write(f, v);
    write(f, header);
    BIG_CUBE_HEADER_LOAD big{};
    big.Radius = 200;
    big.CubeNum = 1;
    write(f, big);
    write(f, 0L);
    write(f, long(count));
    if (count >= 0 && count < 100)
        for (int i = 0; i < count; ++i) {
            write(f, long(frames));
            if (frames > 0 && frames < 10)
                for (int j = 0; j < frames; ++j) {
                    TEXANIM_FRAME frame{};
                    frame.Tpage = j ? 63 : 26;
                    frame.Time = .1f;
                    write(f, frame);
                }
        }
    f.close();
}
} // namespace
void FrTestTrackLimits() {
    std::filesystem::create_directories("build/track-limit-fixture");
    char path[] = "build/track-limit-fixture/fixture.w";
    CurrentLevelInfo.WorldRGBper = 100;
    // More than the old 16 animations, with an index beyond the old table.
    for (int pass = 0; pass < 3; ++pass) {
        makeWorld(path, 32, 31);
        require(LoadWorld(path), "Extended animation world failed");
        auto* anim = World.Cube[0].Model.AnimPolyPtr[0].Anim;
        require(anim && anim->CurrentFrame->Tpage == 26, "Animation index was not resolved");
        TimeStep = .15f;
        ProcessTextureAnimations();
        require(anim->CurrentFrame->Tpage == 63, "Extended animation did not advance");
        FreeWorld();
    }
    // Reject malformed counts, empty frame lists and invalid indices, then reload.
    for (int kind = 0; kind < 4; ++kind) {
        makeWorld(path, kind == 0 ? -1 : kind == 1 ? 0x7fffffff : 32, kind == 2 ? 32 : 31, kind == 3 ? 0 : 2);
        bool rejected = false;
        try {
            LoadWorld(path);
        } catch (const std::runtime_error&) {
            rejected = true;
        }
        FreeWorld();
        require(rejected, "Malformed animation accepted");
    }
    makeWorld(path, 32, 31);
    require(LoadWorld(path), "Animation recovery failed");
    FreeWorld();
    // Real bitmap loader and track slot isolation at both extended boundaries.
    for (const char* suffix : {"a", "aa", "lb"})
        std::filesystem::copy_file("gamedata/levels/nhood1/nhood1a.bmp",
                                   std::string("build/track-limit-fixture/fixture") + suffix + ".bmp",
                                   std::filesystem::copy_options::overwrite_existing);
    {
        FrontendScene scene;
        scene.load("build/track-limit-fixture", "fixture");
        require(TexInfo[26].Texture && TexInfo[63].Texture, "Extended texture suffix/slot missing");
        require(TPAGE_CAR_START >= 64 && TPAGE_FX1 >= 64, "Track pages overlap game assets");
    }
    // Enumerate and load more distinct PRMs than the former 64-model pool.
    std::filesystem::create_directories("build/track-limit-fixture/models");
    for (int i = 0; i < 1024; ++i) {
        char name[128];
        sprintf(name, "build/track-limit-fixture/models/m%04d.prm", i);
        std::ofstream f(name, std::ios::binary);
        write(f, short(1));
        write(f, short(3));
        WORLD_POLY_LOAD p{};
        p.Type = POLY_DOUBLE;
        p.Tpage = -1;
        p.vi1 = 1;
        p.vi2 = 2;
        p.c0 = p.c1 = p.c2 = 0xffffffff;
        write(f, p);
        WORLD_VERTEX_LOAD v{};
        v.x = -1;
        write(f, v);
        v.x = 1;
        write(f, v);
        v.y = 1;
        write(f, v);
    }
    auto savedLevel = CurrentLevelInfo;
    strcpy(CurrentLevelInfo.szDir, "build/track-limit-fixture/models");
    CurrentLevelInfo.InstanceRGBper = 100;
    LoadInstanceModels();
    require(InstanceModelNum == 1024, "Extended PRM catalogue truncated");
    for (int i = 0; i < InstanceModelNum; ++i)
        require(InstanceModels[i].Count == 1, "PRM failed to load");
    FreeInstanceModels();
    CurrentLevelInfo = savedLevel;
    InitVisiBoxes();
    for (int i = 0; i < 1024; ++i) {
        auto* box = AllocVisiBox();
        require(box != nullptr, "Visibox pool truncated");
        box->Flag = 1;
    }
    require(!AllocVisiBox(), "Visibox pool overrun");
    InitVisiBoxes();
    InitFields();
    FrVector3 origin{}, size = {{1, 1, 1}}, direction = {{0, 1, 0}};
    FrMatrix3 matrix = IdentityMatrix;
    BBOX bounds{};
    for (int i = 0; i < 1024; ++i)
        require(AddLinearField(FIELD_PARENT_NONE, FIELD_PRIORITY_MAX, &origin, &matrix, &bounds, &size,
                               &direction, 1, 0, FIELD_FORCE) != nullptr,
                "Force field pool truncated");
    require(!AddLinearField(FIELD_PARENT_NONE, FIELD_PRIORITY_MAX, &origin, &matrix, &bounds, &size,
                            &direction, 1, 0, FIELD_FORCE),
            "Force field pool overrun");
    InitFields();
    InitSparks();
    for (int i = 0; i < 256; ++i) {
        auto* trail = GetFreeTrail(TRAIL_FIREWORK);
        require(trail != nullptr, "Trail pool truncated");
        for (int j = 0; j < 32; ++j)
            UpdateTrail(trail, &origin);
        require(trail->MaxTrails == 16, "Trail section count truncated");
    }
    require(!GetFreeTrail(TRAIL_FIREWORK), "Trail pool overrun");
    InitSparks();
    InitPickupArray();
    for (int i = 0; i < MAX_PICKUPS_NORMAL; ++i) {
        auto* p = AllocOnePickup(FALSE);
        require(p != nullptr, "Normal pickup capacity too small");
        p->Mode = PICKUP_STATE_INACTIVE;
    }
    require(!AllocOnePickup(FALSE), "Normal pickup used clone reserve");
    for (int i = 0; i < MAX_PICKUPS_CLONE; ++i) {
        auto* p = AllocOnePickup(TRUE);
        require(p != nullptr, "Clone reserve exhausted early");
        p->Mode = PICKUP_STATE_INACTIVE;
        p->Clone = TRUE;
    }
    require(!AllocOnePickup(TRUE), "Pickup pool overflow");
    InitPickupArray();
    puts("PASS extended track limits: dynamic animations/reload/malformed input, texture pages 26 and 63, "
         "192+64 pickup isolation");
}
