#include "system/fr_system_content_errors.h"
#include "race/fr_race_split_screen.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <stdexcept>
#include <vector>
#include <future>
#include <fstream>
#include <chrono>
#include "system/fr_system_asset_scope.h"
#include "platform/fr_platform_bitmap_loader.h"
#include "render/fr_render_canvas.h"
#include "system/fr_system_engine_headers.h"
#include "ui/fr_ui_car_preview.h"
#include "ui/fr_ui_menu_draw.h"
#include "ui/fr_ui_text.h"
#include "ui/fr_ui_title_screen.h"
#include "vehicle/fr_vehicle_skins.h"
#include "platform/fr_platform_sdl_platform.h"
#include "input/fr_input_gamepad.h"
#undef bool
#undef min
#undef max
#undef abs

namespace {
struct Corner {
    FrVector3 position, normal;
    MODEL_RGB color;
    float u, v;
};
struct Triangle {
    Corner corners[3];
    bool textured, aerial, transparent, additive, reflective;
};
std::vector<Triangle> mesh;
FrVector3 centre{};
constexpr float initialYaw = 2.5f, initialPitch = .35f;
float radius = 1, yaw = initialYaw, pitch = initialPitch;
long loadedCar = -1, loadedSkin = -1;
FrTexture* skinTexture = nullptr;
FrTexture* aerialTexture = nullptr;
FrTexture* reflectionTexture = nullptr;
FrTexture* stockBoxes[3]{};
FrTexture* fallbackBox = nullptr;
FrTexture* pandaBox = nullptr;
float localCarouselWidth = 592;
float carouselViewport[8]{};
bool dragging = false;
float lastMouseX = 0, lastMouseY = 0;

std::string path(const char* file) {
    return FrPortableAssetPath(file);
}
FrTexture* texture(const char* file, bool blackKey = false) {
    if (!file || !*file)
        return nullptr;
    try {
        return FrLoadBitmapTexture(path(file).c_str(), nullptr, false, blackKey);
    } catch (const std::exception& e) {
        printf("Car preview texture: %s\n", e.what());
        return nullptr;
    }
}
float screenX(float x) { return 320 + (x - 320) * std::min(1.f, FrHorizontalScale()); }
float screenY(float y) { return 240 + (y - 240) * std::min(1.f, 1.f / FrHorizontalScale()); }

void appendPart(std::vector<Triangle>& mesh, MODEL* models, long index, const FrVector3& offset, const FrMatrix3& matrix) {
    if (index < 0 || index >= MAX_CAR_MODEL_TYPES)
        return;
    const auto& model = models[index];
    const bool aerial = index == CAR_MODEL_AERIAL_SEC1 || index == CAR_MODEL_AERIAL_TOP1;
    for (int i = 0; i < model.PolyNum; ++i) {
        const auto& p = model.PolyPtr[i];
        MODEL_VERTEX* vertices[] = {p.v0, p.v1, p.v2, p.v3};
        const float uv[] = {p.tu0, p.tv0, p.tu1, p.tv1, p.tu2, p.tv2, p.tu3, p.tv3};
        const int indices[] = {0, 1, 2, 0, 2, 3};
        for (int n = 0; n < ((p.Type & POLY_QUAD) ? 6 : 3); n += 3) {
            Triangle triangle{};
            triangle.textured = p.Tpage >= 0;
            triangle.reflective = (p.Type & POLY_ENV) != 0;
            triangle.aerial = aerial;
            triangle.transparent = (p.Type & POLY_SEMITRANS) != 0;
            triangle.additive = triangle.transparent && (p.Type & POLY_SEMITRANS_ONE);
            for (int k = 0; k < 3; ++k) {
                const int c = indices[n + k];
                auto& out = triangle.corners[k];
                const auto& in = *vertices[c];
                FrVector3 pos{{in.x, in.y, in.z}}, normal{{in.nx, in.ny, in.nz}};
                RotTransVector(const_cast<FrMatrix3*>(&matrix), const_cast<FrVector3*>(&offset), &pos,
                               &out.position);
                RotVector(const_cast<FrMatrix3*>(&matrix), &normal, &out.normal);
                out.color = model.PolyRGB[i].rgb[c];
                out.u = uv[c * 2];
                out.v = uv[c * 2 + 1];
            }
            mesh.push_back(triangle);
        }
    }
}

struct PreviewMesh {
    std::vector<Triangle> triangles;
    FrVector3 centre{};
    float radius = 1;
};
// Private storage: the worker never touches engine models, renderer state or settings.
struct PreviewPart {
    std::vector<MODEL_VERTEX> vertices;
    std::vector<MODEL_POLY> polygons;
    std::vector<POLY_RGB> colours;
    void read(const std::string& file, MODEL& model) {
        if (file.empty()) return;
        std::ifstream stream(file, std::ios::binary);
        if (!stream) { stream.clear(); stream.open("models/error.mdl", std::ios::binary); }
        MODEL_HEADER header{};
        if (!stream.read(reinterpret_cast<char*>(&header), sizeof(header)) ||
            header.PolyNum < 0 || header.VertNum <= 0)
            return;
        std::vector<MODEL_POLY_LOAD> raw(header.PolyNum);
        std::vector<MODEL_VERTEX_LOAD> verts(header.VertNum);
        if (!stream.read(reinterpret_cast<char*>(raw.data()), raw.size() * sizeof(raw[0])) ||
            !stream.read(reinterpret_cast<char*>(verts.data()), verts.size() * sizeof(verts[0])))
            return;
        vertices.resize(verts.size());
        polygons.resize(raw.size());
        colours.resize(raw.size());
        for (size_t i = 0; i < verts.size(); ++i) {
            const auto& v = verts[i];
            if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z) ||
                !std::isfinite(v.nx) || !std::isfinite(v.ny) || !std::isfinite(v.nz))
                return;
            auto& out = vertices[i];
            out.x = v.x; out.y = v.y; out.z = v.z;
            out.nx = v.nx; out.ny = v.ny; out.nz = v.nz;
        }
        for (size_t i = 0; i < raw.size(); ++i) {
            const auto& p = raw[i];
            const short indices[] = {p.vi0, p.vi1, p.vi2, p.vi3};
            for (int k = 0; k < ((p.Type & POLY_QUAD) ? 4 : 3); ++k)
                if (indices[k] < 0 || size_t(indices[k]) >= vertices.size()) return;
            auto& out = polygons[i];
            out.Type = p.Type; out.Tpage = p.Tpage;
            out.v0 = &vertices[p.vi0]; out.v1 = &vertices[p.vi1]; out.v2 = &vertices[p.vi2];
            out.v3 = (p.Type & POLY_QUAD) ? &vertices[p.vi3] : out.v2;
            out.tu0 = p.u0; out.tv0 = p.v0; out.tu1 = p.u1; out.tv1 = p.v1;
            out.tu2 = p.u2; out.tv2 = p.v2; out.tu3 = p.u3; out.tv3 = p.v3;
            const long rgb[] = {p.c0, p.c1, p.c2, p.c3};
            memcpy(colours[i].rgb, rgb, sizeof(rgb));
        }
        model.PolyNum = long(polygons.size());
        model.PolyPtr = polygons.data(); model.PolyRGB = colours.data();
    }
};
PreviewMesh loadCar(CAR_INFO info, std::array<std::string, MAX_CAR_MODEL_TYPES> files) {
    PreviewMesh result;
    auto& mesh = result.triangles;
    auto& centre = result.centre;
    auto& radius = result.radius;
    MODEL models[MAX_CAR_MODEL_TYPES]{};
    PreviewPart parts[MAX_CAR_MODEL_TYPES];
    for (int i = 0; i < MAX_CAR_MODEL_TYPES; ++i)
        parts[i].read(files[i], models[i]);
    auto addPart = [&](MODEL* models, long index, const FrVector3& offset, const FrMatrix3& matrix) {
        appendPart(mesh, models, index, offset, matrix);
    };
    FrMatrix3 identity;
    SetMatUnit(&identity);
    addPart(models, info.Body.ModelNum, info.Body.Offset, identity);
    for (int i = 0; i < 4; ++i) {
        addPart(models, info.Wheel[i].ModelNum, info.Wheel[i].Offset1, identity);
        auto suspension = [&](long model, FrVector3 from, float length, bool spring) {
            if (model < 0 || length == 0)
                return;
            FrVector3 target = info.Wheel[i].Offset1, delta;
            FrMatrix3 matrix;
            if (spring)
                BuildLookMatrixDown(&from, &target, &matrix);
            else
                BuildLookMatrixForward(&from, &target, &matrix);
            VecMinusVec(&target, &from, &delta);
            VecMulScalar(&matrix.mv[spring ? U : L], VecLen(&delta) / length);
            addPart(models, model, from, matrix);
        };
        suspension(info.Spring[i].ModelNum, info.Spring[i].Offset, info.Spring[i].Length, true);
        suspension(info.Axle[i].ModelNum, info.Axle[i].Offset, info.Axle[i].Length, false);
        if (info.Pin[i].ModelNum >= 0) {
            FrMatrix3 matrix;
            BuildLookMatrixDown(&info.Spring[i].Offset, &info.Wheel[i].Offset1, &matrix);
            VecMulScalar(&matrix.mv[U], -info.Pin[i].Length);
            addPart(models, info.Pin[i].ModelNum, info.Wheel[i].Offset1, matrix);
        }
    }
    addPart(models, info.Spinner.ModelNum, info.Spinner.Offset, identity);
    if (info.Aerial.SecModelNum >= 0 && info.Aerial.TopModelNum >= 0) {
        FrVector3 position = info.Aerial.Offset, direction = info.Aerial.Direction;
        NormalizeVector(&direction);
        FrMatrix3 matrix;
        VecEqScalarVec(&matrix.mv[U], info.Aerial.SecLen / 5.f, &direction);
        BuildMatrixFromUp(&matrix);
        NormalizeVector(&matrix.mv[L]);
        for (int i = 0; i < 4; ++i) {
            VecPlusEqScalarVec(&position, info.Aerial.SecLen / 5.f, &direction);
            addPart(models, i == 3 ? info.Aerial.TopModelNum : info.Aerial.SecModelNum, position, matrix);
        }
    }
    FrVector3 low{{1e9f, 1e9f, 1e9f}}, high{{-1e9f, -1e9f, -1e9f}};
    for (const auto& t : mesh)
        for (const auto& c : t.corners)
            for (int k = 0; k < 3; ++k) {
                low.v[k] = std::min(low.v[k], c.position.v[k]);
                high.v[k] = std::max(high.v[k], c.position.v[k]);
            }
    radius = 1;
    for (int k = 0; k < 3; ++k)
        centre.v[k] = (low.v[k] + high.v[k]) * .5f;
    for (const auto& t : mesh)
        for (const auto& c : t.corners) {
            FrVector3 delta;
            VecMinusVec(const_cast<FrVector3*>(&c.position), &centre, &delta);
            radius = std::max(radius, float(VecLen(&delta)));
        }
    std::stable_partition(mesh.begin(), mesh.end(), [](const Triangle& t) { return !t.transparent; });
    return result;
}
std::future<PreviewMesh> pendingMesh;
long requestedCar = -1, pendingCar = -1;
float selectionAge = 0;
std::future<FrPreviewPixels> pendingTexture;
long textureCar = -1, textureSkin = -1;
long requestedSkinCar = -1, requestedSkin = -1;
float skinAge = 0;
struct LocalPreview {
    decltype(mesh) mesh{};
    decltype(centre) centre{};
    decltype(radius) radius{};
    decltype(yaw) yaw{};
    decltype(pitch) pitch{};
    decltype(loadedCar) loadedCar{};
    decltype(loadedSkin) loadedSkin{};
    decltype(skinTexture) skinTexture{};
    decltype(dragging) dragging{};
    decltype(lastMouseX) lastMouseX{};
    decltype(lastMouseY) lastMouseY{};
    decltype(pendingMesh) pendingMesh{};
    decltype(requestedCar) requestedCar{};
    decltype(pendingCar) pendingCar{};
    decltype(selectionAge) selectionAge{};
    decltype(pendingTexture) pendingTexture{};
    decltype(textureCar) textureCar{};
    decltype(textureSkin) textureSkin{};
    decltype(requestedSkinCar) requestedSkinCar{};
    decltype(requestedSkin) requestedSkin{};
    decltype(skinAge) skinAge{};
    LocalPreview() { radius = 1; yaw = initialYaw; pitch = initialPitch; loadedCar = loadedSkin = requestedCar = pendingCar = textureCar = textureSkin = requestedSkinCar = requestedSkin = -1; }
};
LocalPreview localPreviews[4];
void swapPreview(int player) {
    std::swap(mesh, localPreviews[player].mesh);
    std::swap(centre, localPreviews[player].centre);
    std::swap(radius, localPreviews[player].radius);
    std::swap(yaw, localPreviews[player].yaw);
    std::swap(pitch, localPreviews[player].pitch);
    std::swap(loadedCar, localPreviews[player].loadedCar);
    std::swap(loadedSkin, localPreviews[player].loadedSkin);
    std::swap(skinTexture, localPreviews[player].skinTexture);
    std::swap(dragging, localPreviews[player].dragging);
    std::swap(lastMouseX, localPreviews[player].lastMouseX);
    std::swap(lastMouseY, localPreviews[player].lastMouseY);
    std::swap(pendingMesh, localPreviews[player].pendingMesh);
    std::swap(requestedCar, localPreviews[player].requestedCar);
    std::swap(pendingCar, localPreviews[player].pendingCar);
    std::swap(selectionAge, localPreviews[player].selectionAge);
    std::swap(pendingTexture, localPreviews[player].pendingTexture);
    std::swap(textureCar, localPreviews[player].textureCar);
    std::swap(textureSkin, localPreviews[player].textureSkin);
    std::swap(requestedSkinCar, localPreviews[player].requestedSkinCar);
    std::swap(requestedSkin, localPreviews[player].requestedSkin);
    std::swap(skinAge, localPreviews[player].skinAge);
}
void updateSkin(long car, long skin) {
    if (requestedSkinCar != car || requestedSkin != skin) {
        requestedSkinCar = car; requestedSkin = skin; skinAge = 0;
    }
    skinAge += TimeStep;
    if (pendingTexture.valid() && pendingTexture.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        try {
            auto pixels = pendingTexture.get();
            if (textureCar == car && textureSkin == skin) {
                auto* next = FrCreateTexture(pixels.width, pixels.height, pixels.rgba.data(), false);
                if (skinTexture) skinTexture->Release();
                skinTexture = next; loadedSkin = skin;
            }
        } catch (const std::exception& e) {
            FrReportContentError("Car preview texture",e.what());
            if (textureCar == car && textureSkin == skin) {
                if (skinTexture) skinTexture->Release();
                skinTexture = nullptr; loadedSkin = skin;
            }
        }
    }
    if (loadedSkin != skin && !pendingTexture.valid() && skinAge >= .1f) {
        const auto file = FrResolveAsset(path(FrCarSkinTexture(car, skin)).c_str());
        textureCar = car; textureSkin = skin;
        pendingTexture = std::async(std::launch::async, [file] { return FrDecodePreviewTexture(file.c_str()); });
    }
}
void updateCar(long car) {
    if (car != requestedCar) {
        requestedCar = car;
        selectionAge = 0;
        FrResetCarPreview();
    }
    selectionAge += TimeStep;
    if (pendingMesh.valid() && pendingMesh.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        try {
            auto result = pendingMesh.get();
            if (pendingCar == requestedCar) {
                mesh = std::move(result.triangles);
                centre = result.centre; radius = result.radius;
                loadedCar = pendingCar; loadedSkin = -1;
            }
        } catch (const std::exception& e) {
            FrReportContentError("Car preview model",e.what());
            if (pendingCar == requestedCar) { mesh.clear(); loadedCar = pendingCar; }
        }
    }
    // Debounce fast scrolling and retain at most one job; obsolete results are discarded.
    if (loadedCar != car && !pendingMesh.valid() && selectionAge >= .15f) {
        std::array<std::string, MAX_CAR_MODEL_TYPES> files;
        for (int i = 0; i < MAX_CAR_MODEL_TYPES; ++i)
            if (CarInfo[car].ModelFile[i][0])
                files[i] = FrResolveAsset(path(CarInfo[car].ModelFile[i]).c_str());
        pendingCar = car;
        pendingMesh = std::async(std::launch::async, loadCar, CarInfo[car], std::move(files));
    }
}
FrVector3 rotate(FrVector3 p) {
    const float x = p.v[X] * cosf(yaw) + p.v[Z] * sinf(yaw);
    const float z = -p.v[X] * sinf(yaw) + p.v[Z] * cosf(yaw);
    return {{x, p.v[Y] * cosf(pitch) - z * sinf(pitch), p.v[Y] * sinf(pitch) + z * cosf(pitch)}};
}
void rotateInput(float dx, float dy, float stickX, float stickY, float seconds) {
    auto axis = [](float value) { return std::abs(value) > .2f ? value : 0.f; };
    yaw += -dx * .012f + axis(stickX) * seconds * 2.5f;
    pitch += dy * .012f - axis(stickY) * seconds * 2.f;
    yaw = std::fmod(yaw, 6.2831853f);
    pitch = std::clamp(pitch, -1.4f, 1.4f);
}
void rotateIdle(bool mouseDrag, float stickX, float stickY, float seconds) {
    if (!mouseDrag && std::abs(stickX) <= .2f && std::abs(stickY) <= .2f)
        yaw = std::fmod(yaw + seconds * .18f, 6.2831853f);
}
void input(float x, float y, float width, float height) {
    float mx, my;
    auto* window = SDL_GetKeyboardFocus();
    const bool held = (SDL_GetMouseState(&mx, &my) & SDL_BUTTON_LMASK) != 0;
    if (!window || FrInputSuppressed()) {
        dragging = false;
        // Focus only gates manual input; the showroom keeps turning in the background.
        rotateIdle(false, 0, 0, TimeStep);
        return;
    }
    int w, h;
    SDL_GetWindowSize(window, &w, &h);
    mx *= 640.f / std::max(w, 1);
    my *= 480.f / std::max(h, 1);
    const bool inside = SDL_GetMouseFocus() == window && mx >= screenX(x) && mx <= screenX(x + width) &&
                        my >= screenY(y) && my <= screenY(y + height);
    rotateInput(held && dragging ? mx - lastMouseX : 0,
                held && dragging ? my - lastMouseY : 0,
                g_Controllers[FrSplitInput.active ? FrSplitInput.owner : 0].fX2, g_Controllers[FrSplitInput.active ? FrSplitInput.owner : 0].fY2, TimeStep);
    dragging = held && (dragging || inside);
    rotateIdle(dragging, g_Controllers[FrSplitInput.active ? FrSplitInput.owner : 0].fX2, g_Controllers[FrSplitInput.active ? FrSplitInput.owner : 0].fY2, TimeStep);
    lastMouseX = mx;
    lastMouseY = my;
}
} // namespace

void FrResetCarPreview() {
    yaw = initialYaw;
    pitch = initialPitch;
    dragging = false;
}

void FrDrawCarPicture(long car, float x, float y, float width, float height, bool framed) {
    if (framed)
        DrawNewSpruBox(x, y, width, height);
    // Resolve the exact box face, restoring the shared atlas slot immediately.
    const auto savedPage = TexInfo[TPAGE_WORLD_START + 6];
    MODEL_POLY face{};
    FrTexture* image = nullptr;
    float u = 0, v = 0, size = 1;
    if (FrApplyCarBoxFace(car, &face)) {
        image = TexInfo[face.Tpage].Texture;
        u = face.tu3;
        v = face.tv3;
        size = face.tu0 - u;
    } else if (car >= 0 && car <= CARID_AMW) {
        const int atlas = car / 9;
        if (atlas < 3) {
            if (!stockBoxes[atlas]) {
                const auto file = "cars/misc/carbox" + std::to_string(atlas + 1) + ".bmp";
                stockBoxes[atlas] = texture(file.c_str());
            }
            image = stockBoxes[atlas];
            u = (1 + (car % 3) * 85) / 256.f;
            v = (1 + ((car % 9) / 3) * 85) / 256.f;
            size = 84.f / 256.f;
        }
    }
    TexInfo[TPAGE_WORLD_START + 6] = savedPage;
    if (!image) {
        auto*& atlas = car == CARID_PANGA ? pandaBox : fallbackBox;
        if (!atlas)
            atlas = texture(car == CARID_PANGA ? "levels/frontend/frontende.bmp"
                                               : "levels/frontend/frontendg.bmp");
        image = atlas;
        u = car == CARID_PANGA ? 171.f / 256.f : 0;
        v = car == CARID_PANGA ? 73.f / 256.f : 171.f / 256.f;
        size = 84.f / 256.f;
        if (!image)
            return;
    }
    const float side = std::min(width, height) - (framed ? 20 : 0);
    x += (width - side) * .5f;
    y += (height - side) * .5f;
    const auto saved = fr::canvasState();
    fr::canvasState() = {};
    fr::canvasState().texture = image;
    fr::ScreenVertex vertices[4]{};
    for (int i = 0; i < 4; ++i) {
        vertices[i].sx = x + ((i == 1 || i == 2) ? side : 0) - .5f;
        vertices[i].sy = y + (i >= 2 ? side : 0) - .5f;
        vertices[i].rhw = 1;
        vertices[i].color = 0xffffffff;
        vertices[i].tu = u + ((i == 1 || i == 2) ? size : 0);
        vertices[i].tv = v + (i >= 2 ? size : 0);
    }
    fr::drawScreen(fr::Primitive::Fan, vertices, 4);
    fr::canvasState() = saved;
}

void FrDrawCarPreview(long car, float slideY, bool interactive) {
    FrDrawCarPreviewPanel(car, 150, 90 + slideY, 340, 270, interactive);
    BeginTextState();
    g_pFont->DrawText(320, 368 + slideY, 0xffdddddd, L"Drag to rotate / Right stick", MENU_FONT_CENTER_X);
}
void FrDrawCarPreviewPanel(long car, float x, float y, float width, float height, bool interactive) {
    updateCar(car);
    if (!FrLocalCarSelectorActive()) DrawNewSpruBox(x, y, width, height);
    if (loadedCar != car || mesh.empty()) {
        BeginTextState();
        g_pFont->DrawText(x + width * .5f, y + height * .5f, 0xffdddddd,
                         loadedCar != car ? L"Loading..." : L"Preview unavailable", MENU_FONT_CENTER_X);
        return;
    }
    const int skin = FrSelectedCarSkin(car);
    updateSkin(car, skin);
    if (loadedSkin != skin) {
        BeginTextState();
        g_pFont->DrawText(x + width * .5f, y + height * .5f, 0xffdddddd, L"Loading...", MENU_FONT_CENTER_X);
        return;
    }
    if (!aerialTexture)
        aerialTexture = texture("gfx/fxpage1.bmp", true);
    if (RenderSettings.Env && !reflectionTexture)
        reflectionTexture = texture("gfx/envfront.bmp");
    if (interactive)
        input(x, y, width, height);
    else
        dragging = false;
    FrSetSceneScissor(screenX(x + 5), screenY(y + 5), screenX(x + width - 5), screenY(y + height - 5));
    // Keep the track visible, but isolate the model from its depth buffer.
    FrClearSceneRegion(0, false);
    const float distance = radius * 3.3f;
    float focal = std::min(width, height) * 1.9f;
    // Enlarge the car while keeping every part inside the panel at any rotation.
    for (const auto& triangle : mesh)
        for (const auto& corner : triangle.corners) {
            FrVector3 p;
            VecMinusVec(const_cast<FrVector3*>(&corner.position), &centre, &p);
            p = rotate(p);
            const float z = distance + p.v[Z];
            if (std::abs(p.v[X]) > .001f)
                focal = std::min(focal, (width * .5f - 12) * z / std::abs(p.v[X]));
            if (std::abs(p.v[Y]) > .001f)
                focal = std::min(focal, (height * .5f - 12) * z / std::abs(p.v[Y]));
        }
    struct Draw { size_t index; float depth; };
    std::vector<Draw> order;
    order.reserve(mesh.size());
    size_t opaqueCount = 0;
    for (size_t i = 0; i < mesh.size(); ++i) {
        float depth = 0;
        if (mesh[i].transparent) {
            for (const auto& c : mesh[i].corners) {
                FrVector3 p;
                VecMinusVec(const_cast<FrVector3*>(&c.position), &centre, &p);
                depth += rotate(p).v[Z];
            }
        } else ++opaqueCount;
        order.push_back({i, depth});
    }
    std::stable_sort(order.begin() + opaqueCount, order.end(), [](const Draw& a, const Draw& b) {
        return a.depth > b.depth;
    });
    // Group reflection draws instead of switching textures for every polygon.
    for (int pass = 0; pass < 2; ++pass) {
    for (const auto& draw : order) {
        const auto& triangle = mesh[draw.index];
        if (pass == 1 && (!RenderSettings.Env || !reflectionTexture || !triangle.reflective)) continue;
        fr::VulkanVertex vertices[3]{};
        for (int i = 0; i < 3; ++i) {
            const auto& c = triangle.corners[i];
            FrVector3 p;
            VecMinusVec(const_cast<FrVector3*>(&c.position), &centre, &p);
            p = rotate(p);
            const float z = distance + p.v[Z];
            auto& out = vertices[i];
            out.x = screenX(x + width * .5f + focal * p.v[X] / z);
            out.y = screenY(y + height * .5f + focal * p.v[Y] / z);
            out.z = 1.f - radius * .1f / z;
            out.rhw = 1.f / z;
            auto normal = rotate(c.normal);
            const float length = std::sqrt(normal.v[0] * normal.v[0] + normal.v[1] * normal.v[1] + normal.v[2] * normal.v[2]);
            const float light = .75f + .25f * std::max(0.f, (-.4f * normal.v[X] - .7f * normal.v[Y] - .6f * normal.v[Z]) / std::max(length, .001f));
            const unsigned r = unsigned(std::min(255.f, c.color.r * light));
            const unsigned g = unsigned(std::min(255.f, c.color.g * light));
            const unsigned b = unsigned(std::min(255.f, c.color.b * light));
            out.rgba = r | (g << 8) | (b << 16) | (unsigned(triangle.transparent ? c.color.a : 255) << 24);
            out.u = c.u;
            out.v = c.v;
        }
        auto* image = triangle.aerial ? aerialTexture : skinTexture;
        fr::VulkanBatch batch{};
        batch.texture = triangle.textured && image ? image->id : 0;
        batch.blend = triangle.additive ? 2 : triangle.transparent ? 1 : 0;
        batch.depthWrite = !triangle.transparent;
        batch.alphaRef = .01f;
        if (pass == 0) FrSubmitNativeTriangles(vertices, 3, batch);
        if (pass == 1) {
            // Use the frontend reflection map and the car's own material colour,
            // independent of the background track's lighting and environment map.
            const unsigned rgb = unsigned(CarInfo[car].EnvRGB);
            for (int i = 0; i < 3; ++i) {
                auto normal = rotate(triangle.corners[i].normal);
                const float length = std::max(float(VecLen(&normal)), .001f);
                vertices[i].u = .5f + .5f * normal.v[X] / length;
                vertices[i].v = .5f + .5f * normal.v[Y] / length;
                vertices[i].rgba = ((rgb >> 16) & 255) | (rgb & 0xff00) |
                                   ((rgb & 255) << 16) | 0xff000000u;
            }
            batch.texture = reflectionTexture->id;
            batch.blend = 2;
            batch.depthWrite = false;
            FrSubmitNativeTriangles(vertices, 3, batch);
        }
    }
    }
    FrClearSceneScissor();
    BeginTextState();
}

long FrDrawCarCarousel(const long* cars, int count, long selected, float y, bool interactive, bool skinMode,
                       long& confirmed) {
    const bool local = FrLocalCarSelectorActive() != 0;
    const float itemScale = local ? 1.6f : 1.f;
    const float rowHeight = 100.f * itemScale;
    const float spacing = 88.f * itemScale;
    confirmed = false;
    if (!count) return -1;
    static long previousSlots[5] = {-1, -1, -1, -1, -1};
    static float offsets[5]{};
    static bool mouseStates[5]{};
    const int slot = FrSplitInput.active ? FrSplitInput.owner + 1 : 0;
    auto& previous = previousSlots[slot]; auto& offset = offsets[slot]; auto& mouseWasDown = mouseStates[slot];
    int index = 0, previousIndex = -1;
    for (int i = 0; i < count; ++i) {
        if (cars[i] == selected) index = i;
        if (cars[i] == previous) previousIndex = i;
    }
    if (previous != selected) {
        if (previousIndex >= 0) {
            int steps = index - previousIndex;
            if (steps > count / 2) steps -= count;
            if (steps < -count / 2) steps += count;
            offset += steps * spacing;
            offset = std::clamp(offset, -3 * spacing, 3 * spacing);
        }
        previous = selected;
    }
    offset *= std::exp(-12.f * TimeStep);
    float mx = 0, my = 0;
    auto* window = SDL_GetKeyboardFocus();
    const bool down = (SDL_GetMouseState(&mx, &my) & SDL_BUTTON_LMASK) != 0;
    bool click = interactive && window && !FrInputSuppressed() && SDL_GetMouseFocus() == window && down && !mouseWasDown;
    mouseWasDown = down;
    if (window) {
        int w, h; SDL_GetWindowSize(window, &w, &h);
        mx *= 640.f / std::max(1, w); my *= 480.f / std::max(1, h);
    }
    long clicked = -1;
    if (click && skinMode && my >= screenY(300) && my < screenY(325)) {
        if (mx >= screenX(170) && mx < screenX(230)) clicked = -3;
        if (mx > screenX(410) && mx <= screenX(470)) clicked = -2;
    }
    static float wheelRemainder = 0;
    if (interactive && window && !FrInputSuppressed() && mx >= screenX(24) && mx <= screenX(616) &&
        my >= screenY(y) && my <= screenY(y + 100)) {
        wheelRemainder += FrDesktopMouseWheel();
        const int steps = int(wheelRemainder);
        if (steps) {
            wheelRemainder -= steps;
            clicked = cars[(index - steps % count + count) % count];
        }
    } else wheelRemainder = 0;
    if (FrLocalCarSelectorActive()) FrSetSceneViewport(carouselViewport[0], carouselViewport[1], carouselViewport[2], carouselViewport[3]);
    if (!FrLocalCarSelectorActive()) DrawNewSpruBox(24, y, 592, 100);
    const float left = local ? 320 - localCarouselWidth * .5f : 29;
    const float right = local ? 320 + localCarouselWidth * .5f : 611;
    FrSetSceneScissor(screenX(left), screenY(y + 5), screenX(right), screenY(y + rowHeight - 5));
    const int reach = int(std::ceil(localCarouselWidth / 176.f)) + 3;
    const int first = local ? -reach : count < 9 ? -(count / 2) : -5;
    const int last = local ? reach : count < 9 ? first + count - 1 : 5;
    for (int relative = first; relative <= last; ++relative) {
        const int item = ((index + relative) % count + count) % count;
        const float size = (relative == 0 ? 84.f : 70.f) * itemScale;
        const float x = 320 + relative * spacing + offset - size * .5f;
        const float top = y + (rowHeight - size) * .5f;
        if (x + size < left || x > right) continue;
        FrDrawCarPicture(cars[item], x, top, size, size, false);
        if (click && mx >= screenX(x) && mx <= screenX(x + size) && my >= screenY(top) && my <= screenY(top + size)) {
            clicked = cars[item];
            confirmed = true;
        }
    }
    FrClearSceneScissor();
    if (local) FrSetSceneViewport(carouselViewport[4], carouselViewport[5], carouselViewport[6], carouselViewport[7]);
    return clicked;
}

void FrCarPreviewTestAction(const char* action) {
    if (!strcmp(action, "TEST_SELECTOR_CAR") || !strcmp(action, "TEST_SELECTOR_SKIN")) {
        const bool skin = !strcmp(action, "TEST_SELECTOR_SKIN");
        if ((FrCarSelectorSkinMode() != 0) != skin)
            throw std::runtime_error("Unified car selector is in the wrong mode");
        return;
    }
    if (strcmp(action, "TEST_PREVIEW_ROTATE"))
        return;
    if (mesh.empty() || !skinTexture)
        throw std::runtime_error("Car dialog has no model or skin texture");
    if (loadedCar != gTitleScreenVars.pCurrentPlayer->iCarNum ||
        loadedSkin != FrSelectedCarSkin(loadedCar))
        throw std::runtime_error("Car dialog displays a stale asynchronous preview");
    const float oldYaw = yaw, oldPitch = pitch;
    rotateInput(30, 8, 0, 0, 0);
    if (yaw >= oldYaw || pitch <= oldPitch)
        throw std::runtime_error("Mouse drag did not rotate the car dialog");
    const float mouseYaw = yaw;
    rotateInput(0, 0, 1, -.5f, .25f);
    if (yaw == mouseYaw)
        throw std::runtime_error("Right stick did not rotate the car dialog");
    const float stickYaw = yaw, stickPitch = pitch;
    rotateInput(0, 0, .1f, -.1f, 1);
    if (yaw != stickYaw || pitch != stickPitch)
        throw std::runtime_error("Car dialog ignores the stick deadzone");
    rotateIdle(true, 0, 0, 1);
    rotateIdle(false, .5f, 0, 1);
    rotateIdle(false, 0, -.5f, 1);
    if (yaw != stickYaw)
        throw std::runtime_error("Automatic rotation interferes with manual control");
    rotateIdle(false, .1f, -.1f, 1);
    if (yaw == stickYaw || pitch != stickPitch)
        throw std::runtime_error("Idle preview did not rotate horizontally");
    puts("PASS car dialog model, skin, mouse rotation and right-stick deadzone");
}

void FrSwapLocalCarPreview(int player) { swapPreview(player); }
void FrRotateLocalCarPreview(int player) {
    rotateInput(0, 0, g_Controllers[player].fX2, g_Controllers[player].fY2, TimeStep);
    rotateIdle(false, g_Controllers[player].fX2, g_Controllers[player].fY2, TimeStep);
}
void FrCheckLocalCarPreview(int player, long car, int skin) {
    const auto& preview = localPreviews[player];
    if (preview.loadedCar != car || preview.loadedSkin != skin || preview.mesh.empty())
        throw std::runtime_error("Local player preview did not load its own car and skin");
}

void FrSetLocalCarouselWidth(float width) { localCarouselWidth = width; }

void FrSetLocalCarouselViewport(float x, float y, float w, float h, float rx, float ry, float rw, float rh) {
    const float values[] = {x, y, w, h, rx, ry, rw, rh};
    std::copy(values, values + 8, carouselViewport);
}
