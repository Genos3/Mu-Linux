// Terrain.cpp — merged from Terrain.cpp, TerrainDraw.cpp, TerrainRenderer.cpp, Terrain_LegacyLoad.cpp, Terrain_LegacyRender.cpp, Terrain_Light.cpp, Terrain_RayCollision.cpp, Terrain_Render.cpp, Terrain_RenderBlocks.cpp, Terrain_RenderFace.cpp, Terrain_RenderTerrain.cpp, Terrain_Tile.cpp, Terrain_Utils.cpp, Terrain_Water.cpp.

#if defined(__DREAMCAST__)
#include "TerrainLightCache.h"
static inline float DcTerrainHeight(int idx) { return TerrainLightCache::GetHeightByIndex(idx); }
static inline const float* DcTerrainLight(int idx) { return TerrainLightCache::GetByIndex(idx); }
#define DC_HEIGHT(idx)  DcTerrainHeight(idx)
#define DC_LIGHT(idx)   DcTerrainLight(idx)
#else
#define DC_HEIGHT(idx)  BackTerrainHeight[idx]
#define DC_LIGHT(idx)   (&PrimaryTerrainLightStorage[(idx) * 3])
#endif
#include "stdafx.h"
#include "BufferedDraw.h"
#include "ImageCodec.h"
#include "IWindow.h"
#include "IFileSystem.h"
#include "Terrain.h"
#include "TerrainDraw.h"
#include "TerrainRenderer.h"
MU_VEC_TYPE(float, FloatVec);
MU_VEC_TYPE(int, IntVec);
MU_VEC_TYPE(unsigned char, ByteVec);
#include "RenderProfile.h"
#include "ITimer.h"
#include <cstdio>
#include "glad.h"
#include "GLFunctions.h"
#include "RenderState.h"
#include "Gfx.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <map>
#include <tuple>
#include "Text.h"
#include "globals.h"
#include "functions.h"
#include "Net.h"
#include "structs.h"
#include <cstdint>
#include "MuEmu.h"
#include "Camera.h"
#include "ResourceTables.h"
#include "ObjectRegistry.h"
#include "GuardedOperation.h"
#include "ItemDefines.h"
#include "UserSettings.h"
#include "Terrain_Render.h"
#include "ObjectPose.h"
#include "WorldEffects.h"
#include "RenderDerivedState.h"
#include "DrawDistance.h"
#include "Materials.h"
#include <optional>
#include <vector>
#include "ChatListBox.h"
#include "TextCore.h"
#include "Party.h"
#include "EntityName.h"
#include "NetText.h"
#include "RenderFxSnapshots.h"
#include "ObjectBounds.h"
#include "ISocket.h"
#include "IInput.h"
#include "ContentCatalog.h"
#include "RightClickMove.h"
#include "Camera3D.h"
#include "MapManager.h"

// Terrain.cpp
// Sistema de carga y renderizado de terreno — mapas del mundo
//
// Cubre:
//   Terrain_Clear          @ 0x004f6c60  (25 líneas)
//   Terrain_GetTileIndex   @ 0x004f6c40  (7 líneas)
//   Terrain_Load           @ 0x004f6f90  (57 líneas) — carga .att
//   TerrainHeight_Load     @ 0x004f7290  (215 líneas) — carga height + texture palette
//   Terrain_ComputeNormals @ 0x004f70b0  (52 líneas)
//   Terrain_ComputeLighting @ 0x004f71c0 (38 líneas)
//   TerrainObjects_Render  @ 0x004f7060  (18 líneas)
//   Terrain_HeightAtPos    @ 0x004f7500  (40 líneas) — interpolación bilineal
//   TerrainTile_Render     @ 0x004f7fb0  (101 líneas) — renderiza 1 tile
//   TerrainTile_Draw       @ 0x004f7a90  (25 líneas)  — quad OpenGL
//   Terrain_FrameUpdate    @ 0x004f95e0  (83 líneas)  — sun cycle + water anim
//   Terrain_Render         @ 0x004fd800  (250 líneas) — loop principal
//
// ── ESTRUCTURA DEL MAPA ───────────────────────────────────────────────────────
//
//   Mapa: 256 × 256 tiles = 65.536 celdas
//   Tile index: Terrain_GetTileIndex(x, y) = (y & 0xFF) * 0x100 + (x & 0xFF)
//   Tile (0,0) = esquina noroeste; tile (255,255) = sureste
//
//   Coordenadas mundo:
//     world_x = (grid_x + 0.5) * tile_size   (tile_size = GridToWorldScaleBits)
//     world_y = (grid_y + 0.5) * tile_size
//
//   Tamaño total del mapa: 256 * tile_size unidades de mundo
//
// ── ARRAYS GLOBALES DE TERRENO ────────────────────────────────────────────────
//
//   Nombre           | Address    | Tipo           | Contenido
//   ─────────────────┼────────────┼────────────────┼──────────────────────────────
//   TerrainMappingLayer1     | 0x80BB2B4  | byte[65536]    | texture_type_id por tile
//   TerrainMappingLayer2     | 0x80AB2B4  | byte[65536]    | atributo secundario por tile
//   TerrainMappingAlpha     | 0x834B608  | float[65536]   | altura por tile (de .att)
//   BackTerrainHeight     | 0x80CB2CC  | float[65536]   | altura por tile (de TerrainHeight)
//   BmpHeaderBuffer     | 0x838B800  | uint[270]      | paleta de texturas (IDs de OZJ)
//   TerrainNormalTable     | 0x7FEB288  | float[3×65536] | normales por tile (XYZ)
//   TerrainLightAmbientBuf     | 0x7EEB238  | float[]        | datos de luz/color ambiental
//   TerrainLightData     | 0x828B608  | float[3×65536] | color iluminado por tile
//   PrimaryTerrainLightStorage     | 0x81CB608  | float[3×?]     | colores tiles visibles (viewport)
//   WaterWaveHeightTable     | 0x7EAB200  | float[65536]   | offset de ola de agua por tile
//   TerrainNoiseTable     | 0x810B2CC  | float[65536]   | ruido aleatorio por tile (init)
//   LegacyTerrainObjTable     | 0x81CB2ED  | byte[?*8]      | array de objetos de terreno
//   DAT_083a021c     | 0x83A021C  | ptr[]          | display list de tiles visibles
//   TerrainTileIdxTL     | 0x7EAB1EC  | uint           | índice tile esquina TL (actual)
//   TerrainTileIdxTR     | 0x7EAB1F0  | uint           | índice tile esquina TR
//   TerrainTileIdxBL     | 0x7EAB1F4  | uint           | índice tile esquina BL
//   TerrainTileIdxBR     | 0x7EAB1F8  | uint           | índice tile esquina BR
//
// ── FORMATO DE ARCHIVO .ATT (terrain.att) ────────────────────────────────────
//
//   Cargado por Terrain_Load(path). Tamaño típico: ~196.609 bytes.
//
//   Offset      | Tamaño   | Contenido
//   ────────────┼──────────┼────────────────────────────────────────────────────
//   0x00000     | 1 byte   | version byte (ignorado)
//   0x00001     | 65.536 B | tile_attrib1 (256×256 bytes) → TerrainMappingLayer1
//   0x10001     | 65.536 B | tile_attrib2 (256×256 bytes) → TerrainMappingLayer2
//   0x20001     | 65.536 B | height bytes (256×256) → TerrainMappingAlpha (× height_scale1)
//
//   Lectura: loops de 0x4000 dwords (4 bytes por dword = 65536 bytes por sección).
//   height_scale1 = HeightNormScaleBits
//
// ── FORMATO DE ARCHIVO TERRAINHEIGHT ─────────────────────────────────────────
//
//   Cargado por TerrainHeight_Load(filename). Extensión: .OZB o sin extensión.
//   Tamaño típico: 0x10438 = 66.616 bytes.
//
//   Offset      | Tamaño   | Contenido
//   ────────────┼──────────┼────────────────────────────────────────────────────
//   0x000       | 0x438 B  | Texture palette: 0x10E dwords → BmpHeaderBuffer[270]
//   0x438       | 65.536 B | height bytes (256×256) → BackTerrainHeight (× height_scale2)
//
//   Si g_tex_ext_mode != 0: skip 4 bytes al inicio (header comprimido).
//   Si g_tex_ext_mode == 0: aplica SaveImage (decompression/CRC).
//   height_scale2 = 1.5f
//
//   Path: construido a partir de DataPathPrefix (prefix) + base_name + TerrainFileSuffix (suffix)
//         o Data2PathPrefix (fixed path cuando g_tex_ext_mode == 0)
//
// ── TERRAIN_GETTILEDINDEX (0x004f6c40) ────────────────────────────────────────
//
//   int Terrain_GetTileIndex(uint x, uint y):
//     return (y & 0xFF) * 0x100 + (x & 0xFF)
//     // Rango: 0..65535 = 0x0000..0xFFFF
//
// ── TERRAIN_CLEAR (0x004f6c60) ────────────────────────────────────────────────
//
//   void Terrain_Clear():
//     Para cada i in 0..65535:
//       TerrainMappingLayer1[i] = 0               // attrib1 = 0 (sin textura)
//       TerrainMappingLayer2[i] = 0xFF            // attrib2 = 0xFF (por defecto)
//       TerrainMappingAlpha[i] = 0.0f           // height = nivel cero
//       TerrainNoiseTable[i+1] = (rand() & 3) * SpriteSheetColStepBits  // ruido aleatorio
//
//   Nota: TerrainNoiseTable se inicializa con 0..3 * scale → variación de textura.
//
// ── TERRAIN_LOAD (0x004f6f90) ─────────────────────────────────────────────────
//
//   bool Terrain_Load(LPCSTR path):
//     Terrain_Clear()
//     fp = fopen(path, "rb")
//     if (!fp): return false
//
//     filesize = fsize(fp)
//     buffer = new byte[filesize]
//     fread(buffer, 1, filesize, fp)
//     fclose(fp)
//
//     // Sección 1: attrib1 (256×256 bytes como dwords)
//     src = buffer + 1
//     for 0x4000 veces: TerrainMappingLayer1[i] = *(dword*)src; src += 4
//
//     // Sección 2: attrib2
//     src = buffer + 0x10001
//     for 0x4000 veces: TerrainMappingLayer2[i] = *(dword*)src; src += 4
//
//     // Sección 3: heights → float
//     src = buffer + 0x20001
//     for cada float en TerrainMappingAlpha (65536 entradas):
//       TerrainMappingAlpha[i] = (float)*src++ * HeightNormScaleBits
//
//     delete buffer
//     return true
//
// ── TERRAINHEIGHT_LOAD (0x004f7290) ───────────────────────────────────────────
//
//   bool TerrainHeight_Load(char* param_1):
//     Construye path completo desde globals de ruta
//     fp = fopen(path, "rb")
//     if (!fp): MessageBox + error log; return false
//
//     if (g_tex_ext_mode != 0): fseek(fp, 4, SEEK_SET)  // skip compressed header
//
//     buffer = new byte[0x10438]
//     fread(buffer, 1, 0x10438, fp)
//     fclose(fp)
//
//     // Texture palette
//     src = buffer
//     for 0x10E veces: BmpHeaderBuffer[i] = *(dword*)src; src += 4
//
//     if (g_tex_ext_mode == 0): SaveImage(4, TerrainFileSuffix, param_1, buffer, 0x10438)
//
//     // Heights → float (256×256 = 65536 entradas)
//     src = buffer + 0x438
//     for row in 0..255:
//       for col in 0..255:
//         BackTerrainHeight[row*256 + col] = (float)*src++ * 1.5f
//
//     delete buffer
//     return true
//
//   SaveImage @ 0x00529130 = Terrain_Decompress o Terrain_CRC_Check
//
// ── TERRAIN_COMPUTENORMALS (0x004f70b0) ───────────────────────────────────────
//
//   void Terrain_ComputeNormals():
//     Para cada tile (x, y) en 0..255 × 1..255:
//       i  = (x & 0xFF) + (y & 0xFF) * 0x100   // tile actual
//       ir = (x+1 & 0xFF) + (y+1 & 0xFF) * 0x100  // tile diagonal
//
//       Toma 3 alturas de esquinas vecinas (BackTerrainHeight)
//       Triangle_ComputeNormal(pos_a, pos_b, pos_c, out_normal)  — cross product/normalización
//       → TerrainNormalTable[i*3..i*3+2] = (nx, ny, nz)
//
//   TerrainNormalTable = array de normales, float[3] por tile
//   Triangle_ComputeNormal @ 0x004fa4d0 = Vec3_CrossProduct(a, b, c, out)
//
// ── TERRAIN_COMPUTELIGHTING (0x004f71c0) ──────────────────────────────────────
//
//   void Terrain_ComputeLighting():
//     Para cada tile i en 0..65535:
//       // Dot product de normal con dirección de luz + componente ambiental
//       light = (normal.x + normal.y) * 0.5f - normal.z * 0.5f + 0.5f
//       light = clamp(light, FloatZeroBBits, 1.0f)  // [0.0, 1.0]
//
//       // Multiplica por color del canal de luz
//       TerrainLightData[i*3+0] = light * TerrainLightAmbientBuf[i*3+0]  // R
//       TerrainLightData[i*3+1] = light * TerrainLightAmbientBuf[i*3+1]  // G
//       TerrainLightData[i*3+2] = light * TerrainLightAmbientBuf[i*3+2]  // B
//
//   Input: TerrainNormalTable (normales), TerrainLightAmbientBuf (color/dirección de luz)
//   Output: TerrainLightData (color iluminado por tile)
//
// ── TERRAIN_FRAMEUPDATE (0x004f95e0) ──────────────────────────────────────────
//
//   void Terrain_FrameUpdate():
//     // 1. Copia colores iluminados al buffer de viewport actual
//     Para tiles (x,y) en cámara [FrustrumBoundMinX_1..FrustrumBoundMinY_1+3]:
//       PrimaryTerrainLightStorage[idx*3..+2] = TerrainLightData[tile_idx*3..+2]
//
//     // 2. Calcula ángulo solar (ciclo día/noche)
//     if (WeatherModeState == 0):
//       sun_cycle = 720.000 ms total     // día largo
//     else:
//       sun_cycle = 36.000 ms total      // día rápido (evento)
//     sun_angle = (GetTickCount() % cycle) * angulo_step
//
//     // 3. Anima agua (ondas sinusoidales)
//     Para tiles visibles en viewport:
//       WaterWaveHeightTable[tile_idx] = sin(tile_col * 5.0f + sun_angle) * 10.0f
//       (Para World==8 (Devias?): usa 50.0f en vez de 5.0f)
//
//   FrustrumBoundMinX_1  — tile X cámara (columna izquierda visible)
//   FrustrumBoundMinY_1  — tile Y cámara (fila superior visible)
//   WeatherModeState  — modo ciclo día/noche (0=normal, 1=rápido)
//   WaterWaveHeightTable  — water wave offsets (modifica altura Z del vertex de agua)
//
// ── TERRAIN_HEIGHATATPOS (0x004f7500) ─────────────────────────────────────────
//
//   float Terrain_HeightAtPos(float world_x, float world_y):
//     // Solo válido con SceneFlag == 5
//     col = (int)world_x  (tile column)
//     row = (int)world_y  (tile row)
//     frac_x = world_x - col
//     frac_y = world_y - row
//
//     // Lee 4 esquinas del tile (BackTerrainHeight)
//     h00 = BackTerrainHeight[col + row * 256]
//     h10 = BackTerrainHeight[(col+1) + row * 256]
//     h01 = BackTerrainHeight[col + (row+1) * 256]
//     h11 = BackTerrainHeight[(col+1) + (row+1) * 256]
//
//     // Bilinear interpolation
//     top    = h00 + (h10 - h00) * frac_y
//     bottom = h01 + (h11 - h01) * frac_y
//     return top + (bottom - top) * frac_x
//
//   Usada para: colisión cámara con terreno, entidades montadas, proyectiles
//
// ── TERRAINTILE_RENDER (0x004f7fb0) ───────────────────────────────────────────
//
//   void TerrainTile_Render(float tile_x, float tile_y, uint tile_param, uint rand_seed):
//     // TerrainFlag: modo de renderizado (2 = agua, otros = terreno normal)
//
//     Si TerrainFlag == 2 (agua):
//       Si las 4 alturas del tile <= FloatZeroBBits (= bajo el agua):
//         Si WaterRenderDisableFlag == 0 && no PvP sub-estado:
//           texture_id = TerrainMappingLayer1[tile_idx] + 0x32  // textura de agua
//           GL_BindTextureSlot(texture_id)
//           glTexCoord2f(uv_x, ...)
//           // Agrega offset de ola (WaterWaveHeightTable) a los vértices Y
//           glVertex3fv(vertex + wave_y)
//           glEnd(GL_QUADS)
//
//     Sino (terreno normal):
//       Si alguna altura del tile < 0 (borde agua-tierra):
//         texture_id = TerrainMappingLayer1[tile_idx]  // textura desde attrib1
//         Si attrib1 == 5: es_borde_agua = true
//       Sino:
//         texture_id = TerrainMappingLayer2[tile_idx]  // usa attrib2
//
//       TerrainTile_SetupVertices(texture_id, tile_x, tile_y, es_borde_agua, 0)
//       TerrainTile_Draw(texture_id)
//
//       Si World==7 (Atlans bajo el agua) && attrib2==5 && altura>0:
//         // Renderiza superficie del agua sobre el tile
//         animated_idx = WaterTextureNumber + 0x1E  // frame animado (mod 32 + 30)
//         TerrainTile_SetupVertices(animated_idx, ...)
//         TerrainTile_DrawWater(animated_idx)
//
//       Si tile tiene borde agua-tierra && alguna altura>0:
//         // Renderiza capa de transición tierra-agua
//         texture_id = TerrainMappingLayer2[tile_idx]
//         TerrainTile_SetupVertices(texture_id, ...)
//         TerrainTile_DrawTransition(texture_id)
//
//   TerrainMappingLayer1 tile attrib1 values known:
//     0..N  = índice de tipo de terreno (referencia a paleta BmpHeaderBuffer)
//     5     = borde de agua (usa lógica especial)
//
//   WaterTextureNumber = frame index mod 32 (del Game_MainLoop)
//                → tiles de agua usan índice animado 0x1E..0x3D
//
// ── TERRAINTILE_DRAW (0x004f7a90) ─────────────────────────────────────────────
//
//   void TerrainTile_Draw(int texture_id):
//     GL_BindTextureSlot(texture_id + 0x23)   // GL_BindTextureSlot
//     if (!TerrainNoDrawFlag):                 // no wireframe
//       glBegin(GL_QUADS)
//       for each corner (TL, TR, BR, BL):
//         glTexCoord2f(TerrainUvX[corner], TerrainUvY[corner])
//         glColor3fv(&PrimaryTerrainLightStorage[tile_idx * 0xC])  // color iluminado (stride 12 bytes)
//         glVertex3fv(&TilePickMinX[corner])          // posición 3D
//       glEnd()
//
//   Vertex buffer (precomputado por TerrainTile_SetupVertices):
//     TerrainUvX/23c/240/244/248/24c/250/254 = UV coords (8 floats)
//     TilePickMinX/264/270/27c = vertex positions (4 × vec3 = 12 floats)
//
// ── TERRAINOBJECTS_RENDER (0x004f7060) ────────────────────────────────────────
//
//   void TerrainObjects_Render():
//     // Itera array de objetos de terreno (rocks, trees, etc.)
//     obj_ptr = &LegacyTerrainObjTable
//     while (obj_ptr < 0x81cb60d):
//       if obj_ptr[-5] != 0:    // is_visible flag
//         RenderTerrainBitmap(
//           8,                  // tipo de objeto (8 = static prop)
//           obj_ptr[-1],        // object_type
//           *obj_ptr,           // object_subtype
//           (float)obj_ptr[1] * ObjectScaleFactor  // scale factor
//         )
//       obj_ptr += 8            // stride 8 bytes
//
//   Objeto terreno (stride 8 bytes):
//     -5: is_visible (byte)
//     -1: object_type (byte)
//     +0: object_subtype (byte)
//     +1: scale (byte) → float × ObjectScaleFactor
//
// ── TERRAIN_RENDER (0x004fd800) ───────────────────────────────────────────────
//
//   void Terrain_Render():
//     color_underwater = (World == 10) ? 0xC1200000 : 0.0f
//
//     Itera 8×8 bloques de tiles (local_20 y local_24):
//       Para cada bloque (tile_x=8, tile_y=8..):
//         uVar3 = TestFrustrum2D(tile_x, tile_y, -180.0)  // frustum cull
//         Si visible || CameraTopViewEnabled:
//           Para objetos en lista de ese bloque:
//             obj[+0x160] = TestFrustrum2D(...)  // cull por objeto
//             Si visible: TerrainTile_Render(...)
//             Si World==2 && entity_type==100:
//               // Render entity especial (NPC marker?) con CharData check
//
//   TestFrustrum2D @ 0x004f8ff0 = Frustum_TestSphere(x, y, z) → visible
//   CameraTopViewEnabled = force_render_all flag (debug)
//
// ── PIPELINE DE CARGA COMPLETO ────────────────────────────────────────────────
//
//   Al entrar a un nuevo mapa:
//   1. Terrain_Load("WorldN/terrain.att")     → attribs + alturas base
//   2. TerrainHeight_Load("WorldN/height...")  → paleta texturas + alturas finas
//   3. Terrain_ComputeNormals()               → normales por tile
//   4. Terrain_ComputeLighting()              → colores iluminados (bake)
//
//   Cada frame:
//   5. Terrain_FrameUpdate()                  → sun angle + water waves
//   6. Terrain_Render() (desde Game_RenderTick) → cull + draw tiles
//   7. TerrainObjects_Render()                → props estáticos
//
// ── CONSTANTES DE MUNDO ───────────────────────────────────────────────────────
//
//   GridToWorldScaleBits  — tile_size (grid→world): world_x = grid_x * tile_size
//   HalfScaleBits  — 0.5f (medio tile, offset de centro)
//   HeightNormScaleBits  — height_scale1 (para .att): altura en unidades mundo
//   1.5f  — height_scale2 (para TerrainHeight)
//   SpriteSheetColStepBits  — scale_noise (para ruido random, TerrainNoiseTable)
//   ObjectScaleFactor  — scale_objects (para objetos estáticos)
//   10.0f  — water_amplitude (amplitud de olas sinusoidales)
//   5.0f  — water_freq (frecuencia de ola, modo normal)
//   50.0f  — water_freq2 (frecuencia alternativa, World==8)
//   FloatZeroBBits  — 0.0f (nivel mínimo / superficie del agua)
//   1.0f  — 1.0f (máximo normalizado)
//   g_tex_ext_mode  — compressed_flag (0=no comprimido, 1=comprimido)
//   Data2PathPrefix  — fixed_path (ruta fija cuando no comprimido)
//   DataPathPrefix  — world_path_prefix (ej "World1/")
//   TerrainFileSuffix  — file_suffix (extensión de archivo)
//   WaterRenderDisableFlag  — disable_water_rendering flag
//   WeatherModeState  — fast_day_cycle flag (0=normal 720s, 1=rápido 36s)
//   TerrainNoDrawFlag  — wireframe_mode flag
//   TerrainFlag  — tile_render_mode (2=agua surface)
//
// ── CROSS-REFERENCE ───────────────────────────────────────────────────────────
//
//   Terrain_GetTileIndex   @ 0x004f6c40  — (y*256+x), usado en Combat.cpp
//   Terrain_Clear          @ 0x004f6c60
//   Terrain_Load           @ 0x004f6f90  — carga terrain.att
//   Terrain_ComputeNormals @ 0x004f70b0
//   TerrainObjects_Render  @ 0x004f7060
//   Terrain_ComputeLighting @ 0x004f71c0
//   TerrainHeight_Load     @ 0x004f7290  — carga height + texture palette
//   Terrain_HeightAtPos    @ 0x004f7500  — bilineal interp (usado para colisión)
//   TerrainTile_Draw       @ 0x004f7a90
//   TerrainTile_Render     @ 0x004f7fb0
//   TerrainTile_SetupVertices @ 0x004f7df0
//   TerrainTile_DrawWater  @ 0x004f7b80
//   TerrainTile_DrawWaterSurface @ 0x004f7ce0
//   TerrainObjects_DrawProp @ 0x004f8980
//   Terrain_FrameUpdate    @ 0x004f95e0
//   Terrain_Render         @ 0x004fd800
//   Frustum_TestSphere     @ 0x004f8ff0
//   Vec3_CrossProduct      @ 0x004fa4d0
//   Terrain_Decompress     @ 0x00529130
//   GL_BindTextureSlot         @ 0x00511480
//   Game_RenderTick        @ 0x00525A00  (llama Terrain_Render)


// InitTerrainMappingLayer @ 0x004F6C60 — Terrain_Clear: resets tile/height/noise arrays.
// Los símbolos son arrays reales en globals.cpp (el decomp accedía por dirección
// absoluta, fuera del símbolo) y el loop indexa normal.
//
// Layout (256x256 tile grid = 65536 entries):
//   TerrainMappingLayer1[i] = 0     (TileTex1 byte)
//   TerrainMappingLayer2[i] = 0xFF  (TileTex2 byte)
//   TerrainMappingAlpha[i] = 0.0f  (TerrainHeight)
//   TerrainNoiseTable[i] = (rand() & 3) * scale  (TerrainNoise per-tile UV jitter)
// IDA: FUN_004F6C60
void __cdecl Terrain_Clear(void) {
    MU_DC_TERRAIN_HEAP_INIT;
    for (int i = 0; i < 0x10000; ++i) {
        TerrainMappingLayer1[i] = 0;
        TerrainMappingLayer2[i] = 0xff;
        TerrainMappingAlpha[i] = 0.0f;
        unsigned int uVar1 = (unsigned int)rand() & 3u;     // 0..3
        TerrainNoiseTable[i]   = (float)(int)uVar1 * SpriteSheetColStep;
    }
}

// FUN_004f70b0 @ 0x004F70B0 — CreateTerrainNormal (per IDA decomp).
// Computes per-vertex normals for a 256x256 terrain grid using face-cross of
// 3 adjacent height samples; output is TerrainNormalTable (TerrainNormal, vec3 per
// vertex, 65536 vertices).
//
// Desviaciones del decomp: los 9 locals sueltos son arrays vec3 (MSVC no
// garantiza contigüidad en el stack) y el loop cuenta 256×256 vértices en vez de
// comparar contra la dirección absoluta 0x80ab288 (&SelectXF en el binario).
// IDA: FUN_004F70B0
void __cdecl CreateTerrainNormal(void) {
#if defined(__DREAMCAST__)
    return;   // pre-baked TerrainLightCells.bin
#endif
    float *pfVar5 = TerrainNormalTable;
    for (unsigned int yRow = 0; yRow < 256; ++yRow) {
        unsigned int yNext = yRow + 1;
        float fVar3 = (float)(int)yRow  * GridToWorldScale;
        float fVar4 = (float)(int)yNext * GridToWorldScale;
        int iVar6 = (int)(yNext & 0xffu) * 0x100;
        for (unsigned int xCol = 1; xCol <= 256; ++xCol) {
            float p1[3], p2[3], p3[3];
            // p2 = (x_curr, y_curr, height@(x_curr, y_curr))
            p2[0] = (float)(int)xCol * GridToWorldScale;
            p2[1] = fVar4;
            p2[2] = BackTerrainHeight[(xCol & 0xffu) + iVar6];
            // p1 = (x_curr, y_prev, height@(x_curr, y_prev))
            p1[0] = p2[0];
            p1[1] = fVar3;
            p1[2] = BackTerrainHeight[(xCol & 0xffu) + (yRow & 0xffu) * 0x100];
            // p3 = (x_prev, y_curr, height@(x_prev, y_curr))
            p3[0] = (float)(int)(xCol - 1) * GridToWorldScale;
            p3[1] = fVar4;
            p3[2] = BackTerrainHeight[((xCol - 1) & 0xffu) + iVar6];
            Triangle_ComputeNormal(p1, p2, p3, pfVar5);
            pfVar5 += 3;
        }
    }
}

// IDA: CreateTerrainLight (0x004F71C0)
// by lightmap (TerrainLightAmbientBuf) and clamps into TerrainLightData.
// IDA: FUN_004F71C0
void __cdecl CreateTerrainLight(void) {
#if defined(__DREAMCAST__)
    return;   // pre-baked TerrainLightCells.bin
#endif
    int iVar4 = 0;
    do {
        int iVar6 = 0x100;
        do {
            // TerrainNormalTable is float[3*n]: [0]=x,[4]=y(+4),[8]=z(+8) per vertex
            // Ghidra offsets: +0=x, +4=y (DAT_07feb28c), +8=z (DAT_07feb290)
            float fVar1 = ((*(float*)((char*)&TerrainNormalTable + iVar4) + *(float*)((char*)&TerrainNormalTable + iVar4 + 8)) *
                           HalfScale - *(float*)((char*)&TerrainNormalTable + iVar4 + 4) * HalfScale) + HalfScale;
            float fVar2 = FloatZeroB;
            if (FloatZeroB <= fVar1) {
                fVar2 = fVar1;
                if (1.0f < fVar1) fVar2 = 1.0f;
            }
            int iVar5 = 3;
            int iVar3 = iVar4;
            do {
                iVar4 = iVar3 + 4;
                iVar5--;
                *(float*)((char*)&TerrainLightData + iVar3) = fVar2 * *(float*)((char*)&TerrainLightAmbientBuf + iVar3);
                iVar3 = iVar4;
            } while (iVar5 != 0);
            iVar6--;
        } while (iVar6 != 0);
    } while (iVar4 < 0xc0000);
}

// FUN_004f7290 @ 0x004F7290 — OpenTerrainHeight(filename)
// Per IDA decomp (611 bytes).
//
// Lee TerrainHeight.bmp (66616 bytes = 1080-byte BMP header + 256x256 pixel
// bytes = 65536 bytes; total con padding = 66616). Convierte cada byte en
// `BackTerrainHeight[y*256+x] = byte * 1.5` y guarda el header en BMPHeader.
//
// Modos:
//   - g_tex_ext_mode == 0 (plain):     "Data2/<filename>"  ej "Data2/World3/TerrainHeight.bmp"
//   - g_tex_ext_mode != 0 (compressed): "Data/<name_no_ext>.ozb"
// IDA: FUN_004F7290
uint __cdecl OpenTerrainHeight(char *filename)
{
#if defined(__DREAMCAST__)
    if (!TerrainLightCache::Open(filename)) {
        printf("[DC] TERRAIN: failed to configure streamed height cache for %s", filename);
        return 0;
    }
    return 1;
#endif
    char FileName[256];
    char Text[256];

    if (g_tex_ext_mode != '\0') {
        // compressed mode: strip extension into Text, then "Data/<Text>.ozb"
        int v3 = 0;
        int plen = (int)strlen(filename);
        for (int i = 0; i < plen; ++i) {
            Text[i] = filename[i];
            if (filename[i] == '.') { v3 = i; break; }
            v3 = i + 1;
        }
        Text[v3 + 1] = 0;
        strcpy(FileName, "Data\\");
        strcat(FileName, Text);
        strcat(FileName, "ozb");        // aOzb in IDA
    } else {
        // plain mode: "Data2\\<filename>"
        strcpy(FileName, "Data2\\");
        strcat(FileName, filename);
    }

    FILE *fp = Platform::GetFileSystem().Open(FileName, "rb");
    if (!fp) {
        crt_sprintf(Text, "%s file not found.", FileName);
        CErrorReport_Write(&ErrorReportCtx, Text);
        if (gWindow.GetHwnd()) {
            Platform::GetWindow().ShowError(Text, nullptr, true, false);
            gWindow.RequestCloseApplication();
        }
        return 0;
    }
    if (g_tex_ext_mode != '\0') {
        fseek(fp, 4, SEEK_SET);  // skip 4-byte ozb header
    }
    unsigned char *Buffer = (unsigned char*)operator_new(66616);
    fread(Buffer, 1, 66616, fp);
    fclose(fp);

    // copy 1080-byte BMP header into BMPHeader global (BmpHeaderBuffer)
    memcpy(BmpHeaderBuffer, Buffer, 1080);

    // optional: persist decoded copy in plain mode (not implemented, original
    // calls SaveImage(4, "ozb", filename, Buffer, 66616)).

    // convert 256×256 bytes (after the 1080-byte header) to floats * 1.5
    float *dst = BackTerrainHeight;
    unsigned char *src = Buffer + 1080;
    for (int i = 0; i < 256 * 256; ++i) {
        dst[i] = (float)src[i] * 1.5f;
    }
    operator_delete(Buffer);
    return 1;
}

// SaveImage @ 0x00529130 — SaveImage (relabeled audit #10; was mislabeled
// "Terrain_Decompress / Terrain_CRC_Check"). Persists screenshot/texture data
// to disk depending on `mode`.  Stub passthrough.
void __cdecl SaveImage(int mode, int ext, int path, int buf)
{
    (void)mode; (void)ext; (void)path; (void)buf;
}

// Terrain_SetupCulling @ 0x004F9C20 — Terrain_SetupCulling: initialises raycast/frustum globals.
void __cdecl Terrain_SetupCulling(void) {
    TerrainHorizonClip = 0x47e;                  // short: horizon value
    *(DWORD*)&TerrainViewScale = 0x41000000u;  // float bits: 8.0f
    *(DWORD*)&TerrainLodScale = 0x3f800000u;  // float bits: 1.0f
}

// OpenJpegBuffer @ 0x00529360 — OpenJpegBuffer / Texture_LoadToBuf
// Loads OZJ/JPEG file, decompresses, converts each pixel component to float
// using HeightNormScale (1/255 normalization), stores into float* buffer at dst.
// Output: 3 floats per pixel (R, G, B), rows stored bottom-up (flipped).
void __cdecl OpenJpegBuffer(char *path, float* dst)
{
    // --- Path construction (same logic as OpenPNG) ---
    char full_path[256];
    if (g_tex_ext_mode == '\0') {
        strcpy(full_path, (const char*)Data2PathPrefix);
        strcat(full_path, path);
    } else {
        char basename[256];
        int dotPos = 0;
        int len = (int)strlen(path);
        for (int i = 0; i < len; i++) {
            basename[i] = path[i];
            if (path[i] == '.') { dotPos = i; break; }
        }
        basename[dotPos + 1] = '\0';
        strcpy(full_path, (const char*)DataPathPrefix);
        strcat(full_path, basename);
        strcat(full_path, "png");
    }

    // --- Open file ---
    FILE* f = Platform::GetFileSystem().Open(full_path, "rb");
    if (f == NULL) {
        char msg[256];
        sprintf(msg, "%s : File not exist!", full_path);
        CErrorReport__Write(0x55c9bf0, msg);
        CErrorReport__Write(0x55c9bf0, (char*)"\n");
        Platform::GetWindow().ShowError(msg, NULL, true, false);
        gWindow.RequestCloseApplication();
        return;
    }

    // TerrainLight writes into the fixed 256x256 RGB float array.
    ImageCodec::Image image;
    const bool decoded = ImageCodec::DecodePng(f, 3, 256, image);
    fclose(f);
    if (!decoded) {
        CErrorReport__Write(0x55c9bf0, (char*)"Invalid TerrainLight JPEG\n");
        return;
    }
    float* outFloat = dst;
    for (int y = image.height - 1; y >= 0; --y) {
        const unsigned char* row = image.pixels + y * image.width * 3;
        for (int x = 0; x < image.width * 3; ++x)
            *outFloat++ = (float)row[x] * HeightNormScale;
    }

}

// CharacterMoveSpeed @ 0x00454B00 — Entity_GetMoveRate(entity_ptr) → float10
// Returns movement speed rate based on entity state (+0x300 stamina, +0x2b8 class, +0x84 flag).
// IDA: CharacterMoveSpeed (0x00454B00)
float10 __cdecl CharacterMoveSpeed(CHARACTER* c)
{
  double result; // st7
  short v2; // dx
  short v3; // cx

  result = (double)AsCharacter(c)->MoveSpeed;
  if ( *(WORD *)&AsCharacter(c)->Object.Type != 390 || AsCharacter(c)->Object.Kind != 1 )
  {
    goto LABEL_12;
  }
  v2 = *(WORD *)&AsCharacter(c)->Wing.Type;
  if ( v2 == -1 && ((v3 = *(WORD *)&AsCharacter(c)->Helper.Type, v3 < 818) || v3 > 819) || AsCharacter(c)->SafeZone )
  {
    if ( AsCharacter(c)->Run < 0x28u )
    {
      result = 12.0;
      goto LABEL_12;
    }
  }
  else
  {
    AsCharacter(c)->Run = 40;
    if ( v2 == 789 )
    {
      result = 16.0;
      goto LABEL_12;
    }
  }
  result = 15.0;
LABEL_12:
  if ( (*(const BYTE *)(reinterpret_cast<const BYTE*>(c) + 120) & 2) == 2 )
  {
    return result * 0.5;
  }
  return result;
}


// Entrada legacy para la vtable; la ruta activa de Molt usa su muestra SIM.
void MoltSilhouette_DrawEdge(void *, float *, float *, float);
void __cdecl Obj_DrawEdge(void *obj, float *p1, float *p2) {
    MoltSilhouette_DrawEdge(obj, p1, p2, (float)((double)(rand() % 100) * 0.0099999998));
}

// addr: 0x0040A8F0  (sub_40A8F0 — VTable_DrawEdge)
// ported from IDA raw/0040A8F0_sub_40A8F0.c
// Draws one edge of a physics/collision hull as a textured glBegin(GL_QUADS) strip,
// using texture 494 and alpha-blend-minus. Widens the edge into a thin billboard
// quad by jittering perpendicular via Vec3_Cross/Vec3_Normalize (cross+normalize).
// Caller VTable_Release passes 3 args (obj, p1, p2); IDA disassembled with 5 where
// a4/a5 were unreferenced stack slots — safely omitted here.
void MoltSilhouette_DrawEdge(void *obj, float *p1, float *p2, float jitter) {
    // Forward-declares (defined later in this TU, not in functions.h).
    extern void __cdecl Vec3_Cross(float *a, float *b, float *out);
    char *this_ = (char *)obj;
    float v27, v28, v29, v30, v31, v32, v33, v34, v35;
    float v24, v25, v26;
    float v36, v37, v38;
    float t;
    float x, y, z;
    double v6, v10;

    BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);
    v27 = p2[0] - p1[0];
    v28 = p2[1] - p1[1];
    v29 = p2[2] - p1[2];
    {
        float tmp[3] = { v27, v28, v29 };
        v6 = (double)Vec3_Length(tmp);
    }
    float p1y = p1[1];
    float p1z = p1[2];
    v30 = p2[0];
    v34 = p1y;
    v31 = p2[1];
    v35 = p1z;
    float p2z = p2[2];
    v37 = (float)((50.0 - v6) * 0.0099999998);
    v10 = (double)p1[0];
    v28 = v31 - p1y;
    v29 = p2z - v35;
    v27 = (float)(((double)v30 - v10) * 0.1);
    v28 = v28 * 0.1f;
    v29 = v29 * 0.1f;
    v33 = (float)(v10 - (double)v27);
    v34 = p1y - v28;
    v35 = v35 - v29;
    v30 = v30 + v27;
    v31 = v31 + v28;
    v32 = p2z + v29;
    v36 = jitter;
    BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);
    GL_BindTextureSlot(494);            // BindTexture(494)
    GL_SetBlendSrcAlpha();                // EnableAlphaBlendMinus
    {
        float d[3] = { v27, v28, v29 };
        float cross[3] = { 0.0f, 0.0f, 0.0f };   // Vec3_Cross lo escribe (out param);
                                                 // inicializarlo saca el C4700 que tapaba
                                                 // los avisos reales.
        Vec3_Cross((float *)(this_ + 12), d, cross);
        v24 = cross[0]; v25 = cross[1]; v26 = cross[2];
        float nrm[3] = { v24, v25, v26 };
        Vec3_Normalize(nrm);
        v24 = nrm[0]; v25 = nrm[1]; v26 = nrm[2];
    }
    v24 = v24 * 10.0f;
    v25 = v25 * 10.0f;
    v26 = v26 * 10.0f;
    BufferedDraw::Begin(BufferedDraw::Primitive::Quads);
    t = v36 + v37;
    BufferedDraw::TexCoord2f(0.0f, t);
    z = v35 - v26;
    y = v34 - v25;
    x = v33 - v24;
    BufferedDraw::Vertex3f(x, y, z);
    v38 = 1.0f - v37 + v36;
    BufferedDraw::TexCoord2f(0.0f, v38);
    BufferedDraw::Vertex3f(v30 - v24, v31 - v25, v32 - v26);
    BufferedDraw::TexCoord2f(1.0f, v38);
    BufferedDraw::Vertex3f(v24 + v30, v25 + v31, v26 + v32);
    BufferedDraw::TexCoord2f(1.0f, t);
    BufferedDraw::Vertex3f(v24 + v33, v25 + v34, v26 + v35);
    BufferedDraw::End();
}

// Sin PCH: captura de la pasada independiente de globals de juego y de GL.
extern "C" void DbgLogPublic(const char*);
namespace TerrainDraw {
namespace pc_m1_1 {
bool requested=false,collecting=false,composition=true;
unsigned long long epoch=1;FrameData frame;Reference reference=nullptr;
TileVec tiles = MU_VEC_ZERO(TerrainDraw::Tile);
const char* status="Terreno: actual";
char lastFallback[160]{};
Platform::TimerStart start{};bool logging=false;int logMap=-1;
unsigned long long frames=0,tileCount=0,draws=0,fallbacks=0,composed=0,split=0,splitAlpha=0,splitFace=0,splitState=0,rejected=0,geometry=0,light=0,data=0;
void ResetLog() { lastFallback[0]=0;logging=false;frames=tileCount=draws=fallbacks=composed=split=splitAlpha=splitFace=splitState=rejected=geometry=light=data=0; }
}
using namespace pc_m1_1;
void Toggle() { requested=!requested;RenderProfile::RestartCapture();status=requested?"Terreno experimental: esperando pasada":"Terreno: actual";ResetLog(); }
void ToggleComposition() { composition=!composition;RenderProfile::RestartCapture();ResetLog(); }
bool Composition() { return composition; }
bool Requested() { return requested; }
bool Collecting() { return collecting; }
const char* Status() { return status; }
void InvalidateTextures() { ++epoch; }
void InvalidateBoundTexture() { if(TerrainRendererGL::BoundSourceTexture())++epoch; }
void InvalidateTexture(unsigned int handle) { if(TerrainRendererGL::SourceTexture(handle))++epoch; }
void Begin(FrameData next,Reference replay) {
    collecting=requested;tiles.clear();frame=next;frame.textureEpoch=epoch;frame.compose=composition;reference=replay;
}
void Submit(const Tile& tile) { if(collecting)tiles.push_back(tile); }
bool End() {
    if(!collecting)return true;collecting=false;
    const auto result=TerrainRendererGL::Draw(frame,tiles);
    if(!result.drawn && reference)for(const auto& tile:tiles)reference(tile,frame,true);
    if(result.drawn && !tiles.empty() && reference)reference(tiles.back(),frame,false);
    status=result.drawn?(result.composedTiles||result.rejectedTiles?"Terreno experimental: activo, fusion":"Terreno experimental: activo, dos pasadas"):result.reason;
    if(RenderProfile::active) {
        if(logMap!=frame.map){ResetLog();logMap=frame.map;}
        if(!result.drawn)snprintf(lastFallback,sizeof(lastFallback),"%s",result.reason);
        if(!logging) { start=Platform::GetTimer().Start();logging=true; }
        ++frames;tileCount+=tiles.size();draws+=result.draws;fallbacks+=result.drawn?result.referenceTiles:tiles.size();
        composed+=result.composedTiles;split+=result.splitTiles;splitAlpha+=result.splitAlpha;splitFace+=result.splitFace;splitState+=result.splitState;rejected+=result.rejectedTiles;
        geometry+=result.geometryBytes;light+=result.lightBytes;data+=result.dataBytes;
        if(Platform::GetTimer().Wait(start,0)>=2000) {
            char line[768];const auto n=static_cast<double>(frames);
            snprintf(line,sizeof(line),"PerfilR3 terreno: mapa=%d cuadros=%llu tiles=%.2f envios_nuevos=%.2f tiles_referencia=%.2f geometria_bytes=%.0f luz_bytes=%.0f datos_bytes=%.0f fusionados=%.2f doble_pasada=%.2f overlay_descartado=%.2f doble_alpha=%.2f doble_cara=%.2f doble_estado=%.2f composicion=%d motivo=\"%s\" ultima_referencia=\"%s\"",
                frame.map,static_cast<unsigned long long>(frames),tileCount/n,draws/n,fallbacks/n,geometry/n,light/n,data/n,composed/n,split/n,rejected/n,splitAlpha/n,splitFace/n,splitState/n,composition?1:0,result.drawn?"activo":result.reason,lastFallback);DbgLogPublic(line);ResetLog();
        }
    } else ResetLog();
    return result.drawn || reference!=nullptr;
}
void Release() { collecting=false;tiles.clear();TerrainRendererGL::Release();ResetLog(); }
}

// Sin PCH: todo acceso nuevo a GL queda dentro del backend.

extern "C" void DbgLogPublic(const char*);
#if !defined(__DREAMCAST__)
namespace TerrainRendererGL {
namespace pc_m2_1 {
// DESVIACION R3b: componer sólo cuando base y overlay cubren los mismos
// fragmentos. Las caras ocultas y estados especiales conservan dos pasadas.
GLuint program=0,vao=0,ebo=0,geometry=0,lighting=0,metadata=0;
int lightWidth=0,metadataRows=0;
int cachedMap=-1;float cachedScale=0;unsigned long long epoch=0;
FloatVec heights,positions = MU_VEC_ZERO(float);
MU_VEC_TYPE(TerrainDraw::Texture, TextureVec);
struct Page { GLuint name=0;int width=0,height=0,channels=0,filterMin=0,filterMag=0,wrapS=0,wrapT=0;float border[4];TextureVec sources; };
MU_VEC_TYPE(Page, PageVec); PageVec pages = MU_VEC_ZERO(Page);
char textureFailure[160]="Terreno: referencia (textura no admitida)";
struct Location { int page=0,layer=0; };
MU_MAP_TYPE(GLuint, Location, LocationMap); LocationMap locations = MU_MAP_ZERO(GLuint, Location);
struct Operation { const TerrainDraw::Tile* tile;Location texture;int mode;Location upper{}; };
MU_VEC_TYPE(Operation, OpVec);
const char* vertex=R"GLSL(#version 430 core
invariant gl_Position;
uniform mat4 uModelViewProjection,uModelView,uTextureMatrix;
layout(location=0) in vec4 position0;
layout(location=1) in vec4 position1;
layout(location=2) in vec4 position2;
layout(location=3) in vec4 position3;
uniform sampler2D lightData,drawData;
uniform int firstInstance;
out vec4 shade,upperShade;
out vec2 uv,upperUV;
out float fogDistance;
flat out vec2 layers;
flat out int operation;
vec4 fetchDraw(int i) { return texelFetch(drawData,ivec2(i%1024,i/1024),0); }
void main() {
    int corner=gl_VertexID;
    int record=(firstInstance+gl_InstanceID)*5;
    vec4 info=fetchDraw(record);
    operation=int(info.z);layers=info.xy;
    vec4 p=corner==0?position0:corner==1?position1:corner==2?position2:position3;
    int grid=int(p.w);
    vec4 light=texelFetch(lightData,ivec2(grid%256,grid/256),0);
    shade=operation==2?vec4(light.aaa,1):vec4(light.rgb,operation==1?light.a:1);
    upperShade=operation==4?vec4(light.aaa,1):light;
    // Limitar color primario antes de interpolar, igual que R3a.
    shade=clamp(shade,0,1);upperShade=clamp(upperShade,0,1);
    vec4 tex=fetchDraw(record+1+corner);
    uv=(uTextureMatrix*vec4(tex.xy,0,1)).xy;
    upperUV=(uTextureMatrix*vec4(tex.zw,0,1)).xy;
    vec4 pos=vec4(p.xyz,1);
    gl_Position=uModelViewProjection*pos;
    vec4 eye=uModelView*pos;
    // El cliente no activa planos de recorte de usuario (issue #240).
    fogDistance=abs(eye.z);
}
)GLSL";
const char* fragment=R"GLSL(#version 430 core
uniform sampler2DArray tiles,upperTiles;
uniform int fogMode;
uniform vec3 fogValues;
uniform vec4 fogColor;
uniform int alphaFunction;
uniform float alphaReference;
uniform bool waterNoFog;
uniform vec4 framebufferLevels;
in vec4 shade,upperShade;
in vec2 uv,upperUV;
in float fogDistance;
flat in vec2 layers;
flat in int operation;
out vec4 color;
vec4 fogged(vec4 c) {
    float f=1;
    if(fogMode==1) f=fogValues.y==fogValues.x?(fogDistance<=fogValues.y?1.0:0.0):(fogValues.y-fogDistance)/(fogValues.y-fogValues.x);
    if(fogMode==2) f=exp(-fogValues.z*fogDistance);
    if(fogMode==3) { float d=fogValues.z*fogDistance;f=exp(-d*d); }
    if(fogMode!=0)c.rgb=mix(fogColor.rgb,c.rgb,clamp(f,0.0,1.0));
    return c;
}

void main() {
    color=fogged(texture(tiles,vec3(uv,layers.x))*shade);
    // Alpha test de la capa superpuesta (antes, el test fijo de OpenGL).
    if(operation==1&&alphaFunction!=0){
        float a=color.a,r=alphaReference;int f=alphaFunction;
        bool pass=f==1?false:f==2?a<r:f==3?a==r:f==4?a<=r:f==5?a>r:f==6?a!=r:f==7?a>=r:true;
        if(!pass)discard;
    }
    if(operation<3)return;
    // La base ya habría pasado por UNORM antes del blend de la segunda capa.
    vec4 base=floor(clamp(color,0,1)*framebufferLevels+0.5)/max(framebufferLevels,vec4(1));
    if(framebufferLevels.a==0)base.a=1;
    vec4 upper=texture(upperTiles,vec3(upperUV,layers.y))*upperShade;
    if(operation==4) {
        if(!waterNoFog)upper=fogged(upper);
        color=base+upper;
    } else {
        upper=fogged(upper);
        // El CPU sólo admite esta variante cuando toda la capa pasa el test.
        // Si el umbral cruza el tile, se conserva el alpha test nativo R3a.
        color=upper*upper.a+base*(1-upper.a);
    }
}
)GLSL";
void Bind(unsigned target,GLuint name) { RenderProfileGL::ObserveTexture(target,name);glBindTexture(target,name); }
void Program(GLuint name) { RenderProfileGL::ObserveProgram(name);glUseProgram(name); }
// Bindings y pixel store que la pasada modifica; el estado de mezcla,
// profundidad y caras se guarda en la pila de atributos de RenderState.
struct Guard {
    GLint oldProgram=0,oldArray=0,oldBuffer=0,active=0,unpack=0,pack=0,packAlignment=4,unpackAlignment=4;
    struct Unit { GLint two=0,array=0,sampler=0; } units[4];
    Guard() {
        BufferedDraw::Suspend();
        Gfx::PushAttrib(Gfx::AttribEnable|Gfx::AttribColorBuffer|Gfx::AttribDepth);
        glGetIntegerv(GL_CURRENT_PROGRAM,&oldProgram);glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&oldArray);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&oldBuffer);glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
        glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&unpack);glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&pack);
        glGetIntegerv(GL_PACK_ALIGNMENT,&packAlignment);glGetIntegerv(GL_UNPACK_ALIGNMENT,&unpackAlignment);
        for(int i=0;i<4;++i) { glActiveTexture(GL_TEXTURE0+i);
            glGetIntegerv(GL_TEXTURE_BINDING_2D,&units[i].two);glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY,&units[i].array);
            glGetIntegerv(GL_SAMPLER_BINDING,&units[i].sampler);glBindSampler(i,0);
        }
        glBindBuffer(GL_PIXEL_PACK_BUFFER,0);glPixelStorei(GL_PACK_ALIGNMENT,1);
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);glPixelStorei(GL_UNPACK_ALIGNMENT,1);
    }
    ~Guard() {
        for(int i=0;i<4;++i) { glActiveTexture(GL_TEXTURE0+i);Bind(GL_TEXTURE_2D,units[i].two);Bind(GL_TEXTURE_2D_ARRAY,units[i].array);glBindSampler(i,units[i].sampler); }
        glActiveTexture(active);Program(oldProgram);glBindVertexArray(oldArray);glBindBuffer(GL_ARRAY_BUFFER,oldBuffer);
        glPixelStorei(GL_PACK_ALIGNMENT,packAlignment);glPixelStorei(GL_UNPACK_ALIGNMENT,unpackAlignment);
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER,unpack);glBindBuffer(GL_PIXEL_PACK_BUFFER,pack);
        BufferedDraw::Suspend();Gfx::PopAttrib();
    }
};
// Código del comparador para el shader (0 = sin test), como FragmentPipeline.
int AlphaCode(Gfx::Compare c) {
    switch(c){
    case Gfx::Compare::Never:return 1;case Gfx::Compare::Less:return 2;case Gfx::Compare::Equal:return 3;
    case Gfx::Compare::LessEqual:return 4;case Gfx::Compare::Greater:return 5;case Gfx::Compare::NotEqual:return 6;
    case Gfx::Compare::GreaterEqual:return 7;default:return 0;
    }
}
GLenum GLCompare(Gfx::Compare c) {
    switch(c){
    case Gfx::Compare::Never:return GL_NEVER;case Gfx::Compare::Less:return GL_LESS;case Gfx::Compare::Equal:return GL_EQUAL;
    case Gfx::Compare::LessEqual:return GL_LEQUAL;case Gfx::Compare::Greater:return GL_GREATER;case Gfx::Compare::NotEqual:return GL_NOTEQUAL;
    case Gfx::Compare::GreaterEqual:return GL_GEQUAL;default:return GL_ALWAYS;
    }
}
bool Init() {
    if(program)return true;
    GLuint shaders[2]{glCreateShader(GL_VERTEX_SHADER),glCreateShader(GL_FRAGMENT_SHADER)};
    const char* sources[2]{vertex,fragment};bool success=true;
    for(int i=0;i<2;++i) { glShaderSource(shaders[i],1,&sources[i],nullptr);glCompileShader(shaders[i]);GLint ok=0;glGetShaderiv(shaders[i],GL_COMPILE_STATUS,&ok);
        if(!ok) { char log[2048]{};glGetShaderInfoLog(shaders[i],sizeof(log),nullptr,log);DbgLogPublic(log);success=false; }
    }
    if(success) { program=glCreateProgram();for(auto s:shaders)glAttachShader(program,s);glLinkProgram(program);GLint ok=0;glGetProgramiv(program,GL_LINK_STATUS,&ok);success=ok!=0;
        if(!success) { char log[2048]{};glGetProgramInfoLog(program,sizeof(log),nullptr,log);DbgLogPublic(log);glDeleteProgram(program);program=0; }
    }
    for(auto s:shaders)glDeleteShader(s);if(!success)return false;
    glGenVertexArrays(1,&vao);glBindVertexArray(vao);glGenBuffers(1,&ebo);glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,ebo);
    const unsigned indices[]{0,1,2,0,2,3};glBufferData(GL_ELEMENT_ARRAY_BUFFER,sizeof(indices),indices,GL_STATIC_DRAW);
    glGenBuffers(1,&geometry);glBindBuffer(GL_ARRAY_BUFFER,geometry);
    for(GLuint c=0;c<4;++c){glEnableVertexAttribArray(c);glVertexAttribDivisor(c,1);}
    glGenTextures(1,&lighting);glGenTextures(1,&metadata);
    Program(program);
    glUniform1i(glGetUniformLocation(program,"tiles"),0);glUniform1i(glGetUniformLocation(program,"upperTiles"),1);
    glUniform1i(glGetUniformLocation(program,"lightData"),2);glUniform1i(glGetUniformLocation(program,"drawData"),3);
    return true;
}
bool TextureData(int unit,GLuint name,int w,int h,const float* data,bool create) {
    glActiveTexture(GL_TEXTURE0+unit);Bind(GL_TEXTURE_2D,name);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    if(create)glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA32F,w,h,0,GL_RGBA,GL_FLOAT,data);
    else glTexSubImage2D(GL_TEXTURE_2D,0,0,0,w,h,GL_RGBA,GL_FLOAT,data);
    GLint actualW=0,actualH=0;glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&actualW);glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&actualH);
    return actualW==w&&actualH==h;
}
void ClearPages() { for(auto& page:pages)glDeleteTextures(1,&page.name);pages.clear();locations.clear(); }
bool ReadSource(const TerrainDraw::Texture& source,Page& p) {
    if(!source.handle||!source.pixels||source.width<=0||source.height<=0||(source.channels!=3&&source.channels!=4))return false;
    glActiveTexture(GL_TEXTURE0);Bind(GL_TEXTURE_2D,source.handle);
    GLint w=0,h=0,r=0,g=0,b=0,a=0,base=0,internal=0;
    glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&w);glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&h);
    glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_RED_SIZE,&r);glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_GREEN_SIZE,&g);
    glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_BLUE_SIZE,&b);glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_ALPHA_SIZE,&a);
    glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_BASE_LEVEL,&base);glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_INTERNAL_FORMAT,&internal);
    if(w!=source.width||h!=source.height||r!=8||g!=8||b!=8||a!=(source.channels==4?8:0)||base!=0)return false;
    if(internal!=3&&internal!=4&&internal!=GL_RGB8&&internal!=GL_RGBA8)return false;
    // Las texturas anisotrópicas requieren incorporar ese sampler; no degradarlo.
    GLint extensions=0;glGetIntegerv(GL_NUM_EXTENSIONS,&extensions);
    for(int i=0;i<extensions;++i)if(strcmp((const char*)glGetStringi(GL_EXTENSIONS,i),"GL_EXT_texture_filter_anisotropic")==0) {
        // Con la opción de mipmaps la anisotropía es nuestra y la página la replica.
        GLfloat anisotropy=1;glGetTexParameterfv(GL_TEXTURE_2D,0x84FE,&anisotropy);if(anisotropy!=1&&!Gfx::TextureMipmaps())return false;break;
    }
    p.width=w;p.height=h;p.channels=source.channels;
    glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,&p.filterMin);glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,&p.filterMag);
    glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,&p.wrapS);glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,&p.wrapT);
    GLint compare=0,swizzle[4]{};glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_COMPARE_MODE,&compare);glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_SWIZZLE_RGBA,swizzle);
    const int identity[]{GL_RED,GL_GREEN,GL_BLUE,GL_ALPHA};
    if(compare!=GL_NONE||memcmp(identity,swizzle,sizeof(identity)))return false;
    if(p.filterMin!=GL_NEAREST&&p.filterMin!=GL_LINEAR&&!(Gfx::TextureMipmaps()&&p.filterMin==GL_LINEAR_MIPMAP_LINEAR))return false;
    glGetTexParameterfv(GL_TEXTURE_2D,GL_TEXTURE_BORDER_COLOR,p.border);
    auto wrap=[](int v){return v==GL_REPEAT||v==GL_CLAMP_TO_EDGE||v==GL_MIRRORED_REPEAT;};
    return wrap(p.wrapS)&&wrap(p.wrapT);
}
// Orden residente idéntico al recorrido de bloques 4x4 del 0.97k. Los huecos
// de culling cortan el lote: no se compactan/reenvían posiciones por cuadro.
size_t ResidentIndex(int x,int y) { return ((y/4)*64+x/4)*16+(y%4)*4+x%4; }
bool Same(const Page&a,const Page&b) { return a.width==b.width&&a.height==b.height&&a.channels==b.channels&&a.filterMin==b.filterMin&&a.filterMag==b.filterMag&&a.wrapS==b.wrapS&&a.wrapT==b.wrapT&&!memcmp(a.border,b.border,sizeof(a.border)); }
bool EnsureSources(const OpVec& ops,unsigned long long& bytes) {
    GLint limit=0;glGetIntegerv(GL_MAX_ARRAY_TEXTURE_LAYERS,&limit);
    IntVec dirty = MU_VEC_ZERO(int);
    for(const auto& op:ops) {
        const auto& t=op.mode==0?op.tile->base:op.tile->upper;
        Location* found=locations.find(t.handle);
        if(found) {
            const auto& old=pages[found->page].sources[found->layer];
            if(old.pixels!=t.pixels||old.width!=t.width||old.height!=t.height||old.channels!=t.channels)return false;
            continue;
        }
        Page description;if(!ReadSource(t,description)) {
            snprintf(textureFailure,sizeof(textureFailure),"Terreno: referencia (slot %d %dx%d C%d min=%d wrap=%d/%d)",t.slot,t.width,t.height,t.channels,description.filterMin,description.wrapS,description.wrapT);return false;
        }
        int index=-1;for(int i=0;i<(int)pages.size();++i)if(Same(pages[i],description)&&(int)pages[i].sources.size()<limit){index=i;break;}
        if(index<0) {index=(int)pages.size();pages.push_back(description);}
        auto& page=pages[index];locations[t.handle]={index,(int)page.sources.size()};page.sources.push_back(t);dirty.push_back(index);
    }
    for(size_t i=0;i<dirty.size();++i)
        for(size_t j=i+1;j<dirty.size();)
            if(dirty[j]==dirty[i]) dirty.erase_at(j); else ++j;
    glActiveTexture(GL_TEXTURE0);
    for(int i:dirty) { auto& p=pages[i];if(!p.name)glGenTextures(1,&p.name);Bind(GL_TEXTURE_2D_ARRAY,p.name);
        // DESVIACION: con la opción de mipmaps el terreno es trilineal con
        // anisotropía y amplía con filtro lineal, como el resto de lo 3D.
        const bool mipmaps=Gfx::TextureMipmaps();
        glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MIN_FILTER,mipmaps?GL_LINEAR_MIPMAP_LINEAR:p.filterMin);
        glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MAG_FILTER,mipmaps?GL_LINEAR:p.filterMag);
        if(mipmaps) {
            GLfloat anisotropy=0;glGetFloatv(0x84FF,&anisotropy);while(glGetError()!=GL_NO_ERROR){}
            if(anisotropy>1)glTexParameterf(GL_TEXTURE_2D_ARRAY,0x84FE,anisotropy<16?anisotropy:16);
        }
        glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_S,p.wrapS);glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_T,p.wrapT);
        glTexParameterfv(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_BORDER_COLOR,p.border);
        glTexImage3D(GL_TEXTURE_2D_ARRAY,0,p.channels==4?GL_RGBA8:GL_RGB8,p.width,p.height,(int)p.sources.size(),0,p.channels==4?GL_RGBA:GL_RGB,GL_UNSIGNED_BYTE,nullptr);
        GLint layers=0;glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY,0,GL_TEXTURE_DEPTH,&layers);if(layers!=(int)p.sources.size())return false;
        bytes+=(unsigned long long)p.width*p.height*p.channels*p.sources.size();
        // Importar la imagen real, incluso si otro emisor la actualizó sin
        // modificar el Buffer del bitmap. Sólo al crear/invalidar una página;
        // no hay readback en el camino estable de cada cuadro.
        ByteVec image = MU_VEC_ZERO(unsigned char); image.resize((size_t)p.width*p.height*p.channels); memset(image.data(),0,image.size());
        for(int j=0;j<(int)p.sources.size();++j) {
            Bind(GL_TEXTURE_2D,p.sources[j].handle);
            glGetTexImage(GL_TEXTURE_2D,0,p.channels==4?GL_RGBA:GL_RGB,GL_UNSIGNED_BYTE,image.data());
            glTexSubImage3D(GL_TEXTURE_2D_ARRAY,0,0,0,j,p.width,p.height,1,p.channels==4?GL_RGBA:GL_RGB,GL_UNSIGNED_BYTE,image.data());
        }
        if(mipmaps)glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    }
    return true;
}
// Las proyecciones dudosas no se aproximan: conservan el dibujo de dos capas.
bool FrontTile(const TerrainDraw::Tile& t,const float* view,const float* projection,int front,int cull) {
    if(cull==GL_FRONT_AND_BACK)return false;
    double clip[4][2]{};
    for(int c=0;c<4;++c) {
        double eye[4]{};for(int row=0;row<4;++row) {
            eye[row]=view[12+row];for(int k=0;k<3;++k)eye[row]+=view[k*4+row]*double(t.positions[c][k]);
        }
        double p[4]{};for(int row=0;row<4;++row)for(int k=0;k<4;++k)p[row]+=projection[k*4+row]*eye[k];
        if(!isfinite(p[3])||p[3]<=1e-6)return false;
        clip[c][0]=p[0]/p[3];clip[c][1]=p[1]/p[3];
    }
    const int triangles[2][3]{{0,1,2},{0,2,3}};
    for(const auto& tri:triangles) {
        const auto* a=clip[tri[0]];const auto* b=clip[tri[1]];const auto* c=clip[tri[2]];
        double area=(b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0]);
        if(!isfinite(area)||abs(area)<1e-6)return false;
        const bool facing=(area>0)==(front==GL_CCW);
        if((cull==GL_BACK&&!facing)||(cull==GL_FRONT&&facing))return false;
    }
    return true;
}
// Resultado constante del alpha test en todo el tile. El margen conserva
// el camino nativo alrededor del umbral, incluso con redondeo de 8 bits.
// Las texturas RGBA usan el intervalo conservador [0,1], sin leer la GPU.
int AlphaCoverage(const TerrainDraw::Tile& t,const TerrainDraw::FrameData& frame,int function,float reference) {
    if(function==GL_ALWAYS)return 1;if(function==GL_NEVER)return -1;
    float lo=1,hi=0;
    for(unsigned i:t.indices){const float a=MU_MAX(0.f,MU_MIN(1.f,frame.alpha[i]));lo=MU_MIN(lo,a);hi=MU_MAX(hi,a);}
    if(t.upper.channels!=3)lo=0;
    constexpr float margin=2.f/255.f;
    const bool below=hi<reference-margin,above=lo>reference+margin;
    switch(function) {
    case GL_LESS:case GL_LEQUAL:return below?1:above?-1:0;
    case GL_GREATER:case GL_GEQUAL:return above?1:below?-1:0;
    case GL_EQUAL:return below||above?-1:0;
    case GL_NOTEQUAL:return below||above?1:0;
    default:return 0;
    }
}
int Pipeline(int mode) { return mode>=3?3:mode; }

}
using namespace pc_m2_1;
TerrainDraw::Result Draw(const TerrainDraw::FrameData& f,const TileVec& tiles) {

    TerrainDraw::Result result;result.reason="Terreno: referencia (estado no admitido)";
    if(!Platform::GL43Ready()||!f.heights||!f.light||!f.alpha)return result;
    if(tiles.empty()){result.drawn=true;return result;}
    Guard guard;
    // DESVIACION: los estados especiales conservan la pasada completa actual;
    // nunca se redibuja una pasada que ya haya enviado una parte nueva.
    const auto& state=RenderState::Get();
    GLint sampleBuffers=0;glGetIntegerv(GL_SAMPLE_BUFFERS,&sampleBuffers);
    const float* matrix=RenderState::Top(Gfx::Matrix::Texture);
    if(guard.units[0].sampler){result.reason="Terreno: referencia (sampler ajeno)";return result;}
    if(guard.active!=GL_TEXTURE0){result.reason="Terreno: referencia (unidad activa)";return result;}
    if(state.depthFunction!=Gfx::Compare::LessEqual){result.reason="Terreno: referencia (depth distinto)";return result;}
    if(state.texEnv!=Gfx::TexEnv::Modulate){result.reason="Terreno: referencia (texture env)";return result;}
    if(RenderState::Enabled(Gfx::Cap::Lighting)){result.reason="Terreno: referencia (lighting)";return result;}
    if(glIsEnabled(GL_FRAMEBUFFER_SRGB)){result.reason="Terreno: referencia (sRGB)";return result;}
    if(sampleBuffers){result.reason="Terreno: referencia (multisampling)";return result;}
    if(matrix[3]!=0||matrix[7]!=0||matrix[15]!=1){result.reason="Terreno: referencia (UV proyectiva)";return result;}
    if(!Init()){result.reason="Terreno: referencia (shader no disponible)";return result;}
    OpVec ops = MU_VEC_ZERO(Operation);ops.reserve(tiles.size()*2);
    for(const auto& t:tiles) {
        if(t.x<0||t.y<0||t.x>=255||t.y>=255){result.reason="Terreno: referencia (borde de grilla)";return result;}
        const unsigned ids[]{(unsigned)(t.y*256+t.x),(unsigned)(t.y*256+t.x+1),(unsigned)((t.y+1)*256+t.x+1),(unsigned)((t.y+1)*256+t.x)};
        const float x=t.x*f.scale,y=t.y*f.scale;
        const float xy[4][2]{{x,y},{x+f.scale,y},{x+f.scale,y+f.scale},{x,y+f.scale}};
        for(int c=0;c<4;++c)if(t.indices[c]!=ids[c]||t.positions[c][0]!=xy[c][0]||t.positions[c][1]!=xy[c][1]||t.positions[c][2]!=f.heights[ids[c]]){result.reason="Terreno: referencia (geometria distinta)";return result;}
        ops.push_back({&t,{},0});if(t.layer!=TerrainDraw::Layer::None)ops.push_back({&t,{},t.layer==TerrainDraw::Layer::Water?2:1});
    }
    if(cachedMap!=f.map){heights.clear();cachedMap=f.map;ClearPages();}
    if(epoch!=f.textureEpoch){ClearPages();epoch=f.textureEpoch;}
    if(!EnsureSources(ops,result.dataBytes)){ClearPages();result.reason=textureFailure;return result;}
    GLint bits[4]{},equationRGB=0,equationAlpha=0,polygon[2]{},front=0,cull=0;
    const GLenum bitNames[]{GL_FRAMEBUFFER_ATTACHMENT_RED_SIZE,GL_FRAMEBUFFER_ATTACHMENT_GREEN_SIZE,GL_FRAMEBUFFER_ATTACHMENT_BLUE_SIZE,GL_FRAMEBUFFER_ATTACHMENT_ALPHA_SIZE};
    for(int i=0;i<4;++i)glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER,GL_BACK_LEFT,bitNames[i],bits+i);
    glGetIntegerv(GL_BLEND_EQUATION_RGB,&equationRGB);glGetIntegerv(GL_BLEND_EQUATION_ALPHA,&equationAlpha);
    glGetIntegerv(GL_POLYGON_MODE,polygon);glGetIntegerv(GL_FRONT_FACE,&front);glGetIntegerv(GL_CULL_FACE_MODE,&cull);
    const GLint alphaFunction=static_cast<GLint>(GLCompare(state.alphaFunction));const GLfloat alphaReference=state.alphaReference;
    const float* view=RenderState::Top(Gfx::Matrix::ModelView);const float* projection=RenderState::Top(Gfx::Matrix::Projection);
    const bool fusion=f.compose&&bits[0]==8&&bits[1]==8&&bits[2]==8&&(bits[3]==0||bits[3]==8)
        &&equationRGB==GL_FUNC_ADD&&equationAlpha==GL_FUNC_ADD&&polygon[0]==GL_FILL&&polygon[1]==GL_FILL
        &&!RenderState::Enabled(Gfx::Cap::StencilTest)&&!RenderState::Enabled(Gfx::Cap::PolygonSmooth)&&!RenderState::Enabled(Gfx::Cap::ColorLogicOp)
        &&!glIsEnabled(GL_SAMPLE_ALPHA_TO_COVERAGE)&&!glIsEnabled(GL_SAMPLE_ALPHA_TO_ONE);
    ops.clear();
    for(const auto& t:tiles) {
        const auto base=locations[t.base.handle];
        if(t.layer==TerrainDraw::Layer::None){ops.push_back({&t,base,0});continue;}
        const auto upper=locations[t.upper.handle];
        const int coverage=t.layer==TerrainDraw::Layer::Water?1:AlphaCoverage(t,f,alphaFunction,alphaReference);
        if(fusion&&coverage<0) {
            ops.push_back({&t,base,0});++result.rejectedTiles;
        } else if(fusion&&coverage>0&&FrontTile(t,view,projection,front,cull)) {
            ops.push_back({&t,base,t.layer==TerrainDraw::Layer::Water?4:3,upper});++result.composedTiles;
        } else {
            ops.push_back({&t,base,0});ops.push_back({&t,upper,t.layer==TerrainDraw::Layer::Water?2:1});++result.splitTiles;
            if(!fusion)++result.splitState;else if(coverage==0)++result.splitAlpha;else ++result.splitFace;
        }
    }
    if(heights.size()!=65536||cachedScale!=f.scale||memcmp(heights.data(),f.heights,65536*sizeof(float))) {
        heights.assign(f.heights,f.heights+65536);cachedScale=f.scale;positions.assign(65536*16,0);
        for(int y=0;y<255;++y)for(int x=0;x<255;++x) {
            const int ids[]{y*256+x,y*256+x+1,(y+1)*256+x+1,(y+1)*256+x};
            const float xx=x*f.scale,yy=y*f.scale;const float xy[4][2]{{xx,yy},{xx+f.scale,yy},{xx+f.scale,yy+f.scale},{xx,yy+f.scale}};
            for(int c=0;c<4;++c){float* p=&positions[ResidentIndex(x,y)*16+c*4];p[0]=xy[c][0];p[1]=xy[c][1];p[2]=heights[ids[c]];p[3]=(float)ids[c];}
        }
        glBindBuffer(GL_ARRAY_BUFFER,geometry);glBufferData(GL_ARRAY_BUFFER,positions.size()*sizeof(float),positions.data(),GL_STATIC_DRAW);
        GLint size=0;glGetBufferParameteriv(GL_ARRAY_BUFFER,GL_BUFFER_SIZE,&size);
        if(size!=(GLint)(positions.size()*sizeof(float))){heights.clear();result.reason="Terreno: referencia (memoria geometria)";return result;}
        result.geometryBytes=positions.size()*sizeof(float);
    }
    // Luz/alpha son datos de la SIM ya congelada: no se modifican sus pools.
    int firstRow=255,lastRow=0;
    for(const auto& tile:tiles){firstRow=MU_MIN(firstRow,tile.y);lastRow=MU_MAX(lastRow,tile.y+1);}
    FloatVec lights = MU_VEC_ZERO(float); lights.resize((lastRow-firstRow+1)*256*4); memset(lights.data(),0,lights.size()*sizeof(float));
    for(int i=firstRow*256;i<(lastRow+1)*256;++i){memcpy(lights.data()+(i-firstRow*256)*4,f.light+i*3,3*sizeof(float));lights[(i-firstRow*256)*4+3]=f.alpha[i];}
    glActiveTexture(GL_TEXTURE2);Bind(GL_TEXTURE_2D,lighting);
    if(!lightWidth){if(!TextureData(2,lighting,256,256,nullptr,true)){result.reason="Terreno: referencia (memoria luz)";return result;}lightWidth=256;}
    glTexSubImage2D(GL_TEXTURE_2D,0,0,firstRow,256,lastRow-firstRow+1,GL_RGBA,GL_FLOAT,lights.data());result.lightBytes=lights.size()*sizeof(float);
    const int rows=(int)((ops.size()*5+1023)/1024);FloatVec records = MU_VEC_ZERO(float);records.resize(rows*1024*4);memset(records.data(),0,records.size()*sizeof(float));
    for(size_t i=0;i<ops.size();++i) {const auto& op=ops[i];float* p=records.data()+i*20;p[0]=(float)op.texture.layer;p[1]=(float)op.upper.layer;p[2]=(float)op.mode;
        for(int c=0;c<4;++c){
            const int offset=op.mode>0&&op.mode<3?2:0;
            p[4+c*4]=op.tile->uv[c][offset];p[5+c*4]=op.tile->uv[c][offset+1];
            if(op.mode>=3){p[6+c*4]=op.tile->uv[c][2];p[7+c*4]=op.tile->uv[c][3];}
        }
    }
    if(!TextureData(3,metadata,1024,rows,records.data(),metadataRows!=rows)){metadataRows=0;result.reason="Terreno: referencia (memoria instancias)";return result;}metadataRows=rows;result.dataBytes+=records.size()*sizeof(float);
    glActiveTexture(GL_TEXTURE0);Program(program);glBindVertexArray(vao);
    const int fogMode=!RenderState::Enabled(Gfx::Cap::Fog)?0:state.fogMode==Gfx::FogMode::Linear?1:state.fogMode==Gfx::FogMode::Exp?2:3;
    const GLint first=glGetUniformLocation(program,"firstInstance"),fog=glGetUniformLocation(program,"fogMode");
    const GLint alphaLocation=glGetUniformLocation(program,"alphaFunction");
    glUniformMatrix4fv(glGetUniformLocation(program,"uModelViewProjection"),1,GL_FALSE,RenderState::ModelViewProjection());
    glUniformMatrix4fv(glGetUniformLocation(program,"uModelView"),1,GL_FALSE,view);
    glUniformMatrix4fv(glGetUniformLocation(program,"uTextureMatrix"),1,GL_FALSE,matrix);
    glUniform3f(glGetUniformLocation(program,"fogValues"),state.fogStart,state.fogEnd,state.fogDensity);
    glUniform4fv(glGetUniformLocation(program,"fogColor"),1,state.fogColor);
    glUniform1f(glGetUniformLocation(program,"alphaReference"),alphaReference);
    glUniform1i(glGetUniformLocation(program,"waterNoFog"),f.fogPolicy?1:0);
    glUniform4f(glGetUniformLocation(program,"framebufferLevels"),255,255,255,bits[3]?255.f:0.f);
    int lastMode=-1,lastPage=-1,lastUpper=-1;
    for(size_t begin=0;begin<ops.size();) {
        size_t end=begin+1;const auto& op=ops[begin];while(end<ops.size()&&Pipeline(ops[end].mode)==Pipeline(op.mode)&&ops[end].texture.page==op.texture.page
            &&(op.mode<3||ops[end].upper.page==op.upper.page)
            &&ResidentIndex(ops[end].tile->x,ops[end].tile->y)==ResidentIndex(op.tile->x,op.tile->y)+(end-begin))++end;
        // Este estado sólo vive dentro de la pasada; no toca el caché legacy.
        if(lastMode!=Pipeline(op.mode)) {
            Gfx::SetEnabled(Gfx::Cap::Blend,op.mode==1||op.mode==2);Gfx::SetEnabled(Gfx::Cap::CullFace,op.mode==0||op.mode>=3);
            Gfx::DepthMask(op.mode!=2);
            if(op.mode==1||op.mode==2)Gfx::BlendFunc(op.mode==1?Gfx::Factor::SrcAlpha:Gfx::Factor::One,op.mode==1?Gfx::Factor::OneMinusSrcAlpha:Gfx::Factor::One);
            glUniform1i(alphaLocation,op.mode==1?AlphaCode(state.alphaFunction):0);
            glUniform1i(fog,op.mode==2&&f.fogPolicy?0:fogMode);lastMode=Pipeline(op.mode);
        }
        if(lastPage!=op.texture.page){Bind(GL_TEXTURE_2D_ARRAY,pages[op.texture.page].name);lastPage=op.texture.page;}
        if(op.mode>=3&&lastUpper!=op.upper.page){
            glActiveTexture(GL_TEXTURE1);Bind(GL_TEXTURE_2D_ARRAY,pages[op.upper.page].name);glActiveTexture(GL_TEXTURE0);lastUpper=op.upper.page;
        }
        glBindBuffer(GL_ARRAY_BUFFER,geometry);
        for(GLuint c=0;c<4;++c)glVertexAttribPointer(c,4,GL_FLOAT,GL_FALSE,16*sizeof(float),
            reinterpret_cast<const void*>((ResidentIndex(op.tile->x,op.tile->y)*16+c*4)*sizeof(float)));
        glUniform1i(first,(int)begin);glDrawElementsInstanced(GL_TRIANGLES,6,GL_UNSIGNED_INT,nullptr,(GLsizei)(end-begin));RenderProfile::Draw(6*(end-begin),end-begin);
        ++result.draws;begin=end;
    }
    result.drawn=true;return result;
}
// DESVIACION: los uploads de texto/UI no invalidan las páginas del terreno.
// El caché vacío no consulta GL: la ruta actual apagada no paga este costo.
bool SourceTexture(unsigned int handle) { return locations.find(handle)!=nullptr; }
bool BoundSourceTexture() {

    if(locations.empty())return false;
    return SourceTexture(RenderState::Get().texture);
}
void Release() {

    if(!program)return;
    BufferedDraw::Suspend();ClearPages();glDeleteProgram(program);glDeleteVertexArrays(1,&vao);glDeleteBuffers(1,&ebo);
    glDeleteBuffers(1,&geometry);const GLuint textures[]{lighting,metadata};glDeleteTextures(2,textures);program=vao=ebo=geometry=lighting=metadata=0;
    heights.clear();positions.clear();cachedMap=-1;epoch=0;lightWidth=metadataRows=0;
}
}
#endif // !__DREAMCAST__

// Terrain_LegacyLoad.cpp

void __fastcall FUN_0045aaa0_impl(void *_this, char flags);
void __cdecl    ClothNode_ScalarDtor(void *_this, char flags);

void __fastcall Cloth_Integrate(int*, float);
int  __cdecl    Cloth_Solve(DWORD *a1);


extern "C" void DbgLogPublic(const char* msg);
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


// Terrain / map loaders (called from OpenWorld / Map_LoadResources)

// OpenTerrainMapping @ 0x004F6F90 — Terrain_LoadMap(path)
// Reads map file: skips 1 byte, copies 0x4000×4 bytes to TerrainMappingLayer1 (tile map),
// next 0x4000×4 bytes to TerrainMappingLayer2 (alt-tile), then 0x10000 height bytes → TerrainMappingAlpha as float.
//
// `EncTerrain%d.map` está encriptado con BuxConvert_1 (3-byte XOR rolling), igual
// que el .att (OpenTerrainAttribute); se descifra antes de parsear.
void __cdecl OpenTerrainMapping(const char *path) {
    Terrain_Clear(); // InitTerrainMappingLayer (IDA)
    FILE *f = crt_fopen(path, FopenModeRb);
    if (!f) {
        char d[256]; Platform::TextFormat(d, "TerrainMap LOAD FAIL: %s", path);
        DbgLogPublic(d);
        return;
    }
    crt_fseek((int*)f, 0, 2);
    unsigned int sz = (unsigned int)crt_ftell((char*)f);
    crt_fseek((int*)f, 0, 0);
    char *buf = (char*)operator_new(sz);
    if (!buf) { crt_fclose(f); return; }
    crt_fread(buf, 1, sz, (int*)f);
    crt_fclose(f);

    // Decrypt with MapFileDecrypt (16-byte rolling key + running counter).
    // Format post-decrypt: byte 0 = magic, bytes 1+ = 3 layers of 0x10000 bytes.
    MapFileDecrypt((BYTE*)buf, (int)sz);

    // El formato Enc tiene un byte extra de version flag:
    //   .map size = 0x30002 = 1(magic) + 1(version) + 3*0x10000(data)
    //   .obj size = 64324 = 1+1+2(count short)+30*2144 → count=0x0860
    // Por eso se lee desde buf+2 (el parser 0.85 leía desde buf+1).
    char *p = buf + 2;
    DWORD *dst = (DWORD*)TerrainMappingLayer1;
    for (int i = 0; i < 0x4000; i++) { *dst++ = *(DWORD*)p; p += 4; }
    dst = (DWORD*)TerrainMappingLayer2;
    for (int i = 0; i < 0x4000; i++) { *dst++ = *(DWORD*)p; p += 4; }
    // alpha bytes → float (per IDA 0.85: alpha[i] = byte * (1/255.0f))
    float *fDst = TerrainMappingAlpha;
    unsigned char *hSrc = (unsigned char*)p;
    for (int i = 0; i < 0x10000; i++) *fDst++ = (float)*hSrc++ * HeightNormScale;
    operator_delete(buf);
}

// OpenTerrainAttribute @ 0x004F6CE0 — OpenTerrainAttribute(FileName)
// Per IDA decompile (raw/004F6CE0_OpenTerrainAttribute.c, 442 bytes).
//
// Reads a 65539-byte .att file into a temp buffer, runs BuxConvert_1 (XOR
// descrambler with 3-byte key at BuxConvertXorKeyB), then memcpy bytes [+3..+65539]
// into the terrain wall array TerrainWallFlags (256×256). First byte must be 0,
// next short must be 0xFFFF (file marker). Per-world magic-byte check at
// known offsets validates the right map. Any byte >= 0x80 triggers Error.
unsigned char* TerrainWall = (unsigned char*)&TerrainWallFlags;
int __cdecl OpenTerrainAttribute(const char *FileName) {
    FILE *fp = Platform::GetFileSystem().Open(FileName, "rb");
    if (!fp) {
        // Falla en silencio: el caller prueba dos formatos (Terrain*.att y
        // EncTerrain*.att) y un MessageBox bloqueante impediría el fallback.
        char dbg[260];
        Platform::TextFormat(dbg, "OpenTerrainAttribute: file not found '%s'", FileName);
        DbgLogPublic(dbg);
        return 0;
    }
    fseek(fp, 0, SEEK_END);
    int iSize = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (iSize != 65539) {
        char dbg[260];
        Platform::TextFormat(dbg, "OpenTerrainAttribute: '%s' wrong size %d (expected 65539)",
                  FileName, iSize);
        DbgLogPublic(dbg);
        fclose(fp);
        return 0;
    }

    static unsigned char attBuf[65539];
    fread(attBuf, 65539, 1, fp);
    BuxConvert(attBuf, 65539);   // BuxConvert_1 (3-byte XOR key)

    memcpy(TerrainWall, attBuf + 3, 65536);

    bool Error = false;
    if (attBuf[0] != 0 || *(unsigned short*)(attBuf + 1) != 0xFFFF)
        Error = true;

    if (InGameModeFlag == '\0') {
        // Per-world magic byte check (sanity vs distributed .att files).
        switch (gMapManager.GetCurrentMap()) {
        case 0: if (TerrainWall[31623] != 5) Error = true; break;
        case 1: if (TerrainWall[30947] != 4) Error = true; break;
        case 2: if (TerrainWall[14288] != 5) Error = true; break;
        case 3: if (TerrainWall[30650] != 5) Error = true; break;
        case 4: if (TerrainWall[19393] != 5) Error = true; break;
        }
    }
    for (int i = 0; i < 65536; ++i) {
        if (TerrainWall[i] >= 0x80) { Error = true; break; }
    }

    if (Error) {
        // Desviación: en IDA una validación fallida mata el proceso; acá se sigue
        // con walkable=0 implícito.
        DbgLogPublic("OpenTerrainAttribute: validation Error (magic-byte mismatch or byte>=0x80)");
        fclose(fp);
        return 0;
    }
    fclose(fp);
    return 1;
}

// OpenObjectsEnc @ 0x004FFE70 — Terrain_LoadObjects(path)
// Reads .obj file: 2-byte count, then count×0x1e entries → calls CreateObject for each.
//
// `EncTerrain%d.obj` está encriptado con BuxConvert_1 (igual que el .att); se
// descifra antes de parsear.
void __cdecl OpenObjectsEnc(const char *path) {
    FILE *f = crt_fopen(path, FopenModeRb);
    if (!f) {
        // Text es un buffer local, como en IDA. Ghidra lo había decompilado como el
        // global DAT_083a0218, que en nuestro build es la celda 0 de la grilla de
        // buckets: escribir ahí rompe el recorrido de objetos.
        char Text[256];
        crt_sprintf(Text, "OpenObjectsEnc: file not found '%s'", path);
        DbgLogPublic(Text);
        return;
    }
    crt_fseek((int*)f, 0, 2);
    unsigned int sz = (unsigned int)crt_ftell((char*)f);
    crt_fseek((int*)f, 0, 0);
    char *buf = (char*)operator_new(sz);
    crt_fread(buf, 1, sz, (int*)f);
    crt_fclose(f);

    // Decrypt with MapFileDecrypt; format Enc post-decrypt: byte 0 = magic,
    // byte 1 = version flag, short[2..3] = count, entries from byte 4 (stride 30B).
    MapFileDecrypt((BYTE*)buf, (int)sz);

    int count = (int)*(short*)(buf + 2);
    // IDA 0x4FFE70 sólo chequea count > 0. El tope sale del tamaño del buffer
    // (header de 4 bytes + 30 por entrada) para no leer fuera; no poner un máximo
    // fijo: los conteos reales llegan a 9399 (Noria).
    int maxByBuf = ((int)sz - 4) / 30;
    if (count > maxByBuf) count = maxByBuf;
    if (count > 0) {
        short *p = (short*)(buf + 4);
        for (int i = 0; i < count; i++, p += 0xf) {
            float pos[3]  = { *(float*)(p+1), *(float*)(p+3), *(float*)(p+5) };
            float tgt[3]  = { *(float*)(p+7), *(float*)(p+9), *(float*)(p+0xb) };
            // El 4° arg de CreateObject es la escala del objeto: se lee como `*(float*)`,
            // igual que IDA, no como entero.
            CreateObject((int)*p, pos, tgt, *(float*)(p + 0xd));
        }
    }
    operator_delete(buf);
}

// OpenTerrainLight @ 0x004F7250 — Terrain_LoadLight(path)
// Loads TerrainLight.jpg into TerrainLightAmbientBuf (RGB float buffer, 256x256x3),
// then processes via FUN_004f70b0 / FUN_004f71c0.
void __cdecl OpenTerrainLight(const char *path) {
#if defined(__DREAMCAST__)
    if (!TerrainLightCache::Open(path)) {
        printf("[DC] TERRAIN: failed to configure offline light cache for %s", path);
        return;
    }
    printf("[DC] TERRAIN: light cache configured for %s", path);
    return;
#endif
    OpenJpegBuffer((char*)path, TerrainLightAmbientBuf);
    CreateTerrainNormal(); // FUN_004f70b0 (IDA)
    CreateTerrainLight(); // IDA: CreateTerrainLight (0x004F71C0)
}

// CreateTerrain @ 0x004F7270 — Terrain_LoadHeight(path)
// Sets flag, loads height bitmap, flushes.
void __cdecl CreateTerrain(const char *path) {
    LightMapEnableFlag = 1;
    OpenTerrainHeight((char*)path); // FUN_004f7290 (IDA)
    Terrain_SetupCulling();
}

// ClearItems @ 0x00502B80 — ClearItems / Map_InitEntities
// Limpia el flag "vivo" de cada slot del pool de GroundItem (GroundItemPool,
// 1000 slots × 0x204 bytes). Como IDA, arranca en `&Items[0][72]`: el flag vive
// en +72, que es el que leen Net_Process (0x20), Entity_Render y MoveItems.
void __cdecl ClearItems(void) {
    for (int i = 0; i < 1000; ++i) {
        GroundItemPool[i * GROUND_ITEM_STRIDE + 72] = 0;
    }
}

// DeleteNpcs @ 0x00509190 — Terrain_InitLayers
// Frees tile model slots (0xf604..0x11710), then frees sound channels 0x78..0xa9.
void __cdecl DeleteNpcs(void) {
    for (int slot = 0x14f; slot < 0x17c; ++slot)
        BMD__Release(AsModel(ModelsBase) + slot);
    for (int i = 0x78; i < 0xaa; i++) Sound_ReleaseBuffer(i); // IDA: FUN_00404AD0
}

// DeleteMonsters @ 0x00509880 — Terrain_InitWater
// Frees water model slots (0xc648..0xf604), then frees sound channels 0xaa..0x1a3.
void __cdecl DeleteMonsters(void) {
    for (int slot = 0x10e; slot < 0x14f; ++slot)
        BMD__Release(AsModel(ModelsBase) + slot);
    for (int i = 0xaa; i < 0x1a4; i++) Sound_ReleaseBuffer(i); // IDA: FUN_00404AD0
}

// OpenWorldModels @ 0x0050C4D0 — Map_LoadObjectModels
// Loads world-specific animated props + object models for current zone.
// (Scene_Objects.cpp tiene un port alternativo con strings distintos.)
void __cdecl OpenWorldModels(void) {
    char cVar2 = g_tex_ext_mode;
    if (InGameModeFlag != '\0') {
        // Test viewer (Config.ini [Test]): keep g_tex_ext_mode == 1 (Data/) so
        // terrain/textures resolve; mode 0 points at the non-existent Data2/.
        // Use Lorencia (map 0) to match the DC test scene at grid 125,125.
        const bool testScene = TestSceneMode != 0;
        if (!testScene) g_tex_ext_mode = '\0';
        gMapManager.SetCurrentMap(testScene ? (TestMapMode >= 0 ? TestMapMode : 0) : 7);
        // Legacy Atlans bypass: world-specific .smd props are not shipped and
        // the Actions[] fixups would write through null pointers, so skip.
        // The test viewer uses Lorencia (map 0), whose Object1 models load
        // by the normal AccessModel/OpenTexture path below — keep going so the
        // map objects have geometry.
        if (!testScene) return;
    }

    OpenPNG("Object8/drop01.jpg", 0x4d9, 0x2600, 0x2900, 0, '\x01');

    if (g_tex_ext_mode == '\0') {
        switch (gMapManager.GetCurrentMap()) {
        case 0:
            OpenModel((int)0xae, "Data2/Object1/Animal/", "bird.smd");
            OpenModel((int)0xb5, "Data2/Object1/Animal/", "fish.smd");
            break;
        case 1:
        case 4:
            OpenModel((int)0xd7, "Data2/Object2/", "DungeonStone.smd");
            OpenModel((int)0xb0, "Data2/Object2/", "Bat.smd");
            OpenModel((int)0xb1, "Data2/Object2/", "mouse.smd");
            break;
        case 3:
            OpenModel((int)0xaf, "Data2/Object1/Animal/", "butterfly.smd");
            break;
        case 5:
            OpenModel((int)0xe4, "Data2/Object6/", "Meteo.smd");
            OpenModel((int)0xe5, "Data2/Object6/", "Meteo.smd");
            OpenModel((int)0xe6, "Data2/Object6/", "Meteo.smd");
            OpenModel((int)0xe7, "Data2/Object6/", "Meteo.smd");
            OpenModel((int)0xe8, "Data2/Object6/", "Meteo.smd");
            OpenModel((int)0xea, "Data2/Monster/", "BossHead.smd");
            OpenModel((int)0xeb, "Data2/Object6/", "Princess.smd");
            break;
        case 6:
            OpenModel((int)0xb2, "Data2/Object7/", "SummonMonster.smd");
            *(unsigned char *)((uintptr_t)AsModel(ModelsBase + BMD_STRIDE * 178)->Actions + 0x1a) = 1;
            break;
        case 7:
            OpenModel((int)0xb6, "Data2/Object8/", "WaterMill.smd");
            OpenModel((int)0xb7, "Data2/Object8/", "BladedStatue.smd");
            OpenModel((int)0xb8, "Data2/Object8/", "Stairway.smd");
            OpenModel((int)0xb9, "Data2/Object8/", "Bridge.smd");
            OpenModel((int)0xba, "Data2/Object8/", "Trap01.smd");
            OpenModel((int)0xbb, "Data2/Object8/", "Trap02.smd");
            OpenModel((int)0xbc, "Data2/Object8/", "Trap03.smd");
            OpenModel((int)0xbd, "Data2/Object8/", "FireArrow.smd");
            for (int iVar7 = 0xbc; iVar7 < 0x69c; iVar7 += 0xbc)
                *(unsigned char *)((intptr_t)AsModel(ModelsBase + BMD_STRIDE * (181 + iVar7 / 0xbc))->Actions + 10) = 1;
            break;
        case 8:
            OpenModel((int)0xb3, "Data2/Object9/", "SandPillar.smd");
            break;
        case 10:
            OpenPNG("Effect/clouds.jpg",      0x4f4, 0x2601, 0x2900, 0, '\x01');
            OpenModel((int)0xb6, "Data2/Object11/", "cloud.smd");
            AccessModel(0xb6, "Data/Object11/", "cloud", -1);
            OpenTexture(0xb6, "Object11/", 0x2600, '\x01');
            OpenPNG("Effect/cloudLight.jpg",  0x4f5, 0x2601, 0x2900, 0, '\x01');
            break;
        case 0xb: case 0xc: case 0xd: case 0xe: case 0xf: case 0x10:
            OpenModel((int)0xb8, "Data2/Object12/", "Angel.smd");
            OpenModel((int)0x106, "Data2/Object12/", "gate_entrance.smd");
            OpenModel((int)0x107, "Data2/Object12/", "gate_entrance2.smd");
            OpenModel((int)0x104, "Data2/Object12/", "gate_left.smd");
            OpenModel((int)0x105, "Data2/Object12/", "gate_right.smd");
            OpenModel((int)0xb9, "Data2/Object12/", "shine.smd");
            OpenPNG("Effect/clouds.jpg", 0x4f4, 0x2601, 0x2900, 0, '\x01');
            LoadWaveFile(0x6e, "Data/Sound/iBloodCastle.wav", 1, '\0');
            g_tex_ext_mode = '\x01';
            break;
        }
    }

    // Object type texture/name registration (second pass, all maps)
    SetMaxTextures(0x69);
    switch (gMapManager.GetCurrentMap()) {
    case 0:
        AccessModel(0xae, "Data/Object1/", "bird", 1);
        OpenTexture(0xae, "Object1/", 0x2600, '\x01');
        AccessModel(0xb5, "Data/Object1/", "fish", 1);
        OpenTexture(0xb5, "Object1/", 0x2600, '\x01');
        break;
    case 1: case 4:
        AccessModel(0xd7, "Data/Object2/", "DungeonStone", 1);
        OpenTexture(0xd7, "Object2/", 0x2600, '\x01');
        AccessModel(0xb0, "Data/Object2/", "Bat", 1);
        OpenTexture(0xb0, "Object2/", 0x2600, '\x01');
        AccessModel(0xb1, "Data/Object2/", "mouse", 1);
        OpenTexture(0xb1, "Object2/", 0x2600, '\x01');
        break;
    case 3:
        AccessModel(0xaf, "Data/Object1/", "Butterfly", 1);
        OpenTexture(0xaf, "Object1/", 0x2600, '\x01');
        break;
    case 5:
        for (int i = 0xe4; i < 0xec; i++) {
            AccessModel(i, "Data/Object6/", "Meteo", i - 0xe3);
            OpenTexture(i, "Object6/", 0x2600, '\x01');
        }
        AccessModel(0xea, "Data/Object6/", "BossHead", 1);
        AccessModel(0xeb, "Data/Object6/", "Princess", 1);
        break;
    case 6:
        AccessModel(0xb2, "Data/Object7/", "SummonMonster", 1);
        OpenTexture(0xb2, "Object7/", 0x2600, '\x01');
        break;
    case 7:
        // IDA 0x50C4D0: ++v3; while (v3 - 181 < 9) loads 182..189
        // (Fish02..Fish09). Slot 190 is Ice01: loading its textures from
        // Object8 corrupts Ice Arrow for this map and subsequent maps.
        for (int i = 182; i < 190; ++i) {
            AccessModel(i, "Data/Object8/", "Fish", i - 0xb4);
            OpenTexture(i, "Object8/", 0x2600, '\x01');
        }
        // Texturas de agua de Atlans (IDA L175-199). Carga wt00..wt31 en Bitmaps[65..96] y además
        // copia el nombre corto en Bitmaps[n].FileName (offset 0 del slot,
        // stride 0x38), que es de donde lo lee el render de tiles de agua.
        // El "if (v5 >= &Bitmaps[75])" del decompile es simplemente v4 >= 10:
        // wt00..wt09 llevan cero a la izquierda, wt10..wt31 no.
        {
            char Buffer[64];
            for (int v4 = 0; v4 < 32; v4++) {
                const char* fmtFull = (v4 >= 10) ? "Object8/wt%d.jpg" : "Object8/wt0%d.jpg";
                Platform::TextFormatTruncated(Buffer, sizeof(Buffer), Platform::TruncateText, fmtFull, v4);
                OpenPNG(Buffer, v4 + 65, 0x2601, 0x2901, 0, '\0');

                const char* fmtLeaf = (v4 >= 10) ? "wt%d.jpg" : "wt0%d.jpg";
                Platform::TextFormatTruncated(Buffer, sizeof(Buffer), Platform::TruncateText, fmtLeaf, v4);
                Platform::TextCopy(&g_BitmapsRaw[(v4 + 65) * TEXTURE_STRIDE], Buffer, 0x20);
            }
        }
        break;
    case 8:
        OpenPNG("Object9/sand01.jpg",    0x494, 0x2601, 0x2901, 0, '\x01');
        OpenPNG("Object9/sand02.jpg",    0x495, 0x2601, 0x2901, 0, '\x01');
        OpenPNG("Object9/Impack03.jpg",  0x597, 0x2601, 0x2900, 0, '\x01');
        AccessModel(0xb3, "Data/Object9/", "SandPillar", 2);
        OpenTexture(0xb3, "Object9/", 0x2600, '\x01');
        break;
    case 10:
        // IDA 0050C4D0 L209-214 (segundo switch, el que corre siempre):
        //     OpenPNG("Effect\clouds.jpg",     0x4F4u, ...);
        //     AccessModelWithTextures(182, "Data\Object11", "cloud", -1);
        //     OpenTexture(182, "Object11\\", 9728, 1);
        //     OpenPNG("Effect\cloudLight.jpg", 0x4F5u, ...);
        //
        // Al port le faltaban las DOS texturas: solo las cargaba el PRIMER
        // switch, gateado por `g_tex_ext_mode == 0`, que ya no corre cuando se
        // llega a Icarus. La textura 1268 quedaba sin handle GL y las ~6800
        // nubes por frame se dibujaban invisibles.
        OpenPNG("Effect/clouds.jpg",     0x4f4, 0x2601, 0x2900, 0, '\x01');
        AccessModel(0xb6, "Data/Object11/", "cloud", -1);
        OpenTexture(0xb6, "Object11/", 0x2600, '\x01');
        OpenPNG("Effect/cloudLight.jpg", 0x4f5, 0x2601, 0x2900, 0, '\x01');
        break;
    case 0xb: case 0xc: case 0xd: case 0xe: case 0xf: case 0x10:
        // Blood Castle.  Port 1:1 de IDA 0x50C4D0 L228-242:
        //     AccessModelWithTextures(184, "Data\\Object12\\", "Crow", 1);
        //     OpenTexture(184, "Object12\\", 9728, 1);
        //     AccessModelWithTextures(262/263, "Data\\Object12\\", "Gate", 1/2);
        //     AccessModelWithTextures(260/261, "Data\\Object12\\", "StoneCoffin", 1/2);
        //     for (k=0;k<2;k++) OpenTexture(k+262, "Monster\\", 9728, 1);
        //     for (m=0;m<2;m++) OpenTexture(m+260, "Monster\\", 9728, 1);
        //     AccessModelWithTextures(185, "Data\\Object12\\", "Shine", 1);
        //     OpenTexture(185, "Object12\\", 9728, 1);
        AccessModel(0xb8, "Data/Object12/", "Crow", 1);
        OpenTexture(0xb8, "Object12/", 0x2600, '\x01');
        AccessModel(0x106, "Data/Object12/", "Gate", 1);
        AccessModel(0x107, "Data/Object12/", "Gate", 2);
        AccessModel(0x104, "Data/Object12/", "StoneCoffin", 1);
        AccessModel(0x105, "Data/Object12/", "StoneCoffin", 2);
        for (int k = 0; k < 2; ++k)
            OpenTexture(k + 0x106, "Monster/", 0x2600, '\x01');
        for (int m = 0; m < 2; ++m)
            OpenTexture(m + 0x104, "Monster/", 0x2600, '\x01');
        AccessModel(0xb9, "Data/Object12/", "Shine", 1);
        OpenTexture(0xb9, "Object12/", 0x2600, '\x01');
        // Van en este switch, fuera del `if (!unk_55A7C4)` interno, como en IDA
        // (0x50C4D0 L243-245): se ejecutan en cada entrada al mapa. El LoadWaveFile hace
        // falta para el `PlayBuffer(110, 0, 1)` del estado 0 del 0x9B (música del evento).
        OpenPNG("Effect/clouds.jpg", 0x4f4, 0x2601, 0x2900, 0, 1);
        LoadWaveFile(0x6e, "Data/Sound/iBloodCastle.wav", 1, 0);
        break;
    }

    // Object model loading for all maps (SetMaxTextures(0x2ee) then per-map loading)
    SetMaxTextures(0x2ee);
    if (gMapManager.GetCurrentMap() == 0) {
        // Lorencia (Object1) — load SMD models on first call
        if (g_tex_ext_mode == '\0') {
            OpenModel((int)0x00, "Data2/Object1/", "treesmall.smd");
            OpenModel((int)0x01, "Data2/Object1/", "treebig.smd");
            OpenModel((int)0x02, "Data2/Object1/", "treea_01.smd");
            OpenModel((int)0x03, "Data2/Object1/", "treea_02.smd");
            OpenModel((int)0x04, "Data2/Object1/", "treea_03.smd");
            OpenModel((int)0x05, "Data2/Object1/", "treea_04.smd");
            OpenModel((int)0x06, "Data2/Object1/", "treea_05.smd");
            OpenModel((int)0x07, "Data2/Object1/", "treea_06.smd");
            OpenModel((int)0x08, "Data2/Object1/", "treea_07.smd");
            OpenModel((int)0x09, "Data2/Object1/", "treea_08.smd");
            OpenModel((int)0x0a, "Data2/Object1/", "treea_09.smd");
            OpenModel((int)0x0b, "Data2/Object1/", "treea_10.smd");
            OpenModel((int)0x0c, "Data2/Object1/", "treea_11.smd");
            OpenModel((int)0x14, "Data2/Object1/", "grass_01.smd");
            OpenModel((int)0x15, "Data2/Object1/", "grass_02.smd");
            OpenModel((int)0x16, "Data2/Object1/", "grass_03.smd");
            OpenModel((int)0x17, "Data2/Object1/", "grass_04.smd");
            OpenModel((int)0x18, "Data2/Object1/", "grass_05.smd");
            OpenModel((int)0x19, "Data2/Object1/", "grass_06.smd");
            // IDA 0x0050C4D0: mushrooms are 26..27; stones are 30..34.
            // These IDs are consumed directly as Models[Object.Type].
            OpenModel((int)0x1a, "Data2/Object1/", "mushroom_01.smd");
            OpenModel((int)0x1b, "Data2/Object1/", "mushroom_02.smd");
            OpenModel((int)0x1e, "Data2/Object1/", "Ston_01.smd");
            OpenModel((int)0x1f, "Data2/Object1/", "Ston_02.smd");
            OpenModel((int)0x20, "Data2/Object1/", "Ston_03.smd");
            OpenModel((int)0x21, "Data2/Object1/", "Ston_04.smd");
            OpenModel((int)0x22, "Data2/Object1/", "Ston_05.smd");
            OpenModel((int)0x28, "Data2/Object1/", "stone_statue01.smd");
            OpenModel((int)0x29, "Data2/Object1/", "stone_statue02.smd");
            OpenModel((int)0x2a, "Data2/Object1/", "Angel_Stone.smd");
            OpenModel((int)0x2b, "Data2/Object1/", "steel_barred_door_side.smd");
            OpenModel((int)0x2c, "Data2/Object1/", "Tomb_arc.smd");
            LorenciaModelsLoadedFlag = 1;
            OpenModel((int)0x2d, "Data2/Object1/", "Tomb_cross.smd");
            OpenModel((int)0x2e, "Data2/Object1/", "TombStone.smd");
            OpenModel((int)0x32, "Data2/Object1/", "fire_light.smd");
            OpenModel((int)0x33, "Data2/Object1/", "Fire_Light_01.smd");
            OpenModel((int)0x34, "Data2/Object1/", "Fire.smd");
            OpenModel((int)0x37, "Data2/Object1/", "dungeon_gate_01.smd");
            OpenModel((int)0x3a, "Data2/Object1/", "Drum.smd");
            OpenModel((int)0x3b, "Data2/Object1/", "Treasure_Chest.smd");
            OpenModel((int)0x3c, "Data2/Object1/", "ship.smd");
            OpenModel((int)0x38, "Data2/Object1/", "monster_a.smd");
            OpenModel((int)0x39, "Data2/Object1/", "monster_b.smd");
            OpenModel((int)0x41, "Data2/Object1/", "steel_barred_wall01.smd");
            OpenModel((int)0x42, "Data2/Object1/", "steel_barred_wall02.smd");
            OpenModel((int)0x43, "Data2/Object1/", "steel_barred_wall03.smd");
            OpenModel((int)0x44, "Data2/Object1/", "steel_barred_door.smd");
            OpenModel((int)0x45, "Data2/Object1/", "wall_01.smd");
            OpenModel((int)0x46, "Data2/Object1/", "wall_02.smd");
            OpenModel((int)0x47, "Data2/Object1/", "wall_03.smd");
            OpenModel((int)0x48, "Data2/Object1/", "wall_04.smd");
            OpenModel((int)0x49, "Data2/Object1/", "wall_05.smd");
            OpenModel((int)0x4a, "Data2/Object1/", "wall_06.smd");
            OpenModel((int)0x4b, "Data2/Object1/", "c_wall01.smd");
            OpenModel((int)0x4c, "Data2/Object1/", "c_wall02.smd");
            OpenModel((int)0x4d, "Data2/Object1/", "c_wall03.smd");
            OpenModel((int)0x4e, "Data2/Object1/", "c_wall04.smd");
            OpenModel((int)0x4f, "Data2/Object1/", "c_wall05.smd");
            OpenModel((int)0x50, "Data2/Object1/", "bridge_01.smd");
            OpenModel((int)0x51, "Data2/Object1/", "fence_01.smd");
            OpenModel((int)0x52, "Data2/Object1/", "fence_02.smd");
            OpenModel((int)0x53, "Data2/Object1/", "fence_03.smd");
            OpenModel((int)0x54, "Data2/Object1/", "fence_04.smd");
            OpenModel((int)0x55, "Data2/Object1/", "bridge_stone.smd");
            OpenModel((int)0x5a, "Data2/Object1/", "StreetLight.smd");
            OpenModel((int)0x5b, "Data2/Object1/", "cannon_01.smd");
            OpenModel((int)0x5c, "Data2/Object1/", "cannon_02.smd");
            OpenModel((int)0x5d, "Data2/Object1/", "cannon_03.smd");
            OpenModel((int)0x5f, "Data2/Object1/", "badge_01.smd");
            OpenModel((int)0x60, "Data2/Object1/", "signboard_01.smd");
            OpenModel((int)0x61, "Data2/Object1/", "signboard_02.smd");
            OpenModel((int)0x62, "Data2/Object1/", "carriage_01.smd");
            OpenModel((int)0x63, "Data2/Object1/", "carriage_02.smd");
            OpenModel((int)0x64, "Data2/Object1/", "carriage_03.smd");
            OpenModel((int)0x65, "Data2/Object1/", "carriage_04.smd");
            OpenModel((int)0x66, "Data2/Object1/", "straw_01.smd");
            OpenModel((int)0x67, "Data2/Object1/", "straw_02.smd");
            OpenModel((int)0x69, "Data2/Object1/", "waterspout.smd");
            OpenModel((int)0x6a, "Data2/Object1/", "jar_01.smd");
            OpenModel((int)0x6b, "Data2/Object1/", "jar_02.smd");
            OpenModel((int)0x6c, "Data2/Object1/", "jar_03.smd");
            OpenModel((int)0x6d, "Data2/Object1/", "jar_04.smd");
            OpenModel((int)0x6e, "Data2/Object1/", "hanging_01.smd");
            OpenModel((int)0x6f, "Data2/Object1/", "stair_01.smd");
            OpenModel((int)0x73, "Data2/Object1/", "house_01.smd");
            OpenModel((int)0x74, "Data2/Object1/", "house_02.smd");
            OpenModel((int)0x75, "Data2/Object1/", "house_03.smd");
            OpenModel((int)0x76, "Data2/Object1/", "house_04.smd");
            OpenModel((int)0x77, "Data2/Object1/", "house_05.smd");
            OpenModel((int)0x78, "Data2/Object1/", "tent_01.smd");
            OpenModel((int)0x79, "Data2/Object1/", "house_wall_01.smd");
            OpenModel((int)0x7a, "Data2/Object1/", "house_wall_02.smd");
            OpenModel((int)0x7b, "Data2/Object1/", "house_wall_03.smd");
            OpenModel((int)0x7c, "Data2/Object1/", "house_wall_04.smd");
            OpenModel((int)0x7d, "Data2/Object1/", "house_wall_05.smd");
            OpenModel((int)0x7e, "Data2/Object1/", "house_wall_06.smd");
            OpenModel((int)0x7f, "Data2/Object1/", "house_etc_01.smd");
            OpenModel((int)0x80, "Data2/Object1/", "house_etc_02.smd");
            OpenModel((int)0x81, "Data2/Object1/", "house_etc_03.smd");
            OpenModel((int)0x82, "Data2/Object1/", "light_01.smd");
            OpenModel((int)0x83, "Data2/Object1/", "light_02.smd");
            OpenModel((int)0x84, "Data2/Object1/", "light_03.smd");
            OpenModel((int)0x85, "Data2/Object1/", "posebox_01.smd");
            OpenModel((int)0x8c, "Data2/Object1/", "furniture_01.smd");
            OpenModel((int)0x8d, "Data2/Object1/", "furniture_02.smd");
            OpenModel((int)0x8e, "Data2/Object1/", "furniture_03.smd");
            OpenModel((int)0x8f, "Data2/Object1/", "furniture_04.smd");
            OpenModel((int)0x90, "Data2/Object1/", "furniture_05.smd");
            OpenModel((int)0x91, "Data2/Object1/", "furniture_06.smd");
            OpenModel((int)0x92, "Data2/Object1/", "furniture_07.smd");
            OpenModel((int)0x96, "Data2/Object1/", "candle.smd");
            OpenModel((int)0x97, "Data2/Object1/", "beer_01.smd");
            OpenModel((int)0x98, "Data2/Object1/", "beer_02.smd");
            OpenModel((int)0x99, "Data2/Object1/", "beer_03.smd");
        }
        // IDA OpenWorldModels (0x50C4D0): la tabla de BMD de Object1 sigue al bloque
        // opcional de SMD. Se conservan los IDs de modelo originales y todas sus
        // entradas; los nombres SMD difieren (jar_01.smd es Well01.bmd, por ejemplo).
        struct LorenciaSlot { int slot; const char* bmd; };
        static const LorenciaSlot lorenciaSlots[] = {
            // Trees (slots 0x00..0x0c → Tree01..Tree13)
            { 0x00, "Tree01" }, { 0x01, "Tree02" },
            { 0x02, "Tree03" }, { 0x03, "Tree04" }, { 0x04, "Tree05" },
            { 0x05, "Tree06" }, { 0x06, "Tree07" }, { 0x07, "Tree08" },
            { 0x08, "Tree09" }, { 0x09, "Tree10" }, { 0x0a, "Tree11" },
            { 0x0b, "Tree12" }, { 0x0c, "Tree13" },
            // IDA: ocho modelos de pasto, slots 20..27.
            { 0x14, "Grass01" }, { 0x15, "Grass02" }, { 0x16, "Grass03" },
            { 0x17, "Grass04" }, { 0x18, "Grass05" }, { 0x19, "Grass06" },
            { 0x1a, "Grass07" }, { 0x1b, "Grass08" },
            // Stones — IDA 0x0050C4D0: object/model IDs 30..34 (0x1e..0x22).
            // The .obj record type is used directly as the Models[] index by
            // Draw_RenderObject (0x004FAE00); these are not file ordinals.
            { 0x1e, "Stone01" }, { 0x1f, "Stone02" }, { 0x20, "Stone03" },
            { 0x21, "Stone04" }, { 0x22, "Stone05" },
            // Statues / Tomb
            { 0x28, "StoneStatue01" }, { 0x29, "StoneStatue02" },
            { 0x2a, "StoneStatue03" },
            { 0x2b, "SteelStatue01" },
            { 0x2c, "Tomb01" }, { 0x2d, "Tomb02" }, { 0x2e, "Tomb03" },
            // Fire / Light
            { 0x32, "FireLight01" }, { 0x33, "FireLight02" },
            { 0x34, "Bonfire01" },
            // Merchant animals
            { 0x38, "MerchantAnimal01" }, { 0x39, "MerchantAnimal02" },
            // Doungeon / drum / chest / ship
            { 0x37, "DoungeonGate01" },
            { 0x3a, "TreasureDrum01" }, { 0x3b, "TreasureChest01" },
            { 0x3c, "Ship01" },
            // Steel barred wall variants → SteelWall + SteelDoor in distrib
            { 0x41, "SteelWall01" }, { 0x42, "SteelWall02" },
            { 0x43, "SteelWall03" }, { 0x44, "SteelDoor01" },
            // Town walls → StoneWall in distrib (no plain Wall*.bmd)
            { 0x45, "StoneWall01" }, { 0x46, "StoneWall02" }, { 0x47, "StoneWall03" },
            { 0x48, "StoneWall04" }, { 0x49, "StoneWall05" }, { 0x4a, "StoneWall06" },
            // Castle/city walls → StoneMuWall in distrib (only 4 exist)
            { 0x4b, "StoneMuWall01" }, { 0x4c, "StoneMuWall02" },
            { 0x4d, "StoneMuWall03" }, { 0x4e, "StoneMuWall04" },
            // Bridge / fence
            { 0x50, "Bridge01" }, { 0x55, "BridgeStone01" },
            { 0x51, "Fence01" }, { 0x52, "Fence02" },
            { 0x53, "Fence03" }, { 0x54, "Fence04" },
            // Streetlight / cannon
            { 0x5a, "StreetLight01" },
            { 0x5b, "Cannon01" }, { 0x5c, "Cannon02" }, { 0x5d, "Cannon03" },
            { 0x5f, "Curtain01" },
            // Signboard → Sign in distrib
            { 0x60, "Sign01" }, { 0x61, "Sign02" },
            // Carriage
            { 0x62, "Carriage01" }, { 0x63, "Carriage02" },
            { 0x64, "Carriage03" }, { 0x65, "Carriage04" },
            // Paja / caño de agua / pozos (IDs de modelo de IDA 106..109).
            { 0x66, "Straw01" }, { 0x67, "Straw02" },
            { 0x69, "Waterspout01" },
            { 0x6a, "Well01" }, { 0x6b, "Well02" },
            { 0x6c, "Well03" }, { 0x6d, "Well04" },
            // Hanging / stair
            { 0x6e, "Hanging01" }, { 0x6f, "Stair01" },
            // Houses (0x73..0x77 → House01..House05)
            { 0x73, "House01" }, { 0x74, "House02" }, { 0x75, "House03" },
            { 0x76, "House04" }, { 0x77, "House05" },
            { 0x78, "Tent01" },
            // House walls
            { 0x79, "HouseWall01" }, { 0x7a, "HouseWall02" }, { 0x7b, "HouseWall03" },
            { 0x7c, "HouseWall04" }, { 0x7d, "HouseWall05" }, { 0x7e, "HouseWall06" },
            // House etc
            { 0x7f, "HouseEtc01" }, { 0x80, "HouseEtc02" }, { 0x81, "HouseEtc03" },
            // Light / posebox per IDA AccessModel slots
            { 0x82, "Light01" }, { 0x83, "Light02" }, { 0x84, "Light03" },
            { 0x85, "PoseBox01" },
            // Furniture lives in 0x8c..0x92 in the original Object1 table
            { 0x8c, "Furniture01" }, { 0x8d, "Furniture02" }, { 0x8e, "Furniture03" },
            { 0x8f, "Furniture04" }, { 0x90, "Furniture05" }, { 0x91, "Furniture06" },
            { 0x92, "Furniture07" },
            // Beer / Candle / Bonfire
            { 0x96, "Candle01" },
            { 0x97, "Beer01" }, { 0x98, "Beer02" }, { 0x99, "Beer03" },
            // Bird/Fish/Butterfly handled by switch case 0 explicit calls above
        };
        for (size_t i = 0; i < sizeof(lorenciaSlots)/sizeof(lorenciaSlots[0]); ++i) {
            int slotIdx = lorenciaSlots[i].slot;
            char* slotPtr = (char*)((uintptr_t)ModelsBase + (uintptr_t)BMD_STRIDE * slotIdx);
            if (AsModel(slotPtr)->NumBones > 0) continue;  // already loaded (e.g. SMD worked)
            AccessModel(slotIdx, "Data/Object1/", lorenciaSlots[i].bmd, -1);
        }

        // Register all Object1 slots 0..0x9f
        for (int i = 0; i < 0xa0; i++)
            OpenTexture(i, "Object1/", 0x2600, '\x01');
    } else {
        // Numero de carpeta de objetos.  IDA 0x50C4D0:
        //     v33 = World + 1;
        //     if ( World >= 11 && World <= 16 ) v33 = 12;
        int objFolder = gMapManager.GetCurrentMap() + 1;
        if (gMapManager.GetCurrentMap() >= 11 && gMapManager.GetCurrentMap() <= 16)
            objFolder = 12;

        // Dynamic map: load from per-map object file
        if (g_tex_ext_mode == '\0') {
            char local_384[32];
            crt_sprintf(local_384, "Data2/Object%d/", objFolder);
            ParserFileHandle = Platform::GetFileSystem().Open(local_384, "rt");
            if (ParserFileHandle != nullptr) {
                char local_300[256], local_200[256], local_100[256];
                while (ParseNextToken() != 2) {
                    int objIdx = ParserCurrentToken;
                    ParseNextToken(); strncpy(local_300, ParserTokenString, 255);
                    ParseNextToken(); strncpy(local_200, ParserTokenString, 255);
                    ParseNextToken(); strncpy(local_100, ParserTokenString, 255);
                    char pathBuf[32];
                    crt_sprintf(pathBuf, "Data2/Object%d/", objFolder);
                    OpenModel(objIdx, pathBuf, local_300);
                }
                fclose(ParserFileHandle);
            }
        }
        // Register data paths for all 0xa0 object slots
        char local_384[32];
        crt_sprintf(local_384, "Data/Object%d/", objFolder);
        for (int i = 0; i < 0xa0; i++)
            AccessModel(i, local_384, "Object", i + 1);
        SetMaxTextures(0x2ee);
        crt_sprintf(local_384, "Object%d/", objFolder);
        for (int i = 0; i < 0xa0; i++)
            OpenTexture(i, local_384, 0x2600, '\x01');
        // Map-specific post-load fixups
        if (gMapManager.GetCurrentMap() == 1)
            *(unsigned int *)((uintptr_t)AsModel(ModelsBase + BMD_STRIDE * 40)->Actions + sizeof(ModelAnimationAction) + 4) = 0x3ecccccd; // 0.4f
        else if (gMapManager.GetCurrentMap() == 8) {
            *(unsigned char *)(ModelsBase + BMD_STRIDE * 11 + 0x88 + BMD_FIELD_SHIFT) = 0;
            *(unsigned char *)(ModelsBase + BMD_STRIDE * 12 + 0x88 + BMD_FIELD_SHIFT) = 0;
            *(unsigned char *)(ModelsBase + BMD_STRIDE * 13 + 0x88 + BMD_FIELD_SHIFT) = 0;
            *(unsigned char *)(ModelsBase + BMD_STRIDE * 73 + 0x88 + BMD_FIELD_SHIFT) = 0;
            *(unsigned char *)(ModelsBase + BMD_STRIDE * 75 + 0x88 + BMD_FIELD_SHIFT) = 0;
            *(unsigned char *)(ModelsBase + BMD_STRIDE * 79 + 0x88 + BMD_FIELD_SHIFT) = 0;
        }
    }

    if (InGameModeFlag != '\0')
        g_tex_ext_mode = cVar2;
}

// Font helpers (called from OpenFont)

extern "C" DWORD GoldenArcherOpenType;   // Golden Archer panel flag (globals.cpp)
extern void __cdecl operator_delete(void* ptr);
extern void ClearActionObject(void);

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
#define ITEM_SPECIAL_SKILL_OPTION             0
#define ITEM_SPECIAL_LUCK_OPTION              1
#define ITEM_OPTION_ADD_PHYSI_DAMAGE_CODE     60
#define ITEM_OPTION_ADD_MAGIC_DAMAGE_CODE     61
#define ITEM_OPTION_ADD_DEFENSE_RATE_CODE     62
#define ITEM_OPTION_ADD_DEFENSE_CODE          63
#define ITEM_OPTION_ADD_EXCELLENT_DAMAGE_CODE 72
// Terrain_RenderQuad @ 0x004F8740 (79 lines) — Terrain_RenderTileQuad
// Renders a single terrain quad as GL_TRIANGLE_FAN with per-vertex lighting.
// p1/p2 = grid X/Y, p3 = tile size, p4 = index step, p5 = texcoord array ptr,
// p6 = enable lighting, p7 = alpha value.
void __cdecl Terrain_RenderQuad(float p1, float p2, float p3, int p4, const float (*p5)[3], char p6, float p7) {
    int iX = (int)p1;
    int iY = (int)p2;
    if (iX < 0 || iY < 0 || iX >= 0xff || iY >= 0xff) return;

    int idx0 = iY * 0x100 + iX;
    int idx1 = idx0 + p4;
    int idx3 = iX + (iY + p4) * 0x100;
    int idx2 = p4 + idx3;

    float scale = GridToWorldScale;
    float verts[4][3];
    verts[0][0] = p1 * scale;
    verts[0][1] = p2 * scale;
    verts[0][2] = DC_HEIGHT(idx0); // IDA: BackTerrainHeight (0x080CB2CC)
    verts[1][0] = verts[0][0] + p3 * scale;
    verts[1][1] = verts[0][1];
    verts[1][2] = DC_HEIGHT(idx1);
    verts[2][0] = verts[1][0];
    verts[2][1] = verts[0][1] + p3 * scale;
    verts[2][2] = DC_HEIGHT(idx2);
    verts[3][0] = verts[0][0];
    verts[3][1] = verts[2][1];
    verts[3][2] = DC_HEIGHT(idx3);

    float light[4][3];
    if (p6 != '\0') {
        int indices[4] = { idx0, idx1, idx2, idx3 };
        for (int v = 0; v < 4; v++) {
            // PrimaryTerrainLight es PrimaryTerrainLightStorage, el mismo buffer que Terrain_Water
            // resetea por frame; Unknown32_07EAB250 es un DWORD muerto.
            const float *src = DC_LIGHT(indices[v]);
            light[v][0] = src[0]; light[v][1] = src[1]; light[v][2] = src[2];
        }
    }

    BufferedDraw::Begin(BufferedDraw::Primitive::TriangleFan); // GL_TRIANGLE_FAN
    for (int i = 0; i < 4; i++) {
        if (p6 != '\0') {
            if (p7 == 1.0f) {
                BufferedDraw::Color3fv((float *)&light[i]);
            } else {
                BufferedDraw::Color4f(light[i][0], light[i][1], light[i][2], p7);
            }
        }
        // IDA 0x004F8740 walks `a5` as 4 records of 3 floats each (stride 12),
        // consuming the first two components as UVs. Callers such as
        // RenderTerrainBitmap/RenderTerrainAlphaBitmap pass rotated quad data in that layout.
        const float *tc = p5[i];
        BufferedDraw::TexCoord2f(tc[0], tc[1]);
        BufferedDraw::Vertex3fv((float *)&verts[i]);
    }
    BufferedDraw::End();
}

// RenderTerrainBitmap @ 0x004F8980 (116 lines) — Terrain_RenderTexturedObject
// Renders a rotated textured object on terrain by tiling into sub-quads.
// p1 = texture index, p2/p3 = grid position, p4 = rotation angle.
// Uses AngleMatrix + VectorRotate to rotate sub-tile corners, then draws each
// with Terrain_RenderQuad (Particle_DrawTile).
// Bitmaps[idx * 0xE + 8] = width, Bitmaps[idx * 0xE + 9] = height.
// 0.015625f = 1/64 (UV step), 1.0f = 1.0 (tile step).
void __cdecl RenderTerrainBitmap(int p1, int p2, int p3, float p4)
{
    BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);

    float angles[3] = { 0.0f, 0.0f, p4 };
    float matrix[3][4];
    AngleMatrix(angles, matrix);
    GL_BindTextureSlot(p1); // BindTexture

    // Bitmap dimensions
    float* bmpData = (float*)((char*)Bitmaps + p1 * 0xE * sizeof(float));
    float bmpW = bmpData[8];
    float bmpH = bmpData[9];
    float uvStepX = TerrainTileSize / bmpW;  // 64.0 / width
    float uvStepY = TerrainTileSize / bmpH;  // 64.0 / height

    float tileW = bmpW * 0.015625f;  // width * (1/64)
    float tileH = bmpH * 0.015625f;  // height * (1/64)

    float fy = 0.0f;
    while (fy < tileH) {
        float fx = 0.0f;
        float uvY0 = fy * uvStepY;
        float uvY1 = (fy + 1.0f) * uvStepY;

        while (fx < tileW) {
            float uvX0 = fx * uvStepX;
            float uvX1 = (fx + 1.0f) * uvStepX;
            float uvRot[4][3] = {
                { uvX0, uvY0, 0.0f },
                { uvX1, uvY0, 0.0f },
                { uvX1, uvY1, 0.0f },
                { uvX0, uvY1, 0.0f }
            };
            for (int i = 0; i < 4; ++i) {
                float in[3] = {
                    uvRot[i][0] - HalfScale,
                    uvRot[i][1] - HalfScale,
                    0.0f
                };
                float out[3];
                out[0] = in[0] * matrix[0][0] + in[1] * matrix[0][1] + in[2] * matrix[0][2];
                out[1] = in[0] * matrix[1][0] + in[1] * matrix[1][1] + in[2] * matrix[1][2];
                out[2] = in[0] * matrix[2][0] + in[1] * matrix[2][1] + in[2] * matrix[2][2];
                uvRot[i][0] = out[0] + HalfScale;
                uvRot[i][1] = out[1] + HalfScale;
                uvRot[i][2] = out[2];
            }

            Terrain_RenderQuad((float)p2 + fx, (float)p3 + fy, 1.0f, 1, uvRot, '\x01', 1.0f);
            fx += 1.0f;
        }
        fy += 1.0f;
    }
}


// RenderTerrainAlphaBitmap (0x004F8BB0) vive en Render/Render_LegacyBillboards.cpp.

// Terrain_Light.cpp
// Terrain light map computation and per-entity light colour lookup.
//
// RequestTerrainLight @ 0x004f7960 — Terrain_GetLightColor
// Entity_GetLightScale @ 0x004fa930 — Entity_GetLightScale
// Terrain_Water @ 0x004f95e0 — Terrain_ComputeLightMap
//
// Terrain light map:
//   WaterWaveHeightTable — float[256][256] per-tile brightness (wave-modulated)
//   PrimaryTerrainLightStorage — float[256][256][3] per-tile RGB light colour (bilinear)
//   TerrainLightData — source RGB light colour table (read-only)
//   LightMapEnableFlag — flag: light map enabled
//   FrustrumBoundMinX_1/94 — current dirty rect corners



// IDA: RequestTerrainLight (0x004F7960)
// Samples the light colour at world position (param_1, param_2) using
// bilinear interpolation over the 256x256 tile RGB map at PrimaryTerrainLightStorage.
// Requires map mode 5 (SceneFlag==5) and LightMapEnableFlag != 0.
// param_1: world X  param_2: world Y  param_3: output float[3] RGB
// On failure (out-of-bounds or wrong mode), writes (0,0,0).
void __cdecl RequestTerrainLight(float param_1,float param_2,float *param_3)
{
  float fVar1;
  float fVar2;
  float fVar3;
  int iVar4;
  float *pfVar5;
  int iVar6;
  float *pfVar7;
  float *pfVar8;
  int iVar9;
  float *pfVar10;
  longlong lVar11;

  if ((SceneFlag == 5) && (LightMapEnableFlag != '\0')) {
    fVar3 = param_1 * EffectScaleUnit;
    fVar2 = param_2 * EffectScaleUnit;
    lVar11 = (longlong)fVar3;   // IDA RequestTerrainLight: v3 = (long long)xfa  (xf*0.01)
    iVar4 = (int)lVar11;
    lVar11 = (longlong)fVar2;   // IDA RequestTerrainLight: v4 = (long long)yfa  (yf*0.01)
    iVar9 = (int)lVar11;
    if ((-1 < iVar4) && (((-1 < iVar9 && (iVar4 < 0xff)) && (iVar9 < 0xff)))) {
      iVar6 = iVar9 * 0x100 + iVar4;
      fVar2 = fVar2 - (float)iVar9;
      // PrimaryTerrainLightStorage es DWORD: la aritmética va sobre char* para que el offset sea en
      // bytes (idx*3*4; disasm @ 0x004f7a13-28).
#if defined(__DREAMCAST__)
      {
        const float* c00 = TerrainLightCache::GetMutableByGrid(iVar4, iVar9);
        const float* c01 = TerrainLightCache::GetMutableByGrid(iVar4, iVar9 + 1);
        const float* c10 = TerrainLightCache::GetMutableByGrid(iVar4 + 1, iVar9);
        const float* c11 = TerrainLightCache::GetMutableByGrid(iVar4 + 1, iVar9 + 1);
        for (int k = 0; k < 3; ++k) {
          float a = c00 ? c00[k] : 0.0f;
          float b = c10 ? c10[k] : a;
          float c = c01 ? c01[k] : a;
          float d = c11 ? c11[k] : c;
          float top = (c - a) * fVar2 + a;
          float bot = (d - b) * fVar2 + b;
          *param_3 = (bot - top) * (fVar3 - (float)iVar4) + top;
          ++param_3;
        }
      }
      return;
#endif
      pfVar5 = (float *)((char*)&PrimaryTerrainLightStorage + ((iVar9 + 1) * 0x100 + iVar4) * 0xc);
      iVar9 = 3;
      pfVar7 = (float *)((char*)&PrimaryTerrainLightStorage + iVar6 * 0xc);
      pfVar8 = (float *)((char*)&PrimaryTerrainLightStorage + (iVar6 * 3 + 3) * 4);
      pfVar10 = (float *)((char*)&PrimaryTerrainLightStorage + (iVar6 * 3 + 0x303) * 4);
      do {
        fVar1 = *pfVar5;
        pfVar5 = pfVar5 + 1;
        iVar9 = iVar9 + -1;
        fVar1 = (fVar1 - *pfVar7) * fVar2 + *pfVar7;
        *param_3 = (((*pfVar10 - *pfVar8) * fVar2 + *pfVar8) - fVar1) * (fVar3 - (float)iVar4) +
                   fVar1;
        pfVar7 = pfVar7 + 1;
        pfVar8 = pfVar8 + 1;
        pfVar10 = pfVar10 + 1;
        param_3 = param_3 + 1;
      } while (iVar9 != 0);
      return;
    }
  }
  *param_3 = 0.0;
  param_3[1] = 0.0;
  param_3[2] = 0.0;
  return;
}


// Entity_GetLightScale — Entity_GetLightScale
// Reads the terrain light at entity param_1's world position and writes the
// RGB scale into render object param_2 at offsets +0x48/+0x4c/+0x50.
// Special cases:
//   type 0x145 → fixed white (0.6, 0.6, 0.6)
//   type 0xe1 with flag 0x200 → animated sine wave brightness
//   dark-map flag at param_1+0xdc → full light from map
//   otherwise → map light * 0.2 scale
void __cdecl Entity_GetLightScale(uintptr_t param_1,uintptr_t param_2)
{
  const OBJECT* object = AsObject(param_1);
  BMD* model = AsModel(param_2);
  float10 fVar1;
  // float[3] contiguo: RequestTerrainLight escribe 3 floats seguidos desde el
  // puntero de salida (Ghidra lo había partido en tres locals sueltos, que MSVC
  // no garantiza contiguos).
  float rgb[3] = {0.0f, 0.0f, 0.0f};
  float &local_c = rgb[0];
  float &local_8 = rgb[1];
  float &local_4 = rgb[2];

  if (object->Type == 0x145) {
    model->BodyLight[0] = 0.6f;
    model->BodyLight[1] = 0.6f;
    model->BodyLight[2] = 0.6f;
    return;
  }
  // El DWORD opaco +0x78 precede a los punteros: conservar su contrato de bytes.
  static_assert(offsetof(OBJECT, Teleport) == 0x7c);
  unsigned int ownerFlags = 0;
  if (object->Type == 0xe1)
    memcpy(&ownerFlags, reinterpret_cast<const BYTE*>(object->Owner) + 0x78, sizeof(ownerFlags));
  if ((object->Type == 0xe1) && ((ownerFlags & 0x200) == 0x200)) {
    fVar1 = (float10)fsin((float10)WorldTime * (float10)0.003f);
    fVar1 = (fVar1 + (float10)1.0f) * (float10)HalfScale;
    model->BodyLight[0] = (float)fVar1;
    model->BodyLight[1] = (float)fVar1;
    model->BodyLight[2] = (float)fVar1;
    return;
  }
  model->LightEnable = object->LightEnable;
  if (object->LightEnable != '\0') {
    RequestTerrainLight(object->Position[0],object->Position[1],rgb);
    // Login banner (`0xa2` / MODEL_MUGAME): the overlay path in sub_440D50
    // multiplies the animated blend light by model BodyLight. In gameplay the
    // terrain sampler feeds that base color, but our login scene has no world
    // lightmap path, so rgb comes back (0,0,0) and every banner layer stays
    // black even though sub_4FDC00 ramps OBJECT.Light as expected.
    //
    // Keep this narrowly scoped to the login banner so we preserve the world
    // renderer semantics and avoid brightening unrelated objects.
    if ((SceneFlag == 2 || SceneFlag == 4) &&
        object->Type == 0xA2 &&
        rgb[0] == 0.0f && rgb[1] == 0.0f && rgb[2] == 0.0f) {
        rgb[0] = rgb[1] = rgb[2] = 1.0f;
    }
    // IDA-faithful nuance: en login/char-select (SceneFlag 2/4) el banner/logo
    // depende de que el terrain-light cero NO se reemplace por (1,1,1), para que
    // el fade venga puramente de OBJECT.Light (+0xe8..+0xf0). Mantener el fallback
    // fuera de esas escenas evita volver negro el mundo cuando el lightmap aún no
    // propagó, sin contaminar el intro.
    if (SceneFlag != 2 && SceneFlag != 4 &&
        rgb[0] == 0.0f && rgb[1] == 0.0f && rgb[2] == 0.0f) {
        rgb[0] = rgb[1] = rgb[2] = 1.0f;
    }
    model->BodyLight[0] = local_c + object->Light[0];
    model->BodyLight[1] = local_8 + object->Light[1];
    model->BodyLight[2] = local_4 + object->Light[2];
    return;
  }
  RequestTerrainLight(object->Position[0],object->Position[1],rgb);
  if ((SceneFlag == 2 || SceneFlag == 4) &&
      object->Type == 0xA2 &&
      rgb[0] == 0.0f && rgb[1] == 0.0f && rgb[2] == 0.0f) {
    rgb[0] = rgb[1] = rgb[2] = 1.0f;
  }
  if (SceneFlag != 2 && SceneFlag != 4 &&
      rgb[0] == 0.0f && rgb[1] == 0.0f && rgb[2] == 0.0f) {
    rgb[0] = rgb[1] = rgb[2] = 1.0f;
  }
  local_8 = local_8 * 0.1f;
  local_4 = local_4 * 0.1f;
  model->BodyLight[0] = local_c * 0.1f + object->Light[0];
  model->BodyLight[1] = local_8 + object->Light[1];
  model->BodyLight[2] = local_4 + object->Light[2];
  return;
}


// Terrain_Water — MOVED TO src/Terrain_Water.cpp (canonical location)
// This duplicate definition is disabled to avoid LNK2005.
#if 0
int FUN_004f95e0_DISABLED(void)
{
  float fVar1;
  int iVar2;
  int iVar3;
  int iVar4;
  uint uVar5;
  float *pfVar6;
  uint uVar7;
  uint uVar8;
  int iVar9;
  int iVar10;
  float10 fVar11;
  float10 fVar12;
  float10 fVar13;
  ulonglong uVar14;

  iVar10 = FrustrumBoundMaxY_1 + 3;
  uVar8 = FrustrumBoundMinY_1;
  if ((int)FrustrumBoundMinY_1 <= iVar10) {
    iVar4 = FrustrumBoundMaxX_1 + 3;
    uVar7 = FrustrumBoundMinY_1;
    do {
      if ((int)FrustrumBoundMinX_1 <= iVar4) {
        uVar5 = FrustrumBoundMinX_1;
        do {
          iVar2 = (uVar5 & 0xff) + (uVar7 & 0xff) * 0x100;
#if !defined(__DREAMCAST__)
          iVar3 = iVar2 * 0xc;
          uVar5 = uVar5 + 1;
          *(undefined4 *)(&PrimaryTerrainLightStorage + iVar3) = TerrainLightData[iVar2 * 3];
          *(undefined4 *)(&PrimaryTerrainLightG + iVar3) = (&TerrainLightDataG)[iVar2 * 3];
          *(undefined4 *)(&PrimaryTerrainLightB + iVar3) = (&TerrainLightDataB)[iVar2 * 3];
#endif
          uVar8 = FrustrumBoundMinY_1;
        } while ((int)uVar5 <= iVar4);
      }
      uVar7 = uVar7 + 1;
    } while ((int)uVar7 <= iVar10);
  }
  if (WeatherModeState == 0) {
    uVar14 = (longlong)WorldTime;   // IDA Terrain_Water: (long long)WorldTime
    uVar14 = (ulonglong)(uint)((int)uVar14 >> 0x1f) << 0x20 | uVar14 & 0xffffffff;
    iVar4 = (int)((longlong)uVar14 / 720000);
    fVar11 = (float10)(int)((longlong)uVar14 % 720000) * (float10)ZBobFreq;
  }
  else {
    uVar14 = (longlong)WorldTime;   // IDA Terrain_Water: (long long)WorldTime
    uVar14 = (ulonglong)(uint)((int)uVar14 >> 0x1f) << 0x20 | uVar14 & 0xffffffff;
    iVar4 = (int)((longlong)uVar14 / 36000);
    fVar11 = (float10)(int)((longlong)uVar14 % 36000) * (float10)0.01f;
  }
  iVar2 = gMapManager.GetCurrentMap();
  if ((int)uVar8 <= iVar10) {
    iVar9 = uVar8 << 8;
    iVar3 = FrustrumBoundMaxX_1 + 3;
    iVar10 = (iVar10 - uVar8) + 1;
    do {
      fVar12 = (float10)(int)FrustrumBoundMinX_1;
      if ((int)FrustrumBoundMinX_1 <= iVar3) {
        iVar4 = (iVar3 - FrustrumBoundMinX_1) + 1;
        pfVar6 = (float *)(&WaterWaveHeightTable + (iVar9 + FrustrumBoundMinX_1) * 4);
        do {
          fVar1 = 5.0f;
          if (iVar2 == 8) {
            fVar1 = 50.0f;
          }
          iVar4 = iVar4 + -1;
          fVar13 = (float10)fsin(fVar12 * (float10)fVar1 + fVar11);
          *pfVar6 = (float)(fVar13 * (float10)10.0f);
          fVar12 = fVar12 + (float10)1.0f;
          pfVar6 = pfVar6 + 1;
        } while (iVar4 != 0);
      }
      iVar9 = iVar9 + 0x100;
      iVar10 = iVar10 + -1;
    } while (iVar10 != 0);
  }
  return iVar4;
}
#endif  // disabled Terrain_Water — see Terrain_Water.cpp

// Terrain_RayCollision.cpp


// CollisionDetectLineToFace @ 0x00512D40 — CollisionDetectLineToFace (a.k.a. Ray_TriIntersect)
//   xf → TerrainPickPosX  (cursor billboard screen X / picked world X)
//   yf → TerrainPickPosY  (cursor billboard screen Y / picked world Y)
//   RayCastClosestT is the running closest-hit ray parameter (float, not DWORD).
unsigned int __cdecl CollisionDetectLineToFace(float *Position, float *Target, int Polygon,
    float *v1, float *v2, float *v3, float *v4, float *Normal, char Collision)
{
    float v24 = Target[0] - Position[0];
    float v25 = Target[1] - Position[1];
    float v26 = Target[2] - Position[2];
    double v12 = v26 * Normal[2] + v25 * Normal[1] + v24 * Normal[0];
    if ( v12 >= 0.0 )
        return 0;
    float v20 = (float)(-((Normal[1] * Position[1]
                          + Normal[0] * Position[0]
                          + Normal[2] * Position[2]
                          - (v1[2] * Normal[2]
                           + v1[1] * Normal[1]
                           + v1[0] * Normal[0]))
                         / v12));
    if ( v20 < 0.0f || (double)v20 > (double)RayCastClosestT )
        return 0;
    float Targeta   = v20 * v24 + Position[0];
    float Positiona = v20 * v25 + Position[1];
    float Normala   = v20 * v26 + Position[2];

    float v17 = (float)Math_Fabs(v26);
    float v15 = (float)Math_Fabs(v25);
    float v14 = (float)Math_Fabs(v24);
    float v16 = (float)Math_Fmin(v14, v15);
    float v21 = (float)Math_Fmin(v16, v17);

    if ( (float)Math_Fabs(v24) == v21 ) {
        if ( !((float)Math_Fmin(Position[1], Target[1]) <= Positiona
            && (float)Math_Fmax(Position[1], Target[1]) >= Positiona
            && (float)Math_Fmin(Position[2], Target[2]) <= Normala
            && (float)Math_Fmax(Position[2], Target[2]) >= Normala) )
            return 0;
    } else if ( (float)Math_Fabs(v25) == v21 ) {
        if ( (float)Math_Fmin(Position[2], Target[2]) > Normala
          || (float)Math_Fmax(Position[2], Target[2]) < Normala
          || (float)Math_Fmin(Position[0], Target[0]) > Targeta
          || (float)Math_Fmax(Position[0], Target[0]) < Targeta )
            return 0;
    } else if ( (float)Math_Fmin(Position[0], Target[0]) > Targeta
             || (float)Math_Fmax(Position[0], Target[0]) < Targeta
             || (float)Math_Fmin(Position[1], Target[1]) > Positiona
             || (float)Math_Fmax(Position[1], Target[1]) < Positiona ) {
        return 0;
    }

    float v19;
    int   v18;
    if ( Normal[0] <= -0.5f || Normal[0] >= 0.5f ) {
        v19 = Normal[0];
        v18 = 1;
    } else if ( Normal[1] <= -0.5f || Normal[1] >= 0.5f ) {
        v19 = Normal[1];
        v18 = 2;
    } else {
        v19 = Normal[2];
        v18 = 4;
    }

    if ( !Collision_PointInPolygon(Targeta, Positiona, Normala, Polygon,
                       v1, v2, v3, v4, v18, v19) )
        return 0;

    if ( Collision ) {
        RayCastClosestT = v20;
        TerrainPickPosX = Targeta;     // xf
        TerrainPickPosY = Positiona;   // yf
        TerrainPickPosZ = Normala;
    }
    return 1;
}

// External helpers
extern unsigned short __cdecl TestFrustrum2D(float x, float y, float z);
// Entity_PrepareRender se declara en functions.h (que este archivo ya incluye);
// la declaracion local de aca tenia otra firma y creaba una sobrecarga.
extern void __cdecl CErrorReport_Write(void *buf, const char *msg);
extern void __cdecl HashTable_Insert(void *ctx, void *obj, void *key);


// ── Mejora INTENCIONAL del cliente final (cámara mejorada del DLL) — NO es 1:1 ─
// El 0.97k culea objetos del mundo con CollisionRange (obj[+0xD0] ≈ -30 cross-
// units), margen pensado para la cámara estrecha original.  La cámara final del
// proyecto (DLL) muestra más área, lo que expone "popping" de estructuras
// grandes (paredes, pilares, puente de Lorencia): su anchor sale del trapezoide
// 2D mientras la parte alta del modelo sigue visible → el objeto entero
// desaparece.  Ampliamos el margen de cull (Range más negativo = más lenient)
// a un Range efectivo ≈ -300, mismo criterio que Mu 5.2 usa para objetos grandes
// (ZzzObject.cpp: CollisionRange -300 para estructuras).  Verificado contra IDA:
// el cull -30 es 1:1 con el 0.97k; esto es una desviación deliberada alineada a
// la cámara final, NO un fix de bug del port.
static const float OBJECT_CULL_EXTRA_MARGIN = 270.0f;   // -30 - 270 = Range ≈ -300

static void Terrain_ProcessObjects(bool simulation)
{
    // DESVIACION (DLL Antilag, ret en 0x004FD800): sin objetos del mapa.
    if (gUserSettings.GetAntilag(ANTILAG_OBJECTS)) return;
    float z_offset = 0.0f;
    if (gMapManager.GetCurrentMap() == 10) {
        z_offset = -10.0f;
    }

    SceneObjectCell* chunk_ptr = g_ObjectBucketGrid;

    int chunk_y = 8;
    do
    {
        float chunk_yf = (float)chunk_y;
        int chunk_x = 8;
        do
        {
            unsigned short vis = TestFrustrum2D(chunk_yf, (float)chunk_x, -180.0f);
            if (simulation) chunk_ptr->Visible = static_cast<unsigned char>(vis);

            if ((char)vis != '\0' || CameraTopViewEnabled != '\0')
            {
                char *entity = static_cast<char*>(chunk_ptr->Head);
                Platform::RunValidatedOperation([&]() {
                    int chunkIter = 0;
                    while (entity != nullptr &&
                           chunkIter++ < 4096 &&
                           SceneObjects::Contains(entity))
                    {
                        if (*entity == '\0' || !ModelsBase ||
                            *(short*)(entity + 2) < 0 || *(short*)(entity + 2) >= ResourceTables::ModelCount())
                        {
                            entity = reinterpret_cast<char*>(AsObject(entity)->SceneNext);
                            continue;
                        }

                        if (SceneFlag != 5 && *(short*)(entity + 2) == 0)
                        {
                            entity = reinterpret_cast<char*>(AsObject(entity)->SceneNext);
                            continue;
                        }

                        float ex = *(float*)(entity + 0x10) * 0.01f;
                        float ey = *(float*)(entity + 0x14) * 0.01f;
                        // Range = z_offset + CollisionRange(obj[+0xD0]) - margen ampliado
                        // (mejora intencional, ver OBJECT_CULL_EXTRA_MARGIN arriba).
                        float ez = z_offset + *(float*)(entity + 0xd0) - OBJECT_CULL_EXTRA_MARGIN;
                        vis = TestFrustrum2D(ex, ey, ez);
                        // DESVIACION: distancia de dibujado; lejos, sólo el terreno.
                        if (vis && !DrawDistance::Detailed(*(float*)(entity + 0x10), *(float*)(entity + 0x14))) vis = 0;
                        if (simulation) entity[EntityOffset(0x160)] = (char)vis;

                        if ((char)vis != '\0' || CameraTopViewEnabled != '\0')
                        {
                            if (simulation) {
                                if (gMapManager.GetCurrentMap() == 2 && *(short*)(entity + 2) == 100)
                                {
                                    void *pvSlot = AntiTamper_HashNode();
                                    *(unsigned char*)((char*)pvSlot + 0x584) = 1;
                                    HashTable_Insert(&MAIN_HASH_CLASS, pvSlot, CharacterMachinePtr);
                                }

                                WorldEffects_Tick((intptr_t)entity);
                            } else {
                                RenderDerivedState_SaveObject(entity);
                                Entity_PrepareRender((unsigned char*)entity, 0, 0, '\0');
                                WorldEffects_Draw(AsObject(entity));
                            }
                        }

                        entity = reinterpret_cast<char*>(AsObject(entity)->SceneNext);
                    }
                }); // SEH adicional en Windows; nodos y tipos validados en ambos sistemas.
            }

            ++chunk_ptr;
            chunk_x += 0x10;
        }
        while (chunk_x < 0x108);

        chunk_y += 0x10;
    }
    while (chunk_y < 0x108);

    // Login/char-select fallback: only seed the frustum-visible flag and let
    // Entity_RenderAll_3D drive the actual draw path.
    if (SceneFlag != 5)
    {
        int iVar = 0;
        do {
            char *entity = (char*)(CharactersClient + iVar);
            if (*entity != '\0') {
                float ex = *(float*)(entity + 0x10) * 0.01f;
                float ey = *(float*)(entity + 0x14) * 0.01f;
                float ez = z_offset + *(float*)(entity + 0xd0);
                unsigned short vis = TestFrustrum2D(ex, ey, ez);
                entity[EntityOffset(0x160)] = (char)vis;
            }
            iVar += CHARACTER_STRIDE;
        } while (iVar < 400 * CHARACTER_STRIDE);
    }
}

// DESVIACION: culling, pose, estado y emisores avanzan por paso SIM.
// El draw vuelve a probar el frustum sin publicar flags del mundo ni emitir.
void Terrain_PrepareSimulation() {
#if defined(__DREAMCAST__)
    TerrainLightCache::BeginFrame((int)FrustrumBoundMinX_1, (int)FrustrumBoundMaxX_1,
                                  (int)FrustrumBoundMinY_1, (int)FrustrumBoundMaxY_1);
#endif
    Terrain_ProcessObjects(true);
}
void Terrain_Render() { Terrain_ProcessObjects(false); }

// Terrain_RenderBlocks.cpp
//
// Culling/render de bloques de terreno y la variante de luz dinámica clampeada.

// AddTerrainLightClip @ 0x004F7800 (~74 lines) — adds clamped light to terrain buffer
// Iterates a square region around (xf,yf). Per cell: falloff = (Range-dist)/Range.
// Adds Light * falloff to Buffer, clamps to [0.0, 1.0].
// AddTerrainLightClip (0x004F7800).
//
// No tiene callers en nuestro árbol y no es código muerto: en el binario la
// llama 0x4C0E59, dentro de una función todavía no portada; cuando se porte,
// debe llamar a esta y no a AddTerrainLight.
//
// Diferencia entre las dos: esta clampea a [0, 1]; 0x4F76C0 solo evita negativos
// y deja que la luz supere 1.0 (que es lo que produce el resplandor del fuego).
void __cdecl AddTerrainLightClip(float xf, float yf, float Light[3], int Range, float Buffer[3]) {
    // 0x004F7800 — Add clamped light to terrain light buffer.
    // Iterates a square region of radius Range around (xf,yf) in grid coords.
    // Per cell: falloff = (Range - dist) / Range. Adds Light * falloff to Buffer, clamps [0,1].
    // Buffer is a 256x256 grid of float[3] (RGB), stride 0xC per cell.
    // EffectScaleUnit = world-to-grid scale factor.

    float gridX = xf * EffectScaleUnit;
    float gridY = yf * EffectScaleUnit;
    int centerX = (int)gridX;
    int centerY = (int)gridY;

    int yStart = centerY - Range;
    int yEnd   = centerY + Range;

    if (yStart > yEnd) return;

    float fY = (float)yStart;
    int iy = yStart;
    do {
        int xStart = centerX - Range;
        int xEnd   = centerX + Range;
        float fX = (float)xStart;
        if (xStart <= xEnd) {
            int ix = xStart;
            do {
                float dx = gridX - fX;
                float dy = gridY - fY;
                float dist = (float)sqrt(dx * dx + dy * dy);
                float falloff = ((float)Range - dist) / (float)Range;

                if (FloatZeroB < falloff) {
                    // Index into 256x256 terrain light buffer
                    int cellIdx = ((unsigned int)(iy) & 0xFF) * 0x100 + ((unsigned int)(ix) & 0xFF);
                    float* pCell = Buffer + cellIdx * 3;

                    for (int ch = 0; ch < 3; ch++) {
                        float val = falloff * Light[ch] + pCell[ch];
                        pCell[ch] = val;
                        if (val < FloatZeroB) {
                            pCell[ch] = 0.0f;
                        } else if (val > 1.0f) {
                            pCell[ch] = 1.0f;
                        }
                    }
                }

                ix++;
                fX += 1.0f;  // 1.0f
            } while (ix <= xEnd);
        }
        fY += 1.0f;  // 1.0f
        iy++;
    } while (iy <= yEnd);
}

// RenderTerrainBlock @ 0x004F9720 (~33 lines) — renders a 4x4 terrain tile block
void __cdecl RenderTerrainBlock(float xf, float yf, int xi, int yi, bool EditFlag) {
    // 0x004F9720 — renders a 4x4 terrain tile block
    // HalfScale = 0.5f (half-tile center), 1.0f = 1.0f (tile stride)
    // CameraTopViewEnable = CameraTopViewEnabled
    // RenderTerrainTile (declared with int params but actually takes floats via stack)
    // TestFrustrum2D = TestFrustrum2D
    float startX = xf;
    int row = 0;
    do {
        float centerY = yf + HalfScale;  // 0.5f
        int col = 0;
        xf = startX;
        do {
            unsigned short visible = TestFrustrum2D(xf + HalfScale, centerY, 0.0f);
            if (visible || CameraTopViewEnabled != 0) {
                // RenderTerrainTile(xf, yf, col+xi, row+yi, 1.0f, 1, EditFlag)
                // functions.h declares first 2 params as int; reinterpret float bits
                RenderTerrainTile(*(int*)&xf, *(int*)&yf, col + xi, row + yi, 1.0f, 1, (int)EditFlag);
            }
            xf = xf + 1.0f;  // 1.0f
            col++;
        } while (col < 4);
        yf = yf + 1.0f;
        row++;
    } while (row < 4);
}

// RenderTerrainFrustrum @ 0x004F97E0 (~42 lines) — iterates visible terrain blocks
void __cdecl RenderTerrainFrustrum(bool EditFlag) {
    // 0x004F97E0 — iterates visible terrain blocks in frustum bounds
    // FrustrumBoundMinX_1 = FrustrumBoundMinX_1, FrustrumBoundMinY_1 = FrustrumBoundMinY_1
    // FrustrumBoundMaxX_1 = FrustrumBoundMaxX_1, FrustrumBoundMaxY_1 = FrustrumBoundMaxY_1
    // 2.0f = 2.0f (block center offset), 4.0f = 4.0f (block stride)
    // TestFrustrum2D = TestFrustrum2D, CameraTopViewEnable = CameraTopViewEnabled
    int yi = (int)FrustrumBoundMinY_1;  // FrustrumBoundMinY_1
    if (yi <= (int)FrustrumBoundMaxY_1) {  // FrustrumBoundMaxY_1
        float blockY = (float)yi;
        do {
            int maxX = (int)FrustrumBoundMaxX_1;  // FrustrumBoundMaxX_1
            if ((int)FrustrumBoundMinX_1 <= maxX) {
                float centerY = blockY + 2.0f;  // 2.0f
                int xi = (int)FrustrumBoundMinX_1;  // FrustrumBoundMinX_1
                float blockX = (float)xi;
                do {
                    unsigned short visible = TestFrustrum2D(blockX + 2.0f, centerY, -40.0f);
                    // DESVIACION: distancia de dibujado; el picking del mouse
                    // (EditFlag) no prueba los bloques fuera del radio de detalle,
                    // que con el alcance ampliado multiplicaban su costo.
                    if (visible && EditFlag &&
                        !DrawDistance::Detailed((blockX + 2.0f) * GridToWorldScale, centerY * GridToWorldScale))
                        visible = 0;
                    if (visible || CameraTopViewEnabled != 0) {
                        RenderTerrainBlock(blockX, blockY, xi, yi, EditFlag);
                    }
                    blockX = blockX + 4.0f;  // 4.0f
                    xi += 4;
                    maxX = (int)FrustrumBoundMaxX_1;
                } while (xi <= maxX);
            }
            blockY = blockY + 4.0f;  // 4.0f
            yi += 4;
        } while (yi <= (int)FrustrumBoundMaxY_1);
    }
}

// Terrain_RenderFace.cpp — port 1:1 desde IDA
// Cadena de dibujo de tiles texturados del terreno (eslabón #4-#5 de RenderTerrain):
//   RenderTerrainTile → RenderTerrainFace (RenderTerrainFace) →
//   FaceTexture (UVs) + RenderFace / RenderFaceAlpha / RenderFaceBlend (draw).
//
// Direcciones/buffers verificados por bytes de operando en IDA:
//   FaceTexture        0x004F7DF0   RenderFace        0x004F7A90
//   RenderFaceAlpha    0x004F7B80   RenderFaceBlend   0x004F7CE0
//   RenderTerrainFace  0x004F7FB0   BindTexture       0x00511480 (GL_BindTextureSlot)
//   Bitmaps base       0x083A7CA0 (stride 0x38, BITMAP_t: Width@0x20 Height@0x24)
//   TerrainMappingAlpha  = TerrainMappingAlpha (float[256²])   (mislabel "TerrainHeight")
//   TerrainMappingLayer1 = TerrainMappingLayer1 (BYTE[256²])
//   TerrainMappingLayer2 = TerrainMappingLayer2 (BYTE[256²])
//   PrimaryTerrainLight  = PrimaryTerrainLightStorage (float[256²][3])  ← 0x081CB608 (NO 0x07eab250;
//                          el macro PrimaryTerrainLight de structs.h apunta mal a
//                          0x07eab250 — buffer muerto. Se lee directo de PrimaryTerrainLightStorage,
//                          que Terrain_Water puebla per-frame desde BackTerrainLight 0x0828b608).
//   TerrainVertex        = g_TilePickBuf[12]   (4 corners contiguos)
//   TerrainTextureCoord  = g_TerrainTexCoord[8] (4 UV pairs)
//   TerrainGrassWind     = WaterWaveHeightTable (float[256²])     (mislabel "water-wave heights")
//   TerrainGrassTexture[(yi&0xFF)+1] = TerrainNoiseTable[yi&0xFF]
//   WaterMove=WaterMove  WaterTextureNumber=WaterTextureNumber  CurrentLayer=WaterRenderDisableFlag
//   TerrainFlag=TerrainFlag  0x0839BC86=TerrainNoDrawFlag  World
//   TerrainIndex1..4 = TerrainTileIdxTL/f0/f4/f8



// ── Aliases locales que mapean los nombres IDA a nuestros globals ────────────
#define TER_FLAG    TerrainFlag
#define TER_IDX1    ((int)TerrainTileIdxTL)
#define TER_IDX2    ((int)TerrainTileIdxTR)
#define TER_IDX3    ((int)TerrainTileIdxBL)
#define TER_IDX4    ((int)TerrainTileIdxBR)
#define TER_ALPHA   TerrainMappingAlpha                          // TerrainMappingAlpha (float)
#define TER_L1      TerrainMappingLayer1                           // TerrainMappingLayer1 (BYTE)
#define TER_L2      TerrainMappingLayer2                           // TerrainMappingLayer2 (BYTE)
#define TER_WIND    WaterWaveHeightTable                           // TerrainGrassWind (float)
#define TER_VERT    ((float(*)[3])&g_TilePickBuf[0])       // TerrainVertex[4][3]
#define TER_TEX     ((float(*)[2])&g_TerrainTexCoord[0])   // TerrainTextureCoord[4][2]
#define TER_LIGHT   ((float(*)[3])&PrimaryTerrainLightStorage[0])        // PrimaryTerrainLight[N][3]
#define TER_NODRAW  TerrainNoDrawFlag                           // 0x0839BC86 (skip-draw flag)

// DESVIACION R3a: replay de atributos/material final, sin tocar picking, RNG
// ni buffers de SIM. La captura sólo se habilita en RenderTerrain(EditFlag=0).
static TerrainDraw::Texture CaptureTexture(int texture) {
    const auto& bmp=Bitmaps[texture+35];
    return {bmp.TextureNumber,texture+35,(int)bmp.Width,(int)bmp.Height,(int)bmp.Components,bmp.Buffer};
}
static void CaptureUV(TerrainDraw::Tile& tile,bool upper) {
    for(int c=0;c<4;++c)for(int j=0;j<2;++j)tile.uv[c][(upper?2:0)+j]=TER_TEX[c][j];
}
// DESVIACION R4j: declarar el par material/slot preservando la secuencia
// material primero de las caras y del replay (incluido draw=false).
static void SelectTerrainMaterial(Materials::Preset preset,int slot) {
    const Materials::TexturedMaterial material{{slot},Materials::Describe(preset),Materials::BindingOrder::MaterialFirst};
    if(Materials::ApplyTextured(material))return;
    if(preset==Materials::Preset::Opaque)GL_ResetState();
    else if(preset==Materials::Preset::Alpha)GL_SetBlendSrcOver('\x01');
    else GL_SetBlendAdditive();
    GL_BindTextureSlot(slot);
}
// DESVIACION: agrupar los quads del terreno por capa y textura. El 0.97k
// cambia de textura en casi cada tile y cada cambio corta el lote: con la
// distancia de dibujado ampliada eran ~19.000 envíos por cuadro. Las capas son
// coplanares (depth LEQUAL), así que dibujar todas las bases, después todas
// las capas con alfa y después el agua da la misma imagen. Modo 3: el pasto
// (sólo liga la textura; la mezcla la fija el caller).
namespace pc_m9_1 {
MU_MAP_TYPE(unsigned long long, BufferedDraw::VertexBuffer, QuadBucketMap);
struct TerrainBatch {
    bool active=false;
    QuadBucketMap buckets = MU_MAP_ZERO(unsigned long long, BufferedDraw::VertexBuffer);   // (modo<<32)|slot
} batch;
bool Batched(int mode,int slot,const BufferedDraw::Vertex* corners) {
    if(!batch.active)return false;
    auto& quads=batch.buckets[((unsigned long long)(unsigned)mode<<32)|(unsigned)slot];
    quads.append(corners,4);
    return true;
}
}
using namespace pc_m9_1;
void Terrain_BeginBatch() {
    batch.active=true;
    for(auto& entry:batch.buckets)entry.value.clear();
}
void Terrain_EndBatch() {
    if(!batch.active)return;
    batch.active=false;
    for(auto& entry:batch.buckets) {
        auto& quads=entry.value;
        if(quads.empty())continue;
        const int mode=(int)(entry.key>>32),slot=(int)(unsigned)entry.key;
        if(mode==3)GL_BindTextureSlot(slot);
        else SelectTerrainMaterial(mode==0?Materials::Preset::Opaque:mode==1?Materials::Preset::Alpha:Materials::Preset::Add,slot);
        for(size_t i=0;i+3<quads.size();i+=4)BufferedDraw::Quad(&quads[i],mode!=3);
    }
}
static void ReplayTerrain(const TerrainDraw::Tile& tile,const TerrainDraw::FrameData& f,bool draw) {
    const auto pass=[&](int mode) {
        SelectTerrainMaterial(mode==0?Materials::Preset::Opaque:mode==1?Materials::Preset::Alpha:Materials::Preset::Add,
            mode==0?tile.base.slot:tile.upper.slot);
        BufferedDraw::Vertex corners[4];
        for(int c=0;c<4;++c) {
            const int i=tile.indices[c];const float a=f.alpha[i];const float* l=f.light+i*3;
            corners[c]={{tile.positions[c][0],tile.positions[c][1],tile.positions[c][2]},
                {mode==2?a:l[0],mode==2?a:l[1],mode==2?a:l[2],mode==1?a:1},
                {tile.uv[c][mode?2:0],tile.uv[c][mode?3:1],0,1}};
        }
        if(draw)BufferedDraw::Quad(corners,true);
        else { const auto& v=corners[3];BufferedDraw::NativeColor(v.color[0],v.color[1],v.color[2],v.color[3]);BufferedDraw::NativeUV(v.uv[0],v.uv[1]); }
    };
    if(draw||tile.layer==TerrainDraw::Layer::None)pass(0);
    if(tile.layer!=TerrainDraw::Layer::None)pass(tile.layer==TerrainDraw::Layer::Water?2:1);
}
void Terrain_BeginBufferedPass() {
    TerrainDraw::FrameData f;
    f.map=gMapManager.GetCurrentMap();f.scale=GridToWorldScale;
    f.heights=(const float*)&BackTerrainHeight[0];f.light=(const float*)&PrimaryTerrainLightStorage[0];
    f.alpha=TerrainMappingAlpha;f.fogPolicy=FogEnable!=0;
    TerrainDraw::Begin(f,ReplayTerrain);
}

// ── FaceTexture (FUN_004F7DF0) — computa UVs del tile en TerrainTextureCoord ──
void __cdecl FaceTexture(int Texture, float xf, float yf, char Water, char Scale)
{
    BITMAP_t* bmp = &Bitmaps[Texture + 35];
    float Width, dHeight;
    if (Scale) { Width = 16.0f / bmp->Width; dHeight = 16.0f; }
    else       { Width = 64.0f / bmp->Width; dHeight = 64.0f; }
    float Height = dHeight / bmp->Height;
    float suf = Width * xf;
    float svf = Height * yf;
    float (*tc)[2] = TER_TEX;

    if (Water) {
        float k = Scale ? 0.0080000004f : 0.0020000001f;
        float w3 = TER_WIND[TER_IDX1] * k;
        float w4 = TER_WIND[TER_IDX2] * k;
        float yfa = w3 + svf;
        float xfb = WaterMove + suf;          // WaterMove + suf
        tc[0][0] = xfb;          tc[0][1] = yfa;
        float ub = w4 + svf;
        float va = xfb + Width;
        tc[1][0] = va;           tc[1][1] = ub;
        tc[2][0] = va;           tc[2][1] = ub + Height;
        tc[3][0] = xfb;          tc[3][1] = yfa + Height;
    } else {
        tc[0][0] = suf;          tc[0][1] = svf;
        float u = suf + Width;
        tc[1][0] = u;            tc[1][1] = svf;
        tc[2][0] = u;            tc[2][1] = svf + Height;
        tc[3][0] = suf;          tc[3][1] = svf + Height;
    }
}

// ── RenderFace (FUN_004F7A90) — quad opaco (base) ────────────────────────────
void __cdecl RenderFace(int Texture)
{
    if(!batch.active)SelectTerrainMaterial(Materials::Preset::Opaque,Texture + 35);
    if (TER_NODRAW) return;
    float (*v)[3]  = TER_VERT;
    float (*tc)[2] = TER_TEX;
    float (*L)[3]  = TER_LIGHT;
    // DESVIACION: envío directo con los mismos atributos y orden de esquinas.
    const int indices[4]{TER_IDX1,TER_IDX2,TER_IDX3,TER_IDX4};
    BufferedDraw::Vertex corners[4];
    for (int i=0;i<4;++i) {
        const int index=indices[i];
        corners[i]={{v[i][0],v[i][1],v[i][2]},
            {L[index][0],L[index][1],L[index][2],1},{tc[i][0],tc[i][1],0,1}};
    }
    if(!Batched(0,Texture + 35,corners))BufferedDraw::Quad(corners,true);
}

// ── RenderFaceAlpha (FUN_004F7B80) — overlay capa2 con alpha por vértice ──────
void __cdecl RenderFaceAlpha(int Texture)
{
    if(!batch.active)SelectTerrainMaterial(Materials::Preset::Alpha,Texture + 35);
    if (TER_NODRAW) return;
    float (*v)[3]  = TER_VERT;
    float (*tc)[2] = TER_TEX;
    float (*L)[3]  = TER_LIGHT;
    // DESVIACION: envío directo con los mismos atributos y orden de esquinas.
    const int indices[4]{TER_IDX1,TER_IDX2,TER_IDX3,TER_IDX4};
    BufferedDraw::Vertex corners[4];
    for (int i=0;i<4;++i) {
        const int index=indices[i];
        corners[i]={{v[i][0],v[i][1],v[i][2]},
            {L[index][0],L[index][1],L[index][2],TER_ALPHA[index]},{tc[i][0],tc[i][1],0,1}};
    }
    if(!Batched(1,Texture + 35,corners))BufferedDraw::Quad(corners,true);
}

// ── RenderFaceBlend (FUN_004F7CE0) — overlay de agua (modula por alpha gris) ──
void __cdecl RenderFaceBlend(int Texture)
{
    if(!batch.active)SelectTerrainMaterial(Materials::Preset::Add,Texture + 35);
    if (TER_NODRAW) return;
    float (*v)[3]  = TER_VERT;
    float (*tc)[2] = TER_TEX;
    // DESVIACION: envío directo con los mismos atributos y orden de esquinas.
    const int indices[4]{TER_IDX1,TER_IDX2,TER_IDX3,TER_IDX4};
    BufferedDraw::Vertex corners[4];
    for (int i=0;i<4;++i) {
        const int index=indices[i];
        const float a=TER_ALPHA[index];
        corners[i]={{v[i][0],v[i][1],v[i][2]},{a,a,a,1},{tc[i][0],tc[i][1],0,1}};
    }
    if(!Batched(2,Texture + 35,corners))BufferedDraw::Quad(corners,true);
}

// ── RenderTerrainFace (FUN_004F7FB0) — dispatcher de capas/overlays ──────────
void __cdecl RenderTerrainFace(float xf, float yf, int xi, int yi, float lodf)
{
    (void)xi; (void)yi; (void)lodf;   // los TerrainVertex/Index ya los fijó RenderTerrainTile

    if (TER_FLAG == 2) {
        // ── capa de billboards de pasto/arena, movida por el viento ────────
        // Depende de 0x0055A76C (TerrainOverlayGate): nadie lo escribe, pero es una
        // constante de .data que en el binario vale 1.
        if (TER_ALPHA[TER_IDX1] <= 0.0f && TER_ALPHA[TER_IDX2] <= 0.0f &&
            TER_ALPHA[TER_IDX3] <= 0.0f && TER_ALPHA[TER_IDX4] <= 0.0f &&
            !WaterRenderDisableFlag && (gMapManager.GetCurrentMap() < 11 || gMapManager.GetCurrentMap() > 16))   // CurrentLayer
        {
            int slot = (int)(unsigned char)TER_L1[TER_IDX1] + 50;
            BITMAP_t* bmp = &Bitmaps[slot];
            // DESVIACION: distancia de dibujado; lejos no va el pasto.
            if (bmp->Buffer && DrawDistance::Detailed((xi + 0.5f) * GridToWorldScale, (yi + 0.5f) * GridToWorldScale)) {
                if(!batch.active)GL_BindTextureSlot(slot);     // BindTexture
                float yfa = bmp->Height + bmp->Height;
                float u = xf * 0.25f + TerrainNoiseTable[(unsigned char)yi]; // TerrainGrassTexture[(yi&0xFF)+1]
                float (*tc)[2] = TER_TEX;
                tc[0][0] = u;          tc[0][1] = 0.0f;
                tc[1][0] = u + 0.25f;  tc[1][1] = 0.0f;
                tc[2][0] = u + 0.25f;  tc[2][1] = 1.0f;
                tc[3][0] = u;          tc[3][1] = 1.0f;
                float (*v)[3] = TER_VERT;
                v[3][0] = v[0][0];  v[3][1] = v[0][1];    // copy corner0 x,y → corner3
                float oldZ0 = v[0][2];
                v[0][2] = v[0][2] + yfa;
                v[3][2] = oldZ0;
                v[1][2] = v[2][2] + yfa;
                v[0][0] = v[0][0] - 50.0f;
                v[1][0] = v[2][0] - 50.0f;
                v[0][1] = v[0][1] + TER_WIND[TER_IDX1];
                v[1][1] = v[2][1] + TER_WIND[TER_IDX2];
                float (*L)[3] = TER_LIGHT;
                // DESVIACION: envío directo con los mismos atributos y orden de esquinas.
                const int indices[4]{TER_IDX1,TER_IDX2,TER_IDX3,TER_IDX4};
                BufferedDraw::Vertex corners[4];
                for (int i=0;i<4;++i) {
                    const int index=indices[i];
                    corners[i]={{v[i][0],v[i][1],v[i][2]},
                        {L[index][0],L[index][1],L[index][2],1},{tc[i][0],tc[i][1],0,1}};
                }
                if(!Batched(3,slot,corners))BufferedDraw::Quad(corners,false);
            }
        }
        return;
    }

    // ── main pass (TerrainFlag 0) ──
    char water = 0;
    char hasL2;
    int tex;
    if (TER_ALPHA[TER_IDX1] < 1.0f || TER_ALPHA[TER_IDX2] < 1.0f ||
        TER_ALPHA[TER_IDX3] < 1.0f || TER_ALPHA[TER_IDX4] < 1.0f)
    {
        unsigned char l1 = TER_L1[TER_IDX1];
        hasL2 = 1;
        tex = l1;
        if (l1 == 5) water = 1;
    } else {
        hasL2 = 0;
        tex = (unsigned char)TER_L2[TER_IDX1];
    }
    FaceTexture(tex, xf, yf, water, 0);     // FaceTexture
    const bool capture=TerrainDraw::Collecting() && !TER_NODRAW;
    TerrainDraw::Tile captured = {};
    if(capture) {
        TerrainDraw::Tile& tile=captured;
        tile.x=xi;tile.y=yi;tile.base=CaptureTexture(tex);
        const int ids[]{TER_IDX1,TER_IDX2,TER_IDX3,TER_IDX4};
        for(int c=0;c<4;++c){tile.indices[c]=ids[c];for(int j=0;j<3;++j)tile.positions[c][j]=TER_VERT[c][j];}
        CaptureUV(tile,false);
    } else RenderFace(tex);                // RenderFace

    if (gMapManager.GetCurrentMap() == 7 && (unsigned char)TER_L2[TER_IDX1] == 5 &&
        (TER_ALPHA[TER_IDX1] > 0.0f || TER_ALPHA[TER_IDX2] > 0.0f ||
         TER_ALPHA[TER_IDX3] > 0.0f || TER_ALPHA[TER_IDX4] > 0.0f))
    {
        int t = (int)WaterTextureNumber + 30;      // WaterTextureNumber + 30
        FaceTexture(t, xf, yf, 0, 1);       // FaceTexture
        if(capture){captured.upper=CaptureTexture(t);captured.layer=TerrainDraw::Layer::Water;CaptureUV(captured,true);}
        else RenderFaceBlend(t);                // RenderFaceBlend
    }
    else if (hasL2 &&
             (TER_ALPHA[TER_IDX1] > 0.0f || TER_ALPHA[TER_IDX2] > 0.0f ||
              TER_ALPHA[TER_IDX3] > 0.0f || TER_ALPHA[TER_IDX4] > 0.0f))
    {
        int t2 = (unsigned char)TER_L2[TER_IDX1];
        if (t2 != 5) water = 0;
        FaceTexture(t2, xf, yf, water, 0);  // FaceTexture
        if(capture){captured.upper=CaptureTexture(t2);captured.layer=TerrainDraw::Layer::Alpha;CaptureUV(captured,true);}
        else RenderFaceAlpha(t2);               // RenderFaceAlpha
    }
    if(capture)TerrainDraw::Submit(captured);
}

// Terrain_RenderTerrain.cpp
// Dibujo del terreno (RenderTerrain), agua y frustum 2D del terreno.
extern "C" const char* Guild_GetMarkName(int row);
void Terrain_BeginBufferedPass();
void Terrain_BeginBatch();
void Terrain_EndBatch();

// El rango de guild pide C1 plano (Encrypt=0).
extern "C" void GuildCreator_CloseFromResult(void);

// Inventory pool bases — defined in src/HUD_Pass3.cpp.
// Lo usan los llamadores de Inventory_ClickHandler de abajo para recorrer los arrays de grilla correctos.
extern "C" BYTE OffsetInventoryItems[];
extern "C" BOOL ChaosBoxRequestClose(void);
extern "C" BYTE Inventory[];
extern "C" BYTE ShopItems[];   // pool dedicado de la tienda
extern "C" BYTE OffsetTradeItems[];
extern "C" BYTE OffsetWarehouseItems[];
extern "C" BYTE OffsetMixItems[];

// Combat_SendMovePathPacket (Send_MovePacket), Combat_DispatchHeroSkillAttack (Attack), Combat_CheckArrowRequirement (CheckArrow),
// Combat_UseElfSkill (UseSkillElf), Action (Action big switch):
// viven en src/Combat.cpp.

// IDA: TERRAIN_INDEX (0x004F6C30)
int  __cdecl TERRAIN_INDEX(int param_1, int param_2) { return param_2 * 0x100 + param_1; }
// IDA: RenderTerrain (0x004F9AC0)
// Reemplaza la fallback flat-shaded previa por el decompile fiel de IDA (352 b).
// Mantiene flujo y orden de Render States del binario:
//   sub_4F98C0 (terrain light setup) → WaterMove update → [Edit: SelectFlag=0 +
//   Map_InitRayCast | Run: DisableAlphaBlend] → TerrainFlag=0 →
//   RenderTerrainFrustrum(EditFlag) → [Edit: si SelectFlag, RenderTerrainTile del
//   tile pickeado | Run: EnableAlphaTest(1) → overlay pass TerrainFlag=2 →
//   ambient objects → DisableDepthTest/EnableCullFace/AlphaBitmaps/EnableDepthTest]
//   → toggle ^=1 → sub_4F9A30.
//
// Dependencias verificadas en IDA (bytes de operando):
//   Hero=0x07abf5d8, World(0x0055a7ac), WorldTime=0x05826e08,
//   WaterMove=0x07eeb214, SelectFlag=0x07eab1fc, SelectXF/YF=0x080ab288/28c,
//   TerrainFlag=0x0838bc44, toggle=0x0839bc88, TerrainOverlayGate=0x0055a76c.
//   - WorldTime: en el binario es float ((float)timeGetTime() en CalcFPS 0x43FD70);
//     en nuestro codebase es int g_AnimTick y todos sus readers lo usan como int.
//     Se lee `(long long)WorldTime % N`, NO `(int)`.  `timeGetTime()`
//     pasa de 2^31 ms a las ~24.8 dias de uptime y ahi el cast a int satura, con
//     lo que la animacion de agua queda congelada.  IDA usa `(long long)WorldTime`
//     en todos sus sitios justamente por eso.
//   - TerrainOverlayGate: único xref es el read de abajo (sin writer en el binario) → el
//     2º pass overlay (TerrainFlag=2) es inerte también en el original.
//   - Callees aún fallback (a portar en esta cadena): RenderTerrainFrustrum
//     (#2, 0x004F97E0), RenderTerrainTile RenderTerrainTile (#3, 0x004F8480).
static void Terrain_BeginWavePass() {
    Terrain_LightSetup(
        (int)(*(float*)(Hero + 16) * 0.039999999f),   // hero X * 0.04 → tile coord
        (int)(*(float*)(Hero + 20) * 0.039999999f),   // hero Y * 0.04
        3,
        -70,
        (int)TerrainLightBufToggle);
}
static void Terrain_EndWavePass() {
    TerrainLightBufToggle ^= 1u;
    Terrain_WaterWaveUpdate((int)TerrainLightBufToggle);
}
// DESVIACION: la pasada visual avanza el agua una vez por paso de 40 ms.
// El picking conserva sus llamadas adicionales dentro de SIM.
void Terrain_TickRenderWater() {
    if (SceneFlag != 5 || InputCooldownTicks > 30 || !Hero) return;
    if (gMapManager.GetCurrentMap() != 10 && !gUserSettings.GetAntilag(ANTILAG_FLOOR)) {
        Terrain_BeginWavePass();
        Terrain_EndWavePass();
    }
}

void __cdecl RenderTerrain(char EditFlag) {
    // DESVIACION (DLL Antilag, ret en 0x004F9AC0): sin piso.  El DLL cortaba
    // también la pasada de picking (EditFlag=1, Player_InputTick) y el click al
    // suelo dejaba de mover al personaje; acá sólo se omite el dibujo.
    if (!EditFlag && gUserSettings.GetAntilag(ANTILAG_FLOOR)) return;
    if (EditFlag) Terrain_BeginWavePass();

    if (gMapManager.GetCurrentMap() == 8)
        WaterMove = (float)((long long)WorldTime % 40000) * 0.000024999999f;  // WaterMove (Tarkan)
    else
        WaterMove = (float)((long long)WorldTime % 20000) * 0.000049999999f;  // WaterMove

    if (EditFlag) {
        TilePickResultFlag = 0;                 // SelectFlag = 0
        Map_InitRayCast();                   // Map_InitRayCast (sub_512D30)
    } else {
        GL_ResetState();                   // DisableAlphaBlend
    }

    TerrainFlag = 0;                     // TerrainFlag = 0
    const bool modern=!EditFlag && TerrainDraw::Requested() && !TerrainNoDrawFlag;
    if(modern)Terrain_BeginBufferedPass();
    else if(!EditFlag)Terrain_BeginBatch();
    RenderTerrainFrustrum(EditFlag != 0);
    Terrain_EndBatch();
    if(modern && !TerrainDraw::End())RenderTerrainFrustrum(false);

    if (EditFlag) {
        if (TilePickResultFlag) {               // SelectFlag → render del tile pickeado
            float sxf = *(float*)&SelectXF;   // SelectXF
            float syf = *(float*)&SelectYF;   // SelectYF
            RenderTerrainTile(*(int*)&sxf, *(int*)&syf, (int)sxf, (int)syf,
                         1.0f, 1, (int)(unsigned char)EditFlag);
        }
    } else {
        GL_SetBlendSrcOver('\x01');             // EnableAlphaTest(1)
        if (TerrainOverlayGate && gMapManager.GetCurrentMap() != 7) { // overlay (inerte: 0x0055A76C nunca seteado)
            TerrainFlag = 2;             // TerrainFlag = 2
            // DESVIACION: el pasto (billboards) recibe sombra pero no la proyecta.
            Gfx::SetShadowCasting(false);
            Terrain_BeginBatch();
            RenderTerrainFrustrum(false);
            Terrain_EndBatch();
            Gfx::SetShadowCasting(true);
        }
        Terrain_SpawnAmbientObjects();                   // Terrain_SpawnAmbientObjects (sub_4F7060)
        GL_DisableDepthTest();                   // DisableDepthTest
        GL_EnableCullFace();                   // EnableCullFace
        RenderTerrainAlphaBitmaps();                   // RenderTerrainAlphaBitmaps (sub_479540)
        GL_EnableDepthTest();                   // EnableDepthTest
    }

    if (EditFlag) Terrain_EndWavePass();
}

#if 0
// ── Fallback flat-shaded previa (REEMPLAZADA por el port 1:1 de RenderTerrain) ──
// Bloque inactivo, conservado solo como referencia del path cámara/proyección.
static void RenderTerrain_FallbackUnused(char EditFlag) {
    if (!Hero) return;
    // BUG-FIX 2026-04-28: Edit mode (EditFlag=1) lo llama Player_InputTick para
    // mouse picking — necesita iterar tiles y llamar a RenderTerrainTile con flag de
    // picking, que calcula la intersección rayo-tile y guarda el resultado en
    // SelectXF / SelectYF. Sin esto el click al suelo no genera path,
    // entonces el hero nunca se mueve.

    // Simplified iteration: 64x64 tile area centered on hero.
    if (!Hero) return;
    BYTE* hero = (BYTE*)Hero;
    float hx = *(float*)(hero + 0x10);
    float hy = *(float*)(hero + 0x14);
    int gridCenterX = (int)(hx / GridToWorldScale);
    int gridCenterY = (int)(hy / GridToWorldScale);

    // BUG-FIX 2026-04-29: 64x64 era muy chico. Cámara con pitch -55° y zoom
    // estándar muestra ~80-100 tiles. Cursor podía caer fuera del scan.
    int xStart = gridCenterX - 64, xEnd = gridCenterX + 64;
    int yStart = gridCenterY - 64, yEnd = gridCenterY + 64;
    if (xStart < 0) xStart = 0;
    if (yStart < 0) yStart = 0;
    if (xEnd > 254) xEnd = 254;
    if (yEnd > 254) yEnd = 254;

    if (EditFlag) {
        // Mouse-pick mode: don't draw, just iterate tiles + call RenderTerrainTile
        // with picking flag.  RenderTerrainTile internally tests mouse ray against
        // el quad del tile y guarda las coordenadas de grilla del impacto en SelectXF/28c.
        for (int yi = yStart; yi < yEnd; ++yi) {
            for (int xi = xStart; xi < xEnd; ++xi) {
                float xf = (float)xi;
                float yf = (float)yi;
                RenderTerrainTile(*(int*)&xf, *(int*)&yf, xi, yi, 1.0f, 1, (int)'\x01');
            }
        }
        return;
    }

    // IDA RenderTerrain (0x004F9AC0) abre el path EditFlag=0 con DisableAlphaBlend().
    // Usamos el wrapper 1:1 (GL_ResetState) en vez de glEnable/glDisable crudo para
    // mantener sincronizado el caché de estado GL (AlphaBlendType/AlphaTestEnable/
    // TextureEnable) que comparten todos los passes. Estado resultante: blend OFF,
    // cull ON, escritura de profundidad ON, alpha-test OFF, textura ON.
    GL_EnableDepthTest();                  // EnableDepthTest (la fallback dibuja con depth test)
    GL_ResetState();                  // DisableAlphaBlend — estado opaco base

    // Trackea la última textura bindeada para minimizar los binds.
    int lastTex = -1;

    for (int yi = yStart; yi < yEnd; ++yi) {
        for (int xi = xStart; xi < xEnd; ++xi) {
            float xf = (float)xi;
            float yf = (float)yi;
            int idx0 = yi * 256 + xi;
            int idx1 = yi * 256 + (xi + 1);
            int idx2 = (yi + 1) * 256 + (xi + 1);
            int idx3 = (yi + 1) * 256 + xi;
            float wx0 = xf * 100.0f, wy0 = yf * 100.0f;
            float wx1 = wx0 + 100.0f, wy1 = wy0 + 100.0f;
            float h0 = DC_HEIGHT(idx0);
            float h1 = DC_HEIGHT(idx1);
            float h2 = DC_HEIGHT(idx2);
            float h3 = DC_HEIGHT(idx3);

            // BUG-FIX 2026-05-01: el .map almacena tile-type INDICES (0-13)
            // por celda (TileGrass01=0, TileGrass02=1, TileGround01=2, ...,
            // TileRock07=13). El GL slot real es 0x23 + index. Antes el código
            // usaba el index directo como slot → leía texturas de UI/items
            // (slots 0..0xC son cursor sprites) → "suelo mosaico" UI.
            // Tiles cargados en OpenWorld: 0x23 grass1, 0x24 grass2, 0x25 ground1,
            // 0x26 ground2, 0x27 ground3, 0x28 water, 0x29 wood, 0x2a-0x30 rock1-7.
            int tileIdx = (int)(unsigned char)TerrainMappingLayer1[idx0];
            int tileTex = 0x23 + tileIdx;
            if (tileTex < 0x23 || tileTex > 0x30) tileTex = 0x23;   // fallback grass01
            if (tileTex != lastTex) {
                GL_BindTextureSlot(tileTex);          // glBindTexture (texture system)
                lastTex = tileTex;
            }

            // Per-vertex lighting (TerrainLightData ya confirmado en valores 0.84-0.94 OK).
            // BUG-FIX 2026-05-03: algunos tiles se renderizan violeta/magenta porque
            // TerrainLightData tiene valores por canal raros (p.ej. R=alto, G=0, B=alto)
            // en tiles donde TerrainLight.OZJ tiene un color inusual o
            // FUN_004f71c0 wasn't fully populated. Helper sanitizes per-vertex
            // luz: si algún canal está en 0, lo reemplazamos por el promedio de los otros o 0.85.
            auto sanitize = [](float r, float g, float b, float* out) {
                int zeros = (r == 0.0f) + (g == 0.0f) + (b == 0.0f);
                if (zeros >= 2) {
                    out[0] = out[1] = out[2] = 0.85f;
                    return;
                }
                if (zeros == 1) {
                    float avg = (r + g + b) * 0.5f;
                    r = (r == 0.0f) ? avg : r;
                    g = (g == 0.0f) ? avg : g;
                    b = (b == 0.0f) ? avg : b;
                }
                // Anti-violet: si la diferencia entre el canal max y min es muy
                // grande (>0.4), el tile tiene una dominancia chromática
                // probablemente del lightmap mal-interpretado. Promediamos para
                // eliminar el tinte saturado pero conservar brillo.
                float mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
                float mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
                if (mx - mn > 0.4f) {
                    float avg = (r + g + b) * (1.0f / 3.0f);
                    out[0] = out[1] = out[2] = avg;
                    return;
                }
                out[0] = r; out[1] = g; out[2] = b;
            };
            float c0[3], c1[3], c2[3], c3[3];
            { const float* dcL = DC_LIGHT(idx0);
            sanitize(dcL[0], dcL[1], dcL[2], c0); }
            { const float* dcL = DC_LIGHT(idx1);
            sanitize(dcL[0], dcL[1], dcL[2], c1); }
            { const float* dcL = DC_LIGHT(idx2);
            sanitize(dcL[0], dcL[1], dcL[2], c2); }
            { const float* dcL = DC_LIGHT(idx3);
            sanitize(dcL[0], dcL[1], dcL[2], c3); }

            BufferedDraw::Begin(BufferedDraw::Primitive::Quads);
            BufferedDraw::Color3fv(c0);
            BufferedDraw::TexCoord2f(0.0f, 0.0f);
            BufferedDraw::Vertex3f(wx0, wy0, h0);
            BufferedDraw::Color3fv(c1);
            BufferedDraw::TexCoord2f(1.0f, 0.0f);
            BufferedDraw::Vertex3f(wx1, wy0, h1);
            BufferedDraw::Color3fv(c2);
            BufferedDraw::TexCoord2f(1.0f, 1.0f);
            BufferedDraw::Vertex3f(wx1, wy1, h2);
            BufferedDraw::Color3fv(c3);
            BufferedDraw::TexCoord2f(0.0f, 1.0f);
            BufferedDraw::Vertex3f(wx0, wy1, h3);
            BufferedDraw::End();
        }
    }

    // IDA RenderTerrain: tras el pass de terreno llama EnableAlphaTest(1). Deja
    // GL_ALPHA_TEST ON (+ blend SRC_ALPHA/ONE_MINUS_SRC_ALPHA, cull OFF) y ese
    // estado PERSISTE hacia los passes de objetos del mundo (Terrain_Render →
    // Entity_PrepareRender), que renderean vegetación/decals con alpha. Sin esto
    // GL_ALPHA_TEST quedaba OFF → las esquinas de los quads con alpha salían
    // opacas = los triángulos negros alrededor de vegetación/objetos.
    GL_SetBlendSrcOver('\x01');            // EnableAlphaTest(1)
}
#endif  // fallback flat-shaded obsoleta

// IDA: CreateFrustrum2D (0x004F8EB0)
// GetScreenWidth NO es un frame counter — es GetScreenWidth(). Los
// constants `TerrainHalfWidthFar=1190.0` y `TerrainHalfWidthNear=540.0` son las half-widths
// de la frustum quad (en view-space units), NO velocidades de rotación.
// ConvertXScale = 1/640 (= screen pixel→aspect ratio).
//
// Construye un quad 2D top-view del frustum proyectado: rota por Z=45° las 4
// corners hardcoded, las traslada por param_1 (cam pos), y las escribe a
// FrustrumX/218 (X/Y respectivamente) en tile coords (×0.01 = ÷100).
//
// Esta versión SÍ funciona para in-game. La duplicada Camera_SetMatrix en
// src/Camera.cpp es código muerto que opera sobre FrustrumCorner1X..1e8
// (corners ya transformadas por Camera_SetupFrustum a world coords), lo cual
// duplicaría la transformación si se invocara — no se llama desde ningún
// lado y no debe wirearse.
// DESVIACION (in-game): el cuadro de tiles sale de cortar el frustum 3D que
// acaba de armar Camera_SetupFrustum (FrustrumVertex: ápice + 4 esquinas en
// coordenadas de mundo) con el plano del suelo, en vez de las constantes
// fijas del binario, que estaban calibradas para el FOV de 35 grados.  Con
// el FOV y el alcance mayores las esquinas de la pantalla quedaban sin
// terreno.  El plano va 300 unidades por debajo del héroe y el cuadro se
// agranda 800 unidades (8 tiles) hacia afuera: TestFrustrum2D mide la
// tolerancia de bloques y objetos con el producto cruz sin normalizar, así
// que con un cuadro más grande esa tolerancia se achica y los bloques de
// 16x16 cerca del borde quedaban afuera (objetos que no aparecían).
// DESVIACION: con la cámara 3D o la distancia de dibujado ampliada, el corte
// del frustum con el plano del suelo queda más chico que lo que se ve (cámara
// alta e inclinada, terreno con relieve) y los costados quedaban sin tiles.
// Acá el cuadro es el rectángulo que encierra la cámara y las cuatro esquinas
// del frustum llevadas hasta donde dibuja la proyección (están al 90 % del
// alcance, 0.9f, y la proyección llega al 140 %, PerspectiveFarScale), más
// 800 de margen. Cubre todo lo visible con cualquier inclinación.
static void CreateFrustrum2D_Footprint()
{
    const float ax = FrustrumVertex, ay = FrustrumCorner0Y;
    const float cx[4] = { FrustrumCorner1X, FrustrumCorner2X, FrustrumCorner3X, FrustrumCorner4X };
    const float cy[4] = { FrustrumCorner1Y, FrustrumCorner2Y, FrustrumCorner3Y, FrustrumCorner4Y };
    const float k = PerspectiveFarScale / 0.9f;
    float minX = ax, maxX = ax, minY = ay, maxY = ay;
    for (int i = 0; i < 4; ++i) {
        const float x = ax + (cx[i] - ax) * k, y = ay + (cy[i] - ay) * k;
        if (x < minX) minX = x;
        if (x > maxX) maxX = x;
        if (y < minY) minY = y;
        if (y > maxY) maxY = y;
    }
    minX = (minX - 800.0f) * 0.01f; maxX = (maxX + 800.0f) * 0.01f;
    minY = (minY - 800.0f) * 0.01f; maxY = (maxY + 800.0f) * 0.01f;
    // Sentido horario: TestFrustrum2D exige producto cruz positivo en cada lado.
    FrustrumX[0] = minX; FrustrumY[0] = maxY;
    FrustrumX[1] = maxX; FrustrumY[1] = maxY;
    FrustrumX[2] = maxX; FrustrumY[2] = minY;
    FrustrumX[3] = minX; FrustrumY[3] = minY;
    // El rectángulo de tiles que se recorre tiene que abarcar el cuadro entero.
    // Mismo redondeo a bloques de 4 y límites que Camera_SetupFrustum.
    auto bound = [](float tile, int extra) {
        int t = (int)floorf(tile);
        t = ((t + (t >> 31 & 3)) >> 2) * 4 + extra;
        return (DWORD)(t < 0 ? 0 : t > 0xfb ? 0xfb : t);
    };
    FrustrumBoundMinX_1 = bound(minX, -4); FrustrumBoundMaxX_1 = bound(maxX, 4);
    FrustrumBoundMinY_1 = bound(minY, -4); FrustrumBoundMaxY_1 = bound(maxY, 4);
}

static bool CreateFrustrum2D_FromFrustum(const float *ground)
{
    if (gCamera3D.IsEnabled()) {
        CreateFrustrum2D_Footprint();
        return true;
    }
    const float apex[3] = { FrustrumVertex, FrustrumCorner0Y, FrustrumCorner0Z };
    const float corner[4][3] = {
        { FrustrumCorner1X, FrustrumCorner1Y, FrustrumCorner1Z },   // arriba-izquierda
        { FrustrumCorner2X, FrustrumCorner2Y, FrustrumCorner2Z },   // arriba-derecha
        { FrustrumCorner3X, FrustrumCorner3Y, FrustrumCorner3Z },   // abajo-derecha
        { FrustrumCorner4X, FrustrumCorner4Y, FrustrumCorner4Z },   // abajo-izquierda
    };
    const float groundZ = ground[2] - 300.0f;
    if (apex[2] <= groundZ) return false;

    float p[4][2];
    float cx = 0.0f, cy = 0.0f;
    for (int i = 0; i < 4; ++i) {
        const float dz = corner[i][2] - apex[2];
        float t = 1.0f;
        if (dz < 0.0f) {
            t = (groundZ - apex[2]) / dz;
            if (t > 1.0f) t = 1.0f;
        }
        p[i][0] = apex[0] + (corner[i][0] - apex[0]) * t;
        p[i][1] = apex[1] + (corner[i][1] - apex[1]) * t;
        cx += p[i][0] * 0.25f;
        cy += p[i][1] * 0.25f;
    }
    for (int i = 0; i < 4; ++i) {
        float dx = p[i][0] - cx, dy = p[i][1] - cy;
        const float len = sqrtf(dx * dx + dy * dy);
        if (len > 0.001f) { dx = dx / len * 800.0f; dy = dy / len * 800.0f; }
        FrustrumX[i] = (p[i][0] + dx) * 0.01f;
        FrustrumY[i] = (p[i][1] + dy) * 0.01f;
    }
    return true;
}

void __cdecl CreateFrustrum2D(float *param_1)
{
    if (SceneFlag == 5 && CreateFrustrum2D_FromFrustum(param_1)) return;

    float pts[15];   // euler[0..2], then 4×vec3 input offsets [3..14]
    float rot[12];   // 3×4 rotation matrix
    float out[12];   // 4 transformed output positions

    int iVar2 = GetScreenWidth();   // GetScreenWidth (= 640 normalmente)
    // En pantalla ancha el mundo es de ancho completo: la fracción sale del
    // viewport y el semiancho crece con el aspecto (el frustum de 4:3 lo recortaría).
    float widthScale = (float)iVar2 * ConvertXScale;
    if (gWindow.IsWide() && gWindow.GetHeight() > 0)
        widthScale = ((float)gWindow.GetRealWidth() / (float)gWindow.GetHeight()) / (4.0f / 3.0f);
    float angle_cbc = widthScale * TerrainHalfWidthFar;  // sw/640 * 1190 = far half-width
    float angle_cb8 = widthScale * TerrainHalfWidthNear;  // sw/640 * 540  = near half-width

    // Euler angles for AngleMatrix (X=0, Y=0, Z=45°) — top-down orientation
    pts[0] = 0.0f; pts[1] = 0.0f; pts[2] = 45.0f;

    // 4 view-space corner offsets (X stride = far/near width, Y stride = depth)
    pts[3]  = -angle_cbc; pts[4]  =  1272.0f; pts[5]  = 0.0f;  // top-left
    pts[6]  =  angle_cbc; pts[7]  =  1272.0f; pts[8]  = 0.0f;  // top-right
    pts[9]  =  angle_cb8; pts[10] =  -672.0f; pts[11] = 0.0f;  // bot-right
    pts[12] = -angle_cb8; pts[13] =  -672.0f; pts[14] = 0.0f;  // bot-left

    Matrix_BuildFromEuler(pts, rot);   // AngleMatrix (Euler→3x4)

    for (int i = 0, j = 0; i < 0x30; j += 4, i += 0xc) {
        float *pfVar1 = (float*)((char*)out + i);
        Vector_Rotate((float*)((char*)pts + i + 0xc), rot, pfVar1);  // VectorRotate
        pfVar1[0] += param_1[0];
        pfVar1[1] += param_1[1];
        pfVar1[2] += param_1[2];
        *(float*)((char*)&FrustrumX + j) = pfVar1[0] * 0.01f;  // X (tile coords)
        *(float*)((char*)&FrustrumY + j) = pfVar1[1] * 0.01f;  // Y
    }
}

// ── Terrain_LightSetup (IDA-activated, absent in Ghidra) ──
int __cdecl Terrain_LightSetup(int a1, int a2, int a3, int a4, int a5)
{
  int v5; // esi
  int v6; // edi
  int v7; // ebx
  int v8; // ecx
  int result; // eax
  int v10; // ebp
  int v11; // edx
  int v12; // ebx
  int v13; // esi
  int v14; // ebp
  long long v15; // rax
  char *v16; // [esp+0h] [ebp-10h]
  float v17; // [esp+8h] [ebp-8h]
  int v18; // [esp+Ch] [ebp-4h]
  int v19; // [esp+14h] [ebp+4h]
  int v20; // [esp+18h] [ebp+8h]
  int v21; // [esp+24h] [ebp+14h]

  v5 = a3;
  v6 = a1;
  v16 = (char *)&GrassWindWaveBuffer + 0x40000 * a5;
  v17 = 1024.0 / (double)a3 * (1024.0 / (double)a3);
  if ( a1 < 0 )
  {
    v6 = rand() % (255 - 2 * a3) + a3 + 1;
  }
  v7 = a2;
  if ( a2 < 0 )
  {
    v7 = rand() % (255 - 2 * a3) + a3 + 1;
  }
  v8 = a3 * a3;
  v18 = a3 * a3;
  result = -a3;
  v10 = -a3;
  v21 = -a3;
  v19 = a3;
  if ( v6 - a3 < 1 )
  {
    v21 = 1 - v6;
    v10 = 1 - v6;
  }
  if ( v7 - a3 < 1 )
  {
    result = 1 - v7;
  }
  if ( v6 + a3 > 255 )
  {
    a3 = 255 - v6;
  }
  if ( v7 + v5 > 255 )
  {
    v19 = 255 - v7;
  }
  v11 = result;
  v20 = result;
  if ( result < v19 )
  {
    v12 = v6 + ((result + v7) << 8);
    do
    {
      v13 = v10;
      if ( v10 < a3 )
      {
        v14 = v11 * v11;
        do
        {
          if ( v14 + v13 * v13 < v8 )
          {
            v15 = (long long)((cos(sqrt((double)(v14 + v13 * v13) * v17)) + 65535.0) * (double)a4);
            v11 = v20;
            *(DWORD *)&v16[4 * v12 + 4 * v13] += (int)v15 >> 19;
            v8 = v18;
          }
          ++v13;
        }
        while ( v13 < a3 );
        v10 = v21;
      }
      result = v19;
      ++v11;
      v12 += 256;
      v20 = v11;
    }
    while ( v11 < v19 );
  }
  return result;
}

// Terrain_Tile.cpp
// Tile attribute flag operations on the 256×256 tile map at TerrainWallFlags.
//
// IDA: FUN_004f6ef0 @ 0x004f6ef0 — Terrain_SetTileAttributeBits
// IDA: SubTerrainAttribute @ 0x004f6f10 — Terrain_ClearTileAttributeBits
// IDA: FUN_004f6f30 @ 0x004f6f30 — Terrain_UpdateTileAttributeRect
//
// The tile map is a flat byte[256][256] array.
// Each byte holds per-tile attribute flags (walkable, safe zone, etc.).
// Access: map[y * 256 + x]



// IDA: FUN_004f6ef0 — Terrain_SetTileAttributeBits
// Sets flag bits param_3 at tile (param_1, param_2).
void __cdecl Terrain_SetTileAttributeBits(int param_1,int param_2,int param_3)
{
  TerrainWallFlags[param_2 * 0x100 + param_1] = (char)(TerrainWallFlags[param_2 * 0x100 + param_1] | (byte)param_3);
  return;
}


// IDA: SubTerrainAttribute — Terrain_ClearTileAttributeBits
// Clears flag bits param_3 at tile (param_1, param_2).
void __cdecl Terrain_ClearTileAttributeBits(int param_1,int param_2,int param_3)
{
  TerrainWallFlags[param_2 * 0x100 + param_1] = (char)(TerrainWallFlags[param_2 * 0x100 + param_1] & ~(byte)param_3);
  return;
}


// IDA: FUN_004f6f30 — Terrain_UpdateTileAttributeRect
// Sets or clears flag param_5 across a rectangular region of tiles.
// Region: x in [param_1, param_1+param_3), y in [param_2, param_2+param_4).
// param_6 == 0: clear flags; param_6 != 0: set flags.
void __cdecl Terrain_UpdateTileAttributeRect(int param_1,int param_2,int param_3,int param_4,int param_5,int param_6)
{
  int iVar1;
  int iVar2;

  if (0 < param_4) {
    do {
      iVar1 = param_3;
      iVar2 = param_1;
      if (0 < param_3) {
        do {
          if (param_6 == '\0') {
            Terrain_ClearTileAttributeBits(iVar2,param_2,param_5);
          }
          else {
            Terrain_SetTileAttributeBits(iVar2,param_2,param_5);
          }
          iVar1 = iVar1 + -1;
          iVar2 = iVar2 + 1;
        } while (iVar1 != 0);
      }
      param_2 = param_2 + 1;
      param_4 = param_4 + -1;
    } while (param_4 != 0);
  }
  return;
}

// Terrain_Utils.cpp
// IDA: Terrain_GetTileIndex (0x004F6C40)
// RequestTerrainHeight @ 0x004f7500  — Terrain_HeightAt
//
// Grid_TileIndex:
//   Converts (x, y) grid coordinates to a flat tile index:
//   index = (y & 0xFF) * 256 + (x & 0xFF)
//
// Terrain_HeightAt:
//   Bilinear-interpolates the terrain height at a given (x, y) position.
//   Height map is a 256x256 float array at BackTerrainHeight.
//   Only active in game state 5 (in-game); returns 0.0 otherwise.
//   Parameters arrive on the x87 FPU stack (extraout_ST0 = x frac,
//   extraout_ST1 = y frac); Ghidra cannot represent this in the
//   function signature.
//
// Globals:
//   SceneFlag — current game state (5 = in-game)
//   BackTerrainHeight — terrain height map float[256][256]
//   FloatZeroB — float constant 0.0


int __cdecl Terrain_GetTileIndex(uint param_1,uint param_2)

{
  return (param_2 & 0xff) * 0x100 + (param_1 & 0xff);
}


// IDA: RequestTerrainHeight (0x004F7500)
// Bilinear interpolation of terrain height at world (xf, yf).
float __cdecl RequestTerrainHeight(float xf, float yf)
{
    // Desviación: IDA retorna si SceneFlag != 5, pero Recv_JoinMapServer llama a
    // CreateCharacterPointer antes de que la escena pase a 5. Acá alcanza con que
    // el mundo esté cargado (World válido y BackTerrainHeight con el height map).
    if ((int)gMapManager.GetCurrentMap() < 0) return 0.0f;

    float gx = xf * 0.01f;
    float gy = yf * 0.01f;
    int   ix = (int)gx;
    int   iy = (int)gy;
    int   ix1 = (ix + 1) & 0xff;
    int   iy1 = (iy + 1) & 0xff;
    int   ix0 = ix & 0xff;
    int   iy0 = iy & 0xff;
    float fx = gx - (float)ix;
    float fy = gy - (float)iy;

    // Bilinear: lerp(lerp(h00, h01, fy), lerp(h10, h11, fy), fx)
    float h00 = DC_HEIGHT(iy0 * 0x100 + ix0);
    float h10 = DC_HEIGHT(iy0 * 0x100 + ix1);
    float h01 = DC_HEIGHT(iy1 * 0x100 + ix0);
    float h11 = DC_HEIGHT(iy1 * 0x100 + ix1);

    float a = (h01 - h00) * fy + h00;
    float b = (h11 - h10) * fy + h10;
    return (b - a) * fx + a;
}


// TestFrustrum2D @ 0x004f8ff0
//
// Terrain_PointInQuad — tests whether a 2D world point (param_1, param_2)
// lies inside (or on the boundary of) the current terrain quad, using a
// signed-area (cross-product) test against param_3.
//
// The terrain quad is stored as 4 projected vertices in FrustrumX (X) and
// FrustrumY (Y), filled by CreateFrustrum2D (Login_CameraUpdate).
// Iterates the 4 edges; if any cross product < param_3, returns a flag-encoded
// short indicating outside/on boundary.  Only active in game state 5.
//
// Returns:
//   encoded short with flags:
//     bit 8  — fVar1 < param_3 (outside edge)
//     bit 10 — NaN result
//     bit 14 — fVar1 == param_3 (on edge)
//   (short)1 if not in game state 5 or all edges pass.
//
// Globals:
//   SceneFlag  — current game state
//   FrustrumX  — quad vertex X array (4 floats)
//   FrustrumY  — quad vertex Y array (4 floats)

undefined2 __cdecl TestFrustrum2D(float param_1,float param_2,float param_3)

{
  // 004F8FF0 TestFrustrum2D returns a boolean.  The prior reconstruction
  // returned diagnostic bit flags for a failed edge; callers use this as a
  // boolean and therefore treated every rejected block as visible.
  if (SceneFlag != 5)
    return 1;

  for (int i = 0, previous = 3; i < 4; previous = i++) {
    const float cross = (FrustrumY[previous] - param_2) *
                        (FrustrumX[i] - param_1) -
                        (FrustrumX[previous] - param_1) *
                        (FrustrumY[i] - param_2);
    if (!(cross > param_3))
      return 0;
  }
  return 1;
}

// Terrain_Water.cpp
// IDA: Terrain_Water (0x004F95E0)
//
// World-tick / terrain water wave animation.
// Two responsibilities:
//   1) Copy per-tile lighting data from the "shadow" buffer (TerrainLightData) to
//      the live buffer (PrimaryTerrainLightStorage) for the current viewport rectangle.
//      Viewport: columns [FrustrumBoundMinX_1 .. FrustrumBoundMaxX_1+3],
//                rows    [FrustrumBoundMinY_1 .. FrustrumBoundMaxY_1+3]
//      Each tile entry is 12 bytes (3 × float), layout:
//        PrimaryTerrainLightStorage[tile*3+0] = TerrainLightData[tile*3+0]  (R or X)
//        PrimaryTerrainLightStorage[tile*3+1] = TerrainLightDataG[tile*3+0]  (G or Y)
//        PrimaryTerrainLightStorage[tile*3+2] = TerrainLightDataB[tile*3+0]  (B or Z)
//
//   2) Compute sine-wave height offsets into WaterWaveHeightTable (float table, row*256+col)
//      for each tile in the same viewport rectangle.
//      If WeatherModeState == 0: fast ocean waves (period 720000 sub-ticks, scale ZBobFreq)
//      If WeatherModeState != 0: slow terrain waves (period 36000, scale 0.01f)
//      Per-tile wave: sin(col * waveFreq + timePhase) * 10.0f
//      waveFreq = 5.0f (normal) or 50.0f (game state 8 = CharSelectInit)
//      col step = 1.0f
//
// Globals:
//   FrustrumBoundMinX_1/94  — viewport top-left (col, row)
//   FrustrumBoundMaxX_1/778 — viewport extents (+3 gives inclusive max)
//   WeatherModeState     — 0=ocean wave mode, else terrain mode
//   World     — World
//   WaterWaveHeightTable     — water height table [row][col] floats
//   PrimaryTerrainLightStorage     — live per-tile lighting buffer (3 floats/tile)
//   TerrainLightData/0c/10 — shadow/pre-computed lighting buffers


int __cdecl Terrain_Water(void)
{
    int   iVar4;
    float fVar1;
    int   iVar2, iVar3;
    uint  uVar5, uVar7, uVar8;
    float *pfVar6;
    float10 fVar11;
    float10 fVar12, fVar13;
    long long uVar14;

    // ── 1) Copy lighting data into live buffer for viewport rect ──────────────
    int rowMax = FrustrumBoundMaxY_1 + 3;
    uVar8 = FrustrumBoundMinY_1;  // viewport start row
    if ((int)FrustrumBoundMinY_1 <= rowMax) {
        int colMax = FrustrumBoundMaxX_1 + 3;
        uVar7 = FrustrumBoundMinY_1;
        do {
            if ((int)FrustrumBoundMinX_1 <= colMax) {
                uVar5 = FrustrumBoundMinX_1;
                do {
                    // tile index = col + row*256 (0x100)
                    iVar2 = (uVar5 & 0xff) + (uVar7 & 0xff) * 0x100;
#if !defined(__DREAMCAST__)
                    iVar3 = iVar2 * 0xc;  // byte offset (3 floats × 4 bytes)
                    uVar5++;
                    // PrimaryTerrainLightStorage está declarado DWORD: castear a char* para que la suma sea
                    // aritmética de bytes (stride real 12 bytes = 3 floats; disasm @
                    // 0x004f9620-23 confirma byte-offset = iVar2*3*4).
                    // IDA copia el float (PrimaryTerrainLight[i][0]=BackTerrainLight[i][0]):
                    // bit-cast del source para preservarlo, igual que G/B.
                    *(unsigned int *)((char*)&PrimaryTerrainLightStorage + iVar3) = *(unsigned int*)&TerrainLightData[iVar2 * 3];
                    *(unsigned int *)((char*)&PrimaryTerrainLightG + iVar3) = (&TerrainLightDataG)[iVar2 * 3];
                    *(unsigned int *)((char*)&PrimaryTerrainLightB + iVar3) = (&TerrainLightDataB)[iVar2 * 3];
#endif
                    uVar8 = FrustrumBoundMinY_1;
                } while ((int)uVar5 <= colMax);
            }
            uVar7++;
        } while ((int)uVar7 <= rowMax);
    }

    // IDA: Terrain_Water (0x004F95E0): la fase usa WorldTime, no otra lectura del reloj.
    // DESVIACION: mantener 64 bits hasta el módulo evita truncar el uptime a 32 bits.
    if (WeatherModeState == 0) {
        // Ocean / water mode: long period (720000 units)
        uVar14 = (long long)WorldTime;
        iVar4  = (int)((long long)uVar14 / 720000);
        fVar11 = (float10)(int)((long long)uVar14 % 720000) * (float10)ZBobFreq;
    } else {
        // Terrain wave mode: short period (36000 units)
        uVar14 = (long long)WorldTime;
        iVar4  = (int)((long long)uVar14 / 36000);
        fVar11 = (float10)(int)((long long)uVar14 % 36000) * (float10)0.01f;
    }

    int iVar2b = gMapManager.GetCurrentMap();

    // ── 3) Fill water height table with sine wave ─────────────────────────────
    if ((int)uVar8 <= rowMax) {
        int iVar9 = (int)uVar8 << 8;   // row * 256
        int colMax2 = FrustrumBoundMaxX_1 + 3;
        int rowCount = (rowMax - (int)uVar8) + 1;
        if ((int)FrustrumBoundMinX_1 <= colMax2) {
            // DESVIACION: la onda depende de columna y tiempo, no de fila.
            // Calcular una vez con la misma aritmética y copiar el resultado
            // preserva también el orden de escritura si las filas se solapan.
            const int columns=(colMax2-FrustrumBoundMinX_1)+1;
            static FloatVec waveColumns = MU_VEC_ZERO(float);
            waveColumns.resize(columns);
            fVar12=(float10)(int)FrustrumBoundMinX_1;
            for(int column=0;column<columns;++column) {
                fVar1=iVar2b==8 ? 50.0f : 5.0f;
                fVar13=(float10)fsin(fVar12*(float10)fVar1+fVar11);
                waveColumns[column]=(float)(fVar13*(float10)10.0f);
                fVar12+=(float10)1.0f;
            }
            do {
                pfVar6=(float*)((char*)&WaterWaveHeightTable+(iVar9+FrustrumBoundMinX_1)*4);
                memcpy(pfVar6,waveColumns.data(),waveColumns.size()*sizeof(float));
                iVar9+=0x100;
            } while(--rowCount!=0);
            iVar4=0; // el contador de columnas original termina en cero.
        }
    }

    return iVar4;
}
