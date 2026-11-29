#pragma once

// Two independent compile-time debug views for the DC port:
//
//   DC_MATERIAL_VIEWER = 1 -> meshes render untextured with flat per-mesh
//                             colours (hue = mesh index, brightness = face),
//                             like the PC DebugMaterials / polygonal viewer.
//   DC_DEPTH_VIEWER    = 1 -> 3D faces render in grayscale by projected Z
//                             (white = near, black = far).
//
// Both exclude the 2D HUD and the login/logo screens. They can be enabled
// independently with -D flags in CPPFLAGS.
#ifndef DC_MATERIAL_VIEWER
#define DC_MATERIAL_VIEWER 0
#endif
#ifndef DC_DEPTH_VIEWER
#define DC_DEPTH_VIEWER 0
#endif
namespace DebugViews {
inline constexpr bool Material = (DC_MATERIAL_VIEWER != 0);
inline constexpr bool Depth = (DC_DEPTH_VIEWER != 0);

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
