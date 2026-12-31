#pragma once
// Sin ventana de interpolación: el render usa la pose del último tick.
inline void RenderInterpolation_Begin(int remainder) {}
inline void RenderInterpolation_End() {}
inline float RenderInterpolation_Alpha() { return 1.0f; }
inline bool RenderInterpolation_OwnerContinuous(const void *owner) { return false; }
constexpr float RenderInterpolation_MaxDisplacement=400.0f;
inline bool RenderInterpolation_OwnerOffset(const void *owner, float *offset) { return false; }
