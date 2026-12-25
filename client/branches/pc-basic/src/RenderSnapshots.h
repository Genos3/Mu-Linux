#pragma once

struct RenderPose {
    float position[3] = {};
    float angle[3] = {};
    float headAngle[3] = {};
    float animationFrame = 0, priorAnimationFrame = 0;
    float scale = 1, alpha = 1;
    unsigned char action = 0, priorAction = 0;
};
struct RenderPosePair {
    RenderPose previous, current;
    bool continuous = false;
};
struct RenderCameraPose {
    float position[3]{}, angle[3]{}, fov=0, farPlane=0, distance=0;
    int viewport[4]{}, mode=0;
};
struct RenderCameraPair {
    RenderCameraPose previous, current;
    bool continuous=false;
};
inline bool RenderSnapshots_Camera(float maxDisplacement, RenderCameraPair& out) { return false; }
inline float RenderSnapshots_Alpha(int remainder) { return 1.0f; }
inline RenderPose RenderSnapshots_Interpolate(const RenderPosePair& pair, float alpha) { return pair.current; }
inline void RenderSnapshots_BeginStep() {}
inline void RenderSnapshots_EndStep() {}
inline void RenderSnapshots_NewCharacter(const void* entity) {}
inline void RenderSnapshots_NewItem(int slot) {}
inline void RenderSnapshots_NewDamagePoint(int slot) {}
inline bool RenderSnapshots_Character(int slot, float maxDisplacement, RenderPosePair& out) { return false; }
inline bool RenderSnapshots_Part(int slot, int part, float maxDisplacement, RenderPosePair& out) { return false; }
inline bool RenderSnapshots_Item(int slot, float maxDisplacement, RenderPosePair& out) { return false; }
inline bool RenderSnapshots_DamagePoint(int slot, RenderPosePair& out) { return false; }
inline bool RenderSnapshots_Object(const void* node, float maxDisplacement, RenderPosePair& out) { return false; }
inline const void* const* RenderSnapshots_MovingObjects() { static const void* empty[1] = {}; return empty; }
