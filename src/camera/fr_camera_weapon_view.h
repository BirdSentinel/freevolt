#pragma once
// Picture-in-picture camera that follows a homing firework rocket fired by,
// or aimed at, the local player (the original game's weapon camera).
class FrontendScene;
class FrMenuHeader;
struct FrMenuItem;
extern long FrWeaponCameraEnabled; // saved in freevolt.cfg as rocket_camera
long FrWeaponCameraAllowed();
void FrUpdateWeaponCamera();
void FrDrawWeaponCamera(FrontendScene& scene);
void FrAddWeaponCameraSetting(FrMenuHeader* menu);
int FrIsWeaponCameraSetting(const FrMenuItem* item);
int FrHandleWeaponCameraSetting(FrMenuHeader* menu, unsigned long input);
