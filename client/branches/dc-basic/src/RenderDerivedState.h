#pragma once
#include <cstddef>

// Sin captura/restauración de estado derivado: el dibujo usa el estado del tick.
inline void RenderDerivedState_Begin() {}
inline void RenderDerivedState_End() {}
inline void RenderDerivedState_Forget(const void *owner) {}
inline void RenderDerivedState_SaveFx(void *slot, size_t size) {}
inline void RenderDerivedState_SaveObject(void *node) {}
inline void RenderDerivedState_Cancel() {}
