// Render.cpp — merged from Render_BufferedDraw.cpp, Render_Frame.cpp, Render_LegacyBillboards.cpp, Render_LegacyDamageNumbers.cpp, Render_LegacyLinker.cpp, Render_LegacyRotatedRect.cpp, Render_LegacyTrails.cpp, Render_LegacyTransforms.cpp, Render_MatrixStack.cpp, Render_PlayerEquipment.cpp, Render_Skinning.cpp, Render_SpriteHelpers.cpp, Render_WorldHelpers.cpp.

#include "glad.h"
#include "ProfileUploads.h"
#include "GLFunctions.h"
#include "BufferedDraw.h"
#include "Api.h"
#include "FragmentPipeline.h"
#include "ShadowMap.h"
#include "ProfileQueries.h"
#include "Gfx.h"
#include "RenderProfile.h"
#include "RenderState.h"
#include <algorithm>
#include <cstddef>
#include <cstring>
#include "stdafx.h"
#include <cstdlib>
#include "ChatListBox.h"
#include "ITimer.h"
#include "ContentCatalog.h"
#include "UserSettings.h"
#include "Camera3D.h"
#include "HealthBar.h"
#include "Render.h"
#include "Camera.h"
#include "Player_Render.h"
#include "ClothTypes.h"
#include "Materials.h"
#include "globals.h"
#include "functions.h"
#include "Net.h"
#include "RenderInterpolation.h"
#include "RenderSnapshots.h"
#include "FrameLimiter.h"
#include "ModelTypes.h"
#include "ResourceTables.h"
#include "MaterialVisuals.h"
#include "structs.h"
#include "MuEmu.h"
#include "Model_CustomAnim.h"
#include "EquipmentVisuals.h"
#include "Text.h"
#include "MapManager.h"
#include <math.h>
#include "Skinning.h"
#include <array>
#include <map>
#include <vector>
#include "EntityName.h"
#include "IInput.h"
#include "ObjectPose.h"
#include "DrawDistance.h"

// Sin PCH: las funciones modernas se resuelven con glad, no GL/gl.h.
#undef glBufferData
#define glBufferData(...) ::ProfileUploadGL::BufferData(glad_glBufferData,__VA_ARGS__)


extern "C" void DbgLogPublic(const char*);
namespace BufferedDraw::GL {
namespace pc_m0_1 {
// Modos de primitiva con la numeración de OpenGL 1.1 (0..9). Los que no
// existen en 3.3 core (quads, quad strip, polígono) se convierten acá.
enum Mode : unsigned { Points=0, Lines=1, LineLoop=2, LineStrip=3, Triangles=4, TriangleStrip=5, TriangleFan=6, Quads=7, QuadStrip=8, Polygon=9 };
GLuint program=0,buffer=0,array=0,quadBuffer=0;
std::size_t quadCapacity=0;
bool failed=false;
// DESVIACION: los envíos generales escriben en un buffer circular con mapeo
// no sincronizado, en vez de pedir almacenamiento nuevo con glBufferData en
// cada uno. Al llenarse se huérfana entero, como hacía cada glBufferData.
constexpr std::size_t RingBytes=4u<<20;
std::size_t ringCapacity=0,ringUsed=0;
// Devuelve el primer vértice escrito, o -1 si el mapeo falló.
GLint RingWrite(const Vertex* data,std::size_t count) {
    const std::size_t bytes=count*sizeof(Vertex);
    if(bytes>ringCapacity || ringUsed+bytes>ringCapacity) {
        ringCapacity=std::max(bytes,RingBytes);ringUsed=0;
        glBufferData(GL_ARRAY_BUFFER,ringCapacity,nullptr,GL_STREAM_DRAW);
    }
    void* destination=glMapBufferRange(GL_ARRAY_BUFFER,ringUsed,bytes,
        GL_MAP_WRITE_BIT|GL_MAP_UNSYNCHRONIZED_BIT|GL_MAP_INVALIDATE_RANGE_BIT);
    if(!destination) return -1;
    std::memcpy(destination,data,bytes);
    RenderProfile::BufferUpload(bytes); // También contar el tramo escrito por mapeo.
    if(!glUnmapBuffer(GL_ARRAY_BUFFER)) { ringCapacity=ringUsed=0;return -1; }
    const GLint first=static_cast<GLint>(ringUsed/sizeof(Vertex));
    ringUsed+=bytes;return first;
}
bool bound=false;
GLuint boundProgram=0,boundArray=0,boundBuffer=0;
// DESVIACION: compartir la propiedad del pipeline entre geometría general
// y mallas indexadas. Suspend olvida los bindings para que otro productor
// pueda usar el dispositivo; el próximo envío vuelve a ligar los suyos.
void BindPipeline(GLuint nextProgram,GLuint nextArray,GLuint nextBuffer) {
    if (!bound) { bound=true;boundProgram=boundArray=boundBuffer=0; }
    if (boundProgram!=nextProgram) { RenderProfileGL::ObserveProgram(nextProgram);glUseProgram(nextProgram);boundProgram=nextProgram; }
    if (boundArray!=nextArray) { glBindVertexArray(nextArray);boundArray=nextArray; }
    if (boundBuffer!=nextBuffer) { glBindBuffer(GL_ARRAY_BUFFER,nextBuffer);boundBuffer=nextBuffer; }
}
// DESVIACION: cada quad conserva los triángulos 0-1-2 y 0-2-3 sin duplicar
// sus vértices en el buffer de envío.
void EnsureQuadIndices(std::size_t count) {
    if (quadCapacity>=count) return;
    quadCapacity=std::max(count,std::max(std::size_t(256),quadCapacity*2));
    std::vector<unsigned> indices;indices.reserve(quadCapacity*6);
    for (std::size_t q=0;q<quadCapacity;++q) {
        const unsigned v=static_cast<unsigned>(q*4);
        indices.insert(indices.end(),{v,v+1,v+2,v,v+2,v+3});
    }
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,indices.size()*sizeof(unsigned),indices.data(),GL_STATIC_DRAW);
}
const char* vertexBody=R"GLSL(layout(location=0) in vec3 aPosition;
layout(location=1) in vec4 aColor;
layout(location=2) in vec4 aUV;
void main() {
    vec4 position=vec4(aPosition,1);
    gl_Position=uModelViewProjection*position;
    vColor=clamp(aColor,0.0,1.0);
    vUV=uTextureMatrix*aUV;
    vFogDistance=abs((uModelView*position).z);
}
)GLSL";
}
using namespace pc_m0_1;
bool Initialize() {
    if (program) return true;
    if (failed || !Platform::GL33Ready()) return false;
    program=FragmentPipelineGL::Create(vertexBody);
    if (!program) { failed=true;return false; }
    glGenBuffers(1,&buffer);glGenBuffers(1,&quadBuffer);glGenVertexArrays(1,&array);
    glBindVertexArray(array);glBindBuffer(GL_ARRAY_BUFFER,buffer);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,quadBuffer);
    glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),(void*)offsetof(Vertex,position));
    glEnableVertexAttribArray(1);glVertexAttribPointer(1,4,GL_FLOAT,GL_FALSE,sizeof(Vertex),(void*)offsetof(Vertex,color));
    glEnableVertexAttribArray(2);glVertexAttribPointer(2,4,GL_FLOAT,GL_FALSE,sizeof(Vertex),(void*)offsetof(Vertex,uv));
    glBindVertexArray(0);
    bound=false;
    if (!buffer || !quadBuffer || !array || glGetError()!=GL_NO_ERROR) { Release();failed=true;return false; }
    // Contexto nuevo: el estado en CPU arranca igual que el del dispositivo.
    Gfx::ResetState();
    return true;
}
void Release() {
    if (array) glDeleteVertexArrays(1,&array);
    if (buffer) glDeleteBuffers(1,&buffer);
    if (quadBuffer) glDeleteBuffers(1,&quadBuffer);
    if (program) FragmentPipelineGL::Release(program);
    array=buffer=program=quadBuffer=0;quadCapacity=0;ringCapacity=ringUsed=0;failed=false;
    bound=false;boundProgram=boundArray=boundBuffer=0;
}
void Submit(unsigned mode,const Vertex* vertices,std::size_t count) {
    if (!program) return;
    // DESVIACION: sombras proyectadas (opción), guardar lo que proyecta.
    if (ShadowMapGL::Capturing()) ShadowMapGL::CaptureImmediate(mode,vertices,count);
    BindPipeline(program,array,buffer);FragmentPipelineGL::Apply(program);
    GLint first=RingWrite(vertices,count);
    if(first<0) {
        // Respaldo: el envío completo como antes.
        glBufferData(GL_ARRAY_BUFFER,count*sizeof(Vertex),vertices,GL_STREAM_DRAW);first=0;
    }
    if (mode==Quads) {
        const std::size_t quads=count/4;
        RenderProfile::Draw(quads*6);
        EnsureQuadIndices(quads);
        glDrawElementsBaseVertex(GL_TRIANGLES,static_cast<GLsizei>(quads*6),GL_UNSIGNED_INT,nullptr,first);
    } else {
        RenderProfile::Draw(count);
        glDrawArrays(mode,first,(GLsizei)count);
    }
}
// Otro productor puede usar el dispositivo: el próximo envío vuelve a ligar.
void Suspend() { bound=false;boundProgram=boundArray=boundBuffer=0; }
// DESVIACION: compartir la propiedad también con el shader de skinning.
void Activate(unsigned shader,unsigned nextArray,unsigned nextBuffer) { BindPipeline(shader,nextArray,nextBuffer); }
void DrawIndexed(unsigned meshArray,unsigned meshBuffer,const Vertex* vertices,std::size_t count,std::size_t indices) {
    if (!program) return;
    BindPipeline(program,meshArray,meshBuffer);FragmentPipelineGL::Apply(program);
    glBufferData(GL_ARRAY_BUFFER,count*sizeof(Vertex),vertices,GL_STREAM_DRAW);
    RenderProfile::Draw(indices);
    glDrawElements(GL_TRIANGLES,static_cast<GLsizei>(indices),GL_UNSIGNED_INT,nullptr);
}
}

// Render_Frame.cpp
// Game_RenderTick @ 0x00525A00  (152 lines, 43 basic blocks)
// Render_GameFrame @ 0x004BBFB0
//
// ── GAME_RENDERTICK ───────────────────────────────────────────────────────────
//
//   Called from Game_MainLoop once per frame after all game-logic updates.
//   Drives the full OpenGL render pipeline: frustum setup → terrain → entities
//   → particles → skills → 2D HUD overlay → SwapBuffers.
//
// ── GLOBALS ──────────────────────────────────────────────────────────────────
//
//   EnableMainRender  — server-ack gate (return immediately if 0)
//   InputCooldownTicks  — frame render counter (HashTable ref; return if > 0x1e = 30)
//   FogEnable  — cleared to 0 at frame start
//   CameraTopViewEnabled  — special/debug view flag (affects viewport + skips some passes)
//   MouseRayEndPoint  — out: world-space mouse ray direction [3 floats]
//   MouseX  — mouse X (screen coords)
//   MouseY  — mouse Y
//   Hero  — entity array (stride 0x394); slot used for camera
//   ConvertXScaleBits  — float: viewport→FOV scale factor
//   World  — World (drives clear color)
//   EditFlag  — depth-test override flag
//   g_bUseChatListBox  — anti-tamper gate
//   SceneFlag  — SceneFlag
//   UiRenderTextObj  — object with flag at +8 (render watchdog?)
//   RenderWatchdogCount  — frame counter for render watchdog (reset at 10)
//
// ── ENTRY GUARD ──────────────────────────────────────────────────────────────
//
//   if (EnableMainRender == '\0') return;   // server not yet confirmed
//   HashTable ref-count block on InputCooldownTicks (anti-tamper / frame limiter)
//   if (iVar5 > 0x1e) return;           // skip frame if counter too high
//
// ── CAMERA POSITION ──────────────────────────────────────────────────────────
//
//   MoveMainCamera() → Camera_IsSpectator()
//   if '\0' (normal): cam_pos = entity[slot][+0x10..+0x18]  (X,Y,Z floats)
//   else (spectator): cam_pos = entity[slot][+0x170..+0x178]
//
// ── VIEWPORT + FRUSTUM ───────────────────────────────────────────────────────
//
//   iVar5 = GetScreenWidth()              → Screen_GetWidth()
//   GL_BeginViewport(0, 0, width, 0x30)     → GL_SetViewport(0, 0, w, 48)
//                                          (top 48-px strip — minimap area?)
//   FUN_004f9050(width * scale, &cam_pos) → Camera_SetupFrustum(fov_w, pos)
//   GL_PopMatrixAll()
//
// ── CLEAR COLOR (World) ─────────────────────────────────────────────
//
//   0  → glClearColor(0.039f, 0.078f, 0.055f, 1) — dark greenish
//   2  → glClearColor(0.000f, 0.000f, 0.039f, 1) — near-black blue
//   10 → glClearColor(0.012f, 0.099f, 0.172f, 1) — dark blue (PvP stage?)
//   *  → glClearColor(0, 0, 0, 1)                — black
//
// ── MAIN VIEWPORT + MOUSE RAY ────────────────────────────────────────────────
//
//   GL_BeginViewport(0, 0, width, 0x1b0 or 0x180) → GL_SetViewport (main 3D area)
//     (0x1b0 = 432 full height; 0x180 = 384 when in debug/special mode)
//   Camera_BuildMouseRay(mouseX, mouseY, &MouseRayEndPoint) → Camera_MouseRay(x, y, out)
//
// ── 3D RENDER PASSES (in order) ──────────────────────────────────────────────
//
//   if World != 10: RenderTerrain('\0') → GL_DepthTest(false)
//   Terrain_Render()    → Terrain_Render()          — tile grid terrain + objects
//   Particle_RenderAll() (IDA: FUN_0046be40)       — particle system draw
//   RenderBoids()    → Entity_UpdatePositions()   — avanza timers/pos de entidades
//                         itera RenderPoolA, campo -0x5a=active, -0x51=pos float
//                         tipo != 0x10a (cofre): actualiza float pos
//   Entity_RenderAll_3D()    → Entity_RenderAll_3D()      — geometría 3D chars/NPCs
//   if EditFlag:    RenderTerrain('\x01')       → GL_DepthTest(true)
//   if !debug_view:     Entity_Render()             → Entity_Render_Sprites() (billboards)
//   RenderFishs()    → Entity_PrepareVisibleList() — proyecta world→screen, cull off-screen
//                         itera RenderPoolB; llama TestFrustrum2D (frustum cull);
//                         si visible: Entity_PrepareRender(); glColor4f(shadow)
//   RenderBugs()    → NPC_UpdateVisibleList()    — misma lógica para pool NpcVisiblePool
//                         tipo 0x186 o sub-state 0x330; rand() para variación
//   FUN_0046cb70()    → SkillEffect_Render()       — proyectiles/efectos de habilidad
//   FUN_00473710()    → ItemDrop_Render()           — items en el suelo
//   RenderEffects()    → MapEffect_RenderAll()      — efectos de mapa (pool MapEffectPoolBase)
//                         itera stride variable; Frustum_TestSphere(pos, 400.0) = cull a 400u
//                         tipos < 0x104 con sub-dispatch
//   FUN_00475110()    → Player_Render()             — jugador local
//   FUN_0046c3e0()    → SpellCircle_RenderAll()    — círculos/efectos mágicos en suelo
//                         itera JointRenderPool; tipo 0: Frame_UpdateTimer, tipo>2: GL_SetBlend2
//                         tex ID = sub_type + 0x48d
//   CheckSprites()    → Portal_Render()             — portales / warp pads
//   GL_BeginSprite()    → Render_Flush()              — 1 instrucción, posiblemente glFlush
//   if World == 2 && WorldMapType not in {3, >=10}:
//     FUN_0046cb70()  → SkillEffect_Render() again  — segunda pasada en in-world state
//   Render_DrawSpritePool()    → Sigil_RenderAll()           — círculos de invocación/sigils
//                         itera LegacySigilPoolOff4 stride 0x1bc; tipos 0/1/2 → blend distinto
//                         llama Render_DrawSprite (Sigil_Draw) + resetea active flag
//   RenderParticles()    → Character_Animate()         — actualiza animaciones de personaje
//                         función compleja con muchos floats; ~50 líneas
//   RenderPoints()    → Sign_RenderAll()            — billboards/letreros en mundo
//                         itera DAT_07c80158 stride 0x70; SetBlendMode(alpha) + EnableAlpha
//                         llama FUN_005120c0(pos, type, pos2, scale, alpha) = Sign_Draw
//   glPopMatrix()
//   Mouse_UpdateHoverTargets()    → EntityInfo_Overlay()        — overlay de info de entidades
//                         usa HashTable + SHORT tipo + floats; función ~40 líneas
//   GL_Begin2D()    → GL_SetupOrtho2D()           — establece proyección ortográfica 2D
//                         glPushMatrix + glMatrixMode + glLoadIdentity + glViewport(0,0,w,h)
//   RenderMonsterName()    → Target_Render()             — info de entidad seleccionada
//                         HudTextVisibleFlag=1; entity lookup via CharactersClient+idx*0x394
//                         GetTextExtentPointA + texto nombre + HP
//
// ── 2D OVERLAY PASS ──────────────────────────────────────────────────────────
//
//   if !debug_view: Render_GameFrame()  → 2D HUD overlay (HUD_Render.cpp)
//   RenderErrorMessage()    → CharInfo_TextRender()       — texto info personaje (stats panel)
//                         múltiples LPCSTR, tagSIZE, texto centrado; ~40+ líneas
//   Scene_MapTick()    → TeleportUI_Update()         — update/click handler del teleport
//                         GL_ResetState() + HudTextVisibleFlag=0; hit-test mouse vs bounds
//                         (InvCursorBoundXMin, InvCursorBoundXMax, 115.0f, InvCursorBoundYMax)
//   UI_RenderNotices()    → PlayerName_Render()         — nombres de jugadores con parpadeo
//                         SetBlendMode + gFont.SelectFont(bold) + glColor3f(1,1,1)
//                         itera SystemChatBuffer stride 0x104; parpadeo via BlinkFrameCounter % 10
//   if (g_bUseChatListBox == 1) || (SceneFlag != 5): UI_RenderChatLogOverlay()
//                     → SystemText_Render()         — notificaciones del sistema
//                         glColor3f(1,1,1) + gFont.SelectFont(normal_font)
//                         CHAR buf[256]; renderiza mensajes del sistema
//   UI_UpdateFpsCounter()    → FPS_TimerReset()            — tick por segundo
//                         gFont.SelectFont(normal_font); timeGetTime() % 1000:
//                         si > 999ms: resetea LastFpsTickMsBits + TotalPacketSize=0 (frame counter)
//   RenderHelpWindow()    → CondText_Render()           — texto condicional (HelpWindowMode==1)
//                         GL_ResetState() + TextLineCount=0; operaciones de string
//   Cursor_Render()    → AnimUI_Render() × 2        — elemento UI animado (6 frames)
//                         SetBlendMode + glColor3f(1,1,1)
//                         ftol()%6 → UV offset: {1,3,5}→local_4=0.5; {2,3,4}→local_8=0.5
//   RenderInfomation3D()    → SpecialMap_Render3D()       — pasada 3D para mapas especiales
//                         guard: InGameUiState ∈ {0x97, 0x99} && ItemActionMode==1
//                         glMatrixMode(GL_PROJECTION) + gluPerspective + LoadCameraMatrix
//   Render watchdog: if (UiRenderTextObj+8==1) && (++RenderWatchdogCount > 10):
//     RenderWatchdogCount = 0; FUN_0040f670(UiRenderTextObj) → Watchdog_Reset()
//   GL_End2D()    → GL_PopMatrix2()             — glPopMatrix() × 2
//   GL_PopMatrixAll()
//   return 1
//
// ── RENDER_GAMEFRAME @ 0x004BBFB0 ────────────────────────────────────────────
//
//   2D HUD overlay pass — renders in 2D ortho projection over the 3D scene.
//   Has 27 CALL instructions.
//
//   Key calls:
//     004BBFC8: GL_SetBlendSrcOver  → GL_Begin2D / ortho setup
//     004BBfe4: [0x005522C4]  → render callback function pointer
//     004BBFEA: GL_SetBlendAdditive  → — (counter/timer update)
//     004BC044: FUN_005128C0  → SwapBuffers / Present
//     004BC0A9: FUN_004BC220  → Render_CharInfoPanel()
//     004BC0AE: FUN_004BCA20  → Render_HPBars()
//     004BC0B3: FUN_004BF540  → AntiTamper_A()
//     004BC0C1: FUN_004BEC00  → Render_CharPartyInfo()
//     004BC0C7: FUN_004BE710  → Render_CharNameTags()
//     004BC0CF: FUN_004BF090  → Render_MacroTimer()
//     004BC0D4: FUN_004BF2D0  → Render_MapLoadText()
//     004BC0D9: FUN_004BD090  → Render_FloatingText()
//     004BC0DE: FUN_004F5820  → Render_QuickButtons()
//     004BC0EE: FUN_004BD2B0  → Render_BottomHUD()
//     004BC0F3: FUN_004BE4F0  → Render_ChatBox()
//     004BC0F8: FUN_004BF990  → AntiTamper_B()
//     004BC0FD: FUN_004BD650  → AntiTamper_C() (largest, 659 lines)
//     004BC102: FUN_004BCD20  → AntiTamper_D()
//     004BC107: Render_Scene3D @ 0x004BFDE0
//     004BC10C: FUN_004F6050  → — post-process?
//     004BC111: FUN_004EB070  → — possibly SwapBuffers wrapper
//
// ── FUNCTION CROSS-REFERENCE ─────────────────────────────────────────────────
//
//   MoveMainCamera  → Camera_IsSpectator()          — '\0' si vista normal
//   GetScreenWidth  → Screen_GetWidth()              — ancho viewport en pixels
//   GL_BeginViewport  → GL_SetViewport(x,y,w,h)       — glViewport wrapper
//   FUN_004f9050  → Camera_SetupFrustum(fov_w, cam_pos)
//   RenderTerrain  → GL_DepthTest(enable)           — glEnable/Disable(GL_DEPTH_TEST)
//   Terrain_Render  → Terrain_Render()
//   Particle_RenderAll (IDA: FUN_0046be40) → particle system draw
//   RenderBoids  → Entity_UpdatePositions()       — timer/pos update pool RenderPoolA
//   Entity_RenderAll_3D  → Entity_RenderAll_3D()
//   Entity_Render  → Entity_Render_Sprites()        — billboards 2D-in-3D
//   RenderFishs  → Entity_PrepareVisibleList()    — frustum cull + PrepareRender
//   RenderBugs  → NPC_UpdateVisibleList()        — cull NPCs pool NpcVisiblePool
//   FUN_0046cb70  → SkillEffect_Render()
//   FUN_00473710  → ItemDrop_Render()
//   RenderEffects  → MapEffect_RenderAll()          — efectos mapa pool MapEffectPoolBase
//   FUN_00475110  → Player_Render()
//   FUN_0046c3e0  → SpellCircle_RenderAll()        — círculos mágicos pool JointRenderPool
//   CheckSprites  → Portal_Render()
//   GL_BeginSprite  → Render_Flush()                 — 1 instrucción
//   Render_DrawSpritePool  → Sigil_RenderAll()              — sigils pool LegacySigilPoolOff4 stride 0x1bc
//   RenderParticles  → Character_Animate()            — animación de personaje (~50 líneas)
//   RenderPoints  → Sign_RenderAll()               — letreros pool DAT_07c80158 stride 0x70
//   Mouse_UpdateHoverTargets  → EntityInfo_Overlay()           — overlay info entidades (HashTable)
//   GL_Begin2D  → GL_SetupOrtho2D()              — glPushMatrix+glMatrixMode+glViewport
//   RenderMonsterName  → Target_Render()               — info entidad seleccionada (entity lookup)
//   RenderErrorMessage  → CharInfo_TextRender()          — texto stats panel (~40+ líneas)
//   Scene_MapTick  → TeleportUI_Update()            — hit-test teleport UI + GL reset
//   UI_RenderNotices  → PlayerName_Render()           — nombres jugadores con parpadeo
//   UI_RenderChatLogOverlay  → SystemText_Render()            — notificaciones sistema
//   UI_UpdateFpsCounter  → FPS_TimerReset()              — tick/s: timeGetTime %1000 reset
//   RenderHelpWindow  → CondText_Render()             — texto condicional HelpWindowMode
//   Cursor_Render  → AnimUI_Render()              — elemento UI 6-frame animado (×2)
//   RenderInfomation3D  → SpecialMap_Render3D()         — 3D pass mapas 0x97/0x99
//   FUN_0040f670  → Watchdog_Reset(obj)
//   GL_End2D  → GL_PopMatrix2()              — glPopMatrix() × 2
//   Camera_BuildMouseRay  → Camera_MouseRay(mouseX, mouseY, out_ray[3])
//   TestFrustrum2D  → Frustum_IsVisible(x, y, z)   — world→screen cull check


// Forward decls for HUD helpers defined later in this TU.
void Render_CharInfoPanel(void);
void Render_HPBars(void);
void Render_CharPartyInfo(void);
extern "C" bool __cdecl RenderNumArrow_(void);
extern "C" int  __cdecl RenderEquipedHelperLife_(bool a2);
extern "C" void __cdecl RenderBrokenItem_(int a1);
void Render_CharNameTags(void);
void Render_MacroTimer(void);
void Render_MapLoadText(void);
void Render_FloatingText(void);
void Render_QuickButtons(void);
void Render_BottomHUD(void);
void Render_ChatBox(void);
void AntiTamper_HashMaintain_A(void);
void AntiTamper_HashMaintain_B(void);
void AntiTamper_HashMaintain_C(void);
void AntiTamper_HashMaintain_D(void);
void Render_HotbarItems3D(void);
void Render_HudPass_4F6050(void);
void Render_HudPass_4EB070(void);

unsigned int Game_RenderTick(void)
{
    // IDA 0x525A00: if (!EnableMainRender) return 0; sin swap se mantiene el
    // ultimo frame (la pantalla de carga) hasta que llega JoinMapServer.
    if (EnableMainRender == 0) return 0;

    // IDA L62-65: con LoadingWorld > 30 (portal pedido al server, CheckGate lo
    // pone en 9999999) devuelve 0 -> sin SwapBuffers, queda el ultimo frame.
    // El port cortaba adentro de Render_Scene3D pero devolvia 1, y el swap
    // mostraba un buffer sin dibujar (pantalla negra al usar un gate).
    if (InputCooldownTicks > 30) return 0;

    // Drena errores GL residuales antes del frame (pops sin push del frame previo
    // durante la transición login→in-game).
    Gfx::ClearErrors();

    // Render_Scene3D ES la RenderMainScene de IDA (@ 0x00525A00) y hace todo el
    // flujo: BeginOpengl, 3D passes, BeginBitmap, HUD via Render_GameFrame,
    // EndBitmap, EndOpengl. No llamar Render_GameFrame acá (recursión).
    Render_Scene3D();
    return 1;
}

// Render_GameFrame — full HUD render pass (IDA sub_4BBFB0).
// Varios nombres heredados ("AntiTamper_HashMaintain_*" y otros marcados
// "was misnamed") NO son anti-tamper: IDA los muestra como funciones de UI.
//
// IDA verified call order (off + name + size in bytes):
//   if (World==8) { swirling-water bg via RenderBitmapUV }
//   glColor3f(1,1,1)
//   sub_4BC220   Render_CharInfoPanel       guild-war/soccer
//   RenderPartyHP                            party HP bars (0x4BCA20, 735 b)
//   RenderNumArrow                           number/arrow overlay (0x4BF540, 1083 b)
//   RenderEquipedHelperLife                  party member helper life (0x4BEC00, 1168 b)
//   RenderBrokenItem                         broken-item warning (0x4BE710, 1255 b)
//   sub_4BF090   Render_MacroTimer
//   sub_4BF2D0   Render_MapLoadText
//   RenderBooleans                           floating-numbers/booleans (0x4BD090, 534 b)
//   sub_4F5820   Render_QuickButtons
//   (*ChatHistoryWidget + 0x10)(self)            chat scroll listbox render
//   RenderMainFrameWindow                    main HUD frame (0x4BD2B0, 919 b)
//   sub_4BE4F0   Render_ChatBox              chat input box
//   RenderExperience                         exp bar/level text (0x4BF990, 1097 b)
//   sub_4BD650                               LARGE HUD pass (3734 b — was misnamed C)
//   sub_4BCD20                               HUD pass D (867 b — was misnamed D)
//   sub_4BFDE0                               3D-projected hotbar items (434 b)
//   sub_4F6050                               HUD pass (973 b, HUD_Pass3.cpp)
//   sub_4EB070                               HUD pass (1342 b, HUD_Pass3.cpp)

static inline float ConvertX_RF(float x) { return x * (float)((double)gWindow.GetRealWidth() / 640.0); }
static inline float ConvertY_RF(float y) { return y * (float)((double)gWindow.GetHeight() / 480.0); }

// ── RenderBitmapUV (0x005128C0) ─────────────────────────────────────────────
// No es intercambiable con `RenderBitmap` (0x5125A0):
//
//   RenderBitmap   toma (u0, v0, u1, v1) y mapea un RECTANGULO de UV.
//   RenderBitmapUV toma (u, v, uWidth, vHeight) y mapea un cuadrilatero
//                  SESGADO — la V de las dos esquinas izquierdas va a
//                  `v + 0.25*vHeight` y `v + 0.75*vHeight`, mientras las
//                  derechas van a `v + vHeight` y `v`.
//
// Ese sesgo es lo que da el arrastre/perspectiva de la arena (tormenta de
// Tarkan); con el rectangulo plano de RenderBitmap la textura se lee como un
// mosaico.
//
// Decodificado del decompile por offsets de stack: el loop
// `glTexCoord2f(t[v9-1], t[v9]); glVertex2f(ya[v9-1], ya[v9])` con v9 = 0,2,4,6
// desborda los arrays `t[5]`/`ya[2]` a proposito y toca los locales vecinos
// (`s`, `v15`, `v16`, `xa`, `v19`..`v23`), o sea depende del layout del frame
// original.  Aca se escriben las 4 esquinas explicitas, que es lo mismo sin
// depender del stack.
static void RenderBitmapUV(int Texture, float x, float y, float Width, float Height,
                           float u, float v, float uWidth, float vHeight)
{
    // Las capas de pantalla cubren también los laterales del ortho desplazado.
    const float x0 = ConvertX_RF(x) - (float)gWindow.GetUiOffsetX();
    const float y0 = (float)gWindow.GetHeight() - ConvertY_RF(y);
    const float w  = ConvertX_RF(Width);
    const float h  = ConvertY_RF(Height);
    const float q  = vHeight * 0.25f;

    GL_BindTextureSlot(Texture);          // BindTexture

    BufferedDraw::Begin(BufferedDraw::Primitive::TriangleFan);
      BufferedDraw::TexCoord2f(u,          v + q);            BufferedDraw::Vertex2f(x0,     y0);
      BufferedDraw::TexCoord2f(u,          v + vHeight - q);  BufferedDraw::Vertex2f(x0,     y0 - h);
      BufferedDraw::TexCoord2f(u + uWidth, v + vHeight);      BufferedDraw::Vertex2f(x0 + w, y0 - h);
      BufferedDraw::TexCoord2f(u + uWidth, v);                BufferedDraw::Vertex2f(x0 + w, y0);
    BufferedDraw::End();
}

void Render_GameFrame(void)
{

    if (gMapManager.GetCurrentMap() == 8) {
        // Tarkan: dos capas de arena a pantalla completa, blend aditivo.
        // IDA Render_GameFrame L14-21.
        GL_SetBlendSrcOver('');                  // EnableAlphaTest(1)
        BufferedDraw::Color4f(1.0f, 1.0f, 1.0f, 0.5f);
        GL_SetBlendAdditive();                        // EnableAlphaBlend (aditivo)
        BufferedDraw::Color3f(0.3f, 0.3f, 0.25f);

        const float scrollA = (float)((long long)WorldTime % 100000) * ScrollWaveFreq; // 0.0002
        const float scrollB = (float)((long long)WorldTime % 100000) * SinFreqWorldTime; // 0.001

        // El original usa `RenderBitmapUV` (0x5128C0), que mapea un cuadrilatero
        // SESGADO en V (el arrastre de la arena), no `RenderBitmap` (0x5125A0).
        // En pantalla ancha el HUD no tapa los extremos inferiores: incluirlos.
        const float overlayHeight = gWindow.IsWide() ? 480.0f : 435.0f;
        RenderBitmapUV(0x494, 0.0f, 0.0f, 640.0f, overlayHeight, scrollA, 0.0f, 0.30000001f, 0.30000001f);
        RenderBitmapUV(0x495, 0.0f, 0.0f, 640.0f, overlayHeight, scrollB, 0.0f, 3.0f, 2.0f);
    }

    BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);

    Render_CharInfoPanel();         // sub_4BC220 (guild-war/soccer banner)
    Render_HPBars();                // RenderPartyHP @ 0x4BCA20
    gHealthBar.DrawViewport();       // DLL HealthBar.cpp, después de las barras de party
    // IDA Render_GameFrame L26-28: cada indicador de arriba a la derecha baja
    // según lo que se dibujó antes (flechas -> vida del helper -> item roto).
    {
        const bool arrows = RenderNumArrow_();                 // 0x4BF540
        const int helperY = RenderEquipedHelperLife_(arrows);  // 0x4BEC00
        RenderBrokenItem_(helperY);                            // 0x4BE710
    }
    Render_MacroTimer();            // sub_4BF090
    Render_MapLoadText();           // sub_4BF2D0
    Render_FloatingText();          // RenderBooleans @ 0x4BD090 (was misnamed)
    Render_QuickButtons();          // sub_4F5820

    // Vtable dispatch — chat-listbox scroll renderer (slot 4 = +0x10).
    // The widget object is constructed in WinMain via ChatListBox_Construct;
    // see UI/ChatListBox.cpp for the per-slot port.  Without this dispatch
    // the chat history scroll UI never paints.
    if (ChatHistoryWidget) {
        DWORD* obj = (DWORD*)ChatHistoryWidget;
        void** vt  = ChatWidget_GetVTable(obj);
        if (vt) {
            typedef void (__fastcall *FnVoid)(DWORD*);
            ((FnVoid)vt[4])(obj);
        }
    }

    Render_BottomHUD();             // RenderMainFrameWindow @ 0x4BD2B0 (was misnamed)
    Render_ChatBox();               // sub_4BE4F0
    AntiTamper_HashMaintain_B();    // RenderExperience @ 0x4BF990 (NOT anti-tamper)
    AntiTamper_HashMaintain_C();    // sub_4BD650 (1000L HUD pass — NOT anti-tamper)
    AntiTamper_HashMaintain_D();    // sub_4BCD20 (240L HUD pass — NOT anti-tamper)
    Render_HotbarItems3D();         // sub_4BFDE0 (3D hotbar items)
    Render_HudPass_4F6050();        // sub_4F6050
    Render_HudPass_4EB070();        // sub_4EB070
}

// Render_CharInfoPanel (sub_4BC220) is implemented in
// src/HUD_Pass2.cpp.  Old comments (claiming "char info panel")
// were misleading — IDA shows it's the guild-war / soccer score banner.

// Render_HPBars (RenderPartyHP @ 0x004BCA20) is implemented in
// src/HUD_Pass1.cpp.  The previous body — kept below in #if 0
// for reference — was a placeholder approximation that wrote a 30×4 red
// quad over every visible entity; the real function only does it for
// party members.
#if 0
void Render_HPBars_OLD(void)
{
    // 2026-04-29 DISABLED: corrompía GL state.
    return;
    if (SceneFlag != 5) return;
    if (Hero == nullptr) return;
    if (CharactersClient == 0) return;
    BYTE* basePtr = (BYTE*)(uintptr_t)CharactersClient;
    for (int s = 0; s < 400; ++s) {
        BYTE* slot = basePtr + s * CHARACTER_STRIDE;
        if (slot[0] == 0) continue;                 // inactive
        if (slot == (BYTE*)Hero) continue;  // skip hero
        if (slot[0x84] == 0) continue;              // not visible

        // World pos at +0x10 (xyz floats). Add height offset so bar floats above head.
        float worldPos[3];
        worldPos[0] = *(float*)(slot + 0x10);
        worldPos[1] = *(float*)(slot + 0x14);
        worldPos[2] = *(float*)(slot + 0x18) + 200.0f;

        int sx = 0, sy = 0;
        Camera_ProjectWorldToScreen(worldPos, &sx, &sy);
        if (sx < 0 || sx > 640 || sy < 0 || sy > 480) continue;  // off-screen

        // Draw black shadow + red bar (HP placeholder = 50%)
        // For now: fixed 30×4 bar
        GL_SetBlendSrcOver('\0');     // disable alpha blend (solid)
        BufferedDraw::Color4f(0.0f, 0.0f, 0.0f, 0.7f);
        // Black BG quad
        BufferedDraw::Begin(BufferedDraw::Primitive::Quads);
        BufferedDraw::Vertex2f((float)(sx - 16), (float)(sy - 8));
        BufferedDraw::Vertex2f((float)(sx + 16), (float)(sy - 8));
        BufferedDraw::Vertex2f((float)(sx + 16), (float)(sy - 4));
        BufferedDraw::Vertex2f((float)(sx - 16), (float)(sy - 4));
        BufferedDraw::End();
        // Red foreground (50% wide as placeholder)
        BufferedDraw::Color3f(0.9f, 0.1f, 0.1f);
        BufferedDraw::Begin(BufferedDraw::Primitive::Quads);
        BufferedDraw::Vertex2f((float)(sx - 15), (float)(sy - 7));
        BufferedDraw::Vertex2f((float)(sx),      (float)(sy - 7));
        BufferedDraw::Vertex2f((float)(sx),      (float)(sy - 5));
        BufferedDraw::Vertex2f((float)(sx - 15), (float)(sy - 5));
        BufferedDraw::End();
    }
    BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);  // restore color
}
#endif

// Render_CharPartyInfo (sub_4BEC00 = RenderEquipedHelperLife) is implemented
// in src/HUD_Pass2.cpp.  IDA name disagrees with the old "party
// stats" guess — it's the equipped pet/helper life bar at top centre.

// Render_CharNameTags (sub_4BE710 = RenderBrokenItem) is now implemented in
// src/HUD_Pass2.cpp.  Old comment ("names text above characters")
// was wrong — IDA shows it's the equipped-item durability warning.

// Render_MacroTimer  (sub_4BF090) is implemented in src/HUD_Pass4.cpp.
// Render_MapLoadText (sub_4BF2D0) is implemented in src/HUD_Pass4.cpp.
// Render_FloatingText (RenderBooleans @ 0x4BD090) iterator is in HUD_Pass1.cpp;
//   the per-entry RenderBoolean (FUN_00480e00) is in HUD_Pass3.cpp.
// Render_QuickButtons (sub_4F5820) is implemented in src/HUD_Pass4.cpp.

// Render_BottomHUD (RenderMainFrameWindow @ 0x004BD2B0) is now implemented
// in src/HUD_Pass1.cpp.  The previous body was a hand-written
// approximation that called RenderBitmap with the wrong UV pattern; the
// real port matches IDA byte-for-byte (mirrored UVs on the right corner,
// the anti-tamper CharacterMachine refresh interleave, etc.).

// Render_ChatBox (sub_4BE4F0) is implemented in src/HUD_Pass2.cpp.

// Los nombres "AntiTamper_HashMaintain_X" vienen de una identificación
// errónea: IDA muestra que son pasadas de HUD normales, NO código anti-tamper.
// Se conserva el símbolo (sus únicos callers están en Render_GameFrame).

// AntiTamper_HashMaintain_A (= RenderNumArrow @ 0x004BF540) is now
// implemented in src/HUD_Pass3.cpp.
//
// AntiTamper_HashMaintain_B (= RenderExperience @ 0x004BF990) is now
// implemented in src/HUD_Pass2.cpp.
//
// AntiTamper_HashMaintain_D (= sub_4BCD20 @ 0x004BCD20) is now
// implemented in src/HUD_Pass3.cpp.
//
// AntiTamper_HashMaintain_C (= sub_4BD650 @ 0x004BD650) is now implemented
// in src/HUD_Pass5.cpp.  All HUD sub-passes are now ported.

// Render_HotbarItems3D (sub_4BFDE0) is implemented in HUD_Pass1.cpp.
// Render_HudPass_4F6050 (sub_4F6050) is implemented in HUD_Pass3.cpp.
// Render_HudPass_4EB070 (sub_4EB070) is implemented in HUD_Pass3.cpp.

// ── Game_RenderTick / RenderMainScene @ 0x00525A00 ──────────────────────────
// Port directo del IDA. Sin esto el InGame state=5 mostraba pantalla negra
// porque Render_Scene3D estaba vacía. Esta función hace TODO el render 3D
// del mundo + UI 2D del HUD.
//
// Helper functions used (ver functions.h):
//   MoveMainCamera  → MoveMainCamera (returns spectator flag)
//   GetScreenWidth  → GetScreenWidth (returns viewport width)
//   GL_BeginViewport  → BeginOpengl (viewport setup + perspective)
//   FUN_004f9050  → Camera_SetupFrustum
//   Camera_BuildMouseRay  → CreateScreenVector (mouse ray)
//   Terrain_Render  → Terrain_Render
//   RenderBoids  → Entity_UpdatePositions / RenderObjects
//   Entity_RenderAll_3D  → Entity_RenderAll_3D / RenderCharactersClient
//   Entity_Render  → RenderItems / Entity_Render_Sprites
//   RenderBugs  → RenderBoids / NPC_UpdateVisibleList
//   FUN_005022f0  → RenderFishs
//   FUN_00500e40  → RenderBugs
//   FUN_004ffeb0  → RenderLeaves (?)
//   FUN_00473710  → RenderJoints
//   RenderEffects  → RenderEffects
//   FUN_0046cb70  → RenderPlanes / SkillEffect_Render
//   FUN_0046c3e0  → RenderBlurs / Particle_Render
//   RenderParticles  → RenderParticles (effect pool)
//   Render_DrawSpritePool  → RenderSprites
//   GL_Begin2D  → BeginBitmap (ortho2D)
//   GL_End2D  → EndBitmap
//   GL_BeginSprite  → BeginSprite (push+identity)
//   GL_BeginViewport  → BeginOpengl
//   PlayBuffer  → BGM helper
//   Mouse_UpdateHoverTargets  → EntityInfo_Overlay / CharPreview
// (Funciones helper ya declaradas en functions.h via stdafx.h)

void Render_Scene3D(void)
{
    // ── DIAG: log every frame entry to track in-game render flow
    {
        static DWORD s_lastR3 = 0;
        DWORD now = Platform::GetTimer().Ticks();
        if (now - s_lastR3 > 1000) {
            s_lastR3 = now;
            BYTE* hero = (BYTE*)Hero;
            char b[300];
            float hx = hero ? *(float*)(hero + 0x10) : 0.0f;
            float hy = hero ? *(float*)(hero + 0x14) : 0.0f;
            float hz = hero ? *(float*)(hero + 0x18) : 0.0f;
        }
    }

    // ── 1. Anti-tamper LoadingWorld counter (skip frame if > 30) ─────────────
    if (InputCooldownTicks > 0x1e) return;

    FogEnable = 0;   // FogEnable = false
    // DESVIACION (DLL MapFog, ahora catálogo 0.97.20): con niebla definida por
    // el server se prende (el DLL parcheaba este 0 por un 1).
    // Con la cámara 3D y la niebla por profundidad, ésta reemplaza a la del
    // server: bruma hacia el color de fondo propio del mapa, sin teñir el fondo.
    if (gContentCatalog.HasMapFog() && !(gCamera3D.IsEnabled() && Gfx::DepthFog())) FogEnable = 1;

    // ── 2. Camera position ────────────────────────────────────────────────────
    // Cámara autoritativa preparada al finalizar el paso de simulación.
    float camPos[3];
    if (Hero) {
        BYTE* hero = (BYTE*)Hero;
        // Nuestro port actual de MoveMainCamera no reconstruye todavía el
        // bool "spectator/start-position" del binario original y devuelve true
        // siempre en gameplay normal. Usar +0x170 acá rompe el frustum de los
        // scene objects del world (terrain chunks visibles pero object cull=0).
        // Hasta portar ese retorno 1:1, el frustum debe seguir al Hero real.
        camPos[0] = *(float*)(hero + 0x10);
        camPos[1] = *(float*)(hero + 0x14);
        camPos[2] = *(float*)(hero + 0x18);
        // Test viewer: PrepareCamera()/MoveMainCamera() never run
        // (Simulation_PrepareStep returns early), leaving stale camera globals.
        // Set the same values the real game would for a hero at this position,
        // matching the DC test scene for side-by-side comparison.
        if (TestSceneMode) {
            // Real MoveMainCamera() math (Render_WorldHelpers.cpp:1090), not
            // the intro/login walk camera. Use the hero's actual world Z
            // (camPos[2]); hardcoding 850 puts the eye too low on raised
            // terrain so the view sits below the character.
            float camAngles[3] = { 0.0f, 0.0f, -45.0f };  // yaw from char-select
            float rot[3][4];
            AngleMatrix(camAngles, rot);
            float eyeOffset[3];
            float in1[3] = { 0.0f, -1000.0f, 0.0f };
            VectorIRotate(in1, rot, eyeOffset);
            CameraPosition[0] = camPos[0] + eyeOffset[0];
            CameraPosition[1] = camPos[1] + eyeOffset[1];
            CameraPosition[2] = camPos[2] + 1000.0f - 150.0f;  // distance - height
            CameraAngle[0] = -48.5f;   // EarthQuake - gCamera3D.GetPitch()
            CameraAngle[1] = 0.0f;
            CameraAngle[2] = -45.0f;
            // The DC test scene sets these too; without them the viewer inherits
            // stale FOV/far from the last gameplay frame.
            CameraFOV = 35.0f;
            CameraViewFar = 2000.0f;
        }
    } else {
        camPos[0] = camPos[1] = camPos[2] = 0.0f;
    }

    // ── 3. Top strip viewport for frustum ─────────────────────────────────────
    // DESVIACION (Fase 4, pantalla ancha): el mundo ocupa toda la ventana (los
    // paneles se dibujan encima, dentro del área de interfaz) y a toda su altura.
    int w = gWindow.IsWide() ? 640 : GetScreenWidth();
    GL_BeginViewport(0, 0, w, 0x30);
    Camera_SetupFrustum(gWindow.ViewportFraction((int)w), camPos);
    GL_EndOpenGL();

    // ── 4. Clear color por World ──────────────────────────────────────────────
    int worldId = (int)gMapManager.GetCurrentMap();  // World
    float cr = 0, cg = 0, cb = 0;
    if (worldId == 0) {
        cr = 0.039f; cg = 0.078f; cb = 0.055f;
    } else if (worldId == 2) {
        cr = 0.0f;   cg = 0.0f;    cb = 0.039f;
    } else if (worldId == 10) {
        cr = 0.012f; cg = 0.099f;  cb = 0.172f;
    }
    if (FogEnable) {
        // DLL MapFog glClearColorFog: el fondo toma el color de la niebla.
        float fog[4];
        gContentCatalog.GetFogColor(worldId, fog);
        cr = fog[0]; cg = fog[1]; cb = fog[2];
    }
    Gfx::ClearColor(cr, cg, cb, 1.0f);

    // ── 5. Main 3D viewport ──────────────────────────────────────────────────
    bool topView = (CameraTopViewEnabled != 0);
    // DESVIACION (DLL Antilag, 0x00525B69 / 0x00525CB5): sin interfaz, el 3D
    // ocupa la pantalla entera y no se dibuja el HUD.
    const bool noInterface = gUserSettings.GetAntilag(ANTILAG_INTERFACE);
    // IDA Game_RenderTick: v10 = CameraTopViewEnable ? 480 : 432  (0x1e0 : 0x1b0).
    // El topview usa el viewport ALTO (480 = pantalla completa). Antes 0x180 (384).
    int vpHeight = (topView || noInterface || gWindow.IsWide()) ? 0x1e0 : 0x1b0;
    GL_BeginViewport(0, 0, w, vpHeight);
    Camera_BuildMouseRay(MouseX, MouseY, (float*)&MouseRayEndPoint);
    // DESVIACION: sombras proyectadas (opción). Lo que se dibuja hasta
    // EndShadowScene proyecta y recibe sombra; centradas en el héroe.
    Gfx::BeginShadowScene(camPos);

    // ── 6. 3D render passes ──────────────────────────────────────────────────
    // RenderTerrain dibuja la malla de tiles del terreno.
    { RenderProfile::Scope measured(RenderProfile::Pass::Terrain);
    if (worldId != 10) {
        RenderTerrain('\0');                      // RenderTerrain(EditFlag=0) — tile mesh
    }
    }
    { RenderProfile::Scope measured(RenderProfile::Pass::Objects);
    Terrain_Render();                              // Terrain_Render — UNCONDICIONAL en IDA (object walker)
    // Particle_Render (FUN_0046BE40) — IDA Game_RenderTick:113. Itera el effect
    // pool y renderiza partículas (gate sparks, magic glow, etc).
    }
    { RenderProfile::Scope measured(RenderProfile::Pass::Effects);
    Particle_RenderAll();                         // particle system draw
    RenderBoids();                              // RenderBoids (decoration animals)
    }
    { RenderProfile::Scope measured(RenderProfile::Pass::Characters);
    Entity_RenderAll_3D();
    }
    { RenderProfile::Scope measured(RenderProfile::Pass::Effects);
    // Picking de editor y avances del agua preparados en SIM.
    if (!topView) {                              // if (!CameraTopViewEnable) Entity_Render()
        Entity_Render();                          // Entity_Render (sprites)
    }
    // RenderFishs + RenderBugs — IDA Game_RenderTick:124-125. Fauna decorativa
    // (peces, mariposas).
    RenderFishs(0, 0, 0, 0);                    // RenderFishs
    RenderBugs();                              // RenderBugs
    SkillEffects_RenderAll();
    ItemDrop_Render();
    EffectPool_RenderAll();
    Player_Render();                             // Player_Render
    Trail_RenderAll();
    CheckSprites();                              // CheckSprites — faltaba (mark sprites antes de BeginSprite)
    // DESVIACION: niebla por profundidad (opción). Atlans bajo el agua; el resto,
    // una bruma suave hacia el color de fondo (el de la niebla del server, si hay).
    // Se ata al alcance de la cámara: empieza a la mitad y llega casi al máximo
    // en el borde de lo dibujado, que así no se ve.
    // Sólo con la cámara 3D (F10): con la normal no hay borde lejano que tapar.
    if (gCamera3D.IsEnabled()) {
        // Empieza a la mitad del alcance normal y llega al borde del ampliado
        // (distancia de dibujado), donde ya sólo queda el terreno.
        // El frustum del culling llega al 90 % del alcance (0.9f):
        // la niebla tiene que completarse antes.
        const float end = CameraViewFar * 0.85f;
        const float scale = gCamera3D.IsEnabled() ? gUserSettings.DrawDistanceScale() : 1.0f;
        const float start = CameraViewFar / scale * 0.5f;
        if (worldId == 7) {
            const float water[3] = {0.02f, 0.16f, 0.24f};
            // Azul (el que menos se absorbe, x1.2) al 10 % en el borde.
            Gfx::Atmosphere(2, water, 1.9f / (end - 300.0f), 300.0f);
        } else {
            // El color de fondo del mapa (la niebla del server no está activa acá).
            const float background[3] = {cr, cg, cb};
            // exp(-x^2): x = 2 (2 %) en el borde.
            Gfx::Atmosphere(1, background, 2.0f / (end - start), start);
        }
    }
    Gfx::EndShadowScene();                       // los sprites no usan la vista de la cámara

    GL_BeginSprite();                              // BeginSprite (push + identity)
    if (worldId == 2 && HeroTile != 3 && HeroTile < 10) {
        SkillEffects_RenderAll();
    }
    Render_DrawSpritePool();                              // RenderSprites
    RenderParticles();                              // RenderParticles (effect pool)
    // Números de daño flotantes (IDA Game_RenderTick:139). Va entre
    // RenderParticles y glPopMatrix para que los números floten en world-space.
    // CreatePoint (0x004792C0, Entity/Entity_LegacyTeleport.cpp) los crea desde
    // Net_Process case 0x15 (ReceiveAttackDamage).
    RenderPoints(0, 0, 0, 0);                    // RenderPoints (damage)
    Gfx::PopMatrix();

    }
    // Los targets se publican en Simulation_PrepareStep, fuera del dibujo.

    // DESVIACION: antialiasing y nitidez opcionales sobre la imagen 3D, antes del HUD.
    Gfx::PostProcess(gUserSettings.GetAntialiasing(), gUserSettings.SharpnessAmount());

    // ── 7. 2D HUD ─────────────────────────────────────────────────────────────
    { RenderProfile::Scope measured(RenderProfile::Pass::UI);
    GL_Begin2D();                              // BeginBitmap (Ortho2D)

    // sub_4CB6F0 (Target_Render) — IDA Game_RenderTick:143. Renderiza el nombre
    // del NPC/mob/player hovered.
    RenderMonsterName(0, 0, 0, 0);

    // IDA Render_Scene3D always enters the HUD 2D pass once the ortho layer
    // is active.  `topView` was a Ghidra-era misread of an unrelated dialog
    // Y/global and ended up hiding the whole HUD whenever certain windows or
    // temporary states were open.
    if (!noInterface) Render_GameFrame();        // full HUD render
    RenderInformation();                        // HUD/notices/chat/help/cursor/info3D

    if (UiRenderTextObj != 0 && *(BYTE*)(UiRenderTextObj + 8) == 1) {
        if (++RenderWatchdogCount > 10) {
            RenderWatchdogCount = 0;
        }
    } else {
        RenderWatchdogCount = 0;
    }

    GL_End2D();                              // EndBitmap
    GL_EndOpenGL();                              // EndOpengl
    }
}

// Render_LegacyBillboards.cpp

void __fastcall FUN_0045aaa0_impl(void *_this, char flags);
void __cdecl    ClothNode_ScalarDtor(void *_this, char flags);

// -- Declaraciones de funciones definidas en otros modulos -----------------
// Cloth_Integrate vive en Physics/Cloth_Simulation.cpp y Cloth_Solve en
// Net/Crypto.cpp.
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


// ItemDrop_SetupRenderRef @ 0x00475170 — ItemDrop_SetupRenderRef(slot_ptr)
// Resolves the entity reference at slot+0x3c, copies its world position to the
// model render slot, selects the target bone via equip-flags, then calls
// BMD_TransformPosition to animate/position it.
void __cdecl ItemDrop_SetupRenderRef(BYTE* param_1) {
    // +0x3C guarda sólo 32 bits; el dueño completo vive en g_ParticleOwner.
    intptr_t iVar1 = (intptr_t)g_ParticleOwner[(param_1 - reinterpret_cast<BYTE*>(SpritePoolBase)) / 0x70];
    float local_c[3] = {0.0f, 0.0f, 0.0f};
    BYTE* this_ = reinterpret_cast<BYTE*>(ModelsBase + *(short*)(iVar1 + 2) * BMD_STRIDE);
    if (*(int*)(param_1 + 4) == 0x4d0)
        local_c[1] = -120.0f;
    *(unsigned int*)(this_ + 0x6c + BMD_FIELD_SHIFT) = *(unsigned int*)(iVar1 + 0x10);
    *(unsigned int*)(this_ + 0x70 + BMD_FIELD_SHIFT) = *(unsigned int*)(iVar1 + 0x14);
    *(unsigned int*)(this_ + 0x74 + BMD_FIELD_SHIFT) = *(unsigned int*)(iVar1 + 0x18);
    uint uVar2 = *(uint*)(param_1 + 8) & 0x80000001;
    if ((int)uVar2 < 0) uVar2 = (uVar2 - 1 | 0xfffffffe) + 1;
    BMD_TransformPosition(this_,
        (float*)((unsigned int)(*(byte*)(Hero + EntityOffset(0x274 + static_cast<intptr_t>(static_cast<int32_t>(uVar2)) * 0x18))) * 0x30
                 + *(intptr_t*)&AsObject(iVar1)->BoneMatrices),
        local_c,
        (float*)(param_1 + 0x10),
        '\x01');
}
// RenderPlane @ 0x00474F90 — Player_DrawInstance
// Renders a billboard quad at pos[], scaled by sc, rotated around Z by rot[0] angle,
// using texture slot param_1.
void __cdecl RenderPlane(int cls, float *pos, float *rot, float sc) {
    const Materials::TexturedMaterial material{{cls},Materials::Describe(Materials::Preset::Add)};
    if(!Materials::ApplyTextured(material)){
        GL_BindTextureSlot(cls);
        GL_SetBlendAdditive();
    }
    Gfx::PushMatrix();
    Gfx::Translate(pos[0], pos[1], pos[2]);
    float angle = rot ? rot[0] : 0.0f;
    Gfx::Rotate(angle, 0.0f, 0.0f, 1.0f);
    // Quad: half-size sc, CCW, full UV
    float q[4][3] = {
        {-sc, -sc, 0.0f},
        {-sc,  sc, 0.0f},
        { sc,  sc, 0.0f},
        { sc, -sc, 0.0f}
    };
    BufferedDraw::Begin(BufferedDraw::Primitive::Quads);
    BufferedDraw::TexCoord2f(0.0f, 1.0f); BufferedDraw::Vertex3fv(q[0]);
    BufferedDraw::TexCoord2f(0.0f, 0.0f); BufferedDraw::Vertex3fv(q[1]);
    BufferedDraw::TexCoord2f(1.0f, 0.0f); BufferedDraw::Vertex3fv(q[2]);
    BufferedDraw::TexCoord2f(1.0f, 1.0f); BufferedDraw::Vertex3fv(q[3]);
    BufferedDraw::End();
    Gfx::PopMatrix();
    GL_ResetState();
}
// BMD__PlayAnimation (BMD::PlayAnimation / BMD_AnimTick) — en src/BMD_Anim.cpp
// CharacterAnimation @ 0x00448600       — en src/BMD_Anim.cpp

// ── Weapon/Entity color helpers ───────────────────────────────────────────────

// IDA: PartObjectColor (0x00503CF0)
// color[3] *= scale * half_scale (scaled product), direction varies by item type index.
// flag=1 or flag=8 overrides selection for type 0x129/0x1f9.
void __cdecl PartObjectColor(int param_1, float param_2, float param_3, float *param_4, char param_5)
{
    // DESVIACION (DLL CustomGlow, ahora catálogo 0.97.20): un item con color de
    // brillo propio usa ese color tal cual, como PartObjectColorHook del DLL.
    {
        const int itemType = gContentCatalog.GetModelItemType(param_1);
        if (itemType >= 0 && gContentCatalog.GetItemGlow(itemType, param_4)) return;
    }
    unsigned int uVar4 = 0;
    // flag overrides
    if (param_5 != '\0' && (param_1 == 0x129 || param_1 == 0x1f9)) { uVar4 = 8; goto apply; }
    if (param_1 == 0x129 || param_1 == 0x1f9) { uVar4 = 1; goto apply; }
    if (param_1 == 0x131 || param_1 == 0x215 || param_1 == 0x21d) { uVar4 = 5; goto apply; }
    if (param_1 == 0x19e || param_1 == 0x235 || (param_1 >= 0x369 && param_1 <= 0x36a)) goto fallthrough;
    if (param_1 == 0x221) { uVar4 = 9; goto apply; }
    if (param_1 == 0x222) { uVar4 = 10; goto apply; }
    if (param_1 == 0x239) { uVar4 = 5; goto apply; }
    if (param_1 == 0x1af) { uVar4 = 10; goto apply; }
    if (param_1 == 0x260) { uVar4 = 6; goto apply; }
    if (param_1 == 0x1fa) { uVar4 = 9; goto apply; }
    if (param_1 == 0x31e) { uVar4 = 2; goto apply; }
    // 5.2 / original monk inventory armors:
    //   MODEL_ARMORINVEN_60 -> color 16
    //   MODEL_ARMORINVEN_61 -> color 42
    //   MODEL_ARMORINVEN_62 -> color 18
    {   // range dispatch: (param_1 - 400) / 32 → slot
        unsigned int uVar5 = (unsigned int)(param_1 - ITEM_MODEL_BASE);
        int iVar3 = (int)(uVar5 + ((int)uVar5 >> 31 & 0x1fu)) >> 5;
        if (iVar3 >= 7 && iVar3 <= 0xb) {
            unsigned int u = uVar5 & 0x8000001fu;
            if ((int)u < 0) u = (u - 1 | 0xffffffe0u) + 1;
            switch (u) {
            case 1:  uVar4 = 1; break;
            case 3:  uVar4 = 3; break;
            case 4: case 0xe: case 0x12: uVar4 = 5; break;
            case 6:  uVar4 = 6; break;
            case 9: case 0xc: uVar4 = 2; break;
            case 0xd: uVar4 = 4; break;
            case 0xf: uVar4 = 7; break;
            case 0x10: uVar4 = 10; break;
            case 0x11: case 0x13: case 0x14: uVar4 = 9; break;
            default: break;
            }
        }
    }
fallthrough:;
apply:;
    float fVar1 = param_2 * param_3;
    switch (uVar4) {
    case 0:  param_4[2]=0.0f; param_4[0]=fVar1; param_4[1]=fVar1*HalfScale; return;
    case 1:  param_4[2]=0.0f; param_4[0]=fVar1; param_4[1]=fVar1*0.2f; return;
    case 2: case 3: { float h=fVar1*HalfScale; param_4[0]=0.0f; param_4[1]=h; param_4[2]=fVar1; return; }
    case 4:  { float h=fVar1*0.8f; param_4[0]=0.0f; param_4[1]=h; param_4[2]=fVar1*0.4f; return; }
    case 5:  param_4[0]=fVar1; param_4[1]=fVar1; param_4[2]=fVar1; return;
    case 6:  param_4[0]=fVar1*0.6f; param_4[1]=fVar1*0.8f; param_4[2]=fVar1*0.4f; return;
    case 7:  param_4[0]=fVar1*0.9f; param_4[1]=fVar1*0.8f; param_4[2]=fVar1; return;
    case 8:  { float h=fVar1*0.8f; param_4[0]=h; param_4[1]=h; param_4[2]=fVar1; return; }
    case 9:  { float h=fVar1*HalfScale; param_4[0]=h; param_4[1]=h; param_4[2]=fVar1*0.8f; return; }
    case 10: param_4[0]=fVar1*AspectRatioScale; param_4[1]=fVar1*EntitySinBias; param_4[2]=fVar1*HalfScale; return;
    case 0xb: { float h=fVar1*0.2f; param_4[0]=fVar1; param_4[1]=h; param_4[2]=h; return; }
    default: return;
    }
}

// Weapon_SetColorAlt @ 0x00503FE0 — Weapon_SetColorAlt: simpler color selector, no flag param.
// Scales existing color[3] in place by (scale * half_scale).
void __cdecl Weapon_SetColorAlt(int param_1, float param_2, float param_3, float *param_4)
{
    int iVar4 = 0;
    if ((param_1==0x215)||(param_1==0x21d)||(param_1==0x19e)||(param_1==0x235)) { iVar4=2; }
    else if (param_1==0x1a2) { iVar4=0; }
    else if (param_1==0x221||param_1==0x239) { iVar4=0; }
    else if (param_1==0x1a4) { iVar4=1; }
    else {
        unsigned int uVar3 = (unsigned int)(param_1 - ITEM_MODEL_BASE);
        int iVar2 = (int)(uVar3 + ((int)uVar3 >> 31 & 0x1fu)) >> 5;
        if (iVar2 >= 7 && iVar2 <= 0xb) {
            unsigned int u = uVar3 & 0x8000001fu;
            if ((int)u < 0) u = (u - 1 | 0xffffffe0u) + 1;
            switch (u) {
            case 0x12: iVar4=2; break;
            case 4: case 0xe: case 0xf: case 0x11: iVar4=0; break; // (break → iVar4=1 after)
            default: iVar4=0; break;
            }
        }
    }
    float fVar1 = param_2 * param_3;
    if (iVar4 == 0) {
        param_4[0] = fVar1 * param_4[0];
        param_4[1] = fVar1 * param_4[1];
        param_4[2] = fVar1 * param_4[2];
    } else if (iVar4 == 1) {
        param_4[2] = 0.0f;
        param_4[0] = fVar1 * param_4[0];
        param_4[1] = fVar1 * param_4[1] * HalfScale;
    } else if (iVar4 == 2) {
        param_4[0] = 0.0f;
        param_4[1] = fVar1 * param_4[1] * HalfScale;
        param_4[2] = fVar1 * param_4[2];
    }
}

// RenderPartObjectBodyColor @ 0x00504960 — Entity_SetModelColor: weapon type → color/alpha → render.
// Sets model color at +0x48..+0x50. Special cases for type 0x144 (two-tone), 0x1d7
// (sets entity +0x58=2 then resets to -1 afterward), 0x235 (BMD__RenderBody with extra arg).
// Falls through to BMD__RenderBody for bone rendering.
void* __cdecl RenderPartObjectBodyColor(void *model, uintptr_t entity, int etype, float scale,
                            int flags, float alpha, int rgba)
{
    float *color = AsModel(model)->BodyLight;
    auto* owner = AsObject(entity);
    if ((flags & 0x10) == 0x10) {
        color[0] = 1.0f; color[1] = 1.0f; color[2] = 1.0f;
    } else if (etype == 0x144) {
        if ((flags & 0x100) == 0) {
            color[0] = 0.2f; color[1] = 0.2f; color[2] = 0.8f;
        } else {
            flags -= 0x100;
            color[0] = 1.0f; color[1] = 0.1f; color[2] = 0.1f;
        }
        BMD__RenderBody(model, (uint)flags, scale,
                     owner->BlendMesh, owner->BlendMeshLight,
                     owner->BlendMeshTexCoordU, owner->BlendMeshTexCoordV, -1, (uint)rgba);
        return nullptr;
    } else {
        PartObjectColor(etype, scale, alpha, color, (char)((flags >> 8) & 1));
    }
    if (etype == 0x1d7) {
        owner->HiddenMesh = 2;
    } else if (etype == 0x235) {
        BMD__RenderBody(model, (uint)flags, scale,
                     owner->BlendMesh, owner->BlendMeshLight,
                     owner->BlendMeshTexCoordU, owner->BlendMeshTexCoordV, 1, (uint)rgba);
        return nullptr;
    } else if (etype != 0x1af && etype != 0x1fa && etype != 0x260) {
        BMD__RenderBody(model, (uint)flags, scale,
                     owner->BlendMesh, owner->BlendMeshLight,
                     owner->BlendMeshTexCoordU, owner->BlendMeshTexCoordV, -1, (uint)rgba);
        return nullptr;
    }
    int fVar1 = owner->HiddenMesh;
    BMD__RenderBody(model, (uint)flags, scale,
                 owner->BlendMesh, owner->BlendMeshLight,
                 owner->BlendMeshTexCoordU, owner->BlendMeshTexCoordV, fVar1, (uint)rgba);
    if (etype == 0x1d7) {
        owner->HiddenMesh = -1;
    }
    return nullptr;
}

// Entity_SetModelColorAlt @ 0x00504AC0 — Entity_SetModelColorAlt: simpler version.
// No special type 0x144 path; uses Weapon_SetColorAlt instead of PartObjectColor.
void* __cdecl Entity_SetModelColorAlt(void *model, uintptr_t entity, int etype, float scale,
                             int flags, float alpha, int rgba)
{
    float *color = AsModel(model)->BodyLight;
    auto* owner = AsObject(entity);
    if ((flags & 0x10) == 0x10) {
        color[0] = 1.0f; color[1] = 1.0f; color[2] = 1.0f;
    } else {
        Weapon_SetColorAlt(etype, scale, alpha, color);
    }
    int fVar1 = (etype == 0x235) ? 1 : -1;   // HiddenMesh: malla 1 / ninguna
    BMD__RenderBody(model, (uint)flags, scale,
                 owner->BlendMesh, owner->BlendMeshLight,
                 owner->BlendMeshTexCoordU, owner->BlendMeshTexCoordV, fVar1, (uint)rgba);
    return nullptr;
}
// RenderLinkObject @ 0x00455430 — RenderLinkObject (COMPLETO)
// Implemented in src/RenderLinkObject.cpp
// DeleteCloth @ 0x00449840 — Entity_ClearBoneLinks(param1, param2, param3)
// Clears bone/widget link arrays on entity objects.
// For param2: iterates (+0x184, count at +0x180), calls Widget_Release + vtable[0](3) per entry.
// For param1: iterates 6 weapon/equip slots (stride 0x18 at +0x1f4), calls Widget_Release + vtable[0](1).
// For param3: clears one link at +0x14 via Widget_Release + vtable[0](1).
// Widget_Release signature: (int, int, int) — called here as (ptr, 0, 0) (3-arg form, per functions.h).
// IDA: DeleteCloth (0x00449840)
void __cdecl DeleteCloth(CHARACTER* character, OBJECT* object, PART_t* part)
{
    if (object && object->Cloth) {
        const int count = object->ClothCount;
        auto* widgets = static_cast<ClothWidget*>(object->Cloth);
        for (int i=0;i<count;++i) Widget_Release(widgets+i,0,0);
        auto* base = static_cast<ClothWidget*>(object->Cloth);
        if (base) FUN_0045aaa0_impl(base,3);
        object->Cloth = nullptr;
        object->ClothCount = 0;
    }
    if (character) {
        for (int i=0;i<6;++i) {
            PART_t& piece = character->BodyPart[i];
            if (piece.Cloth) {
                Widget_Release(piece.Cloth,0,0);
                FUN_0045aaa0_impl(piece.Cloth,1);
                piece.Cloth = nullptr;
            }
        }
    }
    if (part && part->Cloth) {
        Widget_Release(part->Cloth,0,0);
        FUN_0045aaa0_impl(part->Cloth,1);
        part->Cloth = nullptr;
    }
}
// RenderTerrainAlphaBitmap @ 0x004F8BB0 — Particle_DrawBillboard: draws a tiled billboard quad in world space.
// Loads texture (param_1), sets GL color, computes tile grid from scale/position,
// transforms each tile corner via Vector_Rotate (bone matrix), calls Terrain_RenderQuad per tile.
// Uses __ftol for int grid coords from float positions.
void __cdecl RenderTerrainAlphaBitmap(int type, float x, float y, float sx, float sy, float *col, float angle, float alpha)
{
    if (alpha == 1.0f)
        BufferedDraw::Color3fv(col);
    else
        BufferedDraw::Color4f(col[0], col[1], col[2], alpha);

    float rot_data[3] = { 0.0f, 0.0f, angle };
    float rot_mat[12];
    Matrix_BuildFromEuler(rot_data, rot_mat);
    GL_BindTextureSlot(type);

    float cx = x * EffectScaleUnit;
    float cy = y * EffectScaleUnit;
    int icx = (int)cx;
    int icy = (int)cy;
    float size = (sx > sy) ? sx : sy;
    if (size <= 0.0f)
        return;
    float half = size * HalfScale;
    float inv  = 1.0f / size;
    float xScale = (sy != 0.0f) ? (sx / sy) : 1.0f;
    int   itiles = (int)size + 1;   // IDA: (int)((__int64)v8 + 1), con v8 = tamano entero
    float loopRadius = (float)itiles;
    float oneTile = 1.0f;

    for (float tj = -loopRadius; tj <= loopRadius; tj += oneTile) {
        float v0 = ((tj + (float)icy - cy) + half) * inv;
        float v1 = ((tj + oneTile + (float)icy - cy) + half) * inv;
        for (float ti = -loopRadius; ti <= loopRadius; ti += oneTile) {
            float corners[4][3];
            float u0 = ((ti + (float)icx - cx) + half) * inv;
            float u1 = ((ti + oneTile + (float)icx - cx) + half) * inv;
            float inp[4][3] = {
                {u0 - HalfScale, v0 - HalfScale, 0.0f},
                {u1 - HalfScale, v0 - HalfScale, 0.0f},
                {u1 - HalfScale, v1 - HalfScale, 0.0f},
                {u0 - HalfScale, v1 - HalfScale, 0.0f},
            };
            for (int k = 0; k < 4; k++) {
                float out[3];
                Vector_Rotate(inp[k], rot_mat, out);
                corners[k][0] = xScale * out[0] + HalfScale;
                corners[k][1] = out[1] + HalfScale;
                corners[k][2] = out[2];
            }
            Terrain_RenderQuad((float)icx + ti, (float)icy + tj, 1.0f, 1,
                         corners, '\0', alpha);
        }
    }
    return;
}

// Render_LegacyDamageNumbers.cpp
// Números de daño flotantes: RenderNumber (0x005120C0) y RenderPoints (0x00479330).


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


// RenderPoints @ 0x00479330 — RenderPoints (damage popup renderer)
//
// Itera el pool DamagePointPool[100 × 0x70] de damage popups (poblado por
// CreatePoint en Net_Process case 0x15 / ReceiveAttackDamage). Para cada
// slot activo llama a RenderNumber con la posición de mundo, el valor, el
// color del slot y alpha = lifetime * 0.4.
//
// Slot layout (per IDA CreatePoint):
//   +0x00 byte  active (1 if displayed)
//   +0x04 int   Value (damage to display; -1 = MISS)
//   +0x0c float scale (text size — typically 15 normal, 50 special)
//   +0x10 float pos.x (world)
//   +0x14 float pos.y (world)
//   +0x18 float pos.z (world, +140 elevation pre-applied)
//   +0x1c float color.r
//   +0x20 float color.g
//   +0x24 float color.b
//   +0x38 float frame counter (init 0, MovePoints increments)
//   +0x48 float lifetime (init 10.0, MovePoints decrements 0.3/tick)
extern "C" double __cdecl RenderNumber2D(float x, float y, int Num,
                                          float Width, float Height);

extern void __cdecl Camera_ProjectWorldToScreen(float*, int*, int*);   // World_ToScreen
extern "C" // ─────────────────────────────────────────────────────────────────────────────
// RenderNumber  @ 0x005120C0  — dibuja un número de daño en el MUNDO.
// RenderPoints  @ 0x00479330  — recorre el pool y llama al anterior.
//
// El binario no proyecta a mano: `RenderNumber` emite el número como sprites 3D
// con `RenderSpriteUV` (0x511FB0), que ya transforma por la CameraMatrix. Por
// eso el call site está dentro del bloque 3D, entre BeginSprite y glPopMatrix.
// ─────────────────────────────────────────────────────────────────────────────
// (RenderSpriteUV y GL_DisableDepthTest ya están declarados en functions.h)

extern "C" void __cdecl RenderNumber(float Position[3], int Num,
                                     float Color[3], float Alpha, float Scale);
void __cdecl RenderNumber(float Position[3], int Num, float Color[3],
                          float Alpha, float Scale)
{
    float p[3]   = { Position[0], Position[1], Position[2] };
    float UV[4][2];
    float Light[3][4];

    // Patrón cíclico de los 3 componentes, tal cual IDA L26-42.
    Light[0][0] = Color[0]; Light[0][1] = Color[1];
    Light[0][2] = Color[2]; Light[0][3] = Color[0];
    Light[1][0] = Color[1]; Light[1][1] = Color[2];
    Light[1][2] = Color[0]; Light[1][3] = Color[1];
    Light[2][0] = Color[2]; Light[2][1] = Color[0];
    Light[2][2] = Color[1]; Light[2][3] = Color[2];

    if (Num == -1) {
        // MISS: sprite propio, región (0..0.125, 0.53125..1.0), tamaño 45x20.
        // Constantes leídas de los QWORD del decompile.
        UV[0][0] = 0.0f;   UV[0][1] = 1.0f;
        UV[1][0] = 0.125f; UV[1][1] = 1.0f;
        UV[2][0] = 0.125f; UV[2][1] = 0.53125f;
        UV[3][0] = 0.0f;   UV[3][1] = 0.53125f;
        RenderSpriteUV(1, p, 45.0f, 20.0f, UV, Light, Alpha);
        return;
    }

    char Text[32];
    std::sprintf(Text, "%d", Num);
    const int len = (int)strlen(Text);
    if (len <= 0) return;

    const float v14 = (float)len * Scale * 0.125f;
    p[0] = p[0] - (float)len * 5.0f - v14;
    p[1] = p[1] - v14;

    // DESVIACION (DLL Camera3D.cpp, MyRenderNumber): el binario avanza en
    // diagonal (+0.5, +0.5) porque la cámara mira siempre a -45 grados; con la
    // cámara 3D el avance sigue el giro.  Con -45 da exactamente el original.
    const float yaw = CameraAngle[2] * 0.017453292f;
    const float spacing = Scale * 0.70710678f;
    const float stepX = spacing * cosf(yaw);
    const float stepY = -spacing * sinf(yaw);
    for (int i = 0; i < len; ++i) {
        const float u = (float)(Text[i] - '0') * 0.0625f;
        // V va de 0.5 (abajo) a 0.0 (arriba) — invertida respecto de la
        // intuición; así lo hace el binario y es lo que deja los dígitos
        // derechos.
        UV[0][0] = u;            UV[0][1] = 0.5f;
        UV[1][0] = u + 0.0625f;  UV[1][1] = 0.5f;
        UV[2][0] = u + 0.0625f;  UV[2][1] = 0.0f;
        UV[3][0] = u;            UV[3][1] = 0.0f;
        RenderSpriteUV(1, p, Scale, Scale, UV, Light, Alpha);
        p[0] += stepX;
        p[1] += stepY;
    }
}

// RenderPoints — port FIEL de IDA 0x479330. Los 4 args son un artefacto del
// call site anterior; se ignoran.
void __cdecl RenderPoints(int, int, int, int)
{
    EnableAlphaTest(true);
    GL_DisableDepthTest();                    // DisableDepthTest

    for (int i = 0; i < static_cast<int>(kDamagePointCount); ++i) {
        DamagePoint& point = DamagePointPool[i];
        if (!point.Active) continue;

        RenderPose pose;
        memcpy(pose.position, point.Position, sizeof(pose.position));
        pose.alpha = point.LifeTime * 0.40000001f;
        pose.scale = point.Scale;
        // DESVIACION: la misma fase visual que cámara/entidades, sin tocar su tick.
        if (RenderInterpolation_Alpha()<1) {
            RenderPosePair pair;
            if (RenderSnapshots_DamagePoint(i, pair))
                pose = RenderSnapshots_Interpolate(pair, RenderInterpolation_Alpha());
        }
        RenderNumber(pose.position, point.Value, point.Color,
                     pose.alpha, pose.scale);
    }
}

extern "C" DWORD GoldenArcherOpenType;
extern void __cdecl operator_delete(void* ptr);
extern void ClearActionObject(void);
#ifndef qmemcpy
#define qmemcpy(dst,src,sz) memcpy((dst),(src),(size_t)(sz))
#endif
#ifndef delete__
#define delete__(p) operator_delete((unsigned char*)(p))
#endif
#ifndef __OFSUB__
#define __OFSUB__(x,y) (0)
#endif
#ifndef LODWORD
#define LODWORD(x) (*((DWORD*)&(x)))
#define HIDWORD(x) (*(((DWORD*)&(x))+1))
#define SLOBYTE(x) (*((char*)&(x)))
#define SLOWORD(x) (*((short*)&(x)))
#define SLODWORD(x) (*((int*)&(x)))
#endif
#ifndef LOBYTE
#define LOBYTE(x) (*((unsigned char*)&(x)))
#define HIBYTE(x) (*(((unsigned char*)&(x))+1))
#define LOWORD(x) (*((unsigned short*)&(x)))
#define HIWORD(x) (*(((unsigned short*)&(x))+1))
#endif
#define ITEM_SPECIAL_SKILL_OPTION 0
#define ITEM_SPECIAL_LUCK_OPTION 1
#define ITEM_OPTION_ADD_PHYSI_DAMAGE_CODE 60
#define ITEM_OPTION_ADD_MAGIC_DAMAGE_CODE 61
#define ITEM_OPTION_ADD_DEFENSE_RATE_CODE 62
#define ITEM_OPTION_ADD_DEFENSE_CODE 63
#define ITEM_OPTION_ADD_EXCELLENT_DAMAGE_CODE 72
// EnableAlphaBlend @ 0x00511710 — GL additive blending setup.
// Delega en la versión canónica cacheada GL_SetBlendAdditive (GL_State.cpp,
// misma dirección). No llamar glDepthMask/glDisable(GL_CULL_FACE) directos:
// desincroniza los caches DepthMaskCache (depth mask) y CullFaceEnableCache (cull) y
// el objeto opaco siguiente puede quedar sin escribir depth. El source 5.2
// (ZzzOpenglUtil.cpp:468) confirma que EnableAlphaBlend usa el DisableDepthMask
// CACHEADO, nunca glDepthMask directo.
void __cdecl EnableAlphaBlend(void) {
    GL_SetBlendAdditive();
}

// EnableAlphaTest @ 0x00511680 — GL standard alpha blend + alpha test.
// Delega en la versión canónica cacheada GL_SetBlendSrcOver (misma dirección;
// param = flag DepthMask), por el mismo motivo que EnableAlphaBlend. El source
// 5.2 (ZzzOpenglUtil.cpp:443) confirma que EnableAlphaTest(DepthMask) usa el
// EnableDepthMask CACHEADO condicional.
void __cdecl EnableAlphaTest(bool enable) {
    GL_SetBlendSrcOver(enable ? '\x01' : '\0');
}


// Funciones externas que usan OpenNpc/RenderEquipment3D/RenderItems3D.
// ═══════════════════════════════════════════════════════════════════════════════

// AccessModelWithTextures - DESVIACION DEL PORT, no existe en IDA.
//
// Envuelve a AccessModel (0x005060B0, el loader BMD crudo) y le agrega los dos
// pasos que el port necesita para que un NPC quede utilizable: cargar su
// textura (OpenTexture; sin ella el NPC sale en blanco) y sembrar las
// velocidades de animacion.  La usan los ~42 call sites de carga de NPCs.
//
// Ojo: no volver a llamarla AccessModel.  Con el mismo nombre que el loader
// crudo quedan como sobrecargas (char* vs const char*), functions.h declara
// solo la del loader y este puente queda muerto (NPCs congelados).
void __cdecl AccessModelWithTextures(int id, char* path, char* name, int param) {
    AccessModel(id, path, name, param);
    // Path para OpenTexture: typically "Npc\" sin "Data\" prefijo (los
    // path-strippers en OpenTGA/740 ya lo manejan si viene completo).
    if (path) {
        OpenTexture(id, path, 0x2600, '\x01');
    }
    // Velocidades de animación (mismo patrón que OpenMonsterModel para monsters):
    // sin esto entity[+0x105] action speed = 0 y CharacterAnimation no avanza el
    // frame (NPCs estáticos).
    //
    // CharacterAnimation lee de model+48 (=bones table per BMD__Open
    // alloc) con stride 16 bytes. Esa tabla tiene `numBones` entries de 0x10
    // bytes c/u: sólo escribir speeds hasta el límite de bones disponibles
    // (overflow con NPCs de pocos bones).
    intptr_t slotBase = ModelsBase + id * BMD_STRIDE;
    char* actionsTable = (char*)AsModel(slotBase)->Actions;
    short numBones = *(short*)(slotBase + 38);   // realmente numBones, but anim speed lookup uses this
    if (actionsTable && numBones > 0) {
        static const unsigned int kSpeeds[7] = {
            0x3e800000,  // 0.25f - action 0 (idle)
            0x3e4ccccd,  // 0.2f  - action 1
            0x3eae147b,  // 0.34f - action 2
            0x3ea8f5c3,  // 0.33f - action 3
            0x3ea8f5c3,  // 0.33f - action 4
            0x3f000000,  // 0.5f  - action 5
            0x3f0ccccd   // 0.55f - action 6
        };
        int maxSpeeds = (numBones < 7) ? numBones : 7;
        for (int i = 0; i < maxSpeeds; ++i) {
            *(unsigned int*)(actionsTable + i * sizeof(ModelAnimationAction) + 0x04) = kSpeeds[i];
        }
    }
}

// OpenTexture @ 0x00505C80 — forward al símbolo OpenTexture (implementado arriba).
// functions.h lo declara con esta firma (void*, bool); en x86 cdecl los tipos
// son binariamente compatibles con (const char*, char).
void __cdecl OpenTexture(int id, void* path, int flags, bool param) {
    OpenTexture(id, (const char*)path, flags, (char)param);
}

// LoadWaveFile @ 0x00404A10 — real implementation in src/Sound.cpp.

void __cdecl OpenModel(int id, char* path, ...) {
    // 0x00505E90 — Load model with variable texture/normal args
    (void)id; (void)path;
}

// Camera_BuildMouseRay is CreateScreenVector.  RenderObjectScreen lives in
// BMD_LegacyDraw.cpp and owns the native BMD animation/draw path.
extern void __cdecl Camera_BuildMouseRay(int sx, int sy, float* out);
extern void __cdecl RenderObjectScreen(int param_1, unsigned int param_2,
                                   unsigned char param_3, unsigned char param_4,
                                   float* param_5, int param_6, char param_7);

// RenderItem3D @ 0x004E1BE0 — port FIEL del binario original.
//
// IDA decompile (raw 0x4E1BE0):
//   1. Calcula Success (hit-test mouse vs item rect).
//   2. Switch by Type → ajusta sx/sy con factor de offset (0.5..1.1 de width/height)
//      para centrar correctamente el modelo 3D en el slot del inventario.
//   3. Llama CreateScreenVector(sx, sy, Position) → world-space pos.
//   4. Llama RenderObjectScreen(modelId, Level, Option1, Position, Success, PickUp).
//      modelId = Type + 400 (default), o IDs específicos para items 459/457/469/435 según Level.
//
// Esto reemplaza el placeholder que pintaba quads coloreados por grupo.
// IDA: RenderItem3D (0x004E1BE0)
// IDA: resolución de modelo de RenderItem3D (0x004E1BE0).
// Compartida con el recorrido SIM de previews: también respeta el catálogo.
int ItemMaterials_ResolvePreviewModel(int itemType, int Level, int *adjustedLevel) {
    const int Type=ItemBehaviorType(itemType);
    // Per-type modelId override (jewels/wings/special).
    int modelId = ItemModel(itemType);   // 0.97.20: el catálogo resuelve los agregados
    int levelArg = Level;

    switch (Type) {
        case 459: {
            int lvl3 = (Level >> 3) & 0x0F; // ITEM_POTION+11
            if (lvl3 == 1) modelId = MODEL_EVENT + 4;
            else if (lvl3 == 2) modelId = MODEL_EVENT + 5;
            else if (lvl3 == 3) modelId = MODEL_EVENT + 6;
            else if (lvl3 == 5) modelId = MODEL_EVENT + 8;
            else if (lvl3 == 6) modelId = MODEL_EVENT + 9;
            else if (lvl3 >= 8 && lvl3 <= 12) modelId = MODEL_EVENT + 10;
            break;
        }
        case 457: { // ITEM_POTION+9
            if (((Level >> 3) & 0x0F) == 1) modelId = MODEL_EVENT + 7;
            break;
        }
        case 469: { // ITEM_POTION+21
            if ((Level >> 3) == 1) modelId = 958;
            break;
        }
        case 435: {
            int lvl3 = Level >> 3;
            if (lvl3 == 0)      { modelId = MODEL_STAFF + 10; levelArg = -1; }
            else if (lvl3 == 1) { modelId = MODEL_SWORD + 19; levelArg = -1; }
            else if (lvl3 == 2) { modelId = MODEL_BOW + 18;   levelArg = -1; }
            break;
        }
        }

    if (adjustedLevel) *adjustedLevel=levelArg;
    return modelId;
}

// IDA: RenderItem3D (0x004E1BE0).
void __cdecl RenderItem3D(float sx, float sy, float Width, float Height,
                           int Type, int Level, int Option1, int ExtOption, bool PickUp)
{
    // 0.97.20: el anclaje en la casilla se decide por rangos de tipo; un
    // agregado usa el del vanilla que imita y se dibuja con su propio modelo.
    const int itemType = Type;
    Type = ItemBehaviorType(Type);
    bool Success = false;
    float Position[3];

    // Hit-test: mouse over item rect (only when no item is picked-up, OR this IS the picked-up item).
    if (!ItemPickedFlag || PickUp) {
        float fMouseX = (float)MouseX;   // MouseX
        float fMouseY = (float)MouseY;   // MouseY
        if (fMouseX >= sx && fMouseX < sx + Width &&
            fMouseY >= sy && fMouseY < sy + Height) {
            Success = true;
        }
    }

    // Per-type screen-position offset (centro del modelo dentro del slot).
    // Branch tree extraído fielmente del IDA decompile.
    float ofsXmul = 0.5f, ofsYmul = 0.5f;  // defaults
    bool resolved = false;

    if (Type >= 0) {
        if (Type < 32) {
            ofsXmul = 0.80f; ofsYmul = 0.85f; resolved = true;
        } else if (Type < 96) {
            ofsXmul = 0.80f; ofsYmul = 0.70f; resolved = true;
        } else if (Type < 128) {
            ofsXmul = 0.60f; ofsYmul = 0.65f; resolved = true;
        }
    }

    if (!resolved) {
        if (Type == 145) {
            ofsXmul = 0.50f; ofsYmul = 0.50f; resolved = true;
        } else if (Type >= 136 && Type < 160) {
            ofsXmul = 0.70f; ofsYmul = 0.70f; resolved = true;
        } else if (Type >= 160 && Type < 192) {
            ofsXmul = 0.60f; ofsYmul = 0.55f; resolved = true;
        } else if (Type >= 192 && Type < 224) {
            ofsXmul = 0.50f;
            if (Type == 207) ofsYmul = 0.70f;
            else if (Type == 208) ofsYmul = 0.90f;
            else ofsYmul = 0.60f;
            resolved = true;
        } else if (Type >= 224 && Type < 256) {
            ofsXmul = 0.50f; ofsYmul = 0.80f; resolved = true;
        } else if (Type >= 256 && Type < 288) {
            ofsXmul = 0.50f;
            if (Type == 258 || Type == 260 || Type == 262) ofsYmul = 1.05f;
            else if (Type == 259 || Type == 264) ofsYmul = 1.10f;
            else ofsYmul = 0.80f;
            resolved = true;
        } else if (Type >= 288 && Type < 384) {
            ofsXmul = 0.50f; ofsYmul = 0.90f; resolved = true;
        }
    }

    if (!resolved) {
        switch (Type) {
            case 430: {
                ofsXmul = 0.60f; ofsYmul = 1.00f;
                resolved = true;
                break;
            }
            case 431:
                ofsXmul = 0.60f; ofsYmul = 1.00f; resolved = true; break;
            case 432:
            case 433:
                ofsXmul = 0.50f; ofsYmul = 0.90f; resolved = true; break;
            case 434:
                ofsXmul = 0.50f; ofsYmul = 0.75f; resolved = true; break;
        }
    }

    if (!resolved && Type == 435) {
        int lvl3 = Level >> 3;
        if (lvl3 == 0)      { ofsXmul = 0.50f; ofsYmul = 0.50f; }
        else if (lvl3 == 1) { ofsXmul = 0.70f; ofsYmul = 0.80f; }
        else if (lvl3 == 2) { ofsXmul = 0.70f; ofsYmul = 0.70f; }
        resolved = true;
    }

    if (!resolved && Type >= 416 && Type < 448) {
        ofsXmul = 0.50f; ofsYmul = 0.70f; resolved = true;
    }

    if (!resolved) {
        switch (Type) {
            case 457: {
                int lvl3 = (Level >> 3) & 0x0F;
                ofsXmul = 0.50f;
                ofsYmul = (lvl3 == 1) ? 0.80f : 0.95f;
                resolved = true;
                break;
            }
            // IDA: `case 460: case 459:` comparten cuerpo —
            //   if ((Level & 0xF8) == 24) goto LABEL_62 (0.5/0.5)
            //   else                      LABEL_90      (0.5/0.95)
            case 459:
            case 460: {
                ofsXmul = 0.50f;
                ofsYmul = ((Level & 0xF8) == 24) ? 0.50f : 0.95f;
                resolved = true;
                break;
            }
            case 465:
            case 466:
            case 467:
                // IDA: goto LABEL_62
                ofsXmul = 0.50f; ofsYmul = 0.50f; resolved = true; break;
            case 469: {
                // IDA: if (!(Level>>3)) LABEL_62 (0.5/0.5)
                //      else if ((Level>>3) == 1) { sx += W*0.4; LABEL_73: sy += H*0.8 }
                //      else                      LABEL_93 (SIN offset)
                int lvl3 = Level >> 3;
                if (lvl3 == 0)      { ofsXmul = 0.50f; ofsYmul = 0.50f; }
                else if (lvl3 == 1) { ofsXmul = 0.40f; ofsYmul = 0.80f; }
                else                { ofsXmul = 0.00f; ofsYmul = 0.00f; }
                resolved = true;
                break;
            }
            // IDA: `if (Type >= 470) { if (Type < 473) LABEL_90; if (Type < 475) LABEL_79; }`
            case 470:
            case 471:
            case 472:                      // faltaba 472 (el rango es [470,473))
                ofsXmul = 0.50f; ofsYmul = 0.95f; resolved = true; break;
            case 473:
            case 474:
                ofsXmul = 0.50f; ofsYmul = 0.90f; resolved = true; break;
            // IDA no tiene casos 475/476/477/478/479: caen al final de la cadena y, por
            // estar dentro de [448,480), terminan en `goto LABEL_90` = 0.50/0.95 (el
            // mismo fallback de más abajo).
        }
    }

    if (!resolved && Type >= 416 && Type < 448) {
        ofsXmul = 0.50f;
        ofsYmul = 0.70f;
        resolved = true;
    }

    // IDA (cola): `if (Type < 448 || Type >= 480) { 0.5 / 0.60 } else goto LABEL_90 (0.5/0.95)`
    if (!resolved && Type >= 448 && Type < 480) {
        ofsXmul = 0.50f;
        ofsYmul = 0.95f;
        resolved = true;
    }

    if (!resolved) {
        switch (Type) {
            case 387: ofsXmul = 0.50f; ofsYmul = 0.45f; resolved = true; break;
            case 388: ofsXmul = 0.50f; ofsYmul = 0.40f; resolved = true; break;
            case 389: ofsXmul = 0.50f; ofsYmul = 0.75f; resolved = true; break;
            case 390: ofsXmul = 0.50f; ofsYmul = 0.55f; resolved = true; break;
        }
    }

    if (!resolved && (Type < 448 || Type >= 480)) {
        ofsXmul = 0.50f; ofsYmul = 0.60f;
    }

    float _sx = sx + Width  * ofsXmul;
    float _sy = sy + Height * ofsYmul;

    // Convert screen-space → world-space ray endpoint.
    Camera_BuildMouseRay((int)_sx, (int)_sy, Position);

    int levelArg=Level;
    const int modelId=ItemMaterials_ResolvePreviewModel(itemType,Level,&levelArg);

    // Guard contra modelo no cargado o pointer corrupto. RenderObjectScreen
    // (RenderObjectScreen) deferenciaría el modelEntry → libjpeg crash si meshBase
    // o numMesh están en garbage. Retornar silencioso si modelo no listo.
    {
        if (modelId < 0 || modelId >= ResourceTables::ModelCount()) return;
        char* modelEntry = (char*)ModelsBase + modelId * BMD_STRIDE;
        short numMesh = *(short*)(modelEntry + 0x24);
        intptr_t meshBase = (intptr_t)((BMD*)(uintptr_t)(modelEntry))->Meshs;
        // Books 1..16 are loaded at model IDs 880..895.  The original
        // RenderItem3D has no early-out here; specifically do not hide Book16
        // (Soul Barrier) because a transient mesh check says it is unavailable.
        const bool nativeBook = modelId >= 880 && modelId <= 895;
        if (!nativeBook && (numMesh <= 0 || numMesh > 1000)) return;
        if (!nativeBook && (meshBase == 0 || (uintptr_t)meshBase < 0x100000)) return;
    }

    // IDA 0x004E1BE0 calls RenderObjectScreen(Type+400, Level, Option1, Position, Success, PickUp).
    // The original path does not forward ExtOption here.
    RenderObjectScreen(modelId, (unsigned int)levelArg, (unsigned char)Option1,
                 0, Position, Success ? 1 : 0, PickUp ? 1 : 0);
}

// MoveObject_Special (IDA-activated)
void __cdecl MoveObject_Special(OBJECT* object)
{
  BYTE* a1 = reinterpret_cast<BYTE*>(object);
  int v1; // edi
  short v2; // ax
  float *v3; // edi
  float v4; // ecx
  float v5; // edx
  bool v6; // zf
  int v7; // ebx
  float Position[3]; // [esp+8h] [ebp-Ch] BYREF

  if ( ActionObjWorldId < 0 )
  {
    return;
  }
  if ( ActionObjCollapseType < 0 )
  {
    return;
  }
  v1 = ActionObjFrameCount;
  if ( ActionObjFrameCount < 0 || gMapManager.GetCurrentMap() != ActionObjWorldId )
  {
    return;
  }
  v2 = *(WORD *)(a1 + 2);
  if ( v2 != ActionObjCollapseType )
  {
    if ( v2 == 9 )
    {
LABEL_9:
      if ( !ActionObjFrameCount )
      {
        *(DWORD *)(a1 + 88) = -1;
        *(WORD *)(a1 + 134) = 4;
      }
      return;
    }
    if ( v2 != 10 )
    {
      return;
    }
  }
  if ( v2 == 9 || v2 == 10 )
  {
    goto LABEL_9;
  }
  if ( v2 == ActionObjCollapseType )
  {
    if ( ActionObjFrameCount == 20 )
    {
      *(DWORD *)(a1 + 28) = 1108082688;
      *(DWORD *)(a1 + 88) = -1;
      PlayBuffer(108, 0, 0);
      v1 = ActionObjFrameCount;
    }
    if ( v1 >= 0 )
    {
      v3 = (float *)(a1 + 28);
      *(float *)(a1 + 28) = ViewportHeightFBits + *(float *)(a1 + 28);
      ViewportHeightFBits = ViewportHeightFBits + 1.5;
      if ( *(float *)(a1 + 28) >= 90.0 )
      {
        *v3 = *v3 - (double)ActionObjFrameCount;
        ViewportHeightFBits = 2.0;
        v4 = *(float *)(a1 + 20);
        v5 = *(float *)(a1 + 24);
        Position[0] = *(float *)(a1 + 16);
        v6 = *(DWORD *)v3 == 1117782016;
        Position[1] = v4;
        Position[2] = v5;
        if ( v6 )
        {
          v7 = 10;
          do
          {
            Position[0] = (double)(rand() % 300) - 150.0 + *(float *)(a1 + 16);
            Position[1] = *(float *)(a1 + 20) - ((double)(rand() % 20) + 600.0);
            Particle_Spawn(1221, Position, (float *)(a1 + 28), (float *)(a1 + 232), 0, 1.0, 0);
            --v7;
          }
          while ( v7 );
        }
      }
      if ( !ActionObjFrameCount )
      {
        *(DWORD *)(a1 + 88) = -2;
        *v3 = 90.0;
        ClearActionObject();
        AddTerrainAttributeRange(13, 70, 3, 6, 8u, 0);
      }
      --ActionObjFrameCount;
    }
  }
}

// Render_LegacyRotatedRect.cpp

void __fastcall FUN_0045aaa0_impl(void *_this, char flags);
void __cdecl    ClothNode_ScalarDtor(void *_this, char flags);

// -- Declaraciones de funciones definidas en otros modulos -----------------
// Cloth_Integrate vive en Physics/Cloth_Simulation.cpp y Cloth_Solve en
// Net/Crypto.cpp.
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


// GL / 2D render
// GL_DrawRotatedRect @ 0x005126E0 — GL_DrawRotatedRect
// Draws a textured, rotated 2D quad using GL_TRIANGLE_FAN.
// x,y = center angles (converted via sin/cos), w,h = half-extents,
// color = z-depth as float bits.
void __cdecl GL_DrawRotatedRect(int id, float x, float y, float w, float h, unsigned int color)
{
    float fSinX = (float)Screen_ToGLX(x);
    float fCosX = (float)Screen_ToGLY(y);
    float fSinW = (float)Screen_ToGLX(w);
    float fCosW = (float)Screen_ToGLY(h);
    GL_BindTextureSlot(id);
    float sz = (float)gWindow.GetHeight();
    float depth = *(float*)&color;

    // Build rotation matrix from direction vector pointing at (depth)
    float bvec[3] = { 0.0f, 0.0f, depth };
    float mat[12];
    Matrix_BuildFromEuler(bvec, mat);

    // IDA sub_5126E0: esquinas (-w/2, h/2), (-w/2, -h/2), (w/2, -h/2),
    // (w/2, h/2) con UV (0,0), (0,1), (1,1), (1,0), en ese orden (TRIANGLE_FAN).
    static const float uvs[8] = { 0.0f, 0.0f,  0.0f, 1.0f,  1.0f, 1.0f,  1.0f, 0.0f };
    const float hw = fSinW * 0.5f, hh = fCosW * 0.5f;
    float corners[4][3] = {
        { -hw,  hh, 0.0f },
        { -hw, -hh, 0.0f },
        {  hw, -hh, 0.0f },
        {  hw,  hh, 0.0f }
    };

    BufferedDraw::Begin(BufferedDraw::Primitive::TriangleFan);
    for (int i = 0; i < 4; i++) {
        float out[3];
        Vector_Rotate(corners[i], mat, out);
        BufferedDraw::TexCoord2f(uvs[i*2], uvs[i*2+1]);
        BufferedDraw::Vertex2f(fSinX + out[0], (sz - fCosX) + out[1]);
    }
    BufferedDraw::End();
}

// Render_LegacyTrails.cpp

void __fastcall FUN_0045aaa0_impl(void *_this, char flags);
void __cdecl    ClothNode_ScalarDtor(void *_this, char flags);

// -- Declaraciones de funciones definidas en otros modulos -----------------
// Cloth_Integrate vive en Physics/Cloth_Simulation.cpp y Cloth_Solve en
// Net/Crypto.cpp.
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


// Entity_TeleportAnim @ 0x004792C0 — allocate a teleport-anim slot in DamagePointPool pool.
// Pool stride 0x70; slot layout: [0]=active, [4]=id, [0xc]=param4, [0x10..0x18]=src_pos+height,
// [0x1c..0x24]=dst_pos, [0x38..0x3b]=zeros, [0x48..0x4b]="\0\0 A".
// This overload takes dst as individual floats (a,b,c); FUN_0046c3e0 renders the trail.
void __cdecl Entity_TeleportAnim(float *pos, float a, float b, float c)
{
    return;  // AUTO-SKIP: dead duplicate (kept for reference). Active impl is the
             // 4-arg overload in Combat/Skills_WarriorLegacy.cpp (Entity_TeleportAnim with float* dst_pos).
    char *slot = reinterpret_cast<char*>(DamagePointPool);
    while ((intptr_t)slot < 0x7c82cd0) {
        if (*slot == '\0') {
            *slot = '\x01';
            *(float *)(slot + 0x10) = pos[0];
            *(float *)(slot + 0x14) = pos[1];
            *(float *)(slot + 0x18) = pos[2] + TeleportZOffset;
            *(float *)(slot + 0x1c) = a;
            *(float *)(slot + 0x20) = b;
            *(float *)(slot + 0x24) = c;
            slot[0x38] = '\0'; slot[0x39] = '\0'; slot[0x3a] = '\0'; slot[0x3b] = '\0';
            slot[0x48] = '\0'; slot[0x49] = '\0'; slot[0x4a] = ' ';  slot[0x4b] = 'A';
            return;
        }
        slot += 0x70;
    }
}

// Particle_Update @ 0x0046C3E0 — Trail_RenderAll: render weapon/beam trails in pool.
// Pool: g_RenderPool (= shared joint/trail pool, 100 slots × 0x2f0);
// iteration count is 100 (matching IDA bound `< 0x7c72e74` = base + 100*0x2f0).
void __cdecl Particle_Update(void)
{
    int *slot = (int *)&JointRenderPool;
    for (int slotIdx = 0; slotIdx < 100; ++slotIdx, slot = reinterpret_cast<int*>(reinterpret_cast<char*>(slot) + 0x2f0)) {
        if ((char)slot[-3] != '\0') {
            int mode = slot[-2];
            if (*(short *)(g_TrailOwner[slotIdx] + EntityOffset(0x1be)) == 0 && mode < 3)
                GL_SetBlendAdditive();
            else
                GL_SetBlendSrcAlpha();
            if (mode > 2) mode -= 3;
            int seg = slot[1];
            if (seg > 1) {
                GL_BindTextureSlot(mode + 0x48d);
                int *vp = slot + 0x5f;
                for (int i = 0; i < seg - 1; i++, vp += 3) {
                    BufferedDraw::Begin(BufferedDraw::Primitive::TriangleFan);
                    float alpha = 1.0f;
                    if (*(short *)(g_TrailOwner[slotIdx] + EntityOffset(0x1be)) == 0)
                        alpha = (float)(seg - i) / (float)seg;
                    BufferedDraw::Color3f(alpha*(float)slot[2], alpha*(float)slot[3], alpha*(float)slot[4]);
                    BufferedDraw::TexCoord2f((float)i / (float)seg, 1.0f);
                    BufferedDraw::Vertex3fv((float *)(vp - 0x5a));
                    BufferedDraw::TexCoord2f((float)i / (float)seg, 0.0f);
                    BufferedDraw::Vertex3fv((float *)vp);
                    float alpha2 = 1.0f;
                    if (*(short *)(g_TrailOwner[slotIdx] + EntityOffset(0x1be)) == 0)
                        alpha2 = (float)(seg - i - 1) / (float)seg;
                    BufferedDraw::Color3f(alpha2*(float)slot[2], alpha2*(float)slot[3], alpha2*(float)slot[4]);
                    BufferedDraw::TexCoord2f((float)(i+1) / (float)seg, 0.0f);
                    BufferedDraw::Vertex3fv((float *)(vp + 3));
                    BufferedDraw::TexCoord2f((float)(i+1) / (float)seg, 1.0f);
                    BufferedDraw::Vertex3fv((float *)(vp - 0x57));
                    BufferedDraw::End();
                }
            }
        }
    }  // end of explicit count loop (advance happens in for-statement)
}

// Render_LegacyTransforms.cpp

void __fastcall FUN_0045aaa0_impl(void *_this, char flags);
void __cdecl    ClothNode_ScalarDtor(void *_this, char flags);

// -- Declaraciones de funciones definidas en otros modulos -----------------
// Cloth_Integrate vive en Physics/Cloth_Simulation.cpp y Cloth_Solve en
// Net/Crypto.cpp.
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


// EulerToMatrix @ 0x004F9E90 — EulerToMatrix(angles[3], out_mat[12])
// Converts Euler angles (in game units × π/180) to 3×4 rotation matrix.
// Row-major: out[0..2]=X-row, out[4..6]=Y-row, out[8..10]=Z-row; out[3,7,11]=0.
void __cdecl EulerToMatrix(float *param_1, float *param_2) {
    float sz = sinf(param_1[2] * Math_DegreesToRadians);
    float cz = cosf(param_1[2] * Math_DegreesToRadians);
    float sy = sinf(param_1[1] * Math_DegreesToRadians);
    float cy = cosf(param_1[1] * Math_DegreesToRadians);
    float sx = sinf(param_1[0] * Math_DegreesToRadians);
    float cx = cosf(param_1[0] * Math_DegreesToRadians);
    param_2[3]  = 0.0f;
    param_2[7]  = 0.0f;
    param_2[11] = 0.0f;
    param_2[0]  = cy * cz;
    param_2[1]  = cy * sz;
    param_2[2]  = -sy;
    param_2[4]  = sx * sy * cz - cx * sz;
    param_2[5]  = cx * cz    + sx * sy * sz;
    param_2[6]  = sx * cy;
    param_2[8]  = sx * sz    + cx * sy * cz;
    param_2[9]  = cx * sy * sz - sx * cz;
    param_2[10] = cx * cy;
}

// R_ConcatTransforms @ 0x004F9F70 — Bone_CombineMatrices(parent[12], rot[12], out[12])
// 3×4 matrix multiply: out = parent × rot.
void __cdecl R_ConcatTransforms(float *p, float *r, float *o) {
    o[0]  = p[2]*r[8]  + p[1]*r[4]  + p[0]*r[0];
    o[1]  = p[2]*r[9]  + p[0]*r[1]  + p[1]*r[5];
    o[2]  = p[2]*r[10] + p[0]*r[2]  + p[1]*r[6];
    o[3]  = p[2]*r[11] + p[0]*r[3]  + p[1]*r[7]  + p[3];
    o[4]  = p[4]*r[0]  + p[5]*r[4]  + p[6]*r[8];
    o[5]  = p[4]*r[1]  + p[5]*r[5]  + p[6]*r[9];
    o[6]  = p[4]*r[2]  + p[5]*r[6]  + p[6]*r[10];
    o[7]  = p[4]*r[3]  + p[5]*r[7]  + p[6]*r[11] + p[7];
    o[8]  = r[0]*p[8]  + p[9]*r[4]  + p[10]*r[8];
    o[9]  = r[1]*p[8]  + p[9]*r[5]  + p[10]*r[9];
    o[10] = r[2]*p[8]  + p[9]*r[6]  + p[10]*r[10];
    o[11] = r[3]*p[8]  + p[9]*r[7]  + p[10]*r[11] + p[11];
}

// EulerToQuat @ 0x004FA1D0 — EulerToQuat(angles[3], out_quat[4])
// Converts Euler XYZ (game angle units) to quaternion (x,y,z,w).
// Los buffers conservan sus direcciones completas; los extras se ignoran.
void __cdecl EulerToQuat(const float* param_1, float* param_2, int ic, int id) {
    (void)ic; (void)id;
    float k   = EulerHalfFactor;
    float sz  = sinf(param_1[2] * k), cz = cosf(param_1[2] * k);
    float sy  = sinf(param_1[1] * k), cy = cosf(param_1[1] * k);
    float sx  = sinf(param_1[0] * k), cx = cosf(param_1[0] * k);
    float sxcy = sx * cy, cxsy = cx * sy;
    param_2[0] = (float)((double)sxcy * cz - (double)cxsy * sz);
    param_2[1] = (float)((double)sxcy * sz + (double)cxsy * cz);
    float sxsy = sx * sy;
    param_2[2] = (float)(cx * cy * sz - sxsy * cz);
    param_2[3] = (float)(cx * cy * cz + sxsy * sz);
}

// QuatToMatrix @ 0x004FA270 — QuatToMatrix(quat[4], out_mat[12])
// Converts unit quaternion to 3×3 rotation matrix (stored in [0,1,2,4,5,6,8,9,10]).
void __cdecl QuatToMatrix(const float* q, float* m, int ic, int id) {
    (void)ic; (void)id;
    float x2 = q[1]*q[1], z2 = q[2]*q[2];
    m[0]  = QuatOne - (x2+x2) - (z2+z2);
    float t = q[0]*q[1] + q[2]*q[3]; m[4]  = t+t;
    m[8]  = (q[2]*q[0]+q[2]*q[0]) - (q[3]*q[1]+q[3]*q[1]);
    m[1]  = (q[0]*q[1]+q[0]*q[1]) - (q[2]*q[3]+q[2]*q[3]);
    float y2 = q[0]*q[0];           z2 = q[2]*q[2];
    m[5]  = QuatOne - (y2+y2) - (z2+z2);
    t = q[0]*q[3] + q[2]*q[1];      m[9]  = t+t;
    t = q[3]*q[1] + q[2]*q[0];      m[2]  = t+t;
    m[6]  = (q[2]*q[1]+q[2]*q[1]) - (q[0]*q[3]+q[0]*q[3]);
    y2 = q[0]*q[0]; x2 = q[1]*q[1];
    m[10] = QuatOne - (y2+y2) - (x2+x2);
}

// QuatSlerp @ 0x004FA350 — QuatSlerp(q1[4], q2[4], t, out[4])
// Spherical linear interpolation between two quaternions.
void __cdecl QuatSlerp(const float* q1, float* q2, float t, float* out) {
    // ensure shortest path
    float dot = q1[0]*q2[0] + q1[1]*q2[1] + q1[2]*q2[2] + q1[3]*q2[3];
    if (dot < 0.0f) { for(int i=0;i<4;i++) q2[i]=-q2[i]; dot=-dot; }
    float scale0, scale1;
    if (dot < 1.0f - SlerpEpsilon) {
        float angle = acosf(dot);
        float sinA  = sinf(angle);
        scale0 = sinf((1.0f - t) * angle) / sinA;
        scale1 = sinf(t * angle) / sinA;
    } else {
        scale0 = 1.0f - t;
        scale1 = t;
    }
    for (int i=0;i<4;i++) out[i] = scale0*q1[i] + scale1*q2[i];
}


// Entity_InitRenderState @ 0x004FF580 — Entity_InitRenderState(entity)
// Scans render-state pool at OperateEntryPool (stride 0xc, 128 slots).
// Finds first free slot (byte[0]==0), marks it active and stores entity ptr.
// Entity_InitRenderState (IDA-activated)
void *__cdecl Entity_InitRenderState(void *a1)
{
  DWORD *result; // eax

  result = (DWORD *)&OperateEntryPool;
  while ( *(BYTE *)result )
  {
    result += 3;
    if ( (intptr_t)result >= (intptr_t)&TableEndMarker )
    {
      return result;
    }
  }
  *(BYTE *)result = 1;
  g_OperateObjects[((char*)result - (char*)&OperateEntryPool) / 12] = (uintptr_t)a1;
  result[2] = (DWORD)(uintptr_t)a1;
  return result;
}

// Math_Fabs @ 0x005129F0 — fabs(float) → double; was lying stub returning v unchanged.
long double   __cdecl Math_Fabs(float v)                                  { return (long double)(v >= 0.0f ? v : -v); }
// Vector_AddRotated @ 0x0043E570 — Vector_AddRotated(pos, angle_ptr, offset_ptr)
// Builds rotation matrix from angle_ptr, rotates offset_ptr through it,
// then adds the result to pos[0..2].
void __cdecl Vector_AddRotated(float *param_1, float *param_2, float *param_3) {
    float out[3], mat[12];
    Matrix_BuildFromEuler(param_2, mat);
    Vector_Rotate(param_3, mat, out);
    param_1[0] += out[0];
    param_1[1] += out[1];
    param_1[2] += out[2];
}

// Render_MatrixStack.cpp


// ── GL_PopMatrixAll ───────────────────────────────────────────────────────────
// Fuerza el reset completo de los stacks PROJECTION y MODELVIEW a identidad:
// GL_BeginViewport (GL_SetupView) pushea DOS matrices (PROJECTION + MODELVIEW)
// y Scene_Login sólo hace un glPopMatrix antes de Begin2D; con un solo pop
// quedaría un push acumulado por frame (overflow → matrices corruptas → UI 2D
// invisible). Los glGetError() limpian el GL_STACK_UNDERFLOW que generan los
// pops sobrantes (son inocuos, sólo setean el flag de error).
unsigned int __cdecl GL_PopMatrixAll(void) {
    Gfx::MatrixMode(Gfx::Matrix::Projection);
    for (int i = 0; i < 8; ++i) Gfx::PopMatrix();
    // Drain ALL pending error flags (multiple underflows can stack).
    // Single glGetError() solo limpia uno; el resto persiste y aparece
    // como 0x504 en cada GL_DisableDepthTest next frame.
    Gfx::ClearErrors();
    Gfx::LoadIdentity();
    Gfx::MatrixMode(Gfx::Matrix::ModelView);
    for (int i = 0; i < 8; ++i) Gfx::PopMatrix();
    Gfx::ClearErrors();
    Gfx::LoadIdentity();
    return 0;
}

// Render_PlayerEquipment.cpp
//
// Port directo del IDA RenderCharacter (sub_456770) líneas 1267-1981 — render
// de Helper, Wing y Weapons del player, llamado desde Entity_UpdateRender.
// Incluye:
//   - Render de Helper (819 = pet hada / 817 = otro)
//   - Loop principal de armas (v234=0..1) que dibuja Weapon[0] y Weapon[1]
//   - 30+ weapon-specific particle effects (glows de espadas/staffs/bows)
//
// Incluye además el port de `CWeaponView::RenderCharacterBackItem`
// (DLL, `WeaponView.cpp`) que decide
// si el arma se renderiza en la ESPALDA (LinkBone 47) o en la mano. Conditions:
//   - safe-zone (entity+0x34E set por terrain bit 0)
//   - greeting anim (93..124)
//   - Atlans swim (World 7, anim 21/29)
//   - NOT Blood Castle (World 11..16)
// Cuando bBindBack=true: weapon → bone 47 (espalda), Render_PlayerWeaponLoop
// se SALTA. Cuando false: Render_PlayerWeaponLoop renderiza en mano (default).
//
// Mapping de offsets (entity = c, model = o):
//   c+0x270 = Weapon[0] slot (24 bytes: model/lvl/opt/bone/action/...)
//   c+0x288 = Weapon[1] slot
//   c+0x2A0 = Wing slot
//   c+0x2B8 = Helper slot
//   c+0x108 = float AnimationFrame
//   c+0x105 = byte CurrentAction
//
// Models[player_type=390] action table:
//   Models + 188*390 + 48 = pointer a Actions[]
//   Actions[N].PlaySpeed @ +4 dentro del struct (16 bytes/action)
//
// API mapping IDA → nuestra:
//   Equipment_AddSprite(type, pos, scale, color, owner, alpha, mode) → CreateSprite
//   CreateJoint(type, p0, p1, color, flag, owner, scale, ?, mode) → Joint_Create
//   Particle_Spawn(type, pos, size, color, flag, alpha, mode) → Particle_Spawn
//   TransformPosition(model, mat3x4, pos_in, pos_out, translate) → BMD_TransformPosition
//   sub_4553C0(model, type, bone, scale, color, owner) → Model_BoneParticle
//
// Anti-tamper hash-table operations (líneas IDA 1290-1505) elididas — pure
// obfuscation, no afectan render.


extern "C" void DbgLogPublic(const char*);

// ── Diagnostico EQUIPWIPE, version dirigida ───────────────────────────────
//
// El detector que vive mas abajo (en HeroEquipWatchdog) avisa QUE los 12 wear
// slots de CharacterMachine pasaron a -1 de golpe, pero no QUIEN lo hizo: corre
// en el render, frames despues del escritor.  Como los wipes observados caen
// junto a cambios de mapa, el sospechoso es un handler de red, asi que esto se
// llama una vez por paquete desde Net_ProcessPacket y nombra el paquete que
// estaba en curso.
//
// Reporta el opcode de la pasada ANTERIOR a proposito: si el wipe lo produce el
// paquete N, esta funcion lo ve recien en la pasada N+1.
//
// Es barato (12 lecturas por paquete) y queda permanente hasta encontrar al
// escritor.
extern "C" void EquipWipe_Tick(int op, int sub)
{
    static int s_prevOccupied = -1;
    static int s_prevOp = -1, s_prevSub = -1;

    const BYTE* cm = static_cast<const BYTE*>(CharacterMachinePtr);
    if (cm) {
        int occupied = 0;
        for (int i = 0; i < 12; ++i) {
            if (*(short*)(cm + 536 + 68 * i) != -1) ++occupied;
        }
        if (s_prevOccupied > 0 && occupied == 0) {
            char b[192];
            Platform::TextFormatTruncated(b, sizeof(b), Platform::TruncateText,
                "EQUIPWIPE: los 12 wear slots pasaron a -1 durante el paquete "
                "op=%02X sub=%02X (el siguiente fue op=%02X sub=%02X)",
                s_prevOp, s_prevSub, op, sub);
            DbgLogPublic(b);
        }
        s_prevOccupied = occupied;
    }
    s_prevOp = op; s_prevSub = sub;
}

extern "C" void DbgLogPublic(const char*);

// EquipmentLevelSet — global escrita por CheckFullSet, leída por la rama
// case 0x186 del switch en RenderCharacter (sparkles 10=lightning sprite,
// 11=lightning joint).
int EquipmentLevelSet = 0;

// g_bAddDefense — global escrita SÓLO por CheckFullSet (IDA L77/L158), leída
// por sub_47E160 (nuestro Stats_CalcDefenseRate) para el bonus de defensa de set
// completo (+5% con set +10, +10% con set +11).
//
// Semántica IDA (rara pero fiel): se pone en 1 en LABEL_15, al que se llega
// por TODOS los caminos de salida — tanto el `goto` del set completo como el
// `break`/fin-de-while que dejan `v26 = 0`. O sea vale 1 por defecto y el
// único que la baja es el caso Magic Gladiator con set completo cuyo Armor no
// es 271 ni 276. Es inofensivo que quede en 1 sin set porque el consumidor
// gatea con EquipmentLevelSet (que estos caminos dejan en 0).
int g_bAddDefense = 0;

// IDA: CheckFullSet (0x00451B20)
// Determina si el char tiene un "full set" (5 armaduras del mismo set, todas
// con level >= 9). Devuelve 1 si full set, 0 si no. Setea EquipmentLevelSet
// al MIN level de las piezas si match, 0 si no match.
//
// Iteración hacia atrás desde Boot (c+600) hasta el body part v1 (1 normal,
// 2 para MG class==3): si alguna pieza es 0xFFFF antes de llegar a v1 → no full.
// Si llega: agarra type%16 de Boot como set_id, comprueba que las demás piezas
// matcheen el set_id Y tengan level >= 9.
//
// IDA original tiene 893 bytes — la mitad es hash-table refcount obfuscation
// que no afecta resultado. Porteado el cómputo y omitida la obfuscación.
// Cola común de CheckFullSet (IDA LABEL_15). Todos los `return` de la función
// pasan por acá; ver el comentario de g_bAddDefense arriba.
static bool CheckFullSet_Tail(uintptr_t c, bool v26) {
    g_bAddDefense = 1;
    if (((*(unsigned char*)&((CHARACTER*)(uintptr_t)(c))->Class & 7) == 3) && v26) {   // Magic Gladiator
        // IDA: v20 = *(_WORD *)(CharacterMachine + 740)  → wear slot 3 (Armor),
        // 536 + 68*3 = 740. Sólo los armors 271 y 276 conservan el bonus.
        const uintptr_t cm = (uintptr_t)CharacterAttribute;
        // La ficha pertenece al bloque de 0x584 bytes creado para CharacterMachine.
        if (cm && CharacterAttribute == CharacterMachinePtr) {
            unsigned short armor = *(unsigned short*)((char*)(uintptr_t)cm + 740);
            if (armor != 271 && armor != 276) {
                g_bAddDefense = 0;
            }
        }
    }
    return v26;
}

bool __cdecl CheckFullSet(uintptr_t c) {
    int v1 = ((AsCharacter(c)->Class & 7) == 3) ? 2 : 1;  // MG=2, otros=1
    int v2 = 5;
    EquipmentLevelSet = 0;

    // Walk back through body parts (Boot=+600, Glove=+576, Pant=+552, Armor=+528, Helm=+504)
    short* v3 = (short*)(c + EntityOffset(600));
    while (*v3 != (short)0xFFFF) {
        --v2;
        v3 -= 12;  // -24 bytes (= 12 shorts) — previous body part
        if (v2 < v1) {
            // All required parts present; check set match
            int v4 = (AsCharacter(c)->BodyPart[5].Type - ITEM_MODEL_BASE) % 16;  // Boot set_id
            int v5 = 5;
            int v6 = AsCharacter(c)->BodyPart[5].Level & 0xF;  // Boot level
            short* v7 = (short*)(c + EntityOffset(600));
            while (((v7[1]) & 0xF) >= 9 && v4 == (*v7 - ITEM_MODEL_BASE) % 16) {
                if (v6 >= ((v7[1]) & 0xF)) {
                    v6 = (v7[1]) & 0xF;
                    EquipmentLevelSet = v6;
                }
                --v5;
                v7 -= 12;
                if (v5 < v1) {
                    return CheckFullSet_Tail(c, true);  // Full set + matched levels
                }
            }
            // IDA: este camino es un `break` del while EXTERNO, y justo después del
            // while está `v26 = 0;` — o sea devuelve **false**. El único camino que deja
            // `v26 = 1` es el `goto LABEL_15` de arriba (set completo Y todos los
            // niveles >= 9).
            // Ojo: al sacar la armadura las body-parts NO quedan en 0xFFFF sino en el
            // modelo por defecto de la clase, así que se llega acá con niveles 0;
            // devolver true dejaría el glow del set (sección 5 del case 0x186 de
            // Entity_UpdateRender) pegado.
            EquipmentLevelSet = 0;
            return CheckFullSet_Tail(c, false);
        }
    }
    return CheckFullSet_Tail(c, false);  // Some part missing
}

// ── Helpers para Models[player].Actions[] ─────────────────────────────────────
// Models + 188*390 + 48 = byte offset 73368 dentro de ModelsBase.
// IDA: *(_DWORD *)(Models + 73368) = player_model->Actions ptr.
static inline float* GetPlayerActions() {
    return reinterpret_cast<float*>(AsModel(ModelsBase + BMD_STRIDE * 390)->Actions);
}
static inline float GetPlayerActionPlaySpeed(int byteOffset) {
    float* actions = GetPlayerActions();
    if (!actions) return 0.0f;
    return *(float*)((char*)actions + ModelActionByte(byteOffset));
}

// ── TransformPosition wrapper (IDA TransformPosition = nuestra BMD_TransformPosition) ─
static inline void TransformPos(void* model, float* boneMat, float* posIn, float* posOut) {
    BMD_TransformPosition(model, boneMat, posIn, posOut, '\x01');
}
// IDA usa bone*48 (= 0x30) que es el stride normal. El indexado bone*16 (caso
// 0x1D5 etc.) es matriz de 4 floats — distinto layout. Wrappers para ambos.
static inline float* BoneMat48(void* o, int bone) {
    return (float*)((char*)(uintptr_t)(intptr_t)((OBJECT*)(uintptr_t)(o))->BoneMatrices + 0x30 * bone);
}
static inline float* BoneMat16(void* o, int bone) {
    return (float*)((char*)(uintptr_t)(intptr_t)((OBJECT*)(uintptr_t)(o))->BoneMatrices + 16 * (3 * bone));
}


// ── Weapon-specific FX por tipo (IDA case 0x194..0x25E) ───────────────────────
// param_1 = entity c (int)
// puVar13 = entity o (int* alias)
// v121 = weapon slot ptr (c + 624 + 24*hand)
// targetJ = (rand()%30+70) * 0.01f
static void RenderWeaponFX(intptr_t c, intptr_t o, intptr_t v121, float Targetj, float* Light)
{
    // 'model' = global BMD entry at ModelsBase + 188*entity_type. Pasado a
    // BMD_TransformPosition/TransformPos como ECX (this_) — usado para leer scale y
    // calcular bbox. NO confundir con `entity_o` que tiene el bone buffer.
    void* model = (void*)(uintptr_t)((char*)(uintptr_t)ModelsBase
                                     + BMD_STRIDE * (int)*(short*)(o + 2));
    void* entity_o = (void*)(uintptr_t)o;  // entity pointer with bone buffer at +0x114
    float WorldPosition[3];
    float v242[3];
    float v248[3];
    float TargetPosition[3];
    int   bone = *(unsigned char*)(v121 + 4);
    float* boneMat = BoneMat48(entity_o, bone);
    // `WorldTime` es un MACRO a WorldTime (structs.h): no declarar un local
    // con ese nombre (se sombrearía a sí mismo y quedaría con basura).
    short Type = *(short*)v121;

    switch (Type) {
        case 0x194: case 0x195: case 0x19D:
            WorldPosition[0] = 0.0f;
            WorldPosition[1] = -110.0f;
            WorldPosition[2] = 5.0f;
            TransformPos(model, boneMat, WorldPosition, v242);
            Equipment_AddSprite(1150, v242, 1.4f, Light, o, 0.0f, 0);
            break;

        case 0x197: case 0x19A:
            WorldPosition[0] = 0.0f;
            WorldPosition[1] = -110.0f;
            WorldPosition[2] = 0.0f;
            TransformPos(model, boneMat, WorldPosition, v242);
            Equipment_AddSprite(1150, v242, 1.4f, Light, o, 0.0f, 0);
            break;

        case 0x198: case 0x199:
            WorldPosition[0] = 0.0f;
            WorldPosition[1] = -110.0f;
            WorldPosition[2] = -5.0f;
            TransformPos(model, boneMat, WorldPosition, v242);
            Equipment_AddSprite(1150, v242, 1.4f, Light, o, 0.0f, 0);
            break;

        case 0x19B: case 0x19E:
            WorldPosition[0] = 0.0f;
            WorldPosition[1] = -150.0f;
            WorldPosition[2] = 0.0f;
            TransformPos(model, boneMat, WorldPosition, v242);
            Equipment_AddSprite(1150, v242, 1.4f, Light, o, 0.0f, 0);
            break;

        case 0x19C: {
            WorldPosition[0] = 0.0f;
            float L2[3] = { Targetj, Targetj, Targetj };
            WorldPosition[1] = -160.0f;
            WorldPosition[2] = 0.0f;
            TransformPos(model, boneMat, WorldPosition, v242);
            Equipment_AddSprite(1150, v242, 1.4f, L2, o, 0.0f, 0);
            break;
        }

        case 0x1A1: { // Sword glow with lightning joints
            float Scalek = (float)(sin(WorldTime * 0.0040000002) * 10.0 + 20.0);
            // First joint: -20Y/-40Z -> -160Y/-10Z
            WorldPosition[0] = 0.0f; WorldPosition[1] = -20.0f; WorldPosition[2] = -40.0f;
            TransformPos(model, boneMat, WorldPosition, v248);
            WorldPosition[0] = 0.0f; WorldPosition[1] = -160.0f; WorldPosition[2] = -10.0f;
            TransformPos(model, boneMat, WorldPosition, TargetPosition);
            Joint_Create(1250, v248, TargetPosition, (float*)((char*)o + 28), 4, o, Scalek, -1, 0);
            // Second joint: -10Y/28Z -> -145Y/18Z
            WorldPosition[0] = 0.0f; WorldPosition[1] = -10.0f; WorldPosition[2] = 28.0f;
            TransformPos(model, boneMat, WorldPosition, v248);
            WorldPosition[0] = 0.0f; WorldPosition[1] = -145.0f; WorldPosition[2] = 18.0f;
            TransformPos(model, boneMat, WorldPosition, TargetPosition);
            Joint_Create(1250, v248, TargetPosition, (float*)((char*)o + 28), 4, o, Scalek, -1, 0);
            break;
        }

        case 0x1A2: { // Staff blue glow
            float Scalel = (float)((sin(WorldTime * 0.0040000002) + 1.0) * 0.30000001);
            WorldPosition[0] = 0.0f; WorldPosition[1] = -20.0f; WorldPosition[2] = 15.0f;
            TransformPos(model, boneMat, WorldPosition, v242);
            float L2[3] = { Scalel * 0.2f, Scalel * 0.2f, Scalel };
            float v210 = Scalel + 1.0f;
            Equipment_AddSprite(1231, v242, v210, L2, o, 0.0f, 0);
            // Three joint sparkles
            WorldPosition[0] = 0.0f; WorldPosition[1] = -133.0f; WorldPosition[2] = 7.0f;
            TransformPos(model, boneMat, WorldPosition, WorldPosition);
            float Scalem = Scalel * 20.0f + 20.0f;
            Joint_Create(1254, v242, WorldPosition, (float*)((char*)o + 28), 10, 0, Scalem, -1, 0);
            Joint_Create(1254, v242, WorldPosition, (float*)((char*)o + 28), 10, 0, Scalem, -1, 0);
            Joint_Create(1254, v242, WorldPosition, (float*)((char*)o + 28), 10, 0, Scalem, -1, 0);
            break;
        }

        case 0x1D5: { // Multi-row sparkle (16 rows along Y)
            int v172 = 0;
            float Scaleh = 0.0f;
            float L2[3] = { Targetj, Targetj * 0.60000002f, Targetj * 0.40000001f };
            do {
                if (rand() % 4 < 3) {
                    WorldPosition[0] = 0.0f;
                    WorldPosition[1] = (float)Scaleh - 30.0f;
                    WorldPosition[2] = 0.0f;
                    float* mat3 = BoneMat16(entity_o, bone);
                    TransformPos(model, mat3, WorldPosition, v242);
                    Equipment_AddSprite(1150, v242, 1.0f, L2, o, 0.0f, 0);
                }
                v172 -= 20;
                Scaleh = (float)v172;
            } while (v172 > -160);
            break;
        }

        case 0x1D6: { // Big staff with halo + 5 row sprites + 2 bone particles
            float Scalei = (float)(sin(WorldTime * 0.0040000002) * 0.30000001 + 0.69999999);
            WorldPosition[0] = 0.0f; WorldPosition[1] = -84.0f; WorldPosition[2] = 0.0f;
            TransformPos(model, boneMat, WorldPosition, v242);
            float L2[3] = { Scalei, Scalei * 0.2f, Scalei * 0.1f };
            float v211 = Scalei + 1.5f;
            Equipment_AddSprite(1231, v242, v211, L2, o, 0.0f, 0);
            int v178 = 0;
            do {
                WorldPosition[0] = 0.0f;
                WorldPosition[1] = (float)v178 * 20.0f - 10.0f;
                WorldPosition[2] = 0.0f;
                TransformPos(model, boneMat, WorldPosition, v242);
                Equipment_AddSprite(1231, v242, 1.0f, L2, o, 0.0f, 0);
                v178--;
            } while (v178 > -5);
            float L3[3] = { Scalei * 0.5f, Scalei * 0.1f, Scalei * 0.050000001f };
            Model_BoneParticle(model, 1231, 2, 1.0f, L3, o);
            Model_BoneParticle(model, 1231, 6, 1.0f, L3, o);
            break;
        }

        case 0x21D: case 0x21E: { // Bow tracer
            float L2[3];
            if (Type == 541) {
                L2[0] = Targetj * 0.2f;
                L2[1] = Targetj * 0.40000001f;
                L2[2] = Targetj * 0.60000002f;
            } else {
                L2[0] = Targetj * 0.60000002f;
                L2[1] = Targetj * 0.40000001f;
                L2[2] = Targetj * 0.2f;
            }
            int v184 = 0;
            float Scalej = 0.0f;
            do {
                WorldPosition[0] = 0.0f;
                WorldPosition[1] = -20.0f;
                WorldPosition[2] = Scalej;
                float* mat3 = BoneMat16(entity_o, bone);
                TransformPos(model, mat3, WorldPosition, v242);
                Equipment_AddSprite(1150, v242, 2.0f, L2, o, 0.0f, 0);
                v184 -= 20;
                Scalej = (float)v184;
            } while (v184 > -120);
            break;
        }

        case 0x220: { // Crossbow tracer (vertical)
            int v168 = 0;
            float Scaleg = 0.0f;
            float L2[3] = { Targetj * 0.40000001f, Targetj * 0.60000002f, Targetj };
            do {
                WorldPosition[0] = 0.0f;
                WorldPosition[1] = -10.0f;
                WorldPosition[2] = Scaleg * 20.0f;
                float* mat3 = BoneMat16(entity_o, bone);
                TransformPos(model, mat3, WorldPosition, v242);
                Equipment_AddSprite(1150, v242, 2.0f, L2, o, 0.0f, 0);
                Scaleg = (float)(--v168);
            } while (v168 > -6);
            break;
        }

        case 0x234: { // Special weapon — single big sprite at mid-back
            WorldPosition[0] = 0.0f; WorldPosition[1] = -90.0f; WorldPosition[2] = 0.0f;
            float L2[3] = { Targetj * 0.40000001f, Targetj * 0.80000001f, Targetj * 0.60000002f };
            TransformPos(model, boneMat, WorldPosition, v242);
            Equipment_AddSprite(1231, v242, 2.0f, L2, o, 0.0f, 0);
            break;
        }

        case 0x235: { // Halo + sparks
            float L2[3] = { Targetj * 0.40000001f, Targetj * 0.60000002f, Targetj };
            WorldPosition[0] = 0.0f; WorldPosition[1] = -145.0f; WorldPosition[2] = 0.0f;
            float* mat3 = BoneMat16(entity_o, bone);
            TransformPos(model, mat3, WorldPosition, v242);
            Equipment_AddSprite(1231, v242, 1.5f, L2, o, 0.0f, 0);
            Equipment_AddSprite(1191, v242, 0.30000001f, L2, o, 0.0f, 0);
            break;
        }

        case 0x236: { // Glowing dragon weapon — many sprites + particles
            WorldPosition[0] = 0.0f; WorldPosition[1] = -145.0f; WorldPosition[2] = 0.0f;
            TransformPos(model, boneMat, WorldPosition, v242);
            float L2[3] = { Targetj, Targetj * 0.60000002f, Targetj * 0.40000001f };
            Equipment_AddSprite(1175, v242, 3.0f, L2, o, 0.0f, 0);
            Equipment_AddSprite(1232, v242, 1.5f, L2, o, 0.0f, 0);
            int v160 = 4;
            do {
                WorldPosition[0] = (float)(rand() % 20 - 10);
                WorldPosition[1] = (float)(rand() % 20 - 10) - 90.0f;
                WorldPosition[2] = (float)(rand() % 20 - 10);
                TransformPos(model, boneMat, WorldPosition, v242);
                Particle_Spawn(1175, v242, (float*)((char*)o + 28), L2, 1, 1.0f, 0);
                v160--;
            } while (v160);
            int v164 = 0;
            float Scalef = 0.0f;
            float L3[3] = { Targetj, Targetj * 0.2f, Targetj * 0.1f };
            do {
                if (rand() % 4 < 3) {
                    WorldPosition[0] = 0.0f;
                    WorldPosition[1] = Scalef + 60.0f;
                    WorldPosition[2] = 0.0f;
                    TransformPos(model, boneMat, WorldPosition, v242);
                    Equipment_AddSprite(1150, v242, 1.0f, L3, o, 0.0f, 0);
                }
                v164 -= 20;
                Scalef = (float)v164;
            } while (v164 > -200);
            break;
        }

        case 0x237: { // Multi-bone sparkle (bones 27-37)
            float L2[3] = { Targetj * 0.40000001f, Targetj * 0.60000002f, Targetj };
            Model_BoneParticle(model, 1231, 27, 2.0f, L2, o);
            for (int j = 28; j <= 37; ++j) {
                Model_BoneParticle(model, 1150, j, 1.5f, L2, o);
            }
            break;
        }

        case 0x239: { // Staff blue cross-wing
            float L2[3] = { Targetj * 0.60000002f, Targetj * 0.60000002f, Targetj + Targetj };
            WorldPosition[0] = 0.0f; WorldPosition[1] = -120.0f; WorldPosition[2] = 5.0f;
            TransformPos(model, boneMat, WorldPosition, v242);
            Equipment_AddSprite(1231, v242, 1.5f, L2, o, 0.0f, 0);
            float Scalen = Targetj + 1.0f;
            Equipment_AddSprite(1150, v242, Scalen, L2, o, 0.0f, 0);
            WorldPosition[0] = 0.0f; WorldPosition[1] = 100.0f; WorldPosition[2] = 10.0f;
            TransformPos(model, boneMat, WorldPosition, v242);
            Equipment_AddSprite(1150, v242, Scalen, L2, o, 0.0f, 0);
            break;
        }

        case 0x25E: { // Side-glow off-axis
            float L2[3] = { Targetj * 0.40000001f, Targetj * 0.60000002f, Targetj * 1.5f };
            WorldPosition[0] = 20.0f; WorldPosition[1] = 0.0f; WorldPosition[2] = 0.0f;
            float* mat3 = BoneMat16(entity_o, bone);
            TransformPos(model, mat3, WorldPosition, v242);
            Equipment_AddSprite(1231, v242, 1.5f, L2, o, 0.0f, 0);
            break;
        }

        default:
            break;
    }
}




extern "C" BYTE OffsetInventoryItems[];

// Llamada por Entity_UpdateRender al inicio del render del hero in-game.
// Ya no restaura slots: reconstruye el hero (SetCharacterClass) sólo cuando
// cambia el equipo.
extern "C" void HeroEquipWatchdog(CHARACTER* c)
{
    if (SceneFlag != 5) return;
    if (!Hero || c != AsCharacter(Hero)) return;
    unsigned char* be = (unsigned char*)c;
    static const int kBodyOff[6] = { 0x1e0, 0x1f8, 0x210, 0x228, 0x240, 0x258 };
    BYTE* cm = (BYTE*)(uintptr_t)CharacterMachinePtr;

    if (cm) {
        // En el binario NADA re-siembra CharacterMachine por frame: el equipo lo
        // escribe sólo el server — F3/10 (ReceiveInventory), el ack del move 0x24 y
        // los acks de equipar —, y el render (`RenderEquipment3D` 0x4E3100) lo lee
        // directo. No rellenar wear slots vacíos desde ningún stash.
        //
        // Si el equipo se resetea (p.ej. tras F3/03), el diagnóstico de abajo
        // (EQUIPWIPE) lo registra: es el bug real a arreglar, no a tapar.
        {
            static int  s_prevOccupied = -1;
            int occupied = 0;
            for (int i = 0; i < 12; ++i) {
                if (*(short*)(cm + 536 + 68 * i) != -1) ++occupied;
            }
            if (s_prevOccupied > 0 && occupied == 0) {
                DbgLogPublic("EQUIPWIPE: los 12 wear slots de CharacterMachine "
                             "pasaron a -1 de golpe (buscar el writer)");
            }
            s_prevOccupied = occupied;
        }
        // No rellenar wear slots desde `OffsetInventoryItems`: ese es el pool del
        // grid 8×8 y su índice de celda es `slotIdx - 12` (ver AddItemToGrid), o sea
        // `[0..11]` son CELDAS del grid visible, NO los wear slots. Los wear slots
        // viven sólo en `CharacterMachine + 536 + 68*slot`.
        //
        // IDA/source base path: let SetCharacterClass rebuild the world hero
        // from CharacterMachine, instead of keeping a partial local mirror.
        // Sólo cuando CAMBIA el equipo: en IDA `SetCharacterClass` (0x45C130) se
        // llama desde ReceiveAddPoint / ProtocolCore / char-select, nunca por frame,
        // y termina cancelando la animación en curso fuera de [0x22, 0x5B]:
        //     if (!(v11 >= 0x85 && v11 <= 0x8C) && (v11 < 0x22 || v11 > 0x5B))
        //         SetPlayerStop(c);
        // Llamada por frame resetearía la caminata (acción 13) en cada tick.
        // Rebuild sólo si los wear slots (o la entidad del hero) cambiaron respecto
        // del frame anterior.
        {
            unsigned int sig = 0u;
            for (int i = 0; i < 12; ++i) {
                const BYTE* s = cm + 536 + 68 * i;
                sig = sig * 131u + (unsigned int)(unsigned short)*(const short*)s;
                sig = sig * 131u + *(const unsigned int*)(s + 4);   // Level/options
            }
            static unsigned int s_prevSig = 0u;
            static CHARACTER*   s_prevHero = nullptr;
            static bool         s_have = false;
            if (!s_have || sig != s_prevSig || c != s_prevHero) {
                s_prevSig  = sig;
                s_prevHero = c;
                s_have     = true;
                SetCharacterClass(AsCharacter(c));
                Character_UpdateEquipSlotAnimations(AsCharacter(c));
            }
        }
        return;
    }

    // IDA/source-base path rebuilds the visual entity from CharacterMachine via
    // SetCharacterClass. Do not mirror raw stash item types directly into the
    // world entity when CharacterMachine is unavailable: that custom fallback
    // writes inventory/raw types into slots that expect resolved visual models.
    (void)be;
    (void)kBodyOff;
}

// IsBackItem (port del DLL, WeaponView.cpp:265)
// Clases 0..6 (espadas, hachas, mazas, lanzas, arcos, baculos, escudos) =
// modelos 400..623.  Los items de esas clases se cuelgan de la espalda.
static bool IsBackItem(int iType)
{
    return (iType >= 400 && iType < 624);
}

// Mano cuyo item se esta colgando (0 = Weapon[0], 1 = Weapon[1]).  La lee la
// tabla de poses de RenderLinkObject; equivale al `SecondWeaponFixVal` del DLL.
extern "C" { int g_BackItemHand = 0; }

extern "C" int RenderCharacterBackItem(intptr_t c, intptr_t o)
{
    // Bind -- IDA RenderCharacter 0x456770, LABEL_265 .. LABEL_308.
    // Decide si las armas se cuelgan de la espalda (hueso 47) en vez de ir en
    // la mano.  Esta parte es 1:1 con el binario; lo que SI se tomo del DLL es
    // el bucle de los dos slots de abajo (ver el comentario ahi).
    // El caller usa el valor de retorno para saltear Render_PlayerWeaponLoop,
    // igual que el `if (!Bind)` de LABEL_330.
    int Bind = 0;

    // DESVIACION DEL PORT: gate por state=5 (in-game).
    // IDA no lo tiene.  Sin el, char-select dibujaba el arma dos veces.
    if (SceneFlag != 5)
        return 0;

    // `World` es macro a World (structs.h:389): usar otro nombre o el
    // local se sombrearia a si mismo.
    const int iWorld = (int)gMapManager.GetCurrentMap();
    const unsigned char anim = *(unsigned char*)&((OBJECT*)(uintptr_t)(o))->CurrentAction;

    // Bind = SafeZone || saludo (93..124) || (Atlans && nadando (21|29)).
    if (AsCharacter(c)->SafeZone != 0)          // c->SafeZone
        Bind = 1;
    else if (anim >= 93 && anim <= 124)             // PLAYER_GREETING1..SALUTE1
        Bind = 1;
    // DESVIACION: los gestos de 5.2 (68..73) y los emotes propios tambien guardan el
    // arma en la espalda fuera de zona segura, igual que los saludos.
    else if ((anim >= 68 && anim <= 73) || CustomAnim_EmoteOfAction(anim) >= 0)
        Bind = 1;
    else if (gMapManager.IsSwimmable(iWorld) && (anim == 21 || anim == 29))   // IDA: World == 7
        Bind = 1;

    if (iWorld >= 11 && iWorld <= 16)               // InBloodCastle()
        Bind = 0;

    // IDA LABEL_275: los no-jugadores saltan a LABEL_330 (loop de manos), que
    // el caller resuelve con el valor de retorno.
    if (*(short*)(o + 2) != 390)                    // o->Type != MODEL_PLAYER
        return Bind;

    // ── Que items van a la espalda ──────────────────────────────────────────
    // PORT DEL DLL (CWeaponView::RenderCharacterBackItem, WeaponView.cpp).
    // Este main.exe cuelga UN SOLO item: verificado instruccion por
    // instruccion en 0x458370-0x4584C0 --
    //     004583bb  LEA   ECX, [EAX+EAX*2+0x4E]      ; 3*Hand + 78
    //     004583c7  MOVSX EBX, word ptr [EDI+ECX*8]  ; un unico Type
    //     0045849f  CALL  0x00455430                 ; una unica llamada
    //     004584c0  ...                              ; cae a LABEL_308, sin salto atras
    // -- y elegia la mano con un `Hand` que solo pasa a 1 con arco (528..534,
    // 545) o flechas (535), asi que el escudo no se dibujaba nunca.
    //
    // El cliente de referencia SI muestra los dos, y la funcion que lo hace esta
    // en el DLL de inyeccion: itera los dos slots (igual que MU 5.2, cuyo
    // RenderLinkObject ademas tiene un parametro `bRightHandItem` que el de
    // 0.97k no tiene) y parchea 0x0045568B con una tabla de poses por tipo de
    // escudo mas un offset para el segundo item.  Portado: el bucle aca, la
    // tabla en RenderLinkObject.
    //
    // Weapon[0] = c+624 (0x270), Weapon[1] = c+648 (0x288).
    bool bBack = false;

    for (int i = 0; i < 2; ++i) {
        const intptr_t partBase = c + (intptr_t)sizeof(PART_t) * i;
        int iType    = AsCharacter(partBase)->Weapon[0].Type;
        int iLevel   = AsCharacter(partBase)->Weapon[0].Level;
        int iOption1 = AsCharacter(partBase)->Weapon[0].Option1;

        if (iType < 0)
            continue;

        // Esqueleto NPC de Lorencia (Kind 4, World 0, SubType 206..208): baculo
        // fijo, una sola vez.  Vanilla usa 537 = GET_ITEM_MODEL(4, 9).
        const unsigned char Kind = *(unsigned char*)(o + 0x84);
        const int SubType = *(int*)(o + 4);
        if (Kind == 4 && iWorld == 0 && SubType >= 206 && SubType <= 208) {
            if (i == 0) {
                bBack  = true;
                iType  = 537;
                iLevel = 8;
            }
        }

        if (IsBackItem(iType))
            bBack = true;

        // Flechas (535) y bolts (543) quedan en la espalda SIEMPRE; el resto
        // solo con Bind (zona segura / saludo / nadando en Atlans).
        if (iType == 535 || iType == 543)
            bBack = true;
        else if (!Bind)
            bBack = false;

        if (!bBack || iType == -1)
            continue;

        // ── Render en el hueso 47 (espalda), reusando el PART del ala ────────
        const unsigned int fAnimationFrameBackUp = *(unsigned int *)&AsCharacter(c)->Wing.AnimationFrame;
        AsCharacter(c)->Wing.LinkBone = 47;                  // w->LinkBone
        if (anim == 30 || anim == 31)                       // PLAYER_FLY / FLY_CROSSBOW
            AsCharacter(c)->Wing.PlaySpeed = 1.0f;
        else
            AsCharacter(c)->Wing.PlaySpeed = 0.25f;

        // Hex-Rays llama `Scale` a esta local, pero el 9no parametro de
        // RenderLinkObject es `Link`.  Para armas/escudos (400..623) va 1.
        char Link = '\0';
        if (iType >= 400 && iType < 624) {
            Link = '\x01';
            // PlaySpeed = Models[MODEL_PLAYER].Actions[1].PlaySpeed
            //   Models + 0x11E98 = Models + 390*0xBC + 0x30  (puntero a Actions)
            float* actions = GetPlayerActions();
            if (actions != 0)
                AsCharacter(c)->Wing.PlaySpeed = ModelActionSpeed(actions, 1);
        }

        g_BackItemHand = i;      // lo lee la tabla de poses de RenderLinkObject
        RenderLinkObject(0.0f, 0.0f, 15.0f, c, c + EntityOffset(0x2A0),
                     iType, (char)iLevel, (unsigned int)iOption1,
                     Link, '\x01', 0);
        g_BackItemHand = 0;

        *(unsigned int *)&AsCharacter(c)->Wing.AnimationFrame = fAnimationFrameBackUp;
    }

    return Bind;
}


// ── Render del Helper (IDA líneas 1267-1288) ─────────────────────────────────
// Llamado después del Wing render. Helper.Type == 817 dispara la creación de
// un sprite-glow rojo en la mano del char (LinkBone=34).
extern "C" void Render_PlayerHelper(intptr_t c, intptr_t o)
{
    if (AsCharacter(c)->Helper.Type != 817) return;

    float Targetj = (float)((rand() % 30 + 70) * 0.0099999998);
    unsigned char v101 = AsCharacter(c)->Helper.Level;   // Type@2 = level
    unsigned char v215 = AsCharacter(c)->Helper.Option1;   // Option1
    AsCharacter(c)->Helper.LinkBone = 34;                   // LinkBone = 34
    *(int *)&AsCharacter(c)->Helper.PlaySpeed = 0x3F000000;                     // PlaySpeed = 0.5f
    RenderLinkObject(20.0f, 0.0f, 0.0f, c, c + EntityOffset(0x2B8),
                 817, (char)v101, (unsigned int)v215, '\0', '\x01', 0);

    // Sprite glow at transformed position (20, 0, 15) in bone[34]
    unsigned char v102 = AsCharacter(c)->Helper.LinkBone;   // = 34
    void* model = (void*)(uintptr_t)((char*)(uintptr_t)ModelsBase
                                     + BMD_STRIDE * (int)*(short*)(o + 2));
    void* entity_o = (void*)(uintptr_t)o;
    float* boneMat = BoneMat48(entity_o, v102);
    float Pos[3]   = { 20.0f, 0.0f, 15.0f };
    float WorldPos[3];
    TransformPos(model, boneMat, Pos, WorldPos);
    float Light[3] = { Targetj * 0.5f, 0.0f, 0.0f };
    Equipment_AddSprite(1150, WorldPos, 1.5f, Light, o, 0.0f, 0);
}


// ── Loop principal de armas (IDA `if (!Bind) { do { ... } while (v234 < 2) }`)
//   Recorre Weapon[0] (v234=0) y Weapon[1] (v234=1). Por cada arma:
//   - Skip si action 62 + frame<=4 (ataque-animación-mid sin hand swap)
//   - Setup CurrentAction (v121+5) y PlaySpeed (v121+16) según anim/weapon
//   - RenderLinkObject(0,0,0, c, weapon_slot, weapon_type, level, opt, 1, 1, 0)
//   - Glow color RGB derivado del nivel (v121+2)
//   - Switch por tipo de arma → particle FX (CreateSprite/Joint/Spawn)
extern "C" void Render_PlayerWeaponLoop(intptr_t c, intptr_t o)
{
    // IDA reaches this loop from LABEL_330 for players and monsters alike.
    if (c == 0 || o == 0) return;
    if (*(unsigned char*)c == 0) return;       // active flag

    float Targetj = (float)((rand() % 30 + 70) * 0.0099999998);
    unsigned char v118 = AsObject(o)->CurrentAction;   // CurrentAction
    unsigned char Scalee = AsCharacter(c)->Skill; // anim flag (HashTable result en IDA — usamos byte directo como fallback)

    int v234 = 0;
    do {
        // Anim-state skip: action 62 + frame <= 4 + hand 0 cancela
        if (Scalee == 41) {
            if ((v118 == 62 && !v234 && AsObject(o)->AnimationFrame <= 4.0f)
                || (v118 == 61 && !v234)) {
                goto label_419;
            }
        } else if (v118 == 62 && !v234 && AsObject(o)->AnimationFrame <= 4.0f) {
            goto label_419;
        }

        {
        int v119  = 3 * v234 + 78;
        intptr_t v121  = c + EntityOffset(8 * v119);            // weapon slot ptr (c+624 o c+648)
        short v120 = *(short*)v121;          // weapon Type

        if (v120 == -1 || v120 == 535 || v120 == 543) {
            goto label_419;  // skip empty/bolts/arrows (rendered separately)
        }

        // ── Bone+anim setup ─────────────────────────────────────────────────
        bool went_to_render = false;
        if (v118 == 46 || v118 == 47 || v118 == 48 || v118 == 49) {
            // Greeting/wave anims: bone 0, action[46].PlaySpeed
            *(unsigned char*)(v121 + 5) = 0;
            *(int*)(v121 + 16) = *(int*)((char*)GetPlayerActions() + ModelActionByte(740));
        } else if (v120 != 466) {
            if (v120 == 469) {
                // Special weapon 469: bone 0, 2x action[1].PlaySpeed
                *(unsigned char*)(v121 + 5) = 0;
                float ps = GetPlayerActionPlaySpeed(20);
                *(float*)(v121 + 16) = ps + ps;
            } else if (v120 == 566) {
                // Special weapon 566 (high-tier staff): bone 0, 15x speed
                *(unsigned char*)(v121 + 5) = 0;
                *(float*)(v121 + 16) = GetPlayerActionPlaySpeed(20) * 15.0f;
            } else if (v120 < 400 || v120 >= 432) {
                // Non-sword: bone 0, no anim
                *(unsigned char*)(v121 + 5) = 0;
                *(int*)(v121 + 16) = 0;
                *(int*)(v121 + 8)  = 0;
                *(int*)(v121 + 12) = 0;
            } else {
                // Sword in tier 1 (400-431): bone 0, action[1].PlaySpeed
                *(unsigned char*)(v121 + 5) = 0;
                *(int*)(v121 + 16) = *(int*)((char*)GetPlayerActions() + 20);
            }
            went_to_render = true;
        }
        if (!went_to_render) {
            // v120 == 466 path
            if (v118 >= 0x23u && v118 <= 0x24u) {
                // Specific anim with weapon 466: bone 2, action[35].PlaySpeed
                *(unsigned char*)(v121 + 5) = 2;
                *(int*)(v121 + 16) = *(int*)((char*)GetPlayerActions() + ModelActionByte(564));
            } else {
                // Default for 466: bone 1, action[1].PlaySpeed
                *(unsigned char*)(v121 + 5) = 1;
                *(int*)(v121 + 16) = *(int*)((char*)GetPlayerActions() + 20);
            }
        }


        // ── DIAG: log weapon render attempt for char-select ─────────────────
        if (SceneFlag == 4) {
            int csSlot = (int)(((uintptr_t)c - (uintptr_t)CharactersClient) / CHARACTER_STRIDE);
            if (csSlot >= 0 && csSlot < 5) {
                static DWORD s_lastWP[5][2] = {{0,0},{0,0},{0,0},{0,0},{0,0}};
                DWORD now = Platform::GetTimer().Ticks();
                if (now - s_lastWP[csSlot][v234] > 1000) {
                    s_lastWP[csSlot][v234] = now;
                    char b[256];
                    BYTE linkBone = *(unsigned char*)(v121 + 4);
                    BYTE curAct   = *(unsigned char*)(v121 + 5);
                    float ps      = *(float*)(v121 + 16);
                }
            }
        }

        // ── Main weapon render ──────────────────────────────────────────────
        // Args 7-8 (param_7,param_8) = Level, Option1 (interpretados como
        // Translate/RenderType en nuestro 9-arg port, pero con los fixes
        // previos en RenderLinkObject ahora son Level/Option1 reales).
        // 9th arg ('\0') = Link flag → non-Link path → renderiza al bone.
        RenderLinkObject(0.0f, 0.0f, 0.0f, c, v121,
                     v120,
                     *(unsigned char*)(v121 + 2),
                     *(unsigned char*)(v121 + 3),
                     '\0', '\x01', 0);

        // ── Light color from weapon level (v121+2) ──────────────────────────
        unsigned char v123 = *(unsigned char*)(v121 + 2);
        float Light[3];
        if (v123 < 7) {
            if (v123 < 5) {
                if (v123 < 3) {
                    Light[0] = Targetj * 0.30000001f;
                    Light[1] = Targetj * 0.30000001f;
                } else {
                    Light[0] = Targetj * 0.5f;
                    Light[1] = Targetj * 0.30000001f;
                }
                Light[2] = Light[1];
            } else {
                Light[0] = Targetj * 0.30000001f;
                Light[1] = Light[0];
                Light[2] = Targetj * 0.5f;
            }
        } else {
            Light[0] = Targetj * 0.5f;
            Light[1] = Targetj * 0.40000001f;
            Light[2] = Targetj * 0.30000001f;
        }

        // ── Weapon-specific FX (sólo en world bajo 6 y level != 4) ──────────
        unsigned char v126 = AsCharacter(c)->PK;
        if (SceneFlag == 4 || (v126 < 6 && *(short *)&AsCharacter(c)->Level != 4)) {
            RenderWeaponFX(c, o, v121, Targetj, Light);
        }
        }

    label_419:
        ++v234;
    } while (v234 < 2);
}

// Sin PCH: resolver GL moderno mediante glad.
#undef glTexImage2D
#define glTexImage2D(...) ::ProfileUploadGL::Image2D(glad_glTexImage2D,__VA_ARGS__)
#undef glTexSubImage2D
#define glTexSubImage2D(...) ::ProfileUploadGL::Sub2D(glad_glTexSubImage2D,__VA_ARGS__)
#undef glTexImage3D
#define glTexImage3D(...) ::ProfileUploadGL::Image3D(glad_glTexImage3D,__VA_ARGS__)
#undef glTexSubImage3D
#define glTexSubImage3D(...) ::ProfileUploadGL::Sub3D(glad_glTexSubImage3D,__VA_ARGS__)
#undef glBufferData
#define glBufferData(...) ::ProfileUploadGL::BufferData(glad_glBufferData,__VA_ARGS__)
#undef glBufferSubData
#define glBufferSubData(...) ::ProfileUploadGL::BufferSubData(glad_glBufferSubData,__VA_ARGS__)


extern "C" void DbgLogPublic(const char*);
namespace Skinning::GL {
namespace pc_m10_1 {
// La pose (paleta, escalas, luz) es común a los backends: Skinning::Pose.
using Pose::BoneOf;using Pose::XyzOf;using Pose::VertexStride;using Pose::NormalStride;
unsigned long long uploaded=0;
std::size_t paletteCapacity=0,paletteUsed=0;
GLint paletteBase=0,paletteBaseLocation=0;
GLuint program=0,array=0,buffer=0,boneBuffer=0,boneTexture=0;
bool failed=false,layoutReady=false,paletteBound=false,uniformsReady=false;
GLint savedTextureBuffer=0,savedTexture=0,lastLight=-1;
float lastScales[2]{},lastOrigin[3]{},lastDirection[3]{},lastCoefficients[3]{},lastBodyLight[3]{},lastOffset[2]{};
void RestorePalette() {
    GLint active;glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
    glActiveTexture(GL_TEXTURE1);RenderProfileGL::ObserveTexture(GL_TEXTURE_BUFFER,savedTexture);glBindTexture(GL_TEXTURE_BUFFER,savedTexture);
    glBindBuffer(GL_TEXTURE_BUFFER,savedTextureBuffer);glActiveTexture(active);paletteBound=false;
}
void SetVector(GLint location,const float* value,float* previous) {
    if(!uniformsReady || std::memcmp(value,previous,3*sizeof(float))) {
        glUniform3fv(location,1,value);std::copy(value,value+3,previous);
    }
}
GLint paletteLocation,scalesLocation,originLocation,directionLocation,coefficientsLocation,bodyLightLocation,lightLocation,offsetLocation,shadowLocation,shadowOriginLocation;
int lastShadow=-1;float lastShadowOrigin[3]{};
struct Vertex { BufferedDraw::Vertex attributes;float normal[4];float bone; };
std::vector<Vertex> vertices;
// DESVIACION: uvOffset suma el desplazamiento de textura de la malla en el
// shader; la ruta que arma los vértices en CPU ya lo trae aplicado y envía 0.
const char* shaderSource=R"GLSL(layout(location=0) in vec3 aPosition;
layout(location=1) in vec4 aColor;
layout(location=2) in vec4 aUV;
layout(location=6) in vec4 rawNormal;
layout(location=7) in float vertexBone;
uniform samplerBuffer palette;
uniform int paletteBase;
uniform vec2 scales;
uniform vec3 origin;
uniform vec3 direction;
uniform vec3 coefficients;
uniform vec3 bodyLight;
uniform bool useLight;
uniform vec2 uvOffset;
uniform bool shadowMode;
uniform vec3 shadowOrigin;
vec3 rotateBone(vec3 p,int b) {
    int r=paletteBase+b*3;
    return vec3(dot(texelFetch(palette,r).xyz,p),dot(texelFetch(palette,r+1).xyz,p),dot(texelFetch(palette,r+2).xyz,p));
}
void main() {
    int b=paletteBase+int(vertexBone)*3;
    vec3 p=rotateBone(aPosition,int(vertexBone))*scales.x;
    p+=vec3(texelFetch(palette,b).w,texelFetch(palette,b+1).w,texelFetch(palette,b+2).w);
    p=p*scales.y+origin;
    if(shadowMode) {
        vec3 l=p-shadowOrigin;
        p=vec3(l.x+(l.x+2000.0)*l.z/(l.z-4000.0)+shadowOrigin.x,l.y+shadowOrigin.y,shadowOrigin.z+5.0);
    }
    vec4 position=vec4(p,1);
    gl_Position=uModelViewProjection*position;
    vec4 color=aColor;
    if(useLight) {
        vec3 normal=rotateBone(rawNormal.xyz,int(rawNormal.w));
        float light=max((direction.y*normal.y+direction.x*normal.x+direction.z*normal.z)*coefficients.x+coefficients.y,coefficients.z);
        color.rgb=light*bodyLight;
    }
    vColor=clamp(color,0.0,1.0);
    vUV=uTextureMatrix*(aUV+vec4(uvOffset,0,0));
    // El cliente no activa planos de recorte de usuario (issue #240).
    vFogDistance=abs((uModelView*position).z);
}
)GLSL";
GLuint uniformProgram=0;
std::map<GLuint,std::array<GLint,11>> uniformLocations;
void SelectUniforms(GLuint next){
    if(uniformProgram==next)return;uniformProgram=next;uniformsReady=false;lastLight=-1;lastShadow=-1;
    auto found=uniformLocations.find(next);
    if(found==uniformLocations.end()){
        const char* names[]{"paletteBase","palette","scales","origin","direction","coefficients","bodyLight","useLight","uvOffset","shadowMode","shadowOrigin"};
        std::array<GLint,11> locations{};for(int i=0;i<11;++i)locations[i]=glGetUniformLocation(next,names[i]);
        found=uniformLocations.emplace(next,locations).first;
    }
    const auto& p=found->second;paletteBaseLocation=p[0];paletteLocation=p[1];scalesLocation=p[2];originLocation=p[3];directionLocation=p[4];coefficientsLocation=p[5];bodyLightLocation=p[6];lightLocation=p[7];offsetLocation=p[8];shadowLocation=p[9];shadowOriginLocation=p[10];
}
bool Initialize() {
    if(program) return true;
    if(failed) return false;
    program=FragmentPipelineGL::Create(shaderSource);
    if(!program) { failed=true;return false; }
    glGenVertexArrays(1,&array);glGenBuffers(1,&buffer);glGenBuffers(1,&boneBuffer);glGenTextures(1,&boneTexture);
    SelectUniforms(program);
    return true;
}
// Enlaza la paleta y sube la pose actual si todavía no está en la GPU.
bool UploadPalette() {
    if(!paletteBound) {
        GLint active;glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
        glGetIntegerv(GL_TEXTURE_BUFFER,&savedTextureBuffer);
        glActiveTexture(GL_TEXTURE1);glGetIntegerv(GL_TEXTURE_BINDING_BUFFER,&savedTexture);
        RenderProfileGL::ObserveTexture(GL_TEXTURE_BUFFER,boneTexture);glBindTexture(GL_TEXTURE_BUFFER,boneTexture);glBindBuffer(GL_TEXTURE_BUFFER,boneBuffer);
        if(!layoutReady) glTexBuffer(GL_TEXTURE_BUFFER,GL_RGBA32F,boneBuffer);
        glActiveTexture(active);paletteBound=true;BufferedDraw::SetExitHook(RestorePalette);
    }
    if(uploaded!=Pose::Revision()) {
        const auto& palette=Pose::Palette();
        const auto bytes=palette.size()*sizeof(float);
        // DESVIACION: regiones nuevas sin sobrescribir matrices que la GPU
        // aún usa; huérfanar el almacenamiento al agotar el bloque.
        if(bytes>paletteCapacity || paletteUsed+bytes>paletteCapacity) {
            paletteCapacity=std::max(bytes,std::size_t(65536));paletteUsed=0;
            glBufferData(GL_TEXTURE_BUFFER,paletteCapacity,nullptr,GL_STREAM_DRAW);
        }
        void* destination=glMapBufferRange(GL_TEXTURE_BUFFER,paletteUsed,bytes,
            GL_MAP_WRITE_BIT|GL_MAP_UNSYNCHRONIZED_BIT|GL_MAP_INVALIDATE_RANGE_BIT);
        if(!destination) return false;
        std::memcpy(destination,palette.data(),bytes);
        RenderProfile::BufferUpload(bytes); // También contar el tramo escrito por mapeo.
        if(!glUnmapBuffer(GL_TEXTURE_BUFFER)) return false;
        paletteBase=static_cast<GLint>(paletteUsed/(4*sizeof(float)));
        paletteUsed+=bytes;uploaded=Pose::Revision();
    }
    return true;
}
void SetUniforms(bool gpuLight,const float* bodyLight,const float* offset,const float* shadowOrigin=nullptr) {
    const bool shadow=shadowOrigin!=nullptr;
    if(lastShadow!=int(shadow)) { glUniform1i(shadowLocation,shadow?1:0);lastShadow=int(shadow); }
    if(shadow && (!uniformsReady || std::memcmp(lastShadowOrigin,shadowOrigin,sizeof(lastShadowOrigin)))) {
        glUniform3fv(shadowOriginLocation,1,shadowOrigin);std::copy(shadowOrigin,shadowOrigin+3,lastShadowOrigin);
    }
    if(!uniformsReady) glUniform1i(paletteLocation,1);
    glUniform1i(paletteBaseLocation,paletteBase);
    const float scales[2]{Pose::RotationScale(),Pose::BodyScale()};
    if(!uniformsReady || std::memcmp(lastScales,scales,sizeof(scales))) {
        glUniform2f(scalesLocation,scales[0],scales[1]);std::copy(scales,scales+2,lastScales);
    }
    SetVector(originLocation,Pose::Origin(),lastOrigin);SetVector(directionLocation,Pose::Direction(),lastDirection);
    SetVector(coefficientsLocation,Pose::Coefficients(),lastCoefficients);SetVector(bodyLightLocation,bodyLight,lastBodyLight);
    if(lastLight!=int(gpuLight)) { glUniform1i(lightLocation,gpuLight?1:0);lastLight=int(gpuLight); }
    if(!uniformsReady || std::memcmp(lastOffset,offset,sizeof(lastOffset))) {
        glUniform2f(offsetLocation,offset[0],offset[1]);std::copy(offset,offset+2,lastOffset);
    }
    uniformsReady=true;
}
}
using namespace pc_m10_1;
bool Draw(const void* model,const void* key,unsigned elements,const BufferedDraw::Vertex* attributes,
    const int* positions,const int* normals,std::size_t count,std::size_t indices,
    const float* world,int positionCount,const float* colors,bool lit,const float* bodyLight) {
    const Pose::Mesh* found=Pose::Find(model,key,world,positionCount);
    if(!found) return false;
    const auto& m=*found;
    const auto& palette=Pose::Palette();
    bool gpuLight=lit;
    vertices.resize(count);
    for(std::size_t i=0;i<count;++i) {
        if(positions[i]<0 || positions[i]>=positionCount) return false;
        const int bone=BoneOf(m.vertices,VertexStride,positions[i]);
        if(bone<0 || std::size_t(bone)*12>=palette.size()) return false;
        const float* xyz=XyzOf(m.vertices,VertexStride,positions[i]);
        auto& v=vertices[i];v.attributes=attributes[i];std::copy(xyz,xyz+3,v.attributes.position);v.bone=float(bone);
        std::fill(v.normal,v.normal+4,0.f);
        if(lit) {
            if(normals[i]<0 || normals[i]>=m.normalCount) return false;
            const int normalBone=BoneOf(m.normals,NormalStride,normals[i]);
            if(normalBone<0 || std::size_t(normalBone)*12>=palette.size()) return false;
            const float* n=XyzOf(m.normals,NormalStride,normals[i]);
            std::copy(n,n+3,v.normal);v.normal[3]=float(normalBone);
            for(int k=0;k<3;++k) if(colors[normals[i]*3+k]!=m.lighting[normals[i]]*bodyLight[k]) gpuLight=false;
        }
    }
    BufferedDraw::Flush();if(!Initialize()) return false;
    if(!UploadPalette()) return false;
    BufferedDraw::Activate(program,array,buffer);FragmentPipelineGL::Apply(program);
    SelectUniforms(program);
    const float noOffset[2]{};
    SetUniforms(gpuLight,bodyLight,noOffset);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,elements);
    glBufferData(GL_ARRAY_BUFFER,vertices.size()*sizeof(Vertex),vertices.data(),GL_STREAM_DRAW);
    if(!layoutReady) {
        glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),(void*)offsetof(Vertex,attributes.position));
        glEnableVertexAttribArray(1);glVertexAttribPointer(1,4,GL_FLOAT,GL_FALSE,sizeof(Vertex),(void*)offsetof(Vertex,attributes.color));
        glEnableVertexAttribArray(2);glVertexAttribPointer(2,4,GL_FLOAT,GL_FALSE,sizeof(Vertex),(void*)offsetof(Vertex,attributes.uv));
        glEnableVertexAttribArray(6);glVertexAttribPointer(6,4,GL_FLOAT,GL_FALSE,sizeof(Vertex),(void*)offsetof(Vertex,normal));
        glEnableVertexAttribArray(7);glVertexAttribPointer(7,1,GL_FLOAT,GL_FALSE,sizeof(Vertex),(void*)offsetof(Vertex,bone));
        layoutReady=true;
    }
    RenderProfile::Draw(indices);
    glDrawElements(GL_TRIANGLES,static_cast<GLsizei>(indices),GL_UNSIGNED_INT,nullptr);

    // DrawElements deja indefinidos los atributos actuales; el caller fija
    // exactamente los de la última esquina, incluso en caras incompletas.
    return true;
}
void ResidentLayout(unsigned residentBuffer) {
    // El color siempre es constante por envío (atributo 1 deshabilitado).
    glBindBuffer(GL_ARRAY_BUFFER,residentBuffer);
    glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(StaticVertex),(void*)offsetof(StaticVertex,position));
    glDisableVertexAttribArray(1);
    glVertexAttribPointer(2,2,GL_FLOAT,GL_FALSE,sizeof(StaticVertex),(void*)offsetof(StaticVertex,uv));
    glEnableVertexAttribArray(6);glVertexAttribPointer(6,4,GL_FLOAT,GL_FALSE,sizeof(StaticVertex),(void*)offsetof(StaticVertex,normal));
    glEnableVertexAttribArray(7);glVertexAttribPointer(7,1,GL_FLOAT,GL_FALSE,sizeof(StaticVertex),(void*)offsetof(StaticVertex,bone));
}
bool DrawResident(const ResidentDraw& d) {
    const Pose::Mesh* found=Pose::Find(d.model,d.key,d.world,d.positionCount);
    if(!found) return false;
    if(d.maxBone<0 || std::size_t(d.maxBone)*12>=Pose::Palette().size()) return false;
    if(d.lit && !Pose::LightMatches(*found,d.colors,d.normalCount,d.bodyLight)) return false;
    BufferedDraw::Flush();if(!Initialize()) return false;
    if(!UploadPalette()) return false;
    BufferedDraw::Activate(program,d.array,0);FragmentPipelineGL::Apply(program);
    SelectUniforms(program);
    const float offset[2]{d.uOffset,d.vOffset};
    SetUniforms(d.lit,d.bodyLight,offset,d.shadow?d.shadowOrigin:nullptr);
    // UV por vértice sólo si la malla se texturiza; si no, el valor actual
    // capturado, como la ruta CPU. El estado de los arrays queda en el VAO.
    if(d.textured) glEnableVertexAttribArray(2);
    else { glDisableVertexAttribArray(2);glVertexAttrib4fv(2,d.uv); }
    glVertexAttrib4fv(1,d.color);
    RenderProfile::Draw(d.indices);
    glDrawElements(GL_TRIANGLES,static_cast<GLsizei>(d.indices),GL_UNSIGNED_INT,nullptr);
    return true;
}
void Release() {
    BufferedDraw::Suspend();
    if(array) glDeleteVertexArrays(1,&array);if(buffer) glDeleteBuffers(1,&buffer);
    if(boneBuffer) glDeleteBuffers(1,&boneBuffer);if(boneTexture) glDeleteTextures(1,&boneTexture);
    if(program) FragmentPipelineGL::Release(program);
    uniformLocations.clear();uniformProgram=0;lastShadow=-1;program=array=buffer=boneBuffer=boneTexture=0;failed=false;layoutReady=false;uniformsReady=false;lastLight=-1;uploaded=0;paletteCapacity=paletteUsed=0;
    vertices.clear();
}
}

// Render_SpriteHelpers.cpp
//
// Blend aditivo y helpers de dibujo de sprites/atlas de dígitos. Los
// comentarios de cada función conservan la procedencia IDA.

// EnableAlphaBlend2 @ 0x00511810 (~28 lines) — OpenGL additive blending
void __stdcall GL_SetBlendInvSrcColor(void) {
    if(Materials::Select(Materials::Preset::InverseAdd))return;
    // 0x00511810 — factores reales: ONE_MINUS_SRC_COLOR, ONE.
    // Cache de estado real (IDA): BlendModeCache (AlphaBlendType), AlphaTestEnableCache
    // (AlphaTestEnable), Texture2DEnableCache (TextureEnable). Ojo: CheckInventoryPtr/164/168
    // son CheckInventory + punteros ITEM vecinos, NO estado GL.
    if (BlendModeCache != 5) {           // AlphaBlendType
        BlendModeCache = 5;
        Gfx::Enable(Gfx::Cap::Blend);              // GL_BLEND
        Gfx::BlendFunc(Gfx::Factor::OneMinusSrcColor, Gfx::Factor::One);        // GL_ONE_MINUS_DST_COLOR, GL_ONE
    }
    GL_DisableCullFace();                    // DisableCullFace
    GL_DisableDepthWrites();                    // DisableDepthMask
    if (AlphaTestEnableCache) {                // AlphaTestEnable
        AlphaTestEnableCache = 0;
        Gfx::Disable(Gfx::Cap::AlphaTest);             // GL_ALPHA_TEST
    }
    if (!Texture2DEnableCache) {               // TextureEnable
        Texture2DEnableCache = 1;
        Gfx::Enable(Gfx::Cap::Texture2D);              // GL_TEXTURE_2D
    }
    if (FogEnable) {
        Gfx::Enable(Gfx::Cap::Fog);              // GL_FOG
    }
}

// RenderSpriteUV @ 0x00511FB0 (~67 lines) — renders textured billboard quad with custom UVs
void __cdecl RenderSpriteUV(int Texture, float Position[3], float Width, float Height, float (*UV)[2], float Light[3][4], float Alpha) {
    // 0x00511FB0 — Render textured billboard quad with custom UVs.
    // Binds texture, transforms Position through CameraMatrix (CameraMatrix),
    // then draws GL_QUADS with 4 vertices: color from Light[][4] + Alpha, texcoord from UV[][2],
    // vertex position offset from transformed Position.
    //
    // Light[3][4]: 4 vertices, each with 3 color channels. Alpha is the 4th color component.
    // UV: pointer to 4 pairs of (u,v) texture coordinates.
    // Width/Height: used as pointers to vertex position data (Ghidra reinterprets float params
    // as pointers due to the calling convention; in practice they point to per-vertex data).
    //
    // NOTE: Ghidra shows phantom registers and reinterprets Width/Height as pointers.
    // The actual binary passes per-vertex position/UV/color arrays after the initial params.
    // This implementation follows the Ghidra decompilation structure.

    GL_BindTextureSlot(Texture);  // GL_BindTextureSlot

    // VectorTransform: transform Position by CameraMatrix (4x3 matrix at CameraMatrix)
    float transformed[3];
    float* camMat = (float*)&CameraMatrix;
    // VectorTransform(in, matrix, out) — 3x4 matrix multiply
    transformed[0] = Position[0] * camMat[0] + Position[1] * camMat[1] + Position[2] * camMat[2] + camMat[3];
    transformed[1] = Position[0] * camMat[4] + Position[1] * camMat[5] + Position[2] * camMat[6] + camMat[7];
    transformed[2] = Position[0] * camMat[8] + Position[1] * camMat[9] + Position[2] * camMat[10] + camMat[11];

    BufferedDraw::Begin(BufferedDraw::Primitive::Quads);  // GL_QUADS

    // Ghidra decompile iterates 4 vertices. Per-vertex data:
    //   Color: Light[vertex][0..2] + Alpha
    //   TexCoord: UV[vertex][0..1]
    //   Vertex: transformed position (offset per vertex from transformed[])
    // Due to Ghidra reinterpreting Width/Height as data pointers and phantom regs,
    // the exact per-vertex offset layout is from the caller's stack.
    // Standard billboard quad: 4 corners offset by +/-Width, +/-Height from center.

    float* pColor = (float*)&Light[0][0];
    float* pUV = (float*)UV;
    float halfW = Width * 0.5f;
    float halfH = Height * 0.5f;

    // Vertex offsets for a billboard quad (CW: TL, TR, BR, BL)
    float offsets[4][2] = {
        { -halfW, -halfH },
        {  halfW, -halfH },
        {  halfW,  halfH },
        { -halfW,  halfH }
    };

    for (int i = 0; i < 4; i++) {
        BufferedDraw::Color4f(pColor[i * 3 + 0], pColor[i * 3 + 1], pColor[i * 3 + 2], Alpha);
        BufferedDraw::TexCoord2f(pUV[i * 2 + 0], pUV[i * 2 + 1]);
        float vtx[3] = {
            transformed[0] + offsets[i][0],
            transformed[1] + offsets[i][1],
            transformed[2]
        };
        BufferedDraw::Vertex3fv(vtx);
    }

    BufferedDraw::End();
}

// RenderNumber2D vive en Render/HUD_Pass2.cpp.

// Render_WorldHelpers.cpp
//
// This module owns the world-render
// helpers called from Render_Scene3D and adjacent render passes.
//
// IDA provenance is intentionally retained at every entry point as
// `FUN_XXXXXXXX @ 0xXXXXXXXX`.  Functions are not renamed until their
// contracts are confirmed against the 0.97k binary; do not use 5.2 code to
// infer behaviour.


extern void __cdecl operator_delete(void* ptr);

#ifndef qmemcpy
#define qmemcpy(dst,src,sz) memcpy((dst),(src),(size_t)(sz))
#endif
#ifndef delete__
#define delete__(p) operator_delete((unsigned char*)(p))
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

// ── In-game render helpers (declared in functions.h, called from Render_Scene3D) ──
// RenderBoids @ 0x00500AA0 — RenderBoids
// Port FIEL del IDA: itera RenderPoolA pool stride 444B (40 entries).
// Decoración de fauna/efectos del mapa: birds, fish, butterflies, magic gates.
//
// Pool layout (per IDA): cada entry = 111 floats = 444 bytes.
// v0 inicia en `(float*)RenderPoolA` y avanza 111 floats por iter, hasta unk_83A0378.
// Offsets relevantes (relativos a v0):
//   *((WORD*)v0 - 179)     type code (offset -358 from v0)
//   *((BYTE*)v0 - 360)     active flag
//   v0[-86..-84]            world pos x/y/z
//   v0[-83..-81]            pos2
//   v0[-81]                 angle Y (+360 mod adjust)
//   v0[-90..]               entity start
//   v0[+0]                  scale
//   v0[+48..50]             color RGB
// Externs ya en functions.h: TestFrustrum2D, Entity_PrepareRender, Particle_Spawn,
// RequestTerrainHeight, BMD_TransformPosition, PartObjectColor, BMD__RenderBodyShadow

void __cdecl RenderBoids(void)
{
    // IDA RenderBoids (0x00500AA0) arranca con `v0 = (float *)dword_839BE18` y
    // recorre `v0 += 111` hasta `&unk_83A0378`, o sea 40 slots de 444 bytes
    // anclados en +0x168 del slot: `v0 - 90` floats = la base del slot,
    // `*((BYTE*)v0 - 360)` = el flag de activo y `*((WORD*)v0 - 179)` = el tipo.
    // Ese 0x0839BE18 NO es un puntero suelto: es el campo +0x168 del slot 0 de
    // `g_WeatherSlotPool` (base 0x0839BCB0; 0x839BE18 - 0x839BCB0 = 0x168).
    // Atlans e Icarus son los dos mundos donde `Weather_Update` spawnea estas
    // criaturas (el DLL de inyeccion NOPea esas dos ramas en 0x00501292 con el
    // comentario "Fix Atlans and Icarus Goldens Overflow").
    if (!ModelsBase) return;

    // El bound de IDA es `< &unk_83A0378` = 40 slots; lo expresamos como un
    // contador para no construir un puntero fuera del array.
    float* v0 = (float*)&g_WeatherSlotPool[0x168];
    for (int __slot = 0; __slot < 40; ++__slot) {
        WORD entType = *((WORD*)v0 - 179);
        // Pre-tick: angle adjust (+90° rotation per frame for non-266)
        if (entType != 266) {
            v0[-81] = v0[-81] + 90.0f;
        }

        // Active flag
        if (*((BYTE*)v0 - 360)) {
            float xf = v0[-86] * 0.01f;
            float yf = v0[-85] * 0.01f;
            char vis = (char)TestFrustrum2D(xf, yf, -20.0f);

            if (vis) {
                if (entType == 266) {
                    // Skip pre-tick reverse + Entity_PrepareRender for type 266 (gate effect).
                    goto next_iter;
                }

                // Standard render path
                Entity_PrepareRender((unsigned char*)(v0 - 90), 1, 0, 0);

                // Tipo 301 con SubType 1: el DRAGON DORADO de las invasiones.
                //
                // Los boids 301 son los dragones decorativos que sobrevuelan
                // Lorencia/Devias/Noria para anunciar el evento.  El campo
                // +4 (SubType) decide la variante: 0 = rojo comun, 1 = dorado.
                //
                // IDA RenderBoids (0x500AA0 L44-53) lo dibuja con DOS pases de
                // RenderPartObjectBodyColor -- flags 72 (0x48) y 68 (0x44) --
                // que es el mismo mecanismo con el que RenderCharacter tinta a
                // los monstruos Golden (78..83):
                //
                //   RenderPartObjectBodyColor(Models + 56588, o, 301, *v0, 72, 1.0, -1);
                //   RenderPartObjectBodyColor(Models + 188*type, o, type, *v0, 68, 1.0, -1);
                //
                // (56588 = 188 * 301, o sea el modelo del dragon.)
                if (entType == 301 && *((int*)v0 - 89) == 1) {
                    void* mdl301 = (void*)((uintptr_t)ModelsBase + BMD_STRIDE * 301);
                    void* mdlEnt = (void*)((uintptr_t)ModelsBase + BMD_STRIDE * entType);
                    RenderPartObjectBodyColor(mdl301, reinterpret_cast<uintptr_t>(v0 - 90),
                                              301, AsObject(v0 - 90)->Alpha, 0x48, 1.0f, -1);
                    RenderPartObjectBodyColor(mdlEnt, reinterpret_cast<uintptr_t>(v0 - 90),
                                              entType, AsObject(v0 - 90)->Alpha, 0x44, 1.0f, -1);
                }

                // TODO(pendiente): IDA L55-72 tiene ademas, gateado por
                // `EnableEvent && type == 301`, el aliento del dragon durante
                // el evento -- CreateSprite(1191) rojo + Particle_Spawn(1195)
                // sobre el hueso flt_6970CAC (= g_BoneScratch + 0x210).  Falta
                // entero.  No se porta aca porque necesita un macro de hueso
                // que no existe y la firma real de Particle_Spawn (en este
                // arbol esta aliaseada como Effect_DrawRing), y este archivo ya
                // tuvo dos crashes por pasarle a TransformPosition una matriz
                // nula (ver los casos 175 y 184 de mas abajo).

                // Sprites de fauna publicados durante SIM.

                // World != 10: render shadow on terrain.
                if (gMapManager.GetCurrentMap() != 10) {
                    BYTE* model = (BYTE*)((uintptr_t)ModelsBase + BMD_STRIDE * entType);
                    // DESVIACION R4k: habilitar mezcla sin cambiar sus factores,
                    // y recuperar activación/caché al salir de esta sombra.
                    const Materials::InheritedBlendScope shadowBlend;
                    if(!shadowBlend){
                        Gfx::Enable(Gfx::Cap::Blend);
                        BlendModeCache = 1;   // referencia: no describe los factores reales
                    }
                    BufferedDraw::Color4f(0.0f, 0.0f, 0.0f, 0.2f);
                    float wx = v0[-86];
                    float wy = v0[-85];
                    float wz = RequestTerrainHeight(wx, wy);
                    *(float*)&((BMD*)(uintptr_t)(model))->BodyOrigin[0] = wx;
                    *(float*)&((BMD*)(uintptr_t)(model))->BodyOrigin[1] = wy;
                    *(float*)&((BMD*)(uintptr_t)(model))->BodyOrigin[2] = wz;
                    BMD__RenderBodyShadow(model, -1, -1);
                    // El color negro tambien se filtraba al resto del frame.
                    BufferedDraw::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
                }
            }
        }

        // Post-tick: undo angle adjust for non-266
        if (entType != 266) {
            v0[-81] = v0[-81] - 90.0f;
        }
    next_iter:
        v0 += OBJECT_STRIDE / 4;
    }
}

// Entity_Render @ 0x005038E0 — Entity_Render. Port FIEL del IDA.
// Itera Items[] pool (GroundItemPool, 1000 entries × 516 bytes), per-entry:
//   1. Frustum-cull con sub_4F9590 (=Frustum_TestSphere) radio 400.
//   2. Resolve model slot por type (special handling 624..783, 860).
//   3. BMD_Animation con bone matrix.
//   4. RequestTerrainLight + offset by entity color.
//   5. Special bombs (type 863): scatter pattern con N copies.
//   6. RenderPartObject en posición.
//   7. Projection a screen → save sx/sy en entity[+0xB8/+0xBA].
// RandomTable (0x055C9E58) la siembra WinMain con `rand() % 360`; la usa el
// montón de monedas del tipo 863 (Zen) para repartirlas en círculo.

void __cdecl Entity_Render(void)
{
    int v14 = 1, v15 = 0, v16 = 0;
    BYTE* Items = (BYTE*)GroundItemPool;
    BYTE* end   = Items + 1000 * GROUND_ITEM_STRIDE;
    BYTE* v0    = Items + 333;

    while (v0 < end) {
        BYTE* v1 = v0 - 261;
        if (*v1) {
            // Frustum cull radio 400 alrededor de entity pos (v0-245 = pos vec3).
            float* v2 = (float*)(v0 - 245);
            char vis = (char)Frustum_TestSphere(v2, 400.0f);
            AsObject(v1)->Visible = vis;
            if (vis) {
                short type = *(short*)(v0 - 259);
                int v5 = type;
                if (type < 624 || type >= 784) {
                    if (type == 860) {
                        int variant = (*(int*)(v0 - 325) >> 3) & 0xF;
                        if (variant == 0)      v5 = 947;
                        else if (variant == 2) v5 = 948;
                    }
                } else {
                    v5 = 390;  // player class fallback
                }
                if (v5 < 0 || v5 >= 1200) goto next_entry;

                BYTE* model = (BYTE*)((uintptr_t)ModelsBase + (uintptr_t)v5 * BMD_STRIDE);
                AsModel(model)->CurrentAction = 0;
                AsModel(model)->Skin = (char)((*(BYTE*)&((CHARACTER*)(uintptr_t)(Hero))->Class) & 7);
                AsModel(model)->CurrentAction = AsObject(v1)->CurrentAction;
                *(float*)&((BMD*)(uintptr_t)(model))->BodyOrigin[0] = *v2;
                *(DWORD*)&((BMD*)(uintptr_t)(model))->BodyOrigin[1] = *(DWORD*)(v0 - 241);
                *(DWORD*)&((BMD*)(uintptr_t)(model))->BodyOrigin[2] = *(DWORD*)(v0 - 237);

                Entity_SetGravity(type, model);

                // BMD_Animation
                float angles_in[3]  = { *(float*)(v0 - 233), *(float*)(v0 - 229), *(float*)(v0 - 225) };
                float headA[3]      = { *(float*)(v0 - 221), *(float*)(v0 - 217), *(float*)(v0 - 213) };
                // AnimationFrame / PriorFrame: IDA los toma en v0+3 y v0+7 —
                // offsets de BYTE (disasm 0x5039E9/0x5039ED: `mov ecx,[esi+7]`,
                // `mov edx,[esi+3]`), no de float.
                BMD_Animation(model, reinterpret_cast<float*>(&BoneScratchRoot),
                             AsObject(v1)->AnimationFrame, *(unsigned int*)&AsObject(v1)->PriorAnimationFrame,
                             AsObject(v1)->PriorAction, (unsigned int*)angles_in, headA, 0, 0);

                // Compute lighting from terrain + entity color offset.
                float Light[3];
                RequestTerrainLight(*v2, *(float*)(v0 - 241), Light);
                Light[0] += *(float*)(v0 - 29);
                Light[1] += *(float*)(v0 - 25);
                Light[2] += *(float*)(v0 - 21);

                // Type 863: scatter explosion with multiple copies.
                if (type == 863) {
                    float sx_orig = *v2;
                    float sy_orig = *(float*)(v0 - 241);
                    float sz_orig = *(float*)(v0 - 237);
                    int   pts     = (int)sqrt((double)*(int*)(v0 - 325)) / 2;
                    if (pts < 3)  pts = 3;
                    if (pts > 80) pts = 80;
                    int v9 = 1, v10 = v14;
                    while (v9 < pts) {
                        float angles_r[3] = {0.0f, 0.0f,
                            (float)(RandomTable[v10 % 100] % 360)};
                        float in1[3] = {
                            (float)(RandomTable[(v9 + v16) % 100] % (pts + 20)),
                            0.0f, 0.0f
                        };
                        float in2[3][4];
                        AngleMatrix(angles_r, in2);
                        float out[3];
                        Vector_Rotate(in1, (float*)in2, out);
                        *(float*)(v0 - 245) = out[0] + sx_orig;
                        *(float*)(v0 - 241) = out[1] + sy_orig;
                        *(float*)(v0 - 237) = out[2] + sz_orig;
                        // Alpha: IDA `*(float *)(v0 + 99)` — offset de BYTE
                        // (disasm 0x503B4C: `mov eax, [esi+63h]`), o sea Items+432,
                        // el mismo campo que usa el draw principal (v1 + 360).
                        RenderPartObject((intptr_t)v1, type, 0, Light, AsObject(v1)->Alpha,
                                     *(DWORD*)(v0 - 325), *(v0 - 302),
                                     1, 1, 1, 0, 2);
                        ++v9; ++v10;
                    }
                    *(float*)(v1 + 16) = sx_orig;
                    *(float*)(v1 + 20) = sy_orig;
                    *(float*)(v1 + 24) = sz_orig;
                }

                float v20 = *(float*)(v1 + 16);
                float v21 = *(float*)(v1 + 20);
                float v22 = *(float*)(v1 + 24);

                if (gMapManager.GetCurrentMap() == 10) {  // World 10 (Icarus) — bamboleo
                    // IDA: sin((v15 + WorldTime) * flt_5528E0) * flt_552488 + z
                    *(float*)(v1 + 24) = (float)(sin(((double)v15 + (double)WorldTime)
                                                     * (double)ZBobFreq)
                                                 * (double)10.0f + v22);
                }

                // IDA (L161-163) pasa `*((short*)v1 + 1)` = v1+2 = el TYPE del entity
                // (= model del item, ej 662) a RenderPartObject.
                RenderPartObject((intptr_t)v1, *(short*)(v1 + 2), 0, Light,
                             *(float*)&((OBJECT*)(uintptr_t)(v1))->Alpha,
                             *(DWORD*)(v0 - 325), *(v0 - 302),
                             1, 1, 1, 0, 2);

                *(float*)(v1 + 24) = v22;
                *(float*)(v1 + 16) = v20;
                *(float*)(v1 + 20) = v21;

                // Proyectar la posición del item a pantalla y guardarla en v1+92/94
                // (= word idx 46/47, IDA Entity_Render L182-183). RenderItemName lee esa pos
                // en o+0x5c/0x5e (= base+164/166 = v1+92/94) para dibujar el nombre SOBRE el
                // item.
                {
                    float scr[3];
                    scr[0] = v20;                              // world X
                    scr[1] = v21;                              // world Y
                    scr[2] = v22 + 30.0f;              // world Z + name-tag offset
                    int sx = 0, sy = 0;
                    extern void __cdecl Camera_ProjectWorldToScreen(float*, int*, int*);
                    Camera_ProjectWorldToScreen(scr, &sx, &sy);
                    *(short*)(v1 + 92) = (short)sx;
                    *(short*)(v1 + 94) = (short)sy;
                }
                (void)v20; (void)v21; (void)v22;
            }
        }
    next_entry:
        v0  += GROUND_ITEM_STRIDE;
        ++v16;
        v14 += 20;
        v15 += 1237;
    }
}

// FUN_00473710 @ 0x00473710 — render de joints.
// IDA ancla cada joint en &LifeTime (unk_7B27B08) y lee el resto con índices
// negativos; acá se usan los campos de JOINT.
//
// Per entry, render trail con:
//   - EnableAlphaBlend (o Minus para types específicos)
//   - BindTexture(type), excepto type 266 (subtype lookup → 1253/1277/1278)
//   - Loop por segment con UV scrolling animado por WorldTime
//   - GL_QUADS por segment con interpolación entre vertices vecinos
// GL_SetBlendSrcOver/790/600/480 — declared en functions.h, sin extern "C" duplicate.

// IDA: ItemDrop_Render (0x00473710)
void __cdecl ItemDrop_Render(void)
{
    // DESVIACION (DLL Antilag, ret en 0x00473710): sin joints de skills.
    if (gUserSettings.GetAntilag(ANTILAG_SKILLS)) return;
    JOINT* joints = AsJoint(JointPoolBase);
    const int kEntries = (int)(sizeof(JointPoolBase) / sizeof(JOINT));   // kJointPoolSize

    for (int eIdx = 0; eIdx < kEntries; ++eIdx) {
        JOINT* j = &joints[eIdx];
        if (!j->Live) continue;

        int type = j->Type;
        // Decide blend mode per type/subtype.
        bool useMinus = (type == 1253 || type == 1250);
        if (type == 1253) {
            int sub = j->SubType;
            if (sub == 2 || sub == 3 || sub == 4 || sub == 5) useMinus = false;
        }
        if (type == 1250) {
            if (j->SubType != 4) useMinus = false;
        }
        // IDA: la rama else llama `EnableAlphaBlend()` = **0x00511710 =
        // GL_SetBlendAdditive** (blend tipo 3), NO GL_SetBlendSrcOver: con alpha
        // normal los téxeles OSCUROS de la textura de glow se pintan negros y opacos.
        // `EnableAlphaBlendMinus()` = 0x00511790.
        if (useMinus) GL_SetBlendSrcAlpha(); else GL_SetBlendAdditive();

        // Textura y color por tipo (IDA L60-113).  Para el 266 los subtipos
        // 0/1/2 escalan el color por la vida (clamp 20); el 3 no escala; el
        // resto no bindea ni setea color.
        if (type == 266) {
            int sub = j->SubType;
            int texId = 0;
            if (sub == 0 || sub == 4)      texId = 1277;
            else if (sub == 1 || sub == 3) texId = 1253;
            else if (sub == 2)             texId = 1278;
            if (texId) GL_BindTextureSlot(texId);
            if (sub >= 0 && sub <= 4 && sub != 3) {
                int life = j->LifeTime;
                if (life >= 20) life = 20;
                float scale = (float)((double)life * 0.050000001);
                BufferedDraw::Color3f(scale * j->Light[0],
                          scale * j->Light[1],
                          scale * j->Light[2]);
            } else if (sub == 3) {
                BufferedDraw::Color3f(j->Light[0], j->Light[1], j->Light[2]);
            }
        } else {
            int texId = (type == 1255) ? 1254 : type;
            GL_BindTextureSlot(texId);
            BufferedDraw::Color3fv(j->Light);
        }

        // Iterate segments.
        int segCount = j->NumTails;
        if (segCount <= 0) continue;

        int segMax  = j->MaxTails;
        int* v6     = (int*)&j->Tails[0][0][1];   // IDA lee la fila como v6-1..v6+10
        // DESVIACION (guard): si NumTails queda con basura, el loop avanzaría v6 sin
        // techo y le pasaría a glVertex3fv un puntero fuera de lo mapeado (crash
        // dentro del driver GL). El binario no acota.
        if (segCount > MAX_JOINT_TAILS) segCount = MAX_JOINT_TAILS;

        // Loop de segmentos, fiel a IDA L114-273.  Cada fila son 4 vec3:
        // v6-1 / v6+2 / v6+5 / v6+8, y la siguiente fila +12.  Por segmento se
        // dibujan DOS quads cruzados (vert2/vert3 y vert0/vert1); el 1262 solo
        // el segundo, y el 1253 subtipo 2 omite el primero.
        const int sub = j->SubType;
        const float* light = j->Light;
        for (int segIdx = 0; segIdx < segCount; ++segIdx) {
            float s, v28;
            bool stepPow2 = (type == 1260 || type == 1261 ||
                             (type == 1254 && (sub == 7 || sub == 10)));
            int rem = segCount - segIdx;
            if (stepPow2) {
                s   = (float)((double)rem * 0.0625);
                v28 = (float)((double)(rem - 1) * 0.0625);
            } else {
                double denom = (double)(segMax - 1);
                s   = (float)((double)rem / denom);
                v28 = (float)((double)(rem - 1) / denom);
            }

            float v29 = (float)((double)((long long)WorldTime % 1000) * 0.001);
            if (type == 1254 || type == 1255) {
                s   = s + s - v29;
                v28 = v28 + v28 - v29;
            }
            if (stepPow2) {
                v29 = v29 + v29;
                s   = s + s - v29;
                v28 = v28 + v28 - v29;
            }

            if (type == 1262) {
                int maxSeg = segMax;
                float g = (float)(((double)(maxSeg - segIdx) / (double)maxSeg
                                 + (double)(maxSeg - segIdx) / (double)maxSeg) * light[0]);
                BufferedDraw::Color3f(g, g, g);
            } else {
                if (type == 266 && (sub == 0 || sub == 4)) {
                    // Fade por altura: lo que sube por encima de ownerZ+50 se
                    // oscurece (por eso el aura nunca pasa de la cabeza).
                    float c[3] = { light[0], light[1], light[2] };
                    intptr_t owner = (intptr_t)j->Target;
                    if (owner) {
                        double d = ((double)*((const float*)v6 + 1)
                                  - ((double)*(const float*)(owner + 24) + 50.0)) * 0.0099999998;
                        if (d > 0.0) {
                            c[0] = (float)(light[0] - d);
                            c[1] = (float)(light[1] - d);
                            c[2] = (float)(light[2] - d);
                        }
                        BufferedDraw::Color3fv(c);
                    } else {
                        BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);
                    }
                    if (segIdx == segCount / 2) {
                        // Sprite 1277 en el centro de la fila del medio.
                        const float* p = (const float*)v6;
                        float pos[3] = { 0.0f, 0.0f, 0.0f };
                        for (int k = 0; k < 4; ++k, p += 3) {
                            pos[0] += p[-1]; pos[1] += p[0]; pos[2] += p[1];
                        }
                        pos[0] *= 0.25f; pos[1] *= 0.25f; pos[2] *= 0.25f;
                        CreateSprite(1277, pos, 0.69999999f, c, 0, 0.0f, 0);
                    }
                } else if (type == 1255) {
                    float lz = light[2];
                    int ilz = (int)(long long)lz;
                    float rgb;
                    if (ilz == segIdx)      rgb = (float)(lz - (double)segIdx);
                    else if (ilz >= segIdx) rgb = 0.7f;
                    else                    rgb = 0.0f;
                    BufferedDraw::Color3f(rgb, rgb, rgb);
                }
                if (type != 1253 || sub != 2) {
                    BufferedDraw::Begin(BufferedDraw::Primitive::Quads);
                    BufferedDraw::TexCoord2f(s,   1.0f); BufferedDraw::Vertex3fv((const float*)(v6 + 5));
                    BufferedDraw::TexCoord2f(s,   0.0f); BufferedDraw::Vertex3fv((const float*)(v6 + 8));
                    BufferedDraw::TexCoord2f(v28, 0.0f); BufferedDraw::Vertex3fv((const float*)(v6 + 20));
                    BufferedDraw::TexCoord2f(v28, 1.0f); BufferedDraw::Vertex3fv((const float*)(v6 + 17));
                    BufferedDraw::End();
                }
                if (type == 1254 || type == 1255) {
                    float t = v29 + v29;
                    s   = t + s;
                    v28 = t + v28;
                }
            }

            BufferedDraw::Begin(BufferedDraw::Primitive::Quads);
            BufferedDraw::TexCoord2f(s,   0.0f); BufferedDraw::Vertex3fv((const float*)(v6 - 1));
            BufferedDraw::TexCoord2f(s,   1.0f); BufferedDraw::Vertex3fv((const float*)(v6 + 2));
            BufferedDraw::TexCoord2f(v28, 1.0f); BufferedDraw::Vertex3fv((const float*)(v6 + 14));
            BufferedDraw::TexCoord2f(v28, 0.0f); BufferedDraw::Vertex3fv((const float*)(v6 + 11));
            BufferedDraw::End();

            v6 += 12;
        }
    }

    GL_ResetState();   // DisableAlphaBlend after all
}


// NPC interaction packet helpers
// =============================================
// Wire formats per server source Mu-linux-97K/Source/MuServer/GameServer/
// {NpcTalk.h, ItemManager.h, Warehouse.h}.
// Cada uno sale como C1 por CNetwork (chain-XOR + MuEmu).

namespace pc_m12_1 {
    void SendNpcPacket(BYTE* pkt, int totalLen) {
        gNetwork.SendC1(pkt, totalLen);
    }
}
using namespace pc_m12_1;

// 0x31 PMSG_NPC_TALK_CLOSE_RECV — sin payload
// Wire: [C1][03][31]
extern "C" void Net_SendNpcTalkClose(void) {
    BYTE pkt[4] = { 0xC1, 0x03, 0x31, 0 };
    SendNpcPacket(pkt, 3);
}

// 0x32 PMSG_ITEM_BUY_RECV — buy item from shop
// Wire: [C1][04][32][slot]
extern "C" void Net_SendItemBuy(BYTE shopSlot) {
    BYTE pkt[5] = { 0xC1, 0x04, 0x32, shopSlot, 0 };
    SendNpcPacket(pkt, 4);
}

// 0x33 PMSG_ITEM_SELL_RECV — sell item from inventory
// Wire: [C1][04][33][slot]
extern "C" void Net_SendItemSell(BYTE invSlot) {
    BYTE pkt[5] = { 0xC1, 0x04, 0x33, invSlot, 0 };
    SendNpcPacket(pkt, 4);
}

// 0x34 PMSG_ITEM_REPAIR_RECV — repair item
// Wire: [C1][05][34][slot][type]
//   type: 0=npc-repair, 1=self-repair
extern "C" void Net_SendItemRepair(BYTE invSlot, BYTE repairType) {
    BYTE pkt[6] = { 0xC1, 0x05, 0x34, invSlot, repairType, 0 };
    SendNpcPacket(pkt, 5);
}

// 0x23 PMSG_ITEM_DROP_RECV — drop item to ground
// Wire: [C1][06][23][x][y][slot]
extern "C" void Net_SendItemDrop(BYTE gridX, BYTE gridY, BYTE invSlot) {
    BYTE pkt[7] = { 0xC1, 0x06, 0x23, gridX, gridY, invSlot, 0 };
    SendNpcPacket(pkt, 6);
}

// 0x26 PMSG_ITEM_USE_RECV — use item (potion/scroll)
// Wire: [C1][05][26][srcSlot][tgtSlot]
extern "C" void Net_SendItemUse(BYTE srcSlot, BYTE tgtSlot) {
    BYTE pkt[6] = { 0xC1, 0x05, 0x26, srcSlot, tgtSlot, 0 };
    SendNpcPacket(pkt, 5);
}

// 0x81 PMSG_WAREHOUSE_MONEY_RECV — deposit/withdraw money
// Wire: [C1][08][81][type][moneyL][moneyM1][moneyM2][moneyH]
//   type: 0=deposit, 1=withdraw
extern "C" void Net_SendWarehouseMoney(BYTE type, DWORD money) {
    BYTE pkt[10];
    pkt[0] = 0xC1; pkt[1] = 0x08; pkt[2] = 0x81;
    pkt[3] = type;
    pkt[4] = (BYTE)(money & 0xFF);
    pkt[5] = (BYTE)((money >> 8) & 0xFF);
    pkt[6] = (BYTE)((money >> 16) & 0xFF);
    pkt[7] = (BYTE)((money >> 24) & 0xFF);
    SendNpcPacket(pkt, 8);
}

// 0x83 PMSG_WAREHOUSE_PASSWORD_RECV — set/change/verify password
// Wire: [C1][0F][83][type][passLow][passHigh][personalCode 10B]
//   type: 0=verify, 1=set, 2=change-old, 3=change-new
extern "C" void Net_SendWarehousePassword(BYTE type, WORD password,
                                           const char* personalCode) {
    BYTE pkt[16];
    pkt[0] = 0xC1; pkt[1] = 0x0F; pkt[2] = 0x83;
    pkt[3] = type;
    pkt[4] = (BYTE)(password & 0xFF);
    pkt[5] = (BYTE)((password >> 8) & 0xFF);
    for (int i = 0; i < 10; ++i) {
        pkt[6 + i] = personalCode ? (BYTE)personalCode[i] : 0;
    }
    SendNpcPacket(pkt, 0x0F);
}

// 0x86 PMSG_CHAOS_BOX_ITEM_PROC — chaos mix execute.
// El cliente original 97K enviaba C1:03:86 y el servidor infería la receta.
// MuEmu conserva el opcode pero exige el tipo explícito: C1:04:86:<type>.
// El llamador sólo llega aquí tras el reconocimiento local fiel de receta.
extern "C" void Net_SendChaosBoxMix(BYTE type) {
    BYTE pkt[4] = { 0xC1, 0x04, 0x86, type };
    SendNpcPacket(pkt, 4);
}

// 0x87 PMSG_CHAOS_BOX_CLOSE — close chaos box
// Wire: [C1][03][87]
extern "C" void Net_SendChaosBoxClose(void) {
    BYTE pkt[4] = { 0xC1, 0x03, 0x87, 0 };
    SendNpcPacket(pkt, 3);
}

// 0x87 has no payload and MuEmu acknowledges it only after ChaosBoxInit and
// InventoryCommit.  Keep the window/pools intact until that ACK and suppress
// repeated Escape/X/outside-click sends while it is in flight.
static BOOL s_ChaosBoxClosePending = FALSE;

// IDA 004E3D60: el cliente original no permite cerrar una Chaos Box que aún
// contiene items. Es obligatorio con MuEmu: CGChaosMixCloseRecv hace
// ChaosBoxInit antes de InventoryCommit.
extern "C" BOOL ChaosBoxIsEmptyForClose(void) {
    for (int slot = 0; slot < 32; ++slot) {
        BYTE* item = OffsetMixItems + slot * 0x44;
        if (*(short*)item != (short)0xFFFF && *(DWORD*)(item + 56) > 0)
            return FALSE;
    }
    return TRUE;
}

extern "C" BOOL ChaosBoxRequestClose(void) {
    if (s_ChaosBoxClosePending) {
        return TRUE;
    }

    if (!ChaosBoxIsEmptyForClose() || ItemPickedFlag > 0) {
        UIChatLogWindow_AddText("", GlobalText[593], 2);
        return FALSE;
    }

    // ErrorMessage=143 is the local Chaos category selector layered over the
    // server-owned box.  It must not outlive a valid Chaos close request.
    // SetErrorMessage(0) pops only this layer and preserves any queued dialog.
    if (InGameUiState == 143) {
        SetErrorMessage(0);
    }

    s_ChaosBoxClosePending = TRUE;
    Net_SendChaosBoxClose();
    return TRUE;
}

extern "C" void ChaosBoxCloseAck(void) {
    s_ChaosBoxClosePending = FALSE;
}


// RenderMonsterName @ 0x004CB6F0 — Target_Render (sub_4CB6F0)
// Renderiza el nombre del target hovered (NPC/mob/item) sobre la HUD 2D.
//
// IDA flow:
//   - Si SelectedItem != -1: RenderItemName del item
//   - Si SelectedNpc != -1: CreateChat con nombre del NPC (chat log)
//   - Si SelectedCharacter != -1 y not Attacking:
//     - Si target Kind == 2 (monster): RenderCenteredText centrado arriba con
//       el nombre del mob (color cyan). Posicion X depende de UI panels abiertos
//       (260/450/640).
//     - Else (player): CreateChat con nombre del player.
//   - Si Alt held: render nombre de TODOS los items dropeados visibles.
//
// Anti-tamper hash table noise (PACKET_ENCRYPT etc) skipped per project policy.
extern "C" SIZE* __cdecl RenderCenteredText(int iPos_x, int iPos_y, const char* pszText);
extern "C" int __cdecl GetScreenWidth(void);
static int s_altNameToggle = 0;
void ItemNames_TickInput() {
    if (SceneFlag == 5 && EnableMainRender && InputCooldownTicks <= 30 && PressKey(VK_MENU))
        s_altNameToggle = !s_altNameToggle;
}
void __cdecl RenderMonsterName(int /*unused*/, int /*unused*/, int /*unused*/, int /*unused*/)
{
    HudTextVisibleFlag = 1;
    BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);
    GL_ResetState();  // DisableAlphaBlend

    // Solo activo in-world. CharSelect tiene su propio path con
    // entity pool poblado de chars; queremos que Target_Render solo procese
    // mob/NPC/player hovers en el mundo de juego.
    if (SceneFlag != 5) return;

    // Orden según el flujo de IDA (sub_4CB6F0): PASO 1 dibuja UNO solo, por
    // prioridad, con el glColor todavía en blanco; PASO 2 (LABEL_39) recién ahí
    // los items de Alt.  RenderItemName deja el glColor del último item (IDA
    // tampoco lo restaura) y el texto sale como m_dwTextColor x glColor, así que
    // dibujar antes los items teñiría el nombre del monstruo.
    extern void __cdecl RenderItemName(int, const OBJECT*, int, int, bool);
    BYTE* itemPool = (BYTE*)&GroundItemPool[0];
    const int hovered = (int)SelectedItem;

    // IDA LABEL_37: nombre del item bajo el cursor (Sort=0, sobre el item).
    //   o = &Items[i][72] (= slot base + 72, donde RenderItemName lee o+2 =
    //   model y hace -400 para el ItemAttribute). ItemLevel = ip+8, Option = ip+31.
    auto drawHoveredItem = [&]() {
        if (hovered < 0 || hovered >= 1000) return;
        BYTE* o = itemPool + hovered * GROUND_ITEM_STRIDE + 72;
        if (o[0] && o[EntityOffset(352)])
            RenderItemName(hovered, AsObject(o),
                                *(int*)(o - 64), (int)*(char*)(o - 41), 0);
    };

    // ── PASO 1: uno solo, por prioridad (IDA L28-155) ────────────────────────
    //   NPC  >  (item solo)  >  personaje.  Con personaje seleccionado y
    //   `Attacking != -1` (LABEL_8) se dibuja el item en vez del personaje.
    char* base = (char*)(uintptr_t)CharactersClient;
    const int npc = (int)SelectedNpc;
    const int chr = (int)SelectedCharacter;

    if (npc != -1) {
        // IDA LABEL_6: charla del NPC (gana aunque haya un item debajo).
        char* ent = base + npc * CHARACTER_STRIDE;
        if (ent[0] != 0) {
            const char* name = EntityName::Get(ent);
            if (name[0]) CreateChat((char*)name, (char*)"", AsCharacter(ent), 0, -1);
        }
    } else if (chr == -1) {
        if (hovered != -1) drawHoveredItem();          // IDA LABEL_37
    } else if (Attacking != -1) {                  // IDA LABEL_8: Attacking != -1
        drawHoveredItem();                             //   -> LABEL_37
    } else {
        char* ent = base + chr * CHARACTER_STRIDE;
        const char* name = EntityName::Get(ent);
        if (ent[0] != 0 && name[0]) {
            const BYTE kind = *(BYTE*)(ent + 0x84);   // 1=jugador, 2=monstruo, 4=npc
            if (kind == 2 && !gHealthBar.DrawSelected((const BYTE*)ent)) {
                // Monstruo: el nombre va arriba del todo, centrado.
                //
                // Fix del DLL: IDA pone el fondo en rojo oscuro (0xFF000064; el formato es
                // ABGR) y el texto en celeste, y NO los restaura, así que los nombres de
                // items del bucle de Alt (LABEL_39, justo después) saldrían rojos mientras se
                // apunta a un monstruo.  El DLL lo tapa en su hook de esta rama (HealthBar.cpp,
                // DrawPointingHealthBar en 0x004CB7AD): después del nombre hace
                // `SetBackgroundTextColor = Color4b(0,0,0,0)`.  Acá se restaura el valor
                // ANTERIOR en vez de forzar 0, para que los items queden igual que cuando no
                // se apunta a nada.
                const DWORD savedBack = SetBackgroundTextColor;
                const DWORD savedText = m_dwTextColor;
                SetBackgroundTextColor = 0xFF000064;  // m_dwBackColor (rojo oscuro, ABGR)
                m_dwTextColor = 0xFFC8E6FF;  // m_dwTextColor (celeste)
                // IDA LABEL_35: `RenderCenteredText(v13 / 2, 10, v3)`, con v13
                // del MISMO arbol que GetScreenWidth (0x4CB520): 260 con
                // inventario + panel lateral, 450 con cualquier panel, 640 sin
                // ninguno.
                RenderCenteredText(GetScreenWidth() / 2, 10, name);
                SetBackgroundTextColor = savedBack;
                m_dwTextColor = savedText;
            } else if (kind != 2) {
                // IDA: TODO lo que no es monstruo va a CreateChat (el port lo
                // limitaba a kind == 1).
                CreateChat((char*)name, (char*)"", AsCharacter(ent), 0, -1);
            }
        }
    }

    // ── PASO 2: IDA LABEL_39 -- Alt muestra todos los items del suelo ────────
    // PressKey(VK_MENU) togglea byte_7EAA15C; se muestran si el toggle esta on
    // O Alt esta mantenido.  El global no lo usa nadie mas (ni InitGame), asi
    // que el static local es equivalente.
    if (s_altNameToggle || (Platform::GetInput().KeyState(VK_MENU) & 0x8000) != 0) {
        for (int i = 0; i < 1000; ++i) {
            if (i == hovered) continue;
            BYTE* o = itemPool + i * GROUND_ITEM_STRIDE + 72;
            if (o[0] && o[EntityOffset(352)]) {
                RenderItemName(i, AsObject(o),
                                    *(int*)(o - 64), (int)*(char*)(o - 41), 1);
            }
        }
    }
}

// RenderFishs @ 0x00502200 — RenderFishs
// Renderiza peces decorativos (Lorencia ponds, Devias mountains, etc).
// Pool: FishObjectPool (10 entries × 0x1BC bytes = 4440 bytes total).
// Cada slot:
//   +0     active flag (byte)
//   +2     type code (WORD)
//   +16    pos.x (float)
//   +20    pos.y (float)
//   +36    rotation (float, accumulated +90/-90 per frame)
//   +352   visible flag (byte, set by frustum test)
//
// Logic:
//   1. Increment rotation +90 (then -90 at end → net 0, but used by render)
//   2. If active, test frustum at pos
//   3. If visible: PrepareRender, then if type != 188/189 and World != 10:
//      enable alpha test, set black alpha=0.2 color, sync model render slot
//      to pos with terrain height, call sub_441F00 (shadow render).
void __cdecl RenderFishs(int /*unused*/, int /*unused*/, int /*unused*/, int /*unused*/)
{
    char* base = (char*)&FishObjectPool[0];
    for (int i = 0; i < 10; ++i) {
        char* slot = base + i * OBJECT_STRIDE;
        // Increment rotation +90 (per IDA, applied unconditionally).
        *(float*)(slot + 36) += 90.0f;

        if (slot[0] != 0) {
            float posX = *(float*)(slot + 16);
            float posY = *(float*)(slot + 20);
            float xGrid = posX * 0.01f;
            float yGrid = posY * 0.01f;
            // Wrapper compatible: TestFrustrum2D returns short (visible flag).
            // IDA's TestFrustrum2D returns bool.
            unsigned short vis = TestFrustrum2D(xGrid, yGrid, -20.0f);
            slot[EntityOffset(352)] = (char)(vis != 0);
            if (vis) {
                Entity_PrepareRender((unsigned char*)slot, 0u, 0, 0);
                short typeCode = *(short*)(slot + 2);
                const int __world = (int)gMapManager.GetCurrentMap();   // `World` es macro de World: nombrar
                                                        // la local `World` la volvia una
                                                        // auto-inicializacion con basura.
                if (typeCode >= 0 && (size_t)typeCode < ResourceTables::ModelCount() &&
                    typeCode != 188 && typeCode != 189 && __world != 10) {
                    GL_SetBlendSrcOver('\x01');                  // EnableAlphaTest(1)
                    BufferedDraw::Color4f(0.0f, 0.0f, 0.0f, 0.2f);     // shadow color
                    float* modelData = (float*)(ModelsBase + BMD_STRIDE * (int)typeCode);
                    if (modelData) {
                        AsModel(modelData)->BodyOrigin[2] = RequestTerrainHeight(posX, posY);  // height
                        AsModel(modelData)->BodyOrigin[0] = posX;
                        AsModel(modelData)->BodyOrigin[1] = posY;
                        BMD__RenderBodyShadow((void*)modelData, -1, -1);    // shadow draw
                    }
                }
            }
        }
        // IDA does v0 += 222 then writes v0[-205] = rot - 90 — i.e. restore
        // rotation to net 0 in NEXT slot's offset. In our cleaner walker we
        // just decrement back here.
        *(float*)(slot + 36) -= 90.0f;
    }
}

// RenderEffects @ 0x0046BBA0 — RenderEffects
// Port FIEL del IDA: itera HeadAngle pool stride 111 floats (444 bytes).
// Dispatcher por type code para spell effects, weapon glow, gates.
//
// Pool: HeadAngle (start), unk_7B27178 (end), 111 floats stride.
// Offsets críticos (relativos a v0 = float*):
//   *((BYTE*)v0 - 40)        active flag
//   v0[-6..-4]               world position xyz
//   *((BYTE*)v0 + 312)       visibility flag (output)
//   *((WORD*)v0 - 19)        type code
//   v0[+38..40]              dir velocity
//   v0[+48..50]              color RGB
//   v0[-3..-1]               angles
//   v0[+56], v0[+57]         anim/prevAnim
//   *((BYTE*)v0 + 222)       prev action
//   v0[+16]                  scale
//   *((int*)v0 + 14)         counter (timeout)
// ItemDrop_RenderGroundWeapon ya está en functions.h.  (El comentario anterior decía que
// RenderWheelWeapon era 0x46B8C0: es **0x46B7C0**, y no estaba portada.)

// ── RenderWheelWeapon @ 0x0046B7C0 ────────────────────────────────────────────
// Port FIEL de IDA. Dibuja el efecto de "arma girando" (tipo de efecto 239):
// toma el arma del owner, la hace rotar sobre sí misma y la sube 100 unidades,
// la renderiza, y RESTAURA todos los campos que piso.
//
// El truco del binario es que reusa el propio slot del efecto como si fuera la
// entidad del arma: le cambia `Type` (o+2) al modelo del item y al final lo
// devuelve. Por eso guarda/restaura pos (16/20/24), angle (28/32/36) y type.
void __cdecl RenderWheelWeapon(intptr_t o)
{
    if (!o || !ModelsBase || !Hero) return;

    // ── guardar el estado original del slot ──
    const int savedX     = *(int *)&AsObject(o)->Position[0];
    const int savedY     = *(int *)&AsObject(o)->Position[1];
    const int savedZ     = *(int *)&AsObject(o)->Position[2];
    const int savedAng0  = *(int *)&AsObject(o)->Angle[0];
    const int savedAng1  = *(int *)&AsObject(o)->Angle[1];
    const int savedAng2  = *(int *)&AsObject(o)->Angle[2];
    const short savedType = AsObject(o)->Type;

    const intptr_t owner = (intptr_t)((OBJECT*)(uintptr_t)(o))->Owner;
    if (!owner) return;

    // Modelo del arma = itemType + 400 (owner+136 = índice del item).
    const int model_id = *(unsigned char*)(owner + 136) + ITEM_MODEL_BASE;
    if (model_id < 0 || model_id >= 1024) return;

    const auto *sample=MaterialVisuals_ObjectSample((void *)o,model_id);
    MaterialVisualScope material(sample);

    // Giro: o+200 acumula -30°/frame y se suma al angle[2]; el arma además
    // flota 100 unidades sobre su posición y fija angle[1] = 90°.
    const float spin = AsObject(o)->Direction[2];
    AsObject(o)->Angle[2]  = spin + AsObject(o)->Angle[2];
    *(int *)&AsObject(o)->Angle[1]  = 1119092736;              // 90.0f
    const float zUp    = AsObject(o)->Position[2] + 100.0f;
    AsObject(o)->Position[2]  = zUp;

    const float alpha = sample ? sample->alpha : AsObject(o)->Alpha;

    // Volcar posición/acción/skin al slot del modelo compartido.
    BYTE* mdl = (BYTE*)(uintptr_t)ModelsBase + BMD_STRIDE * model_id;
    *(float*)(mdl + 116 + BMD_FIELD_SHIFT) = zUp;
    *(BYTE*) (mdl + 160 + BMD_FIELD_SHIFT) = sample ? sample->action : AsObject(o)->CurrentAction;                       // CurrentAction
    *(BYTE*) (mdl + 152 + BMD_FIELD_SHIFT) = (BYTE)(*(BYTE*)&((CHARACTER*)(uintptr_t)(Hero))->Class & 7); // clase
    *(int*)  (mdl + 108 + BMD_FIELD_SHIFT) = *(int *)&AsObject(o)->Position[0];
    *(int*)  (mdl + 112 + BMD_FIELD_SHIFT) = *(int *)&AsObject(o)->Position[1];

    AsObject(o)->Type = (short)model_id;
    ItemObjectAttributeForRender(AsObject(o));                          // ItemObjectAttribute

    float angles_in[3] = { AsObject(o)->Angle[0], AsObject(o)->Angle[1], AsObject(o)->Angle[2] };
    BMD_Animation(mdl, reinterpret_cast<float*>(&BoneScratchRoot),
                 AsObject(o)->AnimationFrame, *(unsigned int *)&AsObject(o)->PriorAnimationFrame,
                 AsObject(o)->PriorAction,
                 (unsigned int*)angles_in, (float*)(o + 40), 0, 0);

    float Light[3];
    RequestTerrainLight(AsObject(o)->Position[0], AsObject(o)->Position[1], Light);
    Light[0] += AsObject(o)->Light[0];
    Light[1] += AsObject(o)->Light[1];
    Light[2] += AsObject(o)->Light[2];

    RenderPartObject((intptr_t)o, model_id, 0, Light, alpha,
                 (unsigned int)(8 * *(unsigned char*)(owner + 137)),
                 0, 1, 1, 1, 0, 2);

    // ── restaurar ──
    AsObject(o)->Type  = savedType;
    *(int *)&AsObject(o)->Position[0] = savedX;
    *(int *)&AsObject(o)->Position[1] = savedY;
    *(int *)&AsObject(o)->Position[2] = savedZ;
    *(int *)&AsObject(o)->Angle[0] = savedAng0;
    *(int *)&AsObject(o)->Angle[1] = savedAng1;
    *(int *)&AsObject(o)->Angle[2] = savedAng2;
}

// IDA: RenderEffects
void __cdecl EffectPool_RenderAll(void)
{
    // DESVIACION (DLL Antilag, ret en 0x0046BBA0): sin efectos de skills.
    if (gUserSettings.GetAntilag(ANTILAG_SKILLS)) return;
    // HeadAngle (0x07B11698) está en offset +40 dentro del
    // effect pool EffectPoolBase (kEffectPoolSize entries; IDA: 200).
    // En IDA: HeadAngle iter es float*, offsets negativos cubren la cabecera del
    // entry. v0 inicia en (float*)(pool + 40), recorre 200 entries de 111 floats.
    if (!ModelsBase) return;
    float* HeadAngle = (float*)((char*)EffectPoolBase + 40);
    if (!HeadAngle) return;

    // Pool: 200 entries x 0x1bc bytes = 444B stride = 111 floats por entry.
    float* v0 = HeadAngle;
    const int kMaxEntries = kEffectPoolSize;

    for (int i = 0; i < kMaxEntries; ++i, v0 += OBJECT_STRIDE / 4) {
        if (!*((BYTE*)v0 - 40)) continue;

        // Frustum cull radio 400 con pos offset (v0-6 = world pos)
        char vis = (char)Frustum_TestSphere((float*)(v0 - 6), 400.0f);
        if (!vis) continue;

        WORD type = *((WORD*)v0 - 19);

        // Type 259: timed alpha entity (counter ramps from 0 to 10).
        if (type == 259) {
            int counter = *((int*)v0 + 14);
            if (counter >= 10) continue;
            v0[16] = (float)counter * 0.1f;
            Entity_PrepareRender((unsigned char*)(v0 - 10), 0, 0, 0);
            continue;
        }

        // ── Tipos 238/239/243/244: fuera del rango genérico ──────────────────
        // El binario NO manda todo el rango 190..268 a Entity_PrepareRender: su
        // switch (IDA L110-137) aparta cuatro tipos ANTES de caer al rango:
        //     case 238: case 243:  break;                  // no se dibujan
        //     case 239:  RenderWheelWeapon(o);             // renderer propio
        //     case 244:  sub_46B980(o);                    // renderer propio
        //     default:   if (190 <= t < 269) Entity_PrepareRender(o);
        // Esos cuatro slots NO tienen modelo cargado por `OpenSkills` (que sólo
        // llena 190-237, 240-242, 245-255, 259, 266-268), asi que dibujarlos
        // como entidad normal produce un quad sin geometria/textura = el
        // cuadrado blanco que se ve al lanzar skills.
        if (type == 238 || type == 243) {
            continue;                       // IDA: `break` — no renderiza nada
        }
        if (type == 239) {
            RenderWheelWeapon((intptr_t)(v0 - 10));   // RenderWheelWeapon
            continue;
        }
        if (type == 244) {
            ItemDrop_RenderGroundWeapon((intptr_t)(v0 - 10));
            continue;
        }

        // Types 182, 185, 260-263, 268, 190-268, 568: standard entity render.
        if (type == 182 || type == 185 || type == 568 ||
            (type >= 260 && type <= 263) || type == 268 ||
            (type >= 190 && type < 269 && type != 266)) {
            Entity_PrepareRender((unsigned char*)(v0 - 10), 0, 0, 0);
            continue;
        }

        // ── Tipos 1210-1212: estela de 30 sprites (IDA L41-64) ───────────────
        // Faltaba por completo. Emite 30 sprites 1176 a lo largo del vector de
        // avance del efecto (v0[38..40]), iluminando el terreno en cada paso.
        if (type > 1209 && type <= 1212) {
            float xf = v0[-6], yf = v0[-5], zf = v0[-4];
            for (int n = 0; n < 30; ++n) {
                float pos[3] = { xf, yf, zf };
                CreateSprite(1176, pos, v0[-7], v0 + 48,
                             (intptr_t)(v0 - 10), 0.0f, 0);
                xf += v0[38];
                yf += v0[39];
                zf += v0[40];
            }
            continue;
        }

        // Type 266: gate effect with BMD_Animation + RenderPartObject.
        if (type == 266) {
            BYTE* model = (BYTE*)((uintptr_t)ModelsBase + BMD_STRIDE * 266 + 0x0);
            float angles_in[3]  = { v0[-3], v0[-2], v0[-1] };
            float headA[3]      = { v0[0],  v0[1],  v0[2]  };
            BMD_Animation(model, reinterpret_cast<float*>(&BoneScratchRoot),
                         AsObject(v0 - 10)->AnimationFrame, *(unsigned int*)&AsObject(v0 - 10)->PriorAnimationFrame,
                         AsObject(v0 - 10)->PriorAction,
                         (unsigned int*)angles_in, headA, 0, 0);

            v0[16] = 1.0f;
            float intensity = (float)*((int*)v0 + 14) * 0.05f;
            float Light[3] = {
                v0[48] * intensity,
                v0[49] * intensity,
                v0[50] * intensity
            };
            RenderPartObject((intptr_t)(v0 - 10), 266, 0, Light, 1.0f, 0, 0, 1, 1, 1, 0, 66);
            continue;
        }

        // Types 1210-1212: scatter sprite chain (30 copies along velocity vector).
        if (type >= 1210 && type <= 1212) {
            float xf = v0[-6], yf = v0[-5], zf = v0[-4];
            for (int k = 0; k < 30; ++k) {
                float pos[3] = { xf, yf, zf };
                // IDA 0046BBA0 calls CreateSprite here.  This is the
                // independent sprite pool (004795C0), not CreateParticle
                // (00475220); the latter interprets its second argument as
                // a position and dereferences the previous nullptr.
                CreateSprite(1176, pos, v0[-7], v0 + 48,
                              (intptr_t)(v0 - 10), 0.0f, 0);
                xf += v0[38];
                yf += v0[39];
                zf += v0[40];
            }
            continue;
        }

        // Type 239: rotating weapon trail. FUN_0046b8c0 (RenderWheelWeapon)
        // no está portado todavía → skip silente.
        if (type == 239) {
            continue;
        }

        // Type 244: special handler.
        if (type == 244) {
            ItemDrop_RenderGroundWeapon((intptr_t)(v0 - 10));
            continue;
        }
    }
}

// FUN_0046cb70 @ 0x0046CB70 — SkillEffect_Render (48 lines IDA).
//   Real implementation lives in src/SkillEffect_Render.cpp::SkillEffect_Render.
//   Wrapper here so functions.h declaration matches a definition.
extern void SkillEffect_Render(void);
// IDA: FUN_0046cb70
// DESVIACION (antilag propio): sin hojas, lluvia ni nieve.
void __cdecl SkillEffects_RenderAll(void)
{
    if (gUserSettings.GetAntilag(ANTILAG_WEATHER)) return;
    SkillEffect_Render();
}

// MoveMainCamera @ 0x00524CB0 — MoveMainCamera  (port 1:1 desde IDA)
// Setea los parámetros de cámara que consume Camera_SetupFrustum:
//   CameraFOV = 35.0 (50.0 con la desviación del DLL, ver abajo)
//   CameraViewFar = 2000 (o 3200 en topview)
//   CameraDistance = 1000 + smoothing (CameraDistanceTarget)
//   CameraPosition vía AngleMatrix(CameraAngle)+VectorIRotate del offset (0,-1000,0)
//   CameraAngle[0] = EarthQuake - 48.5  (pitch SET después de la posición)
// Símbolos IDA: CameraTopViewEnable=CameraTopViewEnabled, CameraDistance,
//   CameraDistanceTarget. Retorna 0 (no-spectator) como IDA.
// Sin force-yaw ni DIAG: el yaw lo preserva el estado de cámara, igual que IDA.
bool __cdecl MoveMainCamera(void) {
    float in1[3];
    float out[3];
    float matrix[3][4];

    // [Window] OriginalCamera=1 restores the faithful 0.97d camera: FOV 35,
    // far 2000, pitch -48.5, height 150. Yaw (-45) is set once at scene entry.
    // The 3D camera (F10) always keeps its own adjustable values.
    const bool originalCamera = gUserSettings.UseOriginalCamera() != 0 && !gCamera3D.IsEnabled();
    CameraFOV = originalCamera ? 35.0f : gCamera3D.GetFov();
    CameraAngle[0] = 0.0f;
    CameraAngle[1] = 0.0f;
    if (gMapManager.GetCurrentMap() == 10) {
        CameraAngle[0] = 0.0f;
        CameraAngle[1] = 0.0f;
    }
    if (CameraTopViewEnabled) {                            // CameraTopViewEnable
        CameraViewFar = 3200.0f;
        CameraPosition[2] = 3200.0f;
        CameraPosition[0] = *(float*)(Hero + 16);
        CameraPosition[1] = *(float*)(Hero + 20);
    } else {
        // DESVIACION: el binario usa 2000; con el FOV de 50 las esquinas de
        // arriba quedan más allá del plano lejano y se ven en negro.  El rayo
        // del ratón sigue con 2000 (kScreenVectorDepth).
        // DESVIACION: distancia de dibujado elegida por el jugador. Más allá
        // del alcance normal sólo se dibuja el terreno (DrawDistance).
        if (originalCamera) {
            CameraViewFar = 2000.0f;
            DrawDistance::Set(*(float*)(Hero + 16), *(float*)(Hero + 20), 0.0f);
        } else {
            const float normalRange = gCamera3D.GetViewFar();
            // Sólo con la cámara 3D (F10): con la normal, el alcance de siempre.
            const float scale = gCamera3D.IsEnabled() ? gUserSettings.DrawDistanceScale() : 1.0f;
            CameraViewFar = normalRange * scale;
            DrawDistance::Set(*(float*)(Hero + 16), *(float*)(Hero + 20), scale > 1.0f ? normalRange * 1.25f : 0.0f);
        }
        CameraDistance = 1000.0f;                    // CameraDistance
        in1[0] = 0.0f;
        in1[1] = -1000.0f;
        in1[2] = 0.0f;
        AngleMatrix(CameraAngle, matrix);
        VectorIRotate(in1, matrix, out);
        CameraPosition[0] = out[0] + *(float*)(Hero + 16);
        CameraPosition[1] = out[1] + *(float*)(Hero + 20);
        CameraPosition[2] = *(float*)(Hero + 24) + CameraDistance - (originalCamera ? 150.0f : gCamera3D.GetHeight());
        CameraAngle[0] = EarthQuake - (originalCamera ? 48.5f : gCamera3D.GetPitch());   // pitch después de la posición
    }
    if (gMapManager.GetCurrentMap() == 5) {
        float v1 = (float)sin((double)WorldTime * 0.00050000002);
        CameraAngle[0] = v1 + v1 + CameraAngle[0];
        CameraAngle[1] = (float)sin((double)WorldTime * 0.00079999998) * 2.5f + CameraAngle[1];
    }
    // Smoothing de CameraDistance hacia CameraDistanceTarget (IDA final).
    CameraDistance = (CameraDistanceTarget - CameraDistance) * 0.33333334f + CameraDistance;
    return false;
}


void __cdecl StopBuffer(int Buffer, int /*Object*/) { Sound_StopBuffer(Buffer); }



// BMD__RotationPosition @ 0x00440a30 — implemented in Render/BMD_SetupRender.cpp
// ItemObjectAttribute @ 0x00502ba0 — implemented in Entity/Entity_Reset.cpp
// Model_BoneParticle @ 0x004553c0 — implemented in Render/BMD_SetupRender.cpp
// MoveCharacterClient — implemented in src/Entity_Render.cpp
// RenderCharacter — implemented in src/Entity_UpdateRender.cpp (Entity_UpdateRender, 2195 lines)
// Entity_RenderAll_3D — implemented in src/Entity_Render.cpp
// CreateCharacterPointer — implemented in src/Entity_Spawn.cpp (Entity_Spawn, 797 lines)
// CreateHero — implemented in src/Entity_Init.cpp
// SaveMonsters (Monster_SaveSetBase) — implemented in src/Entity_Init.cpp
// Effect_TickAll (IDA: MoveEffects) — implemented in src/Effect_Tick.cpp
// FUN_0046c3e0 — implemented in src/Joint_Render.cpp
// WeatherParticles_Update (IDA: MoveLeaves) — implemented in src/Weather_Particles.cpp
// Joint_TickAll (IDA: MoveJoints) — implemented in src/Effect_Tick.cpp
// Effect_DrawRing — implemented in src/Effect_Tick.cpp
// RenderPlane — implemented in src/Effect_Tick.cpp
// Effect_TickFade (IDA: MovePlanes) — implemented in src/Effect_Tick.cpp
// RenderParticles — implemented in src/ItemDrop_Render2.cpp (sprite pool render, 244 lines)
// DamageNumbers_Tick (IDA: MovePoints) — implemented in src/Effect_Tick.cpp
// Effect_TickFlare (IDA: MovePointers) — implemented in src/Effect_Tick.cpp
// Render_DrawSpritePool — implemented in src/Sound_Queue.cpp (Sound_UpdateQueue)
// ClearInput — implemented in src/Input.cpp
// UI_RenderInputField — implemented in src/Chat.cpp
// UI_RenderText — implemented in src/Chat.cpp
// Chat_TickNoticeTimer — implemented in src/Sound_Queue.cpp
// UI_RenderNotices — implemented in src/Chat.cpp
// Chat_TickMessageTimer — implemented in src/Sound_Queue.cpp
// UI_RenderChatLogOverlay — implemented in src/Chat.cpp
// UI_TickHoverBubbles — implemented in src/Chat.cpp
// Player_InputTick — implemented in src/Player_InputTick.cpp
// Mouse_UpdateHoverTargets — implemented in src/Mouse_Hover.cpp (mouse hover/cursor tick, 523 lines)

// DESVIACION: fauna y luces de skills se preparan con pose SIM a 25 Hz.
void Fauna_TickSprites() {
    if (!ModelsBase) return;
    if (SceneFlag == 5) {
        for (int i = 0; i < 40; ++i) {
            intptr_t entity = (intptr_t)(g_WeatherSlotPool + i * OBJECT_STRIDE);
            OBJECT &o = *AsObject(entity);
            if (!o.Live) continue;
            o.Visible = (BYTE)TestFrustrum2D(o.Position[0] * 0.01f, o.Position[1] * 0.01f, -20.0f);
            if (!o.Visible || (o.Type != 175 && o.Type != 184)) continue;
            float brightness = (float)(rand() % 32 + (o.Type == 175 ? 64 : 128)) * 0.01f;
            float color[3] = {brightness * 0.2f, brightness * 0.4f, brightness * 0.4f};
            if (o.Type == 175) { CreateSprite(1150, o.Position, 1.0f, color, entity, 0, 0); continue; }
            void *model = (void *)(ModelsBase + o.Type * BMD_STRIDE);
            EquipmentModelContext context(model);
            const float angle = o.Angle[2];
            o.Angle[2] += 90.0f;
            ObjectPose_PrepareBones(AsObject(entity), model, (float *)g_BoneScratch, 1);
            o.Angle[2] = angle;
            color[0] = brightness; color[1] = brightness * 0.2f; color[2] = 0;
            for (int side = 0; side < 2; ++side) {
                float offset[3] = {side ? 5.0f : -5.0f, 0, 0}, position[3];
                BMD_TransformPosition(model, (float *)(g_BoneScratch + 0x30), offset, position, 1);
                CreateSprite(1150, position, 0.1f, color, entity, 0, 0);
            }
        }
    }
    if (SceneFlag != 2 && SceneFlag != 4 && SceneFlag != 5) return;
    for (int i = 0; i < 10; ++i) {
        intptr_t entity = (intptr_t)((char *)ButterflyObjectPool + i * OBJECT_STRIDE);
        OBJECT &o = *AsObject(entity);
        if (!o.Live) continue;
        o.Visible = (BYTE)TestFrustrum2D(o.Position[0] * 0.01f, o.Position[1] * 0.01f, -20.0f);
        if (!o.Visible || o.Type != 816) continue;
        float brightness = (float)(rand() % 30 + 70) * 0.01f;
        float light[3] = {brightness * 0.5f, brightness * 0.8f, brightness * 0.6f};
        CreateSprite(1150, o.Position, 1.0f, light, entity, 0, 0);
    }
}

void EffectPool_TickRenderState() {
    if (SceneFlag != 4 && SceneFlag != 5) return;
    if (gUserSettings.GetAntilag(ANTILAG_SKILLS) || !ModelsBase) return;
    for (int i = 0; i < kEffectPoolSize; ++i) {
        OBJECT &o = *(OBJECT *)((char *)EffectPoolBase + i * OBJECT_STRIDE);
        if (!o.Live) continue;
        o.Visible = (BYTE)Frustum_TestSphere(o.Position, 400.0f);
        if (!o.Visible) continue;
        if ((o.Type==239 || (o.Type==244 && (float)o.LifeTime>10.0f)) && o.Owner) {
            const int model = *((BYTE *)o.Owner + 136) + ITEM_MODEL_BASE;
            if (model >= 0 && model < 1024 && Hero) {
                if (o.Type==239) o.Direction[2] -= 30.0f;
                MaterialVisuals_PrepareWeaponObject(&o,model);
            }
        }
        if (o.Type >= 1210 && o.Type <= 1212) {
            float x = o.Position[0], y = o.Position[1];
            const float *velocity = (const float *)((BYTE *)&o + 192);
            for (int n = 0; n < 30; ++n) {
                x += velocity[0]; y += velocity[1];
                AddTerrainLight(x, y, o.Light, 2, (float *)PrimaryTerrainLight[0]);
            }
        }
    }
}
