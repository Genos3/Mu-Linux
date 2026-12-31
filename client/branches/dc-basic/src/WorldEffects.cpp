#include "stdafx.h"
#include "WorldEffects.h"
#include "functions.h"

// 0.97d: los sprites de entidad se emiten directamente en el paso de simulación.
void WorldEffects_BeginStep() {}
void WorldEffects_Tick(intptr_t entity) {
    if (entity && AsObject(entity)->Live) Entity_SpawnEffects(entity);
}
void WorldEffects_Draw(const OBJECT* entity) {}
int WorldEffects_AddSprite(unsigned short type, float *position, float scale,
    float *light, intptr_t owner, float rotation, int mode) {
    return CreateSprite(type, position, scale, light, owner, rotation, mode);
}
