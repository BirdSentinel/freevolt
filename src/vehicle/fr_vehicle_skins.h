#pragma once
struct PlayerStruct;
void FrDiscoverCarSkins();
int FrCarSkinCount(long car);
int FrSelectedCarSkin(long car);
const char* FrCarSkinName(long car);
const char* FrCarSkinTexture(long car, int skin);
void FrCycleCarSkin(long car, int direction);
// Changes the selected skin without reloading any car's texture.
void FrSetSelectedCarSkin(long car, int skin);
void FrApplyCarSkin(PlayerStruct* player, int skin);
void FrSelectCarSkinPath(long car, const char* path);
void FrCarAssetsTestAction(const char* action);
void FrCheckCarAssets(const char* label);

void FrAssignRaceCarSkins();

void FrTestRaceCarSkins();

long FrResolveBoxCar(long stock);
long FrUsesGenericCarBox(long car);
void FrLoadCarBoxes();
void FrFreeCarBoxes();
long FrApplyCarBoxFace(long car, void* polygon);

void FrSetCarShadow(long car, const char* file, const float* bounds, long index);
// Startup catalogue permutation: sources[i] becomes first + i.
void FrReorderCarShadows(long first, const long* sources, long count);
long FrApplyCarShadow(long car, void* table);
