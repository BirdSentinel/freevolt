#pragma once
#include <stdint.h>
// Runtime object initialization arguments can carry either integers or pointers.
// This type is never written to asset/save/network files.
#ifdef _WIN64
using FrObjectInitArg = intptr_t;
#else
using FrObjectInitArg = long;
#endif
