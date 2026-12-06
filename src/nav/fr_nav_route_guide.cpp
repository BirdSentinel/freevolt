#include <algorithm>
#include <cmath>
#include <vector>
#include <array>
#include <stdexcept>
#include <cstring>
#include "render/fr_render_frame.h"
#include "system/fr_system_engine_headers.h"
#include "ui/fr_ui_menu.h"
#include "ui/fr_ui_menu_draw.h"
#include "ui/fr_ui_menu_text.h"
#include "ui/fr_ui_text.h"
#include "nav/fr_nav_route_guide.h"
#include "race/fr_race_split_screen.h"
#undef bool
#undef min
#undef max
#undef abs
long FrRouteGuideEnabled = 1;
long FrRouteGuideColor = 2; // Green; existing saved preferences still take precedence.
long FrHudColor = 0;
unsigned FrRouteGuideDrawnArrows = 0;
namespace {
constexpr unsigned colors[] = {0x408cff, 0x40ffff, 0x60ff70, 0xffa050, 0xf070ff, 0xffffff}; // RGB
const wchar_t* names[] = {L"Blue", L"Cyan", L"Green", L"Orange", L"Purple", L"White"};
long hudChoice() {
    const long choice = std::clamp(FrHudColor, 0L, FrHudColorCount - 1);
    // Keep saved color IDs stable; the former Cyan choice now means Default.
    return choice == 2 ? 0 : choice;
}
FrMenuItem *enabledItem = nullptr, *colorItem = nullptr;
void drawSplitLayout(FrMenuHeader* menu, MENU*, FrMenuItem* item, int index) {
    DrawMenuTextWithArrows(item == menu->highlightedMenuItem,
        menu->m_XPos + menu->m_ItemTextWidth + MENU_TEXT_GAP,
        menu->m_YPos + (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * index,
        MENU_TEXT_RGB_NORMAL, FrSplitVertical ? L"Vertical" : L"Horizontal", menu->m_ItemDataWidth);
}
void drawHudColor(FrMenuHeader* menu, MENU*, FrMenuItem* item, int index) {
    const long choice = hudChoice();
    DrawMenuTextWithArrows(item == menu->highlightedMenuItem,
        menu->m_XPos + menu->m_ItemTextWidth + MENU_TEXT_GAP,
        menu->m_YPos + (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * index,
        0xff000000 | FrHudRgb(), const_cast<wchar_t*>(choice ? names[choice - 1] : L"Default"),
        menu->m_ItemDataWidth);
}
void drawSplitHudLayout(FrMenuHeader* menu, MENU*, FrMenuItem* item, int index) {
    DrawMenuTextWithArrows(item == menu->highlightedMenuItem,
        menu->m_XPos + menu->m_ItemTextWidth + MENU_TEXT_GAP,
        menu->m_YPos + (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * index,
        MENU_TEXT_RGB_NORMAL, FrSplitHudLayout == 2 ? L"4:3" : FrSplitHudLayout == 1 ? L"16:9" : L"Full width", menu->m_ItemDataWidth);
}
void drawSetting(FrMenuHeader* menu, MENU*, FrMenuItem* item, int index) {
    const bool enabled = item == enabledItem;
    const unsigned rgb = colors[std::clamp(FrRouteGuideColor, 0L, FrRouteGuideColorCount - 1)];
    DrawMenuTextWithArrows(
        item == menu->highlightedMenuItem, menu->m_XPos + menu->m_ItemTextWidth + MENU_TEXT_GAP,
        menu->m_YPos + (MENU_TEXT_HEIGHT + MENU_TEXT_VSKIP) * index,
        enabled ? MENU_TEXT_RGB_NORMAL : (0xff000000 | rgb),
        const_cast<wchar_t*>(enabled ? (FrRouteGuideEnabled ? L"On" : L"Off")
                                     : names[std::clamp(FrRouteGuideColor, 0L, FrRouteGuideColorCount - 1)]),
        menu->m_ItemDataWidth);
}
float smooth(float t) {
    t = std::clamp(t, 0.f, 1.f);
    return t * t * (3 - 2 * t);
}
FrVector3 mix(const FrVector3& a, const FrVector3& b, float t) {
    FrVector3 p{};
    for (int k = 0; k < 3; ++k)
        p.v[k] = a.v[k] + (b.v[k] - a.v[k]) * t;
    return p;
}
FrVector3 linePoint(const AINODE* n) {
    return mix(n->Node[0].Pos, n->Node[1].Pos, std::clamp(n->RacingLine, .15f, .85f));
}
struct CurvePoint {
    FrVector3 pos;
    float distance;
};
struct Road {
    std::array<FrVector3, 4> control{};
    std::vector<CurvePoint> samples;
    int next = -1, previous = -1;
    float length = 0;
    bool selected = false;
};
struct Arrow {
    int road;
    float distance;
    FrVector3 center;
    std::array<FrVector3, 12> corners;
    float opacity = 0;
};
std::vector<Road> roads;
std::vector<Arrow> arrows;
bool built = false;
int trackedRoad = -1;
FrVector3 lastCarPosition{};
constexpr float guideReach = 6500.f, guideFade = 1500.f;
float minimumRenderedForward = 1e30f;
std::vector<Arrow> testSnapshot;
float length(const FrVector3& a, const FrVector3& b) {
    float sum = 0;
    for (int k = 0; k < 3; ++k) {
        float d = a.v[k] - b.v[k];
        sum += d * d;
    }
    return std::sqrt(sum);
}
FrVector3 difference(const FrVector3& a, const FrVector3& b) {
    FrVector3 v{};
    for (int k = 0; k < 3; ++k)
        v.v[k] = a.v[k] - b.v[k];
    return v;
}
FrVector3 unit(FrVector3 v) {
    float n = length(v, FrVector3{});
    if (n > .001f)
        for (float& x : v.v)
            x /= n;
    return v;
}
FrVector3 addScaled(FrVector3 p, const FrVector3& v, float scale) {
    for (int k = 0; k < 3; ++k)
        p.v[k] += v.v[k] * scale;
    return p;
}
int nodeIndex(const AINODE* n) {
    return n && n >= AiNode && n < AiNode + AiNodeNum ? int(n - AiNode) : -1;
}
int nextNode(int i) {
    return nodeIndex(AiNode[i].Next[0] ? AiNode[i].Next[0] : AiNode[i].Next[1]);
}
FrVector3 curve(const Road& r, float t) {
    FrVector3 a = mix(r.control[0], r.control[1], t), b = mix(r.control[1], r.control[2], t),
              c = mix(r.control[2], r.control[3], t);
    return mix(mix(a, b, t), mix(b, c, t), t);
}
FrVector3 tangent(const Road& r, float t) {
    FrVector3 a = difference(r.control[1], r.control[0]), b = difference(r.control[2], r.control[1]),
              c = difference(r.control[3], r.control[2]);
    return unit(mix(mix(a, b, t), mix(b, c, t), t));
}
bool floorPoint(FrVector3& p) {
    FrVector3 a = p, b = p;
    a.v[Y] -= 100;
    b.v[Y] += 140;
    float t = 1;
    PLANE* plane = nullptr;
    LineOfSightDist(&a, &b, &t, &plane);
    if (t >= 1 || !plane || plane->v[Y] > -.55f)
        return false;
    p.v[Y] = a.v[Y] + 240 * t - 3.f;
    return true;
}
void buildGuide() {
    roads.resize(AiNodeNum);
    std::vector<FrVector3> handles(AiNodeNum);
    for (int i = 0; i < AiNodeNum; ++i) {
        const int n = nextNode(i);
        if (n < 0)
            continue;
        const int p = nodeIndex(AiNode[i].Prev[0]);
        const FrVector3 here = linePoint(AiNode + i), after = linePoint(AiNode + n);
        const FrVector3 before = p >= 0 ? linePoint(AiNode + p) : addScaled(here, difference(here, after), 1);
        const FrVector3 incoming = unit(difference(here, before)), outgoing = unit(difference(after, here));
        const FrVector3 direction = unit(addScaled(incoming, outgoing, 1));
        // Shared handles give matching derivatives on BOTH sides of a node.
        // Limit rounding to the local corridor width and adjacent edge lengths.
        const float width = length(AiNode[i].Node[0].Pos, AiNode[i].Node[1].Pos);
        const float reach =
            std::min({length(here, before) * .4f, length(here, after) * .4f, width * .35f, 280.f});
        handles[i] = addScaled(FrVector3{}, direction, reach);
    }
    for (int i = 0; i < AiNodeNum; ++i) {
        auto& r = roads[i];
        r.next = nextNode(i);
        if (r.next < 0)
            continue;
        r.control[0] = linePoint(AiNode + i);
        r.control[3] = linePoint(AiNode + r.next);
        r.control[1] = addScaled(r.control[0], handles[i], 1);
        r.control[2] = addScaled(r.control[3], handles[r.next], -1);
        const int steps = std::clamp(int(length(r.control[0], r.control[3]) / 12) + 16, 16, 512);
        FrVector3 last{};
        for (int j = 0; j <= steps; ++j) {
            FrVector3 p = curve(r, float(j) / steps);
            if (j)
                r.length += length(last, p);
            last = p;
            floorPoint(p);
            r.samples.push_back({p, r.length});
        }
    }
    // Bake once in world space. Arc-length spacing is carried across edges;
    // neither the player's progress nor FinishDist can reposition an arrow.
    std::vector<bool> visited(roads.size());
    constexpr float shape[6][2] = {{0, 36}, {42, -20}, {30, -30}, {0, 10}, {-30, -30}, {-42, -20}};
    // Commit to one directed route for this track load, including at forks.
    // Live AI nearest-node changes must never select a different branch.
    const int start = AiStartNode >= 0 && AiStartNode < AiNodeNum ? int(AiStartNode) : 0;
    {
        float distance = 60;
        for (int i = start; i >= 0 && !visited[i]; i = roads[i].next) {
            visited[i] = true;
            roads[i].selected = true;
            const auto& r = roads[i];
            if (r.next >= 0)
                roads[r.next].previous = i;
            for (; distance < r.length; distance += 120) {
                auto it = std::lower_bound(r.samples.begin(), r.samples.end(), distance,
                                           [](const CurvePoint& p, float d) { return p.distance < d; });
                if (it == r.samples.begin() || it == r.samples.end())
                    continue;
                const auto& prev = *(it - 1);
                const float f = (distance - prev.distance) / std::max(.001f, it->distance - prev.distance);
                const float t = (float(it - r.samples.begin() - 1) + f) / float(r.samples.size() - 1);
                Arrow arrow{};
                arrow.road = i;
                arrow.distance = distance;
                arrow.center = curve(r, t);
                const FrVector3 direction = tangent(r, t);
                const float len = std::hypot(direction.v[X], direction.v[Z]);
                if (len < .01f)
                    continue;
                bool valid = true;
                for (int j = 0; j < 12; ++j) {
                    FrVector3 p = arrow.center;
                    const auto& s = shape[j % 6];
                    const float scale = j < 6 ? 1.f : 1.18f;
                    p.v[X] += (direction.v[Z] * s[0] + direction.v[X] * s[1]) * scale / len;
                    p.v[Z] += (-direction.v[X] * s[0] + direction.v[Z] * s[1]) * scale / len;
                    if (!floorPoint(p)) {
                        valid = false;
                        break;
                    }
                    arrow.corners[j] = p;
                }
                // AI node heights can sit well above the road. Fade against
                // the actual decal height, just like its projected corners.
                if (valid && floorPoint(arrow.center))
                    arrows.push_back(arrow);
            }
            distance -= r.length;
        }
    }
    built = true;
}
float projectDistance(const Road& road, const FrVector3& pos, float* gap = nullptr) {
    float best = 1e30f, result = 0;
    for (size_t i = 1; i < road.samples.size(); ++i) {
        const auto& a = road.samples[i - 1];
        const auto& b = road.samples[i];
        const FrVector3 edge = difference(b.pos, a.pos), delta = difference(pos, a.pos);
        float dot = 0, squared = 0;
        for (int k = 0; k < 3; ++k) {
            dot += edge.v[k] * delta.v[k];
            squared += edge.v[k] * edge.v[k];
        }
        const float t = std::clamp(dot / std::max(.001f, squared), 0.f, 1.f);
        const float gap = length(pos, mix(a.pos, b.pos, t));
        if (gap < best) {
            best = gap;
            result = a.distance + t * (b.distance - a.distance);
        }
    }
    if (gap)
        *gap = best;
    return result;
}
int followRoute(const FrVector3& car) {
    // Reacquire only on initialization or a genuine teleport. Normal driving
    // can move only to adjacent edges of the already committed route.
    if (trackedRoad < 0 || length(car, lastCarPosition) > 900) {
        float best = 1e30f;
        for (int i = 0; i < int(roads.size()); ++i)
            if (roads[i].selected) {
                float gap;
                projectDistance(roads[i], car, &gap);
                if (gap < best) {
                    best = gap;
                    trackedRoad = i;
                }
            }
    } else {
        for (int step = 0; step < 8; ++step) {
            float gap;
            const float progress = projectDistance(roads[trackedRoad], car, &gap);
            int candidate = -1;
            const auto& r = roads[trackedRoad];
            // Hysteresis avoids ping-pong at the shared endpoint. The next
            // edge becomes active only after the car projects inside it.
            if (r.next >= 0 && roads[r.next].selected && progress > r.length * .65f) {
                float nextGap;
                float nextProgress = projectDistance(roads[r.next], car, &nextGap);
                if (nextProgress > std::min(25.f, roads[r.next].length * .2f) && nextGap < gap + 5)
                    candidate = r.next;
            }
            if (candidate < 0 && r.previous >= 0 && progress < r.length * .2f) {
                float prevGap;
                float prevProgress = projectDistance(roads[r.previous], car, &prevGap);
                if (prevProgress <
                        roads[r.previous].length - std::min(40.f, roads[r.previous].length * .3f) &&
                    prevGap + 20 < gap)
                    candidate = r.previous;
            }
            if (candidate < 0 || candidate == trackedRoad)
                break;
            trackedRoad = candidate;
        }
    }
    lastCarPosition = car;
    return trackedRoad;
}
float nearOpacity(float distance) {
    return smooth((distance - 100.f) / 400.f);
}
float approachOpacity(float current, float target, float dt) {
    return current + (target - current) * (-std::expm1(-std::max(0.f, dt) / .12f));
}
} // namespace
void FrResetRouteGuide() {
    roads.clear();
    arrows.clear();
    testSnapshot.clear();
    built = false;
    trackedRoad = -1;
}
void FrCheckRouteGuideStability() {
    if (minimumRenderedForward <= 0)
        throw std::runtime_error("Route arrow rendered behind the car");
    if (!built || arrows.empty())
        throw std::runtime_error("Route guide geometry missing");
    if (testSnapshot.empty())
        testSnapshot = arrows;
    if (testSnapshot.size() != arrows.size())
        throw std::runtime_error("Route arrows changed count while driving");
    for (size_t i = 0; i < arrows.size(); ++i) {
        if (!roads[arrows[i].road].selected || arrows[i].road != testSnapshot[i].road)
            throw std::runtime_error("Route arrows switched navigation branches");
        if (std::memcmp(arrows[i].corners.data(), testSnapshot[i].corners.data(), sizeof(arrows[i].corners)))
            throw std::runtime_error("Route arrow world positions moved");
    }
    for (const auto& r : roads)
        if (r.next >= 0 && r.length > .01f && roads[r.next].length > .01f) {
            if (length(tangent(r, 1), tangent(roads[r.next], 0)) > .001f)
                throw std::runtime_error("Route curve tangent is discontinuous");
        }
    float previous = 0;
    for (float d = 100; d <= 500; d += 1) {
        float a = nearOpacity(d);
        if (a < previous || a - previous > .004f)
            throw std::runtime_error("Route proximity fade discontinuity");
        previous = a;
    }
    for (int fps : {30, 60, 144}) {
        float a = 0;
        for (int i = 0; i < fps; ++i)
            a = approachOpacity(a, 1, 1.f / fps);
        if (std::abs(a - (1 - std::exp(-1.f / .12f))) > .00001f)
            throw std::runtime_error("Route fade depends on FPS");
    }
}
unsigned FrSplitHudRgb(int playerIndex) {
    constexpr unsigned playerColors[] = {0xff4040, colors[0], 0x40ff40, 0xffff40};
    return playerIndex >= 0 && playerIndex < 4 ? playerColors[playerIndex] : MENU_COLOR_CYAN;
}
unsigned FrHudRgb() {
    if (FrSplitInput.active) {
        return FrSplitHudRgb(FrSplitInput.racing ? FrSplitHudPlayer : -1);
    }
    const long choice = hudChoice();
    return choice ? colors[choice - 1] : MENU_COLOR_CYAN;
}
void FrAddRouteGuideSettings(FrMenuHeader* menu) {
    menu->AddMenuItem(L"Route arrows");
    enabledItem = menu->menuItems[menu->menuItemCount - 1];
    enabledItem->DrawFunc = drawSetting;
    enabledItem->ActiveFlags |= MENU_ITEM_VALUE_SELECTOR;
    menu->AddMenuItem(L"Arrow color");
    colorItem = menu->menuItems[menu->menuItemCount - 1];
    colorItem->DrawFunc = drawSetting;
    colorItem->ActiveFlags |= MENU_ITEM_VALUE_SELECTOR;
    menu->AddMenuItem(L"HUD color");
    menu->menuItems[menu->menuItemCount - 1]->DrawFunc = drawHudColor;
    menu->menuItems[menu->menuItemCount - 1]->ActiveFlags |= MENU_ITEM_VALUE_SELECTOR;
    menu->m_ItemDataWidth = std::max(menu->m_ItemDataWidth, 110.f);
}
void FrAddSplitLayoutSetting(FrMenuHeader* menu) {
    menu->AddMenuItem(L"Split screen");
    menu->menuItems[menu->menuItemCount - 1]->DrawFunc = drawSplitLayout;
    menu->menuItems[menu->menuItemCount - 1]->ActiveFlags |= MENU_ITEM_VALUE_SELECTOR;
    menu->m_ItemDataWidth = std::max(menu->m_ItemDataWidth, g_pFont->GetTextWidth(L"Horizontal"));
    if (!FrSplitVertical) {
        menu->AddMenuItem(L"Split screen HUD");
        menu->menuItems[menu->menuItemCount - 1]->DrawFunc = drawSplitHudLayout;
        menu->menuItems[menu->menuItemCount - 1]->ActiveFlags |= MENU_ITEM_VALUE_SELECTOR;
    }
}
int FrIsRouteGuideSetting(const FrMenuItem* item) {
    return item && (item->DrawFunc == drawSetting || item->DrawFunc == drawHudColor ||
        item->DrawFunc == drawSplitLayout || item->DrawFunc == drawSplitHudLayout);
}
int FrIsSplitHudSetting(const FrMenuItem* item) {
    return item && item->DrawFunc == drawSplitHudLayout;
}
int FrHandleRouteGuideSettings(FrMenuHeader* menu, unsigned long input) {
    if (menu->highlightedMenuItem && menu->highlightedMenuItem->DrawFunc == drawSplitHudLayout) {
        if (input == MENU_INPUT_SELECT)
            return SelectNextMenuItem(menu, menu->activeMenu, menu->highlightedMenuItem);
        if (input == MENU_INPUT_LEFT || input == MENU_INPUT_RIGHT) {
            FrSplitHudLayout = (FrSplitHudLayout + (input == MENU_INPUT_RIGHT ? 1 : 2)) % 3;
            return 1;
        }
        return 0;
    }
    if (menu->highlightedMenuItem && menu->highlightedMenuItem->DrawFunc == drawSplitLayout) {
        if (input == MENU_INPUT_SELECT)
            return SelectNextMenuItem(menu, menu->activeMenu, menu->highlightedMenuItem);
        if (input == MENU_INPUT_LEFT || input == MENU_INPUT_RIGHT) {
            FrSplitVertical = !FrSplitVertical;
            // This is the final settings group: update its optional last row
            // without leaving/re-entering the menu or resetting selection.
            if (FrSplitVertical) {
                if (menu->menuItemCount && FrIsSplitHudSetting(menu->menuItems[menu->menuItemCount - 1]))
                    --menu->menuItemCount;
            } else {
                menu->AddMenuItem(L"Split screen HUD");
                menu->menuItems[menu->menuItemCount - 1]->DrawFunc = drawSplitHudLayout;
                menu->menuItems[menu->menuItemCount - 1]->ActiveFlags |= MENU_ITEM_VALUE_SELECTOR;
            }
            menu->CalcMenuDimensions(menu->activeMenu);
            menu->m_XSize = menu->m_DestXSize;
            menu->m_YSize = menu->m_DestYSize;
            return 1;
        }
        return 0;
    }
    if (menu->highlightedMenuItem && menu->highlightedMenuItem->DrawFunc == drawHudColor) {
        if (input == MENU_INPUT_SELECT)
            return SelectNextMenuItem(menu, menu->activeMenu, menu->highlightedMenuItem);
        if (input == MENU_INPUT_LEFT || input == MENU_INPUT_RIGHT) {
            const long step = input == MENU_INPUT_RIGHT ? 1 : FrHudColorCount - 1;
            FrHudColor = (hudChoice() + step) % FrHudColorCount;
            if (FrHudColor == 2) FrHudColor = (FrHudColor + step) % FrHudColorCount;
            return 1;
        }
        return 0;
    }
    if (input == MENU_INPUT_SELECT && menu->highlightedMenuItem == enabledItem)
        return SelectNextMenuItem(menu, menu->activeMenu, menu->highlightedMenuItem);
    if (input != MENU_INPUT_LEFT && input != MENU_INPUT_RIGHT)
        return 0;
    if (menu->highlightedMenuItem == enabledItem) {
        FrRouteGuideEnabled = input == MENU_INPUT_RIGHT;
        return 1;
    }
    if (menu->highlightedMenuItem == colorItem) {
        FrRouteGuideColor =
            (FrRouteGuideColor + (input == MENU_INPUT_RIGHT ? 1 : FrRouteGuideColorCount - 1)) %
            FrRouteGuideColorCount;
        return 1;
    }
    return 0;
}
void FrDrawRouteGuide() {
    FrRouteGuideDrawnArrows = 0;
    minimumRenderedForward = 1e30f;
    const bool splitScreen = FrSplitInput.racing;
    if ((!splitScreen && !FrRouteGuideEnabled) || !PLR_LocalPlayer || !AiNode || AiNodeNum < 2)
        return;
    if (GameSettings.GameType != GAMETYPE_SINGLE && GameSettings.GameType != GAMETYPE_TRIAL &&
        GameSettings.GameType != GAMETYPE_CHAMPIONSHIP && GameSettings.GameType != GAMETYPE_CLOCKWORK &&
        GameSettings.GameType != GAMETYPE_NETWORK_RACE)
        return;
    auto* player = PLR_LocalPlayer;
    if (player->RaceFinishTime)
        return;
    if (!built)
        buildGuide();
    float transform[20]{};
    for (int axis = 0; axis < 3; ++axis) {
        for (int k = 0; k < 3; ++k)
            transform[axis * 4 + k] = ViewMatrixScaled.m[k * 3 + axis];
        transform[axis * 4 + 3] = ViewTransScaled.v[axis];
    }
    transform[12] = RenderSettings.GeomCentreX;
    transform[13] = RenderSettings.GeomCentreY;
    transform[14] = RenderSettings.ZedFarDivDist;
    transform[15] = RenderSettings.ZedFarMulNear / RenderSettings.ZedDrawDist;
    transform[17] = RenderSettings.FarClip;
    fr::VulkanBatch batch{};
    batch.blend = 1;
    batch.depthTest = true;
    // Blend against the complete surface below; fading decals must never
    // punch depth holes in translucent floors or reflections.
    batch.depthWrite = false;
    batch.alphaRef = 0;
    batch.alphaModulate = 1;
    batch.camera = FrStoreCamera(transform);
    std::vector<fr::VulkanVertex> vertices;
    vertices.reserve(3200);
    const unsigned rgb = colors[splitScreen ? 2 : std::clamp(FrRouteGuideColor, 0L, FrRouteGuideColorCount - 1)];
    const unsigned rgba = ((rgb & 255) << 16) | (rgb & 0xff00) | (rgb >> 16);
    const auto& car = player->car.Body->Centre.Pos;
    const auto& matrix = player->car.Body->Centre.WMatrix;
    const FrVector3 forward = unit(FrVector3{{matrix.m[LX], 0, matrix.m[LZ]}});
    const int current = followRoute(car);
    if (current < 0)
        return;
    std::vector<float> offsets(roads.size(), -1e30f);
    const float progress = projectDistance(roads[current], car);
    float offset = -progress;
    for (int i = current, steps = 0; i >= 0 && steps < AiNodeNum && offset < guideReach + 600; ++steps) {
        if (offsets[i] > -1e29f)
            break;
        offsets[i] = offset;
        offset += roads[i].length;
        i = roads[i].next;
    }
    const float dt = std::max(0.f, RealTimeStep);
    for (auto& arrow : arrows) {
        const float along = offsets[arrow.road] + arrow.distance;
        const float proximity = length(arrow.center, car);
        const float target = .85f * smooth((along + 200) / 300) * smooth((guideReach - along) / guideFade) *
                             smooth((guideReach - proximity) / guideFade);
        arrow.opacity = approachOpacity(arrow.opacity, target, dt);
        // Distance fading is already continuous. Do not delay it with the
        // route-visibility filter: at speed that would leave arrows underfoot.
        // Use the rearmost corner, including the outline: no part of a decal
        // may cross the car's rear half-plane. Apply this AFTER temporal
        // filtering, so old opacity cannot leave a fading trail behind us.
        float ahead = 1e30f;
        for (const auto& p : arrow.corners)
            ahead = std::min(ahead, (p.v[X] - car.v[X]) * forward.v[X] + (p.v[Z] - car.v[Z]) * forward.v[Z]);
        const float alpha =
            arrow.opacity * nearOpacity(proximity) * smooth(ahead / 180.f) * smooth(along / 250.f);
        if (alpha < 1.f / 255)
            continue;
        fr::VulkanVertex v[12]{};
        for (int i = 0; i < 12; ++i) {
            const auto& p = arrow.corners[i];
            v[i].x = p.v[X];
            v[i].y = p.v[Y];
            v[i].z = p.v[Z];
            v[i].rgba = (unsigned(alpha * 255) << 24) | (i < 6 ? rgba : 0);
        }
        ++FrRouteGuideDrawnArrows;
        for (const auto& p : v)
            minimumRenderedForward = std::min(minimumRenderedForward, (p.x - car.v[X]) * forward.v[X] +
                                                                          (p.z - car.v[Z]) * forward.v[Z]);
        auto tri = [&](int a, int b, int c, unsigned color) {
            auto x = v[a], y = v[b], z = v[c];
            x.rgba = y.rgba = z.rgba = color;
            vertices.push_back(x);
            vertices.push_back(y);
            vertices.push_back(z);
        };
        for (int i = 1; i < 5; ++i)
            tri(0, i, i + 1, v[0].rgba);
        for (int i = 0; i < 6; ++i) {
            const int j = (i + 1) % 6;
            tri(i, j, j + 6, v[6].rgba);
            tri(i, j + 6, i + 6, v[6].rgba);
        }
    }
    if (!vertices.empty())
        FrSubmitNativeTriangles(vertices.data(), unsigned(vertices.size()), batch);
}
