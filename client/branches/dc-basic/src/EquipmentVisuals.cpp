#include "stdafx.h"
#include "EquipmentVisuals.h"
#include "functions.h"
#include "MuContainers.h"

// Lightweight per-character command queue: SIM records only the small draw
// parameters; Equipment_Draw replays them during the render pass with the
// proper GL state. No 1 GB frame-cache swap per simulation step.
namespace {
struct SpriteCmd {
    unsigned short type;
    float position[3], scale, light[3], rotation;
    intptr_t owner;
    int mode, stage;
};
struct MeshCmd {
    int model;
    char object[OBJECT_STRIDE];
    char context[sizeof(BMD)];
    char bones[sizeof(g_BoneScratch)];
    float light[3];
    float alpha;
    unsigned int level, flags;
    unsigned char option;
    char translate;
    int stage;
};
struct Command { bool mesh; int index; int stage; };
struct Frame {
    const CHARACTER* entity = nullptr;
    int spawn = 0, type = 0, key = 0;
    bool valid = false;
    MU_VEC(Command) commands = MU_VEC_ZERO(Command);
    MU_VEC(SpriteCmd) sprites = MU_VEC_ZERO(SpriteCmd);
    MU_VEC(MeshCmd) meshes = MU_VEC_ZERO(MeshCmd);
};
struct Entry { const void* owner; Frame frame; };
MU_VEC(Entry) s_entries = MU_VEC_ZERO(Entry);
Frame* s_recording = nullptr;
int s_stage = 0;
bool s_drawing = false;

int Slot(const void* entity) {
    if (entity == CharSelPreviewEntity) return 400;
    const uintptr_t address = (uintptr_t)entity, base = (uintptr_t)CharactersClient;
    if (!base || address < base || address - base >= 400 * sizeof(CHARACTER)) return -1;
    const uintptr_t offset = address - base;
    return offset % sizeof(CHARACTER) ? -1 : (int)(offset / sizeof(CHARACTER));
}
Frame* Find(const CHARACTER* entity) {
    for (size_t i = 0; i < s_entries.len; ++i)
        if (s_entries.ptr[i].owner == entity) return &s_entries.ptr[i].frame;
    return nullptr;
}
Frame* Acquire(const CHARACTER* entity) {
    Frame* f = Find(entity);
    if (f) return f;
    if (s_entries.len >= s_entries.cap) s_entries.reserve(s_entries.len + 1);
    Entry* e = &s_entries.ptr[s_entries.len++];
    memset(e, 0, sizeof(*e));
    e->owner = entity;
    e->frame.entity = entity;
    return &e->frame;
}
}

EquipmentModelContext::EquipmentModelContext(void *value) : model(value) {
    memcpy(saved, model, sizeof(saved));
}
EquipmentModelContext::~EquipmentModelContext() { memcpy(model, saved, sizeof(saved)); }

void Equipment_BeginStep() {
    s_recording = nullptr;
    for (size_t i = 0; i < s_entries.len; ++i) {
        Frame& f = s_entries.ptr[i].frame;
        f.valid = false;
        f.commands.clear();
        f.sprites.clear();
        f.meshes.clear();
    }
    s_entries.clear();
}
void Equipment_Invalidate(const void *entity) {
    Frame* f = Find((const CHARACTER*)entity);
    if (f) f->valid = false;
}
void Equipment_BeginCharacter(const CHARACTER* entity) {
    const int slot = Slot(entity);
    s_recording = slot >= 0 ? Acquire(entity) : nullptr;
    if (!s_recording) return;
    s_recording->entity = entity;
    s_recording->spawn = AsObject(entity)->InitialSceneFrame;
    s_recording->type = AsObject(entity)->Type;
    s_recording->key = AsCharacter(entity)->Key;
    s_recording->valid = true;
}
void Equipment_EndCharacter() { s_recording = nullptr; }
void Equipment_SetStage(int stage) { s_stage = stage; }
bool Equipment_IsDrawing() { return s_drawing; }

void Equipment_AddSprite(unsigned short type, float *position, float scale,
    float *light, intptr_t owner, float rotation, int mode) {
    if (!s_recording) return;
    SpriteCmd s;
    memset(&s, 0, sizeof(s));
    s.type = type; s.scale = scale; s.owner = owner;
    s.rotation = rotation; s.mode = mode; s.stage = s_stage;
    memcpy(s.position, position, sizeof(s.position));
    memcpy(s.light, light, sizeof(s.light));
    Command c = { false, (int)s_recording->sprites.len, s_stage };
    s_recording->sprites.push_back(s);
    s_recording->commands.push_back(c);
}
void Equipment_WingSprite(unsigned short type, float *position, float scale,
    float *light, intptr_t owner, float rotation, int mode) {
    if (s_recording) Equipment_AddSprite(type, position, scale, light, owner, rotation, mode);
    else CreateSprite(type, position, scale, light, owner, rotation, mode);
}
void Equipment_AddMesh(int model, const void *object, const float *light,
    float alpha, unsigned int level, unsigned char option, unsigned int flags,
    char translate, intptr_t part, int linked, const float *offset) {
    (void)part; (void)linked; (void)offset;
    if (!s_recording) return;
    MeshCmd m;
    memset(&m, 0, sizeof(m));
    m.model = model; m.alpha = alpha; m.level = level;
    m.option = option; m.flags = flags; m.translate = translate; m.stage = s_stage;
    memcpy(m.object, object, sizeof(m.object));
    memcpy(m.context, (void*)(ModelsBase + model * BMD_STRIDE), sizeof(m.context));
    memcpy(m.bones, g_BoneScratch, sizeof(m.bones));
    memcpy(m.light, light, sizeof(m.light));
    Command c = { true, (int)s_recording->meshes.len, s_stage };
    s_recording->meshes.push_back(m);
    s_recording->commands.push_back(c);
}

void Equipment_Draw(const CHARACTER* entity, int stage) {
    const Frame* frame = Find(entity);
    if (!frame || !frame->valid || !AsObject(entity)->Live ||
        frame->spawn != AsObject(entity)->InitialSceneFrame ||
        frame->type != AsObject(entity)->Type ||
        frame->key != AsCharacter(entity)->Key) return;
    char savedBones[sizeof(g_BoneScratch)];
    memcpy(savedBones, g_BoneScratch, sizeof(savedBones));
    const float savedLod = EntityLodScale;
    char savedQuaternions[sizeof(BoneQuaternionScratch)];
    float savedRoot[12];
    memcpy(savedQuaternions, BoneQuaternionScratch, sizeof(savedQuaternions));
    memcpy(savedRoot, &RootBoneMatrix, sizeof(savedRoot));
    s_drawing = true;
    for (size_t ci = 0; ci < frame->commands.len; ++ci) {
        const Command& command = frame->commands.ptr[ci];
        if (command.stage != stage) continue;
        if (!command.mesh) {
            const SpriteCmd& s = frame->sprites.ptr[command.index];
            CreateSprite(s.type, (float*)s.position, s.scale, (float*)s.light,
                s.owner, s.rotation, s.mode);
            continue;
        }
        const MeshCmd& mesh = frame->meshes.ptr[command.index];
        if (mesh.alpha <= 0.01f) continue;
        void* model = (void*)(ModelsBase + mesh.model * BMD_STRIDE);
        EquipmentModelContext savedModel(model);
        memcpy(model, mesh.context, sizeof(mesh.context));
        memcpy(g_BoneScratch, mesh.bones, sizeof(mesh.bones));
        float zero[3] = {}, bounds[15];
        EntityLodScale = 1.0f;
        Skeleton_Transform(model, reinterpret_cast<float*>(g_BoneScratch), zero, zero, bounds, mesh.translate);
        char object[sizeof(mesh.object)];
        memcpy(object, mesh.object, sizeof(object));
        float light[3];
        memcpy(light, mesh.light, sizeof(light));
        RenderPartObjectEffect((intptr_t)object, mesh.model, light, mesh.alpha,
            mesh.level, mesh.option, 0, mesh.flags);
    }
    s_drawing = false;
    memcpy(g_BoneScratch, savedBones, sizeof(savedBones));
    EntityLodScale = savedLod;
    memcpy(BoneQuaternionScratch, savedQuaternions, sizeof(savedQuaternions));
    memcpy(&RootBoneMatrix, savedRoot, sizeof(savedRoot));
}
