// Water entry is evaluated once against all active volumes before object AI.
#include <memory>
#include <stdexcept>
#include "system/fr_system_engine_headers.h"
#include "race/fr_race_boat_runtime.h"

bool FrUpdateWaterContact(FrCar* car, OBJECT* objects) {
    bool inside = FALSE;
    // Boats float on their hull, so any part of the hull touching the water
    // counts; other cars use their centre of mass.
    const bool boat = FrIsBoatCar(car->CarType);
    for (OBJECT* obj = objects; obj; obj = obj->next) {
        if (obj->Type != OBJECT_TYPE_WATERBOX || !obj->Data || !obj->aihandler)
            continue;
        auto* water = static_cast<WATERBOX_OBJ*>(obj->Data);
        const bool touching =
            boat ? FrBoatHullTouchesWater(car->Body->CollSkin.TightBBox, car->Body->Centre.WMatrix,
                                          car->Body->Centre.Pos, water->Box)
                 : PointInBBox(&car->Body->Centre.Pos, reinterpret_cast<BBOX*>(&water->Box));
        if (touching) {
            if (boat) {
                FrBoatState& state = FrBoatStateFor(car);
                state.waterSurface = water->Box.Ymin;
                state.water = water->Box;
            }
            inside = TRUE;
            break;
        }
    }
    bool entered = inside && !car->InWater;
    car->InWater = inside;
    return entered;
}

void FrTestWaterContact() {
    auto car = std::make_unique<FrCar>();
    auto other = std::make_unique<FrCar>();
    auto body = std::make_unique<NEWBODY>();
    auto otherBody = std::make_unique<NEWBODY>();
    auto a = std::make_unique<OBJECT>();
    auto b = std::make_unique<OBJECT>();
    WATERBOX_OBJ wa = {}, wb = {};
    wa.Box.Xmin = wa.Box.Ymin = wa.Box.Zmin = 0;
    wa.Box.Xmax = wa.Box.Ymax = wa.Box.Zmax = 100;
    wb.Box = wa.Box;
    wb.Box.Xmin = 50;
    wb.Box.Xmax = 150;
    a->Type = b->Type = OBJECT_TYPE_WATERBOX;
    a->Data = &wa;
    b->Data = &wb;
    a->aihandler = b->aihandler = (AI_HANDLER)AI_WaterBoxHandler;
    a->next = b.get();
    car->Body = body.get();
    other->Body = otherBody.get();
    body->Centre.Pos = {{25, 50, 50}};
    otherBody->Centre.Pos = {{200, 50, 50}};
    if (!FrUpdateWaterContact(car.get(), a.get()))
        throw std::runtime_error("Missing water entry");
    for (int i = 0; i < 1000; ++i) {
        // Includes outside the second box, the overlap, and outside the first.
        body->Centre.Pos.v[X] = i % 3 == 0 ? 25.f : i % 3 == 1 ? 75.f : 125.f;
        if (FrUpdateWaterContact(car.get(), a.get()))
            throw std::runtime_error("Repeated splash inside water union");
        if (FrUpdateWaterContact(other.get(), a.get()) || other->InWater)
            throw std::runtime_error("Water state leaked between cars");
    }
    a->next = nullptr;
    b->next = a.get();
    if (FrUpdateWaterContact(car.get(), b.get()))
        throw std::runtime_error("Water entry depends on object order");
    body->Centre.Pos.v[X] = 200;
    if (FrUpdateWaterContact(car.get(), b.get()) || car->InWater)
        throw std::runtime_error("Water exit not detected");
    body->Centre.Pos.v[X] = 75;
    if (!FrUpdateWaterContact(car.get(), b.get()))
        throw std::runtime_error("Missing water re-entry");
    if (FrUpdateWaterContact(car.get(), nullptr) || car->InWater)
        throw std::runtime_error("Empty scene retained water state");
    puts("PASS water union: 1000 stationary/overlap updates, order, separate cars, exit, re-entry and scene "
         "reset");
}
