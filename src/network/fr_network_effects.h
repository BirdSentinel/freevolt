#pragma once
#include "network/fr_network_protocol.h"
#include <vector>
struct object_def;
namespace fr_online {
bool replicatedEffect(int type);
std::vector<float> readEffectState(object_def* object);
void applyEffectState(object_def* object, const std::vector<float>& values);
void validateEffectState(int type, const std::vector<float>& values, unsigned players);
} // namespace fr_online
