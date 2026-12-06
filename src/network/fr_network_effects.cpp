// Explicit visual state for the original weapon constructors/renderers.
// The host owns weapon creation/state; peers run their local physical effects.
#include "network/fr_network_effects.h"
#include "system/fr_system_engine_headers.h"
#undef bool
namespace fr_online {
bool replicatedEffect(int t) {
    switch (t) {
        case OBJECT_TYPE_SHOCKWAVE:
        case OBJECT_TYPE_FIREWORK:
        case OBJECT_TYPE_PUTTYBOMB:
        case OBJECT_TYPE_WATERBOMB:
        case OBJECT_TYPE_ELECTROPULSE:
        case OBJECT_TYPE_OILSLICK:
        case OBJECT_TYPE_CHROMEBALL:
        case OBJECT_TYPE_TURBO:
        case OBJECT_TYPE_ELECTROZAPPED:
        case OBJECT_TYPE_BOMBGLOW:
            return true;
        default:
            return false;
    }
}
std::vector<float> readEffectState(OBJECT* o) {
    std::vector<float> v;
    auto f = [&](float x) { v.push_back(x); };
    auto vec = [&](FrVector3 p) {
        for (float x : p.v)
            f(x);
    };
    switch (o->Type) {
        case OBJECT_TYPE_SHOCKWAVE: {
            auto& s = *static_cast<SHOCKWAVE_OBJ*>(o->Data);
            f(s.Age);
            f(s.Reach);
            vec(s.OldPos);
            break;
        }
        case OBJECT_TYPE_FIREWORK: {
            auto& s = *static_cast<FIREWORK_OBJ*>(o->Data);
            f(s.Age);
            f(float(s.Exploded));
            break;
        }
        case OBJECT_TYPE_WATERBOMB: {
            auto& s = *static_cast<WATERBOMB_OBJ*>(o->Data);
            f(s.Age);
            f(s.BangTol);
            f(s.ScalarHoriz);
            f(s.ScalarVert);
            break;
        }
        case OBJECT_TYPE_OILSLICK: {
            auto& s = *static_cast<OILSLICK_OBJ*>(o->Data);
            f(float(s.Mode));
            f(s.Age);
            f(s.LandHeight);
            f(s.Mode ? s.Size : 0);
            f(s.MaxSize);
            f(s.Mode ? s.Ymin : 0);
            f(s.Mode ? s.Ymax : 0);
            for (int i = 0; i < 4; ++i)
                vec(s.Mode ? s.Pos[i] : o->body.Centre.Pos);
            break;
        }
        case OBJECT_TYPE_CHROMEBALL: {
            auto& s = *static_cast<CHROMEBALL_OBJ*>(o->Data);
            f(s.Age);
            f(s.Radius);
            break;
        }
        case OBJECT_TYPE_TURBO: {
            auto& s = *static_cast<TURBO2_OBJ*>(o->Data);
            f(s.Age);
            f(s.LifeTime);
            break;
        }
        case OBJECT_TYPE_BOMBGLOW: {
            auto& s = *static_cast<BOMBGLOW_OBJ*>(o->Data);
            f(s.Timer);
            break;
        }
        case OBJECT_TYPE_PUTTYBOMB: {
            auto& s = *static_cast<PUTTYBOMB_OBJ*>(o->Data);
            bool exploding = o->renderhandler == (RENDER_HANDLER)RenderPuttyBombBang;
            f(s.Timer);
            f(exploding ? s.SphereRadius : 0);
            vec(exploding ? s.Pos : o->body.Centre.Pos);
            f(exploding ? 1.f : 0.f);
            if (exploding) {
                for (auto& b : s.Bang) {
                    vec(b.Pos);
                    vec(b.Vel);
                    f(b.Age);
                    f(b.Size);
                    f(b.Life);
                }
            } else
                for (int i = 0; i < PUTTYBOMB_BANG_NUM; ++i) {
                    vec(o->body.Centre.Pos);
                    vec(ZeroVector);
                    f(-1);
                    f(0);
                    f(1);
                }
            break;
        }
        case OBJECT_TYPE_ELECTROPULSE: {
            auto& s = *static_cast<ELECTROPULSE_OBJ*>(o->Data);
            f(s.Age);
            f(float(s.JumpFlag));
            for (int i = 0; i < s.JumpFlag; ++i) {
                f(float(static_cast<FrPlayer*>(s.Player[i])->Slot));
                vec(s.JumpPos1[i]);
                vec(s.JumpPos2[i]);
            }
            break;
        }
    }
    return v;
}
void validateEffectState(int type, const std::vector<float>& v, unsigned players) {
    size_t expected = 0;
    switch (type) {
        case OBJECT_TYPE_SHOCKWAVE:
            expected = 5;
            break;
        case OBJECT_TYPE_FIREWORK:
        case OBJECT_TYPE_CHROMEBALL:
        case OBJECT_TYPE_TURBO:
            expected = 2;
            break;
        case OBJECT_TYPE_WATERBOMB:
            expected = 4;
            break;
        case OBJECT_TYPE_OILSLICK:
            expected = 19;
            break;
        case OBJECT_TYPE_BOMBGLOW:
            expected = 1;
            break;
        case OBJECT_TYPE_PUTTYBOMB:
            expected = 6 + PUTTYBOMB_BANG_NUM * 9;
            break;
        case OBJECT_TYPE_ELECTROPULSE:
            if (v.size() < 2 || v[1] < 0 || v[1] > players || v[1] != int(v[1]))
                throw std::runtime_error("Invalid electro state");
            expected = 2 + size_t(v[1]) * 7;
            if (v.size() == expected)
                for (size_t i = 2; i < v.size(); i += 7)
                    if (v[i] < 0 || v[i] >= players || v[i] != int(v[i]))
                        throw std::runtime_error("Invalid electro target");
            break;
    }
    if (v.size() != expected)
        throw std::runtime_error("Invalid effect payload");
}
void applyEffectState(OBJECT* o, const std::vector<float>& v) {
    size_t n = 0;
    auto f = [&] { return v[n++]; };
    auto vec = [&](FrVector3& p) {
        for (float& x : p.v)
            x = f();
    };
    switch (o->Type) {
        case OBJECT_TYPE_SHOCKWAVE: {
            auto& s = *static_cast<SHOCKWAVE_OBJ*>(o->Data);
            s.Age = f();
            s.Reach = f();
            vec(s.OldPos);
            break;
        }
        case OBJECT_TYPE_FIREWORK: {
            auto& s = *static_cast<FIREWORK_OBJ*>(o->Data);
            s.Age = f();
            s.Exploded = int(f());
            break;
        }
        case OBJECT_TYPE_WATERBOMB: {
            auto& s = *static_cast<WATERBOMB_OBJ*>(o->Data);
            s.Age = f();
            s.BangTol = f();
            s.ScalarHoriz = f();
            s.ScalarVert = f();
            break;
        }
        case OBJECT_TYPE_OILSLICK: {
            auto& s = *static_cast<OILSLICK_OBJ*>(o->Data);
            s.Mode = int(f());
            s.Age = f();
            s.LandHeight = f();
            s.Size = f();
            s.MaxSize = f();
            s.Ymin = f();
            s.Ymax = f();
            for (auto& p : s.Pos)
                vec(p);
            break;
        }
        case OBJECT_TYPE_CHROMEBALL: {
            auto& s = *static_cast<CHROMEBALL_OBJ*>(o->Data);
            s.Age = f();
            s.Radius = f();
            break;
        }
        case OBJECT_TYPE_TURBO: {
            auto& s = *static_cast<TURBO2_OBJ*>(o->Data);
            s.Age = f();
            s.LifeTime = f();
            break;
        }
        case OBJECT_TYPE_BOMBGLOW: {
            auto& s = *static_cast<BOMBGLOW_OBJ*>(o->Data);
            s.Timer = f();
            break;
        }
        case OBJECT_TYPE_PUTTYBOMB: {
            auto& s = *static_cast<PUTTYBOMB_OBJ*>(o->Data);
            s.Timer = f();
            s.SphereRadius = f();
            vec(s.Pos);
            o->renderhandler = f() != 0 ? (RENDER_HANDLER)RenderPuttyBombBang : nullptr;
            for (auto& b : s.Bang) {
                vec(b.Pos);
                vec(b.Vel);
                b.Age = f();
                b.Size = f();
                b.Life = f();
            }
            break;
        }
        case OBJECT_TYPE_ELECTROPULSE: {
            auto& s = *static_cast<ELECTROPULSE_OBJ*>(o->Data);
            s.Age = f();
            s.JumpFlag = int(f());
            for (int i = 0; i < s.JumpFlag; ++i) {
                s.Player[i] = &Players[int(f())];
                vec(s.JumpPos1[i]);
                vec(s.JumpPos2[i]);
            }
            break;
        }
    }
}
} // namespace fr_online
