#include "system/fr_system_engine_headers.h"
OBJECT* WeaponTarget(OBJECT* playerObj) {
    REAL score, best;
    REAL dRLen, lookdR;
    FrVector3 dR;
    FrPlayer *target, *bestTarget, *player;

    best = -LARGEDIST;
    bestTarget = NULL;
    player = playerObj->player;

    Assert(player != NULL);

    // Loop over other players
    for (target = PLR_PlayerHead; target != NULL; target = target->next) {

        // Only target other players and CPU cars
        if ((target == player) || (target->type == PLAYER_GHOST) || (target->type == PLAYER_NONE))
            continue;

        // Separation dependence
        VecMinusVec(&target->car.Body->Centre.Pos, &player->car.Body->Centre.Pos, &dR);
        dR.v[Y] *= 5;
        dRLen = VecLen(&dR);
        if (dRLen > SMALL_REAL) {
            VecDivScalar(&dR, dRLen);
        } else {
            SetVecZero(&dR);
        }

        // Quick range check
        if ((dRLen > TARGET_RANGE_MAX) || (dRLen < TARGET_RANGE_MIN))
            continue;

        // directional dependence
        lookdR = VecDotVec(&dR, &player->car.Body->Centre.WMatrix.mv[L]) - FIREWORK_DIR_OFFSET;

        // Quit if target out of range
        if ((dRLen > (TARGET_RANGE_MAX * lookdR)) || (lookdR < ZERO)) {
            continue;
        }

        // Generate target score for this player and see if it is the best
        score = (TARGET_RANGE_MAX / (dRLen + FIREWORK_RANGE_OFFSET)) * (lookdR * lookdR * lookdR * lookdR);

        if (score > best) {
            best = score;
            bestTarget = target;
        }
    }

    if (bestTarget == NULL) {
        return NULL;
    }

    return bestTarget->ownedObject;
}
