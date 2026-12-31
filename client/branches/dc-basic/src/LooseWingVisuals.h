#pragma once
#include "EntityTypes.h"

// Sin presentación de alas 790 separada del draw (0.97d).
inline void LooseWingVisuals_BeginStep() {}
inline void LooseWingVisuals_ExpectPreview(unsigned int level) {}
inline void LooseWingVisuals_TickPreviews() {}
inline void LooseWingVisuals_TickGround(intptr_t entity) {}
inline void LooseWingVisuals_BeginRender() {}
inline void LooseWingVisuals_EndRender() {}
inline void LooseWingVisuals_SubmitPreview(const OBJECT &object, const float *angle,
    const float *headAngle, float bodyHeight, unsigned int level, bool spin) {}
