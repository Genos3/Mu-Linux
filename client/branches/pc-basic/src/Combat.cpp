// Combat.cpp — merged from Combat.cpp, Combat_AttackEffect.cpp, Combat_AttackStage.cpp, Combat_LegacyAnimation.cpp, Combat_LegacyAttackEffects.cpp, Combat_Projectiles.cpp, Combat_Targeting.cpp.

#include <cstdint>
#include "stdafx.h"
#include "Party.h"
#include "EntityName.h"
#include "ITimer.h"
#include "ContentCatalog.h"
#include "Item_Equip.h"
#include "Combat.h"
#include "Net.h"
#include "globals.h"
#include "functions.h"
#include "EntityView.h"

// Combat.cpp
// Sistema de combate — ataques, animaciones, muerte, skills, ítems en suelo
//
// Cubre los packet handlers de combate (opcodes 0x12..0x20, 0x22, 0x1e)
// y las funciones de lógica de combate del cliente.
//
// Layout de la entidad (CHARACTER / OBJECT): Entity/EntityTypes.h.
//
// ─── ENTITY_SETANIMATION (0x0043e820) ──────────────────────────────────────────────────────────────────────────
//
//   void Entity_SetAnimation(intptr_t entity_ptr, uint anim_id):
//     // Tabla de máximos: ModelsBase + 0x26 + entity[+0x02] * 0xBC
//     max_anim = *(short*)(ModelsBase + 0x26 + entity[+0x02] * 0xBC)
//     if (anim_id < max_anim || anim_id == 0x4C || anim_id == 0x4D):
//       if (entity[+0x105] != anim_id):
//         entity[+0x106] = entity[+0x105]   // guardar anim previa
//         entity[+0x10C] = entity[+0x108]   // guardar frame previo
//         entity[+0x105] = anim_id           // nueva anim
//         entity[+0x108] = 0                 // reset frame
//
//   Anims 0x4C y 0x4D son siempre válidas (override global).
//
//   Tabla de anims de combate conocidas:
//     0x57  melee attack (DK/DW/Elf normal)
//     0x5A  entity attack target (opcode 0x1a)
//     0x5C  sit down
//     0x5D  skill anim #1 (DK, no mount)
//     0x5E  skill anim #1 (DW, no mount)
//     0x5F  skill anim #2 (DK)
//     0x60  skill anim #2 (DW)
//     0x61  skill anim #3 (DK)
//     0x62  skill anim #3 (DW)
//     0x65  skill anim #4 (DK)
//     0x66  skill anim #4 (DW)
//     0x67  skill anim #5 (DK)
//     0x68  skill anim #5 (DW)
//     0x69  skill anim #6 (DK)
//     0x6A  skill anim #6 (DW)
//     0x6B  skill anim #7 (DK)
//     0x85  magic staff attack (normal)
//     0x87  magic staff attack (tipo 4)
//     0x89  bow/special attack (DK)
//     0x8A  bow/special attack (DW)
//     0x8B  horse attack #1 (DK)
//     0x8C  horse attack #1 (DW)
//
// ─── ENTITY_MELEEATTACKSTART (legacy helper; no verified FUN mapping) ───────────────────────────────────────────────
//
//   void Entity_MeleeAttackStart(intptr_t entity_ptr):
//     SetAttackSpeed()                      — reset sonido/efecto global
//     Entity_SetAnimation(entity, 0x57)   — anim de ataque melee
//     entity[+0x108] = 5.0f              — frame time de ataque
//     entity[+0x7C]  = 3                 — attack_state = atacando
//     entity[+0x164] = 1.0f             — attack_intensity
//     CreateEffect(0x498,               // efecto 0x498 = slash/hit particle
//                  world_x, world_z, entity[+0xE8], ...)
//     PlayBuffer(0x58, 0, 0)           — UI event: mostrar daño recibido
//
//   CreateEffect @ aprox 0x00460dc0 = Particle_Spawn(effect_id, x, z, height, ...)
//   Efecto 0x498 = impacto de golpe melee (espada/hacha)
//
// ─── ENTITY_ATTACKEFFECT (0x004741e0) ──────────────────────────────────────────────────────────────────────────
//
//   void Entity_AttackEffect(intptr_t entity_ptr, int slot):
//     // Obtiene transform del hueso del arma
//     bone_data = ModelsBase + entity[+0x02] * 0xBC   // entity def
//     bone_idx  = entity[+0x274 + slot * 0x18]           // hueso del slot
//     GetBoneTransform(bone_data, bone_idx, entity[+0x114], out_pos, ...)
//
//     // Spawn de 2 partículas de estela de arma
//     color = {1.0, 0.5, 0.2}                            // naranja
//     Particle_Spawn(0x4CF, out_pos, entity[+0x1C], color, slot, 0.0, entity)
//     Particle_Spawn(0x4CF, out_pos, entity[+0x1C], color, slot+2, 0.0, entity)
//
//   Efecto 0x4CF = estela de filo (blade trail), spawn doble para efecto más amplio.
//   entity[+0x1C] = world_z (altura)
//
// ─── OPCODE 0x12 — ENTITY ATTACK EVENT ──────────────────────────────────────────────────────────────────────────
//
//   void PacketHandler_0x12(void* pkt, uint len)  [FUN_00429690]:
//     Itera count = pkt[1] entidades.
//     Para cada entrada (stride ~0x16 bytes):
//
//     entity_id = byte[-0x12]*256 + byte[-0x11] & 0x7FFF
//     flags     = byte[offset]            // packed byte
//     attack_type = flags >> 4            // 0..15
//     attack_sub  = flags & 0xF           // subtipo
//
//     entity_ptr = CreateCharacter(entity_id, 0x186)
//       — busca entidad tipo 0x186 (player) por ID
//
//     entity[+0x2BC] = (flags & 0x10 | attack_type) >> 1  // combo index
//     entity[+0x1BD] = 0                                    // reset
//     entity[+0x2EA] = byte_dir                             // dirección
//     entity[+0x21]  = 1                                    // is_attacking = true
//     entity[+0x306] = target_grid_x
//     entity[+0x307] = target_grid_y
//     entity[+0x24]  = (angle_byte >> 4 - 1.0f) * 45.0f
//
//     // Dispatch por subtipo:
//     switch (attack_sub):
//       1: Entity_MeleeAttackStart(entity)
//              + slot-buffer management (max 9 slots, PacketBufSlotCount)
//       2: anim = (attack_type==4) ? 0x87 : 0x85  — Entity_SetAnimation
//       3: anim = (attack_type==4) ? 0x8C : 0x8B  — Entity_SetAnimation
//       4: anim = (attack_type==4) ? 0x8A : 0x89  — Entity_SetAnimation
//
//     // FUN_0043bde0(target_info, entity) = Entity_SetTarget (atualiza objetivo)
//     // Verifica "webzen" token con FindTextA — anti-cheat check
//     // entity[+0x388/38C] = target_grid X/Y as float
//
//   CreateCharacter @ 0x0045bfa0 = Entity_FindByIdAndType(id, entity_type)
//   FUN_0043bde0 @ 0x0043bde0 = Entity_SetTarget(target_info, entity)
//   FindTextA @ 0x004977f0 = AntiCheat_ValidateToken(data, "webzen", '\0')
//
// ─── OPCODE 0x13 — ENTITY POSITION (COMBAT MOVE) ──────────────────────────────────────────────────────────────────────────
//
//   void PacketHandler_0x13(void* pkt, ...)  [FUN_0042a230]:
//     Itera count = pkt[4] entidades (stride 9 bytes):
//
//     entity_id = byte[-1]*256 + byte[-2] & 0x7FFF
//     entity_ptr = CreateMonster(move_type, grid_x, grid_y, entity_id, 0)
//       — busca/spawna entidad por ID, tipo y posición
//
//     FUN_0043bde0(flags, entity)    — Entity_SetTarget (actualiza objetivo del mapa)
//     entity[+0x388] = (float)grid_x  // PositionX
//     entity[+0x38C] = (float)grid_y  // PositionY
//     entity[+0x306] = grid_x (byte)
//     entity[+0x307] = grid_y (byte)
//     entity[+0x24]  = facing_angle
//
//     Si entity_id >> 15 == 0 (not NPC-high flag):
//       FUN_0043d3e0 + HashTable ops — actualiza posición "segura"
//
//   CreateMonster @ 0x0045ccf0 = Entity_FindOrSpawn(move_type, gx, gy, id, flag)
//
// ─── OPCODE 0x15 — ENTITY SPAWN / STATE UPDATE ──────────────────────────────────────────────────────────────────────────
//
//   void PacketHandler_0x15(void* pkt)  [FUN_0042acc0]:
//     entity_id   = byte[3]*256 + byte[4] & 0x7FFF
//     flags_byte  = byte[5]
//     entity_ptr  = Entity_FindById(entity_id)
//
//     bits de flags_byte:
//       bit 4 = flag_4 (local_28)
//       bit 5 = flag_5 (local_1c)
//       bit 6 = flag_6 (local_24)
//       bit 7 = flag_7 (local_20, warp)
//
//     Si bit15 de entity_id set (warp/teleport):
//       SetPlayerShock(entity, target_pos)   — Entity_TeleportStart
//       FUN_004792c0(entity+4, target, ...) — TeleportAnimation
//       entity[+0x2BE] = (ushort)new_pos
//       Si entity_id != HeroKey (local player): return
//       // Si es el jugador local: actualiza g_CharData también
//     Else:
//       Actualiza posición normal (entity[+0x10/14/24])
//       SetPlayerShock + state update
//
//   HeroKey = local player entity ID
//   SetPlayerShock @ 0x00444b60 = Entity_TeleportStart
//
// ─── OPCODE 0x16 — SKILL USE ──────────────────────────────────────────────────────────────────────────
//
//   void PacketHandler_0x16(void* pkt, int param_2)  [FUN_0042db60]:
//     Si param_2 == 0 (primera llamada):
//       Construye respuesta handshake con clave XOR {0xe7,0x6d,0x3a,...}
//       (misma clave que login, 28 bytes)
//       opcode de respuesta: [0xC1][4][0xF1][1] XOR-encriptado — enviar
//       — Este es el ACK de "request skill use" al servidor
//
//     Si param_2 != 0 (procesado):
//       Proceso normal del skill:
//       - Lee skill_id, target_id, caster_id del paquete
//       - CreateEffect(effect_id, ...) — spawn efecto visual del skill
//       - SetAction(entity, skill_anim) — animación del caster
//       - Actualiza buffers de skill en entidades afectadas
//
//   La función tiene 582 líneas y maneja todos los skills del juego.
//   Pattern: param_2==0 — ACK path; param_2!=0 — effect application path
//   (mismo patrón que PacketHandler_0x1e y PacketHandler_0x19)
//
// ─── OPCODE 0x17 — ENTITY DEATH ──────────────────────────────────────────────────────────────────────────
//
//   void PacketHandler_0x17(void* pkt)  [FUN_0042f030]:
//     entity_id  = byte[3]*256 + byte[4]
//     entity_ptr = CharactersClient + Entity_FindById(entity_id) * 0x394
//
//     entity[+0x2FD] = 1    // is_dead = true
//     entity[+0x2EC] = 0    // attack_cleared = 0
//
//     // F??sica ragdoll solo en sub-estado 0x0B..0x10:
//     if (World >= 0x0B && World <= 0x10):
//       tile_flags = TerrainWallFlags[Terrain_GetTileIndex(grid_x, grid_y)]
//       if (tile_flags & 0x20):    // tile flag = "ragdoll zone"
//         entity[+0x304] = 0
//         entity[+0x195] = 1       // ragdoll_active = true
//         entity[+0xD8]  = rand()%10 + offset_x     // x_offset random
//         entity[+0xCC]  = rand()%20 + offset_y     // y_offset random
//         entity[+0x1A0] = ±(rand()%10 + 2.0f)     // vel_z (knockback)
//           negativo si tile bit izquierdo set, positivo si derecho
//         entity[+0x198] = 0        // vel_x = 0
//         entity[+0x19C] = 0        // vel_y = 0
//         entity[+0x24]  = entity[+0x1A0]  // facing = vel_z (para rotación)
//         entity[+0xC0]  = rand()%6 + 1.5f  // spin_rate
//         entity[+0xC4]  = ±(rand()&1) + 1.3f // spin_y
//         entity[+0x1A4] = entity[+0x10]   // death_pos_x = world_x
//         entity[+0x1A8] = entity[+0x14]   // death_pos_y = world_y (= 45 decimal)
//         entity[+0x1AC] = entity[+0x18]   // death_pos_z = world_z
//         entity[+0x1A8] = rand()%45       // y override (altura de lanzamiento)
//
//     Si entity_ptr == Hero (jugador local):
//       clearMatchInfo()    // PlayerDeath_Handler
//
//   Terrain_GetTileIndex @ 0x004f6c40 = Terrain_GetTileIndex(grid_x, grid_y)
//   TerrainWallFlags = terrain tile flags array (per-tile bytes)
//   clearMatchInfo @ 0x0047eb80 = PlayerDeath_Handler
//
// ─── OPCODE 0x18 — ENTITY SKILL ANIMATION ──────────────────────────────────────────────────────────────────────────
//
//   void PacketHandler_0x18(void* pkt)  [FUN_0042b4f0]:
//     entity_id  = byte[3]*256 + byte[4]
//     skill_id   = byte[6]
//     entity_ptr = CharactersClient + Entity_FindById(entity_id) * 0x394
//
//     // Actualiza posición desde grid guardado en entity:
//     entity[+0x24]  = (byte[5] - 1.0f) * 45.0f  // facing
//     entity[+0x10]  = entity[+0x306] * tile_size + offset       // world_x
//     entity[+0x14]  = entity[+0x307] * tile_size + offset       // world_y
//     entity[+0x2EC] = 0                                          // attack_cleared
//
//     switch (skill_id):
//       0x12:  Entity_SetAnimation(entity, 0x5C)  // sit anim
//              UI_FireEvent(0x51)                 // sit UI update
//
//       0x64:  SetPlayerAttack(entity)               // Entity_SelectTarget
//              AttackPlayer = entity_idx           // global selected entity
//              entity[+0x2F5] = 1                  // SkillStage
//              entity[+0x108] = 0                  // reset frame
//              entity[+0x310] = 0xFFFF             // clear attack target
//
//       0x65:  mismo que 0x64 (death select?)
//
//       0x66:  Entity_SetWalkAnimation(entity)    // reset to walk
//       0x67:  Entity_SetWalkAnimation(entity)
//
//       0x6C:  (break, sin acción)
//
//       0x6D:  // DK: 0x8B, DW: 0x8C (horse attack #1)
//              if (entity[+0x1BC] & 7) != 2: anim = 0x8B
//              else:                          anim = 0x8C
//              Entity_SetAnimation(entity, anim)
//
//       0x6E:  anim = (entity[+0x1BC] & 7 != 2) ? 0x89 : 0x8A
//       0x6F:  anim = (entity[+0x1BC] & 7 != 2) ? 0x5D : 0x5E
//       0x70:  anim = (entity[+0x1BC] & 7 != 2) ? 0x5F : 0x60
//       0x71:  anim = (entity[+0x1BC] & 7 != 2) ? 0x61 : 0x62
//       0x72:  anim = (entity[+0x1BC] & 7 != 2) ? 0x67 : 0x68
//       0x73:  anim = (entity[+0x1BC] & 7 != 2) ? 0x65 : 0x66
//       0x74:  anim = (entity[+0x1BC] & 7 != 2) ? 0x69 : 0x6A
//       0x75:  anim = (entity[+0x1BC] & 7 != 2) ? 0x6B : ...
//
//       default: Entity_SetAnimation(entity, skill_id)  // anim directa
//
//   Entity[+0x1BC] & 7 = clase de la entidad (0=DK, 1=DW, 2=Elf, 3=MG)
//   SetPlayerAttack @ 0x00444410 = Entity_SelectTarget(entity)
//   AttackPlayer = global índice de entidad atacante/seleccionada
//
// ─── OPCODE 0x1A — ATTACK TARGET SET ──────────────────────────────────────────────────────────────────────────
//
//   void PacketHandler_0x1a(void* pkt)  [FUN_0042d780]:
//     entity_id      = byte[3]*256 + byte[4]
//     entity_idx     = Entity_FindById(entity_id)
//     entity_ptr     = CharactersClient + entity_idx * 0x394
//
//     AttackPlayer = entity_idx   // global: índice del atacante activo
//
//     CreateMagicShiny(entity_ptr, 0)  // Entity_AttackEffect (weapon bone trail x2)
//     UI_FireEvent(0x58)           // mostrar UI de combate (damage overlay)
//     Entity_SetAnimation(entity_ptr, 0x5A)  // anim 0x5A = target acquired
//
//     entity[+0x302] = nuevo estado (HashTable update anti-tamper)
//
// ─── OPCODE 0x1E — SKILL REQUEST (client→server ACK path) ───────────────────────────────────────────────────────────────
//
//   void PacketHandler_0x1e(void* pkt, ?, int first_call)  [FUN_0042cd10]:
//     Mismo patrón que opcode 0x16 y 0x19:
//     Si first_call == 0: construye y envía ACK con XOR key {0xe7,0x6d,...}
//     Si first_call != 0: procesa datos del skill (580 líneas)
//
// ─── OPCODE 0x1F — SKILL RESULT ──────────────────────────────────────────────────────────────────────────
//
//   FUN_0042a530 — no decompilado aún, ~similar a 0x20
//
// ─── OPCODE 0x20 — GROUND ITEM SPAWN ──────────────────────────────────────────────────────────────────────────
//
//   void PacketHandler_0x20(void* pkt)  [FUN_0042f240]:
//     count = byte[4]
//     Itera count entradas:
//
//     entity_id = byte[0]*256 + byte[1] & 0x7FFF
//     grid_x    = byte[2]
//     grid_y    = byte[3]
//     is_mine   = entity_id >> 15    // bit15 = ítem del jugador local
//     item_raw  = &byte[9-stride_offset]
//
//     world_x = (grid_x + HalfScaleBits) * GridToWorldScaleBits
//     world_y = (grid_y + HalfScaleBits) * GridToWorldScaleBits
//
//     CreateItem(&GroundItemArray + entity_id*0x204, item_raw, world_x, is_mine)
//       — GroundItem_Spawn(slot_ptr, item_data, pos, ownership_flag)
//
//     item_type = Item_GetType(item_raw)
//     stride    = (item_type == 0x1CF) ? 9 : 8  // Jewel of Chaos = stride 9
//
//   GroundItemArray = ground items array (stride 0x204 por slot, max 1000 slots)
//   CreateItem @ 0x005032f0 = GroundItem_Spawn(slot, item_raw, world_pos, is_mine)
//
// ─── OPCODE 0x22 — PLAYER HP/MP UPDATE ──────────────────────────────────────────────────────────────────────────
//
//   void PacketHandler_0x22(uint param_1)  [FUN_0042f360]:
//     byte[3]:
//       0xFF: no-op
//       0xFE: HashTable decode de g_CharData — actualiza stats del personaje
//       Otro: actualiza HP/MP en tabla de inventario/CharData por slot < 0x0C
//
//   Probablemente: opcode de respuesta a poción usada o daño recibido.
//
// ─── OPCODE 0x23 — EQUIP RESPONSE / ITEM RESULT ──────────────────────────────────────────────────────────────────────────
//
//   void PacketHandler_0x23(void* pkt)  [FUN_0042f690]:
//     byte[3] == 0: Item_ReturnPickedItem() + UnknownFloat_00559680 = -1  — inventory reset
//     byte[4] < 0x0C: decode g_CharData — equipment slot update
//
//   Item_ReturnPickedItem @ 0x004cd3b0 = Inventory_Reset (limpia estado del inventario UI)
//
// ─── PACKET DE ATAQUE CLIENTE→SERVIDOR ──────────────────────────────────────────────────────────────────────────
//
//   El cliente envía ataques (no hay función explícita documentada aún, pero
//   se infiere de los handlers de respuesta):
//
//   [0xC1][len][0x1C][target_id_high][target_id_low][dir][skill_id]
//   o similar — servidor responde con opcode 0x12 (attack event) para todos
//   los clientes en rango.
//
// ─── PIPELINE DE COMBATE COMPLETO ──────────────────────────────────────────────────────────────────────────
//
//   1. Jugador hace click en monstruo — Input.cpp captura click
//   2. Cliente envía paquete de ataque (0x1C o F1/xx)
//   3. Servidor procesa daño con algoritmo de stats (CharData_RecalcStats)
//   4. Servidor envía a todos en rango:
//      — 0x13 (entity position update, monstruo se mueve hacia atacante)
//      — 0x12 (entity attack event, activa anim de ataque)
//         ─── PacketHandler_0x12 — Entity_MeleeAttackStart (si sub==1)
//              ─── Entity_SetAnimation(0x57)
//              ─── Particle_Spawn(0x498) — efecto de golpe
//              ─── UI_FireEvent(0x58)    — UI de daño
//      — 0x1A (attack target set, muestra quién ataca a quién)
//      — 0x17 (entity death, si HP == 0)
//         └── entity[+0x2FD] = 1
//         ─── Ragdoll si zona PvP (tile flag 0x20)
//         ─── PlayerDeath si es local player
//   5. Skills/magia:
//      — Cliente envía skill request (opcode 0x1E)
//         ─── PacketHandler_0x1e manda ACK con XOR handshake
//      — Servidor responde con 0x16/0x18 (skill use + anim)
//         ─── PacketHandler_0x18 — Entity_SetAnimation(skill_anim)
//   6. ítems dropean:
//      — Servidor envía 0x20 (ground item spawn)
//         ─── GroundItem_Spawn(GroundItemArray + id*0x204, ...)
//
// ─── GLOBALS ──────────────────────────────────────────────────────────────────────────
//
//   AttackPlayer   — índice de entidad en combate activa (atacante / seleccionada)
//   HeroKey   — entity ID del jugador local
//   GroundItemArray   — ground items array (stride 0x204, max 1000)
//   ModelsBase   — entity definitions table (stride 0xBC, +0x26 = max_anim)
//   TerrainWallFlags   — terrain tile flags array (per-tile bytes, flag 0x20 = ragdoll)
//   1.0f   — angle bias constant (offset para normalizar ??ngulo byte)
//   45.0f   — angle scale (byte — radianes: (byte - bias) * scale)
//   GridToWorldScaleBits   — tile_size (grid — world units)
//   HalfScaleBits   — tile_offset (0.5 en grid)
//
// ─── CROSS-REFERENCE ──────────────────────────────────────────────────────────────────────────
//
//   PacketHandler_0x12  @ 0x00429690  — Entity attack event
//   PacketHandler_0x13  @ 0x0042a230  — Entity combat position
//   PacketHandler_0x15  @ 0x0042acc0  — Entity spawn/teleport
//   PacketHandler_0x16  @ 0x0042db60  — Skill use (ACK + apply)
//   PacketHandler_0x17  @ 0x0042f030  — Entity death + ragdoll
//   PacketHandler_0x18  @ 0x0042b4f0  — Skill animation dispatch
//   PacketHandler_0x19  @ 0x0042bca0  — Magic/skill effect (889 lines)
//   PacketHandler_0x1a  @ 0x0042d780  — Attack target set
//   PacketHandler_0x1e  @ 0x0042cd10  — Skill request (ACK path)
//   PacketHandler_0x1f  @ 0x0042a530  — Skill result (no decompilado)
//   PacketHandler_0x20  @ 0x0042f240  — Ground item spawn
//   PacketHandler_0x22  @ 0x0042f360  — HP/MP update
//   PacketHandler_0x23  @ 0x0042f690  — Equip/inventory result
//   Entity_SetAnimation @ 0x0043e820  — set anim con bounds check
//   Entity_MeleeAttackStart — legacy helper; no verified FUN mapping.
//   Entity_AttackEffect @ 0x004741e0  — weapon bone trail particles
//   Entity_FindByIdAndType @ 0x0045bfa0
//   Entity_FindOrSpawn  @ 0x0045ccf0
//   Entity_SetTarget    @ 0x0043bde0
//   Entity_TeleportStart @ 0x00444b60
//   Entity_SelectTarget @ 0x00444410
//   Entity_SetWalkAnimation @ 0x004430c0
//   PlayerDeath_Handler @ 0x0047eb80
//   Terrain_GetTileIndex @ 0x004f6c40
//   GroundItem_Spawn    @ 0x005032f0
//   Particle_Spawn      @ 0x00460dc0
//   AntiCheat_Validate  @ 0x004977f0
//   Inventory_Reset     @ 0x004cd3b0
//   CharData_RecalcStats @ 0x0047e3c0



static BYTE Combat_ResolveQueuedSkillId97k();
static int Combat_GetSkillRange97k(int skillType);
static void Combat_SeedRuntimeState97k(int skillType, int targetIdx);
static void Combat_SendPartyRecall97k(char* entity, int targetIdx,
                                      BYTE destinationX, BYTE destinationY);
// Emisor puro del C1:09:1E nativo del 0.97k.  Los tres bytes finales son los
// campos 6/7/8 del payload; las etiquetas Angle/Dest/Tpos proceden de 5.2 y no
// se usan como semantica del port.  La animacion la hace cada case por su cuenta
// porque IDA usa combinaciones distintas
// (SetAction solo, SetAttackSpeed+SetAction, o SetPlayerMagic).
static void Combat_SendDuration1E_97k(char* entity, int skillType,
                                      BYTE field6, BYTE field7, BYTE field8,
                                      int packetX = -1, int packetY = -1);
static void Combat_SendPlainPacket97k(BYTE* pkt, int len);

// Base de la grilla de inventario — la usa el feedback sonoro del mana-scroll de Attack.
// Defined in src/HUD_Pass3.cpp.
extern "C" BYTE OffsetInventoryItems[];

// IDA: SendMove @ 0x00491C40 — Send_MovePacket(entity_ptr, player_entity_ptr)
// Sends opcode 0x10 movement packet: C1 len 10 wp_count target_x target_y facing path[wp_count]
// Codifica con XOR usando la clave hardcodeada de 32 bytes. Saltea si la entidad tiene el bit 0x20 en +0x78.
// wp_count se limita a 0xe. Setea MouseUpdateTimeMax = pkt_size_code.
// IDA: SendMove (0x00491C40) L436-788 — moverse con una ventana de NPC abierta
// la cierra (el personaje igual camina: MuEmu no chequea la interfaz en
// CGMoveRecv). Cada ventana avisa al server con su propio paquete.
// Desviaciones del DLL aplicadas: sin el SetCursorPos de LABEL_168 (NOP en
// 0x492EBD/0x492EDB, "Fix move cursor") y el 0x31 de la tienda lo manda
// CloseInventoryRelatedWindows (FixShopNpcClose, hook en 0x4CBB15).
extern "C" int g_bServerDivisionEnable;
extern "C" int g_bServerDivisionAccept;
void __fastcall CSQuest_clearQuest(void* param_1);
extern "C" void Net_SendNpcTalkClose(void);
extern "C" int g_GoldenArcherCustom;
static void SendMove_CloseWindows97k(void)
{
    const bool questPanel = g_csQuest &&
        *(char*)((uintptr_t)g_csQuest + 0x1c87f) != 0;       // g_csQuest + 116863
    if (!ShopOpened && !WarehouseOpened && !TradeOpened && !ChaosMixOpened &&
        !EventWindowOpened && !GoldenArcherOpenType && !questPanel && !g_bServerDivisionEnable) {
        return;
    }

    if (TradeOpened) {
        const BYTE pkt[3] = { 0xC1, 0x03, 0x3D };            // cancelar trade (C3)
        gNetwork.Send(pkt, sizeof(pkt));
    } else if (WarehouseOpened) {
        if (!ItemMoveInFlightFlag) {                                 // EquipmentItem
            InventoryOpened = 0;
            CloseInventoryRelatedWindows();
            if ((int)ItemPickedFlag > 0) Item_ReturnPickedItem();
            const BYTE pkt[3] = { 0xC1, 0x03, 0x82 };        // cerrar baul
            gNetwork.SendC1(pkt, sizeof(pkt));
        }
    } else if (ChaosMixOpened) {
        if (!Connection_Check(OffsetMixItems, 8, 4) || (int)ItemPickedFlag > 0) {
            UIChatLogWindow_AddText("", GlobalText[593], 2);
        } else {
            const BYTE pkt[3] = { 0xC1, 0x03, 0x87 };        // cerrar Chaos Machine
            gNetwork.SendC1(pkt, sizeof(pkt));
        }
    } else if (GoldenArcherOpenType) {                               // g_bEventChipDialogEnable
        // Evento propio del server: fix del DLL (SendMove_GoldenArcherFixClose,
        // hook en 0x492AD2), cerrar ventanas y mandar 0x31.  Original: [C1][03][97].
        CloseInventoryRelatedWindows();
        if (g_GoldenArcherCustom) {
            Net_SendNpcTalkClose();
        } else {
            const BYTE pkt[3] = { 0xC1, 0x03, 0x97 };
            gNetwork.SendC1(pkt, sizeof(pkt));
        }
        if (GoldenArcherOpenType == 3) {
            ClearInput(0);
            InputEnable = 0;                                // InputEnable
            GoldInputEnable = 0;                                // GoldInputEnable
            InputGold = 0;                                // InputGold
            StorageGoldFlag = 0;                                // StorageGoldFlag
            GoldenArcherLuckyNumberTicket = 0;                                // g_bScratchTicket
        }
        GoldenArcherOpenType = 0;
        InventoryOpened = 0;
    } else if (ShopOpened && !EventWindowOpened) {
        CloseInventoryRelatedWindows();
        InventoryOpened = 0;
    } else if (!ShopOpened && !EventWindowOpened) {
        if (questPanel)
            CSQuest_clearQuest(reinterpret_cast<void*>(uintptr_t(g_csQuest)));
        else if (g_bServerDivisionEnable) {
            // DESVIACION (compatibilidad MuEmu): IDA solo cierra del lado del
            // cliente, pero NpcServerTransfer deja Interface.use = 1 y solo el
            // 0x31 lo libera (los botones de la ventana ya lo mandan).  Mismo
            // criterio que el Golden Archer.
            const BYTE closePkt[3] = { 0xC1, 0x03, 0x31 };
            gNetwork.SendC1(closePkt, sizeof(closePkt));
            CloseInventoryRelatedWindows();
            g_bServerDivisionEnable = 0;
            g_bServerDivisionAccept = 0;
        }
    } else {                                                 // ventana de eventos
        const BYTE pkt[3] = { 0xC1, 0x03, 0x31 };
        gNetwork.SendC1(pkt, sizeof(pkt));
        CloseInventoryRelatedWindows();
        InventoryOpened = 0;
    }

    // LABEL_168 (sin el SetCursorPos, ver arriba).
    MouseUpdateTimeMax = 6;                                        // MouseUpdateTimeMax
    MouseLButton = 0;
}

// Desviación: con items en la Chaos Machine el héroe no camina. El original
// muestra GlobalText[593] ("Cierre el inventario luego de mover sus items al
// inventario", ver SendMove_CloseWindows97k) pero camina igual, y el server
// lo devuelve a su lugar (la ventana sigue abierta del lado server). Con la
// ruta local ya activa, el cliente seguía caminando hasta el destino.
// Separado del envío para que el harness de SendMovePointer pueda stubearlo.
static bool SendMove_ChaosBoxBlocks97k(const CHARACTER* character)
{
    if ((const char*)character != (const char*)Hero || !ChaosMixOpened)
        return false;
    if (Connection_Check(OffsetMixItems, 8, 4) && (int)ItemPickedFlag <= 0)
        return false;
    UIChatLogWindow_AddText("", GlobalText[593], 2);
    return true;
}

void __cdecl Combat_SendMovePathPacket(CHARACTER* character, const OBJECT* object)
{
    auto* param_1 = reinterpret_cast<unsigned char*>(character);
    const auto* param_2 = reinterpret_cast<const unsigned char*>(object);
    // Saltea si la entidad en param_2+0x78 tiene el flag 0x20 seteado (entidad ocupada/bloqueada)
    if ((*(unsigned char*)(param_2 + 0x78) & 0x20) == 0x20)
        return;

    // Desviación: con items en la Chaos Machine no se camina (ver el helper).
    if (SendMove_ChaosBoxBlocks97k(character)) {
        AsCharacter(param_1)->PathNum = 0;
        return;
    }

    unsigned char wpCount = AsCharacter(param_1)->PathNum;
    if (wpCount < 3)
        MouseUpdateTimeMax = 0;
    else if (wpCount == 3)
        MouseUpdateTimeMax = 5;
    else
        MouseUpdateTimeMax = (unsigned int)wpCount * 3 + 4;

    // IDA sigue aunque no haya camino (activa la ruta y cierra ventanas), pero
    // ahi solo se llama tras un PathFinding exitoso. Se conserva como resguardo:
    // un llamado sin camino reactivaria la ruta vieja.
    if (wpCount == 0)
        return;
    {
    if (wpCount > 0xe)
        wpCount = 0xe;

    // Per IDA decompile Combat_SendMovePathPacket + server CGMoveRecv:
    //   path[0] = (dir0 << 4) | (wpCount - 1)
    //   path[1..] cada byte packs 2 dirs: high=dir[2k+1], low=dir[2k+2]
    //   total length = 5 + ((wpCount >> 1) + 1) bytes
    unsigned char pkt[16];
    memset(pkt, 0, sizeof(pkt));
    pkt[0] = 0xC1;
    // length set abajo
    pkt[2] = 0x10;        // PROTOCOL_CODE1 (move opcode)
    // pkt[3]/pkt[4] son `entity[+0x357]` y `entity[+0x366]` = path_wp_x[0]/path_wp_y[0]
    // (= START de la path = current grid pos), NO entity[+0x306]/[+0x307]
    // (= target del último move server-confirmed). Server lee pkt[3]/[4] como
    // PathX[0] y camina PathX[1..PathCount-1] aplicando los dirs.
    pkt[3] = *(unsigned char*)&((CHARACTER*)(uintptr_t)(param_1))->PathX[0]; // path_wp_x[0] = start grid X
    pkt[4] = *(unsigned char*)&((CHARACTER*)(uintptr_t)(param_1))->PathY[0]; // path_wp_y[0] = start grid Y

    // Compute directions (8-dir Mu standard: 0=W, 1=SW, 2=S, 3=SE, 4=E, 5=NE, 6=N, 7=NW).
    BYTE pathDir[16] = {};
    int  numDir = 0;
    for (int i = 0; i < wpCount && i < 16; i++) {
        BYTE px = (i == 0)
            ? AsCharacter(param_1)->TargetX
            : *(unsigned char*)(param_1 + EntityOffset(0x357) + i - 1);
        BYTE py = (i == 0)
            ? AsCharacter(param_1)->TargetY
            : *(unsigned char*)(param_1 + EntityOffset(0x366) + i - 1);
        BYTE nx = *(unsigned char*)(param_1 + EntityOffset(0x357) + i);
        BYTE ny = *(unsigned char*)(param_1 + EntityOffset(0x366) + i);
        int dx = (int)nx - (int)px;
        int dy = (int)ny - (int)py;
        // El dir encoding tiene que matchear el RoadPathTable del server
        // (Util.cpp:19): { (-1,-1), (0,-1), (1,-1), (1,0), (1,1), (0,1), (-1,1), (-1,0) }.
        BYTE dir = 0;
        if      (dx < 0 && dy < 0)  dir = 0;  // NW
        else if (dx == 0 && dy < 0) dir = 1;  // N
        else if (dx > 0 && dy < 0)  dir = 2;  // NE
        else if (dx > 0 && dy == 0) dir = 3;  // E
        else if (dx > 0 && dy > 0)  dir = 4;  // SE
        else if (dx == 0 && dy > 0) dir = 5;  // S
        else if (dx < 0 && dy > 0)  dir = 6;  // SW
        else if (dx < 0 && dy == 0) dir = 7;  // W
        pathDir[numDir++] = dir;
    }

    // path[0] = (dir0 << 4) | (wpCount - 1) — HIGH nibble = direction,
    // LOW nibble = wpCount-1 (server: lpObj->Dir=path[0]>>4, PathCount=path[0]&0xF).
    pkt[5] = (BYTE)((pathDir[0] & 0xF) << 4) | (BYTE)((wpCount - 1) & 0xF);

    // path[1..] each byte packs 2 dirs (HIGH=dir[2k+1], LOW=dir[2k+2]).
    // quedan numDir-1 direcciones por empaquetar, arrancando en pathDir[1].
    for (int i = 1; i < numDir && i < 15; i++) {
        int byteIdx = 5 + ((i + 1) >> 1);
        if ((i & 1) == 1) {
            pkt[byteIdx] = (BYTE)((pathDir[i] & 0xF) << 4);  // high nibble
        } else {
            pkt[byteIdx] |= (BYTE)(pathDir[i] & 0xF);        // low nibble
        }
    }

    // Total length = 5 (C1 LL 10 X Y) + ((wpCount >> 1) + 1) bytes for path.
    unsigned int payloadLen = 5 + ((wpCount >> 1) + 1);
    pkt[1] = (BYTE)payloadLen;

    // El paquete de movimiento es un **C1 plano** (`C1 len 10 X Y path…`): NO usar
    // `gNetwork.Send`, que es el path C3 (pisa pkt[1] con el serial y lo
    // re-enmarca cifrado) y además aplica su propio chain-XOR.
    //
    // Path correcto para C1 (igual que Pkt_Send en Game_EnterWorldTick):
    // chain-XOR y `send()` directo — el hook de send() aplica el MuEmu byte-XOR
    // automáticamente a los C1 planos.
    for (unsigned int i = 3; i < payloadLen; i++) {
        pkt[i] ^= pkt[i - 1] ^ CNetwork::XorKey[i & 0x1f];
    }

    gNetwork.SendRaw((const char*)pkt, (int)payloadLen);
    }

    // IDA 00491C40, justo después del camino de envío por la red:
    // acá se activa la ruta generada localmente. Player_InputTick sólo la
    // avanza/interpola mientras este byte esté seteado.
    if (InGameUiState != 113)
        AsCharacter(param_1)->Movement = 1;

    SendMove_CloseWindows97k();
}

// ──────────────────────────────────────────────────────────────────────────
// IDA: Attack @ 0x0049CBF0 — Attack(c)
//
// Tamaño binario: 62649 bytes (la función más grande del cliente).
// Decompile IDA: 10112 líneas con cientos de stack vars de obfuscation.
//
// PROP??SITO: Despachador de SKILL/ATTACK del HERO. Llamado desde MoveCharacter
// (per-frame del hero) cuando el usuario tiene un click derecho activo o cuando
// auto-attack está enabled. Lee la SKILL EQUIPADA en el slot activo
// (CharacterAttribute[Hero[913] + 87] = iType) y dispatcha por tipo:
//
//   iType <  30  — ataque/skill básico (Item_Equip / SkillElf / fall-through)
//   iType == 16  — SkillTeleport (party)  — packet 0x19 [iType][TgtH][TgtL]
//   iType == 5,6,7,9: skills DK con animación (case 5: Twister)
//   iType == 51  — Twister/triple shot (DK swing)
//   iType == 52  — Cyclone/whirlwind     — packet 0x1E [iType][gridX][gridY][angle][0][0]
//   iType == 26..28 — Heal/Buff (Elf)    — UseSkillElf
//   iType == 47  — Death Stab (DK)       — gated CheckAttack()
//   iType == 48  — Mount-only attack
//
// PACKET LAYOUTS (verified vs IDA disasm):
//
// Packet 0x19 (PMSG_MAGIC_ATTACK / "Skill use targeted"):
//   [0xC1][0x06][0x19][skillID:1][TargetID_hi:1][TargetID_lo:1]
//   Server→client damage broadcast lleva opcode 0x18 con [TgtId][HP%][Dmg].
//
// Packet 0x1E (PMSG_AOE_SKILL / "Skill use directional"):
//   [0xC1][0x09][0x1E][skillID:1][gridX:1][gridY:1][angle:1][unk:1][unk:1]
//   Para Twister/Cyclone, el server hit detecta entities en cone+radio.
//   "angle" = angle_deg * 0.71111113 (= 256/360, dirección packed en byte).
//
// Packet 0x1C (PMSG_TELEPORT):
//   [0xC1][0x05][0x1C][skillID][TargetX:1][TargetY:1]
//
// Packet 0x26 (PMSG_USE_INVITEM):
//   [0xC1][0x04][0x26][slot+12:1][reserved:1]
//   skill que requiere mana: usa scroll de inventario antes de cast.
//
// Packet 0xB0 (PMSG_PARTYRECALL): variante usada en case iType==15.
//
// PACKET DE ATAQUE BÁSICO (sword, fist):
//   NOT in this function. Está en Action() @ 0x0048D640. Esta función SOLO
//   maneja skills (iType >= 1). La detección de hit melee directa se envía
//   desde Action vía opcode 0x11 con (TargetX, TargetY, heading).
//
// DAMAGE RECEIVE PACKETS (server→client, en Net_Process.cpp):
//   0x11 — spawn de monsters/players con HP
//   0x14 — kill confirm + EXP
//   0x16 — muerte + ragdoll spawn (target_dead_flag=1, anim=6)
//   0x17 — HP update (DAT_07d76690 = HP/MaxHP)
//   0x18 — damage display (entity recibió N de daño)
//   0x19 — skill broadcast (otra entidad usó skill ID X sobre target Y)
//   0x1A — entity attack target (anim 0x5A play)
//
// FORMA REAL DEL CFG EN IDA (verificada contra el decompile y el
// disassembly; nuestro port es una reconstruccion POR ID DE SKILL, no una copia
// estructural, y conviene tenerlo presente antes de tocar nada):
//
//   L1236..L1344  prologo comun (EditFlag, alpha, botones, muerto/SafeZone,
//                 iType, Attacking, MouseOnWindow, gate de animacion)
//   L1346..L1484  if ((c+444 & 7) != 0) { CheckTarget(c);
//                    if (CheckWall(heroGX, heroGY, TargetX, TargetY))
//                       for (i = 0; i <= 68; i += 68) {          // LAS DOS MANOS
//                          clase 1/3 -> Item_Equip(c, CharacterMachine+536+i)
//                          clase 2   -> SkillElf  (c, CharacterMachine+536+i)
//                          si devuelve != 0 -> LABEL_146 (return)
//                       } }
//   L1485..L2893  if ((c+444 & 7) == 2)  { rama ELF completa }
//                 (0x0049D1EB: `mov cl,[ebp+1BCh]; and cl,7; cmp cl,2;
//                  jnz 0x0049F195` — o sea el chequeo de mana/scroll y el
//                  dispatch de skills bajos de este bloque son SOLO de Elf)
//   L2894 LABEL_322  if (v183 == 1 || v183 == 3) { rama DK/MG }
//                    switch (iType) { 41, 42, 48, 55, 56, default }
//   L6246         HIBYTE(v1025) = CheckTarget(c);   // <- CheckTarget SI devuelve bool
//   L6247         switch (iType) { 10, 14, 16, ...,
//                                  18/19/20/21/22/23/55/56 -> return;  default }
//   L7960         switch anidado (LABEL_1354): 5, 8, 9, 12, default
//
// El port conserva los gates de clase y el CheckWall previo al bucle de manos,
// pero representa los labels del CFG como helpers con retornos AF_RETURN /
// AF_LABEL_322 en lugar de reproducir los gotos literales.
//
// LIMITACIONES de este port:
//
//   - Anti-tamper hash table ops (sub_4041E0/sub_403F80/sub_404280/sub_404370/
//     sub_404400) están skipped per project policy. En el binario original son
//     refcount + XOR encryption sobre CharacterMachine.
//   - Las XOR keys de packet body (los 32 bytes v998..v1023) están skipped:
//     usamos gNetwork.Send() que ya las aplica via MuEmu::EncryptSend.
//   - Las strings webzen anti-cheat (aWebzen_17..aWebzen_31 = "WEBZEN") son
//     cliente-side anti-mod check; siempre pasan en builds limpios — no port.
//   - Los 65 send-blocks inline (cada uno ~130 líneas C0/C1/C3/C4 wrapping)
//     se reducen a una sola call gNetwork.Send().
//
// CALLER: MoveCharacter — llama esta función cuando el hero
// tiene flag de attack activo. También llamada desde UseSkillWarrior y
// UseSkillElf como fallback continuation.

// Helpers: real names exposed via functions.h
//   Path_FindRoute = PathFinding2(sx, sy, tx, ty, path_buf, radius) — uint
//   CheckAttack() — uint (0 if locked)
//   CheckTarget = CheckTarget(c) — bool
//
// HeroKey se lee del campo +0x1DC de la entidad del héroe (= g_HeroKey que asigna
// Net_Process at JoinServer ACK; see Net_Process.cpp:1294).

// Cooldowns de magia/teleport: se usan los globals del binario, compartidos
// con el resto del cliente:
//   g_dwLatestMagicTick (ya usado por UseSkillWarrior/Wizard)
//   dword_7E11DC8 / DC4  = NpcKeepaliveTick / NpcDialogActiveFlag — los escribe
//                          ReceiveTeleport (0x428210, xref 0x428EBF) y los leen
//                          Attack (0x4AB5E7) y CheckGate (0x4AC6DE).

// 0049CCAA..0049CCF1.  The original keeps these independently of the UI
// timers: they measure how long the right button has remained down.  Keeping
// them local is appropriate for the reconstructed client, where the original
// addresses alias unrelated UI state.
static float g_RightButtonPressSeconds_Attack = 0.0f;
static float g_RightButtonReleaseTime_Attack = 0.0f;

#define g_MouseOnWindow MouseOnWindowFlag   // 0x07D78094, ver Player_InputTick.cpp

// Correspondencia con el decompile de IDA (0049CBF0), para que los nombres
// semanticos de abajo sigan siendo rastreables:
//   entity        = c            (CHARACTER*, el heroe)
//   iType / v13  (id del skill del slot equipado)
//   bSuccess      = Success      (latch del boton derecho)
//   piManaLocal   = piMana       ·  piSkillManaLocal = piSkillMana
//   scrollSlot    = LODWORD(y1)  (retorno de sub_482BE0 / GetItemSlot)
//   movementState = v16          ·  actionState = v17
// Globals del binario original (direccion verificada con ida_xrefs_to):
//   EditFlag 0x07E11D30 · MouseOnWindow 0x07D78094 · Attacking 0x00559C58
//   RButtonPressTime 0x07E11D58 · RButtonPopTime 0x07E11D54
//   SelectedCharacter 0x00559C50 · m_bAutoAttack 0x07E11E18
//   WorldTime 0x05826E08 · MovementSkillTarget 0x07D780A0
//   SelectedSkillSlot 0x07D7809C · CurrentSkill 0x05826D10
//   g_dwLatestMagicTick 0x05826CF4
// ══════════════════════════════════════════════════════════════════════════════
// Bloques del CFG de Attack (0x0049CBF0) reconstruidos como funciones propias.
// El binario los encadena con `goto`; separarlos evita saltos sobre
// inicializaciones sin cambiar el orden ni las condiciones.
//   AF_RETURN     = el bloque termino el tick (los `return` / LABEL_146 de IDA)
//   AF_LABEL_322  = el bloque hizo `goto LABEL_322` (IDA L1881 / L1886)
// ══════════════════════════════════════════════════════════════════════════════
enum Attack_Flow97k { AF_RETURN = 0, AF_LABEL_322 = 1 };

static bool Attack_OutOfRange97k(const char* entity, int range);
static void Attack_UseManaScroll97k();
static Attack_Flow97k Attack_Label240_97k(char* entity, int iType);
static Attack_Flow97k Attack_ElfBranch97k(char* entity, int iType);
static void Attack_WarriorBranch97k(char* entity);
static void Attack_WizardBranch97k(char* entity);
static void Attack_SoulBarrier97k(char* entity, int iType, bool hasTarget);
static void Attack_Label1158_97k(char* entity, int iType, bool hasTarget);
static void Attack_Label1585_97k(char* entity, int iType, bool hasTarget);

// Chequeo de alcance que IDA repite en LABEL_240 (L1811-1813), case 42 (L3766),
// case 55 (L4916), case 16 (L7171) y LABEL_1158 (L7817):
//   sqrt((c+20 - (TargetY*100+50))^2 + (c+16 - (TargetX*100+50))^2) > range*100
static bool Attack_OutOfRange97k(const char* entity, int range)
{
    const float tx = (float)(int)TargetX * 100.0f + 50.0f;   // IDA: TargetX
    const float ty = (float)(int)TargetY * 100.0f + 50.0f;   // IDA: TargetY
    const float dx = *(float*)(entity + 16) - tx;
    const float dy = *(float*)(entity + 20) - ty;
    const float maxDistance = (float)range * 100.0f;
    return (dx * dx + dy * dy) > (maxDistance * maxDistance);
}

// IDA L1507-1749 (y los clones identicos de los cases 41/42/48/55/56 y del
// bloque DW/MG en L5954-6196): sin mana suficiente, intenta gastar un scroll del
// inventario y SIEMPRE aborta el skill.
static void Attack_UseManaScroll97k()
{
    const int scrollSlot = (int)Item_FindQuickSlotByCategory(3);   // IDA: LODWORD(y1) = sub_482BE0(3)
    if (scrollSlot == -1)
        return;
    if (WarehouseOpened || TradeOpened) {
        UIChatLogWindow_AddText("ERROR", GlobalText[474], 2);
        return;
    }
    if (EnableUse > 0)
        return;
    EnableUse = 10;
    // PMSG_ITEM_USE_RECV: [C1][05][26][SourceSlot][TargetSlot]
    unsigned char pkt[5];
    pkt[0] = 0xC1; pkt[1] = 5; pkt[2] = 0x26;
    pkt[3] = (unsigned char)(scrollSlot + 12);
    pkt[4] = 0;
    gNetwork.Send(pkt, 5);
    const int itemType = *(int*)(OffsetInventoryItems + (size_t)scrollSlot * 0x44);
    if (itemType == 448)                       PlayBuffer(33, 0, 0);
    else if (itemType >= 449 && itemType <= 457) PlayBuffer(32, 0, 0);
}

// Siembra que IDA repite en LABEL_240 (L1784-1789), case 16 (L7136-7141) y
// LABEL_1158 (L7781-7787).  Ojo el orden: primero limpia, despues escribe.
static void Attack_SeedSkillTarget97k()
{
    if (SelectedCharacter == -1)
        return;
    SkillModeFlag = 1;                                        // IDA: dword_7D78098
    SelectedSkillSlot = 0;                                        // IDA L1785
    MovementSkillTarget = 0;                                        // IDA L1786: MovementSkillTarget
    const BYTE slot = Hero ? *(BYTE*)&((CHARACTER*)(uintptr_t)(Hero))->CurrentSkill : 0;       // IDA: v133 / v545 / v629
    MovementSkillTarget = (DWORD)SelectedCharacter;
    SelectedSkillSlot = slot;
}

// Envio comun de C1:06:19 con el gate de 300 ms sobre g_dwLatestMagicTick.
static void Attack_SendSkill19_97k(int iType, WORD key)
{
    const DWORD now = Platform::GetTimer().Ticks();
    DWORD elapsed = now - g_dwLatestMagicTick;                      // IDA: g_dwLatestMagicTick
    if (elapsed > 0x80000000u) elapsed = (DWORD)(-(int)elapsed);   // IDA: abs32
    if ((int)elapsed <= 300)
        return;
    g_dwLatestMagicTick = Platform::GetTimer().Ticks();
    BYTE packet[6] = { 0xC1, 6, 0x19, (BYTE)iType,
                       (BYTE)(key >> 8), (BYTE)key };
    gNetwork.Send(packet, sizeof(packet));
}

// Byte `dis` del C3:1E (cases 55 y 56, y Triple Shot).
//
// Verificado a nivel de INSTRUCCION, igual que el sitio gemelo de
// UseSkillWarrior.  El binario calcula los DOS nibbles a partir del
// MISMO delta X, con +8 arriba y -8 abajo.  No es un artefacto de Hex-Rays:
// en 0x00486070 (UseSkillWarrior) la secuencia es literalmente
//     8A 44 24 7C   mov al, [esp+7Ch]      ; TargetX
//     8A 4C 24 10   mov cl, [esp+10h]      ; heroGridX
//     2A C1         sub al, cl             ; UN solo delta
//     8A C8         mov cl, al
//     2C 08         sub al, 8
//     80 C1 08      add cl, 8
//     24 0F         and al, 0Fh            ; nibble bajo  = (delta - 8) & 0xF
//     C0 E1 04      shl cl, 4              ; nibble alto  = (delta + 8) << 4
//     0A C1         or  al, cl
// y Hex-Rays emite la misma expresion en los tres sitios (Attack L4914 y
// L5533, UseSkillWarrior).  O sea es un bug del 0.97k original, no del port.
//
// El DLL de inyeccion lo corrige: `GetDestValue` (Source/Client/Main/Util.cpp:323)
// usa dx para el nibble alto y dy para el bajo, los dos con +8 y clampeados a
// [-8, 7] -- igual que el helper del 5.2 (source/wsclientinline.h:615).  Pero el
// DLL reemplaza el envio ENTERO por su SendRequestMagicContinue, asi que eso es
// una mejora suya, no evidencia sobre el binario.  Por politica del proyecto
// (IDA manda; las mejoras del DLL van al final) se deja la forma original.
//
// Da igual funcionalmente: MuEmu **no lee `dis`**.  CGDurationSkillAttackRecv
// (GameServer/SkillManager.cpp:2047) pasa solo x, y, dir, angle e index[].
static BYTE Combat_GetDestValue97k(int xPos, int /*yPos*/, int xDst, int /*yDst*/)
{
    const BYTE delta = (BYTE)(xDst - xPos);
    return (BYTE)(((BYTE)(delta + 8) << 4) | ((BYTE)(delta - 8) & 0x0F));
}

static BYTE Attack_PackDestination97k(const char* entity)
{
    return Combat_GetDestValue97k((int)*(DWORD *)&AsCharacter(entity)->PositionX,
                                  (int)*(DWORD *)&AsCharacter(entity)->PositionY,
                                  (int)TargetX,
                                  (int)TargetY);
}

// Byte `index` del C3:1E — DLL, los 13 hooks `SendContinue*` de Patchs.cpp:
//     index = CheckAttack() ? *(short *)(CharactersClient + 916*Sel + 0x1DC) : -1;
static int Combat_SkillTargetIndex97k(void)
{
    if (SelectedCharacter < 0 || !CharactersClient)
        return -1;
    if (!CheckAttack())                                  // CheckAttack()
        return -1;
    return (int)*(short*)((char*)(uintptr_t)CharactersClient
                          + CHARACTER_STRIDE * (int)SelectedCharacter + EntityOffset(0x1DC));
}

// ── IDA L1781-2158: LABEL_240 (rama Elf de skills bajos / >36 no-52) ──────────
static Attack_Flow97k Attack_Label240_97k(char* entity, int iType)
{
    Attack_SeedSkillTarget97k();                              // IDA L1782-1790
    const int range = Combat_GetSkillRange97k(iType);         // IDA L1810
    if (Attack_OutOfRange97k(entity, range)) {                // IDA L1813
        if (SelectedCharacter != -1 &&
            *((BYTE*)(uintptr_t)CharactersClient + CHARACTER_STRIDE * (int)SelectedCharacter + 132) == 1) {
            if (Path_FindRoute(AsCharacter(entity)->PositionX, AsCharacter(entity)->PositionY,
                               (int)TargetX, (int)TargetY,
                               (unsigned char*)(entity + EntityOffset(852)), (float)range)) {
                *(char *)&AsCharacter(entity)->Movement = 1;                              // IDA L1827
                *(char *)&AsCharacter(entity)->MovementType = 5;                              // IDA L1828
                // DESVIACION (Fase 5): avisarle al server del camino. El original
                // camina hasta quedar en rango sin mandar el movimiento (mismo bug
                // que el DLL arregla en sub_483780, Patchs.cpp 0x00483AC5), y el
                // server, que ahora valida el inicio de cada camino, lo devolvia.
                Combat_SendMovePathPacket(AsCharacter(entity), AsObject(entity));
            }
        }
        return AF_RETURN;                                     // IDA L1834/1844
    }
    // IDA L1862: CheckWall(c+904, c+908, TargetX, TargetY) && SelectedCharacter != -1
    if (Path_IsLineClear(AsCharacter(entity)->PositionX, AsCharacter(entity)->PositionY,
                         (int)TargetX, (int)TargetY)
        && SelectedCharacter != -1) {
        BYTE* const target = (BYTE*)(uintptr_t)CharactersClient +
                             CHARACTER_STRIDE * (int)SelectedCharacter;    // IDA: CharactersClient[SelectedCharacter]
        if (target[132] == 1 && iType >= 26 && iType <= 28) { // IDA L1864
            Combat_UseElfSkill((intptr_t)entity, (intptr_t)entity);
            return AF_RETURN;                                 // IDA L1867
        }
        if (CheckAttack() && iType == 51) {                  // IDA L1869: CheckAttack()
            if (*(WORD *)&AsCharacter(entity)->Object.Type == 390) {
                const WORD leftWeapon  = *(WORD*)&((CHARACTER*)(uintptr_t)(Hero))->Weapon[0].Type;   // IDA: v181
                const WORD rightWeapon = *(WORD*)&((CHARACTER*)(uintptr_t)(Hero))->Weapon[1].Type;   // IDA: v182
                if ((leftWeapon >= 536 && leftWeapon < 543)
                    || (rightWeapon >= 528 && rightWeapon < 535)
                    || rightWeapon == 545
                    || (leftWeapon >= 544 && leftWeapon <= 546))
                    Combat_UseElfSkill((intptr_t)entity, (intptr_t)entity);
            }
            return AF_LABEL_322;                              // IDA L1881
        }
    }
    if (iType < 26 || iType > 28)
        return AF_LABEL_322;                                  // IDA L1886
    // IDA L1917-2158: Heal / Greater Defense / Greater Damage sobre el heroe.
    Attack_SendSkill19_97k(iType, (WORD)HeroKey);
    SetPlayerMagic(AsCharacter(entity));                     // IDA LABEL_1430: SetPlayerMagic
    return AF_RETURN;
}

// ── IDA L1485-2893: rama ELF (clase 2) ───────────────────────────────────────
static Attack_Flow97k Attack_ElfBranch97k(char* entity, int iType)
{
    BYTE* const attr = (BYTE*)(uintptr_t)CharacterAttributePtr;        // IDA: CharacterAttribute
    if (!attr || !Hero)
        return AF_RETURN;

    int piMana = 0, piSkillMana = 0;                          // IDA: piMana / piSkillMana
    GetSkillInformation(iType, 1, 0, &piMana, 0, &piSkillMana);   // IDA L1504
    if (piMana > (int)*(unsigned short*)(attr + 30)) {        // IDA L1505
        Attack_UseManaScroll97k();
        return AF_RETURN;                                     // IDA LABEL_142
    }
    if (piSkillMana > (int)*(unsigned short*)(attr + 36))     // IDA L1753
        return AF_RETURN;                                     // IDA LABEL_146

    CheckTarget(AsCharacter(entity));               // IDA L1778 (retorno ignorado)

    if (iType >= 30 && iType <= 36) {
        // IDA L2617-2680: invocaciones del arbol Elf.
        if ((int)gMapManager.GetCurrentMap() == 10)                        // IDA L2617: World == 10
            return AF_RETURN;
        Attack_SendSkill19_97k(iType, (WORD)HeroKey);
        SetPlayerMagic(AsCharacter(entity));                 // IDA LABEL_1430
        return AF_RETURN;
    }

    if (iType > 36) {                                         // IDA L2160
        // Solo 52 tiene rama propia; el resto cae en LABEL_240.
        if (iType == 52 && *(WORD *)&AsCharacter(entity)->Object.Type == 390) {     // IDA L2162
            const WORD leftWeapon  = *(WORD*)&((CHARACTER*)(uintptr_t)(Hero))->Weapon[0].Type;    // IDA: v83
            const WORD rightWeapon = *(WORD*)&((CHARACTER*)(uintptr_t)(Hero))->Weapon[1].Type;    // IDA: v84
            const bool weaponOk = (leftWeapon >= 536 && leftWeapon < 543)
                               || (rightWeapon >= 528 && rightWeapon < 535)
                               || rightWeapon == 545
                               || (leftWeapon >= 544 && leftWeapon <= 546);   // IDA L2167-2170
            if (weaponOk && Combat_CheckArrowRequirement()) { // IDA L2175: CheckArrow()
                const int range = Combat_GetSkillRange97k(52);   // IDA L2196
                if (!Attack_OutOfRange97k(entity, range)) {   // IDA L2203
                    AsCharacter(entity)->Object.Angle[2] = CreateAngle(    // IDA L2207: CreateAngle
                        AsCharacter(entity)->Object.Position[0], AsCharacter(entity)->Object.Position[1],
                        AsCharacter(entity)->TargetPosition[0], AsCharacter(entity)->TargetPosition[1]);
                    CurrentSkill = 52;                        // IDA L2237: CurrentSkill
                    const BYTE dir = (BYTE)(int)(AsCharacter(entity)->Object.Angle[2] * 0.71111113f);
                    // IDA L2240-2290: [52][heroGX][heroGY][dir][0][0]
                    Combat_SendDuration1E_97k(entity, 52, dir, 0, 0);
                    SetPlayerAttack(AsCharacter(entity), 0, 0, 0);   // IDA L2579: SetPlayerAttack
                    if (*(WORD *)&AsCharacter(entity)->Object.Type != 390) {        // IDA L2582
                        // IDA L2586-2601.  Hex-Rays muestra la clave del scan como
                        // `HIBYTE(v1025)` y el 6o argumento como `LOWORD(x1)` — dos
                        // slots de pila que reusa —, pero el disassembly (bytes
                        // leidos con ida_get_bytes desde 0x0049E640) los resuelve
                        // a los DOS al mismo byte:
                        //   0049E640  8A 16        mov dl, [esi]     ; esi = c+0x302 (770)
                        //   0049E648  88 54 24 3C  mov [esp+3Ch], dl ; -> base+0x38
                        //   0049E664  88 44 24 3B  mov [esp+3Bh], al ; -> base+0x37
                        //   0049E686  8A 4C 24 37  mov cl, [esp+37h] ; clave del scan
                        //   0049E6AD  8B 44 24 38  mov eax, [esp+38h]; arg6 = SKKey
                        //   0049E6B1  50 6A 00 56 6A 00 57 57 E8 ... call 0x00474BD0
                        // O sea SKKey es el byte de skill encolado `c + 770`.  Los 3
                        // bytes altos de ese slot son basura vieja y dan igual:
                        // CreateArrow (0x00474370 L83-91) solo usa `(_BYTE)SKKey`
                        // — lo compara contra 52 y 51 y lo guarda en CurrentSkill.
                        // El slot de la segunda mano NO viaja como argumento: la
                        // flecha/virote la elige CreateArrow por su cuenta con
                        // `pLeft = *(short *)(CharacterMachine + 604)` (L67).
                        const BYTE queuedSkill = (BYTE)*(char *)&AsCharacter(entity)->Skill;   // IDA: c + 0x302
                        int skillIndex = 0;                   // IDA: v128 / v129
                        while (skillIndex < 20 && attr[87 + skillIndex] != queuedSkill)
                            ++skillIndex;
                        CreateArrows((intptr_t)entity,
                                          (intptr_t)entity, 0,
                                          (WORD)skillIndex, 0, (WORD)queuedSkill);
                    }
                }
            }
        }
        // IDA L2164/2172/2177/2205/2615: todos los caminos vuelven a LABEL_240.
    }

    return Attack_Label240_97k(entity, iType);
}

// ── IDA L2894-5920: LABEL_322, rama DK/MG (clases 1 y 3) ─────────────────────
// Sale por `return` en cada punto donde el binario hace `goto LABEL_932`; ese
// label termina en `break` (IDA L4702), o sea el flujo continua en L5921, que es
// justo lo que hace el caller al llamar despues a Attack_WizardBranch97k.
static void Attack_WarriorBranch97k(char* entity)
{
    const BYTE heroClass = (BYTE)(*(char *)&AsCharacter(entity)->Class & 7);           // IDA: v183
    if (heroClass != 1 && heroClass != 3)
        return;                                               // IDA L2896

    BYTE* const attr = (BYTE*)(uintptr_t)CharacterAttributePtr;
    if (!attr || !Hero)
        return;
    const int iType = attr[*(BYTE*)&((CHARACTER*)(uintptr_t)(Hero))->CurrentSkill + 87];        // IDA L2915
    int piMana = 0, piSkillMana = 0;                          // IDA: v1031 / v1034
    GetSkillInformation(iType, 1, 0, &piMana, 0, &piSkillMana);   // IDA L2916
    if (*(WORD *)&AsCharacter(entity)->Object.Type != 390)
        return;                                               // IDA L2917

    // IDA L2921-2929: mano izquierda vacia, o BACULO en cualquier mano, deja
    // pasar UNICAMENTE el skill 48.  El rango 560..591 son model ids = tipo+400,
    // o sea tipos 160..191 = seccion 5 del item.bmd = Staff (verificado
    // decodificando Data/Local/item.bmd: 560 Skull Staff … 570 Divine Staff of
    // Archangel).  Las LANZAS son 496..527 (tipos 96..127, seccion 3), que es
    // justo el rango que exige Impale en Item_Equip.
    const WORD leftWeapon  = *(WORD*)&((CHARACTER*)(uintptr_t)(Hero))->Weapon[0].Type;            // IDA: v220
    const WORD rightWeapon = *(WORD*)&((CHARACTER*)(uintptr_t)(Hero))->Weapon[1].Type;            // IDA: v221
    if (leftWeapon == 0xFFFF
        || (leftWeapon >= 560 && leftWeapon < 592)
        || (rightWeapon >= 560 && rightWeapon < 592)) {
        if (iType != 48)
            return;
    }
    // IDA L2930-2937: v222 / HIBYTE(v1025) = "alcanza el AG del skill".
    const bool hasAg = (piSkillMana <= (int)*(unsigned short*)(attr + 36));
    const bool lowMana = (piMana > (int)*(unsigned short*)(attr + 30));

    switch (iType) {
    case 41: {                                                // IDA L2940
        AsCharacter(entity)->Object.Angle[2] = CreateAngle(
            AsCharacter(entity)->Object.Position[0], AsCharacter(entity)->Object.Position[1],
            AsCharacter(entity)->TargetPosition[0], AsCharacter(entity)->TargetPosition[1]);
        if (lowMana) { Attack_UseManaScroll97k(); return; }
        if (!hasAg) return;                                   // IDA L3163
        CurrentSkill = (DWORD)iType;                          // IDA L3197
        Combat_SendDuration1E_97k(entity, iType, 0, 0, 0);    // IDA: [41][gx][gy][0][0][0]
        SetAttackSpeed();                                       // IDA LABEL_497: SetAttackSpeed
        SetAction(AsObject(entity), 61);
        *(char *)&AsCharacter(entity)->Movement = 0;
        return;
    }
    case 42: {                                                // IDA L3537
        AsCharacter(entity)->Object.Angle[2] = CreateAngle(
            AsCharacter(entity)->Object.Position[0], AsCharacter(entity)->Object.Position[1],
            AsCharacter(entity)->TargetPosition[0], AsCharacter(entity)->TargetPosition[1]);
        if (lowMana) { Attack_UseManaScroll97k(); return; }
        if (!hasAg) return;                                   // IDA L3762
        if (Attack_OutOfRange97k(entity, Combat_GetSkillRange97k(iType)))
        {
            // IDA L3771: el case 42 es el UNICO de los tres out-of-range de
            // esta rama que ademas apaga el auto-ataque.  Los cases 55 y 56
            // salen derecho a LABEL_932 sin tocar Attacking.
            Attacking = -1;                                // IDA: Attacking = -1
            return;                                           // IDA L3772: goto LABEL_932
        }
        CurrentSkill = (DWORD)iType;                          // IDA L3809
        Combat_SendDuration1E_97k(entity, iType, 0, 0, 0);
        SetAction(AsObject(entity), 62);             // IDA LABEL_930 (sin SetAttackSpeed)
        *(char *)&AsCharacter(entity)->Movement = 0;
        return;
    }
    case 48: {                                                // IDA L4177 — Greater Life
        if (lowMana) { Attack_UseManaScroll97k(); return; }
        if (!hasAg) return;                                   // IDA L4397
        Attack_SendSkill19_97k(iType, (WORD)HeroKey);
        SetAction(AsObject(entity), 63);             // IDA LABEL_811
        *(char *)&AsCharacter(entity)->Movement = 0;
        return;
    }
    case 55:                                                  // IDA L4665
    case 56: {                                                // IDA L5297
        AsCharacter(entity)->Object.Angle[2] = CreateAngle(
            AsCharacter(entity)->Object.Position[0], AsCharacter(entity)->Object.Position[1],
            AsCharacter(entity)->TargetPosition[0], AsCharacter(entity)->TargetPosition[1]);
        if (lowMana) { Attack_UseManaScroll97k(); return; }
        if (!hasAg) return;                                   // IDA L4908 / L5522
        const BYTE packedOffset = Attack_PackDestination97k(entity);  // IDA L4914 / L5533, payload field 7
        if (Attack_OutOfRange97k(entity, Combat_GetSkillRange97k(iType)))
            return;                                           // IDA L4916-4919 / L5534-5537
        // IDA L5541 (solo el 56): payload field 8 = (angle + 180) / 360 * 255.
        const BYTE field8 = (iType == 56)
            ? (BYTE)(int)((AsCharacter(entity)->Object.Angle[2] + 180.0f) * 0.0027777778f * 255.0f)
            : (BYTE)0;
        CurrentSkill = (DWORD)iType;
        // IDA: [skill][heroGX][heroGY][0][packedOffset][field8].
        Combat_SendDuration1E_97k(entity, iType, 0, packedOffset, field8);
        SetAttackSpeed();                                       // IDA LABEL_497 / LABEL_715
        SetAction(AsObject(entity), (iType == 55) ? 61 : 81);
        *(char *)&AsCharacter(entity)->Movement = 0;
        return;
    }
    default:
        return;                                               // IDA L5917: goto LABEL_932
    }
}

// ── IDA L7105-7776: case 16 del segundo switch (Soul Barrier) ────────────────
static void Attack_SoulBarrier97k(char* entity, int iType, bool hasTarget)
{
    if (SelectedCharacter != -1) {
        BYTE* const target = (BYTE*)(uintptr_t)CharactersClient +
                             CHARACTER_STRIDE * (int)SelectedCharacter;    // IDA: v541
        if (target[132] != 1) {                               // IDA L7109
            Attacking = -1;                                // IDA L7111: Attacking = -1
            return;
        }
        if (PartyNumber <= 0)                                 // IDA L7115
            return;
        const char* const targetName = EntityName::Get(target);   // IDA: v542
        size_t nameLen = strlen(targetName);
        if (nameLen == 0) nameLen = 1;
        bool inParty = false;
        for (int partyIndex = 0; partyIndex < PartyNumber; ++partyIndex) {   // IDA L7120-7131
            if (strncmp(Party_GetName(partyIndex), targetName, nameLen) == 0) {
                inParty = true;
                break;
            }
        }
        if (!inParty)
            return;
        *(WORD *)&AsCharacter(entity)->TargetCharacter = (WORD)SelectedCharacter;     // IDA L7133
        Attack_SeedSkillTarget97k();                          // IDA L7134-7141
        const int range = Combat_GetSkillRange97k(iType);     // IDA L7170
        if (Attack_OutOfRange97k(entity, range)) {            // IDA L7173
            if (SelectedCharacter != -1) {
                if (Path_FindRoute(AsCharacter(entity)->PositionX, AsCharacter(entity)->PositionY,
                                   (int)TargetX, (int)TargetY,
                                   (unsigned char*)(entity + EntityOffset(852)), (float)range)) {
                    *(char *)&AsCharacter(entity)->Movement = 1;                          // IDA L7205
                    *(char *)&AsCharacter(entity)->MovementType = 5;                          // IDA L7206
                    // DESVIACION (Fase 5): avisarle al server del camino. El original
                    // camina hasta quedar en rango sin mandar el movimiento (mismo bug
                    // que el DLL arregla en sub_483780, Patchs.cpp 0x00483AC5), y el
                    // server, que ahora valida el inicio de cada camino, lo devolvia.
                    Combat_SendMovePathPacket(AsCharacter(entity), AsObject(entity));
                }
            }
            return;                                           // IDA L7212
        }
        // IDA L7264-7506: C1:06:19 con la key del objetivo, y despues LABEL_1157.
        const WORD targetKey = *(WORD*)((BYTE*)(uintptr_t)CharactersClient +
                                        CHARACTER_STRIDE * (int)MovementSkillTarget + EntityOffset(476));
        Attack_SendSkill19_97k(iType, targetKey);
    } else {
        // IDA L7508-7754: sin objetivo el skill se lanza sobre uno mismo.
        Attack_SendSkill19_97k(iType, (WORD)HeroKey);
    }
    SetPlayerMagic(AsCharacter(entity));                     // IDA LABEL_1157: SetPlayerMagic
    Attack_Label1158_97k(entity, iType, hasTarget);           // IDA: cae en LABEL_1158
}

// ── IDA L7779-7960: LABEL_1158 + LABEL_1354 ──────────────────────────────────
static void Attack_Label1158_97k(char* entity, int iType, bool hasTarget)
{
    Attack_SeedSkillTarget97k();                              // IDA L7780-7788
    const int range = Combat_GetSkillRange97k(iType);         // IDA L7816
    if (Attack_OutOfRange97k(entity, range)) {                // IDA L7819
        if (SelectedCharacter != -1 && CheckAttack()) {      // IDA L7821: CheckAttack()
            if (Path_FindRoute(AsCharacter(entity)->PositionX, AsCharacter(entity)->PositionY,
                               (int)TargetX, (int)TargetY,
                               (unsigned char*)(entity + EntityOffset(852)), (float)range)) {
                *(char *)&AsCharacter(entity)->Movement = 1;                              // IDA L7864
                *(char *)&AsCharacter(entity)->MovementType = 5;                              // IDA L7865
                // DESVIACION (Fase 5): avisarle al server del camino. El original
                // camina hasta quedar en rango sin mandar el movimiento (mismo bug
                // que el DLL arregla en sub_483780, Patchs.cpp 0x00483AC5), y el
                // server, que ahora valida el inicio de cada camino, lo devolvia.
                Combat_SendMovePathPacket(AsCharacter(entity), AsObject(entity));
            }
        }
        return;                                               // IDA L7871
    }
    if (!Path_IsLineClear(AsCharacter(entity)->PositionX, AsCharacter(entity)->PositionY,
                          (int)TargetX, (int)TargetY)) {   // IDA L7930
        Attack_Label1585_97k(entity, iType, hasTarget);       // IDA LABEL_1584 -> LABEL_1585
        return;
    }
    if (SelectedCharacter != -1 && CheckAttack()) {          // IDA L7938-7940
        Combat_UseWizardSkill((intptr_t)entity,
                              (intptr_t)entity);      // IDA L7943: sub_4889D0
    }
    // IDA LABEL_1354 (L7950).
    if (hasTarget) {                                          // IDA L7951: HIBYTE(v1025)
        AsCharacter(entity)->Object.Angle[2] = CreateAngle(                // IDA L7953: CreateAngle
            AsCharacter(entity)->Object.Position[0], AsCharacter(entity)->Object.Position[1],
            AsCharacter(entity)->TargetPosition[0], AsCharacter(entity)->TargetPosition[1]);
        const BYTE dir = (BYTE)(int)(AsCharacter(entity)->Object.Angle[2] * 0.71111113f);
        switch (iType) {
        case 5:                                               // IDA L7962 — Flame
            CurrentSkill = (DWORD)iType;                      // IDA LABEL_1521
            // IDA L8035/L8072: la posicion viene de c+788/792 / 100, no de la grilla.
            Combat_SendDuration1E_97k(entity, iType, dir, 0, 0,
                                      (int)(AsCharacter(entity)->TargetPosition[0] * 0.01f),
                                      (int)(AsCharacter(entity)->TargetPosition[1] * 0.01f));
            SetPlayerMagic(AsCharacter(entity));             // IDA LABEL_1430
            return;
        case 8:                                               // IDA L8369
        case 9:
            CurrentSkill = (DWORD)iType;
            Combat_SendDuration1E_97k(entity, iType, dir, 0, 0);
            SetPlayerMagic(AsCharacter(entity));             // IDA LABEL_1430
            return;
        case 12:                                              // IDA L8800 — Aqua Beam
            if (*(WORD *)&AsCharacter(entity)->Object.Type != 390)
                return;                                       // IDA L8801-8804
            CurrentSkill = (DWORD)iType;                      // IDA LABEL_1441
            Combat_SendDuration1E_97k(entity, iType, dir, 0, 0);
            SetAttackSpeed();                                   // IDA LABEL_1512
            SetAction(AsObject(entity), 88);
            *(char *)&AsCharacter(entity)->Movement = 0;
            MoveStepCounter = 0;                                 // IDA L9208
            return;
        default:
            break;                                            // IDA L9258: goto LABEL_1584
        }
    }
    Attack_Label1585_97k(entity, iType, hasTarget);
}

// ── IDA L9261-10099: LABEL_1585 (cola exclusiva del Dark Wizard) ─────────────
static void Attack_Label1585_97k(char* entity, int iType, bool hasTarget)
{
    if ((*(char *)&AsCharacter(entity)->Class & 7) != 0 || !hasTarget)
        return;                                               // IDA L9262

    if (iType == 6) {                                         // IDA L9266 — Teleport
        if (ItemPickedFlag > 0)                                 // IDA L9268: pPickedItem
            return;
        const BYTE currentAction = (BYTE)*(char *)&AsObject(entity)->CurrentAction;         // IDA: v946
        if (*(WORD *)&AsObject(entity)->Type == 390) {
            if (currentAction == 87) return;                  // IDA L9275
        } else if (currentAction == 5) {
            return;                                           // IDA L9280
        }
        const BYTE fadeState = (BYTE)*(char *)&AsObject(entity)->Teleport;             // IDA: v947
        if (fadeState == 1 || fadeState == 2 || AsObject(entity)->Alpha < 0.69999999f)
            return;                                           // IDA L9285
        extern unsigned char* TerrainWall;
        BYTE terrainAttr = TerrainWall[(((unsigned)TargetY & 0xFF) << 8)
                                       | ((unsigned)TargetX & 0xFF)];   // IDA: TerrainWall[Terrain_Load(TargetX, TargetY)]
        if ((terrainAttr & 0x20) == 0x20)
            terrainAttr -= 0x20;                              // IDA L9290-9292
        if (terrainAttr != 0)
            return;                                           // IDA L9294
        AsObject(entity)->Angle[2] = CreateAngle(                // IDA L9298
            AsObject(entity)->Position[0], AsObject(entity)->Position[1],
            AsCharacter(entity)->TargetPosition[0], AsCharacter(entity)->TargetPosition[1]);
        // IDA L9303: Teleport || dword_7E11DC4 || GetTickCount() - dword_7E11DC8 < 3000.
        // Los tres globals los escribe el handler 0x1C de Net_Process
        // (ReceiveTeleport), asi que el cooldown queda compartido igual que en el
        // binario. `Teleport` de IDA es 0x05826D14 (Teleport), el mismo flag que
        // limpian ReceiveTeleport, el 0x19/0x0F, ReceiveRevival y CheckGate (no
        // LegacyTeleport, que es otro global).
        if (Teleport || NpcDialogActiveFlag || (Platform::GetTimer().Ticks() - NpcKeepaliveTick) < 3000)
            return;
        Teleport = 1;                                     // IDA L9307: Teleport = 1
        // IDA Attack @0x49CBF0 arma el buffer con longitud inicial 3 y luego
        // anexa gate=0, TargetX y TargetY: [C1][06][1C][00][TargetX][TargetY].
        // El `05` que aparecia en una lectura anterior era el valor intermedio
        // previo al ultimo append, no la longitud enviada.
        BYTE packet[6] = { 0xC1, 0x06, 0x1C, 0x00,
                           (BYTE)TargetX, (BYTE)TargetY };
        gNetwork.Send(packet, sizeof(packet));
        // IDA L9682 LABEL_1762 -> LABEL_1763: sub_444B30(c) = SetPlayerTeleport,
        // o sea la animacion de casteo (accion 87) sobre el propio heroe.
        // MU 5.2 ZzzInterface.cpp:6130 hace lo mismo tras SendRequestMagicTeleport.
        SetPlayerTeleport(AsObject(entity));
        return;
    }

    if (iType == 15 && SelectedCharacter != -1) {             // IDA L9737
        char* const target = (char*)(uintptr_t)CharactersClient + CHARACTER_STRIDE * (int)SelectedCharacter;
        if (PartyNumber <= 0 || ItemPickedFlag > 0) {   // IDA L9740
            return;
            }
        const char* const targetName = EntityName::Get(target);
        size_t nameLen = strlen(targetName);
        if (nameLen == 0) nameLen = 1;
        bool inParty = false;
        for (int partyIndex = 0; partyIndex < PartyNumber; ++partyIndex) {
            if (strncmp(Party_GetName(partyIndex), targetName, nameLen) == 0) {
                inParty = true;
                break;
            }
        }
        if (!inParty) {
            return;
            }
        const bool targetIsPlayer = (*(unsigned short*)(target + 2) == 390);
        const BYTE targetAction = *(unsigned char*)&((OBJECT*)(uintptr_t)(target))->CurrentAction;
        if ((targetIsPlayer && targetAction == 87) || (!targetIsPlayer && targetAction == 5)) {
            return;
            }
        const BYTE targetFade = *(unsigned char*)(target + 124);
        if (targetFade == 1 || targetFade == 2 || *(float*)&((OBJECT*)(uintptr_t)(target))->Alpha < 0.7f) {
            return;
            }
        extern unsigned char* TerrainWall;
        const int heroGX = (int)(AsObject(entity)->Position[0] * 0.01f);
        const int heroGY = (int)(AsObject(entity)->Position[1] * 0.01f);
        for (int attempt = 0; attempt <= 10; ++attempt) {       // IDA L9781-9795
            const int rx = rand() % 3;                          // IDA: v909
            const int ry = rand() % 3;                          // IDA: v910
            if (rx == 1 && ry == 1) continue;                   // IDA L9784
            const int x = heroGX + rx - 1;
            const int y = heroGY + ry - 1;
            TargetX = (DWORD)x;                            // IDA L9786: TargetX
            TargetY = (DWORD)y;                            // IDA L9787: TargetY
            BYTE terrainAttr = TerrainWall[((y & 0xFF) << 8) | (x & 0xFF)];   // IDA: TERRAIN_INDEX
            if ((terrainAttr & 0x20) == 0x20) terrainAttr -= 0x20;
            // IDA 49CBF0: el recall sólo usa una casilla sin atributos bloqueantes.
            if (terrainAttr != 0) continue;
            *(float*)(target + 36) = CreateAngle(              // IDA L9798
                *(float*)(target + 16), *(float*)(target + 20),
                *(float*)&((CHARACTER*)(uintptr_t)(target))->TargetPosition[0], *(float*)&((CHARACTER*)(uintptr_t)(target))->TargetPosition[1]);
            if (Teleport) {                                 // IDA L9802: if (Teleport)
                Teleport = 0;
                return;
            }
            Teleport = 1;                                   // IDA L9807: Teleport = 1
            Combat_SeedRuntimeState97k(iType, (int)SelectedCharacter);
            Combat_SendPartyRecall97k(entity, (int)SelectedCharacter, (BYTE)x, (BYTE)y);
            // IDA L10084 LABEL_1670 -> LABEL_1763: sub_444B30 = SetPlayerTeleport.
            // Hex-Rays muestra `v945 = iType` justo antes del label, pero ese slot
            // esta aliaseado (la funcion tiene ~1200 locales) y sub_444B30 deferencia
            // o+2: un iType chico seria un puntero salvaje. MU 5.2 desambigua el
            // argumento (ZzzInterface.cpp:6065): en el recall de party la animacion
            // va sobre el ALIADO (`SetPlayerTeleport(tc)`), no sobre el heroe.
            SetPlayerTeleport(AsObject(target));
            return;
        }
    }
}

// ── IDA L5921-6246 + switch L6247: rama DW/MG ────────────────────────────────
static void Attack_WizardBranch97k(char* entity)
{
    const BYTE heroClass = (BYTE)(*(char *)&AsCharacter(entity)->Class & 7);
    if (heroClass != 0 && heroClass != 3)
        return;                                               // IDA L5921

    BYTE* const attr = (BYTE*)(uintptr_t)CharacterAttributePtr;
    if (!attr || !Hero)
        return;
    const int iType = attr[*(BYTE*)&((CHARACTER*)(uintptr_t)(Hero))->CurrentSkill + 87];        // IDA L5950
    int piMana = 0, piSkillMana = 0;                          // IDA: v1035 / v1033
    GetSkillInformation(iType, 1, 0, &piMana, 0, &piSkillMana);   // IDA L5951
    if (piMana > (int)*(unsigned short*)(attr + 30)) {        // IDA L5952
        Attack_UseManaScroll97k();
        return;                                               // IDA LABEL_999
    }
    if (piSkillMana > (int)*(unsigned short*)(attr + 36))     // IDA L6212
        return;

    // IDA L6246: `HIBYTE(v1025) = CheckTarget(c)` — CheckTarget devuelve bool.
    const bool hasTarget = (CheckTarget(AsCharacter(entity)) != 0);

    switch (iType) {                                          // IDA L6247
    case 10:                                                  // IDA L6249 — Hell Fire
    case 14:                                                  // IDA L6671 — Inferno
        if (*(WORD *)&AsCharacter(entity)->Object.Type != 390)
            return;
        CurrentSkill = (DWORD)iType;                          // IDA LABEL_1172 / LABEL_1245
        // [iType][heroGX][heroGY][0][0][0] — sin direccion ni delta.
        Combat_SendDuration1E_97k(entity, iType, 0, 0, 0);
        SetAttackSpeed();                                       // IDA LABEL_1235 / LABEL_1310
        SetAction(AsObject(entity), (iType == 10) ? 90 : 89);
        *(char *)&AsCharacter(entity)->Movement = 0;
        return;
    case 16:                                                  // IDA L7105
        Attack_SoulBarrier97k(entity, iType, hasTarget);
        return;
    case 18: case 19: case 20: case 21:                       // IDA L10100-10108
    case 22: case 23: case 55: case 56:
        return;
    default:                                                  // IDA L10109
        Attack_Label1158_97k(entity, iType, hasTarget);
        return;
    }
}

void __cdecl Combat_DispatchHeroSkillAttack(void *entity_v /* IDA: c */)
{
    char* entity = (char*)entity_v;   // IDA: c
    if (!entity) return;

    // 1) Early exits — anti-tamper / loading state ──────────────────────────────────────────────────────────────────────────
    if (EditFlag != 0) return;          // IDA L1236: EditFlag (0x07E11D30)

    // 2) Stamina decay on entity (movement-tick interpolation) ────────────────────────────────────────────────
    // IDA L1240-1247.  c+124 es el estado de fade y c+360 (0x168) el Alpha:
    // `v5 = *(float *)(c + EntityOffset(360)) - 0.1; ... if (v5 < 0.1) c[124] = 2;`.
    // El titulo "stamina" de este bloque era una etiqueta inventada del port.
    if (*(char *)&AsCharacter(entity)->Object.Teleport == 1) {                      // IDA: *(_BYTE *)(c + 124)
        float& fAnim = AsCharacter(entity)->Object.Alpha; // IDA: v5 = *(float *)(c + EntityOffset(360)) — Alpha
        fAnim -= 0.1f;                       // IDA: -= 0.1
        if (fAnim < 0.1f) *(char *)&AsCharacter(entity)->Object.Teleport = 2;
    }

    // 3) Mouse button gate ──────────────────────────────────────────────────────────────────────────
    bool bSuccess = false;                   // IDA: Success
    if (MoveLockFlag != 0) {                 // IDA: byte_7E11DC0
        // Movimiento bloqueado: sólo seguir si se apretó el botón izquierdo
        if (MouseLButtonPush == 0 && MouseLButton == 0) return;
        MouseLButtonPush = 0;  // MouseLButtonPush = 0
    } else {
        // Normal: RMB triggers attack
        if (MouseRButtonPush != 0 || MouseRButton != 0) {
            MouseRButtonPush = 0;
            bSuccess = true;
        }
        // 0049CBF0: la continuación automática sólo vale para el
        // Attacking==2 state.  Omitting that state turns any stale selected
        // entidad en un casteo perpetuo después de soltar el botón derecho.
        const int worldIndex = (int)gMapManager.GetCurrentMap();
        const bool autoAttackOK = (AutoAttackFlag != 0)         // m_bAutoAttack
            && worldIndex != 6                                // not in dialog/loading
            && Attacking == 2                              // IDA: Attacking (0x00559C58)
            && SelectedCharacter != -1;                            // IDA: SelectedCharacter (0x00559C50)
        if (!autoAttackOK && !bSuccess) {
            g_RightButtonPressSeconds_Attack = 0.0f;
            g_RightButtonReleaseTime_Attack = WorldTime;
            return;
        }
        // IDA: (WorldTime - RButtonPopTime) * 0.001; release both latches
        // once the hold reaches 3600 seconds.
        // IDA L1272-1273: v7 = (WorldTime - RButtonPopTime) * 0.001; RButtonPressTime = v7;
        g_RightButtonPressSeconds_Attack =
            (WorldTime - g_RightButtonReleaseTime_Attack) * 0.001f;
        if (g_RightButtonPressSeconds_Attack >= 3600.0f) {
            MouseRButtonPush = 0;
            MouseRButton = 0;
            return;
        }
    }

    // 4) Death / SafeZone gate (IDA Attack L1280) —
    //      if (c[765] || c[846] && (World < 11 || World > 16)) return;
    // +765 (0x2FD) = dead_flag real (lo setea ReceiveDie).
    // +846 (0x34E) = **SafeZone**, NO "mount-only": vale
    //      TerrainWall[Terrain_Load(x,y)] & 1.
    // O sea: muerto, o parado en zona segura fuera de los mapas 11..16.
    if (*(char *)&AsCharacter(entity)->Dead != 0) return;
    if (*(char *)&AsCharacter(entity)->SafeZone != 0) {
        const int W = (int)gMapManager.GetCurrentMap();
        if (W < 11 || W > 16) return;
    }

    // 5) Resolve iType = equipped skill at slot Hero[+913] ────────────────────────────────────────────────────────────
    // CharacterAttribute is a byte array; offset = Hero[913] + 87 — skill ID byte.
    // IDA L1303: v13 = *(BYTE *)(*(BYTE *)(Hero + 913) + CharacterAttribute + 87)
    int iType = 0;                            // IDA: iType / v13
    if (Hero != 0) {
        iType = (int)Combat_ResolveQueuedSkillId97k();
    }

    // 6) Segundo gate de SafeZone (IDA Attack L1314): dentro del pueblo solo
    //    pasan los skills 26/27/28 (buffs de Elf), 16 y 48 (Greater Life).
    if (*(char *)&AsCharacter(entity)->SafeZone != 0 && iType != 26 && iType != 27 && iType != 28
        && iType != 16 && iType != 48) {
        return;
    }

    // 7) 0049CBF0 escribe Attacking desde el estado de movimiento de la entidad. Ése es
    // el estado que consume el gate de auto-ataque de la invocación siguiente, arriba.
    // El `Attacking` de IDA vive en **0x00559C58** (no en UpArrowDebounce, que es el
    // debounce de la flecha arriba del chat): lo escriben InitGame L38 (=-1),
    // Player_InputTick L942 (=1) y este Attack (=2/-1), y lo leen el gate de
    // auto-ataque de arriba y Player_InputTick L599.  En nuestro arbol esa
    // direccion es `Attacking`, que Mouse_Hover ya usa con esa semantica.
    if (AutoAttackFlag != 0 && (int)gMapManager.GetCurrentMap() != 6) {  // IDA: m_bAutoAttack, World
        const BYTE movementState = *(char *)&AsCharacter(entity)->Class & 7;       // IDA: v16 = c[EntityOffset(444)] & 7 (clase)
        if ((movementState != 2 || iType == 24 || iType == 25 || iType == 52)
            && (movementState != 1 || iType != 48)) {
            Attacking = 2;      // IDA: Attacking = 2
        } else {
            Attacking = -1;     // IDA: Attacking = -1
        }
    }

    // 8) MouseOnWindow (IDA Attack L1330) — si el cursor esta sobre una ventana
    // de UI, no se ataca. `g_MouseOnWindow` lo puebla `MouseOnWindow_Update` en
    // Player_InputTick.cpp (y el widget de chat le pasa su latch
    // `g_ChatLB_MouseOnWindow`).
    if (g_MouseOnWindow) return;             // IDA L1330: MouseOnWindow (0x07D78094)

    // 8b) Gate por estado de animacion (IDA Attack L1335-1345).  `c+261` es el
    // action-state; el heroe (entity_type 390) solo puede atacar desde los
    // estados 1..12 y el 78, y cualquier otra entidad solo desde 0 o 1.  Sin
    // esto se podia relanzar el skill durante la animacion de recuperacion.
    {
        const BYTE actionState = (BYTE)*(char *)&AsCharacter(entity)->Object.CurrentAction;   // IDA: v17 = *(_BYTE *)(c + 261)
        if (AsCharacter(entity)->Object.Type == 390) {
            if (actionState == 0 || (actionState > 0x0C && actionState != 78))
                return;
        } else if (actionState > 1) {
            return;
        }
    }

    // 9) Chequeo anti-cheat de strings (aWebzen_*) — salteado por policy del
    //     proyecto.  IDA lo usa SOLO como gate para saltar el envio del paquete;
    //     no cambia estado ni el flujo posterior (todos sus destinos convergen en
    //     el mismo label que la rama que si envia), asi que omitirlo no altera
    //     condiciones ni side effects.  Verificado en los 12 sitios de Attack.

    // ══════════════════════════════════════════════════════════════════════════
    // IDA L1346-1484 — bucle de manos equipadas, comun a las clases != 0.
    // ══════════════════════════════════════════════════════════════════════════
    if ((*(char *)&AsCharacter(entity)->Class & 7) != 0) {
        CheckTarget(AsCharacter(entity));            // IDA L1348
        const int heroGridY = AsCharacter(entity)->PositionY;           // IDA: v18
        const int heroGridX = AsCharacter(entity)->PositionX;           // IDA: v19
        // IDA L1355: CheckWall(v19, v18, TargetX, TargetY) — 0x004830B0, que en
        // nuestro arbol se llama Path_IsLineClear (functions.h lo mapea a esa
        // misma direccion).  No es una aproximacion: es la misma funcion.
        if (Path_IsLineClear(heroGridX, heroGridY,
                             (int)TargetX, (int)TargetY)) {
            for (int i = 0; i <= 68; i += 68) {                // IDA L1357: i
                const BYTE handClass = (BYTE)(*(char *)&AsCharacter(entity)->Class & 7);   // IDA: v21
                if (handClass == 1 || handClass == 3) {
                    const WORD helper = *(WORD *)&AsCharacter(entity)->Helper.Type; // IDA: v22
                    bool handAllowed = true;                    // IDA: v23
                    if (helper == 818 || helper == 819) {
                        // Montado: solo 43/47/49 (IDA L1385-1390).
                        handAllowed = false;
                        BYTE* const attr = (BYTE*)(uintptr_t)CharacterAttributePtr;
                        if (attr && Hero) {
                            const BYTE sk = attr[*(BYTE*)&((CHARACTER*)(uintptr_t)(Hero))->CurrentSkill + 87];
                            handAllowed = (sk == 43 || sk == 47 || sk == 49);
                        }
                    }
                    if (handAllowed) {
                        SkillModeFlag = 1;                       // IDA L1422
                        MovementSkillTarget = (DWORD)SelectedCharacter;// IDA L1424
                        SelectedSkillSlot = Hero ? *(BYTE*)&((CHARACTER*)(uintptr_t)(Hero))->CurrentSkill : 0; // IDA L1423/1425
                        if (CharacterMachinePtr != 0 &&
                            Item_Equip((intptr_t)entity,
                                       (intptr_t)((uintptr_t)CharacterMachinePtr + 536 + i)))
                            return;                             // IDA L1431: LABEL_146
                    }
                }
                if ((*(char *)&AsCharacter(entity)->Class & 7) == 2) {                   // IDA L1445
                    if (CharacterMachinePtr != 0 &&
                        Combat_UseElfSkillItem((intptr_t)entity,
                                               (intptr_t)((uintptr_t)CharacterMachinePtr + 536 + i)))
                        return;                                 // IDA L1469: LABEL_146
                }
            }
        }
    }

    // ══════════════════════════════════════════════════════════════════════════
    // IDA L1485-2893 — rama ELF (clase 2).  El gate esta en el disassembly:
    //   0049D1EB  mov cl, [ebp+1BCh] / and cl,7 / cmp cl,2 / jnz 0x0049F195
    // o sea el chequeo de mana + scroll y todo el dispatch de skills bajos de
    // este bloque son EXCLUSIVOS de la Elf.  Las otras clases saltan a LABEL_322.
    // ══════════════════════════════════════════════════════════════════════════
    if ((*(char *)&AsCharacter(entity)->Class & 7) == 2) {
        if (Attack_ElfBranch97k(entity, iType) == AF_RETURN)
            return;
        // AF_LABEL_322: los `goto LABEL_322` de L1881/L1886 caen aca.
    }

    // ══════════════════════════════════════════════════════════════════════════
    // IDA L2894 LABEL_322 — rama DK/MG (clases 1 y 3).
    // ══════════════════════════════════════════════════════════════════════════
    Attack_WarriorBranch97k(entity);

    // ══════════════════════════════════════════════════════════════════════════
    // IDA L5921 — desde aca solo siguen DW (0) y MG (3).
    // ══════════════════════════════════════════════════════════════════════════
    Attack_WizardBranch97k(entity);
}

// IDA: CheckArrow @ 0x0048BA70 — CheckArrow(void)
// Validates the bow/bolt pairing held by CharacterMachine.  The two item
// types are at +536 and +604; the byte flags used by the exceptional pairs
// are +562 and +630.
// All anti-tamper hash table operations (MAIN_HASH_CLASS) skipped per project policy.
char __cdecl Combat_CheckArrowRequirement(void)
{
    // anti-tamper hash table — skipped
    BYTE* pMachine = (BYTE*)CharacterMachinePtr;
    if (!pMachine) return 0;

    const short leftType = *(short*)(pMachine + 536);
    const short rightType = *(short*)(pMachine + 604);

    if ((leftType >= 136 && leftType < 143) || leftType == 144 || leftType == 146) {
        if (rightType == 135 && pMachine[630]) return 1;
        UIChatLogWindow_AddText((const char*)&ArrowsRequiredMsg, GlobalText[251], 2);
        Item_AutoEquipAmmo(rightType);
        return 0;
    }
    if ((rightType < 128 || rightType >= 135) && rightType != 145) return 1;
    if (leftType == 143 && pMachine[562]) return 1;
    UIChatLogWindow_AddText((const char*)&BoltsRequiredMsg, GlobalText[251], 2);
    Item_AutoEquipAmmo(rightType);
    return 0;
}


static BYTE Combat_ResolveQueuedSkillId97k()
{
    // Attack @ 0049CBF0 no usa acá el slot cacheado de MovementSkillTarget.
    // Siempre deferencia el slot equipado actual en Hero+913:
    //   *(BYTE *)(*(BYTE *)(Hero + 913) + CharacterAttribute + 87)
    // Using SelectedSkillSlot when no queued move existed made a regular RMB cast
    // resuelven al skill 0 y retornan antes de cualquier animación o envío de paquete.
    BYTE* charAttr = (BYTE*)CharacterAttributePtr;
    if (!Hero || !charAttr) return 0;
    return charAttr[*(BYTE*)&((CHARACTER*)(uintptr_t)(Hero))->CurrentSkill + 87];
}

static int Combat_GetSkillRange97k(int skillType)
{
    if (skillType < 0 || skillType >= 64)
        return 0;

    // GetSkillInformation @ 47E7A0 takes this from clear SkillAttribute
    // byte +38.  The encrypted shadow's byte +39 is unrelated metadata.
    return (int)SkillAttribute.Raw[skillType * 0x28 + 0x26];
}

static void Combat_SeedRuntimeState97k(int skillType, int targetIdx)
{
    SkillModeFlag = 1;
    SelectedSkillSlot = (Hero ? *(unsigned char*)&((CHARACTER*)(uintptr_t)(Hero))->CurrentSkill : 0);
    MovementSkillTarget = (DWORD)targetIdx;
    CurrentSkill = (DWORD)skillType;
}

static void Combat_SendPartyRecall97k(char* entity, int targetIdx,
                                      BYTE destinationX, BYTE destinationY)
{
    if (!entity || targetIdx < 0) return;
    DWORD selOff = CHARACTER_STRIDE * targetIdx;
    unsigned short tgtKey = *(unsigned short*)(CharactersClient + selOff + EntityOffset(476));
    unsigned char pkt[7];
    pkt[0] = 0xC1;
    pkt[1] = 7;
    pkt[2] = 0xB0;
    // PMSG_SKILL_TELEPORT_ALLY_RECV guarda el índice como un WORD empaquetado, así que la
    // escritura nativa del 0.97k en v1077+3 es little-endian. Esto difiere de los
    // campos de objetivo big-endian de dos bytes que usan C3:19 y C3:1E.
    pkt[3] = (unsigned char)(tgtKey & 0xFF);
    pkt[4] = (unsigned char)((tgtKey >> 8) & 0xFF);
    pkt[5] = destinationX;
    pkt[6] = destinationY;
    gNetwork.Send(pkt, 7);
}

// Constructor nativo del 0.97k: C1:09:1E con seis bytes de payload
//   [skill][x][y][field6][field7][field8].  No lleva la key del objetivo:
// los cases 41/42/48/55/56 y 5/8/9/10/12/14 de 0x49CBF0 anexan exactamente seis
// bytes y el `if (v1055[2] == 193) v1055[3] = v1055[0]` deja el tamanio en 9.
static void Combat_SendDuration1E_97k(char* entity, int skillType,
                                      BYTE field6, BYTE field7, BYTE field8,
                                      int packetX, int packetY)
{
    // DESVIACION DE PROTOCOLO (servidor MuEmu), documentada:
    //
    // El 0.97k vanilla manda 6 bytes de payload (tamanio 9) y NO manda la key
    // del objetivo.  MuEmu espera PMSG_DURATION_SKILL_ATTACK_RECV
    // (GameServer/SkillManager.h:96), que son 11 bytes:
    //     [C3][0B][1E][skill][x][y][dir][dis][angle][index0][index1]
    // y lee `index[]` SIEMPRE:
    //     short bIndex = MAKE_NUMBERW(lpMsg->index[0], lpMsg->index[1]);
    //     this->UseDurationSkillAttack(..., bIndex, ...);   // SkillManager.cpp:2045
    // Con un paquete de 9 bytes el server lee esos dos bytes FUERA del paquete:
    // `bIndex` sale basura y `MultiSkillAttack -> BasicSkillAttack(aIndex,
    // bIndex, ...)` le pega a otra entidad — el sintoma de "se muere otro
    // monstruo en otra posicion", y Penetration directamente no hace nada.
    //
    // Es lo mismo que hace el DLL de inyeccion para que un cliente 0.97k
    // funcione contra este server: CPatchs::SendRequestMagicContinue
    // (Source/Client/Main/Patchs.cpp:2012) arma los 11 bytes y los 13 hooks
    // SendContinue* pasan SIEMPRE
    //     index = CheckAttack() ? *(short *)(CharactersClient + 916*Sel + 0x1DC)
    //                           : -1;
    const int targetIndex = Combat_SkillTargetIndex97k();

    BYTE pkt[11];
    pkt[0] = 0xC1;
    pkt[1] = 11;
    pkt[2] = 0x1E;
    pkt[3] = (BYTE)skillType;
    pkt[4] = (BYTE)((packetX >= 0) ? packetX : *(DWORD *)&AsCharacter(entity)->PositionX);
    pkt[5] = (BYTE)((packetY >= 0) ? packetY : *(DWORD *)&AsCharacter(entity)->PositionY);
    // DESVIACION (DLL, los 13 SendContinue*): `dir` sale siempre del facing,
    // aunque IDA mande 0 en 41/42/55/56/10/14.  El que mira orienta al que
    // castea con este byte (NetRecv_1E); con 0 quedaba mirando a 0 grados.
    (void)field6;
    pkt[6] = (BYTE)(int)(AsCharacter(entity)->Object.Angle[2] * (256.0f / 360.0f));
    pkt[7] = field7;                              // DLL: dis
    pkt[8] = field8;                              // DLL: angle
    pkt[9]  = (BYTE)((targetIndex >> 8) & 0xFF);  // DLL: HIBYTE(target)
    pkt[10] = (BYTE)(targetIndex & 0xFF);         // DLL: LOBYTE(target)
    gNetwork.Send(pkt, sizeof(pkt));
}

static void Combat_SendPlainPacket97k(BYTE* pkt, int len)
{
    if (!pkt || len < 3) return;
    for (int i = 3; i < len; ++i) {
        pkt[i] ^= pkt[i - 1] ^ CNetwork::XorKey[i & 0x1F];
    }
    gNetwork.SendRaw((const char*)pkt, len);
}

// ──────────────────────────────────────────────────────────────────────────
// IDA: FUN_0048d640 @ 0x0048D640 — Action(intptr_t c, DWORD o)
//
// IDA companion: raw/0048D640_Action.c — 2587 lines, 17558 bytes.
//
// Despachador de acciones del entity local: ejecuta la acción en cola en
// `*(c+749)` cuando el pathfind ha terminado o no hay distancia que recorrer.
// Out queue values (1-based, decoded as `*(c+749) - 1`):
//   1 — pickup ground item   (case 0)  — packet 0x22 (ground item request)
//   2 — equip / NPC interact (case 1)  — packet 0xa0 (talk-to-npc)
//   3 — attack target        (case 2)  — packet 0x10 (move) + 0x15 (attack)
//   4 — walk-to-location     (case 3)  — packet 0x10 (final position)
//   5 — cast skill           (case 4)  — invokes UseSkillWarrior/UseSkillElf
//
// Anti-tamper skipped: hash table refcount ops alrededor de CharacterMachine
// reads (sub_4041E0/sub_403F80/sub_404280/sub_404330/sub_404370/sub_404400),
// XOR encryption pass sobre CharacterMachine, phantom XOR-key local var
// bloques de re-init (32 bytes repartidos antes/después de cada loop de XOR encadenado), y
// PACKET_DECRYPT/PACKET_ENCRYPT calls obfuscadas alrededor de g_byPacketSerialSend.
//
// Wire packets:
//  - El binario original arma cada packet a mano: chained-XOR los bytes,
//    aplica CSimpleModulus (sub_53CC30) para encrypt, prefija C3/C4 framing,
//    y manda via send() con WSAEWOULDBLOCK queue. En nuestro port usamos el
//    helper gNetwork.Send() que hace exactamente lo mismo + serial stomp.
//
// Notas para la implementación:
//  - Caso 2 (attack): calcula distancia al target, llama
//    SetPlayerAttack(c) para la animación local, y manda packet 0x15 con el
//    target ID (entity index). Si fuera de rango, intenta pathfind.
//  - Caso 4 (skill): implementado parcialmente — dispatch sobre skill type
//    desde SkillModeFlag / SelectedSkillSlot, llama UseSkillWarrior / UseSkillElf
//    para los casos confirmados (47=warrior melee skill, 19-23/26-28/43/49/56=
//    elf magic). Pathfind si fuera de rango.
//  - Cases 0..3 retain their own native Action paths; the combat dispatch is
//    case 4 (the fifth 1-based queue action).
//
// Param semantics (per IDA):
//   c = CharacterMachine ptr (XOR-encoded char attribute buffer, ~0x584 bytes)
//       offsets accessed:
//         +444  (LOWORD) char class flags (bit 7 = MG/2nd-class)
//         +747  (BYTE)   weapon type 9 = bow
//         +748  (BYTE)   flag de camino completado (poner en 1 para empezar a caminar)
//         +749  (BYTE)   queued action id (1-based; 0 = no action)
//         +757  (BYTE)   "attack pending" flag
//         +784  (WORD)   last attack target id
//         +788..+800     última posición de impacto (floats xyz de CharactersClient)
//         +846  (BYTE)   "force-walk" flag (suppresses range check)
//         +852..+855     pathfind 4-byte ctx (passed to PathFinding2)
//         +854  (BYTE)   v309/v307 location lock flag (cleared after teleport)
//         +904  (DWORD)  hero grid X (encrypted)
//         +908  (DWORD)  hero grid Y (encrypted)
//   o = OBJECT ptr (= player entity in CharactersClient[heroIndex])
//       offsets accessed:
//         +2    (WORD)   model type (390=hero player, !=390 NPC/mob)
//         +16   (float)  world X (cm)
//         +20   (float)  world Y (cm)
//         +36   (float)  facing angle (0..360 degrees)
//         +261  (BYTE)   anim_state_prev (se usa para gatear la cadena de ataque)
//
// Helpers used:
//   SetPlayerAttack         SetPlayerAttack — local attack anim dispatcher
//   PathFinding2            Path_FindRoute — pathfind helper (returns 0/1)
//   Movement_Tick           CreateAngle — atan2-based facing-toward (CreateAngle)
//   CheckWall               Path_IsLineClear — line-of-sight tile check (PathRange_Check)
//   UseSkillWarrior         Combat_UseWarriorSkill
//   UseSkillElf             Combat_UseElfSkill
//   SetPlayerStop           SetPlayerStop — sets idle anim
//   PlayBuffer              PlayBuffer — sound effect by id
//   SetAction               SetAction — set entity action
//   sub_4889D0              FUN_004889d0 — skill-attack-finalize helper
//   gNetwork.Send     project helper (Net.h) — does C3 wrap + chain XOR +
//                                                    CSimpleModulus + serial
// ──────────────────────────────────────────────────────────────────────────

// IDA: FUN_0048A180 @ 0x0048A180 — UseSkillElf(c, o).
// This is distinct from SkillElf @ 0048BD70 (the Triple-Shot item helper).
// It emits the common facing packet, snapshots MovementSkillTarget, and has
// only two active families: 26..28 (targeted elf support) and 51 (Ice Arrow).
void __cdecl Combat_UseElfSkill(intptr_t c, intptr_t o) {
    if (!c || !o || !Hero || !CharacterAttributePtr)
        return;

    BYTE* const character = (BYTE*)(uintptr_t)c;
    BYTE* const object = (BYTE*)(uintptr_t)o;
    BYTE* const attributes = (BYTE*)(uintptr_t)CharacterAttributePtr;
    const int targetIndex = (int)MovementSkillTarget;
    if (targetIndex < 0 || targetIndex >= 400)
        return;

    const BYTE gridX = *(BYTE*)&((CHARACTER*)(uintptr_t)(Hero))->PositionX;
    const BYTE gridY = *(BYTE*)&((CHARACTER*)(uintptr_t)(Hero))->PositionY;
    const BYTE facing = (BYTE)(16 * (((int)((*(float*)(Hero + 36) + 22.5f) *
                                           0.022222223f + 1.0f)) & 7));
    BYTE movement[6] = { 0xC1, 6, 0x10, gridX, gridY, facing };
    gNetwork.SendC1(movement, sizeof(movement));

    const BYTE skillId = attributes[(BYTE)SelectedSkillSlot + 87];
    BYTE* const target = (BYTE*)(uintptr_t)CharactersClient + CHARACTER_STRIDE * targetIndex;
    *(float*)&((CHARACTER*)(uintptr_t)(character))->TargetPosition[0] = *(float*)(target + 16);
    *(float*)&((CHARACTER*)(uintptr_t)(character))->TargetPosition[1] = *(float*)(target + 20);
    *(float*)&((CHARACTER*)(uintptr_t)(character))->TargetPosition[2] = *(float*)(target + 24);
    *(float*)(object + 36) = CreateAngle(
        *(float*)(object + 16), *(float*)(object + 20),
        *(float*)&((CHARACTER*)(uintptr_t)(character))->TargetPosition[0], *(float*)&((CHARACTER*)(uintptr_t)(character))->TargetPosition[1]);

    const WORD targetKey = *(WORD*)&((CHARACTER*)(uintptr_t)(target))->Key;
    // UseSkillElf (0x0048A180) no filtra `targetKey == 0xFFFF`: manda el paquete
    // con la key tal cual la lee y despues SIEMPRE anima (SetPlayerMagic o
    // SetPlayerAttack).
    const DWORD now = Platform::GetTimer().Ticks();

    if (skillId >= 26 && skillId <= 28) {
        DWORD elapsed = now - g_dwLatestMagicTick;
        if (elapsed > 0x80000000u)
            elapsed = (DWORD)(-(int)elapsed);
        if (elapsed <= 300) {
            SetPlayerMagic(AsCharacter(c));
            return;
        }
        g_dwLatestMagicTick = now;
        BYTE packet[6] = { 0xC1, 6, 0x19, skillId,
                           (BYTE)(targetKey >> 8), (BYTE)targetKey };
        gNetwork.Send(packet, sizeof(packet));
        SetPlayerMagic(AsCharacter(c));
        return;
    }

    if (skillId == 51 && Combat_CheckArrowRequirement()) {
        DWORD elapsed = now - g_dwLatestMagicTick;
        if (elapsed > 0x80000000u)
            elapsed = (DWORD)(-(int)elapsed);
        if (elapsed <= 300) {
            SetPlayerAttack(AsCharacter(c), 0, 0, 0);
            return;
        }
        g_dwLatestMagicTick = now;
        BYTE packet[6] = { 0xC1, 6, 0x19, 51,
                           (BYTE)(targetKey >> 8), (BYTE)targetKey };
        gNetwork.Send(packet, sizeof(packet));
        SetPlayerAttack(AsCharacter(c), 0, 0, 0);
    }
}

// Declaraciones adelantadas de los helpers que usa Action — casi todos ya están declarados en
// functions.h con los mismos prototipos; los re-declaramos localmente para evitar
// implicit-decl warnings if a particular helper hasn't been wired up yet.
//
// IDA: FUN_004889D0 is ported as Combat_UseWizardSkill (Skills_WizardElf.cpp)
// y es el emisor de skill directo que usa Action en el case 4.

// Aliases to match IDA companion variable names
//   CharactersClient = g_EntityBase (= CharactersClient, stride 0x394 / 916)
//   Hero             = Hero (local player entity ptr)
#ifndef ACTION_CHARS_CLIENT
// Usar CharactersClient directamente, NO el alias `g_EntityBase`, que nunca se
// asigna (queda en nullptr).
#define ACTION_CHARS_CLIENT  ((char*)(uintptr_t)CharactersClient)
#define ACTION_HERO          ((char*)Hero)
#endif

// DESVIACION (MU 5.2 g_bAutoGetItem): el levantado con Espacio pide el item a
// distancia, sin caminar hasta él.  El server no valida la distancia del 0x22.
bool g_bAutoGetItem = false;

// Como en IDA (0x0048D640), Action solo LEE la cola c+749; la reescribe
// Player_InputTick en cada click.
// IDA: Action (0x0048D640)
void __cdecl Action(intptr_t c, intptr_t o)
{
    if (c == 0 || o == 0) return;

    // Decodifica el id de acción encolado: c[+749] es la cabeza de la cola de acciones que setea
    // MoveCharacter cuando el camino termina o se cancela. El valor decodificado es
    // 1-based; 0 means "no action queued".
    int actionId = AsCharacter(c)->MovementType;
    if (actionId == 0) return;
    int caseIdx = actionId - 1;

    float Range = 1.8f;     // default attack range (3 tiles)
    int   targetIdx = HoverTargetIndex;   // hover/attack target (entity slot)

    switch (caseIdx) {

    // ──────────────────────────────────────────────────────────────────────────
    // CASE 0 (action_id=1) — Pickup ground item (IDA: Action 0x48D640 case 0)
    // ──────────────────────────────────────────────────────────────────────────
    case 0: {
        // The native branch uses the latched ItemKey, not SelectedItem.  It
        // has no SetPlayerStop nor queue cleanup side effect.
        const DWORD groundKey = ItemKey;                         // IDA: v114
        const BYTE* const groundItem = &GroundItemPool[0] + (size_t)groundKey * GROUND_ITEM_STRIDE;
        const float deltaY = *(float*)(o + 20) - ((float)TargetY * 100.0f + 50.0f);
        const float deltaX = *(float*)(o + 16) - ((float)TargetX * 100.0f + 50.0f);

        const bool autoGet = g_bAutoGetItem;
        g_bAutoGetItem = false;
        if (!autoGet && sqrtf(deltaX * deltaX + deltaY * deltaY) > 150.0f)
            return;

        MouseUpdateTimeMax = 6;                                      // IDA: MouseUpdateTimeMax
        const WORD itemType = *(const WORD*)(groundItem + 4);  // IDA: Items[ItemKey][4]
        if (itemType != 463 && !FindEmptySlot(itemType, reinterpret_cast<const BYTE*>(OffsetInventoryItems), 8, 8)) {
            // 0x48F5B7-0x48F61B: report the full inventory and restart the
            // item's short fall animation.  `Items` is a 0x204-byte record;
            // these are the original +0x58/+0x5c world position, +0x60 Z and
            // +0x120 vertical-velocity fields.
            char message[256];
            sprintf(message, GlobalText[375]);                  // IDA: GlobalText + 0x1B774
            UIChatLogWindow_AddText("ERROR", message, 1);      // IDA: byte_7E11E00, MsgType 1
            *(float*)(groundItem + 96) = RequestTerrainHeight(
                *(const float*)(groundItem + 88), *(const float*)(groundItem + 92)) + 3.0f;
            *(float*)(groundItem + EntityOffset(288)) = 50.0f;
            return;
        }
        if (SendGetItem != -1)                                // IDA: SendGetItem
            return;

        SendGetItem = (int)groundKey;
        BYTE pkt[5] = { 0xC1, 0x05, 0x22,
                        (BYTE)(groundKey >> 8), (BYTE)groundKey };
        gNetwork.Send(pkt, sizeof(pkt));
        return;
    }

    // ──────────────────────────────────────────────────────────────────────────
    // CASE 1 (action_id=2) — NPC interact / shop open
    // Original construye packets 0x30 (talk-to-npc) y 0x36 (shop list req).
    // Deferred — UI flow ya está parcialmente cubierto por Game_EnterWorldTick
    // y UI_InGameMenu en otros caminos.
    // ──────────────────────────────────────────────────────────────────────────
    case 1: {
        // Port FIEL de IDA Action (0x0048D640) L813-1189.
        //
        //   MouseUpdateTimeMax = 12;
        //   SetPlayerStop(c);  c[748] = 0;
        //   if (SelectedNpc == -1) return;
        //   v162 = CharactersClient[SelectedNpc] + 747;      // tipo de monstruo
        //   if (v162 < 230) goto LABEL_335;                  // == return
        //   BKeyToggleGuard = (v162 == 243 || 246 || 251);
        //   if (g_csQuest[4] == 0xFF) send [C1][03][A0];     // CGQuestInfoRecv
        //   send [C1][05][30][KeyHi][KeyLo];                 // PMSG_NPC_TALK_RECV
        MouseUpdateTimeMax = 12;                       // IDA L814: MouseUpdateTimeMax
        SetPlayerStop(AsCharacter(c));                    // IDA L815: SetPlayerStop
        AsCharacter(c)->Movement = 0;          // IDA L816

        const int npcSlotIdx = (int)HoverAttackTarget;            // IDA: SelectedNpc
        if (npcSlotIdx < 0 || npcSlotIdx >= 400 || !CharactersClient)
            return;                                          // IDA L818-820
        char* const npcEnt = (char*)(uintptr_t)CharactersClient + npcSlotIdx * CHARACTER_STRIDE;

        // IDA L822-825: solo se le habla a los tipos >= 230 de Monster.txt.  Es
        // el rango de los NPC (el ultimo monstruo real queda por debajo).
        const BYTE npcType = *(unsigned char*)&((CHARACTER*)(uintptr_t)(npcEnt))->MonsterIndex;  // IDA: v162
        if (npcType < 230)
            return;                                          // IDA: goto LABEL_335

        // IDA L827-830.  El decompile lo escribe con el operador coma
        //   if (v162 == 243 || v162 == 246 || (BKeyToggleGuard = 0, v162 == 251))
        //       BKeyToggleGuard = 1;
        // que es simplemente: 1 para esos tres tipos, 0 para el resto.
        // 243 = Craftsman, 246 = Weapon Merchant, 251 = Blacksmith (Monster.txt):
        // los tres NPC que reparan.  Este byte es el gate del checkbox de
        // reparacion (lo leen Inventory_HitTest y Chat_InputTick), asi que sin este
        // write el panel del herrero salia sin poder tildar nada.
        BKeyToggleGuard = (npcType == 243 || npcType == 246 || npcType == 251) ? 1 : 0;

        // IDA L832-948: con la quest sin cargar se pide el estado ANTES de
        // hablar.  0xA0 = CGQuestInfoRecv (GameServer/Protocol.cpp:441).
        // El buffer del decompile es `v348[0] = 62980099` = 0x03C10003 -> los
        // bytes 03 00 C1 03 (len WORD + header) y `LOBYTE(v348[1]) = -96`,
        // o sea el paquete de 3 bytes [C1][03][A0].
        if (g_csQuest != 0 &&
            *(unsigned char*)((uintptr_t)g_csQuest + 4) == 0xFF) {
            BYTE questPkt[3] = { 0xC1, 0x03, 0xA0 };
            gNetwork.Send(questPkt, sizeof(questPkt));
        }

        // IDA LABEL_297 (L952-1189): PMSG_NPC_TALK_RECV
        // (GameServer/NpcTalk.h:10) = [C1][05][30][index[2] big-endian].
        // El binario manda la key tal cual la lee (sin filtrar 0xFFFF).
        const unsigned short npcKey = *(unsigned short*)&((CHARACTER*)(uintptr_t)(npcEnt))->Key;
        BYTE pkt[5] = { 0xC1, 0x05, 0x30,
                        (BYTE)((npcKey >> 8) & 0xFF), (BYTE)(npcKey & 0xFF) };
        gNetwork.Send(pkt, sizeof(pkt));

        return;
    }

    // ──────────────────────────────────────────────────────────────────────────
    // CASE 2 (action_id=3) — Attack target (CRITICAL combat path)
    //
    // Flow (per IDA Action.c:1190-1416):
    //  1. Range adjust por weapon type (bow 6.0, polearm 7.0, sword 1.8..2.2).
    //  2. Verifica HoverTargetIndex (target) != -1.
    //  3. Animation gate por type+anim_state (skip si attack-anim ya activa).
    //  4. Calcula distancia hero→target. Si dentro de Range:
    //     a) SetPlayerAttack(c) — animación local
    //     b) Setea c+757=1 (attack pending), c+784=targetID
    //     c) Setea c+788..796 = posición del target (cache para hit confirm)
    //     d) Manda packet 0x10 (move) — chequea posición del hero
    //     e) Manda packet 0x15 [targetID hi][targetID lo] (attack)
    //  5. Si fuera de range Y move flag (c+444 & 7 == 2):
    //     a) PathFinding2(...) — si ok, c+748=1 (start walk)
    // ──────────────────────────────────────────────────────────────────────────
    case 2: {
        if (targetIdx < 0) return;

        // IDA Action 0x0048D640 L1194-1212 — alcance segun el arma equipada.
        //   v11 = *(std::int16_t *)(CharacterMachine + 536);   // wear slot 0 (mano izq)
        //   v12 = *(std::int16_t *)(CharacterMachine + 604);   // wear slot 1 (mano der)
        // OJO: el original lee el global CharacterMachine, NO `c` (en la entidad,
        // stride 916, esos offsets son otros campos).  Los ids son TIPOS de item (sin
        // el +400 del modelo): 136-142 arcos, 128-134 ballestas, 145 el par arco/ballesta.
        const char* const CM = (const char*)(uintptr_t)CharacterMachinePtr;
        const int leftHandType  = CM ? ItemBehaviorType(*(const short*)(CM + 536)) : -1;   // IDA: v11
        const int rightHandType = CM ? ItemBehaviorType(*(const short*)(CM + 604)) : -1;   // IDA: v12

        if (leftHandType >= 96 && leftHandType < 128) Range = 2.2f;       // IDA L1197-1200
        if ((leftHandType >= 136 && leftHandType < 143) ||
            (leftHandType >= 144 && leftHandType < 145) ||
             leftHandType == 146) Range = 6.0f;                           // IDA L1201-1204
        if ((rightHandType >= 128 && rightHandType < 135) ||
             rightHandType == 145) Range = 6.0f;                          // IDA L1205-1208
        if (AsCharacter(c)->MonsterIndex == 9) Range = 7.0f;                // IDA L1209-1212

        // Saltea si la animación de recuperación está activa
        unsigned char animPrev = *(unsigned char*)&((OBJECT*)(uintptr_t)(o))->CurrentAction;
        unsigned short modelType = *(unsigned short*)(o + 2);
        if (modelType == 390) {
            // Hero — skip if anim_state_prev == 81 (skill recovery)
            if (animPrev >= 34u && animPrev <= 91u && animPrev == 81) {
                return;
            }
        } else if (animPrev >= 3u && animPrev <= 4u) {
            return;
        }

        // Compute distance hero — target. Target world pos cached in
        // CharactersClient[targetIdx] @ +16/+20 (floats, cm).
        char* pCharsClient = ACTION_CHARS_CLIENT + CHARACTER_STRIDE * targetIdx;
        float tgtWX = *(float*)(pCharsClient + 16);
        float tgtWY = *(float*)(pCharsClient + 20);

        // Convierte a coordenadas de grilla (cada tile = 100 cm)
        int tgtGX = (int)(tgtWX * 0.01f);
        int tgtGY = (int)(tgtWY * 0.01f);
        // IDA L1231-1232: el original ESCRIBE los globales TargetX/TargetY, no
        // solo locales.  Los lee la rama de fuera-de-alcance de mas abajo
        // (PathFinding2) y tambien el resto del frame (Attack, HeroTile).
        TargetX = (DWORD)tgtGX;                          // IDA: TargetX
        TargetY = (DWORD)tgtGY;                          // IDA: TargetY

        bool forceWalk = (AsCharacter(c)->SafeZone != 0);

        if (!forceWalk) {
            float heroWX = *(float*)(o + 16);
            float heroWY = *(float*)(o + 20);
            float dx = heroWX - ((float)tgtGX * 100.0f + 50.0f);
            float dy = heroWY - ((float)tgtGY * 100.0f + 50.0f);
            float distSq = dx*dx + dy*dy;
            float rangeWorld = Range * 100.0f;

            if (distSq <= rangeWorld * rangeWorld) {
                // ─── In range: send attack ──────────────────────────────────────────────────────────────────────────
                // Local attack animation
                // IDA L1239: MouseUpdateTime = MouseUpdateTimeMax.  Deja el
                // gate de debounce de Player_InputTick pasando en el tick
                // siguiente, que es lo que permite encadenar ataques; sin esto
                // habia que esperar a que el contador volviera a subir.
                MoveDebounceCounter = MouseUpdateTimeMax;
                SetPlayerAttack(AsCharacter(c), 0, 0, 0);

                AsCharacter(c)->SkillStage = 1;  // attack pending
                // Cache target position for hit confirmation
                *(DWORD *)&AsCharacter(c)->TargetPosition[0] = *(DWORD*)(pCharsClient + 16);
                *(DWORD *)&AsCharacter(c)->TargetPosition[1] = *(DWORD*)(pCharsClient + 20);
                *(DWORD *)&AsCharacter(c)->TargetPosition[2] = *(DWORD*)(pCharsClient + 24);

                // Update facing angle toward target
                *(float*)(o + 36) = CreateAngle(
                    *(float*)(o + 16), *(float*)(o + 20),
                    AsCharacter(c)->TargetPosition[0], AsCharacter(c)->TargetPosition[1]);

                // Mark action consumed and target locked
                AsCharacter(c)->Movement = 0;
                *(unsigned short *)&AsCharacter(c)->TargetCharacter = (unsigned short)targetIdx;

                // ─── Send packet 0x15 ATTACK ──────────────────────────────────────────────────────────────────────────
                // PMSG_ATTACK_RECV es un paquete C1. El PacketManager del server
                // revierte su chain-XOR antes de despachar; gNetwork.SendRaw después agrega
                // el cifrado de transporte de MuEmu. No se usa C3/CSimpleModulus.
                //
                // Wire format CORRECTO per server PMSG_ATTACK_RECV:
                //   [0xC1][0x07][0x15][TgtH][TgtL][action=0x64][dir]   (plain)
                //   chain-XOR forward bytes 3..6 con LoginKey
                //   MuEmu byte-XOR (HackCheck) toda la trama
                //   raw send (no C3, no CSM)
                //
                // El user reportó: "le pegaba pero a veces de espaldas, a veces
                // se queda atacando al aire" — síntomas de packets que no
                // llegaban válidos al server (CSM-encriptado un C1 no se
                // descifra, server descarta silenciosamente).
                int targetEntityId = *(short*)&((CHARACTER*)(uintptr_t)(pCharsClient))->Key; // entity Id
                // IDA 0x48DF85-0x48DFB0: sx1 = (std::int64_t)((facing + 22.5)
                // * 0.022222223 + 1.0) & 7.  Al port le faltaba el `+ 1.0`, o
                // sea el server recibia la direccion corrida un octante.
                const float heroFacing = *(float*)((char*)(uintptr_t)ACTION_HERO + 36);
                int dirCode = ((int)((heroFacing + 22.5f) * 0.022222223f + 1.0f)) & 7;

                // IDA 0x48DA26-0x48DF0F: ANTES del ataque el original manda su
                // posicion — PMSG_MOVE sin pasos:
                //   [C1][06][10][Hero+904 (X)][Hero+908 (Y)][dir << 4]
                // El server mide la distancia atacante-objetivo con la posicion
                // que tiene guardada; si el heroe venia caminando esa posicion
                // puede estar atrasada y el golpe se descarta.  Faltaba entero.
                {
                    const char* hero = (const char*)(uintptr_t)ACTION_HERO;
                    BYTE pos[6];
                    pos[0] = 0xC1;
                    pos[1] = 0x06;
                    pos[2] = 0x10;
                    pos[3] = (BYTE)AsCharacter(hero)->PositionX;
                    pos[4] = (BYTE)AsCharacter(hero)->PositionY;
                    pos[5] = (BYTE)(dirCode << 4);   // nibble bajo = 0 pasos
                    for (int i = 3; i < 6; ++i)
                        pos[i] ^= pos[i - 1] ^ CNetwork::XorKey[i & 0x1F];
                    gNetwork.SendRaw((const char*)pos, 6);
                }
                BYTE pkt[8];
                pkt[0] = 0xC1;
                pkt[1] = 0x07;
                pkt[2] = 0x15;
                pkt[3] = (BYTE)((targetEntityId >> 8) & 0xFF);
                pkt[4] = (BYTE)(targetEntityId & 0xFF);
                pkt[5] = 0x64;     // AT_ATTACK1 = 100 (0.97k action code)
                pkt[6] = (BYTE)dirCode;
                for (int i = 3; i < 7; ++i) {
                    pkt[i] ^= pkt[i - 1] ^ CNetwork::XorKey[i & 0x1F];
                }
                gNetwork.SendRaw((const char*)pkt, 7);
                // (Aca sonaba PlayBuffer(30) — pasos.  IDA no reproduce nada en
                //  este punto: el sonido del golpe lo pone SetPlayerAttack.)
            }
            else if ((AsCharacter(c)->Class & 7) == 2) {
                // Fuera de alcance, con el flag de modo-caminar seteado: pathfind hacia el objetivo
                int heroGX = AsCharacter(c)->PositionX;
                int heroGY = AsCharacter(c)->PositionY;
                if (Path_FindRoute(heroGX, heroGY, tgtGX, tgtGY,
                                 (unsigned char*)(c + EntityOffset(852)), Range)) {
                    AsCharacter(c)->Movement = 1;
                }
            }
        }
        return;
    }

    // ──────────────────────────────────────────────────────────────────────────
    // CASE 3 (action_id=4) — Walk to position (final position packet)
    // Per IDA: comprueba que la diff entre heroGX/Y y TargetX/Y sea — 1 tile,
    // entonces manda packet 0x10 con (TargetX, TargetY, heading) y dispara
    // teleport-anim (SetAction 137/138/139/140) en mapas con teleport puzzle
    // (Lorencia case 0/133, Devias case 2/22/55, etc).
    // ──────────────────────────────────────────────────────────────────────────
    case 3: {
        // Port FIEL de IDA Action.c L1417-2243.
        //
        // 1) Gate de distancia: toma el eje mayor de abs(heroGrid - target). Si
        //    es > 1 tile, el héroe todavía no llegó — retorna y espera.
        // 2) World+tile-id (HoverTargetType) dispatch - marca v307/v309 y,
        //    opcionalmente, pisa el facing del heroe con FacingAnglePacket antes de
        //    mandar el paquete de movimiento.  Esto NO son teleports: son las
        //    acciones sobre el mobiliario del mundo (sillas, bancos, barandas).
        //    v307 = SIT (sentarse) . v309 = POSE (apoyarse en la pared).
        // 3) Caso especial Noria (World 3, tile 38): HEALING -- la pose de
        //    flotar sobre los orbes.  Paquete propio (accion 110) y
        //    SetAction(137/138).  Retorna temprano.
        // 4) Default: send move packet [0xC1][len][0x10][TgtX][TgtY][heading]
        //    [wpCount][wpX[]][wpY[]] via legacy helper.
        // 5) Despues del paquete de movimiento:
        //    - Si v309: paquete [0xC1][0x06][0x18][0x01][heading][109] con
        //      SetAction(139/140) - POSE.
        //    - Si v307: paquete [0xC1][0x06][0x18][0x01][heading][108] con
        //      SetAction(133/135) - SIT.
        //    En los tres casos el payload lleva el octante del facing:
        //      dir = (int)((Angle[2] + 22.5) * (8/360) + 1) & 7

        // ── 1. Distance gate ──────────────────────────────────────────────────────────────────────────
        int heroGX = AsCharacter(c)->PositionX;
        int heroGY = AsCharacter(c)->PositionY;
        // TargetX/TargetY son los globals 0x07E016C0 / 0x07E016C4 (= TargetX/c4), los
        // mismos que escriben `CheckTarget` y el bloque de SelectedOperate de
        // Player_InputTick; no usar `o + 0x306/0x307`, que lo setea SOLO el click al
        // suelo.
        //
        // IDA elige el eje de MAYOR delta y gatea sobre ese:
        //   if ( abs(heroX - TargetX) <= abs(heroY - TargetY) ) { v = heroY; t = TargetY; }
        //   else                                               { v = heroX; t = TargetX; }
        //   if ( abs(v - t) > 1 ) return;
        int TargetX_v = (int)TargetX;
        int TargetY_v = (int)TargetY;
        int dxAbs = (heroGX - TargetX_v); if (dxAbs < 0) dxAbs = -dxAbs;
        int dyAbs = (heroGY - TargetY_v); if (dyAbs < 0) dyAbs = -dyAbs;
        int diffAbs = (dxAbs > dyAbs) ? dxAbs : dyAbs;
        if (diffAbs > 1) return;

        // ── 2. World/tile dispatch ──────────────────────────────────────────────────────────────────────────
        int worldIndex = (int)gMapManager.GetCurrentMap();
        int TileSub  = (int)HoverTargetType;
        bool v307 = false;
        bool v309 = false;
        bool overrideFacing = false;

        switch (worldIndex) {
        case 0:  // Lorencia
            switch (TileSub) {
            case 6: case 146:                                  v307 = true; break;
            case 133:                       overrideFacing=true; v309 = true; break;
            case 145:                       overrideFacing=true; v307 = true; break;
            }
            break;
        case 1:  // Dungeon
            switch (TileSub) {
            case 59:                                            v307 = true; break;
            case 60:                        overrideFacing=true; v309 = true; break;
            }
            break;
        case 2:  // Devias
            switch (TileSub) {
            case 22: case 55: case 25:      overrideFacing=true; v307 = true; break;
            case 40:                        overrideFacing=true; v307 = true; break;
            case 45: case 73:                                   v307 = true; break;
            case 91:                        overrideFacing=true; v309 = true; break;
            }
            break;
        case 3:  // Noria
            // El decompile cierra el bloque de mundos con
            //     if (World != 3) { if (World == 7) {...}
            //                       if (World != 8 || tile != 78) { LABEL_367: ... } }
            //     if (tile == 8)  goto LABEL_392;   // v307
            //     if (tile != 38) goto LABEL_367;
            //     <SetAction 137/138 + accion 110>
            // o sea la cola compartida se alcanza con World == 3 (no es la "entrada a la
            // cueva de Lost Tower" de World 8).  El source de MU 5.2 lo confirma
            // termino por termino (ZzzInterface.cpp, MOVEMENT_OPERATE):
            //     WD_3NORIA:  case 8: Sit;  case 38: Healing + facing
            // y el "Healing" del 0.97k es la pose de flotar sobre los orbes de
            // Noria.
            if (TileSub == 8) {                                 v307 = true; }
            else if (TileSub == 38) {
                // Orbe de Noria: flotar (PLAYER_HEALING1 / _FEMALE1).
                *(float*)(o + 36) = *(float*)&FacingAnglePacket;
                int act = ((AsCharacter(c)->Class & 7) == 2) ? 138 : 137;
                SetAction(AsObject(o), act);
                float fac = *(float*)(o + 36);
                BYTE heading = (BYTE)((int)((fac + 22.5f) * 0.022222223f + 1.0f) & 7);
                BYTE pkt[8];
                // IDA Action (0x48D640): [C1][05][18][dir][accion]; el 0x01 del decompile
                // es el tamano provisorio, no un dato.
                pkt[0] = 0xC1; pkt[1] = 0x05; pkt[2] = 0x18;
                pkt[3] = heading; pkt[4] = 110;
                Combat_SendPlainPacket97k(pkt, 5);
                AsCharacter(c)->PathNum = 0;
                return;
            }
            break;
        case 7:  // Atlans
            if (TileSub == 39) {            overrideFacing=true; v309 = true; }
            break;
        case 8:  // Tarkan
            // El tile 8 que este case tenia es de Noria (ver el case 3): la cola
            // compartida no es alcanzable con World == 8 salvo por el tile 78, y
            // ahi `tile == 8` es falso.  Queda solo el 78.
            //
            // DESVIACION DOCUMENTADA: para World 8 / tile 78 el decompile termina
            // cayendo igual en LABEL_367 (la cola prueba 8 y 38, y 78 no es
            // ninguno), o sea seria un no-op y el `if (World != 8 || tile != 78)`
            // quedaria sin proposito -- huele a plegado de Hex-Rays.  MU 5.2 tiene
            // `WD_8TARKAN: case 78: Sit`, asi que se mantiene el Sit.
            if (TileSub == 78) {                                v307 = true; }
            break;
        }

        if (overrideFacing) {
            *(float*)((char*)(uintptr_t)Hero + 36) = *(float*)&FacingAnglePacket;
        }

        // ── 4. Send move packet (always, unless cave returned above) ───────────────────────────
        Combat_SendMovePathPacket(AsCharacter(c), AsObject(o));
        AsCharacter(c)->PathNum = 0;

        // ── 5. v309 secondary packet (anim 139/140 + action 109) ───────────────────────────────────────
        if (v309) {
            int act = ((AsCharacter(c)->Class & 7) == 2) ? 140 : 139;
            SetAction(AsObject(o), act);
            float fac = *(float*)((char*)(uintptr_t)Hero + 36);
            BYTE heading = (BYTE)((int)((fac + 22.5f) * 0.022222223f + 1.0f) & 7);
            BYTE pkt[8];
            // IDA Action (0x48D640): [C1][05][18][dir][accion]; el 0x01 del decompile
            // es el tamano provisorio, no un dato.
            pkt[0] = 0xC1; pkt[1] = 0x05; pkt[2] = 0x18;
            pkt[3] = heading; pkt[4] = 109;
            Combat_SendPlainPacket97k(pkt, 5);
        }

        // ── 5b. v307 tertiary packet (anim 133/135 + action 108) ───────────────────────────────────────
        if (v307) {
            int act = ((AsCharacter(c)->Class & 7) == 2) ? 135 : 133;
            SetAction(AsObject(o), act);
            float fac = *(float*)((char*)(uintptr_t)Hero + 36);
            BYTE heading = (BYTE)((int)((fac + 22.5f) * 0.022222223f + 1.0f) & 7);
            BYTE pkt[8];
            // IDA Action (0x48D640): [C1][05][18][dir][accion]; el 0x01 del decompile
            // es el tamano provisorio, no un dato.
            pkt[0] = 0xC1; pkt[1] = 0x05; pkt[2] = 0x18;
            pkt[3] = heading; pkt[4] = 108;
            Combat_SendPlainPacket97k(pkt, 5);
        }

        // PlayBuffer 30 (sonido de paso) al final, per IDA L2065
        PlayBuffer(30, AsObject(Hero), 0);
        return;
    }

    // ──────────────────────────────────────────────────────────────────────────
    // CASE 4 (action_id=5) — Cast skill
    //
    // Flow (per IDA Action.c:2244-2583):
    //  1. Resolve skill type from SkillModeFlag/SelectedSkillSlot (+ skill table).
    //  2. Validate target (MovementSkillTarget = MovementSkillTarget) is alive.
    //  3. Skill type dispatch:
    //     a) Direct-target skills (1-4,7,11,17): in-range — sub_4889D0(c,o);
    //        out-of-range — PathFinding2 — c+748=1
    //     b) Magic skills (19-23,43,49,56): in-range — UseSkillElf,
    //        out-of-range — PathFinding2
    //     c) AOE skills (26,27,28): same as magic but require LOS
    //     d) Warrior melee skills (47): in-range — UseSkillWarrior(c,o);
    //        fuera de alcance — PathFinding2 con alcance ×1.2
    //     e) Special heal/buff (51): same as elf magic but LOS-gated
    // ──────────────────────────────────────────────────────────────────────────
    case 4: {
        // Action 0x48D640 does not always read Hero+913.  Its queued path
        // preserves the direct selector when SkillModeFlag is clear.
        const BYTE* const attributes = (const BYTE*)(uintptr_t)CharacterAttributePtr;
        const int skillType = SkillModeFlag
            ? (attributes ? attributes[(BYTE)SelectedSkillSlot + 87] : 0)
            : (int)SelectedSkillSlot;                             // IDA: v62

        int skillTarget = (int)MovementSkillTarget;  // MovementSkillTarget
        if (skillTarget < 0) {
            return;
        }
        char* pTgt = ACTION_CHARS_CLIENT + CHARACTER_STRIDE * skillTarget;
        if (*(unsigned char*)&((CHARACTER*)(uintptr_t)(pTgt))->Dead != 0) {
            return;
        }

        int tgtGX = (int)(*(float*)(pTgt + 16) * 0.01f);
        int tgtGY = (int)(*(float*)(pTgt + 20) * 0.01f);
        // IDA L2302/2305, L2380/2381, L2427/2428, L2495/2496: los cuatro
        // sub-casos escriben los globales TargetX/TargetY antes del chequeo
        // de alcance.
        TargetX = (DWORD)tgtGX;                      // IDA: TargetX
        TargetY = (DWORD)tgtGY;                      // IDA: TargetY

        int skillRange = Combat_GetSkillRange97k(skillType);

        float dx = *(float*)(o + 16) - ((float)tgtGX * 100.0f + 50.0f);
        float dy = *(float*)(o + 20) - ((float)tgtGY * 100.0f + 50.0f);
        float dist = dx*dx + dy*dy;
        float rng  = (float)skillRange * 100.0f;
        bool inRange = (dist <= rng * rng);
        bool forceWalk = (AsCharacter(c)->SafeZone != 0);

        // Lee la posición de grilla del héroe (encriptada, pero en nuestro build es un DWORD plano)
        int heroGX = AsCharacter(c)->PositionX;
        int heroGY = AsCharacter(c)->PositionY;

        switch (skillType) {

        // ─── Direct-target skills (Falling Slash, Lunge, Uppercut, Cyclone,
        //                          Slash, Triple Shot, Sleep) ??????
        case 1: case 2: case 3: case 4: case 7: case 11: case 17:
            if (inRange && !forceWalk) {
                if (Path_IsLineClear(heroGX, heroGY, tgtGX, tgtGY)) {
                    // Direct-target wizard path (UseSkillWizard @ 004889D0).
                    Combat_UseWizardSkill((intptr_t)c, (intptr_t)o);
                }
            } else {
                if (Path_FindRoute(heroGX, heroGY, tgtGX, tgtGY,
                                 (unsigned char*)(c + EntityOffset(852)), (float)skillRange)) {
                    AsCharacter(c)->Movement = 1;
                }
            }
            break;

        // Action.c LABEL_123: estos IDs comparten el camino de duración de guerrero con
        // el gate de alcance ×1.2. No usan el helper de mago acá.
        case 19: case 20: case 21: case 22: case 23:
        case 43: case 49: case 56:
        case 47:
            if (skillType == 47 && *(unsigned short*)&((CHARACTER*)(uintptr_t)(ACTION_HERO))->Helper.Type != 818) {
                return;
            }
            if ((float)skillRange * 1.2f * 100.0f < (float)sqrt((double)dist) || forceWalk) {
                if (Path_FindRoute(heroGX, heroGY, tgtGX, tgtGY,
                                 (unsigned char*)(c + EntityOffset(852)),
                                 (float)skillRange * 1.2f)) {
                    AsCharacter(c)->Movement = 1;
                }
            } else {
                Combat_UseWarriorSkill((intptr_t)c, (intptr_t)o);  // UseSkillWarrior
            }
            break;

        // Targeted Elf support skills (Heal, Greater Defense, Greater Damage).
        // El dispatch usa UseSkillElf, que manda C3:19 con este objetivo.
        case 26: case 27: case 28:
            if (inRange && !forceWalk) {
                if (Path_IsLineClear(heroGX, heroGY, tgtGX, tgtGY)) {
                    Combat_UseElfSkill((intptr_t)c, (intptr_t)o);  // UseSkillElf (AOE)
                }
                // IDA (LABEL_184) no hace nada si CheckWall falla: si la linea de vista
                // esta cortada, el skill simplemente no sale y la accion queda
                // encolada hasta el proximo click (no caminar hacia el blanco).
            } else {
                if (Path_FindRoute(heroGX, heroGY, tgtGX, tgtGY,
                                 (unsigned char*)(c + EntityOffset(852)), (float)skillRange)) {
                    AsCharacter(c)->Movement = 1;
                }
            }
            break;

        // El skill 51 sigue el mismo dispatch de alcance / línea de vista en IDA.
        case 51:
            if (inRange && !forceWalk) {
                if (Path_IsLineClear(heroGX, heroGY, tgtGX, tgtGY)) {
                    Combat_UseElfSkill((intptr_t)c, (intptr_t)o);
                }
                // IDA (LABEL_184) no hace nada si CheckWall falla: si la linea de vista
                // esta cortada, el skill simplemente no sale y la accion queda
                // encolada hasta el proximo click (no caminar hacia el blanco).
            } else {
                if (Path_FindRoute(heroGX, heroGY, tgtGX, tgtGY,
                                 (unsigned char*)(c + EntityOffset(852)), (float)skillRange)) {
                    AsCharacter(c)->Movement = 1;
                }
            }
            break;

        default:
            return;
        }

        // Nota: después del dispatch, IDA hace el refcount anti-tamper de hash al final
        // SkillAttribute entry — skipped per project policy.
        // The skill helpers (UseSkillWarrior/Elf) handle their own packet
        // 0x19 send (PMSG_SKILL_ATTACK [skill_lo][skill_hi][tgtH][tgtL]).
        return;
    }

    default:
        return;
    }
}

// Combat_AttackEffect.cpp
//
// AttackEffect (IDA 0x00445230) -- los efectos visuales del ataque de los
// MONSTRUOS.  Es el port crudo del decompile (la macro IDA_PORT_00445230 está
// definida en globals.h, así que este código está vivo).
//
// El selector del switch es `Owner+747`, el TIPO DE MONSTRUO de Monster.txt.
// Para el heroe ese byte vale 0xFF, asi que no matchea ningun case: la funcion
// es un no-op para el jugador POR DISENO del binario.  Los efectos de los
// skills del jugador viven en los tres switches de MoveCharacter.
//
// Los `AE_*` de abajo son shims que neutralizan el ruido anti-tamper del
// decompile (hash-table, CErrorReport, operator_new) sin tocar la logica.



// === AttackEffect (0x00445230) ===
// Gateada por IDA_PORT_00445230, que esta definida.
extern "C" void DbgLogPublic(const char* msg);   // probe AEDBG (temporal)

// ─────────────────────────────────────────────────────────────────────────────
// Shims de compatibilidad para el port crudo de AttackEffect.
//
// El decompile de IDA trae el ruido anti-tamper tal cual (hash-table +
// CErrorReport + operator_new/delete alrededor de CADA lectura del byte de
// skill en Owner+770). Por policy del proyecto ese ruido no se ejecuta.
//
// Camino real en nuestro build: g_HashTableCtx tiene capacity=1 con el slot 0
// como centinela (key=0), asi que el primer `memcmp(&v245 /*0*/, keys[0] /*0*/)`
// da match, rompe el while y cae directo al `LABEL_*: Ownerx = *vN;` que lee el
// byte EN CLARO — que es exactamente lo que queremos (todo el resto del port
// escribe/lee Owner+770 sin encriptar). El segundo bloque (re-encrypt) no entra
// al while por la misma razon y no toca nada.
//
// Estos shims neutralizan las llamadas para que compile sin editar los ~60
// bloques a mano (menos riesgo de romper la logica de gameplay al reescribir).
// Se hace #undef de todo justo despues del #endif de esta funcion.
// ─────────────────────────────────────────────────────────────────────────────
namespace CErrorReport { inline void Write(void*, const char*) {} }
static const char aHashTableFullG[] = "hash table full";
static DWORD      g_ErrorReport = 0;

// Scratch fijo: el "nodo" que crea el ruido anti-tamper nunca se lee (el insert
// es no-op), asi que devolver un buffer estatico evita el leak de operator_new.
static BYTE g_AE_HashScratch[16];
static inline uintptr_t AE_new(size_t)        { return (uintptr_t)g_AE_HashScratch; }
static inline void  AE_delete(uintptr_t)      {}
// Reemplaza el dispatch inline `(*(int(**)(int*,DWORD))(MAIN_HASH_CLASS+12))(...)`.
// En nuestro build ese slot es HashFn_Sentinel (globals.cpp) y devuelve 0; el
// shim evita el deref de vtable sin cambiar el comportamiento.
static inline int AE_ht_hash(uintptr_t) { return 0; }
static inline unsigned int AE_ht_index(const void*, DWORD) { return 0xFFFFFFFFu; }
// DESVIACION: los sondeos inline buscan `Owner+770` en la tabla compartida.
// Si otra inserción del port dejó esa clave en el slot, la rama de descifrado
// leía el nodo con AE_ht_index == -1 (puntero nulo): crash con el anillo de
// transformación. Acá la tabla se ve vacía; el byte del skill ya está en claro.
static inline unsigned int AE_ht_capacity() { return 0; }
static inline void  AE_ht_noop2(const void*, uintptr_t)        {}
static inline void  AE_ht_noop3(const void*, uintptr_t, uintptr_t) {}
static inline unsigned char AE_SkillRead(const void* ctx, const void* p)
{ return AE_SkillRead((DWORD)(uintptr_t)ctx, (unsigned char*)p); }

// Wrappers de tipo: Hex-Rays pasa enteros/DWORD donde functions.h declara
// float*/void*. Se castea aca en vez de tocar los ~50 call sites.
static inline float* AE_CreateEffect(int type, float* p1, float* p2, float* p3,
                                     int a4, intptr_t a5, int a6, int a7, int flag)
{ return CreateEffect(type, p1, p2, p3, (float*)(intptr_t)a4, (float*)(intptr_t)a5,
                      (float*)(intptr_t)a6, (float*)(intptr_t)a7, (byte)flag); }
static inline float* AE_CreateEffect(int type, float* p1, float* p2, float* p3,
                                     int a4, intptr_t a5, float* a6, int a7, int flag)
{ return CreateEffect(type, p1, p2, p3, (float*)(intptr_t)a4, (float*)(intptr_t)a5,
                      a6, (float*)(intptr_t)a7, (byte)flag); }
static inline void* AE_CreateJoint(int type, float* p1, float* p2, float* p3,
                                   int sub, intptr_t owner, double scale, int a, int b)
{ return CreateJoint(type, p1, p2, p3, (unsigned int)sub, owner, (float)scale,
                      (short)a, (unsigned char)b); }
static inline void AE_TransformPosition(uintptr_t model, const void* mat,
                                        float* pos, float* out, int flag)
{ BMD_TransformPosition((void*)(uintptr_t)model, (float*)mat, pos, out, (char)flag); }

#define Models                        ModelsBase
#define Matrix                        TempBoneMatrixA   // IDA `Matrix` @ 0x07ABF444
#define operator_new(n)               AE_new((size_t)(n))
#undef  delete__
#define delete__(p)                   AE_delete((DWORD)(uintptr_t)(p))
#define AE_HashLookup(ctx, key)        AE_ht_index((const void*)(ctx), (DWORD)(key))
#pragma push_macro("HashTableCapacity")
#undef  HashTableCapacity
#define HashTableCapacity                  AE_ht_capacity()
#define HashTable_Insert(ctx, node, key)  AE_ht_noop3((const void*)(ctx), (DWORD)(uintptr_t)(node), (DWORD)(key))
#define Packet_EncryptByte(node, key)       AE_ht_noop2((const void*)(uintptr_t)(node), (DWORD)(uintptr_t)(key))
#define PACKET_ENCRYPT(ctx, key)      AE_ht_noop2((const void*)(ctx), (DWORD)(uintptr_t)(key))
#define AE_SkillRead(ctx, p)          AE_SkillRead((const void*)(ctx), (const void*)(p))
#define Effect_SpawnBombRingCompat(pos)             Effect_SpawnBombRingCompat((float*)(uintptr_t)(pos))
#define CreateJoint                   AE_CreateJoint
#define TransformPosition(a,b,c,d,e)  AE_TransformPosition((uintptr_t)(a), (const void*)(b), (c), (d), (e))
#undef  CreateEffect
#define CreateEffect                  AE_CreateEffect

void __cdecl AttackEffect(intptr_t Owner)
{
  // Guard de port (no esta en IDA): si la tabla de modelos todavia no esta
  // cargada, `Models + 188*type` seria un puntero basura que TransformPosition
  // deferenciaria. La version parcial de Combat_LegacyAttackEffects.cpp tenia el mismo guard.
  if (!Owner || !ModelsBase) return;

  intptr_t v2; // edi
  char v3; // al
  char *v4; // ebx
  unsigned int v5; // eax
  bool v6; // cf
  intptr_t v7; // eax
  unsigned int v8; // eax
  char *v9; // esi
  unsigned char v10; // al
  char *v11; // eax
  char v12; // cl
  char v13; // cl
  unsigned int v14; // eax
  BYTE *v15; // edi
  char v16; // al
  BYTE *v17; // esi
  char v18; // al
  bool v19; // zf
  signed int v20; // eax
  double v21; // st7
  int v22; // edi
  intptr_t v23; // eax
  float *v24; // ebx
  float *v25; // esi
  char v26; // al
  char *v27; // ebx
  unsigned int v28; // edx
  const char *v29; // edi
  intptr_t v30; // eax
  unsigned int v31; // eax
  char *v32; // esi
  unsigned char v33; // al
  char *v34; // eax
  char v35; // cl
  char v36; // cl
  unsigned int v37; // eax
  BYTE *v38; // edi
  char v39; // al
  BYTE *v40; // esi
  char v41; // al
  int v42; // esi
  int v43; // eax
  char v44; // al
  int v45; // esi
  float v46; // eax
  double v47; // st7
  float v48; // ecx
  float v49; // edx
  float v50; // eax
  int v51; // eax
  float v52; // eax
  float v53; // ecx
  double v54; // st7
  intptr_t v55; // edx
  float v56; // ecx
  float v57; // edx
  float v58; // eax
  double v59; // st7
  intptr_t v60; // ecx
  char *v61; // ebx
  unsigned int v62; // edx
  const char *v63; // edi
  intptr_t v64; // eax
  unsigned int v65; // eax
  char *v66; // esi
  unsigned char v67; // al
  char *v68; // eax
  char v69; // cl
  char v70; // cl
  unsigned int v71; // eax
  BYTE *v72; // edi
  char v73; // al
  BYTE *v74; // esi
  char v75; // al
  char v76; // al
  int v77; // esi
  int v78; // eax
  char v79; // al
  char *v80; // ebx
  unsigned int v81; // edx
  const char *v82; // edi
  intptr_t v83; // eax
  unsigned int v84; // eax
  char *v85; // esi
  unsigned char v86; // al
  char *v87; // eax
  char v88; // cl
  char v89; // cl
  unsigned int v90; // eax
  BYTE *v91; // edi
  char v92; // al
  BYTE *v93; // esi
  char v94; // al
  int v95; // esi
  float v96; // ecx
  double v97; // st7
  char *v98; // ebx
  unsigned int v99; // edx
  const char *v100; // edi
  intptr_t v101; // eax
  unsigned int v102; // eax
  char *v103; // esi
  unsigned char v104; // al
  char *v105; // eax
  char v106; // cl
  char v107; // cl
  unsigned int v108; // eax
  BYTE *v109; // edi
  char v110; // al
  BYTE *v111; // esi
  char v112; // al
  intptr_t v113; // ebx
  int v114; // eax
  float v115; // eax
  float v116; // ecx
  char *v117; // ebx
  intptr_t v118; // eax
  unsigned int v119; // eax
  char *v120; // esi
  unsigned char v121; // al
  char *v122; // eax
  char v123; // cl
  char v124; // cl
  unsigned int v125; // eax
  BYTE *v126; // eax
  char v127; // cl
  int v128; // esi
  float v129; // eax
  double v130; // st7
  char *v131; // ebx
  unsigned int v132; // edx
  const char *v133; // edi
  intptr_t v134; // eax
  unsigned int v135; // eax
  char *v136; // esi
  unsigned char v137; // al
  char *v138; // eax
  char v139; // cl
  char v140; // cl
  unsigned int v141; // eax
  BYTE *v142; // edi
  char v143; // al
  BYTE *v144; // esi
  char v145; // al
  double v146; // st7
  float v147; // ecx
  float v148; // edx
  float v149; // eax
  double v150; // st7
  int v151; // esi
  char *v152; // ebx
  unsigned int v153; // edx
  const char *v154; // edi
  intptr_t v155; // eax
  unsigned int v156; // eax
  char *v157; // esi
  unsigned char v158; // al
  char *v159; // eax
  char v160; // cl
  char v161; // cl
  unsigned int v162; // eax
  BYTE *v163; // edi
  char v164; // al
  BYTE *v165; // esi
  char v166; // al
  float v167; // eax
  float v168; // ecx
  double v169; // st7
  float v170; // ecx
  char *v171; // ebx
  unsigned int v172; // edx
  const char *v173; // edi
  intptr_t v174; // eax
  unsigned int v175; // eax
  char *v176; // esi
  unsigned char v177; // al
  char *v178; // eax
  char v179; // cl
  char v180; // cl
  unsigned int v181; // eax
  BYTE *v182; // edi
  char v183; // al
  BYTE *v184; // esi
  char v185; // al
  int v186; // esi
  unsigned int v187; // ebx
  intptr_t v188; // eax
  char *v189; // edi
  char v190; // bl
  double v191; // st7
  unsigned int v192; // eax
  char *v193; // esi
  unsigned char v194; // al
  char *v195; // eax
  char v196; // cl
  char v197; // cl
  double v198; // st7
  int v199; // ebx
  int v200; // eax
  intptr_t v201; // ecx
  short v202; // ax
  intptr_t v203; // esi
  float v204; // ecx
  float v205; // edx
  float v206; // ecx
  float v207; // edx
  float v208; // edx
  float v209; // eax
  float v210; // ecx
  double v211; // st7
  intptr_t v212; // edx
  float *v213; // ebp
  int v214; // edi
  int k; // ebx
  int m; // ebx
  int j; // edi
  int i; // edi
  int v219; // edi
  int v220; // edi
  int v221; // edi
  int ii; // edi
  int n; // edi
  int jj; // edi
  intptr_t v225; // edi
  int v226; // eax
  float v227; // eax
  float (*v228)[4]; // eax
  float v229; // ecx
  float (*v230)[4]; // [esp-10h] [ebp-7Ch]
  float (*v231)[4]; // [esp-10h] [ebp-7Ch]
  float (*v232)[4]; // [esp-10h] [ebp-7Ch]
  intptr_t This; // [esp+10h] [ebp-5Ch]
  unsigned int v234; // [esp+14h] [ebp-58h]
  unsigned int v235; // [esp+14h] [ebp-58h]
  unsigned int v236; // [esp+14h] [ebp-58h]
  unsigned int v237; // [esp+14h] [ebp-58h]
  unsigned int v238; // [esp+14h] [ebp-58h]
  unsigned int v239; // [esp+14h] [ebp-58h]
  unsigned int v240; // [esp+14h] [ebp-58h]
  unsigned int v241; // [esp+14h] [ebp-58h]
  unsigned int v242; // [esp+14h] [ebp-58h]
  intptr_t v243; // [esp+18h] [ebp-54h] BYREF
  const char *v244; // [esp+1Ch] [ebp-50h] BYREF
  intptr_t v245; // [esp+20h] [ebp-4Ch] BYREF
  float v246[3]; // [esp+24h] [ebp-48h] BYREF
  float TargetPosition[3]; // [esp+30h] [ebp-3Ch] BYREF
  float v248[3]; // [esp+3Ch] [ebp-30h] BYREF
  float Light[3]; // [esp+48h] [ebp-24h] BYREF
  float Angle[3]; // [esp+54h] [ebp-18h] BYREF
  float Position[3]; // [esp+60h] [ebp-Ch] BYREF
  DWORD Ownera; // [esp+70h] [ebp+4h]
  char Ownerb; // [esp+70h] [ebp+4h]
  DWORD Ownerc; // [esp+70h] [ebp+4h]
  char Ownerd; // [esp+70h] [ebp+4h]
  DWORD Ownere; // [esp+70h] [ebp+4h]
  char Ownerf; // [esp+70h] [ebp+4h]
  DWORD Ownerg; // [esp+70h] [ebp+4h]
  char Ownerh; // [esp+70h] [ebp+4h]
  int Ownery; // [esp+70h] [ebp+4h]
  signed int Owneri; // [esp+70h] [ebp+4h]
  DWORD Ownerj; // [esp+70h] [ebp+4h]
  char Ownerk; // [esp+70h] [ebp+4h]
  unsigned int Ownerl; // [esp+70h] [ebp+4h]
  char Ownerm; // [esp+70h] [ebp+4h]
  signed int Ownern; // [esp+70h] [ebp+4h]
  DWORD Ownero; // [esp+70h] [ebp+4h]
  char Ownerp; // [esp+70h] [ebp+4h]
  DWORD Ownerq; // [esp+70h] [ebp+4h]
  char Ownerr; // [esp+70h] [ebp+4h]
  DWORD Owners; // [esp+70h] [ebp+4h]
  char Ownert; // [esp+70h] [ebp+4h]
  signed int Owneru; // [esp+70h] [ebp+4h]
  DWORD Ownerv; // [esp+70h] [ebp+4h]
  float Ownerw; // [esp+70h] [ebp+4h]
  float Ownerx; // [esp+70h] [ebp+4h]

  v2 = Models + BMD_STRIDE * AsCharacter(Owner)->Object.Type;
  This = v2;
  rand();
  v3 = AsCharacter(Owner)->MonsterIndex;
  memset(v248, 0, sizeof(v248));
  Light[0] = 1.0;
  Light[1] = 1.0;
  Light[2] = 1.0;
  switch ( v3 )
  {
    case 35:
      v171 = (char *)(Owner + EntityOffset(770));
      v243 = Owner + EntityOffset(770);
      v172 = AE_ht_hash(Owner + EntityOffset(770));
      v245 = 0;
      Owners = 0;
      if ( HashTableCapacity )
      {
        while ( 1 )
        {
          v173 = (const char *)(HashTableKeys + 4 * v172);
          v244 = v173;
          if ( !memcmp((const char *)&v245, v173, 4) )
          {
            break;
          }
          if ( !memcmp((const char *)&v243, v244, 4) )
          {
            if ( v172 == -1 )
            {
              break;
            }
            v175 = AE_HashLookup(&MAIN_HASH_CLASS, Owner + EntityOffset(770));
            if ( v175 == -1 ) return;
            v176 = *(char **)(HashTableValues + 4 * v175);
            if ( v176 == 0 ) return;
            v177 = v176[1] + 1;
            v176[1] = v177;
            if ( v177 < 2u )
            {
              v178 = (char *)operator_new(1u);
              v179 = *v176;
              *v178 = *v176;
              v179 -= 35;
              *v178 = v179;
              v180 = (PacketXorKey16[0] ^ v179) - 71;
              *v178 = v180;
              *v171 = v180;
              delete__(v178);
            }
            goto LABEL_265;
          }
          v172 = (v172 + 1) % HashTableCapacity;
          if ( ++Owners >= HashTableCapacity )
          {
            goto LABEL_263;
          }
        }
      }
      else
      {
LABEL_263:
        CErrorReport::Write(&g_ErrorReport, aHashTableFullG);
      }
      v174 = operator_new(2u);
      *(BYTE *)(v174 + 1) = 1;
      HashTable_Insert(&MAIN_HASH_CLASS, v174, Owner + EntityOffset(770));
LABEL_265:
      Ownert = *v171;
      v244 = (const char *)(Owner + EntityOffset(770));
      v242 = AE_ht_hash(Owner + EntityOffset(770));
      v245 = 0;
      v243 = 0;
      if ( HashTableCapacity )
      {
        while ( memcmp((const char *)&v245, (const char *)(HashTableKeys + 4 * v242), 4) )
        {
          if ( !memcmp((const char *)&v244, (const char *)(HashTableKeys + 4 * v242), 4) )
          {
            if ( v242 != -1 )
            {
              v181 = AE_HashLookup(&MAIN_HASH_CLASS, Owner + EntityOffset(770));
              if ( v181 == -1 ) return;
              v182 = *(BYTE **)(HashTableValues + 4 * v181);
              if ( v182 == 0 ) return;
              v183 = v182[1] - 1;
              v182[1] = v183;
              if ( !v183 )
              {
                v184 = (BYTE *)operator_new(1u);
                v185 = *v171 + 71;
                *v184 = v185;
                *v184 = (PacketXorKey16[0] ^ v185) + 35;
                *v171 = rand();
                *v182 = *v184;
                delete__(v184);
              }
            }
            break;
          }
          v6 = ++v243 < HashTableCapacity;
          v242 = (v242 + 1) % HashTableCapacity;
          if ( !v6 )
          {
            goto LABEL_269;
          }
        }
      }
      else
      {
LABEL_269:
        CErrorReport::Write(&g_ErrorReport, aHashTableFullG);
      }
      if ( Ownert == 50 && AsCharacter(Owner)->SkillStage == 1 )
      {
        v186 = 0;
        Owneru = 0;
        do
        {
          v246[2] = (double)Owneru * 20.0;
          v246[0] = 0.0;
          v246[1] = 0.0;
          CreateEffect(191, (float *)(Owner + 16), v246, (float *)(Owner + 232), 1, Owner, -1, 0, 0);
          Owneru = ++v186;
        }
        while ( v186 < 18 );
        PlayBuffer(46, 0, 0);
      }
      break;
    case 38:
    case 67:
      v244 = (const char *)(Owner + EntityOffset(770));
      v187 = AE_ht_hash(Owner + EntityOffset(770));
      v245 = 0;
      Ownerv = 0;
      if ( HashTableCapacity )
      {
        while ( memcmp((const char *)&v245, (const char *)(HashTableKeys + 4 * v187), 4) )
        {
          if ( !memcmp((const char *)&v244, (const char *)(HashTableKeys + 4 * v187), 4) )
          {
            if ( v187 == -1 )
            {
              break;
            }
            v189 = (char *)(Owner + EntityOffset(770));
            v192 = AE_HashLookup(&MAIN_HASH_CLASS, Owner + EntityOffset(770));
            if ( v192 == -1 ) return;
            v193 = *(char **)(HashTableValues + 4 * v192);
            if ( v193 == 0 ) return;
            v194 = v193[1] + 1;
            v193[1] = v194;
            if ( v194 < 2u )
            {
              v195 = (char *)operator_new(1u);
              v196 = *v193;
              *v195 = *v193;
              v196 -= 35;
              *v195 = v196;
              v197 = (PacketXorKey16[0] ^ v196) - 71;
              *v195 = v197;
              *v189 = v197;
              delete__(v195);
            }
            goto LABEL_293;
          }
          v6 = ++Ownerv < HashTableCapacity;
          v187 = (v187 + 1) % HashTableCapacity;
          if ( !v6 )
          {
            goto LABEL_291;
          }
        }
      }
      else
      {
LABEL_291:
        CErrorReport::Write(&g_ErrorReport, aHashTableFullG);
      }
      v188 = operator_new(2u);
      v189 = (char *)(Owner + EntityOffset(770));
      *(BYTE *)(v188 + 1) = 1;
      HashTable_Insert(&MAIN_HASH_CLASS, v188, Owner + EntityOffset(770));
LABEL_293:
      v190 = *v189;
      PACKET_ENCRYPT(&MAIN_HASH_CLASS, v189);
      if ( v190 == 50 )
      {
        if ( AsCharacter(Owner)->SkillStage == 1 )
        {
          CreateEffect(200, (float *)(Owner + 16), (float *)(Owner + 28), (float *)(Owner + 232), 0, 0, (float *)-1, 0, 0);
          CreateEffect(201, (float *)(Owner + 16), (float *)(Owner + 28), (float *)(Owner + 232), 0, 0, (float *)-1, 0, 0);
          PlayBuffer(89, 0, 0);
        }
        TargetPosition[0] = (double)(rand() % 1024) + AsCharacter(Owner)->Object.Position[0] - 512.0;
        v191 = (double)(rand() % 1024) + AsCharacter(Owner)->Object.Position[1];
        TargetPosition[2] = AsCharacter(Owner)->Object.Position[2];
        TargetPosition[1] = v191 - 512.0;
        CreateEffect(191, TargetPosition, (float *)(Owner + 28), (float *)(Owner + 232), 0, 0, (float *)-1, 0, 0);
        goto LABEL_75;
      }
      break;
    case 42:
      v152 = (char *)(Owner + EntityOffset(770));
      v243 = Owner + EntityOffset(770);
      v153 = AE_ht_hash(Owner + EntityOffset(770));
      v245 = 0;
      Ownerq = 0;
      if ( HashTableCapacity )
      {
        while ( 1 )
        {
          v154 = (const char *)(HashTableKeys + 4 * v153);
          v244 = v154;
          if ( !memcmp((const char *)&v245, v154, 4) )
          {
            break;
          }
          if ( !memcmp((const char *)&v243, v244, 4) )
          {
            if ( v153 == -1 )
            {
              break;
            }
            v156 = AE_HashLookup(&MAIN_HASH_CLASS, Owner + EntityOffset(770));
            if ( v156 == -1 ) return;
            v157 = *(char **)(HashTableValues + 4 * v156);
            if ( v157 == 0 ) return;
            v158 = v157[1] + 1;
            v157[1] = v158;
            if ( v158 < 2u )
            {
              v159 = (char *)operator_new(1u);
              v160 = *v157;
              *v159 = *v157;
              v160 -= 35;
              *v159 = v160;
              v161 = (PacketXorKey16[0] ^ v160) - 71;
              *v159 = v161;
              *v152 = v161;
              delete__(v159);
            }
            goto LABEL_238;
          }
          v153 = (v153 + 1) % HashTableCapacity;
          if ( ++Ownerq >= HashTableCapacity )
          {
            goto LABEL_236;
          }
        }
      }
      else
      {
LABEL_236:
        CErrorReport::Write(&g_ErrorReport, aHashTableFullG);
      }
      v155 = operator_new(2u);
      *(BYTE *)(v155 + 1) = 1;
      HashTable_Insert(&MAIN_HASH_CLASS, v155, Owner + EntityOffset(770));
LABEL_238:
      Ownerr = *v152;
      v244 = (const char *)(Owner + EntityOffset(770));
      v241 = AE_ht_hash(Owner + EntityOffset(770));
      v245 = 0;
      v243 = 0;
      if ( HashTableCapacity )
      {
        while ( memcmp((const char *)&v245, (const char *)(HashTableKeys + 4 * v241), 4) )
        {
          if ( !memcmp((const char *)&v244, (const char *)(HashTableKeys + 4 * v241), 4) )
          {
            if ( v241 != -1 )
            {
              v162 = AE_HashLookup(&MAIN_HASH_CLASS, Owner + EntityOffset(770));
              if ( v162 == -1 ) return;
              v163 = *(BYTE **)(HashTableValues + 4 * v162);
              if ( v163 == 0 ) return;
              v164 = v163[1] - 1;
              v163[1] = v164;
              if ( !v164 )
              {
                v165 = (BYTE *)operator_new(1u);
                v166 = *v152 + 71;
                *v165 = v166;
                *v165 = (PacketXorKey16[0] ^ v166) + 35;
                *v152 = rand();
                *v163 = *v165;
                delete__(v165);
              }
            }
            break;
          }
          v6 = ++v243 < HashTableCapacity;
          v241 = (v241 + 1) % HashTableCapacity;
          if ( !v6 )
          {
            goto LABEL_242;
          }
        }
      }
      else
      {
LABEL_242:
        CErrorReport::Write(&g_ErrorReport, aHashTableFullG);
      }
      if ( Ownerr == 50 )
      {
        if ( AsCharacter(Owner)->SkillStage == 1 )
        {
          v230 = (float (*)[4])((intptr_t)AsCharacter(Owner)->Object.BoneMatrices + 528);
          memset(v248, 0, sizeof(v248));
          TransformPosition(This, v230, v248, TargetPosition, 1);
          v167 = AsCharacter(Owner)->Object.Angle[1];
          v246[0] = AsCharacter(Owner)->Object.Angle[0] - 20.0;
          v246[2] = AsCharacter(Owner)->Object.Angle[2] - 30.0;
          v246[1] = v167;
          CreateEffect(191, TargetPosition, v246, (float *)(Owner + 232), 2, 0, -1, 0, 0);
          v168 = AsCharacter(Owner)->Object.Angle[2];
          v169 = AsCharacter(Owner)->Object.Angle[0] - 30.0;
          v246[1] = AsCharacter(Owner)->Object.Angle[1];
          v246[0] = v169;
          v246[2] = v168;
          CreateEffect(191, TargetPosition, v246, (float *)(Owner + 232), 2, 0, -1, 0, 0);
          v170 = AsCharacter(Owner)->Object.Angle[1];
          v246[0] = AsCharacter(Owner)->Object.Angle[0] - 20.0;
          v246[2] = AsCharacter(Owner)->Object.Angle[2] + 30.0;
          v246[1] = v170;
          CreateEffect(191, TargetPosition, v246, (float *)(Owner + 232), 2, 0, -1, 0, 0);
          PlayBuffer(46, 0, 0);
        }
        goto LABEL_31;
      }
      break;
    case 45:
      v199 = 4;
      do
      {
        v248[0] = (float)(rand() % 32 - 16);
        v248[1] = (float)(rand() % 32 - 16);
        v200 = rand() % 32;
        v201 = (intptr_t)AsCharacter(Owner)->Object.BoneMatrices;
        v248[2] = (float)(v200 - 16);
        TransformPosition(v2, (float (*)[4])(v201 + 96), v248, TargetPosition, 1);
        Particle_Spawn(1241, TargetPosition, (float *)(Owner + 28), Light, 0, 1.0, 0);
        Particle_Spawn(1206, TargetPosition, (float *)(Owner + 28), Light, 0, 1.0, 0);
        --v199;
      }
      while ( v199 );
      break;
    case 49:
      if ( AsCharacter(Owner)->SkillStage % 5 == 1 )
      {
        TransformPosition(v2, (float (*)[4])((intptr_t)AsCharacter(Owner)->Object.BoneMatrices + 3024), v248, TargetPosition, 1);
        CreateEffect(1211, TargetPosition, (float *)(Owner + 28), (float *)(Owner + 232), 0, 0, (float *)-1, 0, 0);
      }
      v131 = (char *)(Owner + EntityOffset(770));
      v243 = Owner + EntityOffset(770);
      v132 = AE_ht_hash(Owner + EntityOffset(770));
      v245 = 0;
      Ownero = 0;
      if ( HashTableCapacity )
      {
        while ( 1 )
        {
          v133 = (const char *)(HashTableKeys + 4 * v132);
          v244 = v133;
          if ( !memcmp((const char *)&v245, v133, 4) )
          {
            break;
          }
          if ( !memcmp((const char *)&v243, v244, 4) )
          {
            if ( v132 == -1 )
            {
              break;
            }
            v135 = AE_HashLookup(&MAIN_HASH_CLASS, Owner + EntityOffset(770));
            if ( v135 == -1 ) return;
            v136 = *(char **)(HashTableValues + 4 * v135);
            if ( v136 == 0 ) return;
            v137 = v136[1] + 1;
            v136[1] = v137;
            if ( v137 < 2u )
            {
              v138 = (char *)operator_new(1u);
              v139 = *v136;
              *v138 = *v136;
              v139 -= 35;
              *v138 = v139;
              v140 = (PacketXorKey16[0] ^ v139) - 71;
              *v138 = v140;
              *v131 = v140;
              delete__(v138);
            }
            goto LABEL_210;
          }
          v132 = (v132 + 1) % HashTableCapacity;
          if ( ++Ownero >= HashTableCapacity )
          {
            goto LABEL_208;
          }
        }
      }
      else
      {
LABEL_208:
        CErrorReport::Write(&g_ErrorReport, aHashTableFullG);
      }
      v134 = operator_new(2u);
      *(BYTE *)(v134 + 1) = 1;
      HashTable_Insert(&MAIN_HASH_CLASS, v134, Owner + EntityOffset(770));
LABEL_210:
      Ownerp = *v131;
      v244 = (const char *)(Owner + EntityOffset(770));
      v240 = AE_ht_hash(Owner + EntityOffset(770));
      v245 = 0;
      v243 = 0;
      if ( HashTableCapacity )
      {
        while ( memcmp((const char *)&v245, (const char *)(HashTableKeys + 4 * v240), 4) )
        {
          if ( !memcmp((const char *)&v244, (const char *)(HashTableKeys + 4 * v240), 4) )
          {
            if ( v240 != -1 )
            {
              v141 = AE_HashLookup(&MAIN_HASH_CLASS, Owner + EntityOffset(770));
              if ( v141 == -1 ) return;
              v142 = *(BYTE **)(HashTableValues + 4 * v141);
              if ( v142 == 0 ) return;
              v143 = v142[1] - 1;
              v142[1] = v143;
              if ( !v143 )
              {
                v144 = (BYTE *)operator_new(1u);
                v145 = *v131 + 71;
                *v144 = v145;
                *v144 = (PacketXorKey16[0] ^ v145) + 35;
                *v131 = rand();
                *v142 = *v144;
                delete__(v144);
              }
            }
            break;
          }
          v6 = ++v243 < HashTableCapacity;
          v240 = (v240 + 1) % HashTableCapacity;
          if ( !v6 )
          {
            goto LABEL_214;
          }
        }
      }
      else
      {
LABEL_214:
        CErrorReport::Write(&g_ErrorReport, aHashTableFullG);
      }
      if ( Ownerp == 50 && AsCharacter(Owner)->SkillStage == 1 )
      {
        v146 = AsCharacter(Owner)->Object.Angle[2] + 20.0;
        v147 = AsCharacter(Owner)->Object.Angle[1];
        v148 = AsCharacter(Owner)->Object.Position[0];
        v246[0] = AsCharacter(Owner)->Object.Angle[0];
        v149 = AsCharacter(Owner)->Object.Position[1];
        v246[1] = v147;
        v246[2] = v146;
        v150 = AsCharacter(Owner)->Object.Position[2] + 50.0;
        v248[0] = v148;
        v248[1] = v149;
        Light[0] = 0.42000002;
        Light[1] = 0.84000003;
        Light[2] = 1.4;
        v151 = 9;
        v248[2] = v150;
        do
        {
          v246[2] = v246[2] + 40.0;
          CreateEffect(1210, v248, v246, Light, 0, 0, (float *)-1, 0, 0);
          --v151;
        }
        while ( v151 );
      }
      break;
    case 53:
    case 58:
    case 59:
      if ( AsCharacter(Owner)->SkillStage == 1 )
      {
        Effect_SpawnBombRingCompat(Owner + 16);
      }
      if ( AsCharacter(Owner)->SkillStage == 14 && AsCharacter(Owner)->MonsterIndex == 59 )
      {
        v117 = (char *)(Owner + EntityOffset(770));
        v244 = (const char *)(Owner + EntityOffset(770));
        Ownerl = AE_ht_hash(Owner + EntityOffset(770));
        v245 = 0;
        v243 = 0;
        if ( HashTableCapacity )
        {
          while ( memcmp((const char *)&v245, (const char *)(HashTableKeys + 4 * Ownerl), 4) )
          {
            if ( !memcmp((const char *)&v244, (const char *)(HashTableKeys + 4 * Ownerl), 4) )
            {
              if ( Ownerl == -1 )
              {
                break;
              }
              v119 = AE_HashLookup(&MAIN_HASH_CLASS, Owner + EntityOffset(770));
              if ( v119 == -1 ) return;
              v120 = *(char **)(HashTableValues + 4 * v119);
              if ( v120 == 0 ) return;
              v121 = v120[1] + 1;
              v120[1] = v121;
              if ( v121 < 2u )
              {
                v122 = (char *)operator_new(1u);
                v123 = *v120;
                *v122 = *v120;
                v123 -= 35;
                *v122 = v123;
                v124 = (PacketXorKey16[0] ^ v123) - 71;
                *v122 = v124;
                *v117 = v124;
                delete__(v122);
              }
              goto LABEL_181;
            }
            v6 = ++v243 < HashTableCapacity;
            Ownerl = (Ownerl + 1) % HashTableCapacity;
            if ( !v6 )
            {
              goto LABEL_179;
            }
          }
        }
        else
        {
LABEL_179:
          CErrorReport::Write(&g_ErrorReport, aHashTableFullG);
        }
        v118 = operator_new(2u);
        *(BYTE *)(v118 + 1) = 1;
        HashTable_Insert(&MAIN_HASH_CLASS, v118, Owner + EntityOffset(770));
LABEL_181:
        Ownerm = *v117;
        v244 = (const char *)(Owner + EntityOffset(770));
        v239 = AE_ht_hash(Owner + EntityOffset(770));
        v245 = 0;
        v243 = 0;
        if ( HashTableCapacity )
        {
          while ( memcmp((const char *)&v245, (const char *)(HashTableKeys + 4 * v239), 4) )
          {
            if ( !memcmp((const char *)&v244, (const char *)(HashTableKeys + 4 * v239), 4) )
            {
              if ( v239 != -1 )
              {
                v125 = AE_HashLookup(&MAIN_HASH_CLASS, Owner + EntityOffset(770));
                if ( v125 == -1 ) return;
                v126 = *(BYTE **)(HashTableValues + 4 * v125);
                if ( v126 == 0 ) return;
                v127 = v126[1] - 1;
                v126[1] = v127;
                if ( !v127 )
                {
                  Packet_EncryptByte(v126, (BYTE *)(Owner + EntityOffset(770)));
                }
              }
              break;
            }
            v6 = ++v243 < HashTableCapacity;
            v239 = (v239 + 1) % HashTableCapacity;
            if ( !v6 )
            {
              goto LABEL_185;
            }
          }
        }
        else
        {
LABEL_185:
          CErrorReport::Write(&g_ErrorReport, aHashTableFullG);
        }
        if ( Ownerm == 50 )
        {
          v128 = 0;
          Ownern = 0;
          do
          {
            v129 = AsCharacter(Owner)->Object.Angle[1];
            v130 = (double)Ownern * 20.0 + AsCharacter(Owner)->Object.Angle[2];
            v246[0] = AsCharacter(Owner)->Object.Angle[0];
            v246[1] = v129;
            v246[2] = v130;
            CreateEffect(568, (float *)(Owner + 16), v246, (float *)(Owner + 232), 0, 0, (float *)-1, 0, 0);
            Ownern = ++v128;
          }
          while ( v128 < 18 );
        }
      }
      break;
    case 54:
    case 57:
    case -105:
      if ( AsCharacter(Owner)->SkillStage == 1 )
      {
        v113 = (intptr_t)AsCharacter(Owner)->Object.BoneMatrices;
        v114 = AsCharacter(Owner)->Weapon[0].LinkBone;
        v248[0] = 60.0;
        v248[1] = -110.0;
        v248[2] = 0.0;
        TransformPosition(v2, (float (*)[4])(v113 + 48 * v114), v248, TargetPosition, 1);
        CreateEffect(223, (float *)(Owner + 16), (float *)(Owner + 28), (float *)(Owner + 232), 0, Owner, -1, 0, 0);
        if ( AsCharacter(Owner)->MonsterIndex == 57 )
        {
          v115 = AsCharacter(Owner)->Object.Angle[0];
          v116 = AsCharacter(Owner)->Object.Angle[1];
          Angle[2] = AsCharacter(Owner)->Object.Angle[2] + 20.0;
          Angle[0] = v115;
          Angle[1] = v116;
          CreateEffect(223, (float *)(Owner + 16), Angle, (float *)(Owner + 232), 0, Owner, -1, 0, 0);
          Angle[2] = Angle[2] - 40.0;
          CreateEffect(223, (float *)(Owner + 16), Angle, (float *)(Owner + 232), 0, Owner, -1, 0, 0);
        }
      }
      break;
    case 61:
    case 63:
      v19 = v3 == 63;
      v79 = AsCharacter(Owner)->SkillStage;
      if ( v19 )
      {
        if ( v79 == 1 )
        {
          Effect_SpawnBombRingCompat(Owner + 16);
          CreateEffect(241, (float *)(Owner + 16), (float *)(Owner + 28), (float *)(Owner + 232), 0, 0, (float *)-1, 0, 0);
        }
        v80 = (char *)(Owner + EntityOffset(770));
        v243 = Owner + EntityOffset(770);
        v81 = AE_ht_hash(Owner + EntityOffset(770));
        v245 = 0;
        Ownerg = 0;
        if ( HashTableCapacity )
        {
          while ( 1 )
          {
            v82 = (const char *)(HashTableKeys + 4 * v81);
            v244 = v82;
            if ( !memcmp((const char *)&v245, v82, 4) )
            {
              break;
            }
            if ( !memcmp((const char *)&v243, v244, 4) )
            {
              if ( v81 == -1 )
              {
                break;
              }
              v84 = AE_HashLookup(&MAIN_HASH_CLASS, Owner + EntityOffset(770));
              if ( v84 == -1 ) return;
              v85 = *(char **)(HashTableValues + 4 * v84);
              if ( v85 == 0 ) return;
              v86 = v85[1] + 1;
              v85[1] = v86;
              if ( v86 < 2u )
              {
                v87 = (char *)operator_new(1u);
                v88 = *v85;
                *v87 = *v85;
                v88 -= 35;
                *v87 = v88;
                v89 = (PacketXorKey16[0] ^ v88) - 71;
                *v87 = v89;
                *v80 = v89;
                delete__(v87);
              }
              goto LABEL_116;
            }
            v81 = (v81 + 1) % HashTableCapacity;
            if ( ++Ownerg >= HashTableCapacity )
            {
              goto LABEL_114;
            }
          }
        }
        else
        {
LABEL_114:
          CErrorReport::Write(&g_ErrorReport, aHashTableFullG);
        }
        v83 = operator_new(2u);
        *(BYTE *)(v83 + 1) = 1;
        HashTable_Insert(&MAIN_HASH_CLASS, v83, Owner + EntityOffset(770));
LABEL_116:
        Ownerh = *v80;
        v244 = (const char *)(Owner + EntityOffset(770));
        v237 = AE_ht_hash(Owner + EntityOffset(770));
        v245 = 0;
        v243 = 0;
        if ( HashTableCapacity )
        {
          while ( memcmp((const char *)&v245, (const char *)(HashTableKeys + 4 * v237), 4) )
          {
            if ( !memcmp((const char *)&v244, (const char *)(HashTableKeys + 4 * v237), 4) )
            {
              if ( v237 != -1 )
              {
                v90 = AE_HashLookup(&MAIN_HASH_CLASS, Owner + EntityOffset(770));
                if ( v90 == -1 ) return;
                v91 = *(BYTE **)(HashTableValues + 4 * v90);
                if ( v91 == 0 ) return;
                v92 = v91[1] - 1;
                v91[1] = v92;
                if ( !v92 )
                {
                  v93 = (BYTE *)operator_new(1u);
                  v94 = *v80 + 71;
                  *v93 = v94;
                  *v93 = (PacketXorKey16[0] ^ v94) + 35;
                  *v80 = rand();
                  *v91 = *v93;
                  delete__(v93);
                }
              }
              break;
            }
            v6 = ++v243 < HashTableCapacity;
            v237 = (v237 + 1) % HashTableCapacity;
            if ( !v6 )
            {
              goto LABEL_120;
            }
          }
        }
        else
        {
LABEL_120:
          CErrorReport::Write(&g_ErrorReport, aHashTableFullG);
        }
        if ( Ownerh == 50 )
        {
          if ( AsCharacter(Owner)->MonsterIndex == 63 )
          {
            TargetPosition[0] = (double)(rand() % 800) + AsCharacter(Owner)->Object.Position[0] - 400.0;
            Ownery = rand() % 800;
            TargetPosition[2] = AsCharacter(Owner)->Object.Position[2];
            TargetPosition[1] = (double)Ownery + AsCharacter(Owner)->Object.Position[1] - 400.0;
            CreateEffect(240, TargetPosition, (float *)(Owner + 28), (float *)(Owner + 232), 0, 0, (float *)-1, 0, 0);
          }
          if ( AsCharacter(Owner)->SkillStage == 14 )
          {
            v95 = 0;
            Owneri = 0;
            do
            {
              v96 = AsCharacter(Owner)->Object.Angle[1];
              v97 = (double)Owneri * 20.0 + AsCharacter(Owner)->Object.Angle[2];
              v246[0] = AsCharacter(Owner)->Object.Angle[0];
              v246[1] = v96;
              v246[2] = v97;
              CreateEffect(568, (float *)(Owner + 16), v246, (float *)(Owner + 232), 0, 0, (float *)-1, 0, 0);
              Owneri = ++v95;
            }
            while ( v95 < 18 );
          }
        }
      }
      else if ( v79 == 1 )
      {
        CreateEffect(241, (float *)(Owner + 16), (float *)(Owner + 28), (float *)(Owner + 232), 0, 0, (float *)-1, 0, 0);
      }
      break;
    case 66:
      v98 = (char *)(Owner + EntityOffset(770));
      v243 = Owner + EntityOffset(770);
      v99 = AE_ht_hash(Owner + EntityOffset(770));
      v245 = 0;
      Ownerj = 0;
      if ( HashTableCapacity )
      {
        while ( 1 )
        {
          v100 = (const char *)(HashTableKeys + 4 * v99);
          v244 = v100;
          if ( !memcmp((const char *)&v245, v100, 4) )
          {
            break;
          }
          if ( !memcmp((const char *)&v243, v244, 4) )
          {
            if ( v99 == -1 )
            {
              break;
            }
            v102 = AE_HashLookup(&MAIN_HASH_CLASS, Owner + EntityOffset(770));
            if ( v102 == -1 ) return;
            v103 = *(char **)(HashTableValues + 4 * v102);
            if ( v103 == 0 ) return;
            v104 = v103[1] + 1;
            v103[1] = v104;
            if ( v104 < 2u )
            {
              v105 = (char *)operator_new(1u);
              v106 = *v103;
              *v105 = *v103;
              v106 -= 35;
              *v105 = v106;
              v107 = (PacketXorKey16[0] ^ v106) - 71;
              *v105 = v107;
              *v98 = v107;
              delete__(v105);
            }
            goto LABEL_148;
          }
          v99 = (v99 + 1) % HashTableCapacity;
          if ( ++Ownerj >= HashTableCapacity )
          {
            goto LABEL_146;
          }
        }
      }
      else
      {
LABEL_146:
        CErrorReport::Write(&g_ErrorReport, aHashTableFullG);
      }
      v101 = operator_new(2u);
      *(BYTE *)(v101 + 1) = 1;
      HashTable_Insert(&MAIN_HASH_CLASS, v101, Owner + EntityOffset(770));
LABEL_148:
      Ownerk = *v98;
      v244 = (const char *)(Owner + EntityOffset(770));
      v238 = AE_ht_hash(Owner + EntityOffset(770));
      v245 = 0;
      v243 = 0;
      if ( HashTableCapacity )
      {
        while ( memcmp((const char *)&v245, (const char *)(HashTableKeys + 4 * v238), 4) )
        {
          if ( !memcmp((const char *)&v244, (const char *)(HashTableKeys + 4 * v238), 4) )
          {
            if ( v238 != -1 )
            {
              v108 = AE_HashLookup(&MAIN_HASH_CLASS, Owner + EntityOffset(770));
              if ( v108 == -1 ) return;
              v109 = *(BYTE **)(HashTableValues + 4 * v108);
              if ( v109 == 0 ) return;
              v110 = v109[1] - 1;
              v109[1] = v110;
              if ( !v110 )
              {
                v111 = (BYTE *)operator_new(1u);
                v112 = *v98 + 71;
                *v111 = v112;
                *v111 = (PacketXorKey16[0] ^ v112) + 35;
                *v98 = rand();
                *v109 = *v111;
                delete__(v111);
              }
            }
            break;
          }
          v6 = ++v243 < HashTableCapacity;
          v238 = (v238 + 1) % HashTableCapacity;
          if ( !v6 )
          {
            goto LABEL_152;
          }
        }
      }
      else
      {
LABEL_152:
        CErrorReport::Write(&g_ErrorReport, aHashTableFullG);
      }
      if ( Ownerk == 50 && AsCharacter(Owner)->SkillStage == 1 )
      {
        goto LABEL_30;
      }
      break;
    case 70:
      if ( AsCharacter(Owner)->SkillStage == 5 && CharactersClient )  // guard de port
      {
        v22 = 20;
        v23 = CharactersClient + CHARACTER_STRIDE * AsCharacter(Owner)->TargetCharacter;
        v24 = (float *)(v23 + 28);
        v25 = (float *)(v23 + 16);
        do
        {
          CreateEffect(1271, v25, v24, Light, 0, 0, (float *)-1, 0, 0);
          --v22;
        }
        while ( v22 );
      }
      break;
    case 71:
    case 74:
      v26 = AsCharacter(Owner)->Object.CurrentAction;
      if ( (v26 == 3 || v26 == 4) && AsCharacter(Owner)->SkillStage == 5 )
      {
        Effect_SpawnBombRingCompat(Owner + 16);
        CreateEffect(241, (float *)(Owner + 16), (float *)(Owner + 28), (float *)(Owner + 232), 0, 0, (float *)-1, 0, 0);
      }
      break;
    case 72:
      v27 = (char *)(Owner + EntityOffset(770));
      v243 = Owner + EntityOffset(770);
      v28 = AE_ht_hash(Owner + EntityOffset(770));
      v245 = 0;
      Ownerc = 0;
      if ( HashTableCapacity )
      {
        while ( 1 )
        {
          v29 = (const char *)(HashTableKeys + 4 * v28);
          v244 = v29;
          if ( !memcmp((const char *)&v245, v29, 4) )
          {
            break;
          }
          if ( !memcmp((const char *)&v243, v244, 4) )
          {
            if ( v28 == -1 )
            {
              break;
            }
            v31 = AE_HashLookup(&MAIN_HASH_CLASS, Owner + EntityOffset(770));
            if ( v31 == -1 ) return;
            v32 = *(char **)(HashTableValues + 4 * v31);
            if ( v32 == 0 ) return;
            v33 = v32[1] + 1;
            v32[1] = v33;
            if ( v33 < 2u )
            {
              v34 = (char *)operator_new(1u);
              v35 = *v32;
              *v34 = *v32;
              v35 -= 35;
              *v34 = v35;
              v36 = (PacketXorKey16[0] ^ v35) - 71;
              *v34 = v36;
              *v27 = v36;
              delete__(v34);
            }
            goto LABEL_46;
          }
          v28 = (v28 + 1) % HashTableCapacity;
          if ( ++Ownerc >= HashTableCapacity )
          {
            goto LABEL_44;
          }
        }
      }
      else
      {
LABEL_44:
        CErrorReport::Write(&g_ErrorReport, aHashTableFullG);
      }
      v30 = operator_new(2u);
      *(BYTE *)(v30 + 1) = 1;
      HashTable_Insert(&MAIN_HASH_CLASS, v30, Owner + EntityOffset(770));
LABEL_46:
      Ownerd = *v27;
      v244 = (const char *)(Owner + EntityOffset(770));
      v235 = AE_ht_hash(Owner + EntityOffset(770));
      v245 = 0;
      v243 = 0;
      if ( HashTableCapacity )
      {
        while ( memcmp((const char *)&v245, (const char *)(HashTableKeys + 4 * v235), 4) )
        {
          if ( !memcmp((const char *)&v244, (const char *)(HashTableKeys + 4 * v235), 4) )
          {
            if ( v235 != -1 )
            {
              v37 = AE_HashLookup(&MAIN_HASH_CLASS, Owner + EntityOffset(770));
              if ( v37 == -1 ) return;
              v38 = *(BYTE **)(HashTableValues + 4 * v37);
              if ( v38 == 0 ) return;
              v39 = v38[1] - 1;
              v38[1] = v39;
              if ( !v39 )
              {
                v40 = (BYTE *)operator_new(1u);
                v41 = *v27 + 71;
                *v40 = v41;
                *v40 = (PacketXorKey16[0] ^ v41) + 35;
                *v27 = rand();
                *v38 = *v40;
                delete__(v40);
              }
            }
            break;
          }
          v6 = ++v243 < HashTableCapacity;
          v235 = (v235 + 1) % HashTableCapacity;
          if ( !v6 )
          {
            goto LABEL_50;
          }
        }
      }
      else
      {
LABEL_50:
        CErrorReport::Write(&g_ErrorReport, aHashTableFullG);
      }
      if ( Ownerd == 50 && AsCharacter(Owner)->SkillStage == 14 )
      {
        memset(Angle, 0, sizeof(Angle));
        v42 = 36;
        do
        {
          Angle[0] = (float)(rand() % 360);
          Angle[1] = (float)(rand() % 360);
          v43 = rand();
          Position[1] = AsCharacter(Owner)->Object.Position[1];
          Position[0] = AsCharacter(Owner)->Object.Position[0];
          Angle[2] = (float)(v43 % 360);
          Position[2] = AsCharacter(Owner)->Object.Position[2] + 100.0;
          CreateJoint(1253, Position, Position, Angle, 1, 0, 60.0, 0, 0);
          --v42;
        }
        while ( v42 );
      }
      break;
    case 73:
    case 75:
      v44 = AsCharacter(Owner)->SkillStage;
      if ( AsCharacter(Owner)->Object.CurrentAction == 3 )
      {
        if ( v44 == 11 )
        {
          Effect_SpawnBombRingCompat(Owner + 16);
          CreateEffect(241, (float *)(Owner + 16), (float *)(Owner + 28), (float *)(Owner + 232), 0, 0, (float *)-1, 0, 0);
          v45 = 5;
          do
          {
            v46 = AsCharacter(Owner)->Object.Angle[2];
            v47 = AsCharacter(Owner)->Object.Angle[0] + 45.0;
            v48 = AsCharacter(Owner)->Object.Position[0];
            v246[1] = AsCharacter(Owner)->Object.Angle[1];
            v49 = AsCharacter(Owner)->Object.Position[1];
            v246[2] = v46;
            v50 = AsCharacter(Owner)->Object.Position[2];
            Light[0] = 1.0;
            v246[0] = v47;
            Light[1] = 0.5;
            Light[2] = 0.0;
            TargetPosition[0] = v48;
            TargetPosition[1] = v49;
            TargetPosition[2] = v50;
            TargetPosition[0] = (double)(rand() % 1001 - 500) + v48;
            v51 = rand();
            *(float *)&((OBJECT*)(uintptr_t)(Owner))->StartPosition[0] = TargetPosition[0];
            TargetPosition[1] = (double)(v51 % 1001 - 500) + TargetPosition[1];
            TargetPosition[2] = TargetPosition[2] + 500.0;
            v52 = TargetPosition[2];
            *(float *)&((OBJECT*)(uintptr_t)(Owner))->StartPosition[1] = TargetPosition[1];
            *(float *)&((OBJECT*)(uintptr_t)(Owner))->StartPosition[2] = v52;
            CreateEffect(256, TargetPosition, v246, Light, 1, Owner, -1, 0, 0);
            --v45;
          }
          while ( v45 );
        }
      }
      else
      {
        if ( v44 == 13 )
        {
          v53 = AsCharacter(Owner)->Object.Angle[1];
          v54 = AsCharacter(Owner)->Object.Angle[0] + 45.0;
          v246[2] = AsCharacter(Owner)->Object.Angle[2];
          v55 = (intptr_t)AsCharacter(Owner)->Object.BoneMatrices;
          v246[1] = v53;
          v246[0] = v54;
          Light[0] = 1.0;
          Light[1] = 0.5;
          Light[2] = 0.0;
          v248[0] = -50.0;
          v248[1] = 100.0;
          v248[2] = 0.0;
          TransformPosition(v2, (float (*)[4])(v55 + 528), v248, TargetPosition, 1);
          v56 = TargetPosition[1];
          v57 = TargetPosition[2];
          *(float *)&((OBJECT*)(uintptr_t)(Owner))->StartPosition[0] = TargetPosition[0];
          *(float *)&((OBJECT*)(uintptr_t)(Owner))->StartPosition[1] = v56;
          *(float *)&((OBJECT*)(uintptr_t)(Owner))->StartPosition[2] = v57;
          CreateEffect(256, TargetPosition, v246, Light, 1, Owner, -1, 0, 0);
          goto LABEL_75;
        }
        if ( v44 == 9 )
        {
          v58 = AsCharacter(Owner)->Object.Angle[1];
          v59 = AsCharacter(Owner)->Object.Angle[0] + 45.0;
          v246[2] = AsCharacter(Owner)->Object.Angle[2];
          v60 = (intptr_t)AsCharacter(Owner)->Object.BoneMatrices;
          v246[1] = v58;
          v246[0] = v59;
          Light[0] = 1.0;
          Light[1] = 0.5;
          Light[2] = 0.0;
          memset(v248, 0, sizeof(v248));
          TransformPosition(v2, (float (*)[4])(v60 + 528), v248, TargetPosition, 1);
        }
      }
      break;
    case 77:
      v61 = (char *)(Owner + EntityOffset(770));
      v243 = Owner + EntityOffset(770);
      v62 = AE_ht_hash(Owner + EntityOffset(770));
      v245 = 0;
      Ownere = 0;
      if ( HashTableCapacity )
      {
        while ( 1 )
        {
          v63 = (const char *)(HashTableKeys + 4 * v62);
          v244 = v63;
          if ( !memcmp((const char *)&v245, v63, 4) )
          {
            break;
          }
          if ( !memcmp((const char *)&v243, v244, 4) )
          {
            if ( v62 == -1 )
            {
              break;
            }
            v65 = AE_HashLookup(&MAIN_HASH_CLASS, Owner + EntityOffset(770));
            if ( v65 == -1 ) return;
            v66 = *(char **)(HashTableValues + 4 * v65);
            if ( v66 == 0 ) return;
            v67 = v66[1] + 1;
            v66[1] = v67;
            if ( v67 < 2u )
            {
              v68 = (char *)operator_new(1u);
              v69 = *v66;
              *v68 = *v66;
              v69 -= 35;
              *v68 = v69;
              v70 = (PacketXorKey16[0] ^ v69) - 71;
              *v68 = v70;
              *v61 = v70;
              delete__(v68);
            }
            goto LABEL_84;
          }
          v62 = (v62 + 1) % HashTableCapacity;
          if ( ++Ownere >= HashTableCapacity )
          {
            goto LABEL_82;
          }
        }
      }
      else
      {
LABEL_82:
        CErrorReport::Write(&g_ErrorReport, aHashTableFullG);
      }
      v64 = operator_new(2u);
      *(BYTE *)(v64 + 1) = 1;
      HashTable_Insert(&MAIN_HASH_CLASS, v64, Owner + EntityOffset(770));
LABEL_84:
      Ownerf = *v61;
      v244 = (const char *)(Owner + EntityOffset(770));
      v236 = AE_ht_hash(Owner + EntityOffset(770));
      v245 = 0;
      v243 = 0;
      if ( HashTableCapacity )
      {
        while ( memcmp((const char *)&v245, (const char *)(HashTableKeys + 4 * v236), 4) )
        {
          if ( !memcmp((const char *)&v244, (const char *)(HashTableKeys + 4 * v236), 4) )
          {
            if ( v236 != -1 )
            {
              v71 = AE_HashLookup(&MAIN_HASH_CLASS, Owner + EntityOffset(770));
              if ( v71 == -1 ) return;
              v72 = *(BYTE **)(HashTableValues + 4 * v71);
              if ( v72 == 0 ) return;
              v73 = v72[1] - 1;
              v72[1] = v73;
              if ( !v73 )
              {
                v74 = (BYTE *)operator_new(1u);
                v75 = *v61 + 71;
                *v74 = v75;
                *v74 = (PacketXorKey16[0] ^ v75) + 35;
                *v61 = rand();
                *v72 = *v74;
                delete__(v74);
              }
            }
            break;
          }
          v6 = ++v243 < HashTableCapacity;
          v236 = (v236 + 1) % HashTableCapacity;
          if ( !v6 )
          {
            goto LABEL_88;
          }
        }
      }
      else
      {
LABEL_88:
        CErrorReport::Write(&g_ErrorReport, aHashTableFullG);
      }
      if ( Ownerf == 50 )
      {
        v76 = AsCharacter(Owner)->SkillStage;
        if ( v76 == 2 || v76 == 6 )
        {
          memset(Angle, 0, sizeof(Angle));
          v77 = 40;
          do
          {
            Angle[0] = (float)(rand() % 360);
            Angle[1] = (float)(rand() % 360);
            v78 = rand();
            Position[1] = AsCharacter(Owner)->Object.Position[1];
            Position[0] = AsCharacter(Owner)->Object.Position[0];
            Angle[2] = (float)(v78 % 360);
            Position[2] = AsCharacter(Owner)->Object.Position[2] + 100.0;
            CreateJoint(1253, Position, Position, Angle, 3, 0, 50.0, 0, 0);
            --v77;
          }
          while ( v77 );
        }
      }
      break;
    case 89:
    case 95:
    case 112:
    case 118:
    case 124:
    case -126:
    case -120:
      v4 = (char *)(Owner + EntityOffset(770));
      v244 = (const char *)(Owner + EntityOffset(770));
      v5 = AE_ht_hash(Owner + EntityOffset(770));
      v243 = 0;
      Ownera = 0;
      if ( HashTableCapacity )
      {
        while ( memcmp((const char *)&v243, (const char *)(HashTableKeys + 4 * v5), 4) )
        {
          if ( !memcmp((const char *)&v244, (const char *)(HashTableKeys + 4 * v5), 4) )
          {
            if ( v5 == -1 )
            {
              break;
            }
            v8 = AE_HashLookup(&MAIN_HASH_CLASS, Owner + EntityOffset(770));
            if ( v8 == -1 ) return;
            v9 = *(char **)(HashTableValues + 4 * v8);
            if ( v9 == 0 ) return;
            v10 = v9[1] + 1;
            v9[1] = v10;
            if ( v10 < 2u )
            {
              v11 = (char *)operator_new(1u);
              v12 = *v9;
              *v11 = *v9;
              v12 -= 35;
              *v11 = v12;
              v13 = (PacketXorKey16[0] ^ v12) - 71;
              *v11 = v13;
              *v4 = v13;
              delete__(v11);
            }
            goto LABEL_8;
          }
          v6 = ++Ownera < HashTableCapacity;
          v5 = (v5 + 1) % HashTableCapacity;
          if ( !v6 )
          {
            goto LABEL_6;
          }
        }
      }
      else
      {
LABEL_6:
        CErrorReport::Write(&g_ErrorReport, aHashTableFullG);
      }
      v7 = operator_new(2u);
      *(BYTE *)(v7 + 1) = 1;
      HashTable_Insert(&MAIN_HASH_CLASS, v7, Owner + EntityOffset(770));
LABEL_8:
      Ownerb = *v4;
      v245 = Owner + EntityOffset(770);
      v234 = AE_ht_hash(Owner + EntityOffset(770));
      v244 = 0;
      v243 = 0;
      if ( HashTableCapacity )
      {
        while ( memcmp((const char *)&v244, (const char *)(HashTableKeys + 4 * v234), 4) )
        {
          if ( !memcmp((const char *)&v245, (const char *)(HashTableKeys + 4 * v234), 4) )
          {
            if ( v234 != -1 )
            {
              v14 = AE_HashLookup(&MAIN_HASH_CLASS, Owner + EntityOffset(770));
              if ( v14 == -1 ) return;
              v15 = *(BYTE **)(HashTableValues + 4 * v14);
              if ( v15 == 0 ) return;
              v16 = v15[1] - 1;
              v15[1] = v16;
              if ( !v16 )
              {
                v17 = (BYTE *)operator_new(1u);
                v18 = *v4 + 71;
                *v17 = v18;
                *v17 = (PacketXorKey16[0] ^ v18) + 35;
                *v4 = rand();
                *v15 = *v17;
                delete__(v17);
              }
            }
            break;
          }
          v6 = ++v243 < HashTableCapacity;
          v234 = (v234 + 1) % HashTableCapacity;
          if ( !v6 )
          {
            goto LABEL_12;
          }
        }
      }
      else
      {
LABEL_12:
        CErrorReport::Write(&g_ErrorReport, aHashTableFullG);
      }
      if ( Ownerb == 50 )
      {
        v20 = rand() & 0x80000001;
        v19 = v20 == 0;
        if ( v20 < 0 )
        {
          v19 = (((BYTE)v20 - 1) | 0xFFFFFFFE) == -1;
        }
        if ( !v19 )
        {
LABEL_31:
          TargetPosition[0] = (double)(rand() % 1024) + AsCharacter(Owner)->Object.Position[0] - 512.0;
          v21 = (double)(rand() % 1024) + AsCharacter(Owner)->Object.Position[1];
          TargetPosition[2] = AsCharacter(Owner)->Object.Position[2];
          TargetPosition[1] = v21 - 512.0;
          CreateEffect(191, TargetPosition, (float *)(Owner + 28), (float *)(Owner + 232), 0, 0, (float *)-1, 0, 0);
          goto LABEL_75;
        }
        if ( AsCharacter(Owner)->SkillStage == 1 )
        {
LABEL_30:
          CreateEffect(241, (float *)(Owner + 16), (float *)(Owner + 28), (float *)(Owner + 232), 1, 0, -1, 0, 0);
        }
      }
      break;
    case 103:
      if ( AE_SkillRead(&MAIN_HASH_CLASS, (BYTE *)(Owner + EntityOffset(770))) == 50 )
      {
        TargetPosition[0] = (double)(rand() % 1024) + AsCharacter(Owner)->Object.Position[0] - 512.0;
        v198 = (double)(rand() % 1024) + AsCharacter(Owner)->Object.Position[1];
        TargetPosition[2] = AsCharacter(Owner)->Object.Position[2];
        TargetPosition[1] = v198 - 512.0;
        CreateEffect(191, TargetPosition, (float *)(Owner + 28), (float *)(Owner + 232), 0, 0, (float *)-1, 0, 0);
LABEL_75:
        PlayBuffer(46, 0, 0);
      }
      break;
    default:
      break;
  }
  v202 = *(WORD *)&AsCharacter(Owner)->TargetCharacter;
  // `&& CharactersClient` no esta en IDA: en nuestro build el pool arranca en 0
  // hasta que se aloca, y `0 + 916*idx` seria un puntero basura. Mismo guard que
  // Render_Frame.cpp:395.
  if ( v202 >= 0 && v202 < 400 && CharactersClient )
  {
    v203 = CharactersClient + CHARACTER_STRIDE * v202;
    if ( AE_SkillRead(&MAIN_HASH_CLASS, (BYTE *)(Owner + EntityOffset(770))) == 17 )
    {
      switch ( AsCharacter(Owner)->MonsterIndex )
      {
        case 0x25:
          if ( AsCharacter(Owner)->SkillStage == 1 )
          {
            PlayBuffer(87, 0, 0);
          }
          for ( i = 0; i < 4; ++i )
          {
            TransformPosition(
              This,
              (float (*)[4])((intptr_t)AsCharacter(Owner)->Object.BoneMatrices + 48 * *(unsigned char *)(Owner + EntityOffset(628 + 24 * (i >= 2)))),
              v248,
              TargetPosition,
              1);
            v246[0] = 0.0;
            v246[1] = 0.0;
            v246[2] = (float)(rand() % 360);
            CreateJoint(1261, TargetPosition, (float *)(v203 + 16), v246, 0, v203, 50.0, -1, 0);
            Particle_Spawn(1195, TargetPosition, (float *)(Owner + 28), (float *)(Owner + 232), 0, 1.0, 0);
          }
          break;
        case 0x2E:
          if ( AsCharacter(Owner)->SkillStage == 1 )
          {
            PlayBuffer(87, 0, 0);
          }
          for ( j = 0; j < 4; ++j )
          {
            memset(v246, 0, sizeof(v246));
            TransformPosition(
              This,
              (float (*)[4])((intptr_t)AsCharacter(Owner)->Object.BoneMatrices + 48 * *(unsigned char *)(Owner + EntityOffset(628 + 24 * (j >= 2)))),
              v248,
              TargetPosition,
              1);
            CreateJoint(1166, TargetPosition, (float *)(v203 + 16), v246, 1, v203, 50.0, -1, 0);
            CreateJoint(1166, TargetPosition, (float *)(v203 + 16), v246, 1, v203, 10.0, -1, 0);
          }
          break;
        case 0x3D:
          for ( k = 0; k < 6; ++k )
          {
            TransformPosition(
              This,
              (float (*)[4])((intptr_t)AsCharacter(Owner)->Object.BoneMatrices + 48 * *(unsigned char *)(Owner + EntityOffset(628 + 24 * (k >= 3)))),
              v248,
              TargetPosition,
              1);
            v246[0] = 0.0;
            v246[1] = 0.0;
            v246[2] = (float)(rand() % 360);
            CreateJoint(1254, TargetPosition, (float *)(v203 + 16), v246, 2, v203, 50.0, -1, 0);
            CreateJoint(1254, TargetPosition, (float *)(v203 + 16), v246, 2, v203, 10.0, -1, 0);
          }
          if ( AsCharacter(Owner)->SkillStage == 1 )
          {
            PlayBuffer(87, 0, 0);
          }
          for ( m = 0; m < 4; ++m )
          {
            TransformPosition(
              This,
              (float (*)[4])((intptr_t)AsCharacter(Owner)->Object.BoneMatrices + 48 * *(unsigned char *)(Owner + EntityOffset(628 + 24 * (m >= 2)))),
              v248,
              TargetPosition,
              1);
            v246[0] = 0.0;
            v246[1] = 0.0;
            v246[2] = (float)(rand() % 360);
            CreateJoint(1261, TargetPosition, (float *)(v203 + 16), v246, 0, v203, 50.0, -1, 0);
            Particle_Spawn(1195, TargetPosition, (float *)(Owner + 28), (float *)(Owner + 232), 0, 1.0, 0);
          }
          break;
        case 0x42:
          if ( AsCharacter(Owner)->SkillStage == 1 )
          {
            PlayBuffer(60, 0, 0);
          }
          v219 = 0;
          Ownerw = 45.0 - (double)((int)((std::int64_t)WorldTime / 10 + 3 * AsCharacter(Owner)->SkillStage) % 90) + 180.0;
          do
          {
            TransformPosition(
              This,
              (float (*)[4])((intptr_t)AsCharacter(Owner)->Object.BoneMatrices + 48 * *(unsigned char *)(Owner + EntityOffset(628 + 24 * (v219 % 2)))),
              v248,
              TargetPosition,
              1);
            v246[0] = 0.0;
            v246[1] = 0.0;
            v246[2] = Ownerw;
            CreateJoint(1261, TargetPosition, (float *)(v203 + 16), v246, 1, v203, 50.0, -1, 0);
            Particle_Spawn(1195, TargetPosition, (float *)(Owner + 28), (float *)(Owner + 232), 0, 1.0, 0);
            ++v219;
            Ownerw = Ownerw + 270.0;
          }
          while ( v219 < 4 );
          break;
        case 0x45:
          if ( AsCharacter(Owner)->SkillStage == 1 )
          {
            // DESVIACION DOCUMENTADA (bug del binario original).
            // Este case (Alquamos, MonsterID 69) usa `TargetPosition` y `v246`
            // SIN inicializarlos: son locales del frame que en IDA arrastran lo
            // que dejo un case anterior.  En nuestro build el CRT de Debug los
            // llena con 0xCCCCCCCC (= -1.07e8 como float), asi que la mitad de
            // los joints nacia en una coordenada absurda y sus lineas salian
            // disparadas al lado contrario del personaje.
            // Se anclan al propio monstruo, que es lo unico coherente con el
            // resto del case: `v213` ya es Owner+16 y el segundo CreateJoint
            // usa el mismo SubType 7, cuyo re-anclado de LABEL_182 deja la
            // Position pegada a la TargetPosition.
            TargetPosition[0] = AsCharacter(Owner)->Object.Position[0];
            TargetPosition[1] = AsCharacter(Owner)->Object.Position[1];
            TargetPosition[2] = AsCharacter(Owner)->Object.Position[2];
            v246[0] = AsCharacter(Owner)->Object.Angle[0];
            v246[1] = AsCharacter(Owner)->Object.Angle[1];
            v246[2] = AsCharacter(Owner)->Object.Angle[2];
            v213 = (float *)(Owner + 16);
            v214 = 4;
            do
            {
              CreateJoint(1249, v213, v213, v246, 7, v203, 50.0, -1, 0);
              CreateJoint(1249, TargetPosition, TargetPosition, v246, 7, v203, 50.0, -1, 0);
              --v214;
            }
            while ( v214 );
          }
          break;
        case 0x49:
        case 0x4B:
          if ( AsCharacter(Owner)->Object.CurrentAction == 4 && AsCharacter(Owner)->SkillStage == 13 )
          {
            v210 = AsCharacter(Owner)->Object.Angle[1];
            v211 = AsCharacter(Owner)->Object.Angle[0] + 45.0;
            v246[2] = AsCharacter(Owner)->Object.Angle[2];
            v212 = (intptr_t)AsCharacter(Owner)->Object.BoneMatrices;
            v246[1] = v210;
            v246[0] = v211;
            Light[0] = 1.0;
            Light[1] = 0.5;
            Light[2] = 0.0;
            v248[0] = -50.0;
            v248[1] = 100.0;
            v248[2] = 0.0;
            TransformPosition(This, (float (*)[4])(v212 + 528), v248, TargetPosition, 1);
            CreateEffect(256, TargetPosition, v246, Light, 1, 0, -1, 0, 0);
            CreateJoint(1254, TargetPosition, (float *)(v203 + 16), v246, 2, v203, 50.0, -1, 0);
          }
          break;
        case 0x4D:
          if ( AsCharacter(Owner)->SkillStage == 14 )
          {
            memset(v248, 0, sizeof(v248));
            TransformPosition(This, (float (*)[4])Matrix, v248, TargetPosition, 1);
            v208 = AsCharacter(Owner)->Object.Angle[1];
            v209 = AsCharacter(Owner)->Object.Angle[2];
            v246[0] = AsCharacter(Owner)->Object.Angle[0];
            v246[1] = v208;
            v246[2] = v209;
            CreateEffect(256, TargetPosition, v246, Light, 1, 0, -1, 0, 0);
            CreateJoint(1254, TargetPosition, TargetPosition, v246, 2, v203, 50.0, -1, 0);
          }
          break;
        case 0x57:
        case 0x5D:
        case 0x63:
        case 0x74:
        case 0x7A:
        case 0x80:
        case 0x86:
          if ( AsCharacter(Owner)->SkillStage == 13 )
          {
            v232 = (float (*)[4])((intptr_t)AsCharacter(Owner)->Object.BoneMatrices + 288);
            Light[0] = 1.0;
            Light[1] = 1.0;
            Light[2] = 1.0;
            v248[0] = 60.0;
            v248[1] = 30.0;
            v248[2] = 0.0;
            TransformPosition(This, v232, v248, TargetPosition, 1);
            v206 = AsCharacter(Owner)->Object.Angle[1];
            v207 = AsCharacter(Owner)->Object.Angle[2];
            v246[0] = AsCharacter(Owner)->Object.Angle[0];
            v246[1] = v206;
            v246[2] = v207;
            CreateEffect(191, TargetPosition, v246, (float *)(Owner + 232), 5, 0, -1, 0, 0);
          }
          break;
        case 0x59:
        case 0x5F:
        case 0x70:
        case 0x76:
        case 0x7C:
        case 0x82:
        case 0x88:
          if ( AsCharacter(Owner)->SkillStage == 14 )
          {
            v231 = (float (*)[4])((intptr_t)AsCharacter(Owner)->Object.BoneMatrices + 1584);
            memset(v248, 0, sizeof(v248));
            TransformPosition(This, v231, v248, TargetPosition, 1);
            v204 = AsCharacter(Owner)->Object.Angle[1];
            v205 = AsCharacter(Owner)->Object.Angle[2];
            v246[0] = AsCharacter(Owner)->Object.Angle[0];
            v246[1] = v204;
            v246[2] = v205;
            CreateEffect(256, TargetPosition, v246, Light, 1, 0, -1, 0, 0);
            CreateJoint(1254, TargetPosition, TargetPosition, v246, 2, v203, 50.0, -1, 0);
          }
          break;
        default:
          return;
      }
    }
    else if ( AE_SkillRead(&MAIN_HASH_CLASS, (BYTE *)(Owner + EntityOffset(770))) == 3 )
    {
      switch ( AsCharacter(Owner)->MonsterIndex )
      {
        case 0x22:
          for ( n = 0; n < 4; ++n )
          {
            TransformPosition(
              This,
              (float (*)[4])((intptr_t)AsCharacter(Owner)->Object.BoneMatrices + 48 * *(unsigned char *)(Owner + EntityOffset(628 + 24 * (n >= 2)))),
              v248,
              TargetPosition,
              1);
            v246[0] = 0.0;
            v246[1] = 0.0;
            v246[2] = (float)(rand() % 360);
            CreateJoint(1254, TargetPosition, (float *)(v203 + 16), v246, 0, v203, 50.0, -1, 0);
            CreateJoint(1254, TargetPosition, (float *)(v203 + 16), v246, 0, v203, 10.0, -1, 0);
            Particle_Spawn(1180, TargetPosition, (float *)(Owner + 28), Light, 0, 1.0, 0);
          }
          break;
        case 0x25:
          if ( AsCharacter(Owner)->SkillStage == 1 )
          {
            PlayBuffer(87, 0, 0);
          }
          for ( ii = 0; ii < 4; ++ii )
          {
            TransformPosition(
              This,
              (float (*)[4])((intptr_t)AsCharacter(Owner)->Object.BoneMatrices + 48 * *(unsigned char *)(Owner + EntityOffset(628 + 24 * (ii >= 2)))),
              v248,
              TargetPosition,
              1);
            v246[0] = 0.0;
            v246[1] = 0.0;
            v246[2] = (float)(rand() % 360);
            CreateJoint(1261, TargetPosition, (float *)(v203 + 16), v246, 0, v203, 50.0, -1, 0);
            Particle_Spawn(1195, TargetPosition, (float *)(Owner + 28), (float *)(Owner + 232), 0, 1.0, 0);
          }
          break;
        case 0x27:
          v19 = *(WORD *)&AsCharacter(Owner)->Object.Type == 390;
          v248[0] = 0.0;
          v248[1] = 0.0;
          if ( !v19 )
          {
            v248[1] = -130.0;
          }
          v225 = (intptr_t)AsCharacter(Owner)->Object.BoneMatrices;
          v226 = AsCharacter(Owner)->Weapon[0].LinkBone;
          v248[2] = 0.0;
          TransformPosition(This, (float (*)[4])(v225 + 48 * v226), v248, TargetPosition, 1);
          v227 = AsCharacter(Owner)->Object.Angle[2];
          v246[0] = -60.0;
          v246[1] = 0.0;
          v246[2] = v227;
          CreateJoint(1254, TargetPosition, (float *)(v203 + 16), v246, 0, v203, 50.0, -1, 0);
          CreateJoint(1254, TargetPosition, (float *)(v203 + 16), v246, 0, v203, 10.0, -1, 0);
          Particle_Spawn(1180, TargetPosition, (float *)(Owner + 28), Light, 0, 1.0, 0);
          break;
        case 0x30:
          for ( jj = 0; jj < 6; ++jj )
          {
            TransformPosition(
              This,
              (float (*)[4])((intptr_t)AsCharacter(Owner)->Object.BoneMatrices + 48 * *(unsigned char *)(Owner + EntityOffset(628 + 24 * (jj >= 3)))),
              v248,
              TargetPosition,
              1);
            v246[0] = 0.0;
            v246[1] = 0.0;
            v246[2] = (float)(rand() % 360);
            CreateJoint(1254, TargetPosition, (float *)(v203 + 16), v246, 2, v203, 50.0, -1, 0);
            CreateJoint(1254, TargetPosition, (float *)(v203 + 16), v246, 2, v203, 10.0, -1, 0);
          }
          break;
        case 0x4D:
          if ( AsCharacter(Owner)->SkillStage >= 8u )
          {
            memset(v248, 0, sizeof(v248));
            TransformPosition(This, (float (*)[4])TempBoneMatrixB, v248, TargetPosition, 1);
            v221 = 4;
            do
            {
              v246[0] = 0.0;
              v246[1] = 0.0;
              v246[2] = (float)(rand() % 360);
              CreateJoint(1254, TargetPosition, (float *)(v203 + 16), v246, 0, v203, 80.0, -1, 0);
              --v221;
            }
            while ( v221 );
          }
          break;
        case 0x59:
        case 0x5F:
        case 0x70:
        case 0x76:
        case 0x7C:
        case 0x82:
        case 0x88:
          if ( AsCharacter(Owner)->SkillStage == 1 )
          {
            PlayBuffer(60, 0, 0);
          }
          v220 = 0;
          Ownerx = 45.0 - (double)((int)((std::int64_t)WorldTime / 10 + 3 * AsCharacter(Owner)->SkillStage) % 90) + 180.0;
          do
          {
            TransformPosition(
              This,
              (float (*)[4])((intptr_t)AsCharacter(Owner)->Object.BoneMatrices + 48 * *(unsigned char *)(Owner + EntityOffset(628 + 24 * (v220 % 2)))),
              v248,
              TargetPosition,
              1);
            v246[0] = 0.0;
            v246[1] = 0.0;
            v246[2] = Ownerx;
            CreateJoint(1261, TargetPosition, (float *)(v203 + 16), v246, 1, v203, 50.0, -1, 0);
            Particle_Spawn(1195, TargetPosition, (float *)(Owner + 28), (float *)(Owner + 232), 0, 1.0, 0);
            ++v220;
            Ownerx = Ownerx + 270.0;
          }
          while ( v220 < 4 );
          break;
        default:
          v19 = *(WORD *)&AsCharacter(Owner)->Object.Type == 390;
          v248[0] = 0.0;
          v248[1] = 0.0;
          if ( !v19 )
          {
            v248[1] = -130.0;
          }
          v228 = (float (*)[4])((intptr_t)AsCharacter(Owner)->Object.BoneMatrices + 48 * AsCharacter(Owner)->Weapon[0].LinkBone);
          v248[2] = 0.0;
          TransformPosition(This, v228, v248, TargetPosition, 1);
          v229 = AsCharacter(Owner)->Object.Angle[2];
          v246[0] = -60.0;
          v246[1] = 0.0;
          v246[2] = v229;
          CreateJoint(1254, TargetPosition, (float *)(v203 + 16), v246, 0, v203, 50.0, -1, 0);
          CreateJoint(1254, TargetPosition, (float *)(v203 + 16), v246, 0, v203, 10.0, -1, 0);
          Particle_Spawn(1180, TargetPosition, (float *)(Owner + 28), Light, 0, 1.0, 0);
          break;
      }
    }
  }
}

// Fin de los shims de AttackEffect — restaurar el estado global de macros.
#undef Models
#undef Matrix
#undef operator_new
#undef delete__
#undef AE_HashLookup
#pragma pop_macro("HashTableCapacity")
#undef HashTable_Insert
#undef Packet_EncryptByte
#undef PACKET_ENCRYPT
#undef AE_SkillRead
#undef Effect_SpawnBombRingCompat
#undef CreateJoint
#undef TransformPosition
#undef PlayBuffer
#undef CreateEffect

// Combat_AttackStage.cpp


// AttackStage @ 0x00448930 (~866 lines) — main attack animation/effect handler
// Decompiled from Ghidra. Anti-tamper hash table ops (HashTable_Insert/4041e0/404280/404330) skipped.
// Phantom params: unaff_EBX/ESI/EDI/EBP/retaddr are anti-tamper artifacts, not real args.
// The function reads c->Skill (c+0x302), dispatches on its value to spawn
// effects, joints, sounds per weapon/skill type. Each case creates visual FX
// via CreateEffect or Joint_Create (CreateJoint).
static bool __cdecl AttackStage_legacy_mismatched(intptr_t c, intptr_t o) {
    int Hand = GetHandOfWeapon((intptr_t)o);

    // anti-tamper hash table — skipped (encrypt/decrypt c->Skill)
    BYTE skillByte = AsCharacter(c)->Skill;

    g_iLimitAttackTime = 15; // g_iLimitAttackTime = 15

    // Models base
    intptr_t modelsBase = ModelsBase;

    switch (skillByte) {

    // ── case '+' (0x2B) — sword trail / CreateJoint(0x10a) ──────────────
    case 0x2B: {
        short oType = AsObject(o)->Type;
        int modelIdx = (int)oType;
        // BMD* = Models + type * sizeof(BMD_entry)
        // model stride = type*0x2C (from LEA EDX,[EAX+EAX*2]; SHL EDX,4; SUB EDX,EAX => type*47 => *4 bytes)
        intptr_t pModel = modelsBase + modelIdx * BMD_STRIDE;

        BYTE attackTime = AsCharacter(c)->SkillStage;

        if (attackTime == 8) {
            PlayBuffer(0x53, 0, 0);
        }

        // Spawn 3 CreateJoint(0x10a) lightning/beam joints when attackTime in [2..8]
        if (attackTime > 1 && attackTime < 9) {
            for (int i = 0; i < 3; i++) {
                float pos[3];
                pos[0] = AsObject(o)->Position[0];
                pos[1] = AsObject(o)->Position[1];
                pos[2] = AsObject(o)->Position[2] + 120.0f;

                // Random offsets (-300..+300)
                pos[0] += (float)(rand() % 601 - 300);
                pos[1] += (float)(rand() % 601 - 300);
                pos[2] += (float)(rand() % 601 - 300);

                // Sin/cos offset from facing angle
                float angleZ = AsObject(o)->Angle[2];
                float rad = angleZ * DegToRad;
                pos[0] -= sinf(rad) * SwordTrailRadius;
                pos[1] += cosf(rad) * SwordTrailRadius;

                float* oAngle = (float*)(o + 0x1C);
                Joint_Create(0x10a, pos, pos, oAngle, 2, o, 40.0f, -1, 0);  // IDA L125
            }
        }

        // BMD::TransformPosition for sword trail (attackTime < 9)
        if (attackTime < 9) {
            float localPos[3] = {0.0f, 0.0f, 0.0f};
            // ExtOption index: c->Weapon[Hand].ExtOption = *(BYTE*)(c + Hand*0x18 + 0x274)
            BYTE extOpt = *(BYTE*)(c + EntityOffset(Hand * 0x18 + 0x274));
            intptr_t boneTransform2 = (intptr_t)AsObject(o)->BoneMatrices;
            float (*boneMat)[4] = (float(*)[4])(boneTransform2 + extOpt * 0x30);
            float worldPos[3];
            float* swordPos = (float*)(o + EntityOffset(0x188)); // o->m_vPosSword
            BMD__TransformPosition((void*)pModel, boneMat, localPos, worldPos, true);
            // Result stored in worldPos — used by trail system
            (void)swordPos; // referenced by original but result consumed internally
        }

        // Second transform for extended trail (attackTime in [6..12])
        if (attackTime > 5 && attackTime < 13) {
            float localPos2[3] = {0.0f, 0.0f, 0.0f};
            BYTE extOpt = *(BYTE*)(c + EntityOffset(Hand * 0x18 + 0x274));
            intptr_t boneTransform2 = (intptr_t)AsObject(o)->BoneMatrices;
            float (*boneMat)[4] = (float(*)[4])(boneTransform2 + extOpt * 0x30);
            float worldPos2[3];
            BMD__TransformPosition((void*)pModel, boneMat, localPos2, worldPos2, true);
        }
        break;
    }

    // ── default — early return checks, then set attackTime=15 ────────────
    default: {
        // Various early-return checks based on AnimationFrame, Type, CurrentAction
        float animFrame = AsObject(o)->AnimationFrame;
        short oType = AsObject(o)->Type;
        BYTE curAction = AsObject(o)->CurrentAction;

        if (animFrame < 1.0f && oType == 0x186 && curAction == '>') {
            // pass through to set attackTime = 15
        }
        else if (animFrame < 5.0f) {
            return true;
        }
        else {
            if (oType == 0x186 && curAction >= 0x22 && curAction <= 0x5B) {
                // pass through
            }
            else if (oType >= 0x10E && oType <= 0x14E && curAction >= 3 && curAction <= 4) {
                // pass through (monster attack actions)
            }
            else {
                return true;
            }
        }
        // Fall through: set attackTime = 15
        AsCharacter(c)->SkillStage = 0x0F;
        break;
    }

    // ── case '/' (0x2F) — slash effect with CreateEffect(0x1F0) + projectiles ──
    case 0x2F: {
        BYTE attackTime = AsCharacter(c)->SkillStage;
        short oType = AsObject(o)->Type;
        intptr_t pModel = modelsBase + (int)oType * BMD_STRIDE;

        if (attackTime == 0x0A) {
            PlayBuffer(0x5F, 0, 0);
        }
        else {
            // Transform at attackTime == 4 (light color = 1.0, 1.0, 0.5)
            if (attackTime == 0x04) {
                float light[3] = {1.0f, 1.0f, 0.5f};
                float localPos[3] = {0.0f, 0.0f, 0.0f};
                BYTE extOpt = *(BYTE*)(c + EntityOffset(Hand * 0x18 + 0x274));
                intptr_t bt2 = (intptr_t)AsObject(o)->BoneMatrices;
                float (*boneMat)[4] = (float(*)[4])(bt2 + extOpt * 0x30);
                float worldPos[3];
                BMD__TransformPosition((void*)pModel, boneMat, localPos, worldPos, true);
                (void)light; // consumed by transform chain
            }

            // Spawn 2x CreateEffect(0x1F0) at attackTime == 8
            if (attackTime == 0x08) {
                float angleZ = AsObject(o)->Angle[2];
                float rad = angleZ * DegToRad;
                float pos[3];
                pos[0] = AsObject(o)->Position[0] + sinf(rad) * 50.0f;
                pos[1] = AsObject(o)->Position[1] - cosf(rad) * 50.0f;
                pos[2] = AsObject(o)->Position[2] + MoveJointZOffset;
                float light[3] = {1.0f, 1.0f, 1.0f};

                CreateEffect(0x1F0, pos, (float*)(o + 0x1C), light,
                             NULL, (float*)o, NULL, NULL, 0);
                CreateEffect(0x1F0, pos, (float*)(o + 0x1C), light,
                             NULL, (float*)o, NULL, NULL, 0);
            }
        }

        // Spawn 3x CreateEffect(0x10A) when attackTime in [13..14]
        if (attackTime > 0x0C && attackTime < 0x0F) {
            // Weapon type from c->Weapon[Hand].Type
            int weapType = (int)*(short*)(c + EntityOffset(Hand * 0x18 + 0x270));

            for (int i = 0; i < 3; i++) {
                float rad = AsObject(o)->Angle[2] * DegToRad;
                float light[3] = {0.3f, 0.3f, 0.3f};
                float pos[3];
                pos[0] = AsObject(o)->Position[0] + sinf(rad) * SlashProjRadius;
                pos[1] = AsObject(o)->Position[1] - cosf(rad) * SlashProjRadius;
                pos[2] = AsObject(o)->Position[2] + MoveJointZOffset;

                // Random scatter when attackTime != 11
                if (attackTime != 0x0B) {
                    pos[0] += (float)(rand() % 60 - 30);
                    pos[1] += (float)(rand() % 60 - 30);
                    pos[2] += (float)(rand() % 60 - 30);
                }

                CreateEffect(0x10A, pos, (float*)(o + 0x1C), light,
                             (float*)(intptr_t)weapType, (float*)o, NULL, NULL, 0);
            }
            return true;
        }
        break;
    }

    // ── case '0' (0x30) — early attackTime check ────────────────────────
    case 0x30: {
        if (AsCharacter(c)->SkillStage > 9
            && AsObject(o)->Type == 0x186
            && AsObject(o)->CurrentAction == 0x3F) {
            AsCharacter(c)->SkillStage = 0x0F;
            return true;
        }
        break;
    }

    // ── case '1' (0x31) — set attackTime to 15 if conditions met ────────
    case 0x31: {
        float animFrame = AsObject(o)->AnimationFrame;
        if (animFrame < 5.0f) return true;
        if (AsObject(o)->Type != 0x186) return true;
        BYTE curAction = AsObject(o)->CurrentAction;
        if (curAction == 0x40 || curAction == 0x41) {
            AsCharacter(c)->SkillStage = 0x0F;
            return true;
        }
        // Fall through to default: attackTime = 15
        AsCharacter(c)->SkillStage = 0x0F;
        break;
    }

    // ── case '4' (0x34) — combo effect CreateEffect(0x4F3) ─────────────
    case 0x34: {
        short oType = AsObject(o)->Type;
        BYTE curAction = AsObject(o)->CurrentAction;

        // Force animation frame when in attack action range
        if (oType == 0x186 && curAction > 0x21 && curAction < 0x5C) {
            if (AsObject(o)->AnimationFrame >= 5.0f) {
                AsObject(o)->PriorAnimationFrame = 4.0f; // PriorAnimationFrame
                AsObject(o)->AnimationFrame = 5.0f; // AnimationFrame
            }
        }

        if (AsCharacter(c)->SkillStage == 0x03) {
            CreateEffect(0x4F3, (float*)(o + 0x10), (float*)(o + 0x1C),
                         (float*)(o + 0xE8), NULL, (float*)o, NULL, NULL, 0);
            PlayBuffer(100, AsObject(o), 0);
        }

        g_iLimitAttackTime = 5; // g_iLimitAttackTime = 5
        return true;
    }

    // ── case '7' (0x37) — summoner/special skill: CreateEffect(0x4F3) + CreateEffect(0x490) ──
    case 0x37: {
        if (AsObject(o)->Type != 0x186) {
            g_iLimitAttackTime = 15;
            return true;
        }
        if (AsObject(o)->CurrentAction != 0x3D) {
            g_iLimitAttackTime = 15;
            return true;
        }

        BYTE attackTime = AsCharacter(c)->SkillStage;

        // Spawn effect when attackTime in [1..2]
        if (attackTime != 0 && attackTime < 3) {
            CreateEffect(0x4F3, (float*)(o + 0x10), (float*)(o + 0x1C),
                         (float*)(o + 0xE8), (float*)1, (float*)o, NULL, NULL, 0);
        }

        if (AsObject(o)->AnimationFrame < 3.0f) {
            g_iLimitAttackTime = 15;
            return true;
        }

        PlayBuffer(0x54, 0, 0);

        // FindHotKey(0x37) — find hotkey slot for skill '7'
        int hotKey = FindHotKey(0x37);
        WORD pkKey = *(WORD *)&AsObject(o)->PKKey;

        CreateEffect(0x490, (float*)(o + 0x10), (float*)(o + 0x1C),
                     (float*)(o + 0xE8), (float*)(intptr_t)hotKey, (float*)o,
                     (float*)(intptr_t)(int)pkKey, nullptr, (byte)0);

        // anti-tamper hash table — skipped (CharacterMachine encrypt/decrypt)

        // Final: update Models[0x186] bone data and set attackTime = 15
        intptr_t modelData = (intptr_t)AsModel(modelsBase + 0x186 * BMD_STRIDE)->Actions;
        *(float*)(modelData + ModelActionByte(0x3D4)) = (float)(int)c + ComboAnimOffset;
        AsCharacter(c)->SkillStage = 0x0F;
        g_iLimitAttackTime = 15;
        return true;
    }

    // ── case '8' (0x38) — five-fold energy blast: 5x CreateEffect(0xCB) ──
    case 0x38: {
        if (AsObject(o)->Type == 0x186 && AsObject(o)->CurrentAction == 0x51) {
            float angleDir[3];
            angleDir[0] = AsObject(o)->Angle[0];
            angleDir[1] = AsObject(o)->Angle[1];
            angleDir[2] = AsObject(o)->Angle[2] - 40.0f;

            float* oPos = (float*)(o + 0x10);
            float* oLight = (float*)(o + 0xE8);

            // 5x CreateEffect(0xCB) at different angle offsets
            CreateEffect(0xCB, oPos, angleDir, oLight,
                         (float*)2, (float*)o, NULL, NULL, 0);
            angleDir[2] += 20.0f;
            CreateEffect(0xCB, oPos, angleDir, oLight,
                         (float*)2, (float*)o, NULL, NULL, 0);
            angleDir[2] += 20.0f;
            CreateEffect(0xCB, oPos, angleDir, oLight,
                         (float*)2, (float*)o, NULL, NULL, 0);
            angleDir[2] += 20.0f;
            CreateEffect(0xCB, oPos, angleDir, oLight,
                         (float*)2, (float*)o, NULL, NULL, 0);
            angleDir[2] += 20.0f;
            CreateEffect(0xCB, oPos, angleDir, oLight,
                         (float*)2, (float*)o, NULL, NULL, 0);

            PlayBuffer(0x54, 0, 0);
            AsCharacter(c)->SkillStage = 0x0F;
        }
        g_iLimitAttackTime = 15;
        return true;
    }

    } // end switch

    return true;
}

// IDA: FUN_00451f30 @ 0x00451F30 (~52 lines) — death particle burst (20 dust particles)
// When entity is dead (anim==6) and animation frame is in range [8.0f, DeathFrameMax),
// spawn 20 dust particles (type 0x4c5) at random offsets (-32..+31) from entity position.
// Sets entity light to (1.0, 1.0, 1.0) before each particle spawn.
// Combat_SpawnDeathDustParticles (IDA-activated)
// 00448930 AttackStage — direct IDA switch (raw/00448930_AttackStage.c).
// The older AttackStage_legacy_mismatched above is intentionally not called.
bool __cdecl AttackStage(intptr_t c, intptr_t o)
{
    const int hand = GetHandOfWeapon((intptr_t)o);
    const BYTE skill = AsCharacter(c)->Skill, stage = AsCharacter(c)->SkillStage;
    const short type = AsObject(o)->Type;
    const intptr_t model = ModelsBase + type * BMD_STRIDE;
    g_iLimitAttackTime = 15;
    if (skill == 43) {
        if (stage == 8) PlayBuffer(83, 0, 0);
        if (stage >= 2 && stage <= 8) {
            const float r = AsObject(o)->Angle[2] * 0.017453292f;
            for (int i = 0; i < 3; ++i) {
                float p[3] = {AsObject(o)->Position[0]+(float)(rand()%601-300)-sinf(r)*1400.0f, AsObject(o)->Position[1]+(float)(rand()%601-300)+cosf(r)*1400.0f, AsObject(o)->Position[2]+120.0f+(float)(rand()%601-300)};
                Joint_Create(266, p, p, (float*)(o+28), 2, (intptr_t)o, 40.0f, -1, 0);
            }
        }
        if (stage <= 8) {
            float z[3] = {};
            BMD_TransformPosition((void*)model, (float*)((intptr_t)AsObject(o)->BoneMatrices+48**(BYTE*)(c+24*hand+628)), z, (float*)(o+EntityOffset(392)), 1);
            const float r = AsObject(o)->Angle[2]*0.017453292f; *(float*)&((OBJECT*)(uintptr_t)(o))->PosSword[0]+=sinf(r)*300.0f; *(float*)&((OBJECT*)(uintptr_t)(o))->PosSword[1]-=cosf(r)*300.0f;
        }
        if (stage >= 6 && stage <= 12) {
            float z[3]={}, p[3], l[3]={1,1,1};
            BMD_TransformPosition((void*)model, (float*)((intptr_t)AsObject(o)->BoneMatrices+48**(BYTE*)(c+24*hand+628)), z, p, 1);
            const float r=AsObject(o)->Angle[2]*0.017453292f, d=(float)(stage-8)*10.0f+100.0f; p[0]+=sinf(r)*d; p[1]-=cosf(r)*d;
            CreateEffect(496,p,(float*)(o+28),l,(float*)1,(float*)o,(float*)-1,nullptr,0); CreateEffect(496,p,(float*)(o+28),l,(float*)1,(float*)o,(float*)-1,nullptr,0);
            const short target=AsCharacter(c)->TargetCharacter; if(target!=-1 && stage>=10) { BYTE* v=(BYTE*)(uintptr_t)CharactersClient+target* CHARACTER_STRIDE; if(*v) v[404]=35; }
        }
    } else if (skill == 47) {
        if(stage==10) PlayBuffer(95,0,0);
        else if(stage==4) { float z[3]={},p[3],l[3]={1,1,0.5f}; BMD_TransformPosition((void*)model,(float*)((intptr_t)AsObject(o)->BoneMatrices+48**(BYTE*)(c+24*hand+628)),z,p,1); CreateEffect(497,p,(float*)(o+28),l,(float*)(intptr_t)*(short*)(c+8*(3*hand+78)),(float*)o,(float*)-1,nullptr,0); }
        else if(stage==8) { const float r=AsObject(o)->Angle[2]*0.017453292f; float p[3]={AsObject(o)->Position[0]+sinf(r)*50.0f,AsObject(o)->Position[1]-cosf(r)*50.0f,AsObject(o)->Position[2]+110.0f},l[3]={1,1,1}; CreateEffect(496,p,(float*)(o+28),l,nullptr,(float*)o,(float*)-1,nullptr,0); CreateEffect(496,p,(float*)(o+28),l,nullptr,(float*)o,(float*)-1,nullptr,0); }
        if(stage>=13 && stage<=14) { const float r=AsObject(o)->Angle[2]*0.017453292f; for(int i=0;i<3;++i) { float p[3]={AsObject(o)->Position[0]+sinf(r)*145.0f+(float)(rand()%60-30),AsObject(o)->Position[1]-cosf(r)*145.0f+(float)(rand()%60-30),AsObject(o)->Position[2]+110.0f+(float)(rand()%60-30)},l[3]={0.3f,0.3f,0.3f}; CreateEffect(266,p,(float*)(o+28),l,(float*)(intptr_t)*(short*)(c+8*(3*hand+78)),(float*)o,(float*)-1,nullptr,0); } }
    } else if(skill==48) { if(stage>9 && type==390 && AsObject(o)->CurrentAction==63) AsCharacter(c)->SkillStage=15; }
    else if(skill==49) { if(AsObject(o)->AnimationFrame>=5.0f && type==390 && (AsObject(o)->CurrentAction==64 || AsObject(o)->CurrentAction==65)) AsCharacter(c)->SkillStage=15; }
    else if(skill==52) { if(type==390 && AsObject(o)->CurrentAction>=34 && AsObject(o)->CurrentAction<=91 && AsObject(o)->AnimationFrame>=5.0f){AsObject(o)->PriorAnimationFrame=4.0f;AsObject(o)->AnimationFrame=5.0f;} if(stage==3){CreateEffect(1267,(float*)(o+16),(float*)(o+28),(float*)(o+232),nullptr,(float*)o,(float*)-1,nullptr,0);PlayBuffer(100, AsObject(o),0);} g_iLimitAttackTime=5; }
    else if(skill==55) { if(type==390 && AsObject(o)->CurrentAction==61) { if(stage && stage<=2) CreateEffect(1267,(float*)(o+16),(float*)(o+28),(float*)(o+232),(float*)1,(float*)o,(float*)-1,nullptr,0); if(AsObject(o)->AnimationFrame>=3.0f){PlayBuffer(84,0,0); CreateEffect(1168,(float*)(o+16),(float*)(o+28),(float*)(o+232),nullptr,(float*)o,(float*)(intptr_t)AsObject(o)->PKKey,(float*)(intptr_t)FindHotKey(55),0); const intptr_t modelState=ModelsBase?(intptr_t)AsModel(ModelsBase+390*BMD_STRIDE)->Actions:0; if(modelState && CharacterAttribute) *(float*)(modelState+ModelActionByte(980))=*(WORD*)((BYTE*)CharacterAttribute+56)*0.0040000002f+0.54000002f; AsCharacter(c)->SkillStage=15;} } }
    else if(skill==56) { if(type==390 && AsObject(o)->CurrentAction==81){float a[3]={AsObject(o)->Angle[0],AsObject(o)->Angle[1],AsObject(o)->Angle[2]-40.0f};for(int i=0;i<5;++i){CreateEffect(203,(float*)(o+16),a,(float*)(o+232),(float*)2,(float*)o,(float*)-1,nullptr,0);a[2]+=20.0f;}PlayBuffer(84,0,0);AsCharacter(c)->SkillStage=15;} }
    // IDA: AttackStage (0x00448930). DESVIACION DLL: adelantar magia sólo en jugadores.
    // Los monstruos conservan las etapas intermedias que consume AttackEffect (Alquamos 1, Queen Rainer 5).
    else if (EntityView((const void*)(uintptr_t)c).Kind() == EntityView::PlayerKind && type == 390 &&
             ((skill>=1 && skill<=5) || (skill>=7 && skill<=9) || skill==11 || skill==13 || skill==14 || skill==17)) AsCharacter(c)->SkillStage=15;
    // Aqua Beam conserva el frame 5; CharacterAnimation detecta el cruce incluso si el avance da una vuelta.
    // default de IDA (0x00448930 L356-364).
    else if((AsObject(o)->AnimationFrame>=1.0f && type==390 && AsObject(o)->CurrentAction==62) || (AsObject(o)->AnimationFrame>=5.0f && ((type==390 && AsObject(o)->CurrentAction>=34 && AsObject(o)->CurrentAction<=91) || (type>=270 && type<335 && AsObject(o)->CurrentAction>=3 && AsObject(o)->CurrentAction<=4)))) AsCharacter(c)->SkillStage=15;
    return true;
}

void __cdecl Combat_SpawnDeathDustParticles(OBJECT* object)
{
  BYTE* a1 = reinterpret_cast<BYTE*>(object);
  int v1; // ebx
  float Position[3]; // [esp+4h] [ebp-Ch] BYREF

  if ( AsObject(a1)->CurrentAction == 6 && AsObject(a1)->AnimationFrame >= 8.0 && AsObject(a1)->AnimationFrame < 9.0 )
  {
    v1 = 20;
    do
    {
      *(DWORD *)&AsObject(a1)->Light[0] = 1065353216;
      *(DWORD *)&AsObject(a1)->Light[1] = 1065353216;
      *(DWORD *)&AsObject(a1)->Light[2] = 1065353216;
      Position[0] = (double)(rand() % 64 - 32) + AsObject(a1)->Position[0];
      Position[1] = (double)(rand() % 64 - 32) + AsObject(a1)->Position[1];
      Position[2] = (double)(rand() % 32 - 16) + AsObject(a1)->Position[2];
      Particle_Spawn(1221, Position, (float *)(a1 + 28), (float *)(a1 + 232), 1, 1.0, 0);
      --v1;
    }
    while ( v1 );
  }
}


// IDA: FUN_00452030 @ 0x00452030 (~30 lines) — idle ambient particle (single spark)
// When entity anim state == 2 (combat/active), spawn one particle (type 0x4c5)
// at random offset (0..199) minus grid scale from entity X/Y position.
void __cdecl Combat_SpawnIdleAmbientParticle(OBJECT* object) {
    BYTE* param_1 = reinterpret_cast<BYTE*>(object);
    if (*(char*)&((OBJECT*)(uintptr_t)(param_1))->CurrentAction != '\x02') return;

    int r1 = rand();
    float fX = ((float)(r1 % 200) + *(float*)(param_1 + 0x10)) - GridToWorldScale;

    int r2 = rand();
    float fZ = ((float)(r2 % 200) + *(float*)(param_1 + 0x14)) - GridToWorldScale;

    float pos[3] = { fX, *(float*)(param_1 + 0x14), *(float*)(param_1 + 0x18) };
    float scale[3] = { 1.0f, 1.0f, 0.0f };
    float light[3] = { fX, fZ, 0.0f };
    Particle_Spawn(0x4c5, (float*)pos, (float*)scale, (float*)light,
                 *(int*)(param_1 + 0x18), 0.0f, r2 % 200);
}

// Combat_LegacyAnimation.cpp

void __fastcall FUN_0045aaa0_impl(void *_this, char flags);
void __cdecl    ClothNode_ScalarDtor(void *_this, char flags);

void __fastcall Cloth_Integrate(int*, float);
int  __cdecl    Cloth_Solve(DWORD *a1);


extern "C" BYTE OffsetInventoryItems[];
extern void __cdecl operator_delete(void* ptr);
extern void MapFileDecrypt(BYTE* buf, int size);

#ifndef qmemcpy
#define qmemcpy(dst,src,sz) memcpy((dst),(src),(size_t)(sz))
#endif
#ifndef delete__
#define delete__(p) operator_delete((unsigned char*)(p))
#endif
#ifndef __OFSUB__
#define __OFSUB__(x,y)       (0)
#endif

#ifndef LODWORD
#define LODWORD(x)           (*((DWORD*)&(x)))
#define HIDWORD(x)           (*(((DWORD*)&(x))+1))
#define SLOBYTE(x)           (*((char*)&(x)))
#define SLOWORD(x)           (*((short*)&(x)))
#define SLODWORD(x)          (*((int*)&(x)))
#endif
#ifndef LOBYTE
#define LOBYTE(x)            (*((unsigned char*)&(x)))
#define HIBYTE(x)            (*(((unsigned char*)&(x))+1))
#define LOWORD(x)            (*((unsigned short*)&(x)))
#define HIWORD(x)            (*(((unsigned short*)&(x))+1))
#endif


// ── Particle / animation / bone math ─────────────────────────────────────────

// SetAction — replaced by full implementation above (line ~6057)

// IDA: SetAttackSpeed (0x00443E70)
// SetAttackSpeed @ 0x00443E70 — set player animation speeds based on
// CharacterAttribute stats. Port FIEL desde IDA decompile.
//
// Reads CharacterAttribute[+0x38] (AttackSpeed) and [+0x44] (MagicSpeed),
// computes scale factors, then writes per-animation speed floats into the
// player model's animation table (Models[Player=390].Data[+0x30]).
//
// Anti-tamper hash table operations (sub_403F80/sub_4041E0/sub_404370/etc
// wrapping CharacterMachine encrypt/decrypt) are skipped per project policy.
//
// v33 = AttackSpeed*0.004 y v38 = MagicSpeed*0.004 (ver la nota en el cuerpo).
//
// Animation table layout (from Models[390]+0x30 base, P):
//   P+548   FIST          v33 + 0.6
//   P+560..880 (stride 16, at i-12)  SWORD/RIDE attacks v33 + 0.25
//   P+900,916 SWORD1/2 magic         v33 + 0.3
//   P+932   SWORD3                   v33 + 0.27
//   P+948   SWORD4                   v33 + 0.3
//   P+964,980 SWORD5/WHEEL           v33 + 0.24
//   P+996   FURY_STRIKE              0.38 (constant 0x3EC28F5C)
//   P+1012  VITALITY                 0.34 (constant 0x3EAE147B)
//   P+1028  RIDER                    v33 + 0.3
//   P+1044  RIDER_FLY                v33 + 0.3
//   P+1060  SPEAR                    v33 + 0.3
//   P+1076  ONE_TO_ONE               v33 + 0.3
//   P+736..784 (stride 16, at i-12)  BOW attacks  v33 + 0.3
//   P+864..880 (stride 16)           RIDE BOW     v33 + 0.3
//   P+1300  TWO_HAND_SWORD_TWO       v33 + 0.25
//   P+1312..1360 (stride 16)         HAND/WEAPON  v34 + 0.29
//   P+1380  ELF1                     v38 + 0.25
//   P+1396  TELEPORT                 v34 + 0.3
//   P+1412  FLASH                    v34 + 0.4
//   P+1428  INFERNO                  v34 + 0.6
//   P+1444  HELL                     v34 + 0.5
//   P+1460  RIDE_SKILL               v34 + 0.3
extern DWORD CharacterAttribute_var;     // alias - already in our globals
void __cdecl SetAttackSpeed(void) {
    const BYTE* ca = static_cast<const BYTE*>(CharacterAttributePtr);
    if (ca == 0) return;
    const BYTE* models = reinterpret_cast<const BYTE*>(ModelsBase);
    if (models == 0) return;

    // Read stats (16-bit unsigned)
    int  attackSpeed = (int)(*(unsigned short*)(ca + 0x38));
    int  magicSpeed  = (int)(*(unsigned short*)(ca + 0x44));

    float v34 = (float)attackSpeed * 0.004f;  // = AttackSpeed * 0.004
    float v39 = (float)magicSpeed  * 0.004f;  // = MagicSpeed  * 0.004

    // Que v33/v38 aparezcan sin inicializar en el decompile es un artefacto de
    // Hex-Rays, no del binario: `v34` (= AttackSpeed*0.004) y `v39` (=
    // MagicSpeed*0.004) SI se calculan y despues no se usan para nada, mientras
    // v33/v38 se usan sin origen. Los slots intermedios (v34/v35/v36) estan
    // declarados BYREF porque se los pasa al hash-table anti-tamper — o sea el
    // valor real se guarda, pasa por el encrypt/decrypt y se recupera, y el
    // decompile perdio el vinculo entre el que se guarda y el que se lee.
    //
    // El emparejamiento se confirma por el USO: v33 alimenta todas las anims de
    // ATAQUE (FIST +0.6, SWORD +0.25, SKILL_SWORD3 +0.27...) y v38 la de
    // PLAYER_SKILL_ELF1 (+0.25), que es magia.
    float v33 = v34;   // AttackSpeed * 0.004
    float v38 = v39;   // MagicSpeed  * 0.004

    // Models[Player(390)] base animation table pointer at offset 0x11E18
    // (= 188*390 + 48 = entry +0x30 = animation array ptr).
    // El campo BMD conserva 32 bits hasta la migración de su layout en B2.
    char* P = (char*)AsModel(models + BMD_STRIDE * 390)->Actions;
    if (!P) return;

    // FIST
    *(float*)(P + ModelActionByte(548)) = v33 + 0.6f;

    // SWORD/RIDE attacks.  IDA L189-191:
    //   for (i = 560; i <= 880; *(P + i - 12) = v24) i += 16;
    // El cuerpo (i += 16) corre ANTES de la asignacion, asi que los offsets son
    // 564..884 = acciones 35 (SWORD_RIGHT1) .. 55 (RIDE_CROSSBOW).  El port
    // asignaba 548..868: pisaba FIST (34) y dejaba la 55 sin velocidad.
    float swordSpeed = v33 + 0.25f;
    for (int i = 560; i <= 880; ) {
        i += 16;
        *(float*)(P + ModelActionByte(i - 12)) = swordSpeed;
    }

    // Magic sword skills
    float skillSpeed3 = v33 + 0.3f;
    *(float*)(P + ModelActionByte(900))  = skillSpeed3;   // SKILL_SWORD1
    *(float*)(P + ModelActionByte(916))  = skillSpeed3;   // SKILL_SWORD2
    *(float*)(P + ModelActionByte(932))  = v33 + 0.27f;   // SKILL_SWORD3
    *(float*)(P + ModelActionByte(948))  = skillSpeed3;   // SKILL_SWORD4
    float skillSpeed5 = v33 + 0.24f;
    *(float*)(P + ModelActionByte(964))  = skillSpeed5;   // SKILL_SWORD5
    *(float*)(P + ModelActionByte(980))  = skillSpeed5;   // SKILL_WHEEL
    *(float*)(P + ModelActionByte(1076)) = skillSpeed3;   // ATTACK_ONETOONE
    *(DWORD*)(P + ModelActionByte(996))  = 0x3EC28F5C;    // FURY_STRIKE = 0.38
    *(DWORD*)(P + ModelActionByte(1012)) = 0x3EAE147B;    // VITALITY    = 0.34
    *(float*)(P + ModelActionByte(1060)) = skillSpeed3;   // SKILL_SPEAR
    *(float*)(P + ModelActionByte(1028)) = skillSpeed3;   // SKILL_RIDER
    *(float*)(P + ModelActionByte(1044)) = skillSpeed3;   // SKILL_RIDER_FLY

    // Two-hand sword2
    *(float*)(P + ModelActionByte(1300)) = swordSpeed;

    // BOW attacks: P+i-12 for i ∈ {752,768,784} (loop starts at 736+16).
    // Usan la velocidad de SKILL_SWORD1: IDA L195 reasigna `v35 = v26`
    // (= AttackSpeed*0.004 + 0.3) antes de los dos bucles; el MagicSpeed*0.002
    // que v35 tenia antes se descarta.
    int v28 = 736;
    do {
        v28 += 16;
        *(float*)(P + ModelActionByte(v28 - 12)) = skillSpeed3;
    } while (v28 <= 784);

    // RIDE BOW (IDA L216-218, mismo patron): offsets 868, 884 = acciones 54, 55.
    for (int j = 864; j <= 880; ) {
        j += 16;
        *(float*)(P + ModelActionByte(j - 12)) = skillSpeed3;
    }

    // Skills
    *(float*)(P + ModelActionByte(1380)) = v38 + 0.25f;        // ELF1
    float magicSkill = v34 + 0.29f;
    // HAND1..WEAPON2 (IDA L222-224, mismo patron): offsets 1316..1364 =
    // acciones 82..85.  El port asignaba 81..84: pisaba TWO_HAND_SWORD_TWO (81)
    // y dejaba la 85 con la velocidad del archivo — el mago quedaba congelado
    // en esa animacion despues de atacar.
    for (int k = 1312; k <= 1360; ) {
        k += 16;
        *(float*)(P + ModelActionByte(k - 12)) = magicSkill;
    }

    float teleportSpeed = v34 + 0.3f;
    *(float*)(P + ModelActionByte(1396)) = teleportSpeed;       // TELEPORT
    *(float*)(P + ModelActionByte(1412)) = v34 + 0.4f;          // FLASH
    *(float*)(P + ModelActionByte(1428)) = v34 + 0.6f;          // INFERNO
    *(float*)(P + ModelActionByte(1444)) = v34 + 0.5f;          // HELL
    *(float*)(P + ModelActionByte(1460)) = teleportSpeed;       // RIDE_SKILL
}

extern void __cdecl operator_delete(void* ptr);

#ifndef qmemcpy
#define qmemcpy(dst,src,sz) memcpy((dst),(src),(size_t)(sz))
#endif
#ifndef delete__
#define delete__(p) operator_delete((unsigned char*)(p))
#endif
#ifndef __OFSUB__
#define __OFSUB__(x,y)       (0)
#endif

#ifndef LODWORD
#define LODWORD(x)           (*((DWORD*)&(x)))
#define HIDWORD(x)           (*(((DWORD*)&(x))+1))
#define SLOBYTE(x)           (*((char*)&(x)))
#define SLOWORD(x)           (*((short*)&(x)))
#define SLODWORD(x)          (*((int*)&(x)))
#endif
#ifndef LOBYTE
#define LOBYTE(x)            (*((unsigned char*)&(x)))
#define HIBYTE(x)            (*(((unsigned char*)&(x))+1))
#define LOWORD(x)            (*((unsigned short*)&(x)))
#define HIWORD(x)            (*(((unsigned short*)&(x))+1))
#endif


// IDA: AttackEffect (0x00445230)
// Spawns attack-hit effects and plays sounds based on the attacker's entity type.
// Signature in original binary: __stdcall AttackEffect(CHARACTER *c) — 1 param.
// Declared in functions.h as 3 ints; callers must use that convention.
//
// Main switch on *(short*)(entity+0x02) (Object.Type / MonsterIndex):
//   0x23 '#' DK melee    → CreateEffect(0xBF, pos) + PlayBuffer(0x2E)
//   0x26 '&' DK sword    → CreateEffect(0xC8/0xC9, pos) + PlayBuffer(0x59)
//   0x2A '*' Elf bow     → BMD_TransformPosition(bone 0xB, pos)
//   0x2D '-' Elf arrow   → BMD_TransformPosition(bone 2, pos)
//   0x35 '5' DW          → CreateEffect(0x238, pos)×18 + PlayBuffer
//   0x3D '=' Summoner    → CreateEffect(0xF1, pos) + CreateEffect(0xF0/0x238, pos)
//   0x42 'B'             → CreateEffect(0xF1, pos)
//   0x46 'F' AoE         → CreateEffect(0x4F7, targetPos)×20
//   0x48 'H' Lightning   → CreateJoint(0x4E5, ...)×36
//   0x4D 'M' Lightning   → CreateJoint(0x4E5, ...)×40
//   (most others)        → CreateEffect(0xBF, pos) + PlayBuffer(0x2E)
// Second section: target effects for skill category 0x11 (direct) and 0x03 (magic).
// Versión PARCIAL, desactivada: IDA_PORT_00445230 está definida en globals.h y
// rige el port fiel de Combat_AttackEffect.cpp.
#if !defined(IDA_PORT_00445230)
void __cdecl AttackEffect(intptr_t entity)
{
    if (!entity) return;
    const BYTE attackEffectKind = AsCharacter(entity)->MonsterIndex;
    float* pos   = (float*)(entity + 0x10);  // world position
    float* angle = (float*)(entity + 0x1c);  // world angle
    float* light = (float*)(entity + 0xe8);  // light/color

    // 00445230 reads the queued skill through AE_SkillRead. +770 is a
    // hash-table protected byte in the original client; comparing its storage
    // directly made this path depend on the encoded value instead of the skill.
    const BYTE queuedSkill = AE_SkillRead((DWORD)&MAIN_HASH_CLASS,
                                          (BYTE*)(entity + EntityOffset(770)));

    // First switch of 00445230 (lines 293..1689): this selector is +747,
    // not the model type. `frame` is +757 and `action` is +261.
    const BYTE frame = AsCharacter(entity)->SkillStage;
    const BYTE action = AsCharacter(entity)->Object.CurrentAction;
    const intptr_t boneMatricesTop = (intptr_t)AsCharacter(entity)->Object.BoneMatrices;
    const int modelTypeTop = AsCharacter(entity)->Object.Type;
    void* modelTop = (modelTypeTop >= 0 && ModelsBase)
        ? (void*)(ModelsBase + modelTypeTop * BMD_STRIDE) : 0;
    float zero[3] = { 0.0f, 0.0f, 0.0f };
    float world[3] = { 0.0f, 0.0f, 0.0f };
    float effectAngle[3] = { 0.0f, 0.0f, 0.0f };
    float whiteTop[3] = { 1.0f, 1.0f, 1.0f };

    switch (attackEffectKind) {
    case 35:
        if (queuedSkill == 50 && frame == 1) {
            for (int n = 0; n < 18; ++n) {
                effectAngle[0] = 0.0f; effectAngle[1] = 0.0f; effectAngle[2] = n * 20.0f;
                CreateEffect(191, pos, effectAngle, light, (float*)1, (float*)entity, (float*)-1, 0, 0);
            }
            PlayBuffer(46, 0, 0);
        }
        break;
    case 38:
    case 67:
        if (queuedSkill == 50) {
            if (frame == 1) {
                CreateEffect(200, pos, angle, light, 0, 0, (float*)-1, 0, 0);
                CreateEffect(201, pos, angle, light, 0, 0, (float*)-1, 0, 0);
                PlayBuffer(89, 0, 0);
            }
            world[0] = pos[0] + (float)(rand() % 1024) - 512.0f;
            world[1] = pos[1] + (float)(rand() % 1024) - 512.0f;
            world[2] = pos[2];
            CreateEffect(191, world, angle, light, 0, 0, (float*)-1, 0, 0);
            PlayBuffer(46, 0, 0);
        }
        break;
    case 42:
        if (queuedSkill == 50 && frame == 1 && modelTop && boneMatricesTop) {
            BMD_TransformPosition(modelTop, (float*)(boneMatricesTop + 528), zero, world, 1);
            effectAngle[0] = angle[0] - 20.0f; effectAngle[1] = angle[1]; effectAngle[2] = angle[2] - 30.0f;
            CreateEffect(191, world, effectAngle, light, (float*)2, 0, (float*)-1, 0, 0);
            effectAngle[0] = angle[0] - 30.0f; effectAngle[2] = angle[2];
            CreateEffect(191, world, effectAngle, light, (float*)2, 0, (float*)-1, 0, 0);
            effectAngle[0] = angle[0] - 20.0f; effectAngle[2] = angle[2] + 30.0f;
            CreateEffect(191, world, effectAngle, light, (float*)2, 0, (float*)-1, 0, 0);
            PlayBuffer(46, 0, 0);
        }
        break;
    case 45:
        if (modelTop && boneMatricesTop) for (int n = 0; n < 4; ++n) {
            zero[0] = (float)(rand() % 32 - 16); zero[1] = (float)(rand() % 32 - 16); zero[2] = (float)(rand() % 32 - 16);
            BMD_TransformPosition(modelTop, (float*)(boneMatricesTop + 96), zero, world, 1);
            Particle_Spawn(1241, world, angle, whiteTop, 0, 1.0f, 0);
            Particle_Spawn(1206, world, angle, whiteTop, 0, 1.0f, 0);
        }
        break;
    case 49:
        if (frame % 5 == 1 && modelTop && boneMatricesTop) {
            zero[0] = zero[1] = zero[2] = 0.0f;
            BMD_TransformPosition(modelTop, (float*)(boneMatricesTop + 3024), zero, world, 1);
            CreateEffect(1211, world, angle, light, 0, 0, (float*)-1, 0, 0);
        }
        if (queuedSkill == 50 && frame == 1) {
            float boltAngle[3] = { angle[0], angle[1], angle[2] + 20.0f };
            float boltPosition[3] = { pos[0], pos[1], pos[2] + 50.0f };
            float boltLight[3] = { 0.42000002f, 0.84000003f, 1.4f };
            for (int n = 0; n < 9; ++n) {
                boltAngle[2] += 40.0f;
                CreateEffect(1210, boltPosition, boltAngle, boltLight, 0, 0, (float*)-1, 0, 0);
            }
        }
        break;
    case 53: case 58: case 59:
        if (frame == 1) Effect_SpawnBombRing(pos);
        if (attackEffectKind == 59 && queuedSkill == 50 && frame == 14) {
            for (int n = 0; n < 18; ++n) {
                effectAngle[0] = angle[0]; effectAngle[1] = angle[1]; effectAngle[2] = angle[2] + n * 20.0f;
                CreateEffect(568, pos, effectAngle, light, 0, 0, (float*)-1, 0, 0);
            }
        }
        break;
    case 54: case 57: case 151:
        if (frame == 1) {
            CreateEffect(223, pos, angle, light, 0, (float*)entity, (float*)-1, 0, 0);
            if (attackEffectKind == 57) {
                effectAngle[0] = angle[0]; effectAngle[1] = angle[1]; effectAngle[2] = angle[2] + 20.0f;
                CreateEffect(223, pos, effectAngle, light, 0, (float*)entity, (float*)-1, 0, 0);
                effectAngle[2] -= 40.0f;
                CreateEffect(223, pos, effectAngle, light, 0, (float*)entity, (float*)-1, 0, 0);
            }
        }
        break;
    case 61:
        if (frame == 1) CreateEffect(241, pos, angle, light, 0, 0, (float*)-1, 0, 0);
        break;
    case 63:
        if (frame == 1) {
            Effect_SpawnBombRing(pos);
            CreateEffect(241, pos, angle, light, 0, 0, (float*)-1, 0, 0);
        }
        if (queuedSkill == 50) {
            world[0] = pos[0] + (float)(rand() % 800) - 400.0f;
            world[1] = pos[1] + (float)(rand() % 800) - 400.0f; world[2] = pos[2];
            CreateEffect(240, world, angle, light, 0, 0, (float*)-1, 0, 0);
            if (frame == 14) for (int n = 0; n < 18; ++n) {
                effectAngle[0] = angle[0]; effectAngle[1] = angle[1]; effectAngle[2] = angle[2] + n * 20.0f;
                CreateEffect(568, pos, effectAngle, light, 0, 0, (float*)-1, 0, 0);
            }
        }
        break;
    case 66:
        if (queuedSkill == 50 && frame == 1)
            CreateEffect(241, pos, angle, light, (float*)1, 0, (float*)-1, 0, 0);
        break;
    case 70:
        if (frame == 5 && AsCharacter(entity)->TargetCharacter >= 0 && AsCharacter(entity)->TargetCharacter < 400) {
            BYTE* targetTop = (BYTE*)(uintptr_t)CharactersClient + AsCharacter(entity)->TargetCharacter * CHARACTER_STRIDE;
            for (int n = 0; n < 20; ++n) CreateEffect(1271, (float*)(targetTop + 16), (float*)(targetTop + 28), whiteTop, 0, 0, (float*)-1, 0, 0);
        }
        break;
    case 71: case 74:
        if ((action == 3 || action == 4) && frame == 5) {
            Effect_SpawnBombRing(pos); CreateEffect(241, pos, angle, light, 0, 0, (float*)-1, 0, 0);
        }
        break;
    case 72:
        if (queuedSkill == 50 && frame == 14) for (int n = 0; n < 36; ++n) {
            effectAngle[0] = (float)(rand() % 360); effectAngle[1] = (float)(rand() % 360); effectAngle[2] = (float)(rand() % 360);
            world[0] = pos[0]; world[1] = pos[1]; world[2] = pos[2] + 100.0f;
            Joint_Create(1253, world, world, effectAngle, 1, 0, 60.0f, 0, 0);
        }
        break;
    case 73: case 75:
        if (action == 3 && frame == 11) {
            effectAngle[0] = angle[0] + 45.0f; effectAngle[1] = angle[1]; effectAngle[2] = angle[2];
            float orange[3] = { 1.0f, 0.5f, 0.0f };
            for (int n = 0; n < 5; ++n) {
                world[0] = pos[0] + (float)(rand() % 1001 - 500); world[1] = pos[1] + (float)(rand() % 1001 - 500); world[2] = pos[2] + 500.0f;
                *(float*)&((OBJECT*)(uintptr_t)(entity))->StartPosition[0] = world[0]; *(float*)&((OBJECT*)(uintptr_t)(entity))->StartPosition[1] = world[1]; *(float*)&((OBJECT*)(uintptr_t)(entity))->StartPosition[2] = world[2];
                CreateEffect(256, world, effectAngle, orange, (float*)1, (float*)entity, (float*)-1, 0, 0);
            }
        }
        break;
    case 77:
        if (queuedSkill == 50 && (frame == 2 || frame == 6)) for (int n = 0; n < 40; ++n) {
            effectAngle[0] = (float)(rand() % 360); effectAngle[1] = (float)(rand() % 360); effectAngle[2] = (float)(rand() % 360);
            world[0] = pos[0]; world[1] = pos[1]; world[2] = pos[2] + 100.0f;
            Joint_Create(1253, world, world, effectAngle, 3, 0, 50.0f, 0, 0);
        }
        break;
    case 89: case 95: case 112: case 118: case 124: case 130: case 136:
        if (queuedSkill == 50) {
            if (rand() & 1) {
                world[0] = pos[0] + (float)(rand() % 1024) - 512.0f;
                world[1] = pos[1] + (float)(rand() % 1024) - 512.0f; world[2] = pos[2];
                CreateEffect(191, world, angle, light, 0, 0, (float*)-1, 0, 0);
                PlayBuffer(46, 0, 0);
            } else if (frame == 1) {
                CreateEffect(241, pos, angle, light, (float*)1, 0, (float*)-1, 0, 0);
            }
        }
        break;
    case 103:
        if (queuedSkill == 50) {
            world[0] = pos[0] + (float)(rand() % 1024) - 512.0f;
            world[1] = pos[1] + (float)(rand() % 1024) - 512.0f; world[2] = pos[2];
            CreateEffect(191, world, angle, light, 0, 0, (float*)-1, 0, 0);
            PlayBuffer(46, 0, 0);
        }
        break;
    default: break;
    }

    if (queuedSkill != 3 && queuedSkill != 17) return;
    const short targetSlot = AsCharacter(entity)->TargetCharacter;
    if (targetSlot < 0 || targetSlot >= 400 || !CharactersClient) return;

    BYTE* target = (BYTE*)(uintptr_t)CharactersClient + targetSlot * CHARACTER_STRIDE;
    const int modelType = AsCharacter(entity)->Object.Type;
    if (modelType < 0 || !ModelsBase || !(intptr_t)AsCharacter(entity)->Object.BoneMatrices) return;

    // The following switch is the skill-3 switch at 00445230:1898.  The
    // apparent `TargetPosition` in IDA is the transformed hand-bone position;
    // it is deliberately not the target's world position.
    float local[3] = { 0.0f, 0.0f, 0.0f };
    float source[3] = { 0.0f, 0.0f, 0.0f };
    float jointAngle[3] = { 0.0f, 0.0f, 0.0f };
    float white[3] = { 1.0f, 1.0f, 1.0f };
    void* model = (void*)(ModelsBase + modelType * BMD_STRIDE);
    const intptr_t boneMatrices = (intptr_t)AsCharacter(entity)->Object.BoneMatrices;
    const auto handPosition = [&](int handIndex, float offsetY, int secondHandAt = 2) {
        local[0] = 0.0f;
        local[1] = offsetY;
        local[2] = 0.0f;
        const BYTE bone = *(BYTE*)(entity + EntityOffset(628) + (handIndex >= secondHandAt ? (int)sizeof(PART_t) : 0));
        BMD_TransformPosition(model, (float*)(boneMatrices + 48 * bone), local, source, 1);
    };

    // 00445230:1696.  Skill 17 has a distinct, preceding switch; it is not a
    // variant of the skill-3 default.  Keep the two dispatches separated just
    // as they are in IDA so their stage guards and joint actions stay intact.
    if (queuedSkill == 17) {
        switch (attackEffectKind) {
        case 0x25:
            if (AsCharacter(entity)->SkillStage == 1) PlayBuffer(87, 0, 0);
            for (int n = 0; n < 4; ++n) {
                handPosition(n, 0.0f);
                jointAngle[0] = 0.0f; jointAngle[1] = 0.0f; jointAngle[2] = (float)(rand() % 360);
                Joint_Create(1261, source, (float*)(target + 16), jointAngle, 0, (intptr_t)target, 50.0f, -1, 0);
                Particle_Spawn(1195, source, (float*)(entity + 28), light, 0, 1.0f, 0);
            }
            break;
        case 0x2E:
            if (AsCharacter(entity)->SkillStage == 1) PlayBuffer(87, 0, 0);
            for (int n = 0; n < 4; ++n) {
                handPosition(n, 0.0f);
                jointAngle[0] = 0.0f; jointAngle[1] = 0.0f; jointAngle[2] = 0.0f;
                Joint_Create(1166, source, (float*)(target + 16), jointAngle, 1, (intptr_t)target, 50.0f, -1, 0);
                Joint_Create(1166, source, (float*)(target + 16), jointAngle, 1, (intptr_t)target, 10.0f, -1, 0);
            }
            break;
        case 0x3D:
            for (int n = 0; n < 6; ++n) {
                handPosition(n, 0.0f, 3);
                jointAngle[0] = 0.0f; jointAngle[1] = 0.0f; jointAngle[2] = (float)(rand() % 360);
                Joint_Create(1254, source, (float*)(target + 16), jointAngle, 2, (intptr_t)target, 50.0f, -1, 0);
                Joint_Create(1254, source, (float*)(target + 16), jointAngle, 2, (intptr_t)target, 10.0f, -1, 0);
            }
            if (AsCharacter(entity)->SkillStage == 1) PlayBuffer(87, 0, 0);
            for (int n = 0; n < 4; ++n) {
                handPosition(n, 0.0f);
                jointAngle[0] = 0.0f; jointAngle[1] = 0.0f; jointAngle[2] = (float)(rand() % 360);
                Joint_Create(1261, source, (float*)(target + 16), jointAngle, 0, (intptr_t)target, 50.0f, -1, 0);
                Particle_Spawn(1195, source, (float*)(entity + 28), light, 0, 1.0f, 0);
            }
            break;
        case 0x42: {
            if (AsCharacter(entity)->SkillStage == 1) PlayBuffer(60, 0, 0);
            float spin = 225.0f - (float)(((long long)WorldTime / 10 +
                                           3 * AsCharacter(entity)->SkillStage) % 90);
            for (int n = 0; n < 4; ++n, spin += 270.0f) {
                handPosition(n % 2, 0.0f);
                jointAngle[0] = 0.0f; jointAngle[1] = 0.0f; jointAngle[2] = spin;
                Joint_Create(1261, source, (float*)(target + 16), jointAngle, 1, (intptr_t)target, 50.0f, -1, 0);
                Particle_Spawn(1195, source, (float*)(entity + 28), light, 0, 1.0f, 0);
            }
            break;
        }
        case 0x49:
        case 0x4B:
            if (AsCharacter(entity)->Object.CurrentAction == 4 && AsCharacter(entity)->SkillStage == 13) {
                float offset[3] = { -50.0f, 100.0f, 0.0f };
                float effectAngle[3] = { AsCharacter(entity)->Object.Angle[0] + 45.0f,
                                          AsCharacter(entity)->Object.Angle[1], AsCharacter(entity)->Object.Angle[2] };
                float orange[3] = { 1.0f, 0.5f, 0.0f };
                BMD_TransformPosition(model, (float*)(boneMatrices + 528), offset, source, 1);
                CreateEffect(256, source, effectAngle, orange, (float*)1, 0, (float*)-1, 0, 0);
                Joint_Create(1254, source, (float*)(target + 16), effectAngle, 2, (intptr_t)target, 50.0f, -1, 0);
            }
            break;
        case 0x4D:
            if (AsCharacter(entity)->SkillStage == 14) {
                float zero[3] = { 0.0f, 0.0f, 0.0f };
                float effectAngle[3] = { AsCharacter(entity)->Object.Angle[0], AsCharacter(entity)->Object.Angle[1], AsCharacter(entity)->Object.Angle[2] };
                BMD_TransformPosition(model, (float*)g_AttackEffectMatrix_04D, zero, source, 1);
                CreateEffect(256, source, effectAngle, white, (float*)1, 0, (float*)-1, 0, 0);
                Joint_Create(1254, source, source, effectAngle, 2, (intptr_t)target, 50.0f, -1, 0);
            }
            break;
        case 0x57: case 0x5D: case 0x63: case 0x74: case 0x7A: case 0x80: case 0x86:
            if (AsCharacter(entity)->SkillStage == 13) {
                float offset[3] = { 60.0f, 30.0f, 0.0f };
                float effectAngle[3] = { AsCharacter(entity)->Object.Angle[0], AsCharacter(entity)->Object.Angle[1], AsCharacter(entity)->Object.Angle[2] };
                BMD_TransformPosition(model, (float*)(boneMatrices + 288), offset, source, 1);
                CreateEffect(191, source, effectAngle, light, (float*)5, 0, (float*)-1, 0, 0);
            }
            break;
        case 0x59: case 0x5F: case 0x70: case 0x76: case 0x7C: case 0x82: case 0x88:
            if (AsCharacter(entity)->SkillStage == 14) {
                float zero[3] = { 0.0f, 0.0f, 0.0f };
                float effectAngle[3] = { AsCharacter(entity)->Object.Angle[0], AsCharacter(entity)->Object.Angle[1], AsCharacter(entity)->Object.Angle[2] };
                BMD_TransformPosition(model, (float*)(boneMatrices + 1584), zero, source, 1);
                CreateEffect(256, source, effectAngle, white, (float*)1, 0, (float*)-1, 0, 0);
                Joint_Create(1254, source, source, effectAngle, 2, (intptr_t)target, 50.0f, -1, 0);
            }
            break;
        // 0x45 uses IDA's uninitialised/reused scratch position.  It remains
        // deferred instead of inventing a source point.
        default:
            break;
        }
        return;
    }

    switch (attackEffectKind) {
    case 0x22:
        for (int n = 0; n < 4; ++n) {
            handPosition(n, 0.0f);
            jointAngle[0] = 0.0f; jointAngle[1] = 0.0f; jointAngle[2] = (float)(rand() % 360);
            Joint_Create(1254, source, (float*)(target + 16), jointAngle, 0, (intptr_t)target, 50.0f, -1, 0);
            Joint_Create(1254, source, (float*)(target + 16), jointAngle, 0, (intptr_t)target, 10.0f, -1, 0);
            Particle_Spawn(1180, source, (float*)(entity + 28), white, 0, 1.0f, 0);
        }
        break;
    case 0x25:
        if (AsCharacter(entity)->SkillStage == 1) PlayBuffer(87, 0, 0);
        for (int n = 0; n < 4; ++n) {
            handPosition(n, 0.0f);
            jointAngle[0] = 0.0f; jointAngle[1] = 0.0f; jointAngle[2] = (float)(rand() % 360);
            Joint_Create(1261, source, (float*)(target + 16), jointAngle, 0, (intptr_t)target, 50.0f, -1, 0);
            Particle_Spawn(1195, source, (float*)(entity + 28), light, 0, 1.0f, 0);
        }
        break;
    case 0x27:
        handPosition(0, AsCharacter(entity)->Object.Type == 390 ? 0.0f : -130.0f);
        jointAngle[0] = -60.0f; jointAngle[1] = 0.0f; jointAngle[2] = AsCharacter(entity)->Object.Angle[2];
        Joint_Create(1254, source, (float*)(target + 16), jointAngle, 0, (intptr_t)target, 50.0f, -1, 0);
        Joint_Create(1254, source, (float*)(target + 16), jointAngle, 0, (intptr_t)target, 10.0f, -1, 0);
        Particle_Spawn(1180, source, (float*)(entity + 28), white, 0, 1.0f, 0);
        break;
    case 0x30:
        for (int n = 0; n < 6; ++n) {
            handPosition(n, 0.0f, 3);
            jointAngle[0] = 0.0f; jointAngle[1] = 0.0f; jointAngle[2] = (float)(rand() % 360);
            Joint_Create(1254, source, (float*)(target + 16), jointAngle, 2, (intptr_t)target, 50.0f, -1, 0);
            Joint_Create(1254, source, (float*)(target + 16), jointAngle, 2, (intptr_t)target, 10.0f, -1, 0);
        }
        break;
    case 0x59: case 0x5F: case 0x70: case 0x76: case 0x7C: case 0x82: case 0x88: {
        if (AsCharacter(entity)->SkillStage == 1) PlayBuffer(60, 0, 0);
        float spin = 225.0f - (float)(((long long)WorldTime / 10 +
                                       3 * AsCharacter(entity)->SkillStage) % 90);
        for (int n = 0; n < 4; ++n, spin += 270.0f) {
            handPosition(n % 2, 0.0f);
            jointAngle[0] = 0.0f; jointAngle[1] = 0.0f; jointAngle[2] = spin;
            Joint_Create(1261, source, (float*)(target + 16), jointAngle, 1, (intptr_t)target, 50.0f, -1, 0);
            Particle_Spawn(1195, source, (float*)(entity + 28), light, 0, 1.0f, 0);
        }
        break;
    }
    case 0x4D:
        if (AsCharacter(entity)->SkillStage >= 8) {
            float zero[3] = { 0.0f, 0.0f, 0.0f };
            BMD_TransformPosition(model, (float*)g_AttackEffectMatrix_04D_Alt, zero, source, 1);
            for (int n = 0; n < 4; ++n) {
                jointAngle[0] = 0.0f; jointAngle[1] = 0.0f; jointAngle[2] = (float)(rand() % 360);
                Joint_Create(1254, source, (float*)(target + 16), jointAngle, 0, (intptr_t)target, 80.0f, -1, 0);
            }
        }
        break;
    default:
        handPosition(0, AsCharacter(entity)->Object.Type == 390 ? 0.0f : -130.0f);
        jointAngle[0] = -60.0f; jointAngle[1] = 0.0f; jointAngle[2] = AsCharacter(entity)->Object.Angle[2];
        Joint_Create(1254, source, (float*)(target + 16), jointAngle, 0, (intptr_t)target, 50.0f, -1, 0);
        Joint_Create(1254, source, (float*)(target + 16), jointAngle, 0, (intptr_t)target, 10.0f, -1, 0);
        Particle_Spawn(1180, source, (float*)(entity + 28), white, 0, 1.0f, 0);
        break;
    }
}
#endif  // !IDA_PORT_00445230


// ─────────────────────────────────────────────────────────────────────────────
// Funciones chicas que faltaban, cruzadas con Offsets.h del DLL companion.
// Tamaños según el decompile de IDA.
// ─────────────────────────────────────────────────────────────────────────────

// Combat_Projectiles.cpp


// IDA: CreateArrow @ 0x00474370 (2050 bytes) — crea un proyectil flecha/virote.
// El nombre lo trae el propio binario (no es un alias del port).
// Decompiled from Ghidra. Anti-tamper hash table ops skipped.
// Phantom params (unaff_EBX/ESI/EDI/EBP/retaddr) are obfuscation artifacts.
// Reads weapon type from character's equipment slots, determines projectile
// visual effect, plays sound, sets CurrentSkill, then dispatches through
// two switch tables: first by weapon-type for the projectile, second by
// adjusted weapon-type (+400) for the trail effect.
void __cdecl CreateArrow(intptr_t c, intptr_t o, intptr_t to, WORD SkillIndex, WORD Skill, WORD SKKey) {
    // Read weapon types from character equipment slots
    int weaponType0 = (int)AsCharacter(c)->Weapon[0].Type;  // Weapon[0].Type
    int weaponType1 = (int)AsCharacter(c)->Weapon[1].Type;  // Weapon[1].Type

    bool isHero = (reinterpret_cast<const void*>(static_cast<std::uintptr_t>(c)) == Hero);

    if (isHero) {
        // anti-tamper hash table — skipped (CharacterMachine encrypt/decrypt/lookup)
        // Read weapon types from CharacterMachine instead
        const BYTE* cm = static_cast<const BYTE*>(CharacterMachinePtr);
        // The projectile switch uses CharacterMachine+536; its companion
        // trail switch uses +604.
        weaponType0 = (int)*(short*)(cm + 0x218);
        weaponType1 = (int)*(short*)(cm + 0x25C);
    }

    // IDA 0x474370: el +400 se suma SOLO en la rama del héroe, porque
    // CharacterMachine guarda el tipo de item; las armas de otra entidad
    // (c+624/c+648) ya son el modelo vanilla que imita el item.  Sumarlo
    // siempre dejaba sin flecha a la elfa vista desde otro cliente.
    int adjType0 = weaponType0;
    int adjType1 = weaponType1;
    if (isHero && weaponType0 != -1)
        adjType0 = gContentCatalog.GetItemBehavior(weaponType0) + ITEM_MODEL_BASE;   // 0.97.20
    if (isHero && weaponType1 != -1)
        adjType1 = gContentCatalog.GetItemBehavior(weaponType1) + ITEM_MODEL_BASE;

    // Play sound based on SKKey
    DWORD effectFlags = 0;
    if ((char)SKKey == '4') {
        effectFlags = 2;
        PlayBuffer(0x41, AsObject(o), 0);
    }

    // Set CurrentSkill
    CurrentSkill = (DWORD)(SKKey & 0xFF);

    if ((char)SKKey == '3') {
        PlayBuffer(0x65, AsObject(o), 0);
    }

    // Pointers for CreateEffect calls
    float* oPos   = (float*)(o + 0x10);
    float* oAngle = (float*)(o + 0x1C);
    float* oLight = (float*)(o + 0xE8);
    WORD   oPKKey = *(WORD*)(o + 0x86);

    // First switch: IDA switches on the model-adjusted weapon type.
    // weaponType0 - 0x218 offset means actual item type values:
    //   0 = type 0 (sword-class bow)  -> effect 0xD9
    //   1 = type 1 (crossbow)         -> effect 0xD9
    //   2 = type 2 (siege crossbow)   -> effect 0xDD
    //   3 = type 3 (spirit bow)       -> effect 0xDB
    //   4 = type 4 (rapid bow)        -> effect 0xDA
    //   5 = type 5 (elven bow)        -> effect 0xE0
    //   6 = type 6 (crystal bow)      -> effect 0xDF
    //   8 = type 8 (divine bow)       -> effect 0xF2
    //   10 = type 10 (legend bow)     -> effect 0xF2
    switch (adjType0) {
    case 0x218:
        CreateEffect(0xD9, oPos, oAngle, oLight,
                     (float*)(intptr_t)effectFlags, (float*)o,
                     (float*)(intptr_t)(int)oPKKey, (float*)(intptr_t)(int)SkillIndex,
                     (BYTE)Skill);
        break;
    case 0x219:
        CreateEffect(0xD9, oPos, oAngle, oLight,
                     (float*)(intptr_t)effectFlags, (float*)o,
                     (float*)(intptr_t)(int)oPKKey, (float*)(intptr_t)(int)SkillIndex,
                     (BYTE)Skill);
        break;
    case 0x21A:
        CreateEffect(0xDD, oPos, oAngle, oLight,
                     (float*)(intptr_t)effectFlags, (float*)o,
                     (float*)(intptr_t)(int)oPKKey, (float*)(intptr_t)(int)SkillIndex,
                     (BYTE)Skill);
        break;
    case 0x21B:
        CreateEffect(0xDB, oPos, oAngle, oLight,
                     (float*)(intptr_t)effectFlags, (float*)o,
                     (float*)(intptr_t)(int)oPKKey, (float*)(intptr_t)(int)SkillIndex,
                     (BYTE)Skill);
        break;
    case 0x21C:
        CreateEffect(0xDA, oPos, oAngle, oLight,
                     (float*)(intptr_t)effectFlags, (float*)o,
                     (float*)(intptr_t)(int)oPKKey, (float*)(intptr_t)(int)SkillIndex,
                     (BYTE)Skill);
        break;
    case 0x21D:
        CreateEffect(0xE0, oPos, oAngle, oLight,
                     (float*)(intptr_t)effectFlags, (float*)o,
                     (float*)(intptr_t)(int)oPKKey, (float*)(intptr_t)(int)SkillIndex,
                     (BYTE)Skill);
        break;
    case 0x21E:
        CreateEffect(0xDF, oPos, oAngle, oLight,
                     (float*)(intptr_t)effectFlags, (float*)o,
                     (float*)(intptr_t)(int)oPKKey, (float*)(intptr_t)(int)SkillIndex,
                     (BYTE)Skill);
        break;
    case 0x220:
        CreateEffect(0xF2, oPos, oAngle, oLight,
                     (float*)(intptr_t)effectFlags, (float*)o,
                     (float*)(intptr_t)(int)oPKKey, (float*)(intptr_t)(int)SkillIndex,
                     (BYTE)Skill);
        break;
    case 0x222:
        CreateEffect(0xF2, oPos, oAngle, oLight,
                     (float*)(intptr_t)effectFlags, (float*)o,
                     (float*)(intptr_t)(int)oPKKey, (float*)(intptr_t)(int)SkillIndex,
                     (BYTE)Skill);
        break;
    default:
        break;
    }

    // Second switch: by adjusted weapon type (+400 = model index)
    // Determines trail/secondary effect
    switch (adjType1) {
    case 0x210: // 528 (crossbow model range)
    case 0x211:
    case 0x213:
    case 0x214:
    case 0x215:
        CreateEffect(0xD8, oPos, oAngle, oLight,
                     (float*)(intptr_t)effectFlags, (float*)o,
                     (float*)(intptr_t)(int)oPKKey, (float*)(intptr_t)(int)SkillIndex,
                     (BYTE)Skill);
        return;

    case 0x212:
        CreateEffect(0xDC, oPos, oAngle, oLight,
                     (float*)(intptr_t)effectFlags, (float*)o,
                     (float*)(intptr_t)(int)oPKKey, (float*)(intptr_t)(int)SkillIndex,
                     (BYTE)Skill);
        return;

    case 0x216:
        CreateEffect(0xDE, oPos, oAngle, oLight,
                     (float*)(intptr_t)effectFlags, (float*)o,
                     (float*)(intptr_t)(int)oPKKey, (float*)(intptr_t)(int)SkillIndex,
                     (BYTE)Skill);
        return;

    case 0x221:
        CreateEffect(0xF3, oPos, oAngle, oLight,
                     (float*)(intptr_t)effectFlags, (float*)o,
                     (float*)(intptr_t)(int)oPKKey, (float*)(intptr_t)(int)SkillIndex,
                     (BYTE)Skill);
        return;

    default:
        break;
    }
}

// IDA: FUN_00474BD0 @ 0x00474BD0 — CreateArrows (~144 lines), multi-arrow skill handler.
// SKKey '3'/'4': single arrow + counter increment.
// Skill 1: triple shot (center + 2 angle offsets).
// Skill 2: five-way shot with 4 additional angle offsets.
void __cdecl CreateArrows(intptr_t c, intptr_t o, intptr_t to, WORD SkillIndex, WORD Skill, WORD SKKey) {
    // 0x00474BD0 — Multi-arrow skill handler.
    // SKKey '3' or '4': single arrow + increment arrow counter in CharacterMachine.
    // Skill 1: triple shot (center + 2 angle offsets via 15.0f / 30.0f).
    // Skill 2: five-way shot with 4 additional angle offsets via ArrowAngleOffsetSmall / ArrowAngleOffsetLarge.
    // Anti-tamper hash table operations surround the arrow counter increment — skipped.

    // CreateArrows @ 0x474BD0 adjusts Object.Direction at +36 around the
    // fan, then restores it before returning.  +0x1C is Object.Angle[0] and
    // was the source of skewed multi-arrow trajectories in the old port.
    float* pAngleZ = (float*)(o + 36);

    if ((char)SKKey == '4' || (char)SKKey == '3') {
        // Single arrow + counter increment
        CreateArrow(c, o, to, SkillIndex, Skill, SKKey);

        // anti-tamper hash table — skipped (encrypt CharacterMachine)
        // Increment the native projectile serial at CharacterMachine +1408.
        // CharacterMachine = CharacterMachinePtr
        char* cm = static_cast<char*>(CharacterMachinePtr);
        cm[1408] = cm[1408] + 1;
        // anti-tamper hash table — skipped (decrypt CharacterMachine)
    }
    else {
        // Multi-arrow based on Skill level
        CreateArrow(c, o, to, SkillIndex, Skill, SKKey);

        if ((char)Skill == 1) {
            // Triple shot: center already created, now +offset and -offset
            *pAngleZ += 15.0f;
            CreateArrow(c, o, to, SkillIndex, 1, SKKey);
            *pAngleZ -= 30.0f;  // goes to negative offset from original
            CreateArrow(c, o, to, SkillIndex, 1, SKKey);
            *pAngleZ += 15.0f;  // restore to original angle

            // anti-tamper hash table — skipped (encrypt CharacterMachine)
            char* cm = static_cast<char*>(CharacterMachinePtr);
            cm[1408] = cm[1408] + 1;
            // anti-tamper hash table — skipped (decrypt CharacterMachine)
        }
        else if ((char)Skill == 2) {
            // Five-way shot: center already created, now 4 additional angles
            *pAngleZ += ArrowAngleOffsetSmall;
            CreateArrow(c, o, to, SkillIndex, 2, SKKey);
            *pAngleZ += ArrowAngleOffsetSmall;
            CreateArrow(c, o, to, SkillIndex, 2, SKKey);
            *pAngleZ -= ArrowAngleOffsetLarge;   // jump to negative side
            CreateArrow(c, o, to, SkillIndex, 2, SKKey);
            *pAngleZ -= ArrowAngleOffsetSmall;
            CreateArrow(c, o, to, SkillIndex, 2, SKKey);
            *pAngleZ += 15.0f;   // restore to original angle

            // anti-tamper hash table — skipped (encrypt CharacterMachine)
            char* cm = static_cast<char*>(CharacterMachinePtr);
            cm[1408] = cm[1408] + 1;
            // anti-tamper hash table — skipped (decrypt CharacterMachine)
        }
    }
}

// Combat_Targeting.cpp


// IDA: FUN_0049CAE0 @ 0x0049CAE0 — CheckTarget (~51 lines), validates attack target.
// If SelectedCharacter!=-1: use character position. Otherwise: terrain pick.
bool __cdecl CheckTarget(CHARACTER* c) {
    // 0x0049CAE0 — Validates attack target
    // If SelectedCharacter != -1: use selected character's position as target.
    // Otherwise: do terrain ray pick to find target position.
    // c = entity base pointer (character struct)

    const std::uintptr_t base = CharactersClient;
    int selIdx = SelectedCharacter;  // SelectedCharacter

    if (selIdx != -1) {
        // Use selected character's position
        const std::uintptr_t selEntity = base + selIdx * CHARACTER_STRIDE;
        // Position at Object.Position: +0x10 (x), +0x14 (y), +0x18 (z)
        // 0049CAE0 stores target *grid* coordinates, not world coordinates.
        // The native calculation is `(int)(world * 0.01f)`.
        TargetX = (DWORD)(int)(*(float*)(selEntity + 0x10) * 0.01f);
        TargetY = (DWORD)(int)(*(float*)(selEntity + 0x14) * 0.01f);
        // Copy selected character position to entity's TargetPosition
        // TargetPosition at some offset in CHARACTER struct
        float posX = *(float*)(selEntity + 0x10);
        float posY = *(float*)(selEntity + 0x14);
        float posZ = *(float*)(selEntity + 0x18);
        // c->TargetPosition[0..2] — need to find offset
        // From Ghidra: c->TargetPosition[0], [1], [2]
        // These are at c + some offset; let's use the field offsets from Ghidra struct
        // In the decompile, it writes directly to c->TargetPosition which is member access
        // For raw pointer: typical target position offsets
        // IDA 0049CAE0 stores TargetPosition at +788/+792/+796, not in
        // Object.Angle (+0x28..+0x30).  The old offsets corrupt the model
        // transform whenever a character is selected as a skill target.
        AsCharacter(c)->TargetPosition[0] = posX;
        AsCharacter(c)->TargetPosition[1] = posY;
        AsCharacter(c)->TargetPosition[2] = posZ;
        return true;
    }

    // Terrain pick path
    RenderTerrain('\x01');  // RenderTerrain(true) — init ray cast

    int gridX = (int)*(float*)&SelectXF;     // SelectXF
    int gridY = (int)*(float*)&SelectYF;     // SelectYF
    bool hit = (bool)RenderTerrainTile(
        *(int*)&SelectXF,  // SelectXF as int (float bits)
        *(int*)&SelectYF,  // SelectYF as int (float bits)
        // 0049CAE0: RenderTerrainTile(SelectXF, SelectYF,
        //                             (int)SelectXF, (int)SelectYF, ...).
        // The previous port inverted these integer tile indices, so this
        // final verification used the height/map data from a different tile.
        gridX, gridY, 1.0f, 1, 1
    );

    if (hit) {
        AsCharacter(c)->TargetPosition[0] = TerrainPickPosX;
        AsCharacter(c)->TargetPosition[1] = TerrainPickPosY;
        AsCharacter(c)->TargetPosition[2] = TerrainPickPosZ;
        TargetX = (DWORD)(int)(TerrainPickPosX * 0.01f);
        TargetY = (DWORD)(int)(TerrainPickPosY * 0.01f);
        return true;
    }
    return false;
}

// ═══════════════════════════════════════════════════════════════════════════════
// END BATCH 17
// ═══════════════════════════════════════════════════════════════════════════════

// ═══════════════════════════════════════════════════════════════════════════════
// BATCH 18 — Final 5 game functions (99.4% → 100% game code coverage)
// ═══════════════════════════════════════════════════════════════════════════════
