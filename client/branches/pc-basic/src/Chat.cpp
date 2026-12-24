// Chat.cpp — merged from Chat.cpp, Chat_CommandParser.cpp, Chat_Log.cpp, Chat_Send.cpp, Chat_Bubbles.cpp, Chat_Gestures.cpp, Chat_InputTick.cpp, ChatHistory.cpp, ChatListBox.cpp.

#include <cstdint>
#include "stdafx.h"
#include "EntityName.h"
#include "NetText.h"
#include "ChatTypes.h"
#include "TextCore.h"
#include "Gfx.h"
#include "Text.h"
#include "UserSettings.h"
#include "globals.h"
#include "functions.h"
#include "ChatListBox.h"
#include "MuEmu.h"
#include "Net.h"
#include "Camera.h"
#include <string>
#include <initializer_list>
#include "Model_CustomAnim.h"
#include "EmoteSound.h"
#include "Window.h"
#include <cstdio>
#include <cstdlib>
#include "ChatHistory.h"
#include "Party.h"
#include "IInput.h"
#include "ContentCatalog.h"
#include "EventTimer.h"
#include <cstring>
#include "EmoteMenu.h"
#include "NetRecv.h"
#include "ITimer.h"
#include "structs.h"
#include <new>

// Chat.cpp
// In-game chat log rendering and message management.
//
// UI_RenderText @ 0x0047f650 — Chat_DrawEntry
// UI_RenderInputField @ 0x0047f0b0 — Chat_DrawField
// UI_AddNotice @ 0x0047fae0 — Chat_AddMessage
// UI_RenderNotices @ 0x0047fce0 — Chat_DrawMessages
// UI_RenderChatLogOverlay @ 0x00480980 — UI_DrawPlayerList
// UI_TickHoverBubbles @ 0x004821a0 — UI_TickTooltips
// Chat_ValidateInputCommand @ 0x00513570 — Chat_ValidateCommand
//
// Chat message ring buffer: SystemChatBuffer, 6 slots × 0x108 bytes each
//   Slot layout: [0x100] char name[], [0x104] flags byte, [0x108] next slot
// Current message count: SystemChatCount (max 6)
// Chat scroll timer: NoticeTime (reset to 300 on new message)


// ─────────────────────────────────────────────────────────────────────────────
// ScaleGlobalTextSize — corrige el patrón `lVar = __ftol();` de Ghidra.
//
// Ghidra dejó en varias funciones de este archivo llamadas a `__ftol()` SIN
// ARGUMENTOS, que en C leen basura del tope de la pila x87. En el binario real
// son la conversión del resultado de una división FPU. Verificado contra IDA
// (RenderText 0x47F650, RenderNotices 0x47FCE0 — ambas idénticas):
//
//     GetTextExtentPointA(m_hFontDC, pszText, len, &TextSize);
//     TextSize.cx = (long long)((double)TextSize.cx / g_fScreenRate_x);
//     TextSize.cy = (long long)((double)TextSize.cy / g_fScreenRate_y);
//
// `TextSize` es el par de globals (lpsz_07e113d0 = cx, TextExtentCy = cy);
// ScreenRateX = g_fScreenRate_x, ScreenRateY = g_fScreenRate_y.
//
// Impacto del bug: cualquier layout que dependa del ancho medido quedaba con
// basura. El caso visible fue el caret `_` del input de chat, que se dibuja en
// `x + lpsz_07e113d0->cx` y por eso quedaba siempre pegado al inicio.
// Guarda contra rate 0 (sin inicializar) para no dividir por cero.
static void ScaleGlobalTextSize(void)
{
    float rx = gWindow.GetScreenRateX(), ry = gWindow.GetScreenRateY();
    if (rx <= 0.0f) rx = 1.0f;
    if (ry <= 0.0f) ry = 1.0f;
    g_TextExtent07E113D0.cx = (LONG)((double)g_TextExtent07E113D0.cx / (double)rx);
    TextExtentCy = (LONG)((double)(LONG)TextExtentCy / (double)ry);
}


// FUN_0047F650 @ 0x0047F650 (IDA)
// UI_RenderText — Chat_DrawEntry
// Draws one chat entry at screen (param_1, param_2) with text param_3.
// param_4: max pixel width (truncates lpsz_07e113d0 if exceeded)
// param_5: style (1=normal, 2=bold via UI_DrawText style param)
// param_6: extra param forwarded to UI_DrawText
// Returns packed (width, height) in two halves of undefined8.
undefined8 __cdecl
// IDA: FUN_0047F650
UI_RenderText(undefined4 param_1,undefined4 param_2,LPCSTR param_3,LPSIZE param_4,char param_5,
            undefined4 param_6)
{
  int c;
  const int maxWidth = (int)(intptr_t)param_4;

  c = Platform::TextLength(param_3);
  UI_DrawText(param_1,param_2,(char*)param_3,maxWidth,(param_5 != '\0') + 1,param_6, (size_t)c + 1);
  LPSIZE lpsz = &g_TextExtent07E113D0;
  gFont.MeasureText(gFont.GetTextDC(),param_3,c,lpsz);
  if ((0 < maxWidth) && (maxWidth < g_TextExtent07E113D0.cx)) {
    g_TextExtent07E113D0.cx = maxWidth;
  }
  // IDA RenderText @0x47F650: TextSize.cx /= g_fScreenRate_x; .cy /= g_fScreenRate_y;
  ScaleGlobalTextSize();
  // IDA devuelve &TextSize; el CONCAT44 con lVar1>>32 era ruido de Ghidra
  // (par de registros del retorno de 64 bits).
  return (undefined8)(uintptr_t)&g_TextExtent07E113D0;
}


// FUN_0047F0B0 @ 0x0047F0B0 (IDA)
// UI_RenderInputField — Chat_DrawField
// Draws an input field character at (param_1, param_2) for field index param_3.
// Masks characters with '*' if field type is password (InputFieldFlags[param_3]==1).
// Shows partial mask (first 7 chars visible) for type 2.
// Also draws a blinking '_' or IME composition after the active field.
// IDA: FUN_0047F0B0
void __cdecl UI_RenderInputField(int x, undefined4 y, int index)
{
    // IDA 0x47F0B0: sub esp,100h; Text starts at [esp+10h] after
    // four register pushes. This is ONE 256-byte array, not independent
    // local_100/local_fc/local_fa/auStack_f9 variables whose order MSVC can change.
    char text[256];
    const char* input = InputTextBuffers[index];
    const char hide = InputFieldFlags[index];
    m_dwTextColor = 0xffd2e6ff;
    SetBackgroundTextColor = 0;

    if (hide == 1 || hide == 2) {
        // DESVIACION (Fase 4, texto Unicode): un '*' por letra visible, no por
        // byte; el prefijo visible del modo 2 (IDA: 7 bytes) se corta sin
        // partir una letra.
        const char* value = input;
        size_t shown = hide == 2 ? TextEngine::FitBytes(value, 7) : 0;
        memcpy(text, input, shown);
        size_t i = shown;
        const size_t stars = TextEngine::ClusterCount(value + shown);
        for (size_t n = 0; n < stars && i + 1 < sizeof(text); ++n) text[i++] = '*';
        text[i] = 0;
    } else {
        strcpy(text, input);
    }

    const int width = (int)LegacyInputTextWidth;
    UI_DrawText(x, y, text, width, 1, 0, sizeof(text));
    gFont.MeasureText(gFont.GetTextDC(), text, Platform::TextLength(text), &g_TextExtent07E113D0);
    if (width > 0 && g_TextExtent07E113D0.cx > width)
        g_TextExtent07E113D0.cx = width;
    ScaleGlobalTextSize();

    if (index == ActiveInputIndex) {
        const DWORD frame = CaretBlinkCounter;
        if ((frame & 1) == 0) {
            // IDA 0x47F25B: lea esi, InputTextIME[index*4]. Taking
            // &DbcsHighBytes would multiply by the whole 40-byte array again.
            const char* cursor = DbcsHighBytes + index * 4;
            size_t cursorCapacity = 4;
            if (*cursor == 0) { cursor = "_"; cursorCapacity = 2; }
            else if (hide == 1) { cursor = "**"; cursorCapacity = 3; }
            UI_DrawText(x + g_TextExtent07E113D0.cx, y, (char*)cursor, 0, 1, 0, cursorCapacity);
            gFont.MeasureText(gFont.GetTextDC(), cursor, Platform::TextLength(cursor), &g_TextExtent07E113D0);
            ScaleGlobalTextSize();
        }
    }
}


// FUN_0047FAE0 @ 0x0047FAE0 (IDA)
// UI_AddNotice — Chat_AddMessage
// Appends a chat message string param_1 (with flag param_2) to the ring buffer.
// Ring buffer: SystemChatBuffer, 6 slots × 0x108 bytes.
// If count > 5: shifts buffer down (oldest discarded). Handles long lines by
// splitting via CutText into first/overflow parts.
// Resets scroll timer NoticeTime to 300.
// IDA: FUN_0047FAE0
void __cdecl UI_AddNotice(char *param_1,unsigned char param_2)
{
    // IDA: CreateNotice (0x0047FAE0).  Aviso azul del centro: 6 slots de 264
    // bytes (texto en +0, color en +260).  Si el texto mide 256 px o mas se
    // parte con CutText: la primera mitad va al slot actual y la segunda al
    // siguiente, los dos con el mismo color.
    if (!param_1) return;
    char *notice = (char *)&SystemChatBuffer[0];

    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
    SIZE sz = {0, 0};
    gFont.MeasureText(gFont.GetTextDC(), param_1, Platform::TextLength(param_1), &sz);

    auto shiftUp = [notice]() {
        for (int s = 0; s < 5; ++s) {
            char *dst = notice + s * 264;
            dst[260] = dst[524];
            strcpy(dst, dst + 264);
        }
    };

    int cur = SystemChatCount;
    if (cur > 5) {
        SystemChatCount = 5;
        shiftUp();
        cur = SystemChatCount;
    }
    notice[264 * cur + 260] = (char)param_2;

    const char *text = param_1;
    char *dst;
    char text1[256], text2[256];
    if (sz.cx >= 256) {
        CutText(param_1, text1, text2, (int)strlen(param_1));
        int next = SystemChatCount + 1;
        strcpy(notice + 264 * SystemChatCount, text2);
        if (next > 5) {
            next = 5;
            shiftUp();
        }
        notice[264 * next + 260] = (char)param_2;
        dst = notice + 264 * next;
        SystemChatCount = next + 1;
        text = text1;
    } else {
        dst = notice + 264 * cur;
        SystemChatCount = cur + 1;
    }
    NoticeTime = 300;          // NoticeTime
    strcpy(dst, text);
    return;
#if 0
    // Original Ghidra body kept disabled for reference:
  char cVar1;
  int iVar2;
  int iVar3;
  uint uVar4;
  uint uVar5;
  char *pcVar6;
  char *pcVar7;
  char *pcVar8;
  char *pcVar9;
  tagSIZE *lpsz;
  tagSIZE local_208;
  char local_200 [256];
  char local_100 [256];

  gFont.SelectFont(gFont.GetTextDC(),(HGDIOBJ)gFont.GetFont(FONT_BOLD));
  lpsz = &local_208;
  iVar2 = Platform::TextLength(param_1);
  gFont.MeasureText(gFont.GetTextDC(),param_1,iVar2,lpsz);
  if (5 < SystemChatCount) {
    SystemChatCount = 5;
    pcVar6 = (char *)&SystemChatBuffer;
    do {
      pcVar8 = pcVar6 + 0x108;
      pcVar6[0x104] = pcVar6[0x20c];
      uVar4 = 0xffffffff;
      pcVar7 = pcVar8;
      do {
        pcVar9 = pcVar7;
        if (uVar4 == 0) break;
        uVar4 = uVar4 - 1;
        pcVar9 = pcVar7 + 1;
        cVar1 = *pcVar7;
        pcVar7 = pcVar9;
      } while (cVar1 != '\0');
      uVar4 = ~uVar4;
      pcVar7 = pcVar9 + -uVar4;
      for (uVar5 = uVar4 >> 2; uVar5 != 0; uVar5 = uVar5 - 1) {
        *(undefined4 *)pcVar6 = *(undefined4 *)pcVar7;
        pcVar7 = pcVar7 + 4;
        pcVar6 = pcVar6 + 4;
      }
      for (uVar4 = uVar4 & 3; uVar4 != 0; uVar4 = uVar4 - 1) {
        *pcVar6 = *pcVar7;
        pcVar7 = pcVar7 + 1;
        pcVar6 = pcVar6 + 1;
      }
      pcVar6 = pcVar8;
    } while ((int)pcVar8 < 0x7db8600);
  }
  iVar2 = SystemChatCount;
  iVar3 = SystemChatCount * 0x108;
  (&NoticeSlotFlags)[iVar3] = param_2;
  if (0xff < local_208.cx) {
    uVar4 = 0xffffffff;
    pcVar6 = param_1;
    do {
      if (uVar4 == 0) break;
      uVar4 = uVar4 - 1;
      cVar1 = *pcVar6;
      pcVar6 = pcVar6 + 1;
    } while (cVar1 != '\0');
    CutText((undefined4 *)param_1,local_100,(undefined4 *)local_200,~uVar4 - 1);
    uVar4 = 0xffffffff;
    iVar2 = SystemChatCount + 1;
    pcVar6 = local_200;
    do {
      pcVar8 = pcVar6;
      if (uVar4 == 0) break;
      uVar4 = uVar4 - 1;
      pcVar8 = pcVar6 + 1;
      cVar1 = *pcVar6;
      pcVar6 = pcVar8;
    } while (cVar1 != '\0');
    uVar4 = ~uVar4;
    pcVar6 = pcVar8 + -uVar4;
    pcVar8 = (char *)(&SystemChatBuffer + SystemChatCount * 0x42);
    for (uVar5 = uVar4 >> 2; uVar5 != 0; uVar5 = uVar5 - 1) {
      *(undefined4 *)pcVar8 = *(undefined4 *)pcVar6;
      pcVar6 = pcVar6 + 4;
      pcVar8 = pcVar8 + 4;
    }
    for (uVar4 = uVar4 & 3; uVar4 != 0; uVar4 = uVar4 - 1) {
      *pcVar8 = *pcVar6;
      pcVar6 = pcVar6 + 1;
      pcVar8 = pcVar8 + 1;
    }
    if (5 < iVar2) {
      iVar2 = 5;
      pcVar6 = (char *)&SystemChatBuffer;
      do {
        pcVar8 = pcVar6 + 0x108;
        pcVar6[0x104] = pcVar6[0x20c];
        uVar4 = 0xffffffff;
        pcVar7 = pcVar8;
        do {
          pcVar9 = pcVar7;
          if (uVar4 == 0) break;
          uVar4 = uVar4 - 1;
          pcVar9 = pcVar7 + 1;
          cVar1 = *pcVar7;
          pcVar7 = pcVar9;
        } while (cVar1 != '\0');
        uVar4 = ~uVar4;
        pcVar7 = pcVar9 + -uVar4;
        for (uVar5 = uVar4 >> 2; uVar5 != 0; uVar5 = uVar5 - 1) {
          *(undefined4 *)pcVar6 = *(undefined4 *)pcVar7;
          pcVar7 = pcVar7 + 4;
          pcVar6 = pcVar6 + 4;
        }
        for (uVar4 = uVar4 & 3; uVar4 != 0; uVar4 = uVar4 - 1) {
          *pcVar6 = *pcVar7;
          pcVar7 = pcVar7 + 1;
          pcVar6 = pcVar6 + 1;
        }
        pcVar6 = pcVar8;
      } while ((int)pcVar8 < 0x7db8600);
    }
    param_1 = local_100;
    iVar3 = iVar2 * 0x108;
    (&NoticeSlotFlags)[iVar3] = param_2;
  }
  SystemChatCount = iVar2 + 1;
  uVar4 = 0xffffffff;
  do {
    pcVar6 = param_1;
    if (uVar4 == 0) break;
    uVar4 = uVar4 - 1;
    pcVar6 = param_1 + 1;
    cVar1 = *param_1;
    param_1 = pcVar6;
  } while (cVar1 != '\0');
  uVar4 = ~uVar4;
  NoticeTime = 300;
  pcVar6 = pcVar6 + -uVar4;
  pcVar8 = (char *)((int)&SystemChatBuffer + iVar3);
  for (uVar5 = uVar4 >> 2; uVar5 != 0; uVar5 = uVar5 - 1) {
    *(undefined4 *)pcVar8 = *(undefined4 *)pcVar6;
    pcVar6 = pcVar6 + 4;
    pcVar8 = pcVar8 + 4;
  }
  for (uVar4 = uVar4 & 3; uVar4 != 0; uVar4 = uVar4 - 1) {
    *pcVar8 = *pcVar6;
    pcVar6 = pcVar6 + 1;
    pcVar8 = pcVar8 + 1;
  }
  return;
#endif
}


// FUN_0047FCE0 @ 0x0047FCE0 (IDA)
// UI_RenderNotices — Chat_DrawMessages
// Renders all system/global messages from SystemChatBuffer in the 2D overlay.
// Iterates up to 6 slots starting at y=300, spacing 13 pixels.
// Colour: m_dwTextColor/80 set per-slot based on flag byte [0x104].
// Also measures text extent for cursor/scroll calculations.
// IDA: FUN_0047FCE0
void UI_RenderNotices(void)
{
    // DESVIACION (DLL Antilag, ret en 0x0047FCE0): sin interfaz no hay avisos.
    if (gUserSettings.GetAntilag(ANTILAG_INTERFACE)) return;
  // SystemChatBuffer tiene 6 slots × 0x108: se recorre con un contador explícito
  // de 6 iteraciones, no con el bound literal del binario (`< 0x7db8708`).
  int iVar1;
  LPCSTR lpString;
  int iVar2;
  longlong lVar3;
  tagSIZE *lpsz;
  LPSIZE lpsz_00;
  tagSIZE local_8;

  GL_SetBlendSrcOver('\x01');
  gFont.SelectFont(gFont.GetTextDC(),(HGDIOBJ)gFont.GetFont(FONT_BOLD));
  Gfx::Color3f(1.0f, 1.0f, 1.0f);
  iVar2 = 300;
  lpString = (LPCSTR)&SystemChatBuffer[0];
  for (int slot = 0; slot < 6; ++slot) {
    SetBackgroundTextColor = 0x80000000;
    if (lpString[0x104] == '\0') {
      m_dwTextColor = ((4 < (int)BlinkFrameCounter % 10) - 1 & 0x81000000) - 0xaf3701;
    }
    else {
      m_dwTextColor = -0x37009c;
    }
    lpsz = &local_8;
    iVar1 = Platform::TextLength(lpString);
    gFont.MeasureText(gFont.GetTextDC(),lpString,iVar1,lpsz);
    iVar1 = iVar2;
    if (g_bUseChatListBox == 1) {
      iVar1 = iVar2 + -0x118;
    }
    UI_DrawText(0x140 - ((uint)(local_8.cx * 0x280) / gWindow.GetWidth() >> 1),iVar1,(char*)lpString,0,1,0, 256);
    lpsz_00 = &g_TextExtent07E113D0;
    iVar1 = Platform::TextLength(lpString);
    gFont.MeasureText(gFont.GetTextDC(),lpString,iVar1,lpsz_00);
    // IDA RenderNotices @0x47FCE0 hace exactamente esto acá.
    ScaleGlobalTextSize();   // era `__ftol()` sin args — ver helper arriba
    lpString = lpString + 0x108;
    iVar2 = iVar2 + 0xd;
  }
  return;
}


// FUN_00480980 @ 0x00480980 (IDA)
// UI_RenderChatLogOverlay — UI_DrawPlayerList
// Draws the nearby-player list overlay (chat/notification area).
// Each slot entry: player name, colour-coded by channel type (0-5).
// Flashes the line if it matches the local player name + cursor mod.
// Layout: 5 visible lines at y=0..0x4d, spacing 13 pixels.
// IDA: FUN_00480980
void UI_RenderChatLogOverlay(void)
{
  byte bVar1;
  undefined4 uVar2;
  int iVar3;
  byte *pbVar4;
  int iVar5;
  byte *pbVar6;
  int iVar7;
  bool bVar8;
  longlong lVar9;
  tagSIZE *lpsz;
  LPSIZE lpsz_00;
  int local_10c;
  tagSIZE local_108;
  CHAR local_100 [256];

  // 0x3f800000 (IDA) son los bits de 1.0f, no el int 1065353216.
  Gfx::Color3f(1.0f, 1.0f, 1.0f);
  gFont.SelectFont(gFont.GetTextDC(),(HGDIOBJ)gFont.GetFont(FONT_NORMAL));
  iVar7 = 0;
  local_10c = 0;
  do {
    iVar5 = ChatFirstVisibleSlot + local_10c;
    // Stride real del ring buffer = 280 bytes = 0x118 (IDA sub_480980 y
    // UIChatLogWindow_AddText). Ghidra decompila el acceso byte con *0x46 (= 70)
    // porque WhisperMsgType está tipado int[]: los accesos DWORD con índice 0x46
    // sí dan 280 bytes, pero los accesos byte necesitan *0x118.
    pbVar6 = (byte *)(WhisperBubblePool + iVar5 * 0x118);
    if ((*(char *)(&WhisperActiveFlag + iVar5 * 0x118) != '\0') &&
       ((ChatDisplayToggle != '\0' || ((&WhisperMsgType)[iVar5 * 0x46] != 3)))) {
      switch((&WhisperMsgType)[iVar5 * 0x46]) {
      case 0:
        m_dwTextColor = 0xff000000;
        SetBackgroundTextColor = 0x9632c8ff;
        break;
      case 1:
        m_dwTextColor = 0xffff9664;
        SetBackgroundTextColor = 0x96000000;
        break;
      case 2:
        m_dwTextColor = 0xff001eff;
        SetBackgroundTextColor = 0x96000000;
        break;
      case 3:
        m_dwTextColor = 0xffc8dce6;
        SetBackgroundTextColor = 0x96000000;
        break;
      case 4:
        m_dwTextColor = 0xff000000;
        SetBackgroundTextColor = 0x96ffc800;
        break;
      case 5:
        m_dwTextColor = 0xff000000;
        SetBackgroundTextColor = 0xc896ff00;
      }
      // Port exacto de IDA (Ghidra pierde los varargs de sprintf):
      //   name  @ WhisperBubblePool + slot*280       (offset 0)
      //   msg   @ WhisperBubblePool + slot*280 + 11  (offset 0x0B)
      //   - Si los primeros 2 bytes del slot son 0x20 0x20 → "%s%s"  (sin dos puntos)
      //   - Si name[0] != 0                               → "%s: %s"
      //   - Si name[0] == 0                               → "%s"    (solo msg)
      // Las PlayerListMsgFmt/54/5c originales eran estos mismos formatos pero en
      // el binario aparecen como strings separados; en nuestro build están
      // declaradas como empty-string (char=0), así que usamos literales.
      {
        const char *name_ptr = (const char *)(WhisperBubblePool + iVar5 * 0x118);
        const char *msg_ptr  = (const char *)(WhisperBubblePool + iVar5 * 0x118 + 0x0B);
        if (name_ptr[0] == ' ' && name_ptr[1] == ' ') {
          crt_sprintf(local_100, "%s%s", name_ptr, msg_ptr);
        } else if (name_ptr[0] == 0) {
          crt_sprintf(local_100, "%s", msg_ptr);
        } else {
          crt_sprintf(local_100, "%s: %s", name_ptr, msg_ptr);
        }
      }
      lpsz = &local_108;
      iVar3 = Platform::TextLength(local_100);
      gFont.MeasureText(gFont.GetTextDC(),local_100,iVar3,lpsz);
      iVar3 = (int)MouseX;
      // DESVIACION (Fase 4, pantalla ancha): las líneas van pegadas al borde
      // izquierdo de la ventana (x = -shift), no al del 4:3.
      bVar8 = gWindow.PanelOrigin(Ui::WindowLeft) - 1 < iVar3;
      // &WhisperPosX es int* (alias a offset
      // 0x114 del buffer), sumarle iVar5*0x118 como int* avanzaría 4x. Casteo
      // a char* antes de sumar el stride-en-bytes 0x118 para que el LONG
      // aterrice en el slot correcto.
      *(LONG *)((char *)&WhisperPosX + iVar5 * 0x118) = local_108.cx;
      uVar2 = SetBackgroundTextColor;
      if (((((bVar8) && (iVar3 < (int)((uint)(local_108.cx * 0x280) / gWindow.GetWidth()) + gWindow.PanelOrigin(Ui::WindowLeft))) &&
           (iVar7 <= MouseY)) && ((MouseY < iVar7 + 0xd && (InputEnable != '\0')))) &&
         (*(char *)&((CHARACTER*)(uintptr_t)(Hero))->SafeZone != '\0')) {
        pbVar4 = (byte *)EntityName::Get(Hero);
        do {
          bVar1 = *pbVar6;
          bVar8 = bVar1 < *pbVar4;
          if (bVar1 != *pbVar4) {
LAB_00480b89:
            iVar5 = (1 - (uint)bVar8) - (uint)(bVar8 != 0);
            goto LAB_00480b8e;
          }
          if (bVar1 == 0) break;
          bVar1 = pbVar6[1];
          bVar8 = bVar1 < pbVar4[1];
          if (bVar1 != pbVar4[1]) goto LAB_00480b89;
          pbVar6 = pbVar6 + 2;
          pbVar4 = pbVar4 + 2;
        } while (bVar1 != 0);
        iVar5 = 0;
LAB_00480b8e:
        if ((iVar5 != 0) && (ChatBlinkCounter % 6 < 3)) {
          SetBackgroundTextColor = m_dwTextColor;
          m_dwTextColor = uVar2;
        }
      }
      UI_DrawText(gWindow.PanelOrigin(Ui::WindowLeft),iVar7,local_100,0,1,0, sizeof(local_100));
      lpsz_00 = &g_TextExtent07E113D0;
      iVar5 = Platform::TextLength(local_100);
      gFont.MeasureText(gFont.GetTextDC(),local_100,iVar5,lpsz_00);
      ScaleGlobalTextSize();   // era `__ftol()` sin args — ver helper arriba
    }
    iVar7 = iVar7 + 0xd;
    local_10c = local_10c + 1;
    if (0x4d < iVar7) {
      return;
    }
  } while( true );
}


// FUN_004821A0 @ 0x004821A0 (IDA)
// UI_TickHoverBubbles — UI_TickTooltips
// Ticks floating tooltip/bubble widgets stored in the LegacyChatBubblePool ring.
// Each entry: timers (3 ints), target entity ptr, screen XYWH (4 ints).
// Decrements timers; clears timer if entity is dead/inactive.
// On mouse-over (cursor inside widget XYWH + hover flag set + entity is local
// player's target): copies entity name into PasswordInputBuffer, calls PlayBuffer
// to trigger a UI sound.
// IDA: FUN_004821A0
void UI_TickHoverBubbles(void)
{
  CHAT* chats = AsChat(ChatBubblePool);
  const int count = (int)(sizeof(ChatBubblePool) / sizeof(CHAT));   // 100
  for (int i = 0; i < count; ++i) {
    CHAT* c = &chats[i];
    if (0 < c->IDLifeTime) {
      c->IDLifeTime = c->IDLifeTime + -1;
    }
    if (0 < c->LifeTime[0]) {
      c->LifeTime[0] = c->LifeTime[0] + -1;
    }
    if (0 < c->LifeTime[1]) {
      c->LifeTime[1] = c->LifeTime[1] + -1;
    }
    const char* owner = (const char*)c->Owner;
    if ((owner != nullptr) && ((*owner == '\0' || (owner[EntityOffset(0x160)] == '\0')))) {
      c->IDLifeTime = 0;
      c->LifeTime[0] = 0;
      c->LifeTime[1] = 0;
    }
    // Click derecho sobre el nombre de otro jugador (estando en zona segura):
    // lo copia al campo de destinatario del whisper.
    if ((c->x <= MouseX) &&
        (MouseX < (int)((uint)(c->Width * 0x280) / gWindow.GetWidth() + c->x)) &&
        (c->y <= MouseY) &&
        (MouseY < (int)((uint)(c->Height * 0x1e0) / gWindow.GetHeight() + c->y)) &&
        (InputEnable != '\0') && (AsCharacter(Hero)->SafeZone != '\0') &&
        strcmp(ChatDisplayName(c), EntityName::Get(Hero)) != 0 &&
        (MouseRButtonPush != '\0')) {
      TextEngine::CopyTruncated((char *)PasswordInputBuffer, NetText::CharacterNameSize + 1, ChatDisplayName(c));
      InputLength1 = (DWORD)strlen((char *)PasswordInputBuffer);
      MouseRButtonPush = '\0';
      PlayBuffer(0x19,0,0);
    }
  }
}


// FUN_00513570 @ 0x00513570 (IDA)
// Chat_ValidateInputCommand — Chat_ValidateCommand
// Checks if the text in InputTextBuffers is a known chat command or valid chat text.
// Strips spaces, then looks up in two command tables (NameFilterTable, WordFilterTable).
// Also rejects strings matching hard-coded blocked strings (webzen brand names).
// Returns 1 (non-zero low byte) if the text should be blocked/consumed.
// IDA: FUN_00513570
char Chat_ValidateInputCommand(void)
{
  char cVar1;
  uint uVar2;
  int iVar3;
  int iVar4;
  char *pcVar5;
  char local_100 [256];

  uVar2 = 0xffffffff;
  iVar3 = 0;
  iVar4 = 0;
  pcVar5 = (char *)InputTextBuffers;
  do {
    if (uVar2 == 0) break;
    uVar2 = uVar2 - 1;
    cVar1 = *pcVar5;
    pcVar5 = pcVar5 + 1;
  } while (cVar1 != '\0');
  if (0 < (int)(~uVar2 - 1)) {
    do {
      if (((char*)InputTextBuffers)[iVar3] != ' ') {
        local_100[iVar4] = ((char*)InputTextBuffers)[iVar3];
        iVar4 = iVar4 + 1;
      }
      uVar2 = 0xffffffff;
      iVar3 = iVar3 + 1;
      pcVar5 = (char *)InputTextBuffers;
      do {
        if (uVar2 == 0) break;
        uVar2 = uVar2 - 1;
        cVar1 = *pcVar5;
        pcVar5 = pcVar5 + 1;
      } while (cVar1 != '\0');
    } while (iVar3 < (int)(~uVar2 - 1));
  }
  local_100[iVar4] = '\0';
  iVar3 = 0;
  if (0 < NameFilterCount) {
    pcVar5 = NameFilterTable;
    do {
      uVar2 = FindTextA(local_100,pcVar5,'\0');
      if ((char)uVar2 != '\0') goto LAB_00513792;
      iVar3 = iVar3 + 1;
      pcVar5 = pcVar5 + 0x14;
    } while (iVar3 < NameFilterCount);
  }
  if ((char)(uintptr_t)InputTextBuffers != '/') {
    uVar2 = 0xffffffff;
    iVar3 = 0;
    iVar4 = 0;
    pcVar5 = (char *)InputTextBuffers;
    do {
      if (uVar2 == 0) break;
      uVar2 = uVar2 - 1;
      cVar1 = *pcVar5;
      pcVar5 = pcVar5 + 1;
    } while (cVar1 != '\0');
    if (0 < (int)(~uVar2 - 1)) {
      do {
        if (((char*)InputTextBuffers)[iVar3] != ' ') {
          local_100[iVar4] = ((char*)InputTextBuffers)[iVar3];
          iVar4 = iVar4 + 1;
        }
        uVar2 = 0xffffffff;
        iVar3 = iVar3 + 1;
        pcVar5 = (char *)InputTextBuffers;
        do {
          if (uVar2 == 0) break;
          uVar2 = uVar2 - 1;
          cVar1 = *pcVar5;
          pcVar5 = pcVar5 + 1;
        } while (cVar1 != '\0');
      } while (iVar3 < (int)(~uVar2 - 1));
    }
    local_100[iVar4] = '\0';
    iVar3 = 0;
    if (0 < WordFilterCount) {
      pcVar5 = WordFilterTable;
      do {
        uVar2 = FindTextA(local_100,pcVar5,'\0');
        if ((char)uVar2 != '\0') goto LAB_00513792;
        iVar3 = iVar3 + 1;
        pcVar5 = pcVar5 + 0x14;
      } while (iVar3 < WordFilterCount);
    }
  }
  uVar2 = FindTextA((char *)InputTextBuffers,(char *)&ChatFindTextSpace,'\0');
  if ((char)uVar2 == '\0') {
    uVar2 = FindTextA((char *)InputTextBuffers,(char *)&ChatFindTextDbcsA1A1,'\0');
    if ((char)uVar2 == '\0') {
      uVar2 = FindTextA((char *)InputTextBuffers,(char *)&ChatFindTextPeriod,'\0');
      if ((char)uVar2 == '\0') {
        uVar2 = FindTextA((char *)InputTextBuffers,(char *)&ChatFindTextDbcsA1A4,'\0');
        if ((char)uVar2 == '\0') {
          uVar2 = FindTextA((char *)InputTextBuffers,(char *)&ChatFindTextDbcsA1AD,'\0');
          if ((char)uVar2 == '\0') {
            uVar2 = FindTextA((char *)InputTextBuffers,Txt_Webzen_B,'\0');
            if ((char)uVar2 == '\0') {
              uVar2 = FindTextA((char *)InputTextBuffers,Txt_WebzenCamel,'\0');
              if ((char)uVar2 == '\0') {
                uVar2 = FindTextA((char *)InputTextBuffers,Txt_Webzen_A,'\0');
                if ((char)uVar2 == '\0') {
                  uVar2 = FindTextA((char *)InputTextBuffers,Txt_WebzenCaps,'\0');
                  if ((char)uVar2 == '\0') {
                    uVar2 = FindTextA((char *)InputTextBuffers,&LegacyChatFilterWords,'\0');
                    if ((char)uVar2 == '\0') {
                      uVar2 = FindTextA((char *)InputTextBuffers,&GlobalText458,'\0');
                      if ((char)uVar2 == '\0') {
                        return uVar2;
                      }
                    }
                  }
                }
              }
            }
          }
        }
      }
    }
  }
LAB_00513792:
  return CONCAT31((uVar2 >> 8),1);
}

void ChatListBox_TickPresentation();
// DESVIACION: parpadeos y alpha avanzan con los pasos SIM, no con los draws.
void Chat_TickPresentation() {
    const bool ready = SceneFlag == 2 ? InitLogIn != 0 :
        SceneFlag == 4 ? CharSelectSceneInitialized && CurrentProtocolState > 50 :
        SceneFlag == 5 && EnableMainRender && InputCooldownTicks <= 30;
    if (!ready) return;
    if (!gUserSettings.GetAntilag(ANTILAG_INTERFACE)) ++BlinkFrameCounter;
    if (g_bUseChatListBox == 1 || SceneFlag != 5) ++ChatBlinkCounter;
    // Contar sólo campos que dibujarían el caret activo. Hay dos entradas
    // legacy del mismo renderer y pueden coincidir chat, diálogo y panel.
    const int index=ActiveInputIndex;
    int cursors=0;
    if (SceneFlag==2 && LoginSubState>1 && LoginSubState<4 && (index==0 || index==1)) ++cursors;
    if (SceneFlag==4 && LoginSubState>26 && LoginSubState<29 &&
        (int)SelectedCharConfirm>=0 && index==0) ++cursors;
    if (SceneFlag==5 && !gUserSettings.GetAntilag(ANTILAG_INTERFACE)) {
        if ((InputEnable || ImeModeFlag) && (index==0 || index==1)) ++cursors;
        if (GuildCreatorOpened && g_iKeyPadEnable && index==0) ++cursors;
        if (GoldenArcherOpenType==3 && index==0) ++cursors;
    }
    if (index==0 && (InGameUiState==0x74 || InGameUiState==0x72 ||
        InGameUiState==0x7e || InGameUiState==0x98)) ++cursors;
    CaretBlinkCounter+=cursors;
    if (SceneFlag == 5 && !gUserSettings.GetAntilag(ANTILAG_INTERFACE))
        ChatListBox_TickPresentation();
}

// Chat_CommandParser.cpp


// Chat_ValidateCommandName @ 0x004942E0 (~194 lines) — chat command parser / name validator
// Copies 254 bytes from packet (param_1+3) into local buffer.
// Compares buffer against 6 known player name buffers (party/guild members):
//   LegacyChatNameBuf1, LegacyChatNameBuf2, LegacyChatNameBuf3, LegacyChatNameBuf4, LegacyChatNameBuf5, LegacyChatNameBuf6.
// Between name checks, does strstr for "/trade","/party","/pt","/guild","/GuildWar","/BattleSoccer".
// Structure: if name matches -> return 1. If strstr fails (command NOT in text) -> return 1.
// Only returns 0 if text contains ALL command strings AND matches no name — effectively always 1.
// This is anti-tamper obfuscation; the real purpose is the name comparison.
unsigned int __cdecl Chat_ValidateCommandName(intptr_t param_1) {
    char local_100[256];

    // Copy 254 bytes from packet payload (offset +3) into local buffer
    memcpy(local_100, (void*)(param_1 + 3), 254);

    // Check 1: compare against player name buffer LegacyChatNameBuf1
    if (strcmp(local_100, (const char*)&LegacyChatNameBuf1) == 0) {
        return 1;
    }

    // Check 2: compare against player name buffer LegacyChatNameBuf2
    if (strcmp(local_100, (const char*)&LegacyChatNameBuf2) == 0) {
        return 1;
    }

    // Anti-tamper strstr chain: if "/trade" NOT in text, return 1 (normal chat)
    if (strstr(local_100, "/trade") == NULL) {
        return 1;
    }

    // Check 3: compare against player name buffer LegacyChatNameBuf3
    if (strcmp(local_100, (const char*)&LegacyChatNameBuf3) == 0) {
        return 1;
    }

    if (strstr(local_100, "/party") == NULL) {
        return 1;
    }

    if (strstr(local_100, "/pt") == NULL) {
        return 1;
    }

    // Check 4: compare against player name buffer LegacyChatNameBuf4
    if (strcmp(local_100, (const char*)&LegacyChatNameBuf4) == 0) {
        return 1;
    }

    if (strstr(local_100, "/guild") == NULL) {
        return 1;
    }

    // Check 5: compare against player name buffer LegacyChatNameBuf5
    if (strcmp(local_100, (const char*)&LegacyChatNameBuf5) == 0) {
        return 1;
    }

    if (strstr(local_100, "/GuildWar") == NULL) {
        return 1;
    }

    // Check 6: compare against player name buffer LegacyChatNameBuf6
    if (strcmp(local_100, (const char*)&LegacyChatNameBuf6) == 0) {
        return 1;
    }

    if (strstr(local_100, "/BattleSoccer") == NULL) {
        return 1;
    }

    // All strstr checks passed AND no name matched — return 0
    // (practically unreachable for normal input)
    return 0;
}

// Chat_Log.cpp


// UIChatLogWindow_AddText @ 0x00480620  — full 1:1 port of IDA sub_480620.
// Two distinct sinks:
//   (1) Engine vtable dispatch on the chat-listbox object at ChatHistoryWidget
//       (slot +0x70 = AddText).  This pushes the entry into the doubly-
//       linked history list owned by ChatListBox.  Now active again because
//       ChatListBox_Construct properly installs the vtable in WinMain.
//   (2) Legacy popup ring buffer at WhisperBubblePool (119 slots × 0x118 bytes).
//       The original gates this on `(*strID == 0) || (mode in {0,3,4,5})`.
//       When `mode != 0,3,4,5` AND strID is non-empty, only the listbox sink
//       is used.
//
// Ring buffer layout per slot (stride 0x118):
//   +0x000..+0x00A  label/sender (11 bytes)
//   +0x00B..+0x10B  message text (257 bytes)
//   +0x10C..+0x10F  type DWORD
//
// Called from Trade.cpp (mode=2), Sound_Countdown2 (mode=0), GM messages, etc.
// IDA: UIChatLogWindow_AddText (0x00480620)
void __cdecl UIChatLogWindow_AddText(const char* label, const char* msg, int mode) {
    // IDA 0x480620 no descarta los mensajes vacíos: las 120 llamadas con texto
    // vacío que hacen Game_SceneUpdate y Game_CharSelectTick al cambiar de
    // escena son justamente el flush del ring. Sin ellas, los avisos del juego
    // (en azul) quedaban en el ring y aparecían en el login/select server.
    // Los slots vacíos no se dibujan: sub_480980 salta los que tienen el
    // mensaje en 0, y acá el slot se limpia con memset antes de copiar.
    if (!msg) msg = "";

    // En IDA 0x480620 el dispatch al listbox es la PRIMERA sentencia y es
    // incondicional; el original nunca pasa NULL (usa cadena vacía).  Algunos
    // callers nuestros (p.ej. el notice 0x0D type=1 de Net_Process) llaman con
    // label = nullptr: se normaliza acá, lo que además evita el lstrcpynA con
    // origen NULL de más abajo.
    if (!label) label = "";

    // ── 1. Engine vtable dispatch (slot +0x70) ────────────────────────────────
    if (ChatHistoryWidget && msg) {
        DWORD* obj = (DWORD*)ChatHistoryWidget;
        void** vt = ChatWidget_GetVTable(obj);
        if (vt) {
            typedef void (__fastcall *FnAddText)(DWORD*, int /*edx*/,
                                                 const char*, const char*,
                                                 int, int);
            ((FnAddText)vt[28])(obj, 0, label, msg, mode, 0);
        }
    }

    // ── 2. Reset the periodic scroll timer ────────────────────────────────────
    ChatScrollTimer = 0x96;   // Sound_Countdown2 will next fire 150 frames from now

    // ── Gate ring write — 1:1 con IDA 0x480620:
    //   escribe cuando `!label || (mode && mode!=3 && mode!=4 && mode!=5)`.
    //   → SKIP solo cuando label NO-vacío Y mode ∈ {0,3,4,5}.
    char firstID = label ? *label : 0;
    if (firstID && (mode == 0 || mode == 3 || mode == 4 || mode == 5)) {
        return;
    }

    // ── 3. Append to player-chat ring buffer ───────────────────────────────────
    int   count = ChatLogCount;
    char* base  = WhisperBubblePool;
    if (count >= 0x77) {
        // Ring full: shift all entries one slot forward, losing the oldest (slot 0)
        memmove(base, base + 0x118, (0x77 - 1) * 0x118);
        count = 0x77 - 1;
    }
    char* slot = base + count * 0x118;
    memset(slot, 0, 0x118);
    // Remitente en 11 bytes y mensaje en 257 (layout del binario), cortados sin
    // partir un carácter UTF-8.
    TextEngine::CopyTruncated(slot,        0xB,   label);
    TextEngine::CopyTruncated(slot + 0x0B, 0x101, msg);
    *(int*)(slot + 0x10C) = mode;                  // channel / type dword
    ChatLogCount = count + 1;

    // ── 4. Auto-advance scroll (follow-bottom) ─────────────────────────────────
    // UI_RenderChatLogOverlay (chat renderer) reads slots ChatFirstVisibleSlot + 0..5. In the
    // original binary ChatFirstVisibleSlot only advances when the user presses Enter
    // to send chat (WndProc LABEL_589, line 2508). But the login scene's
    // 120× UIChatLogWindow_AddText init loop at Game_SceneUpdate fills the ring counter
    // to 119 BEFORE the user ever sends chat — so scroll stays at 0 and the
    // countdown text (written to slot 118/119 after memmove shift) never
    // appears on screen. Force-follow the tail so newly added messages are
    // always in the visible 6-line window.
    {
        int visible = ChatLogCount - 6;
        if (visible < 0) visible = 0;
        ChatFirstVisibleSlot = visible;
    }
}

// Chat_Send.cpp


// SendChat @ 0x004C1B90
// Sends a chat message packet to server.
// Flow:
//   1. Rate-limit: if ChatTime > 0x32, return
//   2. Duplicate check: compare with last sent text (LastSentChatBuf)
//   3. Set ChatTime = 0x46, copy text to last-sent buffer
//   4. Check if Hero->ID contains "webzen" substring (GM detection)
//   5. Build C1 packet with XOR encryption using 32-byte key
//   6. Net_Send the encrypted chat packet
bool __cdecl Chat_TryFortniteCommand(const char* text);

void __cdecl SendChat(char* Text) {
    // 0x004C1B90 — Sends chat message packet to server (454 lines decompiled).
    // ~60% of original is anti-tamper XOR key init + dead forward/reverse loops.
    // Real logic:
    //   1. Rate-limit: if ChatTime > 0x32, return
    //   2. Duplicate check vs last-sent buffer (LastSentChatBuf)
    //   3. Set ChatTime=0x46, copy text to last-sent buffer
    //   4. GM name check: if Hero->ID contains "webzen", skip chat (anti-impersonation)
    //   5. Dead check: if Hero->Dead, check if Text starts with GM command (GmCommandText)
    //   6. Whisper block commands: "/whisper" → toggle m_bBlockWhisper_1
    //   7. Build C1 packet: [C1][len][01][heroID 10 bytes][text up to 60 bytes]
    //   8. XOR-encrypt payload with 32-byte key, fix header, send via socket

    // Rate limit — `ChatTime` es el GLOBAL 0x05826D08 (= ChatTime), que
    // `Game_MainLoop` decrementa un tick por frame (IDA 0x5262D9-0x5262EA):
    //     if ( ChatTime > 0 ) --ChatTime;
    // Lo leen además WndProc y Chat_InputTick.  No usar un static local: nadie
    // lo decrementaría y el chat quedaría bloqueado tras el primer mensaje.
    if ((int)ChatTime > 0x32) return;

    // Comando temporal de pruebas de animaciones propias (no va al server).
    if (Chat_TryFortniteCommand(Text)) return;

    // Duplicate check: compare with last-sent text
    if ((int)ChatTime > 0 && strcmp(LastSentChatBuf, Text) == 0) return;

    // Set cooldown and copy to last-sent buffer
    ChatTime = 0x46;
    strncpy(LastSentChatBuf, Text, sizeof(LastSentChatBuf) - 1);
    LastSentChatBuf[sizeof(LastSentChatBuf) - 1] = '\0';

    // GM name check: if Hero->ID contains "webzen" substring, block
    // Hero is char* (Hero), ID at offset 0x1C1
    {
        const char* heroId = EntityName::Get(Hero);
        const char* webzenStr = &PlayerNameString;  // "webzen" string in binary
        int webzenLen = (int)strlen(webzenStr);
        if (webzenLen > 0) {
            int heroIdLen = (int)strlen(heroId);
            int diff = heroIdLen - webzenLen;
            if (diff >= 0) {
                for (int i = 0; i <= diff; i++) {
                    if (strncmp(heroId + i, webzenStr, webzenLen) == 0) {
                        // Found "webzen" in hero name — block chat (anti-impersonation)
                        return;
                    }
                }
            }
        }
    }

    // If hero is dead, check for GM command prefix
    // Dead at offset 0x2FD in CHARACTER struct
    if (*(BYTE*)&((CHARACTER*)(uintptr_t)(Hero))->Dead != '\0') {
        // Only allow GM command (GmCommandText) when dead
        int cmdLen = (int)strlen(&GmCommandText);
        if (cmdLen > 0 && strncmp(Text, &GmCommandText, cmdLen) == 0) {
            return;  // block GM commands from dead players
        }
    }
    else {
        // Alive: check whisper block toggle commands
        if (Text[0] == '/') {
            // Check "/whisperblock on" command (WhisperCommandText)
            int len1 = (int)strlen(&WhisperCommandText);
            if (len1 > 0 && strncmp(Text, &WhisperCommandText, len1) == 0) {
                // `m_bBlockWhisper_1` es el GLOBAL 0x07E11DAC (= WhisperBlockFlag),
                // que ya leen Net_Process (F3 toggle) y Chat_InputTick.
                WhisperBlockFlag = 1;
                UIChatLogWindow_AddText((const char*)&lpDefault_00583d88, &WhisperTargetText, 1);
                return;
            }
            // Check "/whisperblock off" command (PvpCommandText)
            int len2 = (int)strlen(&PvpCommandText);
            if (len2 > 0 && strncmp(Text, &PvpCommandText, len2) == 0) {
                WhisperBlockFlag = 0;   // mismo global que el "on" (IDA L129/L135)
                UIChatLogWindow_AddText((const char*)&lpDefault_00583d88, &PvpToggleMessage, 1);
                return;
            }
        }
    }

    // Build chat packet
    BYTE pkt[0x400];
    memset(pkt, 0, sizeof(pkt));
    int pos = 0;

    pkt[pos++] = 0xC1;  // packet type
    pkt[pos++] = 0;     // length placeholder
    // 004C1B90 inicializa el byte de cabecera del chat con 0 (buf[4]); el
    // GameServer despacha PMSG_CHAT_RECV por head 0x00.  0x01 pertenece al
    // byte auxiliar de la pila de IDA, no al paquete transmitido.
    pkt[pos++] = 0x00;  // opcode: chat (IDA: C1 <len> 00)

    // name[40] con el nombre del héroe (0.97.40).
    NetText::ToServer(pkt + pos, NetText::CharacterNameSize, EntityName::Get(Hero));
    pos += (int)NetText::CharacterNameSize;

    // Mensaje con su NUL, hasta 200 bytes sin partir un cluster.
    const int textLen = (int)TextEngine::FitBytes(Text, NetText::ChatMessageSize - 1);
    memcpy(pkt + pos, Text, textLen);
    pkt[pos + textLen] = 0;
    pos += textLen + 1;

    short totalLen = (short)pos;

    pkt[1] = (BYTE)totalLen;

    // IDA 004C1B90 cifra cada byte contra el ANTERIOR ya transmitido (chain-XOR
    // ascendente desde el byte 3); es el mismo que aplica CNetwork en los C1.
    gNetwork.SendC1(pkt, totalLen);
}

// Chat_Bubbles.cpp


extern "C" const char* Guild_GetMarkName(int row);

// Anti-spam de susurros para personajes de nivel bajo.  Las dos funciones leen
// el nivel del heroe de CharacterAttribute + 14 (WORD) y recorren el anillo
// WhisperRegistID (0x07DB9310): 10 filas de 10 bytes.  El cifrado de
// CharacterMachine con la hash-table que las envuelve es anti-tamper y se omite.

// Nivel del heroe tal cual lo leen sub_47FED0 y RegistWhisperID.
static int Whisper_HeroLevel() {
    const BYTE* ca = (const BYTE*)(uintptr_t)CharacterAttributePtr;   // IDA: CharacterAttribute
    return ca ? *(const unsigned short*)(ca + 14) : 0;
}

// IDA: sub_47FED0 (0x0047FED0) — gate de ENVIO del susurro.  Lo llama WndProc
// (L2079) con lvl 6: con el heroe por debajo de ese nivel solo se le puede
// escribir a alguien que ya te susurro (quedo anotado por RegistWhisperID); si
// no, avisa con GlobalText[479] y devuelve 0.
int __cdecl Chat_WhisperGate(int lvl, const char* name) {
    if (Whisper_HeroLevel() < lvl) {
        for (int row = 0; row < 10; row++) {
            if (!strcmp(name, WhisperRegistID[row]))
                return 1;
        }
        UIChatLogWindow_AddText("", GlobalText[479], 1);   // IDA: byte_7E11DD4
        return 0;
    }
    return 1;
}

// IDA: RegistWhisperID (0x004801C0) — lo llama ProtocolCore case 2 (susurro
// recibido) con lvl 10: con el heroe de nivel < 10 anota al remitente en la
// siguiente fila del anillo, salvo que ya este.
// DESVIACION (0.97.40): IDA hace strcpy sobre filas de 10 bytes; con nombres
// de hasta 40 bytes cada fila mide 41 y se copia con tope.
void __cdecl RegistWhisperID(int lvl, const char* text) {
    if (!text || Whisper_HeroLevel() >= lvl) return;
    for (int row = 0; row < 10; row++) {
        if (!strcmp(text, WhisperRegistID[row]))
            return;
    }
    TextEngine::CopyTruncated(WhisperRegistID[WhisperID_Num], sizeof(WhisperRegistID[0]), text);
    if (++WhisperID_Num >= 10)
        WhisperID_Num = 0;
}

// Asigna texto a una entrada; lógica inline de CreateChat (IDA 0x00481BA0).
// Texto largo (>19 caracteres): CutText lo parte en Text[0] y Text[1].
// Texto corto: va entero a Text[0].
// param_3==1: system message via vtable call on ChatHistoryWidget.
void __cdecl Chat_SetBubbleText(CHAT* param_1, char* param_2, int param_3) {
    // param_1: entrada de chat; param_2: texto.
    // param_3: 0 para texto normal, 1 para mensaje mediante vtable.

    int Length = (int)strlen(param_2);

    intptr_t displayEnd;
    if (param_3 == 0) {
        displayEnd = (intptr_t)((unsigned int)Length + (unsigned int)Length + 0xa0);
    } else if (param_3 == 1) {
        // System message: dispatch slot 28 (vtable +0x70) = ChatLB_AddText
        // (__fastcall this + 4 args).  Previous cdecl form left ECX = junk
        // and corrupted the chat list.
        if (ChatHistoryWidget && ChatWidget_GetVTable(ChatHistoryWidget)) {
            DWORD* obj = (DWORD*)ChatHistoryWidget;
            void** vt  = ChatWidget_GetVTable(obj);
            typedef void (__fastcall *FnAddText)(DWORD*, int /*edx*/,
                                                 const char*, const char*,
                                                 int, int);
            ((FnAddText)vt[28])(obj, 0, (const char*)param_1,
                                (const char*)param_2, 3, 0);
        }
        displayEnd = 0x3e8;
    } else {
        displayEnd = (intptr_t)param_2;
    }

    if (Length > 0x13) {
        // Long text (>19 chars): split into 2 lines
        CutText(param_2, param_1->Text[0], param_1->Text[1], Length);
        param_1->LifeTime[0] = (int)displayEnd;
        param_1->LifeTime[1] = (int)displayEnd;
        return;
    }

    // Short text: direct memcpy to offset 0x2c
    memcpy(param_1->Text[0], param_2, Length + 1);
    param_1->LifeTime[0] = (int)displayEnd;
}

// CreateChat @ 0x00481BA0 (~396 lines) — creates chat bubble above entity
// Pool de burbujas: 100 CHAT (UI/ChatTypes.h) en ChatBubblePool.
// Two paths: (1) find existing slot for same owner and update, (2) find empty slot and create.
// IDA: CreateChat (0x00481BA0)
// IDA: CreateChat (0x00481BA0), literales 0x559D60/64: "[" y "] ". El prefijo
// completo determina el corte de color en sub_47F360.
static void ChatFormatGuild(char* out, size_t capacity, const char* guild)
{
    if (capacity < 4) { if (capacity) out[0] = 0; return; }
    const char* src = guild ? guild : "";
    const size_t room = capacity - 4;   // NUL + "[" + "] "
    const size_t fit = TextEngine::FitBytes(src, room);
    out[0] = '[';
    memcpy(out + 1, src, fit);
    memcpy(out + 1 + fit, "] ", 3);
}

const char* ChatDisplayName(const CHAT* c)
{
    if (!c) return "";
    if (!c->Owner || !c->ID[0]) return c->ID;
    const char* full = EntityName::Get(c->Owner);
    return strncmp(full, c->ID, strlen(c->ID)) == 0 ? full : c->ID;
}

const char* ChatDisplayGuild(const CHAT* c)
{
    static char buffer[NetText::GuildNameSize + 4];
    if (!c || !c->Guild[0] || !c->Owner || c->Owner->GuildMarkIndex < 0) return c ? c->Guild : "";
    ChatFormatGuild(buffer, sizeof(buffer), Guild_GetMarkName(c->Owner->GuildMarkIndex));
    return buffer;
}

void __cdecl CreateChat(char* ID, char* Text, CHARACTER* entity, int Flag, int SetColor) {
    // Guard: entity must be alive and visible
    // IDA CreateChat @0x481BA0:
    //     if ( *(_BYTE *)Owner && *(_BYTE *)(Owner + 352) )
    //     v5 = *(unsigned char *)(Owner + 746);          // PK
    //     if ( *(_BYTE *)(Owner + 132) == 4 ) v5 = 0;      // Kind
    if (entity->Object.Live == 0) return;              // Object.Live   → +0
    if (AsCharacter(entity)->Object.Visible == 0) return;      // Object.Visible → +352 (0x160)

    // Resolve SetColor: -1 means use PK color, but Kind==4 forces 0
    if (SetColor == -1) {
        SetColor = (int)AsCharacter(entity)->PK;    // Owner->PK      → +746 (0x2EA)
        if (AsCharacter(entity)->Object.Kind == 4) {         // Object.Kind==4 → +132 (0x84)
            SetColor = 0;
        }
    }

    char *pool_base = ChatBubblePool;
    const int STRIDE = (int)sizeof(CHAT);
    const int POOL_SLOTS = (int)(sizeof(ChatBubblePool) / sizeof(CHAT));   // 100

    // ── Path 1: Find existing slot owned by this entity ──
    char *slot = pool_base;
    for (int si = 0; si < POOL_SLOTS; ++si, slot += STRIDE) {
        if (AsChat(slot)->Owner == entity)
            goto found_existing;
    }

    // ── Path 2: Find empty slot (both timers <= 0) ──
    slot = pool_base;
    for (int si = 0; si < POOL_SLOTS; ++si, slot += STRIDE) {
        if (AsChat(slot)->IDLifeTime <= 0 && AsChat(slot)->LifeTime[0] <= 0)
            goto found_new;
    }
    return;  // no free slot

found_new:
    AsChat(slot)->Owner = entity;
    // Copy ID
    // 0.97.40: CHAT::ID mide 24 bytes; el nombre completo se toma del Owner
    // al mostrar la burbuja (ChatDisplayName).
    TextEngine::CopyTruncated(slot, sizeof(AsChat(slot)->ID), ID);
    // Set color and guild info
    AsChat(slot)->Color = (char)SetColor;
    AsChat(slot)->GuildColor = '\0';

    {
        short guildIdx = AsCharacter(entity)->GuildMarkIndex;  // GuildMarkIndex — IDA +474 (0x1DA), no 0x1d8
        if (guildIdx < 0) {
            AsChat(slot)->Guild[0] = '\0';
        } else {
            AsChat(slot)->GuildColor = AsCharacter(entity)->GuildTeam;  // GuildTeam
            // IDA: CreateChat (0x00481BA0), literales 0x559D60/64: "[" y "] ".
            // El prefijo completo determina el corte de color en sub_47F360.
            ChatFormatGuild(AsChat(slot)->Guild, sizeof(AsChat(slot)->Guild), Guild_GetMarkName(guildIdx));
        }
    }

    // Set text: empty text → timer=100, return
    if (strlen(Text) == 0) {
        AsChat(slot)->IDLifeTime = 100;
        return;
    }

    // Assign text using Chat_SetBubbleText logic
    Chat_SetBubbleText(AsChat(slot), Text, Flag);
    return;

found_existing:
    // PORT FIEL a IDA CreateChat @0x481BA0, camino "ya existe": para Text vacío
    // hace SOLO `v6[10]=10` (refresca timer); el shift text1→text2 + owner +
    // set-text SOLO ocurren cuando Text NO está vacío.  Target_Render llama esto
    // cada frame con Text="" durante el hover sobre un NPC.

    // Copy ID (name) — siempre
    // 0.97.40: CHAT::ID mide 24 bytes; el nombre completo se toma del Owner
    // al mostrar la burbuja (ChatDisplayName).
    TextEngine::CopyTruncated(slot, sizeof(AsChat(slot)->ID), ID);
    // Set color and guild info — siempre
    AsChat(slot)->Color = (char)SetColor;
    AsChat(slot)->GuildColor = '\0';

    {
        short guildIdx2 = AsCharacter(entity)->GuildMarkIndex;
        if (guildIdx2 < 0) {
            AsChat(slot)->Guild[0] = '\0';
        } else {
            AsChat(slot)->GuildColor = AsCharacter(entity)->GuildTeam;
            // IDA: mismo prefijo al actualizar una etiqueta existente.
            ChatFormatGuild(AsChat(slot)->Guild, sizeof(AsChat(slot)->Guild), Guild_GetMarkName(guildIdx2));
        }
    }

    if (strlen(Text) != 0) {
        // Texto nuevo: shift la línea actual a "previa", set owner, asignar texto.
        if (AsChat(slot)->LifeTime[0] > 0) {                     // disp1 > 0
            strcpy(AsChat(slot)->Text[1], AsChat(slot)->Text[0]);                // text1 → text2
            AsChat(slot)->LifeTime[1] = AsChat(slot)->LifeTime[0];  // disp1 → disp2
        }
        AsChat(slot)->Owner = entity;
        Chat_SetBubbleText(AsChat(slot), Text, Flag);
    } else {
        // Texto vacío (hover de nombre NPC/target): SOLO refrescar el timer.
        AsChat(slot)->IDLifeTime = 10;
    }
}

// AssignChat @ 0x00482090 (~78 lines) — finds character by ID, creates chat bubble
// Pass 1: search Kind==1 (players). Pass 2: search Kind==2 (NPCs).
// On match: CreateChat(ID, Text, character, Flag, -1).
void __cdecl AssignChat(char* ID, char* Text, int Flag) {
    // 0x00482090 — Find character by ID, create chat bubble
    //
    // IDA AssignChat @0x482090:
    //     if ( *(_BYTE *)v4 && *(_BYTE *)(v4 + 132) == 1 )
    //   → activo en **+0** (byte), kind en **+132 (0x84)** (byte).
    // (+0x02 es `entity_type`, 390 para jugadores: no es el kind.)
    // Entity stride 0x394 (=916, coincide con IDA). ID string en +0x1C1 (=449).

    intptr_t base = CharactersClient;  // CharactersClient

    // Pass 1: search players (Kind == 1) — por nombre
    for (int i = 0; i < 400; i++) {
        intptr_t c = base + i * CHARACTER_STRIDE;
        if (*(BYTE*)c != 0 && *(BYTE*)(c + 132) == 1) {
            if (strcmp(EntityName::Get(c), ID) == 0) {
                CreateChat(ID, Text, AsCharacter(c), Flag, -1);
                return;
            }
        }
    }

    // Pass 2: PRIMERA entidad con Kind == 2 (monstruo), SIN comparar nombre.
    // Fiel a IDA: hace `strcmp(...)` pero DESCARTA el resultado y llama igual
    // (rareza del original — el strcmp quedó sin usar).
    for (int i = 0; i < 400; i++) {
        intptr_t c = base + i * CHARACTER_STRIDE;
        if (*(BYTE*)c != 0 && *(BYTE*)(c + 132) == 2) {
            CreateChat(ID, Text, AsCharacter(c), Flag, -1);
            return;
        }
    }
}

// Chat_Gestures.cpp — gestos del personaje disparados por el texto del chat.
//
// IDA: sub_497C70 (0x00497C70) revisa la linea que se envia contra grupos de
// palabras de GlobalText[270..347] (mas unos emoticones fijos de .rdata) y,
// con la primera coincidencia, anima al heroe con SetActionClass y le avisa
// al server con PMSG_ACTION_RECV [C1][05][18][dir][tipo].
// Lo llaman WndProc (Enter en el chat) y Chat_InputTick, solo si el heroe no
// va montado en Uniria/Dinorant o esta en zona segura.
//
// Nota de fidelidad: el binario manda el paquete dos veces por gesto — una
// dentro de SetActionClass (solo si la accion actual es de reposo, 1..12) y
// otra incondicional desde sub_497C70. Se replica tal cual.


// [C1][05][18][dir][tipo]; dir = octante del facing del heroe.
void __cdecl SendRequestAction(BYTE actionType)
{
    BYTE* hero = (BYTE*)(uintptr_t)Hero;
    if (!hero) return;
    BYTE pkt[5] = {
        0xC1, 0x05, 0x18,
        (BYTE)((long long)((*(float*)(hero + 36) + 22.5f) * 0.022222223f + 1.0f) & 7),
        actionType
    };
    gNetwork.SendC1(pkt, sizeof(pkt));
}

// IDA: SetActionClass (0x00497870). La elfa usa la animacion siguiente salvo
// en las acciones 123..128, que son comunes a todas las clases.
void __cdecl SetActionClass(CHARACTER* character, OBJECT* object, int action, int actionType)
{
    const BYTE* c = reinterpret_cast<const BYTE*>(character);
    const BYTE* o = reinterpret_cast<const BYTE*>(object);
    BYTE cur = *(BYTE*)&((OBJECT*)(uintptr_t)(o))->CurrentAction;
    if (cur == 0 || cur > 12) return;
    int act = action;
    // Los gestos 68..73 (5.2) no tienen version femenina: no se corren.
    if ((*(BYTE*)&((CHARACTER*)(uintptr_t)(c))->Class & 7) == 2 &&
        (action < 123 || action > 128) && (action < 68 || action > 73))
        act = action + 1;
    SetAction(object, act);
    SendRequestAction((BYTE)actionType);
}

// Emoticones de .rdata 0x00559E2C..0x00559E74. En el binario los coreanos
// están en EUC-KR; el texto del cliente es UTF-8, así que acá van en UTF-8.
static char s_Semicolon[] = ";";                   // 0x559E2C
static char s_Kr_TT1[]    = "\xE3\x85\xA0.\xE3\x85\xA0";   // 0x559E30
static char s_Kr_TT2[]    = "\xE3\x85\x9C.\xE3\x85\x9C";   // 0x559E38
static char s_TT[]        = "T_T";                 // 0x559E40
static char s_Kr_Dot1[]   = "\xE3\x85\xA1.\xE3\x85\xA1";   // 0x559E44
static char s_Kr_Dot2[]   = "\xE3\x85\xA1.,\xE3\x85\xA1";  // 0x559E4C
static char s_Kr_Dot3[]   = "\xE3\x85\xA1,.\xE3\x85\xA1";  // 0x559E54
static char s_DashDot[]   = "-.-";                 // 0x559E5C
static char s_DashUnd[]   = "-_-";                 // 0x559E60
static char s_Caret[]     = "^^";                  // 0x559E64
static char s_CaretDot[]  = "^.^";                 // 0x559E68
static char s_CaretUnd[]  = "^_^";                 // 0x559E6C
static char s_Kr_Slash[]  = "/\xE3\x85\xA1";           // 0x559E70
static char s_Kr_Caret[]  = "\xE3\x85\xA1^";           // 0x559E74

static bool AnyGlobal(char* text, int first, int last)
{
    for (int i = first; i <= last; ++i)
        if (FindTextA(text, GlobalText[i], false)) return true;
    return false;
}

static bool AnyOf(char* text, ...)
{
    va_list args;
    va_start(args, text);
    bool found = false;
    for (;;) {
        const char* w = va_arg(args, const char*);
        if (!w) break;
        if (FindTextA(text, (char*)w, false)) { found = true; break; }
    }
    va_end(args);
    return found;
}

static void Gesture(int action, BYTE actionType)
{
    SetActionClass(AsCharacter(Hero), AsObject(Hero), action, actionType);
    SendRequestAction(actionType);
}

// Codigo de red de las acciones propias: kCustomActionCode + n. El 0x18 lo
// retransmite el server sin validar, y NetRecv_18 lo traduce de vuelta.
constexpr int kCustomActionCode = 137;   // 137..255: alcanza para 119 emotes (byte de accion)

// Direccion a la que mira el heroe para un emote lanzado desde el menu: de frente a la
// camara (el mouse "imaginario" justo debajo del heroe, con la misma cuenta que usa el
// giro hacia el mouse en Player_InputTick).
static float FrontFacing()
{
    const float half = gWindow.IsWide() ? 320.0f : (float)(GetScreenWidth() / 2);
    const int ang = (int)CreateAngle(half, 280.0f, half, 180.0f);
    return (float)((405 - ang) % 360);
}

// Lanza el emote propio `n` (0..CustomAnim_Count()-1). Devuelve false si no se puede
// (y avisa por el chat cuando es por montura). `faceFront` gira al heroe de frente.
bool Emote_Play(int n, bool faceFront)
{
    if (!Hero || n < 0 || n >= CustomAnim_Count()) return false;
    // Montado en Uniria/Dinorant no se puede, salvo en zona segura (ahi la montura no se dibuja).
    const WORD helper = *(WORD*)&AsCharacter(Hero)->Helper.Type;
    if ((helper == 818 || helper == 819) && !AsCharacter(Hero)->SafeZone) {
        UIChatLogWindow_AddText("", "fortnite: no se puede usar montado", 1);
        return false;
    }
    // Igual que SetActionClass: solo desde reposo (acciones 1..12); ademas se puede cambiar
    // de un emote a otro sin esperar a que termine el primero.
    const BYTE cur = AsCharacter(Hero)->Object.CurrentAction;
    if ((cur == 0 || cur > 12) && CustomAnim_EmoteOfAction(cur) < 0) return false;
    const int action = CustomAnim_Acquire(n);
    if (action < 0) return false;
    if (faceFront) AsCharacter(Hero)->Object.Angle[2] = FrontFacing();
    SetAction(AsObject(Hero), action);
    EmoteSound_Start((unsigned char*)(uintptr_t)Hero, n);
    SendRequestAction((BYTE)(kCustomActionCode + n));   // lleva el octante del facing
    return true;
}

// Gestos clasicos para el menu del chat: los mismos (accion, codigo de red) que dispara el
// texto en CheckChatText, mas los de 5.2 de los huecos 68..73 (Hustle, Dance...).
struct ClassicGestureEntry { const char* name; int action; BYTE code; };
static const ClassicGestureEntry kClassicGestures[] = {
    { "Saludo", 93, 111 },        { "Despedida", 95, 112 },    { "Aplauso", 97, 113 },
    { "Ovaci\xC3\xB3n", 99, 118 },  { "Se\xC3\xB1" "alar", 101, 115 },  { "Gesto", 103, 114 },
    { "Duda", 105, 116 },         { "Llorar", 107, 117 },      { "Inc\xC3\xB3modo", 109, 119 },
    { "Mirar", 111, 120 },        { "Victoria", 113, 121 },    { "Risa", 115, 122 },
    { "Dormir", 117, 123 },       { "Fr\xC3\xADo", 119, 124 },    { "Otra vez", 121, 125 },
    { "Respeto", 123, 126 },      { "Saludo militar", 124, 127 }, { "Carga", 128, 128 },
    { "Hustle", 68, 132 },        { "Provocar", 69, 133 },     { "Mirar alrededor", 70, 134 },
    { "Brindar", 71, 135 },       { "Bailar (Dance)", 73, 136 },
};
int ClassicGesture_Count() { return (int)(sizeof(kClassicGestures) / sizeof(kClassicGestures[0])); }
const char* ClassicGesture_Name(int index)
{
    return (index >= 0 && index < ClassicGesture_Count()) ? kClassicGestures[index].name : "";
}
// Igual que escribir el gesto en el chat (misma regla de montura y de reposo) pero sin
// texto; `faceFront` gira al heroe de frente a la camara antes de empezar.
bool ClassicGesture_Play(int index, bool faceFront)
{
    if (!Hero || index < 0 || index >= ClassicGesture_Count()) return false;
    const WORD helper = *(WORD*)&AsCharacter(Hero)->Helper.Type;
    if ((helper == 818 || helper == 819) && !AsCharacter(Hero)->SafeZone) return false;   // como WndProc
    const BYTE cur = AsCharacter(Hero)->Object.CurrentAction;
    if (cur == 0 || cur > 12) return false;
    if (faceFront) AsCharacter(Hero)->Object.Angle[2] = FrontFacing();
    Gesture(kClassicGestures[index].action, kClassicGestures[index].code);
    return true;
}

// DESVIACION: "/fortnite" (al azar) y "/fortnite N" (0..cantidad-1) reproducen un emote
// propio de CustomAnim.bmd y avisan al resto de los jugadores.
bool __cdecl Chat_TryFortniteCommand(const char* text)
{
    if (!text || strncmp(text, "/fortnite", 9) != 0 || (text[9] != '\0' && text[9] != ' ')) return false;
    char msg[96];
    const int count = CustomAnim_Count();
    if (!Hero || count <= 0) { UIChatLogWindow_AddText("", "fortnite: no hay emotes cargados", 1); return true; }
    const char* arg = text + 9;
    while (*arg == ' ') ++arg;
    int n;
    // Sin numero: al azar. El 0 (el baile clasico) sale 1 de cada 10 y el resto
    // se reparte entre los demas.
    if (*arg == '\0') n = (count <= 1 || rand() % 10 == 0) ? 0 : 1 + rand() % (count - 1);
    else if (*arg >= '0' && *arg <= '9') n = atoi(arg);
    else { snprintf(msg, sizeof(msg), "fortnite: /fortnite o /fortnite N (0 a %d)", count - 1); UIChatLogWindow_AddText("", msg, 1); return true; }
    if (n < 0 || n >= count) { snprintf(msg, sizeof(msg), "fortnite: N fuera de rango (0 a %d)", count - 1); UIChatLogWindow_AddText("", msg, 1); return true; }
    if (Emote_Play(n, false)) {
        snprintf(msg, sizeof(msg), "fortnite %d: %s", n, CustomAnim_Name(n));
        UIChatLogWindow_AddText("", msg, 1);
    }
    return true;
}

// IDA: sub_497C70 (0x00497C70)
void __cdecl CheckChatText(char* text)
{
    if (!text || !Hero) return;

    if (AnyGlobal(text, 270, 277)) { Gesture(93, 111); return; }
    if (AnyGlobal(text, 278, 280)) { Gesture(95, 112); return; }
    if (AnyGlobal(text, 281, 286)) { Gesture(97, 113); return; }
    if (AnyGlobal(text, 287, 291)) { Gesture(103, 114); return; }
    if (AnyGlobal(text, 292, 295)) { Gesture(101, 115); return; }
    if (AnyGlobal(text, 296, 302)) { Gesture(105, 116); return; }
    if (AnyOf(text, s_Semicolon, nullptr) || AnyGlobal(text, 303, 305)) {
        Gesture(109, 119); return;
    }
    if (AnyOf(text, s_Kr_TT1, s_Kr_TT2, s_TT, nullptr) || AnyGlobal(text, 306, 309)) {
        Gesture(107, 117); return;
    }
    if (AnyOf(text, s_Kr_Dot1, s_Kr_Dot2, s_Kr_Dot3, s_DashDot, s_DashUnd, nullptr) ||
        AnyGlobal(text, 310, 311)) {
        Gesture(111, 120); return;
    }
    if (AnyOf(text, s_Caret, s_CaretDot, s_CaretUnd, nullptr) || AnyGlobal(text, 312, 316)) {
        Gesture(115, 122); return;
    }
    if (AnyGlobal(text, 317, 321)) { Gesture(99, 118); return; }
    if (AnyGlobal(text, 322, 325)) { Gesture(113, 121); return; }
    if (AnyGlobal(text, 326, 329)) { Gesture(117, 123); return; }
    if (AnyGlobal(text, 330, 334)) { Gesture(119, 124); return; }
    if (AnyGlobal(text, 335, 338)) { Gesture(121, 125); return; }

    if (AnyGlobal(text, 339, 341)) { Gesture(123, 126); return; }
    if (AnyGlobal(text, 342, 343) || AnyOf(text, s_Kr_Slash, s_Kr_Caret, nullptr)) {
        Gesture(124, 127); return;
    }
    if (AnyGlobal(text, 344, 347)) { Gesture(128, 128); return; }

    // Gestos de 5.2 (huecos 68..73 de player.bmd). En 5.2 se disparan con
    // GlobalText[783] / [291] / [317] / [348]; en este Text_*.bmd esas entradas
    // estan vacias o son otro texto, asi que van tambien las palabras en ingles
    // (5.2 hace lo mismo con "hustle"). Coinciden dentro de la frase, distinguiendo mayusculas (la primera en mayuscula,
    // como el resto de los gestos: asi no se disparan al escribir texto comun), con o sin
    // barra, igual que el resto de los gestos. Codigos de red 132..136.
    static char w_hustle[] = "Hustle", w_dance[] = "Dance", w_comeon[] = "Come on",
                w_great[] = "Great", w_look[] = "Look around";
    if (AnyOf(text, w_hustle, nullptr))                        { Gesture(68, 132); return; }
    if (AnyGlobal(text, 291, 291) || AnyOf(text, w_comeon, nullptr)) { Gesture(69, 133); return; }
    if (AnyGlobal(text, 348, 348) || AnyOf(text, w_look, nullptr)) { Gesture(70, 134); return; }
    if (AnyGlobal(text, 317, 317) || AnyOf(text, w_great, nullptr)) { Gesture(71, 135); return; }
    if (AnyOf(text, w_dance, nullptr))                         { Gesture(73, 136); return; }
}

// Chat_InputTick.cpp — Chat_InputTick @ 0x004b14f0
// Per-frame chat input + hotkey + character-preview tick.
// Called from Game_MainLoop every frame.
//
// Responsibilities:
//   1. NPC/entity name tab-complete hover (stride-0x46 entity table)
//   2. Chat history navigation (PageUp/Down vtable scroll; Up/Down arrow ring buffer)
//   3. Class-tab buttons (4 tabs) — char preview select + 3-byte packet send
//   4. Hotkey assignment grid (chardata+0xd7, 20 slots, keys 1-9)
//   5. Hotkey trigger via numpad/number 1-9 keys → SelectSkillByHotkey()
//   6. Chat input for 9 channels (Auth_XorEncode IME → validate → XOR-encode → send)
//   7. Whisper-target channel (WhisperSendBuffer) — same pipeline as above
//   8. 'B' key toggle (RepairEnableFlag / ServerContextId byte 2)
//   9. 'R' key toggle (chardata XOR-encode/decode cycle)
//
// Anti-tamper artefacts removed:
//   • Phantom stack params (in_stack_0x28..0x10b20) — SEH obfuscation, ignored
//   • XOR key double-init (forward+reverse) — compiler artifact, same result
//   • HashTable ops (HashTable_Insert/HashTable_GetNode/Packet_DecryptByte/Packet_EncryptByte) — ref-count noise
//   • 70+ unreachable blocks stripped
//
// Packet format reminder: [0xC1][len][opcode][sub][payload…]
// All chat packets XOR-encrypted with same 32-byte key as login.

#pragma warning(disable: 4102)


// Inventory grid base — used by section 11 (Q/W/E quick-use sound feedback).
// Defined in src/HUD_Pass3.cpp.
extern "C" BYTE OffsetInventoryItems[];

// ---------------------------------------------------------------------------
// Local helpers
// ---------------------------------------------------------------------------

// XOR key (32 bytes) — same as login/logout key

// Send a packet to the server.  Applies the XOR cipher (offset by hdr_skip bytes
// to skip the C1/len header), encodes via CSimpleModulus_Encode, then send()s.
// If WSAEWOULDBLOCK, queues into SocketClientSendBufferLength / 0x55ca16c overflow buffer.
// Send a raw 3-byte packet (no XOR, no encode — these class-select packets are
// pre-encoded in the original code via CSimpleModulus_Encode before this call site).
extern "C" void HUD_BottomBarButtons_HitTest(void);

// Resolves explicit target commands used by Trade and Guild.  Party has its own
// original interaction below: it does not accept a target name.
static char* Chat_FindPlayerInteractionTarget(const char* argument)
{
    char* entity = nullptr;
    const char* requestedName = argument ? argument : "";
    while (*requestedName == ' ')
        ++requestedName;

    if (*requestedName != '\0' && CharactersClient) {
        char* candidate = (char*)(uintptr_t)CharactersClient;
        for (int i = 0; i < 400; ++i, candidate += CHARACTER_STRIDE) {
            if (candidate[0] && *(short*)(candidate + 2) == 390 &&
                candidate[132] == 1 &&
                Platform::TextCompareIgnoreCase(EntityName::Get(candidate), requestedName) == 0) {
                entity = candidate;
                break;
            }
        }
    } else if (SelectedCharacter >= 0 && SelectedCharacter < 400 && CharactersClient) {
        char* candidate = (char*)(uintptr_t)CharactersClient + SelectedCharacter * CHARACTER_STRIDE;
        if (candidate[0] && *(short*)(candidate + 2) == 390 && candidate[132] == 1)
            entity = candidate;
    }

    if (entity && entity != Hero) {
        return entity;
    }
    return nullptr;
}

static bool Chat_TrySendTargetRequest(const char* text, const char* command, BYTE head,
                                      bool plainC1)
{
    const size_t commandLen = strlen(command);
    if (!text || Platform::TextCompareIgnoreCaseN(text, command, commandLen) != 0 ||
        (text[commandLen] != '\0' && text[commandLen] != ' '))
        return false;

    char* entity = Chat_FindPlayerInteractionTarget(text + commandLen);
    if (entity) {
        const WORD key = *(WORD*)&((CHARACTER*)(uintptr_t)(entity))->Key;
        BYTE packet[5] = { 0xC1, 0x05, head, (BYTE)(key >> 8), (BYTE)key };
        // El frame lo decide `Data\Hack\HackPacketCheck.txt` (columna Encrypt):
        //   0x40 party y 0x36 trade → Encrypt=1 → C3
        //   0x50 guild             → Encrypt=0 → C1 plano
        // Mandarlo con el frame equivocado = "Packet encryption error" y
        // CloseClient del lado del server.
        if (plainC1)
            gNetwork.SendC1(packet, sizeof(packet));
        else
            gNetwork.Send(packet, sizeof(packet));
    }
    return true; // Native command: never forward it as an unknown text command.
}

// Original Party request path (Chat command parser, before its generic slash
// command branch).  It accepts only the exact native command, requires the
// local player to lead any existing party, and chooses either the selected
// player or an adjacent, facing player.  The packet payload remains the
// viewport key required by MuEmu's PMSG_PARTY_REQUEST_RECV.
static bool Chat_TrySendPartyRequest(const char* text)
{
    if (!text || Platform::TextCompareIgnoreCase(text, "/party") != 0)
        return false;

    char* const hero = Hero;
    char* const entities = (char*)(uintptr_t)CharactersClient;
    if (!hero || !entities)
        return true;

    // IDA: PartyNumber > 0 && strcmp(Party[0].name, Hero->name).
    // Only the first listed member may initiate another invitation.
    if (PartyNumber > 0 && strcmp(Party_GetName(0), EntityName::Get(hero)) != 0) {
        UIChatLogWindow_AddText(nullptr, GlobalText[257], 1);
        return true;
    }

    auto IsPlayerTarget = [hero](char* entity) {
        return entity && entity != hero && entity[0] && entity[132] == 1 &&
               (*(short*)(entity + 2) == 390 || entity[EntityOffset(847)] != 0);
    };
    auto IsAdjacent = [hero](const char* entity) {
        return abs(*(const int*)&((CHARACTER*)(uintptr_t)(entity))->PositionX - *(const int*)&((CHARACTER*)(uintptr_t)(hero))->PositionX) <= 1 &&
               abs(*(const int*)&((CHARACTER*)(uintptr_t)(entity))->PositionY - *(const int*)&((CHARACTER*)(uintptr_t)(hero))->PositionY) <= 1;
    };

    char* target = nullptr;
    if (SelectedCharacter >= 0 && SelectedCharacter < 400) {
        char* candidate = entities + SelectedCharacter * CHARACTER_STRIDE;
        if (IsPlayerTarget(candidate) && IsAdjacent(candidate))
            target = candidate;
    } else {
        const int heroDirection = ((int)((*(float*)(hero + 36) + 22.5f) *
                                         0.022222223f + 1.0f)) & 7;
        for (int i = 0; i < 400; ++i) {
            char* candidate = entities + i * CHARACTER_STRIDE;
            if (!IsPlayerTarget(candidate) || !IsAdjacent(candidate))
                continue;

            const int targetDirection = ((int)((*(float*)(candidate + 36) + 22.5f) *
                                                 0.022222223f + 1.0f)) & 7;
            if (abs(targetDirection - heroDirection) == 4) {
                target = candidate;
                break;
            }
        }
    }

    if (!target)
        return true;

    const WORD key = *(WORD*)&((CHARACTER*)(uintptr_t)(target))->Key;
    PartyKey = key;
    const BYTE packet[5] = { 0xC1, 0x05, 0x40, (BYTE)(key >> 8), (BYTE)key };
    gNetwork.Send(packet, sizeof(packet));

    const int targetIndex = FindCharacterIndex((int)(short)key);
    if (targetIndex >= 0 && targetIndex < 400) {
        char message[300] = {};
        sprintf(message, GlobalText[476], EntityName::Get(entities + targetIndex * CHARACTER_STRIDE));
        UIChatLogWindow_AddText(nullptr, message, 1);
    }
    return true;
}

static bool Chat_TrySendTradeRequest(const char* text)
{
    // PMSG_TRADE_REQUEST_RECV in MuEmu Trade.h: C1:36 + viewport key.
    return Chat_TrySendTargetRequest(text, "/trade", 0x36, /*plainC1=*/false);
}

static bool Chat_TrySendGuildRequest(const char* text)
{
    // PMSG_GUILD_REQUEST_RECV in MuEmu Guild.h: C1:50 + viewport key.
    // The server itself validates that the sender is a guild master.
    return Chat_TrySendTargetRequest(text, "/guild", 0x50, /*plainC1=*/true);
}

// Public helper: send a chat line typed into InputText[0]
// (InputTextBuffers slot 0) by the WM_CHAR handler. Mirrors the inline
// build/send logic of the IDA Chat_InputTick (channel-0 path)
// without depending on the per-frame Auth_XorEncode polling. Packet:
//   [0xC1][len][..XOR-encoded text..]
// `text` must be NUL-terminated, length capped at 0x3c chars (matching
// the IDA original's truncation).
extern "C" void Chat_SendChatLine(const char* text)
{
    if (!text || !*text) return;
    // DESVIACION (Fase 4): ":D", "<3" y ":fire:" salen como emoji. Los
    // comandos ("/...") se mandan tal cual.
    static char expanded[4096];
    expanded[0] = 0;
    if (text[0] != '/') {
        TextEngine::ExpandEmoticons(text, expanded, sizeof(expanded));
        text = expanded;
    }
    if (Chat_TrySendPartyRequest(text)) return;


    if (Chat_TrySendTradeRequest(text)) return;
    if (Chat_TrySendGuildRequest(text)) return;

    // General chat is exactly SendChat @ 0x004C1B90.  Keep the whisper
    // builder below as a separate branch: IDA places it inline in this UI
    // tick and it uses the recipient name in the C1:02 header.
    // IDA WndProc L2077: `if ( InputLength[1] && m_bBlockWhisper )` -- sin
    // nombre, o con los susurros apagados (F3, m_bBlockWhisper = 0x559BF0),
    // la linea sale como chat normal aunque el campo de nombre tenga texto.
    if (((const char*)&PasswordInputBuffer)[0] == '\0' || !WhisperMuteFlag) {
        SendChat((char*)text);
        return;
    }

    // This is intentionally not a client-side command whitelist.  MuEmu's
    // CommandManager parses slash commands from CGChatRecv, which keeps this
    // client compatible with every command enabled in Command.txt (including
    // future server-side additions) without another client patch.
    // ── PMSG_CHAT_RECV (server MuEmu Protocol.h, header C1:00; 0.97.40) ──────
    //   +0..2   PBMSG_HEAD  { C1, size, headcode=0x00 }
    //   +3..42  char name[40]
    //   +43..   char message[200]
    // IDA, SendChat @ 0x004C1B90: el C1 se construye con tamaño variable.
    // Primero agrega el nombre y después `strlen(texto)+1`, con el mensaje
    // cortado (sin partir un cluster) para que entre con su NUL.
    // No se debe rellenar a sizeof(PMSG_CHAT_RECV): el ejecutable original
    // cifra y envía únicamente los bytes que realmente construyó.
    const int NAME = (int)NetText::CharacterNameSize;
    const size_t tlen = TextEngine::FitBytes(text, NetText::ChatMessageSize - 1);
    const size_t msgBytes = tlen + 1;
    const int pktLen = 3 + NAME + (int)msgBytes;

    BYTE pkt[0x410];
    memset(pkt, 0, sizeof(pkt));
    pkt[0] = 0xC1;
    pkt[1] = (BYTE)pktLen;

    // ── WHISPER vs CHAT ──────────────────────────────────────────────────────
    // `InputText[1]` (= PasswordInputBuffer, g_TextBuf base + 1*0x100) es el campo de
    // NOMBRE del destinatario. Confirmado en IDA `MoveChat` @0x4821A0, que al
    // hacer click derecho sobre la burbuja de un personaje hace:
    //     strcpy(InputText[1], <nombre del hablante>);
    //     InputLength[1] = strlen(InputText[1]);
    //     PlayBuffer(25, 0, 0);
    //
    // Formato del wire (server MuEmu Protocol.h) — las dos structs son
    // idénticas salvo el headcode y QUIÉN va en name[40]:
    //   C1:00 PMSG_CHAT_RECV          name = el PROPIO personaje
    //         CGChatRecv: `if (strcmp(name, lpObj->Name) != 0) return;`
    //   C1:02 PMSG_CHAT_WHISPER_RECV  name = el DESTINATARIO
    //         CGChatWhisperRecv: no exige que sea el propio.
    //
    // NOTA DE FIDELIDAD: el bloque de envío de whisper del IDA está inline en
    // Chat_InputTick (~0x4B1760-0x4B18C0), entrelazado con las llamadas
    // anti-tamper de hash-table, y NO llegué a transcribirlo completo. El
    // formato del paquete sí es autoritativo (struct del server) y reusa el
    // mismo path C1 + chain-XOR que el chat normal, que ya está verificado en
    // runtime. Lo único inferido es la condición de rama (campo de nombre no
    // vacío ⇒ whisper), que es coherente con la semántica de InputText[1].
    const char* whisperTarget = (const char*)&PasswordInputBuffer;
    if (whisperTarget[0] != '\0') {
        // IDA WndProc L2079: `if (sub_47FED0(6, InputText[1]) == 1)`; si falla
        // salta a LABEL_589 sin mandar nada (tampoco como chat normal).  Con
        // nivel < 6 solo se le contesta a quien ya te susurro.
        if (Chat_WhisperGate(6, whisperTarget) != 1)
            return;
        pkt[2] = 0x02;                        // headcode = whisper
        NetText::ToServer(pkt + 3, NAME, whisperTarget);   // name[40] = DESTINATARIO
        // IDA WndProc (0x41D954, tras el send del susurro): ChatWhisperID =
        // InputText[1][0..9], con '\0' en [10] (0.97.40: el nombre entero).
        // Lo usa el aviso del 0x0C ("no esta conectado") como remitente.
        TextEngine::CopyTruncated(ChatWhisperID, sizeof(ChatWhisperID), whisperTarget);
    } else {
        pkt[2] = 0x00;                        // headcode = chat normal
        // name[40] = nombre del héroe: con el campo en CEROS el server descarta el
        // mensaje en silencio.
        if (Hero) {
            NetText::ToServer(pkt + 3, NAME, EntityName::Get(Hero));
        }
    }

    memcpy(pkt + 3 + NAME, text, tlen);   // el NUL ya está en el buffer
    const bool isWhisper = (pkt[2] == 0x02);

    // C1 con chain-XOR (lo aplica CNetwork; el server lo revierte en XorData).
    gNetwork.SendC1(pkt, pktLen);

    // IDA WndProc L2261: el server no le devuelve el susurro a quien lo
    // manda, asi que el cliente agrega la linea con el nombre propio y el
    // tipo 0 (colores del chat normal).
    if (isWhisper && Hero)
        UIChatLogWindow_AddText(EntityName::Get(Hero), text, 0);

    // Update last-sent-cmp buffer + reset rate-limit (matches IDA).
    memcpy(&LastSentChatBuf[0], text, tlen);
    LastSentChatBuf[tlen] = '\0';
    ChatTime = 0x46;
}

// Sequence called on every class-tab click.
// After the first 3-byte packet, does the hash-table check then optionally
// calls CloseInventoryRelatedWindows or Connection_Check + sends a second 3-byte packet.
// pkt0/pkt1/pkt2 = first 3-byte packet bytes.
// pkt_b0/b1/b2 = second 3-byte packet (Connection_Check branch).
// pkt_c0/c1/c2 = second 3-byte packet (ItemMoveInFlightFlag branch).

// ---------------------------------------------------------------------------
// Chat_InputTick — Chat_InputTick
// ---------------------------------------------------------------------------
// IDA: Chat_InputTick (0x004B14F0)
void __cdecl Chat_InputTick(void)
{
    int mouseX = (int)MouseX;
    int mouseY = (int)MouseY;

    // ── 1. Entity tab-complete hover loop ──────────────────────────────────
    // Iterates up to 0x4e entity slots, stride 0x46.
    // Each slot: first byte = active, name at WhisperBubblePool+slot*0x46,
    //            type at WhisperMsgType+slot*0x46, posX at WhisperPosX+slot*0x118.
    // Compares entity's name at entity+0x1c1 against the table.
    // On match: copies table name to PasswordInputBuffer, updates InputLength1.
    {
        int  rowY  = 0;
        char *base = (char *)&Hero;   // local player entity ptr (as char*)
        for (int slot = 0; slot < 0x4e; ++slot)
        {
            // Con los aliases WhisperActiveFlag/948c/9494 apuntando al buffer real,
            // &WhisperMsgType y &WhisperPosX son int*, asi que la aritmetica se
            // hace casteando a char* antes de sumar el stride en bytes.
            //
            // OJO: el stride de la tabla es **0x118** bytes (lo dice su declaracion,
            // `char WhisperBubblePool[0x77 * 0x118]`, y lo usan todos los accesos de Chat.cpp).
            // El 0x46 de otros sitios es el indice sobre un `int*`
            // (`(&WhisperMsgType)[i * 0x46]`, y 0x46*4 == 0x118): no vale en bytes.
            const char *tableName = WhisperBubblePool + slot * 0x118;
            const char *activePtr = (const char *)&WhisperActiveFlag + slot * 0x118;
            const char *typePtr   = (const char *)&WhisperMsgType + slot * 0x118;
            const int  *posXPtr   = (const int *)((const char *)&WhisperPosX + slot * 0x118);
            const int leftEdge = gWindow.PanelOrigin(Ui::WindowLeft);
            int posX_scaled = leftEdge + (int)((unsigned int)(*posXPtr * 0x280) / gWindow.GetWidth());

            if (*activePtr != '\0' &&
                (ChatDisplayToggle != '\0' || *typePtr != 3) &&
                (leftEdge <= mouseX) &&
                (mouseX < posX_scaled) &&
                ((int)rowY <= mouseY) && (mouseY < (int)(rowY + 0xd)) &&
                (InputEnable != '\0') &&
                (*(char *)&((CHARACTER*)(uintptr_t)(Hero))->SafeZone != '\0'))
            {
                // Compare entity name at +0x1c1 against table name
                const char *entityName = EntityName::Get(Hero);
                if (strcmp(tableName, entityName) != 0 && MouseRButtonPush != '\0')
                {
                    MouseRButtonPush = '\0';
                    size_t nameLen = strlen(tableName);
                    memcpy(PasswordInputBuffer, tableName, nameLen + 1);
                    // Update input length counter
                    InputLength1 = (DWORD)strlen((const char *)PasswordInputBuffer);
                    PlayBuffer(0x19, 0, 0);
                    // Re-read (loop continues from updated mouseX)
                    mouseX = (int)MouseX;
                }
            }
            rowY += 0xd;
        }
    }

    // ── 2. PageUp / PageDown (vtable scroll) ───────────────────────────────
    {
        SHORT sv = Platform::GetInput().KeyState(0x21); // VK_PRIOR = PageUp
        if ((char)((unsigned short)sv >> 8) == (char)(-0x80)) {
            if (PageUpDebounce == 0) {
                PageUpDebounce = 1;
                // DESVIACION: con el panel H abierto, la página va a su lista.
                if (gEventTimer.IsOpen()) gEventTimer.ScrollPages(-1);
                else {
                    // Same structural split as newer clean sources:
                    // guild list open -> guild widget, else main chat widget.
                    DWORD* obj = (DWORD*)(GuildOpened ? WhisperChatWidget
                                                      : ChatHistoryWidget);
                    if (obj && *(int*)obj) {
                        void** vt = ChatWidget_GetVTable(obj);
                        typedef int (__fastcall *FnScroll)(DWORD*, int, int);
                        typedef int (__fastcall *FnRows)(DWORD*, int);
                        int rows = ((FnRows)vt[13])(obj, 0);   // IDA: vtable +52
                        ((FnScroll)vt[12])(obj, 0, -rows);
                    }
                }
            }
        } else {
            PageUpDebounce = 0;
        }

        sv = Platform::GetInput().KeyState(0x22); // VK_NEXT = PageDown
        if ((char)((unsigned short)sv >> 8) == (char)(-0x80)) {
            if (PageDownDebounce == 0) {
                PageDownDebounce = 1;
                // DESVIACION: con el panel H abierto, la página va a su lista.
                if (gEventTimer.IsOpen()) gEventTimer.ScrollPages(1);
                else {
                    DWORD* obj = (DWORD*)(GuildOpened ? WhisperChatWidget
                                                      : ChatHistoryWidget);
                    if (obj && *(int*)obj) {
                        void** vt = ChatWidget_GetVTable(obj);
                        typedef int (__fastcall *FnScroll)(DWORD*, int, int);
                        typedef int (__fastcall *FnRows)(DWORD*, int);
                        int rows = ((FnRows)vt[13])(obj, 0);   // IDA: vtable +52
                        ((FnScroll)vt[12])(obj, 0, rows);
                    }
                }
            }
        } else {
            PageDownDebounce = 0;
        }
    }

    // ── 3. Up/Down arrows — chat history ring buffer ────────────────────────
    // IDA L1049-1113: 5 slots x 0x100 en ChatHistoryBuffer, indice ChatHistoryIndex
    // (0..4). El flag de flanco (KeyState[VK_UP/VK_DOWN]) se marca al apretar
    // aunque el indice ya este en el tope.
    for (int dir = 0; dir < 2; ++dir) {
        int    vk   = dir == 0 ? 0x26 : 0x28;             // VK_UP / VK_DOWN
        DWORD& edge = dir == 0 ? UpArrowDebounce : DownArrowDebounce;
        SHORT sv = Platform::GetInput().KeyState(vk);
        if ((char)((unsigned short)sv >> 8) != (char)(-0x80)) {
            edge = 0;
            continue;
        }
        if (edge != 0) continue;
        edge = 1;
        // DESVIACION (Fase 4): con el chat abierto y el foco en el campo del
        // mensaje, las flechas recorren los últimos mensajes enviados. Con el
        // foco en el nombre (Tab) siguen con los nombres de susurro.
        if (InputEnable && ActiveInputIndex == 0) {
            if (ChatHistory::Browse(dir == 0)) PlayBuffer(0x19, 0, 0);
            continue;
        }
        int idx = (int)ChatHistoryIndex;
        if (dir == 0 ? idx <= 0 : idx >= 4) continue;
        // Guardar lo tipeado en history[idx] y cargar history[idx -/+ 1].
        char *histSlot = (char *)&ChatHistoryBuffer + idx * 0x100;
        memcpy(histSlot, PasswordInputBuffer, strlen((const char *)PasswordInputBuffer) + 1);
        memset(PasswordInputBuffer, 0, 0x100);
        ChatHistoryIndex = idx + (dir == 0 ? -1 : 1);
        const char *newHist = (const char *)&ChatHistoryBuffer + ChatHistoryIndex * 0x100;
        memcpy(PasswordInputBuffer, newHist, strlen(newHist) + 1);
        InputLength1 = (DWORD)strlen((const char *)PasswordInputBuffer);
        PlayBuffer(0x19, 0, 0);
    }

    // ── 4. Class-tab buttons + hot gate ─────────────────────────────────────
    // Guard condition: all of these must be true to process tab/hotkey/chat input:
    //   bVar4(hash)==0, GuildCreatorOpened==0, GuildInputEnable==0,
    //   InGameUiState not 0x7e/0x98, GoldenArcherOpenType==0,
    //   *(g_csQuest+0x1c87f)==0, ServerDivisionOpened==0
    {
        char bVar4 = TradeOpened;

        if ((bVar4 == 0) &&
            (GuildCreatorOpened == '\0') &&
            (GuildInputEnable == '\0') &&
            (InGameUiState != 0x7e) && (InGameUiState != 0x98) &&
            (GoldenArcherOpenType == 0) &&
            (*(char *)((uintptr_t)g_csQuest + 0x1c87f) == '\0') &&
            (ServerDivisionOpened == '\0'))
        {
            // ── Botones de la barra inferior (guild / party / personaje /
            //    inventario) ────────────────────────────────────────────────
            // IDA los tiene aca mismo: L1130 (guild, 582..634 x 459..477),
            // L1455 (party, 348..372 x 452..476), L1775 (personaje,
            // 379..403 x 452..476) y L2078 (inventario, 410..434 x 452..476).
            //
            // El cuerpo fiel vive en `HUD_BottomBarButtons_HitTest`
            // (src/Player_InputTick.cpp), que ya trae los cuatro botones
            // con sus sonidos, paquetes y efectos sobre los otros flags.
            HUD_BottomBarButtons_HitTest();

            // ── 5. Hotkey assignment grid ────────────────────────────────────
            // chardata+0x56 != 0: item grid is visible.
            // Items: 20 slots at chardata+0x57+slot (one byte each).
            // Hotkey area: X=[0x12f..0x150], Y=[0x1bb..0x1e0] — click → open grid.
            // Item cells: stride 0x20, hit Y=[0x171..0x19c].
            // Keys 1-9: write to chardata+0xd7+slot (value 1..9); clear old.
            if (*(char *)((char *)CharacterAttributePtr + 0x56) != '\0')
            {
                // Outer click area (open toggle)
                if ((0x12f < mouseX) && (mouseX < 0x150) &&
                    (0x1bb < mouseY) && (mouseY < 0x1e0))
                {
                    HoveredSkillIndex = (DWORD)*(BYTE *)&((CHARACTER*)(uintptr_t)(Hero))->CurrentSkill;
                    TooltipPosX = 0x140;
                    TooltipPosY = 0x1bc;
                    MouseOnWindowFlag = 1;
                    MoveDebounceCounter = 0;
                    if (IsClickPushed()) {
                        ItemSelectMenuFlag = (ItemSelectMenuFlag == '\0') ? '\x01' : '\0';
                        MouseLButtonPush = '\0';
                        PlayBuffer(0x19, 0, 0);
                    }
                }

                // Item cell grid (visible when ItemSelectMenuFlag != 0)
                if (ItemSelectMenuFlag != '\0')
                {
                    DWORD numSlots = (DWORD)*(BYTE *)((char *)CharacterAttributePtr + 0x56);
                    int   cellOff  = 0;
                    for (DWORD uVar14 = 0; (int)uVar14 < 0x14; ++uVar14)
                    {
                        if (*(char *)((char *)CharacterAttributePtr + 0x57 + uVar14) != '\0')
                        {
                            int cellX0 = cellOff - (int)(numSlots * 0x20) / 2;
                            int cellX1 = cellX0 + 0x20;
                            if (((cellX0 + 0x140 <= mouseX) && (mouseX < cellX1 + 0x140)) &&
                                (0x171 < mouseY) && (mouseY < 0x19c))
                            {
                                TooltipPosX = cellX0 + 0x150;
                                TooltipPosY = 0x172;
                                MouseOnWindowFlag = 1;
                                HoveredSkillIndex = uVar14;
                                if (IsClickPushed()) {
                                    MouseLButtonPush = '\0';
                                    *(char *)&((CHARACTER*)(uintptr_t)(Hero))->CurrentSkill = (char)uVar14;
                                    ItemSelectMenuFlag = '\0';
                                    PlayBuffer(0x19, 0, 0);
                                    MoveDebounceCounter = 0;
                                    MouseUpdateTimeMax = 6;
                                }
                                // IDA L2406-2589: con Ctrl apretado, las teclas
                                // 1..9 y 0 asignan ese numero a la skill bajo el
                                // cursor (y lo sacan de la que lo tenia).
                                if (((unsigned short)Platform::GetInput().KeyState(VK_CONTROL) >> 8) != 0)
                                {
                                    for (int k = 1; k <= 10; ++k)
                                    {
                                        int key = k % 10;          // 1..9, despues 0
                                        if (((unsigned short)Platform::GetInput().KeyState(0x30 + key) >> 8) == 0)
                                            continue;
                                        int charRow = (int)SelectedHero;
                                        for (int j = 0; j < 0x14; ++j) {
                                            char *slot_ptr = (char *)CharacterAttributePtr + charRow * 0x40 + 0xd7 + j;
                                            if (*slot_ptr == (char)key) {
                                                *slot_ptr = (char)0xff;
                                                charRow = (int)SelectedHero;
                                            }
                                        }
                                        *((char *)CharacterAttributePtr + charRow * 0x40 + 0xd7 + (int)uVar14) = (char)key;
                                    }
                                }
                                break;
                            }
                            cellOff += 0x20;
                        }
                    }
                }
            }

            // ── 6. Numeros 1-9 / 0: elegir la skill asignada ─────────────────
            // IDA Chat_InputTick L2611-2627:
            //   if (!InputEnable && !TabInputEnable &&
            //       (unsigned short)GetAsyncKeyState(18) >> 8 != 0x80) {
            //       for (n = 1; n <= 9; n++)
            //           if (GetAsyncKeyState(n + 48) >> 8) sub_4B0E80(n);
            //       if (GetAsyncKeyState(48) >> 8)         sub_4B0E80(0);
            //   }
            if ((InputEnable == 0) && (ImeModeFlag == 0))
            {
                if (((unsigned short)Platform::GetInput().KeyState(VK_MENU) >> 8) != 0x80)
                {
                    for (int n = 1; n <= 9; ++n) {
                        if (((unsigned short)Platform::GetInput().KeyState(0x30 + n) >> 8) != 0)
                            SelectSkillByHotkey(n);
                    }
                    if (((unsigned short)Platform::GetInput().KeyState(0x30) >> 8) != 0)
                        SelectSkillByHotkey(0);
                }
            }

            // ── 7. Chat input — 9 channels ───────────────────────────────────
            // Channels 0-8 each have a 0x100-byte input buffer at MacroText+ch*0x100.
            // Auth_XorEncode reads a key press into the buffer, returns ch != '\0' if Enter.
            // Chat_Validate validates the text (profanity/length); '\0' = ok.
            // Rate-limit: ChatTime starts at 0x46, counts down each frame.
            //             If > 0x32, reject (too fast). Resets to 0x46 on send.
            // Duplicate check: compare buffer vs LastSentChatBuf (last sent).
            // Command parsing (prefix '/'):
            //   /whisper → WhisperBlockFlag=1, UIChatLogWindow_AddText with WhisperTargetText
            //   /pvp     → WhisperBlockFlag=0, UIChatLogWindow_AddText with PvpToggleMessage
            //   GM cmd   → if +0x2fd!=0 and strncmp to GmCommandText → discard
            // Normal send:
            //   Build C1 packet: [0xC1][len][opcode][sub][player_name][chat_text][0x00]
            //   XOR-encrypt payload from byte offset 3 onward, CSimpleModulus_Encode + send.
            // El disparo es ALT + el numero, NO Enter: el texto que se tipea
            // en el chat vive en InputText (InputTextBuffers) y lo envia el WndProc.
            if (MacroCooldown == 0 &&
                ((unsigned short)Platform::GetInput().KeyState(VK_MENU) >> 8) != 0)
            {
                {
                    for (int ch = 0; ch < 9; ++ch)
                    {
                        // Alt+1 .. Alt+9  ->  macros 0..8  (IDA: v221 + 49)
                        if (((unsigned short)Platform::GetInput().KeyState('1' + ch) >> 8) == 0)
                            continue;
                        BYTE *chBuf = (BYTE *)&MacroText + ch * 0x100;
                        if (chBuf[0] == '\0') { MacroCooldown = 100; continue; }
                        if ((char)Auth_XorEncode(chBuf, '\x01') != '\0')
                            continue;

                        // Validate input
                        if (((*(short *)&((CHARACTER*)(uintptr_t)(Hero))->Helper.Type != 0x332) &&
                             (*(short *)&((CHARACTER*)(uintptr_t)(Hero))->Helper.Type != 0x333)) ||
                             (*(char *)&((CHARACTER*)(uintptr_t)(Hero))->SafeZone != '\0'))
                            CheckChatText((char *)chBuf);   // IDA: sub_497C70

                        if ((char)Chat_Validate((char *)chBuf) != '\0')
                            continue;  // invalid text

                        // Rate-limit and duplicate check
                        if (ChatTime >= 0x33) {
                            MacroCooldown = 100;
                            continue;
                        }

                        if (ChatTime > 0) {
                            if (strcmp((char *)chBuf, &LastSentChatBuf[0]) == 0)
                                goto chat_done;
                        }

                        // NOTA DEL PORT: aca IDA copia el texto a la "ultima
                        // linea dicha" (LastSentChatBuf) y pone ChatTime = 70,
                        // porque arma y manda el paquete INLINE.  Nuestro port
                        // delega en SendChat (0x4C1B90), que hace ese mismo
                        // bookkeeping -- y ademas vuelve a chequear el limite y
                        // el duplicado.  Haciendolo tambien aca, la macro se
                        // auto-bloqueaba: SendChat veia ChatTime = 70 y salia
                        // sin enviar (sintoma: la barra "Macro Time" aparecia
                        // pero el mensaje no se mandaba).

                        // Player name length for name-match check
                        {
                            int pnLen = (int)strlen(&PlayerNameString);
                            int enLen = (int)strlen(EntityName::Get(Hero));
                            // Try to find player name in entity name substring
                            // (tab-complete name match — sets up struct at NameUtilityPtrB/d8)
                            // Simplified: set name match refs
                        }

                        // Command parsing
                        if (*(char *)&((CHARACTER*)(uintptr_t)(Hero))->Dead == '\0') {
                            if (chBuf[0] == '/') {
                                if (Chat_TrySendPartyRequest((const char*)chBuf)) {
                                    goto chat_done;
                                }
                                if (strlen(&WhisperCommandText) > 0 &&
                                    strncmp((char *)chBuf, &WhisperCommandText,
                                            strlen(&WhisperCommandText)) == 0) {
                                    // /whisper command
                                    WhisperBlockFlag = 1;
                                    UIChatLogWindow_AddText((const char*)&lpDefault_00583d88,&WhisperTargetText, 1);
                                    goto chat_done;
                                }
                                if (strlen(&PvpCommandText) > 0 &&
                                    strncmp((char *)chBuf, &PvpCommandText,
                                            strlen(&PvpCommandText)) == 0) {
                                    // /pvp command
                                    WhisperBlockFlag = 0;
                                    UIChatLogWindow_AddText((const char*)&lpDefault_00583d88,&PvpToggleMessage, 1);
                                    goto chat_done;
                                }
                            }
                        } else {
                            // GM mode: check GM command prefix
                            if (strlen(&GmCommandText) > 0 &&
                                strncmp((char *)chBuf, &GmCommandText,
                                        strlen(&GmCommandText)) == 0) {
                                goto chat_done;
                            }
                        }

                        // IDA L2747: una macro que empieza con '/' NO se envia al
                        // chat -- ya la consumio CheckChatText (gesto) o es un
                        // comando.  Sin este gate, Alt+N con "/Go go" mandaba el
                        // texto ademas de hacer la animacion.
                        if (chBuf[0] != '/')
                            Chat_SendChatLine((const char*)chBuf);
                        chat_done:
                        MacroCooldown = 100;
                    }
                }

                // ── 8. Whisper-target channel (channel 9) ────────────────────
                // Uses WhisperSendBuffer buffer (offset 0x900 from MacroText).
                {
                    // Alt+0 -> macro 10 (IDA: GetAsyncKeyState(48), o sea '0')
                    DWORD uVar9 = (((unsigned short)Platform::GetInput().KeyState('0') >> 8) == 0)
                                ? 1u
                                : (DWORD)(unsigned char)Auth_XorEncode((BYTE *)&WhisperSendBuffer, '\x01');
                    if ((char)uVar9 == '\0') {
                        // SendChat@004C1B90 never emits a C1:00 chat shorter
                        // than 14 bytes (the text terminator is part of it).
                        // This polling branch can be reached with its whisper
                        // buffer empty; its 13-byte frame makes MuEmu read the
                        // fixed PMSG_CHAT_RECV past the received packet.
                        if (WhisperSendBuffer == '\0')
                            goto whisper_done;
                        if (((*(short *)&((CHARACTER*)(uintptr_t)(Hero))->Helper.Type != 0x332) &&
                             (*(short *)&((CHARACTER*)(uintptr_t)(Hero))->Helper.Type != 0x333)) ||
                             (*(char *)&((CHARACTER*)(uintptr_t)(Hero))->SafeZone != '\0'))
                            CheckChatText(&WhisperSendBuffer);   // IDA: sub_497C70

                        if ((char)Chat_Validate(&WhisperSendBuffer) == '\0') {
                            if (ChatTime < 0x33) {
                                bool bDupWhisper = (ChatTime > 0) &&
                                                   (strcmp(&WhisperSendBuffer, &LastSentChatBuf[0]) == 0);
                                if (!bDupWhisper) {
                                size_t tlen = TextEngine::FitBytes(&WhisperSendBuffer, NetText::ChatMessageSize - 1);
                                memcpy(&LastSentChatBuf[0], &WhisperSendBuffer, tlen);
                                LastSentChatBuf[tlen] = '\0';
                                ChatTime = 0x46;

                                // Build and send whisper packet (same XOR+encode pattern)
                                {
                                    const int msgOff = 3 + (int)NetText::CharacterNameSize;
                                    int pktLen = (int)tlen + msgOff;
                                    if ((DWORD)pktLen < 0x401) {
                                        BYTE pkt[0x410];
                                        memset(pkt, 0, sizeof(pkt));
                                        pkt[0] = 0xC1;
                                        pkt[1] = (BYTE)pktLen;
                                        memcpy(pkt + msgOff, &WhisperSendBuffer, tlen);
                                        for (int xi = 3; xi < pktLen; ++xi)
                                            pkt[xi] ^= CNetwork::XorKey[xi & 0x1f];
                                        CSimpleModulus_Encode(0, pkt, pktLen);
                                        gNetwork.SendRaw((char *)pkt, pktLen);
                                    }
                                }
                            } // end if (!bDupWhisper)
                        } else {
                            MacroCooldown = 100;
                        }
                        }
                        whisper_done:;
                    }
                }
            }
        } // end main guard
    }

    // ── GATE: hotkeys de letra solo con el input de chat CERRADO ────────────
    // PORT FIEL de IDA Chat_InputTick @ 0x4B6575..0x4B65DB — son CINCO tests
    // encadenados, cada uno con `jnz` al epílogo (0x4BB807/0x4BB80D/0x4BB924/
    // 0x4BB928), no uno solo:
    //     8a 15 84 9c 55 00   mov  dl, InputEnable    ; g_TextMode
    //     8a 15 71 1d e1 07   mov  dl, ImeModeFlag   ; g_IME_Mode
    //        ... test 0x07EAA11B                    ; TradeOpened
    //     a0 24 a1 ea 07      mov  al, 0x07EAA124   ; GuildCreatorOpened
    //     a0 70 1d e1 07      mov  al, GuildInputEnable   ; g_ChatMode
    // Todo lo que sigue (B @0x4BAD60, R, y las llamadas a sub_482BE0 de Q/W/E
    // en 0x4B666B/0x4B6CE8/0x4B739C/0x4B7A8D) está DESPUÉS de esos saltos.
    // (Las llamadas sub_43D8A0/sub_4041E0 intercaladas son ruido anti-tamper
    // de hash-table — omitidas per policy del proyecto.)
    //
    // En teclado español/latino `@` es AltGr+Q y `GetAsyncKeyState` ve la Q
    // presionada: sin este gate, tipear en el chat dispara el quick-use del
    // hotbar (PMSG_ITEM_USE_RECV) y el server corta la conexión.  El flag que se
    // pone en 1 al abrir el chat es **`g_TextMode` (InputEnable)**, el mismo que
    // usa `HUD_HotkeyTick` (Player_InputTick.cpp).
    if (InputEnable != 0) return;   // g_TextMode  (input de texto activo)
    if (ImeModeFlag != 0) return;   // g_IME_Mode  (composición DBCS/coreano)
    if (TradeOpened != 0) return;   // TradeOpened
    if (GuildCreatorOpened != 0) return;   // GuildCreatorOpened
    if (GuildInputEnable != 0) return;   // g_ChatMode

    // ── 9. 'B' key — toggle body rendering / battle mode ────────────────────
    // HashTable ops are obfuscation noise around the real toggle.
    {
        SHORT sv = Platform::GetInput().KeyState(0x42); // 'B'
        if ((char)((unsigned short)sv >> 8) == (char)(-0x80)) {
            if (BKeyDebounce == 0) {
                BKeyDebounce = 1;
                // HashTable ref-count noise (HashTable_GetNode/HashTable_Insert etc.) — skipped
                // Core toggle:
                char cVar3 = ShopOpened;
                if (cVar3 == '\0') {
                    // B key didn't toggle — early exit conditions
                    return;
                }
                if (BKeyToggleGuard == '\0') {
                    return;
                }
                if (ItemPickedFlag != 0) {
                    return;
                }
                // IDA L6671-6682: se alterna el BYTE 2 de dword_7EAA150 (el
                // mismo que lee la tecla R), no el DWORD entero.  El port
                // escribia `= 2` en el byte 0.
                BYTE* repairFlag = &((BYTE*)&ServerContextId)[2];
                if (*repairFlag) {
                    *repairFlag = 0;
                    RepairEnableFlag = 0;       // RepairEnable_0
                } else {
                    *repairFlag = 2;
                    RepairEnableFlag = 1;
                }
                return;
            }
        } else {
            BKeyDebounce = 0;
        }
    }

    // ── 10. 'R' key ─────────────────────────────────────────────────────────
    {
        SHORT sv = Platform::GetInput().KeyState(0x52); // 'R'
        if ((char)((unsigned short)sv >> 8) == (char)(-0x80)) {
            if (RKeyDebounce == 0) {
                RKeyDebounce = 1;

                // IDA L6902-7068: con la tienda del herrero abierta
                // (ShopOpened && BKeyToggleGuard) y sin item en la mano alterna la
                // reparacion directamente (LABEL_1507); si no, pide tienda
                // cerrada, inventario abierto y nivel >= 80.  Al port le
                // faltaban la primera rama y el `!ShopOpened` de la segunda.
                if (ShopOpened != 0 && BKeyToggleGuard != 0 && ItemPickedFlag == 0) {
                    RepairEnableFlag = (RepairEnableFlag == 0) ? 1 : 0;
                    ((BYTE*)&ServerContextId)[2] = (RepairEnableFlag != 0) ? 2 : 0;
                } else if (ShopOpened == 0 && InventoryOpened != 0 && CharacterAttributePtr != nullptr) {
                    unsigned short level =
                        *(unsigned short*)((char*)CharacterAttributePtr + 0x0e);

                    if (level >= 0x50 &&
                        WarehouseOpened == 0 &&
                        ChaosMixOpened == 0 &&
                        EventWindowOpened == 0 &&
                        GoldenArcherOpenType == 0)
                    {
                        RepairEnableFlag = (RepairEnableFlag == 0) ? 1 : 0;
                        ((BYTE*)&ServerContextId)[2] =
                            (RepairEnableFlag != 0) ? 2 : 0;
                    }
                }
            }
        } else {
            RKeyDebounce = 0;
        }
    }

    // ── 11. Quick-use hotbar keys Q (slot 0), W (slot 1), E (slot 2) ─────────
    // Per IDA L4219-4914. Each key on edge-down triggers an item-use packet
    // for the item in hotbar slot N: `[0xC1, 0x04, 0x26, slot_index]`.
    // Plays sound 33 for type 448 (potion of mana), 32 for types 449-457
    // (other potions/scrolls). Skipped if WarehouseOpened or TradeOpened.
    // Rate-limited by EnableUse: the server acknowledges the item use with
    // 0x26/0xFD and clears this exact latch.
    {
        struct { int vk; int slotIdx; } qwe[] = {
            { 'Q', 0 },
            { 'W', 1 },
            { 'E', 2 },
        };
        // KeyState locals for Q=81, W=87, E=69 — using existing edge-tracking globals
        static BYTE s_qweEdge[3] = {0,0,0};
        for (int i = 0; i < 3; ++i) {
            SHORT sv = Platform::GetInput().KeyState(qwe[i].vk);
            if ((char)((unsigned short)sv >> 8) == (char)(-0x80)) {
                if (s_qweEdge[i] == 0) {
                    s_qweEdge[i] = 1;
                    int slot = (int)Item_FindQuickSlotByCategory(qwe[i].slotIdx);
                    if (slot != -1 &&
                        WarehouseOpened == '\0' &&
                        TradeOpened == '\0')   // !TradeOpened
                    {
                        if ((int)EnableUse <= 0) {
                            EnableUse = 10;
                            // The deployed server expects item use through the
                            // C3/serial path.  Chat_SendPacket only XORs the raw
                            // C1 payload, corrupting the slot on the wire and
                            // causing an immediate disconnect.
                            BYTE pkt[5] = { 0xC1, 0x05, 0x26, (BYTE)(slot + 12), 0x00 };
                            gNetwork.Send(pkt, 5);
                            // Sound feedback by item type
                            int itemType = ItemBehaviorType(*(short*)(OffsetInventoryItems + slot * 0x44));   // 0.97.20
                            if (itemType == 448) {
                                PlayBuffer(33, 0, 0);   // potion mana sound
                            } else if (itemType >= 449 && itemType <= 457) {
                                PlayBuffer(32, 0, 0);   // potion HP / scroll sound
                            }
                        }
                    }
                }
            } else {
                s_qweEdge[i] = 0;
            }
        }
    }

    // ── 12-15. C/V/I/G/P: NO se manejan acá ─────────────────────────────────
    // Los maneja `HUD_HotkeyTick` (src/Player_InputTick.cpp) con el helper
    // por flanco PressKey, incluidos los paquetes 0x52/0x42 de guild/party.
    // No duplicarlos aquí: dos handlers en el mismo frame invierten el panel dos
    // veces y queda cerrado.
}

namespace {
constexpr int kMaxEntries = 5;
char s_entries[kMaxEntries][256];   // [0] = la más reciente
int s_count = 0;
int s_browse = -1;                    // -1 = editando el texto propio
char s_draft[256];

// Campo 0 del input del chat (InputText[0] / InputLength[0]).
char* MessageField() { return InputTextBuffers[0]; }
void SetMessageField(const char* text)
{
    char* field = MessageField();
    memset(field, 0, sizeof(InputTextBuffers[0]));
    const size_t length = TextEngine::CopyTruncated(field, sizeof(InputTextBuffers[0]), text ? text : "");
    reinterpret_cast<DWORD*>(InputTextLengths)[0] = (DWORD)length;
}
}

namespace ChatHistory {
void Push(const char* line)
{
    ResetBrowse();
    if (!line || !*line || (s_count > 0 && strcmp(s_entries[0], line) == 0)) return;
    for (int i = kMaxEntries - 1; i > 0; --i) strcpy(s_entries[i], s_entries[i - 1]);
    snprintf(s_entries[0], sizeof(s_entries[0]), "%s", line);
    if (s_count < kMaxEntries) ++s_count;
}

void ResetBrowse()
{
    s_browse = -1;
    s_draft[0] = 0;
}

bool Browse(bool older)
{
    const int next = s_browse + (older ? 1 : -1);
    if (next < -1 || next >= s_count) return false;
    if (s_browse == -1) snprintf(s_draft, sizeof(s_draft), "%s", MessageField());
    s_browse = next;
    SetMessageField(s_browse == -1 ? s_draft : s_entries[s_browse]);
    return true;
}
}

// ChatListBox.cpp — engine chat-widget object behind ChatHistoryWidget.
//
// What this is
// ------------
// Port del objeto C++ que el mu.exe original crea con
//   operator new(0x5C8) → sub_40C7D0(this) → ChatHistoryWidget = this
// en WinMain @ 0x41F416-0x41F481. Es un objeto de widget de UI derivado
// cuya vtable vive en off_5525CC y cuyo constructor encadena a través
// del ctor base sub_40C5D0. Los dispatches de Render_GameFrame (vtable+0x10)
// y de UIChatLogWindow_AddText (vtable+0x70) dependen de que esté bien
// construido.
//
// Vtable layout (off_5525CC, 30 slots, all __thiscall)
// ----------------------------------------------------
//   slot  off  IDA addr   purpose                 (entries marked * are
//                                                  fully-rendered widget
//                                                  helpers — see notes)
//    0    +00  0x40DB80   ~CChatListBox(flag)       full
//    1    +04  0x40C670   set state              full
//    2    +08  0x40C6D0   set color1             full
//    3    +0C  0x40C6F0   set color2             full
//    4    +10  0x411920   render scroll frame    full (entry called
//                                                       from Render_GameFrame)
//    5    +14  0x40C710   tick / focus           full
//    6    +18  0x40DB40   nullsub                 full
//    7    +1C  0x411B60   maneja el input del scrollbar *completo, pero usa muchos
//                                                  GL globals; safe in our
//                                                  build (deps stubbed)
//    8    +20  0x403A30   nullsub                 full
//    9    +24  0x411A20   key-handler            re-uses ListBox_HandleInput
//                                                  (al final de este archivo)
//   10    +28  0x4118D0   clear list             full
//   11    +2C  0x410D70   nullsub                 full
//   12    +30  0x40CC50   scroll by N            full
//   13    +34  0x410D30   get visible count      full
//   14    +38  0x410D40   set visible count      full
//   15    +3C  0x410D40   set visible count (alt) full
//   16    +40  0x412150   incr scroll-step       full
//   17    +44  0x4122C0   trim oldest            full
//   18    +48  0x412320   recompute scrollbar    full
//   19    +4C  0x40CD80   count visible          full
//   20    +50  0x40CDD0   advance cursor         full
//   21    +54  0x40E230   hit-test del input     *usa sub_40C490 + globals
//   22    +58  0x40CE20   render del fondo del marco (ENORME) full
//   23    +5C  0x40D610   render de línea (ENORME)     full
//   24    +60  0x40D600   render footer thunk    full (thunk to sub_40DEF0)
//   25    +64  0x40E810   hover/click por línea   *completo (usa sub_40C490)
//   26    +68  0x40E400   per-frame button input *full
//   27    +6C  0x410D70   nullsub                 full
//   28    +70  0x40C940   AddText (entry called   full
//                          from UIChatLogWindow_AddText)
//   29    +74  0x40CD30   row visible?            full
//
// Linked list nodes
// -----------------
// Cada entrada de la lista de historial del chat (this[23] = campo+0x5C) es un
// byte block laid out as:
//   +0x00  fwd ptr (DWORD)
//   +0x04  back ptr (DWORD)
//   +0x08  data — el payload del staging byte_55C95F8 que AddText copia.
//          En el binario: remitente[11] en +0, mensaje[256] en +0x0B, tipo
//          (canal 0..5) en +0x10C, extra en +0x110 y el contador de líneas /
//          desvanecido en +0x114. DESVIACION (0.97.40): el remitente mide 41
//          bytes (nombres de 40) y el resto se corre; ver kChatNode*.
// `delete__` recorre la lista doblemente enlazada y libera cada nodo.
//
// Ownership / lifetime
// --------------------
// El objeto vive en el heap, y su dueño es `ChatHistoryWidget`. El destructor
// (sub_40DBA0) se invoca al cerrar el proceso vía el camino de ~Application;
// nuestro build por ahora lo filtra (el teardown de cierre vanilla no está
// ported).
//
// =============================================================================


// Definidos más abajo en este mismo archivo; declarados acá porque el slot 22
// (ChatLB_renderBg) los usa antes de sus definiciones.
extern "C" int g_ChatLB_MouseOnWindow;       // latch para Player_InputTick
static void ChatLB_DrawButton(int Texture, int hover, float x, float y,
                              float Width, float Height, float alpha, DWORD flipBits);

// Helpers definidos más abajo en este mismo archivo.  Linkage C++ (no
// extern "C").
int  __cdecl    ChatListBox_GetFocusState(DWORD* self);                // IDA: FUN_0040c680
void __fastcall ChatListBox_DequeueFront(DWORD* self); // IDA: ChatListBox_DequeueFront (0x0040C580)
int  __cdecl    ListBox_HandleInput(DWORD* self);                            // key-handler (slot 9)
int  __cdecl    ListBox_ScrollUp(DWORD* self, int v);                     // scroll-up helper
int  __cdecl    ChatLB_IncSlot114(BYTE* slot);                               // ++[slot+0x114]

// Chat_BBoxHit — hit-test de bbox, port de sub_40C490 de IDA (lo referencian
// muchos helpers de UI). Se define con nombre propio (Chat_BBoxHit) y se
// expone con el nombre de IDA mediante el #define de abajo.
static int Chat_BBoxHit(int x, int y, int w, int h, int mode)
{
    if (mode == 2) {
        if ((int)MouseX >= x && (int)MouseX < w + x &&
            (int)MouseY >= y - h && (int)MouseY < y) return 1;
    } else {
        if ((int)MouseX >= x && (int)MouseX < w + x &&
            (int)MouseY >= y && (int)MouseY < h + y) return 1;
    }
    return 0;
}
#define Chat_BBoxHit(x,y,w,h,m) Chat_BBoxHit((int)(x),(int)(y),(int)(w),(int)(h),(int)(m))

// DESVIACION: mientras se escribe, el campo de texto ocupa la franja de los botones
// del popup (415..444) y el original los ocultaba. Ahora suben 20 px, quedan siempre
// visibles y siguen respondiendo.
static bool ChatTyping() { return InputEnable != 0 || ImeModeFlag != 0; }
// Los 5 botones del popup (gestos, ver chat, tamano, transparencia, emotes) quedan centrados
// en la pantalla de 640: el cluster original era de 3 y arrancaba en 295.
static float ChatButtonsX() { return 320.0f - (4.0f * ChatListBox_TabButtonSpacing + 16.0f) * 0.5f; }
static float ChatButtonsY()
{
    return ChatTyping() ? ChatListBox_TabButtonsY - 20.0f : ChatListBox_TabButtonsY;
}

// Globals que sólo se usan acá — declarados localmente para no ensanchar globals.h
// for one-off chat-widget statics.
extern "C" {
DWORD g_ChatListBox_NextID    = 0;   // mirror of ChatListBoxNextId (incrementing IDs)
DWORD g_ChatListBox_FocusID_A = 0;   // ChatFocusIdA — focused widget id (capture)
DWORD g_ChatListBox_FocusID_B = 0;   // ChatFocusIdB — alt focused widget id
DWORD g_ChatListBox_LockID    = 0;   // dword_55C9B84 — lock guard for listbox iteration
DWORD g_ChatListBox_ActiveID  = 0;   // dword_55C9B88 — active widget id (keyboard)
} // extern "C"

// Payload del nodo de historial (offsets relativos a node + 8).
constexpr int kChatNodeName    = 0;     // remitente, 40 bytes + NUL (0.97.40; 11 en el binario)
constexpr int kChatNodeText    = 41;    // mensaje[256]           (0x0B en el binario)
constexpr int kChatNodeKind    = 300;   // canal DWORD            (0x10C)
constexpr int kChatNodeExtra   = 304;   // DWORD extra            (0x110)
constexpr int kChatNodeLines   = 308;   // líneas / desvanecido   (0x114)
constexpr int kChatPayloadSize = 312;   // 0x118 en el binario
constexpr int kGuildNodeParty   = 0x2A;  // número de party (nodo +0x32 en el binario)
constexpr int kGuildNodePayload = 0x2C;

// Nodo de las listas del widget. En el binario `next` y `prev` son los dos
// DWORD de +0x00 y +0x04; el payload arranca justo después.
struct ChatLBNode {
    ChatLBNode* next;
    ChatLBNode* prev;
};

static inline BYTE* ChatLBNode_Data(ChatLBNode* node) { return (BYTE*)(node + 1); }
static inline const BYTE* ChatLBNode_Data(const ChatLBNode* node) { return (const BYTE*)(node + 1); }

// Reserva el nodo y lo enlaza delante de head->next (std::list::insert del binario).
static ChatLBNode* ChatLBNode_InsertFront(ChatLBNode* head, size_t payload)
{
    const size_t bytes = sizeof(ChatLBNode) + payload;
    ChatLBNode* node = (ChatLBNode*)malloc(bytes);
    if (!node) return nullptr;
    memset(node, 0, bytes);
    ChatLBNode* next = head->next;
    node->next = next;
    node->prev = next->prev;
    next->prev = node;
    node->prev->next = node;
    return node;
}

// Los campos que en el binario son punteros (this[0], [2], [23], [25], [28] y
// [31]) viven en esta cabecera, delante del bloque de DWORD: así el índice de
// cada campo restante sigue siendo el de IDA en cualquier arquitectura.
struct ChatWidgetPointers {
    void**      vtable;
    ChatLBNode* list1;     // this[2]
    ChatLBNode* list2;     // this[23], líneas
    ChatLBNode* list3;     // this[31], entradas
    ChatLBNode* cursor;    // this[25]
    ChatLBNode* selected;  // this[28]
};

static inline ChatWidgetPointers& ChatWidget_Pointers(void* widget)
{
    return ((ChatWidgetPointers*)widget)[-1];
}

static BYTE* ChatWidget_Allocate(size_t bytes)
{
    BYTE* block = (BYTE*)calloc(1, sizeof(ChatWidgetPointers) + bytes);
    return block ? block + sizeof(ChatWidgetPointers) : nullptr;
}

static void ChatWidget_Free(void* widget)
{
    free(&ChatWidget_Pointers(widget));
}

extern "C" void** ChatWidget_GetVTable(void* widget) { return ChatWidget_Pointers(widget).vtable; }

extern "C" { BYTE g_ChatStagingBuf[kChatPayloadSize] = {0}; } // mirror del staging byte_55C95F8

// Alias para que los nombres estilo IDA sub_XXXX sigan siendo legibles en el cuerpo.
#define dword_55C9B78  g_ChatListBox_NextID
#define dword_55C9B7C  g_ChatListBox_FocusID_A
#define dword_55C9B80  g_ChatListBox_FocusID_B
#define dword_55C9B84  g_ChatListBox_LockID
#define dword_55C9B88  g_ChatListBox_ActiveID
#define byte_55C95F8   g_ChatStagingBuf[0]
#define byte_55C9603   g_ChatStagingBuf[kChatNodeText]
#define dword_55C9704  (*(DWORD*)&g_ChatStagingBuf[kChatNodeKind])
#define dword_55C9708  (*(DWORD*)&g_ChatStagingBuf[kChatNodeExtra])
#define dword_55C970C  (*(DWORD*)&g_ChatStagingBuf[kChatNodeLines])

// En nuestro build 0x055C9B80 ya estaba declarado en globals.cpp (ChatFocusIdB).
// Para no redefinirlo, tratamos el g_ChatListBox_FocusID_B local como un
// slot separado — los dos arrancan en 0, así que el comportamiento es idéntico para
// nuestro código, que no lee el original.

// ---------------------------------------------------------------------------
// Forward declarations of every vtable method.
// Todas usan convención __thiscall: `this` llega en ECX.
// ---------------------------------------------------------------------------
static void __fastcall ChatLB_dtor          (DWORD* self, int /*edx*/, char  flag);  // slot 0
static int  __fastcall ChatLB_setState      (DWORD* self, int /*edx*/, int   v);     // slot 1
static int  __fastcall ChatLB_setColor1     (DWORD* self, int /*edx*/, int a, int b, intptr_t c); // slot 2
static int  __fastcall ChatLB_setColor2     (DWORD* self, int /*edx*/, int a, int b, intptr_t c); // slot 3
static void __fastcall ChatLB_renderScroll  (DWORD* self);                                 // slot 4
static int  __fastcall ChatLB_tick          (DWORD* self, int /*edx*/, int   v);     // slot 5
static void __fastcall ChatLB_tickHook      (DWORD* self, int /*edx*/, int v);              // slot 6: nullsub_6, ret 4
static void __fastcall ChatLB_nullsub       (DWORD* self);                                 // slot 8: ret 0
static int  __fastcall ChatLB_handleScrollIn(DWORD* self);                                 // slot 7
static int  __fastcall ChatLB_keyHandler    (DWORD* self);                                 // slot 9
static void __fastcall ChatLB_clearList     (DWORD* self);                                 // slot 10
static void __fastcall ChatLB_nullsub2      (DWORD* self);                                 // slot 11, 27
static int  __fastcall ChatLB_scrollByN     (DWORD* self, int /*edx*/, int   n);     // slot 12
static int  __fastcall ChatLB_getVisibleCnt (DWORD* self);                                 // slot 13
static int  __fastcall ChatLB_setVisibleCnt (DWORD* self, int /*edx*/, int   v);     // slot 14, 15
static int  __fastcall ChatLB_incrStep      (DWORD* self, int /*edx*/, int   d);     // slot 16
static int  __fastcall ChatLB_trimOldest    (DWORD* self);                                 // slot 17
static void __fastcall ChatLB_recalcScroll  (DWORD* self);                                 // slot 18
static int  __fastcall ChatLB_countVisible  (DWORD* self);                                 // slot 19
static int  __fastcall ChatLB_advanceCursor (DWORD* self);                                 // slot 20
static int  __fastcall ChatLB_hitTestInput  (DWORD* self);                                 // slot 21
static int  __fastcall ChatLB_renderBg      (DWORD* self);                                 // slot 22
static int  __fastcall ChatLB_renderLine    (DWORD* self, int /*edx*/, int   row);   // slot 23
static void __fastcall ChatLB_renderFooter  (DWORD* self);                                 // slot 24
static int  __fastcall ChatLB_lineHover     (DWORD* self, int /*edx*/, int   row);   // slot 25
static int  __fastcall ChatLB_perFrameInput (DWORD* self);                                 // slot 26
static void __fastcall ChatLB_AddText       (DWORD* self, int /*edx*/, char* src, char* msg, int kind, int extra); // slot 28
static int  __stdcall  ChatLB_isRowVisible  (const BYTE* rowData);                                // slot 29

// ---------------------------------------------------------------------------
// Vtable — order matches original off_5525CC byte-for-byte.
// ---------------------------------------------------------------------------
struct ChatLB_VTable {
    void* slot[30];
};

// Definida al final del archivo (bloque "WIDGET DE LISTA DE GUILD").
extern "C" void* GuildListBox_GetVTable(void);

static ChatLB_VTable s_ChatLB_VTable = { {
    /*0x00*/ (void*)ChatLB_dtor,
    /*0x04*/ (void*)ChatLB_setState,
    /*0x08*/ (void*)ChatLB_setColor1,
    /*0x0C*/ (void*)ChatLB_setColor2,
    /*0x10*/ (void*)ChatLB_renderScroll,
    /*0x14*/ (void*)ChatLB_tick,
    /*0x18*/ (void*)ChatLB_tickHook,
    /*0x1C*/ (void*)ChatLB_handleScrollIn,
    /*0x20*/ (void*)ChatLB_nullsub,
    /*0x24*/ (void*)ChatLB_keyHandler,
    /*0x28*/ (void*)ChatLB_clearList,
    /*0x2C*/ (void*)ChatLB_nullsub2,
    /*0x30*/ (void*)ChatLB_scrollByN,
    /*0x34*/ (void*)ChatLB_getVisibleCnt,
    /*0x38*/ (void*)ChatLB_setVisibleCnt,
    /*0x3C*/ (void*)ChatLB_setVisibleCnt,
    /*0x40*/ (void*)ChatLB_incrStep,
    /*0x44*/ (void*)ChatLB_trimOldest,
    /*0x48*/ (void*)ChatLB_recalcScroll,
    /*0x4C*/ (void*)ChatLB_countVisible,
    /*0x50*/ (void*)ChatLB_advanceCursor,
    /*0x54*/ (void*)ChatLB_hitTestInput,
    /*0x58*/ (void*)ChatLB_renderBg,
    /*0x5C*/ (void*)ChatLB_renderLine,
    /*0x60*/ (void*)ChatLB_renderFooter,
    /*0x64*/ (void*)ChatLB_lineHover,
    /*0x68*/ (void*)ChatLB_perFrameInput,
    /*0x6C*/ (void*)ChatLB_nullsub2,
    /*0x70*/ (void*)ChatLB_AddText,
    /*0x74*/ (void*)ChatLB_isRowVisible,
} };

// Helper — aloca una cabeza de lista doblemente enlazada vacía, del tamaño dado.
// Tanto fwd como back apuntan a la propia cabeza, lo que marca la lista como vacía.
static ChatLBNode* ChatLB_NewListHead(size_t payload)
{
    const size_t bytes = sizeof(ChatLBNode) + payload;
    ChatLBNode* head = (ChatLBNode*)malloc(bytes);
    if (!head) return nullptr;
    memset(head, 0, bytes);
    head->next = head;
    head->prev = head;
    return head;
}

// ---------------------------------------------------------------------------
// Construct — port 1:1 completo de sub_40C7D0(this), que primero llama a sub_40C5D0(this).
// Entrada pública: produce el objeto ya construido (con su vtable), listo para
// asignar a ChatHistoryWidget.
// ---------------------------------------------------------------------------
extern "C" void* ChatListBox_Construct(void)
{
    BYTE* p = ChatWidget_Allocate(0x5C8);
    if (!p) return nullptr;

    DWORD* obj = (DWORD*)p;

    // ── sub_40C5D0 (base ctor) ──────────────────────────────────────────────
    // Cabeza de lista 1: en this[2] (offset 0x08), nodo de 0x14
    ChatWidget_Pointers(obj).list1 = ChatLB_NewListHead(0x0C);
    obj[3] = 0;
    obj[7] = ++dword_55C9B78;  // unique ID (sub_40C480)
    obj[8] = 0;
    obj[9] = 0;                // sub_40C670
    obj[10] = 0;
    obj[11] = 0; obj[12] = 0;  // sub_40C690 — pos
    obj[13] = 100; obj[14] = 100; // sub_40C6B0 — size
    obj[15] = 0; obj[17] = 0; obj[18] = 0; // sub_40C6D0 — color1
    obj[16] = 0; obj[19] = 0; obj[20] = 0; // sub_40C6F0 — color2
    obj[21] = 1;

    // ── sub_40C7D0 (derived ctor) ───────────────────────────────────────────
    // Cabeza de lista 2: en this[23] (offset 0x5C), nodo de kChatNodeSize — historial del chat
    ChatWidget_Pointers(obj).list2 = ChatLB_NewListHead(kChatPayloadSize);
    obj[24] = 0;
    // Cabeza de lista 3: en this[31] (offset 0x7C), nodo de kChatNodeSize
    ChatWidget_Pointers(obj).list3 = ChatLB_NewListHead(kChatPayloadSize);
    obj[32] = 0;

    obj[21] = 2;          // override base
    obj[44] = 0;
    obj[29] = 0;
    obj[26] = 0;
    obj[27] = 0;
    obj[45] = 1;          // (gets reset to 0 below)

    ChatWidget_Pointers(obj).vtable = (void**)&s_ChatLB_VTable;  // INSTALL VTABLE

    obj[33] = 150;        // chat fade timer / max entries
    obj[34] = 0;          // scroll cursor
    obj[35] = 6;          // visible row count
    obj[36] = 0;
    obj[37] = 0;
    obj[38] = 0;
    obj[39] = 0x41500000; // 13.0f
    obj[40] = 0;
    obj[41] = 0;
    obj[42] = 0;
    obj[43] = 0;
    obj[46] = 0;
    obj[47] = 0x3ECCCCCD; // ~0.4f
    obj[48] = 0;
    obj[49] = 0;
    memset(p + 200, 0, 0x500);

    // sub_40C690(this, 186, 420)
    obj[11] = 186; obj[12] = 420;
    // sub_40C6B0(this, 268, 250)
    obj[13] = 268; obj[14] = 250;

    ChatWidget_Pointers(obj).selected = ChatWidget_Pointers(obj).list2;    // cursor pointer = list head
    obj[45] = 0;          // reset

    // Clear the staging buffer.
    memset(g_ChatStagingBuf, 0, sizeof(g_ChatStagingBuf));

    return obj;
}

// ===========================================================================
// ChatListBox_ConstructWhisper — port de sub_40E990, el SEGUNDO constructor
// de widget de chat (objeto más chico en WhisperChatWidget, se usa para el input
// de destino de susurro + la lista chica de notificaciones). Misma estructura
// general que ChatListBox_Construct pero con:
//   * smaller list node size (0x18 instead of 0x120)
//   * 24 visible rows instead of 6
//   * position (460, 387), size (170, 250)
//   * vtable off_5526EC — 13 de los 30 slots DIFIEREN de off_5525CC.
//
// Instala la vtable propia del guild (`s_GuildLB_VTable`, definida al final
// del archivo): `RenderGuildList` usa este objeto para dibujar los miembros, y
// con la vtable del chat el slot 4 correría los métodos del CHAT sobre él.
// ===========================================================================
extern "C" void* ChatListBox_ConstructWhisper(void)
{
    BYTE* p = ChatWidget_Allocate(0xBC);
    if (!p) return nullptr;

    DWORD* obj = (DWORD*)p;

    // sub_40C5D0 (ctor base) — igual que en el constructor principal.
    ChatWidget_Pointers(obj).list1 = ChatLB_NewListHead(0x0C);
    obj[3] = 0;
    obj[7] = ++dword_55C9B78;
    obj[9] = 0;
    obj[11] = 0; obj[12] = 0;
    obj[13] = 100; obj[14] = 100;
    obj[15] = 0; obj[17] = 0; obj[18] = 0;
    obj[16] = 0; obj[19] = 0; obj[20] = 0;
    obj[21] = 1;

    // sub_40E990 derived ctor — note 0x18 list-node size and 24 visible.
    ChatWidget_Pointers(obj).list2 = ChatLB_NewListHead(0x10);
    obj[24] = 0;
    ChatWidget_Pointers(obj).list3 = ChatLB_NewListHead(0x10);
    obj[32] = 0;

    obj[21] = 2;
    obj[44] = 0;
    obj[29] = 0;
    obj[26] = 0;
    obj[27] = 0;
    obj[45] = 0;

    // vtable off_5526EC — propia del widget de guild (ver final del archivo)
    ChatWidget_Pointers(obj).vtable = (void**)GuildListBox_GetVTable();

    obj[33] = 150;
    obj[34] = 0;
    obj[35] = 24;          // ← differs from main (was 6)
    obj[36] = 0;
    obj[37] = 0;
    obj[38] = 0;
    obj[39] = 0x41500000;  // 13.0f
    obj[40] = 0;
    obj[41] = 0;
    obj[42] = 0;
    obj[43] = 0;
    obj[46] = 0;

    obj[11] = 460; obj[12] = 387;   // sub_40C690(460, 387)
    obj[13] = 170; obj[14] = 250;   // sub_40C6B0(170, 250)

    return obj;
}

// ===========================================================================
// MÉTODOS DE LA VTABLE — ports 1:1 de IDA, en orden de vtable.
// ===========================================================================

// slot 0 — ~CChatListBox(char flag).  IDA: sub_40DB80
//   if (flag&1) free this;  invoca sub_40DBA0 (el teardown real).
//   No tenemos portado el sub_40DBA0 completo (teardown de la lista enlazada); dejamos
//   que las listas se filtren al salir del proceso — no bloquea nada.
static void __fastcall ChatLB_dtor(DWORD* self, int /*edx*/, char flag)
{
    if (flag & 1) {
        // Best-effort: liberar las cabezas de lista (sus nodos pueden filtrarse — los ports de
        // sub_410E30 / sub_411360 not done).
        ChatWidgetPointers& ptrs = ChatWidget_Pointers(self);
        if (ptrs.list1) free(ptrs.list1);
        if (ptrs.list2) free(ptrs.list2);
        if (ptrs.list3) free(ptrs.list3);
        ChatWidget_Free(self);
    }
}

// slot 1 — sub_40C670
static int __fastcall ChatLB_setState(DWORD* self, int, int v)
{
    self[9] = v;
    return v;
}

// slot 2 — sub_40C6D0
static int __fastcall ChatLB_setColor1(DWORD* self, int, int a, int b, intptr_t c)
{
    self[15] = a;
    self[17] = b;
    self[18] = c;
    return c;
}

// slot 3 — sub_40C6F0
static int __fastcall ChatLB_setColor2(DWORD* self, int, int a, int b, intptr_t c)
{
    self[16] = a;
    self[19] = b;
    self[20] = c;
    return c;
}

// slot 4 — sub_411920 — render del scroll: itera la lista visible y renderiza
// cada fila vía vtable[+92]; el fondo vía vtable[+88]; el encabezado vía [+80]; el
// pie vía [+96]. La llama Render_GameFrame (vtable+0x10).
static void __fastcall ChatLB_renderScroll(DWORD* self)
{
    // El chat clásico sigue el borde incluso al cambiar resolución en Opciones.
    if (!g_bUseChatListBox && self == (DWORD*)ChatHistoryWidget) {
        self[11] = (DWORD)Ui::ClassicChatX(gWindow.GetRightShift());
        self[12] = (DWORD)Ui::ClassicChatY;
    }
    typedef void (__fastcall *FnVoid)(DWORD*);
    typedef int  (__fastcall *FnRow )(DWORD*, int /*edx*/, int row);

    void** vt = ChatWidget_GetVTable(self);

    ((FnVoid)vt[22])(self);  // *this+88 — render BG
    ((FnVoid)vt[20])(self);  // *this+80 — render header

    Gfx::Color3f(1.0f, 1.0f, 1.0f);
    if (gFont.GetTextDC()) gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));  // we don't have plain g_hFont; bold is closest

    int i = 0;
    while (i < (int)self[35]) {
        if (!ChatWidget_Pointers(self).cursor || ChatWidget_Pointers(self).cursor == ChatWidget_Pointers(self).list2) break;
        int v3 = ((FnRow)vt[23])(self, 0, i);
        if (v3 >= 0) {
            if (!v3) --i;
        } else {
            i -= v3;
        }
        ++i;
        ChatWidget_Pointers(self).cursor = ChatWidget_Pointers(self).cursor->next;  // advance cursor
    }

    ((FnVoid)vt[24])(self);  // *this+96 — render footer
}

// slot 5 — sub_40C710 — tick de foco. Drena la lista base y despacha hacia
// vtable methods 24/28/32/36 and walks focus state machine.
static int __fastcall ChatLB_tick(DWORD* self, int, int v)
{
    if (!g_bUseChatListBox && self == (DWORD*)ChatHistoryWidget) {
        self[11] = (DWORD)Ui::ClassicChatX(gWindow.GetRightShift());
        self[12] = (DWORD)Ui::ClassicChatY;
    }
    if (self == (DWORD*)(uintptr_t)WhisperChatWidget && GuildOpened)
        self[11] = (DWORD)(gWindow.PanelOrigin(Ui::Guild) + 10);
    typedef int  (__fastcall *FnInt)(DWORD*);
    typedef void (__fastcall *FnVoid)(DWORD*);
    typedef void (__fastcall *FnInt2)(DWORD*, int, int);

    void** vt = ChatWidget_GetVTable(self);

    while (self[3]) {
        ChatListBox_DequeueFront(self);
        if (!((FnInt)vt[9])(self)) {
            ((FnVoid)vt[8])(self);
        }
    }
    ((FnInt2)vt[6])(self, 0, v);

    if (v == 1) return 0;

    if (!Chat_BBoxHit(self[11], self[12], self[13], self[14], self[21])) {
        return ((FnInt)vt[7])(self);
    }
    if (!dword_55C9B80) {
        if (dword_55C9B7C && dword_55C9B7C != self[7]) {
            return 0;
        }
        dword_55C9B80 = self[7];
    }
    if (ChatListBox_GetFocusState(self)) {
        return ((FnInt)vt[7])(self);
    }
    DWORD vid = self[7];
    if (dword_55C9B80 == vid || dword_55C9B7C == vid) {
        return ((FnInt)vt[7])(self);
    }
    return 0;
}

// IDA 0x40DB40 (slot 6) is `retn 4`; 0x403A30 (slot 8) is `retn`.
// ChatLB_tick passes one stack argument to slot 6. Sharing the zero-argument
// stub left it on the stack; the optimized tick epilogue then returned to its
// saved EBP instead of its caller (Release crash on entering the world).
static void __fastcall ChatLB_tickHook(DWORD* /*self*/, int /*edx*/, int /*v*/) {}
// slots 8, 11, 27 — no stack arguments.
static void __fastcall ChatLB_nullsub (DWORD* /*self*/) {}
static void __fastcall ChatLB_nullsub2(DWORD* /*self*/) {}

// slot 7 — sub_411B60 — handle scrollbar / focus / per-frame input.
// Full 1:1 port of IDA sub_411B60.  Implements:
//   * Scroll asíncrono con las flechas (Arriba/Abajo con contador de rampa en this[27])
//   * Arrastre del pulgar del scrollbar con el mouse (this[42], this[43] son contadores de rampa
//     para click sostenido; this[36..40] llevan la geometría que escribe el slot 18
//     ChatLB_recalcScroll)
//   * Botones de flecha arriba/abajo en los extremos del scrollbar (llaman a
//     vtable[+0x30] = ChatLB_scrollByN with ±1)
//   * Bandas de scroll de página arriba/abajo del pulgar (llaman a scrollByN(±visible))
//   * Loop de hit-test de las filas de contenido, abajo (delega en el slot 25)
//
// External deps:
//   PlayBuffer / sub_40C500 — soft-stubbed (sound + key-repeat dispatch)
//   unk_83A4128            — acumulador del scroll de rueda (nosotros usamos un static)
extern "C" int  MouseOnWindow;
extern "C" int  g_ChatLB_MouseOnWindow;
static int g_ChatLB_WheelAccum = 0;     // mirror of unk_83A4128
static DWORD g_ChatLB_WheelTick = 0;

// DESVIACION: en el binario nadie escribe unk_83A4128 (sólo lo lee y lo pone en
// 0 sub_411B60), así que la rueda nunca movía las listas.  WM_MOUSEWHEEL lo
// alimenta en muescas; lo consume el widget bajo el cursor y se descarta si
// ningún widget lo toma en 200 ms, para que no se aplique al pasar por otro.
void ChatListBox_AddWheel(int notches)
{
    if (Platform::GetTimer().Ticks() - g_ChatLB_WheelTick > 200) g_ChatLB_WheelAccum = 0;
    g_ChatLB_WheelAccum += notches;
    g_ChatLB_WheelTick = Platform::GetTimer().Ticks();
}

// Soft helpers — wired to no-ops until the engine sound/keyrepeat is ported.
static inline void ChatLB_PlayBuffer(int /*id*/, int /*p2*/, int /*p3*/) {}
static inline void ChatLB_DispatchKey(DWORD* /*self*/, int /*key*/, int /*p2*/, int /*p3*/) {}

static int __fastcall ChatLB_handleScrollIn(DWORD* self)
{
    typedef int  (__fastcall *FnRow )(DWORD*, int, int);
    typedef int  (__fastcall *FnInt )(DWORD*);
    typedef int  (__fastcall *FnIntI)(DWORD*, int /*edx*/, int);
    typedef void (__fastcall *FnVoid)(DWORD*);
    typedef void (__fastcall *FnVoidI)(DWORD*, int /*edx*/, int);

    void** vt = ChatWidget_GetVTable(self);
    int  v17 = 0;
    bool keyHandled = false;

    // Ver la nota de MouseOnWindow al final del archivo: el flag se recalcula
    // entero en cada tick y se publica al salir para que Player_InputTick lo lea.
    MouseOnWindow = 0;

    // ── Scroll con flechas (sólo cuando este widget tiene el foco del teclado) ──
    if (self[26] == 1 && dword_55C9B88 == self[7]) {
        Platform::GetInput().KeyState(VK_LEFT);
        Platform::GetInput().KeyState(VK_RIGHT);

        // Up arrow → scrollByN(+1) with ramp.
        if (((WORD)Platform::GetInput().KeyState(VK_UP) >> 8) == 0x80) {
            keyHandled = true;
            DWORD ramp = self[27];
            if (ramp == 0) {
                ChatLB_DispatchKey(self, 13, 0, 0);
                self[27] = 1;
            } else if (ramp <= 5) {
                self[27] = ramp + 1;
            } else {
                ChatLB_DispatchKey(self, 13, 0, 0);
            }
        }
        // Down arrow → scrollByN(-1) with ramp.
        if (((WORD)Platform::GetInput().KeyState(VK_DOWN) >> 8) == 0x80) {
            DWORD ramp = self[27];
            if (ramp == 0) {
                ChatLB_DispatchKey(self, 14, 0, 0);
                self[27] = 1;
            } else if (ramp <= 5) {
                self[27] = ramp + 1;
            } else {
                ChatLB_DispatchKey(self, 14, 0, 0);
            }
        } else if (!keyHandled) {
            *(float*)&self[27] = 0.0f;
        }
    }

    // ── el slot 21 (hit-test del input) decide si el mouse está sobre este widget ──
    // IDA: `(*(...)(*(_DWORD *)this + 84))(this)` → +84 BYTES = entrada 21 (no la
    // 20, advanceCursor).  El slot 21 es el ÚNICO que escribe self[48] (el flag
    // "mouse cerca de la barra de chat"), del que dependen el render (slot 24) y
    // el input (slot 26) de los 3 botones popup.
    if (((FnInt)vt[21])(self)) {
        // Wheel-scroll accumulator drains here.
        if (g_ChatLB_WheelAccum && Platform::GetTimer().Ticks() - g_ChatLB_WheelTick > 200)
            g_ChatLB_WheelAccum = 0;
        if (g_ChatLB_WheelAccum) {
            ((FnVoidI)vt[12])(self, 0, -3 * g_ChatLB_WheelAccum);
            g_ChatLB_WheelAccum = 0;
        }

        if (!MouseLButtonPush || ChatListBox_GetFocusState(self)) {
            // Mouse not pressed — clear ramp counters.
            *(float*)&self[42] = 0.0f;
            *(float*)&self[43] = 0.0f;
            goto LABEL_53;
        }

        dword_55C9B88 = self[7];
        ((FnVoid)vt[26])(self);   // recompute scrollbar thumb geometry

        // Adjust scrollbar offset for chat list-box mode (8-px nudge).
        {
        DWORD modeFlag = self[45];
        int v6 = (modeFlag == 1) ? 8 : 0;

        // ── Up arrow button (top of scrollbar) ──
        int btnX = v6 + (int)self[11] + (int)self[13] - 21;
        int btnY = (int)self[12] + (modeFlag != 1 ? 8 : 0) - (int)self[14];
        if (Chat_BBoxHit(btnX, btnY, 13, 13, 1)) {
            DWORD r = self[42];
            if (r == 0) {
                ((FnVoidI)vt[12])(self, 0, -1);
                ChatLB_PlayBuffer(25, 0, 0);
                self[42] = 1;
            } else if (r <= 15) {
                self[42] = r + 1;
            } else {
                ((FnVoidI)vt[12])(self, 0, -1);
            }
        }
        // ── Down arrow button (bottom of scrollbar) ──
        btnY = (int)self[12] - (modeFlag != 1 ? 21 : 13);
        if (Chat_BBoxHit(btnX, btnY, 13, 13, 1)) {
            DWORD r = self[42];
            if (r == 0) {
                ((FnVoidI)vt[12])(self, 0, 1);
                ChatLB_PlayBuffer(25, 0, 0);
                self[42] = 1;
            } else if (r <= 15) {
                self[42] = r + 1;
            } else {
                ((FnVoidI)vt[12])(self, 0, 1);
            }
        }

        // Abajo: sólo si la lista desborda la ventana visible.
        int total = ((FnInt)vt[19])(self);
        if (total < (int)self[35]) {
            v17 = 1; MouseOnWindow = 1; goto LABEL_53;
        }

        // ── Thumb drag region ──
        float* fself = (float*)self;
        int trackX = v6 + (int)self[11] + (int)self[13] - 19;
        int thumbY = (int)fself[38];
        int thumbH = (int)fself[40];
        if (Chat_BBoxHit(trackX, thumbY, (int)fself[39], thumbH, 1)) {
            // Mouse adentro del pulgar — arranca el arrastre si no había uno ya.
            if (!ChatListBox_GetFocusState(self) && !dword_55C9B7C) {
                dword_55C9B7C = self[7];
                ((FnVoidI)vt[1])(self, 0, 2);   // setState(2 = dragging)
                fself[41] = (float)((double)MouseY - (double)fself[38]);
            }
        }
        // ── Page-up band (above thumb) ──
        else if (Chat_BBoxHit(trackX, (int)fself[36], (int)fself[39],
                              (int)(fself[38] - fself[36]), 1)) {
            DWORD r = self[43];
            if (r == 0) {
                ((FnVoidI)vt[12])(self, 0, -(int)self[35]);
                self[43] = 1;
            } else if (r > 15) {
                ((FnVoidI)vt[12])(self, 0, -(int)self[35]);
            } else {
                self[43] = r + 1;
            }
        }
        // ── Page-down band (below thumb) ──
        else if (Chat_BBoxHit(trackX, (int)(fself[40] + fself[38]), (int)fself[39],
                              (int)(fself[37] - fself[38] - fself[40]), 1)) {
            DWORD r = self[43];
            if (r == 0) {
                ((FnVoidI)vt[12])(self, 0, (int)self[35]);
                self[43] = 1;
            } else if (r > 15) {
                ((FnVoidI)vt[12])(self, 0, (int)self[35]);
            } else {
                self[43] = r + 1;
            }
        }
        }
LABEL_53:
        v17 = 1; MouseOnWindow = 1;
    } else if (ChatListBox_GetFocusState(self) == 1) {
        // El widget tenía el foco pero el mouse salió del rect — manejar la soltada del pulgar.
        if (MouseLButtonPush) {
            float* fself = (float*)self;
            MouseOnWindow = 1;
            int rows = 3 * (((int)self[12] - (int)MouseY + 5) / 40);
            self[35] = (DWORD)rows;
            if (rows < 3) self[35] = 3;
            else if (rows > 30) self[35] = 30;

            int total = ((FnInt)vt[19])(self);
            if (total >= (int)self[35] &&
                total - (int)self[34] < (int)self[35]) {
                self[34] = (DWORD)(total - (int)self[35]);
            }
            (void)fself;
        } else {
            ((FnVoidI)vt[1])(self, 0, 0);  // setState(0 = idle)
            if (dword_55C9B7C == self[7]) dword_55C9B7C = 0;
        }
    } else if (ChatListBox_GetFocusState(self) == 2) {
        // Currently dragging the thumb.
        if (!MouseLButtonPush) {
            ((FnVoidI)vt[1])(self, 0, 0);
            if (dword_55C9B7C == self[7]) dword_55C9B7C = 0;
        } else {
            float* fself = (float*)self;
            MouseOnWindow = 1;
            float newY = (float)((double)MouseY - (double)fself[41]);
            fself[38] = newY;
            int total = ((FnInt)vt[19])(self);
            if (newY <= fself[37] - fself[40]) {
                float pad = (fself[40] <= 2.0f) ? 1.0f : 0.0f;
                self[34] = (DWORD)((double)total *
                    ((double)(fself[37] - fself[38] - fself[40] + 0.5f) /
                     (double)(fself[37] - fself[36] - pad)));
            } else {
                fself[34] = 0.0f;
            }
        }
    }

    // IDA sub_411B60 LABEL_76: `(*(...)(*(_DWORD *)this + 80))(this)`.
    // +80 BYTES = entrada 20 de la vtable = sub_40CDD0 (advanceCursor), NO la
    // 18 (+72 = recalcScroll): advanceCursor es la que deja self[25] apuntando al
    // inicio de la ventana visible, que es lo que consume el loop de abajo.
    ((FnVoid)vt[20])(self);

    // ── Per-row hit-test loop (slot 25 = lineHover) ─────────────────────────
    if (!dword_55C9B84) {
        int i = 0;
        while (i < (int)self[35]) {
            if (!ChatWidget_Pointers(self).cursor || ChatWidget_Pointers(self).cursor == ChatWidget_Pointers(self).list2) break;
            int v15 = ((FnRow)vt[25])(self, 0, i);
            if (v15 >= 0) {
                if (!v15) --i;
            } else {
                i -= v15;
            }
            ++i;
            ChatWidget_Pointers(self).cursor = ChatWidget_Pointers(self).cursor->next;
        }
    }

    // Publicar el flag para Player_InputTick (ver nota de MouseOnWindow).
    g_ChatLB_MouseOnWindow = MouseOnWindow;
    return v17;
}

// slot 9 — sub_411A20 — reusa ListBox_HandleInput, definida al final de este archivo.
static int __fastcall ChatLB_keyHandler(DWORD* self) { return ListBox_HandleInput(self); }

// slot 10 — sub_4118D0 — wipe entire list, decrement count per node.
static void __fastcall ChatLB_clearList(DWORD* self)
{
    ChatLBNode* v2 = ChatWidget_Pointers(self).list2;
    ChatLBNode* i  = v2->next;
    while (i != v2) {
        ChatLBNode* v4 = i;
        i = i->next;
        v4->prev->next = v4->next;
        v4->next->prev = v4->prev;
        free(v4);
        --self[24];
    }
    self[34] = 0;
}

// slot 12 — sub_40CC50 — scroll de N páginas (negativo = página abajo). Cuando
// el global `g_bUseChatListBox` no está seteado y el argumento es -6 (el "página-previa" especial),
// recorremos la lista para calcular cuántas entradas entran. Si no, sólo desplazamos
// el scroll en -N y lo clampeamos a [0, count-visible].
static int __fastcall ChatLB_scrollByN(DWORD* self, int, int a2)
{
    typedef int (__fastcall *FnInt)(DWORD*);
    void** vt = ChatWidget_GetVTable(self);

    int result = (int)self[24];
    if ((unsigned)result < self[35]) return result;

    if (g_bUseChatListBox || self[34] || a2 != -6) {
        self[34] -= a2;
    } else {
        ChatLBNode* v4 = ChatWidget_Pointers(self).list2;
        int v5 = 0;
        unsigned v6 = 0;
        ChatLBNode* v7 = v4->next;
        int v9 = 1;
        if (v7 != v4) {
            for (;;) {
                const DWORD lines = *(DWORD*)(ChatLBNode_Data(v7) + kChatNodeLines);
                v5 += (int)(lines - v6 + 1);
                if (v6 < lines) v6 = lines;
                if (v5 == 6) break;
                if (v5 > 6) { --v9; break; }
                v7 = v7->next;
                int v8 = ++v9;
                if (v7 == v4) {
                    self[34] = v8;
                    goto scrollByN_clamp;
                }
            }
        }
        self[34] = v9;
    }
scrollByN_clamp:
    {
        int s = (int)self[34];
        if (s >= 0) {
            int max = ((FnInt)vt[19])(self) - (int)self[35];
            if (s > max) self[34] = max;
        } else {
            self[34] = 0;
        }
    }
    return (int)self[34];
}

// slot 13 — sub_410D30 — return self[35] (visible row count).
static int __fastcall ChatLB_getVisibleCnt(DWORD* self) { return (int)self[35]; }

// slot 14, 15 — sub_410D40 — set self[35].
static int __fastcall ChatLB_setVisibleCnt(DWORD* self, int, int v)
{
    self[35] = v;
    return v;
}

// slot 16 — sub_412150 — increment scroll-step and clamp >= 3.
static int __fastcall ChatLB_incrStep(DWORD* self, int, int d)
{
    int r = 3 * d + (int)self[35];
    self[35] = r;
    if (r < 3) { self[35] = 3; return 3; }
    return r;
}

// slot 17 — sub_4122C0 — trim list down to self[33] entries.
static int __fastcall ChatLB_trimOldest(DWORD* self)
{
    int v2 = (int)self[24];
    int max = (int)self[33];
    int r = max;
    if (v2 >= max) {
        int v4 = 0;
        if (v2 - max > 0) {
            do {
                ChatLBNode* v5 = ChatWidget_Pointers(self).list2->prev;
                v5->prev->next = v5->next;
                v5->next->prev = v5->prev;
                free(v5);
                --self[24];
                ++v4;
                r = v2 - max;
            } while (v4 < r);
        }
    }
    return r;
}

// slot 18 — sub_412320 — recalcula la geometría del scrollbar (this[36..40]). El
// original es asm x87 inline; acá espejamos la matemática de floats en C plano.
static void __fastcall ChatLB_recalcScroll(DWORD* self)
{
    typedef int (__fastcall *FnInt)(DWORD*);
    void** vt = ChatWidget_GetVTable(self);

    float* fself = (float*)self;
    int v2 = (int)self[12];
    int v8;
    if (self[45] == 1) {
        v8 = v2 - 12;
        fself[36] = (float)(v2 - (int)self[14] + 12);
    } else {
        v8 = v2 - 17;
        fself[36] = (float)(v2 - (int)self[14] + 21);
    }
    fself[37] = (float)v8;

    int total = ((FnInt)vt[19])(self);
    double v4;
    if (total <= 0) {
        v4 = 1.0;
    } else {
        v4 = (double)(int)self[35] / (double)total;
        if (v4 >= 1.0) v4 = 1.0;
    }
    fself[40] = (float)(v4 * (fself[37] - fself[36]));
    if (fself[40] < 2.0f) fself[40] = 2.0f;

    double v6;
    if (total <= 0) {
        v6 = 0.0;
    } else {
        v6 = (double)(int)self[34] / (double)total;
    }
    double v7 = fself[40] <= 2.0f ? (double)fself[40] : 0.0;
    fself[38] = (float)(fself[37] - (fself[37] - fself[36] - (float)v7) * (float)v6 - fself[40]);
}

// slot 19 — sub_40CD80 — count visible rows (filters via vtable[+116]).
static int __fastcall ChatLB_countVisible(DWORD* self)
{
    typedef int (__stdcall *FnRow)(const BYTE*);
    void** vt = ChatWidget_GetVTable(self);

    int v1 = 0;
    if (!ChatDisplayToggle || g_bUseChatListBox) {
        ChatLBNode* v3 = ChatWidget_Pointers(self).list2;
        ChatLBNode* v4 = v3->next;
        if (v4 != v3) {
            do {
                if (((FnRow)vt[29])(ChatLBNode_Data(v4))) ++v1;
                v4 = v4->next;
            } while (v4 != ChatWidget_Pointers(self).list2);
        }
    }
    return (int)self[24] - v1;
}

// slot 20 — sub_40CDD0 — advance cursor over [scroll] entries.
static int __fastcall ChatLB_advanceCursor(DWORD* self)
{
    typedef int (__stdcall *FnRow)(const BYTE*);
    void** vt = ChatWidget_GetVTable(self);

    int v2 = 0;
    int result = (int)self[34];
    ChatWidgetPointers& ptrs = ChatWidget_Pointers(self);
    ptrs.cursor = ptrs.list2->next;
    if (result > 0) {
        do {
            if (ptrs.cursor == ptrs.list2) break;
            if (!((FnRow)vt[29])(ChatLBNode_Data(ptrs.cursor))) ++v2;
            ptrs.cursor = ptrs.cursor->next;
            result = (int)self[34];
        } while (v2 < result);
    }
    return result;
}

// slot 21 — sub_40E230 — input panel hit-test + right-click "copy sender
// name" support.  Full port:
//   * Si hay una fila con foco (this[28] != this[23]) Y el usuario
//     hizo click derecho, copia el nombre del remitente de esa fila (en +8 del payload del nodo)
//     a InputText[1] (el input de destino del susurro) y actualiza su longitud.
//   * Reset focused row to list head.
//   * Marca el diálogo de chat como "activo" (this[48] = 1) cuando el mouse está en la
//     banda del input de la fila inferior (160..480, 386..436); lo limpia cuando el mouse
//     is above y=416.
//   * Devuelve distinto de cero cuando el mouse está sobre la tira del encabezado del scroll del chat
//     (el botón de cerrar del borde derecho) O sobre una de las 3
//     bandas de toggle de canal de abajo (cuando está activo).
//
// flt_5590B0/B4/B8 son ChatListBox_TabButtonsX/Y/Spacing (globals.cpp, leídos
// del binario = 295 / 417 / 18).
// InputText/InputLength alias InputTextBuffers / InputTextLengths
// (ver HUD_Pass4.cpp). Usamos los mismos #define acá para compartir el storage
// with WM_CHAR + RenderInputText.
#define InputText   InputTextBuffers
#define InputLength ((int*)(void*)InputTextLengths)

static int __fastcall ChatLB_hitTestInput(DWORD* self)
{
    ChatWidgetPointers& ptrs = ChatWidget_Pointers(self);
    ChatLBNode* v2 = ptrs.selected;
    if (v2 != ptrs.list2 && MouseRButton) {
        // Copia el "nombre del remitente" de la fila con foco al input de susurro.
        const char* sender = (const char*)ChatLBNode_Data(v2);
        strncpy((char*)InputText[1], sender, 0x100);
        InputLength[1] = (int)strlen((const char*)InputText[1]);
    }
    ptrs.selected = ptrs.list2;

    // Toggle "input dialog active" flag based on mouse Y band.
    if (ChatTyping() || EmoteMenu::AnyOpen() || Chat_BBoxHit(160, 436, 320, 50, 1)) {
        self[48] = 1;
    } else if ((int)MouseY < 416) {
        self[48] = 0;
    }

    // Condición de retorno #1: mouse adentro de la tira del botón de cerrar, en el borde
    // derecho (this[13]+this[11]-30, this[12]-6, 33, this[14]-2 con modo 2).
    if (Chat_BBoxHit((int)self[13] + (int)self[11] - 30, (int)self[12] - 6,
                     33, (int)self[14] - 2, 2)) {
        return 1;
    }
    // Return condition #2 — IDA:
    //   this[48] == 1 && sub_40C490((long long)ChatListBox_TabButtonsX, (long long)ChatListBox_TabButtonsY,
    //                               (long long)(ChatListBox_TabButtonSpacing * 3.0), 16, 1)
    // = la franja COMPLETA de los 3 botones: x∈[295, 349), y∈[417, 433).
    if (self[48] == 1 && Chat_BBoxHit((int)ChatButtonsX(), (int)ChatButtonsY(),
                                      (int)(ChatListBox_TabButtonSpacing * 5.0f), 16, 1)) {
        return 1;
    }
    return 0;
}

// slot 22 — sub_40CE20 — full chat-frame BG render.  When g_bUseChatListBox
// (g_bUseChatListBox) is enabled, draws:
//   * Alpha-tinted background quad (RenderColor at chat box bounds)
//   * Bitmap de la esquina superior (252) en el borde de arriba
//   * Vertical strip bitmaps (1281) tiling between top and bottom
//   * Bottom corner-piece bitmap (252)
//   * Two scrollbar arrows (1284) with hover hi-lighting (sub_40DCE0 — soft)
//   * Fondo (1283) y pulgar (1282) del scrollbar vertical cuando el contenido
//     excede la ventana visible — usa self[+0x90/+0x94/+0x98] para las
//     coordenadas del pulgar, que setea el slot 18 (recalcScroll).
//   * Active-channel tag header (CUIRenderText route → UI_DrawText in our
//     build).
// Incrementa self[46] (contador de frames) al final, para el parpadeo del cursor del slot 23.
//
// Las constantes de borde (VertexWaveAmplitude..flt_552664 y ImpulseScaleBaseB) son las del
// binario; ver la tabla dentro de la función.
extern "C" SIZE* __cdecl Text_MeasureBox(int x, int y, const char* lpString,
                                      int boxWidth, char style, int extraSize);
static int __fastcall ChatLB_renderBg(DWORD* self)
{
    // ── PORT FIEL de IDA sub_40CE20 ──────────────────────────────────────────
    // Constantes leídas del binario en 0x552644..0x552664 y 0x55256C:
    //   VertexWaveAmplitude=28  552648=7  55264C=2  552650=4  552654=21
    //   552658=8       55265C=22 552660=5  552664=12 55256C=1.0
    // Texturas: 252=Message_box2, 1280=nis_rsframe (grip), 1281=nis_vframe
    //   (bordes), 1282=nis_bar (thumb), 1283=nis_back (riel), 1284=nis_btnarrow.
    typedef void (__fastcall *FnVoidSelf)(DWORD*);
    typedef int  (__fastcall *FnIntSelf )(DWORD*);
    void** vt = ChatWidget_GetVTable(self);

    if (g_bUseChatListBox == 1) {
        const float fx = (float)(int)self[11];   // x
        const float fw = (float)(int)self[13];   // width

        int rows3  = (int)self[35] / 3;
        int height = 40 * rows3 + 10;
        self[14] = (DWORD)height;
        int yTop = (int)self[12] - height;       // var_304 (entero)

        EnableAlphaTest(true);

        // Fondo negro semitransparente.  alpha = 1.0 - self[47]; self[47] es el
        // mismo campo que cicla el botón 3 del popup (0.2 … 0.9), así que a más
        // transparencia elegida, más se ve el mundo detrás.
        Gfx::Color4f(0.0f, 0.0f, 0.0f, 1.0f - *(float*)&self[47]);
        GL_DrawRect(fx, (float)((int)self[12] - height), fw, (float)height + 12.0f);
        Gfx::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
        GL_ResetState();                          // DisableAlphaBlend

        // Tapa superior (5 px).
        GL_DrawTexture(252, fx, (float)yTop, fw, 5.0f,
                     0.0f, 0.0f, 0.83203125f, 0.625f, 1, 1);

        // Bordes verticales, en tramos de 40 px, a izquierda y derecha.
        yTop += 5;
        for (int s = 0; s < rows3; ++s) {
            const float fy = (float)yTop;
            GL_DrawTexture(1281, fx,                  fy, 5.0f, 40.0f, 0,0, 0.625f, 0.625f, 1, 1);
            GL_DrawTexture(1281, fx + fw - 5.0f,      fy, 5.0f, 40.0f, 0,0, 0.625f, 0.625f, 1, 1);
            yTop += 40;
        }
        // Tramo final, solapado 22 px hacia arriba (flt_55265C).
        {
            const float fy = (float)yTop - 22.0f;
            GL_DrawTexture(1281, fx,             fy, 5.0f, 40.0f, 0,0, 0.625f, 0.625f, 1, 1);
            GL_DrawTexture(1281, fx + fw - 5.0f, fy, 5.0f, 40.0f, 0,0, 0.625f, 0.625f, 1, 1);
        }

        // ── Hover: 1=flecha arriba, 2=flecha abajo, 3=thumb del scroll ──────
        int hov = 0;
        if (Chat_BBoxHit((int)self[11] + (int)self[13] - 21,
                         (int)self[12] - (int)self[14] + 8, 13, 13, 1)) {
            hov = 1;
        } else if (Chat_BBoxHit((int)self[11] + (int)self[13] - 21,
                                (int)self[12] - 21, 13, 13, 1)) {
            hov = 2;
        } else if (Chat_BBoxHit((int)self[11] + (int)self[13] - 19,
                                (int)*(float*)&self[38],
                                (int)*(float*)&self[39],
                                (int)*(float*)&self[40], 1)) {
            hov = 3;
        }

        EnableAlphaTest(true);
        Gfx::Color4f(1.0f, 1.0f, 1.0f, 0.6f);

        const float arrowX = fx + fw - 21.0f;
        // Flecha arriba.  El sprite se apaga mientras se arrastra el thumb
        // (focus state 2).
        int upOn = (hov == 1 && ChatListBox_GetFocusState(self) != 2) ? 1 : 0;
        ChatLB_DrawButton(1284, upOn, arrowX,
                          (float)((int)self[12] - (int)self[14]) + 8.0f,
                          13.0f, 13.0f, 0.6f, 0);
        // Flecha abajo — el último argumento es el ENTERO 1 (bits), que hace
        // que sub_40DCE0 espeje la textura en V.  No es 1.0f.
        int dnOn = (hov == 2 && ChatListBox_GetFocusState(self) != 2) ? 1 : 0;
        ChatLB_DrawButton(1284, dnOn, arrowX,
                          (float)(int)self[12] - 4.0f,
                          13.0f, 13.0f, 0.6f, 1);

        // vtable+72 = entrada 18 = recalcScroll: recalcula self[36..40] (riel y
        // thumb).  SIN esta llamada la barra se dibuja con geometría en cero —
        // era la razón por la que no aparecía.
        ((FnVoidSelf)vt[18])(self);

        const float thumbW = *(float*)&self[39];
        const float trackY = *(float*)&self[36];
        const float trackH = *(float*)&self[37] - trackY;
        const float railX  = fx + fw - thumbW - 8.0f;
        const float barX   = fx + fw - thumbW - 7.0f;

        // Riel.
        GL_DrawTexture(1283, railX, trackY, thumbW, trackH,
                     0.0f, 0.0f, 0.8125f, 0.8125f, 1, 1);

        // Thumb.  Si el contenido ENTRA en la ventana, ocupa todo el riel.
        int total = ((FnIntSelf)vt[19])(self);   // vtable+76 = countVisible
        if (total < (int)self[35]) {
            GL_DrawTexture(1282, barX, trackY, thumbW - 2.0f, trackH,
                         0.0f, 0.0f, 0.6875f, 0.6875f, 1, 1);
            if (hov == 3) {
                if (MouseLButton) Gfx::Color4f(0.0f, 0.0f, 0.0f, 0.1f);
                else              Gfx::Color4f(1.0f, 1.0f, 1.0f, 0.1f);
                GL_DrawRect(barX, trackY, thumbW - 2.0f, trackH);
                Gfx::Enable(Gfx::Cap::Texture2D);
                Gfx::Color4f(1.0f, 1.0f, 1.0f, 0.6f);
            }
        } else {
            const float thumbY = *(float*)&self[38];
            const float thumbH = *(float*)&self[40];
            GL_DrawTexture(1282, barX, thumbY, thumbW - 2.0f, thumbH,
                         0.0f, 0.0f, 0.6875f, 0.6875f, 1, 1);
            if (hov == 3) {
                if (ChatListBox_GetFocusState(self) == 2) Gfx::Color4f(0.0f, 0.0f, 0.0f, 0.1f);
                else                         Gfx::Color4f(1.0f, 1.0f, 1.0f, 0.2f);
                GL_DrawRect(barX, thumbY, thumbW - 2.0f, thumbH);
                Gfx::Enable(Gfx::Cap::Texture2D);
                Gfx::Color4f(1.0f, 1.0f, 1.0f, 0.6f);
            }
        }

        // Botón de redimensionar (22×12) arriba a la derecha.  Se agrisa
        // mientras se está arrastrando (focus state 1); el arrastre en sí lo
        // maneja el slot 7.
        if (ChatListBox_GetFocusState(self) == 1) Gfx::Color4f(0.7f, 0.7f, 0.7f, 1.0f);
        else                         Gfx::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
        GL_DrawTexture(1280, fx + fw - 28.0f,
                     (float)((int)self[12] - (int)self[14]) - 8.0f + 4.0f,
                     22.0f, 12.0f, 0.0f, 0.0f, 0.6875f, 0.75f, 1, 1);

        GL_ResetState();
    }

    // El header SOLO se renderiza cuando hay whisper target activo (IDA
    // sub_40CE20 LABEL_37: chequea v40[0] tras sub_40E780).
    //
    // sub_40E780 (IDA): si this[200] (= self[50]) flag activo, concatena los
    // 5 whisper target names con separador. Sin flag → buffer queda vacío.
    char v40[256] = {0};
    BYTE* this_b = (BYTE*)self;
    if (this_b[200]) {
        BYTE* v4 = this_b + 456;
        for (int i = 0; i < 5; ++i) {
            strcat(v40, (const char*)(v4 - 256));
            if (!*v4) break;
            v4 += 256;
            // separator at &asc_5590F0; comúnmente ", " — fallback simple
            strcat(v40, ", ");
        }
    }
    if (v40[0]) {
        gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
        char Buffer[512] = {0};
        Platform::TextFormat(Buffer, "%s: %s", GlobalText[754], v40);
        m_dwTextColor = 0xFFC8C8FFu;
        m_dwBackColor = g_bUseChatListBox ? 0u : 0x96000000u;
        EnableAlphaTest(true);
        UI_DrawText((int)self[11] + 10, (int)self[12], Buffer, 0, 1, 0, sizeof(Buffer));
        GL_ResetState();
        if (gFont.GetTextDC()) gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
    }

    return (int)self[46];
}

// slot 23 — sub_40D610 (0x0040D610) — dibuja UNA linea del chat.
//
// El binario tiene dos ramas segun `g_pRenderText + 8` (el "TextOut" del
// registro, por defecto 0):
//   == 1 -> un solo RenderText con marcadores de estilo <estilo>.
//   != 1 -> dos RenderText: primero "remitente: " con su paleta (y el parpadeo
//           de la linea seleccionada), despues el texto corrido el ancho medido
//           del remitente, con una segunda paleta.
// Nuestro cliente corre con TextOut = 0, asi que se porta la segunda rama.
// Las dos paletas son iguales salvo el susurro (tipo 3): el remitente va en
// 0xFFEFDCCD y el texto en 0xFFC8DCE6.  El parpadeo solo afecta al remitente.
//
// Tipo de mensaje en nodo+276: 0 chat, 1 sistema, 2 GM, 3 susurro, 4 party,
// 5 guild.  nodo+284 = cuantas lineas extra ocupa el mensaje (lo incrementa
// ChatLB_IncSlot114); fuera del modo lista desplaza la fila y corta si no entra.
//
// Devuelve 1 si dibujo; RenderScroll usa el valor para ajustar la fila.
static int __fastcall ChatLB_renderLine(DWORD* self, int /*edx*/, int row)
{
    int v5;
    if (!g_bUseChatListBox || self[11]) {
        v5 = row;
    } else {
        v5 = row + 1;
        if (row + 1 >= (int)self[35]) return (int)g_bUseChatListBox;
    }
    if (!ChatDisplayToggle && *(DWORD*)(ChatLBNode_Data(ChatWidget_Pointers(self).cursor) + kChatNodeKind) == 3) return 0;
    // DESVIACION (Fase 4): los avisos del sistema (tipos 1 y 2, y todo mensaje
    // sin remitente) van sólo a la zona de arriba (UI_RenderChatLogOverlay) y
    // este recuadro queda para el chat: normal, susurro, party y guild. El
    // original los separaba así sólo con el recuadro activo; en modo clásico
    // mezclaba todo. Las líneas vacías siguen ocupando fila para que el chat
    // se desplace con el tiempo como siempre.
    {
        const char* node = (const char*)ChatLBNode_Data(ChatWidget_Pointers(self).cursor);
        DWORD t = *(const DWORD*)(node + kChatNodeKind);
        if (t == 1 || t == 2 || (!node[kChatNodeName] && node[kChatNodeText])) return 0;
    }
    if (!g_bUseChatListBox) {
        int extra = *(int*)(ChatLBNode_Data(ChatWidget_Pointers(self).cursor) + kChatNodeLines);
        if (extra && !self[34]) {
            if ((int)self[35] - extra - v5 - 1 < 0) return v5 - (int)self[35];
            v5 += extra;
        }
    }

    EnableAlphaTest(true);

    const int x = (int)self[11] + 10;
    const int y = (int)self[12] - 13 * v5 - 16;
    char Buffer[256];
    SIZE sz = {0, 0};

    // Remitente: "nombre: " con su paleta.
    if (*(const char*)ChatLBNode_Data(ChatWidget_Pointers(self).cursor)) {
        DWORD back = 0x96000000u;
        switch (*(DWORD*)(ChatLBNode_Data(ChatWidget_Pointers(self).cursor) + kChatNodeKind)) {
            case 0: back = 0x9632C8FFu; m_dwTextColor = 0xFF000000u; m_dwBackColor = back; break;
            case 1: m_dwTextColor = 0xFFFF9664u; m_dwBackColor = 0x96000000u; break;
            case 2: m_dwTextColor = 0xFF001EFFu; m_dwBackColor = 0x96000000u; break;
            case 3: m_dwTextColor = 0xFFEFDCCDu; m_dwBackColor = 0x96000000u; break;
            case 4: back = 0x96FFC800u; m_dwTextColor = 0xFF000000u; m_dwBackColor = back; break;
            case 5: back = 0xC896FF00u; m_dwTextColor = 0xFF000000u; m_dwBackColor = back; break;
            default: back = m_dwBackColor; break;
        }
        if (g_bUseChatListBox && (back & 0xFFFFFFu) == 0) {
            back = 0;
            m_dwBackColor = 0;
        }
        // Parpadeo de la linea seleccionada (self[28]): cada 6 frames, 3 con
        // los colores invertidos.
        if (ChatWidget_Pointers(self).selected == ChatWidget_Pointers(self).cursor && (int)(self[46] % 6) < 3) {
            DWORD t = m_dwTextColor;
            m_dwTextColor = back;
            m_dwBackColor = t;
        }
        Platform::TextFormat(Buffer, "%s: ", (const char*)ChatLBNode_Data(ChatWidget_Pointers(self).cursor));
        UI_DrawText(x, y, Buffer, 0, 1, 0, sizeof(Buffer));
        if (gFont.GetTextDC())
            gFont.MeasureText(gFont.GetTextDC(), Buffer, Platform::TextLength(Buffer), &sz);
        // GetTextExtentPointA mide en pixeles de ventana; el layout es 640x480.
        sz.cx = (LONG)((float)sz.cx / gWindow.GetScreenRateX());   // g_fScreenRate_x
    }

    // Texto: segunda paleta (solo cambia el susurro).
    switch (*(DWORD*)(ChatLBNode_Data(ChatWidget_Pointers(self).cursor) + kChatNodeKind)) {
        case 0: m_dwTextColor = 0xFF000000u; m_dwBackColor = 0x9632C8FFu; break;
        case 1: m_dwTextColor = 0xFFFF9664u; m_dwBackColor = 0x96000000u; break;
        case 2: m_dwTextColor = 0xFF001EFFu; m_dwBackColor = 0x96000000u; break;
        case 3: m_dwTextColor = 0xFFC8DCE6u; m_dwBackColor = 0x96000000u; break;
        case 4: m_dwTextColor = 0xFF000000u; m_dwBackColor = 0x96FFC800u; break;
        case 5: m_dwTextColor = 0xFF000000u; m_dwBackColor = 0xC896FF00u; break;
        default: break;
    }
    if (g_bUseChatListBox && (m_dwBackColor & 0xFFFFFFu) == 0) m_dwBackColor = 0;
    Platform::TextCopy(Buffer, (const char*)(ChatLBNode_Data(ChatWidget_Pointers(self).cursor) + kChatNodeText), sizeof(Buffer));
    UI_DrawText(x + (int)sz.cx, y, Buffer, 0, 1, 0, sizeof(Buffer));

    GL_ResetState();   // DisableAlphaBlend
    return 1;
}

// ── sub_40DCE0 — dibuja UN botón del popup ──────────────────────────────────
// Port FIEL de IDA sub_40DCE0 (0x40DCE0, 520 bytes).  Firma original:
//   __stdcall (int Texture, int hover, float x, float y, float Width,
//              float Height, GLfloat alpha, float flipV)
//
// Tres estados:
//   * hover && botón izq APRETADO  → sprite gris (0.8) desplazado 1px abajo-
//     derecha, con el UV encogido 1px (efecto "hundido").
//   * hover && botón izq suelto    → sprite normal + un wash blanco al 10%
//     encima (RenderColor) = highlight.
//   * sin hover                    → sprite normal.
//
// `flipV`: el binario NO lo convierte a float — testea sus BITS contra 0
// (`neg eax; sbb eax,eax; and al,0FEh; inc eax` en 0x40DCFE) para elegir el
// signo del alto (±Height) y así espejar la textura en V.  Todos los callers
// vivos pasan 0.0f, pero se porta el bit-test tal cual para no inventar.
// 0.0625 = flt_5526DC = 1/16 (las texturas nis_btn* son 16px dentro de 256).
static void ChatLB_DrawButton(int Texture, int hover, float x, float y,
                              float Width, float Height, float alpha, DWORD flipBits)
{
    // OJO: el último parámetro es un float en la firma del binario, pero NUNCA
    // se usa como float: sub_40DCE0 testea sus BITS contra 0 (`neg/sbb/and 0FEh/
    // inc` en 0x40DCFE).  Los callers pasan `push 0` o `push 1` — es decir el
    // ENTERO 1, no 1.0f.  Por eso acá lo tomamos como DWORD crudo: convertirlo
    // a float rompería el flip (1.0f tiene bits 0x3F800000, y 1 es un denormal).

    if (hover == 1) {
        if (MouseLButton) {                        // MouseLButton — botón izq. mantenido
            // Apretado: sprite gris corrido 1px, UV 1px más chico.
            Gfx::Color4f(0.8f, 0.8f, 0.8f, alpha);
            float vOff   = 0.0f;
            float hDrawn = Height;
            if (flipBits != 0) {
                vOff   = 0.0625f;                  // 1031798784 = 0x3D800000
                hDrawn = Height * -1.0f;
            }
            RenderBitmap(Texture, x + 1.0f, y + 1.0f, Width, hDrawn,
                         0.0f, vOff,
                         (Width - 1.0f) * 0.0625f, (Height - 1.0f) * 0.0625f, 1, 1);
            Gfx::Color4f(1.0f, 1.0f, 1.0f, alpha);
        } else {
            // Hover: sprite normal + wash blanco al 10% encima.
            float hDrawn = (float)(flipBits != 0 ? -1 : 1) * Height;
            RenderBitmap(Texture, x, y, Width, hDrawn, 0.0f, 0.0f,
                         Width * 0.0625f, Height * 0.0625f, 1, 1);
            Gfx::Color4f(1.0f, 1.0f, 1.0f, 0.1f);
            GL_DrawRect(x, y, Width, hDrawn);     // RenderColor (FillRect)
            Gfx::Enable(Gfx::Cap::Texture2D);               // 0xDE1
            Gfx::Color4f(1.0f, 1.0f, 1.0f, alpha);
        }
    } else {
        // Estado normal.
        float hDrawn = (float)(flipBits != 0 ? -1 : 1) * Height;
        RenderBitmap(Texture, x, y, Width, hDrawn, 0.0f, 0.0f,
                     Width * 0.0625f, Height * 0.0625f, 1, 1);
    }
}

// slot 24 — sub_40D600 — thunk a sub_40DEF0 (verificado: vtable off_5525CC
// entrada 24 = 0x40D600, y sub_40D600 es un thunk de una sola línea).
//
// sub_40DEF0 = RENDER de los 3 botones popup del chat.  Port FIEL
// (0x40DEF0, 825 bytes).  Estructura:
//   1) Fade: self[48] (+192) es el flag "mouse cerca de la barra de chat" que
//      escribe slot 21 (ChatLB_hitTestInput).  self[49] (+196) es el alpha,
//      que sube/baja de a 0.2 por frame hacia 1.0 / 0.0.
//   2) Si alpha > 0 y no estamos escribiendo (!InputEnable), dibuja los tres
//      botones de 16x16 en (295,417) (313,417) (331,417) y, si hay hover,
//      el tooltip GlobalText[750..752] arriba del botón.
//   3) Botón 1: si ChatDisplayToggle (ver-chat) está ON usa el sprite normal; si
//      está OFF dibuja la versión "apagada" gris al 0.7 corrida 1px.
static void __fastcall ChatLB_renderFooter(DWORD* self)
{
    float* pAlpha = (float*)&self[49];             // *(float*)(this + 196)

    if (ChatTyping() || EmoteMenu::AnyOpen()) *pAlpha = 1.0f;   // escribiendo o con el menu abierto: siempre visibles
    EmoteMenu::Render((int)ChatButtonsY());
    if (!(*pAlpha > 0.0f)) return;

    // ── 2) Setup + hover ────────────────────────────────────────────────────
    EnableAlphaTest(true);
    Gfx::Color4f(1.0f, 1.0f, 1.0f, *pAlpha);
    m_dwTextColor = 0xFFFFFFFFu;
    m_dwBackColor = 0xFF000000u;                   // -16777216

    const float bx  = ChatButtonsX();
    const float by  = ChatButtonsY();
    const float gap = ChatListBox_TabButtonSpacing;
    // Posiciones en la franja: 0 gestos, 1 ver chat, 2 tamano, 3 transparencia, 4 emotes.
    const float chatX = bx + gap, sizeX = bx + 2 * gap, alphaX = bx + 3 * gap, emoteX = bx + 4 * gap;

    int hovered = 0;          // 1 ver chat, 2 tamano, 3 transparencia, 4 emotes, 5 gestos
    if      (Chat_BBoxHit(chatX,  by, 16, 16, 1)) hovered = 1;
    else if (Chat_BBoxHit(sizeX,  by, 16, 16, 1)) hovered = 2;
    else if (Chat_BBoxHit(alphaX, by, 16, 16, 1)) hovered = 3;
    else if (Chat_BBoxHit(emoteX, by, 16, 16, 1)) hovered = 4;
    else if (Chat_BBoxHit(bx,     by, 16, 16, 1)) hovered = 5;

    // Botón 1 — ver chat on/off (textura 1285 = Interface/nis_btnchat).
    if (ChatDisplayToggle) {
        ChatLB_DrawButton(1285, hovered == 1, chatX, by, 16.0f, 16.0f, *pAlpha, 0);
    } else {
        Gfx::Color4f(0.7f, 0.7f, 0.7f, *pAlpha);
        RenderBitmap(1285, chatX + 1.0f, by + 1.0f, 16.0f, 16.0f,
                     0.0f, 0.0f, 0.9375f, 0.9375f, 1, 1);
        Gfx::Color4f(1.0f, 1.0f, 1.0f, *pAlpha);
    }

    // Botón 2 — tamaño del historial (1286 = nis_btnsize).
    ChatLB_DrawButton(1286, hovered == 2, sizeX, by, 16.0f, 16.0f, *pAlpha, 0);
    // Botón 3 — transparencia (1287 = nis_btnalpha).
    ChatLB_DrawButton(1287, hovered == 3, alphaX, by, 16.0f, 16.0f, *pAlpha, 0);
    // Boton 4: menu de emotes (1288 = Interface/nis_btndance, propio de este cliente).
    ChatLB_DrawButton(1288, hovered == 4 || EmoteMenu::IsOpen(EmoteMenu::Fortnite), emoteX, by, 16.0f, 16.0f, *pAlpha, 0);
    // Boton 5 (a la izquierda): gestos clasicos (1289 = Interface/nis_btngesture, propio).
    ChatLB_DrawButton(1289, hovered == 5 || EmoteMenu::IsOpen(EmoteMenu::Classic), bx, by, 16.0f, 16.0f, *pAlpha, 0);

    // ── 3) Tooltip del botón bajo el cursor ─────────────────────────────────
    if (hovered >= 1 && hovered <= 5) {
        char* tip = hovered == 4 ? const_cast<char*>("Emotes") : hovered == 5 ? const_cast<char*>("Gestos") : GlobalText[750 + (hovered - 1)];
        const float tipX = hovered == 5 ? bx : hovered == 4 ? emoteX : bx + (float)hovered * gap;
        int   tipY = (int)(by - 10.0f);
        RenderTipText((int)(tipX - 16.0f), tipY, tip);
    }

    Gfx::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
    GL_ResetState();                                // DisableAlphaBlend
}

// slot 25 — sub_40E810 — handler de hover por línea. Setea self[28] (puntero del
// cursor) cuando el mouse está sobre una fila cuyo remitente no es el Hero.
static int __fastcall ChatLB_lineHover(DWORD* self, int, int row)
{
    int v4;
    if (!g_bUseChatListBox || self[11]) {
        v4 = row;
    } else {
        v4 = row + 1;
        if (row + 1 >= (int)self[35]) return g_bUseChatListBox;
    }
    if (!ChatDisplayToggle && *(DWORD*)(ChatLBNode_Data(ChatWidget_Pointers(self).cursor) + kChatNodeKind) == 3) return 0;
    if (g_bUseChatListBox) {
        int v5 = *(int*)(ChatLBNode_Data(ChatWidget_Pointers(self).cursor) + kChatNodeKind);
        if (v5 == 1 || v5 == 2) return 0;
    } else {
        int v6 = *(int*)(ChatLBNode_Data(ChatWidget_Pointers(self).cursor) + kChatNodeLines);
        if (v6) {
            if (!self[34]) {
                if ((int)self[35] - v6 - v4 - 1 < 0) return v4 - (int)self[35];
                v4 += v6;
            }
        }
    }
    if (Hero && *(BYTE*)(Hero + EntityOffset(846)) && InputEnable) {
        const char* sender = (const char*)ChatLBNode_Data(ChatWidget_Pointers(self).cursor);
        SIZE sz = {0,0};
        int len = Platform::TextLength(sender);
        if (gFont.GetTextDC()) gFont.MeasureText(gFont.GetTextDC(), sender, len, &sz);
        if (Chat_BBoxHit((int)self[11] + 10, (int)self[12] - 13 * v4 - 16, sz.cx, 13, 1)) {
            ChatLBNode* v10 = ChatWidget_Pointers(self).cursor;
            if (Hero && strcmp((const char*)(v10 + 8), EntityName::Get(Hero))) {
                ChatWidget_Pointers(self).selected = v10;
            }
        }
    }
    return 1;
}

// slot 26 — sub_40E400 — per-frame button input (chat header buttons:
// channel toggle, settings, scroll-snap).  Calls sub_40E330 (Timer_Advance,
// ya declaradas en functions.h); el resto de las dependencias (PlayBuffer, sub_40C500) son
// soft-stubbed.
static int __fastcall ChatLB_perFrameInput(DWORD* self)
{
    typedef void (__fastcall *FnInt2)(DWORD*, int, int);
    void** vt = ChatWidget_GetVTable(self);

    if (Chat_BBoxHit((int)self[11], (int)self[12] - (int)self[14],
                     (int)self[13], 8, 1)
        && !ChatListBox_GetFocusState(self)
        && !dword_55C9B7C)
    {
        dword_55C9B7C = self[7];
        ((FnInt2)vt[1])(self, 0, 1);   // setState(1)
        // PlayBuffer(25,0,0)  — soft-skipped
    }

    // ── Los 3 botones popup del chat — PORT FIEL de IDA sub_40E400 ──────────
    // Constantes leídas del binario en 0x5590B0..0x5590B8 (3 floats): en
    // globals.cpp como ChatListBox_TabButtonsX/Y/Spacing = 295.0 / 417.0 / 18.0,
    // compartidas con el RENDER (slot 24 = ChatLB_renderFooter / IDA sub_40DEF0).
    // → tres rects de 16×16 en (295,417), (313,417) y (331,417). Caen en la
    // misma franja donde sub_4BE4F0 dibuja el input box (y≈415-422), por eso
    // el gate `!InputEnable` los oculta al abrir el recuadro de escribir.
    //
    // Gate de IDA: `if ( *((_DWORD *)this + 48) && !InputEnable )`
    //   self[48] (+192) NO es un puntero a método: es el flag "mouse cerca de
    //   la barra de chat" que escribe el slot 21 (ChatLB_hitTestInput) y que
    //   maneja el fade de los botones en sub_40DEF0.
    if (self[48] != 0) {
        const int bx  = (int)ChatButtonsX(), by = (int)ChatButtonsY();
        const int bw  = 16, bh = 16;
        const int gap = (int)ChatListBox_TabButtonSpacing;

        // Botón 1 — "ver chat on/off" (mismo flag que la tecla F2).
        if (Chat_BBoxHit(bx + gap, by, bw, bh, 1)) {
            ChatDisplayToggle = (ChatDisplayToggle == 0);
            PlayBuffer(25, 0, 0);
            // IDA: `(*(...)(*(_DWORD *)this + 48))(this, 0)` → *this = vptr,
            // +48 BYTES = entrada 12 de la vtable = sub_40CC50 (scrollByN),
            // NO el slot 18.  Verificado leyendo off_5525CC+48 = 0x40CC50.
            // Al cambiar la visibilidad de los whispers cambia la cantidad de
            // filas visibles, así que se re-scrollea con delta 0.
            ((FnInt2)vt[12])(self, 0, 0);
            MouseLButtonPush = 0;                 // MouseLButtonPush = 0 (consumir click)
        }

        // Botón 2 — cicla el tamaño del historial (mismo que la tecla F4).
        if (Chat_BBoxHit(bx + 2 * gap, by, bw, bh, 1)) {
            Input_CycleChatSize();            // lo mismo que F4 (incluye reubicar el recuadro)
            MouseLButtonPush = 0;
        }

        // Boton 4: abre o cierra el menu de emotes.
        if (Chat_BBoxHit(bx + 4 * gap, by, bw, bh, 1)) {
            EmoteMenu::Toggle(EmoteMenu::Fortnite);
            PlayBuffer(25, 0, 0);
            MouseLButtonPush = 0;
        }

        // Boton de la izquierda: abre o cierra la lista de gestos clasicos.
        if (Chat_BBoxHit(bx, by, bw, bh, 1)) {
            EmoteMenu::Toggle(EmoteMenu::Classic);
            PlayBuffer(25, 0, 0);
            MouseLButtonPush = 0;
        }

        // Botón 3 — transparencia: self[47] += 0.2, y al pasar 0.9 vuelve a 0.2.
        // self[47] es el float de alpha del recuadro (+188), el mismo campo que
        // escribe F3/30 ReceiveOption como `transparencia * 0.1`.
        if (Chat_BBoxHit(bx + 3 * gap, by, bw, bh, 1)) {
            float* alpha = (float*)&self[47];
            *alpha += 0.2f;
            if (*alpha > 0.89999998f) *alpha = 0.2f;
            PlayBuffer(25, 0, 0);
            MouseLButtonPush = 0;
        }
    }
    return 1;
}

// slot 28 — sub_40C940 — AddText.  Linked-list append + auto-scroll (via
// vtable[+68]/[+76]/[+116]).  Empty-input path runs sub_40C930 over the
// list as a "ping" (refresh fade timers).
static void __fastcall ChatLB_AddText(DWORD* self, int /*edx*/,
                                      char* src, char* msg,
                                      int kind, int extra)
{
    typedef int  (__fastcall *FnRow )(DWORD*, int, int);
    typedef int  (__fastcall *FnInt )(DWORD*);
    typedef void (__fastcall *FnVoid)(DWORD*);

    if (!src || !msg) return;

    if (!*src && !*msg) {
        if (!g_bUseChatListBox && !self[34]) {
            ChatLBNode* v6 = ChatWidget_Pointers(self).list2;
            for (ChatLBNode* i = v6->next; i != v6; i = i->next) {
                ChatLB_IncSlot114(ChatLBNode_Data(i));   // ++[+0x114] (cached cx — used as fade)
            }
        }
        return;
    }

    if (ChatDisplayToggle) {
        if (kind == 3) {
            // IDA sub_40C940: con el filtro de susurros activo solo pasan los que
            // coinciden (por remitente o por texto) con la lista del widget
            // (this+200, hasta 5 entradas de 256).  sub_40E730 devuelve 1 si la
            // lista esta vacia.  Con lista y m_bWhisperSound (0x07E11D80) suena
            // el aviso 38.
            extern int __fastcall Chat_CheckWordBlocklist(void* This, int edx, char* param_1);
            if (!Chat_CheckWordBlocklist(self, 0, src) && !Chat_CheckWordBlocklist(self, 0, msg))
                return;
            if (*((BYTE*)self + 200) && m_bWhisperSound)
                PlayBuffer(38, 0, 0);
        }
    } else if (kind == 3) {
        return;
    }

    // IDA copia 0xB bytes; con nombres de 40 bytes el campo mide 41 (siempre
    // termina en NUL, así el nombre no se lee de corrido con el mensaje).
    TextEngine::CopyTruncated((char*)&byte_55C95F8 + kChatNodeName, kChatNodeText - kChatNodeName, src);
    dword_55C9708 = extra;
    dword_55C9704 = kind;
    dword_55C970C = 0;

    void** vt = ChatWidget_GetVTable(self);

    // Short message — single-node insert.
    if (strlen(msg) + strlen(src) < 0x14) {
        strncpy((char*)&byte_55C9603, msg, 0x100);

        ChatLBNode* node = ChatLBNode_InsertFront(ChatWidget_Pointers(self).list2, kChatPayloadSize);
        if (!node) return;
        memcpy(ChatLBNode_Data(node), &byte_55C95F8, kChatPayloadSize);
        ++self[24];
    } else {
        // IDA sub_40C940 L96-150: mensaje largo.  sub_40C2A0 lo parte en hasta
        // dos lineas de 180 px (buffers de 0x100); la primera va con el
        // remitente y la segunda con el nombre vacio.
        extern int __cdecl Chat_WrapTextLines(LPCSTR, char*, int, int, size_t, UINT, int);
        char lines[2][0x100];
        memset(lines, 0, sizeof(lines));
        Chat_WrapTextLines(msg, &lines[0][0], 180, 2, 0x100, 0, 0);
        for (int ln = 0; ln < 2; ln++) {
            if (!lines[ln][0]) {
                if (ln == 0) continue;     // IDA: `if (v24[0])` salta solo el alta
                break;                     // IDA: `if (!v27[0]) goto LABEL_42`
            }
            if (ln == 1)
                *(char*)&byte_55C95F8 = 0;
            strncpy((char*)&byte_55C9603, lines[ln], 0x100);

            ChatLBNode* node = ChatLBNode_InsertFront(ChatWidget_Pointers(self).list2, kChatPayloadSize);
            if (!node) return;
            memcpy(ChatLBNode_Data(node), &byte_55C95F8, kChatPayloadSize);
            ++self[24];
        }
    }

    // Descarta el más viejo si desbordamos.
    ((FnVoid)vt[17])(self);

    // Auto-scroll-to-end.
    if (self[34] && !((int (__stdcall *)(const BYTE*))vt[29])(&byte_55C95F8)) {
        ++self[34];
    }
    if (((FnInt)vt[19])(self) >= (int)self[35]
        && ((FnInt)vt[19])(self) - (int)self[34] < (int)self[35])
    {
        self[34] = ((FnInt)vt[19])(self) - (int)self[35];
    }
}

// slot 29 — sub_40CD30 — ¿el tipo de mensaje de esta fila es visible ahora?
//   - whisper-only mode (ChatDisplayToggle=0) hides msg-type 3 (whispers).
//   - chat-list-box mode hides msg-type 1 and 2 (system/error).
static int __stdcall ChatLB_isRowVisible(const BYTE* rowData)
{
    if (!ChatDisplayToggle && *(DWORD*)(rowData + kChatNodeKind) == 3) return 1;
    if (g_bUseChatListBox) {
        int v2 = *(DWORD*)(rowData + kChatNodeKind);
        if (v2 == 1 || v2 == 2) return 1;
    }
    return 0;
}

// ===========================================================================
// Globals compartidos con el resto del build.
// ===========================================================================

// g_bUseChatListBox ya está definido en globals.cpp.
// En el original, /chatlistbox lo invierte en runtime. Nosotros sólo lo consumimos.

// MouseOnWindow: el slot 7 escribe este `MouseOnWindow` local y al final lo
// publica en el latch `g_ChatLB_MouseOnWindow`.  El flag que consume el resto
// del build (Player_InputTick, para no mandar al personaje a caminar cuando el
// click cae sobre una ventana) es `g_MouseOnWindow` (alias de MouseOnWindowFlag en
// Game/Player_InputTick.cpp).
//
// No se puede escribir g_MouseOnWindow directo desde acá: Player_InputTick lo
// resetea a 0 al principio de su propio tick (MouseOnWindow_Update), que corre
// DESPUÉS del tick del ChatListBox.  Así que MouseOnWindow_Update consulta el
// latch, que se reescribe entero en cada tick del widget (no se queda pegado).
extern "C" {
int MouseOnWindow = 0;
int g_ChatLB_MouseOnWindow = 0;
}

// ===========================================================================
// ===  WIDGET DE LISTA DE GUILD (WhisperChatWidget, vtable off_5526EC)         ===
// ===========================================================================
//
// El objeto de `WhisperChatWidget` (el que construye `sub_40E990`) NO comparte
// vtable con el chat principal: son DOS vtables distintas.
//
//   slot  off   off_5525CC (chat)  off_5526EC (guild)   ¿igual?
//    0    +00   0x40DB80           0x40EAC0             NO  dtor
//    9    +24   0x411A20           0x412180             NO
//   12    +30   0x40CC50           0x4119A0             NO  scrollByN
//   19    +4C   0x40CD80           0x410D50             NO  countVisible
//   20    +50   0x40CDD0           0x412470             NO  advanceCursor
//   21    +54   0x40E230           0x4124B0             NO  hitTest
//   22    +58   0x40CE20           0x40ED80             NO  renderBg
//   23    +5C   0x40D610           0x40EF10             NO  renderLine
//   24    +60   0x40D600           0x410D70 (nullsub)   NO  renderFooter
//   25    +64   0x40E810           0x40EAB0 (return 1)  NO
//   26    +68   0x40E400           0x40F320             NO  perFrameInput
//   28    +70   0x40C940           0x40EC20             NO  AddText/AddMember
//   29    +74   0x40CD30           0x4125F0             NO
//   (el resto coincide byte a byte)
//
// Con la vtable del chat, `RenderGuildList` -> slot 4 -> slots 20/22/23/24
// correría los métodos del CHAT sobre el objeto de GUILD (otros offsets, otro
// layout de nodo).  Aca esta la vtable propia, con los slots de la ruta de
// render y de datos portados 1:1.
//
// Nodo de la lista, tal como lo arma sub_40EC20 (0x18 bytes en el binario;
// 0.97.40: el nombre mide 40 bytes y el nodo 0x34):
//   +0x00 next . +0x04 prev
//   +0x08 name[41]  (copia desde el staging SoundChannelIndexOffset)
//   +0x31 flag de conexion (a3)
//   +0x32 numero de party, o 0xFF si no esta en party (a4)
// ===========================================================================

extern "C" void  __cdecl CreateGuildMark(int markIndex, bool blend);
extern "C" void  __cdecl RenderTipText(int sx, int sy, const char* Text);
// UI_DrawText (RenderText) y ClearInput ya vienen de
// functions.h con vinculacion C++; no re-declararlos aca.
// PlayBuffer tambien viene de functions.h (vinculacion C++).
extern "C" float flt_83A7ACC[8];
extern "C" BYTE  InputTextHide[10];

// Globales que en el binario solo tocan sub_40EF10 / sub_40F320 y el estado 126
// de UI_InGameMenu (el dialogo de expulsar miembro).
// 0x07E91790 — tabla de miembros del guild, stride 13 en el binario y
// kGuildMemberRecordSize (43) desde 0.97.40:
//   +0..39 name . +40 NUL . +41 connected . +42 party (o -1)
// La llena `ReceiveGuildList` (0x4348B0: `v3 = &unk_7E9179B`, `v3 += 13`) y la
// indexa `UI_InGameMenu` case 126 como `&byte_7E91790[13 * dword_5615E4]` para
// armar el paquete de expulsar.  `sub_40EF10` lee `byte_7E91790` a secas, que es
// el nombre del registro 0.  En el binario son 0x22C bytes entre 0x07E91790 y
// 0x07E919BC = 42 registros.
extern "C" {
char  byte_7E91790[kGuildMemberRecordCount * kGuildMemberRecordSize] = {0};
int   dword_5615E4     = 0;     // 0x005615E4 — indice del miembro elegido
}

// ── slot 19 — sub_410D50 — cantidad de filas del listado activo ─────────────
static int __fastcall GuildLB_countVisible(DWORD* self)
{
    if (self[29] == 1) return (int)self[32];
    return (int)self[24];
}

// ── slot 20 — sub_412470 — deja el cursor `self[25]` en la primera fila
//    visible, saltando `self[34]` (offset de scroll) nodos ────────────────────
static int __fastcall GuildLB_advanceCursor(DWORD* self)
{
    ChatLBNode* head = (self[29] == 1) ? ChatWidget_Pointers(self).list3 : ChatWidget_Pointers(self).list2;
    if (!head) return 0;
    int result = 0;
    for (ChatWidget_Pointers(self).cursor = head->next; result < (int)self[34]; ChatWidget_Pointers(self).cursor = ChatWidget_Pointers(self).cursor->next)
        ++result;
    return result;
}

// ── slot 12 — sub_4119A0 — scroll por N filas, con clamp ────────────────────
static int __fastcall GuildLB_scrollByN(DWORD* self, int /*edx*/, int a2)
{
    typedef int (__fastcall *FnInt)(DWORD*);
    void** vt = ChatWidget_GetVTable(self);
    int result;
    if (self[29] == 1) {
        result = (int)self[32];
        if ((DWORD)result < self[35]) return result;
    } else {
        result = (int)self[35];
        if (self[24] < (DWORD)result) return result;
    }
    result = (int)self[34] - a2;
    self[34] = (DWORD)result;
    if (result >= 0) {
        result = ((FnInt)vt[19])(self) - (int)self[35];
        if ((int)self[34] > result) {
            result = ((FnInt)vt[19])(self) - (int)self[35];
            self[34] = (DWORD)result;
        }
    } else {
        self[34] = 0;
    }
    return result;
}

// ── slot 21 — sub_4124B0 — hit-test del rectangulo del panel ────────────────
static int __fastcall GuildLB_hitTestInput(DWORD* self)
{
    return Chat_BBoxHit((int)self[11], (int)self[12], (int)self[13], (int)self[14], 2);
}

// ── slot 22 — sub_40ED80 — fondo: flechas arriba/abajo + riel + pulgar ──────
static int __fastcall GuildLB_renderBg(DWORD* self)
{
    typedef void (__fastcall *FnVoid)(DWORD*);
    typedef int  (__fastcall *FnInt )(DWORD*);
    void**  vt = ChatWidget_GetVTable(self);
    float*  f  = (float*)self;

    self[14] = (DWORD)(40 * ((int)self[35] / 3) + 10);
    ((FnVoid)vt[18])(self);                       // recalcScroll

    if (((FnInt)vt[19])(self) >= (int)self[35]) {
        float y = (float)((int)self[12] - (int)self[14]) + 8.0f;
        float x = (float)((int)self[13] + (int)self[11]) - 19.0f;
        GL_DrawTexture(1284, x, y, 13.0f, 13.0f, 0.0f, 0.0f, 0.8125f, 0.8125f, 1, 1);
        EnableAlphaTest(true);
        float ya = (float)(int)self[12] - 4.0f;
        float xa = (float)((int)self[13] + (int)self[11]) - 19.0f;
        // alto NEGATIVO = la misma flecha espejada en V (la de "abajo").
        GL_DrawTexture(1284, xa, ya, 13.0f, -13.0f, 0.0f, 0.0f, 0.8125f, 0.8125f, 1, 1);
        GL_ResetState();                           // DisableAlphaBlend
        float top    = f[36];
        float height = f[37] - top;
        float xb = (float)((int)self[13] + (int)self[11]) - f[39] - 6.0f;
        GL_DrawTexture(1283, xb, top, f[39], height, 0.0f, 0.0f, 0.8125f, 0.8125f, 1, 1);
        float width = f[39] - 2.0f;
        float xc = (float)((int)self[13] + (int)self[11]) - f[39] - 5.0f;
        GL_DrawTexture(1282, xc, f[38], width, f[40], 0.0f, 0.0f, 0.6875f, 0.6875f, 1, 1);
    }
    return 1;
}

// ── slot 23 — sub_40EF10 — una fila: marca de guild (solo el master),
//    nombre, "(N)" de party y el boton de expulsar con su tooltip ────────────
static int __fastcall GuildLB_renderLine(DWORD* self, int /*edx*/, int a2)
{
    typedef int (__fastcall *FnInt)(DWORD*);
    void** vt = ChatWidget_GetVTable(self);

    EnableAlphaTest(true);
    int v4  = (int)self[11] + 8;
    int v22 = v4;

    int v5;
    if (((FnInt)vt[19])(self) <= (int)self[35])
        v5 = 13 * (((FnInt)vt[19])(self) - (int)self[35] - a2) + (int)self[12] - 16;
    else
        v5 = (int)self[12] - 13 * a2 - 16;

    if (gFont.GetTextDC()) gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));

    // Avance del cursor tal cual el binario: `self[25] = cursor->next`, y acto
    // seguido `self[25] = (cursor->next)->prev`.  Con la lista circular eso
    // vuelve a dejar el cursor donde estaba; `v8` queda con el `next` para
    // detectar la ultima fila (la del guild master).
    ChatWidgetPointers& ptrs = ChatWidget_Pointers(self);
    ChatLBNode* v6 = ptrs.cursor;
    ChatLBNode* v7 = ptrs.list2;
    if (!v6) return 0;
    ChatLBNode* v8 = v6->next;
    if (!v8) return 0;
    ptrs.cursor = v8->prev;
    if (!ptrs.cursor) return 0;

    BYTE party = *(ChatLBNode_Data(ptrs.cursor) + kGuildNodeParty);
    if (v8 == v7) {
        m_dwBackColor = 0xFF962828u;                        // -6936536
        m_dwTextColor = (party != 0xFF) ? 0xFFFFFFFFu : 0xC4C4C4FFu;
        CreateGuildMark(AsCharacter(Hero)->GuildMarkIndex, true);
        GL_DrawTexture(34, (float)v22, (float)v5, 8.0f, 8.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1, 1);
        v4 += 13;
    } else {
        m_dwBackColor = 0;
        m_dwTextColor = (party != 0xFF) ? 0xFFFFE6D2u : 0xC4C4C4D2u;
    }

    char Buffer[256];
    memset(Buffer, 0, sizeof(Buffer));
    const char* name = (const char*)ChatLBNode_Data(ChatWidget_Pointers(self).cursor);
    Platform::TextFormatTruncated(Buffer, sizeof(Buffer), Platform::TruncateText, "%s", name);
    UI_DrawText(v4, v5, Buffer, 0, 1, 0, sizeof(Buffer));

    if (party != 0xFF) {
        m_dwBackColor = 0;
        m_dwTextColor = 0xFF00C4FFu;                        // -16726785
        Platform::TextFormatTruncated(Buffer, sizeof(Buffer), Platform::TruncateText, "(%d)", party + 1);
        UI_DrawText((int)self[13] + (int)self[11] - 60, v5, Buffer, 0, 1, 0, sizeof(Buffer));
    }

    // Boton de expulsar: solo lo ve el master (self[46]==1) o la propia fila.
    if (self[46] == 1 ||
        !strcmp(name, EntityName::Get(Hero)))
    {
        // flt_55265C = 22.0 . ArrowCountOffsetX = 13.0 . ImpulseScaleBaseB = 1.0 . flt_5527D8 = 11.0
        float bx = (float)((int)self[13] + (int)self[11]) - 22.0f - 13.0f;
        float by = (float)v5 - 1.0f;
        GL_DrawTexture(280, bx, by, 13.0f, 11.0f, 0.0f, 0.0f, 0.75f, 0.75f, 1, 1);

        if ((float)(int)MouseX >= bx && (float)(int)MouseX < bx + 13.0f &&
            (float)(int)MouseY >= by && (float)(int)MouseY < by + 11.0f)
        {
            if (MouseLButton)
                GL_DrawTexture(281, bx, by, 13.0f, 11.0f, 0.0f, 0.0f, 0.75f, 0.75f, 1, 1);
            m_dwTextColor = 0xFFFFFFFFu;
            m_dwBackColor = 0xFF000000u;
            const char* tip;
            if (!strcmp(name, EntityName::Get(Hero)) &&
                !strcmp(byte_7E91790, EntityName::Get(Hero)))
                tip = GlobalText[188];
            else
                tip = GlobalText[189];
            RenderTipText((int)bx - 20, (int)by, tip);
        }
    }

    if (gFont.GetTextDC()) gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
    GL_ResetState();                                             // DisableAlphaBlend
    return 1;
}

// ── slot 24 — sub_410D70 — nullsub (el chat si tiene footer; el guild no) ───
static void __fastcall GuildLB_renderFooter(DWORD* /*self*/) {}

// ── slot 25 — sub_40EAB0 — return 1 ─────────────────────────────────────────
static int __fastcall GuildLB_lineHover(DWORD* /*self*/, int /*edx*/, int /*row*/) { return 1; }

// ── slot 26 — sub_40F320 — click en el boton de expulsar -> dialogo 126 ─────
static int __fastcall GuildLB_perFrameInput(DWORD* self)
{
    typedef int (__fastcall *FnInt)(DWORD*);
    void** vt = ChatWidget_GetVTable(self);

    if (!ChatWidget_Pointers(self).list2) return 1;
    int v2 = 0;
    for (ChatWidget_Pointers(self).cursor = ChatWidget_Pointers(self).list2->next; v2 < (int)self[34]; ChatWidget_Pointers(self).cursor = ChatWidget_Pointers(self).cursor->next)
        ++v2;

    int v3 = 0;
    if ((int)self[35] > 0) {
        int v11 = 0;
        do {
            ChatLBNode* v4 = ChatWidget_Pointers(self).cursor;
            if (v4 == ChatWidget_Pointers(self).list2) break;
            if (self[46] == 1 ||
                !strcmp((const char*)ChatLBNode_Data(v4), EntityName::Get(Hero)))
            {
                int v5;
                if (((FnInt)vt[19])(self) <= (int)self[35])
                    v5 = 13 * (((FnInt)vt[19])(self) - (int)self[35] - v3) + (int)self[12] - 16;
                else
                    v5 = (int)self[12] - v11 - 16;

                double v6  = (double)(int)self[13] + (double)(int)self[11] - 20.0 - 12.0;
                float  v12 = (float)v5;
                double mx  = (double)(int)MouseX;
                if (mx >= v6 && mx < v6 + 12.0) {
                    double my = (double)(int)MouseY;
                    if (my >= v12 && my < v12 + 10.0 && MouseLButtonPush) {
                        MouseLButtonPush = 0;
                        PlayBuffer(25, 0, 0);                 // PlayBuffer(25)
                        int v9 = ((FnInt)vt[19])(self) - (int)self[34];
                        InGameUiState     = 126;   // ErrorMessage
                        dword_5615E4     = v9 - v3 - 1;
                        ClearInput(0);                        // ClearInput(0)
                        InputEnable      = 0;
                        InputNumber     = 1;     // InputNumber
                        // IDA: `*(float *)InputTextMax = flt_83A7ACC[0];` —
                        // escribe BITS de float sobre InputTextMax[0], que es
                        // int.  Se porta tal cual (el original lo lee despues
                        // como int; ver Game_SceneUpdate).
                        memcpy(&_InputTextMaxArr[0], &flt_83A7ACC[0], sizeof(float));
                        InputTextHide[0] = 1;
                    }
                }
            }
            ++v3;
            ChatWidget_Pointers(self).cursor = ChatWidget_Pointers(self).cursor->next;
            v11 += 13;
        } while (v3 < (int)self[35]);
    }
    return 1;
}

// ── slot 28 — sub_40EC20 — agrega un miembro al listado ─────────────────────
static void __fastcall GuildLB_AddMember(DWORD* self, int /*edx*/,
                                         const char* Source, char a3, char a4)
{
    typedef int  (__fastcall *FnInt )(DWORD*);
    typedef void (__fastcall *FnVoid)(DWORD*);
    void** vt = ChatWidget_GetVTable(self);

    if (!Source || !*Source) return;

    if (!((FnInt)vt[19])(self))
        self[46] = (DWORD)(strcmp(Source, EntityName::Get(Hero)) == 0);

    // Staging SoundChannelIndexOffset[11] + byte_55C9B6B + byte_55C9B6C, tal cual el
    // original (que despues copia 12 bytes de golpe al nodo).
    char staging[kGuildMemberRecordSize];
    memset(staging, 0, sizeof(staging));
    TextEngine::CopyTruncated(staging, NetText::CharacterNameSize + 1, Source);
    staging[NetText::CharacterNameSize + 1] = a3;
    staging[NetText::CharacterNameSize + 2] = a4;

    ChatLBNode* head = ChatWidget_Pointers(self).list2;
    if (!head || !head->next) return;
    ChatLBNode* v8 = ChatLBNode_InsertFront(head, kGuildNodePayload);
    if (!v8) return;

    // Payload: nombre + conexión desde el staging a nodo+8, y a4 a nodo+0x32.
    memcpy(ChatLBNode_Data(v8), staging, NetText::CharacterNameSize + 2);
    *(ChatLBNode_Data(v8) + kGuildNodeParty) = (BYTE)a4;

    ++self[24];
    ((FnVoid)vt[17])(self);                   // trimOldest
    if (((FnInt)vt[19])(self) > (int)self[35])
        ++self[34];
    if (((FnInt)vt[19])(self) >= (int)self[35] &&
        ((FnInt)vt[19])(self) - (int)self[34] < (int)self[35])
        self[34] = (DWORD)(((FnInt)vt[19])(self) - (int)self[35]);
}

// Libera los nodos de una lista doble circular con centinela (next en +0) y
// despues el centinela.  Es lo que hacen los dos bucles de sub_411360 de los
// teardowns del widget sobre las listas de +0x5C y +0x7C.
static void GuildLB_freeList(ChatLBNode* head)
{
    if (!head) return;
    ChatLBNode* n = head->next;
    while (n && n != head) {
        ChatLBNode* next = n->next;
        free(n);
        n = next;
    }
    free(head);
}

// IDA: sub_40EAE0 (0x0040EAE0) / sub_412610 (0x00412610) -- teardown del
// widget: vacia la lista de lineas (+0x5C) y la de entradas (+0x7C), pone el
// scroll en 0 y libera los centinelas; al final la cabeza del map de la base
// (+0x08).  Los nodos del std::map de la base no se recorren: el port usa una
// lista propia en su lugar (ver sub_410E50 en la auditoria).
static void GuildLB_teardown(DWORD* self)
{
    ChatWidgetPointers& ptrs = ChatWidget_Pointers(self);
    GuildLB_freeList(ptrs.list2);
    ptrs.list2 = nullptr; self[24] = 0;
    self[34] = 0;
    GuildLB_freeList(ptrs.list3);
    ptrs.list3 = nullptr; self[32] = 0;
    if (ptrs.list1) { free(ptrs.list1); ptrs.list1 = nullptr; }
}

// slot 0 — IDA: sub_40EAC0 (0x0040EAC0) — dtor: sub_40EAE0 + delete si flag&1.
static void* __fastcall GuildLB_dtor(DWORD* self, int /*edx*/, char flag)
{
    GuildLB_teardown(self);
    if (flag & 1) ChatWidget_Free(self);
    return self;
}

// ── slot 29 — IDA: sub_4125F0 — deleting-dtor: sub_412610 + delete si flag&1.
static void* __fastcall GuildLB_scalarDelete(DWORD* self, int /*edx*/, char flag)
{
    GuildLB_teardown(self);
    if (flag & 1) ChatWidget_Free(self);
    return self;
}

// slot 9 — IDA: sub_412180 (0x00412180) — teclas de la lista de guild.
// this[4] trae la tecla: 7 -> slot 27; 12 -> sube una pagina (slot 12 con
// -100) y lleva el cursor a la primera entrada; 13/14 mueven el cursor
// (this[28]) una fila arriba/abajo y ajustan el scroll para que quede visible.
// Solo con seleccion activa (this[26] == 1) y lista no vacia.
static int __fastcall GuildLB_keyHandler(DWORD* self)
{
    typedef void (__fastcall *FnV)(DWORD*);
    typedef int  (__fastcall *FnScroll)(DWORD*, int, int);
    void** vt = ChatWidget_GetVTable(self);
    const int key = (int)self[4];

    switch (key) {
    case 7:
        ((FnV)vt[27])(self);
        return 0;
    case 12: {
        ((FnScroll)vt[12])(self, 0, -100);
        if (self[26] != 1 || !self[24]) return 0;
        ChatWidget_Pointers(self).selected = ChatWidget_Pointers(self).list2->prev;
        return 0;
    }
    case 13:
    case 14: {
        if (self[26] != 1 || !self[24]) return 0;
        ChatWidgetPointers& ptrs = ChatWidget_Pointers(self);
        ChatLBNode* head = ptrs.list2;
        if (key == 13) {
            ChatLBNode* cur = ptrs.selected;
            if (cur == head) return 0;
            ChatLBNode* next = cur->next;
            ptrs.selected = next;
            if (next == head)
                ptrs.selected = next->prev;
        } else {
            ChatLBNode* cur = ptrs.selected;
            if (cur == head->next) return 0;
            ptrs.selected = cur->prev;
        }
        if (self[24] <= self[35]) return 0;

        // Indice del cursor contando desde la primera entrada.
        int idx = 0;
        ChatLBNode* it = head->next;
        ptrs.cursor = it;
        if (it != head) {
            do {
                if (ptrs.selected == it) break;
                ++idx;
                it = ptrs.cursor->next;
                ptrs.cursor = it;
            } while (it != head);
        }
        const int visible = (int)self[35];
        const int scroll  = (int)self[34];
        if (idx < scroll + visible) {
            if (idx < scroll)
                ((FnScroll)vt[12])(self, 0, scroll - idx);
            return 0;
        }
        ((FnScroll)vt[12])(self, 0, scroll - (idx - visible + 1));
        return 0;
    }
    default:
        return 0;
    }
}

// ---------------------------------------------------------------------------
// Vtable del widget de guild — off_5526EC.  Los slots que el binario comparte
// con off_5525CC apuntan a la misma implementacion que el chat.
//
// ---------------------------------------------------------------------------
static ChatLB_VTable s_GuildLB_VTable = { {
    /*0x00*/ (void*)GuildLB_dtor,           // sub_40EAC0
    /*0x04*/ (void*)ChatLB_setState,
    /*0x08*/ (void*)ChatLB_setColor1,
    /*0x0C*/ (void*)ChatLB_setColor2,
    /*0x10*/ (void*)ChatLB_renderScroll,    // sub_411920 — compartido
    /*0x14*/ (void*)ChatLB_tick,
    /*0x18*/ (void*)ChatLB_tickHook,
    /*0x1C*/ (void*)ChatLB_handleScrollIn,
    /*0x20*/ (void*)ChatLB_nullsub,
    /*0x24*/ (void*)GuildLB_keyHandler,     // sub_412180
    /*0x28*/ (void*)ChatLB_clearList,       // sub_4118D0 — compartido
    /*0x2C*/ (void*)ChatLB_nullsub2,
    /*0x30*/ (void*)GuildLB_scrollByN,      // sub_4119A0
    /*0x34*/ (void*)ChatLB_getVisibleCnt,
    /*0x38*/ (void*)ChatLB_setVisibleCnt,
    /*0x3C*/ (void*)ChatLB_setVisibleCnt,
    /*0x40*/ (void*)ChatLB_incrStep,
    /*0x44*/ (void*)ChatLB_trimOldest,      // sub_4122C0 — compartido
    /*0x48*/ (void*)ChatLB_recalcScroll,    // sub_412320 — compartido
    /*0x4C*/ (void*)GuildLB_countVisible,   // sub_410D50
    /*0x50*/ (void*)GuildLB_advanceCursor,  // sub_412470
    /*0x54*/ (void*)GuildLB_hitTestInput,   // sub_4124B0
    /*0x58*/ (void*)GuildLB_renderBg,       // sub_40ED80
    /*0x5C*/ (void*)GuildLB_renderLine,     // sub_40EF10
    /*0x60*/ (void*)GuildLB_renderFooter,   // sub_410D70 (nullsub)
    /*0x64*/ (void*)GuildLB_lineHover,      // sub_40EAB0
    /*0x68*/ (void*)GuildLB_perFrameInput,  // sub_40F320
    /*0x6C*/ (void*)ChatLB_nullsub2,
    /*0x70*/ (void*)GuildLB_AddMember,      // sub_40EC20
    /*0x74*/ (void*)GuildLB_scalarDelete,   // sub_4125F0
} };

extern "C" void* GuildListBox_GetVTable(void) { return &s_GuildLB_VTable; }

// ---------------------------------------------------------------------------
// Entradas publicas — espejo de `ReceiveGuildList` (0x4348B0), que hace
//   vtable[10](this)                       <- limpiar
//   vtable[28](this, rec, rec[11], party)  <- una por miembro
// ---------------------------------------------------------------------------
extern "C" void GuildList_Clear(void)
{
    DWORD* obj = (DWORD*)(uintptr_t)WhisperChatWidget;
    if (!obj || !ChatWidget_GetVTable(obj)) return;
    typedef void (__fastcall *FnVoid)(DWORD*);
    ((FnVoid)(ChatWidget_GetVTable(obj))[10])(obj);
}

extern "C" void GuildList_AddMember(const char* name, char connected, char partyNumber)
{
    DWORD* obj = (DWORD*)(uintptr_t)WhisperChatWidget;
    if (!obj || !ChatWidget_GetVTable(obj)) return;
    typedef void (__fastcall *FnAdd)(DWORD*, int, const char*, char, char);
    ((FnAdd)(ChatWidget_GetVTable(obj))[28])(obj, 0, name, connected, partyNumber);
}

// ── 29-byte ─────────────────────────────────────────────────────────────────

// TextureScript_setScript @ 0x0040C170 (29 bytes) — thiscall: copia 4 bytes del parámetro a this
void __fastcall TextureScript_setScript(intptr_t ecx, int /*edx*/, BYTE *param_1) {
    *(BYTE *)ecx       = param_1[0];
    *(BYTE *)(ecx + 1) = param_1[1];
    *(BYTE *)(ecx + 2) = param_1[2];
    *(BYTE *)(ecx + 3) = param_1[3];
}

// TextureScriptParsing_parsingTScript @ 0x0040C190 (~77 lines) — Parse mesh flags from material name suffix
char __fastcall TextureScriptParsing_parsingTScript(void* ecx, void* /*edx*/, DWORD* param_1) {
    (void)ecx; (void)param_1;
    // After '_': R->flag[0], H->flag[1], S->flag[2], N->flag[3]; flag[4]=valid
    return 0;
}

// IDA: sub_40C2A0 (0x0040C2A0) — parte un texto en hasta `maxLines` lineas de
// `width` px (espacio 640).  Cada linea va a `dst + n*lineSize` (con
// `reverse == 1` se llenan de la ultima a la primera).  `firstIndent` le resta
// ancho solo a la primera.  Busca el corte por biseccion sobre la cantidad de
// caracteres y lo alinea a caracter multibyte con _mbclen.  Devuelve la
// cantidad de lineas escritas.
//
// DESVIACION (Fase 4, cortes UAX #14): el binario corta en cualquier punto de
// la palabra. Ahora, si hay un punto de corte en la segunda mitad de lo que
// entra, la linea termina ahi (despues de un espacio, entre ideogramas...).
int __cdecl Chat_WrapTextLines(LPCSTR text, char* dst, int width, int maxLines,
                         size_t lineSize, UINT firstIndent, int reverse) {
    const char* cur = text;                        // IDA: v7
    int lines = 0;                                 // IDA: v8
    if (!text) return 0;
    size_t fwdOff = 0;                             // IDA: lpStringa
    size_t revOff = lineSize * (maxLines - 1);     // IDA: i
    size_t off = revOff;                           // IDA: v10
    for (;; revOff -= lineSize) {
        int next = lines + 1;                      // IDA: v21
        if (next > maxLines) break;
        if (reverse != 1) off = fwdOff;
        char* line = dst + off;
        SIZE sz;
        gFont.MeasureText(gFont.GetTextDC(), cur, Platform::TextLength(cur), &sz);
        int textW = (int)((double)sz.cx / gWindow.GetScreenRateX());   // g_fScreenRate_x
        if (!sz.cx) return lines;
        int avail = width - (lines == 0 ? (int)firstIndent : 0);
        if (textW <= avail) {
            strncpy(line, cur, lineSize);
            return lines + 1;
        }
        // Desviacion defensiva: con un ancho medio por caracter < 1 px el
        // binario divide por cero; aca se toma 1.
        int perChar = textW / Platform::TextLength(cur);
        if (perChar <= 0) perChar = 1;
        int cut = avail / perChar;                 // IDA: v14
        int step = (int)(((double)cut + 1.0) * 0.5);
        int half = step;
        while (step) {
            step = (int)(((double)half + 1.0) * 0.5);
            half = step;
            gFont.MeasureText(gFont.GetTextDC(), cur, cut, &sz);
            double cutW = (double)sz.cx / gWindow.GetScreenRateX();
            if (cutW <= (double)(avail + 4)) {
                if (cutW >= (double)(avail - 4)) break;
                cut += step;
            } else {
                cut -= step;
                if (step == 1) break;
            }
        }
        int j;
        for (j = 0; j < cut; j += (int)Platform::TextCharacterBytes((const unsigned char*)&cur[j]))
            ;
        const int fit = (int)TextEngine::FitLineBreak(cur, (size_t)j);
        if (fit > 0 && fit * 2 >= j) j = fit;
        strncpy(line, cur, j);
        fwdOff += lineSize;
        cur += j;
        off = revOff - lineSize;
        line[j] = 0;
        lines = next;
    }
    return lines + 1;
}

// Chat_RefCountInc @ 0x0040C480 (12 bytes) — increment ref counter
// Chat_RefCountInc (IDA-activated)
int Chat_RefCountInc()
{
  return ++ChatListBoxNextId;
}

// UI_InsertChildNode @ 0x0040C500 (~36 lines) — UI widget: insert child node into linked list
void __fastcall UI_InsertChildNode(void* ecx, void* /*edx*/, int param_1, int param_2, int param_3) {
    (void)ecx; (void)param_1; (void)param_2; (void)param_3;
}

// IDA: ChatListBox_DequeueFront (0x0040C580)
// ChatListBox_DequeueFront @ 0x0040C580 (71 bytes) — dequeue front from linked list + copy 3 fields
// IDA: ChatListBox_DequeueFront
void __fastcall ChatListBox_DequeueFront(DWORD* self) {
    if (self[3] != 0) {
        ChatWidgetPointers& ptrs = ChatWidget_Pointers(self);
        ChatLBNode* node = ptrs.list1->next;
        memcpy(&self[4], ChatLBNode_Data(node), 3 * sizeof(DWORD));
        node->prev->next = node->next;
        node->next->prev = node->prev;
        operator_delete(node);
        --self[3];
    }
}

// UI_WidgetCtorBase @ 0x0040C5D0 (~38 lines) — UI widget constructor (base class)
void* __fastcall UI_WidgetCtorBase(void* param_1) {
    return param_1;
}

// UI_SetField24 @ 0x0040C670 (10 bytes) — thiscall setter field_0x24
void __fastcall UI_SetField24(intptr_t ecx, int /*edx*/, int param_1) {
    *(int *)(ecx + 0x24) = param_1;
}

// ── 4-5 byte: trivial field access ──────────────────────────────────────────

// UI_GetField24 @ 0x0040C680 (4 bytes) — getter thiscall: devuelve this->field_0x24
// UI_GetField24 (IDA-activated)
// IDA: FUN_0040c680
int __cdecl ChatListBox_GetFocusState(DWORD *_this)
{
  return _this[9];
}

// Alias con el nombre de IDA.  Sin callers en el código compilado (lo usaban
// los ports gated que quedaron en docs/codigo-muerto/ida-ports/ del tag 0.97.21).
// IDA: FUN_0040c680
int __cdecl UI_GetField24(DWORD *_this)
{
  return ChatListBox_GetFocusState(_this);
}

// UI_SetFields3438 @ 0x0040C6B0 (17 bytes) — thiscall: setea dos campos en +0x34 y +0x38
void __fastcall UI_SetFields3438(intptr_t ecx, int /*edx*/, int param_1, int param_2) {
    *(int *)(ecx + 0x34) = param_1;
    *(int *)(ecx + 0x38) = param_2;
}

// ── 24-byte ─────────────────────────────────────────────────────────────────

// UI_SetFields3C4448 @ 0x0040C6D0 (24 bytes) — thiscall: setea 3 campos en +0x3c, +0x44 y +0x48
void __fastcall UI_SetFields3C4448(intptr_t ecx, int /*edx*/, int p1, int p2, int p3) {
    *(int *)(ecx + 0x3c) = p1;
    *(int *)(ecx + 0x44) = p2;
    *(int *)(ecx + 0x48) = p3;
}

// UI_SetFields404C50 @ 0x0040C6F0 (24 bytes) — thiscall: setea 3 campos en +0x40, +0x4c y +0x50
void __fastcall UI_SetFields404C50(intptr_t ecx, int /*edx*/, int p1, int p2, int p3) {
    *(int *)(ecx + 0x40) = p1;
    *(int *)(ecx + 0x4c) = p2;
    *(int *)(ecx + 0x50) = p3;
}

// UI_ProcessInputRecursive @ 0x0040C710 (~41 lines) — UI widget: recursive input processing
int __fastcall UI_ProcessInputRecursive(void* ecx, void* /*edx*/, int param_1) {
    (void)ecx; (void)param_1;
    return 0;
}

// ChatLB_IncSlot114 @ 0x0040C930 (11 bytes) — refcount increment at +0x114
// ChatLB_IncSlot114 (IDA-activated)
int __cdecl ChatLB_IncSlot114(BYTE* a1)
{
  ++*(DWORD *)(a1 + kChatNodeLines);   // 0x114 en el binario
  return 0;
}

// DSDevice_Deinit @ 0x0040D550 (~45 lines) — UI widget list: destructor helper
void __fastcall DSDevice_Deinit(void* param_1) { (void)param_1; }

// UI_SimpleWidgetCtor @ 0x00410A90 (18 bytes)
void __fastcall UI_SimpleWidgetCtor(int *param_1) {
    StreamBase_SetVtableA(param_1);
    *param_1 = (int)(intptr_t)&Vtbl_ChatListBox;
}

// StreamBase_SetVtableChain @ 0x00410AD0 (11 bytes)
void __fastcall StreamBase_SetVtableChain(void *This) {
    *(int *)This = (int)(intptr_t)&Vtbl_ChatListBox;
    StreamBase_SetVtableB(This);
}

// ── 14-byte ─────────────────────────────────────────────────────────────────

// BST_EraseNode @ 0x00410E50 (~295 lines) — BST_EraseNode: red-black tree node removal with
// full rebalancing (left/right rotations, color fixup). Frees node via delete, decrements
// el tamaño del árbol en this+0xC. Internals estándar estilo map::erase de la STL.
void __cdecl BST_EraseNode(void* self, DWORD* param_1, int* param_2) {
    (void)self; (void)param_1; (void)param_2;
}

// BST_UnlinkNode @ 0x00411360 (~16 lines) — BST_UnlinkNode: unlinks doubly-linked node
// (punteros prev/next en [0]/[1]), llama a delete sobre el nodo, decrementa el contador en this+8.
void __cdecl BST_UnlinkNode(void* self, int* param_1, int* param_2) {
    (void)self; (void)param_1; (void)param_2;
}

// ── BST / STL map operations ────────────────────────────────────────────────

// BST_InsertNode @ 0x00411460 (~164 lines) — BST_InsertNode: allocates 0x138-byte node,
// copia la clave vía Mem_Copy296, inserta en el árbol rojo-negro con rebalanceo completo
// (rotaciones vía FUN_00411700/FUN_00411760). Incrementa el contador en this+0xC.
void __cdecl BST_InsertNode(void* self, DWORD* param_1, int param_2, int* param_3, int* param_4) {
    (void)self; (void)param_1; (void)param_2; (void)param_3; (void)param_4;
}

// ListBox_RenderItems @ 0x00411920 (~31 líneas) — ListBox_RenderItems: llama a métodos de la vtable para
// empezar el render, después itera los ítems llamando a vtable[0x5C](índice) por cada fila visible,
// ajustando el índice según el retorno negativo/cero. Llama a vtable[0x60] para terminar el render.
void __fastcall ListBox_RenderItems(int* param_1) {
    (void)param_1;
}

// ListBox_ScrollUp @ 0x004119A0 (~29 lines) — ListBox_ScrollUp: decrements scroll offset
// (this+0x88) en param_1, clampeado a [0, itemCount - visibleCount]. Chequea la capacidad
// en this+0x80 o this+0x60 según el flag de modo en this+0x74.
// ListBox_ScrollUp (IDA-activated)
int __cdecl ListBox_ScrollUp(DWORD *_this, int a2)
{
  int result; // eax

  if ( _this[29] == 1 )
  {
    result = _this[32];
    if ( (unsigned int)result < _this[35] )
    {
      return result;
    }
  }
  else
  {
    result = _this[35];
    if ( _this[24] < (unsigned int)result )
    {
      return result;
    }
  }
  result = _this[34] - a2;
  _this[34] = result;
  if ( result >= 0 )
  {
    result = (*(int (__cdecl **)(DWORD *))((char*)ChatWidget_GetVTable(_this) + 76/4*sizeof(void*)))(_this) - _this[35];
    if ( _this[34] > result )
    {
      result = (*(int (__cdecl **)(DWORD *))((char*)ChatWidget_GetVTable(_this) + 76/4*sizeof(void*)))(_this) - _this[35];
      _this[34] = result;
    }
  }
  else
  {
    _this[34] = 0;
  }
  return result;
}

// ListBox_HandleInput @ 0x00411A20 (~66 lines) — ListBox_HandleInput: processes key events
// (7=click, 0xC=page-scroll, 0xD/0xE=selection up/down) on a doubly-linked item list.
// Ajusta la posición del scroll vía vtable[0x30] y actualiza el puntero al ítem seleccionado en this[0x1C].
// ListBox_HandleInput (IDA-activated)
int __cdecl ListBox_HandleInput(DWORD *_this)
{
  typedef void (__fastcall *FnVoid)(DWORD*);
  typedef int  (__fastcall *FnScroll)(DWORD*, int, int);
  void** vt = ChatWidget_GetVTable(_this);
  ChatWidgetPointers& ptrs = ChatWidget_Pointers(_this);
  const int key = (int)_this[4];

  switch ( key )
  {
    case 7:
      ((FnVoid)vt[27])(_this);
      break;
    case 12:
      ((FnScroll)vt[12])(_this, 0, -100);
      if ( _this[26] == 1 && _this[24] )
        ptrs.selected = ptrs.list2->prev;
      break;
    case 13:
    case 14: {
      if ( _this[26] != 1 || !_this[24] )
        break;
      if ( key == 13 )
      {
        if ( ptrs.selected == ptrs.list2 )
          break;
        ptrs.selected = ptrs.selected->next;
        if ( ptrs.selected == ptrs.list2 )
          ptrs.selected = ptrs.selected->prev;
      }
      else
      {
        if ( ptrs.selected == ptrs.list2->next )
          break;
        ptrs.selected = ptrs.selected->prev;
      }
      if ( _this[24] <= _this[35] )
        break;
      int index = 0;
      ptrs.cursor = ptrs.list2->next;
      while ( ptrs.cursor != ptrs.list2 && ptrs.cursor != ptrs.selected )
      {
        ++index;
        ptrs.cursor = ptrs.cursor->next;
      }
      const int visible = (int)_this[35];
      const int scroll = (int)_this[34];
      if ( index < scroll + visible )
      {
        if ( index < scroll )
          ((FnScroll)vt[12])(_this, 0, scroll - index);
        break;
      }
      ((FnScroll)vt[12])(_this, 0, scroll - (index - visible + 1));
      break;
    }
    default:
      break;
  }
  return 0;
}

void ChatListBox_TickPresentation() {
    DWORD *self = (DWORD *)ChatHistoryWidget;
    if (!self) return;
    void **vt = ChatWidget_GetVTable(self);
    // El campo 46 tiene otro significado en las listas de guild.
    if (!vt || vt[22] != (void *)ChatLB_renderBg) return;
    ++self[46];
    if (vt[24] != (void *)ChatLB_renderFooter) return;
    float *pAlpha = (float *)&self[49];
    // ── 1) Fade in/out ──────────────────────────────────────────────────────
    if (self[48] == 1 && *pAlpha < 1.0f) {
        *pAlpha = *pAlpha + 0.2f;
    } else if (self[48] == 0 && *pAlpha > 0.0f) {
        *pAlpha = *pAlpha - 0.2f;
    }

}
