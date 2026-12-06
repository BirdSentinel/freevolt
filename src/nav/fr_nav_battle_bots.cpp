#include "race/fr_race_split_screen.h"
#include "nav/fr_nav_battle_bots.h"
#include <algorithm>
#include <chrono>
#include <deque>
#include <cmath>
#include <limits>
#include <queue>
#include <stdexcept>
#include <unordered_map>
#include <vector>
#include <string>
#include "render/fr_render_canvas.h"
#include "system/fr_system_debug_window.h"
#include "system/fr_system_engine_headers.h"
#include "network/fr_network_session.h"
#include "ui/fr_ui_menu_draw.h"
#include "ui/fr_ui_menu_text.h"
#include "ui/fr_ui_text.h"
#undef bool
#undef abs
#undef min
#undef max
OBJECT* FrGetActiveBattleStar() {
    for (OBJECT* obj = OBJ_ObjectHead; obj; obj = obj->next)
        if (obj->Type == OBJECT_TYPE_STAR && obj->Data && static_cast<STAR_OBJ*>(obj->Data)->Mode == 0)
            return obj;
    return nullptr;
}

namespace {
constexpr float spacing = 128.f, radius = 42.f, clearance = 28.f;
struct Node {
    FrVector3 pos;
    std::vector<int> links;
    int component = -1;
    int roadWidth = 0;
};
struct Driver {
    std::vector<int> path;
    size_t next = 0;
    float plan = 0, stuck = 0, reverse = 0, flip = 0, fire = 0;
    int pickup = -1, ammunition = 0, blockedNode = -1;
    float blockedTime = 0;
    bool hadWeapon = false;
    FrVector3 previous{}, lastPosition{};
    bool tracked = false;
    int owner = -2, target = -1, attempt = 0, escapeGoal = -1;
    float routeAge = 0;
    float bestRemaining = 1e30f, noProgress = 0, turnWithoutProgress = 0, previousHeading = 0;
    bool headingTracked = false;
    bool planQueued = false;
    int routeOwner = -2, routeAttempt = -1;
    FrVector3 routeTarget{};
    float steering = 0;
    int reverseSteer = 1, throttleInput = 0;
    int passingSlot = -1;
    float passingSide = 0, passingTime = 0;
    FrVector3 debugAim{};
    bool hasAim = false;
};
std::vector<Node> nodes;
std::unordered_map<long long, std::vector<int>> cells;
Driver drivers[MAX_NUM_PLAYERS];
FrBattleBotStats stats;
int lastOwner = -1;
std::deque<int> planQueue;
unsigned long lastPlanFrame = ~0UL, timingFrame = ~0UL;
float framePlanMs = 0;
unsigned framePlanCount = 0;
int debugMode = 0, debugSlot = -1;
long long key(int x, int z) {
    return static_cast<long long>(static_cast<unsigned long long>(static_cast<unsigned>(x)) << 32 |
                                  static_cast<unsigned>(z));
}
float distance(const FrVector3& a, const FrVector3& b) {
    float x = a.v[X] - b.v[X], y = a.v[Y] - b.v[Y], z = a.v[Z] - b.v[Z];
    return std::sqrt(x * x + y * y + z * z);
}
bool clear(FrVector3 a, FrVector3 b) {
    float t = 1;
    LineOfSightDist(&a, &b, &t, nullptr);
    return t > .995f;
}
bool followSurface(FrVector3& point) {
    const int x = int(std::round(point.v[X] / spacing));
    const int z = int(std::round(point.v[Z] / spacing));
    float best = std::numeric_limits<float>::max();
    int selected = -1;
    for (int dx = -1; dx <= 1; ++dx)
        for (int dz = -1; dz <= 1; ++dz) {
            auto found = cells.find(key(x + dx, z + dz));
            if (found == cells.end())
                continue;
            for (int n : found->second) {
                const FrVector3& p = nodes[n].pos;
                if (std::abs(p.v[Y] - point.v[Y]) > 400)
                    continue;
                const float gap = std::hypot(p.v[X] - point.v[X], p.v[Z] - point.v[Z]);
                const float score = gap + std::abs(p.v[Y] - point.v[Y]) * .25f;
                if (gap < spacing && score < best) {
                    best = score;
                    selected = n;
                }
            }
        }
    if (selected < 0)
        return false;
    point.v[Y] = nodes[selected].pos.v[Y];
    return true;
}
bool sampleFloor(FrVector3& p) {
    FrVector3 a = p, b = p;
    a.v[Y] -= 18;
    b.v[Y] += 26;
    float t = 1;
    PLANE* plane = nullptr;
    LineOfSightDist(&a, &b, &t, &plane);
    if (t >= 1 || !plane || plane->v[Y] >= -.65f)
        return false;
    p.v[Y] = a.v[Y] + (b.v[Y] - a.v[Y]) * t;
    return true;
}
// The lower end's horizontal foot-level sweep must not hit a vertical riser.
// A sloping floor is allowed; a platform lip is not, even when a diagonal
// chassis-height ray clears it and both endpoints have ground underneath.
bool clearFloorTransition(FrVector3 a, FrVector3 b) {
    if (a.v[Y] < b.v[Y])
        std::swap(a, b);
    // Cross the far sample slightly so a riser exactly at a sample boundary
    // cannot disappear into the ray's excluded endpoint.
    const float dx = b.v[X] - a.v[X], dz = b.v[Z] - a.v[Z];
    const float length = std::max(1.f, std::hypot(dx, dz));
    b.v[X] += dx / length * 3.f;
    b.v[Z] += dz / length * 3.f;
    a.v[Y] -= 5.f;
    b.v[Y] = a.v[Y];
    float hit = 1;
    PLANE* plane = nullptr;
    LineOfSightDist(&a, &b, &hit, &plane);
    return hit > .995f || (plane && plane->v[Y] < -.65f);
}
template <class Sample, class Sweep>
bool supportedLane(FrVector3 a, FrVector3 b, Sample sample, Sweep sweep) {
    const float length = std::hypot(b.v[X] - a.v[X], b.v[Z] - a.v[Z]);
    const int steps = std::max(1, int(std::ceil(length / 24.f)));
    FrVector3 previous{};
    for (int i = 0; i <= steps; ++i) {
        FrVector3 p{};
        for (int axis = 0; axis < 3; ++axis)
            p.v[axis] = a.v[axis] + (b.v[axis] - a.v[axis]) * float(i) / steps;
        if (!sample(p))
            return false;
        if (i) {
            const float run = std::hypot(p.v[X] - previous.v[X], p.v[Z] - previous.v[Z]);
            if (std::abs(p.v[Y] - previous.v[Y]) > run * 1.16f + 2.f || !sweep(previous, p))
                return false;
        }
        previous = p;
    }
    return true;
}
bool corridor(FrVector3 a, FrVector3 b, bool floorCheck) {
    float dx = b.v[X] - a.v[X], dz = b.v[Z] - a.v[Z], len = std::hypot(dx, dz);
    if (len < 1)
        return true;
    float ox = -dz / len * radius, oz = dx / len * radius;
    for (int side = -1; side <= 1; ++side) {
        FrVector3 start = a, end = b;
        start.v[X] += ox * side;
        start.v[Z] += oz * side;
        end.v[X] += ox * side;
        end.v[Z] += oz * side;
        start.v[Y] -= clearance;
        end.v[Y] -= clearance;
        if (!clear(start, end))
            return false;
        if (floorCheck) {
            FrVector3 floorA = a, floorB = b;
            floorA.v[X] += ox * side;
            floorA.v[Z] += oz * side;
            floorB.v[X] += ox * side;
            floorB.v[Z] += oz * side;
            if (!supportedLane(floorA, floorB, sampleFloor, clearFloorTransition))
                return false;
        }
    }
    return true;
}
void addFloor(NEWCOLLPOLY& poly) {
    if (poly.Plane.v[Y] > -.65f || poly.Material == MATERIAL_BOUNDARY)
        return;
    const auto& b = poly.BBox;
    int x0 = int(std::ceil(b.XMin / spacing)), x1 = int(std::floor(b.XMax / spacing));
    int z0 = int(std::ceil(b.ZMin / spacing)), z1 = int(std::floor(b.ZMax / spacing));
    if (static_cast<double>(x1 - x0 + 1) * (z1 - z0 + 1) > 250000)
        return;
    for (int x = x0; x <= x1; ++x)
        for (int z = z0; z <= z1; ++z) {
            FrVector3 p = {{x * spacing, 0, z * spacing}};
            p.v[Y] =
                -(poly.Plane.v[X] * p.v[X] + poly.Plane.v[Z] * p.v[Z] + poly.Plane.v[D]) / poly.Plane.v[Y];
            if (!PointInCollPolyBounds(&p, &poly))
                continue;
            auto& column = cells[key(x, z)];
            bool duplicate = false;
            for (int id : column)
                if (std::abs(nodes[id].pos.v[Y] - p.v[Y]) < 12) {
                    duplicate = true;
                    break;
                }
            if (duplicate)
                continue;
            FrVector3 center = p;
            center.v[Y] -= clearance;
            bool open = true;
            for (int axis : {X, Z})
                for (int sign : {-1, 1}) {
                    FrVector3 end = center;
                    end.v[axis] += radius * sign;
                    if (!clear(center, end))
                        open = false;
                }
            FrVector3 head = p;
            head.v[Y] -= 72;
            if (!clear(center, head) || !open)
                continue;
            if (nodes.size() >= 100000)
                return;
            column.push_back(int(nodes.size()));
            nodes.push_back({p, {}});
        }
}
int nearest(const FrVector3& p, int component = -1) {
    int best = -1;
    float score = std::numeric_limits<float>::max();
    for (int i = 0; i < int(nodes.size()); ++i) {
        if (component >= 0 && nodes[i].component != component)
            continue;
        const auto& q = nodes[i].pos;
        float dx = q.v[X] - p.v[X], dz = q.v[Z] - p.v[Z], dy = q.v[Y] - p.v[Y] - clearance;
        float d = dx * dx + dz * dz + dy * dy * 9;
        if (d < score && !nodes[i].links.empty()) {
            score = d;
            best = i;
        }
    }
    return best;
}
struct RouteMetrics {
    std::vector<float> length, turns;
    std::vector<int> exit;
};
void distances(int start, std::vector<float>& dist, std::vector<int>& parent, int blocked = -1,
               const FrVector3* heading = nullptr, RouteMetrics* metrics = nullptr) {
    dist.assign(nodes.size(), std::numeric_limits<float>::max());
    parent.assign(nodes.size(), -1);
    if (metrics) {
        metrics->length.assign(nodes.size(), 0.f);
        metrics->turns.assign(nodes.size(), 0.f);
        metrics->exit.assign(nodes.size(), start);
    }
    using Entry = std::pair<float, int>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> pending;
    dist[start] = 0;
    pending.push({0.f, start});
    while (!pending.empty()) {
        auto [cost, id] = pending.top();
        pending.pop();
        if (cost != dist[id])
            continue;
        // Flee destinations are bounded by the same weighted cost below.
        // Do not explore the rest of the arena after that search horizon.
        if (heading && cost > 12000.f)
            break;
        float ax = 0, az = 0;
        if (heading && parent[id] >= 0) {
            ax = nodes[id].pos.v[X] - nodes[parent[id]].pos.v[X];
            az = nodes[id].pos.v[Z] - nodes[parent[id]].pos.v[Z];
            const float inverse = 1.f / std::max(1.f, std::sqrt(ax * ax + az * az));
            ax *= inverse;
            az *= inverse;
        }
        const bool initialTurn = heading && distance(nodes[id].pos, nodes[start].pos) < 600.f;
        for (int next : nodes[id].links) {
            const float edgeLength = distance(nodes[id].pos, nodes[next].pos);
            float bend = 0;
            float value = cost + edgeLength + (next == blocked ? 1800.f : 0.f);
            if (heading) {
                // Carriers stay on the broad floor instead of climbing onto
                // narrow elevated margins for a small separation advantage.
                value += nodes[next].roadWidth < 1 ? 350.f : 0.f;
                value += std::max(0.f, nodes[id].pos.v[Y] - nodes[next].pos.v[Y]) * 3.f;
                if (parent[id] >= 0) {
                    const float bx = nodes[next].pos.v[X] - nodes[id].pos.v[X],
                                bz = nodes[next].pos.v[Z] - nodes[id].pos.v[Z];
                    const float alignment = (ax * bx + az * bz) / std::max(1.f, std::sqrt(bx * bx + bz * bz));
                    bend = 1.f - std::clamp(alignment, -1.f, 1.f);
                    value += 260.f * bend;
                }
            }
            if (initialTurn) {
                float dx = nodes[next].pos.v[X] - nodes[id].pos.v[X];
                float dz = nodes[next].pos.v[Z] - nodes[id].pos.v[Z];
                float alignment =
                    (dx * heading->v[X] + dz * heading->v[Z]) / std::max(1.f, std::sqrt(dx * dx + dz * dz));
                value += 900.f * std::max(0.f, -alignment);
            }
            if (value < dist[next]) {
                dist[next] = value;
                parent[next] = id;
                if (metrics) {
                    metrics->length[next] = metrics->length[id] + edgeLength;
                    metrics->turns[next] = metrics->turns[id] + bend;
                    metrics->exit[next] = value <= 450.f ? next : metrics->exit[id];
                }
                pending.push({value, next});
            }
        }
    }
}
bool valid(FrPlayer* p) {
    // Finishing does not remove the carried star. Unfinished opponents must
    // still be able to pursue this carrier and continue their own countdowns.
    return p && p->ownedObject && (!p->RaceFinishTime || (FoxObj && FoxObj->player == p)) &&
           p->ownedObject->body.CollSkin.AllowObjColls;
}
// Intercept with the car's own speed, never a speed boost. Nearby pursuers
// press the carrier; the others aim further ahead to avoid a single-file chase.
FrVector3 intercept(FrPlayer* player, FrPlayer* holder) {
    const FrVector3& pos = player->car.Body->Centre.Pos;
    const FrVector3& target = holder->car.Body->Centre.Pos;
    const FrVector3& velocity = holder->car.Body->Centre.Vel;
    const float dx = target.v[X] - pos.v[X], dz = target.v[Z] - pos.v[Z];
    const float gap = std::hypot(dx, dz);
    const float speed = std::max(1200.f, float(player->car.TopSpeed) * .9f);
    const float a = velocity.v[X] * velocity.v[X] + velocity.v[Z] * velocity.v[Z] - speed * speed;
    const float b = 2 * (dx * velocity.v[X] + dz * velocity.v[Z]);
    const float c = dx * dx + dz * dz;
    float lead = gap / speed;
    const float discriminant = b * b - 4 * a * c;
    if (std::abs(a) > 1 && discriminant >= 0) {
        float t1 = (-b - std::sqrt(discriminant)) / (2 * a);
        float t2 = (-b + std::sqrt(discriminant)) / (2 * a);
        if (t1 > 0 || t2 > 0)
            lead = t1 > 0 && t2 > 0 ? std::min(t1, t2) : std::max(t1, t2);
    }
    int closer = 0;
    for (FrPlayer* other = PLR_PlayerHead; other; other = other->next)
        if (other != player && other != holder && valid(other) &&
            distance(other->car.Body->Centre.Pos, target) < gap)
            ++closer;
    const float horizon = closer < 2 ? .55f : 1.15f;
    lead = std::clamp(lead, 0.f, horizon);
    // Close the actual tag distance instead of overshooting at the last moment.
    lead *= std::clamp((gap - 180.f) / 650.f, 0.f, 1.f);
    FrVector3 aim = target;
    for (int axis : {X, Z})
        aim.v[axis] += velocity.v[axis] * lead;
    return aim;
}
// A dense grid inside a blind alley has many links too. Check whether
// the destination actually leads onward without returning through its entrance.
bool hasEscapeContinuation(int goal, int approach) {
    const FrVector3 origin = nodes[goal].pos;
    float fx = origin.v[X] - nodes[approach].pos.v[X];
    float fz = origin.v[Z] - nodes[approach].pos.v[Z];
    const float length = std::max(1.f, std::hypot(fx, fz));
    fx /= length;
    fz /= length;
    std::vector<unsigned char> visited(nodes.size(), 0);
    std::vector<int> pending{goal};
    visited[goal] = 1;
    for (size_t cursor = 0; cursor < pending.size(); ++cursor) {
        int n = pending[cursor];
        const float dx = nodes[n].pos.v[X] - origin.v[X];
        const float dz = nodes[n].pos.v[Z] - origin.v[Z];
        if (std::hypot(dx, dz) >= 1200)
            return true;
        for (int next : nodes[n].links) {
            if (visited[next])
                continue;
            visited[next] = 1;
            const float forward =
                (nodes[next].pos.v[X] - origin.v[X]) * fx + (nodes[next].pos.v[Z] - origin.v[Z]) * fz;
            if (forward >= -spacing)
                pending.push_back(next);
        }
    }
    return false;
}
// Distance from the graph boundary, in grid layers. A one-cell sidewalk
// must not look like a road simply because its triangles contain tiny cycles.
void measureRoadWidth() {
    std::vector<int> pending;
    for (int i = 0; i < int(nodes.size()); ++i) {
        nodes[i].roadWidth = nodes[i].links.size() < 8 ? 0 : -1;
        if (nodes[i].roadWidth == 0)
            pending.push_back(i);
    }
    for (size_t cursor = 0; cursor < pending.size(); ++cursor)
        for (int next : nodes[pending[cursor]].links)
            if (nodes[next].roadWidth < 0) {
                nodes[next].roadWidth = nodes[pending[cursor]].roadWidth + 1;
                pending.push_back(next);
            }
}
// Find a genuinely separate return corridor. Blocking a large disk halfway
// along the outward leg rules out reversing down the same road and the tiny
// cycles of the dense navigation grid. Ignore narrow edge/sidewalk samples.
bool hasEscapeLoop(int goal, int approach, int middleNode = -1) {
    const FrVector3 a = nodes[approach].pos, b = nodes[goal].pos;
    if (distance(a, b) < 1400 || nodes[goal].roadWidth < 1 || nodes[approach].roadWidth < 1)
        return false;
    FrVector3 middle = {{(a.v[X] + b.v[X]) * .5f, 0, (a.v[Z] + b.v[Z]) * .5f}};
    if (middleNode >= 0)
        middle = nodes[middleNode].pos;
    std::vector<float> cost(nodes.size(), -1.f);
    std::vector<int> pending{goal};
    cost[goal] = 0;
    for (size_t cursor = 0; cursor < pending.size(); ++cursor) {
        int n = pending[cursor];
        if (n == approach)
            return cost[n] + distance(a, b) >= 4000;
        if (cost[n] > 9000)
            continue;
        for (int next : nodes[n].links) {
            if (cost[next] >= 0 || nodes[next].roadWidth < 1)
                continue;
            const float dx = nodes[next].pos.v[X] - middle.v[X];
            const float dz = nodes[next].pos.v[Z] - middle.v[Z];
            if (dx * dx + dz * dz < 650.f * 650.f)
                continue;
            cost[next] = cost[n] + distance(nodes[n].pos, nodes[next].pos);
            pending.push_back(next);
        }
    }
    return false;
}
void verifyEscapeLoops() {
    // Large square circuit: two separate roads around the central exclusion.
    for (int side = 0; side < 4; ++side)
        for (int step = 0; step < 16; ++step) {
            float t = step * spacing;
            FrVector3 p = side == 0   ? FrVector3{{t, 0, 0}}
                          : side == 1 ? FrVector3{{2048, 0, t}}
                          : side == 2 ? FrVector3{{2048 - t, 0, 2048}}
                                      : FrVector3{{0, 0, 2048 - t}};
            nodes.push_back({p, {}, -1, 1});
        }
    for (int i = 0; i < 64; ++i)
        nodes[i].links = {(i + 1) % 64, (i + 63) % 64};
    if (!hasEscapeLoop(32, 0, 16))
        throw std::runtime_error("Large escape circuit was rejected");
    for (auto& n : nodes)
        n.roadWidth = 0;
    if (hasEscapeLoop(32, 0))
        throw std::runtime_error("Narrow sidewalk accepted as escape circuit");
    nodes.clear();
    for (int i = 0; i < 32; ++i) {
        nodes.push_back({{{i * spacing, 0, 0}}, {}, -1, 1});
        if (i) {
            nodes[i].links.push_back(i - 1);
            nodes[i - 1].links.push_back(i);
        }
    }
    if (hasEscapeLoop(24, 0))
        throw std::runtime_error("Blind straight road accepted as escape circuit");
    nodes.clear();
    fprintf(stderr, "PASS Battle escape circuits: large loop, narrow sidewalk, blind road\n");
}
float wallSpeedLimit(float hit, float reach, float topSpeed) {
    return hit < .995f ? std::sqrt(4400.f * std::max(0.f, hit * reach - 130.f)) : topSpeed;
}
// Separate entry/exit thresholds prevent tiny speed changes from toggling
// gas/coast/brake every physics tick. Obstacle/traction braking remains immediate.
int routeThrottle(float speed, float desired, int previous) {
    const float error = speed - desired;
    if (error > 300.f || (previous > 0 && error > 120.f))
        return CTRL_RANGE_MAX;
    if (previous > 0)
        return 0;
    if (error > 100.f || (previous == 0 && error > -70.f))
        return 0;
    return -CTRL_RANGE_MAX;
}
void verifyRouteThrottle() {
    int input = -CTRL_RANGE_MAX;
    for (float speed : {990.f, 1010.f, 990.f, 1050.f}) {
        input = routeThrottle(speed, 1000.f, input);
        if (input != -CTRL_RANGE_MAX)
            throw std::runtime_error("Battle throttle oscillates near cruising speed");
    }
    input = routeThrottle(1150.f, 1000.f, input);
    for (float speed : {1080.f, 1000.f, 950.f}) {
        input = routeThrottle(speed, 1000.f, input);
        if (input != 0)
            throw std::runtime_error("Battle coasting hysteresis failed");
    }
    if (routeThrottle(900.f, 1000.f, input) != -CTRL_RANGE_MAX ||
        routeThrottle(1500.f, 1000.f, -CTRL_RANGE_MAX) != CTRL_RANGE_MAX ||
        routeThrottle(1250.f, 1000.f, CTRL_RANGE_MAX) != CTRL_RANGE_MAX ||
        routeThrottle(1100.f, 1000.f, CTRL_RANGE_MAX) != 0)
        throw std::runtime_error("Battle acceleration/braking transition failed");
    fprintf(stderr, "PASS Battle throttle: stable cruising, coasting and braking transitions\n");
}
void verifyPlatformTransitions() {
    if (wallSpeedLimit(1.f, 320.f, 3500.f) != 3500.f || wallSpeedLimit(1.f, 1800.f, 3500.f) != 3500.f ||
        wallSpeedLimit(.25f, 1000.f, 3500.f) >= 1000.f)
        throw std::runtime_error("Clear probe capped speed or nearby wall did not limit it");
    auto flat = [](FrVector3& p) {
        p.v[Y] = 0;
        return true;
    };
    auto open = [](FrVector3, FrVector3) { return true; };
    FrVector3 a = {{0, 0, 0}}, b = {{128, 0, 0}};
    if (!supportedLane(a, b, flat, open))
        throw std::runtime_error("Flat navigation lane was rejected");
    auto ramp = [](FrVector3& p) {
        p.v[Y] = -p.v[X] * .8f;
        return true;
    };
    b.v[Y] = -128 * .8f;
    if (!supportedLane(a, b, ramp, open) || !supportedLane(b, a, ramp, open))
        throw std::runtime_error("Continuous ramp was rejected");
    for (float lip : {3.f, 25.f, 63.f, 123.f}) {
        auto platform = [lip](FrVector3& p) {
            p.v[Y] = p.v[X] >= lip ? -20.f : 0.f;
            return true;
        };
        auto riser = [lip](FrVector3 p, FrVector3 q) { return (p.v[X] < lip) == (q.v[X] < lip); };
        b.v[Y] = -20;
        if (supportedLane(a, b, platform, riser) || supportedLane(b, a, platform, riser))
            throw std::runtime_error("Navigation accepted a vertical platform lip");
        b.v[X] = 1500;
        if (supportedLane(a, b, platform, riser))
            throw std::runtime_error("Path smoothing cut across a platform lip");
        b.v[X] = 128;
    }
    auto gap = [](FrVector3& p) { return p.v[X] < 48 || p.v[X] > 80; };
    b.v[Y] = 0;
    if (supportedLane(a, b, gap, open))
        throw std::runtime_error("Navigation crossed unsupported ground");
    fprintf(stderr, "PASS Battle navigation: flat, ramp, platform lips and unsupported gap\n");
}
void verifyEscapeContinuation() {
    // A straight road has an onward exit; a wide blind courtyard contains
    // plenty of graph cycles but still requires returning through the entrance.
    for (int i = 0; i < 18; ++i) {
        nodes.push_back({{{i * spacing, 0, 0}}, {}});
        if (i) {
            nodes[i].links.push_back(i - 1);
            nodes[i - 1].links.push_back(i);
        }
    }
    if (!hasEscapeContinuation(5, 1) || hasEscapeContinuation(17, 13))
        throw std::runtime_error("Escape continuation failed open-road / blind-end test");
    nodes.clear();
    for (int x = 0; x < 5; ++x)
        for (int z = 0; z < 5; ++z)
            nodes.push_back({{{x * spacing, 0, z * spacing}}, {}});
    for (int x = 0; x < 5; ++x)
        for (int z = 0; z < 5; ++z)
            for (int dx = -1; dx <= 1; ++dx)
                for (int dz = -1; dz <= 1; ++dz)
                    if ((dx || dz) && x + dx >= 0 && x + dx < 5 && z + dz >= 0 && z + dz < 5)
                        nodes[x * 5 + z].links.push_back((x + dx) * 5 + z + dz);
    if (hasEscapeContinuation(12, 2))
        throw std::runtime_error("Escape continuation mistook a blind courtyard for an exit");
    nodes.clear();
    fprintf(stderr, "PASS Battle navigation: onward road, blind end and cyclic blind courtyard\n");
}
struct PlanTiming {
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    ~PlanTiming() {
        const float ms =
            std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
        if (timingFrame != FrameCount) {
            timingFrame = FrameCount;
            framePlanMs = 0;
            framePlanCount = 0;
        }
        framePlanMs += ms;
        ++framePlanCount;
        stats.maxPlanMs = std::max(stats.maxPlanMs, ms);
        stats.maxFramePlanMs = std::max(stats.maxFramePlanMs, framePlanMs);
        stats.maxFramePlans = std::max(stats.maxFramePlans, framePlanCount);
    }
};
void plan(FrPlayer* player, Driver& driver) {
    FrPlayer* holder = FoxObj ? FoxObj->player : nullptr;
    const int owner = holder ? holder->Slot : -1;
    const FrVector3 pos = player->car.Body->Centre.Pos;
    // Keep the chosen corridor through small target movements. In clear sight
    // the steering still tracks the carrier every frame, without rebuilding it.
    // A new owner, lost pickup or recovery invalidates this commitment at once.
    if (!driver.path.empty() && driver.routeOwner == owner && driver.routeAttempt == driver.attempt) {
        const float remaining = distance(pos, nodes[driver.path.back()].pos);
        bool keep = false;
        if (driver.pickup >= 0)
            keep = remaining > 180;
        else if (holder == player) {
            float routeRemaining = distance(pos, nodes[driver.path[driver.next]].pos);
            for (size_t i = driver.next + 1; i < driver.path.size(); ++i)
                routeRemaining += distance(nodes[driver.path[i - 1]].pos, nodes[driver.path[i]].pos);
            keep = routeRemaining > 700;
        } else if (valid(holder))
            keep = remaining > 400 && (driver.routeAge < 1.5f ||
                                       distance(holder->car.Body->Centre.Pos, driver.routeTarget) < 600);
        else if (auto* star = FrGetActiveBattleStar())
            keep = remaining > 180 && distance(star->body.Centre.Pos, driver.routeTarget) < 180;
        if (keep) {
            if (driver.planQueued) {
                planQueue.erase(std::remove(planQueue.begin(), planQueue.end(), player->Slot),
                                planQueue.end());
                driver.planQueued = false;
            }
            ++stats.retainedRoutes;
            driver.plan = .35f;
            return;
        }
    }

    // Owner changes can invalidate every route in the same simulation frame.
    // Queue full graph searches fairly; local driving/target tracking continue.
    if (!driver.planQueued) {
        if (holder == player)
            planQueue.push_front(player->Slot);
        else
            planQueue.push_back(player->Slot);
        driver.planQueued = true;
    }
    while (!planQueue.empty()) {
        const int slot = planQueue.front();
        if (valid(&Players[slot]) && Players[slot].type == PLAYER_CPU && !Players[slot].RaceFinishTime &&
            drivers[slot].reverse <= 0)
            break;
        drivers[slot].planQueued = false;
        planQueue.pop_front();
    }
    if (planQueue.empty() || planQueue.front() != player->Slot || lastPlanFrame == FrameCount) {
        ++stats.deferredPlans;
        return;
    }
    planQueue.pop_front();
    driver.planQueued = false;
    lastPlanFrame = FrameCount;
    PlanTiming timing;
    driver.path.clear();
    driver.next = 0;
    driver.target = -1;
    driver.pickup = -1;
    driver.plan = 1.f + (player->Slot % 4) * .075f;
    ++stats.plans;
    int start = nearest(pos);
    if (start < 0)
        return;
    std::vector<float> dist;
    std::vector<int> parent;
    const auto& matrix = player->car.Body->Centre.WMatrix;
    const FrVector3 heading = {{matrix.m[LX], 0, matrix.m[LZ]}};
    RouteMetrics metrics;
    distances(start, dist, parent, driver.blockedTime > 0 ? driver.blockedNode : -1,
              holder == player ? &heading : nullptr, holder == player ? &metrics : nullptr);
    int goal = -1;
    if (valid(holder) && holder != player) {
        ++stats.chase;
        driver.target = holder->Slot;
        // Aim ahead of the carrier, but fall back to its actual position if the
        // prediction leaves the connected driving surface.
        FrVector3 target = intercept(player, holder);
        goal = nearest(target, nodes[start].component);
        if (goal < 0 || distance(nodes[goal].pos, target) > 250)
            goal = nearest(holder->car.Body->Centre.Pos, nodes[start].component);
    } else if (holder == player) {
        ++stats.flee;
        // Keep a useful escape route instead of changing direction at every
        // planning tick. Re-evaluate sooner when somebody blocks that exit.
        bool foundLoop = false;
        std::vector<std::pair<float, int>> candidates;
        for (int i = 0; i < int(nodes.size()); ++i) {
            if (dist[i] > 12000 || dist[i] < 3000 || distance(pos, nodes[i].pos) < 1600 ||
                nodes[i].roadWidth < 1)
                continue;
            float separation = 6000;
            for (FrPlayer* other = PLR_PlayerHead; other; other = other->next) {
                if (other == player || !valid(other))
                    continue;
                FrVector3 threat = other->car.Body->Centre.Pos;
                for (int axis : {X, Z})
                    threat.v[axis] += other->car.Body->Centre.Vel.v[axis] * .5f;
                separation = std::min(separation, distance(nodes[i].pos, threat));
            }
            const auto& heading = player->car.Body->Centre.WMatrix;
            const float ahead = (nodes[i].pos.v[X] - pos.v[X]) * heading.m[LX] +
                                (nodes[i].pos.v[Z] - pos.v[Z]) * heading.m[LZ];
            // Judge the first turn of the actual route, not just the direction
            // of an endpoint that may lie on the other side of a wall.
            const int exit = metrics.exit[i];
            const float ex = nodes[exit].pos.v[X] - pos.v[X];
            const float ez = nodes[exit].pos.v[Z] - pos.v[Z];
            const float alignment =
                (ex * heading.m[LX] + ez * heading.m[LZ]) / std::max(1.f, std::hypot(ex, ez));
            const float momentum =
                std::clamp(std::hypot(player->car.Body->Centre.Vel.v[X], player->car.Body->Centre.Vel.v[Z]),
                           300.f, 1500.f);
            const float routeLength = metrics.length[i], turnCost = metrics.turns[i];
            if (routeLength < 2800 || routeLength > 9000)
                continue;
            // Commit to long runs with few bends, rather than a nearby point
            // that is marginally farther from the pursuer right now.
            float score = separation * .6f + std::min(routeLength, 7000.f) * .28f - turnCost * 500.f +
                          ahead * .18f + alignment * momentum * .9f;
            // Keep a safe destination unless another exit is materially better.
            if (i == driver.escapeGoal && driver.blockedTime <= 0)
                score += 450;
            candidates.push_back({score, i});
        }
        std::sort(candidates.begin(), candidates.end(), std::greater<std::pair<float, int>>());
        std::vector<int> checked;
        for (const auto& candidate : candidates) {
            int i = candidate.second;
            // Sample distinct exits rather than spending the search budget on
            // dozens of adjacent cells representing the very same destination.
            bool adjacent = false;
            for (int previous : checked)
                adjacent |= distance(nodes[i].pos, nodes[previous].pos) < 500;
            if (adjacent)
                continue;
            checked.push_back(i);
            int approach = i;
            while (parent[approach] != -1 && distance(nodes[i].pos, nodes[approach].pos) < 1800)
                approach = parent[approach];
            // Exclude the actual outward road's middle, not the chord between
            // endpoints (which can lie inside a building on a curved road).
            int middle = i;
            float segmentLength = 0;
            bool broadOutward = true;
            for (int n = i; n != approach; n = parent[n]) {
                segmentLength += distance(nodes[n].pos, nodes[parent[n]].pos);
                broadOutward &= nodes[n].roadWidth >= 1;
            }
            float walked = 0;
            while (parent[middle] != -1 && walked < segmentLength * .5f) {
                walked += distance(nodes[middle].pos, nodes[parent[middle]].pos);
                middle = parent[middle];
            }
            if (broadOutward && hasEscapeLoop(i, approach, middle)) {
                goal = i;
                foundLoop = true;
                break;
            }
            // A carrier that starts on an isolated ledge must first leave it.
            if (goal < 0 && hasEscapeContinuation(i, approach))
                goal = i;
            if (checked.size() >= 24)
                break;
        }
        if (foundLoop)
            ++stats.escapeLoops;
        driver.escapeGoal = goal;
        driver.plan = 1.5f;
    } else {
        auto* star = FrGetActiveBattleStar();
        if (star)
            goal = nearest(star->body.Centre.Pos, nodes[start].component);
    }
    // Carriers keep their escape corridor; collect incidental pickups on it,
    // but never abandon it for a weapon. Other bots may take a small detour.
    // Only collect live, genuine lightning pickups. A small route detour is
    // worthwhile; abandoning a nearby carrier or fleeing into danger is not.
    float urgency = 10000;
    if (valid(holder) && holder != player)
        urgency = distance(pos, holder->car.Body->Centre.Pos);
    else if (holder == player)
        for (FrPlayer* other = PLR_PlayerHead; other; other = other->next)
            if (other != player && valid(other))
                urgency = std::min(urgency, distance(pos, other->car.Body->Centre.Pos));
    if (valid(holder) && holder != player && !player->PickupNum && !player->PickupCycleSpeed &&
        urgency > 2200) {
        float best = 1800;
        int pickupGoal = -1;
        for (int i = 0; i < MAX_PICKUPS; ++i) {
            const auto& pickup = PickupArray[i];
            if (pickup.Mode != PICKUP_STATE_ACTIVE || pickup.Clone || distance(pos, pickup.Pos) > 1800)
                continue;
            int n = nearest(pickup.Pos, nodes[start].component);
            if (n < 0 || (holder == player && nodes[n].roadWidth < 1) ||
                distance(nodes[n].pos, pickup.Pos) > 250 || dist[n] > 1800)
                continue;
            float detour = goal >= 0 ? dist[n] + distance(nodes[n].pos, nodes[goal].pos) - dist[goal] : 0;
            if (detour > 150 || (goal >= 0 && dist[n] >= dist[goal]))
                continue;
            const FrVector3& pickupPos = nodes[n].pos;
            if ((pickupPos.v[X] - pos.v[X]) * matrix.m[LX] + (pickupPos.v[Z] - pos.v[Z]) * matrix.m[LZ] < 0)
                continue;
            float score = dist[n] + std::max(0.f, detour);
            // Spread bots across pickups instead of all fighting for the same one.
            for (FrPlayer* other = PLR_PlayerHead; other; other = other->next)
                if (other != player && valid(other) && other->type == PLAYER_CPU &&
                    drivers[other->Slot].pickup == i)
                    score += 600;
            if (score < best) {
                best = score;
                pickupGoal = n;
                driver.pickup = i;
            }
        }
        if (pickupGoal >= 0) {
            goal = pickupGoal;
            ++stats.pickupPlans;
        }
    }
    if (goal < 0) {
        float best = 0;
        for (int i = 0; i < int(nodes.size()); ++i)
            if (dist[i] < (holder == player ? 5500.f : 1800.f) && dist[i] > best &&
                (holder != player || nodes[i].roadWidth >= 1)) {
                goal = i;
                best = dist[i];
            }
    }
    if (goal < 0 || dist[goal] > 1e20f)
        return;
    for (int n = goal; n != -1; n = parent[n])
        driver.path.push_back(n);
    std::reverse(driver.path.begin(), driver.path.end());
    if (driver.path.size() > 1)
        driver.next = 1;
    if (holder == player) {
        ++stats.fleeRoutes;
        for (size_t i = 1; i < driver.path.size(); ++i)
            stats.fleeRouteLength += distance(nodes[driver.path[i - 1]].pos, nodes[driver.path[i]].pos);
    }
    driver.routeAge = 0;
    driver.bestRemaining = 1e30f;
    driver.noProgress = driver.turnWithoutProgress = 0;
    driver.routeOwner = owner;
    driver.routeAttempt = driver.attempt;
    if (holder)
        driver.routeTarget = holder->car.Body->Centre.Pos;
    else if (auto* star = FrGetActiveBattleStar())
        driver.routeTarget = star->body.Centre.Pos;
}
void useWeapon(FrPlayer* player, Driver& driver, float dt) {
    driver.fire = std::max(0.f, driver.fire - dt);
    if (driver.fire > 0 && player->PickupNum < driver.ammunition)
        ++stats.weaponUses;
    driver.ammunition = player->PickupNum;
    bool armed = player->PickupNum > 0;
    if (armed && !driver.hadWeapon)
        ++stats.pickups;
    driver.hadWeapon = armed;
    if (!armed || driver.fire > 0 || player->PickupCycleSpeed || player->car.PowerTimer > 0)
        return;
    const auto& body = player->car.Body->Centre;
    bool front = false, behind = false, nearbyThreat = false;
    for (FrPlayer* other = PLR_PlayerHead; other; other = other->next) {
        if (other == player || !valid(other))
            continue;
        FrVector3 dest = other->car.Body->Centre.Pos;
        float range = distance(body.Pos, dest);
        if (range > 3000 || !clear(body.Pos, dest))
            continue;
        float facing = ((dest.v[X] - body.Pos.v[X]) * body.WMatrix.m[LX] +
                        (dest.v[Z] - body.Pos.v[Z]) * body.WMatrix.m[LZ]) /
                       std::max(1.f, range);
        nearbyThreat |= range < 550;
        behind |= facing < -.5f && range < 1100;
        // Offensive shots should help take the star, not randomly hit allies in pursuit.
        front |=
            facing > .85f && range > 250 && (!FoxObj || FoxObj->player == player || FoxObj->player == other);
    }
    bool fire = false;
    switch (player->PickupType) {
        case PICKUP_TYPE_FIREWORK:
        case PICKUP_TYPE_FIREWORKPACK:
            fire = front && player->PickupTarget &&
                   (!FoxObj || FoxObj->player == player || player->PickupTarget->player == FoxObj->player);
            break;
        case PICKUP_TYPE_SHOCKWAVE:
        case PICKUP_TYPE_WATERBOMB:
            fire = front;
            break;
        case PICKUP_TYPE_ELECTROPULSE:
            fire = nearbyThreat;
            break;
        case PICKUP_TYPE_OILSLICK:
        case PICKUP_TYPE_CHROMEBALL:
        case PICKUP_TYPE_CLONE:
            fire = behind;
            break;
        case PICKUP_TYPE_GLOBAL:
            fire = true;
            break;
        case PICKUP_TYPE_TURBO: {
            FrVector3 end = body.Pos, ground = body.Pos;
            ground.v[Y] += clearance;
            end.v[Y] += clearance;
            end.v[X] += body.WMatrix.m[LX] * 1400;
            end.v[Z] += body.WMatrix.m[LZ] * 1400;
            fire = driver.reverse <= 0 && std::abs(player->controls.dx) < 25 && corridor(ground, end, true);
            break;
        }
        default:
            break;
    }
    if (fire) {
        player->controls.digital |= CTRL_FIRE;
        driver.fire = .8f;
    }
}
} // namespace
bool FrIsBattleBot(FrPlayer* player) {
    return GameSettings.GameType == GAMETYPE_NETWORK_BATTLETAG && (FrSplitInput.racing || (fr_online::active() && fr_online::host())) &&
           player->type == PLAYER_CPU;
}
int FrGetBattleBotRoute(int slot, float* points, int capacity) {
    if (slot < 0 || slot >= MAX_NUM_PLAYERS || !FrIsBattleBot(&Players[slot]))
        return 0;
    const auto& d = drivers[slot];
    int count = 0;
    for (size_t i = d.next; i < d.path.size() && count < capacity; ++i) {
        const auto& p = nodes[d.path[i]].pos;
        for (int j = 0; j < 3; ++j)
            points[count * 3 + j] = p.v[j];
        ++count;
    }
    if (!count && d.hasAim && capacity > 0) {
        for (int j = 0; j < 3; ++j)
            points[j] = d.debugAim.v[j];
        count = 1;
    }
    return count;
}
void FrPrepareBattleBots() {
    nodes.clear();
    cells.clear();
    stats = {};
    lastOwner = -1;
    planQueue.clear();
    timingFrame = ~0UL;
    framePlanMs = 0;
    framePlanCount = 0;
    lastPlanFrame = ~0UL;
    for (auto& driver : drivers)
        driver = {};
    if (GameSettings.GameType != GAMETYPE_NETWORK_BATTLETAG || (!FrSplitInput.racing && (!fr_online::host() ||
        std::none_of(fr_online::members().begin(), fr_online::members().end(),
                     [](const fr_online::Member& member) { return member.bot; }))))
        return;
    if (fr_online::testing()) {
        verifyEscapeContinuation();
        verifyPlatformTransitions();
        verifyRouteThrottle();
        verifyEscapeLoops();
    }
    for (int i = 0; i < COL_NWorldCollPolys; ++i)
        addFloor(COL_WorldCollPoly[i]);
    for (int i = 0; i < COL_NInstanceCollPolys; ++i)
        addFloor(COL_InstanceCollPoly[i]);
    for (int i = 0; i < int(nodes.size()); ++i) {
        auto p = nodes[i].pos;
        int x = int(std::round(p.v[X] / spacing)), z = int(std::round(p.v[Z] / spacing));
        for (int dx = -1; dx <= 1; ++dx)
            for (int dz = -1; dz <= 1; ++dz) {
                if (!dx && !dz)
                    continue;
                auto found = cells.find(key(x + dx, z + dz));
                if (found == cells.end())
                    continue;
                for (int j : found->second) {
                    // Use the same slope limit as addFloor (.65 upward normal).
                    // The old .6 * spacing limit disconnected valid ramps and
                    // left elevated stars permanently outside the driving graph.
                    if (j <= i || std::abs(p.v[Y] - nodes[j].pos.v[Y]) >
                                      spacing * std::hypot(float(dx), float(dz)) * 1.16f)
                        continue;
                    if (corridor(p, nodes[j].pos, true)) {
                        nodes[i].links.push_back(j);
                        nodes[j].links.push_back(i);
                        ++stats.edges;
                    }
                }
            }
    }
    measureRoadWidth();
    int component = 0;
    for (int i = 0; i < int(nodes.size()); ++i)
        if (nodes[i].component < 0) {
            std::vector<int> pending{i};
            nodes[i].component = component;
            while (!pending.empty()) {
                int n = pending.back();
                pending.pop_back();
                for (int j : nodes[n].links)
                    if (nodes[j].component < 0) {
                        nodes[j].component = component;
                        pending.push_back(j);
                    }
            }
            ++component;
        }
    if (fr_online::testing() && std::getenv("FREEVOLT_TEST_BOT_DEBUG")) {
        FrDebugCommand("/botdebug paths 2", true);
        FrDebugCommand("/botdebug off", true);
        FrDebugCommand("/botdebug on", true);
    }
    if (fr_online::testing())
        if (OBJECT* star = FrGetActiveBattleStar()) {
            int closest = nearest(star->body.Centre.Pos);
            fprintf(stderr, "Battle active star: %.0f %.0f %.0f, node %d component %d\n",
                    star->body.Centre.Pos.v[X], star->body.Centre.Pos.v[Y], star->body.Centre.Pos.v[Z],
                    closest, closest >= 0 ? nodes[closest].component : -1);
        }
    stats.nodes = unsigned(nodes.size());
    fprintf(stderr, "Battle navigation: %u surface samples, %u links, %d components (no authored nodes)\n",
            stats.nodes, stats.edges, component);
}
FrBattleBotStats FrGetBattleBotStats() {
    if (fr_online::testing())
        for (FrPlayer* p = PLR_PlayerHead; p; p = p->next)
            if (FrIsBattleBot(p)) {
                const auto& d = drivers[p->Slot];
                const FrVector3 pos = p->car.Body->Centre.Pos;
                int n = nearest(pos);
                fprintf(stderr,
                        "Bot %ld pos %.0f %.0f %.0f node %d component %d aim %.0f %.0f %.0f path %zu/%zu\n",
                        p->Slot, pos.v[X], pos.v[Y], pos.v[Z], n, n >= 0 ? nodes[n].component : -1,
                        d.debugAim.v[X], d.debugAim.v[Y], d.debugAim.v[Z], d.next, d.path.size());
            }
    return stats;
}
bool FrControlBattleBot(FrPlayer* player) {
    // Clients receive these cars from the host; never run the legacy node AI there.
    if (GameSettings.GameType == GAMETYPE_NETWORK_BATTLETAG && fr_online::active() && !fr_online::host() &&
        player->type == PLAYER_CPU)
        return true;
    if (!FrIsBattleBot(player))
        return false;
    auto& control = player->controls;
    control.dx = control.dy = control.digital = 0;
    if (player->Slot < 0 || player->Slot >= MAX_NUM_PLAYERS || !valid(player) || player->RaceFinishTime ||
        !AllPlayersReady || !fr_online::simulate())
        return true;
    auto& driver = drivers[player->Slot];
    float dt = std::clamp(float(TimeStep), 0.f, .1f);
    int owner = FoxObj && FoxObj->player ? FoxObj->player->Slot : -1;
    if (owner != lastOwner) {
        if (owner >= 0 && lastOwner >= 0 && Players[owner].type == PLAYER_CPU) {
            ++stats.transfers;
            if (Players[lastOwner].type != PLAYER_CPU)
                ++stats.humanSteals;
            if (Players[lastOwner].RaceFinishTime)
                ++stats.finishedCarrierSteals;
        }
        lastOwner = owner;
    }
    driver.plan -= dt;
    driver.routeAge += dt;
    // Repositioning/resetting a car invalidates its old corridor immediately.
    if (driver.tracked && distance(player->car.Body->Centre.Pos, driver.lastPosition) > 600) {
        driver.routeOwner = -2;
        driver.plan = 0;
    }
    driver.blockedTime -= dt;
    if (driver.pickup >= 0 && (PickupArray[driver.pickup].Mode != PICKUP_STATE_ACTIVE || player->PickupNum ||
                               player->PickupCycleSpeed)) {
        driver.pickup = -1;
        driver.routeOwner = -2;
        driver.plan = 0;
    }
    if (driver.owner != owner) {
        if (driver.planQueued) {
            planQueue.erase(std::remove(planQueue.begin(), planQueue.end(), player->Slot), planQueue.end());
            driver.planQueued = false;
        }
        driver.owner = owner;
        // This cheap update is immediate even if the graph search is queued.
        driver.target = owner >= 0 && owner != player->Slot ? owner : -1;
        driver.pickup = -1;
        driver.escapeGoal = -1;
        driver.plan = 0;
    }

    if (driver.plan <= 0 && driver.reverse <= 0)
        plan(player, driver);
    auto& body = player->car.Body->Centre;
    FrVector3 pos = body.Pos;
    float speed = std::hypot(body.Vel.v[X], body.Vel.v[Z]);
    stats.driveSeconds += dt;
    if (speed < 250)
        stats.slowSeconds += dt;
    if (driver.tracked) {
        float travel = distance(pos, driver.lastPosition);
        if (travel < 500) {
            if (owner >= 0 && owner != player->Slot)
                stats.chaseTravel += travel;
            else if (owner >= 0)
                stats.fleeTravel += travel;
        }
    }
    driver.lastPosition = pos;
    driver.tracked = true;
    if (player->car.NWheelFloorContacts == 0) {
        driver.flip += dt;
        if (driver.flip > 2) {
            control.digital |= CTRL_RESET;
            driver.flip = 0;
        }
    } else
        driver.flip = 0;
    if (driver.reverse > 0) {
        stats.reverseSeconds += dt;
        driver.reverse -= dt;
        control.dy = CTRL_RANGE_MAX;
        control.dx = driver.reverseSteer * CTRL_RANGE_MAX;
        driver.throttleInput = control.dy;
        driver.plan = 0;
        return true;
    }
    if (distance(pos, driver.previous) < 50) {
        driver.stuck += dt;
        if (driver.stuck > 1.1f) {
            driver.stuck = 0;
            driver.reverse = .75f;
            driver.reverseSteer = driver.steering > .05f    ? -1
                                  : driver.steering < -.05f ? 1
                                                            : (driver.attempt % 2 ? 1 : -1);
            if (!driver.path.empty()) {
                driver.blockedNode = driver.path[driver.next];
                driver.blockedTime = 5.f;
            }
            ++driver.attempt;
            ++stats.recoveries;
            return true;
        }
    } else {
        driver.stuck = 0;
        driver.previous = pos;
    }
    if (driver.path.empty())
        return true;
    while (driver.next + 1 < driver.path.size() &&
           distance(pos, nodes[driver.path[driver.next]].pos) < spacing * .85f)
        ++driver.next;
    // Advance by actual progress along the route, including rounded corners.
    FrVector3 routeGround = pos;
    routeGround.v[Y] += clearance;
    float closest = distance(pos, nodes[driver.path[driver.next]].pos);
    size_t reached = driver.next;
    for (size_t i = driver.next + 1, end = std::min(driver.path.size(), driver.next + 13); i < end; ++i) {
        float gap = distance(pos, nodes[driver.path[i]].pos);
        if (gap < closest && corridor(routeGround, nodes[driver.path[i]].pos, true)) {
            reached = i;
            closest = gap;
        }
    }
    driver.next = reached;
    while (driver.next + 1 < driver.path.size()) {
        const FrVector3& point = nodes[driver.path[driver.next]].pos;
        const FrVector3& next = nodes[driver.path[driver.next + 1]].pos;
        float passed = (pos.v[X] - point.v[X]) * (next.v[X] - point.v[X]) +
                       (pos.v[Z] - point.v[Z]) * (next.v[Z] - point.v[Z]);
        if (passed <= 0 || !corridor(routeGround, next, true))
            break;
        ++driver.next;
    }
    // Distinguish a useful long escape circuit from orbiting a waypoint:
    // only recover after sustained turning with no progress along the route.
    float remaining = distance(pos, nodes[driver.path[driver.next]].pos);
    for (size_t i = driver.next + 1; i < driver.path.size(); ++i)
        remaining += distance(nodes[driver.path[i - 1]].pos, nodes[driver.path[i]].pos);
    if (owner == player->Slot && remaining < 700.f)
        driver.plan = 0;
    const float currentHeading = std::atan2(body.WMatrix.m[LX], body.WMatrix.m[LZ]);
    if (remaining < driver.bestRemaining - 100.f) {
        driver.bestRemaining = remaining;
        driver.noProgress = driver.turnWithoutProgress = 0;
    } else {
        driver.noProgress += dt;
        if (driver.headingTracked)
            driver.turnWithoutProgress +=
                std::abs(std::remainder(currentHeading - driver.previousHeading, 6.2831853f));
    }
    driver.previousHeading = currentHeading;
    driver.headingTracked = true;
    if (driver.noProgress > 1.5f && driver.turnWithoutProgress > 3.5f && speed > 200.f) {
        ++driver.attempt;
        driver.plan = 0;
        driver.noProgress = driver.turnWithoutProgress = 0;
        ++stats.orbitRecoveries;
    }
    // Advance a continuous look-ahead point along the polyline. Selecting the
    // farthest visible grid vertex made steering jump whenever a vertex became
    // visible, or the next index changed at a bend.
    const bool fleeing = owner == player->Slot;
    const float aimHorizon =
        fleeing ? std::clamp(speed * 1.1f, 1600.f, 2800.f) : std::clamp(speed * .85f, 900.f, 1800.f);
    FrVector3 aim = nodes[driver.path[driver.next]].pos;
    float walked = distance(pos, aim);
    for (size_t i = driver.next + 1; i < driver.path.size() && walked < aimHorizon; ++i) {
        const FrVector3& previous = nodes[driver.path[i - 1]].pos;
        const FrVector3& next = nodes[driver.path[i]].pos;
        const float segment = distance(previous, next);
        const float fraction = std::min(1.f, (aimHorizon - walked) / std::max(1.f, segment));
        FrVector3 candidate;
        for (int axis : {X, Y, Z})
            candidate.v[axis] = previous.v[axis] + (next.v[axis] - previous.v[axis]) * fraction;
        if (!corridor(routeGround, candidate, true))
            break;
        aim = candidate;
        walked += segment;
    }
    if (driver.pickup >= 0) {
        FrVector3 dest = PickupArray[driver.pickup].Pos, ground = pos;
        dest.v[Y] += clearance;
        ground.v[Y] += clearance;
        if (std::abs(PickupArray[driver.pickup].Pos.v[Y] - pos.v[Y]) < 120 && distance(pos, dest) < 1000 &&
            followSurface(dest) && corridor(ground, dest, true))
            aim = dest;
    }
    if (driver.target >= 0 && driver.pickup < 0) {
        auto* target = &Players[driver.target];
        if (valid(target)) {
            FrVector3 dest = target->car.Body->Centre.Pos;
            if (distance(pos, dest) < 2400) {
                FrVector3 ground = pos;
                ground.v[Y] += clearance;
                dest.v[Y] += clearance;
                if (corridor(ground, dest, true)) {
                    aim = dest;
                    FrVector3 predicted = intercept(player, target);
                    predicted.v[Y] += clearance;
                    if (corridor(ground, predicted, true))
                        aim = predicted;
                }
            }
        }
    }
    if (!FoxObj && driver.pickup < 0) {
        // Finish at the pickup itself, not merely at the nearest grid sample.
        if (auto* star = FrGetActiveBattleStar()) {
            FrVector3 dest = star->body.Centre.Pos, ground = pos;
            dest.v[Y] += clearance;
            ground.v[Y] += clearance;
            if (std::abs(star->body.Centre.Pos.v[Y] - pos.v[Y]) < 120 && distance(pos, dest) < 900 &&
                followSurface(dest) && corridor(ground, dest, true))
                aim = dest;
        }
    }
    // Pass slower cars instead of braking behind them. Never dodge the carrier:
    // contact with that car is exactly what an attacker is trying to achieve.
    FrVector3 ground = pos;
    ground.v[Y] += clearance;
    driver.passingTime = std::max(0.f, driver.passingTime - dt);
    for (FrPlayer* other = PLR_PlayerHead; other; other = other->next) {
        if (other == player || !valid(other) || other->Slot == driver.target)
            continue;
        FrVector3 delta{};
        for (int axis : {X, Z})
            delta.v[axis] = other->car.Body->Centre.Pos.v[axis] - pos.v[axis] +
                            (other->car.Body->Centre.Vel.v[axis] - body.Vel.v[axis]) * .15f;
        float ahead = delta.v[X] * body.WMatrix.m[LX] + delta.v[Z] * body.WMatrix.m[LZ];
        float side = delta.v[X] * body.WMatrix.m[RX] + delta.v[Z] * body.WMatrix.m[RZ];
        if (ahead > 0 && ahead < std::clamp(speed * .25f, 180.f, 550.f) && std::abs(side) < 110 &&
            std::abs(other->car.Body->Centre.Pos.v[Y] - pos.v[Y]) < 100) {
            FrVector3 passing = aim;
            // Keep the passing side while the cars overlap instead of
            // switching left/right whenever their lateral centres cross.
            if (driver.passingSlot != other->Slot || driver.passingTime <= 0) {
                driver.passingSlot = other->Slot;
                driver.passingSide = side > 0 ? -180.f : 180.f;
            }
            driver.passingTime = .7f;
            const float offset = driver.passingSide;
            passing.v[X] += body.WMatrix.m[RX] * offset;
            passing.v[Z] += body.WMatrix.m[RZ] * offset;
            if (corridor(ground, passing, true))
                aim = passing;
            break;
        }
    }
    driver.debugAim = aim;
    driver.hasAim = true;
    float dx = aim.v[X] - pos.v[X], dz = aim.v[Z] - pos.v[Z];
    float forward = dx * body.WMatrix.m[LX] + dz * body.WMatrix.m[LZ];
    float side = dx * body.WMatrix.m[RX] + dz * body.WMatrix.m[RZ];
    float angle = std::atan2(side, forward);
    const bool chasing = driver.target >= 0 && driver.pickup < 0 && valid(&Players[driver.target]);
    const float topSpeed = std::max(1200.f, float(player->car.TopSpeed)) * (chasing ? 1.12f : 1.f);
    // Pure-pursuit curvature distinguishes a fast, broad bend from a hairpin.
    // Heading error alone used to brake even on a clear sweeping turn.
    const float aimDistance = std::max(100.f, std::hypot(dx, dz));
    const float curvature = 2.f * side / (aimDistance * aimDistance);
    float desired = std::min(topSpeed, std::sqrt(3400.f / std::max(.0001f, std::abs(curvature))));
    if (forward < 0)
        desired = std::min(desired, 700.f);
    // Pursuit owns the steering. Avoidance may override it only when a real
    // obstacle blocks the car, rather than optimizing an imaginary future arc.
    const float wheelbase =
        std::max(30.f, std::abs(player->car.WheelOffset[FL].v[Z] - player->car.WheelOffset[BL].v[Z]));
    const float fullLock = std::max(.1f, std::abs(float(player->car.Wheel[FL].SteerRatio)));
    const float speedCompensation = 1.f + speed * speed / 1000000.f;
    float steering = std::clamp(std::atan(wheelbase * curvature) * speedCompensation / fullLock, -1.f, 1.f);
    if (forward < 0)
        steering = side >= 0 ? 1.f : -1.f;
    // A wall beyond the next turn is not an obstacle on the current segment.
    // See beyond the current waypoint: the car still has forward momentum
    // when the route turns, even if the next waypoint is already very close.
    const float look = std::clamp(speed * .5f + speed * speed / 4400.f, 320.f, 1800.f);
    auto probe = [&](float turn) {
        const float fx = body.WMatrix.m[LX] * std::cos(turn) + body.WMatrix.m[RX] * std::sin(turn);
        const float fz = body.WMatrix.m[LZ] * std::cos(turn) + body.WMatrix.m[RZ] * std::sin(turn);
        float fraction = 1;
        for (int lane = -1; lane <= 1; ++lane) {
            FrVector3 begin = pos, end;
            begin.v[X] -= fz * radius * 1.15f * lane;
            begin.v[Z] += fx * radius * 1.15f * lane;
            end = begin;
            end.v[X] += fx * look;
            end.v[Z] += fz * look;
            float hit = 1;
            PLANE* plane = nullptr;
            LineOfSightDist(&begin, &end, &hit, &plane);
            // A drivable ramp is not a wall to reverse away from.
            if (!plane || plane->v[Y] > -.65f)
                fraction = std::min(fraction, hit);
        }
        return fraction;
    };
    const float ahead = probe(0);
    const float intended = probe(std::clamp(angle, -1.2f, 1.2f));
    // A clear route owns the steering. Only imminent geometry may override it.
    const bool avoiding =
        (ahead < .995f && ahead * look < std::max(240.f, speed * .5f + speed * speed / 7000.f)) ||
        (intended < .995f && intended * look < std::min(aimDistance, speed * .4f + 160.f));
    FrVector3 assistAim = aim;
    bool safeExit = !avoiding;
    if (avoiding) {
        float best = -10000;
        float chosenClearance = 0;
        // Try the actual route bearing first. Quantized side rays must not
        // replace a valid turn with alternating oversteer/understeer commands.
        for (int direction = -6; direction <= 5; ++direction) {
            const bool routeExit = direction == -6;
            const float turn = routeExit ? std::clamp(angle, -1.5f, 1.5f) : direction * .3f;
            const float open = probe(turn);
            FrVector3 exit = ground;
            const float reach = std::max(80.f, look * open - 65.f);
            exit.v[X] += (body.WMatrix.m[LX] * std::cos(turn) + body.WMatrix.m[RX] * std::sin(turn)) * reach;
            exit.v[Z] += (body.WMatrix.m[LZ] * std::cos(turn) + body.WMatrix.m[RZ] * std::sin(turn)) * reach;
            if (!followSurface(exit) || !corridor(ground, exit, true))
                continue;
            const float alignment = std::cos(angle - turn);
            const float score = open + alignment * 2.5f - std::abs(turn) * .2f;
            if (score > best) {
                best = score;
                // Use the same curvature controller for route and avoidance.
                // A second heading-error controller fought the yaw assistance.
                const float exitCurvature = 2.f * std::sin(turn) / std::max(220.f, reach);
                steering = std::clamp(std::atan(wheelbase * exitCurvature) * speedCompensation / fullLock,
                                      -1.f, 1.f);
                chosenClearance = open;
                assistAim = exit;
                safeExit = true;
                // This already follows the route with sufficient stopping room.
                // Search other directions only if that corridor is obstructed.
                if (routeExit && (open >= .995f || open * look > speed * .4f + 160.f))
                    break;
            }
        }
        if (best == -10000) {
            // Keep following the graph route; an unverified side ray must not
            // cancel a known route just because its endpoint is between samples.
            chosenClearance = std::min(ahead, intended);
        }
        // Brake for the obstacle ahead, but keep moving through the chosen exit.
        const float freeDistance = chosenClearance * look;
        if (freeDistance < speed * .28f + 80.f)
            desired = std::min(desired, std::sqrt(6800.f * std::max(0.f, freeDistance - 65.f)));
        if (ahead * look < 90 && speed < 180 && chosenClearance < .5f) {
            driver.reverse = .65f;
            driver.reverseSteer = side >= 0 ? -1 : 1;
            driver.plan = 0;
            if (!driver.path.empty()) {
                driver.blockedNode = driver.path[driver.next];
                driver.blockedTime = 5.f;
            }
            ++driver.attempt;
        }
    }
    // Battle Tag bots get bounded traction/yaw assistance on verified ground.
    // Correct velocities, never positions or orientation matrices: the physics
    // integrator still owns collisions, gravity and the car's visible rotation.
    auto& rigid = *player->car.Body;
    if (driver.reverse <= 0 && player->car.NWheelFloorContacts >= 2 && !rigid.Banged &&
        rigid.NWorldContacts == 0 && rigid.NOtherContacts == 0 && speed > 80.f && body.WMatrix.m[UY] > .65f) {
        // Tire steering alone cannot remove momentum toward a wall. Slow it
        // before impact; never accelerate along an unverified trajectory.
        const float velocityAngle = std::remainder(std::atan2(body.Vel.v[X], body.Vel.v[Z]) -
                                                       std::atan2(body.WMatrix.m[LX], body.WMatrix.m[LZ]),
                                                   6.2831853f);
        const float travelHit = probe(velocityAngle);
        // A clear finite probe is not a wall at the probe's endpoint.
        const float safeSpeed = wallSpeedLimit(travelHit, look, topSpeed);
        float assistedSpeed = speed;
        if (speed > safeSpeed) {
            assistedSpeed = std::max(safeSpeed, speed - 3200.f * dt);
            body.Vel.v[X] *= assistedSpeed / speed;
            body.Vel.v[Z] *= assistedSpeed / speed;
            desired = std::min(desired, safeSpeed);
            stats.wallBrakeSeconds += dt;
        }
        if (safeExit && corridor(ground, assistAim, true)) {
            const float assistDx = assistAim.v[X] - pos.v[X], assistDz = assistAim.v[Z] - pos.v[Z];
            const float assistAngle =
                std::atan2(assistDx * body.WMatrix.m[RX] + assistDz * body.WMatrix.m[RZ],
                           assistDx * body.WMatrix.m[LX] + assistDz * body.WMatrix.m[LZ]);
            const float heading = std::atan2(body.WMatrix.m[LX], body.WMatrix.m[LZ]);
            const float velocityHeading = std::atan2(body.Vel.v[X], body.Vel.v[Z]);
            // Match yaw to the route's curvature, not a fixed multiple of
            // heading error that over-rotates on long, shallow bends.
            const float assistDistance = std::max(220.f, std::hypot(assistDx, assistDz));
            const float routeCurvature = 2.f * std::sin(assistAngle) / assistDistance;
            const float targetYaw =
                std::clamp(std::abs(assistAngle) > 1.5f ? assistAngle * 1.8f : assistedSpeed * routeCurvature,
                           -2.6f, 2.6f);
            rigid.AngVel.v[Y] += std::clamp((targetYaw - rigid.AngVel.v[Y]) * (1.f - std::exp(-14.f * dt)),
                                            -16.f * dt, 16.f * dt);
            // Strong arcade grip: velocity follows the nose as it turns,
            // rather than aiming forty degrees sideways ahead of the chassis.
            const float assistedHeading = heading + targetYaw * dt;
            const float slip = std::remainder(assistedHeading - velocityHeading, 6.2831853f);
            if (std::abs(slip) > .45f)
                stats.driftSeconds += dt;
            const float turn = std::clamp(slip * (1.f - std::exp(-16.f * dt)), -5.f * dt, 5.f * dt);
            // Tight turn / target behind: remove excess momentum instead of
            // circling it at speed. This does not switch to reverse gear.
            const float gripSpeed =
                std::abs(assistAngle) > 1.5f
                    ? 450.f
                    : std::min(desired, std::sqrt(4200.f / std::max(.0001f, std::abs(routeCurvature))));
            if (assistedSpeed > gripSpeed) {
                assistedSpeed = std::max(gripSpeed, assistedSpeed - 4000.f * dt);
                body.Vel.v[X] = std::sin(velocityHeading) * assistedSpeed;
                body.Vel.v[Z] = std::cos(velocityHeading) * assistedSpeed;
                desired = std::min(desired, gripSpeed);
            }
            const float nextHeading = velocityHeading + turn;
            FrVector3 projected = ground;
            const float reach = std::clamp(assistedSpeed * .4f, 160.f, 650.f);
            projected.v[X] += std::sin(nextHeading) * reach;
            projected.v[Z] += std::cos(nextHeading) * reach;
            if (followSurface(projected) && corridor(ground, projected, true)) {
                // Limited catch-up on clear straights only; no teleportation,
                // vertical correction, or boost into a corner / the carrier's rear.
                if (chasing && !avoiding && std::abs(assistAngle) < .25f &&
                    distance(pos, Players[driver.target].car.Body->Centre.Pos) > 700 &&
                    assistedSpeed < desired && safeSpeed > assistedSpeed + 100.f) {
                    assistedSpeed = std::min({desired, safeSpeed, assistedSpeed + 500.f * dt});
                    stats.chaseBoostSeconds += dt;
                }
                body.Vel.v[X] = std::sin(nextHeading) * assistedSpeed;
                body.Vel.v[Z] = std::cos(nextHeading) * assistedSpeed;
                if (avoiding)
                    stats.cornerAssistSeconds += dt;
                stats.assistSeconds += dt;
            }
        }
    }
    // The car's own steering servo already limits wheel movement. A second
    // input slew limiter delayed countersteering and produced circles.
    driver.steering = steering;
    // CON_LocalCarControl cubes CPU input. Invert that curve so half-lock
    // actually means half-lock, rather than one eighth of the intended turn.
    control.dx = int(std::cbrt(steering) * CTRL_RANGE_MAX);
    const float forwardSpeed = body.Vel.v[X] * body.WMatrix.m[LX] + body.Vel.v[Z] * body.WMatrix.m[LZ];
    control.dy = routeThrottle(forwardSpeed, desired, driver.throttleInput);
    driver.throttleInput = control.dy;
    if (control.dy > 0)
        stats.brakeSeconds += dt;
    useWeapon(player, driver, dt);
    return true;
}

// Integration-test setup: put the human star carrier outside transfer range. All subsequent
// movement and transfers use the normal bot controller and Battle Tag rules.
void FrPlaceBattleBotTest(FrPlayer* player) {
    int start = nearest(player->car.Body->Centre.Pos);
    if (start < 0)
        throw std::runtime_error("No bot navigation near spawn");
    std::vector<float> dist;
    std::vector<int> parent;
    distances(start, dist, parent);
    int chosen = -1;
    float best = std::numeric_limits<float>::max();
    for (int i = 0; i < int(nodes.size()); ++i) {
        if (dist[i] < 1500 || dist[i] > 3500 || nodes[i].links.size() < 3)
            continue;
        bool separated = true;
        for (FrPlayer* other = PLR_PlayerHead; other; other = other->next)
            if (other != player && valid(other) && distance(nodes[i].pos, other->car.Body->Centre.Pos) < 1100)
                separated = false;
        if (!separated)
            continue;
        float score = std::abs(dist[i] - 2200);
        if (score < best) {
            best = score;
            chosen = i;
        }
    }
    if (chosen < 0)
        throw std::runtime_error("No separated Battle Tag chase fixture");
    FrVector3 pos = nodes[chosen].pos, aim = nodes[parent[chosen]].pos;
    pos.v[Y] -= clearance;
    aim.v[Y] -= clearance;
    FrMatrix3 facing;
    BuildLookMatrixForward(&pos, &aim, &facing);
    SetCarPos(&player->car, &pos, &facing);
    SetVec(&player->car.Body->Centre.Vel, 0, 0, 0);
    drivers[player->Slot] = {};
    lastOwner = player->Slot; // The test's initial assignment is not a successful AI transfer.
    stats.transfers = stats.humanSteals = 0;
    stats.chaseTravel = stats.fleeTravel = 0;
    fprintf(stderr, "Battle chase fixture: human %ld, %.0f-unit navigation route\n", player->Slot,
            dist[chosen]);
}

void FrSetBattleBotDebug(int mode, int slot) {
    debugMode = mode;
    debugSlot = slot;
    printf("Bot debug: %s, slot %d (-1 = all). Cyan = navigation, orange = flee, red = chase, yellow = star, "
           "green = steering target, purple = recovery.\n",
           mode ? "ON" : "OFF", slot);
    if (mode && !fr_online::host())
        puts("Bot decisions are available on the host; clients only receive car motion.");
}
void FrDrawBattleBotDebug() {
    if (!debugMode || !fr_online::racing() || !fr_online::host() ||
        GameSettings.GameType != GAMETYPE_NETWORK_BATTLETAG || !CAM_MainCamera || GameSettings.Paws)
        return;
    const bool savedUi = FrIsUiRendering();
    FrSetUiRendering(0);
    auto saved = fr::canvasState();
    auto& state = fr::canvasState();
    state.texture = nullptr;
    state.blend = true;
    state.depthTest = false;
    state.depthWrite = false;
    state.fog = false;
    state.alphaTest = false;
    state.alphaModulate = false;
    state.source = fr::SourceAlpha;
    state.destination = fr::InverseSourceAlpha;
    std::vector<fr::ScreenVertex> vertices;
    auto project = [](FrVector3 point, fr::ScreenVertex& v) {
        FrVector3 view;
        RotTransVector(&ViewMatrixScaled, &ViewTransScaled, &point, &view);
        if (view.v[Z] < 12)
            return false;
        RotTransPersVector(&ViewMatrixScaled, &ViewTransScaled, &point, &v.sx);
        v.sz = .5f;
        v.rhw = 1;
        return std::isfinite(v.sx) && std::isfinite(v.sy);
    };
    auto line = [&](FrVector3 a, FrVector3 b, unsigned color) {
        fr::ScreenVertex va{}, vb{};
        a.v[Y] -= 8;
        b.v[Y] -= 8;
        if (!project(a, va) || !project(b, vb))
            return;
        if ((va.sx < 0 && vb.sx < 0) || (va.sx > 640 && vb.sx > 640) || (va.sy < 0 && vb.sy < 0) ||
            (va.sy > 480 && vb.sy > 480))
            return;
        va.color = vb.color = color;
        vertices.push_back(va);
        vertices.push_back(vb);
    };
    if (debugMode & 1)
        for (int i = 0; i < int(nodes.size()); ++i) {
            if (distance(nodes[i].pos, CAM_MainCamera->WPos) > 3500)
                continue;
            for (int j : nodes[i].links)
                if (j > i && vertices.size() < 60000)
                    line(nodes[i].pos, nodes[j].pos, 0x6030cfff);
        }
    if (debugMode & 2)
        for (FrPlayer* player = PLR_PlayerHead; player; player = player->next) {
            if (!FrIsBattleBot(player) || player->Slot < 0 || player->Slot >= MAX_NUM_PLAYERS ||
                (debugSlot >= 0 && player->Slot != debugSlot))
                continue;
            const auto& d = drivers[player->Slot];
            unsigned color = d.reverse > 0                        ? 0xffff40ff
                             : FoxObj && FoxObj->player == player ? 0xffffa030
                             : d.target >= 0                      ? 0xffff4040
                                                                  : 0xffffff30;
            FrVector3 previous = player->car.Body->Centre.Pos;
            for (size_t i = d.next; i < d.path.size(); ++i) {
                line(previous, nodes[d.path[i]].pos, color);
                previous = nodes[d.path[i]].pos;
            }
            if (d.hasAim) {
                line(player->car.Body->Centre.Pos, d.debugAim, 0xff40ff40);
                FrVector3 a = d.debugAim, b = a;
                a.v[X] -= 40;
                b.v[X] += 40;
                line(a, b, 0xff40ff40);
                a = b = d.debugAim;
                a.v[Z] -= 40;
                b.v[Z] += 40;
                line(a, b, 0xff40ff40);
            }
        }
    if (OBJECT* star = FrGetActiveBattleStar()) {
        FrVector3 a = star->body.Centre.Pos, b = a;
        b.v[Y] -= 250;
        line(a, b, 0xffffff00);
    }
    if (!vertices.empty())
        fr::drawScreen(fr::Primitive::Lines, vertices.data(), unsigned(vertices.size()));
    FrSetUiRendering(1);
    BeginTextState();
    const float sx = g_pFont->m_fXScaleFactor, sy = g_pFont->m_fYScaleFactor;
    g_pFont->SetScaleFactors(.55f, .55f);
    g_pFont->DrawText(10, 65, 0xff60dfff, L"BOT DEBUG: cyan mesh | green aim | red chase | orange flee");
    float y = 80;
    if (debugMode & 2)
        for (FrPlayer* player = PLR_PlayerHead; player; player = player->next) {
            if (!FrIsBattleBot(player) || player->Slot < 0 || player->Slot >= MAX_NUM_PLAYERS ||
                (debugSlot >= 0 && player->Slot != debugSlot))
                continue;
            const auto& d = drivers[player->Slot];
            FrVector3 labelPos = player->car.Body->Centre.Pos;
            labelPos.v[Y] -= 100;
            fr::ScreenVertex labelVertex{};
            if (project(labelPos, labelVertex) && labelVertex.sx > 5 && labelVertex.sx < 620 &&
                labelVertex.sy > 5 && labelVertex.sy < 465) {
                std::wstring id = L"[" + std::to_wstring(player->Slot) + L"]";
                FrSetUiRendering(0);
                g_pFont->DrawText(labelVertex.sx, labelVertex.sy, 0xffffff40, id.c_str());
                FrSetUiRendering(1);
            }
            const char* action = player->RaceFinishTime               ? "FINISHED"
                                 : d.reverse > 0                      ? "RECOVER"
                                 : FoxObj && FoxObj->player == player ? "FLEE"
                                 : d.pickup >= 0                      ? "PICKUP"
                                 : d.target >= 0                      ? "CHASE"
                                                                      : "STAR";
            char buffer[200];
            snprintf(buffer, sizeof(buffer), "[%ld] %.24s: %s target=%d speed=%.0f %s path=%zu/%zu",
                     player->Slot, player->PlayerName, action, d.target,
                     std::hypot(player->car.Body->Centre.Vel.v[X], player->car.Body->Centre.Vel.v[Z]),
                     d.throttleInput > 0   ? "BRAKE"
                     : d.throttleInput < 0 ? "GAS"
                                           : "COAST",
                     d.next, d.path.size());
            std::string text(buffer);
            std::wstring wide(text.begin(), text.end());
            g_pFont->DrawText(10, y, 0xffffffff, wide.c_str());
            y += 14;
        }
    g_pFont->SetScaleFactors(sx, sy);
    fr::canvasState() = saved;
    FrSetUiRendering(savedUi);
}
