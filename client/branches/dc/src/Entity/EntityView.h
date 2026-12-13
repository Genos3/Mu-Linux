#pragma once
#include "Entity/EntityName.h"
#include "Entity/EntityTypes.h"
#include "Platform/PlatformHeaders.h"

// Vista mínima del layout legado (0x394); no posee ni modifica la entidad.
// IDA: RenderMonsterName (0x004CB6F0), ClearCharacters (layout del viewport).
class EntityView {
public:
    static constexpr int Capacity = 400;
    static constexpr int Stride = CHARACTER_STRIDE;
    static constexpr BYTE PlayerKind = 1;
    static constexpr BYTE MonsterKind = 2;
    static constexpr BYTE SoccerBall = 200;
    explicit EntityView(const void* entity)
        : m_Data(static_cast<const BYTE*>(entity)),
          m_Object(AsObject(entity)),
          m_Character(AsCharacter(entity)) {}
    bool IsActive() const { return m_Object && m_Object->Live != 0; }
    BYTE Kind() const { return m_Object->Kind; }
    // IDA: CreateMonster (0x0045CCF0) escribe el tipo de Monster.txt como BYTE.
    BYTE MonsterIndex() const { return m_Character->MonsterIndex; }
    // IDA: CreateChat (0x00481BA0), índice firmado; -1 indica sin guild.
    short GuildMarkIndex() const { return m_Character->GuildMarkIndex; }
    WORD NetworkKey() const { return m_Character->Key; }
    const char* Name() const { return EntityName::Get(m_Data); }
    float X() const { return m_Object->Position[0]; }
    float Y() const { return m_Object->Position[1]; }
    float Z() const { return m_Object->Position[2]; }
    float Height() const { return m_Object->BoundingBoxMax[2]; }
private:
    const BYTE* m_Data;
    const OBJECT* m_Object;
    const CHARACTER* m_Character;
};
