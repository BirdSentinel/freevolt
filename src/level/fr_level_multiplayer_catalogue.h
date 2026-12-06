#pragma once
#include <string>
extern std::string FrFrontendName;
// The scene the player chose; FrFrontendName differs while a random scene is shown.
extern std::string FrFrontendChoice;
extern long FrSelectingFrontend;
extern long FrFrontendReload;
std::string FrFrontendDirectory();
void FrChooseFrontend(const std::string& name);
void FrLoadFrontendCameras();
void FrPlayFrontendMusic();
void FrEnterStuntArena(long level);
void FrLeaveStuntArena();
void FrBeginFrontendSelection();
void FrFinishFrontendSelection();
void FrTestMultiLevels();
extern long FrStuntPreviewFound, FrStuntPreviewTotal;
void FrPreviewStuntArena(long level);
