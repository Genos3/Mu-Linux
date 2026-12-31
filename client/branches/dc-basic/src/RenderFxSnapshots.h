#pragma once
#include <cstddef>

enum class RenderFxPool { Effects, Joints, Particles, Leaves, Weather, Bugs,
    Ambient, Trails, Fades, Flares, Count };
struct RenderFxView {
    const unsigned char *previous=nullptr, *current=nullptr;
    size_t bytes=0;
    bool continuous=false;
};
inline void RenderFxSnapshots_BeginStep() {}
inline void RenderFxSnapshots_EndStep() {}
inline void RenderFxSnapshots_New(const void *slot) {}
inline void RenderFxSnapshots_Reset() {}
inline bool RenderFxSnapshots_Read(RenderFxPool pool, int slot, RenderFxView& out) { return false; }
inline int RenderFxSnapshots_Count(RenderFxPool pool) { return 0; }
inline bool RenderFxSnapshots_Owner(const void *owner, RenderFxView& out) { return false; }
inline void RenderFxSnapshots_SaveRenderState() {}
