#pragma once
// Kinematic mesh queries use the same two poses as the collision sweep.
long FrIsMovingPlatform(NEWBODY* body);
void FrPlatformPreviousPoint(NEWBODY* body, const FrVector3* oldPoint, FrVector3* transported);
void FrPlatformPointVelocity(NEWBODY* body, const FrVector3* worldPoint, FrVector3* velocity);

long FrMovingPlatformCount();
NEWBODY* FrMovingPlatformAt(long index);
extern unsigned long FrPlatformShadowPolygons;
