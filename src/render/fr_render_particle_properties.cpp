// Track-scoped particle parameters, independently implemented for Free-Volt.
#include <array>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <cmath>
#include <stdexcept>
#include <algorithm>
#include "system/fr_system_engine_headers.h"
#include "render/fr_render_sparks.h"
#undef bool
extern SPARK_DATA SparkData[SPARK_NTYPES];
extern TRAIL_DATA TrailData[TRAIL_NTYPES];
namespace {
std::array<SPARK_DATA, SPARK_NTYPES> defaults;
std::array<TRAIL_DATA, TRAIL_NTYPES> trailDefaults;
std::array<MATERIAL, MATERIAL_NTYPES> materialDefaults;
std::array<DUST, DUST_NTYPES> dustDefaults;
std::array<CORRUGATION, CORRUG_NTYPES> corrugationDefaults;
bool saved = false;
int testParticle = -1;
unsigned testSprayMask = 0;
std::string lower(std::string s) {
    for (char& c : s)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
void load(const std::filesystem::path& path) {
    std::ifstream file(path);
    if (!file)
        return;
    std::string line, section;
    int depth = 0, sectionDepth = -1, id = -1;
    std::vector<std::string> fields;
    auto finish = [&]() {
        if (id < 0)
            return;
        if (section == "material" && id < MATERIAL_NTYPES) {
            auto value = COL_MaterialInfo[id];
            for (auto& text : fields) {
                std::istringstream row(text);
                std::string key;
                row >> key;
                key = lower(key);
                struct Flag {
                    const char* name;
                    long bit;
                };
                const Flag flags[] = {{"spark", MATERIAL_SPARK},
                                      {"skid", MATERIAL_SKID},
                                      {"outofbounds", MATERIAL_OUTOFBOUNDS},
                                      {"corrugated", MATERIAL_CORRUGATED},
                                      {"moves", MATERIAL_MOVES},
                                      {"dusty", MATERIAL_DUSTY}};
                bool handled = false;
                for (auto flag : flags)
                    if (key == flag.name) {
                        std::string v;
                        row >> v;
                        v = lower(v);
                        if (v == "true" || v == "1")
                            value.Type |= flag.bit;
                        else if (v == "false" || v == "0")
                            value.Type &= ~flag.bit;
                        else
                            throw std::runtime_error("Invalid material boolean");
                        handled = true;
                        break;
                    }
                if (handled)
                    continue;
                if (key == "roughness")
                    row >> value.Roughness;
                else if (key == "grip")
                    row >> value.Gripiness;
                else if (key == "hardness")
                    row >> value.Hardness;
                else if (key == "dusttype")
                    row >> value.DustType;
                else if (key == "corrugationtype")
                    row >> value.Corrugation;
                else if (key == "velocity")
                    row >> value.Vel.v[0] >> value.Vel.v[1] >> value.Vel.v[2];
                else if (key == "skidcolor") {
                    int r, g, b;
                    row >> r >> g >> b;
                    value.SkidColour = ((255 - std::clamp(r, 0, 255)) << 16) |
                                       ((255 - std::clamp(g, 0, 255)) << 8) | (255 - std::clamp(b, 0, 255));
                }
                if (row.fail())
                    throw std::runtime_error("Invalid material property: " + text);
            }
            if (value.DustType < 0 || value.DustType >= DUST_NTYPES || value.Corrugation < 0 ||
                value.Corrugation >= CORRUG_NTYPES)
                throw std::runtime_error("Invalid material effect index");
            COL_MaterialInfo[id] = value;
            return;
        }
        if (section == "dust" && id < DUST_NTYPES) {
            auto value = COL_DustInfo[id];
            for (auto& text : fields) {
                std::istringstream row(text);
                std::string key;
                row >> key;
                key = lower(key);
                if (key == "sparktype")
                    row >> value.SparkType;
                else if (key == "particlechance")
                    row >> value.SparkProbability;
                else if (key == "particlerandom")
                    row >> value.SparkVar;
                else if (key == "smoketype")
                    row >> value.SmokeType;
                else if (key == "smokechance")
                    row >> value.SmokeProbability;
                else if (key == "smokerandom")
                    row >> value.SmokeVar;
                if (row.fail())
                    throw std::runtime_error("Invalid dust property: " + text);
            }
            if (value.SparkType < -1 || value.SparkType >= SPARK_NTYPES || value.SmokeType < -1 ||
                value.SmokeType >= SPARK_NTYPES)
                throw std::runtime_error(
                    path.string() + ": DUST " + std::to_string(id) +
                    " has invalid particle reference (SparkType=" + std::to_string(value.SparkType) +
                    ", SmokeType=" + std::to_string(value.SmokeType) + "); expected -1 or 0.." +
                    std::to_string(SPARK_NTYPES - 1));
            COL_DustInfo[id] = value;
            return;
        }
        if (section == "corrugation" && id < CORRUG_NTYPES) {
            auto value = COL_CorrugationInfo[id];
            for (auto& text : fields) {
                std::istringstream row(text);
                std::string key;
                row >> key;
                key = lower(key);
                if (key == "amplitude")
                    row >> value.Amp;
                else if (key == "wavelength")
                    row >> value.Lx >> value.Ly;
                if (row.fail())
                    throw std::runtime_error("Invalid corrugation property: " + text);
            }
            if (value.Lx <= 0 || value.Ly <= 0)
                throw std::runtime_error("Invalid corrugation wavelength");
            COL_CorrugationInfo[id] = value;
            return;
        }
        if (section == "trail" && id < TRAIL_NTYPES) {
            auto value = TrailData[id];
            for (auto& text : fields) {
                std::istringstream row(text);
                std::string key;
                row >> key;
                key = lower(key);
                if (key == "fades" || key == "shrinks" || key == "expands") {
                    const long bit = key == "fades"     ? TRAIL_FADES
                                     : key == "shrinks" ? TRAIL_SHRINKS
                                                        : TRAIL_EXPANDS;
                    std::string flag;
                    row >> flag;
                    flag = lower(flag);
                    if (flag == "true" || flag == "1")
                        value.Type |= bit;
                    else if (flag == "false" || flag == "0")
                        value.Type &= ~bit;
                    else
                        throw std::runtime_error(path.string() + ": Invalid trail boolean: " + text);
                } else if (key == "uv")
                    row >> value.U >> value.V;
                else if (key == "uvend")
                    row >> value.EndU >> value.EndV;
                else if (key == "uvsize")
                    row >> value.Usize >> value.Vsize;
                else if (key == "color") {
                    row >> value.A >> value.R >> value.G >> value.B;
                    value.A = std::clamp(value.A, 0L, 255L);
                    value.R = std::clamp(value.R, 0L, 255L);
                    value.G = std::clamp(value.G, 0L, 255L);
                    value.B = std::clamp(value.B, 0L, 255L);
                } else if (key == "lifetime")
                    row >> value.LifeTime;
                else if (key == "width")
                    row >> value.Width;
                else if (key == "length")
                    row >> value.MaxTrails;
                else if (key == "texturepage") {
                    int page = -1;
                    row >> page;
                    if (page >= 47 && page <= 49)
                        value.TexturePage = TPAGE_FX1 + page - 47;
                    else if (page >= 0 && page < TPAGE_WORLD_NUM)
                        value.TexturePage = TPAGE_WORLD_START + page;
                    else
                        throw std::runtime_error(path.string() +
                                                 ": Unsupported trail texture page: " + std::to_string(page));
                }
                if (row.fail())
                    throw std::runtime_error(path.string() + ": Invalid trail property: " + text);
            }
            for (float v : {value.U, value.V, value.EndU, value.EndV, value.Usize, value.Vsize,
                            value.LifeTime, value.Width})
                if (!std::isfinite(v))
                    throw std::runtime_error(path.string() + ": Non-finite trail parameter");
            if (value.LifeTime <= 0 || value.Width < 0 || value.MaxTrails < 2 ||
                value.MaxTrails > TRAIL_MAX_BITS)
                throw std::runtime_error(path.string() + ": Invalid TRAIL " + std::to_string(id) +
                                         " (LifeTime=" + std::to_string(value.LifeTime) +
                                         ", Width=" + std::to_string(value.Width) +
                                         ", Length=" + std::to_string(value.MaxTrails) + ")");
            TrailData[id] = value;
            return;
        }
        if (section != "spark" || id >= SPARK_NTYPES)
            return;
        auto value = SparkData[id];
        for (auto& text : fields) {
            std::istringstream row(text);
            std::string key;
            row >> key;
            key = lower(key);
            struct Flag {
                const char* name;
                long bit;
            };
            const Flag flags[] = {{"collideworld", SPARK_WORLD_COLLIDE},
                                  {"collideobject", SPARK_OBJECT_COLLIDE},
                                  {"collidecam", SPARK_CAMERA_COLLIDE},
                                  {"hastrail", SPARK_CREATE_TRAIL},
                                  {"fieldaffect", SPARK_FIELD_AFFECT},
                                  {"spins", SPARK_SPINS},
                                  {"grows", SPARK_GROWS},
                                  {"additive", SPARK_SEMI},
                                  {"horizontal", SPARK_FLAT}};
            bool handled = false;
            for (auto f : flags)
                if (key == f.name) {
                    std::string v;
                    row >> v;
                    v = lower(v);
                    if (v == "true" || v == "1")
                        value.SparkType |= f.bit;
                    else if (v == "false" || v == "0")
                        value.SparkType &= ~f.bit;
                    else
                        throw std::runtime_error("Invalid particle boolean: " + path.string());
                    handled = true;
                    break;
                }
            if (handled)
                continue;
            auto& face = value.FacingPoly;
            if (key == "size")
                row >> face.Xsize >> face.Ysize;
            else if (key == "uv")
                row >> face.U >> face.V;
            else if (key == "uvsize")
                row >> face.Usize >> face.Vsize;
            else if (key == "texturepage") {
                int page;
                row >> page;
                if (page >= 47 && page <= 49)
                    face.Tpage = TPAGE_FX1 + page - 47;
                else if (page >= 0 && page < TPAGE_WORLD_NUM)
                    face.Tpage = TPAGE_WORLD_START + page;
                else
                    throw std::runtime_error("Unsupported particle texture page: " + std::to_string(page));
            } else if (key == "color") {
                int r, g, b;
                row >> r >> g >> b;
                face.RGB =
                    (std::clamp(r, 0, 255) << 16) | (std::clamp(g, 0, 255) << 8) | std::clamp(b, 0, 255);
            } else if (key == "trailtype")
                row >> value.TrailType;
            else {
                struct Scalar {
                    const char* name;
                    float SPARK_DATA::* member;
                };
                const Scalar scalars[] = {{"mass", &SPARK_DATA::Mass},
                                          {"resistance", &SPARK_DATA::Resistance},
                                          {"friction", &SPARK_DATA::Friction},
                                          {"restitution", &SPARK_DATA::Restitution},
                                          {"lifetime", &SPARK_DATA::LifeTime},
                                          {"lifetimevar", &SPARK_DATA::LifeTimeVar},
                                          {"spinrate", &SPARK_DATA::SpinRateBase},
                                          {"spinratevar", &SPARK_DATA::SpinRateVar},
                                          {"sizevar", &SPARK_DATA::SizeVar},
                                          {"growrate", &SPARK_DATA::GrowRateBase},
                                          {"growratevar", &SPARK_DATA::GrowRateVar}};
                for (auto f : scalars)
                    if (key == f.name) {
                        row >> (value.*(f.member));
                        if (!std::isfinite(value.*(f.member)))
                            throw std::runtime_error("Non-finite particle parameter");
                        break;
                    }
            }
            if (row.fail())
                throw std::runtime_error("Invalid particle property: " + text);
        }
        if (value.Mass <= 0 || value.LifeTime <= 0 || value.TrailType < -1 || value.TrailType >= TRAIL_NTYPES)
            throw std::runtime_error(path.string() + ": Invalid SPARK " + std::to_string(id) +
                                     " (Mass=" + std::to_string(value.Mass) +
                                     ", LifeTime=" + std::to_string(value.LifeTime) +
                                     ", TrailType=" + std::to_string(value.TrailType) + ")");
        SparkData[id] = value;
    };
    while (std::getline(file, line)) {
        auto comment = line.find(';');
        if (comment != std::string::npos)
            line.resize(comment);
        comment = line.find("//");
        if (comment != std::string::npos)
            line.resize(comment);
        if (line.find('{') != std::string::npos) {
            ++depth;
            std::istringstream row(line.substr(0, line.find('{')));
            std::string name;
            row >> name;
            name = lower(name);
            if (sectionDepth < 0 && (name == "spark" || name == "trail" || name == "material" ||
                                     name == "dust" || name == "corrugation")) {
                section = name;
                sectionDepth = depth;
                id = -1;
                fields.clear();
            }
            continue;
        }
        if (line.find('}') != std::string::npos) {
            if (depth == sectionDepth) {
                finish();
                sectionDepth = -1;
                section.clear();
            }
            if (depth)
                --depth;
            continue;
        }
        if (sectionDepth < 0 || depth != sectionDepth)
            continue;
        std::istringstream row(line);
        std::string key;
        if (!(row >> key))
            continue;
        if (lower(key) == "id")
            row >> id;
        else if (lower(key) != "name")
            fields.push_back(line);
    }
    if (depth)
        throw std::runtime_error("Unclosed particle properties block: " + path.string());
}
} // namespace
void FrLoadParticleProperties(const char* base) {
    testParticle = -1;
    testSprayMask = 0;
    if (!saved) {
        std::copy_n(SparkData, SPARK_NTYPES, defaults.begin());
        std::copy_n(TrailData, TRAIL_NTYPES, trailDefaults.begin());
        std::copy_n(COL_MaterialInfo, MATERIAL_NTYPES, materialDefaults.begin());
        std::copy_n(COL_DustInfo, DUST_NTYPES, dustDefaults.begin());
        std::copy_n(COL_CorrugationInfo, CORRUG_NTYPES, corrugationDefaults.begin());
        saved = true;
    }
    std::copy(defaults.begin(), defaults.end(), SparkData);
    std::copy(trailDefaults.begin(), trailDefaults.end(), TrailData);
    std::copy(materialDefaults.begin(), materialDefaults.end(), COL_MaterialInfo);
    std::copy(dustDefaults.begin(), dustDefaults.end(), COL_DustInfo);
    std::copy(corrugationDefaults.begin(), corrugationDefaults.end(), COL_CorrugationInfo);
    auto directory = std::filesystem::path(base).parent_path();
    if (directory.filename() == "reversed") {
        auto path = directory / "properties.txt";
        load(std::filesystem::exists(path) ? path : directory.parent_path() / "properties.txt");
    } else
        load(directory / "properties.txt");
}
void FrTestParticleProperties() {
    FrLoadParticleProperties("levels/frontend/frontend");
    InitSparks();
    FrVector3 burstPos{}, burstVelocity{};
    auto* existingExplosion = CreateSpark(SPARK_EXPLOSION1, &burstPos, &burstVelocity, 0, 0);
    for (int i = 1; i < MAX_SPARKS; ++i)
        if (!CreateSpark(SPARK_SMALLRED, &burstPos, &burstVelocity, 0, 0))
            throw std::runtime_error("Could not fill particle pool for explosion regression");
    if (CreateSpark(SPARK_SMOKE2, &burstPos, &burstVelocity, 0, 0))
        throw std::runtime_error("Particle pool exceeded capacity");
    ReserveWeaponSparks(64);
    if (NActiveSparks != MAX_SPARKS - 64 || existingExplosion->Free ||
        existingExplosion->Data != &SparkData[SPARK_EXPLOSION1])
        throw std::runtime_error("Explosion reservation lost a recent fireball or miscounted slots");
    for (int i = 0; i < 64; ++i)
        if (!CreateSpark(i == 0 ? SPARK_EXPLOSION1 : i < 4 ? SPARK_SMOKE2 : SPARK_SMALLORANGE,
                         &burstPos, &burstVelocity, 0, 0))
            throw std::runtime_error("Weapon burst suppressed by ambient particle saturation");
    InitSparks();
    if (NActiveSparks || NActiveTrails)
        throw std::runtime_error("Explosion reservation leaked particles or trails");
    puts("PASS saturated particle pool preserves full rocket burst and recent explosion");
    const auto original = SparkData[SPARK_SNOW];
    for (int i = 0; i < 3; ++i) {
        FrLoadParticleProperties("levels/fair1/fair1");
        const auto& b = SparkData[SPARK_SNOW];
        const auto& p = SparkData[SPARK_POPCORN];
        if (b.FacingPoly.Tpage != TPAGE_FX2 || fabs(b.FacingPoly.U - .575278f) > .000001f ||
            b.LifeTime != 24 || b.SparkType & SPARK_SEMI || p.FacingPoly.Tpage != TPAGE_FX2 ||
            fabs(p.FacingPoly.U - .517921f) > .000001f)
            throw std::runtime_error("Fairground particle overrides missing");
        FrLoadParticleProperties("levels/fair1/reversed/fair1");
        if (SparkData[SPARK_SNOW].LifeTime != 24)
            throw std::runtime_error("Reverse particle fallback missing");
        FrLoadParticleProperties("levels/frontend/frontend");
        if (SparkData[SPARK_SNOW].FacingPoly.Tpage != original.FacingPoly.Tpage ||
            SparkData[SPARK_SNOW].LifeTime != original.LifeTime)
            throw std::runtime_error("Particle overrides leaked across tracks");
    }
    for (int i = 0; i < 3; ++i) {
        FrLoadParticleProperties("levels/spavolt2/spavolt2");
        if (SparkData[3].FacingPoly.Xsize != 400 || SparkData[4].FacingPoly.Xsize != 1000 ||
            !(SparkData[3].SparkType & SPARK_SEMI))
            throw std::runtime_error("Steam properties inside outer block missing");
        if (!MaterialDusty(&COL_MaterialInfo[21]) || COL_MaterialInfo[21].DustType != 2 ||
            COL_DustInfo[2].SparkType != 30 || COL_DustInfo[2].SmokeType != 29 ||
            COL_DustInfo[2].SparkProbability != 9)
            throw std::runtime_error("Wet wheel spray properties missing");
        FrLoadParticleProperties("levels/frontend/frontend");
        if (memcmp(COL_MaterialInfo, materialDefaults.data(), sizeof(COL_MaterialInfo)) ||
            memcmp(COL_DustInfo, dustDefaults.data(), sizeof(COL_DustInfo)) ||
            memcmp(COL_CorrugationInfo, corrugationDefaults.data(), sizeof(COL_CorrugationInfo)))
            throw std::runtime_error("Track surface properties leaked");
    }
    for (int i = 0; i < 3; ++i) {
        FrLoadParticleProperties("levels/portlimanoex/portlimanoex");
        if (COL_MaterialInfo[12].DustType != 8 || !MaterialDusty(&COL_MaterialInfo[12]) ||
            COL_DustInfo[8].SmokeType != 30 || COL_DustInfo[8].SmokeProbability != 9 ||
            fabs(COL_DustInfo[8].SmokeVar - .1f) > .000001f || COL_DustInfo[8].SparkProbability != 0)
            throw std::runtime_error("Port Limano EX custom grass spray missing");
        FrLoadParticleProperties("levels/frontend/frontend");
        if (memcmp(COL_DustInfo, dustDefaults.data(), sizeof(COL_DustInfo)) ||
            memcmp(COL_MaterialInfo, materialDefaults.data(), sizeof(COL_MaterialInfo)))
            throw std::runtime_error("Custom dust slots leaked across tracks");
    }
    for (int i = 0; i < 3; ++i) {
        FrLoadParticleProperties("levels/urban1/urban1");
        if (COL_DustInfo[6].SparkType != 31 || COL_DustInfo[7].SparkType != 32 ||
            COL_DustInfo[7].SmokeType != 33 || SparkData[31].LifeTime != 6 ||
            SparkData[32].GrowRateBase != 250 || SparkData[33].GrowRateBase != 100 ||
            SparkData[31].FacingPoly.Tpage != TPAGE_WORLD_START + 7)
            throw std::runtime_error("Urban1 custom particle slots missing");
        InitSparks();
        FrVector3 pos{}, velocity{};
        for (int id = 31; id <= 34; ++id) {
            auto* particle = CreateSpark(static_cast<SPARK_TYPE>(id), &pos, &velocity, 0, 0);
            if (!particle || particle->Data != &SparkData[id])
                throw std::runtime_error("Cannot emit custom particle");
        }
        InitSparks();
        FrLoadParticleProperties("levels/urbanx/urbanx");
        for (int id = SPARK_DEFAULT_NTYPES; id < SPARK_NTYPES; ++id)
            if (SparkData[id].Mass != 0 || SparkData[id].LifeTime != 0 ||
                CreateSpark(static_cast<SPARK_TYPE>(id), &pos, &velocity, 0, 0))
                throw std::runtime_error("Custom particle slots leaked into UrbanX");
        if (CreateSpark(static_cast<SPARK_TYPE>(-1), &pos, &velocity, 0, 0) ||
            CreateSpark(static_cast<SPARK_TYPE>(SPARK_NTYPES), &pos, &velocity, 0, 0))
            throw std::runtime_error("Invalid particle index was not rejected");
    }
    for (int repeat = 0; repeat < 3; ++repeat) {
        FrLoadParticleProperties("levels/spaceship2020/spaceship2020");
        InitSparks();
        FrVector3 pos{}, velocity{};
        for (int id = 0; id < 8; ++id) {
            const auto& data = TrailData[id];
            if (data.MaxTrails != 12 || fabs(data.LifeTime - .3f) > .000001f || data.Width != 1 ||
                data.TexturePage != TPAGE_FX1 || fabs(data.U - .9f) > .000001f ||
                fabs(data.EndV - .6f) > .000001f || data.A != 0 || data.R != 255 || data.G != 75 + 25 * id ||
                data.B != 0 || data.Type != (TRAIL_FADES | TRAIL_SHRINKS))
                throw std::runtime_error("Spaceship trail properties missing: " + std::to_string(id));
            auto* particle = CreateSpark(static_cast<SPARK_TYPE>(31 + id), &pos, &velocity, 0, 0);
            if (!particle || !particle->Trail || particle->Trail->Data != &TrailData[id] ||
                particle->Trail->MaxTrails != 12)
                throw std::runtime_error("Spaceship particle did not create its custom trail");
        }
        if (GetFreeTrail(-1) || GetFreeTrail(TRAIL_NTYPES) || GetFreeTrail(31))
            throw std::runtime_error("Invalid or undefined trail accepted");
        InitSparks();
        FrLoadParticleProperties("levels/frontend/frontend");
        if (memcmp(TrailData, trailDefaults.data(), sizeof(TrailData)) || GetFreeTrail(7))
            throw std::runtime_error("Spaceship trail overrides leaked across tracks");
    }
    puts("PASS Spaceship custom trails: properties, emission, bounds and repeated reset");
    puts("PASS Urban1 extended particles: emission, undefined slots, UrbanX transition and reset");
    puts("PASS Port Limano EX custom dust slots and repeated scope reset");
    puts("PASS SpaVolt2 steam, wet wheel spray, nested properties and scope restoration");
    printf("PASS fair1 particle properties, FX2 mapping and repeated scope reset\n");
}

void FrParticleTestView(int type) {
    testParticle = type;
}
void FrParticleTestCamera() {
    if (testParticle == -3) {
        static float angle = 0;
        angle += TimeStep * .5f;
        CAM_MainCamera->WPos = {{9500, 400, -2000}};
        FrVector3 target = {{9500 + 1000 * sinf(angle), 300, -2000 + 1000 * cosf(angle)}};
        BuildLookMatrixForward(&CAM_MainCamera->WPos, &target, &CAM_MainCamera->WMatrix);
        return;
    }
    if (testParticle == -2) {
        extern SPARK Sparks[MAX_SPARKS];
        for (auto& spark : Sparks)
            if (!spark.Free) {
                if (spark.Data == &SparkData[29])
                    testSprayMask |= 1;
                if (spark.Data == &SparkData[30])
                    testSprayMask |= 2;
            }
    }
    if (testParticle < 0)
        return;
    for (auto* obj = OBJ_ObjectHead; obj; obj = obj->next) {
        if (obj->Type != OBJECT_TYPE_SPARKGEN)
            continue;
        auto* gen = static_cast<SPARK_GEN*>(obj->Data);
        if (gen->Type != testParticle)
            continue;
        FrVector3 target = obj->body.Centre.Pos;
        CAM_MainCamera->WPos = target;
        CAM_MainCamera->WPos.v[Y] -= 80;
        CAM_MainCamera->WPos.v[Z] -= 350;
        BuildLookMatrixForward(&CAM_MainCamera->WPos, &target, &CAM_MainCamera->WMatrix);
        return;
    }
    throw std::runtime_error("Particle test emitter not found");
}

void FrCheckWetParticles() {
    if (testSprayMask != 3)
        throw std::runtime_error("Wheel contact did not emit both puddle spray particles");
    puts("PASS wet wheel contact emitted spray and mist");
}
