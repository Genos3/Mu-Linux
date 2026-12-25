#pragma once
struct OBJECT;

// Muestra por defecto: el cliente 0.97d no separa RNG de materiales del draw.
struct MaterialVisualSample {
    int model=-1;
    int attribute[2]={};
    float u=0, v=0;
    float alpha=1;
    unsigned char action=0;
};
inline void MaterialVisuals_BeginStep() {}
inline void MaterialVisuals_Prepare(MaterialVisualSample &sample, int model, bool attributes, bool draw) {
    sample = MaterialVisualSample(); sample.model = model;
}
inline void MaterialVisuals_PrepareObject(const void *owner, int model, bool attributes, bool draw) {}
inline void MaterialVisuals_PrepareWeaponObject(OBJECT* entity, int model) {}
inline void MaterialVisuals_TickObjectDraw(const OBJECT* entity) {}
int ItemMaterials_ResolvePreviewModel(int itemType, int level, int *adjustedLevel=nullptr);
inline void MaterialVisuals_PrepareUiItem(int itemType, int level=0) {}
inline void MaterialVisuals_TickUi() {}
inline void MaterialVisuals_TickWingPreviews() {}
inline void MaterialVisuals_BeginRender() {}
inline const MaterialVisualSample *MaterialVisuals_UiSample(int model) { return nullptr; }
inline const MaterialVisualSample *MaterialVisuals_ObjectSample(const void *owner, int model) { return nullptr; }
inline const MaterialVisualSample *MaterialVisuals_Current() { return nullptr; }
inline const MaterialVisualSample &MaterialVisuals_DrawSample(const void *owner, int model) {
    static const MaterialVisualSample sample;
    return sample;
}
class MaterialVisualScope {
public:
    explicit MaterialVisualScope(const MaterialVisualSample *sample) {}
    ~MaterialVisualScope() {}
};
int ItemObjectAttributeForRender(OBJECT* entity);
void ItemMaterials_PrepareEquipmentUi();
void ItemMaterials_PrepareQuestUi();
