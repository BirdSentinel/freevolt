#pragma once
#include <string>
#include <vector>
void FrRedirectLog(const char* path);
void FrDebugStart(bool showConsole = true);
void FrDebugStop();
std::vector<std::string> FrDebugCommands();
void FrDebugCommand(const std::string& command, bool racing);

void FrDebugSetCars(std::vector<std::string> folders);

int FrDebugConsoleMain(int argc, char** argv);
const char* FrDebugCrashLogPath();
