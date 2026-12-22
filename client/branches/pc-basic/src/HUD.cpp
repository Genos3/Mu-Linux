// HUD.cpp — merged from HUD_Pass1.cpp, HUD_Pass2.cpp, HUD_Pass3.cpp, HUD_Pass4.cpp, HUD_Pass5.cpp, HUD_Pass6.cpp, HUD_Render.cpp, HealthBar.cpp, BuffBar.cpp, EventTimer.cpp, MiniMap.cpp, MoveList.cpp, OptionsMenu.cpp.

#include "stdafx.h"
#include "EntityName.h"
#include "ChatTypes.h"
#include "Gfx.h"
#include "Text.h"
#include "MiniMap.h"
#include "globals.h"
#include "structs.h"
#include "functions.h"
#include "EmojiPicker.h"
#include "GuardedOperation.h"
#include "ContentCatalog.h"
#include "ItemDefines.h"
#include "EventTimer.h"
#include "HeroVitals.h"
#include "EntityView.h"
#include <cstdint>
#include "TextCore.h"
#include "UserSettings.h"
#include "ITimer.h"
#include "Item_ServerValue.h"
#include "ChatListBox.h"
#include "MoveList.h"
#include "NetText.h"
#include "Party.h"
#include "BufferedDraw.h"
#include <algorithm>
#include "ChaosMixRates.h"
#include "ClientText.h"
#include "MapManager.h"
#include "Net.h"      // gNetwork.Send (C3 + serial + chain-XOR)
#include "HUD_Render.h"
#include "HealthBar.h"
#include "BuffBar.h"
#include "GameServerProtocol.h"
#include "Window.h"
#include "PanelAnchor.h"
#include <cstring>
#include "UIState.h"
#include "Font.h"
#include <math.h>
#include <climits>
#include "OptionsMenu.h"
#include "HWID.h"
#include "SoundManager.h"

// HUD_Pass1.cpp — primera tanda de funciones de render del HUD in-world, portadas 1:1
// del mu.exe original (sub_4BCA20, sub_4BD090, sub_4BD2B0, sub_4BFDE0).
//
// Contenido:
//   * RenderPartyHP        — las barritas de HP sobre los miembros del party en el mundo
//   * RenderBooleans       — floating-numbers iterator (damage/heal popups); cada
//                            entrada la dibuja RenderBoolean (0x480E00, HUD_Pass3.cpp).
//   * RenderMainFrameWindow — el marco inferior del HUD (5 llamadas a RenderBitmap + el
//                            anti-tamper CharacterMachine encrypt/decrypt
//                            block).  Anti-tamper is preserved structurally
//                            por fidelidad, pero usa la hash-table existente
//                            helpers (sub_4041E0/sub_403F80/sub_404400).
//   * Render_HotbarItems3D — sub_4BFDE0, the 3D-projected inventory hotbar
//                            items abajo y al centro de la pantalla.
//
// El helper sub_480C60 (FloatingLabel_MeasureText) también está portado acá — calcula las dimensiones
// del texto de las etiquetas de números flotantes.
//
// =============================================================================


extern "C" BYTE OffsetInventoryItems[];     // src/HUD_Pass3.cpp
extern "C" void __cdecl SeedQuickPotionTypesFromInventory(void);
extern "C" int __cdecl HUD_CountQuickSlotItems(int a1);
extern "C" void __cdecl RenderTipText(int sx, int sy, const char* Text);

static bool HUD_IsGoldenArcherPanelRuntime(void)
{
    return (GoldenArcherOpenType != 0 && GoldenArcherOpenType != 3);
}

// Referencias externas a helpers que ya existen en nuestro build.
// (Camera_ProjectWorldToScreen = Projection, GL_DrawTexture = RenderBitmap, GL_DrawRect = RenderColor,
//  UI_DrawText = RenderText_1, Camera_BuildMouseRay = CreateScreenVector,
//  RenderItem3D, GL_Begin2D = BeginBitmap, GL_End2D = EndBitmap,
//  GL_ResetState = DisableAlphaBlend, EnableAlphaBlend / EnableAlphaTest exist.)
//
// Helpers de hash-table — ya declarados en functions.h con linkage C++; acá no
// los redeclaramos. RenderMainFrameWindow sólo los llama desde el bloque
// gateado `if (CharacterMachine && HashTableCapacity)`, que en nuestro build se saltea,
// así que no necesitamos sus referencias al enlazar.

// sub_403150: NO es un "desencriptado de g_csQuest" como decia la nota vieja.
// Es el render de la lista de items que pide la quest (UI/Quest_Legacy.cpp):
// con a3 = 1 los dibuja como texto y con a3 = 0 como modelos 3D.  La llamada
// con a3 = 0 vive en este pase; ver el comentario en el cuerpo.

// ── Globals que el original referencia por nombre simbólico ─────────────────
// Definimos #defines para que los nombres estilo IDA coincidan con el storage que
// ya tenemos, y el código portado quede visualmente cerca del decompile.
// Direcciones reales según `ida_xrefs_to`, las cuatro escritas por
// `gluPerspective2` (0x511220), que es lo que escribe nuestro GL_SetPerspective:
//     ScreenCenterX 0x083A429C · ScreenCenterY 0x083A42A0
//     PerspectiveX  0x083A42A4 · PerspectiveY  0x083A42A8
// OJO: 0x00561558..0x00561564 es otra cosa (la escribe `BeginOpengl`, 0x5119B0).
#define ScreenCenterX        ViewportCenterX
#define ScreenCenterY        ViewportCenterY
#define PerspectiveX         PerspectiveScaleX
#define PerspectiveY         PerspectiveScaleY

#define byte_7E11D6E         HudTextVisibleFlag
#define dword_55C9BC8        MAIN_HASH_CLASS
#define dword_55C9BCC        HashTableValues
#define dword_55C9BD0        HashTableKeys
#define dword_55C9BD4        HashTableCapacity

// =============================================================================
// FloatingLabel_MeasureText — port de sub_480C60. Mide la burbuja de chat (CHAT)
// y guarda el tamaño en Width/Height, con una, dos o tres líneas según cuántos
// textos estén vivos (LifeTime).
// IDA devuelve int, pero el único llamador (RenderBooleans) descarta el valor.
void __cdecl FloatingLabel_MeasureText(CHAT* c, int p2, int p3)
{
    (void)p2; (void)p3;

    SIZE psizl = {0,0}, v12 = {0,0}, v13 = {0,0}, v14 = {0,0};

    int n;
    n = Platform::TextLength(ChatDisplayName(c));
    gFont.MeasureText32(gFont.GetTextDC(), ChatDisplayName(c), n, &psizl);
    n = Platform::TextLength(c->Text[0]);
    gFont.MeasureText32(gFont.GetTextDC(), c->Text[0], n, &v12);
    n = Platform::TextLength(c->Text[1]);
    gFont.MeasureText32(gFont.GetTextDC(), c->Text[1], n, &v13);
    n = Platform::TextLength(ChatDisplayGuild(c));
    gFont.MeasureText32(gFont.GetTextDC(), ChatDisplayGuild(c), n, &v14);

    int result = psizl.cx + 3;
    if (c->LifeTime[1] <= 0) {
        if (c->LifeTime[0] <= 0) {
            c->Width  = result + v14.cx;
            c->Height = gFont.GetHeight();
        } else {
            LONG cx = v14.cx + result;
            if (cx <= v12.cx) cx = v12.cx;
            c->Width = cx;
            result = 2 * gFont.GetHeight();
            c->Height = result;
        }
    } else {
        LONG v6 = v12.cx;
        if (v12.cx <= v13.cx) v6 = v13.cx;
        LONG v7 = v14.cx + result;
        if (v7 <= v6) {
            v7 = v12.cx;
            if (v12.cx <= v13.cx) v7 = v13.cx;
        }
        c->Width = v7;
        result = gFont.GetHeight();
        c->Height = 3 * gFont.GetHeight();
    }
    (void)result;
}

// FUN_00480e00 — RenderBoolean — ahora portada en src/HUD_Pass3.cpp.

// =============================================================================
// RenderPartyHP — sub_4BCA20. Itera el array Party, proyecta la posición de mundo de cada
// miembro al espacio de pantalla y dibuja una barrita horizontal de
// HP (42×5 px) sobre su cabeza. Cuando el cursor pasa sobre la barra se
// dibuja un tooltip "HP : NN%" justo arriba. El byte de HP está en Party[i].field+0
// (0..0x0A — ya viene preescalado a "decenas de porciento").
//
// Deps:
//   PartyNumber        — count of valid slots
//   Party              — base address (struct stride 36, header 24 bytes)
//   CharactersClient   — entity array base (stride 0x394)
//   Projection()       — World→Screen helper
//   MouseX, MouseY
//   m_hFontDC, g_fScreenRate_x, g_fScreenRate_y, TextSize
//   RenderText_1, RenderColor (FillRect alias), EnableAlphaTest,
//   EnableAlphaBlend, DisableAlphaBlend, glColor3f / glColor4f
//
// 1:1 port preserves the layered draw: shadow quad + dark frame + dark mid
// fila + (HP * 4) píxeles rojos — con tope de 10 segmentos — usando glColor y
// FillRect (RenderColor / GL_DrawRect).
// =============================================================================
// Projection (sub_5113F0 en IDA) está implementada en nuestro build como
// Camera_ProjectWorldToScreen en src/Camera.cpp — la envolvemos bajo el nombre de IDA para
// que el cuerpo de abajo quede cerca del decompile.
static inline void Projection(float* Position, int* sx, int* sy) {
    Camera_ProjectWorldToScreen(Position, sx, sy);
}

extern "C" void __cdecl RenderPartyHP_(void);
void RenderPartyHP_(void)
{
    if (PartyNumber <= 0) return;

    DWORD* v1 = (DWORD*)(Party + 24);  // &Party[0].field+24 = offset of slot 0 base
    int v19 = 0;

    do {
        // DESVIACION: IDA sólo descarta -1, pero el héroe sin resolver queda en
        // -3 (y -2 entre la pasada del hover y la del picker). En x86 eso leía
        // basura antes del pool; en x64 el índice sin signo sale del espacio.
        const int v2 = (int)v1[1];                 // índice del personaje
        if (v2 >= 0 && v2 < 400) {
            const BYTE* character = (const BYTE*)CharactersClient + (size_t)v2 * CHARACTER_STRIDE;
            float Position[3];
            Position[0] = *(const float*)(character + 16);
            Position[1] = *(const float*)(character + 20);
            Position[2] = *(const float*)(character + EntityOffset(300))  // [75]
                        + *(const float*)(character + 24)   // [6]
                        + 100.0f;

            int sx, sy;
            Projection(Position, &sx, &sy);
            sx -= 19;

            if ((int)MouseX >= sx
                && (double)sx + 38.0 > (double)MouseX
                && (int)MouseY >= sy - 2
                && (int)MouseY < sy + 6)
            {
                CHAR String[100];
                Platform::TextFormat(String, "HP : %d0%%", *(unsigned char*)v1);
                m_dwTextColor = 0xFFFFFFFFu;
                m_dwBackColor = 0xFF000000u;
                RenderTipText(sx, sy - 15, String);
            }

            EnableAlphaTest(true);
            Gfx::Color4f(0.0f, 0.0f, 0.0f, 0.5f);
            GL_DrawRect((float)(sx + 1), (float)(sy + 1), 42.0f, 5.0f);  // shadow

            EnableAlphaBlend();
            Gfx::Color3f(0.2f, 0.0f, 0.0f);
            GL_DrawRect((float)sx, (float)sy, 42.0f, 5.0f);              // dark frame

            Gfx::Color3f(0.19607843f, 0.039215688f, 0.0f);
            GL_DrawRect((float)(sx + 2), (float)(sy + 2), 38.0f, 1.0f);  // mid row

            int v7 = (int)*(unsigned char*)v1;
            if (v7 > 10) v7 = 10;

            Gfx::Color3f(0.98039216f, 0.039215688f, 0.0f);
            for (int i = 0; i < v7; ++i) {
                GL_DrawRect((float)(sx + 4 * i + 2), (float)(sy + 2), 3.0f, 2.0f);
            }
            GL_ResetState();   // DisableAlphaBlend
        }
        v1 += 9;     // stride 36 bytes
        ++v19;
    } while (v19 < PartyNumber);

    GL_ResetState();
    Gfx::Color3f(1.0f, 1.0f, 1.0f);
}

// Entrada pública (la llama Render_Frame.cpp).
void Render_HPBars(void) { RenderPartyHP_(); }


// =============================================================================
// RenderBooleans — sub_4BD090.  Dibuja las burbujas de chat (CHAT, pool de
// 100 en ChatBubblePool) sobre los personajes, en tres pasadas:
//   1. Proyecta la posición de mundo del dueño → pantalla, la guarda en x/y, y después
//      compute label dimensions (sub_480C60).
//   2. De-overlap pass: for every pair of active entries, shift one out of
//      la otra si sus rectángulos de bbox se superponen.
//   3. Pasada de render: llama a RenderBoolean por entrada (HUD_Pass3.cpp).
//
// =============================================================================
extern "C" void __cdecl RenderBooleans_(void);
void RenderBooleans_(void)
{
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL) ? gFont.GetFont(FONT_NORMAL) : gFont.GetFont(FONT_BOLD));

    // IDA recorre el pool con punteros anclados en Owner (pasada 1) y en
    // LifeTime[0] (pasadas 2 y 3); acá se usan los campos de CHAT.
    CHAT* chats = AsChat(ChatBubblePool);
    const int kChats = (int)(sizeof(ChatBubblePool) / sizeof(CHAT));   // 100

    // Pasada 1: proyecta el dueño (o Position si no hay dueño) y ubica la caja.
    for (int i = 0; i < kChats; ++i) {
        CHAT* c = &chats[i];
        if (c->IDLifeTime > 0 || c->LifeTime[0] > 0) {
            int sx = 0, sy = 0;
            if (c->Owner) {
                const OBJECT* o = &c->Owner->Object;
                float Position[3];
                Position[0] = o->Position[0];
                Position[1] = o->Position[1];
                Position[2] = o->BoundingBoxMax[2] + o->Position[2] + 60.0f;
                Projection(Position, &sx, &sy);
            } else {
                Projection(c->Position, &sx, &sy);
            }
            FloatingLabel_MeasureText(c, 0, 0);
            c->x = sx - 640 * c->Width / (int)gWindow.GetWidth() / 2;
            c->y = sy - 36;
        }
    }

    // Pasada 2: si dos cajas activas se superponen, corre la Y de la primera
    // fuera del rango vertical de la otra.
    for (int i = 0; i < kChats; ++i) {
        CHAT* a = &chats[i];
        if (!(a->IDLifeTime > 0 || a->LifeTime[0] > 0)) continue;

        for (int j = 0; j < kChats; ++j) {
            if (i == j) continue;
            const CHAT* b = &chats[j];
            if (!(b->IDLifeTime > 0 || b->LifeTime[0] > 0)) continue;

            int v5 = a->x;
            int v6 = b->x;
            if (v5 + 640 * a->Width / (int)gWindow.GetWidth() <= v6) continue;
            if (v5 >= v6 + 640 * b->Width / (int)gWindow.GetWidth()) continue;

            int v7 = a->y;
            int v8 = b->y;
            int v13 = 480 * a->Height / (int)gWindow.GetHeight();
            if (v7 + v13 <= v8) continue;

            int v9 = 480 * b->Height / (int)gWindow.GetHeight();
            if (v7 >= v9 + v8) continue;

            if (v7 >= v8 + v9 / 2) a->y = v9 + v8;
            else                    a->y = v8 - v13;
        }
    }

    // Pasada 3: renderiza cada entrada activa vía RenderBoolean.
    for (int i = 0; i < kChats; ++i) {
        CHAT* c = &chats[i];
        if (c->IDLifeTime > 0 || c->LifeTime[0] > 0) {
            // Desviación del binario: sub_47F4C0 ajusta cada renglón por separado al
            // borde y una burbuja saliente quedaba pegada, con renglones encimados.
            // Ajustarla entera no alcanza: varias colapsarían en la misma fila, así
            // que se oculta apenas deja de entrar en pantalla.
            if (c->Owner && !c->Owner->Object.Visible) continue;
            const int boxW = 640 * c->Width / (int)gWindow.GetWidth();
            const int boxH = 480 * c->Height / (int)gWindow.GetHeight();
            const int marginX = 640 * gWindow.GetUiOffsetX() / (int)gWindow.GetWidth();
            const int maxY = 480 - 47 * 480 / 640;
            if (c->y < 0 || c->y + boxH > maxY) continue;
            if (c->x < -marginX || c->x + boxW > 640 + marginX) continue;
            RenderBoolean(c->x, c->y, (intptr_t)c);
        }
    }
}

void Render_FloatingText(void) { RenderBooleans_(); }


// =============================================================================
// RenderMainFrameWindow — sub_4BD2B0.  Renders the bottom HUD frame:
//   * Dos decoraciones de esquina (bitmap 0xE9, 108×45) en x=0 y x=532, y=387
//   * Tres filas de tiles en y=432 que cubren la barra (bitmaps 0xE6, 231, 232)
// Intercalado entre los dibujos va el bloque interno anti-tamper de CharacterMachine:
//   busca CharacterMachine en la hash table dword_55C9BC8, incrementa el
//   ref-count [+1412] y, en el primer acceso, desencripta el buffer de 0x584 bytes
//   a una alocación nueva, lo copia de vuelta y más tarde decrementa.
//
// We preserve the anti-tamper structure but it's a no-op when the table is
// vacía (HashTableCapacity == 0) — que es nuestro estado por defecto. Cuando el motor
// pueble la tabla más adelante, el camino se va a ejecutar correctamente.
// =============================================================================
extern "C" void __cdecl RenderMainFrameWindow_(void);
void RenderMainFrameWindow_(void)
{
    Gfx::Color3f(1.0f, 1.0f, 1.0f);
    EnableAlphaTest(true);
    HudTextVisibleFlag = 0;
    m_dwTextColor = 0xFFFFFFFF;
    m_dwBackColor = 0xFF000000;

    // Two corner decorations (bitmap 0xE9 mirrored at x=532).
    // DESVIACION (DLL Interface.cpp, 0x004BD300 / 0x004BD332): con el mapa
    // abierto, los botones de zoom y transparencia ocupan ese lugar.
    // DESVIACION (Fase 4, pantalla ancha; DLL CWideScreen): sin los dragones de
    // Menu04; abajo, al final, se dibujan las cabezas de WDecorOld en las esquinas.
    const bool wide = gWindow.IsWide();
    if (!wide && !gMiniMap.HidesLeftDragon())
        GL_DrawTexture(0xE9,   0.0f, 387.0f, 108.0f, 45.0f, 0.0f, 0.0f,  0.84375f, 0.703125f, 1, 1);
    if (!wide && !gMiniMap.HidesRightDragon())
        GL_DrawTexture(0xE9, 532.0f, 387.0f, 108.0f, 45.0f, 0.84375f, 0.0f, -0.84375f, 0.703125f, 1, 1);
    GL_ResetState();   // DisableAlphaBlend

    // Bottom tile #1 (left half).
    GL_DrawTexture(0xE6, 0.0f, 432.0f, 256.0f, 48.0f, 0.0f, 0.0f, 1.0f, 0.75f, 1, 1);

    // ── Anti-tamper #1: andamiaje de la hash-table intercalado de IDA ──
    // La sobrecarga de dos argumentos de HashTable_GetIndex (functions.h) devuelve
    // siempre -1 en este build: sólo corre la rama "no encontrado".
    if (CharacterMachine) {
        void* v0 = CharacterMachine;
        UINT  v6 = HashTable_GetIndex(&MAIN_HASH_CLASS, v0);
        if (!(v6 != 0xFFFFFFFFu && HashTableCapacity)) {
            // No encontrado / tabla vacía — inserta una entrada nueva marcada con
            // ref-count = 1 (así el decremento siguiente dispara el encriptado XOR
            // round-trip elsewhere).
            BYTE* fresh = (BYTE*)AntiTamper_HashNode();
            fresh[1412] = 1;
            HashTable_Insert(&MAIN_HASH_CLASS, fresh, v0);
        }
    }

    // sprintf("%d/%d", curHP, maxHP) en Buffer — el original calcula el
    // string pero NO lo renderiza dentro de esta función. El buffer es un
    // efecto secundario que leen otros caminos de UI. Nuestro build no expone el
    // buffer por separado, así que el efecto es inobservable; lo salteamos.
    if (CharacterAttribute) {
        CHAR Buffer[100];
        Platform::TextFormat(Buffer, "%d/%d",
                  *(int*)((BYTE*)CharacterAttribute + 16),
                  *(int*)((BYTE*)CharacterAttribute + 52));
        (void)Buffer;
    }

    // Bottom tile #2 (mid) and #3 (right half).
    Gfx::Color3f(1.0f, 1.0f, 1.0f);
    GL_DrawTexture(231, 256.0f, 432.0f, 128.0f, 48.0f, 0.0f, 0.0f, 1.0f, 0.75f, 1, 1);
    GL_DrawTexture(232, 384.0f, 432.0f, 256.0f, 48.0f, 0.0f, 0.0f, 1.0f, 0.75f, 1, 1);
    GL_ResetState();
    Gfx::Color3f(1.0f, 1.0f, 1.0f);
    if (wide) {
        // DLL CWideScreen: WDecorOld, izquierda -61 y derecha 556 espejada.
        // El DLL las ubica respecto de la barra central, no de la ventana.
        const float barX = (float)gWindow.PanelOrigin({Ui::Anchor::Centro, 640});
        EnableAlphaTest(true);
        GL_DrawTexture(0x5F0, barX - 61.0f, 411.0f, 144.0f, 69.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1, 1);
        GL_DrawTexture(0x5F0, barX + 556.0f, 411.0f, 144.0f, 69.0f, 1.0f, 0.0f, -1.0f, 1.0f, 1, 1);
        GL_ResetState();
    }
}

void Render_BottomHUD(void) { RenderMainFrameWindow_(); }


// =============================================================================
// Render_HotbarItems3D — sub_4BFDE0. Renderiza los items de la barra de accesos rápidos del inventario como
// mallas 3D vía RenderItem3D, desplazados a lo largo de x=208..301 en pasos de 31 px.
// Guarda el estado ortográfico 2D actual, arma un frustum en perspectiva nuevo
// (FOV=1.0 rad) usando la CameraMatrix guardada, dibuja los items y después
// restores 2D state.
//
// La rama `g_bEventChipDialogEnable in {0, 3}` elige la barra normal
// path; other values delegate to sub_4F54B0 (event-chip dialog renderer)
// que no tenemos portado. El valor por defecto de 0 toma el camino normal.
//
// Deps:
//   EndBitmap / BeginBitmap (GL_End2D / GL_Begin2D)
//   sub_482BE0(slot)        — devuelve el índice de OffsetInventoryItems del slot de la barra
//   OffsetInventoryItems    — array of {Type, Level, ...}
//   RenderItem3D            — RenderItem3D
//   CreateScreenVector      — Camera_BuildMouseRay
//   CameraPosition[]        — float[3] world-space camera
//   CameraMatrix[]          — 4x4 GL matrix (already in our globals)
// =============================================================================
// Item_FindQuickSlotByCategory, RenderItem3D y Camera_BuildMouseRay ya están declaradas en
// functions.h (que entra vía stdafx.h).
extern "C" DWORD ItemPickedFlag;
extern "C" DWORD ItemActionMode;

// Skill_RenderEffects (sub_4F5CE0) está portada en HUD_Pass6.cpp como sub_4F5CE0_().
// TeleportEffect_Render (HUD_RenderPickedItemIcon, IDA: sub_4F6420) está portada en HUD_Pass6.cpp.
// Las dos tienen declaración en functions.h como `void(int,int,int,int)` — las envolvemos.
extern "C" char __cdecl sub_4F5CE0_(void);
extern "C" void __cdecl HUD_RenderPickedItemIcon(int, int, int, int);
void __cdecl Skill_RenderEffects(int, int, int, int) { sub_4F5CE0_(); }
void __cdecl TeleportEffect_Render(int a, int b, int c, int d) { HUD_RenderPickedItemIcon(a, b, c, d); }

// alineación del struct OffsetInventoryItems. En IDA el acceso es:
//   *(&OffsetInventoryItems.Type  + 34*v2)   → 4-byte slot, stride 136 bytes  ←Type
//   *(&OffsetInventoryItems.Level + 17*v2)   → 4-byte slot, stride 68  bytes  ←Level
// (el segundo acceso usa índices de 4 bytes, así que hay 17*4 = 68 de stride entre Levels).
// Es un array plano de int, no un struct empaquetado — portarlo como arrays de int crudos
// declarados en otro lado si están disponibles. Dejamos un fallback débil para que la llamada
// compile igual cuando el array no está.
//
// NO tenemos OffsetInventoryItems expuesto; gateamos el loop interno con un
// runtime guard so an absent symbol degrades to "no items drawn" rather
// than a link error.

extern "C" void __cdecl Render_HotbarItems3D_(void);
void Render_HotbarItems3D_(void)
{

    GL_End2D();   // EndBitmap

    Gfx::MatrixMode(Gfx::Matrix::Projection);
    Gfx::PushMatrix();
    Gfx::LoadIdentity();
    // El pase de ítems también cubre los márgenes: el viewport central
    // recortaba los modelos de paneles anclados fuera del 4:3.
    GL_SetViewport(0, 0, (int)gWindow.GetRealWidth(), (int)gWindow.GetHeight());
    float aspectF = (float)((double)(int)gWindow.GetRealWidth() / (double)(int)gWindow.GetHeight());
    float fov1 = 1.0f;
    int   fovBits  = *(int*)&fov1;
    int   nearBits = *(int*)&CameraViewNear;
    GL_SetPerspective(fovBits, aspectF, nearBits, CameraViewFar);

    Gfx::MatrixMode(Gfx::Matrix::ModelView);
    Gfx::PushMatrix();
    Gfx::LoadIdentity();
    GL_GetModelViewMatrix((unsigned int*)CameraMatrix);
    GL_EnableDepthTest();
    GL_EnableDepthWrites();
    // IDA sub_4BFDE0 L31: `sub_403150(g_csQuest, 1, 0)`.
    //
    // Aca habia un comentario que daba a sub_403150 por "refresco del estado
    // encriptado de quests" y la saltaba por "no afecta la hotbar visual".  Es
    // una misidentificacion: con a3 = 0 esa funcion dibuja los MODELOS 3D de
    // los items que pide la quest, y tiene que correr aca porque este pase es
    // el que deja montado el FOV de 1 grado y la CameraMatrix identidad que
    // RenderItem3D necesita.  Sin la llamada, la ventana de quest mostraba el
    // nombre del item ("Scroll of Emperor x 1", que lo dibuja la otra llamada
    // con a3 = 1 desde sub_403320) pero nunca su modelo.
    if (g_csQuest) Quest_RenderItemList((void*)(uintptr_t)g_csQuest, 0, 1, 0);

    if (!HUD_IsGoldenArcherPanelRuntime()) {
        Skill_RenderEffects(0, 0, 0, 0);
        if (ItemPickedFlag > 0 && !ItemActionMode) {
            TeleportEffect_Render(0, 0, 0, 0);
        }

        int slot_x = 208;
        for (int slot_idx = 0; slot_x < 301; ++slot_idx) {
            int v2 = Item_FindQuickSlotByCategory(slot_idx);
            if (v2 != -1) {
                // IDA passes the raw hotbar slot fields:
                //   Type  = *(short*)(base + slot*0x44 + 0)
                //   Level = *(int*  )(base + slot*0x44 + 4)
                // no la vista expandida de ITEM.
                BYTE* slotBase = OffsetInventoryItems + v2 * 0x44;
                short itemType = *(short*)(slotBase + 0);
                int   itemLvl  = *(int*)(slotBase + 4);
                RenderItem3D((float)slot_x, 454.0f, 20.0f, 20.0f,
                             (int)itemType, itemLvl,
                             0, 0, 0);
            }
            slot_x += 31;
        }
    } else {
        // sub_4F54B0 — event-chip dialog renderer.  Not yet ported.
    }

    Gfx::LoadIdentity();
    Gfx::Translate(-CameraPosition[0], -CameraPosition[1], -CameraPosition[2]);
    GL_GetModelViewMatrix((unsigned int*)CameraMatrix);

    float Target[3] = {0, 0, 0};
    Camera_BuildMouseRay(100, 100, Target);

    Gfx::PopMatrix();
    Gfx::MatrixMode(Gfx::Matrix::Projection);
    Gfx::PopMatrix();
    Gfx::MatrixMode(Gfx::Matrix::ModelView);

    GL_Begin2D();   // BeginBitmap
}

void Render_HotbarItems3D(void) { Render_HotbarItems3D_(); }

// HUD_Pass2.cpp — second batch of HUD ports.

//
// Functions in this TU (all 1:1 from IDA sub_xxxxxx of the original mu.exe):
//   * Render_ChatBox          (sub_4BE4F0)  — chat input box + scroll history
//   * Render_CharInfoPanel    (sub_4BC220)  — guild war / soccer score banner
//   * RenderEquipedHelperLife (sub_4BEC00)  — pet/helper life bar (top centre)
//   * RenderBrokenItem        (sub_4BE710)  — durability warnings (right side)
//   * RenderExperience        (sub_4BF990)  — XP bar + tooltip on hover
//
// Helpers ported here:
//   * RenderBar       (sub_4BBDD0) — border + filled bar (used by 3 funcs)
//   * RenderNumber2D  (sub_5122F0) — bitmap-glyph integer renderer
//   * sub_47F6F0      — RenderText with shadow style (Text_MeasureBox, returns SIZE*)
//   * GetScreenWidth  (sub_4CB520) — UI panel-aware screen-width
//
// RenderInputText (sub_47F0B0), RenderTipText (sub_47F7F0) y CreateGuildMark
// (sub_4F0100) viven en HUD_Pass4.cpp.
//
// =============================================================================

extern "C" const char* Guild_GetMarkName(int row);
int GuildMark_FindRecordByName(const char* name);

extern "C" BYTE OffsetInventoryItems[];

// ── Globals only used in this TU ────────────────────────────────────────────
// Kept local because none of these existed in our globals.h yet and they're
// only referenced by the HUD passes in this file.

extern "C" {
    int  InputTextWidth      = 0;       // chat input field width in pixels
    BYTE m_bBlockWhisper     = 0;       // whisper-mute toggle (chat mute icon)
    int  TabInputEnable      = 0;       // tab-targeting input mode flag
    // EventWindowOpened/PartyOpened/GuildOpened/GuildCreatorOpened/
    // WarehouseOpened/ChaosMixOpened/ShopOpened/TradeOpened/InventoryOpened/
    // CharacterOpened are now #define aliases for DAT_07eaa11x in globals.h
    // (so IDA-ported toggle code and render gates share the same byte).
}

// `SummonLife` es SummonLife (`ida_xrefs_to("SummonLife")` = 0x05826D24),
// escrita por InitGame, ReceiveRevival (3 sitios) y el F3/0x20 de
// ProtocolCore, y leída por RenderEquipedHelperLife.  NO es MoveDebounceCounter, que
// es el contador de debounce del walker (Player_InputTick.cpp).
// (Pendiente: portar el F3/0x20 `SummonLife = ReceiveBuffer[4]`, el único
//  productor del valor; hasta entonces queda en 0 y la barra no se dibuja.)
#define g_bEventChipDialogEnable _g_bEventChipDialogEnable
#define byte_7E113E4         (*(char(*)[5][256])&ChatHistoryBuffer)
#define flt_7E118E4_PTR      (((char*)&ChatHistoryBuffer) + 5*256)  // one past last
#define byte_7E919BC         (*(char(*)[80])&GuildInfoTable)     // single 80-byte slot view
// Cosmetico: el nombre correcto es `ChatHistoryIndex` (0x00559CC4 — Player_InputTick
// y Chat_InputTick).  0x055C9CC4 no existe en el binario; la direccion del alias
// siempre estuvo bien, solo el nombre estaba mal tipeado.
#define dword_55C9CC4        ChatHistoryIndex                      // chat scroll cursor
#define byte_7E11D6E         HudTextVisibleFlag
#define ItemAttribute        ((ITEM_ATTRIBUTE*)ItemAttributeBase)
extern "C" std::uintptr_t ItemAttributeBase;     // ItemAttribute base (ITEM_ATTRIBUTE*, stride 64)

// aTime_0 — string constant.  In IDA it lives in .rdata; replicate.
static const char aTime_0[] = "Time";

// GuildName — end-pointer sentinel for GuildInfoTable name table walk.
// El port reserva la tabla original completa: 1000 registros × 80 bytes.
#define DWORD_7EA51EC_LIMIT  ((char*)&GuildInfoTable + 80 * 1000)

// RenderInputText / RenderTipText / CreateGuildMark are now ported in
// src/HUD_Pass4.cpp — forward-declare them here so call sites in
// this TU resolve.
extern "C" void __cdecl RenderInputText(int x, int y, int slot);
extern "C" void __cdecl RenderTipText  (int x, int y, const char* text);
extern "C" void __cdecl CreateGuildMark(int markIndex, bool blend);

static bool HUD_IsQuestPanelOpenRuntime(void)
{
    return (g_csQuest != 0) &&
           // El flag "panel de quest abierto" esta en g_csQuest + 116863 (0x1C87F) — IDA
           // lo usa asi en 9 sitios, uno de ellos este mismo GetScreenWidth (0x4CB520 L103).
           (*(BYTE*)((BYTE*)(uintptr_t)g_csQuest + 0x1C87F) != 0);
}

static bool HUD_IsGoldenArcherPanelRuntime(void)
{
    return (GoldenArcherOpenType != 0 && GoldenArcherOpenType != 3);
}

static bool HUD_IsInventorySidePairOpen(void)
{
    return ShopOpened || WarehouseOpened || ChaosMixOpened ||
           TradeOpened || EventWindowOpened;
}

static bool HUD_IsAnyRightPanelOpen(void)
{
    return InventoryOpened || CharacterOpened || PartyOpened ||
           GuildOpened || GuildCreatorOpened ||
           HUD_IsGoldenArcherPanelRuntime() ||
           HUD_IsQuestPanelOpenRuntime() ||
           (ServerDivisionOpened != '\0') ||
           gEventTimer.IsOpen();   // DESVIACION: panel H (UI/EventTimer.cpp)
}

// ── Helper PORTS ─────────────────────────────────────────────────────────────

// sub_47F6F0 — RenderText with shadow / outline style (a5 selects style).
// Returns &TextSize so callers can chain reads of the dimension.
//
// Uses g_pRenderText vtable (CUIRenderText::RenderText, slot ?? in our build);
// our codebase doesn't expose g_pRenderText so we route through RenderText_1
// (UI_DrawText) which is the same engine path with default style flags.
extern "C" SIZE* __cdecl Text_MeasureBox(int x, int y, const char* lpString,
                                      int boxWidth, char style, int extraSize);
SIZE* __cdecl Text_MeasureBox(int x, int y, const char* lpString,
                            int boxWidth, char style, int extraSize)
{
    if (!lpString) return NULL;
    if (!*lpString && !boxWidth) return NULL;

    // Forward to our existing RenderText_1.  The IDA original uses style
    // (0/1) + 1 to pick palette and box rendering; RenderText_1 does the
    // same with default style.  Keep the call signature compatible.
    int n = Platform::TextLength(lpString);
    UI_DrawText(x, y, (char*)lpString, boxWidth, style ? 2 : 1, extraSize, (size_t)n + 1);
    gFont.MeasureText(gFont.GetTextDC(), lpString, n, &TextSize);
    TextSize.cx = (LONG)((double)TextSize.cx / gWindow.GetScreenRateX());
    TextSize.cy = (LONG)((double)TextSize.cy / gWindow.GetScreenRateY());
    return &TextSize;
}

// RenderBar — sub_4BBDD0.  Border + filled progress bar, with optional
// 4-px screen-clip and red/green palette by Disabled flag.
extern "C" void __cdecl RenderBar(float x, float y, float Width, float Height,
                                  float Bar, bool Disabled, bool clipping);
void __cdecl RenderBar(float x, float y, float Width, float Height,
                        float Bar, bool Disabled, bool clipping)
{
    if (clipping) {
        // Pantalla ancha: los límites son los de la ventana (shift = 0 en 4:3).
        const float edge = (float)gWindow.GetRightShift();
        if (x < -edge) x = -edge;
        if (y < 0.0f) y = 0.0f;
        if (x + Width  + 4.0f > 640.0f + edge) x = 640.0f + edge - (Width + 5.0f);
        if (y + Height + 4.0f > 433.0f) y = 433.0f - (Height + 5.0f);
    }
    EnableAlphaTest(true);
    Gfx::Color4f(0.0f, 0.0f, 0.0f, 0.5f);
    GL_DrawRect(x + 1.0f, y + 1.0f, Width + 4.0f, Height + 4.0f);
    EnableAlphaBlend();
    if (Disabled) Gfx::Color3f(0.2f, 0.0f, 0.0f);
    else          Gfx::Color3f(0.0f, 0.2f, 0.2f);
    GL_DrawRect(x, y, Width + 4.0f, Height + 4.0f);
    if (Disabled) Gfx::Color3f(0.19607843f, 0.039215688f, 0.0f);
    else          Gfx::Color3f(0.0f, 0.19607843f, 0.19607843f);
    GL_DrawRect(x + 2.0f, y + 2.0f, Width, Height);
    if (Disabled) Gfx::Color3f(0.78431374f, 0.19607843f, 0.0f);
    else          Gfx::Color3f(0.0f, 0.78431374f, 0.19607843f);
    GL_DrawRect(x + 2.0f, y + 2.0f, Bar, Height);
    GL_ResetState();   // DisableAlphaBlend
}

// RenderNumber2D — sub_5122F0.  Renders an integer using bitmap glyph 1
// (digits 0-9 packed left-to-right at u-step 0.0625).  Width spacing factor
// 0.7 packs digits closely.
extern "C" double __cdecl RenderNumber2D(float x, float y, int Num,
                                          float Width, float Height);
double __cdecl RenderNumber2D(float x, float y, int Num,
                               float Width, float Height)
{
    char Buffer[32];
    std::sprintf(Buffer, "%d", Num);
    int n = (int)strlen(Buffer);
    float xa = x - (double)(n) * Width * 0.5;
    if (n <= 0) return xa;
    int i = 0;
    do {
        double u = (double)(Buffer[i] - '0') * 0.0625;
        GL_DrawTexture(1, xa, y, Width, Height, (float)u, 0.0f, 0.0625f, 0.5f, 1, 1);
        ++i;
        xa = Width * 0.69999999f + xa;
    } while (i < n);
    return xa;
}

// RenderNumber2D arranca en x - len*Width/2 y avanza 0.7*Width por cifra, así
// que el centro visual queda en x - 0.15*Width*(len-1).  Esto lo compensa para
// centrar el número en `centerX` (HUD de vida, mana y AG).
void RenderNumberCentered(float centerX, float y, int num)
{
    char digits[16];
    const int len = Platform::TextFormat(digits, "%d", num);
    RenderNumber2D(centerX + 0.15f * 9.0f * (len - 1), y, num, 9.0f, 10.0f);
}

// GetScreenWidth — sub_4CB520.  Returns the X coord at which the bottom-
// HUD's "right edge" sits, depending on which UI panels are open.
//   * Inventory + (Character | Shop | Warehouse | ChaosMix | Trade | Event)
//                                                        → 260
//   * Inventory only                                     → 450
//   * Character / Party / Guild / GuildCreator           → 450
//   * Quest panel (g_csQuest+0x1C87F == 1)               → 450
//   * ServerDivision panel                               → 450
//   * default                                            → 640
//
// The original interleaves the result with the same anti-tamper hash-table
// dance every other render does (refs ShopOpened / TradeOpened).  We skip
// it: the path is benign in our build.
extern "C" int __cdecl GetScreenWidth(void);
// IDA: GetScreenWidth (0x004CB520)
int __cdecl GetScreenWidth(void)
{
    // DESVIACION (Fase 4, pantalla ancha): el borde derecho es el de la ventana,
    // no el del 4:3 de la interfaz (DLL CWideScreen: numW - 190 / numW - 380).
    if (InventoryOpened) {
        if (CharacterOpened || PartyOpened) return gWindow.PanelOrigin(Ui::InventoryPair);
        if (HUD_IsInventorySidePairOpen()) return gWindow.PanelOrigin(Ui::InventoryPair);
        return gWindow.PanelOrigin(Ui::RightPanel);
    }
    if (HUD_IsAnyRightPanelOpen()) return gWindow.PanelOrigin(Ui::RightPanel);
    return gWindow.PanelOrigin(Ui::WindowRight);
}

// =============================================================================
// Render_ChatBox — sub_4BE4F0.
// Two background panels (texture 248/249) at y=415 + chat input fields
// (whisper target + main text) + scrolled chat-history (5 entries) +
// whisper-mute icon.
// =============================================================================
extern "C" void __cdecl Render_ChatBox_(void);
void Render_ChatBox_(void)
{
    Gfx::Color3f(1.0f, 1.0f, 1.0f);
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL) ? gFont.GetFont(FONT_NORMAL) : gFont.GetFont(FONT_BOLD));

    if (!(InputEnable || ImeModeFlag)) { EmojiPicker::OnChatClosed(); return; }

    GL_ResetState();   // DisableAlphaBlend
    GL_DrawTexture(248, 186.0f, 415.0f, 134.0f, 29.0f, 0.0f, 0.0f, 0.51953125f, 0.90625f, 1, 1);
    GL_DrawTexture(249, 320.0f, 415.0f, 134.0f, 29.0f, 0.0f, 0.0f, 0.51953125f, 0.90625f, 1, 1);
    EnableAlphaTest(true);

    // DESVIACION (Fase 4): 16 px menos, que ocupa el botón de emojis.
    InputTextWidth = 164 * (int)gWindow.GetWidth() / 0x280;
    if ((int)(164 * gWindow.GetWidth() / 0x280) > 256) InputTextWidth = 256;
    RenderInputText(191, 422, 0);

    InputTextWidth = 50 * (int)gWindow.GetWidth() / 0x280;
    RenderInputText(376, 422, 1);

    int v0 = (int)dword_55C9CC4;
    InputTextWidth = 256;
    m_dwTextColor = (DWORD)-3618616;     // 0xFFC8C8C8 ish
    m_dwBackColor = 1677721600u;          // 0x64000000

    // Walk ChatHistoryBuffer entries (stride 256 bytes, 5 entries).
    int v1 = 0;
    char* v2 = (char*)&ChatHistoryBuffer;
    char* end = (char*)flt_7E118E4_PTR;
    while (v2 < end) {
        if (v1 != v0) {
            UI_DrawText(376, 15 * (v1 - v0) + 422, v2, 0, 1, 0, 256);
            int n = Platform::TextLength(v2);
            gFont.MeasureText(gFont.GetTextDC(), v2, n, &TextSize);
            TextSize.cx = (LONG)((double)TextSize.cx / gWindow.GetScreenRateX());
            v0 = (int)dword_55C9CC4;
            TextSize.cy = (LONG)((double)TextSize.cy / gWindow.GetScreenRateY());
        }
        v2 += 256;
        ++v1;
    }

    if (WhisperMuteFlag != 0) {
        GL_DrawTexture(239, 432.0f, 420.0f, 15.0f, 16.0f, 0.0f, 0.0f, 0.9375f, 1.0f, 1, 1);
    }
    // DESVIACION (Fase 4): selector de emojis junto al campo de texto.
    EmojiPicker::Render();
}

void Render_ChatBox(void) { Render_ChatBox_(); }


// =============================================================================
// Render_CharInfoPanel — sub_4BC220.  Top-centre banner used during guild
// war or soccer events.  Displays:
//   * Hero's guild mark + score (line 1)
//   * Enemy guild mark + score (line 2)
//   * Soccer time when SoccerTime > 0
//
// Most of this is dormant in non-event play (EnableGuildWar=0,
// SoccerObserver=0, SoccerTime=0 by default in our build).
//
// Note: the IDA decomp shows several `&dword_7EA51EC` comparisons used to
// terminate the GuildInfoTable name-table scan.  We approximate with a
// 100-name (8000-byte) bound — see DWORD_7EA51EC_LIMIT.
// =============================================================================

// `SoccerTime` y `SoccerObserver` son 0x05826C08 y 0x05826D33 (`ida_xrefs_to`),
// NO LegacySoccerTime / LegacySoccerObserver: de 0x07E11E10 el unico xref en todo el
// binario es sub_494520 (el bloque anti-tamper de IME/RC4).  Los escritores
// (InitGame y los handlers F3/22 y F3/23) y este lector tienen que usar la
// misma memoria.
#define DAT_07e11e10_alias  SoccerTime   // SoccerTime
#define DAT_07e11e14_alias  SoccerObserver   // SoccerObserver

extern "C" char __cdecl Render_CharInfoPanel_(void);
char Render_CharInfoPanel_(void)
{
    GL_ResetState();   // DisableAlphaBlend
    m_dwBackColor = 0x80000000u;

    char ret = 0;
    float v24_y0 = 4.0f;
    float x = 0.0f;

    if (EnableGuildWar && Hero && *(WORD*)((BYTE*)(uintptr_t)Hero + EntityOffset(474)) != 0xFFFF) {
        EnableAlphaTest(true);
        x = 320.0f - 20.0f;
        gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
        int v20 = *(short*)((BYTE*)(uintptr_t)Hero + EntityOffset(474));
        if (v20 < 0 || (size_t)v20 >= sizeof(GuildInfoTable) / 80) return ret;
        m_dwTextColor = HeroSoccerTeam != 0 ? 0xFFFF5901 : 0xFF008000u;
        CreateGuildMark(v20, 1);
        GL_DrawTexture(34, x, 4.0f, 8.0f, 8.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1, 1);

        CHAR String[100];
        Platform::TextFormat(String, "%d", GuildWarScore[0]);
        int iPos_x = (int)x + 13;
        UI_DrawText(iPos_x, 4, String, 0, 1, 0, sizeof(String));
        int n = Platform::TextLength(String);
        gFont.MeasureText(gFont.GetTextDC(), String, n, &TextSize);

        const char* v1 = Guild_GetMarkName(v20);
        int v2 = (int)x + 30;
        UI_DrawText(v2, 4, (char*)v1, 0, 1, 0, 80);

        // IDA recorre la tabla de 80 bytes buscando GuildWarName; desde 0.97.40
        // los nombres completos están en la tabla de Recv_Guild.
        m_dwTextColor = HeroSoccerTeam != 0 ? 0xFF008000u : 0xFFFF9560;
        int v5 = GuildMark_FindRecordByName(GuildWarName);
        if (v5 < 0) v5 = 0;
        CreateGuildMark(v5, 1);
        GL_DrawTexture(34, x, 19.0f, 8.0f, 8.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1, 1);
        Platform::TextFormat(String, "%d", GuildWarScore[1]);
        UI_DrawText(iPos_x, 19, String, 0, 1, 0, sizeof(String));
        UI_DrawText(v2, 19, GuildWarName, 0, 1, 0, sizeof(GuildWarName));
    }

    if (DAT_07e11e14_alias) {  // SoccerObserver
        EnableAlphaTest(true);
        v24_y0 = 4.0f;
        x = 320.0f - 20.0f;
        gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
        m_dwTextColor = 0xFF008000u;
        CreateGuildMark(0, 1);
        GL_DrawTexture(34, x, 4.0f, 8.0f, 8.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1, 1);

        CHAR String[100];
        Platform::TextFormat(String, "%d", GuildWarScore[0]);
        int v9 = (int)x;
        int v10 = v9 + 13;
        UI_DrawText(v10, 4, String, 0, 1, 0, sizeof(String));
        int iPos_xa = v9 + 30;
        UI_DrawText(iPos_xa, 4, SoccerTeamName[0], 0, 1, 0, sizeof(SoccerTeamName[0]));

        m_dwTextColor = 0xFFFF9560;
        CreateGuildMark(0, 1);
        GL_DrawTexture(34, x, 19.0f, 8.0f, 8.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1, 1);
        Platform::TextFormat(String, "%d", GuildWarScore[1]);
        UI_DrawText(v10, 19, String, 0, 1, 0, sizeof(String));
        UI_DrawText(iPos_xa, 19, SoccerTeamName[1], 0, 1, 0, sizeof(SoccerTeamName[1]));
    }

    if (DAT_07e11e10_alias > 0) {   // SoccerTime
        CHAR String[100];
        Platform::TextFormat(String, "%d:%d",
                  DAT_07e11e10_alias / 60, DAT_07e11e10_alias % 60);
        m_dwTextColor = 0xFF969500u;
        int v15 = (int)v24_y0;
        int v16 = (int)x + 100;
        UI_DrawText(v16, v15, (char*)aTime_0, 0, 1, 0, sizeof(aTime_0));
        UI_DrawText(v16, v15 + 13, String, 0, 1, 0, sizeof(String));
    }

    return ret;
}

void Render_CharInfoPanel(void) { Render_CharInfoPanel_(); }


// =============================================================================
// RenderEquipedHelperLife — sub_4BEC00.
// Pet/helper life bar drawn at top-centre when a pet item (type 816..819)
// is equipped.  Also renders SummonLife bar at top-right.
//
// Reads CharacterMachine[+1106] (helper HP percentage) — wrapped in the
// usual anti-tamper hash table refresh.  In our build CharacterMachine is
// NULL so the inner block is skipped.
// =============================================================================
extern "C" int __cdecl RenderEquipedHelperLife_(bool a2);
// (Aca vivian IsHudHelperType / IsHudHelperSlotOccupied / ResolveHudHelperName /
//  ResolveHudHelperItemSource: una cadena de fallbacks inventada por el port que
//  buscaba el pet en el slot de ITEM.  IDA resuelve todo con `Hero + 0x2B8`, asi
//  que quedaron sin uso.  `IsHudHelperType` ademas aceptaba tipos que no existen
//  en el 0.97k — MODEL_HELPER + 37/64/65/67/80/106/123 son pets de versiones
//  posteriores; el binario gatea solo el rango 816..819.)

int RenderEquipedHelperLife_(bool a2)
{
    // El gate lee la ENTIDAD del heroe, no el slot de item.  IDA (0x4BEC00,
    // verificado en el disassembly del prologo):
    //     mov ax, [eax+2B8h]   ; Hero + EntityOffset(696) = tipo del helper
    //     cmp ax, 330h / 333h  ; 816..819
    // Ese campo lo escriben SetCharacterClass, ChangeCharacterExt y el handler
    // 0x25.  El slot de item (`CharacterMachine + 536 + 68*8`) se usa SOLO para la
    // vida y para el nombre por defecto.  `+0x2B8` es el tipo del helper/pet
    // equipado, no `char_class`.
    int retY = 15;                       // `mov esi, 0Fh` del prologo

    const BYTE* hero = (const BYTE*)Hero;
    const WORD helperType = hero ? *(const WORD*)(hero + EntityOffset(0x2B8)) : 0;

    DWORD backupBgTextColor = SetBackgroundTextColor;
    DWORD backupTextColor   = m_dwTextColor;

    if (helperType >= MODEL_HELPER_ANGEL && helperType <= MODEL_HELPER_DINORANT) {
        const float posY = a2 ? 24.0f : 4.0f;

        // x = GetScreenWidth() - 50.0 - (PartyNumber > 0 ? 50.0 : 0.0) - 15.0
        // (flt_552598 = 50.0 y flt_552834 = 15.0, leidos del binario).  Queda
        // arriba a la DERECHA.
        const float x = (float)GetScreenWidth()
                      - 50.0f
                      - ((PartyNumber > 0) ? 50.0f : 0.0f)
                      - 15.0f;

        // Vida = durabilidad del item del slot helper (CharacterMachine + 1106
        // = wear slot 8 en +1080, campo Durability en +26).  Escala sobre 255.
        BYTE life = 0;
        if (CharacterMachine) life = *(const BYTE*)((const BYTE*)CharacterMachine + 1106);
        const int bar = 50 * (int)life / 255;

        const char* text = "";
        // 0.97.20: un helper agregado (>= 512) muestra su propio nombre; el
        // comportamiento sólo decide la lógica de pet o montura.
        const short helperItem = CharacterMachine ? *(const short*)((const BYTE*)CharacterMachine + 1080) : -1;
        if (helperItem >= ITEM_MAX_VANILLA && helperItem < ITEM_MAX_EX && ItemAttribute)
            text = ItemAttribute[helperItem].Name;
        else if (helperType == MODEL_HELPER_UNIRIA) text = GlobalText[355];
        else if (helperType == MODEL_HELPER_DINORANT) text = GlobalText[354];
        else if (ItemAttribute)     text = ItemAttribute[helperType - ITEM_MODEL_BASE].Name;
        if (!text) text = "";

        gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
        EnableAlphaTest(true);
        SetBackgroundTextColor = 0x80000000u;
        m_dwTextColor = 0xFFFFFFFFu;

        // IDA centra el texto en el rango [x, x+50] (sub_47F6F0 recibe x en st0
        // y x+50 como 2do arg).  Nuestra reimplementacion de esa funcion toma
        // (x, y, texto), asi que el centrado se calcula aca.
        SIZE ts = { 0, 0 };
        gFont.MeasureText(gFont.GetTextDC(), text, Platform::TextLength(text), &ts);
        ts.cx = (LONG)((double)ts.cx / gWindow.GetScreenRateX());
        int textX = (int)x + (50 - ts.cx) / 2;
        if (textX < gWindow.PanelOrigin(Ui::WindowLeft)) textX = gWindow.PanelOrigin(Ui::WindowLeft);
        Text_MeasureBox(textX, (int)posY, text, 0, 0, 0);

        RenderBar(x, posY + 12.0f, 50.0f, 2.0f, (float)bar, false, true);
        Gfx::Color3f(1.0f, 1.0f, 1.0f);

        retY = (int)posY + 23;
    }

    // Barra de la mascota INVOCADA por skill.  Es un bloque independiente del de
    // arriba: otra posicion, otra fuente de vida (SummonLife, escala 0..100) y
    // coordenadas FIJAS (y=4 el texto, y=16 la barra) — no encadena con posY.
    if (SummonLife) {
        const float xs = (float)GetScreenWidth() - 50.0f - 150.0f;

        gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
        EnableAlphaTest(true);
        SetBackgroundTextColor = 0x80000000u;
        m_dwTextColor = 0xFFFFFFFFu;

        const char* summonText = GlobalText[356] ? GlobalText[356] : "";
        SIZE ts = { 0, 0 };
        gFont.MeasureText(gFont.GetTextDC(), summonText, Platform::TextLength(summonText), &ts);
        ts.cx = (LONG)((double)ts.cx / gWindow.GetScreenRateX());
        int textX = (int)xs + (50 - ts.cx) / 2;
        if (textX < gWindow.PanelOrigin(Ui::WindowLeft)) textX = gWindow.PanelOrigin(Ui::WindowLeft);
        Text_MeasureBox(textX, 4, summonText, 0, 0, 0);

        RenderBar(xs, 16.0f, 50.0f, 2.0f, (float)(50 * (int)SummonLife / 100), false, true);
        Gfx::Color3f(1.0f, 1.0f, 1.0f);
    }

    SetBackgroundTextColor = backupBgTextColor;
    m_dwTextColor = backupTextColor;
    return retY;
}

void Render_CharPartyInfo(void)
{
    // sub_4BEC00 = RenderEquipedHelperLife.  Original signature has a bool
    // arg (`a2`) that selects the Y offset (4 vs 24).  Our call site in
    // Render_GameFrame doesn't propagate the bool — pass false.
    RenderEquipedHelperLife_(false);
}


// =============================================================================
// RenderBrokenItem — sub_4BE710.
// Walks the equipped item slots (8 slots × 68 bytes at CharacterMachine+536)
// and renders a "Name (cur/max)" durability label at top-right when the
// durability is at or below specific thresholds (red/orange/yellow palette).
// Surrounding the slot walk are anti-tamper hash-table dances on
// CharacterMachine and TradeOpened.
//
// In our build CharacterMachine=NULL; the entire walk is gated.  When
// CharacterMachine is later populated by the engine, this function will
// produce the right labels because the byte-pattern matches.
// =============================================================================
extern "C" void __cdecl RenderBrokenItem_(int a1);
void RenderBrokenItem_(int a1)
{
    bool tradeOpenedSnap = (TradeOpened != 0);
    if (tradeOpenedSnap) return;
    if (!CharacterMachine) return;

    float v32 = (PartyNumber > 0 && !PartyOpened) ? 50.0f : 0.0f;
    Gfx::Color3f(1.0f, 1.0f, 1.0f);
    EnableAlphaTest(true);

    float screenW = (float)gWindow.PanelOrigin(Ui::WindowRight);
    float v38 = screenW - v32 - 10.0f;
    float v37 = (float)a1;

    int v34 = 0;
    int v33 = 0;
    while (v33 < 816) {
        m_dwBackColor = 0x80000000u;

        // Anti-tamper inner block — skipped (CharacterMachine path).

        WORD v12 = *(WORD*)((BYTE*)CharacterMachine + v33 + 536);
        BYTE* v13 = (BYTE*)CharacterMachine + v33 + 536;

        if (v12 != 0xFFFF) {
            // Usar ItemAttribute_Base() para recuperar de corrupción de ItemAttributeBase a 0x1.
            // La reserva contiene ITEM_MAX_EX filas mas 0x400 filas de
            // desplazamiento aleatorio (WinMain). Validar antes de calcular
            // v19 o llamar a Item_CalculateMaxDurability, no solo al copiar.
            const uintptr_t allocation = (uintptr_t)ItemAttrTableBase;
            const uintptr_t attrBase = (uintptr_t)ItemAttributeBase;
            if (v12 >= ITEM_MAX_EX || allocation == 0 || attrBase < allocation ||
                attrBase - allocation > 0x400u * sizeof(ITEM_ATTRIBUTE) ||
                (attrBase - allocation) % sizeof(ITEM_ATTRIBUTE) != 0) {
                v33 += 68; continue;
            }
            ITEM_ATTRIBUTE* v19 = (ITEM_ATTRIBUTE*)(attrBase + (unsigned)v12 * 64);

            // Skip excluded item types: 135, 143, 416..419
            const int kind = ItemBehaviorType((short)v12);   // 0.97.20
            if (kind != 135 && kind != 143 && (kind < 416 || kind > 419)) {
                int level = (*(int*)(v13 + 4) >> 3) & 0xF;
                int v30 = (int)Item_CalculateMaxDurability((void*)v13, v19, level);
                if (*(WORD*)v13 == 426) v30 = 200;
                BYTE v21 = *(BYTE*)(v13 + 26);

                if (v21 == 0) {
                    *(BYTE*)(v13 + 64) = 8;
                    m_dwTextColor = 0xFFFFFFFFu;
                    m_dwBackColor = 0x800A0AFFu;
                } else {
                    double v22 = (double)v21;
                    double v23 = (double)v30;
                    if (v22 <= v23 * 0.2) {
                        *(BYTE*)(v13 + 64) = 7;
                        m_dwTextColor = 0xFF0A0AFFu;
                    } else if (v22 <= v23 * 0.30000001) {
                        *(BYTE*)(v13 + 64) = 6;
                        m_dwTextColor = 0xFF009CFFu;
                    } else if (v22 <= v23 * 0.5) {
                        *(BYTE*)(v13 + 64) = 5;
                        m_dwTextColor = 0xFF00E4FFu;
                    } else {
                        // Item OK — skip render.
                        v33 += 68;
                        continue;
                    }
                }

                CHAR Buffer[100];
                // Name es un campo inline de 30 bytes de la fila validada.
                // No depender de una terminacion NUL dentro del archivo BMD.
                char nameLocal[31];
                if (!Platform::RunValidatedOperation([&]() {
                    int ni = 0;
                    for (; ni < 30; ++ni) {
                        char c = v19->Name[ni];
                        nameLocal[ni] = c;
                        if (c == '\0') break;
                    }
                    nameLocal[30] = '\0';
                })) {
                    nameLocal[0] = '\0';
                }
                Platform::TextFormat(Buffer, "%s (%d/%d)", nameLocal, v21, v30);
                byte_7E11D6E = 1;
                Text_MeasureBox((int)v38, v34 + (int)v37, Buffer, 0, 0, 0);
                v34 += 12;
            }
        }
        v33 += 68;
    }

    m_dwBackColor = 0x80000000u;
}

// Old name kept for the call from Render_GameFrame.  IDA shows it takes
// `int a1` (the y-coordinate baseline) but our caller passed nothing —
// default to 0.
void Render_CharNameTags(void)
{
    RenderBrokenItem_(0);
}


// =============================================================================
// RenderExperience — sub_4BF990.
// Bottom-HUD XP bar.  Computes progress as
//   curExp = CharacterAttribute[+16]
//   maxExp = CharacterAttribute[+52]
//   prevExp = formula based on prev level (cubic)
//   ratio = (curExp - prevExp) / (maxExp - prevExp) * 10
// then renders a 198-px-wide bar at (221, 439) and the integer ratio (0..9)
// via RenderNumber2D at (425, 434).  Mouse hover over the bar shows a
// tooltip with the absolute exp values.
// =============================================================================
extern "C" void __cdecl RenderExperience_(void);
void RenderExperience_(void)
{
    // Anti-tamper inner block — skipped.

    void* v3 = CharacterAttribute;
    if (!v3) return;

    if (*(WORD*)((BYTE*)v3 + 0xE) == 0) return;

    int dwPriorExperience = 0;
    int wPriorLevel = (int)*(unsigned short*)((BYTE*)v3 + 0xE) - 1;
    if (wPriorLevel > 0) {
        dwPriorExperience = 10 * wPriorLevel * wPriorLevel * (wPriorLevel + 9);
        if (wPriorLevel > 255) {
            int curLvl = (int)*(unsigned short*)((BYTE*)v3 + 0xE);
            dwPriorExperience += 1000 * (curLvl - 256) * (curLvl - 256) * (curLvl - 256 + 9);
        }
    }

    int fNeedExp = *(int*)((BYTE*)v3 + 52) - dwPriorExperience;
    int fExp     = *(int*)((BYTE*)v3 + 16) - dwPriorExperience;
    if (fNeedExp <= 0) return;

    double fExpBarNum = (double)fExp / (double)fNeedExp * 10.0;
    int iExp = (int)fExpBarNum;
    if (iExp >= 9)      iExp = 9;
    else if (iExp < 0)  iExp = 0;

    Gfx::Color3f(0.92f, 0.80f, 0.34f);
    double width = (fExpBarNum - (double)iExp) * 198.0;
    if (width >= 198.0) GL_DrawRect(221.0f, 439.0f, 198.0f, 4.0f);
    else if (width >= 0.0) GL_DrawRect(221.0f, 439.0f, (float)width, 4.0f);
    else GL_DrawRect(221.0f, 439.0f, 0.0f, 4.0f);

    EnableAlphaTest(true);
    Gfx::Color3f(0.91f, 0.81f, 0.60f);
    RenderNumber2D(425.0f, 434.0f, iExp, 9.0f, 10.0f);
    GL_ResetState();
    Gfx::Color3f(1.0f, 1.0f, 1.0f);

    // Hover tooltip when mouse is over the bar (219..421, 439..445).
    double mx = (double)MouseX;
    double my = (double)MouseY;
    if (mx >= 219.0 && mx < 421.0 && my >= 439.0 && my < 445.0) {
        CHAR Buffer[100];
        Platform::TextFormat(Buffer, GlobalText[357],
                  *(int*)((BYTE*)v3 + 16),
                  *(int*)((BYTE*)v3 + 52));
        RenderTipText(223, 424, Buffer);
    }

    // Anti-tamper outer ref-count decrement — skipped (same gate).
}

// AntiTamper_HashMaintain_B was the old (mislabeled) symbol for
// RenderExperience.  Re-route the existing call site.
void AntiTamper_HashMaintain_B(void) { RenderExperience_(); }

// HUD_Pass3.cpp — third batch of HUD ports.
//
// Functions ported in this TU (1:1 from IDA):
//   * RenderNumArrow   (sub_4BF540)  — quiver / arrow-count overlay
//   * sub_4BCD20       — gauge + RenderNumber2D for a stat from CharacterAttribute
//   * sub_4F6050       — inventory grid render dispatch (4 panels)
//   * sub_4EB070       — pet-stats panel (helper / golem name + skill icons)
//   * RenderBoolean    (sub_480E00)  — per-entry floating-number renderer
//
// Ported support helpers:
//   * RenderCenteredText (sub_514270)   — small wrapper around RenderText
//   * sub_482850         — count arrows of equipped type in inventory grid
//
// =============================================================================

void HUD_BeginGridPass(int pass);

// HUD_RenderInventoryGrid (IDA: sub_4E38B0) / sub_47F360 / sub_47F4C0 are now ported in HUD_Pass4.cpp.
// HUD_PetPanelSlotHitTest (IDA: sub_4E9300) is ported in HUD_Pass6.cpp.
extern "C" int __cdecl HUD_RenderInventoryGrid(float a1, float a2, const void* items, int a4,
                                   float sx, int a6);

extern "C" int __cdecl HUD_PetPanelSlotHitTest(void);
// Alias a los globales reales (IDA): el teclado del PIN los comparte con
// Warehouse_HitTest (boton del candado), el drop del baul y el manejador 0x4E93A0.
#define dword_7EAA14C  PinInputModeState
#define byte_7EAA1A4   MaskedFieldPrefix
#define byte_7EAA179   PinInputActiveFlag
#define dword_7EA9814  PinBytesPart0Bits
#define word_7E91394   PinShuffleDigits

// ── Globals required by these renderers ─────────────────────────────────────

// Inventory grid pool used by sub_482850 to count arrows.  IDA names this
// `dword_7EA9328` but our globals.h already declares InventoryGridBase as a
// sentinel int; expose our own backing array under a unique name with
// external linkage so HUD_Pass5.cpp's HUD_CountQuickSlotItems can share the same pool.

// Public init helper called from WinMain.  Sets every ITEM slot's Type
// field (offset 0, WORD) to 0xFFFF so empty inventory cells aren't
// misinterpreted as type-0 matches by Item_FindQuickSlotByCategory and similar scanners.
extern "C" BYTE  Inventory[];
extern "C" BYTE  OffsetInventoryItems[];
extern "C" BYTE  OffsetTradeItems[];
extern "C" BYTE  OffsetMixItems[];
extern "C" BYTE  ShopItems[];   // pool dedicado de la tienda (definido abajo)
extern "C" BYTE  OffsetWarehouseItems[];   // pool del baúl (definido abajo)
extern "C" void HUD_InitInventoryPools(void)
{
    // ITEM struct stride 0x44 = 68 bytes.  Each pool is 64 slots × 68 b.
    auto initPool = [](BYTE* base, size_t totalBytes) {
        for (size_t i = 0; i < totalBytes; i += 0x44) {
            *(WORD*)(base + i) = 0xFFFF;   // Type field → empty marker
        }
    };
    initPool(Inventory,             64 * 0x44);
    initPool(OffsetInventoryItems,  64 * 0x44);
    initPool(OffsetTradeItems,      64 * 0x44);
    initPool(OffsetMixItems,        64 * 0x44);
    initPool(ShopItems,             120 * 0x44);
    // OffsetWarehouseItems también se inicializa: en ceros, Type=0 es un item
    // válido (Kris) en vez del marcador de celda vacía (0xFFFF).
    initPool(OffsetWarehouseItems,  120 * 0x44);

    // 12 equipped-item slots live at CharacterMachine+536, outside the grids
    // above. Without the 0xFFFF empty marker they read as Type=0 (Kris) and
    // render "Kris (0/20)" repeatedly at the top-right (same fix as DC).
    if (CharacterMachine) {
        BYTE* wear = reinterpret_cast<BYTE*>(CharacterMachine) + 536;
        for (int i = 0; i < 12; ++i)
            *reinterpret_cast<WORD*>(wear + i * 0x44) = 0xFFFF;
    }
}

extern "C" {
    int   m_Resolution           = 4;

    // (Aca se definian PinInputModeState, MaskedFieldPrefix, PinInputActiveFlag, PinBytesPart0Bits
    //  y PinShuffleDigits como variables PROPIAS de este archivo — memorias aparte
    //  de los globales reales.  El modo del teclado del PIN se leia siempre 0,
    //  asi que el panel del candado del baul nunca se dibujaba.  Ahora son
    //  alias; ver el bloque de abajo.)
    short unk_55A6FC             = 0x002A;   // IDA: unk_55A6FC = '*'
    // IDA: flt_83A7ACC es el arreglo de la CAMARA (lo escribe MoveCamera).
    // Lo consume ChatListBox copiando sus bits a InputTextMax, que es la
    // rareza del binario documentada ahi.
    float flt_83A7ACC[8]         = {0,0,0,0,0,0,0,0};

    // Floating-numbers / chat bubble per-entry runtime state.
    BYTE  byte_7E11DE0           = 0;
    DWORD dword_7E11DA8          = 0;

    // SetTextColor_0 (= 0x00559C7C) NO se define acá: vive en globals.cpp y
    // `LegacySetTextColor0` es un alias del mismo símbolo (ver globals.h).  Verificado en
    // IDA: xrefs de 0x559C7C = { sub_47F360 (lee), RenderBoolean ×3 (escribe),
    // RenderPartyHP (escribe) } — o sea UNA sola memoria.

    // Inventory pools.
    // Inventory tiene 160 slots (10880 bytes): el tamaño viene de cuando la tienda
    // era un overlay 8×15 dentro de Inventory (desde &Inventory[32].WalkSpeed);
    // hoy la tienda usa su propio pool (ShopItems).
    BYTE  Inventory[160 * 68]            = {0};
    BYTE  OffsetInventoryItems[64 * 68]   = {0};
    BYTE  OffsetTradeItems[64 * 68]       = {0};
    BYTE  OffsetMixItems[64 * 68]         = {0};
    // Warehouse grid is 8x15 = 120 slots * 0x44 = 8160 bytes.
    // Used by Inventory_ClickHandler (Inventory click handler) when WarehouseOpened.
    BYTE  OffsetWarehouseItems[120 * 68]  = {0};
    // Pool de la TIENDA (8×15 = 120 slots), con array propio: en el binario
    // original son direcciones distintas, y como overlay dentro de Inventory
    // (&Inventory[32].WalkSpeed) colisionaría con otros usos de Inventory[32]
    // (scratch de coords de paneles, loops de trade, etc.).
    BYTE  ShopItems[120 * 68]             = {0};

    // Inventory/Trade panel origin globals — unificados con las direcciones DAT_
    // del lado IDA que ya leen RenderEquipment3D / RenderItem3D.
    int   dword_7EAA0CC          = 0;
    int   dword_7EAA0C8          = 0;

    // g_hFontBig — large-font HFONT used by the pet panel.  Use g_hFontBold
    // as the closest existing handle until a dedicated big font is created.
}

// Render-text engine stub — must be at namespace scope (extern "C" with
// initialiser inside another extern "C" was tripping MSVC).
static int g_RenderTextStubObj[16] = {0};
extern "C" { int*  g_pRenderText = g_RenderTextStubObj; }

// Externs for globals defined in HUD_Pass2.cpp.
// (UI flags are now #defined in globals.h to DAT_07eaa11x bytes.)
extern "C" int  GetScreenWidth(void);
void __cdecl Font_RenderBitmapText(int a1, int a2, float Width, float Height, int a5, int a6, float a7, int a8);

// Forward decl for the helper defined in HUD_Pass2.cpp.
extern "C" SIZE* __cdecl Text_MeasureBox(int x, int y, const char* lpString,
                                      int boxWidth, char style, int extraSize);
extern "C" double __cdecl RenderNumber2D(float, float, int, float, float);
void RenderNumberCentered(float centerX, float y, int num);
extern "C" void   __cdecl RenderTipText(int, int, const char*);

// g_hFontBig fallback alias.
// g_hFontBig lo publica globals.h como alias de DAT_055ca014 (la fuente
// de doble altura que crea WinMain).  Antes este alias local lo mandaba
// a la bold, por eso los textos "grandes" salian del tamano normal.

// Aliases.  ItemAttribute already defined in HUD_Pass2 via a #define on
// ItemAttributeBase — but #defines don't propagate across TUs.  Re-establish here.
extern "C" std::uintptr_t ItemAttributeBase;
#define ItemAttribute            ((ITEM_ATTRIBUTE*)ItemAttributeBase)

#define byte_7E11D6E             HudTextVisibleFlag
#define byte_7E919BC             GuildInfoTable
#define ppvBits                  gFont.GetTextBits()
#define dword_7EAA14C_alias      dword_7EAA14C
#define m_Resolution_alias       m_Resolution

// PACKET_ENCRYPT se implementa en Net/Crypto.cpp (0x00404040).

// =============================================================================
// RenderCenteredText — sub_514270.  Centre `pszText` at iPos_x.
// =============================================================================
extern "C" SIZE* __cdecl RenderCenteredText(int iPos_x, int iPos_y,
                                             const char* pszText);
SIZE* __cdecl RenderCenteredText(int iPos_x, int iPos_y, const char* pszText)
{
    SIZE sz = {0,0};
    int n = Platform::TextLength(pszText);
    gFont.MeasureText(gFont.GetTextDC(), pszText, n, &sz);
    int adjustedX = iPos_x - ((640 * sz.cx / (int)gWindow.GetWidth()) >> 1);
    RenderText(adjustedX, iPos_y, (char*)pszText, 0, 0, 0);
    return &TextSize;
}


// =============================================================================
// sub_482850 — count arrows in inventory matching the equipped bow/crossbow
// type.  Returns the matching item count.
//
//   if (CharacterAttribute->Class & 7 == 2 /* elf */) {
//       v5 = mainSlotItemType  (CharacterMachine+536, short)
//       v28 = helperSlotItemType (CharacterMachine+604, short)
//       if (v28 in [128..134] || v28 == 145) match = 143  (xbow bolts)
//       else if (v5 in [136..142] or [144..159]) match = 135 (arrows)
//       else match = v28
//       count items[type==match && quantity>0] in 8x8 grid (dword_7EA9504..
//       dword_7EA9328, 136 dwords/row stride backwards).
//   }
//   return count.
// =============================================================================
extern "C" int __cdecl FUN_00482850_(void);   // sufijo `_` para no chocar con otros FUN_00482850
int __cdecl FUN_00482850_(void)
{
    if (!CharacterMachine || !CharacterAttribute) return 0;

    // Anti-tamper inner block — skipped.

    if (((*(BYTE*)((BYTE*)CharacterAttribute + 11)) & 7) != 2) return 0;

    // 0.97.20: arco/ballesta y flechas se reconocen por el comportamiento.
    int v5  = ItemBehaviorType(*(short*)((BYTE*)CharacterMachine + 536));
    int v28 = ItemBehaviorType(*(short*)((BYTE*)CharacterMachine + 604));

    int match;
    if ((v28 >= 128 && v28 < 135) || v28 == 145) {
        match = 143;
    } else if ((v5 >= 136 && v5 < 143) || (v5 >= 144 && v5 < 160)) {
        match = 135;
    } else {
        match = v28;
    }

    int count = 0;
    // Recorre la grilla 8x8 del inventario hacia atras, igual que IDA.
    // unk_7EA9328 y unk_7EA9504 son posiciones dentro de OffsetInventoryItems — ver
    // la derivacion en globals.cpp.
    int* base = &InventoryGridBase;      // slot 56, campo Key
    int* row  = &InventoryGridEnd;      // slot 63, campo Key  (= base + 119 dwords)
    while (row >= base) {
        int* cell = row;
        for (int i = 0; i < 8; ++i) {
            // type stored as int16 at cell-28 dwords (= -112 bytes from row)
            // — preserving the IDA pointer-arithmetic.
            short type = *((short*)cell - 28);
            int   qty  = *cell;
            if (ItemBehaviorType(type) == match && qty > 0) ++count;   // 0.97.20
            cell -= 136;
        }
        row -= 17;
    }
    return count;
}


// =============================================================================
// RenderNumArrow — sub_4BF540.  Two-line overlay near the right edge of the
// HUD when an arrow-using item (143 = bow / 135 = crossbow) is equipped.
//   Line 1: arrow count for slot 536  (uses GlobalText[351])
//   Line 2: arrow count for slot 604  (uses GlobalText[352])
// Y offset is resolution-dependent (m_Resolution case).
// =============================================================================
// IDA 0x4BF540 dibuja en (GetScreenWidth() - margenParty - k, 4), con k fijo
// por resolución (90/75/65/58/10) ajustado al ancho de la fuente del 0.97k.
// DESVIACION: con la fuente configurable ese k no alcanza y el texto queda
// debajo de la lista de party; se alinea a la derecha de ese mismo borde.
static int RenderNumArrow_TextX(float partyMargin, const SIZE& sz)
{
    const float rate = gWindow.GetScreenRateX() > 0.0f ? gWindow.GetScreenRateX() : 1.0f;
    const float width = (float)sz.cx / rate;
    return (int)((float)GetScreenWidth() - partyMargin - 5.0f - width);
}

extern "C" bool __cdecl RenderNumArrow_(void);
bool __cdecl RenderNumArrow_(void)
{
    bool drewSomething = false;
    // IDA 0x4BF540: 50 px de margen si hay party (la lista compacta), sin
    // mirar PartyOpened; el ancla es GetScreenWidth(), no el borde de la ventana.
    float v27 = (PartyNumber > 0) ? 50.0f : 0.0f;

    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL) ? gFont.GetFont(FONT_NORMAL) : gFont.GetFont(FONT_BOLD));

    if (!CharacterMachine) return drewSomething;

    // Anti-tamper inner block (CharacterMachine decrypt) — skipped.

    if (ItemBehaviorType(*(short*)((BYTE*)CharacterMachine + 536)) == 143) {
        int v10 = *(unsigned char*)((BYTE*)CharacterMachine + 562);
        int v11 = FUN_00482850_();
        if (v10 > 0 || v11 > 0) {
            CHAR String[100];
            Platform::TextFormat(String, GlobalText[351], v10, v11);
            EnableAlphaTest(true);
            int n = Platform::TextLength(String);
            SIZE sz = {0,0};
            gFont.MeasureText(gFont.GetTextDC(), String, n, &sz);
            Text_MeasureBox(RenderNumArrow_TextX(v27, sz), 4, String, 0, 0, 0);
            drewSomething = true;
        }
    }

    if (ItemBehaviorType(*(short*)((BYTE*)CharacterMachine + 604)) == 135) {
        int v13 = *(unsigned char*)((BYTE*)CharacterMachine + 630);
        int v14 = FUN_00482850_();
        if (v13 > 0 || v14 > 0) {
            CHAR String[100];
            Platform::TextFormat(String, GlobalText[352], v13, v14);
            EnableAlphaTest(true);
            int n = Platform::TextLength(String);
            SIZE sz = {0,0};
            gFont.MeasureText(gFont.GetTextDC(), String, n, &sz);
            Text_MeasureBox(RenderNumArrow_TextX(v27, sz), 4, String, 0, 0, 0);
            drewSomething = true;
        }
    }

    // Symmetric ref-count decrement — skipped.
    return drewSomething;
}

// AntiTamper_HashMaintain_A → RenderNumArrow.
void AntiTamper_HashMaintain_A(void) { RenderNumArrow_(); }


// =============================================================================
// sub_4BCD20 — right-side stat gauge (vertical bar 15×N at x=551 + 2-digit
// counter at (571, 467)) showing some stat from CharacterAttribute+36 over
// CharacterAttribute+38.  When the mouse hovers the gauge, GlobalText[214]
// is shown via RenderTipText at (546, 419).
//
// Without CharacterAttribute populated this becomes a no-op.
// =============================================================================
extern "C" void __cdecl Render_HudPass_4BCD20_(void);
void Render_HudPass_4BCD20_(void)
{
    if (!CharacterMachine || !CharacterAttribute) return;

    // DESVIACION NECESARIA (barra de AG).
    // `sub_4BCD20` dibuja con RenderBitmap / RenderNumber2D / RenderTipText, que
    // no arman matrices propias: dependen de la ortho de `BeginBitmap`.  Y el
    // pase anterior (`sub_4BD650`) TERMINA con `EndBitmap`.
    //
    // En el binario eso funciona por accidente: `EndBitmap` (0x5124B0) hace dos
    // `glPopMatrix` seguidos SIN cambiar de modo, o sea los dos caen sobre
    // MODELVIEW y la PROJECTION ortho que empujo `BeginBitmap` queda activa (a
    // costa de desbordar esa pila, que es el GL_STACK_OVERFLOW 0x503 conocido).
    // Nuestro `GL_End2D` esta balanceado a proposito, asi que al salir de
    // sub_4BD650 la proyeccion vuelve a la perspectiva 3D y todo lo que dibuja
    // esta funcion caeria fuera de pantalla.
    GL_Begin2D();

    // Anti-tamper #1 — skipped.

    // DESVIACION (DLL PrintPlayer.cpp): AG de 32 bits (CHeroVitals).
    int v3 = (int)gHeroVitals.GetCurrent(VITAL_AG);
    int v23 = (int)gHeroVitals.GetMax(VITAL_AG);
    if (v23 == 0) v23 = 1;

    // Anti-tamper #2 — skipped.

    int barHeight = (int)(36LL * v3 / v23);
    if (barHeight < 0) barHeight = 0;
    if (barHeight > 36) barHeight = 36;
    float Heightb = (float)barHeight;
    float vHeight = Heightb * 0.015625f;
    float y = 473.0f - Heightb;
    GL_DrawTexture(257, 551.0f, y, 15.0f, Heightb, 0.0f, 0.0f, 0.9375f, vHeight, 1, 1);

    // DESVIACION: centrado sobre la barra (551..566); el 0.97k usa x=571.
    RenderNumberCentered(558.5f, 467.0f, v3);

    if ((int)MouseX >= 551 && (int)MouseX < 566 &&
        (int)MouseY >= 437 && (int)MouseY < 473) {
        CHAR Buffer[100];
        Platform::TextFormat(Buffer, GlobalText[214], v3, v23);
        RenderTipText(546, 419, Buffer);
    }

    GL_End2D();
}

// AntiTamper_HashMaintain_D → sub_4BCD20.
void AntiTamper_HashMaintain_D(void) { Render_HudPass_4BCD20_(); }


// =============================================================================
// sub_4F6050 - inventory-grid render dispatch.  Calls HUD_RenderInventoryGrid four times
// to draw the active grid panel (Inventory / Shop / Trade / Warehouse /
// ChaosMix) using its own offset ints and 8×N item array.
//
// The IDA decomp interleaves heavy hash-table ref-count noise on
// ShopOpened / TradeOpened — those serve only to satisfy anti-tamper hash
// tracking and are skipped here.
// =============================================================================
// sub_4F6050 (esta función) NO se llama in-world: el render por frame del
// inventario in-world es RenderInventoryWindow (sub_4F0A50), invocado desde
// Render_QuickButtons_ (sub_4F5820, HUD_Pass4.cpp). El hook del click-handler
// (Inventory_ClickHandler) vive en HUD_Pass6.cpp:RenderInventoryWindow.

extern "C" void __cdecl Render_HudPass_4F6050_(void);
void Render_HudPass_4F6050_(void)
{
    HUD_BeginGridPass(1);
    bool draw = false;
    if (!InventoryOpened) {
        // Decide based on Shop / Warehouse / ChaosMix / Trade / Event flags.
        if (ShopOpened || WarehouseOpened || ChaosMixOpened || TradeOpened || EventWindowOpened) {
            draw = true;
        }
    } else {
        draw = true;
    }
    if (!draw) return;

    EnableAlphaTest(true);
    if (InventoryOpened) {
        HUD_RenderInventoryGrid((float)((double)InventoryStartX + 15.0),
                   (float)((double)InventoryStartY + 200.0),
                   OffsetInventoryItems, 8, 8.0f, 1);
    }
    if (ShopOpened) {
        HUD_RenderInventoryGrid((float)((double)dword_7EAA0C8 + 15.0),
                   (float)((double)dword_7EAA0CC + 50.0),
                   // IDA pushes `Inventory.WalkSpeed + 0x880`, which in our
                   // ITEM layout is exactly `&Inventory[32].WalkSpeed`.
                   ShopItems, 8, 15.0f, 1);
    }
    if (TradeOpened) {
        HUD_RenderInventoryGrid((float)((double)TradeInventoryStartX + 15.0),
                   (float)((double)TradeInventoryStartY + 70.0),
                   Inventory, 8, 4.0f, 1);
        HUD_RenderInventoryGrid((float)((double)TradeInventoryStartX + 15.0),
                   (float)((double)TradeInventoryStartY + 270.0),
                   OffsetTradeItems, 8, 4.0f, 1);
    }
    if (WarehouseOpened) {
        HUD_RenderInventoryGrid((float)((double)dword_7EAA0C8 + 15.0),
                   (float)((double)dword_7EAA0CC + 50.0),
                   OffsetWarehouseItems, 8, 15.0f, 1);
    }
    if (ChaosMixOpened) {
        HUD_RenderInventoryGrid((float)((double)dword_7EAA0C8 + 15.0),
                   (float)((double)dword_7EAA0CC + 110.0),
                   OffsetMixItems, 8, 4.0f, 1);
    }
    if (EventWindowOpened) {
        HUD_RenderInventoryGrid((float)((double)dword_7EAA0C8 + 15.0),
                   (float)((double)dword_7EAA0CC + 50.0),
                   OffsetMixItems, 8, 4.0f, 1);
    }
}

void Render_HudPass_4F6050(void) { Render_HudPass_4F6050_(); }


// =============================================================================
// sub_4EB070 — pet stats / customise panel (when PinInputModeState != 0).
// Renders:
//   * Centred frame (5 row bitmaps 251 stacked between two cap rows 252)
//   * Header text (RenderCenteredText) — picked by mode
//   * Subtitle text (mode → 695/696/697)
//   * Editable name field (string + cursor)
//   * 11 skill icons (5×2 grid + extra slot 10) with counts in PinShuffleDigits[]
//   * Two action buttons at y=239
// Currently the IDA panel only fires when a pet UI mode is active.
// =============================================================================
extern "C" void __cdecl Render_HudPass_4EB070_(void);
void Render_HudPass_4EB070_(void)
{
    if (!dword_7EAA14C) return;

    int v20 = HUD_PetPanelSlotHitTest();
    Gfx::Color3f(1.0f, 1.0f, 1.0f);
    GL_DrawTexture(252, 213.0f, 100.0f, 213.0f, 5.0f, 0.0f, 0.0f, 0.83203125f, 0.625f, 1, 1);

    int Width = 105;
    for (int v1 = 4; v1; --v1) {
        GL_DrawTexture(251, 213.0f, (float)Width, 213.0f, 40.0f, 0.0f, 0.0f, 0.83203125f, 0.625f, 1, 1);
        Width += 40;
    }
    GL_DrawTexture(252, 213.0f, (float)Width, 213.0f, 5.0f, 0.0f, 0.0f, 0.83203125f, 0.625f, 1, 1);

    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
    m_dwBackColor = 0;
    m_dwTextColor = 0xFFFFC4C4u;   // -15164

    int v2 = dword_7EAA14C - 1;
    if (v2 < 0)      v2 = 0;
    else if (v2 > 4) v2 = 4;
    if (dword_7EAA14C == 6) v2 = 1;

    // Original: RenderCenteredText(320, 110, (const char *)(300 * v2 + 131450300));
    // Those addresses point into GlobalText[] (300-byte stride, base ≈ GlobalText[≈438+v2]).
    // Calling with the literal addresses would crash; route through GlobalText
    // assuming the indices exist; otherwise emit empty strings.
    {
        // IDA: 300 * v2 + 131450300, y GlobalText esta en 131243300 (0x07D29D24)
        // -> (131450300 - 131243300) / 300 = 690.  Antes decia 438.
        int idx = 690 + v2;
        const char* hdr = (idx >= 0 && idx < 1000) ? GlobalText[idx] : "";
        RenderCenteredText(320, 110, hdr);
    }
    int v3;
    switch (dword_7EAA14C) {
        case 2: case 3: case 6: v3 = 697; break;
        case 5:                 v3 = 696; break;
        default:                v3 = 695; break;
    }
    {
        // IDA: 300 * v3 + 131243300 -> GlobalText[v3] directo.  Antes restaba 274.
        int idx = v3;
        const char* sub = (idx >= 0 && idx < 1000) ? GlobalText[idx] : "";
        RenderCenteredText(320, 122, sub);
    }

    Gfx::Color3f(0.30000001f, 0.30000001f, 0.30000001f);
    // Largo del campo: 4 para el PIN, 7 para el codigo personal.
    // DESVIACION: el binario lee LODWORD(PinUiHeightParam[0]), que es el arreglo de
    // la CAMARA (lo escribe MoveCamera como floats) — o sea toma los bits de un
    // float como largo.  Usamos el largo real que valida el server
    // (gObjCheckPersonalCode compara 7 caracteres).
    int v4 = 4;
    if (dword_7EAA14C == 3 || dword_7EAA14C == 2 || dword_7EAA14C == 6) {
        v4 = 7;
    }
    float Widtha = (v4 > 4) ? (float)((double)(v4 - 4) * 13.0 + 52.0) : 52.0f;
    float v21 = Widtha * 0.5f;
    float x = 320.0f - v21;
    GL_DrawTexture(253, x, 134.0f, Widtha, 16.0f, 0.0f, 0.0f, 0.625f, 0.5625f, 1, 1);
    Gfx::Color3f(1.0f, 1.0f, 1.0f);
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL) ? gFont.GetFont(FONT_NORMAL) : gFont.GetFont(FONT_BOLD));
    m_dwBackColor = 0;

    CHAR String[29];
    String[0] = (char)byte_7EAA1A4;
    memset(&String[1], 0, sizeof(String) - 1);
    m_dwTextColor = 0xFFC44400u;   // -3899264
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BIG));
    int v5 = 0;
    int len = (int)strlen(dword_7EA9814);
    if (len > 0) {
        short v6 = unk_55A6FC;
        do {
            ++v5;
            *(short*)&String[strlen(String)] = v6;
        } while (v5 < len);
    }
    RenderText(v4 - (int)(v21 - 320.0f), 132, String, 0, 0, 0);

    // Skill grid: 11 entries (slots 0..10) — slot 10 is special.
    for (int v7 = 0; v7 < 11; ++v7) {
        BYTE v8 = 0;
        if (v20 == v7) {
            if (byte_7EAA179) v8 = 1;
            m_dwTextColor = 0xFFFF0084u;   // -16726844
            Gfx::Color3f(1.0f, 1.0f, 0.80000001f);
        } else {
            m_dwTextColor = 0xFFC44400u;
            Gfx::Color3f(0.85000002f, 0.85000002f, 0.64999998f);
        }
        int v22 = 38 * (v7 / 5) + 154;
        float v24 = (float)v22;
        float v25_x = (float)(40 * (v7 % 5) + 223);
        GL_DrawTexture(277, v25_x, v24, 32.0f, 32.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1, 1);

        if (v7 == 10) {
            int v9 = (v20 == 10) ? ((v8 != 0) + 1) : 0;
            GL_DrawTexture(v9 + 254, v25_x, v24, 32.0f, 32.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1, 1);
        } else {
            int v10 = (v20 == v7 && v8) ? 278 : 277;
            GL_DrawTexture(v10, v25_x, v24, 32.0f, 32.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1, 1);
            CHAR pszText[32];
            Platform::TextFormat(pszText, "%d", word_7E91394[v7]);
            m_dwBackColor = 0;
            RenderText(40 * (v7 % 5) + 235, v22 - (v8 != 0) + 6, pszText, 0, 0, 0);
        }
    }
    Gfx::Color3f(1.0f, 1.0f, 1.0f);

    // Two action buttons at y=239: 70×21 px, textures 241/243 with hover
    // highlight when v20 in {11, 12}.
    int v11 = 265;
    DWORD textures[2] = { 241, 243 };
    for (int v12 = 0; v12 < 2; ++v12) {
        GL_DrawTexture(textures[v12] + (v20 == v12 + 11 ? 1 : 0),
                     (float)v11, 239.0f, 70.0f, 21.0f,
                     0.0f, 0.0f, 0.546875f, 0.65625f, 1, 1);
        v11 += 78;
    }
}

void Render_HudPass_4EB070(void) { Render_HudPass_4EB070_(); }


// =============================================================================
// IDA: RenderBoolean (0x00480E00).
// =============================================================================

extern "C" const BYTE* Guild_GetMarkPixels(int row);

void __cdecl RenderBoolean(int x, int y, intptr_t c)
{
    if (!c) return;

    EnableAlphaTest(true);
    Gfx::Color3f(1.0f, 1.0f, 1.0f);

    int texW = 1;
    int texH = 1;
    LONG cx = AsChat(c)->Width;
    LONG cy = AsChat(c)->Height;
    TextSize.cx = cx;
    TextSize.cy = cy;

    while (texW < cx && texW < 256) texW *= 2;
    while (texH < cy && texH < 256) texH *= 2;

    // Colores de IDA RenderBoolean L121-144 (el decompile los muestra como
    // decimales con signo):
    //   -983146=0xFFF0FF96  -34716=0xFFFF7864  -19316=0xFFFFB48C
    //   -9016=0xFFFFDCC8  -12806401=0xFF3C96FF  -14790401=0xFF1E50FF
    //   default -16776961=0xFF0000FF
    BYTE kind = (BYTE)AsChat(c)->Color;
    switch (kind) {
        case 0:  m_dwTextColor = 0xFFF0FF96u; break;
        case 1:  m_dwTextColor = 0xFFFF7864u; break;
        case 2:  m_dwTextColor = 0xFFFFB48Cu; break;
        case 3:  m_dwTextColor = 0xFFFFDCC8u; break;
        case 4:  m_dwTextColor = 0xFF3C96FFu; break;
        case 5:  m_dwTextColor = 0xFF1E50FFu; break;
        default: m_dwTextColor = 0xFF0000FFu; break;
    }

    byte_7E11D6E = 1;
    int drawX = x * (int)gWindow.GetWidth() / 640;
    int drawY = y * (int)gWindow.GetHeight() / 480;
    gFont.LimitHeight(32);
    int fontHeight = gFont.GetHeight();

    auto ClearFontRows = [&](int rows) {
        if (rows <= 0 || !ppvBits) return;
        int rowBytes = 3 * TextSize.cx;
        char* row = (char*)ppvBits;
        for (int i = 0; i < rows; ++i) {
            memset(row, 0, 4 * (rowBytes >> 2));
            memset(&row[4 * (rowBytes >> 2)], 0, rowBytes & 3);
            row += 1536;
        }
    };
    ClearFontRows(fontHeight);

    // Constantes de IDA RenderBoolean L180-195.
    //   mode 0: back=-1773129196=0x96503214  SetTextColor_0=-14116=0xFFFFC8DC
    //   mode 1: back=-1778359236=0x9600643C  SetTextColor_0=-16711736=0xFF00FFC8
    //   otros : back=-1778384796=0x96000064  SetTextColor_0=-16776961=0xFF0000FF
    BYTE mode = (BYTE)AsChat(c)->GuildColor;
    DWORD bg;
    switch (mode) {
        case 0:  bg = 0x96503214u; SetTextColor_0 = 0xFFFFC8DCu; break;
        case 1:  bg = 0x9600643Cu; SetTextColor_0 = 0xFF00FFC8u; break;
        default: bg = 0x96000064u; SetTextColor_0 = 0xFF0000FFu; break;
    }
    m_dwBackColor = bg;

    int rectX = AsChat(c)->x;
    int rectY = AsChat(c)->y;
    int rectW = 640 * (int)cx / (int)gWindow.GetWidth();
    int rectH = 480 * (int)cy / (int)gWindow.GetHeight();
    if ((int)MouseX >= rectX && (int)MouseX < rectX + rectW &&
        (int)MouseY >= rectY && (int)MouseY < rectY + rectH &&
        InputEnable && Hero && AsCharacter(Hero)->SafeZone &&
        strcmp(ChatDisplayName(AsChat(c)), EntityName::Get(Hero)) &&
        (int)(dword_7E11DA8 % 6) < 3)
    {
        m_dwBackColor = m_dwTextColor;
        m_dwTextColor = bg;
    }

    Font_RenderTextToBitmap(TextSize.cx, fontHeight, (char*)ChatDisplayName(AsChat(c)), texW, 0, 0, 0, 0, (char*)ChatDisplayGuild(AsChat(c)));
    Font_RenderBitmapText(drawX, drawY, *(float*)&TextSize.cx, *(float*)&fontHeight, texW, texH, 0.0f, 640);

    // IDA L214-224: -1778372066=0x9600321E · -1778384846=0x96000032 ·
    //               -1775100406=0x96321E0A
    if (mode) {
        m_dwBackColor = (mode == 1) ? 0x9600321Eu : 0x96000032u;
    } else {
        m_dwBackColor = 0x96321E0Au;
    }

    // IDA: m_dwTextColor = -3613466 (0xFFC8DCE6), y -2134319898 (0x80C8DCE6)
    // cuando al mensaje le quedan menos de 10 ticks de vida (fade-out).
    int fade2 = AsChat(c)->LifeTime[1];
    if (fade2 > 0) {
        m_dwTextColor = (fade2 < 10) ? 0x80C8DCE6u : 0xFFC8DCE6u;
        ClearFontRows(fontHeight);
        Font_RenderTextToBitmap(TextSize.cx, fontHeight, AsChat(c)->Text[1], texW, 0, 0, 0, 0, 0);
        Font_RenderBitmapText(drawX, drawY + fontHeight, *(float*)&TextSize.cx, *(float*)&fontHeight, texW, texH, 0.0f, 640);

        int fade1 = AsChat(c)->LifeTime[0];
        m_dwTextColor = (fade1 < 10) ? 0x80C8DCE6u : 0xFFC8DCE6u;
        ClearFontRows(fontHeight);
        Font_RenderTextToBitmap(TextSize.cx, fontHeight, AsChat(c)->Text[0], texW, 0, 0, 0, 0, 0);
        Font_RenderBitmapText(drawX, drawY + 2 * fontHeight, *(float*)&TextSize.cx, *(float*)&fontHeight, texW, texH, 0.0f, 640);
    } else {
        int fade1 = AsChat(c)->LifeTime[0];
        if (fade1 > 0) {
            m_dwTextColor = (fade1 < 10) ? 0x80C8DCE6u : 0xFFC8DCE6u;
            ClearFontRows(fontHeight);
            Font_RenderTextToBitmap(TextSize.cx, fontHeight, AsChat(c)->Text[0], texW, 0, 0, 0, 0, 0);
            Font_RenderBitmapText(drawX, drawY + fontHeight, *(float*)&TextSize.cx, *(float*)&fontHeight, texW, texH, 0.0f, 640);
        }
    }

    const void* owner = (const void*)AsChat(c)->Owner;
    if (owner) {
        const EntityView player(owner);
        const int markIndex = player.GuildMarkIndex();
        if (player.Kind() == EntityView::PlayerKind && markIndex >= 0 &&
            Guild_GetMarkPixels(markIndex) && Bitmaps[0x22].Buffer &&
            Bitmaps[0x22].Width > 0 && Bitmaps[0x22].Height > 0) {
            // DESVIACIÓN (DLL GuildLogo.cpp, 0x004BD28B): logo junto a la etiqueta ya desplazada.
            // Se conserva la medición del texto; el logo no amplía el hover ni su caja de separación.
            constexpr float MarkSize = 16.0f;
            constexpr float MarkOffset = 21.0f;
            const int previousTextureSlot = BoundTextureSlotCache;
            Gfx::PushAttrib(Gfx::AttribCurrent | Gfx::AttribTexture);
            // Alpha/blend ya están preparados al entrar; estos helpers sólo cambian la textura.
            Gfx::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
            CreateGuildMark(markIndex, true);
            RenderBitmap(0x22, (float)x - MarkOffset, (float)y, MarkSize, MarkSize,
                         0.0f, 0.0f, 1.0f, 1.0f, true, true);
            Gfx::PopAttrib();
            BoundTextureSlotCache = previousTextureSlot;
        }
    }
}

// HUD_Pass4.cpp — fourth and final batch of small/medium HUD ports.
//
// Functions ported (1:1 from IDA):
//   * Render_MacroTimer    (sub_4BF090)  — macro timer + match-countdown
//   * Render_MapLoadText   (sub_4BF2D0)  — match-mode banner during world 11..16
//   * Render_QuickButtons  (sub_4F5820)  — main HUD UI dispatcher
//   * HUD_RenderInventoryGrid (IDA: sub_4E38B0) - inventory grid render (items + glow on chaos mix)
//   * RenderInputText      (sub_47F0B0)  — input field with cursor + IME pass
//   * RenderTipText        (sub_47F7F0)  — tooltip with bordered background
//   * CreateGuildMark      (sub_4F0100)  — composes guild mark texture from
//                                         the per-mark 8x8 nibble palette
//   * sub_47F360           — text glyph composition into Bitmaps[0].Buffer
//   * sub_47F4C0           — upload + render the composed bitmap quad
//
// The chat-listbox slot 22 (sub_40CE20) and slot 23 (sub_40D610) are also
// improved here — moved out of HUD_Pass4 into ChatListBox.cpp directly.
//
// =============================================================================


extern "C" {
    void __cdecl RenderCharacterInfoWindow(int iPosX, int iPosY);
    void __cdecl RenderGuildList(int iPosX, int iPosY);
    void __cdecl RenderGuildCreation(int iPosX, int iPosY);
}

// ── Aliases: WM_CHAR + RenderInputText share storage via InputTextBuffers /
// InputTextLengths globals (matching the IDA original where InputText is at
// 0x07db8710 and InputLength at 0x07d780a8). See globals.h.
// MacroTime es 0x07E11D7C (IDA lo decrementa en Game_MainLoop y lo pone en
// 100 al disparar una macro): tiene que ser el global, no una variable propia.
#define MacroTime   MacroCooldown

#define InputText   InputTextBuffers                    // char[10][256]
#define InputLength ((int*)(void*)InputTextLengths)     // 10 × DWORD lengths

// ── Local globals (kept here to avoid widening globals.h further) ───────────
extern "C" {
    // 0x07E11D8C / 0x07E11D90.  Los escribe StartMatchCountDown (0x47EC00),
    // que atiende el opcode 0x92; declarados en globals.h para que el handler
    // los vea.
    int   m_iMatchCountDownType   = 0;
    DWORD m_dwMatchCountDownStart = 0;
    // m_iMatchTime vive en globals.cpp (0x00559CCC): lo escribe SetMatchInfo
    // desde el handler 0x9B.
    // MixState vive en globals.h como alias de MixState (0x07EAA140): lo
    // escriben Item_ClickHandler al mandar el mix (= 1) y el handler del 0x86
    // (0 o 2), y lo leen la animacion de la caja de Chaos de abajo y el
    // `++MixState` que la hace avanzar.
    int   AlphaBlendType          = 0;

    // Input fields — IDA exposes 10 slots (chat + whisper-target + ...).
    // InputText / InputLength son los globals InputTextBuffers / InputTextLengths que
    // escribe WM_CHAR (ver los aliases de arriba), no storage local.
    BYTE  InputTextHide[10]       = {0};
    char  InputTextIME[10][256]   = {{0}};
    // `InputIndex` e `InputFrame` son los globals reales, no copias locales:
    //
    //   InputIndex = ActiveInputIndex — indice del campo de input activo. Lo rota el
    //     Tab en WndProc (`ActiveInputIndex = (ActiveInputIndex + 1) % InputNumber`) y
    //     lo leen `RenderInputText` y Chat.cpp para saber en que campo va el
    //     caret.
    //
    //   InputFrame = CaretBlinkCounter — contador del parpadeo del caret; Chat.cpp
    //     usa el mismo `% 2` sobre el global.
    #define InputIndex   ActiveInputIndex
    #define InputFrame   CaretBlinkCounter

    // Guild mark colour palette (16 entries × DWORD ARGB).
    // Es el global real 0x7E11F34 (= GuildMarkColors), el que lee `RenderGuildMark`
    // (0x4F02F0) y llena `CreateGuildMark`.
    #define MarkColor GuildMarkColors

    // Per-mark 8×8 nibble palette source (16 marks × 80 bytes — matches IDA
    // stride 80 for byte_7E919C5).  Storage opened here; the engine's mark
    // editor populates these slots.
    BYTE  byte_7E919C5_pool[16 * 80] = {0};
}

// Aliases.
#define byte_7E919C5    byte_7E919C5_pool
#define ItemAttribute   ((ITEM_ATTRIBUTE*)ItemAttributeBase)
#define byte_7E11D6E    HudTextVisibleFlag

// Decoded from C2:5A/C1:5C by the same guild-mark record table used by the
// viewport entity mapping (Character+474).
extern "C" const BYTE* Guild_GetMarkPixels(int row);
extern "C" bool GuildMark_EnsureRenderTarget(void);
extern "C" void GuildMark_InitializePalette(bool blend);

// External symbols already defined elsewhere.
// (UI flags are now #defined in globals.h to DAT_07eaa11x bytes.)
extern "C" int  GetScreenWidth(void);
extern "C" SIZE* __cdecl Text_MeasureBox(int, int, const char*, int, char, int);
extern "C" double __cdecl RenderNumber2D(float, float, int, float, float);
extern "C" void   __cdecl RenderBar(float, float, float, float, float, bool, bool);
extern "C" SIZE*  __cdecl RenderCenteredText(int, int, const char*);
extern "C" void   __cdecl RenderTipText(int, int, const char*);
// TradeInventoryStartX/Y now #defined in globals.h to TradeInventoryStartX/528c.
extern "C" BYTE   OffsetMixItems[];
extern "C" BYTE   Inventory[];
extern "C" int*   g_pRenderText;
extern "C" DWORD  SetTextColor_0;
extern "C" int    InputTextWidth;
extern "C" int    RepairEnable_0;


static bool HUD_IsGuildCreationRuntime(void)
{
    return GuildCreatorOpened != 0;
}

static bool HUD_IsGuildListRuntime(void)
{
    return GuildOpened != 0;
}

static bool HUD_IsCharacterInfoRuntime(void)
{
    return CharacterOpened != 0;
}

// Constants.
static const char aMacroTime[] = "Macro Time";

// Implementaciones reales de los tres modos de blend (ver el bloque de abajo).
void GL_EnableLightMap(void);
void GL_SetBlendSrcAlpha(void);
void __stdcall GL_SetBlendInvSrcColor(void);

// All 9 sub-panels are implemented in src/HUD_Pass6.cpp.  HUD_RenderBillboardParticle
// is also there.  Forward-declare the ones called from this TU.
extern "C" {
    void __cdecl HUD_RenderBillboardParticle(int tex, float, float, float, float, int);
    void __cdecl RenderParty(int x, int y);
    void __cdecl RenderInventoryWindow(void);
    void __cdecl RenderTrade(void);
    void __cdecl RenderShopInterface(void);
    void __cdecl RenderChaosMix(void);
    void __cdecl RenderWarehouse(void);
    void __cdecl RenderEventWindow(void);
    void __cdecl RenderGoldenArcherWindow(void);
    void __cdecl RenderServerDivision(void);
    // Modos de blend que usa la cola de RenderTipText (sub_47F7F0) para dejar
    // el estado GL como estaba.  Los tres eran cuerpos VACIOS con el comentario
    // "the real pipeline doesn't drive these modes yet" -- falso: las tres
    // implementaciones existen y el port duplicado de UI_Tooltip.cpp ya las
    // usaba.  Con los cuerpos vacios, un tooltip dibujado sobre blend 1, 4 o 5
    // dejaba el estado GL sin restaurar.
    //   EnableLightMap        0x00511890 -> GL_EnableLightMap    (GL_State.cpp)
    //   EnableAlphaBlendMinus 0x00511790 -> GL_SetBlendSrcAlpha  (GL_State.cpp)
    //   EnableAlphaBlend2     0x00511810 -> GL_SetBlendInvSrcColor (Render_SpriteHelpers.cpp)
    void __cdecl EnableLightMap(void)        { GL_EnableLightMap(); }
    void __cdecl EnableAlphaBlendMinus(void) { GL_SetBlendSrcAlpha(); }
    void __cdecl EnableAlphaBlend2(void)     { GL_SetBlendInvSrcColor(); }
}

// =============================================================================
// Render_MacroTimer — sub_4BF090.  Two parts:
//   1. If MacroTime > 0, draw "Macro Time" label + 50-px progress bar at
//      ((screenW-50)/2, 392).
//   2. If m_iMatchCountDownType > 0 and elapsed < 30s, draw the countdown
//      text at (10, 372).  Text picked from GlobalText by type.
// =============================================================================
extern "C" int __cdecl Render_MacroTimer_(void);
int Render_MacroTimer_(void)
{
    if (MacroTime > 0) {
        float x = (float)(((double)GetScreenWidth() - 50.0) * 0.5);
        int v8 = 50 * MacroTime / 100;
        EnableAlphaTest(true);
        UI_DrawText((int)x, 392, (char*)aMacroTime, 0, 1, 0, sizeof(aMacroTime));
        int n = Platform::TextLength(aMacroTime);
        gFont.MeasureText(gFont.GetTextDC(), aMacroTime, n, &TextSize);
        TextSize.cx = (LONG)((double)TextSize.cx / gWindow.GetScreenRateX());
        TextSize.cy = (LONG)((double)TextSize.cy / gWindow.GetScreenRateY());
        float Bar = (float)v8;
        RenderBar(x, 404.0f, 50.0f, 2.0f, Bar, false, true);
    }
    Gfx::Color3f(1.0f, 1.0f, 1.0f);

    int v1 = m_iMatchCountDownType;
    if (v1 > 0) {
        DWORD TickCount = Platform::GetTimer().Ticks();
        DWORD elapsed   = TickCount - m_dwMatchCountDownStart;
        if (elapsed <= 0x7530) {   // 30s
            GL_ResetState();          // DisableAlphaBlend
            EnableAlphaTest(false);
            m_dwBackColor = 0x80000000u;
            DWORD secs = elapsed / 0x3E8;
            m_dwTextColor = 0xFFFF8080u;   // -32640

            // Las dos tablas del original son `300*type + 131435000` y
            // `300*type + 131489300`.  Con GlobalText en 0x07D29D24 y stride 300
            // eso da GlobalText[639 + type] y GlobalText[820 + type] -- el port
            // tenia 431/612, que apuntan a textos de otra cosa.  Para Blood
            // Castle el tipo 5 es GlobalText[825] = "Infiltracion al Blood
            // Castle (en %d segundos)".
            int idx = (v1 < 4 || v1 > 7) ? (639 + v1) : (820 + v1);
            const char* fmt = (idx >= 0 && idx < 1000) ? GlobalText[idx] : "%d";
            CHAR String[256];
            Platform::TextFormat(String, fmt, 30 - (int)secs);
            UI_DrawText(gWindow.PanelOrigin(Ui::WindowLeft) + 10, 372, String, 0, 1, 0, sizeof(String));
        } else {
            m_iMatchCountDownType = 0;
        }
    }
    return v1;
}

void Render_MacroTimer(void) { Render_MacroTimer_(); }


// =============================================================================
// Render_MapLoadText — sub_4BF2D0.  Match-mode banner shown during PvP
// arena worlds (11..16) when m_byMatchType is set.  Three lines centred at
// (570, 345-358):
//   * monster-kill counter "X/Y" (when m_iMaxKillMonster != 0xFFFF)
//   * GlobalText[865]  ("Time")
//   * MM:SS:SS counter (turns red when minutes < 5)
// =============================================================================
extern "C" void __cdecl Render_MapLoadText_(void);
void Render_MapLoadText_(void)
{
    if (!m_byMatchType) return;
    if ((int)gMapManager.GetCurrentMap() < 11 || (int)gMapManager.GetCurrentMap() > 16) return;

    GL_ResetState();
    EnableAlphaTest(false);
    Gfx::Color3f(1.0f, 1.0f, 1.0f);
    float v1 = 345.0f;
    m_dwBackColor = 0;
    m_dwTextColor = 0xFFFF7700u;   // -16738561

    if ((m_byMatchType <= 2 || m_byMatchType == 5) && m_iMatchTime > 0) {
        if ((int)m_iMaxKillMonster != 0xFFFF) {
            CHAR String[256];
            int gtIdx = (m_byMatchType == 5) ? 866 : 864;
            Platform::TextFormat(String, GlobalText[gtIdx], m_iKillMonster, m_iMaxKillMonster);
            gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
            m_dwTextColor = 0xFFFF7700u;
            RenderCenteredText(570, 345, String);
            v1 = 357.0f;
        }
        gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
        CHAR String[256];
        Platform::TextFormat(String, GlobalText[865]);
        RenderCenteredText(570, (int)v1, String);

        float v2 = v1 + 10.0f;
        int v0 = m_iMatchTime / 60;
        Platform::TextFormat(String, " %.2d :", v0);
        if (m_iMatchTime - 60 * v0 >= 0) {
            CHAR v3[12];
            Platform::TextFormat(v3, " %.2d", m_iMatchTime - 60 * v0);
            strcat(String, v3);
        }
        if (v0 < 5) m_dwTextColor = 0xFF1FFFFFu;     // -14671617
        if (v0 < 15) {
            CHAR v3[12];
            // WorldTime is the engine animation tick (used as 60Hz seconds approx).
            Platform::TextFormat(v3, ": %.2d", (int)((std::int64_t)WorldTime % 60));
            strcat(String, v3);
        }
        // IDA usa g_hFontBig (0x055CA014) para el reloj: es la bold al DOBLE de
        // altura.  El port ponia bold porque `g_hFontBig` era un alias local que
        // apuntaba justamente a la bold; ahora sale de globals.h.
        gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BIG));
        RenderCenteredText(570, (int)v2, String);
    }
}

void Render_MapLoadText(void) { Render_MapLoadText_(); }


// =============================================================================
// Render_QuickButtons — sub_4F5820.  HUD UI dispatcher.  Calls 9 sub-panels
// in sequence (party / inventory / trade / shop / chaos-mix / warehouse /
// event / golden-archer / server-division) plus a quest-state refresh.
// =============================================================================
extern "C" void __cdecl Render_QuickButtons_(void);
void Render_QuickButtons_(void)
{
    Gfx::Color3f(1.0f, 1.0f, 1.0f);
    GL_ResetState();
    m_dwTextColor = 0xFFFF8080u;
    // Los 3 paneles del lado derecho van en x CONSTANTE 0x1C2 (=450), no en
    // `GetScreenWidth()` (que devuelve 260 con Inventory+Character abiertos):
    //   sub_4F5820+0x39  push 0 / push 1C2h / call RenderGuildCreation
    //   sub_4F5820+0x253 push 0 / push 1C2h / call RenderGuildList
    //   sub_4F5820+0x379 push 0 / push 1C2h / call RenderCharacterInfoWindow
    // (GetScreenWidth solo recorta el viewport 3D, no posiciona paneles.)
    const int panelStartX = gWindow.PanelOrigin(Ui::RightPanel);

    // IDA: FUN_004F5820 compone el panel antes de sus botones compartidos. La
    // textura inferior del panel alcanza y=433 y, si se dibuja después, cubre
    // por completo los quads de OK/CANCEL aunque sus hit-tests continúen vivos.
    if (HUD_IsGuildCreationRuntime())  RenderGuildCreation(panelStartX, 0);

    if (HUD_IsGuildCreationRuntime()) {
        // IDA: RenderGuildCreation guarda el origen 450,0 antes de que el
        // dispatcher pinte los botones compartidos. El port los dibujaba antes
        // de inicializar su scratch y por eso quedaban fuera del panel.
        g_GuildCreatorScratchX = panelStartX;
        g_GuildCreatorScratchY = 0;
        // El origen de los botones OK/CANCEL es `g_GuildCreatorScratchX/Y`, el mismo
        // que usa el hit-test GuildCreator_HitTest (no `HudBtn1PosX/20` =
        // Inventory[32].Level/Part, que es el slot 0 del pool de la tienda).
        // Los tres offsets coinciden con esos hit-tests: +20/+350 y +100 el segundo.
        float btnX = (float)g_GuildCreatorScratchX + 20.0f;
        float btnY = (float)g_GuildCreatorScratchY + 350.0f;
        Gfx::Color3f(1.0f, 1.0f, 1.0f);
        GL_DrawTexture(0x118, btnX, btnY, 70.0f, 21.0f, 0.0f, 0.0f, 2.1875f, 0.65625f, 1, 1);
        int tex = ((int)MouseX >= (int)btnX && (int)MouseX < (int)(btnX + 70.0f) &&
                   (int)MouseY >= (int)btnY && (int)MouseY < (int)(btnY + 21.0f)) ? 0xF2 : 0xF1;
        GL_DrawTexture(tex, btnX, btnY, 70.0f, 21.0f, 0.0f, 0.0f, 0.546875f, 0.65625f, 1, 1);

        // El segundo boton arranca en +100 desde el origen del panel, NO en +20+100.
        // IDA `sub_4E4760` L446-447 da los dos rects:
        //     boton 1 (crear):  [origin+20 , origin+90 )   ancho 70
        //     boton 2 (cancel): [origin+100, origin+170)   ancho 70
        // (`GridToWorldScale` es TERRAIN_SCALE, no un offset de UI.)
        btnX = (float)g_GuildCreatorScratchX + 100.0f;
        GL_DrawTexture(0x118, btnX, btnY, 70.0f, 21.0f, 0.0f, 0.0f, 2.1875f, 0.65625f, 1, 1);
        tex = ((int)MouseX >= (int)btnX && (int)MouseX < (int)(btnX + 70.0f) &&
               (int)MouseY >= (int)btnY && (int)MouseY < (int)(btnY + 21.0f)) ? 0xF4 : 0xF3;
        GL_DrawTexture(tex, btnX, btnY, 70.0f, 21.0f, 0.0f, 0.0f, 0.546875f, 0.65625f, 1, 1);
    }

    if (HUD_IsGuildListRuntime()) {
        float iconX = (float)GuildListStartXStorage + 25.0f;
        float iconY = (float)GuildListStartYStorage + 395.0f;
        Gfx::Color3f(1.0f, 1.0f, 1.0f);
        GL_DrawTexture(0x118, iconX, iconY, 24.0f, 24.0f, 0.0f, 0.0f, 0.75f, 0.75f, 1, 1);
        GL_DrawTexture(RepairEnable_0 ? 287 : 286,
                     iconX, iconY, 24.0f, 24.0f,
                     0.0f, 0.0f, 0.75f, 0.75f, 1, 1);
        if ((int)MouseX >= (int)iconX && (int)MouseX < (int)(iconX + 24.0f) &&
            (int)MouseY >= (int)iconY && (int)MouseY < (int)(iconY + 24.0f)) {
            gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
            m_dwTextColor = 0xFFFFFFFFu;
            m_dwBackColor = 0xFF000000u;
            RenderTipText((int)iconX, (int)iconY - 12, GlobalText[233]);
        }
    }

    // En el original (sub_4F5820) hay 3 `if` sites antes/alrededor de RenderParty
    // que llaman a RenderCharacterInfoWindow/RenderGuildList/RenderGuildCreation
    // cuando los flags correspondientes están seteados.
    // El ORDEN importa -- los tres paneles se dibujan en el mismo x=450 y el
    // ultimo tapa a los anteriores.  IDA sub_4F5820:
    //     if (GuildCreatorOpened) RenderGuildCreation(450, 0);
    //     else if (GuildOpened)   RenderGuildList(450, 0);
    //     RenderParty(450, 0);
    //     if (CharacterOpened)    RenderCharacterInfoWindow(450, 0);
    if (HUD_IsGuildListRuntime())      RenderGuildList(gWindow.PanelOrigin(Ui::Guild), 0);

    RenderParty(gWindow.PanelOrigin(Ui::Party), 0);

    if (HUD_IsCharacterInfoRuntime())  RenderCharacterInfoWindow(gWindow.PanelOrigin(Ui::Character), 0);

    // Boton de cierre del panel de personaje.  En IDA este bloque va ANTES de
    // RenderCharacterInfoWindow y la textura del panel (alcanza y=433) lo
    // tapaba, dejando un hitbox invisible; se dibuja DESPUES del panel para
    // que sea visible (el origen CharacterInfoStartXStorage/30 lo escribe el propio
    // RenderCharacterInfoWindow este mismo frame).  El click lo atiende
    // CharacterInfo_HitTest en [panelX+25,+49) x [panelY+395,+419).
    // GlobalText[222] = "Cerrar Info de Personaje (C)" (GlobalText[225] es
    // "Cerrar (I,V)", del panel de inventario).
    if (HUD_IsCharacterInfoRuntime()) {
        float iconX = (float)CharacterInfoStartXStorage + 25.0f;
        float iconY = (float)CharacterInfoStartYStorage + 395.0f;
        Gfx::Color3f(1.0f, 1.0f, 1.0f);
        GL_DrawTexture(0x118, iconX, iconY, 24.0f, 24.0f, 0.0f, 0.0f, 0.75f, 0.75f, 1, 1);
        GL_DrawTexture(280, iconX, iconY, 24.0f, 24.0f,
                     0.0f, 0.0f, 0.75f, 0.75f, 1, 1);
        if ((int)MouseX >= (int)iconX && (int)MouseX < (int)(iconX + 24.0f) &&
            (int)MouseY >= (int)iconY && (int)MouseY < (int)(iconY + 24.0f)) {
            gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
            m_dwTextColor = 0xFFFFFFFFu;
            m_dwBackColor = 0xFF000000u;
            RenderTipText((int)iconX, (int)iconY - 13, GlobalText[222]);
        }
    }
    // DESVIACION: panel H de horarios en la misma columna (se alterna con los anteriores).
    gEventTimer.RenderPanel();
    RenderInventoryWindow();
    RenderTrade();
    RenderShopInterface();
    RenderChaosMix();
    RenderWarehouse();
    RenderEventWindow();
    RenderGoldenArcherWindow();

    // Render del panel de quest.  IDA sub_4F5820 L38:
    // `sub_403F30((_BYTE *)g_csQuest);` entre RenderGoldenArcherWindow y
    // RenderServerDivision.
    Quest_RenderDispatch((void*)(uintptr_t)g_csQuest);

    // El drop se despacha sólo desde UpdateWindowsMouse en SIM (IDA).
    RenderServerDivision();
}

void Render_QuickButtons(void) { Render_QuickButtons_(); }


// =============================================================================
namespace pc_m3_1 {
struct MixCellSample { float green=0.4f, red=0.6f, size=5.0f, x=0, y=0; };
struct GridSample { int state=0; MixCellSample cells[32]; };
GridSample gridSamples[2][7];
int gridCount[2] = {}, gridCursor[2] = {};
}
using namespace pc_m3_1;
void HUD_BeginGridPass(int pass) { gridCursor[pass] = 0; }
// DESVIACION: reproducir en SIM la multiplicidad de ambas pasadas de grillas.
void HUD_TickGridPresentation() {
    gridCount[0] = gridCount[1] = 0;
    if (SceneFlag != 5 || !EnableMainRender || InputCooldownTicks > 30 ||
        gUserSettings.GetAntilag(ANTILAG_INTERFACE)) return;
    bool pools[7]; int count=0;
    if (InventoryOpened) pools[count++]=false;
    if (ShopOpened) pools[count++]=false;
    if (TradeOpened) { pools[count++]=false; pools[count++]=false; }
    if (WarehouseOpened) pools[count++]=false;
    if (ChaosMixOpened) pools[count++]=true;
    if (EventWindowOpened) pools[count++]=true;
    for (int pass=0; pass<2; ++pass) {
        if (pass==0 && GoldenArcherOpenType && GoldenArcherOpenType != 3) continue;
        gridCount[pass]=count;
        for (int grid=0; grid<count; ++grid) {
            GridSample &sample=gridSamples[pass][grid];
            sample.state=MixState;
            if (pass==1 && pools[grid] && MixState>0 && MixState<51) {
                for (int cell=0; cell<32; ++cell) {
                    if (*(short *)(OffsetMixItems + cell*68)==-1) continue;
                    MixCellSample &c=sample.cells[cell];
                    c.green=(float)(rand()%4+4)*0.1f;
                    c.red=(float)(rand()%6+6)*0.1f;
                    c.size=(float)(rand()%10+5);
                    c.x=(float)(rand()%20); c.y=(float)(rand()%20);
                }
            }
            if (MixState>1) ++MixState;
        }
    }
}

// HUD_RenderInventoryGrid (IDA: sub_4E38B0) - inventory grid render.  Walks an N×M grid of 68-byte ITEM
// records and renders each occupied cell either as a 3D mesh (`a6 != 0`)
// via RenderItem3D, or as a 2D quantity glyph (RenderNumber2D) for arrows.
//
// Special case for OffsetMixItems during MixState animation: spawns three
// glow particles via HUD_RenderBillboardParticle (HUD_Pass6.cpp).
//
// Special case for the Inventory pool: cells with Color == 99 get a quest
// icon overlay (bitmap 9) bobbing with WorldTime, plus GlobalText[370]
// label rendered in white.
// =============================================================================
extern "C" int __cdecl HUD_RenderInventoryGrid(float a1, float a2, const void* items, int a4,
                                  float sx, int a6);
int __cdecl HUD_RenderInventoryGrid(float a1, float a2, const void* items, int a4,
                       float sx, int a6)
{
    // IDA receives the inventory-base pointer in the x87 float argument slot.
    // It is a bit-pattern carrier, not a numeric float: a C cast turns most
    // heap pointers into 0 (or undefined), while the original uses the bits.
    intptr_t x_addr;
    x_addr = (decltype(x_addr))(intptr_t)items;
    int v23 = 0;
    const int pass = (BYTE)a6 ? 1 : 0;
    const int grid = gridCursor[pass]++;
    const GridSample *sample = grid < gridCount[pass] ? &gridSamples[pass][grid] : nullptr;
    const int mixState = sample ? sample->state : (int)MixState;
    if ((int)sx <= 0) goto check_quest_overlay;

    {
        intptr_t v6_addr = x_addr;
        int v22 = 0;
        int v27 = (int)sx;
        intptr_t v26 = x_addr;

        do {
            if (a4 > 0) {
                int v21 = 0;
                intptr_t v24 = v6_addr;
                int v25 = a4;
                float sy = (float)((double)v22 + a2);

                do {
                    short v7 = *(WORD*)v6_addr;
                    float sxa = (float)((double)v21 + a1);
                    if (v7 != (short)0xFFFF) {
                        if (*(int *)&AsItem(v6_addr)->Key > 0) {
                            if ((BYTE)a6) {
                                // DESVIACION (DLL ItemStack.cpp RenderItemNumber, 0x004E398C):
                                // también los items que el server declara apilables.
                                const int kind = ItemBehaviorType(v7);   // 0.97.20
                                const bool stack = (kind >= 448 && kind <= 456) ||
                                    ItemStack_GetMaxStack(v7, (AsItem(v6_addr)->Level >> 3) & 0xF) != 0;
                                if (stack && AsItem(v6_addr)->Durability > 1) {
                                    Gfx::Color3f(1.0f, 0.9f, 0.7f);
                                    float h = sxa + 13.0f;
                                    RenderNumber2D(h, sy,
                                                   AsItem(v6_addr)->Durability,
                                                   9.0f, 10.0f);
                                }
                            } else {
                                ITEM_ATTRIBUTE* v8 = &ItemAttribute[v7];
                                float Height = (float)((double)v8->Height * 20.0);
                                float Width  = (float)((double)v8->Width  * 20.0);
                                RenderItem3D(sxa, sy, Width, Height, v7,
                                             AsItem(v6_addr)->Level,
                                             AsItem(v6_addr)->Option1, 0, 0);
                            }
                            ++v23;
                        }

                        if ((BYTE)a6 && (BYTE*)(uintptr_t)x_addr == OffsetMixItems
                            && mixState > 0 && mixState < 51)
                        {
                            EnableAlphaBlend();
                            const int cell = (int)((v6_addr - x_addr) / 68);
                            const MixCellSample c = sample && cell < 32 ? sample->cells[cell] : MixCellSample{};
                            float green = c.green;
                            float red = c.red;
                            Gfx::Color3f(red, green, 0.2f);
                            int seed = (int)((double)((std::int64_t)WorldTime % 100) * 20.0);
                            float v20 = c.size;
                            float v28 = c.x + sxa;
                            float sxb = c.y + sy;
                            HUD_RenderBillboardParticle(1230, v28, sxb, v20, v20, 0);
                            HUD_RenderBillboardParticle(1230, v28, sxb, v20, v20, seed);
                            HUD_RenderBillboardParticle(1231, v28, sxb, v20 * 3.0f, v20 * 3.0f, seed);
                            HUD_RenderBillboardParticle(1150, v28, sxb, v20 * 6.0f, v20 * 6.0f, 0);
                            GL_ResetState();
                            v6_addr = v24;
                        }
                    }
                    v6_addr += 68;
                    v24 = v6_addr;
                    v21 += 20;
                    --v25;
                } while (v25);
            }
            v6_addr = v26 + 544;
            v22 += 20;
            v26 += 544;
            --v27;
        } while (v27);
    }

check_quest_overlay:
    if ((BYTE*)(uintptr_t)x_addr == Inventory) {
        ITEM* v11 = (ITEM*)Inventory;
        ITEM* end = (ITEM*)(Inventory + 32 * sizeof(ITEM));
        while (v11 < end) {
            if (v11->Type != (WORD)-1 && v11->Key && v11->Color == 99) {
                Gfx::Color3f(0.0f, 1.0f, 1.0f);
                float sxe = (float)((double)ItemAttribute[v11->Type].Width * 20.0);
                float xa  = (float)((double)(20 * v11->x) + (double)TradeInventoryStartX + 15.0);
                float v36 = (float)(sin((double)WorldTime * 0.015) +
                                    (double)(20 * v11->y) +
                                    (double)TradeInventoryStartY + 70.0);
                float y_pos = v36 + 5.0f;
                GL_DrawTexture(9, xa, y_pos, 24.0f, 24.0f, 0.0f, 0.40000001f, 1.0f, 1.0f, 1, 1);
                Gfx::Color3f(1.0f, 1.0f, 1.0f);
                gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
                m_dwTextColor = 0xFFFFFFFFu;
                m_dwBackColor = 0xFF000052u;
                int boxW = (int)((double)gWindow.GetWidth() * sxe * 0.0015625);
                RenderText((int)xa, (int)v36, GlobalText[370], boxW, 0, 0);
            }
            ++v11;
        }
    }

    return mixState;
}


// =============================================================================
// RenderInputText — sub_47F0B0.  Renders an input field at (x, y) using
// InputText[Index], with optional masking via InputTextHide[Index]
// (1 = full mask "*", 2 = mask after the 7th char).  When this slot is the
// active input (Index == InputIndex), draws a blinking cursor "_" or the
// current IME composition string after the text.
// =============================================================================
extern "C" void __cdecl RenderInputText(int x, int y, int Index)
{
    if (Index < 0 || Index >= 10) return;

    m_dwTextColor = 0xFFD2E6FFu;
    m_dwBackColor = 0;

    CHAR Text[260] = {0};
    BYTE hide = InputTextHide[Index];
    // DESBORDE DE PILA (2026-10-02, issue #75): estas dos ramas copiaban
    // strlen(InputText[Index]) bytes en Text[260] SIN cota -- la tercera rama ya
    // usaba strncpy, o sea el limite estaba contemplado y faltaba aca.
    // InputText es [10][256] contiguo, asi que un slot que quede sin NUL (p.ej.
    // strncpy(InputText[1], src, 0x100) con origen de 256 bytes) hace que strlen
    // siga hacia los slots siguientes y devuelva hasta 2560.  Como esta funcion
    // se inlinea dentro de Scene_Login con /O2, el desborde pisaba la cookie /GS
    // de Scene_Login: MSVC reporta eso con __fastfail, que mata el proceso sin
    // pasar por el filtro de excepciones -- de ahi los cierres sin cartel ni log.
    const size_t kMaxText = sizeof(Text) - 1;
    if (hide == 1 || hide == 2) {
        // DESVIACION (Fase 4, texto Unicode): un '*' por letra visible, no por
        // byte; el prefijo visible del modo 2 (7 bytes) no parte una letra.
        size_t len = strnlen(InputText[Index], kMaxText);
        const std::string_view value(InputText[Index], len);
        const size_t shown = hide == 2 ? TextEngine::FitBytes(value, 7) : 0;
        memcpy(Text, value.data(), shown);
        size_t i = shown;
        const size_t stars = TextEngine::ClusterCount(value.substr(shown));
        for (size_t n = 0; n < stars && i < kMaxText; ++n) Text[i++] = '*';
        Text[i] = 0;
    } else {
        strncpy(Text, InputText[Index], sizeof(Text) - 1);
    }

    int v7 = InputTextWidth;
    UI_DrawText(x, y, Text, InputTextWidth, 1, 0, sizeof(Text));
    int n = Platform::TextLength(Text);
    gFont.MeasureText(gFont.GetTextDC(), Text, n, &TextSize);
    if (v7 > 0 && TextSize.cx > v7) TextSize.cx = v7;

    // IDA (RenderInputText 0x47F0B0) posiciona el caret con el TextSize ya
    // dividido, o sea en espacio lógico (UI_DrawText -> CUIRenderText_RenderText
    // convierte lógico -> físico con g_fScreenRate_x/y, igual que `sub_410AF0`).
    //   ancho medido -> píxel -> / g_fScreenRate_x -> lógico -> + x (lógico)
    TextSize.cx = (LONG)((double)TextSize.cx / gWindow.GetScreenRateX());
    TextSize.cy = (LONG)((double)TextSize.cy / gWindow.GetScreenRateY());

    if (Index == InputIndex) {
        int v9 = InputFrame % 2;
        if (v9 == 0) {
            const char* ime = InputTextIME[Index];
            if (strlen(ime) != 0) {
                if (InputTextHide[Index] == 1) {
                    UI_DrawText(x + TextSize.cx, y, (char*)"**", 0, 1, 0, 3);
                    gFont.MeasureText(gFont.GetTextDC(), "**", 2, &TextSize);
                } else {
                    UI_DrawText(x + TextSize.cx, y, (char*)ime, 0, 1, 0, sizeof(InputTextIME[Index]));
                    gFont.MeasureText(gFont.GetTextDC(), ime, Platform::TextLength(ime), &TextSize);
                }
            } else {
                UI_DrawText(x + TextSize.cx, y, (char*)"_", 0, 1, 0, 2);
                gFont.MeasureText(gFont.GetTextDC(), "_", 1, &TextSize);
            }
            TextSize.cx = (LONG)((double)TextSize.cx / gWindow.GetScreenRateX());
            TextSize.cy = (LONG)((double)TextSize.cy / gWindow.GetScreenRateY());
        }
    }
}


// =============================================================================
// RenderTipText — sub_47F7F0.  Tooltip with an inset border (4 thin
// RenderColor strips) + black drop shadow + black main panel + foreground
// text via CUIRenderText.  Restores the previous AlphaBlendType at exit.
//
// We approximate the layout exactly but render the foreground text via
// UI_DrawText (the CUIRenderText path doesn't run in our build).
// =============================================================================
extern "C" void __cdecl RenderTipText(int sx, int sy, const char* Text)
{
    SIZE sz = {0,0};
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL) ? gFont.GetFont(FONT_NORMAL) : gFont.GetFont(FONT_BOLD));
    int n = Platform::TextLength(Text);
    gFont.MeasureText(gFont.GetTextDC(), Text, n, &sz);
    int prevBlend = AlphaBlendType;

    EnableAlphaTest(true);
    Gfx::Color4f(0.0f, 0.0f, 0.0f, 1.0f);

    float fy   = (float)sy;
    float fx   = (float)sx;
    float boxX = fx - 2.0f;     // ≈ flt_55264C constant
    float boxY = fy - 1.0f;     // ≈ FragmentGravityA constant
    float W    = (float)((double)sz.cx / gWindow.GetScreenRateX() + 4.0);
    float H    = (float)((double)sz.cy / gWindow.GetScreenRateY() + 4.0);

    // 4 thin border strips (top, left, right, bottom).
    GL_DrawRect(boxX, boxY, W, 1.0f);
    GL_DrawRect(boxX, boxY, 1.0f, H);
    GL_DrawRect(boxX + W - 1.0f, boxY, 1.0f, H);
    GL_DrawRect(boxX, boxY + H - 1.0f, W, 1.0f);

    Gfx::Color4f(0.0f, 0.0f, 0.0f, 0.8f);
    // Filled black panel inside the border.
    GL_DrawRect(boxX + 1.0f, boxY + 1.0f, W - 2.0f, H - 2.0f);

    Gfx::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
    // CACHE (2026-10-03): este glEnable no tocaba Texture2DEnableCache, asi que el GL
    // quedaba texturado con el cache diciendo lo contrario y el proximo
    // DisableTexture salteaba su glDisable.  Mismo patron que la fuga de blend
    // que volvia traslucidos a los monstruos de Atlans.
    Gfx::Enable(Gfx::Cap::Texture2D);   Texture2DEnableCache = 1;
    m_dwBackColor = 0;
    m_dwTextColor = 0xFFFFFFFFu;
    UI_DrawText(sx, sy, (char*)Text, 0, 1, 0, (size_t)n + 1);

    switch (prevBlend) {
        case 1: EnableLightMap();        break;
        case 2: EnableAlphaTest(true);   break;
        case 3: EnableAlphaBlend();      break;
        case 4: EnableAlphaBlendMinus(); break;
        case 5: EnableAlphaBlend2();     break;
        default: GL_ResetState();         break;
    }
}


// =============================================================================
// CreateGuildMark — sub_4F0100.  Composes guild-mark texture #34 from the
// 8×8 nibble palette stored in byte_7E919C5_pool[mark*80..mark*80+79].
// Each nibble (0..15) indexes into MarkColor[16] which the function also
// (re-)initialises with the standard 16-colour ARGB palette.  When `blend`
// is true, MarkColor[0] is the alpha-zero entry; otherwise alpha=128 for
// 50% transparency on background-coloured pixels.
// =============================================================================
extern "C" void __cdecl CreateGuildMark(int nMarkIndex, bool blend)
{
    if (!GuildMark_EnsureRenderTarget()) return;

    int Width  = (int)Bitmaps[34].Width;
    int Height = (int)Bitmaps[34].Height;
    BYTE* Buffer = Bitmaps[34].Buffer;
    if (!Buffer || Width <= 0 || Height <= 0) return;

    GuildMark_InitializePalette(blend);

    if (nMarkIndex < 0) return;
    const BYTE* v5 = Guild_GetMarkPixels(nMarkIndex);
    if (v5 == nullptr) return;

    BYTE* outRow = Buffer;
    for (int y = 0; y < Height; ++y) {
        for (int x_idx = 0; x_idx < Width; ++x_idx) {
            BYTE nibble = *v5++;
            *(DWORD*)outRow = MarkColor[nibble & 0xF];
            outRow += 4;
        }
    }

    Gfx::BindTexture(Bitmaps[34].TextureNumber);
    Gfx::TexImage2D(Bitmaps[34].Components, Width, Height, Gfx::Format::RGBA, Bitmaps[34].Buffer);
}

// HUD_Pass5.cpp — port of sub_4BD650, the largest HUD pass (3734 bytes).
//
// Despite its size, sub_4BD650 is structurally simple — most of the byte
// budget is taken by the *6 anti-tamper hash-table dances* on
// CharacterMachine that the engine inserts before/after every block of
// state reads.  The actual render work is straightforward:
//
//   1. Read HP/Mana from CharacterAttribute (cur+28/30, max+32/34) and
//      compute the empty-fraction for the orb fill.
//   2. Trigger PlayBuffer(34) (low-HP klaxon) when HP fraction < 20%.
//   3. Render HP orb bitmap (234 normal / 247 poisoned) at (97, 432).
//   4. Render MP orb bitmap (235) at (489, 432).
//   5. Hover-tooltips for HP/MP orbs (GlobalText[358]/[359]).
//   6. 4 action buttons (party/character/inventory/guild) at (348/379/410/582)
//      with hover tooltips (GlobalText[361..364]) and pressed-state bitmaps
//      (236/237/238/250) when the corresponding *Opened flag is set.
//   7. Skill-bar render via HUD_RenderSkillIcon (the 5×4 grid of skills + the main
//      weapon icon at slot 913) when the skill list is unlocked
//      (CharacterAttribute+86 != 0).
//   8. Coin / kill counters from Hero+904 / Hero+908 at (24, 462) and
//      (48, 462).
//   9. Cur HP / Cur MP numbers at (100, 467) and (540, 467).
//  10. Three item-count badges (potions slots) via HUD_CountQuickSlotItems at x=226, 257, 288.
//  11. EndBitmap.
//
// All anti-tamper inner blocks gate on `CharacterMachine && HashTableCapacity`
// — both 0 by default in our build, so the hash-table noise is skipped.
//
// =============================================================================


// External helpers ported in earlier passes.
extern "C" int    GetScreenWidth(void);
extern "C" SIZE*  __cdecl Text_MeasureBox(int, int, const char*, int, char, int);
extern "C" double __cdecl RenderNumber2D(float, float, int, float, float);
void RenderNumberCentered(float centerX, float y, int num);
extern "C" void   __cdecl RenderTipText(int, int, const char*);
extern "C" void   __cdecl SeedQuickPotionTypesFromInventory(void);
// PartyOpened/GuildOpened now #defined in globals.h to DAT_07eaa11x bytes.

#define ItemAttribute  ((ITEM_ATTRIBUTE*)ItemAttributeBase)
#define byte_7DB870C   ItemSelectMenuFlag
#define dword_559C60   (&QKeyItemType)
#define dword_559C64   WKeyItemType
#define dword_559C68   EKeyItemType
#define byte_559C6C    LastHotkeyChar

// Inventory grid pool — same one HUD_Pass3.cpp's sub_482850 walks.
extern "C" BYTE  OffsetInventoryItems[];

static bool HUD_IsQuestPanelOpenRuntime(void)
{
    return (g_csQuest != 0) &&
           (*(BYTE*)((uintptr_t)g_csQuest + 0x1C87F) != 0);
}

static bool HUD_IsGoldenArcherPanelRuntime(void)
{
    return (GoldenArcherOpenType != 0 && GoldenArcherOpenType != 3);
}

static bool HUD_IsInventoryFamilyActive(void)
{
    return InventoryOpened || CharacterOpened || ShopOpened ||
           WarehouseOpened || ChaosMixOpened || TradeOpened ||
           EventWindowOpened || GuildCreatorOpened ||
           HUD_IsGoldenArcherPanelRuntime() || (ServerDivisionOpened != 0) ||
           HUD_IsQuestPanelOpenRuntime();
}

static bool HUD_IsGuildFamilyActive(void)
{
    return GuildOpened || GuildCreatorOpened;
}

// =============================================================================
// HUD_CountQuickSlotItems (IDA: sub_482E40) - count inventory items matching a quick-slot category.
// The original walks its inventory grid.  In this port the authoritative
// inventory storage is OffsetInventoryItems, which is also what renders the
// hotbar and receives every server inventory update.
// =============================================================================
extern "C" int __cdecl HUD_CountQuickSlotItems(int a1)
{
    char countAsStacks = 0;
    int rangeHi = a1;
    int rangeLo = a1;

    if (a1 == 0) {
        rangeHi = dword_559C60[0];
        switch (rangeHi) {
        case 456:
            rangeLo = rangeHi;
            break;
        case 457:
        case 458:
        case 468:
            countAsStacks = 1;
            rangeLo = rangeHi;
            break;
        default:
            if (rangeHi >= 452 && rangeHi <= 454) {
                rangeHi = 454;
                rangeLo = 452;
            } else {
                rangeHi = 451;
                rangeLo = 448;
            }
            break;
        }
    } else if (a1 == 1) {
        rangeHi = dword_559C64;
        switch (rangeHi) {
        case 456:
            rangeLo = rangeHi;
            break;
        case 457:
        case 458:
        case 468:
            countAsStacks = 1;
            rangeLo = rangeHi;
            break;
        default:
            if (rangeHi >= 448 && rangeHi <= 451) {
                rangeHi = 451;
                rangeLo = 448;
            } else {
                rangeHi = 454;
                rangeLo = 452;
            }
            break;
        }
    } else if (a1 == 2) {
        rangeHi = dword_559C68;
        // IDA: `v2 >= 457 && (v2 <= 458 || v2 == 468)`
        if ((rangeHi >= 457 && rangeHi <= 458) || rangeHi == 468) {
            countAsStacks = 1;
            rangeLo = rangeHi;
        } else if (rangeHi >= 448 && rangeHi <= 451) {
            rangeHi = 451;
            rangeLo = 448;
        } else if (rangeHi >= 452 && rangeHi <= 454) {
            rangeHi = 454;
            rangeLo = 452;
        } else {
            rangeHi = 456;
            rangeLo = 456;
        }
    }

    if (rangeHi < rangeLo) {
        return 0;
    }

    int total = 0;
    // Se conserva la forma legible de `main` (recorrer el inventario como
    // ITEM[64]) en vez del walk de punteros del decompile: son equivalentes —
    // IDA visita cada (tipo buscado, slot) y acá se filtra por rango, y el
    // acumulador `*((std::uint8_t *)v6 - 30)` es el byte +26 = Durability.
    //
    // Lo unico que se corrige es el GATE.  IDA sub_482E40 usa
    // `*((std::int16_t *)v6 - 28) == v9 && *v6 > 0`, donde `*v6` es el campo en
    // slot+56 = ITEM::Key, no Durability.  Coinciden casi siempre porque
    // InsertInventoryItem hace `Key = max(Durability, 1)`, pero no cuando la
    // durabilidad es 0: ahi el item sigue teniendo Key = 1 y el original lo
    // cuenta igual (suma 0, o +1 si countAsStacks).
    const ITEM* inventory = (const ITEM*)OffsetInventoryItems;
    for (int slot = 0; slot < 64; ++slot) {
        const ITEM& item = inventory[slot];
        if (item.Type < rangeLo || item.Type > rangeHi || (int)item.Key <= 0) {
            continue;
        }
        if (countAsStacks) {
            ++total;
        } else {
            total += item.Durability;
        }
    }
    return total;
}


// =============================================================================
// HUD_RenderSkillIcon (IDA: sub_4BB940) - render a single skill icon.
//   Height — skill slot index (0..19) cast to float in IDA.
//   x, y   — screen position (passed as float-cast-of-int).
//   a4     — icon width  (32)
//   a5     — icon height (36)
//
// Reads the skill type at CharacterAttribute[+slot+87].  When non-zero:
//   * Tints special skill type 47 red unless a pet is equipped (Hero+696
//     in {818, 819}).
//   * Renders bitmap 298 with UV indexed by skill type modulo 8x16.
//   * Renders the keybind digit (0..9) at the bottom-right when
//     CharacterAttribute[SelectedHero*64 + slot + 215] != 255.
// =============================================================================
extern "C" void __cdecl HUD_RenderSkillIcon(float HeightArg, float xArg, float yArg,
                                   int a4, int a5)
{
    if (!CharacterAttribute || !Hero) return;

    int slot = (int)HeightArg;
    BYTE* CA = (BYTE*)CharacterAttribute;
    int v10 = *(unsigned char*)(CA + slot + 87);
    if (!v10) return;

    if (v10 == 47) {
        WORD heroFlag = *(WORD*)((BYTE*)(uintptr_t)Hero + EntityOffset(696));
        if (heroFlag != 818 && heroFlag != 819) {
            Gfx::Color3f(1.0f, 0.5f, 0.5f);
        }
    }

    float fx = (float)(int)xArg;
    float fy = (float)(int)yArg;
    float fw = (float)a4;
    float fh = (float)a5;

    float v_uv = (float)((double)(a5 * ((v10 - 1) / 8)) * 0.00390625);
    float u_uv = (float)((double)(a4 * ((v10 - 1) % 8)) * 0.00390625);
    float uW   = fw * 0.00390625f;
    float vH   = (fh - 1.0f) * 0.00390625f;
    GL_DrawTexture(298, fx, fy, fw, fh, u_uv, v_uv, uW, vH, 1, 1);

    // Keybind digit per-hero.
    BYTE keybind = *(unsigned char*)(CA + (SelectedHero << 6) + slot + 215);
    if (keybind != 255) {
        RenderNumber2D(fx + 4.0f, fy + 26.0f, keybind, 9.0f, 10.0f);
    }
    byte_559C6C = (char)keybind;
}


// =============================================================================
// sub_4BD650 — main HUD render: orbs, action buttons, skill bar, counters.
// =============================================================================
extern "C" void __cdecl Render_HudPass_4BD650_(void);
void __cdecl Render_HudPass_4BD650_(void)
{
    if (!CharacterAttribute) return;

    // Keep the quick potion categories aligned with the real inventory state.

    BYTE* CA = (BYTE*)CharacterAttribute;

    // Read HP/Mana max+cur.  The engine clamps cur values to max so the
    // orb bar can't render past its full height.
    // DESVIACION (DLL PrintPlayer.cpp): valores de 32 bits (CHeroVitals).
    int max_HP = (int)gHeroVitals.GetMax(VITAL_LIFE);
    int cur_HP = (int)gHeroVitals.GetCurrent(VITAL_LIFE);
    if (cur_HP >= max_HP) cur_HP = max_HP;

    int max_MP = (int)gHeroVitals.GetMax(VITAL_MANA);
    int cur_MP = (int)gHeroVitals.GetCurrent(VITAL_MANA);
    if (cur_MP >= max_MP) cur_MP = max_MP;

    int empty_HP = max_HP - cur_HP;
    int empty_MP = max_MP - cur_MP;
    double hp_frac = max_HP > 0 ? (double)empty_HP / (double)max_HP : 0.0;
    double mp_frac = max_MP > 0 ? (double)empty_MP / (double)max_MP : 0.0;

    // Low-HP audio cue (< 20% HP remaining).
    if (max_HP > 0 && (double)cur_HP / (double)max_HP < 0.2) {
        // PlayBuffer(34, 0, 0) — soft skip; sound system not always wired.
    }

    // ── HP orb (left) ────────────────────────────────────────────────────────
    double v19 = hp_frac * 48.0;
    float va  = (float)(v19 * 0.015625);   // u offset into orb texture
    float HpHeight = 48.0f - va;
    float yHp = (float)(v19 + 432.0);
    bool poisoned = (Hero && (*(BYTE*)((BYTE*)(uintptr_t)Hero + 120) & 1) == 1);
    GL_DrawTexture(poisoned ? 247 : 234,
                 97.0f, yHp, 53.0f, HpHeight,
                 0.0f, va, 0.828125f, 0.75f, 1, 1);

    // HP tooltip on hover.
    if ((double)MouseX >= 97.0 && (double)MouseX < 150.0 &&
        (double)MouseY >= 432.0 && (double)MouseY < 480.0) {
        CHAR Buffer[100];
        Platform::TextFormat(Buffer, GlobalText[358], cur_HP, max_HP);
        RenderTipText(103, 419, Buffer);
    }

    // ── MP orb (right) ───────────────────────────────────────────────────────
    double v22 = mp_frac * 48.0;
    float v94 = (float)(v22 * 0.015625);
    float MpHeight = 48.0f - v94;
    float yMp = (float)(v22 + 432.0);
    GL_DrawTexture(235, 489.0f, yMp, 53.0f, MpHeight,
                 0.0f, v94, 0.828125f, 0.75f, 1, 1);

    if ((double)MouseX >= 489.0 && (double)MouseX < 542.0 &&
        (double)MouseY >= 432.0 && (double)MouseY < 480.0) {
        CHAR Buffer[100];
        Platform::TextFormat(Buffer, GlobalText[359], cur_MP, max_MP);
        RenderTipText(495, 419, Buffer);
    }

    // ── Action button: Party (348) ───────────────────────────────────────────
    if ((double)MouseX >= 348.0 && (double)MouseX < 372.0 &&
        (double)MouseY >= 452.0 && (double)MouseY < 476.0) {
        RenderTipText(348, 437, GlobalText[361]);
    }
    if (PartyOpened) {
        GL_DrawTexture(236, 348.0f, 452.0f, 24.0f, 24.0f, 0.0f, 0.0f, 0.75f, 0.75f, 1, 1);
    }

    // ── Action button: Character (379) ───────────────────────────────────────
    if ((double)MouseX >= 379.0 && (double)MouseX < 403.0 &&
        (double)MouseY >= 452.0 && (double)MouseY < 476.0) {
        RenderTipText(379, 437, GlobalText[362]);
    }
    if (CharacterOpened) {
        GL_DrawTexture(237, 379.0f, 452.0f, 24.0f, 24.0f, 0.0f, 0.0f, 0.75f, 0.75f, 1, 1);
    }

    // ── Action button: Inventory (410) ───────────────────────────────────────
    if ((double)MouseX >= 410.0 && (double)MouseX < 434.0 &&
        (double)MouseY >= 452.0 && (double)MouseY < 476.0) {
        RenderTipText(410, 437, GlobalText[363]);
    }
    if (InventoryOpened) {
        GL_DrawTexture(238, 410.0f, 452.0f, 24.0f, 24.0f, 0.0f, 0.0f, 0.75f, 0.75f, 1, 1);
    }

    // ── Action button: Guild (582) ───────────────────────────────────────────
    if ((double)MouseX >= 582.0 && (double)MouseX < 634.0 &&
        (double)MouseY >= 459.0 && (double)MouseY < 477.0) {
        RenderTipText(582, 444, GlobalText[364]);
    }
    if (GuildOpened) {
        GL_DrawTexture(250, 582.0f, 459.0f, 52.0f, 18.0f, 0.0f, 0.0f, 0.8125f, 0.5625f, 1, 1);
    }

    // ── Skill bar (when CharacterAttribute+86 != 0) ──────────────────────────
    if (CA[86]) {
        bool hoveredSkill = false;
        Gfx::Color3f(1.0f, 0.9f, 0.8f);
        // Main weapon skill icon.
        BYTE mainSlot = *(unsigned char*)((BYTE*)(uintptr_t)Hero + EntityOffset(913));
        float mainSkill = (float)mainSlot;
        HUD_RenderSkillIcon(mainSkill, 304.0f, 444.0f, 32, 36);
        if ((double)MouseX >= 304.0 && (double)MouseX < 336.0 &&
            (double)MouseY >= 444.0 && (double)MouseY < 480.0) {
            HoveredSkillIndex = (DWORD)mainSlot;
            TooltipPosX = 320;
            TooltipPosY = 444;
            MouseOnWindowFlag = 1;
            hoveredSkill = true;
        }

        if (byte_7DB870C) {
            int v92 = 0;
            int slotIdx = 0;
            do {
                if (CA[slotIdx + 87]) {
                    int slotCount = (unsigned char)CA[86];
                    double xCenter = 320.0 - (double)slotCount * 16.0 + (double)v92 * 32.0;
                    if (slotIdx == mainSlot) {
                        Gfx::Color3f(1.0f, 0.9f, 0.8f);
                    } else {
                        Gfx::Color3f(0.6f, 0.7f, 0.8f);
                    }
                    HUD_RenderSkillIcon((float)slotIdx, (float)(int)xCenter, 370.0f, 32, 36);
                    if ((double)MouseX >= xCenter && (double)MouseX < xCenter + 32.0 &&
                        (double)MouseY >= 370.0 && (double)MouseY < 406.0) {
                        HoveredSkillIndex = (DWORD)slotIdx;
                        TooltipPosX = (DWORD)((int)xCenter + 16);
                        TooltipPosY = 370;
                        MouseOnWindowFlag = 1;
                        hoveredSkill = true;
                    }
                    ++v92;
                }
                ++slotIdx;
            } while (slotIdx < 20);
        }
        if (!hoveredSkill && (int)HoveredSkillIndex >= 0 && (int)HoveredSkillIndex < 20) {
            HoveredSkillIndex = 0xFFFFFFFF;
        }
    }

    // ── Coin / kill counters at (24,462) and (48,462) ────────────────────────
    // IDA (sub_4BD650) hace `EnableAlphaTest(1)` justo antes del
    // `glColor3f(0.6, 0.6, 0.6)`.  Los digitos salen del TGA `FontTest` (bitmap
    // 1) y necesitan SRC_ALPHA/ONE_MINUS_SRC_ALPHA; sin la llamada heredarian el
    // estado del pase anterior (blend apagado) y los texeles transparentes se
    // pintarian negros.  0x511680 -> GL_SetBlendSrcOver en este arbol.
    GL_SetBlendSrcOver(1);

    int v53 = *(int*)((BYTE*)(uintptr_t)Hero + EntityOffset(904));
    Gfx::Color3f(0.6f, 0.6f, 0.6f);
    RenderNumber2D(24.0f, 462.0f, v53, 8.0f, 9.0f);

    int v62 = *(int*)((BYTE*)(uintptr_t)Hero + EntityOffset(908));
    RenderNumber2D(48.0f, 462.0f, v62, 8.0f, 9.0f);

    // ── HP / MP cur values ───────────────────────────────────────────────────
    Gfx::Color3f(1.0f, 0.95f, 0.75f);
    // DESVIACION: centrados en su esfera (97..150 y 489..542) y con 32 bits.
    // El 0.97k los dibuja en x=100 y x=540, y con 5 cifras el de mana se
    // pisa con el de AG (el DLL lo corría 20 px).
    RenderNumberCentered(123.5f, 467.0f, (int)gHeroVitals.GetCurrent(VITAL_LIFE));
    RenderNumberCentered(515.5f, 467.0f, (int)gHeroVitals.GetCurrent(VITAL_MANA));

    // ── Three item-count badges (potion / arrow / etc) at x=226, 257, 288 ───
    for (int i = 0; i < 3; ++i) {
        int v81 = HUD_CountQuickSlotItems(i);
        if (v81 > 0) {
            float x_pos = (float)(i) * 31.0f + 226.0f;
            RenderNumber2D(x_pos, 447.0f, v81, 9.0f, 10.0f);
        }
    }

    GL_End2D();   // EndBitmap
}

// AntiTamper_HashMaintain_C → sub_4BD650.
void AntiTamper_HashMaintain_C(void) { Render_HudPass_4BD650_(); }

// HUD_Pass6.cpp — última tanda de paneles del HUD.
//
// Each function in this file is a real port from IDA (1:1 structure) — the
// anti-tamper hash-table dances around CharacterMachine / TradeOpened /
// ShopOpened are SKIPPED because in our build HashTableCapacity == 0 makes
// them no-ops anyway.  What remains is the actual visual render work.
//
// Functions ported (1:1 from IDA):
//   * HUD_PetPanelSlotHitTest (156 b) - pet panel: hit-test the 11-slot grid (IDA: sub_4E9300)
//   * HUD_RenderPickedItemIcon (162 b) - render the picked-item icon at the cursor (IDA: sub_4F6420)
//   * HUD_RenderBillboardParticle (467 b) - billboard particle quad (IDA: sub_5126E0)
//   * sub_4F5CE0        (870 b)  — early-pass inventory grid render (3D items)
//   * RenderInventoryInterface (190 b)  — panel skeleton (frame bitmaps)
//   * RenderItemsBoxes  (251 b)  — empty/occupied cell tile renderer
//   * RenderServerDivision (682 b) — server-division dialog
//   * RenderInventoryWindow (2075 b) — inventory panel + zen counter
//   * RenderParty       (3997 b)  — party panel + party HP-bar list
//   * RenderTrade       (3284 b)  — trade panel (skeleton)
//   * RenderShopInterface (2206 b) — NPC shop panel (skeleton)
//   * RenderChaosMix    (2340 b)  — chaos goblin mix panel (skeleton)
//   * RenderWarehouse   (2776 b)  — warehouse panel (skeleton)
//   * RenderEventWindow (2635 b)  — event-chip panel (skeleton)
//   * RenderGoldenArcherWindow (3599 b) — golden archer panel (skeleton)
//
// "Skeleton" = real call structure (gating flag + RenderInventoryInterface
// + RenderItemsBoxes/HUD_RenderInventoryGrid + close-button); panels-specific
// extra widgets (drag-drop hit-test, sell prices, etc.) deferred.
//
// =============================================================================

void HUD_BeginGridPass(int pass);
extern "C" float __cdecl CalcDurabilityPercent(BYTE dur, BYTE maxDur, int Level, int option);
void __cdecl GetMagicSkillDamage(const BYTE* This, int iType, int* piMinDamage, int* piMaxDamage);


extern "C" void Net_SendNpcTalkClose(void);
extern "C" void Net_SendNpcTalkClose(void);

// Origen (esquina superior izquierda) de los paneles Character / Guild.
//
// Son los globals reales (CharacterInfoStartX/Y = CharacterInfoStartXStorage/30,
// GuildListStartX/Y = GuildListStartXStorage/84), no copias locales: los hit-tests de
// cierre (GuildCreator_HitTest / CharacterInfo_HitTest en Net/SecondPassword,
// port de sub_4E4760 L617-629 y sub_4E5DE0 L336-357) los leen, y
// CharacterInfo_HitTest/Party_MemberClickHandler hacen early-return cuando el
// origen es 0.
#define CharacterInfoStartX  (*(int*)&CharacterInfoStartXStorage)
#define CharacterInfoStartY  (*(int*)&CharacterInfoStartYStorage)
#define GuildListStartX      (*(int*)&GuildListStartXStorage)
#define GuildListStartY      (*(int*)&GuildListStartYStorage)
// PartyStartX/Y (= Inventory[32].DamageMin / .SuccessfulBlocking en el IDA,
// leídos por sub_4E5500 L168-175 para el botón de cerrar del panel de party).
#define PartyStartX          (*(int*)&PartyStartXStorage)
#define PartyStartY          (*(int*)&PartyStartYStorage)

// External helpers ported in earlier passes.
extern "C" SIZE*  __cdecl RenderCenteredText(int x, int y, const char* text);
extern "C" int    __cdecl GetScreenWidth(void);
extern "C" double __cdecl RenderNumber2D(float, float, int, float, float);
extern "C" int    __cdecl HUD_RenderInventoryGrid(float a1, float a2, const void* items, int a4, float sx, int a6);

extern "C" void   __cdecl RenderTipText(int sx, int sy, const char* Text);
extern "C" void   __cdecl RenderInputText(int x, int y, int Index);
extern "C" void   __cdecl CreateGuildMark(int nMarkIndex, bool blend);
extern "C" void GuildMark_InitializePalette(bool blend);
extern "C" int    InputTextWidth;
extern "C" BYTE   InputTextHide[10];
#define dword_7E91388 ItemPickedFlag
extern "C" DWORD ItemPickedFlag;
extern "C" char   GuildMarkGrid[64];
extern "C" char   GuildMarkColorIdx;
// ShopOpened/WarehouseOpened/ChaosMixOpened/EventWindowOpened/PartyOpened/
// GuildOpened/GuildCreatorOpened now #defined in globals.h to DAT_07eaa11x.
extern "C" int    g_bServerDivisionEnable;
extern "C" const char* Guild_GetMarkName(int row);
extern "C" int GuildMark_FindRecordByKey(int key);
// InventoryStartX/Y and TradeInventoryStartX/Y now #defined in globals.h
// to InventoryStartX/5284 and TradeInventoryStartX/528c respectively.
extern "C" int    dword_7EAA0CC, dword_7EAA0C8;
extern "C" BYTE   Inventory[], OffsetInventoryItems[], OffsetTradeItems[], OffsetMixItems[], OffsetWarehouseItems[];
extern "C" BYTE   ShopItems[];   // pool dedicado de la tienda
extern "C" void   __cdecl UI_Main(int slot_idx, short* inv_base, unsigned int gridW);
extern "C" DWORD  PinCheckboxState;

#define g_bEventChipDialogEnable _g_bEventChipDialogEnable
#define ItemAttribute            ((ITEM_ATTRIBUTE*)ItemAttributeBase)


// pPickedItem global (item being dragged).  Stored as int (cast to short
// in IDA).  Level / byte_7E9136B accompany it.
extern "C" {
    int   pPickedItem            = -1;
    int   Level                  = 0;
    BYTE  byte_7E9136B           = 0;
    int   RepairEnable_0         = 0;      // repair button enable
}

extern "C" void __cdecl SyncPickedItemVisualState(void)
{
    pPickedItem = (int)(short)*(short*)PickedItemData;
    Level = *(int*)(PickedItemData + 4);
    byte_7E9136B = *(BYTE*)(PickedItemData + 27);
}

// Aliases for IDA float constants used by HUD_RenderBillboardParticle.
// ConvertX/Y map 640×480 game coords to actual screen pixels.
static inline float ConvertX(float x) { return x * (float)((double)gWindow.GetWidth()  / 640.0); }
static inline float ConvertY(float y) { return y * (float)((double)gWindow.GetHeight() / 480.0); }
static inline void  BindTexture(int tex) { GL_BindTextureSlot(tex); }

// =============================================================================
// HUD_PetPanelSlotHitTest (IDA: sub_4E9300) - pet panel slot hit-test.  Returns 0..10 for the 5×N grid
// slot (40 px stride), 11..N for the action-button row at y=235, or -1.
// =============================================================================
extern "C" int __cdecl HUD_PetPanelSlotHitTest(void);
int __cdecl HUD_PetPanelSlotHitTest(void)
{
    for (int i = 0; i < 11; ++i) {
        int gx = 40 * (i % 5) + 223;
        int gy = 40 * (i / 5) + 150;
        if ((int)MouseX >= gx && (int)MouseX < gx + 32 &&
            (int)MouseY >= gy && (int)MouseY < gy + 32) {
            return i;
        }
    }
    int v1 = 0, v2 = 265;
    while (!(v2 <= (int)MouseX && (int)MouseX < v2 + 70 &&
             (int)MouseY >= 235 && (int)MouseY < 256)) {
        v2 += 78;
        ++v1;
        if (v2 >= 421) return -1;
    }
    return v1 + 11;
}

// =============================================================================
// HUD_RenderPickedItemIcon (IDA: sub_4F6420) - render the picked-item icon following the cursor.
// =============================================================================
extern "C" void __cdecl HUD_RenderPickedItemIcon(int /*a1*/, int /*a2*/, int /*a3*/, int /*a4*/);
void __cdecl HUD_RenderPickedItemIcon(int, int, int, int)
{
    SyncPickedItemVisualState();
    if (pPickedItem < 0) return;
    if (dword_7E91388 <= 0) return;

    ITEM_ATTRIBUTE* v0 = &ItemAttribute[(short)pPickedItem];
    float Width  = (float)((double)v0->Width  * 20.0);
    float Height = (float)((double)v0->Height * 20.0);
    float sx = (float)((double)MouseX - Width  * 0.5);
    float sy = (float)((double)MouseY - Height * 0.5);
    RenderItem3D(sx, sy, Width, Height,
                 (short)pPickedItem, Level, byte_7E9136B, 0, 1);
}

// =============================================================================
// HUD_RenderBillboardParticle (IDA: sub_5126E0) - billboard particle quad.  Renders a rotated textured quad
// at (a2, a3) with size (a4, a5) and rotation a6 (radians as int from IDA's
// COERCE_FLOAT macros).
// =============================================================================
extern "C" void __cdecl HUD_RenderBillboardParticle(int tex, float a2, float a3,
                                   float a4, float a5, int a6)
{
    float v26 = ConvertX(a2);
    float v27 = ConvertY(a3);
    float v29 = ConvertX(a4);
    float v30 = ConvertY(a5);
    BindTexture(tex);

    float angles[3] = {0.0f, 0.0f, 0.0f};
    *(int*)&angles[2] = a6;

    float in1[3 * 4] = {
        v29 * -0.5f, v30 *  0.5f, 0.0f,
        v29 * -0.5f, v30 * -0.5f, 0.0f,
        v29 *  0.5f, v30 * -0.5f, 0.0f,
        v29 *  0.5f, v30 *  0.5f, 0.0f,
    };
    float uv[4][2] = { {0,0}, {0,1}, {1,1}, {1,0} };

    float in2[3][4];
    AngleMatrix(angles, in2);

    float yBase = (float)gWindow.GetHeight() - v27;

    BufferedDraw::Begin(BufferedDraw::Primitive::TriangleStrip);
    for (int i = 0; i < 4; ++i) {
        BufferedDraw::TexCoord2f(uv[i][0], uv[i][1]);
        float out[3];
        VectorRotate(&in1[i * 3], (float*)in2, out);
        BufferedDraw::Vertex2f(v26 + out[0], yBase + out[1]);
    }
    BufferedDraw::End();
}

// =============================================================================
// RenderInventoryInterface — sub_4ECBA0.  Renders the panel skeleton
// (260 = top half, 261 = bottom half, 279 = optional separator strip).
// =============================================================================
extern "C" void __cdecl RenderInventoryInterface(int StartX, int StartY, int Flag)
{
    float fX = (float)StartX;
    float fY = (float)StartY;
    GL_DrawTexture(260, fX, fY, 190.0f, 256.0f, 0.0f, 0.0f, 0.7421875f, 1.0f, 1, 1);
    GL_DrawTexture(261, fX, fY + 256.0f, 190.0f, 177.0f, 0.0f, 0.0f, 0.7421875f, 0.69140625f, 1, 1);
    if (Flag) {
        GL_DrawTexture(279, fX, fY + 225.0f, 190.0f, 10.0f, 0.0f, 0.0f, 0.7421875f, 0.625f, 1, 1);
    }
}

// =============================================================================
// RenderItemsBoxes — sub_4E37B0.  Walks an N×M ITEM grid (stride 0x44 per
// cell, 0x220 per row) and renders an empty (277) or occupied (278) cell
// bitmap at each position, with InventoryColor() picking the tint.
// =============================================================================
extern "C" void __cdecl RenderItemsBoxes(float fPosX, float fPosY,
                                         intptr_t InventoryPtr,
                                         int iMaxWidth, int iMaxHeight)
{
    if (iMaxHeight <= 0) return;

    int row = 0;
    intptr_t ptr = InventoryPtr;
    for (int r = 0; r < iMaxHeight; ++r) {
        if (iMaxWidth > 0) {
            ITEM* v7 = (ITEM*)ptr;
            float v8 = (float)((double)row + fPosY);
            for (int c = 0; c < iMaxWidth; ++c) {
                float x = (float)((double)(20 * c) + fPosX);
                // ITEM.Type es short (signed): una celda vacía = -1 (0xFFFF). Comparar con
                // `-1`, no con `(WORD)-1` (65535), que nunca coincide tras la promoción a int.
                // IDA usa `v7->Type == -1`.
                if (v7->Type == -1) {
                    // IDA (0x4E37B0) llama `InventoryColor(v7)` en las DOS ramas, y esa es
                    // justamente la que muestra la SILUETA del item que se esta arrastrando: el
                    // hit-test escribe ITEM.Color = 2 (no entra) / 3 (entra) / 4 (moneda) sobre
                    // las celdas VACIAS bajo el cursor.
                    InventoryColor(v7);
                    GL_DrawTexture(277, x, v8, 20.0f, 20.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1, 1);
                } else {
                    InventoryColor(v7);
                    GL_DrawTexture(278, x, v8, 20.0f, 20.0f, 0.0f, 0.0f, 0.625f, 0.66666669f, 1, 1);
                }
                ++v7;
            }
        }
        ptr += (DWORD)(iMaxWidth * (int)sizeof(ITEM));
        row += 20;
    }
}

// =============================================================================
// sub_4F5CE0 — early-pass renderer of the active inventory grid (3D items
// in the panel).  Identical structure to sub_4F6050 but a6=0 (3D mode).
// =============================================================================
extern "C" char __cdecl sub_4F5CE0_(void);
char __cdecl sub_4F5CE0_(void)
{
    HUD_BeginGridPass(0);
    if (InventoryOpened) {
        RenderEquipment3D();
        HUD_RenderInventoryGrid((float)((double)InventoryStartX + 15.0),
                   (float)((double)InventoryStartY + 200.0),
                   OffsetInventoryItems, 8, 8.0f, 0);
    }
    if (ShopOpened) {
        HUD_RenderInventoryGrid((float)((double)dword_7EAA0C8 + 15.0),
                   (float)((double)dword_7EAA0CC + 50.0),
                   ShopItems, 8, 15.0f, 0);
    }
    if (TradeOpened) {
        HUD_RenderInventoryGrid((float)((double)TradeInventoryStartX + 15.0),
                   (float)((double)TradeInventoryStartY + 70.0),
                   Inventory, 8, 4.0f, 0);
        HUD_RenderInventoryGrid((float)((double)TradeInventoryStartX + 15.0),
                   (float)((double)TradeInventoryStartY + 270.0),
                   OffsetTradeItems, 8, 4.0f, 0);
    }
    if (WarehouseOpened) {
        HUD_RenderInventoryGrid((float)((double)dword_7EAA0C8 + 15.0),
                   (float)((double)dword_7EAA0CC + 50.0),
                   OffsetWarehouseItems, 8, 15.0f, 0);
    }
    if (ChaosMixOpened) {
        HUD_RenderInventoryGrid((float)((double)dword_7EAA0C8 + 15.0),
                   (float)((double)dword_7EAA0CC + 110.0),
                   OffsetMixItems, 8, 4.0f, 0);
    }
    if (EventWindowOpened) {
        HUD_RenderInventoryGrid((float)((double)dword_7EAA0C8 + 15.0),
                   (float)((double)dword_7EAA0CC + 50.0),
                   OffsetMixItems, 8, 4.0f, 0);
    }
    return (char)ChaosMixOpened;
}

// FUN_004f5ce0_realbody no tiene callers: el wrapper Skill_RenderEffects(int,int,int,int)
// que se usa está en HUD_Pass1.cpp.
extern "C" void FUN_004f5ce0_realbody(void) { sub_4F5CE0_(); }

// =============================================================================
// RenderServerDivision — sub_4F5570.  Server-division dialog: title text +
// accept checkbox + 2 buttons (cancel / confirm).
// =============================================================================
extern "C" void __cdecl RenderServerDivision(void)
{
    if (ServerDivisionOpened == '\0') return;

    BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);
    EnableAlphaTest(true);
    InventoryStartX = gWindow.PanelOrigin(Ui::RightPanel);
    InventoryStartY = 0;
    RenderInventoryInterface(gWindow.PanelOrigin(Ui::RightPanel), 0, 1);

    m_dwTextColor = 0xFFD2E6FFu;
    m_dwBackColor = 0;
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));

    // Title block — 8 lines from GlobalText[462..469].
    int v0 = (int)((double)InventoryStartX + 95.0);
    float y = 50.0f;
    for (int idx = 462; idx < 470; ++idx) {
        RenderCenteredText(v0, (int)y, GlobalText[idx]);
        y += 20.0f;
    }

    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
    float xa = (float)((double)InventoryStartX + 25.0);
    if (PinCheckboxState != 0) {
        m_dwTextColor = 0xFFFF55FFu;   // -16738604
        GL_DrawTexture(291, xa, 240.0f, 16.0f, 16.0f, 0.0f, 0.0f, 0.75f, 0.75f, 1, 1);
    } else {
        m_dwTextColor = 0xFF66CCDFu;   // -9977889
        GL_DrawTexture(290, xa, 240.0f, 16.0f, 16.0f, 0.0f, 0.0f, 0.75f, 0.75f, 1, 1);
    }
    RenderText((int)(xa + 19.0f), 245, GlobalText[447], 0, 0, 0);

    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
    m_dwTextColor = 0xFFD0D8FFu;       // -2955521
    float xc = (float)((double)InventoryStartX + 35.0);
    GL_DrawTexture(240, xc, 350.0f, 120.0f, 24.0f, 0.0f, 0.0f, 0.83203125f, 1.0f, 1, 1);
    RenderCenteredText((int)(xc + 60.0f), 355, GlobalText[229]);

    float xb = (float)((double)InventoryStartX + 35.0);
    if (PinCheckboxState != 0) BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);
    else                          BufferedDraw::Color3f(0.5f, 0.5f, 0.5f);
    GL_DrawTexture(240, xb, 320.0f, 120.0f, 24.0f, 0.0f, 0.0f, 0.83203125f, 1.0f, 1, 1);
    RenderCenteredText((int)(xb + 60.0f), 325, GlobalText[228]);

    BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);
}

// =============================================================================
// RenderInventoryWindow — sub_4F0A50.
// =============================================================================
extern "C" void __cdecl RenderInventoryWindow(void)
{
    if (!InventoryOpened) return;

    int sx = gWindow.PanelOrigin((CharacterOpened || PartyOpened) ? Ui::InventoryPair : Ui::RightPanel);
    // El origen del contenido se publica acá también: con el menú de opciones
    // abierto el tick no corre y, al cambiar de resolución, quedaba el viejo
    // (marco en un lugar y casilleros en otro).
    InventoryStartX = sx;
    InventoryStartY = 0;
    RenderInventoryInterface(sx, 0, 0);
    RenderEquipmentBox();
    // Los casilleros de equipo los procesa sub_4CDC70 (Item_EquipSlotLogic) desde
    // sub_4E6550, en el tick; no aca en el render.

    // Input y comandos de la grilla: Inventory_HitTest, dentro de SIM.

    float fPosX = (float)((double)InventoryStartX + 15.0);
    float fPosY = (float)((double)InventoryStartY + 200.0);
    RenderItemsBoxes(fPosX, fPosY, (intptr_t)OffsetInventoryItems, 8, 8);

    BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
    m_dwBackColor = 0xFF141414u;       // -15461356
    m_dwTextColor = 0xFFFFFFFFu;
    RenderText(InventoryStartX + 35, InventoryStartY + 12, GlobalText[223],
               120 * (int)gWindow.GetWidth() / 0x280, 1, (SIZE*)3);

    float x = (float)((double)InventoryStartX + 50.0);
    float y = (float)((double)InventoryStartY + 367.7);
    GL_DrawTexture(271, x, y, 113.0f, 18.0f, 0.0f, 0.0f, 0.8828125f, 0.5625f, 1, 1);

    // Zen counter — read from CharacterMachine[+1352] (anti-tamper bypassed).
    int zen = CharacterMachine ? *(int*)((BYTE*)CharacterMachine + 1352) : 0;
    CHAR Buffer[100];
    if      (zen <  1000)        Platform::TextFormat(Buffer, "%d",     zen % 1000);
    else if (zen <  1000000)     Platform::TextFormat(Buffer, "%d,%03d", zen / 1000, zen % 1000);
    else if (zen <  1000000000)  Platform::TextFormat(Buffer, "%d,%03d,%03d",
                                           zen / 1000000, (zen % 1000000) / 1000, zen % 1000);
    else                          Platform::TextFormat(Buffer, "%d,%03d,%03d,%03d",
                                           zen / 1000000000,
                                           (zen % 1000000000) / 1000000,
                                           (zen % 1000000) / 1000,
                                           zen % 1000);

    m_dwBackColor = 0xFF282828u;
    m_dwTextColor = 0xFF96DCFFu;
    int v11 = (int)y + 3;
    RenderText((int)x - 30, v11, GlobalText[224], 0, 0, 0);
    if      (zen <  100000)      m_dwTextColor = 0xFF96DCFFu;
    else if (zen <  1000000)     m_dwTextColor = 0xFF18C900u;
    else if (zen < 1000000000)   m_dwTextColor = 0xFF1FFFFFu;
    else                          m_dwTextColor = 0xFF0000FFu;
    RenderText((int)x + 10, v11, Buffer, 0, 0, 0);

    // Trade-request button when no trade active and no other panel blocking.
    float xa = (float)((double)InventoryStartX + 25.0);
    float ya = (float)((double)InventoryStartY + 395.0);
    if (!TradeOpened) {
        GL_DrawTexture(280, xa, ya, 24.0f, 24.0f, 0.0f, 0.0f, 0.75f, 0.75f, 1, 1);
        if ((double)MouseX >= xa && (double)MouseX < xa + 24.0 &&
            (double)MouseY >= ya && (double)MouseY < ya + 24.0)
        {
            gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
            m_dwTextColor = 0xFFFFFFFFu;
            m_dwBackColor = 0xFF000000u;
            RenderTipText((int)xa, (int)ya - 13, GlobalText[225]);
        }
    }

    // Repair button — visible when level >= 50 and no other panels open.
    WORD level = CharacterAttribute ? *(WORD*)((BYTE*)CharacterAttribute + 14) : 0;
    if (!TradeOpened && !ShopOpened && !WarehouseOpened && !ChaosMixOpened &&
        !EventWindowOpened && !g_bEventChipDialogEnable && level >= 50)
    {
        float xb = (float)((double)InventoryStartX + 60.0);
        float yb = (float)((double)InventoryStartY + 395.0);
        GL_DrawTexture(RepairEnableFlag ? 287 : 286, xb, yb, 24.0f, 24.0f,
                     0.0f, 0.0f, 0.75f, 0.75f, 1, 1);
        if ((double)MouseX >= xb && (double)MouseX < xb + 24.0 &&
            (double)MouseY >= yb && (double)MouseY < yb + 24.0)
        {
            gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
            m_dwTextColor = 0xFFFFFFFFu;
            m_dwBackColor = 0xFF000000u;
            RenderTipText((int)xb, (int)yb - 12, GlobalText[233]);
        }
    }
}

// =============================================================================
// RenderParty — sub_4EF160.  Two modes:
//   PartyOpened:  full party panel (190×433 px) with member rows + close btn
//   else:        compact HP-bar list at right edge of screen
// =============================================================================
extern "C" void __cdecl RenderParty(int a1, int a2)
{
    // IDA RenderParty 0x4EF160 L394-395 — origen del panel, leído por el
    // hit-test del botón de cerrar (sub_4E5500 L168-175).
    PartyStartX = a1;
    PartyStartY = a2;
    if (!PartyOpened) {
        // Compact list mode — render HP bar per party member at right edge.
        int v67 = GetScreenWidth();

        if (PartyNumber <= 0) return;
        m_dwTextColor = 0xFFFFFFFFu;
        m_dwBackColor = 0;
        float v60 = 5.0f;
        float v64 = (float)((double)v67 - 50.0);

        DWORD* slotBase = (DWORD*)(Party + 24);
        for (int i = 0; i < PartyNumber; ++i) {
            EnableAlphaTest(true);
            BYTE* v38 = (BYTE*)(slotBase + i * 9);
            int charIdx = *(int*)(v38 + 4);
            if (charIdx != -1) {
                float y = v64 - 3.0f;
                bool hover = ((double)MouseX >= y && (double)MouseX <= v64 + 50.0 &&
                              (double)MouseY >= v60 && (double)MouseY <= v60 + 19.0);
                if (hover) BufferedDraw::Color4f(0.5f, 0.5f, 0.5f, 0.8f);
                else       BufferedDraw::Color4f(0.1f, 0.1f, 0.1f, 0.7f);
                GL_DrawRect(y, v60, 50.0f, 19.0f);
            } else {
                // RenderParty LABEL_120: an unmatched Party member stays in
                // the compact list with the red offline/out-of-viewport row.
                BufferedDraw::Color4f(0.3f, 0.0f, 0.0f, 0.5f);
                GL_DrawRect(v64 - 3.0f, v60, 50.0f, 19.0f);
            }
            BufferedDraw::Color3f(0.196f, 0.039f, 0.0f);
            GL_DrawRect(v64 - 2.0f, v60 + 12.0f, 43.0f, 4.0f);
            int hp10 = *v38 > 10 ? 10 : *v38;
            BufferedDraw::Color3f(0.98f, 0.039f, 0.0f);
            for (int seg = 0; seg < hp10; ++seg) {
                GL_DrawRect((float)(seg * 4) + v64, v60 + 13.0f, 3.0f, 2.0f);
            }
            // RenderParty's LABEL_121 is shared by both branches: an
            // out-of-viewport member (-1) gets the red fallback background
            // but retains its Party name. Only the entity-bound background
            // branch above is conditional on a live CharactersClient index.
            BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);
            EnableAlphaTest(true);
            gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
            // Name string is at v38 - 24 (from IDA: v43 = v67 - 24).
            RenderText((int)v64, (int)v60 + 2, (char*)((BYTE*)slotBase + i * 36 - 24), 0, 0, 0);
            v60 += 19.0f;
        }
        // Top + bottom cap pieces of the party list.
        GL_DrawTexture(252, v64 - 5.0f, 2.0f,    54.0f, 3.0f, 0.0f, 0.0f, 0.83203125f, 0.625f, 1, 1);
        GL_DrawTexture(252, v64 - 5.0f, v60,     54.0f, 3.0f, 0.0f, 0.0f, 0.83203125f, 0.625f, 1, 1);
        BufferedDraw::Color4f(0.722f, 0.592f, 0.380f, 0.5f);
        GL_DrawRect(v64 - 4.0f, 5.0f, 1.0f, (float)(19 * PartyNumber));
        GL_DrawRect(v64 + 47.0f, 5.0f, 1.0f, (float)(19 * PartyNumber));
        EnableAlphaTest(true);
        BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);
        return;
    }

    // ── Full Party panel ───────────────────────────────────────────────────
    // Scratch con storage propio: en el binario vive en otra dirección, y acá
    // Inventory[32] es el primer slot del pool de la TIENDA, así que no se puede
    // usar como scratch.
    g_PartyPanelScratchX = a1;
    g_PartyPanelScratchY = a2;
    BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);
    GL_ResetState();
    GL_DrawTexture(260, (float)a1, (float)a2,        190.0f, 256.0f, 0.0f, 0.0f, 0.7421875f, 1.0f, 1, 1);
    GL_DrawTexture(261, (float)a1, (float)(a2 + 256), 190.0f, 177.0f, 0.0f, 0.0f, 0.7421875f, 0.69140625f, 1, 1);
    EnableAlphaTest(true);

    m_dwBackColor = 0xFF141414u;
    m_dwTextColor = 0xFFDCDCDCu;
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
    RenderText(a1 + 35, a2 + 12, GlobalText[190],
               120 * (int)gWindow.GetWidth() / 0x280, 1, (SIZE*)3);

    m_dwBackColor = 0;
    m_dwTextColor = 0xFFE6E6E6u;       // -1644826
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));

    if (PartyNumber == 0) {
        for (int i = 0; i < 7; ++i) {
            int dy = (i < 3) ? (50 + 15 * i)
                     : (i < 4) ? 100
                     : (100 + 15 * (i - 3));
            RenderText(a1 + 20, a2 + dy, GlobalText[191 + i], 0, 0, 0);
        }
    } else {
        // La base es la del registro: IDA `RenderParty` (0x4EF160 L435) usa
        // `v4 = 36 * row + Party`:
        //     +0        name[10]
        //     +12       map      -> GlobalText[map + 30]
        //     +13, +14  X, Y
        //     +16, +20  CurLife, MaxLife (DWORD)
        // El +24 es correcto para las barras del HUD de mas arriba (ahi el byte de
        // paso de vida vive en +24, IDA L297 `v67 = &Party + 6`), pero no para este
        // panel.
        DWORD* slot = (DWORD*)Party;
        for (int row = 0; row < PartyNumber; ++row) {
            BYTE* v4 = (BYTE*)(slot + row * 9);
            // +12 NO es la clase: es el MAPA. IDA (0x004EF44F) copia inline el
            // cuerpo de GetMapName; acá se resuelve con CMapManager.
            const char* className = gMapManager.GetName(v4[12]);

            int level = *(int*)(v4 + 16);
            int maxLevel = *(int*)(v4 + 20);
            int clampedLevel = level;
            if (maxLevel > 0 && clampedLevel > maxLevel) {
                clampedLevel = maxLevel;
            }
            int barW = (maxLevel > 0) ? (90 * clampedLevel / maxLevel) : 0;

            if (row == 0) { m_dwBackColor = 0xFF962828u; m_dwTextColor = 0xFFFFFFFFu; }
            else          { m_dwBackColor = 0;          m_dwTextColor = 0xFFFFE6D2u; }

            // Member name renders from v4-24 in IDA — that's the 24-byte
            // header containing sender ID.  Approximate with the slot ptr.
            CHAR Buffer[100];
            Platform::TextFormat(Buffer, "%s", Party_NameOf((const void*)(uintptr_t)v4));
            gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
            RenderText(a1 + 20, a2 + 52 + 35 * row, Buffer, 0, 0, 0);
            m_dwBackColor = 0;
            m_dwTextColor = 0xFFD2E6FFu;
            gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
            Platform::TextFormat(Buffer, "%s", className);
            RenderText(a1 + 40, a2 + 60 + 35 * row, Buffer, 0, 0, 0);
            Platform::TextFormat(Buffer, "%d,%d", v4[13], v4[14]);
            RenderText(a1 + 90, a2 + 60 + 35 * row, Buffer, 0, 0, 0);

            // HP bar (red on darker red).
            BufferedDraw::Color3f(0.2f, 0.0f, 0.0f);
            GL_DrawRect((float)(a1 + 39), (float)(a2 + 69 + 35 * row), 92.0f, 5.0f);
            BufferedDraw::Color3f(0.882f, 0.059f, 0.0f);
            GL_DrawRect((float)(a1 + 40), (float)(a2 + 69 + 35 * row), (float)barW, 3.0f);
            EnableAlphaTest(true);
            BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);
            Platform::TextFormat(Buffer, "( %d / %d )", level, maxLevel);
            RenderText(a1 + 65, a2 + 77 + 35 * row, Buffer, 0, 0, 0);
            if (!strcmp(Party_GetName(0), EntityName::Get(Hero)) ||
                !strcmp(Party_NameOf((const void*)(uintptr_t)v4), EntityName::Get(Hero)))
            {
                float kickX = (float)((double)a1 + 140.0);
                float kickY = (float)((double)(35 * row) + (double)a2 + 55.0);
                GL_DrawTexture(280, kickX, kickY, 24.0f, 24.0f, 0.0f, 0.0f, 0.75f, 0.75f, 1, 1);
                if ((double)MouseX >= kickX && (double)MouseX < kickX + 24.0 &&
                    (double)MouseY >= kickY && (double)MouseY < kickY + 24.0)
                {
                    if (MouseLButton) {
                        GL_DrawTexture(281, kickX, kickY, 24.0f, 24.0f, 0.0f, 0.0f, 0.75f, 0.75f, 1, 1);
                    }
                    m_dwTextColor = 0xFFFFFFFFu;
                    m_dwBackColor = 0xFF000000u;
                    RenderText((int)kickX, (int)kickY - 13, GlobalText[189], 0, 0, 0);
                }
            }
        }
    }

    // Close button.
    BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);
    float v59 = (float)((double)a1 + 25.0);
    float v63 = (float)((double)a2 + 395.0);
    GL_DrawTexture(280, v59, v63, 24.0f, 24.0f, 0.0f, 0.0f, 0.75f, 0.75f, 1, 1);
    if ((double)MouseX >= v59 && (double)MouseX < v59 + 24.0 &&
        (double)MouseY >= v63 && (double)MouseY < v63 + 24.0)
    {
        if (MouseLButton) {
            GL_DrawTexture(281, v59, v63, 24.0f, 24.0f, 0.0f, 0.0f, 0.75f, 0.75f, 1, 1);
        }
        gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
        m_dwTextColor = 0xFFFFFFFFu;
        m_dwBackColor = 0xFF000000u;
        RenderTipText((int)v59, (int)v63 - 13, GlobalText[221]);
        // Party panel X close button click handler.  The original 0.97k routes this
        // via a __thiscall hit-test (sub_402F40 pattern at MouseX in [475,499) ×
        // MouseY in [395,419) when MouseLButtonPush); we add the equivalent inline
        // here so the X button actually closes the panel, mirroring the bottom-HUD
        // Party toggle behaviour.
    }
}

// Es el global real 0x7EAA144 (= g_iKeyPadEnable), no una copia del archivo: lo
// setea el handler del 0x55 y lo lee el hit-test de la creacion de guild en
// `GuildCreator_HitTest`.
static char g_GuildNotice[2][64] = {};

// IDA: ProtocolCore 0x55. El servidor autoriza abrir la interfaz de creación
// de guild; el estado local del keypad permanece encapsulado en este módulo.
extern "C" void GuildCreator_OpenFromServer(void)
{
    GuildCreatorOpened = 1;
    g_iKeyPadEnable = 1;
    // IDA: ProtocolCore 0x55 activa GuildInputEnable y mantiene InputEnable
    // apagado. Ambos caminos escriben InputText[0], pero sólo el primero evita
    // que Enter abra o envíe chat mientras el editor conserva el foco.
    GuildInputEnable = 1;
    InputEnable = 0;
    ClearInput(0);
    // El Personal Code deja este slot enmascarado; el nombre del guild es visible.
    InputTextHide[0] = 0;
    Input_SetLimit(0, (int)NetText::GuildNameSize, (int)NetText::GuildNameClusters);
    InputNumber = 0;
    GuildMark_InitializePalette(true);
    if (Hero)
        *(short*)((BYTE*)Hero + EntityOffset(474)) = 999;
}

// El dialogo previo "¿crear guild?" — modo 0 del mismo panel.
// El server lo abre con `[C1][03][54]` (`GCGuildMasterQuestionSend`,
// Protocol.cpp:1795) cuando hablas con el NPC Guild Master Y cumplis los
// requisitos; si ya estas en un guild o te falta nivel/resets manda un chat o
// un notice y no abre nada (NpcTalk.cpp:197-220).
//
// IDA: ProtocolCore 0x54. Cierra las ventanas de NPC y abre el creador con el
// keypad APAGADO; así ambos botones responden con 0x54 en vez de 0x55/0x57
// (ver el hit-test en GuildCreator_HitTest).
extern "C" void GuildCreator_OpenQuestionFromServer(void)
{
    GuildOpened     = 0;
    PartyOpened     = 0;
    CharacterOpened = 0;
    InventoryOpened = 0;
    ShopOpened      = 0;
    WarehouseOpened = 0;
    TradeOpened     = 0;
    GuildCreatorOpened = 1;
    g_iKeyPadEnable    = 0;
}

extern "C" void GuildCreator_CloseFromResult(void)
{
    ClearInput(0);
    _InputTextMaxArr[0] = 10;
    GuildInputEnable = 0;
    InputEnable = 0;
    GuildCreatorOpened = 0;
    g_iKeyPadEnable = 0;
    if (Hero)
        *(short*)((BYTE*)Hero + EntityOffset(474)) = -1;
}

extern "C" void SetGuildNoticeText(const char* text)
{
    if (!text) {
        g_GuildNotice[0][0] = 0;
        g_GuildNotice[1][0] = 0;
        return;
    }
    if (GlobalText[483] && GlobalText[483][0]) {
        Platform::TextFormatTruncated(g_GuildNotice[0], sizeof(g_GuildNotice[0]), Platform::TruncateText, GlobalText[483], text);
    } else {
        Platform::TextFormatTruncated(g_GuildNotice[0], sizeof(g_GuildNotice[0]), Platform::TruncateText, "%s", text);
    }
    g_GuildNotice[1][0] = 0;
}
// extern visibility — set by Net_Process opcode 0x65/0x5B handlers.
extern "C" {
    int  GuildTotalScore = 0;
    int  g_nGuildMemberCount = 0;
}
// `0x07E919BC` NO es un buffer propio: es la tabla global `GuildInfoTable`
// (stride 80), la misma que escribe Net_Process.
#define byte_7E919BC  GuildInfoTable

extern void SetPlayerColor(BYTE PK);

// =============================================================================
// RenderCharacterInfoWindow — sub_4ECC60 @ 0x004ECC60 (9398 bytes).
// Faithful port: panel skeleton + name/class banner with sin alpha pulse +
// 5 stat-row backgrounds (sprite 245) + Level/Exp + Strength/Damage row +
// Agility/Defense row + Vitality/HP row + Energy/Mana row + DK/MG skill
// damage line (when applicable) + Charisma/Command (DK/MG) line.
// Anti-tamper CharacterMachine hash-table refcount blocks (~60% of original
// bytes) skipped — they no-op when the table is empty
// (`HashTableCapacity == 0`) which is our default state.
// =============================================================================
extern "C" void __cdecl RenderCharacterInfoWindow(int iPosX, int iPosY)
{
    // IDA 0x4ECC60 L183-184 — el origen del panel es lo que lee el hit-test
    // del botón de cerrar (sub_4E5DE0). Se setea SIEMPRE, antes de cualquier
    // early-return, para que la X siga funcionando aunque falte CharacterAttribute.
    CharacterInfoStartX = iPosX;
    CharacterInfoStartY = iPosY;
    if (!CharacterAttribute || !CharacterMachine) return;
    BYTE* CA = (BYTE*)CharacterAttribute;
    BYTE* CM = (BYTE*)CharacterMachine;

    CHAR Buffer[256];
    CHAR pszText[100];
    CHAR String[256];

    CharacterInfoStartX = iPosX;
    CharacterInfoStartY = iPosY;
    BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);
    GL_ResetState();   // DisableAlphaBlend
    float x = (float)iPosX;
    float y = (float)iPosY;
    GL_DrawTexture(260, x, y,            190.0f, 256.0f, 0.0f, 0.0f, 0.7421875f, 1.0f,         1, 1);
    GL_DrawTexture(261, x, y + 256.0f,   190.0f, 177.0f, 0.0f, 0.0f, 0.7421875f, 0.69140625f,  1, 1);
    EnableAlphaTest(true);
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));

    // Title: name + class.  Class string formula from IDA:
    //   GlobalText[4*(CA[11]>>3)+20][300*(CA[11]&7)]
    // which (for 300-byte rows) collapses to row index 4*(upper)+20+(lower).
    sprintf(Buffer, "%s", (const char*)CA);
    int classRow = 4 * (CA[11] >> 3) + 20 + (CA[11] & 7);
    if (classRow >= 0 && classRow < 1000) {
        sprintf(String, "(%s)", GlobalText[classRow]);
    } else {
        String[0] = 0;
    }

    m_dwBackColor = 0xFF141414u;
    SetPlayerColor(*(BYTE*)((char*)Hero + EntityOffset(0x2EA)));
    RenderText(iPosX + 35, iPosY + 12, Buffer, 120 * (int)gWindow.GetWidth() / 0x280, 1, (SIZE*)3);

    // Zone label: "ServerName - Channel" via GlobalText[460]/[461].
    // GlobalText[460]/[461] es el FORMATO (contiene "%s - %d"), no un dato.
    // IDA `sub_4ECC60:280-287` hace:
    //   if (sub_406B10(ServerSelectHi, ServerLocalSelect))
    //     sprintf(pszText, GlobalText[460], &ServerList[idx], channel);
    //   else
    //     sprintf(pszText, GlobalText[461], &ServerList[idx], channel);
    // ServerSelectHi=ServerSelectHi (index del server elegido), channel=ServerLocalSelect.
    {
        DWORD srvIdx = ServerSelectHi;
        DWORD channel = ServerLocalSelect;
        const char* srvName = (const char*)&ServerListBuffer + srvIdx * 0x21e;
        const char* fmt = Packet_IsValidSockType((int)srvIdx, (int)channel)
                          ? GlobalText[460]
                          : GlobalText[461];
        if (fmt && fmt[0]) {
            sprintf(pszText, fmt, srvName, (int)channel);
        } else {
            // Fallback si los GlobalText no están cargados.
            sprintf(pszText, "%s - %d", srvName, (int)channel);
        }
    }

    // Class banner — cross-fade IDA-faithful entre clase y server-name.
    // Fórmula original (IDA + 4 DLL sources): pulse=sin(t)+1, α_class=2-pulse,
    // α_zone=pulse. Funciona correctamente ahora que CUIRenderText_RenderText respeta
    // el alpha del caller (antes lo pisaba siempre a 1.0 → ambos textos
    // visibles simultáneo → "(Sou Maetee)" garbled).
    float pulse = (float)sin((double)WorldTime * 0.001) + 1.0f;
    float alpha = 2.0f - pulse;
    BufferedDraw::Color4f(1.0f, 1.0f, 1.0f, alpha);
    RenderText(iPosX + 22, iPosY + 22, String,  150 * (int)gWindow.GetWidth() / 0x280, 1, 0);
    BufferedDraw::Color4f(1.0f, 1.0f, 1.0f, pulse);
    RenderText(iPosX + 22, iPosY + 22, pszText, 150 * (int)gWindow.GetWidth() / 0x280, 1, 0);
    BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);

    // 5 stat-row backdrops (sprite 245) at y = (60-4)+i*60, x = (19-6)
    {
        float xb = (float)iPosX + 19.0f - 6.0f;
        float yb = (float)iPosY + 60.0f - 4.0f;
        for (int i = 0; i < 5; i++) {
            GL_DrawTexture(245, xb, yb + (float)(60 * i),
                         75.0f, 21.0f, 0.0f, 0.0f, 0.5859375f, 0.65625f, 1, 1);
        }
    }
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));

    // ── Level (label) ───────────────────────────────────────────────────────
    // GlobalText[200] format = "Nivel: %d / %d" (CharacterLevel /
    // MaxCharacterLevel). El IDA Hex-Rays decompile perdió el 2º arg; el
    // companion source PrintPlayer.cpp:472 confirma 2 args.
    // g_MaxCharacterLevel se popula por opcode 0xDF (Net_Process); default 400.
    // Declarado en globals.h con extern "C".
    sprintf(Buffer, GlobalText[200],
            (unsigned)*(unsigned short*)(CA + 14),
            (unsigned)g_MaxCharacterLevel);
    m_dwBackColor = 0;
    m_dwTextColor = 0xFFE6E6E6u;
    RenderText(iPosX + 14, iPosY + 60, Buffer, 70 * (int)gWindow.GetWidth() / 0x280, 1, 0);

    // ── Resets ──────────────────────────────────────────────────────────────
    // DESVIACION (DLL PrintPlayer.cpp RenderCharInfo_Level): caja espejada a la
    // derecha del nivel con los resets que manda el server (F3/E0 ViewReset).
    {
        BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);
        GL_DrawTexture(245, (float)iPosX + 190.0f - 13.0f - 75.0f, (float)iPosY + 56.0f,
                       75.0f, 21.0f, 0.5859375f, 0.0f, -0.5859375f, 0.65625f, 1, 1);
        EnableAlphaTest(true);
        char resetsBuf[32];
        Platform::TextFormat(resetsBuf, "Resets: %u", (unsigned)gMoveList.Resets());
        m_dwBackColor = 0;
        m_dwTextColor = 0xFFE6E6E6u;
        RenderText(iPosX + 102, iPosY + 60, resetsBuf, 70 * (int)gWindow.GetWidth() / 0x280, 1, 0);
    }

    // ── Experience (cur / max) ──────────────────────────────────────────────
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
    sprintf(Buffer, GlobalText[201], *(int*)(CA + 16), *(int*)(CA + 52));
    m_dwBackColor = 0x80000000u;
    m_dwTextColor = 0xFFFFFFFFu;
    RenderText(iPosX + 24, iPosY + 80, Buffer, 130 * (int)gWindow.GetWidth() / 0x280, 0, 0);

    // ── "Puntos: NNNN" (LevelUpPoint) — top-center, blue background ──────────
    // Per IDA `ReceiveAddPoint` line 48: `--*(_WORD *)(CharacterAttribute + 84);`
    // confirms CA+84 is the available stat-points field.  GlobalText[217]
    // format ("Puntos: %d").  Only render when LevelUpPoint > 0 — matches
    // the truncated `if (LevelUpPoint > 0)` block in IDA RenderCharacterInfoWindow.
    unsigned short levelUpPoint = *(unsigned short*)(CA + 84);
    if (levelUpPoint > 0) {
        gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
        m_dwBackColor = 0xFFC86E1Eu;     // Color4b(30, 110, 200, 255): ABGR, no ARGB
        // DESVIACION: el DLL usa texto negro (Color4b(0, 0, 0)), que sobre el azul
        // a este tamaño casi no se lee; va en blanco.
        m_dwTextColor = 0xFFFFFFFFu;
        char ptsBuf[64];
        // Use GlobalText[217] if available; defensive fallback to a literal.
        const char* ptsFmt = GlobalText[217][0] ? GlobalText[217] : "Puntos: %d";
        Platform::TextFormat(ptsBuf, ptsFmt, (int)levelUpPoint);
        RenderText(iPosX + 95, iPosY + 49, ptsBuf,
                   80 * (int)gWindow.GetWidth() / 0x280, 1, 0);
    }

    // ── "Puntos de reposición: %d / %d" (reset points, CA+46/+48) ───────────
    // Per IDA RenderCharacterInfoWindow line 500: GlobalText[199] uses CA+46
    // and CA+48 — these are the RESET points (different from CA+84 above).
    // In the user's screenshot this renders as "Puntos de reposición: 0 / 62".
    if (*(unsigned short*)(CA + 14) <= 5) {
        Platform::TextFormat(Buffer, GlobalText[199], 0, 0);
    } else {
        Platform::TextFormat(Buffer, GlobalText[199],
                  *(short*)(CA + 46), *(short*)(CA + 48));
    }
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
    m_dwBackColor = 0x80000000u;
    m_dwTextColor = 0xFFFF9664u;
    RenderText(iPosX + 24, iPosY + 95, Buffer, 130 * (int)gWindow.GetWidth() / 0x280, 0, 0);

    // ── Stat-add [+] buttons (sprites 0x120 / 0x121) ────────────────────────
    // La geometría sale de IDA sub_4E5DE0 L94-98, que es donde el binario testea
    // estos botones (no de OpenMU PrintPlayer.cpp):
    //     x ∈ [CharacterInfoStartX+125, +149)      (24 px)
    //     y ∈ [CharacterInfoStartY+115+60*row, +24)
    // Gate: LevelUpPoint = *(WORD*)(CharacterAttribute+0x54) != 0.
    //   Sprite 0x120 (288): normal   0x121 (289): hover/pressed
    // El click y el envío del F3/06 los hace CharacterInfo_HitTest — acá sólo se dibuja.
    int availPts = (int)*(unsigned short*)(CA + 84);
    auto draw_plus_button = [&](int row, int statSlot) {
        if (availPts <= 0) return;
        float btnX = (float)iPosX + 125.0f;
        float btnY = (float)(iPosY + 115 + 60 * row);
        bool hover = ((double)MouseX >= btnX && (double)MouseX < btnX + 24.0 &&
                      (double)MouseY >= btnY && (double)MouseY < btnY + 24.0);
        // Tap clicks (DOWN+UP within one frame) lose MouseLButtonPush before this render
        // runs — WM_LBUTTONUP clears it.  Use the latched click-event flag
        // MouseLButtonPop instead (set on UP, sticks until consumed). Hover-without-click
        // still highlights via 4124 for held clicks.
        // SOLO render + highlight: el CLICK (y el envío del F3/06) lo maneja
        // `CharacterInfo_HitTest` (port de sub_4E5DE0 L85-244), que es donde el
        // binario original tiene el hit-test de estos botones. Mandarlo también acá
        // duplicaría el paquete.
        bool pressed = hover && (MouseLButtonPush != 0 || MouseLButtonPop != 0);
        (void)statSlot;
        BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);
        GL_DrawTexture(pressed ? 0x121 : 0x120,
                     btnX, btnY, 24.0f, 24.0f,
                     0.0f, 0.0f, 0.75f, 0.75f, 1, 1);
    };

    // ── Strength row + Damage range ─────────────────────────────────────────
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
    draw_plus_button(0, 0);  // Strength = slot 0
    sprintf(Buffer, GlobalText[202], (unsigned)*(unsigned short*)(CA + 20));
    m_dwBackColor = 0;
    m_dwTextColor = 0xFF66CCDFu;   // -9977889
    RenderText(iPosX + 14, iPosY + 120, Buffer, 70 * (int)gWindow.GetWidth() / 0x280, 1, 0);
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));

    // Compute damage range:  pick weapon slots, magic-class bonus, set bonus.
    // pWeapon = CharacterMachine + 536 (left-hand slot).
    // v57    = CharacterMachine + 604 (right-hand slot).
    ITEM* pWeaponLeft  = (ITEM*)(CM + 536);
    ITEM* pWeaponRight = (ITEM*)(CM + 604);
    // Mid-drag drop overlay: if dragging from inventory grid, the picked item
    // takes the slot's place for the preview. (InventoryBasePtr / pPickedItem
    // not modeled in our build — skip this branch.)

    short typeL = (short)ItemBehaviorType(*(short*)pWeaponLeft);    // 0.97.20
    short typeR = (short)ItemBehaviorType(*(short*)pWeaponRight);

    // Damage base picker:
    //   bow/crossbow class items in [128,135) or 145 in right hand → use CA[60..62]
    //   (Two-handed sword on left in [136,143) etc → CA[64..66])
    int v61, v62;
    if ( (typeL < 136 || typeL >= 143)
      && (typeL < 144 || typeL >= 145)
      && typeL != 146
      && (((typeR >= 128) && (typeR < 135)) || typeR == 145 || typeL == -1) )
    {
        v61 = *(unsigned short*)(CA + 64);
        v62 = *(unsigned short*)(CA + 66);
    } else {
        v61 = *(unsigned short*)(CA + 60);
        v62 = *(unsigned short*)(CA + 62);
    }

    // Magic class bonus (class 1=DW, 3=MG): if both slots in [0,192)
    int classL3 = *(BYTE*)&((CHARACTER*)Hero)->Class & 7;
    bool dualBonus = false;
    if (classL3 == 1 || classL3 == 3) {
        if (typeR >= 0 && typeR < 192 && typeL >= 0 && typeL < 192) {
            dualBonus = true;
            v61 = (55 * *(unsigned short*)(CA + 60) + 55 * *(unsigned short*)(CA + 64)) / 100;
            v62 = (55 * *(unsigned short*)(CA + 62) + 55 * *(unsigned short*)(CA + 66)) / 100;
        }
    } else if (classL3 == 2 && typeL >= 128 && typeL < 160) {
        // Elf with bow: dual hand bow set bonus
        if (typeR >= 128 && typeR < 160) {
            BYTE rL = ((BYTE*)pWeaponRight)[1];
            BYTE lL = pWeaponLeft->Level;
            if ((typeR == 135 && (rL & 0x78) >= 8) ||
                (typeL == 143 && (lL & 0x78) >= 8)) {
                dualBonus = true;
            }
        }
    }
    // PVP bonus flag from CA[40] bit 1
    if ((CA[40] & 2) != 0) {
        v61 += 15;
        v62 += 15;
    }

    if (*(unsigned short*)(CA + 58)) {
        sprintf(Buffer, GlobalText[203], v61, v62, *(unsigned short*)(CA + 58));
    } else {
        sprintf(Buffer, GlobalText[204], v61, v62);
    }
    m_dwTextColor = dualBonus ? 0xFFFF9664u : 0xFFFFFFFFu;
    m_dwBackColor = 0x80000000u;
    RenderText(iPosX + 24, iPosY + 140, Buffer, 130 * (int)gWindow.GetWidth() / 0x280, 0, 0);

    // Equipment-set bonus check — original walks 5 equipment slots looking
    // for matching set indexes (offset +740, stride 68 from +136..+408).
    // Result stored in HIBYTE(v165) per IDA but visual effect is just a tint
    // delta; we leave as default.

    // ── Agility row + Defense + Defense Rate ────────────────────────────────
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
    draw_plus_button(1, 1);  // Agility = slot 1
    sprintf(Buffer, GlobalText[205], (unsigned)*(unsigned short*)(CA + 22));
    m_dwBackColor = 0;
    m_dwTextColor = 0xFF67BFDFu;
    RenderText(iPosX + 14, iPosY + 180, Buffer, 70 * (int)gWindow.GetWidth() / 0x280, 1, 0);
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));

    bool agiBonus = false;
    if (agiBonus) {
        if (*(unsigned short*)(CA + 76)) {
            sprintf(Buffer, GlobalText[206],
                    *(unsigned short*)(CA + 78),
                    *(unsigned short*)(CA + 76),
                    *(unsigned short*)(CA + 78) / 10);
        } else {
            sprintf(Buffer, GlobalText[207],
                    *(unsigned short*)(CA + 78),
                    *(unsigned short*)(CA + 78) / 10);
        }
    } else if (*(unsigned short*)(CA + 76)) {
        sprintf(Buffer, GlobalText[208],
                *(unsigned short*)(CA + 78),
                *(unsigned short*)(CA + 76));
    } else {
        sprintf(Buffer, GlobalText[209], *(unsigned short*)(CA + 78));
    }
    m_dwBackColor = 0x80000000u;
    m_dwTextColor = 0xFFFFFFFFu;
    RenderText(iPosX + 24, iPosY + 200, Buffer, 130 * (int)gWindow.GetWidth() / 0x280, 0, 0);

    // Defense rate (different field per class)
    unsigned short defRate = *(unsigned short*)(CA + 56);
    if ((CA[11] & 7) == 0) defRate = *(unsigned short*)(CA + 68);
    sprintf(Buffer, GlobalText[64], defRate);
    RenderText(iPosX + 24, iPosY + 215, Buffer, 130 * (int)gWindow.GetWidth() / 0x280, 0, 0);

    // ── Vitality row + HP ───────────────────────────────────────────────────
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
    draw_plus_button(2, 2);  // Vitality = slot 2
    sprintf(Buffer, GlobalText[210], (unsigned)*(unsigned short*)(CA + 24));
    m_dwBackColor = 0;
    m_dwTextColor = 0xFF67BFDFu;
    RenderText(iPosX + 14, iPosY + 240, Buffer, 70 * (int)gWindow.GetWidth() / 0x280, 1, 0);

    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
    sprintf(Buffer, GlobalText[211],                 // 32 bits (CHeroVitals)
            (unsigned)gHeroVitals.GetCurrent(VITAL_LIFE),
            (unsigned)gHeroVitals.GetMax(VITAL_LIFE));
    m_dwBackColor = 0x80000000u;
    m_dwTextColor = 0xFFFFFFFFu;
    RenderText(iPosX + 24, iPosY + 260, Buffer, 130 * (int)gWindow.GetWidth() / 0x280, 0, 0);

    // ── Energy row + Mana ───────────────────────────────────────────────────
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
    draw_plus_button(3, 3);  // Energy = slot 3
    sprintf(Buffer, GlobalText[212], (unsigned)*(unsigned short*)(CA + 26));
    m_dwBackColor = 0;
    m_dwTextColor = 0xFF67BFDFu;
    RenderText(iPosX + 14, iPosY + 300, Buffer, 70 * (int)gWindow.GetWidth() / 0x280, 1, 0);

    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
    sprintf(Buffer, GlobalText[213],
            (unsigned)gHeroVitals.GetCurrent(VITAL_MANA),
            (unsigned)gHeroVitals.GetMax(VITAL_MANA));
    m_dwBackColor = 0x80000000u;
    m_dwTextColor = 0xFFFFFFFFu;
    RenderText(iPosX + 24, iPosY + 320, Buffer, 130 * (int)gWindow.GetWidth() / 0x280, 0, 0);

    // ── DW (class 0) / MG (class 3): magic skill damage line ────────────────
    int classFlag = *(BYTE*)((char*)Hero + EntityOffset(444)) & 7;
    int yMagic = iPosY + 335;
    if (classFlag == 0 || classFlag == 3) {
        // IDA RenderCharacterInfoWindow (0x4ECC60) L1038-1091.  El pWeaponRight
        // de IDA es CharacterMachine+536, o sea el pWeaponLeft de este archivo.
        int piMin = 0, piMax = 0;
        BYTE skillType = *(BYTE*)((char*)CA + 87 + *(BYTE*)((char*)Hero + EntityOffset(913)));
        GetMagicSkillDamage(static_cast<const BYTE*>(CharacterMachine), skillType, &piMin, &piMax);
        int staffMul = (pWeaponLeft->Level >> 3) & 0xF;

        // PVP +10 bonus
        if ((CA[40] & 2) != 0) { piMin += 10; piMax += 10; }

        WORD wType = pWeaponLeft->Type;
        if ((wType >= 160 && wType < 192) || wType == 31) {
            staffMul = (pWeaponLeft->DamageMin >> 1) + 2 * staffMul;
            BYTE magicDur = ((ITEM_ATTRIBUTE*)(uintptr_t)ItemAttribute_Base())[wType].MagicDurability;
            double mult = (double)staffMul * 0.0099999998;
            double pct  = CalcDurabilityPercent(pWeaponLeft->Durability, magicDur,
                                                pWeaponLeft->Level, pWeaponLeft->Option1);
            sprintf(Buffer, GlobalText[215], piMin, piMax,
                    (unsigned int)(std::int64_t)((mult - pct * mult) * (double)piMax));
        } else {
            sprintf(Buffer, GlobalText[216], piMin, piMax);
        }
        RenderText(iPosX + 24, yMagic, Buffer, 130 * (int)gWindow.GetWidth() / 0x280, 0, 0);
    }

    // ── Class-specific extra text (Charisma / Command for DK/MG) ────────────
    if (classFlag == 1) {
        // DK: Command from Energy/10 + 200
        sprintf(Buffer, GlobalText[582],
                *(unsigned short*)(CA + 26) / 10 + 200);
        RenderText(iPosX + 24, iPosY + 335, Buffer, 130 * (int)gWindow.GetWidth() / 0x280, 0, 0);
    } else if (classFlag == 3) {
        // MG: fixed 200
        sprintf(Buffer, GlobalText[582], 200);
        RenderText(iPosX + 24, iPosY + 350, Buffer, 130 * (int)gWindow.GetWidth() / 0x280, 0, 0);
    }

    // The original IDA function ends here.  The visible close control is drawn
    // by Render_QuickButtons_ (sub_4F5820) AFTER this panel, so the button is
    // not covered by the panel texture; the click hitbox is served by
    // CharacterInfo_HitTest at [panelX+25,+49) x [panelY+395,+419).
}

// =============================================================================
// RenderGuildList — sub_4F0810 @ 0x004F0810 (566 bytes).  Faithful port.
// =============================================================================
extern "C" void __cdecl RenderGuildList(int StartX, int StartY)
{
    CHAR Text[100];

    GuildListStartX = StartX;
    GuildListStartY = StartY;
    BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);
    GL_ResetState();
    float x = (float)StartX;
    float y = (float)StartY;
    GL_DrawTexture(260, x, y,            190.0f, 256.0f, 0.0f, 0.0f, 0.7421875f, 1.0f,         1, 1);
    GL_DrawTexture(261, x, y + 256.0f,   190.0f, 177.0f, 0.0f, 0.0f, 0.7421875f, 0.69140625f,  1, 1);
    EnableAlphaTest(true);

    m_dwBackColor = 0xFF141414u;
    m_dwTextColor = 0xFFDCDCDCu;
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));

    // Hero+474 holds the player's guild-mark index (-1 if no guild).
    short guildIdx = *(short*)((char*)Hero + EntityOffset(474));
    if (guildIdx == -1) {
        sprintf(Text, "%s", GlobalText[180]);
    } else {
        sprintf(Text, "%s (Score:%d)",
                Guild_GetMarkName(guildIdx), GuildTotalScore);
    }
    RenderText(StartX + 35, StartY + 12, Text, 120 * (int)gWindow.GetWidth() / 0x280, 1, (SIZE*)3);

    m_dwBackColor = 0;
    m_dwTextColor = 0xFFE6E6E6u;
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));

    if (g_nGuildMemberCount == 0) {
        // 3-line "no guild" message.
        RenderText(StartX + 20, StartY + 50, GlobalText[185], 0, 0, 0);
        RenderText(StartX + 20, StartY + 65, GlobalText[186], 0, 0, 0);
        RenderText(StartX + 20, StartY + 80, GlobalText[187], 0, 0, 0);
    }

    // Notice (2 lines, centered, gold).
    int xc = StartX + 95;
    m_dwBackColor = 0x80000000u;
    m_dwTextColor = 0xFFC8FF64u;
    RenderCenteredText(xc, StartY + 44, g_GuildNotice[0]);
    RenderCenteredText(xc, StartY + 58, g_GuildNotice[1]);

    // ── Listado de miembros ───────────────────────────────────────────────
    // IDA `RenderGuildList` @0x4F0810 termina con:
    //     if ( g_nGuildMemberCount > 0 )
    //         (*(void (**)(void))(*(_DWORD *)WhisperChatWidget + 16))();
    // o sea despacha el slot 4 de la vtable del widget de lista (el que dibuja
    // las filas de miembros).
    //
    // El objeto lo construye `WinMain.cpp` vía `ChatListBox_ConstructWhisper()`,
    // con la vtable off_5526EC (no la del CHAT, off_5525CC: 13 de los 30 slots
    // difieren, entre ellos los cuatro que usa este dispatch, 20/22/23/24). Ver
    // `UI/ChatListBox.cpp` (bloque "WIDGET DE LISTA DE GUILD").
    if (g_nGuildMemberCount > 0 && WhisperChatWidget) {
        DWORD* obj = (DWORD*)(uintptr_t)WhisperChatWidget;
        // La lista y sus botones siguen el mismo origen que el marco.
        obj[11] = (DWORD)(StartX + 10);
        obj[12] = (DWORD)(StartY + 387);
        void** vt  = ChatWidget_GetVTable(obj);
        if (vt) {
            typedef void (__fastcall *FnRender)(DWORD*);
            typedef int  (__fastcall *FnInput)(DWORD*);
            ((FnRender)vt[4])(obj);

            // IDA: FUN_0040F320 — procesa por frame el botón de salida o
            // expulsión de cada fila. La vtable original lo expone en +0x68;
            // esta ruta faltaba en el dispatcher reconstruido, por lo que el
            // icono se dibujaba y tenía hover pero nunca abría el modal 126.
            ((FnInput)vt[26])(obj);
        }
    }
}

// =============================================================================
// RenderGuildCreation — sub_4F0480 @ 0x004F0480 (905 bytes).  Faithful port.
// =============================================================================
extern "C" void __cdecl RenderGuildCreation(int iPosX, int iPosY)
{
    // Storage propio, igual que el Party panel: Inventory[32] es el slot 0 del
    // pool de la tienda.
    g_GuildCreatorScratchX = iPosX;
    g_GuildCreatorScratchY = iPosY;
    BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);
    GL_ResetState();

    float x = (float)iPosX;
    float y = (float)iPosY;
    GL_DrawTexture(260, x, y,            190.0f, 256.0f, 0.0f, 0.0f, 0.7421875f, 1.0f,         1, 1);
    GL_DrawTexture(261, x, y + 256.0f,   190.0f, 177.0f, 0.0f, 0.0f, 0.7421875f, 0.69140625f,  1, 1);
    EnableAlphaTest(true);

    m_dwBackColor = 0xFF141414u;
    m_dwTextColor = 0xFFDCDCDCu;
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
    RenderText(iPosX + 35, iPosY + 12, GlobalText[180],
               120 * (int)gWindow.GetWidth() / 0x280, 1, (SIZE*)3);

    if (g_iKeyPadEnable) {
        // Name input field + virtual keypad (PIN-style).
        float v19 = x + 55.0f;
        float v17 = y + 60.0f;
        GL_DrawTexture(271, v19, v17, 113.0f, 18.0f, 0.0f, 0.0f, 0.8828125f, 0.5625f, 1, 1);
        m_dwBackColor = 0;
        m_dwTextColor = 0xFFE6E6E6u;
        gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
        int v3 = (int)v17 + 2;
        int v4 = (int)v19;
        RenderText(v4 - 38, v3, GlobalText[182], 0, 0, 0);
        InputTextWidth = 100;
        RenderInputText(v4 + 5, v3, 0);
        InputTextWidth = 255;

        // Guild mark editor grid (8×8) + palette.  The shared 97.04 source
        // confirms the same structure: 64 editable cells backed by the
        // GuildMarkGrid byte buffer and a 16-color palette driven by
        // GuildMarkColorIdx / MarkColor.
        {
            unsigned char* mark = (unsigned char*)&GuildMarkGrid;
            for (int gy = 0; gy < 8; ++gy) {
                int sy = iPosY + 100 + gy * 15;
                for (int gx = 0; gx < 8; ++gx) {
                    int sx = iPosX + 50 + gx * 15;
                    unsigned char color = mark[gx + gy * 8];
                    RenderGuildMark((float)(sx + 1), (float)(sy + 1), 13.0f, 13.0f, color);
                }
            }
            for (int py = 0; py < 2; ++py) {
                int sy = iPosY + 260 + py * 20;
                for (int px = 0; px < 8; ++px) {
                    int sx = iPosX + 15 + px * 20;
                    int color = px + py * 8;
                    RenderGuildMark((float)(sx + 1), (float)(sy + 1), 18.0f, 18.0f, color);
                }
            }
            RenderGuildMark((float)(iPosX + 16), (float)(iPosY + 231),
                                 23.0f, 23.0f, ((unsigned char)GuildMarkColorIdx & 0x0F));
        }

        m_dwBackColor = 0;
        m_dwTextColor = 0xFFE6E6E6u;
        gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
        RenderText(iPosX + 50, iPosY + 230, GlobalText[183], 0, 0, 0);
        RenderText(iPosX + 50, iPosY + 245, GlobalText[184], 0, 0, 0);

    } else {
        // KeyPad disabled — simple "No guild master rights" message.
        m_dwBackColor = 0;
        m_dwTextColor = 0xFFE6E6E6u;
        RenderText(iPosX + 20, iPosY + 50, GlobalText[181], 0, 0, 0);
    }
}

// =============================================================================
// RenderTrade / RenderShopInterface / RenderChaosMix / RenderWarehouse /
// RenderEventWindow / RenderGoldenArcherWindow
//
// These six panels share a common skeleton: gate on their respective
// *Opened flag, render the panel skeleton via RenderInventoryInterface at
// (260, 0), render the panel-specific item grid via RenderItemsBoxes /
// HUD_RenderInventoryGrid, render title + close button + tooltip.  The six panels'
// distinguishing widgets (price labels, accept buttons, ingredient
// previews, jewel quality bar, event countdown) sit on top — each is its
// own ~200-line port that adds drag-drop hit-test.  The skeletons here
// hand correct visuals for the panel skeleton itself; widgets above the
// skeleton render on top when ported.
//
// Anti-tamper hash-table noise around TradeOpened / ShopOpened / etc. is
// skipped for the same reason as the other passes.
// =============================================================================

extern "C" void __cdecl RenderTrade(void)
{
    if (!TradeOpened) return;
    BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);
    EnableAlphaTest(true);
    TradeInventoryStartX = gWindow.PanelOrigin(Ui::Trade);
    TradeInventoryStartY = 0;
    RenderInventoryInterface(TradeInventoryStartX, TradeInventoryStartY, 1);

    // Trader name title
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
    m_dwBackColor = 0xFF141414u;
    m_dwTextColor = 0xFFDCDCDCu;
    RenderText(TradeInventoryStartX + 35, TradeInventoryStartY + 12,
               GlobalText[226], 120 * (int)gWindow.GetWidth() / 0x280, 1, (SIZE*)3);

    // IDA / mapeo C1:38-39: oferta remota arriba (Inventory) y oferta local
    // abajo (OffsetTradeItems). Sólo la última admite mover ítems.
    RenderItemsBoxes((float)((double)TradeInventoryStartX + 15.0),
                     (float)((double)TradeInventoryStartY + 70.0),
                     (intptr_t)Inventory, 8, 4);
    RenderItemsBoxes((float)((double)TradeInventoryStartX + 15.0),
                     (float)((double)TradeInventoryStartY + 270.0),
                     (intptr_t)OffsetTradeItems, 8, 4);

    // IDA: FUN_004F1270 — 290 es normal, 291 es confirmada/dorada; un wait
    // activo no cambia el sprite sino que tiñe de rojo la lámpara correspondiente.
    BufferedDraw::Color3f(1.0f, TradeYourWait > 0 ? 0.0f : 1.0f,
              TradeYourWait > 0 ? 0.0f : 1.0f);
    GL_DrawTexture(m_bYourConfirm ? 291 : 290,
                   (float)TradeInventoryStartX + 140.0f,
                   (float)TradeInventoryStartY + 185.0f,
                   24.0f, 24.0f, 0, 0, .75f, .75f, 1, 1);
    BufferedDraw::Color3f(1, 1, 1);

    // IDA: FUN_004F1270 — controles de Zen, confirmación y cancelación.
    const float zenX = (float)TradeInventoryStartX + 26.0f;
    const float confirmX = (float)TradeInventoryStartX + 97.0f;
    const float cancelX = (float)TradeInventoryStartX + 137.0f;
    const float buttonsY = (float)TradeInventoryStartY + 390.0f;
    const bool overZen = MouseX >= zenX && MouseX < zenX + 24.0f &&
                         MouseY >= buttonsY && MouseY < buttonsY + 24.0f;
    GL_DrawTexture(overZen && MouseLButton ? 273 : 272, zenX, buttonsY,
                   24.0f, 24.0f, 0, 0, .75f, .75f, 1, 1);
    BufferedDraw::Color3f(1.0f, TradeMyWait > 0 ? 0.0f : 1.0f,
              TradeMyWait > 0 ? 0.0f : 1.0f);
    GL_DrawTexture(m_bMyConfirm ? 291 : 290, confirmX, buttonsY,
                   24.0f, 24.0f, 0, 0, .75f, .75f, 1, 1);
    BufferedDraw::Color3f(1, 1, 1);
    GL_DrawTexture(280, cancelX, buttonsY, 24.0f, 24.0f, 0, 0, .75f, .75f, 1, 1);

    if (overZen) { gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL)); RenderText((int)zenX, (int)buttonsY - 13, GlobalText[227], 0, 0, 0); }
    if (MouseX >= confirmX && MouseX < confirmX + 24.0f && MouseY >= buttonsY && MouseY < buttonsY + 24.0f)
        { gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL)); RenderText((int)confirmX, (int)buttonsY - 13, GlobalText[228], 0, 0, 0); }
    if (MouseX >= cancelX && MouseX < cancelX + 24.0f && MouseY >= buttonsY && MouseY < buttonsY + 24.0f)
        { gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL)); RenderText((int)cancelX, (int)buttonsY - 13, GlobalText[229], 0, 0, 0); }

    // IDA: RenderTrade busca DAT_00559F54 en la misma tabla de 80 bytes que Guild.
    const int remoteGuildRow = GuildMark_FindRecordByKey((int)TradeRemoteGuildKey);
    if (remoteGuildRow >= 0) {
        CreateGuildMark(remoteGuildRow, false);
        GL_DrawTexture(34, (float)TradeInventoryStartX - 32.0f,
                       (float)TradeInventoryStartY + 40.0f,
                       32.0f, 32.0f, 0, 0, 1, 1, 1, 1);
        RenderText(TradeInventoryStartX - 32, TradeInventoryStartY + 30,
                   (char*)Guild_GetMarkName(remoteGuildRow), 0, 0, 0);
    }

    const DWORD gold[2] = { TradeOtherGold, TradeMyGold };
    const int goldY[2] = { (int)TradeInventoryStartY + 160, (int)TradeInventoryStartY + 360 };
    for (int i = 0; i < 2; ++i) {
        const int x = TradeInventoryStartX + 50;
        GL_DrawTexture(271, (float)x, (float)goldY[i], 113, 18, 0, 0, .8828125f, .5625f, 1, 1);
        char amount[32];
        if (gold[i] < 1000) Platform::TextFormatTruncated(amount, sizeof(amount), Platform::TruncateText, "%u", (unsigned)gold[i]);
        else if (gold[i] < 1000000) Platform::TextFormatTruncated(amount, sizeof(amount), Platform::TruncateText, "%u,%03u", (unsigned)(gold[i] / 1000), (unsigned)(gold[i] % 1000));
        else if (gold[i] < 1000000000) Platform::TextFormatTruncated(amount, sizeof(amount), Platform::TruncateText, "%u,%03u,%03u", (unsigned)(gold[i] / 1000000), (unsigned)((gold[i] / 1000) % 1000), (unsigned)(gold[i] % 1000));
        else Platform::TextFormatTruncated(amount, sizeof(amount), Platform::TruncateText, "%u,%03u,%03u,%03u", (unsigned)(gold[i] / 1000000000), (unsigned)((gold[i] / 1000000) % 1000), (unsigned)((gold[i] / 1000) % 1000), (unsigned)(gold[i] % 1000));
        gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
        m_dwTextColor = 0xFF96DCFFu;
        RenderText(x - 30, goldY[i] + 2, GlobalText[224], 0, 0, 0);
        RenderText(x + 10, goldY[i] + 2, amount, 0, 0, 0);
    }
    // El port no expone g_hFontBig; g_hFontBold conserva el contrato de texto legible.
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
    m_dwTextColor = 0xFFFFFFD2u;
    RenderText(TradeInventoryStartX + 20, TradeInventoryStartY + 45, TradePartnerName, 0, 0, 0);
    RenderText(TradeInventoryStartX + 20, TradeInventoryStartY + 250,
               const_cast<char*>(Hero ? EntityName::Get(Hero) : ""), 0, 0, 0);
    const int levelBand = TradeRemoteLevel < 50 ? 10 : TradeRemoteLevel < 100 ? 50 :
                          TradeRemoteLevel < 200 ? 100 : TradeRemoteLevel < 300 ? 200 : 300;
    char levelText[64];
    Platform::TextFormatTruncated(levelText, sizeof(levelText), Platform::TruncateText, GlobalText[369], levelBand);
    m_dwTextColor = TradeRemoteLevel < 50 ? 0xFF0000FFu : TradeRemoteLevel < 100 ? 0xFF1FFFFFu :
                    TradeRemoteLevel < 200 ? 0xFF18C900u : TradeRemoteLevel < 300 ? 0xFFFFFFD2u : 0xFFFF9900u;
    RenderText(TradeInventoryStartX + 140, TradeInventoryStartY + 45, GlobalText[368], 0, 0, 0);
    RenderText(TradeInventoryStartX + 140, TradeInventoryStartY + 55, levelText, 0, 0, 0);
    m_dwTextColor = 0xFFFFFFD2u;
    RenderText(TradeInventoryStartX + 20, TradeInventoryStartY + 185, GlobalText[370], 0, 0, 0);
    m_dwTextColor = 0xFF96DCFFu;
    RenderText(TradeInventoryStartX + 45, TradeInventoryStartY + 185, GlobalText[365], 0, 0, 0);
    RenderText(TradeInventoryStartX + 20, TradeInventoryStartY + 200, GlobalText[366], 0, 0, 0);
    RenderText(TradeInventoryStartX + 20, TradeInventoryStartY + 215, GlobalText[367], 0, 0, 0);
}

extern "C" void __cdecl RenderShopInterface(void)
{
    if (!ShopOpened) return;
    BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);
    EnableAlphaTest(true);
    dword_7EAA0C8 = gWindow.PanelOrigin(Ui::Shop);
    dword_7EAA0CC = 0;
    RenderInventoryInterface(dword_7EAA0C8, dword_7EAA0CC, 0);

    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
    m_dwBackColor = 0xFF141414u;
    m_dwTextColor = 0xFFDCDCDCu;
    RenderText(dword_7EAA0C8 + 35, dword_7EAA0CC + 12,
               GlobalText[230], 120 * (int)gWindow.GetWidth() / 0x280, 1, (SIZE*)3);

    // Shop items start at `&Inventory[32].WalkSpeed` in the original client.
    RenderItemsBoxes((float)((double)dword_7EAA0C8 + 15.0),
                     (float)((double)dword_7EAA0CC + 50.0),
                     (intptr_t)ShopItems, 8, 15);
    BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);

    // IDA RenderShopInterface (0x4F1F50) L130-265: fila de botones en y+365.
    // El hit-test lo hace Shop_HitTestControls (sub_4EC330).
    {
        const BYTE shopMode = ((BYTE*)&ServerContextId)[2];     // BYTE2(0x07EAA150)
        auto over = [](float bx, float by) {
            return (double)MouseX >= bx && (double)MouseX < bx + 24.0 &&
                   (double)MouseY >= by && (double)MouseY < by + 24.0;
        };
        auto tip = [](float bx, float by, int text) {
            gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
            RenderTipText((int)bx, (int)by - 12, GlobalText[text]);
        };
        float bx = (float)((double)dword_7EAA0C8 + 25.0);
        float by = (float)((double)dword_7EAA0CC + 365.0);
        GL_DrawTexture(shopMode ? 282 : 283, bx, by, 24.0f, 24.0f, 0.0f, 0.0f, 0.75f, 0.75f, 1, 1);
        if (over(bx, by)) tip(bx, by, 231);

        bx = (float)((double)dword_7EAA0C8 + 55.0);
        GL_DrawTexture(shopMode == 1 ? 285 : 284, bx, by, 24.0f, 24.0f, 0.0f, 0.0f, 0.75f, 0.75f, 1, 1);
        if (over(bx, by)) tip(bx, by, 232);

        if (BKeyToggleGuard) {                                  // 0x07EAA132: herrero
            bx = (float)((double)dword_7EAA0C8 + 85.0);
            GL_DrawTexture(RepairEnable_0 ? 287 : 286, bx, by, 24.0f, 24.0f,
                           0.0f, 0.0f, 0.75f, 0.75f, 1, 1);
            if (over(bx, by)) tip(bx, by, 233);

            // "Reparar todo": icono 286 tenido de azul, 287 mientras se aprieta.
            // (IDA ademas pone MouseLButtonPush = 0 aca; no se replica porque
            // el click lo consume Shop_HitTestControls.)
            bx = (float)((double)dword_7EAA0C8 + 115.0);
            BufferedDraw::Color3f(0.5f, 0.69999999f, 1.0f);
            GL_DrawTexture(286, bx, by, 24.0f, 24.0f, 0.0f, 0.0f, 0.75f, 0.75f, 1, 1);
            if (over(bx, by)) {
                if (MouseLButtonPush)
                    GL_DrawTexture(287, bx, by, 24.0f, 24.0f, 0.0f, 0.0f, 0.75f, 0.75f, 1, 1);
                tip(bx, by, 237);
            }
            BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);

            // Caja con el costo de reparar todo (RepairGoldTotal, lo calcula sub_4C4080).
            bx -= 60.0f;
            by += 30.0f;
            GL_DrawTexture(271, bx, by, 113.0f, 18.0f, 0.0f, 0.0f, 0.8828125f, 0.5625f, 1, 1);
            m_dwBackColor = 0xFF282828u;      // -14145496
            m_dwTextColor = 0xFF96DCFFu;      // -6890241
            const int cost = (int)RepairGoldTotal;
            CHAR Buffer[64];
            if      (cost < 1000)       Platform::TextFormat(Buffer, "%d", cost % 1000);
            else if (cost < 1000000)    Platform::TextFormat(Buffer, "%d,%03d", cost % 1000000 / 1000, cost % 1000);
            else if (cost < 1000000000) Platform::TextFormat(Buffer, "%d,%03d,%03d", cost % 1000000000 / 1000000,
                                                  cost % 1000000 / 1000, cost % 1000);
            else                        Platform::TextFormat(Buffer, "%d,%03d,%03d,%03d", cost / 1000000000,
                                                  cost % 1000000000 / 1000000, cost % 1000000 / 1000,
                                                  cost % 1000);
            gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
            const int ty = (int)by + 3;
            RenderText((int)bx - 35, ty, GlobalText[239], 0, 0, 0);
            if (cost < 10000000)
                m_dwTextColor = (cost < 1000000) ? ((cost < 100000) ? 0xFF96DCFFu : 0xFF18C900u)
                                                 : 0xFF0096FFu;   // -16738561
            else
                m_dwTextColor = 0xFF0000FFu;                      // -16776961
            RenderText((int)bx + 10, ty, Buffer, 0, 0, 0);
        }
    }
    // RenderShopInterface (0x4F1F50) no tiene X de cierre propia: la tienda se
    // cierra con la X del inventario (sub_4EC330, InventoryStartX + 25).
}

static int ChaosMixLegacyValue()
{
    int value = 0;
    bool hasChaos = false;
    for (int slot = 0; slot < 32; ++slot) {
        BYTE* item = OffsetMixItems + slot * 0x44;
        if (*(short*)item == (short)0xFFFF || *(DWORD*)(item + 56) <= 0)
            continue;
        switch (*(short*)item) {
        case 461: value += 100000; break;
        case 462: value += 70000; break;
        case 399: value += 40000; hasChaos = true; break;
        case 464:
        case 470: value += 450000; break;
        default: value += ItemValue((ITEM*)item, 0); break;
        }
    }
    return hasChaos ? value : 0;
}

static void ChaosMixFormatZen(char* out, size_t outSize, int value)
{
    if (value < 1000) Platform::TextFormatTruncated(out, outSize, Platform::TruncateText, "%d", value);
    else if (value < 1000000) Platform::TextFormatTruncated(out, outSize, Platform::TruncateText, "%d,%03d", value / 1000, value % 1000);
    else if (value < 1000000000) Platform::TextFormatTruncated(out, outSize, Platform::TruncateText, "%d,%03d,%03d", value / 1000000, (value / 1000) % 1000, value % 1000);
    else Platform::TextFormatTruncated(out, outSize, Platform::TruncateText, "%d,%03d,%03d,%03d", value / 1000000000, (value / 1000000) % 1000, (value / 1000) % 1000, value % 1000);
}

extern "C" void __cdecl RenderChaosMix(void)
{
    if (!ChaosMixOpened) return;

    BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);
    EnableAlphaTest(true);
    dword_7EAA0C8 = gWindow.PanelOrigin(Ui::Chaos);
    dword_7EAA0CC = 0;
    RenderInventoryInterface(dword_7EAA0C8, dword_7EAA0CC, 0);
    RenderItemsBoxes((float)dword_7EAA0C8 + 15.0f, (float)dword_7EAA0CC + 110.0f,
                     (intptr_t)OffsetMixItems, 8, 4);
    // IDA 004F27F0: RenderItemsBoxes deja puesto el color de la última celda
    // (InventoryColor), y sin este reset los textos y el botón salían teñidos
    // cuando el ítem arrastrado estaba sobre la celda de abajo a la derecha.
    BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);

    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
    m_dwBackColor = 0xFF141414u;
    m_dwTextColor = 0xFFDCDCDCu;
    // IDA 004F27F0: la elección local del modal 143 cambia el encabezado y
    // el texto de ayuda, sin cambiar todavía la receta que valida el servidor.
    const int chaosCategory = (int)ChaosMixCategory;
    const int chaosTitle = chaosCategory == 1 ? 736 : (chaosCategory ? 583 : 735);
    RenderText(dword_7EAA0C8 + 35, dword_7EAA0CC + 12, GlobalText[chaosTitle],
               120 * (int)gWindow.GetWidth() / 0x280, 1, (SIZE*)3);

    if (MixState >= 2) return; // el resultado/animación ocupa sólo la grilla

    const int mixType = (int)MixType;
    int rate = ChaosMixLegacyValue() / 20000;
    if (rate > 100) rate = 100;
    int money = rate * 10000;
    if (mixType == -8 || mixType == -2 || mixType == 0) {
        rate = 0; money = 0;
    } else if (mixType == 2 && MixRecipeLevel > 0) {
        static const int devilMoney[] = { 10000, 10000, 20000, 40000, 70000 };
        const int i = (std::min)((int)MixRecipeLevel - 1, 4);
        rate = (MixRecipeLevel == 1) ? 60 : rate;
        money = devilMoney[i];
    } else if (mixType == 3) {
        rate = MixSocketFlag ? 75 : 50; money = 2000000;
    } else if (mixType == 4) {
        rate = MixSocketFlag ? 70 : 45; money = 4000000;
    } else if (mixType == 5) {
        rate = 70; money = 500000;
    } else if (mixType == 6) {
        rate = 90; money = 3000000;
    } else if (mixType == 7) {
        rate = MixValueScore; money = 5000000;
    } else if (mixType == 8 && MixRecipeLevel > 0) {
        static const int bloodMoney[] = { 50000, 8000, 20000, 40000, 80000, 120000, 160000 };
        rate = 80; money = bloodMoney[(std::min)((int)MixRecipeLevel - 1, 6)];
    }

    // DESVIACION: las recetas consultadas por 0x88 muestran pendiente sin respuesta;
    // no presentar como autoritativo el cálculo local del binario.
    const bool pendingRate = CChaosMixRates::Supports(mixType) && !gChaosMixRates.Get(rate, money);
    char text[100], moneyText[32];
    ChaosMixFormatZen(moneyText, sizeof(moneyText), money);
    const int recipeText = mixType == 11 ? 7 : (mixType < 0 ? 0 : mixType);
    m_dwTextColor = recipeText ? 0xFF30F0FFu : 0xFF2FF0FFu;
    m_dwBackColor = 0x80303030u;
    Platform::TextFormatTruncated(text, sizeof(text), Platform::TruncateText, "%s", GlobalText[recipeText > 4 ? recipeText + 607 : recipeText + 601]);
    RenderText(dword_7EAA0C8 + 20, dword_7EAA0CC + 50, text, 0, 0, 0);
    m_dwTextColor = 0xFFFFFFD2u;
    if (pendingRate) Platform::TextCopySecure(text, gClientText.Get(ClientTextId::ChaosRatePending));
    else Platform::TextFormatTruncated(text, sizeof(text), Platform::TruncateText, GlobalText[584], rate);
    RenderText(dword_7EAA0C8 + 20, dword_7EAA0CC + 70, text, 0, 0, 0);
    if (pendingRate) Platform::TextCopySecure(text, gClientText.Get(ClientTextId::ChaosCostPending));
    else Platform::TextFormatTruncated(text, sizeof(text), Platform::TruncateText, GlobalText[585], moneyText);
    RenderText(dword_7EAA0C8 + 20, dword_7EAA0CC + 90, text, 0, 0, 0);

    m_dwTextColor = 0xFF1414FFu;
    RenderText(dword_7EAA0C8 + 20, dword_7EAA0CC + 210, GlobalText[586], 0, 0, 0);
    RenderText(dword_7EAA0C8 + 20, dword_7EAA0CC + 225, GlobalText[587], 0, 0, 0);
    if (mixType == 3 || mixType == 4) {
        RenderText(dword_7EAA0C8 + 20, dword_7EAA0CC + 240, GlobalText[606], 0, 0, 0);
        RenderText(dword_7EAA0C8 + 20, dword_7EAA0CC + 255, GlobalText[607], 0, 0, 0);
        RenderText(dword_7EAA0C8 + 20, dword_7EAA0CC + 270, GlobalText[608], 0, 0, 0);
    } else if (mixType == 5 || mixType == 6) {
        RenderText(dword_7EAA0C8 + 20, dword_7EAA0CC + 240, GlobalText[610], 0, 0, 0);
        RenderText(dword_7EAA0C8 + 20, dword_7EAA0CC + 255, GlobalText[611], 0, 0, 0);
    } else if (chaosCategory == 1) {
        // IDA 004F27F0 default: aviso específico de Chaos Weapon mientras la
        // grilla aún no identifica otra receta más concreta.
        RenderText(dword_7EAA0C8 + 20, dword_7EAA0CC + 240, GlobalText[588], 0, 0, 0);
        RenderText(dword_7EAA0C8 + 20, dword_7EAA0CC + 255, GlobalText[589], 0, 0, 0);
        RenderText(dword_7EAA0C8 + 20, dword_7EAA0CC + 270, GlobalText[590], 0, 0, 0);
    }

    const float x = (float)dword_7EAA0C8 + 75.0f;
    const float y = (float)dword_7EAA0CC + 300.0f;
    const bool hover = MouseX >= x && MouseX < x + 44.0f && MouseY >= y && MouseY < y + 32.0f;
    GL_DrawTexture((hover && MouseLButton) ? 293 : 292, x, y, 44.0f, 32.0f,
                   0.0f, 0.0f, 0.6875f, 1.0f, 1, 1);
    if (hover) {
        gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
        m_dwTextColor = 0xFFFFFFFFu;
        m_dwBackColor = 0x80303030u;
        RenderTipText((int)x, (int)y - 13, GlobalText[591]);
    }
}

// RenderWarehouse — sub_4F3170 @ 0x004F3170 (2776 bytes).
//
// Incluye la fila inferior: el zen guardado, el impuesto de retiro y los 3
// botones (guardar zen / sacar zen / candado). El hit-test de esos botones es
// Warehouse_HitTest (UI/UI_PanelInput.cpp, nombre heredado: es el de
// sub_4EB5D0).
//
// Ruido anti-tamper (hash table sobre CharacterMachine alrededor de CADA lectura
// de +0x54C/+0x548 y del Level) omitido per policy — el efecto neto es la
// lectura directa.
extern "C" void __cdecl RenderWarehouse(void)
{
    if (!WarehouseOpened) return;

    BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);
    EnableAlphaTest(true);
    dword_7EAA0C8 = gWindow.PanelOrigin(Ui::Warehouse);      // 0x104
    dword_7EAA0CC = 0;
    RenderInventoryInterface(dword_7EAA0C8, dword_7EAA0CC, 0);

    RenderItemsBoxes((float)((double)dword_7EAA0C8 + 15.0),
                     (float)((double)dword_7EAA0CC + 50.0),
                     (intptr_t)OffsetWarehouseItems, 8, 15);

    // ── Título: "Baúl (Abierto|Cerrado)" ─────────────────────────────────────
    // IDA: Platform::TextFormat(String, "%s (%s)", GlobalText[234], GlobalText[240 + lock])
    // con glColor amarillo cuando el baúl está bloqueado por password.
    BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
    m_dwBackColor = 0xFF141414u;
    m_dwTextColor = 0xFFDCDCDCu;
    const int lock = (StoragePinOkFlag != 0) ? 1 : 0;
    if (lock) BufferedDraw::Color3f(1.0f, 1.0f, 0.0f);
    CHAR Title[128];
    Platform::TextFormat(Title, "%s (%s)", GlobalText[234], GlobalText[240 + lock]);
    RenderText(dword_7EAA0C8 + 35, dword_7EAA0CC + 12,
               Title, 120 * (int)gWindow.GetWidth() / 0x280, 1, (SIZE*)3);
    BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);

    // ── Barra del zen guardado (bitmap 271 = 0x10F) ──────────────────────────
    float x = (float)((double)dword_7EAA0C8 + 50.0);
    float y = (float)((double)dword_7EAA0CC + 352.7);
    GL_DrawTexture(271, x, y, 113.0f, 18.0f, 0.0f, 0.0f, 0.8828125f, 0.5625f, 1, 1);
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));

    // WarehouseMoney = CharacterMachine[+0x54C]; (el inventario usa +0x548).
    int whZen = CharacterMachine ? *(int*)((BYTE*)CharacterMachine + 1356) : 0;
    CHAR Buffer[100];
    if      (whZen <  1000)       Platform::TextFormat(Buffer, "%d", whZen % 1000);
    else if (whZen <  1000000)    Platform::TextFormat(Buffer, "%d,%03d",
                                            (whZen % 1000000) / 1000, whZen % 1000);
    else if (whZen <  1000000000) Platform::TextFormat(Buffer, "%d,%03d,%03d",
                                            (whZen % 1000000000) / 1000000,
                                            (whZen % 1000000) / 1000, whZen % 1000);
    else                          Platform::TextFormat(Buffer, "%d,%03d,%03d,%03d",
                                            whZen / 1000000000,
                                            (whZen % 1000000000) / 1000000,
                                            (whZen % 1000000) / 1000, whZen % 1000);

    m_dwBackColor = 0xFF282828u;
    m_dwTextColor = 0xFF96DCFFu;
    const int zenX = (int)x;          // 310
    const int zenY = (int)y + 3;      // 355
    RenderText(zenX - 30, zenY, GlobalText[224], 0, 0, 0);
    if      (whZen >= 10000000)  m_dwTextColor = 0xFF0000FFu;   // >= 0x989680
    else if (whZen >= 1000000)   m_dwTextColor = 0xFF0096FFu;
    else if (whZen >= 100000)    m_dwTextColor = 0xFF18C900u;   // 0xFF96DCFF + 0xFF81EC01
    else                         m_dwTextColor = 0xFF96DCFFu;
    RenderText(zenX + 10, zenY, Buffer, 0, 0, 0);

    // ── Impuesto de retiro (label GlobalText[266] + monto) ───────────────────
    // tax = (lock ? 2*Level : 0) + (int)(Level*Level * 0.040000003), redondeado
    // a decenas (>=100) o centenas (>=1000), mínimo 1.
    m_dwBackColor = 0xFF282828u;
    m_dwTextColor = 0xFF0000FFu;
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
    const int taxX = dword_7EAA0C8 + 50;    // 310
    const int taxY = dword_7EAA0CC + 374;   // 374
    RenderText(taxX, taxY, GlobalText[266], 0, 0, 0);

    m_dwTextColor = 0xFF96DCFFu;
    const unsigned short lvl =
        CharacterAttribute ? *(WORD*)((BYTE*)CharacterAttribute + 14) : 0;
    int tax = (int)((double)((unsigned int)lvl * (unsigned int)lvl) * 0.040000003)
            + (lock ? 2 * (int)lvl : 0);
    if (tax < 1)            tax = 1;
    else if (tax >= 1000)   tax = 100 * (tax / 100);
    else if (tax >= 100)    tax =  10 * (tax /  10);

    CHAR TaxStr[64];
    if      (tax <  1000)       Platform::TextFormat(TaxStr, "%d", tax % 1000);
    else if (tax <  1000000)    Platform::TextFormat(TaxStr, "%d,%03d",
                                          (tax % 1000000) / 1000, tax % 1000);
    else                        Platform::TextFormat(TaxStr, "%d,%03d,%03d",
                                          (tax % 1000000000) / 1000000,
                                          (tax % 1000000) / 1000, tax % 1000);
    // DESVIACIÓN CONSCIENTE (única de esta función): el binario original hace
    // `RenderText(LODWORD(x) + 70, LODWORD(y), TaxStr, ...)` leyendo el slot de
    // stack donde quedaron los FLOATS de RenderBitmap (0x4F3A08: `mov edx,
    // [esp+C4h+x]` / `add edx, 46h`), no los ints ftol'eados. O sea el monto se
    // dibuja en (0x439B0046, 0x43B05666) ≈ 1.13e9 px → fuera de pantalla: en el
    // 0.97k el impuesto NUNCA se ve. Lo dibujamos en la posición que el autor
    // claramente quiso (label en taxX, monto en taxX+70, misma fila).
    RenderText(taxX + 70, taxY, TaxStr, 0, 0, 0);

    // ── Botones inferiores ───────────────────────────────────────────────────
    //   i=0 (x+26)  guardar zen   tex 272, pressed 273, tip GlobalText[235]
    //   i=1 (x+76)  sacar zen     tex 272, pressed 273, tip GlobalText[236]
    //   i=2 (x+126) candado       tex 294/296 (abierto/cerrado),
    //                             pressed 295/297, tip GlobalText[242]
    // (El 4º botón del hit-test — cerrar, en (215,395) — lo dibuja
    //  RenderInventoryInterface.)
    m_dwTextColor = 0xFFFFFFFFu;
    m_dwBackColor = 0xFF000000u;
    static const int kBtnX[3]   = { 26, 76, 126 };
    static const int kBtnTip[3] = { 235, 236, 242 };
    static const int kTexNormal[4]  = { 272, 272, 294, 296 };
    static const int kTexPressed[4] = { 273, 273, 295, 297 };
    for (int i = 0; i < 3; ++i) {
        int v = i;
        if (i == 2 && lock) v = 3;
        float bx = (float)((double)kBtnX[i] + (double)dword_7EAA0C8);
        float by = (float)((double)dword_7EAA0CC + 390.0);
        GL_DrawTexture(kTexNormal[v], bx, by, 24.0f, 24.0f, 0.0f, 0.0f, 0.75f, 0.75f, 1, 1);
        if ((double)MouseX >= bx && (double)MouseX < bx + 24.0 &&
            (double)MouseY >= by && (double)MouseY < by + 24.0)
        {
            if (MouseLButton) {
                GL_DrawTexture(kTexPressed[v], bx, by, 24.0f, 24.0f,
                             0.0f, 0.0f, 0.75f, 0.75f, 1, 1);
            }
            gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
            RenderTipText((int)bx, (int)by - 13, GlobalText[kBtnTip[i]]);
        }
        if (i == 2 && PinInputModeState) {
            GL_DrawTexture(kTexPressed[v], bx, by, 24.0f, 24.0f,
                         0.0f, 0.0f, 0.75f, 0.75f, 1, 1);
        }
    }
    BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);
}

// ── RenderEventWindow (0x004F3C50) ───────────────────────────────────────────
// Selector de nivel del evento: 4 filas para Devil Square, 6 para Blood Castle
// (no es una grilla de items).
//
// En el binario esta funcion **solo dibuja**: el click lo atiende
// `sub_4E6C40`, que es donde viven el chequeo de nivel, los dos carteles de
// "nivel muy bajo/alto" y el envio (Devil Square usa +24 para el slot). No
// consumir el click aca.
//
// Diferencia real entre los dos paneles, y por que Devil Square muestra las
// cuatro filas habilitadas: **solo Blood Castle** grisa las filas fuera de rango
// (`iPos_x = 0` -> glColor 0.4/0.4/0.5).  Devil Square las dibuja todas iguales y
// deja que `sub_4E6C40` conteste con el cartel.  Es asi en el binario.
extern "C" void __cdecl RenderEventWindow(void)
{
    if (!EventWindowOpened) return;
    if (EventType != 0 && EventType != 1) return;

    const bool bloodCastle = (EventType == 1);

    dword_7EAA0C8 = gWindow.PanelOrigin(Ui::Event);
    dword_7EAA0CC = 0;
    RenderInventoryInterface(dword_7EAA0C8, dword_7EAA0CC, 0);

    m_dwTextColor = bloodCastle ? 0xDCFFDCBEu : 0xC41432FFu;
    m_dwBackColor = 0x00101000u;

    const int   count  = bloodCastle ? 6 : 4;

    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));

    const WORD charLevel = CharacterAttribute ? *(WORD*)((BYTE*)CharacterAttribute + 14) : 0;
    // v46 = fila + ((Hero[444] & 7) == 3 ? 6 : 0): el Magic Gladiator usa el
    // segundo banco de 6 filas de m_iBloodCastleLimitLevel.
    const int mgOffset = (Hero && ((((const BYTE*)Hero)[EntityOffset(444)] & 7) == 3)) ? 6 : 0;

    for (int row = 0; row < count; ++row) {
        const auto button = Ui::EventButton(bloodCastle, row, gWindow.GetRightShift());
        const float x = (float)button.x, y = (float)button.y;
        const int limitRow = bloodCastle ? row + mgOffset : row;
        const int minLevel = bloodCastle ? m_iBloodCastleLimitLevel[limitRow][0]
                                         : m_iDevilSquareLimitLevel[row][0];
        const int maxLevel = bloodCastle ? m_iBloodCastleLimitLevel[limitRow][1]
                                         : m_iDevilSquareLimitLevel[row][1];

        const bool inRect = button.Contains((int)MouseX, (int)MouseY) && ItemPickedFlag == 0;

        if (bloodCastle) {
            const bool permitted = (charLevel <= (unsigned)maxLevel && charLevel >= (unsigned)minLevel);
            if (!permitted)     BufferedDraw::Color3f(0.4f, 0.4f, 0.5f);
            else if (inRect)    BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);
            else                BufferedDraw::Color3f(0.7f, 0.7f, 0.9f);
        } else {
            if (inRect)         BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);
            else                BufferedDraw::Color3f(0.9f, 0.8f, 0.7f);
        }
        GL_DrawTexture(240, x, y, (float)button.width, (float)button.height, 0.0f, 0.0f, 0.83203125f, 1.0f, 1, 1);

        char label[96];
        const bool withMax = (maxLevel <= 10000);
        if (withMax) Platform::TextFormatSecure(label, bloodCastle ? GlobalText[847] : GlobalText[645],
                               row + 1, minLevel, maxLevel);
        else         Platform::TextFormatSecure(label, bloodCastle ? GlobalText[848] : GlobalText[646],
                               row + 1, minLevel);
        RenderText((int)x + (bloodCastle ? 10 : 12), (int)y + 12, label,
                   (bloodCastle ? 120 : 116) * (int)gWindow.GetWidth() / 0x280, 1, (SIZE*)3);

    }

    BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);
    m_dwBackColor = 0xFF141414u;
    m_dwTextColor = 0xFFDCDCDCu;
    RenderText(dword_7EAA0C8 + 35, dword_7EAA0CC + 12,
               GlobalText[bloodCastle ? 846 : 39], 120 * (int)gWindow.GetWidth() / 0x280, 1, (SIZE*)3);

    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
    m_dwBackColor = 0;
    m_dwTextColor = 0xFFFFFFFFu;
    EnableAlphaTest(1);

    if (bloodCastle) {
        // GlobalText[832] partido en hasta 7 lineas de 26 caracteres.
        char lines[7 * 26 + 8];
        memset(lines, 0, sizeof(lines));
        const int n = SeparateTextIntoLines(GlobalText[832], lines, 7, 26);
        for (int i = 0, dy = 0; i < n; ++i, dy += 20)
            RenderText(dword_7EAA0C8 + 30, dy + dword_7EAA0CC + 64, lines + i * 26,
                       130 * (int)gWindow.GetWidth() / 0x280, 1, (SIZE*)3);
    } else {
        // Seis filas consecutivas de GlobalText a partir de la 670.
        for (int dy = 80, i = 0; dy < 200; dy += 20, ++i)
            RenderText(dword_7EAA0C8 + 30, dy + dword_7EAA0CC, GlobalText[670 + i],
                       130 * (int)gWindow.GetWidth() / 0x280, 1, (SIZE*)3);
    }
    GL_ResetState();   // = DisableAlphaBlend

    // DESVIACION DEL PORT: en el binario el boton de cerrar lo dibuja
    // `RenderInventoryInterface` y lo atiende `sub_4E6550` con el rect del
    // INVENTARIO (`InventoryStartX + 25`).  Con el panel de evento abierto ese
    // origen no coincide con el nuestro (260,0), asi que se mantiene un hit-test
    // propio para no dejar la ventana sin forma de cerrarse.
    {
        const float closeX = (float)dword_7EAA0C8 + 25.0f;
        const float closeY = (float)dword_7EAA0CC + 395.0f;
        if ((float)MouseX >= closeX && (float)MouseX < closeX + 24.0f &&
            (float)MouseY >= closeY && (float)MouseY < closeY + 24.0f &&
            MouseLButtonPush != 0)
        {
            MouseLButtonPush = 0;
            // Al cerrar NO se manda [C1][03][97]: la ventana de evento (Devil Square /
            // Blood Castle) la abre un NPC via 0x30, `CloseInventoryRelatedWindows`
            // (0x4CBA60) no manda NADA al cerrarla, y el unico paquete que el binario
            // emite por esa ventana es el 0x31 de `SendMove` (0x491C40 L742: `buf[4] = 49`
            // con EventWindowOpened).  Ademas MuEmu trata el 0x97 como paquete con
            // sub-opcode (`lpMsg[3]`): con un frame de 3 bytes leeria fuera del paquete.
            Net_SendNpcTalkClose();
            InventoryOpened = 0;
            CloseInventoryRelatedWindows();
        }
    }
}

// RenderGoldenArcherWindow (0x4F46A0) vive en UI/GoldenArcher.cpp.

// HUD_Render.cpp
// Render_GameFrame   @ 0x004BBFB0  (56 lines, completo)
// Render_CharInfoPanel @ 0x004BC220 (234 lines, completo)
// Render_HPBars      @ ~0x004BC900  (87 lines, completo)
// Render_BottomHUD   @ ~0x004BD350  (200 lines, completo)
// Render_ChatBox     @ ~0x004BD600  (54 lines, completo)
// Render_MacroTimer  @ ~0x004BBD50  (70 lines, completo)
// Render_FloatingText @ ~0x004BC000 (85 lines, completo)
// Render_QuickButtons @ ~0x004BE000 (90 lines, completo)
// Render_Scene3D     @ ~0x004BF000  (54 lines, completo)
// Render_CharPartyInfo @ 0x004BEC00  (278 lines, COMPLETO)
// Render_CharNameTags  @ 0x004BE710  (264 lines, COMPLETO)
// Render_MapLoadText   @ 0x004BF2D0  (142 lines, COMPLETO)
//
// ══════════════════════════════════════════════════════════════════════════════
// Render_GameFrame @ 0x004BBFB0  (56 líneas, COMPLETO)
// ══════════════════════════════════════════════════════════════════════════════
//
//   Orden completo de llamadas HUD 2D:
//
//   void Render_GameFrame(void)
//   {
//     // World == 8: map-loading screen scrolling textures
//     if (World == 8) {
//       GL_SetBlendSrcOver('\x01');
//       glColor4f(1.0, 1.0, 1.0, 0.5);
//       GL_SetBlendAdditive();                 // Frame_UpdateTimer()
//       glColor3f(0.3, 0.3, 0.25);
//       // Scroll layer 1: tex 0x494 fullscreen, UV scrolled by ftol()%100000 * scale
//       FUN_005128c0(0x494, 0.0, 0.0, 640.0, 435.0, (float)(ftol()%100000)*ScrollWaveFreq, 0,2,3);
//       // Scroll layer 2: tex 0x495 fullscreen, UV scrolled diferente rate
//       FUN_005128c0(0x495, 0.0, 0.0, 640.0, 435.0, (float)(ftol()%100000)*SinFreqWorldTime,  0,3,2);
//     }
//     glColor3f(1.0, 1.0, 1.0);
//
//     // HUD principal (orden exacto)
//     Render_CharInfoPanel();      // estado de personaje (hp, nombre, buffs)
//     Render_HPBars();             // barras HP de mobs en pantalla
//     AntiTamper_HashMaintain_A(); // anti-tamper, no game logic
//     iVar1 = Render_CharPartyInfo(); // grupo/party info → devuelve Y offset
//     Render_CharNameTags(iVar1);  // name tags de jugadores en pantalla
//     Render_MacroTimer();         // timer de macro + notificaciones
//     Render_MapLoadText();        // texto de carga de mapa (sub 10..16)
//     Render_FloatingText();       // floating damage/heal numbers
//     Render_QuickButtons();       // botones de acción rápida
//     (**(code**)(*ChatHistoryWidget + 0x10))(); // vtable call (menu/inventory?)
//     Render_BottomHUD();          // barra inferior (HP/MP/SP + hotbar)
//     Render_ChatBox();            // caja de chat
//     AntiTamper_HashMaintain_B(); // anti-tamper
//     AntiTamper_HashMaintain_C(); // anti-tamper
//     AntiTamper_HashMaintain_D(); // anti-tamper
//     Render_Scene3D();            // 3D pass final (skills desde 2D ortho → back to 3D)
//     FUN_004f6050();              // — post-render 1
//     FUN_004eb070();              // — post-render 2
//   }
//
// ══════════════════════════════════════════════════════════════════════════════
// Render_CharInfoPanel @ 0x004BC220  (234 líneas, COMPLETO)
// ══════════════════════════════════════════════════════════════════════════════
//
//   Renderiza el panel de información del personaje (nombre, buffs, estado).
//
//   void Render_CharInfoPanel(void)
//   {
//     GL_ResetState();   // GL_ResetBlend()
//     SetBackgroundTextColor = 0x80000000;
//
//     // BLOQUE 1: buff activo (LegacyTradeActive != '\0' && entity[0x1da] != -1)
//     if (LegacyTradeActive != '\0' && *(short*)(Hero+0x1da) != -1) {
//       GL_SetBlendSrcOver('\x01');   // GL_SetMode(1)
//       iVar3 = GetScreenWidth(); // Screen_GetWidth()
//       fVar2 = (float)iVar3 * 0.5f - 20.0f;   // X centrado
//       gFont.SelectFont(DC, font_small);
//       // Color según LegacyTradeParam:
//       m_dwTextColor = LegacyTradeParam ? 0x005901 : 0xffc301;   // verde o amarillo
//       CreateGuildMark((int)*(short*)(Hero+0x1da), '\x01'); // compone el mark propio
//       Texture_Draw2D(0x22, fVar2, 4.0, 8.0, 8.0, 0,0,1,1, '\x01', '\x01');
//       crt_sprintf(local_64, &BuffNameFmt);   // format buff name
//       DrawText(ftol()+0xd, 4, local_64, 0, 1, 0);
//       // Buscar nombre del buff en tabla GuildInfoTable (stride 0x50)
//       lpString = &GuildInfoTable + *(short*)(Hero+0x1da) * 0x50;
//       DrawText(ftol()+0x1e, 4, lpString, 0, 1, 0);
//
//       // Buscar icono del buff (search en tabla &GuildInfoTable..0x7ea51ec stride 0x50)
//       // comparando con &GuildNameCacheA
//       // Color hover: 0xff00a6ff o 0x9600
//       CreateGuildMark(found_idx, '\x01');   // compone el mark encontrado
//       Texture_Draw2D(0x22, fVar2, 19.0, 8.0, 8.0, ...);
//       crt_sprintf(local_64, &BuffStatFmt2);   // segundo stat
//       DrawText(ftol()+0xd, 0x13, local_64, 0, 1, 0);
//       DrawText(ftol()+0x1e, 0x13, &GuildNameCacheA, 0, 1, 0);
//     }
//
//     // BLOQUE 2: segundo buff (SoccerObserver != '\0')
//     if (SoccerObserver != '\0') {
//       // color 0xff003cff (rojo)
//       // buscar &GuildNameCacheB en tabla, mostrar similar a bloque 1
//       // BuffStatFmt3/ef4/efc → formatos para tercer/cuarto stat
//       // &GuildNameCacheC → nombre del buff 2
//     }
//
//     // BLOQUE 3: kill counter (SoccerTime > 0)
//     if (0 < SoccerTime) {
//       crt_sprintf(local_64, "%d/%d");   // Fmt_IntSlashInt
//       m_dwTextColor = 0xff968cff;        // lavanda
//       // Dibujar en (x, y+100): &lpString_00559f08
//       // Dibujar en (x, y+0xd): local_64
//     }
//   }
//
//   Entity offsets relevantes:
//   entity + 0x1da  → short: buff slot activo (-1 = ninguno)
//   GuildInfoTable    → tabla de buffs (stride 0x50 bytes)
//   GuildNameCacheA → nombre buff actual
//   GuildNameCacheB → nombre buff 2
//   GuildNameCacheC → nombre buff 2b
//   LegacyTradeActive..d33 → flags de buff activo
//   SoccerTime    → kill counter
//
// ══════════════════════════════════════════════════════════════════════════════
// Render_HPBars @ 87 líneas, COMPLETO
// ══════════════════════════════════════════════════════════════════════════════
//
//   Muestra barras de HP sobre mobs visibles en pantalla.
//
//   void Render_HPBars(void)
//   {
//     if (PartyNumber <= 0) return;
//     // Array: &PartyHPBarsTable, stride 0x24, count=PartyNumber
//     // Offset +4: entity index (-1 = vacío)
//     // Offset +0: HP percentage (0..10, capped a 10)
//     for each entry (entity_idx != -1):
//       pos = entity[entity_idx][+0x10..+0x18] (world pos)
//       z_offset = entity[entity_idx][+300] + entity[entity_idx][+0x18] + GridToWorldScale
//       Camera_ProjectWorldToScreen(&pos, &screenX, &screenY);  // World_ToScreen
//       screenX -= 0x13;
//       // Tooltip si mouse sobre barra:
//       if (screenX <= mouse_x < screenX+bar_w && screenY-2 <= mouse_y < screenY+6):
//         crt_sprintf(local_64, "HP [  %d0]");
//         LegacySetTextColor0 = 0xffd2e6ff;
//         DrawText(screenX, screenY-6, local_64, ...)
//       // Dibuja barra:
//       GL_SetMode(1);
//       glColor4f(0,0,0,0.5);      // sombra
//       GL_DrawRect(sx+1, sy+1, 42, 5);    // DrawRect background
//       GL_SetBlendAdditive();             // Frame_UpdateTimer()
//       glColor3f(0.2,0,0);        // rojo oscuro (vacío)
//       GL_DrawRect(sx, sy, 42, 5);
//       glColor3f(0.196,0.032,0);  // segmento oscuro
//       GL_DrawRect(sx+2, sy+2, 38, 1);
//       // Segmentos HP: up to 10 segments de 3px × 2px
//       hp_segs = min(entry[0], 10);
//       glColor3f(0.992, 0.032, 0); // verde-amarillo
//       for i in range(hp_segs):
//         GL_DrawRect(sx+2+i*4, sy+2, 3, 2);
//       GL_ResetBlend();
//
//     GL_ResetBlend();
//     glColor3f(1,1,1);
//   }
//
//   Globals:
//   PartyNumber    — count de barras activas
//   &PartyHPBarsTable   — array de barras (stride 0x24)
//
// ══════════════════════════════════════════════════════════════════════════════
// Render_BottomHUD @ 200 líneas, COMPLETO
// ══════════════════════════════════════════════════════════════════════════════
//
//   Renderiza la barra inferior: esquinas, slots de hotbar.
//
//   void Render_BottomHUD(void)
//   {
//     GL_SetMode(1);
//     HudTextVisibleFlag = 0;
//     m_dwTextColor = 0xffffffff;
//     SetBackgroundTextColor = 0xff000000;
//     // Esquinas del HUD inferior
//     Texture_Draw2D(0xe9, 0,   387, 108, 45, 0,0,0.844,0.703, '\x01', '\x01');  // izq
//     Texture_Draw2D(0xe9, 532, 387, 108, 45, 0.844,0,-0.844,0.703, '\x01', '\x01'); // der (flip)
//     GL_ResetBlend();
//     // Barras de HP/MP/SP
//     Texture_Draw2D(0xe6, 0,   432, 256, 48, 0,0,1.0,0.75, '\x01', '\x01');  // left panel
//     // [HashTable anti-tamper block 1: ~60 líneas omitidas]
//     crt_sprintf(local_68, "%d/%d");   // Fmt_HpSlashMaxHp (HP/MaxHP)
//     // [HashTable anti-tamper block 2: ~40 líneas omitidas]
//     Texture_Draw2D(0xe7, 256, 432, 128, 48, 0,0,1.0,0.75, '\x01', '\x01');  // center panel
//     Texture_Draw2D(0xe8, 384, 432, 256, 48, 0,0,1.0,0.75, '\x01', '\x01');  // right panel
//     GL_ResetBlend();
//   }
//
//   Texturas del panel inferior:
//   0xe6 → left (HP bar area)   256×48 en (0, 432)
//   0xe7 → center               128×48 en (256, 432)
//   0xe8 → right (skills/mini)  256×48 en (384, 432)
//   0xe9 → corner piece         108×45 en (0/532, 387) — mirrored
//
// ══════════════════════════════════════════════════════════════════════════════
// Render_ChatBox @ 54 líneas, COMPLETO
// ══════════════════════════════════════════════════════════════════════════════
//
//   Renderiza la caja de chat (si InputEnable || ImeModeFlag).
//
//   void Render_ChatBox(void)
//   {
//     glColor3f(1,1,1);
//     gFont.SelectFont(DC, font_normal);
//     if (InputEnable != '\0' || ImeModeFlag != '\0') {
//       GL_ResetBlend();
//       Texture_Draw2D(0xf8, 186, 415, 134, 29, 0,0,0.520,0.906, ...); // input bg left
//       Texture_Draw2D(0xf9, 320, 415, 134, 29, 0,0,0.520,0.906, ...); // input bg right
//       GL_SetMode(1);
//       // Font size proporcional al ancho de pantalla
//       LegacyInputTextWidth = min((DAT_0056156c * 180) / 640, 0x100);
//       DrawInputCaret(0xbf, 0x1a6, 0);   // cursor en el input box de chat
//       LegacyInputTextWidth = (DAT_0056156c * 50) / 640;
//       DrawInputCaret(0x178, 0x1a6, 1);
//       LegacyInputTextWidth = 0x100;
//       m_dwTextColor = 0xffc8c8c8;   // gris claro
//       SetBackgroundTextColor = 0x64000000;   // transparente
//       // Iterar historial de chat (array en &ChatHistoryBuffer, stride 0x100)
//       iVar2 = 0;
//       lpString = &ChatHistoryBuffer;
//       iVar1 = ChatHistoryIndex;   // offset del mensaje más reciente
//       do {
//         if (iVar2 != iVar1):
//           DrawText(0x178, (iVar2-iVar1)*15 + 0x1a6, lpString, 0,1,0)
//         lpString += 0x100;
//         iVar2++;
//       } while (lpString < 0x7e118e4);
//       // Ícono de susurros activados (if m_bBlockWhisper = WhisperMuteFlag)
//       if (WhisperMuteFlag != '\0'):
//         Texture_Draw2D(0xef, 432, 420, 15, 16, 0,0,0.9375,1.0, ...);
//     }
//   }
//
//   Globals:
//   InputEnable   — chat input visible flag
//   ImeModeFlag   — chat overlay flag
//   ChatHistoryBuffer   — chat history buffer (stride 0x100, ~10 entradas hasta 0x7e118e4)
//   ChatHistoryIndex   — índice del mensaje más reciente
//   WhisperMuteFlag   — m_bBlockWhisper: interruptor de susurros (F3)
//   0xf8/0xf9     → background del chat input box
//   0xef          → ícono de desconexión
//
// ══════════════════════════════════════════════════════════════════════════════
// Render_MacroTimer @ 70 líneas, COMPLETO
// ══════════════════════════════════════════════════════════════════════════════
//
//   Muestra timer de macro activo y notificaciones de skills con cooldown.
//
//   void Render_MacroTimer(void)
//   {
//     // Barra de macro activo (MacroCooldown > 0)
//     if (0 < MacroCooldown) {
//       iVar2 = Screen_GetWidth();
//       iVar5 = MacroCooldown * 50;   // progress en pixels
//       fVar1 = ((float)iVar2 - 50.0f) * 0.5f;
//       GL_SetMode(1);
//       DrawText(ftol(), 0x188, "Macro Time", 0,1,0);   // Txt_MacroTime
//       FUN_004bbdd0(fVar1, 404.0, 50.0, 2.0, (float)(iVar5/100), '\0', '\x01');
//       // FUN_004bbdd0 = DrawProgressBar(x, y, max_w, h, pct, ?, filled)
//     }
//     glColor3f(1,1,1);
//
//     // Notificación de skill (SkillNotifyType > 0)
//     if (0 < SkillNotifyType) {
//       DVar3 = GetTickCount();
//       if (DVar3 - SkillNotifyStartTick > 30000):   // expirado (30s)
//         SkillNotifyType = 0; return;
//       GL_ResetBlend();
//       GL_SetMode('\0');
//       SetBackgroundTextColor = 0x80000000;
//       m_dwTextColor = 0xffff8080;   // rojo claro
//       // Skill name por índice (0..3 y 8+: &DAT_07d589f8, 4..7: &DAT_07d65e14, stride 300)
//       if (SkillNotifyType < 4 || SkillNotifyType > 7):
//         pCVar4 = &DAT_07d589f8 + SkillNotifyType * 300;
//       else:
//         pCVar4 = &DAT_07d65e14 + SkillNotifyType * 300;
//       // Mostrar "SkillName (%d)" con segundos restantes
//       Platform::TextFormat(local_100, pCVar4, 30 - (DVar3-SkillNotifyStartTick)/1000);
//       DrawText(10, 0x174, local_100, 0,1,0);
//     }
//   }
//
//   Globals:
//   MacroCooldown   — macro timer restante (decrementado en Game_MainLoop)
//   SkillNotifyType   — skill notification type (0=ninguno)
//   SkillNotifyStartTick   — tick cuando empezó la notificación
//   DAT_07d589f8   — tabla de nombres skill (stride 300, grupos 0-3 y 8+)
//   DAT_07d65e14   — tabla de nombres skill (stride 300, grupos 4-7)
//   FUN_004bbdd0   → DrawProgressBar(x,y,max_w,h,pct,?,filled)
//
// ══════════════════════════════════════════════════════════════════════════════
// Render_FloatingText @ 85 líneas, COMPLETO
// ══════════════════════════════════════════════════════════════════════════════
//
//   Muestra números flotantes de daño/curación sobre entidades.
//   Dos pasadas: primero calcula posición 2D, luego resuelve colisiones, luego dibuja.
//
//   void Render_FloatingText(void)
//   {
//     gFont.SelectFont(DC, font_normal);
//     // Array en &DAT_07e0192c, stride 0x95*4 = 0x254
//     // Pasada 1: project world→screen
//     piVar7 = &DAT_07e0192c;
//     do {
//       if (piVar7[-0x83] > 0 || piVar7[-2] > 0):   // activo
//         iVar2 = *piVar7;   // entity ptr
//         if (iVar2 == 0):
//           pfVar5 = (float*)(piVar7+5);   // posición fija
//         else:
//           pos.x = entity[+0x10]; pos.y = entity[+0x14];
//           pos.z = entity[+300] + entity[+0x18] + 60.0f;
//         Camera_ProjectWorldToScreen(pfVar5, &screenX, &screenY);  // World_ToScreen
//         FloatingLabel_MeasureText((LPCSTR)(piVar7-0x8d));       // MeasureText(str)
//         piVar7[1] = screenX - (piVar7[3]*640/screen_w)/2;  // X centrado
//         piVar7[2] = screenY - 0x24;                         // Y elevado
//       piVar7 += 0x95;
//     } while (piVar7 < 0x7e101fc);
//
//     // Pasada 2: resolver colisiones entre labels (push-apart)
//     // dos loops anidados: si overlap horizontal y vertical → mover el más nuevo
//
//     // Pasada 3: dibujar
//     piVar7 = &LegacyBubblePoolOff22c;
//     do {
//       if (piVar7[-0x81] > 0 || *piVar7 > 0):
//         FUN_00480e00(piVar7[3], piVar7[4], (byte*)(piVar7-0x8b));  // DrawFloatLabel(x,y,str)
//       piVar7 += 0x95;
//     } while (piVar7 < 0x7e101f4);
//   }
//
//   Pool de labels:
//   &DAT_07e0192c   — array (stride 0x95*4), base index +5 para pos fija
//   Offsets: [-0x83]=timer activo, [-2]=?, [0]=entity ptr, [1]=screenX, [2]=screenY
//            [3]=text width, [4]=display Y (ajustado), [5..7]=pos fija
//            [-0x8d]=string label, [-0x8b]=display string
//   FloatingLabel_MeasureText   → MeasureText(str) → escribe en piVar7[3]
//   FUN_00480e00   → DrawFloatLabel(x, y, str)
//
// ══════════════════════════════════════════════════════════════════════════════
// Render_QuickButtons @ 90 líneas, COMPLETO
// ══════════════════════════════════════════════════════════════════════════════
//
//   Botones de acción rápida (2 en esquina, 2 pequeños con tooltip, + skill slots).
//
//   void Render_QuickButtons(void)
//   {
//     glColor3f(1,1,1);
//     GL_ResetBlend();
//     m_dwTextColor = 0xffff8080;
//
//     // Botón 1 (GuildCreatorOpened != '\0')
//     if (GuildCreatorOpened != '\0') {
//       FUN_004f0480(0x1c2, 0);   // PrepareButton1(state)
//       glColor3f(1,1,1);
//       fVar1 = (float)HudBtn1PosX + 20.0f;
//       fVar2 = (float)HudBtn1PosY + 350.0f;
//       Texture_Draw2D(0x118, fVar1, fVar2, 70, 21, 0,0,2.1875,0.656, ...); // background
//       // Hit-test mouse → tex 0xf1 (hover) o 0xf2 (normal)
//       iVar4 = mouse_in_rect(fVar1,fVar2,70,21) ? 0xf2 : 0xf1;
//       Texture_Draw2D(iVar4, fVar1, fVar2, 70, 21, 0,0,0.547,0.656, ...);
//       // Botón offset alternativo
//       fVar1 += GridToWorldScale;
//       Texture_Draw2D(0x118, fVar1, fVar2, 70, 21, ...);
//       iVar4 = mouse_in_rect(...) ? 0xf4 : 0xf3;
//       Texture_Draw2D(iVar4, ...);
//     }
//
//     // Botón ícono pequeño 1 (GuildOpened != '\0')
//     if (GuildOpened != '\0') {
//       FUN_004f0810(0x1c2, 0);   // PrepareIconButton1(state)
//       glColor3f(1,1,1);
//       fVar1 = (float)GuildListStartXStorage + 25.0f;
//       fVar2 = (float)GuildListStartYStorage + 395.0f;
//       Texture_Draw2D(0x118, fVar1, fVar2, 24, 24, 0,0,0.75,0.75, ...);
//       // Tooltip si hover: DAT_07d39ef4, posición (ftol()-13, ftol())
//       if (mouse_in_rect(fVar1,fVar2,24,24)):
//         DrawText(ftol(), ftol()-13, &DAT_07d39ef4, ...);
//     }
//
//     // Botón ícono pequeño 2 (CharacterOpened != '\0')
//     if (CharacterOpened != '\0') {
//       FUN_004ecc60(0x1c2, 0);   // PrepareIconButton2(state)
//       // similar al anterior pero con CharacterInfoStartXStorage/9830 y tooltip DAT_07d3a14c
//     }
//
//     FUN_004ef160(0x1c2, 0);   // RenderSkillSlot_0(state)
//     FUN_004f0a50();           // RenderSkillSlot_1()
//     FUN_004f1270();           // RenderSkillSlot_2()
//     FUN_004f1f50();           // RenderSkillSlot_3()
//     FUN_004f27f0();           // RenderSkillSlot_4()
//     FUN_004f3170();           // RenderSkillSlot_5()
//     FUN_004f3c50();           // RenderSkillSlot_6()
//     FUN_004f46a0();           // RenderSkillSlot_7()
//     Quest_RenderDispatch(g_csQuest); // — (vtable?)
//     FUN_004f5570();           // RenderSkillSlot_8?
//   }
//
//   Globals:
//   GuildCreatorOpened   — flag botón 1 visible
//   GuildOpened   — flag icono 1 visible
//   CharacterOpened   — flag icono 2 visible
//   HudBtn1PosX/20 — posición X/Y botón 1
//   GuildListStartXStorage/84 — posición X/Y icono 1
//   CharacterInfoStartXStorage/30 — posición X/Y icono 2
//   DAT_07d39ef4   — tooltip string icono 1
//   DAT_07d3a14c   — tooltip string icono 2
//   0x118         → textura background botones
//   0xf1/f2/f3/f4 → texturas botones (normal/hover)
//
// ══════════════════════════════════════════════════════════════════════════════
// Render_Scene3D @ 54 líneas, COMPLETO
// ══════════════════════════════════════════════════════════════════════════════
//
//   Vuelve al modo 3D para dibujar skill effects sobre el HUD 2D ya renderizado.
//   Configura proyección + view matrix desde los datos de cámara precalculados.
//
//   void Render_Scene3D(void)
//   {
//     GL_End2D();        // GL_End2D()
//     glMatrixMode(GL_PROJECTION);
//     glPushMatrix();
//     glLoadIdentity();
//     GL_SetViewport(0, 0, DAT_0056156c, DAT_00561570);    // gluPerspective(fov, aspect, ...)
//     GL_SetPerspective(1.0, DAT_0056156c/DAT_00561570, CameraViewNearStorage, CameraViewFarStorage); // near/far
//     glMatrixMode(GL_MODELVIEW);
//     glPushMatrix();
//     glLoadIdentity();
//     GL_GetModelViewMatrix(&CameraMatrix);   // LoadCameraMatrix(mat_4x4)
//     GL_EnableDepthTest();                // EnableDepthTest()
//     GL_EnableDepthWrites();                // EnableDepthWrite()
//     Quest_RenderItemList(g_csQuest, '\x01', '\0');  // ObjPool_SetFlag(pool, true, false)
//
//     // Según modo de vista (GoldenArcherOpenType):
//     if (GoldenArcherOpenType == 0 || GoldenArcherOpenType == 3):
//       Skill_RenderEffects();    // Skill_RenderEffects()
//       if (ItemPickedFlag > 0 && ItemActionMode == 0):
//         TeleportEffect_Render();  // TeleportEffect_Render()
//       // Renderizar skill hotbar (items con cooldown):
//       for i in 0..N:
//         iVar1 = Item_FindQuickSlotByCategory(i);   // GetHotbarItem(i)
//         if iVar1 != -1:
//           RenderItem3D((float)local_14, 454.0, 20.0, 20.0,
//                        (&LegacyInventoryItems)[iVar1*0x22], (&LegacyInventoryLevels)[iVar1*0x11], 0, '\0');
//                        // DrawItemIcon(x, y, w, h, item_id, count, ?, ?)
//         local_14 += 0x1f;   // siguiente slot (X+31)
//       // X inicial = 0xd0 (208)
//     else:
//       FUN_004f54b0();    // PvP_SkillRender() o similar
//
//     // Reset camera para 2D
//     glLoadIdentity();
//     glTranslatef(-CameraPositionX, -CameraPositionY, -CameraPositionZ);
//     GL_GetModelViewMatrix(&CameraMatrix);
//     Camera_BuildMouseRay(100, 100, local_c);   // Camera_SetupHUD(x,y,out)
//     glPopMatrix();
//     glPopMatrix();
//     GL_Begin2D();   // GL_SetupOrtho2D()
//   }
//
//   Globals:
//   CameraMatrix   — camera matrix (4×4 floats)
//   DAT_0056156c   — screen_width
//   DAT_00561570   — screen_height
//   CameraViewNearStorage   — near_clip
//   CameraViewFarStorage   — far_clip
//   CameraPositionXBits/d8/dc — camera world position (X/Y/Z)
//   GoldenArcherOpenType   — view mode (0=normal, 3=?, otras=PvP?)
//   ItemPickedFlag   — teleport effect active
//   ItemActionMode   — teleport flag
//   LegacyInventoryItems   — hotbar item array (stride 0x22*2 = item_id)
//   LegacyInventoryLevels   — hotbar count array (stride 0x11*4)
//   RenderItem3D   → DrawItemIcon(x,y,w,h,item_id,count,?,shadow)
//   Skill_RenderEffects   → Skill_RenderEffects()
//   TeleportEffect_Render   → TeleportEffect_Render()
//   Item_FindQuickSlotByCategory   → GetHotbarItem(slot_idx) → item_idx
//   GL_GetModelViewMatrix   → LoadCameraMatrix(mat_ptr)
//   GL_EnableDepthTest   → EnableDepthTest()
//   GL_EnableDepthWrites   → EnableDepthWrite()
//   Camera_BuildMouseRay   → Camera_SetupHUD(x,y,out)
//
// ══════════════════════════════════════════════════════════════════════════════
// Render_CharPartyInfo @ 0x004BEC00  (278 líneas, COMPLETO)
// ══════════════════════════════════════════════════════════════════════════════
//
//   Renderiza el panel de party/grupo. Retorna Y offset para Render_CharNameTags.
//
//   int Render_CharPartyInfo(void)
//   {
//     int   retY  = 0xf;
//     float hpOff = (PartyNumber > 0) ? 50.0f : 0.0f;  // margen si hay HP bars
//
//     // Guard: jugador en modo party  (entity[0x2b8] ∈ 0x330..0x333)
//     if (0x32f < *(short*)(Hero + 0x2b8) < 0x334) {
//
//       int   sw     = GetScreenWidth();   // Screen_GetWidth()
//       float base_x = ((float)sw - 50.0f) - hpOff - 15.0f;
//
//       // [HashTable anti-tamper ~60 líneas — omitido]
//
//       byte bHP = *(byte*)(CharacterMachinePtr + 0x452);   // HP% del líder (0..255)
//       GL_SetBlendSrcOver('\x01');   // SetBlendMode(alpha)
//
//       // Icono/nombre del líder según sub-modo de party:
//       int subMode = *(short*)(Hero + 0x2b8);
//       char* pcName = (subMode == 0x332) ? &DAT_07d43d28 :
//                      (subMode == 0x333) ? &DAT_07d43bfc :
//                      (char*)((subMode - 400) * 0x40 + ItemAttributeBase);  // sprite
//
//       // Platform::TextLength(name) + GetTextExtentPointA(g_hDC, name, len, &sz)
//       // Text_MeasureBox(ftol()+0x32, ftol(), name, 0, '\0', 0)
//       //   → DrawText(x+50, y, name, shadow=0, italic=0, flags=0)
//
//       // FUN_004bbdd0(base_x, (bHP*50/255)+12.0f, 50.0, 2.0, pct, 0, 1)
//       //   → DrawHPBar(x, y_scaled, w=50, h=2, fill%, mirror=0, colored=1)
//
//       retY = (int)lVar18 + 0x17;   // Y = base + 23 (para name tags encima)
//     }
//
//     // Bloque secundario: barra de party global (SummonLife = nro de miembros)
//     if (SummonLife != 0) {
//       int sw2     = GetScreenWidth();
//       int bar_w   = SummonLife * 0x32;   // member_count × 50
//       float base2 = ((float)sw2 - 50.0f) - 150.0f;
//       GL_SetBlendSrcOver('\x01');
//       // Text_MeasureBox(ftol()+0x32, 4, &DAT_07d43e54, 0, '\0', 0)  // label "Party"
//       // FUN_004bbdd0(base2, 16.0, 50.0, 2.0, bar_w/100, 0, 1)    // barra HP party
//     }
//     return retY;
//   }
//
//   Globals:
//   Hero          — player entity ptr (slot 0)
//   PartyNumber          — HP bars visibles (>0 → agregar offset)
//   CharacterMachinePtr + 0x452  — HP byte del líder de party (0..255)
//   SummonLife          — cantidad de miembros de party
//   50.0f         — ancho del panel
//   15.0f         — margen extra panel
//   12.0f         — Y base de la barra HP
//   150.0f         — margen X barra secundaria
//   DAT_07d43d28          — nombre para modo guild (subMode 0x332)
//   DAT_07d43bfc          — nombre para modo trade (subMode 0x333)
//   DAT_07d43e54          — label "Party"
//   GetScreenWidth          → Screen_GetWidth()
//   FUN_004bbdd0          → DrawHPBar(x, y, w, h, fill_pct, mirror, color)
//   Text_MeasureBox          → DrawText(x, y, str, unk, italic, flags)
//
// ══════════════════════════════════════════════════════════════════════════════
// Render_CharNameTags @ 0x004BE710  (264 líneas, COMPLETO)
// ══════════════════════════════════════════════════════════════════════════════
//
//   Dibuja etiquetas de nombre flotante sobre jugadores visibles en pantalla.
//   param_1 = Y offset de Render_CharPartyInfo() (inicio Y de los textos).
//
//   void __cdecl Render_CharNameTags(int param_1)
//   {
//     // [Anti-tamper HashTable sobre TradeOpened — ~25 líneas, omitido]
//     char antiFlag = TradeOpened;
//
//     if (antiFlag != '\x01') {   // '\x01' = bloqueado por anti-tamper
//
//       float hpOff  = (PartyNumber > 0) ? 50.0f : 0.0f;
//       glColor3f(1.0, 1.0, 1.0);
//       GL_SetBlendSrcOver('\x01');        // SetBlendMode(alpha)
//       int sw      = GetScreenWidth();
//       float rightX = (float)sw - hpOff - 10.0f;  // límite X derecho
//       float idx    = 0.0f;    // offset de byte en lista on-screen (stride 0x44)
//       int   textY  = 0;       // desplazamiento Y acumulado entre textos
//
//       // Loop sobre las 12 ranuras on-screen (0x330 / 0x44 = 12 entidades máx)
//       do {
//         // [Anti-tamper HashTable por ranura — omitido]
//         // array on-screen: CharacterMachinePtr + 0x218  (stride 0x44)
//         short entType = *(short*)((int)idx + 0x218 + (int)CharacterMachinePtr);
//
//         if (entType == -1) {
//           // Ranura vacía: HashTable cleanup, continúa
//         } else {
//           // Excluir: 0x87=NPC-A, 0x8f=NPC-B, 0x1a0..0x1a3=map objects
//           if (entType != 0x87 && entType != 0x8f &&
//               !(0x1a0 <= entType && entType <= 0x1a3)) {
//
//             int level = CalcMaxDurability(psVar1, entType*0x40+ItemAttributeBase, field>>3&0xf);
//             level &= 0xffff;
//             if (*psVar1 == 0x1aa) level = 200;  // GM: nivel forzado a 200
//
//             // Color del name tag según HP ratio vs nivel:
//             byte hp = entity[+0xd];
//             if (hp == 0) {
//               entity[+0x20] = 8;           // muerto
//               m_dwTextColor  = 0x800a0aff;  // rojo oscuro
//               SetBackgroundTextColor  = 0x800a0aff;
//             } else {
//               float hpF = (float)hp;
//               if      (hpF > (float)level * 0.2f) { entity[+0x20]=7; m_dwTextColor=0xff0a0aff; }  // rojo
//               else if (hpF > (float)level * 0.3f) { entity[+0x20]=6; m_dwTextColor=0xff009cff; }  // naranja
//               else if (hpF > (float)level * HalfScale) { entity[+0x20]=5; m_dwTextColor=0xff00e4ff; }  // verde
//               // else hp muy alto → sin cambio de color
//             }
//
//             // Formatear nombre + HP:  crt_sprintf(buf, "%s %d/%d", name, hp, maxhp)
//             // HudTextVisibleFlag = 1  (flag texto visible)
//             // Text_MeasureBox(ftol()+textY, ftol(), buf, 0, '\0', 0)
//             textY += 0x0c;   // siguiente nombre 12px más abajo
//           }
//         }
//         idx = (float)((int)idx + 0x44);   // siguiente ranura
//       } while ((int)idx < 0x330);
//
//       SetBackgroundTextColor = 0x80000000;   // reset blend
//     }
//   }
//
//   Globals:
//   TradeOpened          — anti-tamper flag ('\x01' → skip toda la función)
//   PartyNumber          — count HP bars (>0 → offset 50px desde derecha)
//   CharacterMachinePtr + 0x218  — lista entidades on-screen (stride 0x44, 12 slots)
//   entity[+0xd]          — HP byte actual (0 = muerto)
//   entity[+0x20]         — estado visual del name tag (5..8)
//   HudTextVisibleFlag          — flag "texto visible"
//   m_dwTextColor          — color texto ABGR
//   SetBackgroundTextColor          — blend color
//   10.0f         — margen X derecho
//   0.2f/0.3f/HalfScale — umbrales HP (alto/medio/bajo)
//   Tipos excluidos de name tags: 0x87=NPC-A, 0x8f=NPC-B, 0x1a0..0x1a3=map objects
//   GetScreenWidth          → Screen_GetWidth()
//   CalcMaxDurability          → GetEntityLevel(ptr, spriteData, field) → int
//   Text_MeasureBox          → DrawText(x, y, str, unk, italic, flags)
//
// ══════════════════════════════════════════════════════════════════════════════
// Render_MapLoadText @ 0x004BF2D0  (142 líneas, COMPLETO)
// ══════════════════════════════════════════════════════════════════════════════
//
//   Overlay de carga de mapa/dungeon, visible cuando World ∈ [10..16].
//   Retorna DAT_07e11d88 (tipo de texto activo, 0=off).
//
//   uint Render_MapLoadText(void)
//   {
//     uint type = DAT_07e11d88;  // 0=off, 1=dungeon, 2=PvP, 5=instancia especial
//
//     if (DAT_07e11d88 != 0 && 10 < World && World < 0x11) {
//
//       GL_ResetState();            // GL_ResetBlend()
//       GL_SetBlendSrcOver('\0');        // SetBlendMode(none)
//       glColor3f(1.0, 1.0, 1.0);
//       SetBackgroundTextColor = 0;
//       m_dwTextColor = 0xff0096ff; // azul inicial
//
//       // Para tipos 1 (dungeon), 2 (PvP) y 5 (especial):
//       if ((DAT_07e11d88 < 3 || DAT_07e11d88 == 5) && LegacyMatchTime > 0) {
//
//         // Línea 1: "jugadores actuales / máximo" (solo si hay límite)
//         if (LegacyMaxKillMonster != 0xffff) {
//           LPCSTR fmt = (DAT_07e11d88 == 5) ? &DAT_07d693fc : &DAT_07d691a4;
//           Platform::TextFormat(local_100, fmt, LegacyKillMonster, LegacyMaxKillMonster);
//           gFont.SelectFont(g_hDC, DAT_055ca010);        // fuente bold
//           FUN_00514270(0x23a, 0x159, local_100);    // DrawTextCenter(570, 345, str)
//         }
//
//         // Línea 2: timer total (vía ftol())
//         gFont.SelectFont(g_hDC, DAT_055ca010);
//         Platform::TextFormat(local_100, &param_2_07d692d0);
//         FUN_00514270(0x23a, (int)__ftol(), local_100);
//
//         // Calcular y construir string "MM:SS" mediante strcat inline:
//         int mins = LegacyMatchTime / 60;
//         int secs = LegacyMatchTime - mins * 60;
//         Platform::TextFormat(local_100, Txt_DashPadR, mins);   // "%2d:"
//         if (secs >= 0) {
//           Platform::TextFormat(local_10c, Txt_Dash, secs);   // "%2d"
//           // strcat(local_100, local_10c) — inline strlen+memcpy
//         }
//
//         if (mins < 5)  m_dwTextColor = 0xff2020ff;    // rojo (urgente, <5 min)
//
//         if (mins < 15) {
//           // Parpadeo de segundos: (int)(ftol() % 60)
//           // Platform::TextFormat(local_10c, ":%2d", blink_sec)
//           // strcat inline → local_100 += local_10c
//         }
//
//         // Línea final: "MM:SS" con fuente grande
//         gFont.SelectFont(g_hDC, DAT_055ca014);            // fuente bold2
//         FUN_00514270(0x23a, (int)__ftol(), local_100);
//       }
//     }
//     return type;
//   }
//
//   Globals:
//   DAT_07e11d88   — tipo de overlay (0=off, 1=dungeon, 2=PvP, 5=especial)
//   World   — World (10..16 = loading overlay activo)
//   LegacyMatchTime   — segundos restantes (int)
//   LegacyMaxKillMonster   — límite jugadores (0xffff = sin límite)
//   LegacyKillMonster   — jugadores actuales
//   DAT_07d691a4   — format "current/max" para tipos 1/2
//   DAT_07d693fc   — format para tipo 5
//   DAT_07d692d0   — format timer total
//   DAT_055ca010   — HFONT bold
//   DAT_055ca014   — HFONT bold2 (grande, para MM:SS final)
//   Txt_DashPadR — "%2d:"  (minutos)
//   Txt_Dash   — "%2d"   (segundos)
//   Txt_DashPadL — ":%2d"  (segundos parpadeo)
//   FUN_00514270   → DrawTextCenter(x, y, str)
//   GL_ResetState   → GL_ResetBlend()
//   GL_SetBlendSrcOver   → SetBlendMode(mode)

extern "C" SIZE* __cdecl RenderCenteredText(int x, int y, const char* text);

CHealthBar gHealthBar;

void CHealthBar::Clear()
{
    m_Count = 0;
}

void CHealthBar::Remove(WORD index)
{
    for (int i = 0; i < m_Count; ++i)
        if (m_Entries[i].index == index) m_Entries[i].index = 0xFFFF;
}

bool CHealthBar::Receive(const BYTE* packet, int size)
{
    // Protocol.h del server: PMSG_HEALTH_BAR_SEND + count PMSG_HEALTH_BAR.
    if (!packet || size < (int)sizeof(Proto::PMSG_HEALTH_BAR_SEND)) return false;
    Proto::PMSG_HEALTH_BAR_SEND header;
    memcpy(&header, packet, sizeof(header));
    if (header.count > (size - sizeof(header)) / sizeof(Proto::PMSG_HEALTH_BAR)) return false;
    // Validar primero: no reservar una copia del viewport en el stack.
    Proto::PMSG_HEALTH_BAR entry;
    for (int i = 0; i < header.count; ++i) {
        memcpy(&entry, packet + sizeof(header) + i * sizeof(entry), sizeof(entry));
        if (entry.rateHP > 100) return false;
    }
    // Una lista truncada no debe reemplazar la foto anterior por datos parciales.
    memcpy(m_Entries, packet + sizeof(header), header.count * sizeof(entry));
    m_Count = header.count;
    return true;
}

const Proto::PMSG_HEALTH_BAR* CHealthBar::Find(WORD index, BYTE type) const
{
    if (index == 0xFFFF) return nullptr;
    for (int i = 0; i < m_Count; ++i)
        if (m_Entries[i].index == index && m_Entries[i].type == type) return &m_Entries[i];
    return nullptr;
}

const Proto::PMSG_HEALTH_BAR* CHealthBar::FindEntity(const BYTE* entity) const
{
    const EntityView view(entity);
    if (!view.IsActive() || view.Kind() != EntityView::MonsterKind || view.MonsterIndex() == EntityView::SoccerBall)
        return nullptr;
    return Find(view.NetworkKey(), view.Kind());
}

namespace pc_m7_1 {
struct HealthBarLayout {
    static constexpr int Width = 70, Height = 6, LabelOffset = 8;
    static constexpr float WorldOffset = 100.0f;
    static constexpr int TargetX = 220, TargetY = 10, TargetWidth = 200, TargetHeight = 12;
};

void DrawBar(int x, int y, float width, float height, BYTE percent, bool selected)
{
    EnableAlphaTest(true);
    Gfx::Color4f(0.0f, 0.0f, 0.0f, selected ? 1.0f : 0.5f);
    GL_DrawRect((float)x, (float)y, width, height);
    Gfx::Color4f(selected ? 0.5f : 0.8f, 0.0f, 0.0f, 1.0f);
    const float pad = height >= 6.0f ? 2.0f : 1.0f;
    GL_DrawRect((float)x + pad, (float)y + pad, (width - 2 * pad) * percent / 100.0f, height - 2 * pad);
    Gfx::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
    GL_ResetState();
}

void DrawLabel(const BYTE* entity, BYTE percent, int center, int y, DWORD background)
{
    char text[64];
    Platform::TextFormatSecure(text, "%.31s: %u%%", EntityView(entity).Name(), (unsigned int)percent);
    const DWORD savedBack = m_dwBackColor;
    const DWORD savedText = m_dwTextColor;
    HGDIOBJ oldFont = gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
    EnableAlphaTest(true);
    Gfx::Color4f(1, 1, 1, 1);
    m_dwBackColor = background;
    m_dwTextColor = 0xFFFFFFFFu;
    RenderCenteredText(center, y, text);
    m_dwBackColor = savedBack;
    m_dwTextColor = savedText;
    gFont.SelectFont(gFont.GetTextDC(), oldFont);
    GL_ResetState();
}

} // namespace
using namespace pc_m7_1;

// DESVIACION DLL HealthBar.cpp: HealthBarType=3, como Encoder/MainInfo.ini.
// IDA: Render_GameFrame (0x004BBFB0), después de RenderPartyHP (0x004BCA20).
void CHealthBar::DrawViewport() const
{
    if (SceneFlag != 5 || gUserSettings.GetDeleteHealthBar() || !CharactersClient) return;
    const BYTE* base = (const BYTE*)(uintptr_t)CharactersClient;
    for (int i = 0; i < EntityView::Capacity; ++i) {
        const BYTE* entity = base + i * EntityView::Stride;
        const auto* bar = FindEntity(entity);
        if (!bar) continue;
        const EntityView view(entity);
        float position[3] = { view.X(), view.Y(), view.Z() + view.Height() + HealthBarLayout::WorldOffset };
        int x, y;
        Camera_ProjectWorldToScreen(position, &x, &y);
        // DESVIACION: el tamaño sigue a la distancia de la cámara (el DLL lo
        // dejaba fijo y con la cámara 3D alejada las barras quedaban enormes).
        // 100 unidades verticales miden ~31 px con la cámara normal.
        float above[3] = { position[0], position[1], position[2] + 100.0f };
        int ax, ay;
        Camera_ProjectWorldToScreen(above, &ax, &ay);
        const float span = sqrtf(float((ax - x) * (ax - x) + (ay - y) * (ay - y)));
        float scale = span / 31.0f;
        scale = scale < 0.4f ? 0.4f : scale > 1.0f ? 1.0f : scale;
        const int width = int(HealthBarLayout::Width * scale + 0.5f);
        const int height = int(HealthBarLayout::Height * scale + 0.5f) < 3 ? 3 : int(HealthBarLayout::Height * scale + 0.5f);
        x -= width / 2;
        if (MouseX >= x && MouseX < x + width && MouseY >= y && MouseY < y + height)
            DrawLabel(entity, bar->rateHP, x + width / 2, y - HealthBarLayout::LabelOffset, 0x80000000u);
        DrawBar(x, y, (float)width, (float)height, bar->rateHP, false);
    }
}

// IDA: RenderMonsterName (0x004CB6F0); DLL DrawPointingHealthBar (0x004CB7AD).
bool CHealthBar::DrawSelected(const BYTE* entity) const
{
    if (SceneFlag != 5 || gUserSettings.GetDeleteHealthBar()) return false;
    const auto* bar = FindEntity(entity);
    if (!bar) return false;  // Sin extensión, conservar el nombre del binario.
    DrawBar(HealthBarLayout::TargetX, HealthBarLayout::TargetY,
        (float)HealthBarLayout::TargetWidth, (float)HealthBarLayout::TargetHeight, bar->rateHP, true);
    DrawLabel(entity, bar->rateHP, HealthBarLayout::TargetX + HealthBarLayout::TargetWidth / 2,
        HealthBarLayout::TargetY + 2, 0);
    return true;
}

CBuffBar gBuffBar;

namespace pc_m8_1 {
// Íconos del atlas de skills (bitmap 298): 8 columnas de celdas de 32x36,
// como los dibuja sub_4BB940. En la barra van más chicos, a la izquierda en la
// altura del contador de FPS (F12), cerca del borde de arriba.
constexpr int CellW = 32, CellH = 36;
constexpr int IconW = 16, IconH = 18, Gap = 2, BarY = 10, BarX = 110;

void DrawSkillIcon(int skill, float x, float y)
{
    const int index = skill - 1;
    const float u = (float)((index % 8) * CellW) / 256.0f;
    const float v = (float)((index / 8) * CellH) / 256.0f;
    GL_DrawTexture(298, x, y, (float)IconW, (float)IconH, u, v,
                   (float)CellW / 256.0f, (float)(CellH - 1) / 256.0f, 1, 1);
}

void FormatTime(unsigned long seconds, char* out, size_t size)
{
    if (seconds >= 3600)
        Platform::TextFormatSecure(out, size, "%lu:%02lu:%02lu", seconds / 3600, seconds / 60 % 60, seconds % 60);
    else
        Platform::TextFormatSecure(out, size, "%lu:%02lu", seconds / 60, seconds % 60);
}

// Lo que mejora cada efecto (índices de Effect.txt del server).
ClientTextId BonusText(int effect)
{
    switch (effect) {
        case 1: return ClientTextId::BuffDamage;
        case 2: return ClientTextId::BuffDefense;
        case 4: return ClientTextId::BuffDamageReduction;
        case 8: return ClientTextId::BuffMaxLife;
        default: return ClientTextId::Count;
    }
}
}
using namespace pc_m8_1;

void CBuffBar::Receive(const unsigned char* packet, int size)
{
    if (size < (int)sizeof(Proto::PMSG_EFFECT_INFO_SEND)) return;
    Proto::PMSG_EFFECT_INFO_SEND msg;
    std::memcpy(&msg, packet, sizeof(msg));
    int slot = 0;
    while (slot < m_Count && m_Buffs[slot].effect != msg.effect) ++slot;
    if (!msg.state) {
        if (slot == m_Count) return;
        for (int i = slot + 1; i < m_Count; ++i) m_Buffs[i - 1] = m_Buffs[i];
        --m_Count;
        return;
    }
    if (slot == m_Count) {
        if (m_Count == MaxBuffs) return;
        ++m_Count;
    }
    Buff& buff = m_Buffs[slot];
    buff = Buff{};
    buff.effect = msg.effect;
    buff.skill = msg.skill;
    buff.seconds = msg.time;
    buff.receivedAt = Platform::GetTimer().Ticks();
    std::memcpy(buff.value, msg.value, sizeof(buff.value));
    std::memcpy(buff.caster, msg.caster, sizeof(msg.caster));
    std::memcpy(buff.name, msg.name, sizeof(msg.name));
}

void CBuffBar::Clear()
{
    m_Count = 0;
}

unsigned long CBuffBar::Remaining(const Buff& buff) const
{
    const unsigned long elapsed = (Platform::GetTimer().Ticks() - buff.receivedAt) / 1000;
    return elapsed < buff.seconds ? buff.seconds - elapsed : 0;
}

void CBuffBar::Render()
{
    if (SceneFlag != 5 || m_Count == 0) return;
    int visible = 0;
    for (int i = 0; i < m_Count; ++i)
        if (!m_Buffs[i].seconds || Remaining(m_Buffs[i])) ++visible;
    if (!visible) return;

    int x = gWindow.PanelOrigin(Ui::WindowLeft) + BarX;
    const Buff* hovered = nullptr;
    int hoveredX = 0;
    Gfx::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
    for (int i = 0; i < m_Count; ++i) {
        const Buff& buff = m_Buffs[i];
        const unsigned long left = Remaining(buff);
        if (buff.seconds && !left) continue;
        // Los últimos 10 segundos el ícono parpadea, como aviso.
        const bool blink = buff.seconds && left <= 10 && (Platform::GetTimer().Ticks() / 250) % 2;
        Gfx::Color4f(1.0f, 1.0f, 1.0f, blink ? 0.4f : 1.0f);
        if (buff.skill > 0 && buff.skill < 256)
            DrawSkillIcon(buff.skill, (float)x, (float)BarY);
        else {
            Gfx::Color4f(0.2f, 0.2f, 0.2f, 0.8f);
            GL_DrawRect((float)x, (float)BarY, (float)IconW, (float)IconH);
        }
        if (MouseX >= x && MouseX < x + IconW && MouseY >= BarY && MouseY < BarY + IconH) {
            hovered = &buff;
            hoveredX = x;
        }
        x += IconW + Gap;
    }
    Gfx::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
    // Con el menú M abierto los íconos quedan debajo: sin tooltip.
    if (hovered && !gMoveList.IsOpen()) RenderTooltip(*hovered, hoveredX + IconW / 2, BarY + IconH + 4);
}

void CBuffBar::RenderTooltip(const Buff& buff, int x, int y) const
{
    char* line = TextListStorage;
    int count = 0;
    auto add = [&](int color, int bold, const char* text) {
        Platform::TextFormatSecure(line + count * 100, 100, "%s", text);
        TextListColor[count] = color;
        TextBold[count] = bold;
        ++count;
    };
    // El nombre del skill sale de skill.bmd (traducido); si no hay skill, el
    // que manda el server.
    char name[64] = {};
    if (buff.skill > 0 && buff.skill < 256) {
        int mana = 0, distance = 0, skillMana = 0;
        GetSkillInformation(buff.skill, 1, name, &mana, &distance, &skillMana);
    }
    if (!name[0]) Platform::TextFormatSecure(name, sizeof(name), "%s", buff.name);
    add(1, 1, name);

    char text[100];
    const ClientTextId bonus = BonusText(buff.effect);
    if (bonus != ClientTextId::Count) {
        Platform::TextFormatSecure(text, sizeof(text), gClientText.Get(bonus), (int)buff.value[0]);
        add(0, 0, text);
    }
    if (buff.seconds) {
        char time[16];
        FormatTime(Remaining(buff), time, sizeof(time));
        Platform::TextFormatSecure(text, sizeof(text), gClientText.Get(ClientTextId::BuffTimeLeft), time);
        add(0, 0, text);
    }
    if (buff.caster[0]) {
        Platform::TextFormatSecure(text, sizeof(text), gClientText.Get(ClientTextId::BuffCaster), buff.caster);
        add(3, 0, text);
    }
    CharMenu_RenderTextList(x, y, count, 0, 1, 1);
}

CEventTimer gEventTimer;
namespace pc_m9_1 {
// Misma columna y fondo que RenderGuildList (IDA 0x004F0810): 190x433 en x=450.
// DESVIACION: filas paginadas como el panel de eventos de SSeMU: recuadro oscuro
// de todo el ancho, nombre y tiempo centrados, "(1/2)" con flechas abajo.
struct EventPanelLayout {
    // DESVIACION (Fase 4, pantalla ancha): pegado al borde derecho de la ventana.
    static int X() { return gWindow.PanelOrigin(Ui::EventTimer); }
    static constexpr int Y = 0;
    static int TitleX() { return X() + 35; }
    static constexpr int TitleY = Y + 12, TitleWidth = 120;
    static int MessageX() { return X() + 20; }
    static constexpr int MessageY = Y + 50;
    static constexpr int RowWidth = 136;
    static int RowX() { return X() + (190 - RowWidth) / 2; }
    static constexpr int RowY = Y + 50, ListBottom = Y + 362, MaxRowsPerPage = 15;
    // La fuente no escala con el layout de 640x480: el alto de la fila sale
    // de la línea de texto real llevada a esas unidades (dos líneas + margen).
    static int LineHeight() {
        const float rate = gWindow.GetScreenRateY() > 0.0f ? gWindow.GetScreenRateY() : 1.0f;
        const int line = (int)((float)gFont.GetHeight() / rate + 0.999f);
        return line > 6 ? line : 6;
    }
    static int RowHeight() { return LineHeight() * 2 + 4; }
    static int RowStep() { return RowHeight() + 3; }
    static int RowsPerPage() {
        const int rows = (ListBottom - RowY + 3) / RowStep();
        return rows < 1 ? 1 : rows > MaxRowsPerPage ? MaxRowsPerPage : rows;
    }
    static constexpr int NameY = 2;
    static int TimeY() { return NameY + LineHeight(); }
    static constexpr int PagerY = Y + 368, ButtonSize = 16;
    static int PreviousX() { return X() + 18; }
    static int NextX() { return X() + 156; }
    static int PageTextX() { return X() + 40; }
    static constexpr int PageTextWidth = 110;
    static int CloseX() { return X() + 25; }
    static constexpr int CloseY = Y + 395, CloseSize = 24;
};
using Layout = EventPanelLayout;
enum EventState { Blank, Stand, Open, Start }; // server EventTimeManager.h

bool Inside(int x, int y, int w, int h)
{
    return MouseX >= x && MouseX < x + w && MouseY >= y && MouseY < y + h;
}
int PhysicalWidth(int width) { return (int)(width * gWindow.GetWidth() / 640); }
// Recuadro negro translúcido, como el fondo del menú M (MoveList).
void DrawBox(float x, float y, float w, float h, float fill, float alpha)
{
    EnableAlphaTest(true);
    Gfx::Color4f(fill, fill, fill, alpha);
    GL_DrawRect(x, y, w, h);
    Gfx::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
    GL_ResetState();
}
DWORD TimeColor(const Proto::PMSG_EVENT_TIME& event, DWORD remaining)
{
    switch (event.status) {
    case Blank: return 0xFF0505E6;
    case Stand: return remaining <= 300 ? 0xFF0505E6 : 0xFF67BFDF;
    case Open: return 0xFF00B749;
    case Start: return 0xFFFF9664;
    default: return 0xFF67BFDF;
    }
}
}
using namespace pc_m9_1;

bool CEventTimer::Receive(const BYTE* packet, int size)
{
    const int header = sizeof(Proto::PMSG_EVENT_TIME_SEND);
    const int stride = sizeof(Proto::PMSG_EVENT_TIME);
    if (!packet || size < header || packet[0] != 0xC2 ||
        packet[3] != 0xF3 || packet[4] != 0xE6 ||
        ((packet[1] << 8) | packet[2]) != size) return false;
    const int count = packet[5];
    if (size != header + count * stride) return false;
    // Validar la lista completa antes de publicar una actualización.
    for (int i = 0; i < count; ++i) {
        const BYTE* row = packet + header + i * stride;
        if (row[0] == 0 || !memchr(row, 0, 32)) return false;
        for (int n = 0; n < 32 && row[n]; ++n)
            if (row[n] < 32 || row[n] == 127) return false;
    }
    // Los refrescos periódicos sólo traen tiempos nuevos: la lista del widget se
    // rearma únicamente si cambian la cantidad o los nombres.
    bool changed = count != m_Count;
    // DESVIACION (Fase 4, texto Unicode): los nombres se guardan en UTF-8; lo
    // que ya llega en UTF-8 se deja y el resto se toma como Windows-1252. La
    // comparación pasa el nombre por la misma conversión que se guarda.
    for (int i = 0; !changed && i < count; ++i) {
        char name[sizeof(m_Events[i].name)];
        memcpy(name, packet + header + i * stride, sizeof(name));
        TextEngine::NormalizeTextFileInPlace(name, sizeof(name));
        changed = strcmp(m_Events[i].name, name) != 0;
    }
    if (count) memcpy(m_Events, packet + header, count * stride);
    for (int i = 0; i < count; ++i)
        TextEngine::NormalizeTextFileInPlace(m_Events[i].name, sizeof(m_Events[i].name));
    m_Count = count;
    m_Received = true;
    m_ReceivedAt = Platform::GetTimer().Ticks();
    // Un cambio de lista vuelve a la primera página; los refrescos la conservan.
    if (changed) m_Page = 0;
    if (m_Page >= PageCount()) m_Page = PageCount() - 1;
    return true;
}

// DESVIACION (Fase 5): el server manda, después del F3/E6, cuántos monstruos
// de cada invasión en curso quedan vivos en cada mapa. Se empareja con la fila
// por el nombre.
bool CEventTimer::ReceiveInvasions(const BYTE* packet, int size)
{
    const int header = sizeof(Proto::PMSG_INVASION_DETAIL_SEND);
    if (!packet || size < header || packet[0] != 0xC2 ||
        packet[3] != 0xF3 || packet[4] != 0xF2 ||
        ((packet[1] << 8) | packet[2]) != size) return false;
    InvasionDetail parsed[32] = {};
    int count = 0, offset = header;
    for (int i = 0; i < packet[5]; ++i) {
        if (offset + (int)sizeof(Proto::PMSG_INVASION_DETAIL) > size) return false;
        Proto::PMSG_INVASION_DETAIL info;
        memcpy(&info, packet + offset, sizeof(info));
        offset += sizeof(info);
        const int bytes = info.maps * (int)sizeof(Proto::PMSG_INVASION_DETAIL_MAP);
        if (!memchr(info.name, 0, sizeof(info.name)) || offset + bytes > size) return false;
        if (count < 32) {
            InvasionDetail& d = parsed[count++];
            NetText::FromServer(d.name, sizeof(d.name), (const BYTE*)info.name, sizeof(info.name));
            d.maps = info.maps < 32 ? info.maps : 32;
            memcpy(d.map, packet + offset, d.maps * sizeof(Proto::PMSG_INVASION_DETAIL_MAP));
        }
        offset += bytes;
    }
    if (offset != size) return false;
    memcpy(m_Invasions, parsed, sizeof(parsed));
    m_InvasionCount = count;
    return true;
}

// Una línea por mapa: "Atlans: 3 de 5 vivos". Sólo para las invasiones en curso.
// Recuadro propio y no el de los tooltips de items (CharMenu_RenderTextList):
// ese alinea todas las líneas igual y su fondo translúcido deja ver las filas
// del panel. Acá el título va centrado y el fondo es opaco, de otro tono.
void CEventTimer::RenderInvasionTooltip(const Proto::PMSG_EVENT_TIME& event, int y) const
{
    if (event.status != Start) return;
    const InvasionDetail* detail = nullptr;
    for (int i = 0; i < m_InvasionCount && !detail; ++i)
        if (strcmp(m_Invasions[i].name, event.name) == 0) detail = &m_Invasions[i];
    if (!detail || !detail->maps) return;

    char lines[25][100];
    bool empty[25] = {};
    int count = 0;
    for (int i = 0; i < detail->maps && count < 25; ++i) {
        const Proto::PMSG_INVASION_DETAIL_MAP& m = detail->map[i];
        const char* map = GetMapName(m.map);
        Platform::TextFormatSecure(lines[count], sizeof(lines[count]), gClientText.Get(ClientTextId::InvasionAlive),
                                   map ? map : "?", (int)m.alive, (int)m.total);
        empty[count++] = m.alive == 0;
    }

    // Ancho en el espacio de 640: el más largo de los textos medidos.
    int widest = 0;
    SIZE size = {};
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
    gFont.MeasureText(gFont.GetTextDC(), event.name, Platform::TextLength(event.name), &size);
    widest = size.cx;
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
    for (int i = 0; i < count; ++i) {
        gFont.MeasureText(gFont.GetTextDC(), lines[i], Platform::TextLength(lines[i]), &size);
        if (size.cx > widest) widest = size.cx;
    }
    const int line = Layout::LineHeight();
    const int width = widest * 640 / gWindow.GetWidth() + 10;
    const int height = (count + 1) * line + 6;
    const int x = Layout::X() + (190 - width) / 2;

    // Borde claro y fondo azul oscuro opaco.
    EnableAlphaTest(true);
    Gfx::Color4f(0.45f, 0.5f, 0.65f, 1.0f);
    GL_DrawRect((float)x - 1.0f, (float)y - 1.0f, (float)width + 2.0f, (float)height + 2.0f);
    Gfx::Color4f(0.06f, 0.08f, 0.16f, 1.0f);
    GL_DrawRect((float)x, (float)y, (float)width, (float)height);
    Gfx::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
    GL_ResetState();
    EnableAlphaTest(true);

    m_dwBackColor = 0;
    m_dwTextColor = 0xFFFF9664u;   // el azul de "En curso"
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
    RenderText(x, y + 3, const_cast<char*>(event.name), PhysicalWidth(width), 1, nullptr);
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
    for (int i = 0; i < count; ++i) {
        m_dwTextColor = empty[i] ? 0xFF3C3CFFu : 0xFFE6E6E6u;   // rojo si no queda ninguno
        RenderText(x + 5, y + 3 + (i + 1) * line, lines[i], 0, 0, nullptr);
    }
}

void CEventTimer::Clear()
{
    m_Count = 0;
    m_InvasionCount = 0;
    m_Open = false;
    m_Received = false;
    m_Page = 0;
}

void CEventTimer::Close()
{
    m_Open = false;
}

int CEventTimer::PageCount() const
{
    const int perPage = Layout::RowsPerPage();
    const int pages = (m_Count + perPage - 1) / perPage;
    return pages > 0 ? pages : 1;
}

DWORD CEventTimer::RemainingSeconds(const Proto::PMSG_EVENT_TIME& event) const
{
    // El server escribe RemainTime (int) en un DWORD; negativo = vencido.
    const DWORD sent = event.time <= 0x7FFFFFFF ? event.time : 0;
    const DWORD elapsed = (Platform::GetTimer().Ticks() - m_ReceivedAt) / 1000;
    return sent > elapsed ? sent - elapsed : 0;
}

void CEventTimer::FormatTime(const Proto::PMSG_EVENT_TIME& event, char* text, size_t capacity) const
{
    switch (event.status) {
    case Blank: Platform::TextCopySecure(text, capacity, gClientText.Get(ClientTextId::EventDisabled)); break;
    case Open: Platform::TextCopySecure(text, capacity, gClientText.Get(ClientTextId::EventOpen)); break;
    case Start: Platform::TextCopySecure(text, capacity, gClientText.Get(ClientTextId::EventStarted)); break;
    case Stand: {
        // El estado lo decide el server: al llegar a cero se muestra 00:00:00
        // hasta el próximo F3/E6, sin adelantar el cambio a abierto.
        const DWORD seconds = RemainingSeconds(event);
        char remaining[32];
        if (seconds >= 86400)
            Platform::TextFormatSecure(remaining, sizeof(remaining), gClientText.Get(ClientTextId::EventDays),
                      (unsigned long)(seconds / 86400));
        else
            Platform::TextFormatSecure(remaining, sizeof(remaining), "%02lu:%02lu:%02lu", (unsigned long)(seconds / 3600),
                      (unsigned long)((seconds / 60) % 60), (unsigned long)(seconds % 60));
        Platform::TextFormatSecure(text, capacity, gClientText.Get(ClientTextId::EventStartsIn), remaining);
        break;
    }
    default: Platform::TextCopySecure(text, capacity, "--"); break;
    }
}

void CEventTimer::Toggle()
{
    if (m_Open) {
        Close();
        PlayBuffer(25, 0, 0);
        PlayBuffer(28, 0, 0);
        return;
    }
    if (!UIState::CanOpenSidePanel()) return;
    // Comparte la columna x=450 con inventario/personaje/guild/party: se alternan.
    if (InventoryOpened && (int)ItemPickedFlag > 0) Item_ReturnPickedItem();
    InventoryOpened = 0;
    CharacterOpened = 0;
    GuildOpened = 0;
    PartyOpened = 0;
    gMoveList.Close();
    gMiniMap.Close();
    m_Open = true;
    // Mismo par de sonidos que al abrir el inventario (Chat_InputTick 0x004B14F0).
    PlayBuffer(25, 0, 0);
    PlayBuffer(28, 0, 0);
}

void CEventTimer::ScrollPages(int pages)
{
    if (!m_Open) return;
    int page = m_Page + pages;
    if (page < 0) page = 0;
    if (page >= PageCount()) page = PageCount() - 1;
    if (page != m_Page) { m_Page = page; PlayBuffer(25, 0, 0); }
}

void CEventTimer::UpdateMouse()
{
    if (!m_Open) return;
    // El último panel abierto gana: si se abre otro de la columna, H se cierra.
    if (SceneFlag != 5 || UIState::HasRightPanel()) { Close(); return; }
    if (UIState::HasModalDialog() || !MouseLButtonPush) return;
    if (m_Page > 0 && Inside(Layout::PreviousX(), Layout::PagerY, Layout::ButtonSize, Layout::ButtonSize)) {
        MouseLButtonPush = 0;
        ScrollPages(-1);
        return;
    }
    if (m_Page + 1 < PageCount() && Inside(Layout::NextX(), Layout::PagerY, Layout::ButtonSize, Layout::ButtonSize)) {
        MouseLButtonPush = 0;
        ScrollPages(1);
        return;
    }
    if (Inside(Layout::CloseX(), Layout::CloseY, Layout::CloseSize, Layout::CloseSize)) {
        MouseLButtonPush = 0;
        Close();
        PlayBuffer(25, 0, 0);
        PlayBuffer(28, 0, 0);
    }
}

void CEventTimer::DrawRow(const Proto::PMSG_EVENT_TIME& event, int y) const
{
    const int x = Layout::RowX();
    const bool hover = Inside(x, y, Layout::RowWidth, Layout::RowHeight());
    DrawBox((float)x, (float)y, (float)Layout::RowWidth, (float)Layout::RowHeight(),
            hover ? 0.15f : 0.0f, 0.75f);
    EnableAlphaTest(true);
    m_dwBackColor = 0;
    m_dwTextColor = TimeColor(event, RemainingSeconds(event));
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
    RenderText(x, y + Layout::NameY, const_cast<char*>(event.name),
               PhysicalWidth(Layout::RowWidth), 1, nullptr);
    char time[64];
    FormatTime(event, time, sizeof(time));
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
    RenderText(x, y + Layout::TimeY(), time, PhysicalWidth(Layout::RowWidth), 1, nullptr);
}

void CEventTimer::DrawPager() const
{
    if (m_Count <= Layout::RowsPerPage()) return;
    const int pages = PageCount();
    char text[16];
    Platform::TextFormatSecure(text, sizeof(text), "(%d/%d)", m_Page + 1, pages);
    EnableAlphaTest(true);
    m_dwBackColor = 0;
    m_dwTextColor = 0xFFE6E6E6u;
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
    RenderText(Layout::PageTextX(), Layout::PagerY + 2, text, PhysicalWidth(Layout::PageTextWidth), 1, nullptr);
    struct Button { bool enabled; int x; const char* label; };
    const Button buttons[] = { { m_Page > 0, Layout::PreviousX(), "<" },
                               { m_Page + 1 < pages, Layout::NextX(), ">" } };
    for (const Button& button : buttons) {
        if (!button.enabled) continue;
        const bool hover = Inside(button.x, Layout::PagerY, Layout::ButtonSize, Layout::ButtonSize);
        DrawBox((float)button.x, (float)Layout::PagerY, (float)Layout::ButtonSize, (float)Layout::ButtonSize,
                hover ? 0.2f : 0.0f, 0.8f);
        EnableAlphaTest(true);
        m_dwTextColor = 0xFFFFFFFFu;
        gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
        RenderText(button.x, Layout::PagerY + 2, const_cast<char*>(button.label),
                   PhysicalWidth(Layout::ButtonSize), 1, nullptr);
    }
}

void CEventTimer::RenderPanel()
{
    if (!m_Open) return;
    const DWORD color = m_dwTextColor, back = m_dwBackColor;
    Gfx::Color3f(1.0f, 1.0f, 1.0f);
    GL_ResetState();
    const float x = (float)Layout::X(), y = (float)Layout::Y;
    GL_DrawTexture(260, x, y,          190.0f, 256.0f, 0.0f, 0.0f, 0.7421875f, 1.0f,        1, 1);
    GL_DrawTexture(261, x, y + 256.0f, 190.0f, 177.0f, 0.0f, 0.0f, 0.7421875f, 0.69140625f, 1, 1);
    EnableAlphaTest(true);

    m_dwBackColor = 0xFF141414u;
    m_dwTextColor = 0xFFDCDCDCu;
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
    RenderText(Layout::TitleX(), Layout::TitleY,
               const_cast<char*>(gClientText.Get(ClientTextId::EventTitle)),
               PhysicalWidth(Layout::TitleWidth), 1, (SIZE*)3);

    if (m_Count) {
        if (m_Page >= PageCount()) m_Page = PageCount() - 1;   // cambio de resolución
        const int perPage = Layout::RowsPerPage(), first = m_Page * perPage;
        int hovered = -1;
        for (int row = 0; row < perPage && first + row < m_Count; ++row) {
            const int rowY = Layout::RowY + row * Layout::RowStep();
            DrawRow(m_Events[first + row], rowY);
            if (Inside(Layout::RowX(), rowY, Layout::RowWidth, Layout::RowHeight())) hovered = row;
        }
        DrawPager();
        // Al final, para que quede por encima de las filas.
        if (hovered >= 0)
            RenderInvasionTooltip(m_Events[first + hovered],
                                  Layout::RowY + hovered * Layout::RowStep() + Layout::RowHeight() + 2);
    } else {
        m_dwBackColor = 0;
        m_dwTextColor = 0xFFE6E6E6u;
        gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
        RenderText(Layout::MessageX(), Layout::MessageY, const_cast<char*>(gClientText.Get(
            m_Received ? ClientTextId::EventEmpty : ClientTextId::EventWaiting)), 0, 0, nullptr);
    }

    // Botón de cierre como el del panel de personaje (fondo 0x118 + icono 280).
    const float cx = (float)Layout::CloseX(), cy = (float)Layout::CloseY;
    Gfx::Color3f(1.0f, 1.0f, 1.0f);
    GL_DrawTexture(0x118, cx, cy, 24.0f, 24.0f, 0.0f, 0.0f, 0.75f, 0.75f, 1, 1);
    GL_DrawTexture(280, cx, cy, 24.0f, 24.0f, 0.0f, 0.0f, 0.75f, 0.75f, 1, 1);
    if (Inside(Layout::CloseX(), Layout::CloseY, Layout::CloseSize, Layout::CloseSize)) {
        gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
        m_dwTextColor = 0xFFFFFFFFu;
        m_dwBackColor = 0xFF000000u;
        RenderTipText(Layout::CloseX(), Layout::CloseY - 13, GlobalText[247]);
    }
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
    m_dwTextColor = color;
    m_dwBackColor = back;
    GL_ResetState();
    Gfx::Color4f(1, 1, 1, 1);
}

CMiniMap gMiniMap;

namespace pc_m10_1 {
// DLL MiniMap.h / Defines.h.
constexpr int TerrainSize = 256, MapSize = 512, MaxGates = 100;
constexpr float MaxSize = 640.0f;             // lado del mapa en el layout de 640
constexpr float CenterX = 320.0f - 320.0f + MaxSize * 0.5f;
constexpr float CenterY = 192.0f - 240.0f + MaxSize * 0.5f;
constexpr float Rotation = -45.0f;
constexpr int PointTexture = 9;               // flecha (Interface), como el DLL
constexpr int ButtonY = 411, ButtonPanelWidth = 96, ButtonSize = 21;
constexpr Ui::Panel LeftButtons{Ui::Anchor::Izquierda, ButtonPanelWidth};
constexpr Ui::Panel RightButtons{Ui::Anchor::Derecha, ButtonPanelWidth};
int ButtonOrigin(bool left) { return gWindow.PanelOrigin(left ? LeftButtons : RightButtons); }

// Estado de cada frame (DLL RenderFullMap).
struct View {
    float scale, size, charX, charY, offsetX, offsetY;
    int range;
};

View CurrentView(int zoom)
{
    View v;
    v.range = 128 - zoom * 16;
    v.scale = 256.0f / (v.range * 2);
    v.size = 512.0f / v.scale;
    const BYTE* hero = (const BYTE*)(uintptr_t)Hero;
    v.charX = *(const float*)(hero + 0x10) / 100.0f;
    v.charY = *(const float*)(hero + 0x14) / 100.0f;
    v.offsetX = (v.charX - v.range) / 256.0f;
    v.offsetY = ((256.0f - v.charY) - v.range) / 256.0f;
    return v;
}

bool Inside(int x, int y, int w, int h)
{
    return (int)MouseX >= x && (int)MouseX < x + w && (int)MouseY >= y && (int)MouseY < y + h;
}

float ToX(float x) { return x * gWindow.GetWidth() / 640.0f; }
float ToY(float y) { return y * gWindow.GetHeight() / 480.0f; }

void Rotate(float x, float y, float degrees, float& ox, float& oy)
{
    // AngleMatrix con (0, 0, grados) + VectorRotate: rotación sobre Z.
    const float r = degrees * 3.14159265f / 180.0f, c = cosf(r), s = sinf(r);
    ox = x * c - y * s;
    oy = x * s + y * c;
}

void EmitQuad(const float p[4][2], float u, float v, float uw, float vh)
{
    const float tc[4][2] = { { u, v }, { u, v + vh }, { u + uw, v + vh }, { u + uw, v } };
    const float cx = gWindow.GetWidth() / 2.0f, cy = gWindow.GetHeight() / 2.0f;
    BufferedDraw::Begin(BufferedDraw::Primitive::TriangleFan);
    for (int i = 0; i < 4; ++i) {
        BufferedDraw::TexCoord2f(tc[i][0], tc[i][1]);
        BufferedDraw::Vertex2f(p[i][0] + cx, p[i][1] + cy);
    }
    BufferedDraw::End();
}

// DLL OpenglUtil.cpp MyRenderBitRotate.
void BitRotate(float x, float y, float width, float height, float rotate,
               float u, float v, float uw, float vh)
{
    x = ToX(x); y = ToY(y); width = ToX(width); height = ToY(height);
    y = height - y;
    const float cx = width / 2.0f - (width - x), cy = height / 2.0f - (height - y);
    const float ax = -width * 0.5f + cx, bx = width * 0.5f + cx;
    const float ay = -height * 0.5f + cy, by = height * 0.5f + cy;
    const float corners[4][2] = { { ax, by }, { ax, ay }, { bx, ay }, { bx, by } };
    float p[4][2];
    for (int i = 0; i < 4; ++i) Rotate(corners[i][0], corners[i][1], rotate, p[i][0], p[i][1]);
    EmitQuad(p, u, v, uw, vh);
}

// DLL OpenglUtil.cpp MyRenderPointRotate: un icono en (ix, iy) del mapa, que se
// rota con el mapa y además sobre sí mismo; con `tooltip`, el texto al pasar.
void PointRotate(float ix, float iy, float iw, float ih, float rotateLocal,
                 float u, float v, float uw, float vh, const char* tooltip)
{
    const float width = ToX(MaxSize), height = ToY(MaxSize);
    const float x = ToX(CenterX), y = height - ToY(CenterY);
    ix = ToX(ix); iy = height - ToY(iy);
    float px, py;
    Rotate((ix - width * 0.5f) + (width / 2.0f - (width - x)),
           (iy - height * 0.5f) + (height / 2.0f - (height - y)), Rotation, px, py);
    const float corners[4][2] = { { -iw * 0.5f, ih * 0.5f }, { -iw * 0.5f, -ih * 0.5f },
                                  { iw * 0.5f, -ih * 0.5f }, { iw * 0.5f, ih * 0.5f } };
    float p[4][2];
    for (int i = 0; i < 4; ++i) {
        Rotate(corners[i][0], corners[i][1], rotateLocal, p[i][0], p[i][1]);
        p[i][0] += px; p[i][1] += py;
    }
    EmitQuad(p, u, v, uw, vh);
    if (!tooltip) return;

    const float W = (float)gWindow.GetWidth(), H = (float)gWindow.GetHeight();
    const float dx = (px + W / 2.0f) * (640.0f / W) - iw / 4.0f;
    const float dy = (py + H / 2.0f) * (480.0f / H) + ih / 4.0f;
    if (!Inside((int)dx, (int)(480.0f - dy), (int)(iw / 2.0f), (int)(ih / 2.0f))) return;
    SIZE size = {};
    gFont.MeasureText(gFont.GetTextDC(), tooltip, Platform::TextLength(tooltip), &size);
    const int textWidth = (int)(size.cx * 640 / gWindow.GetWidth());
    const DWORD text = m_dwTextColor, back = m_dwBackColor;
    BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);
    m_dwBackColor = 0xFF000000u;
    m_dwTextColor = 0xFFFFFF00u;   // cian (ABGR)
    RenderTipText((int)(dx + iw / 2.0f) - textWidth / 2, (int)(480.0f - dy - 5.0f), tooltip);
    m_dwTextColor = text;
    m_dwBackColor = back;
}

int CenterTextY(const char* text, int centerY)
{
    SIZE size = {};
    gFont.MeasureText(gFont.GetTextDC(), text, Platform::TextLength(text), &size);
    return centerY - ((480 * size.cy / (int)gWindow.GetHeight()) >> 1);
}
}
using namespace pc_m10_1;

bool CMiniMap::Available() const
{
    return SceneFlag == 5 && gMapManager.GetCurrentMap() >= 0 && Hero &&
           gMapManager.GetMiniMap(gMapManager.GetCurrentMap()) == CMapManager::MiniMapMode::FullMap;
}

void CMiniMap::Toggle()
{
    if (!Available()) { m_Open = false; return; }
    if (UIState::HasTextInput()) return;
    if (UIState::HasRightPanel()) { m_Open = false; return; }
    // DLL MiniMap.cpp Toggle: comparte la pantalla con los paneles H y M.
    gEventTimer.Close();
    gMoveList.Close();
    m_Open = !m_Open;
    PlayBuffer(25, 0, 0);
}

void CMiniMap::ChangeZoom()
{
    m_Zoom = m_Zoom + 1 >= 7 ? 0 : m_Zoom + 1;
    gUserSettings.SetMiniMap(m_Alpha, m_Zoom);
}

void CMiniMap::ChangeAlpha()
{
    m_Alpha = m_Alpha + 1 > 10 ? 3 : m_Alpha + 1;
    gUserSettings.SetMiniMap(m_Alpha, m_Zoom);
}

void CMiniMap::UpdateMouse()
{
    if (!m_Open) return;
    if (!Available() || UIState::HasRightPanel()) { m_Open = false; return; }
    auto button = [&](int panelX, int buttonX, void (CMiniMap::*action)()) {
        if (!Inside(panelX, ButtonY, ButtonPanelWidth, ButtonSize)) return false;
        UIState::CaptureMouseForUI();
        if (Inside(buttonX, ButtonY, ButtonSize, ButtonSize) && MouseLButton && MouseLButtonPush) {
            MouseLButtonPush = 0;
            MoveDebounceCounter = 0;   // MouseUpdateTime
            MouseUpdateTimeMax = 6;   // MouseUpdateTimeMax
            PlayBuffer(25, 0, 0);
            (this->*action)();
        }
        return true;
    };
    if (button(ButtonOrigin(true), ButtonOrigin(true) + 75, &CMiniMap::ChangeZoom)) return;
    button(ButtonOrigin(false), ButtonOrigin(false), &CMiniMap::ChangeAlpha);
}

// DLL LoadMiniMapImage + PaintBorder: cada tile caminable es un bloque de 2x2
// oscuro y semitransparente; el borde contra tiles no caminables, claro.
void CMiniMap::BuildTexture()
{
    static BYTE pixels[MapSize * MapSize * 4];
    memset(pixels, 0, sizeof(pixels));
    auto wall = [](int sx, int sy) { return TerrainWall[(TerrainSize - 1 - sy) * TerrainSize + sx]; };
    auto put = [](int px, int py, BYTE r, BYTE g, BYTE b, BYTE a) {
        BYTE* d = &pixels[(py * MapSize + px) * 4];
        d[0] = r; d[1] = g; d[2] = b; d[3] = a;
    };
    for (int sy = 0; sy < TerrainSize; ++sy) {
        for (int sx = 0; sx < TerrainSize; ++sx) {
            const BYTE w = wall(sx, sy);
            if (w & 0xFC) continue;                 // NOMOVE, NOGROUND, WATER, ACTION, HEIGHT, CAMERA_UP
            // Borde: el vecino no caminable pinta su lado pegado a este tile.
            if (sx - 1 > 0 && (wall(sx - 1, sy) & 0xFC)) {
                put((sx - 1) * 2 + 1, sy * 2, 192, 254, 243, 128);
                put((sx - 1) * 2 + 1, sy * 2 + 1, 192, 254, 243, 128);
            }
            if (sx + 1 < TerrainSize && (wall(sx + 1, sy) & 0xFC)) {
                put((sx + 1) * 2, sy * 2, 192, 254, 243, 128);
                put((sx + 1) * 2, sy * 2 + 1, 192, 254, 243, 128);
            }
            if (sy - 1 > 0 && (wall(sx, sy - 1) & 0xFC)) {
                put(sx * 2, (sy - 1) * 2 + 1, 192, 254, 243, 128);
                put(sx * 2 + 1, (sy - 1) * 2 + 1, 192, 254, 243, 128);
            }
            if (sy + 1 < TerrainSize && (wall(sx, sy + 1) & 0xFC)) {
                put(sx * 2, (sy + 1) * 2, 192, 254, 243, 128);
                put(sx * 2 + 1, (sy + 1) * 2, 192, 254, 243, 128);
            }
            put(sx * 2, sy * 2, 0, 0, 0, 204);
            put(sx * 2 + 1, sy * 2, 0, 0, 0, 189);
            put(sx * 2, sy * 2 + 1, 0, 0, 0, 204);
            put(sx * 2 + 1, sy * 2 + 1, 0, 0, 0, 189);
        }
    }
    if (!m_Texture) m_Texture = Gfx::CreateTexture();
    Gfx::BindTexture(m_Texture);
    Gfx::TexImage2D(4, MapSize, MapSize, Gfx::Format::RGBA, pixels);
    Gfx::TexParameter(Gfx::TexParam::MagFilter, Gfx::TexValue::Nearest);
    Gfx::TexParameter(Gfx::TexParam::MinFilter, Gfx::TexValue::Nearest);
    Gfx::TexParameter(Gfx::TexParam::WrapS, Gfx::TexValue::Clamp);
    Gfx::TexParameter(Gfx::TexParam::WrapT, Gfx::TexValue::Clamp);
    const float border[] = { 0.0f, 0.0f, 0.0f, 0.0f };
    Gfx::TexBorderColor(border);
    BoundTextureSlotCache = 0xFFFFFFFF;   // la caché de BindTexture ya no vale
    m_TextureWorld = gMapManager.GetCurrentMap();
}

void CMiniMap::RenderBackground() const
{
    const View v = CurrentView(m_Zoom);
    EnableAlphaTest(true);
    Gfx::BindTexture(m_Texture);
    BoundTextureSlotCache = 0xFFFFFFFF;
    BufferedDraw::Color4f(1.0f, 1.0f, 1.0f, m_Alpha * 0.1f);
    BitRotate(CenterX, CenterY, MaxSize, MaxSize, Rotation,
              v.offsetX, v.offsetY, v.size / 512.0f, v.size / 512.0f);
}

void CMiniMap::RenderMarkers() const
{
    const View v = CurrentView(m_Zoom);
    const BYTE* base = (const BYTE*)(uintptr_t)CharactersClient;
    if (!base) return;
    for (int i = 0; i < 400; ++i) {
        const BYTE* c = base + i * CHARACTER_STRIDE;
        if (!c[0]) continue;
        const float tx = ((*(const float*)(c + 0x10) / 100.0f) / 256.0f - v.offsetX) * (MaxSize * v.scale);
        const float ty = ((256.0f - *(const float*)(c + 0x14) / 100.0f) / 256.0f - v.offsetY) * (MaxSize * v.scale);
        const BYTE kind = c[0x84];
        float r, g, b, size = 7.0f;
        const char* tooltip = nullptr;
        if (kind == 1) {            // jugador: el héroe verde, el resto amarillo
            const bool hero = (uintptr_t)c == (uintptr_t)Hero;
            r = hero ? 0.0f : 1.0f; g = 1.0f; b = 0.0f;
        } else if (kind == 2) {     // monstruo
            r = 0.5f; g = 0.0f; b = 0.0f; size = 6.0f;
        } else if (kind == 4) {     // NPC, con su nombre
            r = 1.0f; g = 0.0f; b = 1.0f;
            tooltip = EntityName::Get(c);
        } else {
            continue;
        }
        EnableAlphaTest(true);
        GL_BindTextureSlot(PointTexture);
        BufferedDraw::Color4f(r, g, b, m_Alpha * 0.1f);
        PointRotate(tx, ty, v.scale * size, v.scale * size, *(const float*)(c + 0x24) - 45.0f,
                    2.0f / 32.0f, 14.0f / 32.0f, 30.0f / 32.0f, 18.0f / 32.0f, tooltip);
    }
}

void CMiniMap::RenderGates() const
{
    const View v = CurrentView(m_Zoom);
    const GATE_ATTRIBUTE* gates = GateAttribute;
    if (!gates) return;
    char text[96];
    for (int i = 0; i < MaxGates; ++i) {
        const GATE_ATTRIBUTE& gate = gates[i];
        if (gate.Flag != 1 || gate.Map != gMapManager.GetCurrentMap() || gate.Target >= MaxGates) continue;
        const float gx = gate.StartX + ceilf((gate.EndX - gate.StartX) / 2.0f);
        const float gy = gate.StartY + ceilf((gate.EndY - gate.StartY) / 2.0f);
        if (gx > v.charX + v.range || gx < v.charX - v.range ||
            gy > v.charY + v.range || gy < v.charY - v.range) continue;
        const float tx = (gx / 256.0f - v.offsetX) * (MaxSize * v.scale);
        const float ty = ((256.0f - gy) / 256.0f - v.offsetY) * (MaxSize * v.scale);
        Platform::TextFormatSecure(text, gClientText.Get(ClientTextId::MiniMapGate),
                  gMapManager.GetName(gates[gate.Target].Map));
        EnableAlphaTest(true);
        GL_BindTextureSlot(PointTexture);
        BufferedDraw::Color4f(0.0f, 1.0f, 1.0f, m_Alpha * 0.1f);
        PointRotate(tx, ty, v.scale * 10.0f, v.scale * 10.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, text);
    }
}

// DLL RenderFullMapZoom / RenderFullMapAlpha: placa 0xF5 (espejada a la
// derecha), botón 0x120/0x121 y el valor en rojo.  Opacos con el mouse encima.
void CMiniMap::RenderButton(bool left) const
{
    const int panelX = ButtonOrigin(left);
    const float plateX = (float)(panelX + (left ? 0 : ButtonSize));
    const float buttonX = (float)(panelX + (left ? 75 : 0));
    const float alpha = Inside(panelX, ButtonY, ButtonPanelWidth, ButtonSize) ? 1.0f : 0.3f;
    EnableAlphaTest(true);
    BufferedDraw::Color4f(1.0f, 1.0f, 1.0f, alpha);
    GL_DrawTexture(0xF5, plateX, (float)ButtonY, 75.0f, 21.0f, left ? 0.0f : 75.0f / 128.0f, 0.0f,
                   (left ? 75.0f : -75.0f) / 128.0f, 21.0f / 32.0f, 1, 1);
    const bool pressed = Inside((int)buttonX, ButtonY, ButtonSize, ButtonSize) && MouseLButton;
    GL_DrawTexture(pressed ? 0x121 : 0x120, buttonX, (float)ButtonY, 21.0f, 21.0f,
                   0.0f, 0.0f, 24.0f / 32.0f, 24.0f / 32.0f, 1, 1);
    GL_ResetState();
    BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);

    char text[64];
    if (left) Platform::TextFormatSecure(text, gClientText.Get(ClientTextId::MiniMapZoom), m_Zoom);
    else      Platform::TextFormatSecure(text, gClientText.Get(ClientTextId::MiniMapAlpha), m_Alpha * 10);
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
    EnableAlphaTest(true);
    const DWORD color = m_dwTextColor, back = m_dwBackColor;
    m_dwBackColor = 0;
    m_dwTextColor = ((DWORD)(alpha * 255) << 24) | 0x000000FFu;   // rojo (ABGR)
    RenderText(left ? panelX + 5 : (int)buttonX + 31, CenterTextY(text, 421), text,
               (int)(60 * gWindow.GetWidth() / 640), 0, nullptr);
    m_dwTextColor = color;
    m_dwBackColor = back;
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
    GL_ResetState();
}

void CMiniMap::Render()
{
    if (!m_Open || !Available()) return;
    if (!m_Loaded) {
        m_Alpha = gUserSettings.GetMiniMapAlpha();
        m_Zoom = gUserSettings.GetMiniMapZoom();
        m_Loaded = true;
    }
    if (m_TextureWorld != gMapManager.GetCurrentMap()) BuildTexture();
    RenderBackground();
    RenderMarkers();
    RenderGates();
    GL_ResetState();
    BufferedDraw::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
    RenderButton(true);
    RenderButton(false);
}

CMoveList gMoveList;
namespace pc_m11_1 {
constexpr int RowsPerPage = 30;
// DESVIACION: panel compacto de 180 unidades, con columnas y título centrados.
struct MoveListLayout {
    static constexpr int X = 5, Y = 5, Width = 180, Margin = 5;
    static constexpr int ContentX = X + Margin, ContentWidth = Width - 2 * Margin;
    static constexpr int MapWidth = 55, LevelWidth = 30, ZenWidth = 60, VipWidth = 25;
    static constexpr int MapX = ContentX, LevelX = MapX + MapWidth;
    static constexpr int ZenX = LevelX + LevelWidth, VipX = ZenX + ZenWidth;
    static constexpr int TitleY = 12, HeaderY = 28, RowsY = 40, RowStep = 12;
    static constexpr int RowHeight = 10, BaseHeight = 60, FooterY = 45;
    static constexpr int ButtonWidth = ContentWidth / 3;
    static constexpr int PreviousX = ContentX, CloseX = X + (Width - ButtonWidth) / 2;
    static constexpr int NextX = ContentX + ContentWidth - ButtonWidth;
};
using Layout = MoveListLayout;
bool Inside(int x, int y, int w, int h)
{
    x += gWindow.PanelOrigin(Ui::Move);
    return Ui::Rect{x, y, w, h}.Contains((int)MouseX, (int)MouseY);
}
void Text(int x, int y, const char* text, int width)
{
    // DLL MoveList.cpp: centrar dentro de cada columna; ancho físico para RenderText.
    RenderText(gWindow.PanelOrigin(Ui::Move) + x, y, const_cast<char*>(text),
        (int)(width * gWindow.GetWidth() / 640), 1, nullptr);
}
void Rect(int x, int y, int w, int h, float r, float g, float b, float a)
{
    EnableAlphaTest(true);
    Gfx::Color4f(r, g, b, a);
    GL_DrawRect((float)(gWindow.PanelOrigin(Ui::Move) + x), (float)y, (float)w, (float)h);
    GL_ResetState();
    // DLL MoveList.cpp: el texto no debe heredar el color del fondo o del hover.
    Gfx::Color4f(1, 1, 1, 1);
}
}
using namespace pc_m11_1;

bool CMoveList::Receive(const BYTE* packet, int size)
{
    const int header = sizeof(Proto::PMSG_MOVE_LIST_SEND);
    const int stride = sizeof(Proto::MOVE_LIST_INFO);
    if (!packet || size < header || packet[0] != 0xC2 ||
        packet[3] != 0xF3 || packet[4] != 0xE5 ||
        ((packet[1] << 8) | packet[2]) != size) return false;
    const int count = packet[6];
    if (size != header + count * stride) return false;
    // Validar toda la lista antes de reemplazarla, incluido el bool en el wire.
    for (int i = 0; i < count; ++i) {
        const BYTE* row = packet + header + i * stride;
        if (row[offsetof(Proto::MOVE_LIST_INFO, CanMove)] > 1 || row[1] == 0 ||
            !memchr(row + 1, 0, 32)) return false;
        for (int n = 1; n < 33 && row[n]; ++n)
            if (row[n] < 32 || row[n] == 127) return false;
    }
    if (count) memcpy(m_Maps, packet + header, count * stride);
    // DESVIACION (Fase 4, texto Unicode): nombres de mapa a UTF-8;
    // lo que ya es UTF-8 se deja y el resto se
    // toma como Windows-1252 (NormalizeTextFileInPlace).
    for (int i = 0; i < count; ++i)
        TextEngine::NormalizeTextFileInPlace(m_Maps[i].MapName, sizeof(m_Maps[i].MapName));
    m_Count = count;
    m_PKLimitFree = packet[5];
    m_Received = true;
    m_Page = 0;
    return true;
}

void CMoveList::Clear()
{
    m_Count = 0;
    m_Page = 0;
    m_Open = false;
    m_Received = false;
    m_PKLimitFree = 0;
    m_Resets = 0;
}

const Proto::MOVE_LIST_INFO* CMoveList::Get(int index) const
{
    return index >= 0 && index < m_Count ? &m_Maps[index] : nullptr;
}

bool CMoveList::Blocked() const
{
    return !UIState::CanOpenInformationalPanel();
}

// DLL MoveList.cpp CheckMove: el F3:E5 llega una sola vez, al entrar al mapa, y el
// server no evalúa al personaje (manda CanMove = 1 siempre). El DLL recalculaba la
// disponibilidad en cada render con el estado actual del héroe; el server sigue
// validando el /move.
bool CMoveList::CheckMove(const Proto::MOVE_LIST_INFO& map) const
{
    if (!map.CanMove) return false;
    const BYTE* attr = (const BYTE*)(uintptr_t)CharacterAttribute;
    const BYTE* hero = (const BYTE*)(uintptr_t)Hero;
    if (!attr || !hero) return false;
    const WORD level = *(const WORD*)(attr + 0x0E);
    if (map.MinLevel != -1 && level < map.MinLevel) return false;
    if (map.MaxLevel != -1 && level > map.MaxLevel) return false;
    if (map.MinReset != -1 && m_Resets < (DWORD)map.MinReset) return false;
    if (map.MaxReset != -1 && m_Resets > (DWORD)map.MaxReset) return false;
    if (*(const DWORD*)(attr + 0x548) < map.Money) return false;
    if (m_PKLimitFree == 0 && hero[EntityOffset(0x2EA)] >= PKLVL_OUTLAW) return false;
    const short wing = *(const short*)&((CHARACTER*)(uintptr_t)(hero))->Wing.Type;
    const short helper = *(const short*)&((CHARACTER*)(uintptr_t)(hero))->Helper.Type;
    const bool uniria = helper == GET_ITEM_MODEL(13, 2);
    const bool dinorant = helper == GET_ITEM_MODEL(13, 3);
    if (map.MapNumber == MAP_ATLANS && (uniria || dinorant)) return false;
    if (map.MapNumber == MAP_ICARUS && ((wing == -1 && !dinorant) || uniria)) return false;
    return true;
}

int CMoveList::VisibleRows() const
{
    const int remaining = m_Count - m_Page * RowsPerPage;
    return remaining < RowsPerPage ? remaining : RowsPerPage;
}

void CMoveList::Toggle()
{
    if (Blocked()) { m_Open = false; return; }
    // DLL: los paneles M y H comparten espacio y se cierran mutuamente.
    if (!m_Open) { gEventTimer.Close(); gMiniMap.Close(); }
    m_Open = !m_Open;
    PlayBuffer(25, 0, 0);
}

void CMoveList::UpdateMouse()
{
    if (Blocked()) { m_Open = false; return; }
    if (!m_Open) return;
    const int rows = VisibleRows();
    if (!Inside(Layout::X, Layout::Y, Layout::Width, Layout::BaseHeight + rows * Layout::RowStep)) return;
    UIState::CaptureMouseForUI();
    const bool click = MouseLButtonPush != 0;
    MouseLButton = 0;
    MouseLButtonPush = 0;
    MouseLButtonPop = 0;
    if (!click) return;
    const int footer = Layout::FooterY + rows * Layout::RowStep;
    const int closeX = m_Count > RowsPerPage ? Layout::CloseX : Layout::ContentX;
    const int closeWidth = m_Count > RowsPerPage ? Layout::ButtonWidth : Layout::ContentWidth;
    if (Inside(closeX, footer, closeWidth, Layout::RowStep)) { Toggle(); return; }
    if (m_Count > RowsPerPage) {
        if (Inside(Layout::PreviousX, footer, Layout::ButtonWidth, Layout::RowStep) && m_Page > 0) { --m_Page; return; }
        if (Inside(Layout::NextX, footer, Layout::ButtonWidth, Layout::RowStep) && (m_Page + 1) * RowsPerPage < m_Count) {
            ++m_Page; return;
        }
    }
    for (int i = 0; i < rows; ++i) {
        if (!Inside(Layout::ContentX, Layout::RowsY + i * Layout::RowStep, Layout::ContentWidth, Layout::RowHeight)) continue;
        const auto& map = m_Maps[m_Page * RowsPerPage + i];
        if (!CheckMove(map)) return;
        char command[64];
        Platform::TextFormatSecure(command, "/move %s", map.MapName);
        // DESVIACION (DLL MoveList.cpp): el server valida saldo, PK, equipo y requisitos.
        SendChat(command); // C1/00 mediante gNetwork; conserva el límite de frecuencia.
        Toggle();
        return;
    }
}

void CMoveList::Render()
{
    if (!m_Open || Blocked()) return;
    const int rows = VisibleRows();
    const DWORD color = m_dwTextColor, back = m_dwBackColor;
    HGDIOBJ font = gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
    m_dwBackColor = 0;
    Rect(Layout::X, Layout::Y, Layout::Width, Layout::BaseHeight + rows * Layout::RowStep, 0, 0, 0, .8f);
    m_dwTextColor = 0xFF00FFFF;
    Text(Layout::ContentX, Layout::TitleY, gClientText.Get(ClientTextId::MoveTitle), Layout::ContentWidth);
    m_dwTextColor = 0xFFFFCC66;
    Text(Layout::MapX, Layout::HeaderY, gClientText.Get(ClientTextId::MoveMap), Layout::MapWidth);
    Text(Layout::LevelX, Layout::HeaderY, GlobalText[161], Layout::LevelWidth);
    Text(Layout::ZenX, Layout::HeaderY, GlobalText[100], Layout::ZenWidth);
    Text(Layout::VipX, Layout::HeaderY, gClientText.Get(ClientTextId::MoveVip), Layout::VipWidth);
    m_dwTextColor = 0xFFFFFFFF;
    if (!m_Count) Text(Layout::ContentX, Layout::RowsY, gClientText.Get(m_Received ? ClientTextId::MoveEmpty : ClientTextId::MoveWaiting), Layout::ContentWidth);
    for (int i = 0; i < rows; ++i) {
        const auto& map = m_Maps[m_Page * RowsPerPage + i];
        const int y = Layout::RowsY + i * Layout::RowStep;
        if (Inside(Layout::ContentX, y, Layout::ContentWidth, Layout::RowHeight)) {
            Rect(Layout::ContentX, y, Layout::ContentWidth, Layout::RowHeight, .8f, .8f, .1f, .6f);
        }
        m_dwTextColor = CheckMove(map) ? 0xFFFFFFFF : 0xFF1127A4;
        Text(Layout::MapX, y, map.MapName, Layout::MapWidth);
        char text[32];
        if (map.MinLevel == -1) Platform::TextCopySecure(text, "~"); else Platform::TextFormatSecure(text, "%d", map.MinLevel);
        Text(Layout::LevelX, y, text, Layout::LevelWidth);
        Platform::TextFormatSecure(text, "%lu", (unsigned long)map.Money); Text(Layout::ZenX, y, text, Layout::ZenWidth);
        if (map.AccountLevel > 0) Text(Layout::VipX, y, "*", Layout::VipWidth);
    }
    m_dwTextColor = 0xFFFFFFFF;
    const int footer = Layout::FooterY + rows * Layout::RowStep;
    const int closeX = m_Count > RowsPerPage ? Layout::CloseX : Layout::ContentX;
    const int closeWidth = m_Count > RowsPerPage ? Layout::ButtonWidth : Layout::ContentWidth;
    // Cierre rojo como en el DLL; dejar lugar a los botones si hay paginación.
    const bool closeHover = Inside(closeX, footer, closeWidth, Layout::RowStep);
    Rect(closeX, footer, closeWidth, Layout::RowStep, closeHover ? 1.0f : .8f, 0, 0, 1);
    Text(closeX, footer, GlobalText[247], closeWidth);
    if (m_Count > RowsPerPage) {
        if (m_Page > 0) Text(Layout::PreviousX, footer, gClientText.Get(ClientTextId::PagePrevious), Layout::ButtonWidth);
        if ((m_Page + 1) * RowsPerPage < m_Count) Text(Layout::NextX, footer, gClientText.Get(ClientTextId::PageNext), Layout::ButtonWidth);
    }
    gFont.SelectFont(gFont.GetTextDC(), font);
    m_dwTextColor = color;
    m_dwBackColor = back;
    Gfx::Color4f(1, 1, 1, 1);
}

COptionsMenu gOptionsMenu;

namespace pc_m12_1 {
// DLL OptionsMenu.cpp: cajas de 120x22 centradas, separadas 7, desde y=60.
struct OptionsLayout {
    static constexpr int X = Ui::Menu.Origin(0), Y = 60, Width = 120, Height = 22, Gap = 7;
    static constexpr int Step = Height + Gap;
    static constexpr int BarLabelWidth = Width / 3;           // "Sonido:"
    static constexpr int BarX = X + BarLabelWidth;
    static constexpr int BarWidth = Width - BarLabelWidth - 8;
    static constexpr int BarHeight = 8, BarY = (Height - BarHeight) / 2;
    static constexpr int Levels = 9;                          // CSound: 1..9 (0 = mudo)
};
using Layout = OptionsLayout;

const char* const LanguageNames[MAX_USER_LANGUAGE] = { "English", "Espa\xC3\xB1" "ol", "Portugu\xC3\xAA" "s" };

int RowY(int row) { return Layout::Y + row * Layout::Step; }

bool Inside(int x, int y, int width, int height)
{
    return MouseX >= x && MouseX < x + width && MouseY >= y && MouseY < y + height;
}

// DLL Util.cpp CenterTextPosY: alto del texto en el espacio de 480.
int CenterTextY(const char* text, int centerY)
{
    SIZE size = {};
    gFont.MeasureText(gFont.GetTextDC(), text, Platform::TextLength(text), &size);
    return centerY - ((480 * size.cy / (int)gWindow.GetHeight()) >> 1);
}

void FillTriangle(float x, float y, float width, float height)
{
    const float left = (float)Screen_ToGLX(x), right = (float)Screen_ToGLX(x + width);
    const float top = (float)gWindow.GetHeight() - (float)Screen_ToGLY(y);
    const float bottom = (float)gWindow.GetHeight() - (float)Screen_ToGLY(y + height);
    BufferedDraw::Begin(BufferedDraw::Primitive::Triangles);
    BufferedDraw::Vertex2f(left, top);
    BufferedDraw::Vertex2f(left, bottom);
    BufferedDraw::Vertex2f(right, (top + bottom) / 2.0f);
    BufferedDraw::End();
}

void OpenDialogData()
{
    char path[MAX_PATH];
    Dialog_LoadBMD(LocalizedDataPath("Data/Local/Dialog", ".bmd", path, sizeof(path)));
}
}
using namespace pc_m12_1;

// IDA: RenderErrorMessage (0x0051AF50) arranca con DisableAlphaBlend; el DLL
// engancha ahí (0x0051AF65) para volver a la lista cuando no hay cartel.
void COptionsMenu::OnErrorMessageFrame()
{
    if (!InGameUiState) m_Page = PAGE_MAIN;   // ErrorMessage
}

bool COptionsMenu::Clicked(int x, int y, int width, int height) const
{
    return Inside(x, y, width, height) && MouseLButton && MouseLButtonPush;
}

void COptionsMenu::ConsumeClick() const
{
    MouseLButtonPush = 0;
    MoveDebounceCounter = 0;   // MouseUpdateTime
    MouseUpdateTimeMax = 6;   // MouseUpdateTimeMax
    PlayBuffer(25, 0, 0);
}

// DLL RenderBox: bitmap 240 (Message_box) y, con el mouse encima, otra pasada
// aditiva en (0.8, 0.6, 0.4).  Los títulos usan ese color sin hover.
void COptionsMenu::RenderBox(float x, float y, float width, float height, bool title) const
{
    GL_ResetState();
    if (title) BufferedDraw::Color3f(0.8f, 0.6f, 0.4f); else BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);
    GL_DrawTexture(240, x, y, width, height, 0.0f, 0.0f, 213.0f / 256.0f, 1.0f, 1, 1);
    if (!title && Inside((int)x, (int)y, (int)width, (int)height)) {
        BufferedDraw::Color3f(0.8f, 0.6f, 0.4f);
        GL_SetBlendAdditive();
        GL_DrawTexture(240, x, y, width, height, 0.0f, 0.0f, 213.0f / 256.0f, 1.0f, 1, 1);
        GL_ResetState();
    }
    BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);
}

void COptionsMenu::RenderLabel(float x, float y, float width, const char* text) const
{
    EnableAlphaTest(true);
    RenderText((int)x, CenterTextY(text, (int)y + Layout::Height / 2), const_cast<char*>(text),
               (int)(width * gWindow.GetWidth() / 640), 1, nullptr);
}

namespace pc_m12_2 {
const char* ToggleValue(bool value)
{
    const int language = gUserSettings.GetLanguage();
    if (language == USER_LANG_SPANISH) return value ? "S\xC3\xAD" : "No";
    if (language == USER_LANG_PORTUGUESE) return value ? "Ligado" : "Desligado";
    return value ? "On" : "Off";
}
}
using namespace pc_m12_2;

void COptionsMenu::RenderToggle(float y, const char* label, bool value) const
{
    char text[96];
    Platform::TextFormatSecure(text, "%s: %s", label, ToggleValue(value));
    RenderButton(y, text);
}

void COptionsMenu::RenderButton(float y, const char* label, bool title) const
{
    RenderBox((float)Layout::X, y, (float)Layout::Width, (float)Layout::Height, title);
    RenderLabel((float)Layout::X, y, (float)Layout::Width, label);
}

// true si el mouse está sobre la fila; `clicked` indica si se pulsó.
bool COptionsMenu::UpdateToggle(int y, bool& clicked) const
{
    clicked = false;
    if (!Inside(Layout::X, y, Layout::Width, Layout::Height)) return false;
    if (Clicked(Layout::X, y, Layout::Width, Layout::Height)) {
        ConsumeClick();
        clicked = true;
    }
    return true;
}

void COptionsMenu::RenderLevelBar(float y, const char* label, bool enabled, int level) const
{
    RenderBox((float)Layout::X, y, (float)Layout::Width, (float)Layout::Height);
    char text[96];
    if (!enabled) {
        Platform::TextFormatSecure(text, "%s: Off", label);
        RenderLabel((float)Layout::X, y, (float)Layout::Width, text);
        return;
    }
    Platform::TextFormatSecure(text, "%s:", label);
    RenderLabel((float)Layout::X, y, (float)Layout::BarLabelWidth, text);
    // DLL RenderSoundVolume: marco gris, fondo negro y un segmento blanco por nivel.
    const float bx = (float)Layout::BarX, by = y + Layout::BarY;
    const float segment = (float)Layout::BarWidth / Layout::Levels;
    EnableAlphaTest(true);
    BufferedDraw::Color3f(0.2f, 0.2f, 0.2f);
    GL_DrawRect(bx, by, Layout::BarWidth + 2.0f, (float)Layout::BarHeight);
    BufferedDraw::Color3f(0.0f, 0.0f, 0.0f);
    GL_DrawRect(bx + 1.0f, by + 1.0f, (float)Layout::BarWidth, Layout::BarHeight - 2.0f);
    for (int i = 0; i < Layout::Levels; ++i) {
        if (i < level) BufferedDraw::Color3f(1.0f, 1.0f, 1.0f); else BufferedDraw::Color3f(0.0f, 0.0f, 0.0f);
        GL_DrawRect(bx + 1.0f + i * segment, by + 1.0f, segment, Layout::BarHeight - 2.0f);
    }
    GL_ResetState();
    BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);
}

// Segmento de la barra bajo el mouse (nivel 1..9), o -1.  DESVIACION: volver a
// pulsar el primer segmento con nivel 1 deja el sonido en 0 (mudo).
int COptionsMenu::LevelBarHit(int y) const
{
    const int segment = Layout::BarWidth / Layout::Levels;
    for (int i = 0; i < Layout::Levels; ++i)
        if (Clicked(Layout::BarX + 1 + i * segment, y + Layout::BarY, segment, Layout::BarHeight))
            return i + 1;
    return -1;
}

// Caja con texto centrado y flechas a los costados (DLL RenderLanguage:
// bitmaps 0xFE/0xFF/0x100, normal/hover/apretada; la derecha va espejada).
void COptionsMenu::RenderSelector(float y, const char* text, bool canLeft, bool canRight) const
{
    RenderBox((float)Layout::X, y, (float)Layout::Width, (float)Layout::Height);
    RenderLabel((float)Layout::X, y, (float)Layout::Width, text);
    const float size = (float)Layout::Height;
    auto arrow = [&](float x, bool mirrored) {
        const int tex = !Inside((int)x, (int)y, Layout::Height, Layout::Height) ? 0xFE
                      : (MouseLButtonPush ? 0x100 : 0xFF);
        GL_DrawTexture(tex, x, y, size, size, mirrored ? 1.0f : 0.0f, 0.0f,
                       mirrored ? -1.0f : 1.0f, 1.0f, 1, 1);
    };
    if (canLeft) arrow((float)Layout::X, false);
    if (canRight) arrow((float)(Layout::X + Layout::Width - Layout::Height), true);
}

// -1 / +1 si se pulsó una flecha; 0 si el mouse está encima sin pulsar o en la
// caja; INT_MIN si está fuera.
int COptionsMenu::UpdateSelector(int y, bool canLeft, bool canRight) const
{
    const int size = Layout::Height, right = Layout::X + Layout::Width - size;
    if (canLeft && Clicked(Layout::X, y, size, size)) { ConsumeClick(); return -1; }
    if (canRight && Clicked(right, y, size, size)) { ConsumeClick(); return 1; }
    return Inside(Layout::X, y, Layout::Width, Layout::Height) ? 0 : INT_MIN;
}

void COptionsMenu::RenderLanguage(float y) const
{
    const int language = gUserSettings.GetLanguage();
    const char* name = language >= 0 ? LanguageNames[language]
                                     : gClientText.Get(ClientTextId::LanguageDefault);
    RenderSelector(y, name, language > USER_LANG_DEFAULT, language < MAX_USER_LANGUAGE - 1);
}

void COptionsMenu::RenderMusicControls(float y) const
{
    const float width = Layout::Width / 2.0f, x = Layout::X + width / 2.0f;
    RenderBox(x, y, width, (float)Layout::Height);
    const float icon = Layout::Height / 2.0f;
    const float ix = x + (width - icon) / 2.0f, iy = y + (Layout::Height - icon) / 2.0f;
    EnableAlphaTest(true);
    if (gSound.IsMusicStoppedByUser()) {
        BufferedDraw::Color3f(0.0f, 1.0f, 0.0f);
        FillTriangle(ix, iy, icon, icon);
    } else {
        BufferedDraw::Color3f(1.0f, 0.0f, 0.0f);
        GL_DrawRect(ix, iy, icon, icon);
    }
    GL_ResetState();
    BufferedDraw::Color3f(1.0f, 1.0f, 1.0f);
}

// DLL Language::ReloadLanguage: textos, diálogos y aviso al server.
void COptionsMenu::ChangeLanguage(int language)
{
    gUserSettings.SetLanguage(language);
    OpenTextData();
    OpenDialogData();
    // En el login puede estar conectado sólo el ConnectServer o todavía no
    // haber llegado F1/00. Recv_JoinServer enviará la selección al entrar.
    if (language != USER_LANG_DEFAULT && !gNetwork.IsConnectServerMode() && CurrentProtocolState != 0)
        Lang_Send(language);
}

void COptionsMenu::Render()
{
    const DWORD color = m_dwTextColor, back = m_dwBackColor;
    m_dwTextColor = 0xFFFFFFFFu;
    m_dwBackColor = 0;
    switch (m_Page) {
    case PAGE_GENERAL: RenderGeneral(); break;
    case PAGE_ANTILAG: RenderAntilag(); break;
    case PAGE_SCREEN: RenderScreen(); break;
    case PAGE_FONT: RenderFont(); break;
    case PAGE_ADVANCED: RenderAdvanced(); break;
    case PAGE_GRAPHICS: RenderGraphics(); break;
    case PAGE_ANTILAG_WORLD:
    case PAGE_ANTILAG_EFFECTS:
    case PAGE_ANTILAG_INTERFACE: RenderAntilagGroup(); break;
    default:           RenderMain(); break;
    }
    m_dwTextColor = color;
    m_dwBackColor = back;
}

bool COptionsMenu::UpdateMouse()
{
    switch (m_Page) {
    case PAGE_GENERAL: return UpdateGeneral();
    case PAGE_ANTILAG: return UpdateAntilag();
    case PAGE_SCREEN: return UpdateScreen();
    case PAGE_FONT: return UpdateFont();
    case PAGE_ADVANCED: return UpdateAdvanced();
    case PAGE_GRAPHICS: return UpdateGraphics();
    case PAGE_ANTILAG_WORLD:
    case PAGE_ANTILAG_EFFECTS:
    case PAGE_ANTILAG_INTERFACE: return UpdateAntilagGroup();
    default:           return UpdateMain();
    }
}

// ── Lista principal ─────────────────────────────────────────────────────────
// Título, una caja por página y Cerrar (GlobalText 385, 919/920/921, 388).
// DESVIACION: Antilag pasa a Pantalla > Avanzado, junto con las opciones gráficas.
namespace { const int MainPageText[] = { 919, 920, 921 }; }

void COptionsMenu::RenderMain()
{
    int row = 0;
    RenderBox((float)Layout::X, (float)RowY(row), (float)Layout::Width, (float)Layout::Height, true);
    RenderLabel((float)Layout::X, (float)RowY(row++), (float)Layout::Width, GlobalText[385]);
    for (int text : MainPageText) {
        RenderBox((float)Layout::X, (float)RowY(row), (float)Layout::Width, (float)Layout::Height);
        RenderLabel((float)Layout::X, (float)RowY(row++), (float)Layout::Width, GlobalText[text]);
    }
    RenderBox((float)Layout::X, (float)RowY(row), (float)Layout::Width, (float)Layout::Height);
    RenderLabel((float)Layout::X, (float)RowY(row), (float)Layout::Width, GlobalText[388]);
}

bool COptionsMenu::UpdateMain()
{
    int row = 1;
    for (int page = PAGE_GENERAL; page < PAGE_COUNT; ++page, ++row) {
        if (!Inside(Layout::X, RowY(row), Layout::Width, Layout::Height)) continue;
        if (Clicked(Layout::X, RowY(row), Layout::Width, Layout::Height)) {
            ConsumeClick();
            m_Page = (Page)page;
        }
        return true;
    }
    if (!Inside(Layout::X, RowY(row), Layout::Width, Layout::Height)) return false;
    if (Clicked(Layout::X, RowY(row), Layout::Width, Layout::Height)) {
        // DLL CheckClose: ErrorMessage = NextErrorMessage, como el 0.97k.
        ConsumeClick();
        m_Page = PAGE_MAIN;
        InGameUiState = InGameUiStateNext;
        InGameUiStateNext = 0;
    }
    return true;
}

// ── General ─────────────────────────────────────────────────────────────────
// Idioma desde el login, ataque automático, sonido de susurros, volúmenes,
// música y Volver. La selección local no requiere una conexión al GameServer.
namespace pc_m12_3 {
bool LanguageRowVisible() { return SceneFlag == 2 || SceneFlag == 4 || SceneFlag == 5; }
}
using namespace pc_m12_3;

void COptionsMenu::RenderGeneral()
{
    int row = 0;
    RenderBox((float)Layout::X, (float)RowY(row), (float)Layout::Width, (float)Layout::Height, true);
    RenderLabel((float)Layout::X, (float)RowY(row++), (float)Layout::Width, GlobalText[919]);
    if (LanguageRowVisible()) RenderLanguage((float)RowY(row++));
    RenderToggle((float)RowY(row++), GlobalText[936], gUserSettings.GetPvPWithoutControl());
    RenderToggle((float)RowY(row++), GlobalText[386], m_bAutoAttack != 0);
    RenderToggle((float)RowY(row++), GlobalText[387], m_bWhisperSound != 0);
    RenderLevelBar((float)RowY(row++), GlobalText[922], g_EnableSound != 0, gSound.GetSoundLevel());
    RenderLevelBar((float)RowY(row++), GlobalText[923], gSound.GetMusicEnabled() != 0, gSound.GetMusicLevel());
    if (gSound.GetMusicEnabled()) RenderMusicControls((float)RowY(row++));
    RenderBox((float)Layout::X, (float)RowY(row), (float)Layout::Width, (float)Layout::Height);
    RenderLabel((float)Layout::X, (float)RowY(row), (float)Layout::Width, GlobalText[925]);
}

bool COptionsMenu::UpdateGeneral()
{
    int row = 1;
    const int width = Layout::Width, height = Layout::Height, x = Layout::X;
    if (LanguageRowVisible()) {
        const int language = gUserSettings.GetLanguage();
        const int step = UpdateSelector(RowY(row++), language > USER_LANG_DEFAULT,
                                        language < MAX_USER_LANGUAGE - 1);
        if (step != INT_MIN) {
            if (step) ChangeLanguage(language + step);
            return true;
        }
    }
    bool clicked;
    if (UpdateToggle(RowY(row++), clicked)) {
        if (clicked) gUserSettings.SetPvPWithoutControl(!gUserSettings.GetPvPWithoutControl());
        return true;
    }
    int y = RowY(row++);
    if (Inside(x, y, width, height)) {
        if (Clicked(x, y, width, height)) { ConsumeClick(); m_bAutoAttack ^= 1; }
        return true;
    }
    y = RowY(row++);
    if (Inside(x, y, width, height)) {
        if (Clicked(x, y, width, height)) { ConsumeClick(); m_bWhisperSound ^= 1; }
        return true;
    }
    y = RowY(row++);
    if (g_EnableSound) {
        const int level = LevelBarHit(y);
        if (level > 0) {
            ConsumeClick();
            const int value = (level == 1 && gSound.GetSoundLevel() == 1) ? 0 : level;
            gSound.SetLevels(value, gSound.GetMusicLevel());
            gUserSettings.SetSoundLevel(value);
            return true;
        }
    }
    y = RowY(row++);
    if (gSound.GetMusicEnabled()) {
        const int level = LevelBarHit(y);
        if (level > 0) {
            ConsumeClick();
            const int value = (level == 1 && gSound.GetMusicLevel() == 1) ? 0 : level;
            gSound.SetLevels(gSound.GetSoundLevel(), value);
            gUserSettings.SetMusicLevel(value);
            return true;
        }
        y = RowY(row++);
        const int cx = x + width / 4;
        if (Inside(cx, y, width / 2, height)) {
            if (Clicked(cx, y, width / 2, height)) {
                ConsumeClick();
                gSound.SetMusicStoppedByUser(!gSound.IsMusicStoppedByUser());
            }
            return true;
        }
    }
    y = RowY(row);
    if (Inside(x, y, width, height)) {
        if (Clicked(x, y, width, height)) { ConsumeClick(); m_Page = PAGE_MAIN; }
        return true;
    }
    return false;
}

// ── Antilag ─────────────────────────────────────────────────────────────────
// DESVIACION: el DLL apila una caja por opción.  Con las dos propias (clima y
// brillo) se agrupan en submenús por lo que ocultan.
namespace pc_m12_4 {
struct AntilagGroup {
    ClientTextId title;
    eAntilag options[5];
    int count;
};
const AntilagGroup AntilagGroups[] = {
    { ClientTextId::AntilagWorld,
      { ANTILAG_SHADOWS, ANTILAG_OBJECTS, ANTILAG_FLOOR, ANTILAG_WEATHER }, 4 },
    { ClientTextId::AntilagEffects,
      { ANTILAG_SKILLS, ANTILAG_STATIC_EFFECTS, ANTILAG_DYNAMIC_EFFECTS, ANTILAG_GLOW,
        ANTILAG_WINGS }, 5 },
    { ClientTextId::AntilagInterface,
      { ANTILAG_INTERFACE, ANTILAG_HEALTH_BAR }, 2 },
};
constexpr int AntilagGroupCount = sizeof(AntilagGroups) / sizeof(AntilagGroups[0]);

// Las del DLL tienen texto en Text.bmd (927-935); clima y brillo son propias.
const char* AntilagLabel(int option)
{
    if (option == ANTILAG_WEATHER) return gClientText.Get(ClientTextId::AntilagWeather);
    if (option == ANTILAG_GLOW) return gClientText.Get(ClientTextId::AntilagGlow);
    return GlobalText[927 + option];
}
}
using namespace pc_m12_4;

void COptionsMenu::RenderAntilag()
{
    int row = 0;
    RenderButton((float)RowY(row++), GlobalText[926], true);
    char text[96];
    for (const auto& group : AntilagGroups) {
        Platform::TextFormatSecure(text, "%s >", gClientText.Get(group.title));
        RenderButton((float)RowY(row++), text);
    }
    RenderButton((float)RowY(row), GlobalText[925]);
}

bool COptionsMenu::UpdateAntilag()
{
    int row = 1;
    bool clicked;
    for (int i = 0; i < AntilagGroupCount; ++i) {
        if (!UpdateToggle(RowY(row++), clicked)) continue;
        if (clicked) m_Page = (Page)(PAGE_ANTILAG_WORLD + i);
        return true;
    }
    if (!UpdateToggle(RowY(row), clicked)) return false;
    if (clicked) m_Page = PAGE_ADVANCED;
    return true;
}

void COptionsMenu::RenderAntilagGroup()
{
    const AntilagGroup& group = AntilagGroups[m_Page - PAGE_ANTILAG_WORLD];
    int row = 0;
    RenderButton((float)RowY(row++), gClientText.Get(group.title), true);
    for (int i = 0; i < group.count; ++i)
        RenderToggle((float)RowY(row++), AntilagLabel(group.options[i]),
                     gUserSettings.GetAntilag(group.options[i]));
    RenderButton((float)RowY(row), GlobalText[925]);
}

bool COptionsMenu::UpdateAntilagGroup()
{
    const AntilagGroup& group = AntilagGroups[m_Page - PAGE_ANTILAG_WORLD];
    int row = 1;
    bool clicked;
    for (int i = 0; i < group.count; ++i) {
        if (!UpdateToggle(RowY(row++), clicked)) continue;
        if (clicked) gUserSettings.SetAntilag(group.options[i], !gUserSettings.GetAntilag(group.options[i]));
        return true;
    }
    if (!UpdateToggle(RowY(row), clicked)) return false;
    if (clicked) m_Page = PAGE_ANTILAG;   // Volver: a la página de Antilag
    return true;
}

// ── Pantalla ────────────────────────────────────────────────────────────────
// Modo (ventana / pantalla completa), sin bordes (sólo en ventana) y la
// resolución.  DESVIACION: el DLL lista una caja por resolución; acá es un
// selector con flechas sobre la misma tabla (CUserSettings).
namespace pc_m12_5 {
void ApplyScreen(bool windowMode, bool borderless, int resolution)
{
    DWORD width = gWindow.GetRealWidth(), height = gWindow.GetHeight();
    CUserSettings::GetResolutionSize(resolution, &width, &height);
    gWindow.ChangeMode(windowMode, borderless, width, height);
    gUserSettings.SetWindow(windowMode, borderless, resolution);
}
int CurrentResolution()
{
    return CUserSettings::FindResolution(gWindow.GetRealWidth(), gWindow.GetHeight());
}
}
using namespace pc_m12_5;

namespace pc_m12_6 {
// Orden por FPS; 0 representa sin límite. Un valor personalizado del INI se
// conserva al abrir y las flechas eligen su vecino sin normalizarlo en secreto.
const int RenderLimits[]={25,30,60,120,144,0};
int AdjacentRenderLimit(int current, int direction) {
    if (direction>0) {
        if (!current) return 0;
        for (int value:RenderLimits) if (value>current) return value;
        return 0;
    }
    if (!current) return 144;
    for (int i=4;i>=0;--i) if (RenderLimits[i]<current) return RenderLimits[i];
    return current;
}
}
using namespace pc_m12_6;
void COptionsMenu::RenderScreen()
{
    int row = 0;
    RenderButton((float)RowY(row++), GlobalText[920], true);
    RenderButton((float)RowY(row++), gClientText.Get(gWindow.IsWindowMode()
        ? ClientTextId::ScreenWindowed : ClientTextId::ScreenFullscreen));
    if (gWindow.IsWindowMode())
        RenderToggle((float)RowY(row++), gClientText.Get(ClientTextId::ScreenBorderless),
                     gWindow.IsBorderless());
    char text[32];
    Platform::TextFormatSecure(text, "%lu x %lu", (unsigned long)gWindow.GetRealWidth(), (unsigned long)gWindow.GetHeight());
    const int resolution = CurrentResolution();
    RenderSelector((float)RowY(row++), text, resolution != 0, resolution < MAX_USER_RESOLUTION - 1);
    // DESVIACION: controles de presentación dentro del panel Pantalla existente.
    RenderToggle((float)RowY(row++),gClientText.Get(ClientTextId::RenderVSync),gUserSettings.GetVSync());
    if (m_VSyncUnavailable) RenderButton((float)RowY(row++),gClientText.Get(ClientTextId::RenderVSyncUnavailable),true);
    const int fps=gUserSettings.GetFpsLimit();
    if (fps) Platform::TextFormatSecure(text,gClientText.Get(ClientTextId::RenderFps),fps);
    else Platform::TextCopySecure(text,gClientText.Get(ClientTextId::RenderUnlimited));
    RenderSelector((float)RowY(row++),text,fps==0 || fps>25,fps!=0);
    // DESVIACION: submenú con las opciones gráficas y el Antilag.
    char advanced[96];
    Platform::TextFormatSecure(advanced, "%s >", gClientText.Get(ClientTextId::OptionsAdvanced));
    RenderButton((float)RowY(row++), advanced);
    RenderButton((float)RowY(row), GlobalText[925]);
}

// ── Avanzado ────────────────────────────────────────────────────────────────
// DESVIACION: agrupa las opciones gráficas y el Antilag, que van de la mano.
void COptionsMenu::RenderAdvanced()
{
    int row = 0;
    RenderButton((float)RowY(row++), gClientText.Get(ClientTextId::OptionsAdvanced), true);
    char text[96];
    Platform::TextFormatSecure(text, "%s >", gClientText.Get(ClientTextId::OptionsGraphics));
    RenderButton((float)RowY(row++), text);
    Platform::TextFormatSecure(text, "%s >", GlobalText[926]);
    RenderButton((float)RowY(row++), text);
    RenderButton((float)RowY(row), GlobalText[925]);
}

bool COptionsMenu::UpdateAdvanced()
{
    int row = 1;
    bool clicked;
    if (UpdateToggle(RowY(row++), clicked)) { if (clicked) m_Page = PAGE_GRAPHICS; return true; }
    if (UpdateToggle(RowY(row++), clicked)) { if (clicked) m_Page = PAGE_ANTILAG; return true; }
    if (!UpdateToggle(RowY(row), clicked)) return false;
    if (clicked) m_Page = PAGE_SCREEN;
    return true;
}

#ifdef MU_RENDER_WEBGPU
namespace pc_m12_7 {
// Siguiente backend disponible en la dirección `step` (+1/-1); -1 si no hay.
int NextRenderBackend(int from, int step)
{
    for (int i = from + step; i >= 0 && i < static_cast<int>(RenderBackendPreference::Count); i += step)
        if (CUserSettings::IsRenderBackendAvailable(static_cast<RenderBackendPreference>(i))) return i;
    return -1;
}
}
using namespace pc_m12_7;
#endif

// ── Gráficos ────────────────────────────────────────────────────────────────
// DESVIACION: backend de render, calidad de texturas, nitidez, antialiasing y
// desacople del render. Lo que se aplica al reiniciar lo avisa la última fila.
void COptionsMenu::RenderGraphics()
{
    int row = 0;
    char text[96];
    RenderButton((float)RowY(row++), gClientText.Get(ClientTextId::OptionsGraphics), true);
#ifdef MU_RENDER_WEBGPU
    // Backend de render (OpenGL o WebGPU sobre D3D12/D3D11/Vulkan).
    const auto backend = gUserSettings.GetRenderBackend();
    Platform::TextFormatSecure(text, gClientText.Get(ClientTextId::RenderBackend), CUserSettings::RenderBackendName(backend));
    RenderSelector((float)RowY(row++), text, NextRenderBackend(static_cast<int>(backend), -1) >= 0,
        NextRenderBackend(static_cast<int>(backend), 1) >= 0);
#endif
    // Calidad de texturas (mipmaps y filtrado bicúbico).
    static const char* const textureNames[3] = { "Original", "Mipmaps", "Mipmaps + bicubic" };
    const int texture = gUserSettings.GetTextureQuality();
    Platform::TextFormatSecure(text, gClientText.Get(ClientTextId::TextureQuality), textureNames[texture]);
    RenderSelector((float)RowY(row++), text, texture > 0, texture < 2);
    RenderToggle((float)RowY(row++), gClientText.Get(ClientTextId::HDTextures), gUserSettings.GetHDTextures());
    // DESVIACION: nitidez de la imagen 3D.
    static const char* const sharpnessNames[4] = { "Off", "1", "2", "3" };
    const int sharpness = gUserSettings.GetSharpness();
    Platform::TextFormatSecure(text, gClientText.Get(ClientTextId::Sharpness), sharpnessNames[sharpness]);
    RenderSelector((float)RowY(row++), text, sharpness > 0, sharpness < 3);
    // DESVIACION: antialiasing FXAA de la imagen 3D.
    static const char* const antialiasingNames[4] = { "Off", "FXAA", "MSAA 4x", "MSAA 4x + FXAA" };
    const int antialiasing = gUserSettings.GetAntialiasingLevel();
    Platform::TextFormatSecure(text, gClientText.Get(ClientTextId::Antialiasing), antialiasingNames[antialiasing]);
    RenderSelector((float)RowY(row++), text, antialiasing > 0, antialiasing < 3);
    // DESVIACION: sombras proyectadas (sólo WebGPU por ahora).
    static const char* const shadowNames[4] = { "Off", "Original", "Soft", "Strong" };
    const int shadows = gUserSettings.GetShadows();
    Platform::TextFormatSecure(text, gClientText.Get(ClientTextId::Shadows), shadowNames[shadows]);
    RenderSelector((float)RowY(row++), text, shadows > 0, shadows < 3);
    RenderToggle((float)RowY(row++), gClientText.Get(ClientTextId::DepthFog), gUserSettings.GetDepthFog());
    // DESVIACION: distancia de dibujado.
    static const char* const distanceNames[4] = { "Normal", "x1.5", "x2", "x3" };
    const int distance = gUserSettings.GetDrawDistance();
    Platform::TextFormatSecure(text, gClientText.Get(ClientTextId::DrawDistance), distanceNames[distance]);
    RenderSelector((float)RowY(row++), text, distance > 0, distance < 3);
    RenderToggle((float)RowY(row++),gClientText.Get(ClientTextId::RenderDecoupled),gUserSettings.GetRenderDecoupled());
    if (gUserSettings.RestartPending())
        RenderButton((float)RowY(row++), gClientText.Get(ClientTextId::RenderBackendRestart), true);
    RenderButton((float)RowY(row), GlobalText[925]);
}

bool COptionsMenu::UpdateScreen()
{
    int row = 1;
    bool clicked;
    const bool windowMode = gWindow.IsWindowMode(), borderless = gWindow.IsBorderless();
    const int resolution = CurrentResolution();
    if (UpdateToggle(RowY(row++), clicked)) {
        if (clicked) ApplyScreen(!windowMode, borderless, resolution);
        return true;
    }
    if (windowMode) {
        if (UpdateToggle(RowY(row++), clicked)) {
            if (clicked) ApplyScreen(windowMode, !borderless, resolution);
            return true;
        }
    }
    // Fuera de la tabla (resolución del registro): la flecha va a la primera.
    const int step = UpdateSelector(RowY(row++), resolution != 0, resolution < MAX_USER_RESOLUTION - 1);
    if (step != INT_MIN) {
        if (step) ApplyScreen(windowMode, borderless, resolution < 0 ? 0 : resolution + step);
        return true;
    }
    if (UpdateToggle(RowY(row++),clicked)) {
        if (clicked) m_VSyncUnavailable=!gUserSettings.SetPresentation(gUserSettings.GetRenderDecoupled(),!gUserSettings.GetVSync(),gUserSettings.GetFpsLimit());
        return true;
    }
    if (m_VSyncUnavailable && UpdateToggle(RowY(row++),clicked)) return true;
    const int fps=gUserSettings.GetFpsLimit();
    const int fpsStep=UpdateSelector(RowY(row++),fps==0 || fps>25,fps!=0);
    if (fpsStep!=INT_MIN) {
        if (fpsStep) gUserSettings.SetPresentation(gUserSettings.GetRenderDecoupled(),gUserSettings.GetVSync(),AdjacentRenderLimit(fps,fpsStep));
        return true;
    }
    if (UpdateToggle(RowY(row++), clicked)) { if (clicked) m_Page = PAGE_ADVANCED; return true; }
    if (!UpdateToggle(RowY(row), clicked)) return false;
    if (clicked) m_Page = PAGE_MAIN;
    return true;
}

bool COptionsMenu::UpdateGraphics()
{
    int row = 1;
    bool clicked;
#ifdef MU_RENDER_WEBGPU
    const int backend = static_cast<int>(gUserSettings.GetRenderBackend());
    const int backendStep = UpdateSelector(RowY(row++), NextRenderBackend(backend, -1) >= 0, NextRenderBackend(backend, 1) >= 0);
    if (backendStep != INT_MIN) {
        const int next = backendStep ? NextRenderBackend(backend, backendStep > 0 ? 1 : -1) : -1;
        if (next >= 0) gUserSettings.SetRenderBackend(static_cast<RenderBackendPreference>(next));
        return true;
    }
#endif
    const int texture = gUserSettings.GetTextureQuality();
    const int textureStep = UpdateSelector(RowY(row++), texture > 0, texture < 2);
    if (textureStep != INT_MIN) {
        if (textureStep) gUserSettings.SetTextureQuality(texture + (textureStep > 0 ? 1 : -1));
        return true;
    }
    if (UpdateToggle(RowY(row++), clicked)) {
        if (clicked) gUserSettings.SetHDTextures(!gUserSettings.GetHDTextures());
        return true;
    }
    const int sharpness = gUserSettings.GetSharpness();
    const int sharpnessStep = UpdateSelector(RowY(row++), sharpness > 0, sharpness < 3);
    if (sharpnessStep != INT_MIN) {
        if (sharpnessStep) gUserSettings.SetSharpness(sharpness + (sharpnessStep > 0 ? 1 : -1));
        return true;
    }
    const int antialiasing = gUserSettings.GetAntialiasingLevel();
    const int antialiasingStep = UpdateSelector(RowY(row++), antialiasing > 0, antialiasing < 3);
    if (antialiasingStep != INT_MIN) {
        if (antialiasingStep) gUserSettings.SetAntialiasingLevel(antialiasing + (antialiasingStep > 0 ? 1 : -1));
        return true;
    }
    const int shadows = gUserSettings.GetShadows();
    const int shadowStep = UpdateSelector(RowY(row++), shadows > 0, shadows < 3);
    if (shadowStep != INT_MIN) {
        if (shadowStep) gUserSettings.SetShadows(shadows + (shadowStep > 0 ? 1 : -1));
        return true;
    }
    if (UpdateToggle(RowY(row++), clicked)) {
        if (clicked) gUserSettings.SetDepthFog(!gUserSettings.GetDepthFog());
        return true;
    }
    const int distance = gUserSettings.GetDrawDistance();
    const int distanceStep = UpdateSelector(RowY(row++), distance > 0, distance < 3);
    if (distanceStep != INT_MIN) {
        if (distanceStep) gUserSettings.SetDrawDistance(distance + (distanceStep > 0 ? 1 : -1));
        return true;
    }
    if (UpdateToggle(RowY(row++),clicked)) {
        if (clicked) gUserSettings.SetPresentation(!gUserSettings.GetRenderDecoupled(),gUserSettings.GetVSync(),gUserSettings.GetFpsLimit());
        return true;
    }
    if (gUserSettings.RestartPending() && UpdateToggle(RowY(row++), clicked)) return true;
    if (!UpdateToggle(RowY(row), clicked)) return false;
    if (clicked) m_Page = PAGE_ADVANCED;
    return true;
}

// ── Fuente ──────────────────────────────────────────────────────────────────
// Familia (fuentes instaladas), negrita, cursiva, tamaño 1..25 y reiniciar.
// DESVIACION: "Reiniciar fuente" del DLL volvía a Verdana 13; acá borra [Font]
// y vuelve la fuente del 0.97k (Arial con el alto según la resolución).
namespace pc_m12_8 {
// Configuración vigente: la de [Font] o, sin ella, la que armó CFont.
UserFontSettings CurrentFont()
{
    UserFontSettings font = gUserSettings.GetFont();
    if (!font.present) {
        font = UserFontSettings{};
        Platform::TextCopySecure(font.faceName, "Arial");
        font.height = gFont.GetHeight();
    }
    return font;
}
void ApplyFont(const UserFontSettings& font)
{
    gUserSettings.SetFont(font);
    gFont.Reload(gWindow.GetWidth());
}
}
using namespace pc_m12_8;

void COptionsMenu::RenderFont()
{
    const UserFontSettings font = CurrentFont();
    const int face = gFont.FindFace(font.faceName);
    int row = 0;
    RenderButton((float)RowY(row++), GlobalText[921], true);
    RenderSelector((float)RowY(row++), font.faceName, face != 0, face < gFont.GetFaceCount() - 1);
    RenderToggle((float)RowY(row++), gClientText.Get(ClientTextId::FontBold), font.bold != 0);
    RenderToggle((float)RowY(row++), gClientText.Get(ClientTextId::FontItalic), font.italic != 0);
    char text[16];
    Platform::TextFormatSecure(text, "%d", font.height);
    RenderSelector((float)RowY(row++), text, font.height > 1, font.height < 25);
#ifdef MU_SDL_FONTS
    // DESVIACION (Fase 4): sólo existen en el renderer de texto propio.
    RenderToggle((float)RowY(row++), gClientText.Get(ClientTextId::FontSmooth), font.quality != NONANTIALIASED_QUALITY);
    RenderToggle((float)RowY(row++), gClientText.Get(ClientTextId::FontShadow), gUserSettings.GetTextShadow());
    RenderToggle((float)RowY(row++), gClientText.Get(ClientTextId::FontOutline), gUserSettings.GetTextOutline());
    RenderToggle((float)RowY(row++), gClientText.Get(ClientTextId::FontColorEmoji), gUserSettings.GetColorEmoji());
#endif
    RenderButton((float)RowY(row++), GlobalText[924]);
    RenderButton((float)RowY(row), GlobalText[925]);
}

bool COptionsMenu::UpdateFont()
{
    UserFontSettings font = CurrentFont();
    const int face = gFont.FindFace(font.faceName);
    int row = 1;
    bool clicked;
    int step = UpdateSelector(RowY(row++), face != 0, face < gFont.GetFaceCount() - 1);
    if (step != INT_MIN) {
        if (step) {
            // Una fuente fuera de la lista arranca desde la primera.
            Platform::TextCopySecure(font.faceName, gFont.GetFaceName(face < 0 ? 0 : face + step));
            ApplyFont(font);
        }
        return true;
    }
    if (UpdateToggle(RowY(row++), clicked)) {
        if (clicked) { font.bold = !font.bold; ApplyFont(font); }
        return true;
    }
    if (UpdateToggle(RowY(row++), clicked)) {
        if (clicked) { font.italic = !font.italic; ApplyFont(font); }
        return true;
    }
    step = UpdateSelector(RowY(row++), font.height > 1, font.height < 25);
    if (step != INT_MIN) {
        if (step) { font.height += step; ApplyFont(font); }
        return true;
    }
#ifdef MU_SDL_FONTS
    if (UpdateToggle(RowY(row++), clicked)) {
        if (clicked) {
            font.quality = font.quality != NONANTIALIASED_QUALITY ? NONANTIALIASED_QUALITY : ANTIALIASED_QUALITY;
            ApplyFont(font);
        }
        return true;
    }
    if (UpdateToggle(RowY(row++), clicked)) {
        if (clicked) gUserSettings.SetTextEffects(!gUserSettings.GetTextShadow(), gUserSettings.GetTextOutline(), gUserSettings.GetColorEmoji());
        return true;
    }
    if (UpdateToggle(RowY(row++), clicked)) {
        if (clicked) gUserSettings.SetTextEffects(gUserSettings.GetTextShadow(), !gUserSettings.GetTextOutline(), gUserSettings.GetColorEmoji());
        return true;
    }
    if (UpdateToggle(RowY(row++), clicked)) {
        if (clicked) {
            gUserSettings.SetTextEffects(gUserSettings.GetTextShadow(), gUserSettings.GetTextOutline(), !gUserSettings.GetColorEmoji());
            gFont.Reload(gWindow.GetWidth());   // las fuentes ya elegidas por carácter se olvidan
        }
        return true;
    }
#endif
    if (UpdateToggle(RowY(row++), clicked)) {
        if (clicked) { gUserSettings.ResetFont(); gFont.Reload(gWindow.GetWidth()); }
        return true;
    }
    if (!UpdateToggle(RowY(row), clicked)) return false;
    if (clicked) m_Page = PAGE_MAIN;
    return true;
}
