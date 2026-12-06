#include "editor/fr_editor_track.h"
#include "editor/fr_editor_catalogue.h"
#include "ui/fr_ui_control_hints.h"
#include "editor/fr_editor_motion.h"
#include <future>
#include <atomic>
#include <SDL3/SDL.h>
#include "editor/fr_editor_track_ui.h"
#include "render/fr_render_canvas.h"
#include "sound/fr_sound_audio.h"
#include <algorithm>
#include <memory>
#include <cmath>
#include <map>
#include <fstream>
#include <iomanip>
#include "system/fr_system_engine_headers.h"
#include "physics/fr_physics_motion.h"
#include "object/fr_object_train_route.h"
#include "race/fr_custom_championship.h"
#include "ui/fr_ui_menu_text.h"
#include "ui/fr_ui_menu_draw.h"
#include "ui/fr_ui_text.h"
#include "ui/fr_ui_show_message.h"
#include "ui/fr_ui_enter_name.h"
#include "system/fr_system_content.h"
#undef bool

namespace {
fr_editor::Theme theme;
fr_editor::Track draft;
bool draftInitialized = false;
bool loaded = false, painting = false, loadRequested = false, active = false;
int objectYaw = 0, objectPitch = 0;
bool objectVertical = false;
bool placingPickups = false, showGrid = true, testExport = false, testDriving = false;
GAME_SETTINGS savedGameSettings{};
TITLESCREENVARS savedTitleSettings{};
std::string savedLevelDirectory;
std::filesystem::path testTrackPath;
enum class Screen {
    Menu,
    Place,
    Modules,
    Pickups,
    Objects,
    Adjust,
    Save,
    Load,
    New,
    Export,
    Quit,
    Confirm
};
Screen screen = Screen::Menu, pending = Screen::Menu;
float uiTime = 0, popup = 0, popupTarget = 1, panelTime = 0, moduleSlide = 0, adjustView = 0;
float carouselPosition = 0, carouselTarget = 0;
int group = 0, panelRow = 0, newChoice = 0, objectGroup = 0, objectChoice = 0;
bool editName = false, exportDone = false, objectSearch = false;
std::string objectQuery;
std::future<void> exportJob;
std::atomic<int> exportStage{0};
std::filesystem::path exportedPath;
float cameraX = 7000, cameraZ = 7000, targetYaw = .15f;
float targetPitch = .85f, targetDistance = 8500.f, panX = 0, panZ = 0;
float projectionX = 320, projectionY = 240, projectionFocal = 540;
float objectX = 7000, objectZ = 7000;
std::string nameBuffer;
float leftEdge() {
    return -FrWideOffset();
}
float rightEdge() {
    return 640 + FrWideOffset();
}
float topEdge() {
    return -FrTallOffset();
}
float bottomEdge() {
    return 480 + FrTallOffset();
}
void enter(Screen next) {
    screen = next;
    pending = next;
    panelTime = 0;
    if (next == Screen::Modules || next == Screen::Objects || next == Screen::Adjust) moduleSlide = 0;
    if (next == Screen::Modules) {
        carouselPosition = carouselTarget = float(group);
    }
    if (next == Screen::Objects) carouselPosition = carouselTarget = float(objectChoice);
    panelRow = 0;
    editName = false;
    objectSearch = false;
    painting = next == Screen::Place || next == Screen::Pickups;
    placingPickups = next == Screen::Pickups;
}
void sound(const char* name);
void menu() {
    if (screen == Screen::Modules || screen == Screen::Objects || screen == Screen::Adjust) {
        pending = Screen::Menu;
        sound("menuout");
        return;
    }
    enter(Screen::Menu);
    popupTarget = 1;
    sound("menuin");
}

int transition = 0;
FrMenuHeader* editorHeader = nullptr;
float cameraYaw = 0.15f, cameraPitch = 0.85f, cameraDistance = 8500.f;
int cursorX = 7, cursorZ = 7, module = 1, direction = 0, elevation = 0, slot = 0;
std::vector<std::filesystem::path> drafts;
std::vector<std::wstring> draftLabels;
std::vector<fr_editor::Face> preview;
std::vector<FrTexture*> textures(8, nullptr);
std::vector<std::filesystem::path> decorationTextures(8);
std::vector<fr_editor::Decoration> catalogue;
std::array<std::vector<int>,4> objectGroups;

std::map<std::string,std::vector<fr_editor::Face>> objectMeshes;
const wchar_t* objectGroupNames[] = {L"Pickups",L"Game objects",L"Models",L"Effects"};
std::vector<fr_editor::Track> undo;
std::wstring notice = L"Edit the starter circuit, then export it to the track list.";
wchar_t labels[12][128]{};
MENU editor{};
std::filesystem::path draftsDirectory() {
    const char* test = std::getenv("FREEVOLT_EDITOR_DRAFTS");
    return test ? test : "saves/editor";
}
std::map<std::string, unsigned> editorSounds;
void sound(const char* name) {
    if (!g_DesktopAudio)
        return;
    auto& ids = editorSounds;
    auto it = ids.find(name);
    if (it == ids.end())
        it = ids.emplace(name, g_DesktopAudio->loadCustomEffect(
                                   (std::string("wavs/edit/") + name + ".wav").c_str(), 0))
                 .first;
    g_DesktopAudio->playEffect(it->second);
}
void status(const char* text) {
    notice.assign(text, text + strlen(text));
}
void filterObjects() {
    for (auto& list : objectGroups) list.clear();
    std::string query = objectQuery;
    for (auto& c : query) c = char(std::tolower(static_cast<unsigned char>(c)));
    for (int i=0;i<int(catalogue.size());++i) {
        std::string name = catalogue[i].name;
        for (auto& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
        if (name.find(query) != std::string::npos) objectGroups[catalogue[i].category].push_back(i);
    }
    if (objectGroups[objectGroup].empty())
        for (int category=0;category<4;++category)
            if (!objectGroups[category].empty()) { objectGroup=category; break; }
    objectChoice=0; carouselPosition=carouselTarget=0;
}
const fr_editor::Decoration& chosenObject() {
    return catalogue.at(objectGroups[objectGroup].at(objectChoice));
}
std::vector<fr_editor::Face> objectFaces(const fr_editor::Decoration& d, bool animate = false) {
    if(d.category==1 && d.type>=0)
        return fr_editor::decorationPreview(d,animate ? uiTime : 0,[](const auto& part) {
            return objectFaces(part);
        });
    const std::string key = d.model + "|" + d.textureStem + "|" + std::to_string(d.type);
    auto found = objectMeshes.find(key);
    if (found == objectMeshes.end()) {
        auto origin = d; origin.position = {}; origin.direction = 0; origin.pitch = 0;
        auto faces = fr_editor::decorationGeometry(origin, ".", decorationTextures);
        while (textures.size() < decorationTextures.size()) {
            const auto path = decorationTextures[textures.size()].string();
            auto* texture = FrLoadBitmapTexture(path.c_str(), nullptr, false, true);
            if (texture) texture->repeat = true;
            textures.push_back(texture);
        }
        found = objectMeshes.emplace(key,std::move(faces)).first;
    }
    auto faces = found->second;
    for (auto& face : faces)
        for (int i=0;i<face.count;++i)
            face.vertices[i] = fr_editor::transformObject(face.vertices[i],d);
    return faces;
}
fr_editor::Decoration objectPlacement() {
    auto d = chosenObject();
    const bool pickup = d.type == 30 || d.type == 50;
    d.direction = pickup ? 0 : objectYaw; d.pitch = pickup ? 0 : objectPitch;
    float base = 0;
    if (d.type < 0 || d.category == 1) {
        const auto faces = objectFaces(d);
        base = -1e20f;
        for (const auto& face : faces) for (int i=0;i<face.count;++i)
            base = (std::max)(base,face.vertices[i].y);
        if (faces.empty()) base=0;
    } else if (d.type == 30 || d.type == 50) base=60;
    d.position = {objectX,-elevation*125.f-base,objectZ};
    return d;
}
void refreshPreview();
void trimObjectCache() {
    if (textures.size() <= 128) return;
    for (size_t i=8;i<textures.size();++i) if (textures[i]) textures[i]->Release();
    textures.resize(8); decorationTextures.resize(8); objectMeshes.clear();
    refreshPreview();
}
void objectCategory(int step) {
    trimObjectCache();
    for (int tries=0;tries<4;++tries) {
        objectGroup = (objectGroup + step + 4) % 4;
        if (!objectGroups[objectGroup].empty()) break;
    }
    objectChoice = 0; carouselPosition = carouselTarget = 0;
}
void objectStep(int step) {
    trimObjectCache();
    const int count = int(objectGroups[objectGroup].size());
    if (!count) return;
    objectChoice = (objectChoice + step + count*10) % count;
    carouselTarget += float(step);
}
void refreshPreview() {
    preview.clear();
    for (const auto& chunk : fr_editor::trackGeometry(theme, draft))
        preview.insert(preview.end(), chunk.begin(), chunk.end());
    for (const auto& d : draft.decorations) {
        auto faces = objectFaces(d);
        preview.insert(preview.end(),faces.begin(),faces.end());
    }
}
void remember() {
    if (undo.size() == 32)
        undo.erase(undo.begin());
    undo.push_back(draft);
}
void scanDrafts() {
    drafts.clear();
    std::error_code ec;
    for (const auto& e : std::filesystem::directory_iterator(draftsDirectory(), ec))
        if (e.path().extension() == ".fvtrack")
            drafts.push_back(e.path());
    std::sort(drafts.begin(), drafts.end());
    draftLabels.clear();
    for (const auto& path : drafts) {
        std::ifstream file(path);
        std::string magic, name;
        int version = 0;
        file >> magic >> version >> std::quoted(name);
        if (magic != "FVTRACK" || name.empty())
            name = path.stem().string();
        if (name.size() > 24)
            name.resize(24);
        auto label = std::wstring(name.begin(), name.end()) + L"  [" + path.stem().wstring() + L"]";
        draftLabels.push_back(std::move(label));
    }
    slot = std::clamp(slot, 0, (std::max)(0, int(drafts.size()) - 1));
}
std::filesystem::path nextPath(const std::filesystem::path& dir, const char* prefix, const char* extension) {
    for (int i = 1; i < 10000; ++i) {
        char name[64];
        snprintf(name, sizeof(name), "%s%04d%s", prefix, i, extension);
        auto path = dir / name;
        if (!std::filesystem::exists(path) && !std::filesystem::exists(path.string() + ".building") &&
            !std::filesystem::exists(path.string() + ".tmp"))
            return path;
    }
    throw std::runtime_error("All track slots are occupied.");
}
void labelText() {
    swprintf(labels[0], L"Modules");
    swprintf(labels[1], L"Objects");
    swprintf(labels[2], L"Adjust");
    swprintf(labels[3], L"Save");
    swprintf(labels[4], L"New");
    swprintf(labels[5], L"Load");
    swprintf(labels[6], L"Export");
    swprintf(labels[7], L"Quit");
}
void create(FrMenuHeader* h, MENU*) {
    scanDrafts();
    labelText();
    for (int i = 0; i < 8; ++i)
        h->AddMenuItem(labels[i]);
}
void quad(float x, float y, float w, float h, unsigned color) {
    fr::ScreenVertex v[4]{};
    const float xx[4] = {x, x + w, x + w, x}, yy[4] = {y, y, y + h, y + h};
    for (int i = 0; i < 4; ++i) {
        v[i].sx = xx[i];
        v[i].sy = yy[i];
        v[i].rhw = 1;
        v[i].color = color;
    }
    fr::drawScreen(fr::Primitive::Quads, v, 4);
}
void text(float x, float y, const wchar_t* str, unsigned color = 0xffeeeeee, float width = 600, unsigned flags = 0) {
    const float sx = g_pFont->m_fXScaleFactor, sy = g_pFont->m_fYScaleFactor;
    g_pFont->SetScaleFactors(1.f, 1.f);
    BeginTextState();
    g_pFont->DrawText(x, y, color, str, flags | MENU_FONT_TRUNCATED, width);
    g_pFont->SetScaleFactors(sx, sy);
}
// The old editor's geometry uses downward Y. Project camera-space vertices with
// reciprocal depth, so the native GPU pipeline interpolates textures in perspective.
struct ViewVertex {
    float x, y, z, u, v;
    unsigned color;
};
ViewVertex eye(fr_editor::Vec p, fr_editor::UV uv = {}, unsigned color = 0xffffffff) {
    const float dx = p.x - cameraX, dz = p.z - cameraZ;
    const float forward = dx * sinf(cameraYaw) + dz * cosf(cameraYaw);
    return {dx * cosf(cameraYaw) - dz * sinf(cameraYaw),
            p.y * cosf(cameraPitch) - forward * sinf(cameraPitch),
            cameraDistance + forward * cosf(cameraPitch) + p.y * sinf(cameraPitch),
            uv.u,
            uv.v,
            color};
}
fr::ScreenVertex project(const ViewVertex& p) {
    fr::ScreenVertex v{};
    v.sx = projectionX + p.x * projectionFocal / p.z;
    v.sy = projectionY + p.y * projectionFocal / p.z;
    v.sz = 1.f - 100.f / p.z;
    v.rhw = 1.f / p.z;
    v.specular = 0xff000000;
    v.tu = p.u;
    v.tv = p.v;
    v.color = p.color;
    return v;
}
ViewVertex interpolate(const ViewVertex& a, const ViewVertex& b, float t) {
    unsigned color = 0;
    for (int shift = 0; shift < 32; shift += 8)
        color |= unsigned(((a.color >> shift) & 255) * (1 - t) + ((b.color >> shift) & 255) * t) << shift;
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t,
            a.u + (b.u - a.u) * t, a.v + (b.v - a.v) * t, color};
}
void line3d(fr_editor::Vec a, fr_editor::Vec b, unsigned color) {
    auto p = eye(a, {}, color), q = eye(b, {}, color);
    if (p.z < 110 && q.z < 110)
        return;
    if (p.z < 110)
        p = interpolate(p, q, (110 - p.z) / (q.z - p.z));
    if (q.z < 110)
        q = interpolate(q, p, (110 - q.z) / (p.z - q.z));
    fr::ScreenVertex v[] = {project(p), project(q)};
    fr::drawScreen(fr::Primitive::Lines, v, 2);
}
void drawFaces(const std::vector<fr_editor::Face>& faces, bool ghost, bool cutaway = false) {
    // Finish opaque depth first, then blend translucent surfaces back to front.
    // Native multipart models are assembled body-first/head-last: drawing in
    // file order let a later opaque head overwrite an already blended wing.
    std::vector<const fr_editor::Face*> ordered;
    std::vector<std::pair<float,const fr_editor::Face*>> translucent;
    ordered.reserve(faces.size());
    for (const auto& face : faces) {
        if (ghost || (face.flags & POLY_SEMITRANS)) {
            float depth=0;
            for(int i=0;i<face.count;++i) depth+=eye(face.vertices[i]).z;
            translucent.emplace_back(depth / (std::max)(1,face.count),&face);
        } else ordered.push_back(&face);
    }
    std::stable_sort(translucent.begin(),translucent.end(),[](const auto& a,const auto& b) {
        return a.first>b.first;
    });
    for(const auto& entry:translucent) ordered.push_back(entry.second);
    for (const auto* face : ordered) {
        const auto& f=*face;
        if (cutaway && !(f.flags & POLY_DOUBLE)) {
            const auto a = f.vertices[0], b = f.vertices[1], c = f.vertices[2];
            const fr_editor::Vec u{a.x - b.x, a.y - b.y, a.z - b.z}, v{c.x - b.x, c.y - b.y, c.z - b.z};
            const fr_editor::Vec n{u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
            const float cx = cameraX - cameraDistance * cosf(cameraPitch) * sinf(cameraYaw);
            const float cy = -cameraDistance * sinf(cameraPitch);
            const float cz = cameraZ - cameraDistance * cosf(cameraPitch) * cosf(cameraYaw);
            if (n.x * (cx - b.x) + n.y * (cy - b.y) + n.z * (cz - b.z) <= 0)
                continue;
        }
        ViewVertex input[8], clipped[8];
        for (int i = 0; i < f.count; ++i)
            input[i] = eye(f.vertices[i], f.uv[i], ghost ? 0x9090ffff : f.colors[i]);
        int count = 0;
        for (int i = 0; i < f.count; ++i) {
            const auto& a = input[i];
            const auto& b = input[(i + 1) % f.count];
            if (a.z >= 110)
                clipped[count++] = a;
            if ((a.z >= 110) != (b.z >= 110))
                clipped[count++] = interpolate(a, b, (110 - a.z) / (b.z - a.z));
        }
        if (count < 3)
            continue;
        fr::ScreenVertex vertices[8];
        for (int i = 0; i < count; ++i)
            vertices[i] = project(clipped[i]);
        fr::canvasState().texture = f.page >= 0 && f.page < int(textures.size()) ? textures[f.page] : nullptr;
        // Editor exports and previews both keep the full view clear.
        fr::canvasState().fog = false;
        const bool transparent = ghost || (f.flags & POLY_SEMITRANS);
        fr::canvasState().blend = transparent;
        fr::canvasState().alphaModulate = transparent;
        fr::canvasState().depthWrite = !transparent;
        fr::drawScreen(fr::Primitive::Fan, vertices, count);
    }
}
void frame(float x, float y, float w, float h, bool = false) {
    DrawNewSpruBox(x, y, w, h);
}
void drawModelPreview(float x, float y, float w, float h, std::vector<fr_editor::Face> faces, const std::vector<fr_editor::Face>& bounds = {}) {
    if (y >= bottomEdge() || y + h <= topEdge())
        return;
    if (faces.empty()) return;
    fr_editor::Vec lo{1e20f, 1e20f, 1e20f}, hi{-1e20f, -1e20f, -1e20f};
    for (const auto& f : bounds.empty() ? faces : bounds)
        for (int i = 0; i < f.count; ++i) {
            auto v = f.vertices[i];
            lo.x = (std::min)(lo.x, v.x);
            lo.y = (std::min)(lo.y, v.y);
            lo.z = (std::min)(lo.z, v.z);
            hi.x = (std::max)(hi.x, v.x);
            hi.y = (std::max)(hi.y, v.y);
            hi.z = (std::max)(hi.z, v.z);
        }
    const float extent = (std::max)({hi.x-lo.x, hi.y-lo.y, hi.z-lo.z, 1.f});
    const float previewScale = 1000.f / extent;
    for (auto& f : faces)
        for (int i = 0; i < f.count; ++i) {
            auto& v = f.vertices[i];
            v.x = (v.x-(lo.x+hi.x)*.5f)*previewScale;
            v.y = (v.y-(lo.y+hi.y)*.5f)*previewScale;
            v.z = (v.z-(lo.z+hi.z)*.5f)*previewScale;
        }
    const float oldX = cameraX, oldZ = cameraZ, oldYaw = cameraYaw, oldPitch = cameraPitch,
                oldDistance = cameraDistance, oldPX = projectionX, oldPY = projectionY,
                oldFocal = projectionFocal;
    cameraX = cameraZ = 0;
    cameraYaw = uiTime * .6f;
    cameraPitch = .7f;
    cameraDistance = 1800.f;
    projectionX = x + w * .5f;
    projectionY = y + h * .5f;
    projectionFocal = (std::min)(w, h) * 1.25f;
    const float sx = (std::min)(1.f, FrHorizontalScale()), sy = (std::min)(1.f, 1.f / FrHorizontalScale());
    FrSetSceneScissor(320 + (x - 320) * sx, 240 + (y - 240) * sy, 320 + (x + w - 320) * sx,
                      240 + (y + h - 240) * sy);
    FrClearSceneRegion(0, false);
    fr::canvasState() = {};
    fr::canvasState().depthTest = true;
    fr::canvasState().depthWrite = true;
    drawFaces(faces, false);
    FrClearSceneScissor();
    cameraX = oldX;
    cameraZ = oldZ;
    cameraYaw = oldYaw;
    cameraPitch = oldPitch;
    cameraDistance = oldDistance;
    projectionX = oldPX;
    projectionY = oldPY;
    projectionFocal = oldFocal;
}
std::wstring moduleDetails() {
    wchar_t info[80] = {};
    const auto variants = fr_editor::selectedModuleVariants(group, module);
    const int index = int(std::find(variants.begin(), variants.end(), module) - variants.begin()) + 1;
    const bool styles = fr_editor::moduleGroups[group].first != fr_editor::moduleGroups[group].alternate;
    const int style = fr_editor::isAlternateModule(group, module) ? 2 : 1;
    if (variants.size() > 1 && styles)
        swprintf(info, L"Variant %d / %d   Style %d / 2", index, int(variants.size()), style);
    else if (variants.size() > 1)
        swprintf(info, L"Variant %d / %d", index, int(variants.size()));
    else if (styles)
        swprintf(info, L"Style %d / 2", style);
    return info;
}
std::wstring moduleName() {
    const auto* name = fr_editor::moduleGroups[group].name;
    std::wstring result(name, name + strlen(name));
    if (!result.empty()) result[0] = towupper(result[0]);
    return result;
}
void changeStyle() {
    const auto g = fr_editor::moduleGroups[group];
    if (g.first == g.alternate) return;
    module = fr_editor::isAlternateModule(group, module) ? g.first : g.alternate;
    g_SoundEngine.Play2DSound(gMenuInputSFXIndex[MENU_INPUT_UP], FALSE, NULL, 44100);
}
void draw(FrMenuHeader*, MENU*) {
    const auto old = fr::canvasState();
    const auto transform = fr::canvasTransform();
    fr::canvasTransform().forceAspect = true;
    const float l = leftEdge(), r = rightEdge(), t = topEdge(), b = bottomEdge();
    const wchar_t* title = screen == Screen::Objects ? L"Objects" : screen == Screen::Modules ? L"Modules" : screen == Screen::Save ? L"Save Track" :
        screen == Screen::Load ? L"Load Track" : screen == Screen::New ? L"New Track" :
        screen == Screen::Quit ? L"Leave Editor" : screen == Screen::Confirm ? L"Replace Track" :
        screen == Screen::Adjust ? L"Track Settings" : screen == Screen::Export ? L"Export Track" : L"Track Editor";
    FrRequestMenuTitle(title);
    const bool modules = screen == Screen::Modules || screen == Screen::Objects;
    const float panelW = modules ? r - l - 48 :
        (std::min)(screen == Screen::Adjust ? 360.f : screen == Screen::Export ? 300.f : 420.f, r - l - 48);
    const float panelX = modules ? l + 24 : 320 - panelW * .5f;
    const float easedSlide = moduleSlide * moduleSlide * (3 - 2 * moduleSlide);
    const float baseY = t + 98;
    const float panelY = baseY + ((modules || screen == Screen::Adjust) ? (1 - easedSlide) * (b - baseY + 32) : 0);
    const float panelH = b - baseY - 96;
    auto row = [&](int i, const std::wstring& value) {
        text(panelX + 24, panelY + MENU_TOP_PAD + i * float(MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP), value.c_str(), i == panelRow ? MENU_TEXT_RGB_HILITE : 0xffffffff,
             panelW - 48);
    };
    if (modules) {
        fr::canvasState() = {};
        frame(panelX, panelY, panelW, panelH, true);
        const auto name = screen == Screen::Objects ? (objectGroups[objectGroup].empty() ? std::string("No matching objects") : chosenObject().name) : std::string(fr_editor::moduleGroups[group].name);
        std::wstring heading(name.begin(), name.end());
        if (!heading.empty()) heading[0] = towupper(heading[0]);
        text(panelX + panelW * .5f, panelY + 12, heading.c_str(), MENU_TEXT_RGB_NORMAL,
             panelW - 40, MENU_FONT_CENTER_X);
        if (screen == Screen::Objects && !objectGroups[objectGroup].empty()) {
            const auto& d=chosenObject();
            text(panelX+panelW*.5f,panelY+34,d.type<0 ? L"Static model" :
                d.category==3 ? L"Game effect" : L"Game object",MENU_TEXT_RGB_NORMAL,panelW-40,MENU_FONT_CENTER_X);
        }
        const int nearest = int(std::floor(carouselPosition + .5f));
        // Each card has its own depth viewport, so adjacent modules cannot occlude one another.
        for (int offset = -2; offset <= 2; ++offset) {
            const int index = nearest + offset;
            const float distance = float(index) - carouselPosition;
            if ((std::abs)(distance) > 1.4f) continue;
            const int count = screen == Screen::Objects ? int(objectGroups[objectGroup].size()) : 15;
            if (count == 0 || (count == 1 && offset != 0)) continue;
            const int category = (index % count + count) % count;
            const float scale = 1.f - .5f * (std::min)(1.f, (std::abs)(distance));
            const float width = panelW * .4f * scale;
            const float height = (panelH - 76) * scale;
            const float centerX = panelX + panelW * (.5f + distance * .28f);
            const float centerY = panelY + panelH * .53f;
            auto faces = screen == Screen::Objects ? objectFaces(catalogue[objectGroups[objectGroup][category]],true) :
                fr_editor::geometry(theme, {category == group ? module : fr_editor::moduleGroups[category].first,0,0},0,0);
            const auto bounds = screen == Screen::Objects ? objectFaces(catalogue[objectGroups[objectGroup][category]]) : std::vector<fr_editor::Face>{};
            drawModelPreview(centerX - width * .5f, centerY - height * .5f, width, height, std::move(faces),bounds);
        }
        const auto info = screen == Screen::Objects ? std::wstring(objectGroupNames[objectGroup]) + L"   " +
            std::to_wstring(objectGroups[objectGroup].empty() ? 0 : objectChoice+1) + L" / " + std::to_wstring(objectGroups[objectGroup].size()) +
            (objectGroup == 3 ? L"   Effect marker" : L"") : moduleDetails();
        if (!info.empty())
            text(panelX + panelW * .5f, panelY + panelH - (screen == Screen::Objects ? 48 : 28), info.c_str(), MENU_TEXT_RGB_NORMAL,
                 panelW - 40, MENU_FONT_CENTER_X);
        if (screen == Screen::Objects) {
            const std::wstring search = L"Search: " + std::wstring(objectQuery.begin(),objectQuery.end()) +
                (objectSearch && int(uiTime*2)%2 == 0 ? L"_" : L"");
            text(panelX+24,panelY+panelH-26,search.c_str(),objectSearch ? MENU_TEXT_RGB_CHOICE : MENU_TEXT_RGB_NORMAL,panelW-48);
        }
    } else if (screen == Screen::Save) {
        frame(panelX, panelY, panelW, 150, true);
        row(0, L"Name: " + std::wstring(nameBuffer.begin(), nameBuffer.end()) +
                   (editName && int(uiTime * 2) % 2 == 0 ? L"_" : L""));
        row(1, L"Save track");
        row(2, L"Cancel");
    } else if (screen == Screen::Load) {
        frame(panelX, panelY, panelW, panelH, true);
        if (drafts.empty())
            row(0, L"No saved tracks");
        int first = (std::max)(0, panelRow - 10);
        for (int i = first; i < (std::min)(int(drafts.size()), first + 11); ++i) {
            text(panelX + 24, panelY + MENU_TOP_PAD + (i - first) * float(MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP), draftLabels[i].c_str(),
                 i == panelRow ? MENU_TEXT_RGB_HILITE : 0xffffffff, panelW - 48);
        }

    } else if (screen == Screen::New || screen == Screen::Quit || screen == Screen::Confirm) {
        frame(panelX, panelY, panelW, 175, true);
        if (screen == Screen::New) {
            row(0, L"New empty track");
            row(1, L"New starter circuit");
            row(2, L"Cancel");
        } else if (screen == Screen::Quit) {
            row(0, L"Keep editing");
            row(1, L"Save and return to Main Menu");
            row(2, L"Return without saving");
        } else {
            row(0, L"Keep current draft");
            row(1, L"Replace current draft");
        }
    } else if (screen == Screen::Adjust) {
        const float pitch = MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP;
        frame(panelX, panelY, panelW, MENU_TOP_PAD + MENU_BOTTOM_PAD + 6 * MENU_TEXT_HEIGHT + 5 * MENU_TEXT_VSKIP);
        const wchar_t* names[] = {L"Width", L"Height", L"Shift horizontal", L"Shift vertical"};
        for (int i = 0; i < 4; ++i) {
            row(i, names[i]);
            wchar_t value[32];
            if (i < 2) swprintf(value, L"%d", i == 0 ? draft.width : draft.height);
            else wcscpy_s(value, L"Move");
            const float sx = g_pFont->m_fXScaleFactor, sy = g_pFont->m_fYScaleFactor;
            g_pFont->SetScaleFactors(1.f, 1.f);
            g_pFont->Begin();
            DrawMenuTextWithArrows(i == panelRow, panelX + 250, panelY + MENU_TOP_PAD + i * pitch,
                                  MENU_TEXT_RGB_NORMAL, value, panelW - 280);
            g_pFont->End();
            g_pFont->SetScaleFactors(sx, sy);
        }
        text(panelX + 24, panelY + MENU_TOP_PAD + 5 * pitch, L"Back",
             panelRow == 4 ? MENU_TEXT_RGB_HILITE : MENU_TEXT_RGB_NORMAL, panelW - 48);
    } else if (screen == Screen::Export) {
        frame(panelX, panelY, 300, 220, true);
        const wchar_t* stages[] = {L"Validating circuit", L"Building modules",       L"Optimizing collisions",
                                   L"Writing world",      L"Writing collision mesh", L"Writing navigation",
                                   L"Writing pickups",    L"Copying textures",       L"Finishing export"};
        text(panelX + 24, panelY + 24, exportDone ? L"Export complete" : stages[exportStage.load()],
             0xffffffff, 252);
        DrawScale(exportDone ? 100.f : float(exportStage.load() + 1) * 10.f,
                  panelX + 24, panelY + 80, 252, 20);
        text(panelX + 24, panelY + 130, exportDone ? L"Available in the track list" : L"Preparing your track...",
             0xffeeeeee, 252);
    }
    if (popup > 0) {
        const float eased = popup * popup * (3 - 2 * popup);
        const float x = l + 24 - (1 - eased) * 236, y = t + 114;
        frame(x, y, 208, MENU_TOP_PAD + MENU_BOTTOM_PAD + 8 * MENU_TEXT_HEIGHT + 7 * MENU_TEXT_VSKIP);
        for (int i = 0; i < 8; ++i)
            text(x + 20, y + MENU_TOP_PAD + i * float(MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP), labels[i],
                 i == editor.CurrentItemIndex ? MENU_TEXT_RGB_HILITE : MENU_TEXT_RGB_NORMAL, 168);
    }
    if (screen == Screen::Place || screen == Screen::Pickups) {
        const auto details = screen == Screen::Place ? moduleDetails() : std::wstring{};
        const float height = MENU_TOP_PAD + MENU_BOTTOM_PAD + MENU_TEXT_HEIGHT +
            (details.empty() ? 0 : MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP);
        frame(l + 24, t + 98, 340, height);
        text(l + 40, t + 98 + MENU_TOP_PAD,
             screen == Screen::Place ? moduleName().c_str() : std::wstring(chosenObject().name.begin(),chosenObject().name.end()).c_str(), MENU_TEXT_RGB_CHOICE, 308);
        if (!details.empty())
            text(l + 40, t + 98 + MENU_TOP_PAD + MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP,
                 details.c_str(), MENU_TEXT_RGB_NORMAL, 308);
    }
    FrDrawEditorHints(screen == Screen::Objects ? 6 : modules ? 1 : painting ? (placingPickups ? (chosenObject().type == 30 || chosenObject().type == 50 ? 9 : objectVertical ? 8 : 7) : 2) : screen == Screen::Menu ? 0 :
                      screen == Screen::Save && editName ? 5 : screen == Screen::Adjust ? 4 : 3,
                      (modules || screen == Screen::Place) && fr_editor::selectedModuleVariants(group, module).size() > 1,
                      (modules || screen == Screen::Place) && fr_editor::moduleGroups[group].first != fr_editor::moduleGroups[group].alternate);
    fr::canvasState() = old;
    fr::canvasTransform() = transform;
}
void registerTrack(const std::filesystem::path& destination, bool temporary = false) {
    if (GameSettings.LevelNum >= MAX_LEVELS)
        throw std::runtime_error("Track list is full. Restart after removing an unused track.");
    auto& info = UserLevelInfo[GameSettings.LevelNum - LEVEL_NSHIPPED_LEVELS];
    info = {};
    const auto name = destination.filename().string();
    strcpy_s(info.szName, name.c_str());
    const auto directory = "D:\\" + destination.string();
    strcpy_s(info.szDir, directory.c_str());
    MultiByteToWideChar(CP_ACP, 0, draft.name.c_str(), -1, info.strName, MAX_LEVEL_NAME);
    info.TrackType = TRACK_TYPE_USER;
    info.LevelClass = RACE_CLASS_NONE;
    info.ObtainFlags = temporary ? 0 : LEVEL_SELECTABLE | LEVEL_AVAILABLE | LEVEL_MIRROR_AVAILABLE;
    std::ifstream pan(destination / (name + ".pan"), std::ios::binary);
    pan.seekg(8);
    float distance = 0;
    pan.read(reinterpret_cast<char*>(&distance), 4);
    info.Length = distance / 200.f;
    ++GameSettings.LevelNum;
    strcpy_s(RegistrySettings.LevelDir, info.szDir);
}
void saveDraft() {
    draft.name = nameBuffer.empty() ? draft.name : nameBuffer;
    fr_editor::save(draft, nextPath(draftsDirectory(), "track-", ".fvtrack"));
    scanDrafts();
    slot = int(drafts.size()) - 1;
    sound("constrct");
    notice = L"Track saved. Earlier versions are kept.";
}
void startExport(bool test = false) {
    if (GameSettings.LevelNum >= MAX_LEVELS)
        throw std::runtime_error("Track list is full.");
    testExport = test;
    exportedPath = test ? nextPath("cache/editor-test-drive", "fv-test-", "")
                        : nextPath("levels", "fv-edit-", "");
    const auto copy = draft;
    const auto destination = exportedPath;
    exportDone = false;
    exportStage = 0;
    enter(Screen::Export);
    exportJob = std::async(std::launch::async, [copy, destination] {
        fr_editor::publish(theme, copy, destination, "edit", [](int stage) { exportStage.store(stage); });
    });
}
void chooseGroup(int step) {
    carouselTarget += float(step);
    group = (group + 15 + step) % 15;
    module = fr_editor::moduleGroups[group].first;
}
void variant(int step) {
    const auto variants = fr_editor::selectedModuleVariants(group, module);
    if (variants.size() <= 1) return;
    const int index = int(std::find(variants.begin(), variants.end(), module) - variants.begin());
    module = variants[(std::clamp)(index + step, 0, int(variants.size()) - 1)];
    if (screen != Screen::Modules)
        g_SoundEngine.Play2DSound(gMenuInputSFXIndex[MENU_INPUT_UP], FALSE, NULL, 44100);
}
void undoEdit() {
    if (!undo.empty()) {
        draft = undo.back();
        undo.pop_back();
        refreshPreview();
        notice = L"Last edit undone.";
    }
}
BOOL input(FrMenuHeader*, DWORD key) {
    try {
        if (pending != screen)
            return TRUE;
        if (screen == Screen::Export) {
            if (exportDone && (key == MENU_INPUT_BACK || key == MENU_INPUT_SELECT))
                menu();
            return TRUE;
        }
        if (screen == Screen::Menu) {
            if (key == MENU_INPUT_BACK) {
                popupTarget = 0;
                pending = Screen::Place;
                sound("menuout");
            }
            if (key == MENU_INPUT_UP || key == MENU_INPUT_DOWN) {
                editor.CurrentItemIndex = (editor.CurrentItemIndex + (key == MENU_INPUT_DOWN ? 1 : 7)) % 8;
            }
            if (key == MENU_INPUT_X)
                undoEdit();
            if (key == MENU_INPUT_SELECT) {
                const Screen screens[] = {Screen::Modules, Screen::Objects, Screen::Adjust,
                                          Screen::Save,    Screen::New,     Screen::Load,
                                          Screen::Export,  Screen::Quit};
                pending = screens[editor.CurrentItemIndex];
                popupTarget = 0;
                sound("menuout");
            }
            return key == MENU_INPUT_UP || key == MENU_INPUT_DOWN || key == MENU_INPUT_BACK ||
                   key == MENU_INPUT_SELECT || key == MENU_INPUT_X;
        }
        if (key == MENU_INPUT_BACK) {
            if (screen == Screen::Objects && objectSearch) objectSearch = false;
            else menu();
            return TRUE;
        }
        if (screen == Screen::Objects) {
            if (key == MENU_INPUT_X) {
                objectSearch = !objectSearch;
                g_SoundEngine.Play2DSound(gMenuInputSFXIndex[MENU_INPUT_UP], FALSE, NULL, 44100);
                return FALSE;
            }
            if (objectSearch && key == MENU_INPUT_SELECT) { objectSearch=false; return TRUE; }
            if (key == MENU_INPUT_LEFT || key == MENU_INPUT_RIGHT) {
                if (objectGroups[objectGroup].size() <= 1) return FALSE;
                objectStep(key == MENU_INPUT_RIGHT ? 1 : -1);
            } else if (key == MENU_INPUT_UP || key == MENU_INPUT_DOWN) {
                const int previous = objectGroup;
                objectCategory(key == MENU_INPUT_DOWN ? 1 : -1);
                if (previous == objectGroup) return FALSE;
            }
            else if (key == MENU_INPUT_SELECT && !objectGroups[objectGroup].empty()) {
                objectX=cursorX*1000.f; objectZ=cursorZ*1000.f;
                pending = Screen::Pickups; sound("menuout");
            }
            else return FALSE;
            return TRUE;
        }
        if (screen == Screen::Modules) {
            if (key == MENU_INPUT_LEFT || key == MENU_INPUT_RIGHT)
                chooseGroup(key == MENU_INPUT_RIGHT ? 1 : -1);
            if (key == MENU_INPUT_UP || key == MENU_INPUT_DOWN) {
                if (fr_editor::selectedModuleVariants(group, module).size() <= 1)
                    return FALSE;
                variant(key == MENU_INPUT_UP ? 1 : -1);
            }
            if (key == MENU_INPUT_X) {
                // Keyboard X calls directly; suppress the controller's generic confirm sound.
                changeStyle();
                return FALSE;
            }
            if (key == MENU_INPUT_SELECT) {
                pending = Screen::Place;
                sound("menuout");
                notice = L"Module selected. Tab opens the menu; Z/C change variants.";
            }
            return TRUE;
        }
        if (painting) {
            int dx = 0, dz = 0;
            if (key == MENU_INPUT_LEFT)
                dx = -1;
            if (key == MENU_INPUT_RIGHT)
                dx = 1;
            if (key == MENU_INPUT_UP)
                dz = 1;
            if (key == MENU_INPUT_DOWN)
                dz = -1;
            const int quarter = (int(std::floor(targetYaw / 1.5707963f + .5f)) % 4 + 4) % 4;
            const auto moved = fr_editor::transform({float(dx), 0, float(dz)}, (4 - quarter) % 4);
            if (placingPickups) {
                objectX = std::clamp(objectX + moved.x*125.f, 0.f, (draft.width-1)*1000.f);
                objectZ = std::clamp(objectZ + moved.z*125.f, 0.f, (draft.height-1)*1000.f);
                cursorX = int(std::lround(objectX/1000)); cursorZ = int(std::lround(objectZ/1000));
            } else {
                cursorX = std::clamp(cursorX + int(moved.x), 0, draft.width - 1);
                cursorZ = std::clamp(cursorZ + int(moved.z), 0, draft.height - 1);
            }
            if (key == MENU_INPUT_X) {
                if (!placingPickups) direction = (direction + 1) % 4;
                else {
                    if (chosenObject().type == 30 || chosenObject().type == 50) return TRUE;
                    auto& angle = objectVertical ? objectPitch : objectYaw;
                    angle = (angle + 1) % 8;
                }
                sound("rotate");
            }
            if (key == MENU_INPUT_SELECT || key == MENU_INPUT_Y) {
                auto candidate = draft;
                if (placingPickups) {
                    auto atCursor = [](const auto& d) {
                        return (std::abs)(d.position.x - objectX) < 1 &&
                               (std::abs)(d.position.z - objectZ) < 1;
                    };
                    if (key == MENU_INPUT_Y)
                        candidate.decorations.erase(std::remove_if(candidate.decorations.begin(), candidate.decorations.end(), atCursor), candidate.decorations.end());
                    candidate.pickups.erase(std::remove_if(candidate.pickups.begin(), candidate.pickups.end(), [](auto p) {
                        return (std::abs)(p.x-objectX)<1 && (std::abs)(p.z-objectZ)<1;
                    }),candidate.pickups.end());
                    if (key == MENU_INPUT_SELECT) {
                        auto d = objectPlacement();
                        candidate.decorations.erase(std::remove_if(candidate.decorations.begin(),candidate.decorations.end(),[&](const auto& old) {
                            return atCursor(old) && old.position.y == d.position.y && old.model == d.model && old.type == d.type && old.flags == d.flags;
                        }),candidate.decorations.end());
                        candidate.decorations.push_back(d);
                        fr_editor::validateDecorations(candidate);
                    }
                } else if (key == MENU_INPUT_Y)
                    fr_editor::erase(candidate, theme, cursorX, cursorZ);
                else
                    fr_editor::place(candidate, theme, {module, direction, elevation}, cursorX, cursorZ);
                remember();
                draft = std::move(candidate);
                refreshPreview();
                notice = key == MENU_INPUT_Y ? L"Item deleted."
                         : placingPickups    ? L"Pickup placed."
                                             : L"Module placed.";
                sound(key == MENU_INPUT_Y ? "delete" : "placemod");
            }
            return TRUE;
        }
        if (screen == Screen::Adjust && panelRow < 4 && key == MENU_INPUT_SELECT) {
            ++panelRow;
            g_SoundEngine.Play2DSound(gMenuInputSFXIndex[MENU_INPUT_DOWN], FALSE, NULL, 44100);
            return FALSE; // Navigation sound already played; suppress generic confirmation.
        }
        int rows = screen == Screen::Adjust                                                    ? 5
                   : screen == Screen::Save || screen == Screen::New || screen == Screen::Quit ? 3
                   : screen == Screen::Load ? (std::max)(1, int(drafts.size()))
                                            : 2;
        if (key == MENU_INPUT_UP || key == MENU_INPUT_DOWN) {
            panelRow = (panelRow + rows + (key == MENU_INPUT_DOWN ? 1 : -1)) % rows;
            editName = screen == Screen::Save && panelRow == 0;
        }
        if (screen == Screen::Adjust && (key == MENU_INPUT_LEFT || key == MENU_INPUT_RIGHT)) {
            if (panelRow == 4) return FALSE;
            int step = key == MENU_INPUT_RIGHT ? 1 : -1;
            auto candidate = draft;
            if (panelRow == 0)
                fr_editor::resize(candidate, theme, draft.width + step, draft.height);
            if (panelRow == 1)
                fr_editor::resize(candidate, theme, draft.width, draft.height + step);
            if (panelRow == 2)
                fr_editor::shift(candidate, theme, step, 0);
            if (panelRow == 3)
                fr_editor::shift(candidate, theme, 0, step);
            if (panelRow < 4) {
                remember();
                draft = std::move(candidate);
                cursorX = (std::min)(cursorX, draft.width - 1);
                cursorZ = (std::min)(cursorZ, draft.height - 1);
                refreshPreview();
            }
        }
        if (key == MENU_INPUT_SELECT) {
            if (screen == Screen::Save) {
                if (panelRow == 0) {
                    panelRow = 1;
                    editName = false;
                } else if (panelRow == 1) {
                    saveDraft();
                    menu();
                } else
                    menu();
            } else if (screen == Screen::Load && !drafts.empty()) {
                slot = panelRow;
                loadRequested = true;
                enter(Screen::Confirm);
            } else if (screen == Screen::New) {
                if (panelRow == 2)
                    menu();
                else {
                    newChoice = panelRow;
                    loadRequested = false;
                    enter(Screen::Confirm);
                }
            } else if (screen == Screen::Confirm) {
                if (panelRow == 1) {
                    auto candidate = loadRequested    ? fr_editor::load(theme, drafts.at(slot))
                                     : newChoice == 1 ? fr_editor::starter(theme)
                                                      : fr_editor::Track{};
                    remember();
                    draft = std::move(candidate);
                    refreshPreview();
                    cursorX = (std::min)(cursorX, draft.width - 1);
                    cursorZ = (std::min)(cursorZ, draft.height - 1);
                }
                menu();
            } else if (screen == Screen::Quit) {
                if (panelRow == 0)
                    menu();
                else {
                    if (panelRow == 1) {
                        nameBuffer = draft.name;
                        saveDraft();
                    }
                    sound("menuout");
                    transition = -1;
                }
            } else if (screen == Screen::Adjust && panelRow == 4)
                menu();
        }
    } catch (const std::exception& e) {
        status(e.what());
        if (screen != Screen::Adjust) sound("warning");
    }
    return TRUE;
}
} // namespace
long FrTrackEditorVisible() {
    return active && g_pMenuHeader && g_pMenuHeader->activeMenu == &editor;
}
long FrTrackEditorActive() {
    return active;
}
int FrTrackEditorTransition() {
    return transition;
}
void FrOpenTrackEditor(FrMenuHeader* h) {
    editorHeader = h;
    transition = 1;
}
void FrFinishTrackEditorTransition() {
    auto* h = editorHeader;
    const int requested = transition;
    transition = 0;
    if (requested < 0) {
        active = false;
        painting = false;
        h->ClearMenuHeader();
        FrReleaseTrackEditorResources();
        return;
    }
    try {
        if (!loaded) {
            theme = fr_editor::loadTheme("edit/trackunit.rtu");
            if (!draftInitialized) {
                draft = fr_editor::starter(theme);
                draftInitialized = true;
            }
            if (catalogue.empty()) {
                catalogue = fr_editor::decorationCatalogue(".");
                objectQuery.clear(); objectGroup=0; filterObjects();
            }
            refreshPreview();
            for (int i = 0; i < 8; ++i) {
                char path[80];
                snprintf(path, sizeof(path), "edit/tpage_%02d.bmp", i + 1);
                textures[i] = FrLoadBitmapTexture(path, nullptr, false);
            }
            loaded = true;
        }
        editor = {(intptr_t)L"Track editor", MENU_NOBOX | MENU_CUSTOM_DRAW, create, input, draw, 500, 48};
        painting = false;
        active = true;
        enter(Screen::Menu);
        popup = 0;
        popupTarget = 1;
        nameBuffer = draft.name;
        gTitleScreenVars.bAllowDemoToRun = FALSE;
        h->SetNextMenu(&editor);
        sound("menuin");
    } catch (const std::exception& e) {
        static wchar_t error[256];
        swprintf(error, L"%.240S", e.what());
        g_ShowSimpleMessage.Begin(L"Track editor", error, nullptr, TEXT_TABLE(TEXT_BUTTON_B_BACK));
    }
}

void FrReleaseTrackEditorResources() {
    if (g_DesktopAudio)
        for (const auto& entry : editorSounds) g_DesktopAudio->unloadCustomEffect(entry.second);
    editorSounds.clear();
    preview.clear();
    theme = {};

    for (auto*& texture : textures) {
        if (texture) texture->Release();
        texture = nullptr;
    }
    textures.resize(8);
    decorationTextures.assign(8,{});
    objectMeshes.clear();
    loaded = false;
}
void FrDrawTrackEditorScene() {
    float dt = std::clamp(float(TimeStep), 0.f, .1f);
    uiTime += dt;
    carouselPosition += (carouselTarget - carouselPosition) * fr_editor::cameraBlend(dt);
    panelTime += dt;
    if (screen == Screen::Modules || screen == Screen::Objects || screen == Screen::Adjust)
        moduleSlide = std::clamp(moduleSlide + (pending == screen ? 1.f : -1.f) * dt / .4f, 0.f, 1.f);
    const bool overview = screen == Screen::Adjust && pending == screen;
    adjustView = std::clamp(adjustView + (overview ? 1.f : -1.f) * dt / .8f, 0.f, 1.f);
    popup = popupTarget > popup ? (std::min)(popupTarget, popup + dt * 2)
                                : (std::max)(popupTarget, popup - dt * 2);
    // Sample held controls once per frame: movement never depends on key repeat.
    if (FrTrackEditorCameraActive() && SDL_GetKeyboardFocus()) {
        const auto* keys = SDL_GetKeyboardState(nullptr);
        const bool shortcuts = (SDL_GetModState() & (SDL_KMOD_CTRL | SDL_KMOD_ALT)) == 0;
        if (shortcuts) {
            const float speed = (SDL_GetModState() & SDL_KMOD_SHIFT) ? 2.5f : 1.f;
            const float dx = float(keys[SDL_SCANCODE_D]) - float(keys[SDL_SCANCODE_A]);
            const float dz = float(keys[SDL_SCANCODE_W]) - float(keys[SDL_SCANCODE_S]);
            const float step =
                targetDistance * .65f * dt * speed / (std::max)(1.f, std::sqrt(dx * dx + dz * dz));
            panX += (dx * cosf(cameraYaw) + dz * sinf(cameraYaw)) * step;
            panZ += (-dx * sinf(cameraYaw) + dz * cosf(cameraYaw)) * step;
            targetYaw += (float(keys[SDL_SCANCODE_E]) - float(keys[SDL_SCANCODE_Q])) * dt * 1.6f;
            targetPitch = std::clamp(
                targetPitch + (float(keys[SDL_SCANCODE_R]) - float(keys[SDL_SCANCODE_F])) * dt, .2f, 1.5f);
            const float zoom = float(keys[SDL_SCANCODE_MINUS] || keys[SDL_SCANCODE_KP_MINUS]) -
                               float(keys[SDL_SCANCODE_EQUALS] || keys[SDL_SCANCODE_KP_PLUS]);
            targetDistance = std::clamp(targetDistance * std::exp(zoom * dt * 1.5f), 2500.f, 64000.f);
        }
    }
    const float follow = fr_editor::cameraBlend(dt);
    cameraYaw += (targetYaw - cameraYaw) * follow;
    cameraPitch += (targetPitch - cameraPitch) * follow;
    cameraDistance += (targetDistance - cameraDistance) * follow;
    cameraX += ((placingPickups ? objectX : cursorX * 1000.f) + panX - cameraX) * follow;
    cameraZ += ((placingPickups ? objectZ : cursorZ * 1000.f) + panZ - cameraZ) * follow;
    if (popup == 0 && pending != screen && ((screen != Screen::Modules && screen != Screen::Objects && screen != Screen::Adjust) || moduleSlide == 0) &&
        (screen != Screen::Adjust || adjustView == 0)) {
        auto next = pending;
        enter(next);
        if (next == Screen::Menu) {
            popupTarget = 1;
            sound("menuin");
        }
        nameBuffer = draft.name;
        if (next == Screen::Save)
            editName = true;
        if (next == Screen::Load) {
            scanDrafts();
            panelRow = slot;
        }
        if (next == Screen::Export) {
            try {
                startExport();
            } catch (const std::exception& e) {
                status(e.what());
                menu();
            }
        }
    }
    if (screen == Screen::Export && !exportDone && exportJob.valid() &&
        exportJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        try {
            exportJob.get();
            if (testExport) {
                savedGameSettings = GameSettings;
                savedTitleSettings = gTitleScreenVars;
                savedLevelDirectory = RegistrySettings.LevelDir;
            }
            registerTrack(exportedPath, testExport);
            if (testExport) {
                testTrackPath = exportedPath;
                testDriving = true;
                active = false;
                GameSettings.GameType = GAMETYPE_TESTDRIVE;
                gTitleScreenVars.iLevelNum = GameSettings.LevelNum - 1;
                gTitleScreenVars.mirror = gTitleScreenVars.reverse = FALSE;
                g_bTitleScreenRunGame = TRUE;
                editorHeader->ClearMenuHeader();
                g_pActiveStateEngine = nullptr;
                printf("Track editor: test drive started\n");
            }
            exportDone = true;
            notice = L"Exported! Available in Single Race and Time Trial.";
            sound("exptcomp");
        } catch (const std::exception& e) {
            status(e.what());
            sound("warning");
            menu();
        }
    }
    const float savedCameraX = cameraX, savedCameraZ = cameraZ, savedCameraYaw = cameraYaw,
                savedCameraPitch = cameraPitch, savedCameraDistance = cameraDistance,
                savedProjectionX = projectionX, savedProjectionY = projectionY, savedFocal = projectionFocal;
    if (adjustView > 0) {
        // Keep the editing camera untouched, blending only the rendered view so
        // leaving Settings returns to the same position, zoom and orientation.
        const float blend = adjustView * adjustView * (3.f - 2.f * adjustView);
        const float fitWidth = (rightEdge() - leftEdge()) * .85f;
        const float fitHeight = (bottomEdge() - topEdge()) * .75f;
        const float distance = (std::max)(draft.width * 1000.f * projectionFocal / fitWidth,
                                          draft.height * 1000.f * projectionFocal / fitHeight);
        cameraX += ((draft.width - 1) * 500.f - cameraX) * blend;
        cameraZ += ((draft.height - 1) * 500.f - cameraZ) * blend;
        cameraYaw += std::remainder(-cameraYaw, 6.2831853f) * blend;
        cameraPitch += (1.5707963f - cameraPitch) * blend;
        cameraDistance += (distance - cameraDistance) * blend;
        projectionX += ((leftEdge() + rightEdge()) * .5f - projectionX) * blend;
        projectionY += ((topEdge() + bottomEdge()) * .5f - projectionY) * blend;
    }
    const auto transform = fr::canvasTransform();
    fr::canvasTransform().forceAspect = true;
    const auto old = fr::canvasState();
    fr::canvasState() = {};
    fr::canvasState().alphaTest = false;
    quad(leftEdge(), topEdge(), rightEdge() - leftEdge(), bottomEdge() - topEdge(),
         0xff000000 | theme.fogColor);
    fr::canvasState().depthTest = true;
    fr::canvasState().depthWrite = true;
    drawFaces(preview, false, true);
    fr::canvasState().fog = false;
    fr::canvasState().texture = nullptr;
    fr::canvasState().depthWrite = false;
    if (showGrid) {
        const float y = -elevation * 125.f - 2.f;
        for (int i = 0; i <= draft.width; ++i) {
            float p = i * 1000.f - 500;
            line3d({p, y, -500}, {p, y, draft.height * 1000.f - 500}, 0xffc2cbdc);
        }
        for (int i = 0; i <= draft.height; ++i) {
            float p = i * 1000.f - 500;
            line3d({-500, y, p}, {draft.width * 1000.f - 500, y, p}, 0xffc2cbdc);
        }
    }
    if (painting && !placingPickups && int(uiTime * 2) % 2 == 0)
        drawFaces(fr_editor::geometry(theme, {module, direction, elevation}, cursorX, cursorZ), true);
    if (painting && placingPickups) {
        drawFaces(objectFaces(objectPlacement()),true);
    }
    fr::canvasState().texture = nullptr;
    fr::canvasState().blend = false;
    fr::canvasState().depthWrite = false;
    fr::canvasState().depthTest = false;
    for (auto p : draft.pickups) {
        for (int side = 0; side < 4; ++side) {
            const float a = side * 1.5707963f, b = (side + 1) * 1.5707963f;
            fr_editor::Vec edge{p.x + 100 * cosf(a), p.y, p.z + 100 * sinf(a)};
            line3d({p.x, p.y - 180, p.z}, edge, 0xffffff30);
            line3d({p.x, p.y + 60, p.z}, edge, 0xffffff30);
            line3d(edge, {p.x + 100 * cosf(b), p.y, p.z + 100 * sinf(b)}, 0xffffff30);
        }
    }
    if (painting || screen == Screen::Menu) {
        float x0 = cursorX * 1000.f - 500, x1 = x0 + 1000, z0 = cursorZ * 1000.f - 500, z1 = z0 + 1000,
              y = -elevation * 125.f;
        if (!placingPickups)
            for (auto u : theme.modules[module].units) {
                auto p = fr_editor::transform({float(u.x), 0, float(u.z)}, direction);
                x0 = (std::min)(x0, (cursorX + p.x) * 1000 - 500);
                x1 = (std::max)(x1, (cursorX + p.x) * 1000 + 500);
                z0 = (std::min)(z0, (cursorZ + p.z) * 1000 - 500);
                z1 = (std::max)(z1, (cursorZ + p.z) * 1000 + 500);
            }
        for (int layer = 0; layer < 2; ++layer) {
            float h = y - layer * 1000;
            line3d({x0, h, z0}, {x1, h, z0}, 0xffff9b38);
            line3d({x1, h, z0}, {x1, h, z1}, 0xffff9b38);
            line3d({x1, h, z1}, {x0, h, z1}, 0xffff9b38);
            line3d({x0, h, z1}, {x0, h, z0}, 0xffff9b38);
        }
        for (float x : {x0, x1})
            for (float z : {z0, z1})
                line3d({x, y, z}, {x, y - 1000, z}, 0xffff9b38);
    }
    fr::canvasState() = old;
    cameraX = savedCameraX;
    cameraZ = savedCameraZ;
    cameraYaw = savedCameraYaw;
    cameraPitch = savedCameraPitch;
    cameraDistance = savedCameraDistance;
    projectionX = savedProjectionX;
    projectionY = savedProjectionY;
    projectionFocal = savedFocal;
    fr::canvasTransform() = transform;
}

long FrTrackEditorTextActive() {
    return active && ((screen == Screen::Save && editName) || (screen == Screen::Objects && objectSearch));
}
long FrTrackEditorAdjusting() {
    return active && screen == Screen::Adjust;
}
void FrTrackEditorChar(unsigned c) {
    if (!FrTrackEditorTextActive())
        return;
    if (screen == Screen::Objects) {
        if (c == 8 && !objectQuery.empty()) objectQuery.pop_back();
        else if (c == 1) objectQuery.clear();
        else if (c >= 32 && c < 127 && objectQuery.size() < 48) objectQuery += char(c);
        filterObjects();
        return;
    }
    if (c == 8) {
        if (!nameBuffer.empty())
            nameBuffer.pop_back();
    } else if (c == 1)
        nameBuffer.clear();
    else if (c >= 32 && c < 127 && c != 34 && c != 39 && nameBuffer.size() < 24)
        nameBuffer += char(c);
}
void FrTrackEditorKey(int key, int modifiers) {
    if (!active || transition || FrTrackEditorTextActive() || screen == Screen::Export || pending != screen)
        return;
    try {
        if (key == SDL_SCANCODE_G) {
            showGrid = !showGrid;
            return;
        }
        if (key == SDL_SCANCODE_F5) {
            startExport(true);
            popupTarget = 0;
            return;
        }
        if (key == SDL_SCANCODE_TAB) {
            if (screen == Screen::Menu)
                input(editorHeader, MENU_INPUT_BACK);
            else
                menu();
            return;
        }
        if ((modifiers & SDL_KMOD_CTRL) && key == SDL_SCANCODE_Z) {
            undoEdit();
            return;
        }
        if (screen == Screen::Adjust && (modifiers & SDL_KMOD_SHIFT)) {
            int dx = key == SDL_SCANCODE_RIGHT ? 1 : key == SDL_SCANCODE_LEFT ? -1 : 0;
            int dz = key == SDL_SCANCODE_UP ? 1 : key == SDL_SCANCODE_DOWN ? -1 : 0;
            if (dx || dz) {
                auto candidate = draft;
                fr_editor::shift(candidate, theme, dx, dz);
                remember();
                draft = std::move(candidate);
                refreshPreview();
                return;
            }
        }
        if (key == SDL_SCANCODE_X && screen == Screen::Menu) {
            undoEdit();
            return;
        }
        if (key == SDL_SCANCODE_X && (screen == Screen::Modules || screen == Screen::Objects)) {
            input(editorHeader, MENU_INPUT_X);
            return;
        }
        if (key == SDL_SCANCODE_HOME && FrTrackEditorCameraActive()) {
            panX = panZ = 0;
            targetYaw = cameraYaw + std::remainder(.15f - cameraYaw, 6.2831853f);
            targetPitch = .85f;
            targetDistance = 8500.f;
        }
        if (!painting)
            return;
        if (key == SDL_SCANCODE_R && placingPickups && chosenObject().type != 30 && chosenObject().type != 50) {
            objectVertical = !objectVertical;
        }
        if (key == SDL_SCANCODE_SPACE)
            input(editorHeader, MENU_INPUT_X);
        if (key == SDL_SCANCODE_DELETE)
            input(editorHeader, MENU_INPUT_Y);
        if (key == SDL_SCANCODE_PAGEUP)
            elevation = (std::min)(16, elevation + 1);
        if (key == SDL_SCANCODE_PAGEDOWN)
            elevation = (std::max)(0, elevation - 1);
        if (screen == Screen::Place) {
            if (key == SDL_SCANCODE_Z) variant(-1);
            if (key == SDL_SCANCODE_C) variant(1);
            if (key == SDL_SCANCODE_X) changeStyle();
        }
        if (key == SDL_SCANCODE_P) {
            auto t = fr_editor::moduleAt(draft, theme, cursorX, cursorZ);
            if (t.module) {
                module = t.module;
                for (int category = 0; category < 15; ++category) {
                    const auto choices = fr_editor::selectedModuleVariants(category, module);
                    if (std::find(choices.begin(), choices.end(), module) != choices.end()) {
                        group = category;
                        break;
                    }
                }
                direction = t.direction;
                elevation = t.elevation;
            }
        }
    } catch (const std::exception& e) {
        status(e.what());
    }
}

long FrTrackEditorCameraActive() {
    return active && !transition && pending == screen &&
           (screen == Screen::Menu || screen == Screen::Place || screen == Screen::Pickups);
}
void FrTrackEditorMouse(float dx, float dy, float wheel, unsigned buttonsHeld) {
    if (!FrTrackEditorCameraActive())
        return;
    int windowHeight = 720;
    if (auto* window = SDL_GetKeyboardFocus())
        SDL_GetWindowSize(window, nullptr, &windowHeight);
    const float pixelScale = 480.f / (std::max)(1, windowHeight);
    if (buttonsHeld & SDL_BUTTON_RMASK) {
        targetYaw -= dx * pixelScale * .009f;
        targetPitch = std::clamp(targetPitch + dy * pixelScale * .009f, .2f, 1.5f);
    }
    if (buttonsHeld & SDL_BUTTON_MMASK) {
        // Drag the ground under the pointer, scaled by zoom and viewport size.
        const float units =
            cameraDistance * pixelScale / (projectionFocal * (std::min)(1.f, 1.f / FrHorizontalScale()));
        const float right = -dx * units;
        const float forward = dy * units / sinf(cameraPitch);
        panX += right * cosf(cameraYaw) + forward * sinf(cameraYaw);
        panZ += -right * sinf(cameraYaw) + forward * cosf(cameraYaw);
    }
    targetDistance = std::clamp(targetDistance * std::exp(-wheel * .14f), 2500.f, 64000.f);
}

void FrTrackEditorTestAction(const char* action) {
    const std::string command(action);
    if (command == "EDITOR_PREVIEW_TRAIN" || command == "EDITOR_PREVIEW_COPTER" || command == "EDITOR_PREVIEW_DRAGON") {
        const int type=command=="EDITOR_PREVIEW_TRAIN" ? 13 : command=="EDITOR_PREVIEW_COPTER" ? 4 : 5;
        for(int g=0;g<4;++g) for(int i=0;i<int(objectGroups[g].size());++i)
            if(catalogue[objectGroups[g][i]].type==type) {
                objectGroup=g; objectChoice=i; enter(Screen::Objects); return;
            }
        throw std::runtime_error("Missing multipart preview fixture");
    }
    if (command == "EDITOR_ROTATION_CHECK") {
        const auto oldScreen=screen; const int oldGroup=objectGroup, oldChoice=objectChoice;
        const int oldYaw=objectYaw, oldPitch=objectPitch; const bool oldVertical=objectVertical;
        auto choose=[&](int type) {
            for(int g=0;g<4;++g) for(int i=0;i<int(objectGroups[g].size());++i)
                if(catalogue[objectGroups[g][i]].type==type) { objectGroup=g; objectChoice=i; return; }
            throw std::runtime_error("Missing rotation test object");
        };
        enter(Screen::Pickups);
        choose(5); objectYaw=objectPitch=0; objectVertical=false;
        for(int i=1;i<=8;++i) {
            input(editorHeader,MENU_INPUT_X);
            if(objectPlacement().direction!=(i%8) || objectPlacement().pitch!=0)
                throw std::runtime_error("Horizontal object rotation failed");
        }
        FrTrackEditorKey(SDL_SCANCODE_R,0);
        for(int i=1;i<=8;++i) {
            input(editorHeader,MENU_INPUT_X);
            if(objectPlacement().pitch!=(i%8) || objectPlacement().direction!=0)
                throw std::runtime_error("Vertical object rotation failed");
        }
        for(int type:{30,50}) {
            choose(type); objectYaw=3; objectPitch=5;
            input(editorHeader,MENU_INPUT_X);
            FrTrackEditorKey(SDL_SCANCODE_R,0);
            const auto item=objectPlacement();
            if(item.direction || item.pitch || objectYaw!=3 || objectPitch!=5 || !objectVertical)
                throw std::runtime_error("Pickup rotation must be disabled");
        }
        objectGroup=oldGroup; objectChoice=oldChoice; objectYaw=oldYaw; objectPitch=oldPitch;
        objectVertical=oldVertical; enter(oldScreen);
        puts("PASS eight-way horizontal/vertical object controls and fixed pickups");
        return;
    }
    if (command == "EDITOR_ALL_NATIVE") {
        draft=fr_editor::starter(theme);
        int i=0;
        for(const auto& item:catalogue) if(item.type>=0 && item.category!=0) {
            auto d=item; d.position={1000.f+(i%12)*1000.f,-250.f,1000.f+(i/12)*1000.f};
              if(d.type==13) d.direction=1;
            draft.decorations.push_back(d); ++i;
        }
        refreshPreview(); return;
    }
    if (command == "EDITOR_OBJECT_FIXTURE") {
        // Exercise real placed models and a live emitter through save/export/race loading.
        for (int category : {1,2,3}) {
            auto found = std::find_if(catalogue.begin(),catalogue.end(),[&](const auto& d) {
                if (d.category != category) return false;
                if (category == 1) return d.type == 40;
                if (category == 2) return d.model == "models/trafficcone.m";
                return d.type == 16 && d.flags[0] >= 0 && d.flags[0] < 10 && d.flags[3] > 0 && d.flags[3] <= 10;
            });
            if (found == catalogue.end()) throw std::runtime_error("Object test asset missing");
            auto d = *found; d.position={1000.f*category,0,1000};
            draft.decorations.push_back(d);
        }
        auto dragon=std::find_if(catalogue.begin(),catalogue.end(),[](const auto& d) { return d.type==5; });
        if(dragon==catalogue.end()) throw std::runtime_error("Missing dragon");
        auto d=*dragon; d.position={5000,0,1000}; draft.decorations.push_back(d);
        fr_editor::validateDecorations(draft);
        refreshPreview();
        return;
    }
    if(command=="EDITOR_TRAIN_CHECK") {
        bool found=false;
        for(auto* obj=OBJ_ObjectHead;obj;obj=obj->next) if(obj->Type==OBJECT_TYPE_TRAIN) {
            auto* train=static_cast<TRAIN_OBJ*>(obj->Data);
            if(train->RouteLength<=0) throw std::runtime_error("Editor train lacks a reset route");
            const auto previous=TimeStep;
            train->RouteProgress=0;
            TimeStep=(fr_train::cycleLength(train->RouteLength)*2+17)/200;
            MOV_MoveTrain(obj);
            TimeStep=previous;
            if((std::abs)(train->RouteProgress-17)>.1f)
                throw std::runtime_error("Editor train failed to loop twice");
            for(int axis=0;axis<3;++axis) {
                const float expected=train->RouteStart.v[axis]-17*obj->body.Centre.WMatrix.mv[L].v[axis];
                if((std::abs)(obj->body.Centre.Pos.v[axis]-expected)>.1f)
                    throw std::runtime_error("Train loop ignored placement orientation");
            }
            found=true;
        }
        if(!found) throw std::runtime_error("Missing train test fixture");
        puts("PASS editor train repeated reset and rotated route");
        return;
    }
    if (command == "EDITOR_DRIVE_CHECK") {
        if (!testDriving || GameSettings.GameType != GAMETYPE_TESTDRIVE ||
            editorHeader->menuItemCount != 3)
            throw std::runtime_error("Test drive mode/pause menu mismatch");
        if (testTrackPath.parent_path() != std::filesystem::path("cache/editor-test-drive") ||
            !std::filesystem::exists(testTrackPath) ||
            (GetLevelInfo(gTitleScreenVars.iLevelNum)->ObtainFlags & LEVEL_SELECTABLE))
            throw std::runtime_error("Test drive must use a private, unselectable temporary track");
        bool sprinkler=false, dragon=false;
        for(auto* obj=OBJ_ObjectHead;obj;obj=obj->next) {
            if(obj->Type==OBJECT_TYPE_SPRINKLER) {
                auto* data=static_cast<SPRINKLER_OBJ*>(obj->Data);
                if(!obj->movementHandler || !obj->renderhandler || data->BaseModel<0 || data->HeadModel<0)
                    throw std::runtime_error("Sprinkler lost its native handlers or model parts");
                sprinkler=true;
            }
            if(obj->Type==OBJECT_TYPE_DRAGON) {
                auto* data=static_cast<DRAGON_OBJ*>(obj->Data);
                if(!obj->aihandler || !obj->renderhandler || data->BodyModel<0 || data->HeadModel<0 || data->Count<=0)
                    throw std::runtime_error("Dragon animation did not run in test drive");
                if(obj->body.Centre.WMatrix.m[UY] < .99f)
                    throw std::runtime_error("Editor dragon is upside down in test drive");
                dragon=true;
            }
        }
        if(!sprinkler || !dragon) throw std::runtime_error("Native editor objects missing in test drive");
        puts("PASS native editor sprinkler and animated dragon");
        return;
    }
    if (command == "EDITOR_ENVIRONMENT") {
        panX = -6500; panZ = -3000; targetDistance = 4500; targetPitch = .35f; targetYaw = -1.2f;
        return;
    }
    if (command == "EDITOR_GRID") {
        const bool previous = showGrid;
        FrTrackEditorKey(SDL_SCANCODE_G, 0);
        if (showGrid == previous)
            throw std::runtime_error("Grid toggle failed");
        return;
    }
    if (command == "EDITOR_TEST_DRIVE") {
        FrTrackEditorKey(SDL_SCANCODE_F5, 0);
        return;
    }
    if (command == "EDITOR_RETURN_CHECK") {
        if (!active || testDriving || GameSettings.LevelNum != savedGameSettings.LevelNum)
            throw std::runtime_error("Test drive did not restore editor/catalogue");
        if (std::filesystem::exists(exportedPath))
            throw std::runtime_error("Test drive left its temporary directory behind");
        return;
    }
    if (command.rfind("EDITOR_CAMERA_", 0) != 0)
        return;
    if (!FrTrackEditorCameraActive())
        throw std::runtime_error("Camera controls unavailable in scene");
    const float oldYaw = targetYaw, oldPitch = targetPitch, oldPanX = panX, oldPanZ = panZ,
                oldDistance = targetDistance;
    if (command == "EDITOR_CAMERA_ORBIT") {
        FrTrackEditorMouse(80, 25, 0, SDL_BUTTON_RMASK);
        if (oldYaw == targetYaw || oldPitch == targetPitch)
            throw std::runtime_error("Mouse orbit failed");
    } else if (command == "EDITOR_CAMERA_PAN") {
        FrTrackEditorMouse(65, -30, 0, SDL_BUTTON_MMASK);
        if (oldPanX == panX || oldPanZ == panZ)
            throw std::runtime_error("Mouse pan failed");
    } else if (command == "EDITOR_CAMERA_ZOOM") {
        FrTrackEditorMouse(0, 0, 2, 0);
        if (targetDistance >= oldDistance)
            throw std::runtime_error("Mouse zoom failed");
    } else if (command == "EDITOR_CAMERA_FOCUS") {
        FrTrackEditorKey(SDL_SCANCODE_HOME, 0);
        if (panX != 0 || panZ != 0 || targetDistance != 8500.f)
            throw std::runtime_error("Camera focus failed");
    } else
        throw std::runtime_error("Unknown editor camera test");
}

long FrTrackEditorTestDriving() {
    return testDriving;
}
void FrTrackEditorCleanupDrive() {
    if (!testDriving)
        return;
    // Only delete the session-owned child of the dedicated temporary directory.
    const auto temporaryRoot = std::filesystem::absolute("cache/editor-test-drive").lexically_normal();
    const auto temporaryTrack = std::filesystem::absolute(testTrackPath).lexically_normal();
    if (temporaryTrack.parent_path() != temporaryRoot)
        throw std::runtime_error("Invalid temporary test drive directory");
    std::filesystem::remove_all(temporaryTrack);
    testDriving = false;
    UserLevelInfo[savedGameSettings.LevelNum - LEVEL_NSHIPPED_LEVELS] = {};
    GameSettings = savedGameSettings;
    gTitleScreenVars = savedTitleSettings;
    strcpy_s(RegistrySettings.LevelDir, savedLevelDirectory.c_str());
    testTrackPath.clear();
}
void FrTrackEditorReturnFromDrive() {
    if (!testDriving)
        return;
    FrTrackEditorCleanupDrive();
    g_pActiveStateEngine = nullptr;
    FrOpenTrackEditor(g_pMenuHeader);
    printf("Track editor: test drive returned\n");
}
