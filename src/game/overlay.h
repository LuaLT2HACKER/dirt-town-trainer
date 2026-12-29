#pragma once
#include "../shared.h"
bool OverlayInit(Shared* shm);
unsigned long long RealMs();   // the unscaled clock (core.cpp)
