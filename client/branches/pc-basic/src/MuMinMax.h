#pragma once
#define MU_MIN(a,b) ((a)<(b)?(a):(b))
#define MU_MAX(a,b) ((a)>(b)?(a):(b))
#define MU_CLAMP(x,lo,hi) ((x)<(lo)?(lo):((x)>(hi)?(hi):(x)))
#include "MuContainers.h"
