#include "stdafx.h"
#include "EquipmentVisuals.h"
#include "functions.h"

// 0.97d: equipment meshes and sprites are emitted directly, without a
// per-character frame cache or interpolation.
EquipmentModelContext::EquipmentModelContext(void *value) : model(value) {
    memcpy(saved, model, sizeof(saved));
}
EquipmentModelContext::~EquipmentModelContext() { memcpy(model, saved, sizeof(saved)); }

void Equipment_BeginStep() {}
void Equipment_BeginCharacter(const CHARACTER*) {}
void Equipment_EndCharacter() {}
void Equipment_SetStage(int) {}
void Equipment_Invalidate(const void*) {}
void Equipment_Draw(const CHARACTER*, int) {}
bool Equipment_IsDrawing() { return false; }

void Equipment_AddSprite(unsigned short type, float *position, float scale,
    float *light, intptr_t owner, float rotation, int mode) {
    CreateSprite(type, position, scale, light, owner, rotation, mode);
}
void Equipment_WingSprite(unsigned short type, float *position, float scale,
    float *light, intptr_t owner, float rotation, int mode) {
    CreateSprite(type, position, scale, light, owner, rotation, mode);
}
void Equipment_AddMesh(int model, const void *object, const float *light,
    float alpha, unsigned int level, unsigned char option, unsigned int flags,
    char translate, intptr_t part, int linked, const float *offset) {
    (void)part; (void)linked; (void)offset;
    void *mdl = (void *)(ModelsBase + model * BMD_STRIDE);
    EquipmentModelContext saved(mdl);
    float zero[3] = {}, bounds[15];
    Skeleton_Transform(mdl, reinterpret_cast<float*>(g_BoneScratch), zero, zero, bounds, translate);
    RenderPartObjectEffect((intptr_t)object, model, (float *)light, alpha, level, option, 0, flags);
}
