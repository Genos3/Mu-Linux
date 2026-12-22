// Monster.cpp — merged from Monster.cpp, Monster_Data.cpp.

#include "stdafx.h"
#include "EntityName.h"
#include "Text.h"
#include <array>
#include "ContentCatalog.h"
#include "ClothTypes.h"
#include "Monster.h"
#include <cstdint>

// Monster.cpp
// Sistema de monstruos / NPCs — spawn, modelo, estado, flags de efectos
//
// Cubre:
//   Entity_FindById          @ 0x0045ac80  (19 líneas)
//   Entity_FindByIdAndType   @ 0x0045bfa0  (32 líneas)
//   Entity_FindOrSpawn       @ 0x0045ccf0  (2891 líneas — gran switch de tipos)
//   Entity_Init              @ 0x0045adc0  (797 líneas)
//   Entity_ClearMesh         @ 0x00449840  (51 líneas)
//   Monster_LoadModel        @ 0x005098c0  (542 líneas)
//   BMD_Load                 @ 0x005060b0  (31 líneas) — carga .bmd
//   BMD_LoadCompressed       @ 0x00442a60  (166 líneas) — carga .bmd (datos)
//   Entity_SetFlags          @ 0x0043bde0  (86 líneas) — aplica estado/efectos
//   Entity_ClearFlag         @ 0x0043c070  (75 líneas) — quita flag de estado
//   PacketHandler_0x1f       @ 0x0042a530  (322 líneas) — opcode 0x1f (entity list)
//
// ── ENTITY ARRAY ─────────────────────────────────────────────────────────────
//
//   Base:  CharactersClient
//   Stride: 0x394 (916 bytes) por entidad
//   Count:  400 entidades máximo (índice 0..399)
//   Slot vacío: entity[+0x00] == 0
//
//   Campos de identificación:
//     +0x00 (byte)  active           — 0 = slot libre, != 0 = en uso
//     +0x02 (short) entity_type      — tipo de entidad (ver tabla abajo)
//     +0x1dc(short) entity_id        — ID único de red (server-assigned)
//     +0x1c1(char[])entity_name      — nombre del monstruo/NPC (string)
//
// ── ENTITY TYPES (entity[+0x02]) ─────────────────────────────────────────────
//
//   Range      | Descripción
//   ───────────┼───────────────────────────────────────────────────────────────
//   0x10E      | Monstruo genérico (default en Entity_FindByIdAndType)
//   0x10F      | NPC tipo 1 / Walking NPC (move_type 1)
//   0x110      | NPC tipo 2 (move_type 2)
//   0x117      | NPC tipo 3 (move_type 3)
//   0x186      | Player (DK/DW/Elf/MG — entity usado en Login, Combat, etc.)
//   0x145      | Objeto especial (excluido de cierto efecto en Entity_SetFlags)
//
//   Entity_FindOrSpawn asigna el tipo según el campo move_type del paquete:
//     move_type 0,4,8 → 0x10E (monstruo/NPC estándar)
//     move_type 1     → 0x10F (NPC con IA ambulante)
//     move_type 2     → 0x110 (NPC estático)
//     move_type 3     → 0x117 (NPC tipo 9 = guardas/especiales)
//     move_type 5     → 0x10F (mismo que 1)
//
// ── ENTITY_FINDBYID (0x0045ac80) ──────────────────────────────────────────────
//
//   int Entity_FindById(int entity_id):
//     // Busca en el array lineal (max 400 entradas)
//     for i in 0..399:
//       entity = CharactersClient + i * 0x394
//       if entity[0] != 0 && entity[+0x1dc] == entity_id:
//         return i       // índice en el array
//     return 400         // no encontrado (sentinel)
//
//   Usado por: todos los packet handlers de combate
//   Complejidad: O(n) — scan lineal, max 400
//
// ── ENTITY_FINDBYIDANDTYPE (0x0045bfa0) ───────────────────────────────────────
//
//   char* Entity_FindByIdAndType(int entity_id, uint entity_type):
//     // Busca igual que FindById pero por entity_type en +0x1dc
//     for i in 0..399:
//       entity = CharactersClient + i * 0x394
//       if entity[0] != 0 && entity[+0x1dc] == entity_id:
//         Entity_Init(entity, entity_type)   // re-inicializa si ya existe
//         return entity_ptr
//
//     // Si no encontrado: busca slot libre y spawna
//     for i in 0..399:
//       if entity[0] == 0:                   // slot vacío
//         Entity_ClearMesh(entity, entity, 0)
//         Entity_Init(entity, entity_type)
//         entity[+0x1dc] = entity_id
//         return entity_ptr
//
//     return CharactersClient + CHARACTER_STRIDE * 400 + 0x0          // sentinel: puntero al último slot+1
//
// ── ENTITY_FINDORSPAWN (0x0045ccf0) ───────────────────────────────────────────
//
//   char* Entity_FindOrSpawn(uint move_type, uint grid_x, uint grid_y, int entity_id, ushort flags):
//     // Función de 2891 líneas. Switch principal por move_type:
//
//     case 1 (NPC ambulante):
//       Monster_LoadModel(1)               // carga Monster/Monster01.bmd
//       entity = Entity_FindByIdAndType(entity_id, 0x10F)
//       // Nombre: MonsterNameB ("Goblin" o similar)
//       // entity[+0x0C..0x0F] = {0x9A, 0x99, 0x59, 0x3F} — (0.85f = color base)
//       // entity[+0x270] = 0x94, entity[+0x271] = 0x01  — weapon slot
//
//     case 2 (NPC estático):
//       Monster_LoadModel(2)
//       entity = Entity_FindByIdAndType(entity_id, 0x110)
//       // Nombre: MonsterNameC
//       // entity[+0x0C..0x0F] = {0x00, 0x00, 0x00, 0x3F}
//
//     case 3 (guarda/especial):
//       Monster_LoadModel(9)
//       entity = Entity_FindByIdAndType(entity_id, 0x117)
//       // Nombre: MonsterNameC
//       // entity[+0x0C..0x0F] = {0xCD, 0xCC, 0xCC, 0x3E}
//
//     default (move_type 0,4,5,8 — monstruo estándar):
//       Monster_LoadModel(0)
//       entity = Entity_FindByIdAndType(entity_id, 0x10E)
//
//       switch (move_type):
//         case 0: Goblin-like. name=MonsterNameA. weapon=(0xB6,0x01). scale={0xCD,0xCC,0x4C,0x3F}
//         case 4: Balrog-like. weapon=(0xF7,0x01). scale=(0x33,0x33,0x93,0x3F)
//         case 5: Same weapon as 1 (0x94,0x01). flags entity[+0x1be]=1
//         case 8: weapon=(0xF8,0x01). same flags as 5
//         (otros: variaciones de colores y armas)
//
//     Después del switch, Entity_FindOrSpawn configura:
//       entity[+0x388] = grid_x (float, cached waypoint X)
//       entity[+0x38c] = grid_y (float, cached waypoint Y)
//       entity[+0x306] = grid_x (byte, target grid X)
//       entity[+0x307] = grid_y (byte, target grid Y)
//       entity[+0x24]  = facing angle (de paquete)
//       world_x = grid_x * tile_size + offset
//       world_y = grid_y * tile_size + offset
//       entity[+0x10]  = world_x
//       entity[+0x14]  = world_y
//
//   Entity_FindOrSpawn es llamado desde PacketHandler_0x13 y PacketHandler_0x1f.
//
// ── ENTITY_INIT (0x0045adc0) ──────────────────────────────────────────────────
//
//   void Entity_Init(byte* entity, uint entity_type):
//     // Función de 797 líneas, mayormente HashTable anti-tamper.
//     // Lógica real:
//
//     // Registra entity[+0x388] (PositionX) en HashTable
//     HashTable_GetIndex(entity + 0x388)
//     if not found: new node, add to table
//     entity[+0x388] = entity_type & 0xFF   // escribe type en low byte
//
//     // Registra entity[+0x38C] (PositionY) en HashTable
//     entity[+0x38C] = entity_type >> 8     // high byte del type
//
//   Propósito: el HashTable registra las entidades activas para tracking
//   anti-tamper. La lógica real es solo actualizar los dos campos de type.
//
// ── ENTITY_CLEARMESH (0x00449840) ─────────────────────────────────────────────
//
//   void Entity_ClearMesh(int param1, int param2, int param3):
//     // Libera recursos de malla 3D asociados a la entidad
//
//     if (param2 != 0 && entity[+0x184] != NULL):
//       count = entity[+0x180]              // número de sub-meshes
//       for i in 0..count-1:
//         Widget_Release(entity[+0x184][i * 0x15])  // release sub-mesh i
//       release(entity[+0x184])            // release pointer array
//       entity[+0x184] = NULL
//       entity[+0x180] = 0
//
//     if (param1 != 0):
//       ptr = entity + 500                  // offset 0x1F4
//       for i in 0..5:                      // 6 attach points
//         if ptr[i*6] != NULL:
//           Widget_Release(ptr[i*6])           // release attach mesh
//           ptr[i*6] = NULL
//
//     if (param3 != 0 && entity[+0x14] != NULL):
//       Widget_Release(entity[+0x14])          // release extra mesh
//       entity[+0x14] = NULL
//
//   entity[+0x180] (byte)  = sub-mesh count
//   entity[+0x184] (ptr[]) = array de punteros a sub-meshes
//   Stride del array de attach points: 6 dwords = 24 bytes
//
// ── MONSTER_LOADMODEL (0x005098c0) ───────────────────────────────────────────
//
//   void Monster_LoadModel(int monster_type):
//     // monster_type = 0..0x2C (44+ tipos documentados)
//     entity_def_idx = monster_type + 0x10E    // índice en ModelsBase
//     entity_def = ModelsBase + entity_def_idx * 0xBC
//
//     // Si ya cargado (anim_count > 0): skip
//     if (g_tex_ext_mode == 0 && entity_def[+0x24] > 0): skip
//
//     // Carga el archivo BMD del monstruo:
//     BMD_Load(entity_def_idx, "Data/Monster/", "Monster", monster_type + 1)
//       → path: "Data/Monster/Monster01.bmd" para monster_type=0
//       → path: "Data/Monster/Monster10.bmd" para monster_type=9
//       → Si < 10: format "Data/Monster/Monster0%d.bmd"
//       → Si >= 10: format "Data/Monster/Monster%d.bmd"
//
//     // Configura velocidades de animación base:
//     entity_def[anim_speed_table][0] = 0.25f   // idle
//     entity_def[anim_speed_table][1] = 0.20f   // walk
//     entity_def[anim_speed_table][2] = 0.34f   // run
//     entity_def[anim_speed_table][3] = 0.33f   // attack
//     entity_def[anim_speed_table][4] = 0.33f   // hurt
//     entity_def[anim_speed_table][5] = 0.50f   // die
//     entity_def[anim_speed_table][6] = 0.55f   // (extra)
//     entity_def[+0x60] = 1                      // loaded flag
//
//     // Ajustes de velocidad por tipo:
//     Si monster_type == 3: speeds *= 1.0f   // Skeleton: más rápido
//     Si monster_type == 5 || 0x19: speeds *= 0.7f  // Poison Bull: lento
//     Si monster_type == 0x25 || 0x2A: speeds *= 0.4f  // especiales
//
//     // Override de velocidad "run" (anim_speed[2]) por tipo:
//     case 2:   0x8B = 0.70f   // Bull Fighter
//     case 6:   0x8C = 0.60f   // Worm
//     case 8:   0x8C = 0.70f   // Skeleton Warrior
//     case 9:   0xCC = 1.20f   // Beast Master
//     case 10:  0x47 = 0.28f   // Lich
//     case 12,28: 0x4C = 0.30f // Poison Golem / similar
//     case 13:  0x47 = 0.28f
//     case 17,21: 0x80 = 0.50f
//     case 19:  0x60 = 0.60f
//     case 20:  0x66 = 0.40f
//     case 23:  0x30 = 0.19f
//     case 25:  0x1C = 0.11f
//     case 27:  0x31 = 0.20f
//     case 29:  0x1C = 0.14f
//     case 37,40: entity_def[+0x10] = 1   // flag especial (levitante?)
//
//     // Configura sound samples por tipo (LoadWaveFile):
//     LoadWaveFile(sound_id, &sound_data, 2, 1) — 5 sonidos por monstruo:
//       0xAA..0xAE  = monstruo tipo 0 (Goblin: idle/walk/attack/hurt/die)
//       0xAF..0xB3  = monstruo tipo 1 (Bull Fighter)
//       0xB4..0xB6,0xBF..0xC2 = tipo 2 (Worm)
//       ... (continúa para todos los 44 tipos)
//
//     // Configura índices de animación (Model_SetAnimationSlots):
//     Model_SetAnimationSlots(entity_def_idx, anim0, anim1, anim2, anim3, anim4)
//       → Asigna idle/walk/run/attack/hurt animation IDs al entity_def
//
//     // Establece max_anim_count en ModelsBase + offset para ese tipo
//
// ── BMD_LOAD (0x005060b0) ─────────────────────────────────────────────────────
//
//   void BMD_Load(int entity_def_idx, char* folder, char* base_name, int num):
//     // Construye path: "folder/base_name[0N].bmd"
//     if num == -1: path = "folder/base_name.bmd"
//     elif num < 10: path = "folder/base_name0%d.bmd"
//     else: path = "folder/base_name%d.bmd"
//
//     if (g_tex_ext_mode == 0):   // sin compresión
//       if entity_def[+0x22] > 0: skip  // ya cargado
//       BMD__Save(entity_def, folder, path_bmd)  // BMD_LoadFile
//     else:
//       BMD__Open(entity_def, folder, path_bmd)  // BMD_LoadCompressed
//
//   Directorio "Data/Monster/" contiene los modelos BMD de monstruos.
//   "Data/Player/" contiene modelos de personajes.
//   "Data/Item/" contiene modelos de ítems en suelo.
//
// ── BMD_LOADFILE (0x00442a60) ─────────────────────────────────────────────────
//
//   uint BMD_LoadFile(void* entity_def, char* folder, char* filename):
//     // Construye path = folder + filename
//     fp = fopen(path, "rb")
//     if (!fp): return 0
//
//     fseek(fp, 0, SEEK_END); fsize = ftell(fp); fseek(fp, 0, SEEK_SET)
//     buffer = new byte[fsize]
//     fread(buffer, 1, fsize, fp)
//     fclose(fp)
//
//     // Header (8 bytes):
//     entity_def[+0x28..+0x2C] = *(int*)(buffer + 0)  // vertex_count o version
//     entity_def[+0x2C..+0x30] = *(int*)(buffer + 4)  // face_count
//
//     // Datos de malla (variable):
//     // Escribe en entity_def + offset tablas de vértices, normales, UVs, huesos
//     // entity_def[+0x30] = ptr a data principal de la malla
//
//     delete buffer
//     return 1
//
//   BMD header signature: los primeros bytes identifican la versión del formato.
//   Formato "BMD" (Binary Model Data): propio de Webzen para Mu Online.
//
// ── ENTITY_SETFLAGS (0x0043bde0) ─────────────────────────────────────────────
//
//   void Entity_SetFlags(uint flags, float* entity):
//     // entity[+0x78] = status_flags (int, bitmap)
//     // Aplica efectos visuales + partículas según bits del flag
//
//     bit 0x01: entity[+0x78] |= 1    // generic flag A
//     bit 0x02: entity[+0x78] |= 2    // generic flag B
//     bit 0x04: entity[+0x78] |= 4    // generic flag C
//     bit 0x08: entity[+0x78] |= 8    // generic flag D
//
//     bit 0x10 (Poison buff):
//       Particle_StartLoop(0x47E, entity)
//       Particle_Spawn(0x47E, world_pos, ...)   // partícula de veneno
//       entity[+0x78] |= 0x10
//
//     bit 0x20 (Ice/freeze buff):
//       Si no ya activo (!(flags & 0x20)):
//         Particle_StartLoop(0xBE, entity)
//         Particle_Spawn(0xBE, world_pos, offset_z+0.01f, ...)  // hielo
//         Particle_Spawn(0xBE, world_pos, offset_z+0.01f, ...)  // doble
//       entity[+0x78] |= 0x20
//
//     bit 0x40 (Lightning buff):
//       Si no ya activo:
//         Particle_StartLoop(0x4FA, entity)
//         color = {1.0, 1.0, 1.0}
//         Particle_Spawn(0x4FA, world_pos, ...)  // rayo
//         PlayBuffer(0x68, entity, 0)          // UI event 0x68
//       entity[+0x78] |= 0x40
//
//     bit 0x80 (Fire buff):
//       Si no ya activo:
//         Particle_StartLoop(0x4FA, entity, mode=3)
//         Particle_Spawn(0x4FA, ...)             // fuego
//       entity[+0x78] |= 0x80
//
//     bit 0x100 (Skill shield buff):
//       Si no ya activo && entity_type != 0x145:
//         PlayBuffer(0x67, 0, 0)               // UI event 0x67
//         Particle_StartLoop(0x10A, entity, mode=0)
//         5× Particle_Spawn(0x10A, ...)          // escudo orbital
//       entity[+0x78] |= 0x100
//
//   Efecto IDs conocidos:
//     0x47E  = Poison cloud
//     0x4FA  = Electric / Fire spark
//     0x0BE  = Ice crystal
//     0x10A  = Shield orbit (5 partículas)
//     0x68   = UI event "electric hit"
//     0x67   = UI event "shield start"
//
// ── ENTITY_CLEARFLAG (0x0043c070) ─────────────────────────────────────────────
//
//   void Entity_ClearFlag(ushort flag, intptr_t entity):
//     // Quita bit del bitmap de status y detiene el efecto visual
//     // entity[+0x78] = status_flags (int)
//
//     flag 0x01: entity[+0x78] &= ~1
//     flag 0x02: entity[+0x78] &= ~2
//     flag 0x04: entity[+0x78] &= ~4
//     flag 0x08: entity[+0x78] &= ~8
//                Particle_StopLoop(0x10A, entity, mode=4)  // quita efecto 0x10A
//     flag 0x10: entity[+0x78] &= ~0x10
//                Particle_StopLoop(0x47E, entity)           // quita veneno
//     flag 0x40: entity[+0x78] &= ~0x40
//                Particle_StopLoop(0x4FA, entity, mode=0)   // quita rayo
//     flag 0x80: entity[+0x78] &= ~0x80
//                Particle_StopLoop(0x4FA, entity, mode=3)   // quita fuego
//     flag 0x100: entity[+0x78] &= ~0x100
//                Particle_StopLoop(0x10A, entity)            // quita escudo
//     flag 0x200: entity[+0x78] &= ~0x200
//
//   Llamado desde Net_Process opcode 0x07 (entity state clear).
//
// ── PACKETHANDLER_0X1F (0x0042a530) ───────────────────────────────────────────
//
//   void PacketHandler_0x1f(int pkt):
//     // "Entity list" packet — múltiples entidades en una respuesta
//     count = byte[4]
//     ptr = pkt + 0x0C
//
//     for i in 0..count-1:
//       entity_id = byte[-7]*256 + byte[-6] & 0x7FFF
//       is_mine   = entity_id >> 15      // bit 15 = entidad propia
//       move_type = byte[-5]
//       flags     = byte[-3..-2] (short)
//       angle_packed = byte[3]           // nibble high = dirección
//       grid_x    = byte[-1]
//       grid_y    = byte[0]
//
//       entity = Entity_FindOrSpawn(move_type, grid_x, grid_y, entity_id, 0)
//       Entity_SetFlags(flags, entity)
//
//       // facing angle:
//       entity[+0x24] = (float(angle_packed >> 4) - 1.0f) * 45.0f
//
//       entity[+0x1DC] = entity_id         // set network ID
//       entity[+0x21]  = 1                 // is_active = true
//       entity[+0x2EA] = angle_packed & 0xF // direction nibble
//
//       // Si direction > 5: entity[+0x1BE] = 1
//
//       // Copia nombre del monstruo:
//       memcpy(entity[+0x1C1], name_from_pkt, ...)
//       entity[+0x1CB] = 0   // null terminator
//
//       // Extra data (guild/clan mark?):
//       entity[+0x1C1..+0x1CA] = pkt_name[0..9]
//       entity[+0x1C5..+0x1C8] = *(int*)(pkt + 8)
//       entity[+0x1C9..+0x1CA] = *(short*)(pkt + 0xC)
//
//       // Copia nombre de entidad en DAT_07d4d580 (display buffer?)
//
//       stride = variable por move_type (aprox 0x11..0x16 bytes)
//       ptr += stride
//
//   Diferencia con PacketHandler_0x14 (opcode 0x14):
//     0x14 = spawn individual (Entity_FindById + DeleteCharacter)
//     0x1F = lista de entidades (Entity_FindOrSpawn multiple)
//
// ── STATUS FLAGS (entity[+0x78]) ─────────────────────────────────────────────
//
//   Bit  | Flag  | Nombre        | Visual effect
//   ─────┼───────┼───────────────┼─────────────────────────────────────────────
//   0    | 0x001 | flag_A        | (sin visual)
//   1    | 0x002 | flag_B        | (sin visual)
//   2    | 0x004 | flag_C        | (sin visual)
//   3    | 0x008 | flag_D        | Particle_StopLoop 0x10A modo 4
//   4    | 0x010 | poison        | Particle 0x47E (poison cloud)
//   5    | 0x020 | ice/freeze    | Particle 0x0BE (ice crystal ×2)
//   6    | 0x040 | lightning     | Particle 0x4FA modo 0 (lightning)
//   7    | 0x080 | fire          | Particle 0x4FA modo 3 (fire)
//   8    | 0x100 | skill_shield  | Particle 0x10A ×5 (orbital shield)
//   9    | 0x200 | flag_extra    | (sin visual conocido)
//
// ── ENTITY_DEF TABLE (ModelsBase) ──────────────────────────────────────────
//
//   Tabla de definiciones de entity types. Stride: 0xBC (188 bytes) por entry.
//   Base: ModelsBase
//   Index: entity_type → entry = ModelsBase + entity_type * 0xBC
//
//   Offsets en la entry (entity_def):
//     +0x22 (short) load_count        — cuántas veces fue cargado (skip si > 0)
//     +0x24 (short) anim_count        — número de animaciones cargadas
//     +0x26 (short) max_anim_id       — ID máximo de animación válida
//     +0x30 (ptr)   bmd_data_ptr      — puntero a datos BMD cargados en heap
//     +0x60 (byte)  loaded_flag       — 1 después de Monster_LoadModel
//     anim_speed_table[] — floats de velocidad por animación (stride 0x10)
//
//   Índices especiales:
//     0x10E = monstruo genérico (monster_type 0)
//     0x10E + N = monster_type N (para N = 0..0x2C)
//     0x186 = Player (personaje jugable)
//
// ── PIPELINE DE SPAWN DE MONSTRUO ────────────────────────────────────────────
//
//   Servidor envía opcode 0x1F (entity list) o 0x14 (entity spawn):
//
//   1. PacketHandler_0x1F / PacketHandler_0x14
//   2.   → Entity_FindOrSpawn(move_type, grid_x, grid_y, entity_id)
//   3.      → Monster_LoadModel(monster_type)       // carga .bmd si no cargado
//   4.         → BMD_Load("Data/Monster/", "Monster", N)
//   5.            → BMD_LoadFile(entity_def, folder, path)  // fopen + fread
//   6.      → Entity_FindByIdAndType(entity_id, entity_type)
//   7.         → Entity_ClearMesh() si reusando slot
//   8.         → Entity_Init(entity, entity_type)    // registra en HashTable
//   9.   → Entity_SetFlags(flags, entity)            // aplica buffs/efectos
//  10.   → entity[+0x1DC..1CB] = network data       // nombre, ID, dirección
//
//   Per-frame (ya documentado en Movement.cpp y Combat.cpp):
//   - PacketHandler_0x10 (0x10 = entity move path)
//   - PacketHandler_0x17 (0x17 = entity death)
//   - PacketHandler_0x12 (0x12 = entity attack)
//
// ── GLOBALS ───────────────────────────────────────────────────────────────────
//
//   CharactersClient  — entity array base (stride 0x394, max 400)
//   Hero  — local player entity ptr
//   ModelsBase  — entity_def table (stride 0xBC)
//   g_tex_ext_mode  — compressed_assets flag (0=plain, 1=compressed)
//   DAT_07d4d580  — name display buffer
//
// ── CROSS-REFERENCE ───────────────────────────────────────────────────────────
//
//   Entity_FindById         @ 0x0045ac80  — scan lineal por entity_id
//   Entity_FindByIdAndType  @ 0x0045bfa0  — find + spawn si no existe
//   Entity_FindOrSpawn      @ 0x0045ccf0  — dispatch por move_type (2891 líneas)
//   Entity_Init             @ 0x0045adc0  — registra en HashTable anti-tamper
//   Entity_ClearMesh        @ 0x00449840  — libera meshes del slot
//   Monster_LoadModel       @ 0x005098c0  — carga BMD + configura anim speeds
//   BMD_Load                @ 0x005060b0  — selecciona path y loader
//   BMD_LoadFile            @ 0x00442a60  — fopen + fread del .bmd
//   BMD_LoadCompressed      @ 0x004423e0  — versión comprimida (g_tex_ext_mode==1)
//   Monster_SetAnimIndices  @ 0x00509810  — asigna IDs de anim a entity_def
//   Entity_SetFlags         @ 0x0043bde0  — aplica buff/debuff visual
//   Entity_ClearFlag        @ 0x0043c070  — quita buff/debuff
//   PacketHandler_0x1F      @ 0x0042a530  — entity list spawn
//   PacketHandler_0x14      @ Net_Process opcode 0x14 (DeleteCharacter)
//   Particle_Spawn          @ 0x00460dc0  (ver Combat.cpp)
//   Particle_StartLoop      @ 0x0046fe00  (ver Particle_Render.cpp)
//   Particle_StopLoop       @ 0x00460d20


// IDA: CreateMonster (0x0045CCF0).
// La definición vanilla carga el modelo y configura escala, equipo y flags.
// Los casos con joints, altura o escala calculada usan inicializadores específicos.
// El catálogo conserva prioridad de modelo/escala; getMonsterName resuelve el nombre.
// Se mantienen el ajuste por mundo y las marcas finales de tipo, clase de entidad y HeroIndex.
extern "C++" {
extern void __cdecl OpenNpc(int Type);
}

// IDA: CreateCharacter (0x0045BFA0)
// CreateCharacter — finds/allocates an entity slot for Key, returns pointer.
// 1) scan first 400 slots for matching key at +476 → reuse slot
// 2) else find first inactive slot (active flag at +0 == 0) → init it
// Devuelve la dirección completa dentro de CharactersClient (CharactersClient).
CHARACTER* __cdecl CreateCharacter(int Key, int Type, unsigned char PosX,
                                   unsigned char PosY, float Rotation)
{
    BYTE* c = reinterpret_cast<BYTE*>(CharactersClient);
    for (int i = 0; i < 400; ++i) {
        if (*(unsigned char*)c != 0 && *(short*)&((CHARACTER*)(uintptr_t)(c))->Key == (short)Key) {
            CreateCharacterPointer((unsigned char*)c, Type, PosX, PosY, Rotation);
            return AsCharacter(c);
        }
        c += CHARACTER_STRIDE;
    }
    // search again for an inactive slot
    int v7 = 0;
    BYTE* i = reinterpret_cast<BYTE*>(CharactersClient);
    while (*(unsigned char*)i != 0) {
        if (++v7 >= 400) {
            // all slots occupied — return sentinel slot at end (matches IDA)
            return AsCharacter(CharactersClient + 400 * CHARACTER_STRIDE);
        }
        i += CHARACTER_STRIDE;
    }
    // La limpieza recibe la identidad nativa; los pools se migran por separado.
    DeleteCloth(AsCharacter(i), AsObject(i), nullptr);  // DeleteCloth
    CreateCharacterPointer((unsigned char*)i, Type, PosX, PosY, Rotation);
    *(short*)&((CHARACTER*)(uintptr_t)(i))->Key = (short)Key;
    return AsCharacter(i);
}

// Adaptador usado por las definiciones de monstruos; conserva la dirección.
static inline CHARACTER* CreateChar5(int Key, int Type, int PosX, int PosY)
{
    return CreateCharacter(Key, Type, (unsigned char)PosX, (unsigned char)PosY, 0.0f);
}


namespace pc_m0_1 {
// IDA: CreateMonster (0x0045CCF0). Los campos ausentes conservan lo que dejó CreateCharacter.
constexpr int KeepSpawnValue = -32768;
using SpawnInitializer = void (*)(CHARACTER*);
enum class SpawnLoader { None, Monster, Npc };

struct MonsterDefinition {
    int Model = 270;
    SpawnLoader Loader = SpawnLoader::Monster;
    int Resource = 0;
    int ExtraResource = -1;
    float Scale = 0.0f;
    int Right = -1, Left = -1;
    int RightLevel = -1, LeftLevel = -1, RightExcellent = -1;
    int BlendMesh = KeepSpawnValue;
    float BlendLight = -1.0f;
    int Subtype = -1, HiddenMesh = KeepSpawnValue;
    int State446 = -1, Flag766 = -1;
    SpawnInitializer Initialize = nullptr;

    constexpr MonsterDefinition() = default;
    constexpr MonsterDefinition(int model, SpawnLoader loader, int resource = 0)
        : Model(model), Loader(loader), Resource(resource) {}
    constexpr MonsterDefinition& WithScale(float value) { Scale = value; return *this; }
    constexpr MonsterDefinition& WithRight(int model, int level = -1, int excellent = -1) {
        Right = model; RightLevel = level; RightExcellent = excellent; return *this;
    }
    constexpr MonsterDefinition& WithLeft(int model, int level = -1) {
        Left = model; LeftLevel = level; return *this;
    }
    constexpr MonsterDefinition& WithBlend(int mesh, float light = -1.0f) {
        BlendMesh = mesh; BlendLight = light; return *this;
    }
    constexpr MonsterDefinition& WithSubtype(int value) { Subtype = value; return *this; }
    constexpr MonsterDefinition& WithHiddenMesh(int value) { HiddenMesh = value; return *this; }
    constexpr MonsterDefinition& WithState446(int value) { State446 = value; return *this; }
    constexpr MonsterDefinition& WithFlag766(int value) { Flag766 = value; return *this; }
    constexpr MonsterDefinition& WithExtraResource(int value) { ExtraResource = value; return *this; }
    constexpr MonsterDefinition& WithInitializer(SpawnInitializer value) { Initialize = value; return *this; }
};

// IDA: CreateMonster (0x0045CCF0), monstruos que crean el par de joints 1258.
void InitializeMonsterJoints(CHARACTER* character)
{
    BYTE* c = reinterpret_cast<BYTE*>(character);
    // El owner del joint aún es de 32 bits; su layout queda para B2.
    Joint_Create(1258, (float*)(c + 16), (float*)(c + 16), (float*)(c + 28), 2, (intptr_t)c, 30.0f, -1, 0);
    Joint_Create(1258, (float*)(c + 16), (float*)(c + 16), (float*)(c + 28), 3, (intptr_t)c, 30.0f, -1, 0);
}

// IDA: CreateMonster (0x0045CCF0), configuración especial del tipo 8.
void InitializeMonster8(CHARACTER* character)
{
    BYTE* c = reinterpret_cast<BYTE*>(character);
    *(unsigned int*)(c + 120) = 1;
}

// IDA: CreateMonster (0x0045CCF0), configuración especial del tipo 11.
void InitializeMonster11(CHARACTER* character)
{
    BYTE* c = reinterpret_cast<BYTE*>(character);
    *(unsigned int *)&AsCharacter(c)->Object.AlphaTarget = 1053609165;
    AsCharacter(c)->MoveSpeed = 15;
}

// IDA: CreateMonster (0x0045CCF0), configuración especial del tipo 25.
void InitializeMonster25(CHARACTER* character)
{
    BYTE* c = reinterpret_cast<BYTE*>(character);
    AsCharacter(c)->Object.LightEnable = 0;
}

// IDA: CreateMonster (0x0045CCF0), configuración especial del tipo 34.
void InitializeMonster34(CHARACTER* character)
{
    BYTE* c = reinterpret_cast<BYTE*>(character);
    *(unsigned short *)&AsCharacter(c)->BodyPart[1].Type = MODEL_HELM + 3;
    *(unsigned short *)&AsCharacter(c)->BodyPart[2].Type = MODEL_ARMOR + 3;
    *(unsigned short *)&AsCharacter(c)->BodyPart[3].Type = MODEL_PANTS + 3;
    *(unsigned short *)&AsCharacter(c)->BodyPart[4].Type = MODEL_GLOVES + 3;
    *(unsigned short *)&AsCharacter(c)->BodyPart[5].Type = MODEL_BOOTS + 3;
    AsCharacter(c)->BodyPart[1].Level = 9;
    AsCharacter(c)->BodyPart[2].Level = 9;
    AsCharacter(c)->BodyPart[3].Level = 9;
    AsCharacter(c)->BodyPart[4].Level = 9;
    AsCharacter(c)->BodyPart[5].Level = 9;
    AsCharacter(c)->PK = 6;
    SetCharacterScale(AsCharacter(c));
    if (gMapManager.GetCurrentMap() == 9) {
        *(unsigned int *)&AsCharacter(c)->Object.Scale = 1067869798;
    }
}

// IDA: CreateMonster (0x0045CCF0), configuración especial del tipo 42.
void InitializeMonster42(CHARACTER* character)
{
    BYTE* c = reinterpret_cast<BYTE*>(character);
    *(unsigned int *)&AsCharacter(c)->Object.BoundingBoxMax[0] = 1128792064;
    *(unsigned int *)&AsCharacter(c)->Object.BoundingBoxMax[1] = 1125515264;
    *(unsigned int *)&AsCharacter(c)->Object.BoundingBoxMax[2] = 1133248512;
}

// IDA: CreateMonster (0x0045CCF0), configuración especial del tipo 73.
void InitializeMonster73(CHARACTER* character)
{
    BYTE* c = reinterpret_cast<BYTE*>(character);
    auto* meshes = reinterpret_cast<ClothModelMesh*>(
        AsModel(ModelsBase + BMD_STRIDE * AsCharacter(c)->Object.Type)->Meshs);
    if (meshes) {
        meshes[0].Unknown0[0] = 1;
        meshes[1].Unknown0[0] = 0;
        meshes[2].Unknown0[0] = 0;
        meshes[3].Unknown0[0] = 1;
        meshes[4].Unknown0[0] = 1;
    }
}

// IDA: CreateMonster (0x0045CCF0), configuración especial del tipo 77.
void InitializeMonster77(CHARACTER* character)
{
    BYTE* c = reinterpret_cast<BYTE*>(character);
    *(unsigned char*)(uintptr_t)(ModelsBase + BMD_STRIDE * 325 + 0x88 + BMD_FIELD_SHIFT) = 0;
}

// IDA: CreateMonster (0x0045CCF0), configuración especial del tipo 88.
void InitializeMonster88(CHARACTER* character)
{
    BYTE* c = reinterpret_cast<BYTE*>(character);
    if ((gMapManager.GetCurrentMap() - 9) / 3) {
        AsCharacter(c)->Weapon[0].Level = 0;
    } else {
        AsCharacter(c)->Weapon[0].Level = 8;
    }
}

// IDA: CreateMonster (0x0045CCF0), configuración especial del tipo 131.
void InitializeMonster131(CHARACTER* character)
{
    BYTE* c = reinterpret_cast<BYTE*>(character);
    AsCharacter(c)->Object.EnableShadow = 0;
}

// IDA: CreateMonster (0x0045CCF0), configuración especial del tipo 230.
void InitializeMonster230(CHARACTER* character)
{
    BYTE* c = reinterpret_cast<BYTE*>(character);
    *(unsigned short *)&AsCharacter(c)->BodyPart[1].Type = 360;
    *(unsigned short *)&AsCharacter(c)->BodyPart[2].Type = 363;
    *(unsigned short *)&AsCharacter(c)->BodyPart[4].Type = 365;
    *(unsigned short *)&AsCharacter(c)->BodyPart[5].Type = 366;
}

// IDA: CreateMonster (0x0045CCF0), configuración especial del tipo 232.
void InitializeMonster232(CHARACTER* character)
{
    BYTE* c = reinterpret_cast<BYTE*>(character);
    AsCharacter(c)->Object.Kind = 4;
}

// IDA: CreateMonster (0x0045CCF0), configuración especial del tipo 234.
void InitializeMonster234(CHARACTER* character)
{
    BYTE* c = reinterpret_cast<BYTE*>(character);
    AsCharacter(c)->Object.Kind = 4;
    SetAction(AsObject(c), 0);
}

// IDA: CreateMonster (0x0045CCF0), configuración especial del tipo 242.
void InitializeMonster242(CHARACTER* character)
{
    BYTE* c = reinterpret_cast<BYTE*>(character);
    float v13 = AsCharacter(c)->Object.Position[0];
    float v14 = AsCharacter(c)->Object.Position[1];
    AsCharacter(c)->Object.Position[2] = RequestTerrainHeight(v13, v14) + 140.0f;
}

// IDA: CreateMonster (0x0045CCF0), configuración especial del tipo 247.
void InitializeMonster247(CHARACTER* character)
{
    BYTE* c = reinterpret_cast<BYTE*>(character);
    *(unsigned short *)&AsCharacter(c)->BodyPart[1].Type = MODEL_HELM + 9;
    *(unsigned short *)&AsCharacter(c)->BodyPart[2].Type = MODEL_ARMOR + 9;
    *(unsigned short *)&AsCharacter(c)->BodyPart[3].Type = MODEL_PANTS + 9;
    *(unsigned short *)&AsCharacter(c)->BodyPart[4].Type = MODEL_GLOVES + 9;
    *(unsigned short *)&AsCharacter(c)->BodyPart[5].Type = MODEL_BOOTS + 9;
    SetCharacterScale(AsCharacter(c));
}

// IDA: CreateMonster (0x0045CCF0), configuración especial del tipo 248.
void InitializeMonster248(CHARACTER* character)
{
    BYTE* c = reinterpret_cast<BYTE*>(character);
    *(unsigned short *)&AsCharacter(c)->BodyPart[1].Type = 361;
    *(unsigned short *)&AsCharacter(c)->BodyPart[2].Type = 363;
    *(unsigned short *)&AsCharacter(c)->BodyPart[4].Type = 365;
    *(unsigned short *)&AsCharacter(c)->BodyPart[5].Type = 367;
}

// IDA: CreateMonster (0x0045CCF0), configuración especial del tipo 250.
void InitializeMonster250(CHARACTER* character)
{
    BYTE* c = reinterpret_cast<BYTE*>(character);
    *(unsigned short *)&AsCharacter(c)->BodyPart[1].Type = 360;
    *(unsigned short *)&AsCharacter(c)->BodyPart[2].Type = 362;
    *(unsigned short *)&AsCharacter(c)->BodyPart[4].Type = 364;
    *(unsigned short *)&AsCharacter(c)->BodyPart[5].Type = 366;
}

// IDA: CreateMonster (0x0045CCF0), configuración especial del tipo 253.
void InitializeMonster253(CHARACTER* character)
{
    BYTE* c = reinterpret_cast<BYTE*>(character);
    *(unsigned short *)&AsCharacter(c)->BodyPart[1].Type = 368;
    *(unsigned short *)&AsCharacter(c)->BodyPart[2].Type = 370;
    *(unsigned short *)&AsCharacter(c)->BodyPart[3].Type = 372;
}

// IDA: CreateMonster (0x0045CCF0), configuración especial del tipo 255.
void InitializeMonster255(CHARACTER* character)
{
    BYTE* c = reinterpret_cast<BYTE*>(character);
    *(unsigned short *)&AsCharacter(c)->BodyPart[1].Type = 351;
    *(unsigned short *)&AsCharacter(c)->BodyPart[2].Type = 353;
    *(unsigned short *)&AsCharacter(c)->BodyPart[3].Type = 355;
    *(unsigned short *)&AsCharacter(c)->BodyPart[5].Type = 359;
}

// Tabla indexada por tipo vanilla; los huecos y los tipos extendidos sin modelo propio
// conservan el caso default. El nombre sigue saliendo de getMonsterName/MonsterScript,
// sin reintroducir los strings fijos omitidos por el port. Los inicializadores se ejecutan después de los datos comunes.
constexpr std::array<MonsterDefinition, 256> MakeMonsterDefinitions()
{
    std::array<MonsterDefinition, 256> definitions{};
    definitions[0] = MonsterDefinition(270, SpawnLoader::Monster, 0).WithScale(0.8f).WithRight(MODEL_AXE + 6).WithHiddenMesh(0);
    definitions[1] = MonsterDefinition(271, SpawnLoader::Monster, 1).WithScale(0.85f).WithRight(MODEL_SWORD + 4).WithHiddenMesh(0);
    definitions[2] = MonsterDefinition(272, SpawnLoader::Monster, 2).WithScale(0.5f);
    definitions[3] = MonsterDefinition(279, SpawnLoader::Monster, 9).WithScale(0.4f);
    definitions[4] = MonsterDefinition(270, SpawnLoader::Monster, 0).WithScale(1.15f).WithRight(MODEL_SPEAR + 7).WithState446(1);
    definitions[5] = MonsterDefinition(271, SpawnLoader::Monster, 1)
        .WithScale(1.1f)
        .WithRight(MODEL_SWORD + 7)
        .WithLeft(MODEL_SHIELD + 9)
        .WithHiddenMesh(1)
        .WithState446(1);
    definitions[6] = MonsterDefinition(274, SpawnLoader::Monster, 4).WithScale(0.85f).WithRight(MODEL_STAFF + 2);
    definitions[7] = MonsterDefinition(275, SpawnLoader::Monster, 5).WithScale(1.6f).WithRight(MODEL_AXE + 2).WithLeft(MODEL_AXE + 2);
    definitions[8] = MonsterDefinition(270, SpawnLoader::Monster, 0)
        .WithScale(1.0f)
        .WithRight(MODEL_SPEAR + 8)
        .WithState446(2)
        .WithInitializer(InitializeMonster8);
    definitions[9] = MonsterDefinition(274, SpawnLoader::Monster, 4).WithScale(1.1f).WithRight(MODEL_STAFF + 3).WithState446(1);
    definitions[10] = MonsterDefinition(273, SpawnLoader::Monster, 3).WithScale(0.8f).WithRight(MODEL_SWORD + 13).WithState446(1);
    definitions[11] = MonsterDefinition(277, SpawnLoader::Monster, 7).WithFlag766(1).WithInitializer(InitializeMonster11);
    definitions[12] = MonsterDefinition(276, SpawnLoader::Monster, 6).WithScale(0.6f);
    definitions[13] = MonsterDefinition(278, SpawnLoader::Monster, 8).WithScale(1.1f).WithRight(MODEL_STAFF + 2);
    definitions[14] = MonsterDefinition(390, SpawnLoader::None)
        .WithScale(0.95f)
        .WithRight(MODEL_SWORD + 6)
        .WithLeft(MODEL_SHIELD + 4)
        .WithSubtype(206)
        .WithFlag766(1);
    definitions[15] = MonsterDefinition(390, SpawnLoader::None)
        .WithScale(1.1f)
        .WithLeft(MODEL_BOW + 2)
        .WithSubtype(207)
        .WithState446(1)
        .WithFlag766(1);
    definitions[16] = MonsterDefinition(390, SpawnLoader::None)
        .WithScale(1.2f)
        .WithRight(MODEL_AXE + 3)
        .WithLeft(MODEL_SHIELD + 6)
        .WithSubtype(208)
        .WithState446(1)
        .WithFlag766(1);
    definitions[17] = MonsterDefinition(280, SpawnLoader::Monster, 10).WithRight(MODEL_AXE + 8);
    definitions[18] = MonsterDefinition(281, SpawnLoader::Monster, 11).WithScale(1.5f).WithRight(MODEL_STAFF + 4).WithBlend(1, 1.0f);
    definitions[19] = MonsterDefinition(282, SpawnLoader::Monster, 12).WithScale(1.1f);
    definitions[20] = MonsterDefinition(283, SpawnLoader::Monster, 13).WithScale(1.4f);
    definitions[21] = MonsterDefinition(284, SpawnLoader::Monster, 14).WithScale(0.95f);
    definitions[22] = MonsterDefinition(285, SpawnLoader::Monster, 15).WithBlend(0, 1.0f);
    definitions[23] = MonsterDefinition(286, SpawnLoader::Monster, 16).WithScale(1.15f).WithRight(MODEL_AXE + 7).WithLeft(MODEL_SHIELD + 10);
    definitions[24] = MonsterDefinition(287, SpawnLoader::Monster, 17);
    definitions[25] = MonsterDefinition(288, SpawnLoader::Monster, 18)
        .WithScale(1.1f)
        .WithRight(MODEL_STAFF + 1)
        .WithBlend(2, 1.0f)
        .WithState446(3)
        .WithInitializer(InitializeMonster25);
    definitions[26] = MonsterDefinition(289, SpawnLoader::Monster, 19).WithScale(0.8f).WithRight(MODEL_AXE);
    definitions[27] = MonsterDefinition(290, SpawnLoader::Monster, 20).WithScale(1.1f);
    definitions[28] = MonsterDefinition(291, SpawnLoader::Monster, 21).WithScale(0.8f).WithRight(MODEL_SPEAR + 1).WithBlend(1);
    definitions[29] = MonsterDefinition(292, SpawnLoader::Monster, 22).WithScale(0.95f).WithRight(MODEL_BOW + 10);
    definitions[30] = MonsterDefinition(293, SpawnLoader::Monster, 23).WithScale(0.75f);
    definitions[31] = MonsterDefinition(294, SpawnLoader::Monster, 24).WithScale(1.3f).WithRight(MODEL_SWORD + 8).WithLeft(MODEL_SWORD + 8);
    definitions[32] = MonsterDefinition(295, SpawnLoader::Monster, 25);
    definitions[33] = MonsterDefinition(289, SpawnLoader::Monster, 19)
        .WithScale(1.2f)
        .WithRight(MODEL_MACE + 1)
        .WithLeft(MODEL_SHIELD + 1)
        .WithState446(1);
    definitions[34] = MonsterDefinition(390, SpawnLoader::None)
        .WithRight(MODEL_STAFF + 5)
        .WithLeft(MODEL_SHIELD + 14)
        .WithInitializer(InitializeMonster34);
    definitions[35] = MonsterDefinition(281, SpawnLoader::Monster, 11)
        .WithScale(1.3f)
        .WithRight(MODEL_AXE + 8)
        .WithLeft(MODEL_AXE + 8)
        .WithBlend(1, 1.0f)
        .WithState446(2);
    definitions[36] = MonsterDefinition(298, SpawnLoader::Monster, 28).WithScale(1.2f);
    definitions[37] = MonsterDefinition(296, SpawnLoader::Monster, 26).WithScale(1.1f);
    definitions[38] = MonsterDefinition(297, SpawnLoader::Monster, 27).WithScale(1.6f).WithRight(MODEL_SPEAR + 9, 9);
    definitions[39] = MonsterDefinition(298, SpawnLoader::Monster, 28).WithScale(1.2f).WithState446(1);
    definitions[40] = MonsterDefinition(299, SpawnLoader::Monster, 29).WithScale(1.3f).WithRight(MODEL_SWORD + 14);
    definitions[41] = MonsterDefinition(300, SpawnLoader::Monster, 30).WithScale(1.1f).WithRight(MODEL_MACE + 3);
    definitions[42] = MonsterDefinition(301, SpawnLoader::Monster, 31).WithScale(1.3f).WithInitializer(InitializeMonster42);
    definitions[43] = MonsterDefinition(272, SpawnLoader::Monster, 2).WithScale(0.7f);
    definitions[44] = MonsterDefinition(301, SpawnLoader::Monster, 31).WithScale(0.9f);
    definitions[45] = MonsterDefinition(303, SpawnLoader::Monster, 33).WithScale(0.6f);
    definitions[46] = MonsterDefinition(304, SpawnLoader::Monster, 34).WithScale(1.0f);
    definitions[47] = MonsterDefinition(305, SpawnLoader::Monster, 35).WithScale(1.1f).WithRight(MODEL_BOW + 13).WithBlend(0, 1.0f);
    definitions[48] = MonsterDefinition(306, SpawnLoader::Monster, 36).WithScale(1.4f).WithRight(MODEL_STAFF + 6);
    definitions[49] = MonsterDefinition(307, SpawnLoader::Monster, 37).WithScale(1.0f).WithBlend(5, 0.0f);
    definitions[50] = MonsterDefinition(308, SpawnLoader::Monster, 38).WithScale(1.8f);
    definitions[51] = MonsterDefinition(303, SpawnLoader::Monster, 33).WithScale(1.0f).WithState446(1);
    definitions[52] = MonsterDefinition(305, SpawnLoader::Monster, 35).WithScale(1.4f).WithRight(MODEL_BOW + 13);
    definitions[53] = MonsterDefinition(309, SpawnLoader::Monster, 39)
        .WithScale(1.8f)
        .WithBlend(2, 1.0f)
        .WithInitializer(InitializeMonsterJoints);
    definitions[54] = MonsterDefinition(310, SpawnLoader::Monster, 40).WithScale(1.1f).WithLeft(MODEL_BOW + 14);
    definitions[55] = MonsterDefinition(390, SpawnLoader::None)
        .WithScale(1.4f)
        .WithRight(MODEL_SPEAR + 9)
        .WithSubtype(206)
        .WithState446(1)
        .WithFlag766(1);
    definitions[56] = MonsterDefinition(390, SpawnLoader::None).WithScale(0.8f).WithRight(MODEL_SPEAR + 8).WithSubtype(206).WithFlag766(1);
    definitions[57] = MonsterDefinition(311, SpawnLoader::Monster, 41)
        .WithScale(1.4f)
        .WithRight(MODEL_BOW + 14)
        .WithInitializer(InitializeMonsterJoints);
    definitions[58] = MonsterDefinition(312, SpawnLoader::Monster, 42)
        .WithScale(1.8f)
        .WithRight(MODEL_SWORD + 16)
        .WithBlend(2, 1.0f)
        .WithInitializer(InitializeMonsterJoints);
    definitions[59] = MonsterDefinition(312, SpawnLoader::Monster, 42)
        .WithScale(2.1f)
        .WithRight(MODEL_STAFF + 8)
        .WithBlend(2, 1.0f)
        .WithSubtype(1)
        .WithInitializer(InitializeMonsterJoints);
    definitions[60] = MonsterDefinition(313, SpawnLoader::Monster, 43).WithScale(2.2f).WithInitializer(InitializeMonsterJoints);
    definitions[61] = MonsterDefinition(314, SpawnLoader::Monster, 44).WithScale(1.5f).WithInitializer(InitializeMonsterJoints);
    definitions[62] = MonsterDefinition(315, SpawnLoader::Monster, 45).WithScale(1.5f).WithInitializer(InitializeMonsterJoints);
    definitions[63] = MonsterDefinition(314, SpawnLoader::Monster, 44)
        .WithScale(1.9f)
        .WithBlend(-2, 1.0f)
        .WithInitializer(InitializeMonsterJoints);
    definitions[64] = MonsterDefinition(316, SpawnLoader::Monster, 46).WithScale(1.2f).WithLeft(MODEL_BOW + 3, 3);
    definitions[65] = MonsterDefinition(317, SpawnLoader::Monster, 47).WithScale(1.3f);
    definitions[66] = MonsterDefinition(318, SpawnLoader::Monster, 48).WithScale(1.7f);
    definitions[67] = MonsterDefinition(297, SpawnLoader::Monster, 27).WithScale(1.6f).WithRight(MODEL_SPEAR + 9, 9);
    definitions[68] = MonsterDefinition(319, SpawnLoader::Monster, 49).WithScale(1.4f);
    definitions[69] = MonsterDefinition(320, SpawnLoader::Monster, 50).WithScale(1.0f).WithBlend(0);
    definitions[70] = MonsterDefinition(321, SpawnLoader::Monster, 51).WithScale(1.3f).WithBlend(-2, 1.0f);
    definitions[71] = MonsterDefinition(322, SpawnLoader::Monster, 52)
        .WithScale(1.1f)
        .WithRight(MODEL_SWORD + 18, 5)
        .WithLeft(MODEL_SHIELD + 14, 0)
        .WithBlend(1, 1.0f);
    definitions[72] = MonsterDefinition(323, SpawnLoader::Monster, 53).WithScale(1.45f).WithRight(MODEL_SWORD + 17, 5);
    definitions[73] = MonsterDefinition(324, SpawnLoader::Monster, 54).WithScale(0.8f).WithInitializer(InitializeMonster73);
    definitions[74] = MonsterDefinition(322, SpawnLoader::Monster, 52)
        .WithScale(1.3f)
        .WithRight(MODEL_SWORD + 18, 9)
        .WithLeft(MODEL_SHIELD + 14, 9)
        .WithBlend(1, 1.0f);
    definitions[75] = MonsterDefinition(324, SpawnLoader::Monster, 54).WithScale(1.0f).WithInitializer(InitializeMonster73);
    definitions[77] = MonsterDefinition(325, SpawnLoader::Monster, 55)
        .WithExtraResource(56)
        .WithScale(1.0f)
        .WithInitializer(InitializeMonster77);
    definitions[78] = MonsterDefinition(289, SpawnLoader::Monster, 19).WithScale(0.8f).WithRight(MODEL_AXE, 9);
    definitions[79] = MonsterDefinition(301, SpawnLoader::Monster, 31).WithScale(0.9f);
    definitions[80] = MonsterDefinition(306, SpawnLoader::Monster, 36).WithScale(1.4f).WithRight(MODEL_STAFF + 7, -1, 63);
    definitions[81] = MonsterDefinition(304, SpawnLoader::Monster, 34).WithScale(1.0f);
    definitions[82] = MonsterDefinition(312, SpawnLoader::Monster, 42)
        .WithScale(1.8f)
        .WithRight(MODEL_SWORD + 16, -1, 63)
        .WithBlend(2, 1.0f)
        .WithInitializer(InitializeMonsterJoints);
    definitions[83] = MonsterDefinition(311, SpawnLoader::Monster, 41)
        .WithScale(1.4f)
        .WithRight(MODEL_BOW + 14, -1, 63)
        .WithInitializer(InitializeMonsterJoints);
    definitions[84] = MonsterDefinition(317, SpawnLoader::Monster, 47).WithScale(1.1f);
    definitions[85] = MonsterDefinition(316, SpawnLoader::Monster, 46).WithScale(1.1f).WithLeft(MODEL_BOW + 3, 1);
    definitions[86] = MonsterDefinition(329, SpawnLoader::Monster, 59).WithScale(1.0f).WithRight(MODEL_AXE + 8, 0).WithLeft(MODEL_AXE + 8, 0);
    definitions[87] = MonsterDefinition(328, SpawnLoader::Monster, 58).WithScale(0.8f);
    definitions[88] = MonsterDefinition(327, SpawnLoader::Monster, 57)
        .WithScale(1.19f)
        .WithRight(MODEL_MACE + 6)
        .WithInitializer(InitializeMonster88);
    definitions[89] = MonsterDefinition(332, SpawnLoader::Monster, 62).WithScale(1.2f).WithRight(MODEL_STAFF, 11);
    definitions[90] = MonsterDefinition(317, SpawnLoader::Monster, 47).WithScale(1.1f);
    definitions[91] = MonsterDefinition(316, SpawnLoader::Monster, 46).WithScale(1.1f).WithLeft(MODEL_BOW + 3, 1);
    definitions[92] = MonsterDefinition(329, SpawnLoader::Monster, 59).WithScale(1.0f).WithRight(MODEL_AXE + 8, 0).WithLeft(MODEL_AXE + 8, 0);
    definitions[93] = MonsterDefinition(328, SpawnLoader::Monster, 58).WithScale(0.8f);
    definitions[94] = MonsterDefinition(327, SpawnLoader::Monster, 57)
        .WithScale(1.19f)
        .WithRight(MODEL_MACE + 6)
        .WithInitializer(InitializeMonster88);
    definitions[95] = MonsterDefinition(332, SpawnLoader::Monster, 62).WithScale(1.2f).WithRight(MODEL_STAFF, 11);
    definitions[96] = MonsterDefinition(317, SpawnLoader::Monster, 47).WithScale(1.1f);
    definitions[97] = MonsterDefinition(316, SpawnLoader::Monster, 46).WithScale(1.1f).WithLeft(MODEL_BOW + 3, 1);
    definitions[98] = MonsterDefinition(329, SpawnLoader::Monster, 59).WithScale(1.0f).WithRight(MODEL_AXE + 8, 0).WithLeft(MODEL_AXE + 8, 0);
    definitions[99] = MonsterDefinition(328, SpawnLoader::Monster, 58).WithScale(0.8f);
    definitions[100] = MonsterDefinition(39, SpawnLoader::None);
    definitions[101] = MonsterDefinition(40, SpawnLoader::None);
    definitions[102] = MonsterDefinition(51, SpawnLoader::None);
    definitions[103] = MonsterDefinition(25, SpawnLoader::None);
    definitions[111] = MonsterDefinition(327, SpawnLoader::Monster, 57)
        .WithScale(1.19f)
        .WithRight(MODEL_MACE + 6)
        .WithInitializer(InitializeMonster88);
    definitions[112] = MonsterDefinition(332, SpawnLoader::Monster, 62).WithScale(1.2f).WithRight(MODEL_STAFF, 11);
    definitions[113] = MonsterDefinition(317, SpawnLoader::Monster, 47).WithScale(1.1f);
    definitions[114] = MonsterDefinition(316, SpawnLoader::Monster, 46).WithScale(1.1f).WithLeft(MODEL_BOW + 3, 1);
    definitions[115] = MonsterDefinition(329, SpawnLoader::Monster, 59).WithScale(1.0f).WithRight(MODEL_AXE + 8, 0).WithLeft(MODEL_AXE + 8, 0);
    definitions[116] = MonsterDefinition(328, SpawnLoader::Monster, 58).WithScale(0.8f);
    definitions[117] = MonsterDefinition(327, SpawnLoader::Monster, 57)
        .WithScale(1.19f)
        .WithRight(MODEL_MACE + 6)
        .WithInitializer(InitializeMonster88);
    definitions[118] = MonsterDefinition(332, SpawnLoader::Monster, 62).WithScale(1.2f).WithRight(MODEL_STAFF, 11);
    definitions[119] = MonsterDefinition(317, SpawnLoader::Monster, 47).WithScale(1.1f);
    definitions[120] = MonsterDefinition(316, SpawnLoader::Monster, 46).WithScale(1.1f).WithLeft(MODEL_BOW + 3, 1);
    definitions[121] = MonsterDefinition(329, SpawnLoader::Monster, 59).WithScale(1.0f).WithRight(MODEL_AXE + 8, 0).WithLeft(MODEL_AXE + 8, 0);
    definitions[122] = MonsterDefinition(328, SpawnLoader::Monster, 58).WithScale(0.8f);
    definitions[123] = MonsterDefinition(327, SpawnLoader::Monster, 57)
        .WithScale(1.19f)
        .WithRight(MODEL_MACE + 6)
        .WithInitializer(InitializeMonster88);
    definitions[124] = MonsterDefinition(332, SpawnLoader::Monster, 62).WithScale(1.2f).WithRight(MODEL_STAFF, 11);
    definitions[125] = MonsterDefinition(317, SpawnLoader::Monster, 47).WithScale(1.1f);
    definitions[126] = MonsterDefinition(316, SpawnLoader::Monster, 46).WithScale(1.1f).WithLeft(MODEL_BOW + 3, 1);
    definitions[127] = MonsterDefinition(329, SpawnLoader::Monster, 59).WithScale(1.0f).WithRight(MODEL_AXE + 8, 0).WithLeft(MODEL_AXE + 8, 0);
    definitions[128] = MonsterDefinition(328, SpawnLoader::Monster, 58).WithScale(0.8f);
    definitions[129] = MonsterDefinition(327, SpawnLoader::Monster, 57)
        .WithScale(1.19f)
        .WithRight(MODEL_MACE + 6)
        .WithInitializer(InitializeMonster88);
    definitions[130] = MonsterDefinition(332, SpawnLoader::Monster, 62).WithScale(1.2f).WithRight(MODEL_STAFF, 11);
    definitions[131] = MonsterDefinition(331, SpawnLoader::Monster, 61).WithScale(0.8f).WithInitializer(InitializeMonster131);
    definitions[132] = MonsterDefinition(330, SpawnLoader::Monster, 60).WithScale(0.8f).WithInitializer(InitializeMonster131);
    definitions[133] = MonsterDefinition(330, SpawnLoader::Monster, 60).WithScale(0.8f).WithInitializer(InitializeMonster131);
    definitions[134] = MonsterDefinition(330, SpawnLoader::Monster, 60).WithScale(0.8f).WithInitializer(InitializeMonster131);
    definitions[150] = MonsterDefinition(302, SpawnLoader::Monster, 32).WithScale(0.12f);
    definitions[151] = MonsterDefinition(310, SpawnLoader::Monster, 40).WithScale(1.3f).WithLeft(MODEL_BOW + 14);
    definitions[200] = MonsterDefinition(236, SpawnLoader::None).WithScale(1.8f).WithBlend(2).WithState446(1);
    definitions[230] = MonsterDefinition(336, SpawnLoader::Npc, 336).WithInitializer(InitializeMonster230);
    definitions[231] = MonsterDefinition(377, SpawnLoader::Npc, 377);
    definitions[232] = MonsterDefinition(375, SpawnLoader::Npc, 375).WithScale(1.0f).WithInitializer(InitializeMonster232);
    definitions[233] = MonsterDefinition(376, SpawnLoader::Npc, 376).WithScale(1.0f).WithInitializer(InitializeMonster232);
    definitions[234] = MonsterDefinition(289, SpawnLoader::Monster, 19)
        .WithScale(1.5f)
        .WithRight(MODEL_STAFF, 4)
        .WithInitializer(InitializeMonster234);
    definitions[235] = MonsterDefinition(374, SpawnLoader::Npc, 374).WithScale(1.0f).WithInitializer(InitializeMonster232);
    definitions[236] = MonsterDefinition(390, SpawnLoader::Npc, 390)
        .WithScale(1.0f)
        .WithSubtype(207)
        .WithState446(8)
        .WithInitializer(InitializeMonster232);
    definitions[237] = MonsterDefinition(349, SpawnLoader::Npc, 349);
    definitions[238] = MonsterDefinition(348, SpawnLoader::Npc, 348).WithBlend(1);
    definitions[239] = MonsterDefinition(347, SpawnLoader::Npc, 347);
    definitions[240] = MonsterDefinition(346, SpawnLoader::Npc, 346);
    definitions[241] = MonsterDefinition(345, SpawnLoader::Npc, 345);
    definitions[242] = MonsterDefinition(343, SpawnLoader::Npc, 343).WithBlend(1).WithInitializer(InitializeMonster242);
    definitions[243] = MonsterDefinition(344, SpawnLoader::Npc, 344);
    definitions[244] = MonsterDefinition(340, SpawnLoader::Npc, 340);
    definitions[245] = MonsterDefinition(342, SpawnLoader::Npc, 342);
    definitions[246] = MonsterDefinition(341, SpawnLoader::Npc, 341);
    definitions[247] = MonsterDefinition(390, SpawnLoader::None)
        .WithRight(MODEL_BOW + 11)
        .WithLeft(MODEL_BOW + 7)
        .WithInitializer(InitializeMonster247);
    definitions[248] = MonsterDefinition(336, SpawnLoader::Npc, 336).WithInitializer(InitializeMonster248);
    definitions[249] = MonsterDefinition(390, SpawnLoader::None).WithRight(MODEL_SPEAR + 7).WithInitializer(InitializeMonster247);
    definitions[250] = MonsterDefinition(336, SpawnLoader::Npc, 336).WithInitializer(InitializeMonster250);
    definitions[251] = MonsterDefinition(338, SpawnLoader::Npc, 338).WithScale(0.95f);
    definitions[253] = MonsterDefinition(337, SpawnLoader::Npc, 337).WithInitializer(InitializeMonster253);
    definitions[254] = MonsterDefinition(339, SpawnLoader::Npc, 339);
    definitions[255] = MonsterDefinition(335, SpawnLoader::Npc, 335).WithInitializer(InitializeMonster255);
    return definitions;
}
constexpr auto MonsterDefinitions = MakeMonsterDefinitions();
constexpr MonsterDefinition DefaultMonsterDefinition{};

// IDA: CreateMonster (0x0045CCF0), escrituras comunes después de CreateCharacter.
CHARACTER* CreateMonsterFromDefinition(const MonsterDefinition& def, int key, int x, int y)
{
    if (def.Loader == SpawnLoader::Monster) OpenMonsterModel(def.Resource);
    else if (def.Loader == SpawnLoader::Npc) OpenNpc(def.Resource);
    if (def.ExtraResource >= 0) OpenMonsterModel(def.ExtraResource);
    CHARACTER* const c = CreateChar5(key, def.Model, x, y);
    if (def.Scale > 0.0f) AsCharacter(c)->Object.Scale = def.Scale;
    if (def.Right >= 0) *(unsigned short *)&AsCharacter(c)->Weapon[0].Type = (unsigned short)def.Right;
    if (def.Left >= 0) *(unsigned short *)&AsCharacter(c)->Weapon[1].Type = (unsigned short)def.Left;
    if (def.RightLevel >= 0) AsCharacter(c)->Weapon[0].Level = (unsigned char)def.RightLevel;
    if (def.LeftLevel >= 0) AsCharacter(c)->Weapon[1].Level = (unsigned char)def.LeftLevel;
    if (def.RightExcellent >= 0) AsCharacter(c)->Weapon[0].Option1 = (unsigned char)def.RightExcellent;
    if (def.BlendMesh != KeepSpawnValue) AsCharacter(c)->Object.BlendMesh = def.BlendMesh;
    if (def.BlendLight >= 0.0f) AsCharacter(c)->Object.BlendMeshLight = def.BlendLight;
    if (def.Subtype >= 0) AsCharacter(c)->Object.SubType = def.Subtype;
    if (def.HiddenMesh != KeepSpawnValue) AsCharacter(c)->Object.HiddenMesh = def.HiddenMesh;
    if (def.State446 >= 0) AsCharacter(c)->Level = (unsigned short)def.State446;
    if (def.Flag766 >= 0) AsCharacter(c)->Blood = (unsigned char)def.Flag766;
    if (def.Initialize) def.Initialize(c);
    return c;
}
} // namespace
using namespace pc_m0_1;

// Creación por definición vanilla o por modelo del catálogo.
// Se conserva el quinto parámetro por compatibilidad ABI con los callers existentes.
// IDA: CreateMonster (0x0045CCF0)
char* __cdecl CreateMonster(unsigned int Type_, int PositionX, int PositionY,
                            int Key, int /*phantom_unused*/)
{
    int Type = (int)Type_;
    BYTE* c = nullptr;
    int v8 = 0;
    int v9, v10;

    // DESVIACION (DLL CustomMonster, ahora catálogo 0.97.20): un monstruo con
    // modelo propio en el server se crea con ese modelo en vez de la definición vanilla.
    const CatalogMonster* custom = gContentCatalog.GetMonster(Type);
    if (custom && custom->Model >= 0) {
        c = reinterpret_cast<BYTE*>(CreateCharacter(Key, custom->Model, (unsigned char)PositionX, (unsigned char)PositionY, 0.0f));
        if (!c) return nullptr;
        AsCharacter(c)->Object.Scale = (custom->Scale > 0.0f) ? custom->Scale : 1.0f;
        const char* name = getMonsterName(Type);
        if (!name || !name[0]) name = custom->Name;
        EntityName::Set(c, name);
        AsCharacter(c)->MonsterIndex = (unsigned char)Type;
        *(unsigned short*)(c + 8) = 0;
        *(unsigned short *)&AsCharacter(c)->TargetCharacter = (unsigned short)HeroIndex;
        AsCharacter(c)->Object.Kind = (custom->Kind == 0) ? 4 : 2;   // 4 NPC, 2 monstruo
        return reinterpret_cast<char*>(c);
    }

    const MonsterDefinition& definition = (Type_ < MonsterDefinitions.size())
        ? MonsterDefinitions[Type_] : DefaultMonsterDefinition;
    c = reinterpret_cast<BYTE*>(CreateMonsterFromDefinition(definition, Key, PositionX, PositionY));

    // Ajuste de escala por mundo para los tipos 84..136; se conserva el límite original.
    v9 = gMapManager.GetCurrentMap() - 9;
    if (v9 > 0 && v9 <= 7) {
        v10 = Type;
        if (Type >= 84 && Type <= 136) {
            AsCharacter(c)->Level = 0;
            AsCharacter(c)->Object.Scale = (float)((double)(v9 / 3) * 0.05000000074505806 + AsCharacter(c)->Object.Scale);
        }
    } else {
        v10 = Type;
    }
    if (c && custom && custom->Scale > 0.0f) AsCharacter(c)->Object.Scale = custom->Scale;

    if (c) {
        // Copia el nombre desde la tabla MonsterScript/NPCName (getMonsterName por
        // Type), que lee Target_Render al hacer hover sobre el NPC/mob.
        // Usa el Type ORIGINAL del packet (el blacksmith es 251), no el model type resuelto.
        // Antes se copiaban hasta 31 bytes sobre CHARACTER::ID, que mide 25 hasta
        // GuildMarkIndex; EntityName guarda el nombre entero.
        {
            const char* mname = getMonsterName(Type);
            EntityName::Set(c, mname ? mname : "");
        }
        v8 = 0;  // suppress unused-warning

        AsCharacter(c)->MonsterIndex = (unsigned char)v10;
        *(unsigned short*)(c + 8) = 0;  // v18 was uninit stack — defaults to 0
        *(unsigned short *)&AsCharacter(c)->TargetCharacter = (unsigned short)HeroIndex;

        if (v10 == 200) {
            AsCharacter(c)->Object.Kind = 2;
        } else if (v10 > 200) {
            AsCharacter(c)->Object.Kind = 4;
            return reinterpret_cast<char*>(c);
        } else if (v10 < 150 && v10 <= 110 && v10 >= 100) {
            AsCharacter(c)->Object.Kind = 8;
            return reinterpret_cast<char*>(c);
        } else {
            AsCharacter(c)->Object.Kind = 2;
        }
    }
    return reinterpret_cast<char*>(c);
}

// Monster_Data.cpp
// Monster_Data_Load @ 0x00511060
//
// Loads monster script / base data files.
// Only executed if InGameModeFlag != 0 (multiplayer / server-mode flag).
//
// Sub-functions:
//   Monster_LoadScriptTable — load monster script table (enable/disable state via g_tex_ext_mode)
//   Monster_ParseSetBase2 — parse and load "Data2/MonsterSetBase2.txt" monster definitions
//
// Globals:
//   InGameModeFlag   — if non-zero: server/party-enabled mode
//   g_tex_ext_mode   — loader phase flag (0 = pre-load, 1 = post-load)
//   s_Data2_MonsterSetBase2_txt (0x00561530) — filename literal


// IDA: Monster_Data_Load
void __cdecl Monster_LoadStartupData(void)
{
    if (InGameModeFlag != '\0') {
        g_tex_ext_mode = 0;
        Monster_LoadScriptTable();           // load monster script table
        g_tex_ext_mode = 1;
        if (InGameModeFlag != '\0') {
            Monster_ParseSetBase2(Path_MonsterSetBase2Txt);  // load MonsterSetBase2.txt
        }
    }
    return;
}


// FUN_0050b510 @ 0x0050b510 — Monster_LoadScriptTable
//
// Monster_LoadScriptTable — loads the monster script/model table.
//
// Calls SetMaxTextures to initialize the table with 0x41a entries.
// Then, only in pre-load phase (g_tex_ext_mode == 0), registers BMD model
// files from Data2/Monster/ for monster types 0x13d–0x14c and invokes
// OpenMonsterModel for monster IDs 0x32–0x3e to set up their sound+animation
// data.
//
// Globals:
//   g_tex_ext_mode               — loader phase (0 = pre-load)
//   Dir_Data2Monster  — "Data2/Monster/" path prefix
//   Smd_SwordBasic  — "swordbasic.smd" filename

void Monster_LoadScriptTable(void)

{
  int iVar1;

  SetMaxTextures(0x41a);
  if (g_tex_ext_mode == '\0') {
    OpenModel((int)0x13d,Dir_Data2Monster,Smd_SwordBasic);
    OpenModel((int)0x147,Dir_Data2Monster,&MonsterSmdName147);
    OpenModel((int)0x148,Dir_Data2Monster,&MonsterSmdName148);
    OpenModel((int)0x149,Dir_Data2Monster,&MonsterSmdName149);
    OpenModel((int)0x14a,Dir_Data2Monster,&MonsterSmdName14A);
    OpenModel((int)0x14b,Dir_Data2Monster,&MonsterSmdName14B);
    OpenModel((int)0x14c,Dir_Data2Monster,&MonsterSmdName14C);
    iVar1 = 0x32;
    do {
      OpenMonsterModel(iVar1);
      iVar1 = iVar1 + 1;
    } while (iVar1 < 0x3f);
  }
  return;
}


// FUN_0047d020 @ 0x0047d020 — Monster_ParseSetBase2
//
// Monster_ParseSetBase2 — parses "Data2/MonsterSetBase2.txt" to
// populate the monster spawn table.
//
// Opens the file via crt_fopen, then reads records with TextParser_GetToken.
// For each record:
//   - field 0 (ftol) = monster type
//   - fields 1,2,3  = skipped
//   - field 4 (ftol) = spawn X
//   - field 5        = skipped
//   - field 6 (ftol) = spawn Y
//   - Stops on record type 2 or when the sentinel string (SentinelEndString)
//     matches TextParserTokenString.
// Creates the monster via CreateMonster and sets field +0x84 = ' '.
//
// Globals:
//   BmdFileHandle  — file handle
//   MonsterSpawnSlotIndex  — next spawn slot index
//   HeroKey  — max spawn slot (skips if equal)
//   SentinelEndString  — sentinel string "END"

void __cdecl Monster_ParseSetBase2(LPCSTR param_1)

{
  byte bVar1;
  int iVar2;
  byte *pbVar3;
  char *pcVar4;
  byte *pbVar5;
  bool bVar6;
  longlong lVar7;
  longlong lVar8;
  longlong lVar9;

  BmdFileHandle = (FILE *)crt_fopen(param_1,FopenModeRb);
  if (BmdFileHandle != (FILE *)0x0) {
    TextParser_GetToken();
    while( true ) {
      iVar2 = TextParser_GetToken();
      lVar7 = (longlong)ParserTokenNumber;   // IDA sub_47D020: (std::int64_t)TokenNumber
      if (iVar2 == 2) break;
      if (iVar2 == 0) {
        pbVar5 = (byte*)TokenString;
        pbVar3 = (byte*)&SentinelEndString;
        do {
          bVar1 = *pbVar3;
          bVar6 = bVar1 < *pbVar5;
          if (bVar1 != *pbVar5) {
LAB_0047d096:
            iVar2 = (1 - (uint)bVar6) - (uint)(bVar6 != 0);
            goto LAB_0047d09b;
          }
          if (bVar1 == 0) break;
          bVar1 = pbVar3[1];
          bVar6 = bVar1 < pbVar5[1];
          if (bVar1 != pbVar5[1]) goto LAB_0047d096;
          pbVar3 = pbVar3 + 2;
          pbVar5 = pbVar5 + 2;
        } while (bVar1 != 0);
        iVar2 = 0;
LAB_0047d09b:
        if (iVar2 == 0) break;
      }
      TextParser_GetToken();
      TextParser_GetToken();
      TextParser_GetToken();
      lVar8 = (longlong)ParserTokenNumber;   // IDA sub_47D020: (std::int64_t)TokenNumber
      TextParser_GetToken();
      lVar9 = (longlong)ParserTokenNumber;   // IDA sub_47D020: (std::int64_t)TokenNumber
      TextParser_GetToken();
      if (MonsterSpawnSlotIndex == HeroKey) {
        MonsterSpawnSlotIndex = MonsterSpawnSlotIndex + 1;
      }
      iVar2 = MonsterSpawnSlotIndex;
      MonsterSpawnSlotIndex = MonsterSpawnSlotIndex + 1;
      pcVar4 = CreateMonster((uint)lVar7,(int)lVar8,(int)lVar9,iVar2,0);
      if (pcVar4 != (char *)0x0) {
        pcVar4[0x84] = ' ';
      }
    }
    crt_fclose(BmdFileHandle);
  }
  return;
}


// OpenMonsterModel @ 0x005098c0
//
// Monster_SetupSoundAnim — registers sound and animation data for one
// monster type (param_1 = monster index 0x00–0x3f).
//
// Only runs when g_tex_ext_mode == 0 (pre-load) OR when the monster has
// no existing animations (sound/anim counts == 0).
// Calls AccessModel to load the base monster script, then sets default
// animation speeds and special flags in the animation block at
// *(int*)(iVar2 + 0x30).
// Sound files are registered via LoadWaveFile and animation frame sets
// via Model_SetAnimationSlots.
//
// Globals:
//   g_tex_ext_mode  — loader phase flag
//   ModelsBase  — monster table base pointer

/* WARNING: Globals starting with '_' overlap smaller symbols at the same address */

void __cdecl OpenMonsterModel(int param_1)

{
  int iVar1;
  intptr_t iVar2;
  intptr_t iVar3;
  float fVar4;
  int iVar5;

  iVar1 = param_1 + 0x10e;
  iVar2 = ModelsBase + iVar1 * BMD_STRIDE;
  if (((g_tex_ext_mode == '\0') || ((*(short *)(iVar2 + 0x26) < 1 && (*(short *)(iVar2 + 0x24) < 1))))
     && (AccessModel(iVar1,Dir_DataMonster,Dir_Monster,param_1 + 1),
        *(short *)(iVar2 + 0x24) != 0)) {
    OpenTexture(iVar1,Dir_MonsterSlash,0x2600,'\x01');
    *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(4)) = 0x3e800000;
    *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0x14)) = 0x3e4ccccd;
    *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0x24)) = 0x3eae147b;
    *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0x34)) = 0x3ea8f5c3;
    *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0x44)) = 0x3ea8f5c3;
    *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0x54)) = 0x3f000000;
    iVar5 = 0;
    *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(100)) = 0x3f0ccccd;
    *(undefined1 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0x60)) = 1;
    do {
      if (param_1 == 3) {
        iVar3 = (intptr_t)AsModel(iVar2)->Actions;
        fVar4 = *(float *)(iVar3 + 4 + iVar5) * 1.0f;
LAB_005099d1:
        *(float *)(iVar3 + 4 + iVar5) = fVar4;
      }
      else {
        if ((param_1 == 5) || (param_1 == 0x19)) {
          *(float *)((intptr_t)AsModel(iVar2)->Actions + 4 + iVar5) =
               *(float *)((intptr_t)AsModel(iVar2)->Actions + 4 + iVar5) * 0.7f;
        }
        if ((param_1 == 0x25) || (param_1 == 0x2a)) {
          iVar3 = (intptr_t)AsModel(iVar2)->Actions;
          fVar4 = *(float *)(iVar3 + 4 + iVar5) * 0.4f;
          goto LAB_005099d1;
        }
      }
      iVar5 = iVar5 + (int)sizeof(ModelAnimationAction);
    } while (iVar5 < 6 * (int)sizeof(ModelAnimationAction));
    switch(param_1) {
    case 2:
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0x24)) = 0x3f333333;
      break;
    case 6:
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0x24)) = 0x3f19999a;
      break;
    case 8:
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0x24)) = 0x3f333333;
      break;
    case 9:
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0x24)) = 0x3f99999a;
      break;
    case 10:
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0x24)) = 0x3e8f5c29;
      break;
    case 0xc:
    case 0x1c:
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0x24)) = 0x3e99999a;
      break;
    case 0xd:
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0x24)) = 0x3e8f5c29;
      break;
    case 0x11:
    case 0x15:
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0x24)) = 0x3f000000;
      break;
    case 0x13:
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0x24)) = 0x3f19999a;
      break;
    case 0x14:
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0x24)) = 0x3ecccccd;
      break;
    case 0x27:
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0x24)) = 0x3e6147ae;
      break;
    case 0x29:
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0x24)) = 0x3e3851ec;
      break;
    case 0x2a:
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0x34)) = 0x3eb33333;
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0x44)) = 0x3eb33333;
      break;
    case 0x2c:
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(100)) = 0x3e99999a;
    }
    switch(param_1) {
    case 0xe:
    case 0x1f:
    case 0x27:
    case 0x28:
      *(undefined1 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0x10)) = 1;
    }
    switch(param_1) {
    case 0:
    case 0x1e:
      LoadWaveFile(0xaa, "Data\\Sound\\mBull1.wav",2,'\x01');
      LoadWaveFile(0xab, "Data\\Sound\\mBull2.wav",2,'\x01');
      LoadWaveFile(0xac, "Data\\Sound\\mBullAttack1.wav",2,'\x01');
      LoadWaveFile(0xad, "Data\\Sound\\mBullAttack2.wav",2,'\x01');
      LoadWaveFile(0xae, "Data\\Sound\\mBullDie.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,0,1,2,3,4);
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 270 + 0x54 + BMD_FIELD_SHIFT + param_1 * BMD_STRIDE) = 0x14;
      return;
    case 1:
      LoadWaveFile(0xaf, "Data\\Sound\\mHound1.wav",2,'\x01');
      LoadWaveFile(0xb0, "Data\\Sound\\mHound2.wav",2,'\x01');
      LoadWaveFile(0xb1, "Data\\Sound\\mHoundAttack1.wav",2,'\x01');
      LoadWaveFile(0xb2, "Data\\Sound\\mHoundAttack2.wav",2,'\x01');
      LoadWaveFile(0xb3, "Data\\Sound\\mHoundDie.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,5,6,7,8,9);
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 271 + 0x54 + BMD_FIELD_SHIFT) = 5;
      return;
    case 2:
      LoadWaveFile(0xb4, "Data\\Sound\\mBudge1.wav",2,'\x01');
      LoadWaveFile(0xb5, "Data\\Sound\\mBudgeAttack1.wav",2,'\x01');
      LoadWaveFile(0xb6, "Data\\Sound\\mBudgeDie.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,10,0xb,0xb,0xb,0xc);
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 272 + 0x54 + BMD_FIELD_SHIFT) = 7;
      return;
    case 3:
    case 0x1d:
    case 0x27:
      LoadWaveFile(0xb9, "Data\\Sound\\mDarkKnight1.wav",2,'\x01');
      LoadWaveFile(0xba, "Data\\Sound\\mDarkKnight2.wav",2,'\x01');
      LoadWaveFile(0xbb, "Data\\Sound\\mDarkKnightAttack1.wav",2,'\x01');
      LoadWaveFile(0xbc, "Data\\Sound\\mDarkKnightAttack2.wav",2,'\x01');
      LoadWaveFile(0xbd, "Data\\Sound\\mDarkKnightDie.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,0xf,0x10,0x11,0x12,0x13);
      if (param_1 == 3) {
        *(undefined4 *)(ModelsBase + BMD_STRIDE * 273 + 0x54 + BMD_FIELD_SHIFT) = 0x10;
        return;
      }
      if (param_1 == 0x1d) {
        *(undefined4 *)(ModelsBase + BMD_STRIDE * 299 + 0x54 + BMD_FIELD_SHIFT) = 0x14;
        return;
      }
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 270 + 0x54 + BMD_FIELD_SHIFT + param_1 * BMD_STRIDE) = 0x13;
      return;
    case 4:
      LoadWaveFile(0xbe, "Data\\Sound\\mWizard1.wav",2,'\x01');
      LoadWaveFile(0xbf, "Data\\Sound\\mWizard2.wav",2,'\x01');
      LoadWaveFile(0xc0, "Data\\Sound\\mWizardAttack1.wav",2,'\x01');
      LoadWaveFile(0xc1, "Data\\Sound\\mWizardAttack2.wav",2,'\x01');
      LoadWaveFile(0xc2, "Data\\Sound\\mWizardDie.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,0x14,0x15,0x16,0x17,0x18);
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 274 + 0x54 + BMD_FIELD_SHIFT) = 0x14;
      return;
    case 5:
      LoadWaveFile(0xc3, "Data\\Sound\\mGiant1.wav",2,'\x01');
      LoadWaveFile(0xc4, "Data\\Sound\\mGiant2.wav",2,'\x01');
      LoadWaveFile(0xc5, "Data\\Sound\\mGiantAttack1.wav",2,'\x01');
      LoadWaveFile(0xc6, "Data\\Sound\\mGiantAttack2.wav",2,'\x01');
      LoadWaveFile(199, "Data\\Sound\\mGiantDie.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,0x19,0x1a,0x1b,0x1c,0x1d);
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 275 + 0x54 + BMD_FIELD_SHIFT) = 0x14;
      return;
    case 6:
      LoadWaveFile(200, "Data\\Sound\\mLarva1.wav",2,'\x01');
      LoadWaveFile(0xc9, "Data\\Sound\\mLarva2.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,0x1e,0x1f,0x1e,0x1f,0x1f);
      return;
    case 7:
      LoadWaveFile(0xcd, "Data\\Sound\\mGhost1.wav",2,'\x01');
      LoadWaveFile(0xce, "Data\\Sound\\mGhost2.wav",2,'\x01');
      LoadWaveFile(0xcf, "Data\\Sound\\mGhostAttack1.wav",2,'\x01');
      LoadWaveFile(0xd0, "Data\\Sound\\mGhostAttack2.wav",2,'\x01');
      LoadWaveFile(0xd1, "Data\\Sound\\mGhostDie.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,0x23,0x24,0x25,0x26,0x27);
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 277 + 0x54 + BMD_FIELD_SHIFT) = 0x14;
      return;
    case 8:
      LoadWaveFile(0xca, "Data\\Sound\\mHellSpider1.wav",2,'\x01');
      LoadWaveFile(0xcb, "Data\\Sound\\mHellSpiderAttack1.wav",2,'\x01');
      LoadWaveFile(0xcc, "Data\\Sound\\mHellSpiderDie.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,0x20,0x21,0x21,0x21,0x22);
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 278 + 0x54 + BMD_FIELD_SHIFT) = 0x10;
      return;
    case 9:
      LoadWaveFile(0xb7, "Data\\Sound\\mSpider1.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,0xd,0xd,0xd,0xd,0xd);
      return;
    case 10:
      LoadWaveFile(0xd2, "Data\\Sound\\mOgre1.wav",2,'\x01');
      LoadWaveFile(0xd3, "Data\\Sound\\mOgre2.wav",2,'\x01');
      LoadWaveFile(0xd4, "Data\\Sound\\mOgreAttack1.wav",2,'\x01');
      LoadWaveFile(0xd5, "Data\\Sound\\mOgreAttack2.wav",2,'\x01');
      LoadWaveFile(0xd6, "Data\\Sound\\mOgreDie.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,0x28,0x29,0x2a,0x2b,0x2c);
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 280 + 0x54 + BMD_FIELD_SHIFT) = 0x14;
      return;
    case 0xb:
      LoadWaveFile(0xd7, "Data\\Sound\\mGorgon1.wav",2,'\x01');
      LoadWaveFile(0xd8, "Data\\Sound\\mGorgon2.wav",2,'\x01');
      LoadWaveFile(0xd9, "Data\\Sound\\mGorgonAttack1.wav",2,'\x01');
      LoadWaveFile(0xda, "Data\\Sound\\mGorgonAttack2.wav",2,'\x01');
      LoadWaveFile(0xdb, "Data\\Sound\\mGorgonDie.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,0x2d,0x2e,0x2f,0x30,0x31);
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 281 + 0x54 + BMD_FIELD_SHIFT) = 0x14;
      return;
    case 0xc:
    case 0xd:
      LoadWaveFile(0xee, "Data\\Sound\\mYeti1.wav",2,'\x01');
      LoadWaveFile(0xef, "Data\\Sound\\mYeti2.wav",2,'\x01');
      LoadWaveFile(0xf0, "Data\\Sound\\mYetiAttack1.wav",2,'\x01');
      LoadWaveFile(0xf1, "Data\\Sound\\mYetiDie.wav",2,'\x01');
      Model_SetAnimationSlots(0x11a,0x44,0x44,0x46,0x46,0x47);
      Model_SetAnimationSlots(0x11b,0x44,0x45,0x46,0x46,0x47);
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 282 + 0x54 + BMD_FIELD_SHIFT) = 0x14;
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 283 + 0x54 + BMD_FIELD_SHIFT) = 0x14;
      return;
    case 0xe:
      LoadWaveFile(0xeb, "Data\\Sound\\mAssassinAttack1.wav",2,'\x01');
      LoadWaveFile(0xec, "Data\\Sound\\mAssassinAttack2.wav",2,'\x01');
      LoadWaveFile(0xed, "Data\\Sound\\mAssassinDie.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,0xffff,0xffff,0x41,0x42,0x43);
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 284 + 0x54 + BMD_FIELD_SHIFT) = 0x14;
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0x14)) = 0x3eb33333;
      return;
    case 0xf:
      LoadWaveFile(0xdc, "Data\\Sound\\mIceMonster1.wav",2,'\x01');
      LoadWaveFile(0xdd, "Data\\Sound\\mIceMonster2.wav",2,'\x01');
      LoadWaveFile(0xde, "Data\\Sound\\mIceMonsterDie.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,0x32,0x33,0x32,0x32,0x34);
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 285 + 0x54 + BMD_FIELD_SHIFT) = 0x13;
      return;
    case 0x10:
      LoadWaveFile(0xe2, "Data\\Sound\\mHomord1.wav",2,'\x01');
      LoadWaveFile(0xe3, "Data\\Sound\\mHomord2.wav",2,'\x01');
      LoadWaveFile(0xe4, "Data\\Sound\\mHomordAttack1.wav",2,'\x01');
      LoadWaveFile(0xe5, "Data\\Sound\\mHomordDie.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,0x38,0x39,0x3a,0x3a,0x3b);
      return;
    case 0x11:
      LoadWaveFile(0xdf, "Data\\Sound\\mWorm1.wav",2,'\x01');
      LoadWaveFile(0xe0, "Data\\Sound\\mWorm2.wav",2,'\x01');
      LoadWaveFile(0xe1, "Data\\Sound\\mWormDie.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,0x35,0x35,0x37,0x37,0x37);
      return;
    case 0x12:
      LoadWaveFile(0xe6, "Data\\Sound\\mIceQueen1.wav",2,'\x01');
      LoadWaveFile(0xe7, "Data\\Sound\\mIceQueen2.wav",2,'\x01');
      LoadWaveFile(0xe8, "Data\\Sound\\mIceQueenAttack1.wav",2,'\x01');
      LoadWaveFile(0xe9, "Data\\Sound\\mIceQueenAttack2.wav",2,'\x01');
      LoadWaveFile(0xea, "Data\\Sound\\mIceQueenDie.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,0x3c,0x3d,0x3e,0x3f,0x40);
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 288 + 0x54 + BMD_FIELD_SHIFT) = 0x10;
      return;
    case 0x13:
      LoadWaveFile(0xf2, "Data\\Sound\\mGoblin1.wav",2,'\x01');
      LoadWaveFile(0xf3, "Data\\Sound\\mGoblin2.wav",2,'\x01');
      LoadWaveFile(0xf4, "Data\\Sound\\mGoblinAttack1.wav",2,'\x01');
      LoadWaveFile(0xf5, "Data\\Sound\\mGoblinAttack2.wav",2,'\x01');
      LoadWaveFile(0xf6, "Data\\Sound\\mGoblinDie.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,0x48,0x49,0x4a,0x4b,0x4c);
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 289 + 0x54 + BMD_FIELD_SHIFT) = 6;
      return;
    case 0x14:
      LoadWaveFile(0xf7, "Data\\Sound\\mScorpion1.wav",2,'\x01');
      LoadWaveFile(0xf8, "Data\\Sound\\mScorpion2.wav",2,'\x01');
      LoadWaveFile(0xf9, "Data\\Sound\\mScorpionAttack1.wav",2,'\x01');
      LoadWaveFile(0xfa, "Data\\Sound\\mScorpionAttack2.wav",2,'\x01');
      LoadWaveFile(0xfb, "Data\\Sound\\mScorpionDie.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,0x4d,0x4e,0x4f,0x50,0x51);
      return;
    case 0x15:
      LoadWaveFile(0xfc, "Data\\Sound\\mBeetle1.wav",2,'\x01');
      LoadWaveFile(0xfd, "Data\\Sound\\mBeetleAttack1.wav",2,'\x01');
      LoadWaveFile(0xfe, "Data\\Sound\\mBeetleDie.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,0x52,0x52,0x53,0x53,0x54);
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 291 + 0x54 + BMD_FIELD_SHIFT) = 5;
      return;
    case 0x16:
      LoadWaveFile(0xff, "Data\\Sound\\mHunter1.wav",2,'\x01');
      LoadWaveFile(0x100, "Data\\Sound\\mHunter2.wav",2,'\x01');
      LoadWaveFile(0x101, "Data\\Sound\\mHunterAttack1.wav",2,'\x01');
      LoadWaveFile(0x102, "Data\\Sound\\mHunterAttack2.wav",2,'\x01');
      LoadWaveFile(0x103, "Data\\Sound\\mHunterDie.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,0x55,0x56,0x57,0x58,0x59);
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 292 + 0x54 + BMD_FIELD_SHIFT) = 6;
      return;
    case 0x17:
      LoadWaveFile(0x104, "Data\\Sound\\mWoodMon1.wav",2,'\x01');
      LoadWaveFile(0x105, "Data\\Sound\\mWoodMon2.wav",2,'\x01');
      LoadWaveFile(0x106, "Data\\Sound\\mWoodMonAttack1.wav",2,'\x01');
      LoadWaveFile(0x107, "Data\\Sound\\mWoodMonAttack2.wav",2,'\x01');
      LoadWaveFile(0x108, "Data\\Sound\\mWoodMonDie.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,0x5a,0x5b,0x5c,0x5d,0x5e);
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 293 + 0x54 + BMD_FIELD_SHIFT) = 6;
      return;
    case 0x18:
      LoadWaveFile(0x109, "Data\\Sound\\mArgon1.wav",2,'\x01');
      LoadWaveFile(0x10a, "Data\\Sound\\mArgon2.wav",2,'\x01');
      LoadWaveFile(0x10b, "Data\\Sound\\mArgonAttack1.wav",2,'\x01');
      LoadWaveFile(0x10c, "Data\\Sound\\mArgonAttack2.wav",2,'\x01');
      LoadWaveFile(0x10d, "Data\\Sound\\mArgonDie.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,0x5f,0x60,0x61,0x62,99);
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 294 + 0x54 + BMD_FIELD_SHIFT) = 0x10;
      return;
    case 0x19:
      LoadWaveFile(0x10e, "Data\\Sound\\mGolem1.wav",2,'\x01');
      LoadWaveFile(0x10f, "Data\\Sound\\mGolem2.wav",2,'\x01');
      LoadWaveFile(0x110, "Data\\Sound\\mGolemAttack1.wav",2,'\x01');
      LoadWaveFile(0x111, "Data\\Sound\\mGolemAttack2.wav",2,'\x01');
      LoadWaveFile(0x112, "Data\\Sound\\mGolemDie.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,100,0x65,0x66,0x67,0x68);
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 295 + 0x54 + BMD_FIELD_SHIFT) = 5;
      return;
    case 0x1a:
      LoadWaveFile(0x113, "Data\\Sound\\mYeti1.wav",2,'\x01');
      LoadWaveFile(0x114, "Data\\Sound\\mSatanAttack1.wav",2,'\x01');
      LoadWaveFile(0x115, "Data\\Sound\\mYetiDie.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,0x69,0x69,0x6a,0x6a,0x6b);
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 296 + 0x54 + BMD_FIELD_SHIFT) = 6;
      return;
    case 0x1b:
      LoadWaveFile(0x116, "Data\\Sound\\mBalrog1.wav",2,'\x01');
      LoadWaveFile(0x117, "Data\\Sound\\mBalrog2.wav",2,'\x01');
      LoadWaveFile(0x118, "Data\\Sound\\mWizardAttack2.wav",2,'\x01');
      LoadWaveFile(0x119, "Data\\Sound\\mGorgonAttack2.wav",2,'\x01');
      LoadWaveFile(0x11a, "Data\\Sound\\mBalrogDie.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,0x6c,0x6d,0x6e,0x6f,0x70);
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 297 + 0x54 + BMD_FIELD_SHIFT) = 6;
      *(undefined1 *)(ModelsBase + BMD_STRIDE * 297 + 0x88 + BMD_FIELD_SHIFT) = 1;
      return;
    case 0x1c:
      LoadWaveFile(0x11b, "Data\\Sound\\mShadow1.wav",2,'\x01');
      LoadWaveFile(0x11c, "Data\\Sound\\mShadow2.wav",2,'\x01');
      LoadWaveFile(0x11d, "Data\\Sound\\mShadowAttack1.wav",2,'\x01');
      LoadWaveFile(0x11e, "Data\\Sound\\mShadowAttack2.wav",2,'\x01');
      LoadWaveFile(0x11f, "Data\\Sound\\mShadowDie.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,0x71,0x72,0x73,0x74,0x75);
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 298 + 0x54 + BMD_FIELD_SHIFT) = 5;
      return;
    case 0x1f:
      LoadWaveFile(0x125, "Data\\Sound\\mYeti1.wav",2,'\x01');
      LoadWaveFile(0x126, "Data\\Sound\\mBullAttack1.wav",2,'\x01');
      LoadWaveFile(0x127, "Data\\Sound\\mYetiDie.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,0x7b,0x7b,0x7c,0x7c,0x7d);
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0x34)) = 0x3f000000;
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0x44)) = 0x3f333333;
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0x14)) = 0x3f4ccccd;
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0x74)) = 0x3f4ccccd;
      return;
    case 0x20:
      LoadWaveFile(0x128, "Data\\Sound\\mBali1.wav",2,'\x01');
      LoadWaveFile(0x129, "Data\\Sound\\mBali2.wav",2,'\x01');
      LoadWaveFile(0x12a, "Data\\Sound\\mBaliAttack1.wav",2,'\x01');
      LoadWaveFile(299, "Data\\Sound\\mBaliAttack2.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,0x7e,0x7f,0x80,0x81,0x7f);
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0x84)) = 0x3ecccccd;
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0x94)) = 0x3ecccccd;
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0x74)) = 0x3ecccccd;
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0xa4)) = 0x3ecccccd;
      AsModel(iVar2)->BoneHead = 6;
      return;
    case 0x21:
      LoadWaveFile(300, "Data\\Sound\\mBahamut1.wav",2,'\x01');
      LoadWaveFile(0x12d, "Data\\Sound\\mYeti1.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,0x82,0x82,0x83,0x83,0x82);
      return;
    case 0x22:
      LoadWaveFile(0x12e, "Data\\Sound\\mBepar1.wav",2,'\x01');
      LoadWaveFile(0x12f, "Data\\Sound\\mBepar2.wav",2,'\x01');
      LoadWaveFile(0x130, "Data\\Sound\\mBalrog1.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,0x84,0x85,0x68,0x68,0x85);
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0x34)) = 0x3f000000;
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0x44)) = 0x3f000000;
      AsModel(iVar2)->BoneHead = 0x14;
      return;
    case 0x23:
      LoadWaveFile(0x131, "Data\\Sound\\mValkyrie1.wav",2,'\x01');
      LoadWaveFile(0x132, "Data\\Sound\\mBaliAttack2.wav",2,'\x01');
      LoadWaveFile(0x133, "Data\\Sound\\mValkyrieDie.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,0x87,0x87,0x88,0x88,0x89);
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 305 + 0x54 + BMD_FIELD_SHIFT) = 0x13;
      return;
    case 0x24:
    case 0x28:
      LoadWaveFile(0x134, "Data\\Sound\\mLizardKing1.wav",2,'\x01');
      LoadWaveFile(0x135, "Data\\Sound\\mLizardKing2.wav",2,'\x01');
      LoadWaveFile(0x136, "Data\\Sound\\mGorgonDie.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,0x8a,0x8b,0x8a,0x8b,0x8c);
      if (param_1 == 0x24) {
        *(undefined4 *)(ModelsBase + BMD_STRIDE * 306 + 0x54 + BMD_FIELD_SHIFT) = 0x13;
        return;
      }
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 270 + 0x54 + BMD_FIELD_SHIFT + param_1 * BMD_STRIDE) = 6;
      return;
    case 0x25:
      LoadWaveFile(0x137, "Data\\Sound\\mHydra1.wav",2,'\x01');
      LoadWaveFile(0x138, "Data\\Sound\\mHydraAttack1.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,0x8d,0x8d,0x8e,0x8e,0x8d);
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0x34)) = 0x3e19999a;
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(0x44)) = 0x3e19999a;
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(100)) = 0x3e4ccccd;
      return;
    case 0x29:
      LoadWaveFile(0x139,Wav_Iron1,2,'\x01');
      LoadWaveFile(0x13a,Wav_IronAttack1,2,'\x01');
      Model_SetAnimationSlots(iVar1,0x8f,0x8f,0x90,0x90,0x90);
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 311 + 0x54 + BMD_FIELD_SHIFT) = 3;
      return;
    case 0x2a:
      LoadWaveFile(0x13b,Wav_Jaikan1,2,'\x01');
      LoadWaveFile(0x13c,Wav_Jaikan2,2,'\x01');
      LoadWaveFile(0x13d,Wav_JaikanAttack1,2,'\x01');
      LoadWaveFile(0x13e,Wav_JaikanAttack2,2,'\x01');
      LoadWaveFile(0x13f,Wav_JaikanDie,2,'\x01');
      Model_SetAnimationSlots(iVar1,0x91,0x92,0x93,0x94,0x95);
      OpenJPG(Img_MonsterBv01_2,0x56b,0x2601,0x2901,0,'\x01');
      OpenJPG(Img_MonsterBv02_2,0x56c,0x2601,0x2901,0,'\x01');
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 312 + 0x54 + BMD_FIELD_SHIFT) = 0x14;
      return;
    case 0x2b:
      LoadWaveFile(0x140,Wav_Blood1,2,'\x01');
      LoadWaveFile(0x141,Wav_BloodAttack1,2,'\x01');
      LoadWaveFile(0x142,Wav_BloodAttack2,2,'\x01');
      LoadWaveFile(0x143,Wav_BloodDie,2,'\x01');
      Model_SetAnimationSlots(iVar1,0x96,0x96,0x97,0x98,0x99);
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 313 + 0x54 + BMD_FIELD_SHIFT) = 7;
      return;
    case 0x2c:
      LoadWaveFile(0x144,Wav_Death1,2,'\x01');
      LoadWaveFile(0x145,Wav_DeathAttack1,2,'\x01');
      LoadWaveFile(0x146,Wav_DeathDie,2,'\x01');
      Model_SetAnimationSlots(iVar1,0x9a,0x9a,0x9b,0x9b,0x9c);
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 314 + 0x54 + BMD_FIELD_SHIFT) = 6;
      return;
    case 0x2d:
      LoadWaveFile(0x147,Wav_Mutant1,2,'\x01');
      LoadWaveFile(0x148,Wav_Mutant2,2,'\x01');
      LoadWaveFile(0x149,Wav_MutantAttack1,2,'\x01');
      Model_SetAnimationSlots(iVar1,0x9d,0x9e,0x9f,0x9f,0x9f);
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 315 + 0x54 + BMD_FIELD_SHIFT) = 6;
      return;
    case 0x2e:
      LoadWaveFile(0x14c,Wav_OrcArcherAttack1,2,'\x01');
      LoadWaveFile(0xae, "Data\\Sound\\mBullDie.wav",2,'\x01');
      Model_SetAnimationSlots(iVar1,0xffff,0xffff,0xa2,0xa2,4);
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 316 + 0x54 + BMD_FIELD_SHIFT) = 7;
      return;
    case 0x2f:
      LoadWaveFile(0x100, "Data\\Sound\\mHunter2.wav",2,'\x01');
      LoadWaveFile(0xae, "Data\\Sound\\mBullDie.wav",2,'\x01');
      LoadWaveFile(0x14b,Wav_OrcCapAttack1,2,'\x01');
      Model_SetAnimationSlots(iVar1,0x56,0x56,0xa1,0xa1,4);
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 317 + 0x54 + BMD_FIELD_SHIFT) = 0x14;
      return;
    case 0x30:
      LoadWaveFile(0x14a,Wav_CursedKing1,2,'\x01');
      LoadWaveFile(0x14e,Wav_CursedKing2,2,'\x01');
      LoadWaveFile(0x14d,Wav_CursedKingDie1,2,'\x01');
      Model_SetAnimationSlots(iVar1,0xa0,0xa4,0xffff,0xffff,0xa3);
      *(undefined4 *)(ModelsBase + BMD_STRIDE * 318 + 0x54 + BMD_FIELD_SHIFT) = 0x14;
      return;
    case 0x31:
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(100)) = 0x3e6147ae;
      LoadWaveFile(0x15b,Wav_Molt1,2,'\x01');
      LoadWaveFile(0x15c,Wav_MoltAttack1,2,'\x01');
      LoadWaveFile(0x15d,Wav_MoltDie,2,'\x01');
      Model_SetAnimationSlots(iVar1,0xb1,0xb1,0xb2,0xb2,0xb3);
      return;
    case 0x32:
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(100)) = 0x3e6147ae;
      LoadWaveFile(0x159,Wav_AlquamosAttack1,2,'\x01');
      LoadWaveFile(0x15a,Wav_AlquamosDie,2,'\x01');
      Model_SetAnimationSlots(iVar1,0xaf,0xaf,0xaf,0xaf,0xb0);
      return;
    case 0x33:
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(100)) = 0x3e6147ae;
      LoadWaveFile(0x155,Wav_Rainner1,2,'\x01');
      LoadWaveFile(0x156,Wav_RainnerAttack1,2,'\x01');
      LoadWaveFile(0x157,Wav_RainnerDie,2,'\x01');
      Model_SetAnimationSlots(iVar1,0xab,0xffff,0xac,0xac,0xad);
      return;
    case 0x34:
      OpenTGA(Img_MonsterIui02,0x1ed,0x2600,0x2900,0,'\x01');
      OpenTGA(Img_MonsterIui03,0x1ef,0x2600,0x2900,0,'\x01');
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(100)) = 0x3e6147ae;
      LoadWaveFile(0x15e,Wav_MegaCrust1,2,'\x01');
      LoadWaveFile(0x15f,Wav_MegaCrustAttack1,2,'\x01');
      LoadWaveFile(0x160,Wav_MegaCrustDie,2,'\x01');
      Model_SetAnimationSlots(iVar1,0xb4,0xb4,0xb5,0xb5,0xb6);
      return;
    case 0x35:
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(100)) = 0x3e6147ae;
      LoadWaveFile(0x152,Wav_Phantom1,2,'\x01');
      LoadWaveFile(0x153,Wav_PhantomAttack1,2,'\x01');
      LoadWaveFile(0x154,Wav_PhantomDie,2,'\x01');
      Model_SetAnimationSlots(iVar1,0xa8,0xa8,0xa9,0xa9,0xaa);
      return;
    case 0x36:
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(100)) = 0x3e6147ae;
      LoadWaveFile(0x14f,Wav_Drakan1,2,'\x01');
      LoadWaveFile(0x150,Wav_DrakanAttack1,2,'\x01');
      LoadWaveFile(0x151,Wav_DrakanDie,2,'\x01');
      Model_SetAnimationSlots(iVar1,0xa5,0xa5,0xa6,0xa6,0xa7);
      return;
    case 0x37:
      LoadWaveFile(0x161,Wav_Phoenix1,2,'\x01');
      LoadWaveFile(0x162,Wav_Phoenix1,2,'\x01');
      LoadWaveFile(0x163,Wav_PhoenixAttack1,2,'\x01');
      Model_SetAnimationSlots(iVar1,0xb7,0xb8,0xb9,0xb9,0xffff);
    case 0x38:
      *(undefined4 *)((intptr_t)AsModel(iVar2)->Actions + ModelActionByte(100)) = 0x3e6147ae;
      return;
    case 0x39:
      LoadWaveFile(0x16a,Wav_RedSkull,2,'\x01');
      LoadWaveFile(0x16b,Wav_RedSkullDie,2,'\x01');
      LoadWaveFile(0x16c,Wav_RedSkullAttack,2,'\x01');
      Model_SetAnimationSlots(iVar1,0xc0,0xffff,0xc2,0xffff,0xc1);
      break;
    case 0x3a:
      LoadWaveFile(0x166, "Data\\Sound\\mHunter2.wav",2,'\x01');
      LoadWaveFile(0x169,Wav_GhaintOrgerDie,2,'\x01');
      Model_SetAnimationSlots(iVar1,0xbc,0xffff,0xbe,0xffff,0xbf);
      return;
    case 0x3b:
      LoadWaveFile(0xae,Wav_BullDie,2,'\x01');
      LoadWaveFile(0x166, "Data\\Sound\\mHunter2.wav",2,'\x01');
      LoadWaveFile(0x167,Wav_BlackSkullDie,2,'\x01');
      LoadWaveFile(0x168,Wav_BlackSkullAttack,2,'\x01');
      Model_SetAnimationSlots(iVar1,0xbc,0xffff,0xbe,0xffff,0xbd);
      return;
    case 0x3e:
      LoadWaveFile(0x164,Wav_MagicSkull,2,'\x01');
      LoadWaveFile(0x165,Wav_MagicSkull,2,'\x01');
      Model_SetAnimationSlots(iVar1,0xba,0xffff,0xffff,0xffff,0xbb);
      return;
    }
  }
  return;
}
