#pragma once

// Runtime debug views for the DC port, toggled like g_DebugGrid (no rebuild).
//
//   g_DebugMaterialViewer -> meshes render untextured with flat per-mesh
//                            colours (hue = mesh index, brightness = face),
//                            like the PC DebugMaterials / polygonal viewer.
//   g_DebugDepthViewer    -> 3D faces render in grayscale by projected Z.
//
// Both exclude the 2D HUD and the login/logo screens.
extern bool g_DebugMaterialViewer;
extern bool g_DebugDepthViewer;

namespace DebugViews {
inline void MaterialColor(int meshIndex, float& r, float& g, float& b)
{
    static const float palette[10][3] = {
        {1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {1, 1, 0}, {0, 1, 1},
        {1, 0, 1}, {1, 0.5f, 0}, {0.5f, 0, 1}, {0, 0.5f, 0.5f}, {0.5f, 0.5f, 0.5f}
    };
    const float* c = palette[((meshIndex % 10) + 10) % 10];
    r = c[0]; g = c[1]; b = c[2];
}
} // namespace DebugViews
