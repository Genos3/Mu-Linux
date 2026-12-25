#pragma once

// Sin caché de presentación de tela: la simulación escribe los vértices.
inline void ClothPresentation_BeginStep() {}
inline void ClothPresentation_Forget(const void *cloth) {}
inline void ClothPresentation_Before(void *cloth) {}
inline void ClothPresentation_After(void *cloth) {}
inline void ClothPresentation_Vertex(const void *cloth, int index, float *position) {}
