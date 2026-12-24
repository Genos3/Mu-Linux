// Input.cpp — merged from Input.cpp, Input_Timing.cpp, Input_WndProc.cpp, Cursor_Render.cpp, Mouse_Hover.cpp.

#include "stdafx.h"
#include "PanelAnchor.h"
#include "ChatListBox.h"
#include "IInput.h"
#include "Input.h"
#include "RenderProfile.h"
#include "TerrainDraw.h"
#include "Materials.h"
#include "BMDDevice.h"
#include "MeshDraw.h"
#include "ITimer.h"
#include "Text.h"
#include "ClientText.h"
#include "globals.h"
#include "functions.h"
#include "EmoteMenu.h"
#include "NetText.h"
#include "TextCore.h"
#include "Camera3D.h"
#include "ChatHistory.h"
#include <cstdint>
#include "Gfx.h"
#include "Party.h"
#include "EntityName.h"
#include "BufferedDraw.h"
#include "PlatformHeaders.h"

// Input.cpp
// Sistema de input del cliente — análisis completo

//
// Cubre: mouse (WM_MOUSE*), teclado (GetAsyncKeyState + WM_CHAR), IME/DBCS,
//        tabla de edge-detection de teclas, y la función de hit-test del numpad.
//
// NOTA: El WndProc (0x004149D0) tiene 4074 líneas (~80% HashTable obfuscation).
//       La lógica real de input representa solo ~10% del código, el resto es anti-tamper.
//
// ─────────────────────────────────────────────────────────────────────────────
// GLOBALS DE ESTADO DEL INPUT
// ─────────────────────────────────────────────────────────────────────────────
//
//   MouseX  g_MouseX             Posición X del mouse (0..639, normalizada a 640×480)
//   MouseY  g_MouseY             Posición Y del mouse (0..479)
//   MouseLButtonPush  g_ClickFlag          1 = LButton pressed (cleared on release; no se setea si DblClick pending)
//   MouseLButtonPop  g_DialogClose        1 = LButton released (set on WM_LBUTTONUP)
//                                      Se limpia si mouse se movió desde el down (055ca03c/40)
//   MouseLButton  g_DblClickPending    1 = LButton held/down (previene double-fire de g_ClickFlag)
//   MouseDblClickFlag  g_DblClickFlag       1 = WM_LBUTTONDBLCLK (doble click)
//   g_MouseX_at_down  g_MouseX_at_down     X del mouse cuando se presionó LButton (para detectar drag)
//   g_MouseY_at_down  g_MouseY_at_down     Y del mouse cuando se presionó LButton
//   g_IME_Active  g_IME_Active         1 = IME en modo composición (WM_IME_START/ENDCOMPOSITION)
//
//   Nota: g_DialogClose se usa como "hubo un click sin drag" — las escenas lo leen
//   para confirmar selecciones (diferente de g_ClickFlag que es "está presionado ahora").
//
// ─────────────────────────────────────────────────────────────────────────────
// GLOBALS DEL BUFFER DE TEXTO
// ─────────────────────────────────────────────────────────────────────────────
//
//   InputTextBuffers  g_TextBuf[0]         Buffer de texto slot 0 (username/chat, 256 bytes)
//   PasswordInputBuffer  g_TextBuf[1]         Buffer de texto slot 1 (password, 256 bytes)
//   (fórmula: g_TextBuf_base + slot * 0x100)
//
//   InputTextLengths  g_TextLen[N]         int[N] — longitud actual de cada slot
//   InputTextMax  g_TextMaxLen[N]      int[N] — longitud máxima permitida por slot (de config)
//   ActiveInputIndex  g_ActiveSlot         Slot activo de input (Tab para rotar)
//
//   Flags de modo de input (todos en WM_CHAR guard):
//   InputEnable  g_TextMode           General text input active (login screen / chat)
//   GuildInputEnable  g_ChatMode           Chat input mode
//   ImeModeFlag  g_IME_Mode           Korean/DBCS IME input active
//   GoldInputEnable  g_DigitOnly          Modo solo dígitos (0-9) — PIN/second password
//   GoldenArcherLuckyNumberTicket  g_UppercaseOnly      Modo solo mayúsculas
//   InGameUiState  g_UIScene            Si == 0x7E o 0x98: texto activo aunque otras flags == 0
//
//   Para Korean DBCS (WM_IME_COMPOSITION, 0x10F):
//   DbcsHighBytes  g_DBCS_Hi[slot*4]    Byte alto del carácter DBCS
//   DAT_07e11ced  g_DBCS_Lo[slot*4]    Byte bajo del carácter DBCS
//   DAT_07e11cee  g_DBCS_Null[slot*4]  Siempre 0 (null terminator)
//
//   g_TextBufNearFull  g_TextBufNearFull    1 = buffer a 1 byte del máximo
//   g_DBCS_Counter  g_DBCS_Counter       2=esperando trail byte, 1=byte suelto, 0=ASCII
//
// ─────────────────────────────────────────────────────────────────────────────
// TABLA DE EDGE-DETECTION DE TECLADO
// ─────────────────────────────────────────────────────────────────────────────
//
//   KeyState  g_KeyState[256]      int[256] — estado de "ya procesé esta tecla"
//                 Indexado por VK code (0..255), 4 bytes cada entrada.
//                 0 = tecla libre o ya procesada
//                 1 = tecla presionada y aún no procesada (rising edge)
//
// 0x0047ec20  Key_IsJustPressed(int vk) → bool
//   Wrapper de GetAsyncKeyState con edge-detection por tecla.
//
//   GetAsyncKeyState(vk):
//     High bit set (0x8000) → tecla actualmente presionada
//     Low bit set           → fue presionada desde la última llamada
//
//   Lógica edge-detection:
//     Si tecla down (bit15):
//       Si g_KeyState[vk] == 0: → setear a 1, RETORNAR 1 (primera vez = "just pressed")
//       Si g_KeyState[vk] == 1: → RETORNAR 0 (ya procesada, no repetir)
//     Si tecla up:
//       g_KeyState[vk] = 0 (limpiar para próxima pulsación)
//       RETORNAR 0
//
//   Uso en game: por cada tecla de shortcut se llama una vez por frame.
//   Ejemplo: Key_IsJustPressed(0x2C) = Print Screen → toggle screenshot mode.
//
//   IMPORTANTE: No usar para movimiento continuo — usar GetAsyncKeyState directo.
uint Key_IsJustPressed(int vk);

// ─────────────────────────────────────────────────────────────────────────────
// MANEJO DE MOUSE EN WndProc
// ─────────────────────────────────────────────────────────────────────────────
//
// WM_MOUSEMOVE (0x200):
//   g_MouseX = LOWORD(lParam) * 640 / g_ScreenW   (normalizar a 640×480)
//   g_MouseY = HIWORD(lParam) * 480 / g_ScreenH
//
// WM_LBUTTONDOWN (0x201):
//   [mucha obfuscación HashTable]
//   g_DialogClose = 0         (abrir nuevo click cancela el "close" anterior)
//   if (g_DblClickPending == 0):
//     g_ClickFlag = 1         (marcar click — solo si no hay click ya pending)
//   g_DblClickPending = 1
//
// WM_LBUTTONUP (0x202):
//   g_ClickFlag = 0
//   g_DialogClose = 1        (LButton up = "acción confirmada / dialog cerrado")
//   g_DblClickPending = 0
//   g_MouseX_at_down = g_MouseX   (guardar posición al soltar)
//   g_MouseY_at_down = g_MouseY
//   Nota: si mouse se movió desde WM_LBUTTONDOWN (055ca03c != g_MouseX o 055ca040 != g_MouseY),
//         g_DialogClose se limpia de nuevo (era un drag, no un click).
//
// WM_LBUTTONDBLCLK (0x203):
//   [obfuscación HashTable]
//   g_DblClickFlag = 1       (MouseDblClickFlag)
//
// WM_RBUTTONDOWN (0x204):
//   [obfuscación HashTable] — sin globals públicos identificados todavía
//
// ─────────────────────────────────────────────────────────────────────────────
// MANEJO DE TECLADO EN WndProc
// ─────────────────────────────────────────────────────────────────────────────
//
// WM_KEYDOWN/WM_KEYUP (0x100/0x101):
//   NO manejados en WndProc → van a DefWindowProcA.
//   El juego usa GetAsyncKeyState() en polling en cada frame.
//
// WM_SYSKEYDOWN/WM_SYSKEYUP (0x104/0x105):
//   Filtrados en el message loop de WinMain ANTES de DispatchMessage.
//   Resultado: Alt+F4, Alt+Tab, etc. no llegan al juego (ventana no Alt-cerrable en game).
//
// WM_CHAR (0x102) — Input de texto:
//   Guard: activo solo si alguna de las siguientes es true:
//     g_TextMode != 0  ||  g_ChatMode != 0  ||  g_IME_Mode != 0
//     || g_UIScene == 0x7E/0x98  ||  g_UppercaseOnly != 0
//   Si guard false: ignorado.
//
//   wParam == 8  (Backspace):
//     mbclen — mide longitud del último carácter (1 o 2 para DBCS)
//     Resta esa longitud de g_TextLen[g_ActiveSlot]
//     Null-termina en la nueva posición
//
//   wParam == 9  (Tab):
//     Si g_TextMode activo y hay múltiples slots (g_TextMaxSlots >= 2):
//       g_ActiveSlot = (g_ActiveSlot + 1) % slot_count  (rotar)
//     Si slot único y buffer vacío: toggle g_IME_Mode
//
//   wParam == 0xD (Enter):
//     Procesado aparte → MouseDblClickFlag = 1 o acción de submit
//     (ver también WM_LBUTTONDBLCLK para char-select)
//
//   Char regular (0x20..0x7E + DBCS):
//     IME_GetAndClearState('\0', 3) — leer estado IME sin limpiar
//     Filtros por modo:
//       g_DigitOnly   → solo '0'..'9'
//       g_UppercaseOnly → solo 'A'..'Z' (crt_toupper = toupper)
//     DBCS: g_DBCS_Counter decrementado por byte; si era lead byte: counter = 2
//     Append a g_TextBuf[g_ActiveSlot]: InputTextBuffers + slot * 0x100 + len
//     g_TextLen++ (max 255 / g_TextMaxLen[slot])
//     Si buffer lleno al borde (len == maxLen-1): g_TextBufNearFull = 1
//
// WM_IME_COMPOSITION (0x10F) — Korean DBCS:
//   g_DBCS_Hi[g_ActiveSlot*4]   = (char)(wParam >> 8)
//   g_DBCS_Lo[g_ActiveSlot*4]   = (char)(wParam)
//   g_DBCS_Null[g_ActiveSlot*4] = 0
//
// WM_IME_STARTCOMPOSITION (0x10D):  g_IME_Active = 1
// WM_IME_ENDCOMPOSITION   (0x10E):  g_IME_Active = 0
//
// ─────────────────────────────────────────────────────────────────────────────
// FUNCIONES AUXILIARES DE INPUT
// ─────────────────────────────────────────────────────────────────────────────

// 0x0047edc0  IME_GetAndClearState(char clear_mode, byte save_mask) → bool
//   ImmGetContext(g_hWnd) → hIMC
//   ImmGetConversionStatus(hIMC, &conversion, &sentence)
//   Si hay estado IME activo (conversion != 0 || sentence != 0):
//     Si (save_mask & 1): ImeOldConv = conversion
//     Si (save_mask & 2): ImeOldSentMode = sentence
//     Si clear_mode != 0: ImmSetConversionStatus(hIMC, 0, 0)  — limpiar
//     Retorna 1 (había estado)
//   ImmReleaseContext(g_hWnd, hIMC)
//   ImeCurrConv = conversion   (siempre actualiza)
//   Retorna 0 (no había estado activo)
//   Usado en WM_CHAR para pausar IME durante composición ASCII.
bool IME_GetAndClearState(char clear_mode, byte save_mask);

// 0x004e9300  NumPad_HitTest(void) → int
//   Testea si g_MouseX/Y está sobre uno de los 11 botones del numpad del SecondPassword UI.
//   Layout del grid:
//     5 columnas × 2 filas (dígitos 0-9):
//       Cell (col, row): X = 0xDF + col * 0x28, Y = 0x96 + row * 0x28
//       Tamaño de celda: 0x28 × 0x28 (40×40 píxeles, en espacio 640×480)
//       Retorna índice lineal col + row*5 (0..9) si hit
//     Fila de botones extra (debajo de los 10 dígitos):
//       X: 0x109 + btn * 0x4E (step diferente)
//       Y: 0xEB..0xFF
//       Retorna 0x0B + índice del botón extra (máx index 0x1A4 en X)
//   Retorna -1 si el mouse no está sobre ningún botón.
int NumPad_HitTest(void);

// ─────────────────────────────────────────────────────────────────────────────
// POLLING DE TECLADO (durante el game loop)
// ─────────────────────────────────────────────────────────────────────────────
//
// El juego NO usa WM_KEYDOWN para control de juego.
// En su lugar, Game_SceneUpdate y otras funciones llaman directamente
// GetAsyncKeyState() en cada frame para las teclas de acción.
//
// Ejemplos documentados:
//   Game_MainLoop / Game_SceneUpdate:
//     GetAsyncKeyState(VK_SHIFT) → if high bit: toggle screenshot debug mode
//     Key_IsJustPressed(VK_SNAPSHOT) → toggle screenshot mode (ScreenshotModeFlag ^= 1)
//
//   Login Scene (Game_SceneUpdate):
//     Clicks de mouse en áreas de botón como hit-test manual
//     (g_MouseX in [x1..x2] && g_MouseY in [y1..y2]) && g_ClickFlag == 1
//
//   Chat (in-game):
//     GetAsyncKeyState(VK_RETURN) o similar → abrir/cerrar chat
//     g_ChatMode = 1/0 para activar/desactivar entrada de texto
//
// ─────────────────────────────────────────────────────────────────────────────
// FLUJO COMPLETO DE UN CLICK EN EL MUNDO (in-game walk)
// ─────────────────────────────────────────────────────────────────────────────
//
//   1. WM_MOUSEMOVE: g_MouseX/Y actualizados cada evento
//   2. WM_LBUTTONDOWN: g_ClickFlag = 1, guardar posición
//   3. Game_SceneUpdate (SceneFlag==5, World==2):
//      a. Lee g_ClickFlag
//      b. Camera_MouseRay(g_MouseX, g_MouseY) → ray en world space
//      c. Ray × terrain heightmap → world position (x, y)
//      d. World → grid: gridX = world_x / GridToWorldScaleBits, gridY = world_y / GridToWorldScaleBits
//      e. Si terreno walkable (GetTileType(gridX, gridY) bit0 == 1):
//           Enviar C1 0xD7 [gridX][gridY] al servidor (client walk request)
//      f. Actualizar entity+0x306/307 del jugador (predicción de cliente)
//   4. Servidor responde con C1 0x10 → PacketHandler_0x10 → Entity_MoveAlongPath
//
// ─────────────────────────────────────────────────────────────────────────────
// NOTAS DE PORTING (60fps / WebGL / Android)
// ─────────────────────────────────────────────────────────────────────────────
//
// - Mouse click flag (g_ClickFlag): ya es frame-rate independent (set/clear por events).
// - GetAsyncKeyState polling: en WebGL usar KeyboardEvent + estado en tabla similar a g_KeyState.
// - g_MouseX/Y normalizados a 640×480: referenciar SIEMPRE en ese espacio, no en resolución real.
// - DBCS / Korean IME: fuera de scope para primera versión del port.
// - Android: touch → simular WM_LBUTTONDOWN/UP con tap, touch drag → WM_MOUSEMOVE.
// - ChatMode text input: reemplazar con native IME de browser/Android.
//
// ─────────────────────────────────────────────────────────────────────────────
// RESUMEN DE ADDRESSES
// ─────────────────────────────────────────────────────────────────────────────
//
//   0x004149D0  WndProc           — 4074 líneas, ~80% anti-tamper. Ver secciones arriba.
//   0x0047ec20  Key_IsJustPressed — GetAsyncKeyState + edge-detection
//   0x0047edc0  IME_GetAndClear   — pausa/lee estado IME via Imm* API
//   0x004e9300  NumPad_HitTest    — hit-test del numpad SecondPassword
//   0x0047fae0  Chat_PushMessage  — añade mensaje al buffer de chat scroll (no es input)
//   0x00480620  Chat_Scroll       — scroll periódico del chat (no es input)


// IDA: PressKey (0x0047EC20)
// Returns 1 on the first frame a key goes down (edge trigger), 0 otherwise.
//
// Ojo: el decompile de Ghidra terminaba con `return uVar2 & 0xffffff00;` sobre
// un `extraout_var` sin inicializar (basura de EAX): con la tecla UP devolvia a
// veces != 0 y el menu ESC parpadeaba.  IDA devuelve 0 en todo camino que no
// sea el edge-trigger.
// IDA: PressKey
int __cdecl PressKey(int param_1)
{
  SHORT SVar1 = Platform::GetInput().KeyState(param_1);
  // &KeyState + param_1*4: byte offset correcto para el slot DWORD
  // (disasm @ 0x0047ec35 = MOV EAX,[ESI*0x4 + 0x7e118ec]). Necesario castear
  // la base a char* porque KeyState es DWORD[256].
  DWORD* slot = (DWORD*)((char*)&KeyState + param_1 * 4);
  const bool held=(SVar1 & 0x8000)!=0;
  // DESVIACION: el bit de pulsación conserva un toque down/up entre pasos SIM.
  // El flanco nuevo también permite dos pulsaciones aunque no se haya observado
  // el estado suelto; mantener la tecla sigue produciendo una sola acción.
  const bool pressed=(SVar1 & 1)!=0 || (held && *slot==0);
  *slot=held ? 1 : 0;
  return pressed ? 1 : 0;
}


// IDA: ClearInput (0x0047EC60)
// Resets global input state: clears active slot and key tables.
// param_1 != 0: also clears slot 1 (password buffer); 0: preserves slot 1.
// IDA: ClearInput
void __cdecl ClearInput(int param_1)
{
  int iVar1;
  int iVar2;
  undefined4 *puVar3;

  ActiveInputIndex = 0;
  ActiveInputSlot = 0xffffffff;
  iVar2 = 0;
  do {
    if ((iVar2 != 1) || (param_1 != 0)) {
      // stride 0x100 (256 bytes per slot) — Ghidra mis-read as 0x40
      puVar3 = (undefined4*)((char*)InputTextBuffers + iVar2 * 0x100);
      for (iVar1 = 0x40; iVar1 != 0; iVar1 = iVar1 + -1) {
        *puVar3 = 0;
        puVar3 = puVar3 + 1;
      }
      InputTextLengths[iVar2] = 0;
      InputFieldFlags[iVar2] = 0;
      InputTextMaxClusters[iVar2] = 0;
    }
    iVar2 = iVar2 + 1;
  } while (iVar2 < 10);
  return;
}


// Input_ProcessFunctionKeys @ 0x004c04a0 — Input_ProcessFunctionKeys
// Cicla el tamano del chat y lo reubica: lo que hace la tecla F4 y, desde 0.97.43, el
// segundo boton del popup del chat (antes ese boton solo cambiaba las filas y el
// recuadro quedaba mal puesto).
// IDA: CheckFunctionButtons (cola de la rama F4)
void Input_CycleChatSize(void)
{
  ChatListBox_ScrollByN(ChatHistoryWidget);
  int x, y;
  if (g_bUseChatListBox != 1) {
    x = -10; y = Ui::ClassicChatY;           // modo clasico (debajo de los avisos del sistema)
  } else if (InventoryOpened == 0 ||
             (CharacterOpened == 0 && TradeOpened == 0 && WarehouseOpened == 0 &&
              ChaosMixOpened == 0 && EventWindowOpened == 0 && ShopOpened == 0)) {
    x = 0xba; y = 0x1a4;                     // recuadro, sin paneles al costado
  } else {
    x = 0; y = 0x1a4;                        // recuadro con un panel abierto
  }
  Object_SetRectFields((void*)(uintptr_t)ChatHistoryWidget, x, y);
  PlayBuffer(0x19,0,0);
}

// Handles F1(0x70)-F4(0x73) toggle keys each frame.
// IDA: CheckFunctionButtons
void Input_ProcessFunctionKeys(void)
{
  char cVar2;
  SHORT SVar3;
  undefined4 uVar6;
  undefined4 uVar7;

  SVar3 = Platform::GetInput().KeyState(0x70);
  if ((char)((ushort)SVar3 >> 8) == -0x80) {
    if (F1KeyDebounce == 0) {
      F1KeyDebounce = 1;
      if (HelpWindowMode == 3) {
        HelpWindowMode = 0;
      }
      else {
        HelpWindowMode = (HelpWindowMode + 1) % 3;
      }
      PlayBuffer(0x19,0,0);
    }
  }
  else {
    F1KeyDebounce = 0;
  }
  SVar3 = Platform::GetInput().KeyState(0x71);
  if ((char)((ushort)SVar3 >> 8) == -0x80) {
    if (F2KeyDebounce == 0) {
      ChatDisplayToggle = ChatDisplayToggle == '\0';
      F2KeyDebounce = 1;
      PlayBuffer(0x19,0,0);
      // vtable[+0x30] = slot 12 = ChatLB_scrollByN (__fastcall this+n).
      if (ChatHistoryWidget && ChatWidget_GetVTable(ChatHistoryWidget)) {
          DWORD* obj = (DWORD*)ChatHistoryWidget;
          void** vt  = ChatWidget_GetVTable(obj);
          typedef int (__fastcall *FnScroll)(DWORD*, int /*edx*/, int);
          ((FnScroll)vt[12])(obj, 0, 0);
      }
    }
  }
  else {
    F2KeyDebounce = 0;
  }
  SVar3 = Platform::GetInput().KeyState(0x72);
  if ((char)((ushort)SVar3 >> 8) == -0x80) {
    if (F3KeyDebounce == 0) {
      F3KeyDebounce = 1;
      WhisperMuteFlag = WhisperMuteFlag == '\0';
      PlayBuffer(0x19,0,0);
    }
  }
  else {
    F3KeyDebounce = 0;
  }
  SVar3 = Platform::GetInput().KeyState(0x73);
  if ((char)((ushort)SVar3 >> 8) != -0x80) {
    F4KeyDebounce = 0;
    return;
  }
  if (F4KeyDebounce != 0) {
    return;
  }
  F4KeyDebounce = 1;
  Input_CycleChatSize();
}

// Input_Timing.cpp


namespace { bool showFps=false; }
void ToggleFpsCounter() {
    // DESVIACION: Shift+F12 alterna R1; F12 solo conserva el contador liviano.
    // Ctrl+Alt+Shift+F12 alterna las mallas BMD residentes frente a la ruta CPU.
    if((Platform::GetInput().KeyState(VK_MENU)&0x8000)&&(Platform::GetInput().KeyState(VK_SHIFT)&0x8000)&&(Platform::GetInput().KeyState(VK_CONTROL)&0x8000)) { MeshDraw::ToggleResident();showFps=true; }
    else if(Platform::GetInput().KeyState(VK_MENU)&0x8000) {
        // DESVIACION R3b: Ctrl+Alt+F12 compara dos pasadas frente a composición.
        if(Platform::GetInput().KeyState(VK_CONTROL)&0x8000)TerrainDraw::ToggleComposition();
        else TerrainDraw::Toggle();showFps=true;
    }
    else if((Platform::GetInput().KeyState(VK_CONTROL)&0x8000)&&(Platform::GetInput().KeyState(VK_SHIFT)&0x8000)) { Materials::Toggle();showFps=true; }
    else if(Platform::GetInput().KeyState(VK_SHIFT)&0x8000) { RenderProfile::Toggle();showFps=true; }
    else showFps=!showFps;
}

// IDA: RenderDebugWindow @ 0x004C14E0 — FPS_TickReset.
// Selects the UI font into the DC, resets text color to white (0xFFFFFFFF)
// and background to black (0xFF000000). On each 1-second interval resets
// the FPS counter (TotalPacketSize = 0) and updates the timestamp.
// IDA: RenderDebugWindow
void __cdecl UI_UpdateFpsCounter(void) {
    gFont.SelectFont(gFont.GetTextDC(), (HGDIOBJ)gFont.GetFont(FONT_NORMAL));
    m_dwTextColor = 0xffffffff;
    SetBackgroundTextColor = 0xff000000;
    // DESVIACION: F12 muestra/oculta el contador bajo los avisos superiores
    // del lado izquierdo. El dibujo no consulta teclas ni avanza SIM.
    if (showFps) {
        char text[32];
        Platform::TextFormatSecure(text,gClientText.Get(ClientTextId::RenderFpsOverlay),FPS);
        RenderText(4,28,text,(int)(100*gWindow.GetWidth()/640),1,nullptr);
    }
    if(showFps && RenderProfile::Requested()) {
        char profile[160];Platform::TextFormatSecure(profile,"%s",RenderProfile::Summary());
        RenderText(4,40,profile,(int)(620*gWindow.GetWidth()/640),1,nullptr);
    }
    if(showFps && TerrainDraw::Requested()) {
        char terrain[160];Platform::TextFormatSecure(terrain,"%s",TerrainDraw::Status());
        RenderText(4,52,terrain,(int)(620*gWindow.GetWidth()/640),1,nullptr);
    }
    if(showFps && Materials::Enabled())RenderText(4,64,"Materiales: experimental",(int)(620*gWindow.GetWidth()/640),1,nullptr);
    if(showFps && Materials::Enabled()) {
        char bmd[64];Platform::TextFormatSecure(bmd,"%s",BMDDevice::Status());
        RenderText(4,76,bmd,(int)(620*gWindow.GetWidth()/640),1,nullptr);
    }
    DWORD DVar1 = Platform::GetTimer().MultimediaTicks();
    if (999 < DVar1 - (DWORD)LastFpsTickMs) {
        LastFpsTickMs = Platform::GetTimer().MultimediaTicks();
        TotalPacketSize = 0;
    }
}

// Input_WndProc.cpp — mensajes de mouse, IME y texto del WndProc.
//
// IDA: WndProc (0x004149D0), segunda pasada del dispatch (mouse/IME) y WM_CHAR.


// Helper de src/Chat_InputTick.cpp — envía una línea de chat
// escrita en InputText[0] (InputTextBuffers slot 0) por WM_CHAR; la llama el
// handler de Enter en WndProc cuando InputEnable=1 y el buffer no está vacío.
extern "C" void Chat_SendChatLine(const char* text);
void ChatListBox_AddWheel(int notches);
extern "C" BYTE InputTextHide[10];

// Chat_TryAssignMacro -- "/1 texto" guarda una macro en la tecla 1.
//
// DESVIACION DOCUMENTADA.  El 0.97k NO tiene esto: sus macros
// salen unicamente de Data\\Macro.txt (OpenMacro 0x50F750) y no hay una sola
// escritura al array fuera de ese loader -- verificado con los xrefs de
// 0x07E0FFC8.  La asignacion por chat aparece recien en MU 5.2
// (ZzzInterface.cpp, CheckCommand): compara los dos primeros caracteres contra
// "/1".."/9" y "/0", y copia el texto desde el indice 3.
//
// Se porta de ahi, con dos diferencias deliberadas:
//   - 5.2 termina el slot con `MacroText[i][iTextSize-3] = NULL` donde
//     iTextSize quedo en el ULTIMO indice recorrido, asi que se come el ultimo
//     caracter del mensaje.  Aca se copia entero.
//   - la lista de comandos prohibidos (CheckMacroLimit) se compara contra los
//     literales, no contra GlobalText: los indices de esa tabla son los de 5.2
//     y no tienen por que coincidir con los del 0.97k.
//
// Devuelve true si la linea era una asignacion (y entonces no se envia).
static bool Chat_TryAssignMacro(const char* text)
{
    if (!text || text[0] != '/') return false;
    if (text[1] < '0' || text[1] > '9') return false;
    if (text[2] != ' ') return false;

    const char* body = text + 3;
    while (*body == ' ') ++body;
    if (*body == '\0') return false;   // "/1 " solo: no es asignacion

    // CheckMacroLimit: comandos que abren un dialogo con otro jugador no se
    // pueden dejar en una macro.
    static const char* const kBlocked[] = {
        "/trade", "/party", "/pt", "/guild", "/guildwar", "/battlesoccer"
    };
    for (int i = 0; i < (int)(sizeof(kBlocked) / sizeof(kBlocked[0])); ++i) {
        if (Platform::TextCompareIgnoreCase(body, kBlocked[i]) == 0)
            return false;
    }

    const int slot = (text[1] == '0') ? 9 : (text[1] - '1');
    char* dst = (char*)MacroText + slot * 0x100;
    memset(dst, 0, 0x100);
    Platform::TextCopy(dst, body, 0x100);
    PlayBuffer(0x19, 0, 0);   // SOUND_CLICK01
    return true;
}

static bool Input_AppendCharacter(DWORD slot, uint32_t c);

void Input_OnEvent(const Platform::InputEvent& event)
{
    switch (event.type)
    {
    case Platform::InputEventType::MouseMove:     // 0x200
        // g_MouseX = LOWORD(lParam) * 640 / g_ScreenW  → MouseX
        // g_MouseY = HIWORD(lParam) * 480 / g_ScreenH  → MouseY
        {
            // En pantalla ancha, sobre los costados la columna sale de 0..639
            // (negativa o mayor): se guarda con signo.
            DWORD sh = gWindow.GetHeight() ? gWindow.GetHeight() : 480;
            MouseX = (DWORD)gWindow.UiXFromPixel(event.x);
            MouseY = ((DWORD)event.y * 480) / sh;
        }
        gCamera3D.Drag(event.x, event.y);
        break;

    case Platform::InputEventType::LeftDown:   // 0x201
        MouseLButtonPop = 0;                    // cancelar "dialog close" anterior
        if (MouseLButton == 0) {
            MouseLButtonPush = 1;                // g_ClickFlag = 1
        }
        MouseLButton = 1;                    // g_DblClickPending = 1
        g_MouseX_at_down = MouseX;         // snapshot posición al down
        g_MouseY_at_down = MouseY;
        break;

    case Platform::InputEventType::LeftUp:     // 0x202
        MouseLButtonPush = 0;                    // g_ClickFlag = 0
        // Si no hubo drag desde el down, marcar "dialog close / click confirmado"
        if (g_MouseX_at_down == MouseX && g_MouseY_at_down == MouseY) {
            MouseLButtonPop = 1;
        } else {
            MouseLButtonPop = 0;                // fue drag
        }
        MouseLButton = 0;                    // clear pending
        g_MouseX_at_down = MouseX;
        g_MouseY_at_down = MouseY;
        break;

    case Platform::InputEventType::LeftDoubleClick: // 0x203
        MouseDblClickFlag = 1;                    // g_DblClickFlag
        break;

    case Platform::InputEventType::RightDown:   // 0x204
        // 004149D0 WndProc: MouseRButtonPop = 0; if (!MouseRButton)
        // MouseRButtonPush = 1; MouseRButton = 1.  Attack (0049CBF0)
    // consume esos dos flags para arrancar y sostener el casteo de un skill.
        if (MouseRButton == 0) {
            MouseRButtonPush = 1;                // MouseRButtonPush
        }
        MouseRButton = 1;                    // MouseRButton
        break;

    case Platform::InputEventType::RightUp:     // 0x205
        // El original limpia Push y suelta MouseRButton (también setea el flag
        // Pop aparte, que hoy ningún camino de gameplay compilado lee).
        MouseRButtonPush = 0;
        MouseRButton = 0;
        break;

    case Platform::InputEventType::Wheel:    // 0x20A
        // DESVIACION: el original la descartaba; ver ChatListBox_AddWheel.
        // Con la cámara 3D activa la rueda es su zoom (DLL Controller.cpp).
        if (!EmoteMenu::Wheel(event.wheel / 120) && !gCamera3D.Wheel(event.wheel))
            ChatListBox_AddWheel(event.wheel / 120);
        break;

    // DESVIACION (DLL Controller.cpp): el botón del medio gira la cámara 3D.
    case Platform::InputEventType::MiddleDown:
        gCamera3D.BeginDrag(event.x, event.y);
        Platform::GetInput().CaptureMouse(true);
        break;
    case Platform::InputEventType::MiddleUp:
        gCamera3D.EndDrag();
        Platform::GetInput().CaptureMouse(false);
        break;

    // 0x10F = WM_IME_COMPOSITION — chat coreano DBCS
    //   DbcsHighBytes[ActiveInputIndex*4] = HIWORD(wParam) >> 8
    //   DAT_07e11ced[ActiveInputIndex*4] = LOWORD(wParam) & 0xFF
    //   toggle de IME vía IME_SetConversion @ 0x0047ED80
    case Platform::InputEventType::ImeStart:  // 0x10D
        g_IME_Active = 1;
        break;
    case Platform::InputEventType::ImeEnd:    // 0x10E
        g_IME_Active = 0;
        break;

    // WM_CHAR — entrada de texto para usuario/contraseña/chat/zen/guild.
    // Portado del WndProc de IDA @ 0x004149D0 líneas 1890-2010.
    // Antes no se manejaba (→ DefWindowProcA), lo que descartaba cada tecla
    // en la pantalla de login, así que no se podía tipear usuario/contraseña.
    //
    // Globals mapping (IDA → ours):
    //   InputIndex            → ActiveInputIndex   (active slot 0..9)
    //   InputLength[i]        → ((DWORD*)InputTextLengths)[i]
    //   InputText[i][j]       → InputTextBuffers + i*0x100 + j
    //   InputEnable           → InputEnable
    //   InputNumber           → InputNumber
    //   InputTextMax[0]       → InputTextMax (alias floatizado del DWORD 0x559c94)
    //   0x055CA019 (IME)    → g_IME_Active
    //   0x055CA038 (Enter)  → EnterKeyPressedFlag   (lo lee el disparador de login de Game_SceneUpdate)
    case Platform::InputEventType::Text:          // 0x102
    {
        // Diagnóstico: confirma que WM_CHAR está llegando a la ventana y loguea
        // el estado de los flags del subsistema de input, para poder distinguir
        // "la tecla se perdió" de "la tecla se ignoró".

        // Clampea el slot a [0,9] para evitar OOB si el índice por slot es basura.
        DWORD  slot = ActiveInputIndex & 0x0F;
        if (slot > 9) slot = 0;
        DWORD* lens = (DWORD*)InputTextLengths;
        int    len  = (int)lens[slot];
        char*  buf  = (char*)InputTextBuffers + slot * 0x100;

        if (!g_IME_Active) {
            // Limpia el buffer de composición del IME para este slot (stride 4)
            *((char*)&DbcsHighBytes + slot * 4) = 0;
        }

        if (event.character == 8) {           // Backspace
            // DESVIACION (Fase 4, texto Unicode): borra la última letra visible
            // entera (un acento, una sílaba hangul o un emoji compuesto).
            if (len > 0) {
                const int previous = (int)TextEngine::PreviousCluster(buf, (size_t)len);
                memset(buf + previous, 0, (size_t)(len - previous));
                lens[slot] = (DWORD)previous;
            }
            break;
        }
        if (event.character == 9) {           // Tab — rotate active slot
            if (InputEnable && InputNumber > 1) {
                ActiveInputIndex = (ActiveInputIndex + 1) % InputNumber;
                PlayBuffer(0x19, 0, 0);   // PlayBuffer(25) — click sfx
            }
            break;
        }
        if (event.character == 0xD) {         // Enter — signals login/submit + chat toggle
            EnterKeyPressedFlag = 1;

            // Baúl: guardar/sacar zen. Per IDA WndProc L2047-2051:
            //   InputIndex = 0;
            //   if (GoldInputEnable) { InputGold = atoi(InputText[0]); ... }
            // Así el diálogo de zen del baúl sabe cuánto tecleó el jugador.
            if (GoldInputEnable) {
                ActiveInputIndex = 0;                     // InputIndex = 0
                char* goldBuf = (char*)InputTextBuffers;  // InputText[0]
                goldBuf[0xFF] = 0;
                // IDA: WndProc (0x004149D0).
                // DESVIACION (fix del DLL, Patchs.cpp 0x004EB8C7): validar diez dígitos y rango antes de convertir Zen.
                int gold = 0;
                for (const char* digit = goldBuf; *digit; ++digit) {
                    if (digit - goldBuf >= 10 || *digit < '0' || *digit > '9' ||
                        gold > (2000000000 - (*digit - '0')) / 10) {
                        gold = 2000000001; // Valor fuera de rango: el diálogo muestra el error 118 sin enviar.
                        break;
                    }
                    gold = gold * 10 + (*digit - '0');
                }
                InputGold = gold;
                // LABEL_591: limpia el slot y cierra el input (el envío lo hace
                // UI_InGameMenu case 116 leyendo EnterKeyPressedFlag el frame siguiente).
                memset(goldBuf, 0, 0x100);
                lens[0] = 0;
                InputEnable = 0;                     // InputEnable = 0
                break;
            }

            // Toggle del chat in-game (per IDA WndProc:2011-2046).
            //   - state=5 (in-world)
            //   - input vacío + InputEnable=0  → abre el chat (InputEnable=1)
            //   - input vacío + InputEnable=1  → cierra el chat (InputEnable=0)
            //   - input con texto + InputEnable=1  → envía el chat y cierra
            //
            // IDA: WndProc reserva Enter cuando hay foco de Guild o cuando
            // ErrorMessage 126/152 está capturando un Personal Code; en esos
            // casos el input no puede abrir ni enviar chat.
            const bool guildDeleteCodeDialog =
                InGameUiState == 126 || InGameUiState == 152;
            if (SceneFlag == 5 && GuildInputEnable == 0 && !guildDeleteCodeDialog) {
                bool empty = (lens[slot] == 0);
                if (empty) {
                    if (InputEnable) {
                        // Cierra el input de chat.
                        InputEnable = 0;
                    } else {
                        // Abre el input de chat — inicializa los campos de texto.
                        // Per IDA Game.cpp:4326-4327: InputTextMax[0]=42, [1]=10.
                        // Desde 0.97.40 son caracteres: el mensaje entra en
                        // 199 bytes y el nombre del susurro en 40.
                        Input_SetLimit(0, (int)NetText::ChatMessageSize - 1, 42);
                        Input_SetLimit(1, (int)NetText::CharacterNameSize, (int)NetText::CharacterNameClusters);
                        // IDA: WndProc restablece el modo visible al abrir
                        // chat. El diálogo 126 deja este slot enmascarado
                        // para el Personal Code.
                        InputTextHide[0] = 0;
                        InputNumber = 2;                       // InputNumber = 2 (chat + whisper target)
                        // GoldInputEnable = 0 — ya está en 0 en el juego normal
                        InputEnable = 1;                       // InputEnable = 1
                        ActiveInputIndex = 0;                       // InputIndex = 0
                        ChatHistory::ResetBrowse();
                    }
                    PlayBuffer(0x19, 0, 0);   // click sfx
                } else if (InputEnable) {
                    // Con texto + chat abierto → envía la línea (slot 0), limpia y
                    // cierra. Refleja las líneas 2046-2120 del WndProc de IDA condensadas
                    // en un solo camino (el original de IDA separa /whisper +
                    // /pvp + comandos de GM, pero por ahora los reenviamos al
                    // loop de canales de Chat_InputTick; el envío crudo anda
                    // bien para el caso del chat normal).
                    char* line = (char*)InputTextBuffers + slot * 0x100;
                    // DESVIACION (Fase 4): historial del campo del mensaje (flechas).
                    if (slot == 0) ChatHistory::Push(line);
                    // "/N texto" guarda la macro N en vez de enviarse (desviacion).
                    if (Chat_TryAssignMacro(line)) {
                        memset(line, 0, 0x100);
                        lens[slot] = 0;
                        InputEnable = 0;
                        break;
                    }
                    // IDA WndProc L2265-2268: antes del SendChat (no en el
                    // susurro) revisa los gestos, salvo montado fuera de zona segura.
                    if (((const char*)&PasswordInputBuffer)[0] == '\0') {
                        WORD helper = *(WORD*)&((CHARACTER*)(uintptr_t)(Hero))->Helper.Type;
                        if ((helper != 818 && helper != 819) || *(char*)&((CHARACTER*)(uintptr_t)(Hero))->SafeZone)
                            CheckChatText(line);
                    }
                    Chat_SendChatLine(line);

                    // Limpia el slot de input y su longitud.
                    memset(line, 0, 0x100);
                    lens[slot] = 0;
                    // Cierra el chat (coincide con el comportamiento "enviar + autocerrar";
                    // la queja del usuario era que Enter-con-texto NO
                    // close).
                    InputEnable = 0;
                    PlayBuffer(0x19, 0, 0);   // click sfx
                }
            }
            break;
        }
        // Carácter imprimible — se agrega si hay algún modo de input activo.
        // El gate de InputEnable cubre login + chat; GuildInputEnable y los
        // modales 126/152 comparten el buffer, pero preservan un foco distinto
        // y no deben abrir el chat.
        // Per IDA WndProc L1953-1963 el gate es `InputEnable || GoldInputEnable || …`
        // (el diálogo de zen del baúl abre con InputEnable=0 + GoldInputEnable=1,
        // sub_4EB5D0) y con GoldInputEnable sólo se aceptan dígitos '0'..'9'.
        const bool guildDeleteCodeDialog =
            InGameUiState == 126 || InGameUiState == 152;
        if (InputEnable || GoldInputEnable || GuildInputEnable || guildDeleteCodeDialog) {
            // DESVIACION (Fase 4): Ctrl+V pega el portapapeles carácter por
            // carácter, con los mismos filtros y topes que el tipeo.
            if (event.character == 0x16) {
                const std::string clip = Platform::GetInput().ClipboardText();
                for (size_t at = 0; at < clip.size();) {
                    char32_t code = 0;
                    const size_t used = TextEngine::Decode(clip.c_str(), at, code);
                    at += used ? used : 1;
                    if (code == '\r' || code == '\n' || code == '\t') break;
                    if (!Input_AppendCharacter(slot, (uint32_t)code)) break;
                }
                break;
            }
            Input_AppendCharacter(slot, event.character);
        }
        break;
    }

    default:
        break;
    }
}

// Agrega un carácter al slot de texto activo. Devuelve false si no entra.
//
// IDA WndProc L1953-1963 acepta 0x20..0x7E y manda los bytes >= 0x81 por el
// camino DBCS coreano. DESVIACION (Fase 4, texto Unicode): el carácter llega
// como code point y se guarda en UTF-8, sin los controles C0/C1 ni surrogates.
// InputTextMax cuenta bytes, así que una letra que no entra entera no se
// agrega; InputTextMaxClusters limita además los grapheme clusters
// (nombres: 10, guild: 8, chat: 42). Con GoldInputEnable sólo pasan dígitos.
static bool Input_AppendCharacter(DWORD slot, uint32_t c)
{
    if (GoldInputEnable && (c < '0' || c > '9')) return false;
    if (c < 0x20 || c == 0x7F || (c >= 0x80 && c < 0xA0) ||
        (c >= 0xD800 && c <= 0xDFFF) || c > 0x10FFFF)
        return true;   // se ignora sin cortar un pegado

    DWORD* lens = (DWORD*)InputTextLengths;
    const int len = (int)lens[slot];
    char* buf = (char*)InputTextBuffers + slot * 0x100;

    // InputTextMax[8] @ 0x00559c94 — leído como int desde el array tipado.
    int maxLen = _InputTextMaxArr[slot];
    if (maxLen <= 0) maxLen = 10;  // login-default fallback
    if (maxLen > 0xFF) maxLen = 0xFF;
    char encoded[5];
    const size_t encodedLen = TextEngine::Append(encoded, sizeof(encoded), 0, (char32_t)c);
    if (len + (int)encodedLen > maxLen) return false;
    if (InputTextMaxClusters[slot] > 0) {
        char candidate[0x100];
        memcpy(candidate, buf, (size_t)len);
        memcpy(candidate + len, encoded, encodedLen);
        candidate[len + encodedLen] = 0;
        if ((int)TextEngine::ClusterCount(candidate) > InputTextMaxClusters[slot]) return false;
    }
    memcpy(buf + len, encoded, encodedLen);
    lens[slot] = (DWORD)(len + (int)encodedLen);
    return true;
}

// Agrega un texto UTF-8 entero al campo (selector de emojis). Atómico: si algún
// carácter no entra por el límite de bytes o de caracteres, el campo queda
// como estaba.
extern "C" bool Input_AppendText(DWORD slot, const char* utf8)
{
    if (!utf8 || slot >= 8) return false;
    DWORD* lens = (DWORD*)InputTextLengths;
    const DWORD previous = lens[slot];
    const char* rest = utf8;
    while (*rest) {
        char32_t cp;
        const size_t n = TextEngine::Decode(rest, 0, cp);
        if (!n || !Input_AppendCharacter(slot, (uint32_t)cp)) {
            lens[slot] = previous;
            ((char*)InputTextBuffers)[slot * 0x100 + previous] = 0;
            return false;
        }
        rest += n;
    }
    return true;
}

// Cursor_Render.cpp


// IDA: RenderCursor @ 0x004BFFA0 — Cursor_Render.
// Draws the in-game mouse cursor sprite. Sprite ID selected by:
//   game_substate, hovered entity type, cursor-mode flags (DAT_00559C48/4C/50/54).
// Uses FUN_005125A0(sprite_id, x, y, 24, 24, u, v, 1, 1) for fixed sprites,
// or GL_DrawRotatedRect for animated/colored variants.
// Cursor offset = 2.0f from mouse pos (MouseX/78).
// Port 1:1 de IDA `RenderCursor`.
// Decisión de sprite por prioridad:
//   SelectedItem       → bitmap 5   (item ground)
//   SelectedNpc        → bitmap 6   (NPC, animación 3×2 uv via u/v)
//   SelectedOperate    → bitmap 8 (world match) / 9 (genérico)
//   !Hero.dead && SelectedCharacter:
//       CheckAttack && !MouseOnWindow → bitmap 4 (attack target)
//       else                          → bitmap 2 (arrow, LABEL_43)
//   RepairEnable == 1  → bitmap 7
//   RepairEnable == 2  → bitmap 7 (animado, sin(WorldTime*0.02))
//   !MouseLButton      → bitmap 2 (arrow, LABEL_43)
//   MouseLButton && DontMove  → bitmap 10
//   MouseLButton && !DontMove → bitmap 3 (move)
//
// NULL-guard sobre Hero (Hero): en el original el crash acá era
// imposible porque SelectedCharacter=-1 en login y Hero siempre apuntaba a
// una entidad válida in-game; acá Hero=NULL en login si aún no se asignó.
// IDA: RenderCursor
void __cdecl Cursor_Render(void) {
    GL_SetBlendSrcOver('\x01');  // EnableAlphaTest(1)
    Gfx::Color3f(1.0f, 1.0f, 1.0f);

    int u_bits = 0, v_bits = 0;
    // Frame = (int64)(WorldTime * 0.01) % 6  — IDA lo emite con long long cast explícito.
    // Ojo: se multiplica el FLOAT y recien despues se convierte a long long.  Castear
    // a `int` antes satura cuando WorldTime (timeGetTime) pasa 2^31 ms (~24.8 dias
    // de uptime de la maquina) y el frame queda clavado.
    int frame = (int)(long long)((double)WorldTime * 0.0099999998) % 6;
    if (frame == 1 || frame == 3 || frame == 5) u_bits = 0x3F000000;  // 0.5f
    if (frame == 2 || frame == 3 || frame == 4) v_bits = 0x3F000000;  // 0.5f

    float cx = (float)(int)MouseX - 2.0f;  // MouseX - 2
    float cy = (float)(int)MouseY - 2.0f;  // MouseY - 2

    // ── LABEL_43: default arrow cursor ───────────────────────────────────────
    auto draw_arrow = [&](){
        GL_DrawTexture(2, cx, cy, 24.0f, 24.0f, 0.0f, 0.0f, 1.0f, 1.0f, '\x01', '\x01');
    };

    // Error message o diálogo bloqueante → arrow
    if (PinInputModeState != 0 || InGameUiState != 0) { draw_arrow(); return; }

    // SelectedItem (hover sobre ítem en el piso)
    if (SelectedItem != -1) {
        GL_DrawTexture(5, cx, cy, 24.0f, 24.0f, 0.0f, 0.0f, 1.0f, 1.0f, '\x01', '\x01');
        return;
    }
    // SelectedNpc (hover sobre NPC) — UV animado 3×2
    if (SelectedNpc != -1) {
        GL_DrawTexture(6, cx, cy, 24.0f, 24.0f,
                     *(float*)&u_bits, *(float*)&v_bits, 0.5f, 0.5f, '\x01', '\x01');
        return;
    }
    // SelectedOperate (hover sobre objeto interactivo del mundo)
    if (SelectedOperate != -1) {
        // Match per-World contra el type-code de la entidad; fallback bitmap 9.
        // World aquí actúa como `World` en IDA; puede no coincidir 100%
        // con nuestra interpretación de sub-state pero no afecta el default.
        // Guard (no esta en IDA): SelectedOperate lo deja el picker del frame
        // anterior; si el objeto se libero en el medio el puntero queda colgado.
        const int nOperates = (int)(sizeof(OperateEntryPool) / 0xc);
        const intptr_t operObj   = ((int)SelectedOperate >= 0 && (int)SelectedOperate < nOperates)
                            ? g_OperateObjects[SelectedOperate] : 0;
        if (operObj == 0) {
            // LABEL_43 de IDA: flecha por defecto.
            GL_DrawTexture(2, cx, cy, 24.0f, 24.0f, 0.0f, 0.0f, 1.0f, 1.0f, '', '');
            return;
        }
        short cls = *(short*)(operObj + 2);
        int world = gMapManager.GetCurrentMap();
        bool match = false;
        if      (world == 0) match = (cls == 133);
        else if (world == 1) match = (cls == 60);
        else if (world == 2) match = (cls == 91);
        else if (world == 3) match = (cls == 38);
        if (match) GL_DrawTexture(8, cx, cy, 24.0f, 24.0f, 0.0f, 0.0f, 1.0f, 1.0f, '\x01', '\x01');
        else       GL_DrawTexture(9, cx, cy, 24.0f, 24.0f, 0.0f, 0.0f, 1.0f, 1.0f, '\x01', '\x01');
        return;
    }
    // Hover sobre char vivo + SelectedCharacter → attack crosshair o arrow
    // NULL-guard: en login Hero=NULL y SelectedCharacter=-1, así que el branch
    // se saltea; el guard sólo protege contra misconfig.
    if (Hero != NULL &&
        *(char*)&((CHARACTER*)(uintptr_t)(Hero))->SafeZone == '\0' &&
        SelectedCharacter != -1)
    {
        if ((char)CheckAttack() != '\0' && MouseOnWindowFlag == '\0') {
            GL_DrawTexture(4, cx, cy, 24.0f, 24.0f, 0.0f, 0.0f, 1.0f, 1.0f, '\x01', '\x01');
        } else {
            draw_arrow();
        }
        return;
    }
    // Repair active (modo taladro del smith)
    if (RepairEnableFlag == 1) {
        GL_DrawTexture(7, cx, cy, 24.0f, 24.0f, 0.0f, 0.0f, 1.0f, 1.0f,
                     RepairEnableFlag, RepairEnableFlag);
        return;
    }
    if (RepairEnableFlag == 2) {
        float10 fv = fsin((float10)(long long)WorldTime * (float10)AnimSpeedB);
        if (fv <= (float10)FloatZero) {
            GL_DrawRotatedRect(7, (float)(int)MouseX + 5.0f,
                            (float)(int)MouseY + 18.0f,
                         24.0f, 24.0f, 0x42340000);
        } else {
            GL_DrawRotatedRect(7, (float)(int)MouseX + 10.0f,
                            (float)(int)MouseY + 10.0f,
                         24.0f, 24.0f, 0);
        }
        return;
    }
    // Sin LMB → arrow. Con LMB → move (3) / DontMove (10).
    if (MouseLButton == 0) { draw_arrow(); return; }
    if (DontMoveFlag != 0)
        GL_DrawTexture(10, cx, cy, 24.0f, 24.0f, 0.0f, 0.0f, 1.0f, 1.0f, '\x01', '\x01');
    else
        GL_DrawTexture(3,  cx, cy, 24.0f, 24.0f, 0.0f, 0.0f, 1.0f, 1.0f, '\x01', '\x01');
}

// Mouse_Hover.cpp — IDA: FUN_004b0310 — Mouse_UpdateHoverTargets
// Per-frame mouse cursor billboard render + hover target determination.
//
// Called every frame. Two responsibilities:
//   1. Render the cursor as a 2D billboard sprite.
//   2. Determine which entity/item is under the cursor and store hover targets.
//
// ── Cursor billboard ──────────────────────────────────────────────────────────
// RenderTerrainTile(SelectXF, SelectYF, screenX, screenY, 1.0f, 1, 1):
//   Returns nonzero if cursor is visible/active.
// If visible, calls GL_SetBlendAdditive() (hide char anim sprite for cursor area),
// then RenderTerrainAlphaBitmap(type=8, x, y, sx, sy, color, 0, alpha) to draw the quad.
//   - States 2/4/5 (login/charselect/ingame): fixed size based on CursorFrameIndex
//   - States 1/3 (intro/loading): animated size using CursorFrameIndex oscillation
//
// ── Hover targets ─────────────────────────────────────────────────────────────
// After cursor render, sets hover indices:
//   SelectedItem = item on ground (-1=none)
//   SelectedNpc = NPC / shop entity (-1=none)
//   SelectedCharacter = mob or player entity (-1=none)
//   SelectedOperate = special object (-1=none)
//   Attacking = secondary hover (cleared if SelectedCharacter resets)
//
// Priority with Alt held (VK_MENU):
//   item-ground (ItemOnGround_HoverTest, IDA: FUN_004afa40) → NPC type 4 → mob type 0x22 → player type 1 → special
//
// Priority without Alt + swim/idle:
//   mob/player type 0x22 → type 1 → NPC type 4 → item-ground → special
//
// HashTable section (lines ~131-350 in original):
//   Anti-tamper XOR encode/decode block operating on CharacterMachinePtr (0x584-byte
//   char-data buffer). Hash table operations are
//   reference-count obfuscation — not game logic. Omitted from implementation.
//
// After hover detection: if hover target found and Attacking != -1,
//   calls FUN_004afb00() to process the pending click action.




// ─────────────────────────────────────────────────────────────────────────────

// IDA: FUN_004b0310
void Mouse_UpdateHoverTargets(void)
{
    // ── 1. Cursor billboard render ────────────────────────────────────────────
    // DESACTIVADO: el billboard 3D (sprite en el suelo del tile hovered) necesita
    // Terrain_RenderQuad, que leia BackTerrainHeight de un DWORD sin asignar
    // (arreglado: ahora usa BackTerrainHeight). Falta re-habilitarlo y verificarlo.
    // El cursor 2D (Cursor_Render) no depende de esto.
    #if 0
    if (SceneFlag == 2 || SceneFlag == 4 || SceneFlag == 5)
    {
        float color[3] = { 1.0f, 0.766f, 0.0f };
        char visible = RenderTerrainTile(SelectXF, SelectYF, 0, 0, 1.0f, 1, 1);
        if (visible != '\0') {
            GL_SetBlendAdditive();
            int frame = (SceneFlag == 2) ? 1 : (CursorFrameIndex + 1);
            float sz = (float)frame;
            RenderTerrainAlphaBitmap(8, TerrainPickPosX, TerrainPickPosY, sz, sz, color, 0, 1.0f);
        }
    }
    if (SceneFlag == 1 || SceneFlag == 3) {
        float color[3] = { 1.0f, 0.766f, 0.0f };
        char visible = RenderTerrainTile(SelectXF, SelectYF, 0, 0, 1.0f, 1, 1);
        if (visible != '\0') {
            GL_SetBlendAdditive();
            float base = (float)CursorFrameIndex + (float)CursorFrameIndex + 1.0f;
            float szX = ((int)base / 100) * 100 + 50.0f;
            float szY = ((int)base / 100) * 100 + 50.0f;
            RenderTerrainAlphaBitmap(8, szX, szY, base, base, color, 0, 1.0f);
        }
    }
    #endif

    // ── 2. Reset hover targets ────────────────────────────────────────────────

    // `SelectedCharacter >= 0` evita leer entity[+0x2fd] con indice -1 (estado inicial).
    if (m_bAutoAttack == '\0' || gMapManager.GetCurrentMap() == 6) {
        // Cursor disabled or spectator state
        SelectedCharacter = -1;
        Attacking = -1;
    } else if (SelectedCharacter >= 0 &&
               *(char *)(CharactersClient + EntityOffset(0x2fd) + SelectedCharacter * CHARACTER_STRIDE) == '\0' &&
               *(char *)(CharactersClient + SelectedCharacter * CHARACTER_STRIDE + 0x84) == '\x02') {
        // Current hover target is a valid alive monster.
        // Keep the original transient hover state.  Leaving this selected
        // after the cursor moves away turns later ground clicks into a basic
        // attack against the stale mob.
        // IDA sub_4B0310 L85-106 — el bloque de reset completo:
        //   if ( !m_bAutoAttack || World == 6 )      { SelectedCharacter = -1; Attacking = -1; }
        //   else if ( !target->Dead && target->Kind == 2 )
        //   {
        //       if ( Attacking == -1 || MouseLButton || MouseLButtonPush
        //         || MouseRButton || MouseRButtonPush || Hero->Dead )
        //           SelectedCharacter = -1;
        //   }
        //   else { Attacking = -1; SelectedCharacter = -1; }
        //
        // El clear NO es destructivo: el detect que viene justo despues
        // (`if (SelectedCharacter == -1) SelectedCharacter = sub_4AFDC0(...)`,
        // L326) lo vuelve a poblar con lo que haya bajo el cursor.  Por eso el
        // objetivo sigue al mouse en el original.
        //
        // Hacen falta los botones IZQUIERDO y DERECHO: con solo el derecho, clickeando
        // con el izquierdo el target queda pegado.  Direcciones (ida_xrefs_to):
        //                MouseLButton = 0x083A42C4 · MouseLButtonPush = 0x083A4124
        //                MouseRButton = 0x083A42AC · MouseRButtonPush = 0x083A42D0
        //                m_bAutoAttack = 0x00559C5C · Attacking = 0x00559C58
        if (Attacking == -1 ||
            MouseLButton != '\0' || MouseLButtonPush != 0 ||
            MouseRButton != '\0' || MouseRButtonPush != '\0' ||
            *(char *)&((CHARACTER*)(uintptr_t)(Hero))->Dead != '\0')
        {
            SelectedCharacter = -1;
        }
    } else if (SelectedCharacter >= 0) {
        // Current target is no longer valid (died or kind changed).
        Attacking = -1;
        SelectedCharacter = -1;
    }

    SelectedItem = -1;
    SelectedNpc = -1;
    SelectedOperate = -1;

    // ── 3. Hover target detection ─────────────────────────────────────────────

    if (MouseOnWindowFlag != '\0') goto process_click;

    {
        SHORT altState = Platform::GetInput().KeyState(0x12);  // VK_MENU = Alt
        if ((char)((unsigned short)altState >> 8) == (char)0x80)
        {
            // Alt held: item-on-ground first, then NPC, mob, player
            if (ItemPickedFlag == 0)
                SelectedItem = ItemOnGround_HoverTest();
            if (SelectedItem == -1) {
                SelectedNpc = Entity_SelectNearest(4);
                if (SelectedNpc == -1) {
                    SelectedCharacter = Entity_SelectNearest(0x22);
                    if (SelectedCharacter != -1) goto done;
                    SelectedCharacter = Entity_SelectNearest(1);
                    if (SelectedCharacter != -1) goto done;
                    SelectedOperate = SpecialObject_HoverTest();
                }
                goto check_click;
            }
            goto process_click;
        }

        // No Alt: check swim/idle move state
        unsigned char moveFlags = *(unsigned char *)&((CHARACTER*)(uintptr_t)(Hero))->Class & 7;
        if (moveFlags == 2 || moveFlags == 0)
        {
            // HashTable encode/decode block — anti-tamper obfuscation.
            // Operates on CharacterMachinePtr (XOR-encoded char data, 0x584 bytes).
            // Omitted per project policy (hash table operations are not game logic).
        }

        // Fallthrough to secondary hover scan
        {
            // Item range check (iStack_10 between 0x19 and 0x1c — from hash table result)
            // local_20 / local_1c adjust entity type priority based on equip slot range
        }

        // ── Secondary hover without second password ───────────────────────────
        if (Party_HPBar_HoverCheck() == '\0') {
            // IDA sub_4B0310 L315-351 (Alt SIN apretar): cadena de descarte
            // estricta, personaje -> personaje -> NPC -> ITEM -> mobiliario.  El
            // item solo se elige si el cursor no esta sobre ningun personaje ni NPC.
            // No adelantar el item: con un item debajo del monstruo el cursor mostraria el
            // de levantar en vez del de ataque (RenderCursor le da prioridad a
            // SelectedItem).  Con Alt APRETADO los items si van primero (rama de arriba, de IDA).
            //
            // Orden de los dos tipos de personaje (IDA L117-118 y L318-322): por
            // defecto monstruos (0x22) y despues jugadores (1); con un buff de
            // elfa activo (skills 26-28: curar, mas defensa, mas dano) se invierte,
            // para poder apuntarle a un jugador que tiene un monstruo detras.
            int firstKind = 0x22, secondKind = 1;
            if (Hero && CharacterAttribute) {
                const BYTE slot  = *(BYTE*)&((CHARACTER*)(uintptr_t)(Hero))->CurrentSkill;
                const BYTE skill = ((BYTE*)CharacterAttribute)[87 + slot];
                if (skill >= 26 && skill <= 28) { firstKind = 1; secondKind = 0x22; }
            }
            if (SelectedCharacter == -1) {
                SelectedCharacter = Entity_SelectNearest(firstKind);
                if (SelectedCharacter == -1) {
                    SelectedCharacter = Entity_SelectNearest(secondKind);
                    if (SelectedCharacter != -1) goto done;
                    SelectedNpc = Entity_SelectNearest(4);  // NPC
                    if (SelectedNpc == -1) {
                        if (ItemPickedFlag == 0)
                            SelectedItem = ItemOnGround_HoverTest();
                        if (SelectedItem == -1)
                            SelectedOperate = SpecialObject_HoverTest();
                    }
                    goto check_click;
                }
            }
            if (Attacking != -1) goto process_click;
        }
        else goto process_click;
    }

check_click:
    if (SelectedCharacter == -1) {
        Attacking = -1;
    }
    goto done;

process_click:
    Party_MatchEntityNames();

done:
    if (SelectedCharacter == -1)
        Attacking = -1;

}

// ── Mouse hover helpers ────────────────────────────────────────────────────────
// RenderTerrainTile @ 0x004F8480 — Terrain_TilePick(x,y,row,col,unused,stride,flag)
// Stores world coords + tile index, optionally renders a debug outline (GL_LINE_STRIP).
// For state 3 (combat target select), draws a filled quad and does mouse-ray intersection.
// Returns 1 if mouse ray intersects tile, 0 otherwise.
// IDA: RenderTerrainTile (0x004F8480)
int __cdecl RenderTerrainTile(int iparam_1, int iparam_2, int param_3, int param_4, float param_5, int param_6, int param_7) {
    float param_1 = *(float*)&iparam_1;
    float param_2 = *(float*)&iparam_2;
    *(float*)&TilePickMinX = param_1 * GridToWorldScale;
    *(float*)&TilePickMinY = param_2 * GridToWorldScale;
    TerrainTileIdxTL = param_4 * 0x100 + param_3;
    TerrainTileIdxTR = TerrainTileIdxTL + param_6;
    *(float*)&TilePickBufZ = (float)BackTerrainHeight[TerrainTileIdxTL];
    TilePickCornerBX = *(float*)&TilePickMinX + GridToWorldScale;
    TerrainTileIdxBR = (param_4 + param_6) * 0x100 + param_3;
    TerrainTileIdxBL = param_6 + TerrainTileIdxBR;
    TilePickCornerBZ = (float)BackTerrainHeight[TerrainTileIdxTR];
    TilePickCornerCY = *(float*)&TilePickMinY + GridToWorldScale;
    TilePickCornerCZ = (float)BackTerrainHeight[TerrainTileIdxBL];
    TilePickCornerDZ = (float)BackTerrainHeight[TerrainTileIdxBR];
    TilePickCornerBY = *(float*)&TilePickMinY;
    TilePickCornerCX = TilePickCornerBX;
    TilePickCornerDX = *(float*)&TilePickMinX;
    TilePickCornerDY = TilePickCornerCY;
    if (param_7 == 0) {
        if (((unsigned char)TerrainWallFlags[TerrainTileIdxTL] & 8) != 8)
            RenderTerrainFace(param_1, param_2, param_3, param_4, param_5);   // RenderTerrainFace(xf,yf,xi,yi,lodf)
        return 0;
    }
    char cVar1 = '\0';

    // [DIAG] one-shot per ~half second to see camera/ray
    {
        static DWORD s_lastTilePick = 0;
        DWORD now = Platform::GetTimer().Ticks();
        if (now - s_lastTilePick > 500) {
            s_lastTilePick = now;
            float* eye = (float*)&CameraRayOriginX_arr[0];
            float* tgt = (float*)&MouseRayEndPointStorage[0];
        }
    }
    if (EditFlag != 5) {
        GL_SetAlphaTest('\0');
        BufferedDraw::Color3f(0.0f, 0.0f, 0.0f);
        BufferedDraw::Begin(BufferedDraw::Primitive::LineStrip);
        // g_TilePickBuf[12] = 4 vec3 corners: iterar 4 (no el bound absoluto del binario).
        for (int i = 0; i < 4; ++i) {
            BufferedDraw::Vertex3fv(&g_TilePickBuf[i * 3]);
        }
        BufferedDraw::End();
        GL_ResetState();
    }
    float local_c[3];
    Triangle_ComputeNormal((float*)&TilePickMinX, &TilePickCornerBX, &TilePickCornerCX, local_c);
    unsigned int uVar2 = CollisionDetectLineToFace((float*)&CameraRayOriginX, (float*)&MouseRayEndPoint, 3,
                                       (float*)&TilePickMinX, &TilePickCornerBX, &TilePickCornerCX,
                                       &TilePickCornerDX, local_c, '\x01');
    cVar1 = (char)uVar2;
    if (cVar1 == '\0') {
        Triangle_ComputeNormal((float*)&TilePickMinX, &TilePickCornerCX, &TilePickCornerDX, local_c);
        uVar2 = CollisionDetectLineToFace((float*)&CameraRayOriginX, (float*)&MouseRayEndPoint, 3,
                              (float*)&TilePickMinX, &TilePickCornerCX, &TilePickCornerDX,
                              &TilePickCornerBX, local_c, '\x01');
        cVar1 = (char)uVar2;
    }
    if (cVar1 == '\x01') {
        *(float*)&SelectXF = param_1;
        *(float*)&SelectYF = param_2;
        TilePickResultFlag = 1;
    }
    if (EditFlag == 3) {
        bool draw = false;
        if (TargetSelectMode == 0) {
            if (((unsigned char)TerrainWallFlags[TerrainTileIdxTL] & 4) == 4) draw = true;
        } else if (TargetSelectMode == 2) {
            if (((unsigned char)TerrainWallFlags[TerrainTileIdxTL] & 1) == 1) draw = true;
        }
        if (draw) {
            GL_DisableDepthTest();
            GL_SetBlendSrcOver('\x01');
            GL_SetAlphaTest('\0');
            BufferedDraw::Begin(BufferedDraw::Primitive::TriangleFan);
            BufferedDraw::Color4f(1.0f, 0.0f, 0.0f, 0.3f);
            // g_TilePickBuf[12] holds exactly 4 vec3 corners (no el bound absoluto
            // 0x7feb288 del binario).
            for (int i = 0; i < 4; ++i) {
                BufferedDraw::Vertex3fv(&g_TilePickBuf[i * 3]);
            }
            BufferedDraw::End();
            GL_ResetState();
        }
    }
    (void)param_5;
    return (int)(unsigned char)cVar1;
}

// Map_InitRayCast @ 0x00512D30 — Map_InitRayCast: init ray t_max to ~1.03e7
// IDA-ported: single store. RayCastClosestT is the raycast t_max sentinel
// used by CollisionDetectLineToFace (CollisionDetectLineToFace) to accept nearer hits only.
// Original binary stores raw bits 0x4B1DCD65 (= 10367333.0f) into the float.
void Map_InitRayCast()
{
    *(DWORD*)&RayCastClosestT = 0x4B1DCD65;  // ≈ 1.0367e7f — far-plane sentinel
}


// Entity_SelectNearest @ 0x004AFDC0
// Two-pass entity scan: (1) sets +0x58 visible-flag and +0x64..6f RGB tint per entity type;
// (2) finds the nearest entity (matching mask bits at +0x84) to the camera and syncs
// party HP bar ID arrays.  Returns the entity index of the nearest match, or -1.
// IDA: FUN_004afdc0
int __cdecl Entity_SelectNearest(int param_1_int)
{
    byte param_1 = (byte)param_1_int;
    bool bVar17 = (SceneFlag == 4);  // SceneFlag == CharSelect

    // Pass 1: set highlight flags and color tints for visible entities
    byte *pbVar4 = (byte *)(CharactersClient + 0x84);
    for (int loop1 = 400; loop1 != 0; loop1--, pbVar4 += CHARACTER_STRIDE) {
        if (((*pbVar4 & param_1) == *pbVar4) && (pbVar4[-0x84] != 0) && (pbVar4[EntityOffset(0x160) - 0x84] != 0) &&
            (FloatZeroB < *(float *)(pbVar4 + EntityOffset(0x168) - 0x84))) {
            pbVar4[0x58] = 1;
            float r, g, b;
            switch (*(short *)(pbVar4 + EntityOffset(0x1BE) - 0x84)) {
            case 0:  r =  0.2f; g =  0.2f; b =  0.2f; break;
            case 1:  r = -0.4f; g = -0.4f; b = -0.4f; break;
            case 2:  r =  0.2f; g = -0.6f; b = -0.6f; break;
            case 3:  r =  1.5f; g =  1.5f; b =  1.5f; break;
            case 4:  r =  0.3f; g =  0.2f; b = -0.5f; break;
            default: r =  0.0f; g =  0.0f; b =  0.0f; break;
            }
            if (pbVar4[EntityOffset(0x2EA) - 0x84] > 5) { r = -0.4f; g = -0.4f; b = -0.4f; }
            *(float *)(pbVar4 + 0x64) = r;
            *(float *)(pbVar4 + 0x68) = g;
            *(float *)(pbVar4 + 0x6c) = b;
        }
    }

    // Pass 2: entre las entidades cuya OBB corta el rayo del mouse, gana la mas
    // cercana a la camara (ver abajo).
    float best_perp = 1e12f;
    int   best_idx  = -1;
    int   ent_idx   = 0;
    // DIAG: rate-limited per slot, log filter rejection reasons
    static DWORD s_lastFilt[5] = {0,0,0,0,0};
    bool diagFilt = (SceneFlag == 4);

    for (int ofs = 0; ofs < 400 * CHARACTER_STRIDE; ofs += CHARACTER_STRIDE, ent_idx++) {
        char *ent = (char *)(ofs + CharactersClient);
        if (diagFilt && ent_idx < 5) {
            DWORD now = Platform::GetTimer().Ticks();
            if (now - s_lastFilt[ent_idx] > 1000) {
                s_lastFilt[ent_idx] = now;
            }
        }
        if ((*ent == '\0') || (*(char *)&AsObject(ent)->Visible == '\0') ||
            (!(FloatZeroB < AsObject(ent)->Alpha)) || (ent[EntityOffset(0x2fd)] != '\0'))
            continue;

        // Party name matching for DarkLord entities
        if ((AsObject(ent)->Type == 0x186) && (*(char *)&AsObject(ent)->Kind == '\x01') && (0 < (int)PartyNumber)) {
            char *slot = (char *)&LegacyParty;
            for (int pi = 0; pi < (int)PartyNumber; pi++, slot += 0x24) {
                if (*(int *)(slot + 0x1c) == -2) {
                    const char *eName = EntityName::Get(ent);
                    size_t sVar7 = strlen(eName);
                    const char *slotName = Party_NameOf(slot);
                    size_t m     = strlen(slotName);
                    if (m > sVar7) sVar7 = m;
                    if (sVar7 == 0) sVar7 = 1;
                    *(int *)(slot + 0x20) = 0;
                    if (strncmp(slotName, eName, sVar7) == 0) {
                        *(int  *)(slot + 0x1c) = ent_idx;
                        *(DWORD *)(slot + 0x20) = *(DWORD *)(ent + 0x78);
                        break;
                    }
                }
            }
        }

        // Visibility + nearest check
        if ((!bVar17) && (ent == (char *)Hero)) continue;
        if ((*(char *)&AsObject(ent)->Kind & param_1) != *(char *)&AsObject(ent)->Kind) continue;

        // IDA sub_4AFDC0 L38-52: test del RAYO del mouse contra la OBB de la
        // entidad (o+0x130, 12 floats que llena Calc_RenderObject) con
        // sub_513260, y gana la MAS CERCANA A LA CAMARA.
        {
            float box[12];
            memcpy(box, (const void*)(ent + EntityOffset(0x130)), sizeof(box));
            if (!Collision_SegmentToOBB((float*)&CameraRayOriginX, (float*)&MouseRayEndPoint, box))
                continue;

            const float dy = AsObject(ent)->Position[1] - CameraPositionY;   // CameraPosition[1]
            const float dz = AsObject(ent)->Position[2] - CameraPositionZ;   // CameraPosition[2]
            const float dx = AsObject(ent)->Position[0] - CameraPositionX;   // CameraPosition[0]
            const float d2 = dz * dz + dy * dy + dx * dx;
            if (!(d2 < best_perp)) continue;

            // Filtro de techos (IDA L~115-131): en Lorencia (World 0) una entidad
            // sobre un tile 4, y en Devias (World 2) sobre un tile 3, solo se
            // puede elegir si el heroe esta en ese mismo tipo de tile.
            // `World` es el indice de mapa.
            const int map = (int)gMapManager.GetCurrentMap();
            if (map == 0 || map == 2) {
                int tx = (int)AsObject(ent)->Position[0] / 100;
                int ty = (int)AsObject(ent)->Position[1] / 100;
                if (tx < 0) tx = 0; if (tx > 255) tx = 255;
                if (ty < 0) ty = 0; if (ty > 255) ty = 255;
                const unsigned char tile = TerrainMappingLayer1[tx + (ty << 8)];   // TerrainMappingLayer1
                const unsigned char roof = (map == 0) ? 4 : 3;
                if (tile == roof && (DWORD)tile != WorldMapType)           // HeroTile
                    continue;
            }
            best_perp = d2;
        }

        best_idx  = ent_idx;
    }

    // Pass 3: sync party HP bar entity IDs by player name
    if (0 < (int)PartyNumber) {
        int *piVar12 = (int *)((char *)&LegacyParty + 0x1c);
        for (int pi = 0; pi < (int)PartyNumber; pi++, piVar12 += 9) {
            if (*piVar12 < 0) {
                const char *playerName = EntityName::Get(Hero);
                const char *partyName  = Party_NameOf(piVar12 - 7);
                size_t n = strlen(playerName);
                size_t m = strlen(partyName);
                size_t sVar7 = (n < m) ? m : n;
                if (sVar7 == 0) sVar7 = 1;
                piVar12[1] = 0;
                int cmp = strncmp(partyName, playerName, sVar7);
                // IDA sub_4AFDC0 L250: -3 = el héroe, -1 = miembro fuera del viewport.
                *piVar12 = (cmp != 0) ? -1 : -3;
            }
        }
    }
    return best_idx;
}

// ItemOnGround_HoverTest @ 0x004AFA40
// DESVIACION: el path fiel (sub_4AFA40) hace un test de rayo contra la OBB del
// item con `sub_513260` (Collision_SegmentToOBB, ya portado); aca se elige el
// item cuya posicion de PANTALLA esta mas cerca del cursor (umbral ~24 px).  Si
// el hover de items se comporta distinto al original, ese es el cambio a hacer.
//
// El pool GroundItemPool es 1000x0x204; layout por slot (base = pool + i*0x204):
//   base+72   active flag
//   base+424  visible flag (lo setea el render)
//   base+16/20  world X/Y del item
//   base+164/166  posicion de pantalla (short, la escribe el render)
//   base+304/308/312  light color (0.2 normal, 1.5 al hover)
// IDA: FUN_004afa40
int __cdecl ItemOnGround_HoverTest(void)
{
    BYTE* pool = (BYTE*)&GroundItemPool[0];

    // Pass 1: atenuar todos los items activos + visibles.
    for (int i = 0; i < 1000; ++i) {
        BYTE* base = pool + i * GROUND_ITEM_STRIDE;
        if (base[72] && base[72 + EntityOffset(0x160)]) {
            *(DWORD*)(base + 304) = 0x3E4CCCCD;   // 0.2f
            *(DWORD*)(base + 308) = 0x3E4CCCCD;
            *(DWORD*)(base + 312) = 0x3E4CCCCD;
        }
    }

    // Pass 2: item cuya posición de pantalla (v1+92/94, la computa el render con
    // World_ToScreen) esté cerca del cursor. Screen-space, sin picker de terreno
    // (que dibujaba la cuadrícula). Umbral generoso ~24 px (el modelo del item
    // es chico en el suelo).
    int mouseX = (int)MouseX;
    int mouseY = (int)MouseY;
    int best = -1, bestD = 24 * 24 + 1;
    for (int i = 0; i < 1000; ++i) {
        BYTE* base = pool + i * GROUND_ITEM_STRIDE;
        if (base[72] && base[72 + EntityOffset(0x160)]) {
            int sx = *(short*)(base + 72 + 92);   // = v1+92
            int sy = *(short*)(base + 72 + 94);
            int dx = sx - mouseX, dy = sy - mouseY;
            int d = dx * dx + dy * dy;
            if (d < bestD) { bestD = d; best = i; }
        }
    }
    if (best >= 0) {
        BYTE* base = pool + best * GROUND_ITEM_STRIDE;
        *(DWORD*)(base + 304) = 0x3FC00000;   // 1.5f (highlight)
        *(DWORD*)(base + 308) = 0x3FC00000;
        *(DWORD*)(base + 312) = 0x3FC00000;
    }
    return best;
}

// SpecialObject_HoverTest @ 0x004B0240 (sub_4B0240)
// Pick de los objetos "operables" del mundo -- sillas, bancos, barandas y los
// orbes de Noria.  La lista la arma `sub_4FF580` desde `CreateObject` (200
// entradas de 12 bytes en OperateEntryPool: [0] activo, [2] puntero al objeto) y el
// indice que devuelve esta funcion va a `SelectedOperate`, que leen
// `RenderCursor` (para cambiar el cursor) y `Player_InputTick` (para encolar
// MOVEMENT_OPERATE = sentarse / apoyarse / flotar).
//
// Pasada 1: baja la luz de todos los operables visibles a 0.2.
// Pasada 2: el primero cuya OBB (objeto+0x130, la que deja Calc_RenderObject)
//           corte el rayo del mouse se ilumina a 1.5 y se devuelve su indice.
//
// El array esta dimensionado en globals.cpp (0x960 = 200 x 12) y se acota con
// `sizeof`, no con el bound absoluto 0x83A2CD0 del binario.
int __cdecl SpecialObject_HoverTest(void)
{
    const int stride = 0xc;
    const int slots  = (int)(sizeof(OperateEntryPool) / stride);

    // Pasada 1 - apagar el resalte de todos.
    for (int i = 0; i < slots; ++i) {
        char *e   = &OperateEntryPool[i * stride];
        intptr_t   obj = (intptr_t)g_OperateObjects[i];
        if (e[0] == 0 || obj == 0) continue;
        if (*(char *)&((OBJECT*)(uintptr_t)(obj))->Visible == 0) continue;   // no visible este frame
        *(DWORD *)(obj + 0xe8) = 0x3e4ccccd;             // 0.2f
        *(DWORD *)(obj + 0xec) = 0x3e4ccccd;
        *(DWORD *)(obj + 0xf0) = 0x3e4ccccd;
    }

    // Pasada 2 - el primero que corte el rayo del mouse.
    for (int i = 0; i < slots; ++i) {
        char *e   = &OperateEntryPool[i * stride];
        intptr_t   obj = (intptr_t)g_OperateObjects[i];
        if (e[0] == 0 || obj == 0) continue;
        if (*(char *)&((OBJECT*)(uintptr_t)(obj))->Visible == 0) continue;

        float box[12];
        memcpy(box, (const void *)(obj + EntityOffset(0x130)), sizeof(box));

        if (Collision_SegmentToOBB((float *)&CameraRayOriginX, (float *)&MouseRayEndPoint, box)) {
            *(DWORD *)(obj + 0xe8) = 0x3fc00000;         // 1.5f -- resalte
            *(DWORD *)(obj + 0xec) = 0x3fc00000;
            *(DWORD *)(obj + 0xf0) = 0x3fc00000;
            return i;
        }
    }
    return -1;
}
// FUN_004afb00 — implemented in src/Party_NameMatch.cpp (Party_MatchEntityNames)
// Party_HPBar_HoverCheck @ 0x004E5980 — Party_HPBar_HoverCheck(void)
// Iterates the party HP bar array (LegacyPartySlotArray, stride 0x24 = 9 uints) and checks
// if the mouse cursor (MouseX, MouseY) is within any party member's
// screen rect. Sets SelectedCharacter (hover entity index) and returns 1 if hovering.
// SecondPassword UI state flags (PartyOpened..130) control which X position band is used.
// Anti-tamper HashTable blocks in the loop are skipped — only position comparison kept.
char __cdecl Party_HPBar_HoverCheck(void)
{
    if (PartyOpened != '\0') return 0;

    // El HUD dibuja esta columna desde GetScreenWidth; compartir su origen
    // evita mantener una segunda lista de combinaciones de paneles abiertos.
    const int local_20 = GetScreenWidth();

    float local_14 = (float)local_20 - 50.0f;   // left edge of HP bar column
    float local_24 = 5.0f;                              // top of first bar (Y)
    char result = 0;

    UINT  uVar7 = *(BYTE*)&((CHARACTER*)(uintptr_t)(Hero))->Class & 7;  // clase del heroe (c->Class & 7)
    UINT *puVar5 = (UINT*)&LegacyPartySlotArray;                // party slot base (stride 9 uints = 0x24)

    for (int i = 0; i < (int)PartyNumber; i++, puVar5 += 9) {
        // IDA L83-210: sólo los índices >= 0 se pueden señalar, y sólo para
        // DW o elfa; la fila baja 19 px para esos y para los -1, no para el
        // héroe sin resolver (-3).
        if (*puVar5 >= 0x80000000) {
            if ((int)*puVar5 == -1) local_24 += PartyHpRowHeight;
            *puVar5 = 0xfffffffe;
            continue;
        }
        if (uVar7 == 2 || uVar7 == 0) {
            // [HashTable obfuscation block skipped — anti-tamper, not game logic]

            // Get entity stat ID for this party slot
            UINT pVal = (UINT)*(BYTE*)((UINT)*(BYTE*)&((CHARACTER*)(uintptr_t)(Hero))->CurrentSkill + 0x57 + (char*)CharacterAttributePtr);

            // Check if entity type is a hoverable icon (0x1a/0x1b/0x1c/0xf/0x10)
            bool bTypeOk = (pVal == 0x1a || pVal == 0x1b || pVal == 0x1c ||
                            pVal == 0xf  || pVal == 0x10);

            // Check mouse position within screen rect
            float mouseX = (float)MouseX;
            float mouseY = (float)MouseY;
            bool bPosOk = (mouseX >= local_14 - 3.0f) &&
                          (mouseX <= local_14 + 50.0f) &&
                          (mouseY >= local_24) &&
                          (mouseY <= local_24 + PartyHpRowHeight);

            if (bTypeOk && bPosOk) {
                result = 1;
                SelectedCharacter = *puVar5;
            }
        }
        local_24 += PartyHpRowHeight;
        *puVar5 = 0xfffffffe;
    }
    return result;
}
// Chat_InputTick — implemented in src/Chat_InputTick.cpp
