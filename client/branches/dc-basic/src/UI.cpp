// UI.cpp — merged from UI_DialogInterface.cpp, UI_GuildLegacy.cpp, UI_GuildMark.cpp, UI_IME.cpp, UI_InGameMenu.cpp, UI_LegacyExterns.cpp, UI_LegacyGameHelpers.cpp, UI_LegacyText.cpp, UI_LegacyWidgets.cpp, UI_LegacyWidgetSystem.cpp, UI_PanelInput.cpp, UI_SkillHotkeys.cpp, UI_StatsPanel.cpp, UI_TextBitmap.cpp, UI_Tooltip.cpp, UIState.cpp.

#include "stdafx.h"
#include "GlyphAtlas.h"
#include "globals.h"
#include "functions.h"
#include "NetText.h"
#include "EntityName.h"
#include "Gfx.h"
#include "Text.h"
#include "Net.h"
#include "IInput.h"
#include "ChatListBox.h"
#include "NetRecv.h"
#include "ISocket.h"
#include "Reconnect.h"
#include "OptionsMenu.h"
#include "MuEmu.h"
#include "Net.h"  // gNetwork.Send (proper C3 wrap with serial)
#include <cstdint>
#include "TextCore.h"
#include "BufferedDraw.h"
#include "Materials.h"
#include "GuardedOperation.h"
#include "ITimer.h"
#include <string_view>
#include "structs.h"
#include "ClothTypes.h"
#include "SoundManager.h"
#include "ClothPresentation.h"
#include "Party.h"
#include "TerrainDraw.h"
#include "RenderFxSnapshots.h"
#include "ObjectBounds.h"
#include "ContentCatalog.h"
#include "ItemDefines.h"
#include "RightClickMove.h"
#include "UserSettings.h"
#include "MapManager.h"
#include <string>
#include "UIState.h"

// UI_DialogInterface.cpp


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

// IDA Hex-Rays intrinsic shims.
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


// CreateDialogInterface @ 0x0051D780 — CreateDialogInterface(textId, flag)
// Ported from IDA: builds a custom MessageBox-style dialog from GlobalText[textId].
//   - Wraps text into up to 7 lines × 38 chars via SeparateTextIntoLines
//   - Stores a 0x14-byte (5-int) button rect descriptor at DialogButtonRects
//     {1, 71, 140, 70, 21} = (id=1, x=71, y=140, w=70, h=21) for the OK button
//   - Sets ErrorMessage=141 (or NextErrorMessage if one is already showing)
//
// Globals used:
//   DialogTextId = dialog text id (a1)
//   DialogPageMax = flag byte (a2)
//   DialogPageNum = state (cleared to 0)
//   ErrorMessage  = InGameUiState (via SetErrorMessage helper)
//   NextErrorMessage = InGameUiStateNext
// IDA: CreateDialogInterface (0x0051D780)
void __cdecl CreateDialogInterface(int a1, int a2)
{
    DialogTextId = (DWORD)a1;
    DialogPageMax = (char)a2;
    DialogPageNum = 0;

    g_iNumLineMessageBoxCustom = SeparateTextIntoLines(GlobalText[a1],
        g_lpszMessageBoxCustom[0], 7, 38);

    // Clear 0x28 (40 bytes = 10 ints) starting at DialogButtonRects, then write 5 ints
    memset((void*)&DialogButtonRects[0], 0, 0x28u);
    DialogButtonRects[0] = 1;
    DialogButtonRects[1] = 71;
    DialogButtonRects[2] = 140;
    DialogButtonRects[3] = 70;
    DialogButtonRects[4] = 21;

    if (InGameUiState != 0) {
        InGameUiStateNext = 141;
    } else {
        InGameUiState = 141;
    }
}

// UI_GuildLegacy.cpp

void __fastcall FUN_0045aaa0_impl(void *_this, char flags);
void __cdecl    ClothNode_ScalarDtor(void *_this, char flags);

// -- Declaraciones de funciones definidas en otros modulos ------------------
// Cloth_Integrate esta en Physics/Cloth_Simulation.cpp y Cloth_Solve en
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


// ── sub_51DDF0 (0x0051DDF0) — tabla de puestos del evento ────────────────────
// NO es una lista de guild: es el ranking que sale al terminar Devil Square /
// Blood Castle.  Lo dispara `RenderErrorMessage` con `case 140: sub_51DDF0()`,
// tras `sub_51D9E0` (opcode 0x93) que deja ErrorMessage = 140 y copia las
// entradas a GuildMemberTable.
//
// Registro (= PMSG_DEVIL_SQUARE_SCORE del server, 0.97.40): +0 name[40] ·
// +40 score · +44 RewardExperience · +48 RewardMoney.
int __cdecl RenderMatchScore(void)
{
    // Columnas: puesto, personaje, puntos, experiencia, recompensa.
    static const int kCol[5] = { 219, 235, 287, 345, 383 };
    char buf[64];

    Gfx::Color3f(0.5f, 1.0f, 0.5f);
    UI_RenderText(229, 70, GlobalText[647], (LPSIZE)0, '\0', 0);
    Platform::TextFormat(buf, GlobalText[648], EntityName::Get(Hero));
    UI_RenderText(229, 86, buf, (LPSIZE)0, '\0', 0);

    // Encabezados 680..684.  El original SALTEA el 681 ("Personaje") y le suma
    // 10 px al indice 2; es asi en el binario.
    Gfx::Color3f(0.5f, 0.5f, 1.0f);
    for (int i = 0; i < 5; ++i) {
        if (i == 1) continue;
        UI_RenderText(kCol[i] + (i == 2 ? 10 : 0), 110, GlobalText[680 + i],
                      (LPSIZE)0, '\0', 0);
    }

    int count = GuildMemberCount;
    const int kMaxRows = GUILD_MEMBER_TABLE_BYTES / GUILD_MEMBER_STRIDE;
    if (count > kMaxRows) count = kMaxRows;
    if (count <= 0) return GuildMemberCount;

    int y = 126;
    Gfx::Color3f(1.0f, 1.0f, 1.0f);
    for (int i = 0; i < count; ++i) {
        // El registro 0 del buffer es el del propio jugador y va ULTIMO: por eso
        // el original indexa con (i+1) % count.
        const BYTE *e = &GuildMemberTable[GUILD_MEMBER_STRIDE * ((i + 1) % count)];

        if (i == count - 1) {
            Gfx::Color3f(0.9f, 0.9f, 0.0f);
            UI_RenderText(219, 286, GlobalText[685], (LPSIZE)0, '\0', 0);
            y = 302;
            Platform::TextFormat(buf, "%2d", GuildUiAuxParam);
        } else {
            Platform::TextFormat(buf, "%2d", i + 1);
        }
        m_dwTextColor = 0xFFFFFFFFu;
        UI_RenderText(kCol[0], y, buf, (LPSIZE)0, '\0', 0);

        char name[NetText::CharacterNameSize + 1];
        NetText::FromServer(name, sizeof(name), e, NetText::CharacterNameSize);
        UI_RenderText(kCol[1], y, name, (LPSIZE)0, '\0', 0);

        const int NAME = (int)NetText::CharacterNameSize;
        m_dwTextColor = 0xFFFFD2D2u;
        Platform::TextFormat(buf, "%10d", *(const int *)(e + NAME));
        UI_RenderText(kCol[2], y, buf, (LPSIZE)0, '\0', 0);

        m_dwTextColor = 0xFFD2FFD2u;
        Platform::TextFormat(buf, "%6d", *(const int *)(e + NAME + 4));
        UI_RenderText(kCol[3], y, buf, (LPSIZE)0, '\0', 0);

        m_dwTextColor = 0xFFD2D2FFu;
        Platform::TextFormat(buf, "%6d", *(const int *)(e + NAME + 8));
        UI_RenderText(kCol[4], y, buf, (LPSIZE)0, '\0', 0);

        y += 16;
    }
    return GuildMemberCount;
}

// GuildOverview_Render @ 0x0051DB00 — GuildOverview_Render
// Renders guild war overview panel: win/draw title, total score, kills, deaths.
// Uses GetTextExtentPointA for centering. unaff_EDI is the text width from
// the last GetTextExtentPointA call — approximated via lstrlenA * pixel_per_char.
// GuildMemberCount=0 → "draw" strings; !=0 → "win/loss" strings.
int __cdecl GuildOverview_Render(void)
{
    Gfx::Color3f(0.5f, 0.5f, 0.5f);
    const char *title, *subtitle;
    tagSIZE sz = {};
    HDC hdc = (HDC)(uintptr_t)gFont.GetTextDC();
    if (GuildMemberCount == 0) {
        title    = GuildWinTitleNoGuild;
        subtitle = GuildWinSubtitleNoGuild;
    } else {
        title    = GuildWinTitle;
        subtitle = GuildWinSubtitle;
    }
    int len = Platform::TextLength(title);
    gFont.MeasureText(hdc, title, len, &sz);
    int cx = (int)((unsigned int)(sz.cx * 0x280) / gWindow.GetWidth() >> 1);
    UI_RenderText(0x140 - cx, 0x46, title, (LPSIZE)0, '\0', 0);

    len = Platform::TextLength(subtitle);
    gFont.MeasureText(hdc, subtitle, len, &sz);
    cx = (int)((unsigned int)(sz.cx * 0x280) / gWindow.GetWidth() >> 1);
    UI_RenderText(0x140 - cx, 0x56, subtitle, (LPSIZE)0, '\0', 0);

    Gfx::Color3f(1.0f, 1.0f, 1.0f);
    m_dwTextColor = 0xffffffff;
    gFont.SelectFont(hdc, (HGDIOBJ)gFont.GetFont(FONT_BOLD));

    // Score total
    char buf[256];
    m_dwTextColor = 0xffd2ffd2;
    Platform::TextFormat(buf, &Fmt_ScoreTotal);
    len = Platform::TextLength(buf);
    gFont.MeasureText(hdc, buf, len, &sz);
    cx = (int)((unsigned int)(sz.cx * 0x280) / gWindow.GetWidth() >> 1);
    UI_RenderText(0x140 - cx, 0x6a, buf, (LPSIZE)0, '\0', 0);

    int iY = 0x82;
    if (GuildMemberCount != 0) {
        m_dwTextColor = 0xffd2d2ff;
        Platform::TextFormat(buf, &Fmt_OpponentDeaths, PlayerZen);
        len = Platform::TextLength(buf);
        gFont.MeasureText(hdc, buf, len, &sz);
        cx = (int)((unsigned int)(sz.cx * 0x280) / gWindow.GetWidth() >> 1);
        UI_RenderText(0x140 - cx, 0x82, buf, (LPSIZE)0, '\0', 0);
        iY = 0x9a;
    }
    m_dwTextColor = 0xffffd2d2;
    Platform::TextFormat(buf, &Fmt_OwnKills, Record0Score);
    len = Platform::TextLength(buf);
    gFont.MeasureText(hdc, buf, len, &sz);
    cx = (int)((unsigned int)(sz.cx * 0x280) / gWindow.GetWidth() >> 1);
    return (int)UI_RenderText(0x140 - cx, iY, buf, (LPSIZE)0, '\0', 0);
}

// IDA: FUN_0051D6F0 (0x0051D6F0)
// CreateOkMessageBox — show an OK dialog by setting the UI state.
// Wraps text at 7 chars / 0x26 lines into MessageBoxCustomBuf, sets a fixed panel descriptor,
// then transitions InGameUiState or InGameUiStateNext to state 0x8b.
void __cdecl CreateOkMessageBox(char *msg)
{
    MessageBoxLineCount = SeparateTextIntoLines(msg, (char *)&MessageBoxCustomBuf, 7, 0x26);
    // clear panel descriptor (10 dwords)
    int *p = (int*)&DialogButtonRects[0];
    for (int i = 0; i < 10; i++) p[i] = 0;
    // set fixed descriptor: {1, 0x47, 0x8c, 0x46, 0x15}
    DialogButtonRects[0] = 1;
    DialogButtonRects[1] = 0x47;
    DialogButtonRects[2] = 0x8c;
    DialogButtonRects[3] = 0x46;
    DialogButtonRects[4] = 0x15;
    if (InGameUiState != 0)
        InGameUiStateNext = 0x8b;
    else
        InGameUiState = 0x8b;
}

// GuildMemberList_Update @ 0x0051D9E0 — GuildMemberList_Update
// Sets UI state 0x8c, stores count/param2, copies menu descriptor and member list data.
void __cdecl GuildMemberList_Update(int count, int p2, void *data)
{
    if (InGameUiState == 0) InGameUiState = 0x8c;
    else                   InGameUiStateNext = 0x8c;
    GuildUiAuxParam = (DWORD)p2;
    GuildMemberCount = count;
    // Copy menu descriptor: 5 DWORDs
    DWORD desc[5] = { 1, 0x47, 0x104, 0x46, 0x15 };
    for (int i = 0; i < 5; i++) DialogButtonRects[i] = desc[i];
    // Copy member list data: count registros de GUILD_MEMBER_STRIDE bytes
    // (11 registros, ver globals.h).
    // IDA no acota `count` porque alli el hueco es exactamente ese; aca el
    // clamp evita que un `count` grande escriba sobre los globals vecinos.
    int nMembers = count;
    if (nMembers < 0) nMembers = 0;
    if (nMembers > GUILD_MEMBER_TABLE_BYTES / GUILD_MEMBER_STRIDE)
        nMembers = GUILD_MEMBER_TABLE_BYTES / GUILD_MEMBER_STRIDE;
    unsigned int dwords = (unsigned int)(nMembers * GUILD_MEMBER_STRIDE) >> 2;
    unsigned int *src = (unsigned int*)data;
    unsigned int *dst = (unsigned int*)&GuildMemberTable[0];
    for (unsigned int i = 0; i < dwords; i++) *dst++ = *src++;
}

// GuildMemberList_Add @ 0x0051DA80 — GuildMemberList_Add (single member record)
// Sets UI state 0x9a, stores param_1 as member count, copies 5-entry menu desc + 6 DWORDs data.
void __cdecl GuildMemberList_Add(int p1, void *data)
{
    if (InGameUiState == 0) InGameUiState = 0x9a;
    else                   InGameUiStateNext = 0x9a;
    GuildMemberCount = (int)(DWORD)p1;
    DWORD desc[5] = { 1, 0x47, 0x82, 0x46, 0x15 };
    for (int i = 0; i < 5; i++) DialogButtonRects[i] = desc[i];
    // Un registro (6 DWORDs en el binario; GUILD_MEMBER_STRIDE desde 0.97.40).
    memcpy(&GuildMemberTable[0], data, GUILD_MEMBER_STRIDE);
}

// ItemList_Select @ 0x0051D840 — ItemList_Select(slot)
// Selects character slot `slot` for the in-game item/skill list display.
// Sets g_iCurrentDialogScriptStorage, populates MessageBoxLineCount and skill/item display arrays,
// then transitions UI state to 0x8e.
// Port fiel de sub_51D840: arma el cuadro de dialogo desde g_DialogScript[a1]
// (DIALOG_SCRIPT en globals.h) igual que CSQuest::ShowDialogText, mas el
// memset de los rects de boton y ErrorMessage = 142.
int __cdecl ItemList_Select(int param_1) {
    char szText[72];

    if (param_1 < 0 || param_1 >= DIALOG_SCRIPT_COUNT) return 1;   // guard de port
    const DIALOG_SCRIPT *dlg = &g_DialogScript[param_1];

    g_iCurrentDialogScript = param_1;
    g_iNumLineMessageBoxCustom =
        SeparateTextIntoLines(dlg->m_lpszText, &MessageBoxCustomBuf[0], 7, 38);

    memset(DialogButtonRects, 0, 0x28);              // rects de los botones
    memset(g_lpszDialogAnswer, 0, sizeof(g_lpszDialogAnswer));

    int i = 0;
    g_iNumAnswer = 0;
    int nAnswer = dlg->m_iNumAnswer;
    if (nAnswer > 10) nAnswer = 10;             // la tabla tiene 10 slots
    if (nAnswer > 0) {
        char *dst = &g_lpszDialogAnswer[0][0][0];
        do {
            Platform::TextFormat(szText, "%d) %s", i + 1, dlg->m_lpszAnswer[i]);
            int nLine = SeparateTextIntoLines(szText, dst, 1, 38);
            if (nLine < 0) g_lpszDialogAnswer[i][nLine][0] = 0;
            ++i;
            ++g_iNumAnswer;
            dst += 38;
        } while (i < nAnswer);
    }
    if (dlg->m_iNumAnswer == 0) {
        Platform::TextFormat(szText, "%d) %s", i + 1, GlobalText[609]);
        g_iNumAnswer = 1;
        strcpy(&g_lpszDialogAnswer[0][0][0], szText);
    }

    // IDA: ErrorMessage = 142, o NextErrorMessage si ya hay un cartel arriba.
    if (InGameUiState != 0) InGameUiStateNext = 142;
    else                   InGameUiState = 142;
    return 1;
}
// CServerSelWin_UpdateWhileActive — implemented in src/Scene_ServerSelect_Input.cpp

// UI_GuildMark.cpp


// IDA: FUN_004F0100 y FUN_004F02F0 escriben DWORD ARGB en cada píxel y suben
// el resultado como GL_RGBA. El loader genérico del port deja las OZJ como RGB
// (3 bytes/píxel), por lo que el slot 34 necesita convertirse una vez en el
// destino RGBA que ya presupone el binario antes de renderizar una marca.
extern "C" bool GuildMark_EnsureRenderTarget(void)
{
    BITMAP_t& markTexture = Bitmaps[34];
    const int width = (int)markTexture.Width;
    const int height = (int)markTexture.Height;
    if (width <= 0 || height <= 0 || markTexture.Buffer == nullptr)
        return false;

    if ((unsigned char)markTexture.Components == 4)
        return true;

    const size_t pixelCount = (size_t)width * (size_t)height;
    BYTE* rgba = new BYTE[pixelCount * 4];
    const BYTE* rgb = markTexture.Buffer;
    for (size_t i = 0; i < pixelCount; ++i) {
        rgba[i * 4 + 0] = rgb[i * 3 + 0];
        rgba[i * 4 + 1] = rgb[i * 3 + 1];
        rgba[i * 4 + 2] = rgb[i * 3 + 2];
        rgba[i * 4 + 3] = 0xFF;
    }

    delete[] markTexture.Buffer;
    markTexture.Buffer = rgba;
    markTexture.Components = 4;
    return true;
}

// IDA: FUN_004F0100 — inicializa la paleta compartida antes de convertir los
// 64 nibbles de una marca a píxeles ARGB. El editor usa la misma tabla mediante
// FUN_004F02F0; por eso debe existir aun cuando no haya una marca de entidad.
extern "C" void GuildMark_InitializePalette(bool blend)
{
    const DWORD alpha = blend ? 0u : 0x80000000u;
    GuildMarkColors[0]  = alpha;
    GuildMarkColors[1]  = 0xFF000000u;
    GuildMarkColors[2]  = 0xFF808080u;
    GuildMarkColors[3]  = 0xFFFFFFFFu;
    GuildMarkColors[4]  = 0xFF0000FFu;
    GuildMarkColors[5]  = 0xFF0080FFu;
    GuildMarkColors[6]  = 0xFF00FFFFu;
    GuildMarkColors[7]  = 0xFF00FF80u;
    GuildMarkColors[8]  = 0xFF00FF00u;
    GuildMarkColors[9]  = 0xFF80FF00u;
    GuildMarkColors[10] = 0xFFFFFF00u;
    GuildMarkColors[11] = 0xFFFF8000u;
    GuildMarkColors[12] = 0xFFFF0000u;
    GuildMarkColors[13] = 0xFFFF0080u;
    GuildMarkColors[14] = 0xFFFF00FFu;
    GuildMarkColors[15] = 0xFF8000FFu;
}

// IDA: FUN_004F02F0 — renderiza el emblema de guild en pantalla.
void __cdecl RenderGuildMark(float p1, float p2, float p3, float p4, int p5) {
    // IDA: FUN_004F02F0 — p5 indexa la paleta MarkColor[16] en GuildMarkColors.
    // Bitmaps[34] es la textura temporal del emblema (Components, TextureNumber, Buffer).

    if (!GuildMark_EnsureRenderTarget()) return;

    float Width  = p3;
    float Height = p4;

    // Draw background box (texture 0x116) slightly larger
    GL_DrawTexture(0x116, p1 - 1.0f, p2 - 1.0f,
                 Width + 2.0f, Height + 2.0f,
                 0.0f, 0.0f, Width * 0.03125f, Height * 0.0333333351f,
                 '\x01', '\x01');

    // IDA: el buffer se llena con las dimensiones físicas de Bitmaps[34], no
    // con p3/p4, que solamente determinan el tamaño del quad en pantalla.
    const int iVar2 = (int)Bitmaps[34].Width;
    const int iVar3 = (int)Bitmaps[34].Height;

    DWORD* pixelBuf = (DWORD*)Bitmaps[0x22].Buffer;
    // `GuildMarkColors` es un array de 16: se indexa directo.
    if (p5 < 0 || p5 > 15) return;
    DWORD color = GuildMarkColors[p5];  // MarkColor[p5]

    if (p5 == 0) {
        // No guild — fill black, draw gray cross pattern
        DWORD* pFill = pixelBuf;
        int rowsLeft = iVar3;
        if (iVar3 > 0) {
            do {
                DWORD* pEnd = pFill;
                if (iVar2 > 0) {
                    pEnd = pFill + iVar2;
                    for (int c = iVar2; c != 0; c--) {
                        *pFill = 0xFF000000;  // opaque black
                        pFill++;
                    }
                }
                rowsLeft--;
                pFill = pEnd;
            } while (rowsLeft != 0);
        }
        // Diagonal cross (top-left to bottom-right, stride 9)
        DWORD* pCross = pixelBuf;
        for (int i = 8; i != 0; i--) {
            *pCross = 0xFF808080;  // gray
            pCross += 9;
        }
        // Diagonal cross (top-right to bottom-left, stride 7)
        pCross = pixelBuf;
        for (int i = 8; i != 0; i--) {
            pCross += 7;
            *pCross = 0xFF808080;  // gray
        }
    } else {
        // Fill with guild color
        DWORD* pFill = pixelBuf;
        int rowsLeft = iVar3;
        if (iVar3 > 0) {
            do {
                int colsLeft = iVar2;
                DWORD* pRow = pFill;
                if (iVar2 > 0) {
                    for (; colsLeft != 0; colsLeft--) {
                        *pRow = color;
                        pRow++;
                    }
                    pFill += iVar2;
                }
                rowsLeft--;
            } while (rowsLeft != 0);
        }
    }

    // Upload pixel buffer as GL texture
    Gfx::BindTexture(Bitmaps[0x22].TextureNumber);  // GL_TEXTURE_2D
    Gfx::TexImage2D((int)(BYTE)Bitmaps[0x22].Components, iVar2, iVar3, Gfx::Format::RGBA, (void*)Bitmaps[0x22].Buffer);  // GL_RGB, GL_UNSIGNED_BYTE

    // Draw the guild mark texture (texture slot 0x22)
    GL_DrawTexture(0x22, p1, p2, Width, Height, 0.0f, 0.0f, 1.0f, 1.0f, '\x01', '\x01');
}

// UI_IME.cpp


// SetPositionIME_Wnd @ 0x0047ECAF (~27 lines) — positions IME composition window
// Builds a COMPOSITIONFORM-like struct {style=2, x, y} and sends WM_IME_CONTROL
// (0x283) with IMC_SETCOMPOSITIONWINDOW (0xC) to the default IME window.
void __stdcall SetPositionIME_Wnd(float x, float y) {
    Platform::GetInput().PositionIme((int)x, (int)y, gWindow.GetWidth(), gWindow.GetHeight());
}

// CheckIME_Status @ 0x0047EDC0 (~32 lines) — checks/saves/resets IME conversion status
// Globals: ImeOldConv = g_dwOldConv, ImeOldSentMode = g_dwOldSent, ImeCurrConv = g_dwCurrConv
bool __cdecl CheckIME_Status(bool change, int mode) {
    bool bIme = false;
    const auto state = Platform::GetInput().ReadImeState(change);
    DWORD dwConv = state.conversion, dwSent = state.sentence;
    if (dwConv != 0 || dwSent != 0) {
        bIme = true;
        if (((BYTE)mode & 1) == 1) {
            ImeOldConv = dwConv;   // save old conversion status
        }
        if (((BYTE)mode & 2) == 2) {
            ImeOldSentMode = dwSent;   // save old sentence status
        }
        if (change) {
            dwConv = 0;
            dwSent = 0;
        }
    }
    ImeCurrConv = dwConv;   // always update current conversion status
    return bIme;
}

// RenderIME_Status @ 0x0047EE52 (~64 lines) — debug: renders IME state on screen
// Renders Korean/English mode, sentence mode, old sentence mode, lock status
// at screen positions (100, 100/110/120/130).
// Uses ImeOldConv (g_dwOldConv), ImeOldSentMode (g_dwOldSent).
void __stdcall RenderIME_Status(void) {
    if (!Platform::GetInput().HasImeModeIndicator()) return;
    char local_64[100];

    // Line 1: Korean/English mode based on bit 0 of g_dwOldConv
    const char* pcVar5;
    if ((ImeOldConv & 1) == 1) {
        pcVar5 = "KOREAN";
    } else {
        pcVar5 = "ENGLISH";
    }
    sprintf(local_64, "%s", pcVar5);
    m_dwTextColor = 0xffd2e6ff;
    m_dwBackColor = 0;
    RenderText(100, 100, local_64, 0, 1, NULL);
    int iVar1 = Platform::TextLength(local_64);
    SIZE sz;
    gFont.MeasureText(gFont.GetTextDC(), local_64, iVar1, &sz);

    // Line 2: Sentence mode (current IME conversion status)
    const auto state = Platform::GetInput().ReadImeState();
    DWORD dwConv = state.conversion, dwSent = state.sentence;
    sprintf(local_64, "Sentence Mode : %d", dwSent);
    RenderText(100, 0x6e, local_64, 0, 1, NULL);
    iVar1 = Platform::TextLength(local_64);
    gFont.MeasureText(gFont.GetTextDC(), local_64, iVar1, &sz);

    // Line 3: Old sentence mode
    sprintf(local_64, "Old Sentence Mode : %d", ImeOldSentMode);
    RenderText(100, 0x78, local_64, 0, 1, NULL);
    iVar1 = Platform::TextLength(local_64);
    gFont.MeasureText(gFont.GetTextDC(), local_64, iVar1, &sz);

    // Line 4: Lock input status
    sprintf(local_64, "LockInputStatus %d", (int)LockInputStatus);
    RenderText(100, 0x82, local_64, 0, 1, NULL);
    iVar1 = Platform::TextLength(local_64);
    gFont.MeasureText(gFont.GetTextDC(), local_64, iVar1, &sz);
}

// UI_InGameMenu.cpp — UI_InGameMenu @ 0x00514310
// Secondary in-game UI state machine (InGameUiState).
// Handles: escape menu, NPC shop, buy confirmation, item lists, server/char transitions.
// Called every frame from Game_MainLoop.
// Phantom stack params (in_stack_0x28..0x91fc) are SEH/obfuscation artefacts — ignored.



// byte_7EA5249: slot de inventario del item que abrio ShowCheckBox.  Vive
// dentro del buffer PreviewItemData (0x44 bytes) que copia el click derecho.
#define DAT_07ea5249_byte  (PreviewItemData[9])
// Los opcodes del trade con Encrypt=0 necesitan C1 PLANO.
extern "C" char byte_7E91790[];   // tabla de miembros del guild (stride 13)
extern "C" int  dword_5615E4;     // indice del miembro elegido para expulsar
extern "C" void Net_SendNpcTalkClose(void);
extern "C" BOOL ChaosBoxRequestClose(void);


extern "C" {
    // IDA FUN_00423DB0: clear only Guild War state and restore the normal
    // guild relation markers.  It is deliberately not the legacy Trade reset
    // that still carries the same historical label elsewhere in the port.
    void GuildWar_ResetClientState(void);
    // 0x81 PMSG_WAREHOUSE_MONEY_RECV (Render/Render_WorldHelpers.cpp)
    void Net_SendWarehouseMoney(BYTE type, DWORD money);
}
// g_iCurrentDialogScript es un macro sobre g_iCurrentDialogScriptStorage (globals.h)
// g_lpszDialogAnswer es un macro sobre DialogAnswerBuffer (globals.h): 10 x 38.

// ---------------------------------------------------------------------------
// Local helpers
// ---------------------------------------------------------------------------

// XOR login key (32 bytes), used to encrypt outbound logout/transition packets.
// Same key as Net/Crypto.cpp login XOR.

// IDA: sub_50F7A0 (0x0050F7A0) -- guarda las opciones del personaje en el server.
//
// PMSG_OPTION_DATA_RECV (Protocol.h:134 del server, #pragma pack(1)), 19 bytes:
//   +4..13    SkillKey[10]  numero de tecla -> tipo de skill
//   +14       GameOption    bit0/bit1 auto-ataque on/off, bit2/bit3 susurro on/off
//   +15..17   QKey/WKey/EKey  BYTE(tipo_de_item) + 64, o sea tipo - 448
//   +18       ChatWindow    (lineas_visibles / 3) << 4 | transparencia * 10
// El mapa del cliente es slot -> numero (CA+215, 64 bytes por personaje); aca
// se invierte a numero -> skill, que es lo que el handler de entrada vuelve a
// dar vuelta.  El lado de la ventana de chat usa los mismos dos datos que
// escribe ReceiveOption (self[35] y el float en +188), asi el ida-y-vuelta es
// simetrico.
//
// Se descartan los numeros >= 10: en IDA los 10..14 caerian sobre los bytes de
// opciones y se pisan acto seguido (mismo paquete final), y >= 15 escribiria
// fuera del arreglo.
static void SaveOptionsToServer97k(void)
{
    BYTE* CA = (BYTE*)CharacterAttribute;
    if (!CA) return;

    BYTE opt[15];
    memset(opt, 0, sizeof(opt));

    const int hero = (int)SelectedHero;                 // SelectedHero
    if (hero >= 0 && hero <= 4) {
        const BYTE* keyMap = CA + 215 + (hero << 6);
        for (int slot = 0; slot < 64; ++slot) {
            const BYTE num = keyMap[slot];
            if (num != 0xFF && num < 10)
                opt[num] = CA[slot + 87];               // tipo de skill del slot
        }
    }

    opt[10] |= m_bAutoAttack ? 1 : 2;                    // m_bAutoAttack
    opt[10] |= m_bWhisperSound ? 4 : 8;                    // m_bWhisperSound
    opt[11] = (BYTE)((BYTE)QKeyItemType + 64);          // QKey
    opt[12] = (BYTE)((BYTE)WKeyItemType + 64);          // WKey
    opt[13] = (BYTE)((BYTE)EKeyItemType + 64);          // EKey

    int lines = 0, transp = 0;
    if (ChatHistoryWidget) {
        DWORD* cobj = (DWORD*)ChatHistoryWidget;
        lines  = (int)cobj[35] / 3;                     // vtable[13] getVisibleCnt
        transp = (int)(*(float*)((BYTE*)cobj + 188) * 10.0f);
    }
    if (!g_bUseChatListBox) lines = 0;                       // g_bUseChatListBox
    opt[14] = (BYTE)(transp | (16 * lines));

    // HackPacketCheck: 0xF3 acepta cualquier frame (`*`); C1 no toca el serial.
    BYTE pkt[4 + sizeof(opt)] = { 0xC1, (BYTE)sizeof(pkt), 0xF3, 0x30 };
    memcpy(pkt + 4, opt, sizeof(opt));
    gNetwork.SendC1(pkt, sizeof(pkt));

    {   // queda en el log: es el unico rastro de que las opciones se guardaron
    }
}

// ---------------------------------------------------------------------------
// UI_InGameMenu — UI_InGameMenu
// ---------------------------------------------------------------------------
// IDA: UI_InGameMenu (0x00514310)
void __cdecl UI_InGameMenu(void)
{
    // Mouse coordinates (updated by input layer)
    int mouseX = (int)MouseX;
    int mouseY = (int)MouseY;

    DWORD state = InGameUiState;
    DWORD pending = InGameUiStateNext;

    // ── ESC key toggle (IDA 00514310 lines 534-572) ─────────────────────────
    // v2 = PressKey(27);  // VK_ESCAPE
    // if (v2 && !EquipmentItem) {
    //     if (ErrorMessage == 110 || 150) { close → NextErrorMessage }
    //     else if (!ErrorMessage) ErrorMessage = 110;   // open ESC menu
    //     PlayBuffer(25);
    // }
    // InGameUiState ≡ ErrorMessage, estado 0x6e (110) = menu abierto.
    // EquipmentItem (0x07EAA165) = movimiento de equipo pendiente con el server.
    int escHit = PressKey(27);  // PressKey(27)
    if (escHit && !ItemMoveInFlightFlag) {            // EquipmentItem
        if (InGameUiState) {                   // ErrorMessage
            if (InGameUiState == 110 || InGameUiState == 150) {
                InGameUiState = InGameUiStateNext;  // ErrorMessage = NextErrorMessage
                InGameUiStateNext = 0;
            }
        } else {
            InGameUiState = 110;
            if ((int)ItemPickedFlag > 0) Item_ReturnPickedItem();
        }
        state = InGameUiState;
        PlayBuffer(0x19, 0, 0);             // PlayBuffer(25), siempre
    }

    // ── Exit-countdown (IDA 00514310 L536-550) ──────────────────────────────
    // Cuando el botón Exit del login setea ExitGameTriggerFlag=1 y ExitGameCountdown=50,
    // este bloque decrementa el contador cada frame. Al llegar a 0 manda
    // WM_DESTROY a la ventana principal → WndProc limpia y PostQuitMessage.
    // Sin este bloque el botón Exit del login sólo bajaba el diálogo sin
    // terminar el proceso.
    if (ExitGameTriggerFlag) {
        DWORD v3 = ExitGameCountdown;
        if ((v3 % 10) == 0) {
            // IDA L541-542: sprintf(Buffer, GlobalText[380], v3/10);
            //               UIChatLogWindow_AddText(ExitCountdownLogLabel, Buffer, 1);
            // GlobalText[380] contains the language-specific format string
            // (e.g. "Saldrás del juego en %d segundos."), loaded from
            // Data/Local/Text.bmd by OpenTextData() at boot.
            char buf[300];
            Platform::TextFormat(buf, GlobalText[380], (int)(v3 / 10));
            UIChatLogWindow_AddText((const char*)&ExitCountdownLogLabel, buf, 1);
        }
        ExitGameCountdown = v3 - 1;
        if ((int)(v3 - 1) <= 0) {
            ExitGameTriggerFlag = 0;
            gWindow.RequestCloseApplication();
        }
    }

    // ── Fast exits ──────────────────────────────────────────────────────────
    if (state == 0)
        return;

    // ── Outer state switch ──────────────────────────────────────────────────
    switch (state)
    {
    // ── Quit game (fiel al IDA) ───────────────────────────────────────────
    // Codes 0x1a (result=6) / 0x1c (result=8 "demasiados intentos") /
    // 0x70/0x71 (fallo de conexión). El IDA (0x514310 L1396-1414) muestra el
    // cartel y SOLO hace SendMessageA(WM_DESTROY) cuando hacés click en el botón
    // OK (rect 284-354 × 98-119) — no cierra directo. El cartel persiste hasta
    // el click.
    case 0x1a:
    case 0x1c:
    case 0x70:
    case 0x71:
    {
        // OK vía click en el botón (284-354 × 98-119) O tecla Enter
        // (EnterKeyPressedFlag). Consumimos el flag de Enter para que el login-trigger
        // de Game_SceneUpdate (que corre DESPUÉS) no lo tome como reintento.
        bool enterHit = (EnterKeyPressedFlag != '\0');
        bool okClick = (mouseX >= 284 && mouseX < 354 &&
                        mouseY >= 98 && mouseY < 119 && IsClickPushed());
        if (okClick || enterHit) {
            MouseLButtonPush = 0;
            EnterKeyPressedFlag = '\0';                     // consume Enter
            gWindow.RequestCloseApplication();  // cierra el cliente
            InGameUiState = InGameUiStateNext;             // ErrorMessage = NextErrorMessage
            InGameUiStateNext = 0;
        }
        return;   // persiste hasta OK (click o Enter)
    }

    // ── Escape / in-game menu ────────────────────────────────────────────
    // N buttons (3/4/5 según g_GameState) en X=[0x103..0x17b], Y=(3*i+6)*10.
    //
    // Render order (UI_StatsPanel RenderErrorMessage):
    //   Login (state 2, 3 btns):     Salir • Opciones • Cancelar
    //   CharSelect (state 4, 4 btns): Salir • IrOtroSrv • Opciones • Cancelar
    //   Ingame (state 5, 5 btns):     Salir • IrOtroSrv • IrOtroChar • Opciones • Cancelar
    //
    // Click routing (IDA 0x00514310 L600-1320): el índice i tiene acción distinta
    // según g_GameState — case 0 siempre Exit, case 1 Options(login)|JoinServer(cs/in),
    // case 2 Close(login)|Options(cs)|JoinChar(in), case 3 Close(cs)|Options(in),
    // case 4 Close(in).
    case 0x6e:
    {
        if (mouseX >= gWindow.PanelOrigin(Ui::Menu) - 1 && mouseX < gWindow.PanelOrigin(Ui::Menu) + Ui::Menu.width && IsClickPushed())
        {
            DWORD gs = SceneFlag;              // g_GameState
            int btnCount = (gs == 5) ? 5 : ((gs == 4) ? 4 : 3);

            for (int i = 0; i < btnCount; ++i)
            {
                int btnY = (3 * i + 6) * 10;
                if (mouseY >= btnY && mouseY < btnY + 0x16)
                {
                    MouseLButtonPush = 0;  // consume click

                    // Decide acción semántica según (estado, índice).
                    // semantic: 0=Exit 1=JoinSrv 2=JoinChar 3=Options 4=Close
                    int action;
                    if (gs == 5) {                 // ingame
                        const int map[5] = { 0, 1, 2, 3, 4 };
                        action = map[i];
                    } else if (gs == 4) {          // charselect
                        const int map[4] = { 0, 1, 3, 4 };
                        action = map[i];
                    } else {                       // login / loading
                        const int map[3] = { 0, 3, 4 };
                        action = map[i];
                    }

                    switch (action)
                    {
                    case 0:  // Exit / Salir del juego
                    {
                        // DESVIACION (DLL Reconnect.cpp MenuExitGame, 0x005144DC):
                        // salir mientras reconecta cierra el cliente; si no, el
                        // cierre que sigue es voluntario y no reconecta.
                        if (gReconnect.ExitIfActive()) return;
                        gReconnect.MarkIntentional();
                        // IDA 00514310 L605-825: el packet F1/02/00 SOLO se manda
                        // cuando estamos in-game (gs==5). En login/char-select
                        // (gs==2/4) la rama de L823-825 solo cierra el socket y
                        // arranca el countdown — no envía nada al server.
                        if (SceneFlag == 5) {
                            SaveOptionsToServer97k();       // IDA L610: sub_50F7A0()
                            SaveMacro("Data\\Macro.txt");  // IDA L611
                            BYTE pkt[8] = { 0xC1, 0x05, 0xF1, 0x02, 0x00, 0x00, 0x00, 0x00 };
                            gNetwork.Send(pkt, 5);
                        }
                        if (Platform::GetSocket().IsOpen(SocketClientSocket)) {
                            Platform::GetSocket().Close((SOCKET)SocketClientSocket);
                            SocketClientSocket = static_cast<SOCKET>(Platform::InvalidSocket);
                        }
                        ExitGameTriggerFlag = 1;
                        ExitGameCountdown = 50;   // 50 ticks = 5 s at 10 FPS refresh
                    }
                    break;

                    // ── case 1/2: el menú-índice NO coincide con el sub-byte F1/02 ──
                    // Protocolo F1/02: sub=0 Exit, sub=1 JoinChar, sub=2 JoinSrv.
                    // Layout del menú según g_GameState:
                    //   gs=2 login    : { Options, Close }
                    //                   case1=Options  case2=Close
                    //   gs=4 cs       : { Exit, JoinSrv, Options, Close }
                    //                   case1=JoinSrv  case2=Options  case3=Close
                    //   gs=5 ingame   : { Exit, JoinSrv, JoinChar, Options, Close }
                    //                   case1=JoinSrv  case2=JoinChar case3=Options
                    //
                    // MuEmu NO hace echo de F1/02 (server cierra el socket o ignora),
                    // por lo que la transición de escena se hace localmente acá
                    // emulando lo que ReceiveLogOut@0x004247D0 haría con la respuesta.
                    case 1:
                    {
                        if (SceneFlag == 4 || SceneFlag == 5) {
                            // IDA 00514310 L843-1074 (menu "seleccionar servidor"):
                            // con la Chaos Machine abierta avisa GlobalText[592];
                            // si no, LogOut = 1 y manda F1/02/02 y cierra el menu.
                            // NO hay transicion local: el server hace la cuenta
                            // regresiva (avisos de 5 s) y contesta F1/02/02, y es
                            // ReceiveLogOut (Recv_LogOut sub 2) quien libera el
                            // mundo, cierra el socket y vuelve al login.
                            if (SceneFlag == 5)                      // IDA L1070: sub_50F7A0()
                                SaveOptionsToServer97k();
                                SaveMacro("Data\\Macro.txt");  // IDA L1071
                            if (ChaosMixOpened != 0) {                    // ChaosMixOpened
                                UIChatLogWindow_AddText("", GlobalText[592], 2);
                            } else {
                                gReconnect.MarkIntentional();
                                BYTE pkt[5] = { 0xC1, 0x05, 0xF1, 0x02, 0x02 };
                                gNetwork.Send(pkt, 5);
                            }
                        } else if (SceneFlag == 2) {
                            // Login: case 1 = Options
                            InGameUiStateNext = 0x96;
                        }
                    }
                    break;

                    case 2:
                    {
                        if (SceneFlag == 5) {
                            // JoinChar — volver a char-select.
                            //
                            // El server tarda ~5 s en procesar el F1/02/01 (tick async); mientras tanto
                            // Connected sigue OBJECT_ONLINE y CGCharacterListRecv hace early-return, asi
                            // que NO se manda F3/00 en el mismo tick.
                            //
                            // Flujo:
                            //   1. Cliente manda F1/02/01 (C3-wrapped)
                            //   2. ESPERAMOS sin transition local
                            //   3. Server tick procesa CloseCount=1 →
                            //      CharacterGameClose → Connected=OBJECT_LOGGED
                            //      → manda F1/02/01 ack
                            //   4. Cliente recibe F1/02 ack → Recv_LogOut runs:
                            //      transitions state=4 + manda F3/00 (ahora
                            //      server YA está OBJECT_LOGGED → procesa OK)
                            //   5. Server GDCharacterListSend → DataServer →
                            //      F3/00 char-list fresca
                            //   6. Cliente Recv_CharList puebla slots 0-4
                            SaveOptionsToServer97k();       // IDA L1080: sub_50F7A0()
                            SaveMacro("Data\\Macro.txt");  // IDA L1081
                            gReconnect.MarkIntentional();
                            BYTE pkt[5] = { 0xC1, 0x05, 0xF1, 0x02, 0x01 };
                            gNetwork.Send(pkt, 5);
                            // NO transición local. NO F3/00 send. Dejamos
                            // que Recv_LogOut maneje todo cuando llegue el ack.
                        } else if (SceneFlag == 4) {
                            // Char-select: case 2 = Options
                            InGameUiStateNext = 0x96;
                        } else {
                            // Login: case 2 = Close
                            InGameUiStateNext = 0;
                        }
                    }
                    break;

                    case 3:  // Opciones → abre submenú 0x96
                        InGameUiStateNext = 0x96;
                        break;

                    case 4:  // Cancelar → cerrar menú
                        InGameUiStateNext = 0;
                        break;
                    }
                    goto tail;
                }
            }
        }
        // No click on a button — stay in state 0x6e
        return;
    }

    // ── 114 — confirmar BORRAR PERSONAJE (char-select) ─────────────────────
    // Lo abre Game_EnterWorldTick (IDA 0x521D80 L479-483) para personajes de
    // nivel < 40, con InputText[0] capturando el codigo personal.
    // IDA UI_InGameMenu L1383: el 114 comparte el gate de 126/152 (LABEL_494),
    // Si = [323,363) -> sub_513C10; No = [373,413) o Esc -> L2183.
    case 0x72:
    {
        const bool yes = mouseX >= 323 && mouseX < 363 &&
                         mouseY >= 98 && mouseY < 119 && IsClickPushed();
        const bool no  = escHit ||
                         (mouseX >= 373 && mouseX < 413 &&
                          mouseY >= 98 && mouseY < 119 && IsClickPushed());
        if (!yes && !no) return;
        MouseLButtonPush = 0;

        if (yes) {
            // IDA: sub_513C10 (0x00513C10).  PMSG_CHARACTER_DELETE_RECV =
            // [C1][54][F3][02][name:40][PersonalCode:10] (0.97.40); el nombre
            // sale del personaje elegido, rellenado con ceros.
            const int hero = (int)SelectedHero;          // SelectedHero
            SelectedHero = (DWORD)-1;
            DeleteCharSlotIdx = (DWORD)hero;                  // 0x005615E0
            CurrentProtocolState = 56;                           // CurrentProtocolState
            const int NAME = (int)NetText::CharacterNameSize;
            BYTE pkt[4 + NetText::CharacterNameSize + 10];
            memset(pkt, 0, sizeof(pkt));
            pkt[0] = 0xC1;
            pkt[1] = (BYTE)sizeof(pkt);
            pkt[2] = 0xF3;
            pkt[3] = 0x02;
            if (hero >= 0 && CharactersClient) {
                const char* name = EntityName::Get(CharactersClient + hero * CHARACTER_STRIDE);
                NetText::ToServer(pkt + 4, NAME, name);
            }
            NetText::ToServer(pkt + 4 + NAME, 10, (const char*)InputTextBuffers);   // InputText[0]
            gNetwork.Send(pkt, sizeof(pkt));
        }
        // Las dos ramas terminan igual (sub_513C10 LABEL_32 / L2183-2187).
        LoginSubState = 0x18;
        LoginNextSubState = 0x15;
        PlayBuffer(0x1b, 0, 0);                        // PlayBuffer(27)
        if (yes) {
            ClearInput(1);
            InputEnable = 0;                            // InputEnable
        }
        goto tail;
    }

    // ── Zen input dialog (ErrorMessage 116) — baúl / trade ─────────────────
    // Per IDA 0x514310 L1400-1406: para ErrorMessage==116 el rect del botón OK
    // NO cuenta — la única confirmación es Enter (EnterKeyPressedFlag). Y L1420-1432:
    // El original limita a 50.000.000; el límite compatible con el server es 2.000.000.000.
    //
    // StorageGoldFlag (StorageGoldFlag) lo setea quien abrió el diálogo:
    //   0 = guardar zen en el baúl     (sub_4EB5D0 case 0)
    //   1 = sacar zen del baúl         (sub_4EB5D0 case 1)
    //   2 = poner zen en el trade      (sub_4EB7F0)
    // Warehouse: C1:81 [type][money:4]. Trade: C1:3A [padding][money:4].
    case 0x74:
    {
        bool enterHit = (EnterKeyPressedFlag != '\0');
        if (!enterHit) return;          // el cartel persiste hasta Enter
        EnterKeyPressedFlag = '\0';            // consumimos Enter

        const int gold = InputGold; // Validado por WndProc antes de la conversión.
        // IDA: UI_InGameMenu (0x00514310).
        // DESVIACION (fix del DLL, Patchs.cpp 0x00515BF3/0x00515BFB/0x0051667C): máximo del server y errores en el cartel activo.
        const bool invalidGold = gold < 0 || gold > 2000000000;
        const bool insufficientTradeGold = !invalidGold && StorageGoldFlag == 2 &&
            (unsigned long long)gold > (unsigned long long)TradeMyGold +
                *(DWORD*)((BYTE*)CharacterMachine + 1352);
        if (invalidGold || insufficientTradeGold) {
            InGameUiState = invalidGold ? 118 : 117;
            InGameUiStateNext = 0;
            ClearInput(0);
            Input_SetLimit(0, (int)NetText::ChatMessageSize - 1, 42);   // InputTextMax[0]
            InputNumber = 2;           // InputNumber
            GoldInputEnable = 0;           // GoldInputEnable
            InputEnable = 0;           // InputEnable
            MoveDebounceCounter = 0;           // MouseUpdateTime
            MouseUpdateTimeMax = 6;           // MouseUpdateTimeMax
            InputGold = 0;
            PlayBuffer(0x19, 0, 0);
            return; // Conservar el cartel activo; tail lo reemplazaría por el estado pendiente.
        }

        if (StorageGoldFlag == 2) {
            // IDA: UI_InGameMenu 0x515D64 — cambiar la oferta cancela la
            // confirmación local mediante el mismo C3(C1:04:3C:00) que usa
            // el binario antes de enviar el nuevo importe.
            if (m_bMyConfirm != 0) {
                const BYTE resetConfirm[4] = { 0xC1, 0x04, 0x3C, 0x00 };
                m_bMyConfirm = 0;
                gNetwork.Send(resetConfirm, sizeof(resetConfirm));
            }

            // IDA: UI_InGameMenu 0x51628F/0x5162A2 — el ACK 0x3A no trae el
            // importe: confirma este temporal. Si ya había Zen local, activa
            // durante 150 ticks el indicador rojo de oferta modificada.
            if (TradeMyGold != 0)
                TradeMyWait = 150;
            m_nTempMyTradeGold = (DWORD)gold; // IDA: m_nTempMyTradeGold

            // IDA: UI_InGameMenu 0x5162A2 — C1:08:3A:00:<DWORD LE>.
            // El DWORD empieza en +4 por el relleno de PBMSG_HEAD antes de
            // PMSG_TRADE_MONEY_RECV::money; Protocol.cpp de MuEmu despacha 0x3A.
            BYTE pkt[8] = { 0xC1, 0x08, 0x3A, 0, 0, 0, 0, 0 };
            memcpy(pkt + 4, &gold, sizeof(DWORD));
            gNetwork.SendC1(pkt, sizeof(pkt));
        } else if (gold > 0) {
            Net_SendWarehouseMoney((BYTE)(StorageGoldFlag & 1), (DWORD)gold);
        }

        ClearInput(0);
        Input_SetLimit(0, (int)NetText::ChatMessageSize - 1, 42);
        InputNumber = 2;
        GoldInputEnable = 0;               // GoldInputEnable = 0
        InputEnable = 0;               // InputEnable = 0
        InputGold = 0;               // InputGold = 0
        goto tail;
    }

    // (Aca habia un `case 0x75` que mandaba un F3/10 inventado.  En IDA el 117
    //  es el aviso "no alcanza el zen" que abre el 116 y no tiene case propio:
    //  cae al default y se cierra con OK o Enter.)

    // Guild invitation (ProtocolCore 0x50 -> ErrorMessage 119). The source
    // client emits PMSG_GUILD_RESULT_RECV C1:51 with the original inviter key.
    // Button geometry is the standard two-button dialog: left=yes, right=no.
    case 0x77:
    {
        const bool yes = mouseX >= 234 && mouseX < 304 &&
                         mouseY >= 98 && mouseY < 119 && IsClickPushed();
        const bool no  = mouseX >= 334 && mouseX < 404 &&
                         mouseY >= 98 && mouseY < 119 && IsClickPushed();
        if (!yes && !no)
            return;

        // IDA: el diálogo modal consume el ciclo completo del click; de otro
        // modo el estado sostenido llega a MoveHero en el mismo frame.
        MouseLButtonPush = 0;
        MouseLButton = 0;
        MouseLButtonPop = 0;
        const WORD key = (WORD)GuildInviteKey;
        // 0x51 pide Encrypt=0 (C1 plano). Acá el chain-XOR sí importa: el
        // paquete tiene payload, y el server lo descifra con XorData.
        BYTE pkt[6] = { 0xC1, 0x06, 0x51, (BYTE)(yes ? 1 : 0),
                        (BYTE)(key >> 8), (BYTE)key };
        gNetwork.SendC1(pkt, sizeof(pkt));
        goto tail;
    }

    // ── 121 — responder una solicitud de Trade ────────────────────────────
    case 0x79:
    {
        // IDA: ProtocolCore 0x43B32D abre ErrorMessage 121 y RenderErrorMessage
        // 0x51C940 usa TradePartnerName para el texto visible. MuEmu conserva el
        // diálogo original y extiende la respuesta C1:37 con nombre/nivel/guild.
        const bool yes = mouseX >= 234 && mouseX < 304 &&
                         mouseY >= 98 && mouseY < 119 && IsClickPushed();
        const bool no  = mouseX >= 334 && mouseX < 404 &&
                         mouseY >= 98 && mouseY < 119 && IsClickPushed();
        if (!yes && !no)
            return;

        // IDA: el click del modal Trade se consume completo antes de MoveHero.
        MouseLButtonPush = 0;
        MouseLButton = 0;
        MouseLButtonPop = 0;
        // PMSG_TRADE_RESPONSE_RECV de MuEmu usa C1 plano y conserva los
        // campos de identidad desde +4; el binario original ya los guarda en
        // TradePartnerName al recibir 0x36.
        // PMSG_TRADE_RESPONSE_RECV (0.97.40): response, name[40], level, GuildNumber.
        BYTE pkt[12 + NetText::CharacterNameSize] = { 0xC1, (BYTE)(12 + NetText::CharacterNameSize), 0x37, (BYTE)(yes ? 1 : 0) };
        NetText::ToServer(pkt + 4, NetText::CharacterNameSize, TradePartnerName);
        gNetwork.SendC1(pkt, sizeof(pkt));
        goto tail;
    }

    // ── 126 — confirmar salida/expulsión/disolución de Guild ──────────────
    // IDA `UI_InGameMenu` L3343 `case 126:` arma y envía el paquete de expulsión,
    // y NUNCA toca InputText[1].  Limpiar el input es la rama de CANCELAR
    // (`case 126: case 152:` del segundo switch, L2706), que está más abajo.
    //
    // PMSG_GUILD_DELETE_RECV (MuEmu Guild.h:205):
    //     [C1][0x35][0x53][name:40][PersonalCode:10]      sizeof = 53 (0.97.40)
    // `name` sale de la tabla de miembros `byte_7E91790`, indexada
    // por `dword_5615E4` (lo fija el click de `sub_40F320`). Para un miembro
    // normal esa fila sólo puede ser la propia; para el Master puede ser la de
    // otro miembro o la propia. El servidor decide si corresponde expulsar,
    // abandonar o disolver. `PersonalCode` es el valor de InputText[0].
    //
    // HackPacketCheck índice 83 → Encrypt = 0 ⇒ frame C1 + chain-XOR, SIN serial.
    // El original hace el XOR en dos pasadas porque appendea el PersonalCode
    // después; como la cadena es secuencial y los rangos son disjuntos y
    // contiguos, una sola pasada da el mismo resultado.
    case 0x7e:
    {
        // Gate de botones.  IDA L2142-2168: para ErrorMessage 126 y 152 los dos
        // botones NO están en el rect estándar (234/334) sino corridos:
        //   Sí  → x ∈ [323, 363), y ∈ [98, 119)
        //   No  → x ∈ [373, 413), y ∈ [98, 119)
        // Sin este gate el `case` corría en CADA frame mientras el cartel
        // estuviera abierto → spam del paquete 0x53 → desconexión.
        const bool yes = mouseX >= 323 && mouseX < 363 &&
                         mouseY >= 98 && mouseY < 119 && IsClickPushed();
        if (!yes) {
            // El "No" lo atiende el SEGUNDO switch (su gate es el rect
            // x ∈ [373, 413), igual al botón derecho renderizado); ahí el
            // `case 0x7e` limpia el input y cae al `tail` (dismiss).  Salimos
            // con `break` para que ese switch lo vea.  Sin click en ninguno de
            // los dos, `return`: el cartel persiste.
            const bool no = mouseX >= 373 && mouseX < 413 &&
                            mouseY >= 98 && mouseY < 119 && IsClickPushed();
            if (no) break;
            return;
        }
        // IDA: la rama de aceptación consume MouseLButtonPush antes de
        // construir C1:53; consumimos también los latches del tick para que
        // el mismo click modal no llegue al movimiento del mundo.
        MouseLButtonPush = 0;
        MouseLButton = 0;
        MouseLButtonPop = 0;

        int memberIdx = dword_5615E4;
        if (memberIdx < 0 || memberIdx >= kGuildMemberRecordCount) goto tail;

        const int NAME = (int)NetText::CharacterNameSize;
        BYTE pkt[3 + NetText::CharacterNameSize + 10];
        memset(pkt, 0, sizeof(pkt));
        pkt[0] = 0xC1;
        pkt[1] = (BYTE)sizeof(pkt);
        pkt[2] = 0x53;
        NetText::ToServer(pkt + 3, NAME, &byte_7E91790[kGuildMemberRecordSize * memberIdx]);
        NetText::ToServer(pkt + 3 + NAME, 10, (const char*)InputTextBuffers);
        gNetwork.SendC1(pkt, (int)sizeof(pkt));
        goto tail;
    }

    // IDA UI_InGameMenu (0x514310) L3857-3963: carteles 139 (CreateOkMessageBox),
    // 140, 141 (CreateDialogInterface, con paginas) y 154.  No cerrarlos con un
    // `goto tail` incondicional: `tail` hace ErrorMessage = NextErrorMessage y el
    // cartel se cerraria en el primer frame.
    case 0x8b:
    case 0x8c:
    case 0x8d:
    case 0x9a:
    {
        // Hover de los dos botones de DialogButtonRects (5 ints: estado, x, y, w, h).
        int  clicked = -1;
        bool push    = (MouseLButtonPush != 0);
        int* entry   = (int*)&DialogButtonRects[0];
        for (int i = 0; i < 2; ++i, entry += 5) {
            if (entry[0] < 1) continue;
            if (entry[1] + 213 > mouseX || entry[2] + 60 > mouseY
                || mouseX > entry[1] + entry[3] + 213
                || mouseY > entry[4] + entry[2] + 60) {
                entry[0] = 1;
            } else {
                entry[0] = 2;
                if (push) {
                    push = false;
                    clicked = i;
                    MouseLButton = 0;                    // MouseLButton
                }
            }
        }
        MouseLButtonPush = push ? 1 : 0;                     // MouseLButtonPush

        if (state == 0x8d) {
            int page = -1;
            if (mouseX >= 249 && mouseY >= 202 && mouseX <= 264 && mouseY <= 222 && MouseLButtonPush) {
                page = (int)(signed char)(BYTE)DialogPageNum - 1;
                if (page <= 0) page = 0;
            } else if (mouseX >= 377 && mouseY >= 202 && mouseX <= 392 && mouseY <= 222 && MouseLButtonPush) {
                page = (int)(signed char)(BYTE)DialogPageNum + 1;
                if (page >= (int)(BYTE)DialogPageMax) page = (BYTE)DialogPageMax;
            }
            if (page >= 0) {
                // Una pulsación cambia una página, aunque haya varios renders por tick.
                MouseLButtonPush = 0;
                MouseLButton = 0;
                DialogPageNum = (DWORD)page;
                const char* src = (const char*)
                    ((uintptr_t)&GlobalText[0][0] + 300 * (DialogTextId + page));
                g_iNumLineMessageBoxCustom = SeparateTextIntoLines(
                    src, &MessageBoxCustomBuf[0], 7, 38);
            }
        }

        if (EnterKeyPressedFlag) {
            EnterKeyPressedFlag = '\0';                         // Enter cierra
        } else if (clicked < 0) {
            return;                                      // persiste
        }
        MouseUpdateTimeMax = 6;                                // MouseUpdateTimeMax
        InGameUiState = InGameUiStateNext;                     // ErrorMessage = NextErrorMessage
        InGameUiStateNext = 0;
        MoveDebounceCounter = 0;                                // MouseUpdateTime
        PlayBuffer(0x19, 0, 0);
        return;
    }

    // ── State 142 (0x8e) — NPC multi-answer dialog ──────────────────────
    // Per IDA L3891-3936. NPC shows up to N answer lines at fixed Y positions.
    // Click on answer N → look up DialogScript.LinkForAnswer[N] →
    //   if < 0: pop NextErrorMessage as new ErrorMessage (close dialog)
    //   if >= 0: invoke sub_51D840(link) to advance dialog tree.
    //
    // Layout (per 97k IDA / render companion):
    //   v350 = 18 * (7 - g_iNumAnswer - g_iNumLineMessageBoxCustom) / 2 + 66;
    //   v351 = v350 + 18 * g_iNumLineMessageBoxCustom;
    //   answer_idx = (mouseY - v351) / 18 if mouseY in [v351..v351+18*g_iNumAnswer)
    //   AND |556 - mouseX| <= 106 AND clicked.
    case 0x8e:
    {
        if (!IsClickPushed()) goto tail;
        int numAnswer = g_iNumAnswer;
        int numLines  = g_iNumLineMessageBoxCustom;
        int v350 = 18 * (7 - numAnswer - numLines) / 2 + 66;
        int v351 = v350 + 18 * numLines;
        if (mouseY < v351) goto tail;
        int v352 = mouseY - v351;
        int absDx = mouseX - Ui::QuestAnswerCenter(gWindow.GetRightShift());
        if (absDx < 0) absDx = -absDx;
        if (v352 < 18 * numAnswer && absDx <= 106) {
            int v353 = v352 / 18;
            if (v353 >= 0) {
                if (numAnswer <= 1) numAnswer = 1;   // IDA L3910-3912
                if (v353 < numAnswer) {
                    MouseLButtonPush = 0;
                    MoveDebounceCounter = 0;
                    MouseUpdateTimeMax = 6;
                    PlayBuffer(25, 0, 0);   // IDA L3917: un solo sonido, el 25

                    // IDA L3918-3931:
                    //   v355 = v353 + (g_iCurrentDialogScript << 8);
                    //   if (g_DialogScript[0].m_iLinkForAnswer[v355] < 0) { cerrar }
                    //   else { sub_51D840(m_iLinkForAnswer[v355]); }
                    // `<< 8` son 256 ints = 0x400 bytes = el stride de entrada,
                    // o sea `g_DialogScript[curScript].m_iLinkForAnswer[v353]`.
                    int cur  = g_iCurrentDialogScript;
                    int link = -1;
                    if (cur >= 0 && cur < DIALOG_SCRIPT_COUNT && v353 < 10)
                        link = g_DialogScript[cur].m_iLinkForAnswer[v353];

                    if (link < 0) {
                        int prev = (int)InGameUiStateNext;      // NextErrorMessage
                        InGameUiStateNext = 0;
                        InGameUiState = (DWORD)prev;        // ErrorMessage
                    } else {
                        InGameUiState = InGameUiStateNext;
                        InGameUiStateNext = 0;
                        ItemList_Select(link);
                    }
                }
            }
        }
        goto tail;
    }

    // ── Chaos Machine: selector de tipo local (ErrorMessage 143 / 0x8f) ──
    //
    // IDA UI.cpp 0x00514310, tail exclusivo de ErrorMessage==143:
    // dos botones de 150x35, en Y=180 y Y=265.  El click NO emite ningún
    // paquete ni decide una receta; sólo guarda la categoría elegida en
    // ChaosMixCategory (0=general, 1=arma chaos) y cierra el modal.  La receta
    // efectiva se sigue derivando de la Chaos Box en Inventory_DropDispatch.
    case 0x8f:
    {
        if (!IsClickPushed()) return;

        int choice = -1;
        if (mouseX >= 245 && mouseX <= 395) {
            if (mouseY >= 180 && mouseY <= 215) choice = 0;
            else if (mouseY >= 265 && mouseY <= 300) choice = 1;
        }
        if (choice < 0) return; // el modal no se cierra al click exterior

        MouseLButtonPush = 0;
        ChaosMixCategory = (DWORD)choice;
        InGameUiState = InGameUiStateNext;
        InGameUiStateNext = 0;
        MoveDebounceCounter = 0;
        MouseUpdateTimeMax = 6;
        PlayBuffer(0x19, 0, 0);
        return;
    }

    // ── Options submenu (0x96) ────────────────────────────────────────────
    // IDA 0x00514310 case 150: 4 botones (volver, ataque automático, susurros,
    // cerrar).  DESVIACION (DLL OptionsMenu, hook 0x00515954): lo atiende el menú
    // expandido; un click fuera de él se descarta, como hacía el DLL.
    case 0x96:
        if (!gOptionsMenu.UpdateMouse()) {
            MouseLButton = 0;   // MouseLButton
            MouseLButtonPush = 0;   // MouseLButtonPush
            MoveDebounceCounter = 0;   // MouseUpdateTime
            MouseUpdateTimeMax = 6;   // MouseUpdateTimeMax
        }
        return;

    // ── Yes/No checkbox (sell/drop confirm) — ErrorMessage 151 ─────────────
    // ErrorMessage 151 es un cartel Yes/No. Port IDA UI_InGameMenu L1798-1856:
    // hit-test de los 2 botones (DialogButtonRects, stride 5 ints [id][x][y][w][h];
    // Yes=btn0 id1, No=btn1 id3, render en +213/+100) y seteo de
    // MultiSelectResultA = 1 (Yes) / 2 (No), que el drop-dispatcher
    // (Inventory_DropDispatch) consume para enviar/cancelar el sell.
    case 0x97:
    {
        int clickResult[2] = { -1, -1 };
        int* rect = (int*)&DialogButtonRects;     // &id del botón 0
        for (int bi = 0; bi < 2; ++bi) {
            int id = bi * 2 + 1;             // 1 (Yes), 3 (No)
            rect[0] = id;
            int bx = rect[1], by = rect[2], bw = rect[3], bh = rect[4];
            if (bx + 213 <= mouseX && by + 100 <= mouseY &&
                mouseX <= bx + bw + 213 && mouseY <= by + bh + 100) {
                if (IsClickPushed()) clickResult[bi] = bi;
                rect[0] = id + 1;            // highlight (hover bitmap)
            }
            rect += 5;
        }
        MouseLButtonPush = 0;                    // consume MouseLButtonPush

        if (clickResult[0] == 0 || clickResult[1] == 1) {
            MultiSelectResultA = (clickResult[1] == 1) ? (char)2 : (char)1;  // No=2, Yes=1
            InGameUiState = InGameUiStateNext;     // ErrorMessage = NextErrorMessage
            InGameUiStateNext = 0;
            PlayBuffer(0x19, 0, 0);        // PlayBuffer(25)
        }
        return;
    }

    // ── Clear input buffers ───────────────────────────────────────────────
    // Party invitation (ErrorMessage 120).  UI_InGameMenu @ 00514310
    // sends C3(C1:06:41:01:key) for the primary button and the plain
    // C1:06:41:00:key form when Escape/secondary cancel is used.
    case 120:
    {
        const bool accept = mouseX >= 234 && mouseX < 304 &&
                            mouseY >= 98  && mouseY < 119 && IsClickPushed();
        const bool reject = escHit ||
                            (mouseX >= 334 && mouseX < 404 &&
                             mouseY >= 98  && mouseY < 119 && IsClickPushed());
        if (!accept && !reject) return;

        const WORD partyKey = (WORD)PartyInviteKey;
        BYTE pkt[6] = { 0xC1, 0x06, 0x41, (BYTE)(accept ? 1 : 0),
                        (BYTE)(partyKey >> 8), (BYTE)partyKey };
        // El 0x41 pide Encrypt=1 (HackPacketCheck.txt indice 65): aceptar y rechazar
        // van por C3 (gNetwork.Send).  Un C1 crudo hace que el server responda
        // "Packet encryption error" y cierre la conexion.
        //
        //   struct PMSG_PARTY_REQUEST_RESULT_RECV {   // Party.h:19
        //       PBMSG_HEAD header;   // C1 : 6 : 0x41
        //       BYTE result;         // +3
        //       BYTE index[2];       // +4, +5  (index[0] = byte ALTO)
        //   };
        gNetwork.Send(pkt, sizeof(pkt));

        MouseLButtonPush = 0;
        InGameUiState = InGameUiStateNext;
        InGameUiStateNext = 0;
        PlayBuffer(0x19, 0, 0);
        return;
    }

    // Guild War declaration (ErrorMessage 128).  IDA sends exactly
    // C1:04:61:01 or C1:04:61:00 and then clears the local pending-war state.
    // MuEmu receives this as PMSG_GUILD_WAR_REQUEST_RESULT_RECV; its packet
    // policy marks opcode 0x61 as Encrypt=0, so this must stay on the C1 path.
    case 128:
    {
        const bool accept = mouseX >= 234 && mouseX < 304 &&
                            mouseY >= 98  && mouseY < 119 && IsClickPushed();
        const bool reject = escHit ||
                            (mouseX >= 334 && mouseX < 404 &&
                             mouseY >= 98  && mouseY < 119 && IsClickPushed());
        if (!accept && !reject) return;

        const BYTE pkt[4] = { 0xC1, 0x04, 0x61, (BYTE)(accept ? 1 : 0) };
        gNetwork.SendC1(pkt, sizeof(pkt));
        GuildWar_ResetClientState();

        MouseLButtonPush = 0;
        MouseLButton = 0;
        MouseLButtonPop = 0;
        goto tail;
    }

    // ── 152 — codigo personal del candado del baul ──────────────────────────
    // IDA UI_InGameMenu L3582-3784: Si = [323,363) -> PMSG_WAREHOUSE_PASSWORD_RECV
    // [C1][16][83][type=1][WORD password][PersonalCode:10] (MuEmu Warehouse.h:19)
    // con password = atoi(PinBytesPart0Bits); despues limpia InputText[0].
    // No = [373,413) o Esc -> solo limpia el input (L2706).
    case 0x98:
    {
        const bool yes = mouseX >= 323 && mouseX < 363 &&
                         mouseY >= 98 && mouseY < 119 && IsClickPushed();
        const bool no  = escHit ||
                         (mouseX >= 373 && mouseX < 413 &&
                          mouseY >= 98 && mouseY < 119 && IsClickPushed());
        if (!yes && !no) return;
        MouseLButtonPush = 0;
        MouseLButton = 0;
        MouseLButtonPop = 0;
        if (yes) {
            char pinText[11];
            memcpy(pinText, (const char*)&PinBytesPart0Bits, 10);   // 0x07EA9814
            pinText[10] = '\0';
            const WORD pin = (WORD)atoi(pinText);
            BYTE pkt[16];
            memset(pkt, 0, sizeof(pkt));
            pkt[0] = 0xC1;
            pkt[1] = 16;
            pkt[2] = 0x83;
            pkt[3] = 1;
            memcpy(pkt + 4, &pin, 2);
            NetText::ToServer(pkt + 6, 10, (const char*)InputTextBuffers);    // InputText[0]
            gNetwork.SendC1(pkt, sizeof(pkt));
        }
        memset(InputTextBuffers, 0, 10);                           // InputText[0][0..9]
        *(DWORD*)InputTextLengths = 0;                             // InputLength[0]
        goto tail;
    }

    // Confirmacion Si/No de ShowCheckBox (usar fruta / renombrar mascota).
    // IDA 0x514310 L1798-1824 (hit-test) + L1862-2135 (accion).
    //
    // Lo abre `Inventory_ClickHandler` con ShowCheckBox(1, 376, 153) al hacer click
    // derecho sobre el item 431 (Fruit) con Level >= 10.
    case 0x99:
    {
        // Los descriptores de los botones viven en DialogButtonRects: 2 entradas de
        // 5 ints ([0]=bitmapId [1]=x [2]=y [3]=w [4]=h) que ShowCheckBox llena
        // con Si=(21,90,70,21) id 1 y No=(120,90,70,21) id 3.  El hit-test los
        // desplaza a (x+213, y+100).
        int clickResult[2] = { -1, -1 };
        int* rect = (int*)&DialogButtonRects;
        for (int bi = 0; bi < 2; ++bi) {
            int id = bi * 2 + 1;             // 1 (Si), 3 (No)
            rect[0] = id;
            int bx = rect[1], by = rect[2], bw = rect[3], bh = rect[4];
            if (bx + 213 <= mouseX && by + 100 <= mouseY &&
                mouseX <= bx + bw + 213 && mouseY <= by + bh + 100) {
                if (IsClickPushed()) clickResult[bi] = bi;
                rect[0] = id + 1;            // bitmap "pressed"
            }
            rect += 5;
        }
        MouseLButtonPush = 0;                    // consume MouseLButtonPush

        if (clickResult[0] == 0) {
            // ── SI: usar el item ────────────────────────────────────────────
            const BYTE slot = DAT_07ea5249_byte;
            if (WarehouseOpened != 0 || TradeOpened != 0) {
                // Baul o trade abiertos: no se puede usar.
                UIChatLogWindow_AddText("", GlobalText[474], 2);
            } else if ((int)EnableUse <= 0) {
                EnableUse = 10;
                // PMSG_ITEM_USE_RECV: [C1][05][26][SourceSlot][TargetSlot].
                // El slot de inventario va +12 (los 12 wear slots van primero).
                BYTE pkt[5];
                pkt[0] = 0xC1;
                pkt[1] = 5;
                pkt[2] = 0x26;
                pkt[3] = (BYTE)(slot + 12);
                pkt[4] = 0;
                gNetwork.Send(pkt, 5);

                // Sonido por tipo de item, igual que el resto de los usos.
                short t = ((short*)(uintptr_t)&OffsetInventoryItems[0])[34 * slot];
                if (t == 448)                  PlayBuffer(33, 0, 0);
                else if (t >= 449 && t <= 457) PlayBuffer(32, 0, 0);
            }
            goto tail;                       // IDA cae a LABEL_488: cierra + sonido 25
        }
        if (clickResult[1] == 1) {
            goto tail;                       // NO: cierra + sonido 25
        }
        return;                              // sin click: el cartel PERSISTE
    }

    default:
        // Los estados no manejados (incluidos los códigos de ErrorMessage del login
        // — 0x16 wrong-pass, 0x65 sin-pass, etc., que comparten el global
        // InGameUiState) NO deben caer al `tail` cada frame: el `tail` hace
        // `InGameUiState = InGameUiStateNext` (dismissea el cartel) + PlayBuffer(25).  El
        // dismiss pasa SOLO con el click en el botón OK, que RenderErrorMessage
        // dibuja en (284,98)-(354,119), o con Enter.  Sin eso el cartel persiste,
        // fiel al original.
        {
            // OK vía click en el botón O tecla Enter (EnterKeyPressedFlag). El Enter se
            // consume acá para que el login-trigger de Game_SceneUpdate no lo
            // tome como reintento (fiel al IDA 0x514310 L1391).
            bool enterHit = (EnterKeyPressedFlag != '\0');
            bool okClick = (mouseX >= 284 && mouseX < 354 &&
                            mouseY >= 98 && mouseY < 119 && IsClickPushed());

            // El rect fijo de arriba sirve para los carteles del login, pero los que
            // arma `CreateOkMessageBox` (139) y compania traen su propio descriptor de
            // boton en DialogButtonRects (5 ints por entrada: bitmapId-240, x, y, w, h) y
            // `RenderErrorMessage` los dibuja en (x + StatsPanelXOffset, y + 60.0f)
            // = (x+213, y+60). Para el 139 el descriptor es {1, 71, 140, 70, 21}: el OK
            // cae en (284..354, 200..221).
            //
            // Se aceptan los dos rects: el original usa el descriptor, pero el rect fijo
            // cubre los estados del login que hoy dependen de el.
            if (!okClick && IsClickPushed()) {
                const int* desc = (const int*)&DialogButtonRects[0];
                for (int b = 0; b < 2 && !okClick; ++b, desc += 5) {
                    if (desc[0] <= 0) continue;          // entrada vacia
                    const int bx = desc[1] + (int)StatsPanelXOffset;
                    const int by = desc[2] + (int)60.0f;
                    if (mouseX >= bx && mouseX < bx + desc[3] &&
                        mouseY >= by && mouseY < by + desc[4])
                        okClick = true;
                }
            }

            if (okClick || enterHit) {
                MouseLButtonPush = 0;     // consume click
                EnterKeyPressedFlag = '\0';  // consume Enter
                // IDA L1786 `case 144`: igual que el default, mas sub_4E9250(6)
                // (re-baraja el teclado del segundo password, modo 6).
                if (state == 0x90)
                    SecondPassword_Shuffle(6);
                goto tail;            // dismiss: shift ErrorMessage + PlayBuffer(25)
            }
        }
        return;
    }

    // ── Second outer switch: close-button hit test at X=0x175 ────────────
    // This runs after the main switch for some states that also have a
    // close button overlay. Requires click — not hover.
    if (mouseX >= 0x175 && mouseX <= 0x185 && IsClickPushed())
    {
        MouseLButtonPush = 0;
        switch (state)
        {
        // (Los cases 0x72/0x77/0x79 que habia aca no se alcanzaban: el primer
        //  switch los resuelve y sale por `tail`.  Ademas mandaban paquetes que
        //  no son los del binario: 0x36 para el 119 y 0x30 para el 121.)

        case 0x7e:
            memset(InputTextBuffers, 0, 0x100);
            *(DWORD*)InputTextLengths = 0;
            InventoryItemSelectState  = 0;
            // IDA consume MouseLButtonPush al cancelar. Estos dos latches son
            // el equivalente del pump reconstruido y evitan propagar el click
            // del modal al movimiento en el mismo frame.
            MouseLButton = 0;
            MouseLButtonPop = 0;
            break;

        default:
            break;
        }
    }

tail:
    // ── Apply queued state transition ────────────────────────────────────
    // Pattern: InGameUiState = InGameUiStateNext; InGameUiStateNext = 0
    InGameUiState  = InGameUiStateNext;
    InGameUiStateNext  = 0;
    MoveDebounceCounter  = 0;
    MouseUpdateTimeMax  = 6;
    PlayBuffer(0x19, 0, 0);
}

// UI_LegacyExterns.cpp

void __fastcall FUN_0045aaa0_impl(void *_this, char flags);
void __cdecl    ClothNode_ScalarDtor(void *_this, char flags);

// -- Declaraciones de funciones definidas en otros modulos ------------------
// Cloth_Integrate esta en Physics/Cloth_Simulation.cpp y Cloth_Solve en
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


// RenderItemInfo and RenderRepairInfo — implemented in src/RenderItemInfo.cpp

// RenderSkillTooltip @ 0x004C9730 — UI_CommandPanel_BuildEntry(chardata, slot)
// Real logic: calls CHARACTER_MACHINE_GetMagicSkillDamage (GetMagicSkillDamage) and GetSkillInformation for the
// skill in CharacterAttribute->Skill[param_2+4], then sprintf's skill name, damage, mana cost,
// distance, and class-specific descriptions into the Items[999] text buffer (stride 100 bytes).
// Class 0 (Dark Wizard): skill 0x10 gets 3 extra stat lines (MaxMana, Energy, Dexterity).
// Class 2 (Fairy Elf): skills 0x1A/0x1B/0x1C get special description lines.
// Class 1 (Dark Knight): skill 0x2F gets extra combo line.
// Finally calls CharMenu_RenderTextList (CharMenu_RenderTextList) with unaff_retaddr as Y position.
// STUB: unaff_retaddr carries screen Y position from caller — cannot resolve without
// call-site disassembly. Also uses CharacterAttribute (undeclared typed struct).
// RenderSkillTooltip @ 0x004C9730 — Skill_RenderTooltip(float a1, int a2, int hoveredSkillIdx)
// Ported from IDA `sub_4C9730` decompile (1844 bytes).
//
// Builds a tooltip text-list for the hovered skill (TextList[0..n]) describing
// name / damage / distance / mana / skillMana, then calls CharMenu_RenderTextList
// (CharMenu_RenderTextList) to draw it at (a1, a2).
//
// Skipped (per anti-tamper policy):
//   - Hash-table ref-count dance on CharacterMachine (start + end)
//   - XOR encryption pass over the CharacterMachine buffer (end of function)
//
// Ported game logic:
//   1. Read SkillTable[a3].Skill = *(BYTE*)(CharacterAttribute + a3 + 87)
//   2. CHARACTER_MACHINE::GetMagicSkillDamage → piMinDamage / piMaxDamage
//   3. GetSkillInformation → szName, piMana, piDistance, piSkillMana
//   4. Class-specific damage formulas (DW skill 16 / Elf 0x1A/0x1B/0x1C / DK 47)
//   5. Distance / Mana / SkillMana lines
//   6. CharMenu_RenderTextList with computed Y / count
extern "C++" {
extern char    GlobalText[GLOBALTEXT_ROWS][300];   // ver globals.h
extern char    TextListStorage[];
extern int     TextListColor[30];
extern int     TextBold[30];
}

static void SkillTooltip_RenderLines(int sx, int sy, char lines[][100], int count)
{
    if (count <= 0 || !gFont.GetTextDC()) return;

    TEXTMETRICA tm = {};
    gFont.TextMetrics(gFont.GetTextDC(), &tm);
    const int lineH = tm.tmHeight + tm.tmExternalLeading;
    const int padX = 4;
    const int padY = 3;

    int maxWidth = 0;
    for (int i = 0; i < count; ++i) {
        SIZE sz = {};
        gFont.MeasureText(gFont.GetTextDC(), lines[i], (int)strlen(lines[i]), &sz);
        if (sz.cx > maxWidth) maxWidth = sz.cx;
    }

    int boxW = maxWidth + padX * 2;
    int boxH = count * lineH + padY * 2;
    int drawX = sx - boxW / 2;
    int drawY = sy - boxH - 8;
    if (drawY < 0) drawY = sy + 8;
    // Pantalla ancha: los bordes son los de la ventana (off = 0 en 4:3).
    const int edge = gWindow.GetUiOffsetX();
    if (drawX < -edge) drawX = -edge;
    if (drawX + boxW > (int)gWindow.GetWidth() + edge) drawX = (int)gWindow.GetWidth() + edge - boxW;
    if (drawX < -edge) drawX = -edge;

    EnableAlphaTest(true);
    BufferedDraw::Color4f(0.0f, 0.0f, 0.0f, 1.0f);
    GL_DrawRect((float)(drawX - 1), (float)(drawY - 1), (float)(boxW + 2), 1.0f);
    GL_DrawRect((float)(drawX - 1), (float)(drawY + boxH), (float)(boxW + 2), 1.0f);
    GL_DrawRect((float)(drawX - 1), (float)(drawY - 1), 1.0f, (float)(boxH + 2));
    GL_DrawRect((float)(drawX + boxW), (float)(drawY - 1), 1.0f, (float)(boxH + 2));
    BufferedDraw::Color4f(0.0f, 0.0f, 0.0f, 0.82f);
    GL_DrawRect((float)drawX, (float)drawY, (float)boxW, (float)boxH);

    int lineY = drawY + padY;
    for (int i = 0; i < count; ++i) {
        m_dwTextColor = (i == 0) ? 0xFFFFFF00 : 0xFFFFFFFF;
        m_dwBackColor = 0;
        CUIRenderText_RenderText((HDC)(uintptr_t)UiRenderTextObj, drawX + padX, lineY, lines[i], 0);
        lineY += lineH;
    }
}

static void FUN_004c9730_old(float a1, int a2, int a3)
{
    // Version simplificada y SIN USO (no tiene callers; la activa es
    // RenderSkillTooltip, mas abajo): solo muestra el nombre de la skill y
    // distancia/mana.
    //
    // Bounds check: a3 (slot index hovered) debe ser 0..63 para evitar OOB
    // read en CharacterAttribute[87 + a3].
    if (a3 < 0 || a3 >= 60 || !CharacterAttribute) return;

    unsigned char skillType = *(unsigned char*)((char*)CharacterAttribute + a3 + 87);
    if (skillType == 0 || skillType >= 64) return;  // empty slot or OOB type

    char szName[256];
    szName[0] = 0;
    int piMana = 0, piDistance = 0, piSkillMana = 0;
    GetSkillInformation((int)skillType, 1, szName, &piMana, &piDistance, &piSkillMana);
    if (szName[0] == 0) return;  // no name → don't render

    char lines[5][100] = {};
    int count = 0;
    Platform::TextFormatSecure(lines[count++], 100, "%s", szName);
    if (piDistance > 0) Platform::TextFormatSecure(lines[count++], 100, "Distance: %d", piDistance);
    Platform::TextFormatSecure(lines[count++], 100, "Mana: %d", piMana);
    if (piSkillMana > 0) Platform::TextFormatSecure(lines[count++], 100, "Skill Mana: %d", piSkillMana);
    SkillTooltip_RenderLines((int)a1, a2, lines, count);
    return;

    // Original full impl preserved below for reference but disabled.
#if 0
    int  piMinDamage = 0, piMaxDamage = 0;
    int  piMana = 0, piDistance = 0, piSkillMana = 0;
    (void)piMinDamage; (void)piMaxDamage; (void)piMana; (void)piDistance; (void)piSkillMana;

    // Get min/max damage range — CHARACTER_MACHINE_GetMagicSkillDamage (GetMagicSkillDamage, ~700 bytes, IDA-only
    // and gated behind IDA_PORT_0047E4F0). Without it we leave piMin/piMaxDamage at 0;
    // the damage line will show "0~0" until the helper is unconditionally ported.

    // Skill name + mana / distance / mana costs
    GetSkillInformation(skillType, 1, szName, &piMana, &piDistance, &piSkillMana);

    // ── Build TextList lines ────────────────────────────────────────────────
    char* TextList0 = TextListStorage;
    auto TextListN = [&](int i) -> char* { return TextListStorage + i * 100; };
    int* TextListColor = TextListColor;
    int* TextBold = TextBold;

    Platform::TextFormatSecure(TextList0, 100, "\n");
    Platform::TextFormatSecure(TextListN(1), 100, "%s", szName);
    TextListColor[1] = 1;
    TextBold[1] = 1;
    Platform::TextFormatSecure(TextListN(2), 100, "\n");

    int v10 = 3;
    int heroClassFlag = *(unsigned char*)(Hero + EntityOffset(444)) & 7;

    // Class 0 (Dark Wizard / magic class): damage line
    if (heroClassFlag == 0) {
        if (skillType == 16) {
            // Twister-style: derived from Strength (CA+34), Energy (CA+26), Agility (CA+22)
            int agi = *(unsigned short*)((char*)CharacterAttribute + 22);
            int ene = *(unsigned short*)((char*)CharacterAttribute + 26);
            int str = *(unsigned short*)((char*)CharacterAttribute + 34);
            int dmg = (int)((double)agi * 0.02 + (double)ene * 0.0049999999 + 10.0);
            int strBoost = (int)((double)str * 0.02);
            int dur = (int)((double)ene * 0.025 + 60.0);
            Platform::TextFormatSecure(TextListN(3), 100, GlobalText[578], (unsigned int)dmg);
            TextListColor[3] = 0; TextBold[3] = 0;
            Platform::TextFormatSecure(TextListN(4), 100, GlobalText[880], strBoost);
            TextListColor[4] = 0; TextBold[4] = 0;
            Platform::TextFormatSecure(TextListN(5), 100, GlobalText[881], (unsigned int)dur);
            TextListColor[5] = 0; TextBold[5] = 0;
            v10 = 6;
        } else {
            Platform::TextFormatSecure(TextListN(3), 100, GlobalText[170], piMinDamage, piMaxDamage);
            TextListColor[3] = 0; TextBold[3] = 0;
            v10 = 4;
        }
    }

    // Class 2 (Elf): buff strength preview
    if (heroClassFlag == 2) {
        int ene = *(unsigned short*)((char*)CharacterAttribute + 26);
        bool emitted = true;
        switch (skillType) {
        case 0x1A:
            Platform::TextFormatSecure(TextListN(v10), 100, GlobalText[171], ene / 5 + 5);
            break;
        case 0x1B:
            Platform::TextFormatSecure(TextListN(v10), 100, GlobalText[172], (ene >> 3) + 2);
            break;
        case 0x1C:
            Platform::TextFormatSecure(TextListN(v10), 100, GlobalText[173], ene / 7 + 3);
            break;
        default:
            emitted = false;
            break;
        }
        if (emitted) {
            TextListColor[v10] = 0;
            TextBold[v10] = 0;
            v10++;
        }
    }

    // Distance line
    if (piDistance) {
        Platform::TextFormatSecure(TextListN(v10), 100, GlobalText[174], piDistance);
        TextListColor[v10] = 0;
        TextBold[v10] = 0;
        v10++;
    }

    // Mana line
    Platform::TextFormatSecure(TextListN(v10), 100, GlobalText[175], piMana);
    TextListColor[v10] = 0;
    TextBold[v10] = 0;
    int v15 = v10 + 1;

    // SkillMana (if > 0)
    if (piSkillMana > 0) {
        Platform::TextFormatSecure(TextListN(v15), 100, GlobalText[360], piSkillMana);
        TextListColor[v15] = 0;
        TextBold[v15] = 0;
        v15++;
    }

    // Class 1 (DK) + skill 47 → "cannot use" message
    if (heroClassFlag == 1 && skillType == 47) {
        Platform::TextFormatSecure(TextListN(v15), 100, "%s", GlobalText[96]);
        TextListColor[v15] = 5;
        TextBold[v15] = 0;
        v15++;
    }

    Platform::TextFormatSecure(TextListN(v15), 100, "\n");
    int v16 = v15 + 1;

    // Anti-tamper XOR encryption pass on CharacterMachine — skipped (anti-tamper).

    // Compute Y position from text height
    SIZE sz; sz.cx = 0; sz.cy = 0;
    gFont.MeasureText(gFont.GetTextDC(), TextList0, 1, &sz);
    int v31 = 3 * sz.cy / 2 + sz.cy * (v16 - 3);
    float yPos = (float)v31 / gWindow.GetScreenRateY();

    // Render. Our CharMenu_RenderTextList has 6-int signature (mode, startIdx, count, x, layout, border).
    // Best-effort mapping of IDA's 7-arg float-mixed call:
    //   mode=2 (boxed), startIdx=0, count=v16, x=a2-yPos, layout=0, border=1
    CharMenu_RenderTextList(2, 0, v16, a2 - (int)yPos, 0, 1);
    (void)a1;  // a1 (float Y) not used by our simplified render path
#endif
}

// IDA: sub_4C9730 (0x004C9730)
void __cdecl RenderSkillTooltip(float a1, int a2, int a3)
{
    int skillTipX = *(int*)&a1;
    // Skill[60] comienza en +87 dentro de la reserva de 0x584 bytes.
    if (a3 < 0 || a3 >= 60 || !CharacterAttribute || !Hero ||
        CharacterAttribute != CharacterMachinePtr) return;

    unsigned char skillType = *(unsigned char*)((char*)CharacterAttribute + a3 + 87);
    if (skillType == 0 || skillType >= 64) return;

    unsigned char* skillBaseTbl = SkillTableBase;
    unsigned char* skillStatTbl = SkillShadowTable ? SkillShadowTable : skillBaseTbl;
    if (!skillBaseTbl && !skillStatTbl) return;

    char szName[256] = {};
    int piMinDamage = 0, piMaxDamage = 0;
    int piMana = 0, piDistance = 0, piSkillMana = 0;

    unsigned char* skillBaseRec = skillBaseTbl ? skillBaseTbl + (int)skillType * 0x28 : nullptr;
    unsigned char* skillStatRec = skillStatTbl ? skillStatTbl + (int)skillType * 0x28 : skillBaseRec;
    const char* skillName = "";
    if (skillBaseRec && ((const char*)skillBaseRec)[0] != '\0')
        skillName = (const char*)skillBaseRec;
    else if (skillStatRec && ((const char*)skillStatRec)[0] != '\0')
        skillName = (const char*)skillStatRec;
    if (skillName && skillName[0]) {
        Platform::TextCopySecure(szName, sizeof(szName), skillName, 31);
        szName[31] = '\0';
    }
    GetSkillInformation((int)skillType, 1, szName[0] ? NULL : szName, &piMana, &piDistance, &piSkillMana);

    if (skillStatRec) {
        int rangeVal = (int)skillStatRec[0x27];
        if (rangeVal > 0 && rangeVal < 50) {
            piDistance = rangeVal;
        } else if (piDistance < 0 || piDistance > 50) {
            piDistance = 0;
        }
    }

    if (piMana < 0 || piMana > 5000) piMana = 0;
    if (piSkillMana < 0 || piSkillMana > 5000) piSkillMana = 0;

    // La fila ya esta acotada a 64 * 0x28; Damage ocupa +0x24..25.
    // Los bonus +70/+72 pertenecen al CharacterMachine reservado en WinMain.
    if (CharacterMachine && CharacterMachine == CharacterMachinePtr && skillStatRec) {
        if (!Platform::RunValidatedOperation([&]() {
            int baseDamage = (int)*(WORD*)(skillStatRec + 0x24);
            if (baseDamage > 0 && baseDamage < 5000) {
                piMinDamage = baseDamage + *(unsigned short*)((char*)CharacterMachine + 70);
                piMaxDamage = baseDamage + (baseDamage >> 1) + *(unsigned short*)((char*)CharacterMachine + 72);
            }
        })) {
            piMinDamage = 0;
            piMaxDamage = 0;
        }
    }

    // ── Build TextList lines ────────────────────────────────────────────────
    // Estructura del binario (0x004C97xx, y el volcado de IDA que quedo en
    // FUN_004c9730_old bajo `#if 0`):
    //   slot 0 = "\n"                       (separador de media altura)
    //   slot 1 = nombre de la skill         color 1 (azul claro), NEGRITA
    //   slot 2 = "\n"
    //   slot 3+ = dano / rango / mana / AG  color 0 (blanco)
    //   opcional "no puede usarla"          color 5 (blanco con franja)
    //   ultimo  = "\n"
    //
    // Usa TextListStorage + CharMenu_RenderTextList, igual que el binario —
    // misma rutina que el tooltip de item y el menu de personaje.
    auto  TextListN     = [](int i) -> char* { return TextListStorage + i * 100; };
    auto  GlobalTextOr  = [](int idx, const char* fallback) -> const char* {
        if (idx >= 0 && idx < GLOBALTEXT_ROWS && GlobalText[idx][0])
            return GlobalText[idx];
        return fallback;
    };

    int idx = 0;
    for (int i = 0; i < 30; ++i) {
        TextListStorage[i * 100] = 0;
    }

    crt_sprintf(TextListN(idx), "\n");
    TextListColor[idx] = 0;
    TextBold[idx] = 0;
    idx++;

    Platform::TextFormatTruncated(TextListN(idx), 100, Platform::TruncateText, "%s", szName);
    TextListColor[idx] = 1;
    TextBold[idx] = 1;
    idx++;

    crt_sprintf(TextListN(idx), "\n");
    TextListColor[idx] = 0;
    TextBold[idx] = 0;
    idx++;

    if (piMinDamage > 0 || piMaxDamage > 0) {
        Platform::TextFormatTruncated(TextListN(idx), 100, Platform::TruncateText,
                    GlobalTextOr(170, "Wizardry Dmg:%d~%d"), piMinDamage, piMaxDamage);
        TextListColor[idx] = 0;
        TextBold[idx] = 0;
        idx++;
    }
    if (piDistance > 0) {
        Platform::TextFormatTruncated(TextListN(idx), 100, Platform::TruncateText,
                    GlobalTextOr(174, "Range: %d"), piDistance);
        TextListColor[idx] = 0;
        TextBold[idx] = 0;
        idx++;
    }
    {
        Platform::TextFormatTruncated(TextListN(idx), 100, Platform::TruncateText,
                    GlobalTextOr(175, "Mana: %d"), piMana);
        TextListColor[idx] = 0;
        TextBold[idx] = 0;
        idx++;
    }
    if (piSkillMana > 0) {
        Platform::TextFormatTruncated(TextListN(idx), 100, Platform::TruncateText,
                    GlobalTextOr(360, "AG: %d"), piSkillMana);
        TextListColor[idx] = 0;
        TextBold[idx] = 0;
        idx++;
    }

    // DK (clase 1) con la skill 47: linea de "no puede usarla", color 5 — el
    // unico color con franja de fondo (m_dwBackColor = 0xff0000a0).
    if (Hero && ((*(BYTE*)((char*)Hero + EntityOffset(0x1BC)) & 7) == 1) && skillType == 47) {
        Platform::TextFormatTruncated(TextListN(idx), 100, Platform::TruncateText, "%s", GlobalTextOr(96, ""));
        TextListColor[idx] = 5;
        TextBold[idx] = 0;
        idx++;
    }

    crt_sprintf(TextListN(idx), "\n");
    TextListColor[idx] = 0;
    TextBold[idx] = 0;
    idx++;

    // Posicion Y — port literal de 0x004C9DF7..0x004C9E36:
    //   v31 = (count - 3) * cy + (3 * cy) / 2
    //   y   = a2 - (int)(v31 / g_fScreenRate_y)
    //   DrawItemInfoBox(x, y, count, 0, 2, 1)
    {
        SIZE sz;
        sz.cx = 0;
        sz.cy = 0;
        gFont.MeasureText(gFont.GetTextDC(), TextListStorage, 1, &sz);
        int v31 = (idx - 3) * sz.cy + (3 * sz.cy) / 2;
        int yBox = a2 - (int)((float)v31 / gWindow.GetScreenRateY());
        CharMenu_RenderTextList(skillTipX, yBox, idx, 0, 2, 1);
    }
}

extern "C" int Text_MeasureOrthoWidth(const char* text);   // definido más abajo

// FUN_0047F7A0 @ 0x0047F7A0 (IDA)
// UI_DrawText — Text_Draw(x, y, text, maxw, iSort, extra)
// Draws text via Font vtable dispatch (CUIRenderText_RenderText) if non-empty or maxw!=0.
// Return type is void per functions.h declaration.
//
// `param_5` (iSort) determina la alineación:
//   1 = left-align (default)
//   2 = center within [x, x+maxw]
// IDA original delega al `CUIRenderText::RenderText` que maneja iSort
// internamente; lo replicamos inline acá.
// IDA: FUN_0047F7A0
void __cdecl UI_DrawText(int param_1, int param_2, char *param_3, int param_4, int param_5, int param_6, size_t textCapacity) {
    (void)param_6;
    RenderProfile::TextScope profileWholeText(RenderProfile::TextWork::Total);
    if (!param_3 || textCapacity == 0) return;
    // El caller entrega la capacidad de su array/slot, o la longitud ya
    // medida por su API de cadena. No inferir validez de direcciones virtuales.
    bool valid = false;
    bool empty = false;
    if (!Platform::RunValidatedOperation([&]() {
        valid = memchr(param_3, 0, textCapacity) != nullptr;
        if (valid) empty = param_3[0] == 0;
    }) || !valid || (empty && param_4 == 0)) return;

    int x = param_1;

    // Aplicar centrado dentro del box [param_1, param_1+param_4].
    // `param_4` (iBoxWidth) llega en PIXELES: los callers lo calculan como
    // `N * WindowWidth / 640`, igual que el original (p.ej.
    // RenderCharacterInfoWindow 0x4ECC60 L279:
    // `RenderText(iPosX + 35, iPosY + 12, Buffer, 120 * WindowWidth / 0x280, ...)`).
    // `param_1` y `Text_MeasureOrthoWidth` son LOGICOS, asi que el box se pasa a
    // logico antes de centrar:
    //
    //   param_4  -> pixel -> / g_fScreenRate_x -> logico
    //   textW    -> logico (Text_MeasureOrthoWidth ya divide)
    //   x        -> logico + logico  -> lo convierte CUIRenderText_RenderText
    if (param_5 >= 2 && param_4 > 0 && gFont.GetTextDC()) {
        const float rateX  = (gWindow.GetScreenRateX() > 0.0f) ? gWindow.GetScreenRateX() : 1.0f;
        const int   boxLog = (int)((float)param_4 / rateX);
        int textW = Text_MeasureOrthoWidth(param_3);
        if (textW > 0 && textW < boxLog) {
            x = param_1 + (boxLog - textW) / 2;
        }
    }

    CUIRenderText_RenderText((HDC)(uintptr_t)UiRenderTextObj, x, param_2,
                 (const char*)param_3, (DWORD)param_4);
}

// IDA: FindText (0x004977F0)
// DBCS-aware strstr. param_3!=0 forces search from position 0 only.
// Returns 1 if found, 0 otherwise.
bool __cdecl FindTextA(char *param_1, char *pat, bool param_3) {
    int iVar5 = (int)strlen(pat);
    // DESVIACIÓN: patrón vacío = no-match.  IDA devuelve 1, pero en el original
    // los strings de filtro nunca llegan vacíos; en nuestro build algunos sí
    // (ej. GlobalText[457/458] si el Text.bmd no tiene esas filas) y
    // FindText(nombre,"")=1 rechazaría todo nombre en el create-char.
    if (iVar5 < 1) return 0;
    int iVar6 = (int)strlen(param_1) - iVar5;
    if (param_3 != '\0') iVar6 = 0;
    if (iVar6 < 0) return 0;
    for (int iVar8 = 0; iVar8 <= iVar6; ) {
        int iVar2 = 0;
        if (iVar5 < 1) return 1;
        while ((param_1 + iVar8)[iVar2] == pat[iVar2]) {
            if (++iVar2 >= iVar5) return 1;
        }
        char c = mbclen((byte*)(param_1 + iVar8));
        iVar8 += (unsigned int)(unsigned char)c;
    }
    return 0;
}

// CutText @ 0x0047FE30 — Text_SplitAtMiddle(src, dstB_ptr, dstA, len)
// Splits src at middle: first half → dstA (param_3), second half → *(char*)param_2.
// Split point: first space near len/2, or forced at len/2+2.
// DESVIACION (Fase 4, cortes UAX #14): ademas del espacio vale cualquier punto
// de corte de libunibreak (entre ideogramas, despues de un guion...).
// IDA: CutText (0x0047FE30)
void __cdecl CutText(void *param_1_v, char* param_2, void *param_3_v, int param_4) {
    char *param_1 = (char*)param_1_v;
    char *param_3 = (char*)param_3_v;
    unsigned int uVar4 = 0, uVar3 = 0;
    unsigned char* breaks = (unsigned char*)malloc((param_4 > 0 ? (size_t)param_4 : 0) + 1);
    TextEngine::LineBreaks(param_1 ? param_1 : "", breaks);
    if (param_4 > 0) {
        do {
            uVar3 = uVar4;
            if ((param_4/2 - 2 <= (int)uVar4 && (param_1[uVar4] == ' ' || breaks[uVar4])) ||
                (param_4/2 + 2 <= (int)uVar4)) break;
            char c = mbclen((byte*)(param_1 + uVar4));
            uVar4 += (unsigned int)(unsigned char)c;
            uVar3 = 0;
        } while ((int)uVar4 < param_4);
    }
    if ((int)uVar3 > 0) memcpy(param_3, param_1, uVar3);
    param_3[uVar3] = '\0';
    for (unsigned int i = uVar3; (int)i < param_4; i++)
        ((char*)param_2)[i - uVar3] = param_1[i];
    ((char*)param_2)[param_4 - uVar3] = '\0';
    free(breaks);
}

// CUIRenderText_RenderText @ 0x0040F610 — CUIRenderText::RenderText (vtable dispatcher)
// Original IDA: `(*(vtable[0]+4))(this, x, y, text, ...)` — thiscall through
// CUIRenderText->pSubclass->vtable[1]. El subclass se instancia en OpenFont
// (0x0050f690) vía sub_40F570 y puede ser tipo-0 (simple, TGA font) o tipo-1
// (compleja, bitmap font procesada). El subclass tipo-0 usa `Bitmaps[0/1]`
// (Interface/FontInput.tga) para renderizar cada glyph como un quad.
//
// Port: implementación autónoma con los glifos de la HFONT GDI ya
// seleccionada en m_hFontDC: 256 bitmaps en un atlas (GlyphAtlas), dibujados
// con la semántica de glRasterPos + glBitmap. Suficiente para UI (login,
// char-select, chat) — el look no matchea la fuente TGA original píxel a
// píxel pero los textos aparecen en su posición con el color y layout
// correctos.
//
// Coordenadas: callers pasan Y con origen TOP-LEFT (convención game). La GL
// ortho es `gluOrtho2D(0, vw, 0, vh)` Y-bottom (ver GL_Begin2D en
// Render/GL_2D.cpp). GL_DrawTexture Y-flipa via `vh - param_3`. Acá hacemos
// lo mismo para raster pos.
//
// Color: m_dwTextColor es el COLORREF GDI (0x00BBGGRR). Se convierte a glColor.
// El Alpha del byte alto (cuando está seteado, ej 0xffd2e6ff) se respeta.
// ── Escala "píxeles de framebuffer" → "unidades del ortho 2D" ───────────────
//   · La GEOMETRÍA 2D (RenderColor / RenderBitmap) se emite en unidades del
//     ortho y la GPU la estira hasta el viewport.
//   · Los GLIFOS se pintan como glBitmap, un blit 1:1 EN
//     PÍXELES DE FRAMEBUFFER desde el raster position, y `GetTextExtentPointA`
//     mide en esos mismos píxeles.
// O sea que el ancho del texto y el ancho de su fondo viven en unidades
// distintas: para que el recuadro cubra exactamente las letras el extent se
// divide por esta escala, que es `g_fScreenRate_x/y` (lo mismo que usa el
// binario en sus seis sitios: `TextSize.cx / g_fScreenRate_x`).
static void Text_PixelToOrthoScale(float* outX, float* outY)
{
    *outX = (gWindow.GetScreenRateX() > 0.0f) ? gWindow.GetScreenRateX() : 1.0f;
    *outY = (gWindow.GetScreenRateY() > 0.0f) ? gWindow.GetScreenRateY() : 1.0f;
}

// Ancho del texto EN UNIDADES DEL ORTHO (que es donde vive todo el layout).
// Equivale al `sz.cx / g_fScreenRate_x` que hace IDA en RenderText (0x47F650)
// y RenderTipText (0x47F7F0).
// Text_GetOrthoScaleX: escala pixeles-de-framebuffer -> unidades del ortho en
// las que dibuja el stack de texto (la misma que aplica
// CUIRenderText_RenderText a los glifos).  Sale de Text_PixelToOrthoScale, o
// sea g_fScreenRate_x.  Todo ancho medido con GetTextExtentPointA se divide
// por este factor antes de mezclarlo con el layout (ver CharMenu_Build.cpp).
extern "C" float Text_GetOrthoScaleX(void)
{
    float sx, sy;
    Text_PixelToOrthoScale(&sx, &sy);
    (void)sy;
    return sx;
}

extern "C" int Text_MeasureOrthoWidth(const char* text)
{
    if (!text || !*text) return 0;
    HDC hFontDC = gFont.GetTextDC();
    if (!hFontDC) return 0;
    SIZE sz = {0, 0};
    if (!gFont.MeasureText(hFontDC, text, (int)strlen(text), &sz)) return 0;
    float sx, sy;
    Text_PixelToOrthoScale(&sx, &sy);
    return (int)((float)sz.cx / sx);
}

// ═══════════════════════════════════════════════════════════════════════════
// Marcadores de estilo embebidos:  "\x02" <byte-de-estilo>
// ---------------------------------------------------------------------------
// Port de sub_4104B0 (parser) + sub_4102E0 (tabla estilo→colores) + la regla de
// selección de color por columna de sub_4105F0.
//
// Dónde viven en el binario:  CUIRenderText (0x40F610) es SOLO un dispatcher
// (`(*pSubclass->vtable[1])(...)`).  El subclass lo instancia `sub_40F570` desde
// OpenFont según `g_iRenderTextType` (registro SOFTWARE\Webzen\Mu\Config
// "TextOut"):
//   · type != 1 → sub_410A90, objeto de 4 bytes (solo vtable).  Su RenderText
//                 (0x410AF0) NO conoce marcadores: rasteriza el string entero
//                 con TextOutA y lo sube como una textura de un solo color.
//   · type == 1 → sub_40F730, objeto de 0x2C4 bytes.  Su RenderText (0x40FB70)
//                 va a sub_40FCD0 → sub_4104B0 (parsea y ELIMINA los
//                 marcadores) → sub_4105F0 (pinta cada columna con el color del
//                 tramo activo), con caché de texturas por string.
//
// DESVIACIÓN CONSCIENTE: nuestro CUIRenderText_RenderText es una reimplementación propia
// basada en glifos GDI (GlyphAtlas), sin la partición type-0/type-1 del
// original ni su caché de texturas.  Aplicamos siempre el comportamiento del
// type-1, porque el alternativo es dibujar los bytes de control como glifos
// basura.  Consecuencia: un cliente vanilla con "TextOut" != 1 muestra esa
// basura y el nuestro no.
//
// Layout del objeto original (para poder volver a cruzarlo con IDA):
//   this+36 + 16*i → charIndex   (índice en el texto YA limpio)
//   this+40 + 16*i → pixelX      (extent del prefijo − 1; umbral de columna)
//   this+44 + 16*i → fg
//   this+48 + 16*i → bg
//   this+196       → cantidad de marcadores
//   memset(this+36, 0, 0xA0)  ⇒ 10 entradas de 16 bytes
// ═══════════════════════════════════════════════════════════════════════════

#define TEXT_STYLE_MAX_MARKERS 10   // 0xA0 / 16

struct TextStyleMarker {
    int   charIndex;    // this+36+16*i
    int   pixelX;       // this+40+16*i  (tal cual lo guarda el binario)
    int   pixelStart;   // NO está en el binario: el extent crudo (pixelX+1),
                        // que es donde arranca el tramo.  El original solo
                        // necesita el umbral, nosotros necesitamos posicionar.
    DWORD fg;           // this+44+16*i
    DWORD bg;           // this+48+16*i
};

// sub_4102E0 — tabla estilo→colores.  Port literal, incluidas las constantes
// tal como las muestra el decompile (decimales con signo).  Los DWORD están en
// orden de memoria RGBA (0xAABBGGRR), igual que m_dwTextColor/m_dwBackColor.
static void Text_StyleColors(char style, DWORD *fg, DWORD *bg)
{
    DWORD result = 0;
    DWORD v4;
    switch (style) {
        case 1:
        case -12: v4 = (DWORD)-16776961; break;                 // 0xFF0000FF
        case -16: v4 = m_dwTextColor; result = m_dwBackColor; break;  // reset
        case -15: v4 = m_dwBackColor; result = m_dwTextColor; break;  // invertido
        case -14: v4 = (DWORD)-14116;    break;                 // 0xFFFFC8DC
        case -13: v4 = (DWORD)-16711736; break;                 // 0xFF00FFC8
        case -11: v4 = (DWORD)-11521516; break;                 // 0xFF503214
        case -10: v4 = (DWORD)-16751556; break;                 // 0xFF00643C
        case -9:  v4 = (DWORD)-16777116; break;                 // 0xFF000064
        case -8:
            v4 = (DWORD)-3613466;                               // 0xFFC8DCE6
            if (!g_bUseChatListBox /* g_bUseChatListBox */)
                result = (DWORD)-1778384896;                    // 0x96000000
            break;
        default:  v4 = 0xFFFFFFFFu; break;
    }
    *fg = v4;
    *bg = result;
}

// sub_4104B0 — extrae los marcadores y devuelve el texto sin ellos.
// El original limpia el string IN PLACE sobre el buffer del caller; acá el
// caller nos pasa `const char*`, así que escribimos en `dst` (que debe tener
// al menos 0x100 bytes, igual que el `Destination[292]` de sub_40FCD0).
static int Text_ParseStyleMarkers(const char *src, char *dst, size_t dstCap,
                                  TextStyleMarker *out)
{
    memset(out, 0, TEXT_STYLE_MAX_MARKERS * sizeof(TextStyleMarker));

    int len = (int)strlen(src);
    int rd = 0;          // v5 — índice de lectura
    int consumed = 0;    // v6 — bytes de marcador ya consumidos
    int n = 0;           // v3 — cantidad de marcadores

    while (rd < len) {
        if (consumed >= 18) break;          // tope del original: 9 marcadores
        if (src[rd] == 2) {
            out[n].charIndex = rd - consumed;
            ++rd;
            if (rd >= len) break;           // marcador truncado al final
            Text_StyleColors(src[rd], &out[n].fg, &out[n].bg);
            ++n;
            consumed += 2;
        }
        ++rd;
    }

    if (n == 0) return 0;

    // Strip: copia todo menos los pares "\x02 <estilo>".
    size_t w = 0;
    for (int r = 0; r < len && w + 1 < dstCap; ) {
        char ch = src[r];
        if (ch == 2) { r += 2; continue; }
        dst[w++] = ch;
        ++r;
    }
    dst[w] = '\0';

    // pixelX = GetTextExtentPointA(texto limpio, charIndex).cx − 1  (o 0).
    HDC hFontDC = gFont.GetTextDC();
    for (int i = 0; i < n; ++i) {
        SIZE sz = {0, 0};
        int  nch = out[i].charIndex;
        if (nch > (int)w) nch = (int)w;
        if (hFontDC && nch > 0) gFont.MeasureText(hFontDC, dst, nch, &sz);
        out[i].pixelStart = sz.cx;
        out[i].pixelX     = sz.cx ? sz.cx - 1 : 0;
    }
    return n;
}

// IDA: CUIRenderText::RenderText (0x0040F610)
void __cdecl CUIRenderText_RenderText(HDC /*hdc_unused*/, int x, int y, const char *text, DWORD /*color_unused*/)
{
    if (text == NULL || *text == '\0') return;
    RenderProfile::TextScope profileWholeText(RenderProfile::TextWork::Total);
    bool profiledString=false;

    // ── Espacio de coordenadas: logico 640x480 -> pixel fisico ──────────────
    //
    // Los callers pasan `x`/`y` en layout logico 640x480, igual que en el
    // binario: `RenderText_1` (0x47F7A0) llama
    //     CUIRenderText::RenderText(g_pRenderText, iPos_x, iPos_y, ..., 640)
    // y ese 640 es el ancho del espacio de referencia. Quien convierte a pixel
    // es el subclass, `sub_410AF0` (L101-103):
    //     sub_47F4C0((long long)(v22 * g_fScreenRate_x + (v15 << 8)),
    //                (long long)(v24 * g_fScreenRate_y), Width, Height, ...);
    // o sea logico * escala = pixel. `sub_47F4C0` ya recibe TODO en pixeles y
    // por eso compara contra WindowWidth directamente.
    //
    // Nuestro pipeline no tenia esta conversion: dibujaba con glRasterPos2f en
    // coordenadas de layout dentro de un ortho `0..WindowWidth`. A 640x480
    // coincide (ortho 0..640 == layout) y por eso nunca se noto; a cualquier
    // otra resolucion el texto quedaba comprimido hacia arriba-izquierda
    // mientras los sprites (que si pasan por Screen_ToGLX) escalaban bien.
    //
    // Nota: `Screen_ToGLX(v)` es `WindowWidth * v / 640`, identico a
    // `v * g_fScreenRate_x`. Se usa la escala directamente para dejar a la
    // vista que es la misma relacion logico<->fisico que la de los sprites.
    //
    // La conversion NO asume las 5 resoluciones del original: sale de
    // WindowWidth/WindowHeight, asi que cualquier tamano fisico de ventana
    // funciona.
    const float kRateX = (gWindow.GetScreenRateX() > 0.0f) ? gWindow.GetScreenRateX() : 1.0f;
    const float kRateY = (gWindow.GetScreenRateY() > 0.0f) ? gWindow.GetScreenRateY() : 1.0f;
    x = (int)((float)x * kRateX);
    y = (int)((float)y * kRateY);
    // A partir de aca TODO el cuerpo trabaja en PIXELES: los extents de GDI,
    // el clamp contra WindowWidth/Height, glRasterPos2f y los quads de fondo.

    // ── DIAG: log first call per second to see what text is being requested
    {
        static DWORD s_lastTxt = 0;
        DWORD now = Platform::GetTimer().Ticks();
        if (now - s_lastTxt > 1000) {
            s_lastTxt = now;
        }
    }

    // ── Marcadores de estilo "\x02<estilo>" (ver bloque de arriba) ───────────
    // El guard `strlen <= 0xFF` es el de sub_40FCD0 (el original solo parsea
    // strings que entran en su Destination[292]).
    char             strippedBuf[0x100];
    TextStyleMarker  markers[TEXT_STYLE_MAX_MARKERS];
    int              nMarkers = 0;
    const char      *drawText = text;
    if (strchr(text, 2) != NULL && strlen(text) <= 0xFF) {
        nMarkers = Text_ParseStyleMarkers(text, strippedBuf, sizeof(strippedBuf), markers);
        if (nMarkers > 0) drawText = strippedBuf;
        if (*drawText == '\0') return;
    }

    void* hRC = gWindow.RenderIdentity();

    HDC hFontDC = gFont.GetTextDC();

    // ── FUENTE ACTIVA ───────────────────────────────────────────────────────
    // La fuente sale del DC: los callers seleccionan fuentes DISTINTAS en este
    // mismo DC antes de llamarnos (g_hFontBold: chat, HUD_Pass2/3/4, sub_40CE20
    // vía CUIRenderText::SetFont; g_hFontBig: HUD_Pass3, doble tamaño) y miden el
    // recuadro con GetTextExtentPointA sobre esa misma fuente.  Las display lists
    // se cachean POR fuente.
    HFONT hFont = (HFONT)gFont.CurrentFont(hFontDC);
    if (hFont == NULL) hFont = gFont.GetFont(FONT_NORMAL);
    if (hFont == NULL) return;

#ifdef MU_SDL_FONTS
    // DESVIACION (Fase 4, texto Unicode): SDL3 arma el texto con el layout
    // nuevo y lo dibuja por el atlas (TextAtlas); no hay listas de glifos.
    int s_ascent = 11;
    {
        TEXTMETRICA tm;
        if (gFont.TextMetrics(hFontDC, &tm)) s_ascent = tm.tmAscent;
    }
#else
    // Cache de hasta 4 fuentes (regular / bold / big / repuesto), para no
    // reconstruir los 256 glifos al alternar fuentes entre llamadas.
    // DESVIACION (Fase 4): los glifos que armaba wglUseFontBitmapsA (display
    // lists de glBitmap) van a un atlas con los mismos bitmaps, origen y
    // avance; se dibujan como quads con la semántica de glRasterPos/glBitmap.
    struct FontAtlas { void* rc; HFONT font; unsigned key; int ascent; unsigned generation; };
    static FontAtlas s_cache[4] = { {0,0,0,0,0}, {0,0,0,0,0}, {0,0,0,0,0}, {0,0,0,0,0} };
    static int       s_next = 0;
    static unsigned  s_nextKey = 1;

    int slot = -1;
    for (int i = 0; i < 4; ++i) {
        if (s_cache[i].key != 0 && s_cache[i].rc == hRC && s_cache[i].font == hFont && s_cache[i].generation == gFont.Generation()) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        slot = s_next;
        s_next = (s_next + 1) & 3;
        if (s_cache[slot].key != 0) {
            GlyphAtlas::Forget(s_cache[slot].key);
            s_cache[slot].key = 0;
        }
        // hFont ya está seleccionada en el DC (de ahí la sacamos), así que no
        // hace falta SelectObject: uno acá pisaba la elección del caller.
        static GlyphAtlas::Bitmap s_glyphs[256];
        if (!gFont.BuildGlyphs(hFontDC, 0, 256, s_glyphs)) return;
        const unsigned key = s_nextKey++;
        if (!GlyphAtlas::Build(key, s_glyphs, 256)) return;
        TEXTMETRICA tm;
        int ascent = 11;
        if (gFont.TextMetrics(hFontDC, &tm)) ascent = tm.tmAscent;
        s_cache[slot].rc     = hRC;
        s_cache[slot].font   = hFont;
        s_cache[slot].key    = key;
        s_cache[slot].ascent = ascent;
        s_cache[slot].generation = gFont.Generation();
    }
    const unsigned int s_fontAtlas = s_cache[slot].key;
    const int    s_ascent       = s_cache[slot].ascent;
#endif

    // ── CLAMP A LA PANTALLA (port de sub_47F4C0 L18-46) ─────────────────────
    // El binario NO deja que la caja de texto se salga: antes de dibujarla
    // corre el origen para que entre.  Con a7 = 0 (que es como la llama
    // sub_410AF0) las ramas que aplican son:
    //     if (x < 0) x = 0;
    //     if (Width + x > WindowWidth)  x = WindowWidth - Width;
    //     if (HudTextVisibleFlag) {
    //         if (y < 0) y = 0;
    //         v12 = WindowHeight - 47 * WindowHeight / 640;
    //         if (Height + y > v12) y = v12 - Height;
    //     }
    // Width/Height son el extent en píxeles; acá los pasamos a unidades del
    // ortho con la misma escala que ya usa el fondo.
    DWORD vh = gWindow.GetHeight() ? gWindow.GetHeight() : 480;
    DWORD vw = gWindow.GetWidth() ? gWindow.GetWidth() : 640;
    {
        // `x`/`y` ya vienen convertidos a pixel (ver arriba) y el extent de
        // GDI tambien es pixel, asi que el clamp es homogeneo y se compara
        // contra WindowWidth/Height directamente — igual que `sub_47F4C0` con
        // a7 = 0:  `else if (Width + x > WindowWidth) x = WindowWidth - Width;`
        SIZE tot = {0, 0};
        gFont.MeasureText(hFontDC, drawText, (int)strlen(drawText), &tot);
        float wOrtho = (float)tot.cx;
        float hOrtho = (float)tot.cy;
        // DESVIACION (Fase 4, pantalla ancha): el borde es el de la ventana
        // (la interfaz ocupa un 4:3 centrado con `off` píxeles a cada lado).
        const int off = gWindow.GetUiOffsetX();
        if (x < -off) x = -off;
        if ((float)x + wOrtho > (float)vw + (float)off) x = (int)((float)vw + (float)off - wOrtho);
        if (HudTextVisibleFlag) {
            if (y < 0) y = 0;
            float bottom = (float)vh - (47.0f * (float)vh) / 640.0f;
            if ((float)y + hOrtho > bottom) y = (int)(bottom - hOrtho);
        }
        if (x < -off) x = -off;
        if (y < 0) y = 0;
    }

    // Y-flip: game pasa y con top=0, ortho GL usa bottom=0.
    int   rasterY = (int)vh - y - s_ascent;

    // Color base desde m_dwTextColor (COLORREF 0x00BBGGRR + opcional alpha en
    // byte 3).  Con marcadores presentes esto es solo el color del PRIMER tramo;
    // el resto sale de markers[].fg (ver el loop de abajo).
    //
    // Se respeta el alpha que el CALLER setea via glColor4f(...,α) antes de
    // RenderText (lo usa p.ej. el cross-fade del banner clase/zona): se
    // multiplican el alpha del texto-color (m_dwTextColor byte 3) y el del caller.
    float curColor[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    Gfx::CurrentColor(curColor);
    unsigned char callerA = (unsigned char)(curColor[3] * 255.0f + 0.5f);

    // El color del caller (glColor3f) también MODULA el RGB, no
    // sólo el alpha.  En el binario el subclass por defecto de CUIRenderText
    // (sub_410AF0, g_iRenderTextType != 1) hace TextOut a un DIB, copia los
    // píxeles a una textura pintándolos con m_dwTextColor / m_dwBackColor
    // (sub_40F6C0) y dibuja el quad con RenderBitmap (0x5125A0) — que NO llama
    // a glColor, así que la textura sale modulada por el color que dejó el
    // caller.  O sea: color final = m_dwTextColor × glColor.
    //
    // Sin esto, los `glColor3f` de RenderItemName (0x4C9E70) no hacían nada y
    // los nombres del suelo salían todos con m_dwTextColor: el Zen sin su
    // dorado y los items +N sin su color por nivel.
    float callerR = curColor[0], callerG = curColor[1], callerB = curColor[2];

    // DESVIACION R4k: texto conserva su dibujo, pero no filtra factores de
    // mezcla al siguiente productor. Materiales Off mantiene la referencia.
    const bool scopedText=Materials::BeginText();
    if(!scopedText){
        Gfx::PushAttrib(Gfx::AttribEnable | Gfx::AttribCurrent);
        Gfx::Disable(Gfx::Cap::Texture2D);
        Gfx::Disable(Gfx::Cap::DepthTest);
        Gfx::Enable(Gfx::Cap::Blend);
        Gfx::BlendFunc(Gfx::Factor::SrcAlpha, Gfx::Factor::OneMinusSrcAlpha);
    }

    // ── FONDO + GLIFOS, POR TRAMOS DE COLOR ──────────────────────────────────
    // Sin marcadores hay un único tramo con (m_dwTextColor, m_dwBackColor), o
    // sea un solo color de texto y de fondo.
    //
    // El original (sub_4105F0) resuelve el color por COLUMNA de píxel: busca el
    // último marcador cuyo pixelX sea menor que la columna.  Como pixelX es el
    // extent del prefijo, ese corte cae justo en el borde del carácter, así que
    // partir por charIndex — que es lo natural para un renderer de glifos — da
    // el mismo resultado.
    //
    // FONDO: en el original el subclass
    // pinta el fondo (m_dwBackColor / bg del marcador) en los píxeles NO-texto
    // del tramo (p.ej. el recuadro de los mensajes del chat).
    // Formato 0xAABBGGRR igual que el color de texto.  Alpha 0 = sin fondo.
    {
        // Los offsets de tramo (`markers[].pixelStart`) y los extents salen de
        // GetTextExtentPointA, o sea PIXELES, igual que `x`/`y` a esta altura.
        // No hay conversion que aplicar: mezclarlos con una escala seria
        // corregir dos veces.
        const int drawLen = (int)strlen(drawText);
        const int nRuns   = nMarkers + 1;

        for (int run = 0; run < nRuns; ++run) {
            int startChar = (run == 0)        ? 0        : markers[run - 1].charIndex;
            int endChar   = (run == nMarkers) ? drawLen  : markers[run].charIndex;
            if (startChar < 0)        startChar = 0;
            if (startChar > drawLen)  startChar = drawLen;
            if (endChar   > drawLen)  endChar   = drawLen;
            if (endChar <= startChar) continue;

            DWORD fg    = (run == 0) ? m_dwTextColor : markers[run - 1].fg;
            DWORD bc    = (run == 0) ? SetBackgroundTextColor : markers[run - 1].bg;
            int   runPx = (run == 0) ? 0            : markers[run - 1].pixelStart;
            float runX  = (float)x + (float)runPx;   // pixel + pixel

            SIZE bsz = {0, 0};
            BOOL haveExtent = gFont.MeasureText(hFontDC, drawText + startChar,
                                                  endChar - startChar, &bsz);

            unsigned char bA = (unsigned char)((bc >> 24) & 0xFF);
            if (bA != 0 && haveExtent && bsz.cx > 0) {
                unsigned char bR = (unsigned char)( bc        & 0xFF);
                unsigned char bG = (unsigned char)((bc >>  8) & 0xFF);
                unsigned char bB = (unsigned char)((bc >> 16) & 0xFF);
                unsigned char bFinal = (unsigned char)((unsigned)bA * (unsigned)callerA / 255u);
                bR = (unsigned char)((float)bR * callerR + 0.5f);
                bG = (unsigned char)((float)bG * callerG + 0.5f);
                bB = (unsigned char)((float)bB * callerB + 0.5f);
                // glRasterPos deja el ORIGEN DEL GLIFO en la baseline, así que el
                // texto ocupa [rasterY - descent, rasterY + ascent]. descent = cy - ascent.
                int descent = (int)bsz.cy - s_ascent;
                if (descent < 0) descent = 0;
                // bsz está en píxeles de framebuffer (así mide GDI y así
                // blitea glBitmap); el quad se emite en unidades del ortho y la
                // GPU lo estira.  Sin esta división el fondo salía más ancho
                // que las letras exactamente por la relación viewport/ortho.
                float wOrtho    = (float)bsz.cx;
                float ascOrtho  = (float)s_ascent;
                float descOrtho = (float)descent;
                float x0 = runX - 1.0f;
                float x1 = runX + wOrtho + 1.0f;
                float y0 = (float)rasterY - descOrtho;
                float y1 = (float)rasterY + ascOrtho;
                BufferedDraw::Color4ub(bR, bG, bB, bFinal);
                BufferedDraw::Begin(BufferedDraw::Primitive::Quads);
                    BufferedDraw::Vertex2f(x0, y0);
                    BufferedDraw::Vertex2f(x1, y0);
                    BufferedDraw::Vertex2f(x1, y1);
                    BufferedDraw::Vertex2f(x0, y1);
                BufferedDraw::End();
            }

            unsigned char R = (unsigned char)( fg        & 0xFF);
            unsigned char G = (unsigned char)((fg >>  8) & 0xFF);
            unsigned char B = (unsigned char)((fg >> 16) & 0xFF);
            unsigned char A = (unsigned char)((fg >> 24) & 0xFF);
            if (A == 0) A = 0xFF;
            unsigned char finalA = (unsigned char)((unsigned)A * (unsigned)callerA / 255u);

            // Modulación por el color del caller (ver la nota de arriba).
            R = (unsigned char)((float)R * callerR + 0.5f);
            G = (unsigned char)((float)G * callerG + 0.5f);
            B = (unsigned char)((float)B * callerB + 0.5f);

#ifdef MU_SDL_FONTS
            {
                if(!profiledString){RenderProfile::TextString(false);profiledString=true;}
                RenderProfile::TextScope profileText(RenderProfile::TextWork::Draw);
                if (const auto* shaped = gFont.Shape(hFontDC, drawText + startChar, endChar - startChar))
                    TextAtlas::Draw(*shaped, runX, (float)rasterY, R, G, B, finalA);
            }
#else
            BufferedDraw::Color4ub(R, G, B, finalA);
            {
                if(!profiledString){RenderProfile::TextString(false);profiledString=true;}
                RenderProfile::TextScope profileText(RenderProfile::TextWork::Draw);
                // DESVIACION (Fase 4): el texto está en UTF-8 y los glifos de
                // GDI son los 256 de 1252.
                const size_t seg = size_t(endChar - startChar);
                char* src = (char*)malloc(seg + 1);
                memcpy(src, drawText + startChar, seg); src[seg] = 0;
                char legacy[1024];
                TextEngine::ToWindows1252(src, legacy, sizeof(legacy));
                GlyphAtlas::Draw(s_fontAtlas, runX, (float)rasterY, legacy, (int)strlen(legacy),
                    -gWindow.GetUiOffsetX(), (int)gWindow.GetRealWidth() - (int)gWindow.GetUiOffsetX(), (int)vh);
                free(src);
            }
#endif
        }
    }
    if(scopedText)Materials::EndText();else Gfx::PopAttrib();
    // PopAttrib restaura RenderState, pero no BufferedDraw::stream.color: el
    // último color del texto (p.ej. el amarillo del Zen) quedaba en el stream
    // y teñía el siguiente quad 2D (botones de cerrar/reparar del inventario).
    BufferedDraw::Color4fv(curColor);
}

// UI_LegacyGameHelpers.cpp

void __fastcall FUN_0045aaa0_impl(void *_this, char flags);
void __cdecl    ClothNode_ScalarDtor(void *_this, char flags);

// -- Declaraciones de funciones definidas en otros modulos ------------------
// Cloth_Integrate esta en Physics/Cloth_Simulation.cpp y Cloth_Solve en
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


// UI/game helpers
// Item_ReturnPickedItem @ 0x004CD3B0 — UI_ItemGrid_Fill
// Fills 2D grid buffers with current item slot data (PickedItemData) for equipment display.
// Dispatches by InventoryBasePtr; each grid entry = 0x11 dwords, selection flag at offset 0x38.
//
// IDA sub_4CD3B0:
//   pos = Inventory[32].Type (= SourceInvSlot, slot de origen)
//   pool de origen (InventoryBasePtr): trade / baul / mix -> celda = pos
//                                   inventario        -> celda = pos - 12
//                                   pos < 12          -> slot de equipo
//   cada celda del footprint = pPickedItem, Key = 1 solo en la primaria
//   (byte_7E9138E/F = columna/fila de la primaria)
//   al final: ItemPickedFlag = 0; SetCharacterClass(Hero); PlayBuffer(29)
// IDA: sub_4CD3B0 (0x004CD3B0)
void __cdecl Item_ReturnPickedItem(void)
{
    if ((int)ItemPickedFlag < 1) return;

    const int type = (int)*(short*)PickedItemData;           // (short)pPickedItem
    const BYTE* attr = (const BYTE*)(uintptr_t)ItemAttributeBase + type * 0x40;
    const int w = attr[0x20];
    const int h = attr[0x21];
    const int selCol = (int)(BYTE)InvGridSelCol;
    const int selRow = (int)(BYTE)InvGridSelRow;
    const int pos    = (int)SourceInvSlot;
    BYTE* const src  = InventoryBasePtr;

    auto fill = [&](BYTE* pool, int cell0) {
        const int col0 = cell0 % 8, row0 = cell0 / 8;
        for (int row = row0; row < row0 + h; ++row)
            for (int col = col0; col < col0 + w; ++col) {
                BYTE* cell = pool + (col + row * 8) * 0x44;
                memcpy(cell, PickedItemData, 0x44);
                *(int*)(cell + 0x38) = (row == selRow && col == selCol) ? 1 : 0;
            }
    };

    if (src == &OffsetTradeItems[0])          fill(OffsetTradeItems, pos);
    else if (src == &OffsetWarehouseItems[0]) fill(OffsetWarehouseItems, pos);
    else if (src == &OffsetMixItems[0])       fill(OffsetMixItems, pos);
    else if (pos >= 12)                       fill(OffsetInventoryItems, pos - 12);
    else if (pos >= 0 && CharacterMachine) {
        if (pos == 8 && Hero) {
            int bug = (type == 416) ? 816 : (type == 418) ? 195 : (type == 419) ? 267 : 0;
            if (bug)
                CreateBug(bug, (void*)(Hero + 0x10), (void*)Hero, 0);
        }
        memcpy((BYTE*)CharacterMachine + 68 * pos + 536, PickedItemData, 0x44);
    }

    ItemPickedFlag = 0;
    if (Hero) SetCharacterClass(AsCharacter(Hero));      // SetCharacterClass(Hero)
    PlayBuffer(29, 0, 0);                                  // PlayBuffer(29)
    // (bloques de hash-table anti-tamper omitidos)
}

// SelectSkillByHotkey @ 0x004B0E80 — SelectSkillByHotkey(int number)
//
// Elige la skill activa a partir del numero de hotkey que el jugador acaba de
// apretar.  Recorre las 20 ranuras de skill y, para la que tenga asignado ese
// numero, escribe su indice en `Hero + 913` (la skill en uso).
//
//   for (i = 0; i < 20; i++) {
//       if (CharacterAttribute[i + 87] &&
//           CharacterAttribute[(SelectedHero << 6) + i + 215] == a1) {
//           Hero[913] = i;  found = 1;
//       }
//       if (m_bAutoAttack && World != 6) {
//           v9 = CharacterAttribute[Hero[913] + 87];
//           if (v9 == 6 || v9 == 15) { SelectedCharacter = -1; Attacking = -1; }
//       }
//   }
//
// El numero llega como argumento (Ghidra lo pierde: viaja en registro).
// Globals (verificados con ida_get_function):
// SelectedHero = 0x5616AC, m_bAutoAttack = 0x559C5C, Attacking = 0x559C58,
// CharacterAttribute = 0x7CF1FF4;  +87 = tipo de skill, +215 = numero de hotkey
// (la tabla es por personaje: SelectedHero << 6).
// IDA: sub_4B0E80 (0x004B0E80)
char __cdecl SelectSkillByHotkey(int a1)
{
    char found = 0;
    char* CA = (char*)CharacterAttribute;
    char* playerEnt = (char*)Hero;
    if (!CA || !playerEnt) return 0;

    const int hero = (int)SelectedHero;   // SelectedHero
    for (int i = 0; i < 20; i++) {
        if (CA[i + 87] != 0 &&
            (unsigned char)CA[(hero << 6) + i + 215] == (unsigned char)a1) {
            playerEnt[EntityOffset(913)] = (char)i;
            found = 1;
        }
        if (m_bAutoAttack != 0 && gMapManager.GetCurrentMap() != 6) {
            const char skillType = CA[(unsigned char)playerEnt[EntityOffset(913)] + 87];
            if (skillType == 6 || skillType == 15) {
                SelectedCharacter = 0xffffffff;
                Attacking      = 0xffffffff;   // Attacking = -1
            }
        }
    }
    return found;
}

// UI_LegacyText.cpp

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
// SeparateTextIntoLines @ 0x0051D600 -- corta un texto en lineas de ancho fijo.
//
// IDA: avanza por caracteres MBCS y, al llenar la linea (iLineSize - 1 bytes),
// rebobina al ultimo espacio solo si esta dentro de los ultimos
// min(iLineSize/2, 10) caracteres; si no, parte a lo ancho. El terminador de
// cada linea se escribe antes de saltar al slot siguiente y el retorno es
// `indiceDeLinea + 1` -- nunca 0.
//
// DESVIACION (Fase 4, cortes UAX #14): en vez del ultimo espacio se usa el
// ultimo punto de corte de libunibreak (entre ideogramas, despues de un
// guion, antes de un salto de linea...), con la misma ventana de rebobinado;
// fuera de ella se corta a lo ancho sin partir un grapheme cluster. Los
// saltos de linea del texto cortan la linea y no se copian.
int __cdecl SeparateTextIntoLines(const char *lpszText, char *lpszSeparated, int iMaxLine, int iLineSize) {
    if (!lpszText || !lpszSeparated || iMaxLine <= 0 || iLineSize <= 0) return 0;  // guard de port

    const size_t width = (size_t)(iLineSize - 1);
    size_t rewind = (size_t)(iLineSize / 2);
    if (rewind > 10) rewind = 10;

    const char* rest = lpszText;
    int iLine = 0;
    while (true) {
        char *pDst = lpszSeparated + (size_t)iLine * (size_t)iLineSize;
        size_t take = TextEngine::FitLineBreak(rest, width);
        if (strlen(rest) > width && (take == 0 || width - take + 1 >= rewind))
            take = TextEngine::FitBytes(rest, width);
        if (take == 0 && rest[0])
            take = TextEngine::NextCluster(rest, 0);   // un cluster mas ancho que la linea
        size_t copy = take < width ? take : width;
        while (copy > 0 && (rest[copy - 1] == '\n' || rest[copy - 1] == '\r')) --copy;
        memcpy(pDst, rest, copy);
        pDst[copy] = 0;
        rest += take;
        if (!rest[0] || iLine >= iMaxLine - 1) break;
        ++iLine;
    }
    return iLine + 1;
}




// RenderCenterText @ 0x00514270 (18 lines) — Draw horizontally centered text
// Measures text width via GDI, converts to 640-based virtual coords, centers.
void __cdecl RenderCenterText(int x, int y, char *text) {
    int len = Platform::TextLength(text);
    SIZE sz;
    gFont.MeasureText(gFont.GetTextDC(), text, len, &sz);
    // Convert pixel width to virtual 640-wide coords, halve for centering
    int halfWidth = (int)((unsigned int)(sz.cx * 0x280) / (unsigned int)gWindow.GetWidth()) >> 1;
    RenderText(x - halfWidth, y, text, 0, 0, NULL);
}

// ClearNoticeStub — NOT a real function entry (falls mid-CreateOkMessageBox @ 0x0051D6F0)
// Kept as no-op stub; real init logic is in CreateOkMessageBox/InitGame.
void __cdecl ClearNoticeStub(void) {}

// ClearWhisperIDStub — NOT a real function entry (falls mid-FUN_004824c0 item slot lookup)
// Kept as no-op stub; address was incorrectly identified as function start.
void __cdecl ClearWhisperIDStub(void) {}

// ItemSlotLookup_MidFunctionStub - NOT a real function entry (also mid-FUN_004824c0)
// Kept as no-op stub.
// IDA: Fn_004827a0
void __cdecl ItemSlotLookup_MidFunctionStub(void) {}

// InitPartyListStub — NOT a real function entry (falls mid-ReceiveTradeExit @ 0x004337F0)
// Kept as no-op stub.
void __cdecl InitPartyListStub(void) {}

// RenderText @ 0x0047F650 — same address as UI_RenderText (Chat_DrawEntry).
// IDA's canonical name for that function IS "RenderText"; our codebase
// labels it Chat_DrawEntry but it is the universal text-draw used everywhere
// (HUD, error messages, inventory tooltips). Without this alias all the
// HUD_Pass3/6 RenderText() calls were silently no-op'd → invisible labels
// on stat panels, inventory headers, party UI, etc.
void __cdecl RenderText(int x, int y, char *text, int p1, int p2, void *p3) {
    (void)p3;  // matches "extra" stack arg, unused by the underlying call
    UI_RenderText((undefined4)x, (undefined4)y, (LPCSTR)text,
                 (LPSIZE)(uintptr_t)p1, (char)p2, (undefined4)0);
}

// ═══════════════════════════════════════════════════════════════════════════════

// UI_LegacyWidgets.cpp


// SMD2BMDModel @ 0x0040BBA0 (~226 lines) — Convert parsed SMD data into BMD model structure
void __cdecl SMD2BMDModel_stub(int ID, int Actions) {
    (void)ID; (void)Actions;
    // Models[ID]: set node/mesh counts, alloc bones(count*0x8C), sub-meshes(count*0x28)
    // Per sub-mesh: copy vertices, normals, UVs, material names from parsed buffers
}

// SMD2BMDAnimation @ 0x0040BF50 (~98 lines) — Convert SMD skeleton frames to BMD animation
void __cdecl SMD2BMDAnimation_stub(int ID, bool LockPosition) {
    (void)ID; (void)LockPosition;
    // Per bone: alloc pos/rot/quat arrays, copy from skeleton data, euler->quat
    // Compute root motion deltas; action_index++
}







// DSBuffer_Deinit @ 0x0040DBA0 (~62 lines) — UI widget destructor (type A, vtable 0x552668)
void __fastcall DSBuffer_Deinit(void* param_1) { (void)param_1; }

// STUBS FANTASMA — NO SON LA IMPLEMENTACIÓN VIVA.
// UI_RenderPopupButtonsA / UI_RenderPopupButtonsB son el render de los 3 botones popup del
// ChatListBox.  Están PORTADOS en src/ChatListBox.cpp como
// ChatLB_DrawButton / ChatLB_renderFooter (slot 24 de la vtable, al que IDA
// llega por el thunk sub_40D600); el slot 22 (sub_40CE20, ChatLB_renderBg)
// también usa ChatLB_DrawButton.  Estos dos cuerpos quedan vacíos porque no
// los llama nadie.
void __stdcall UI_RenderPopupButtonsA(int p1, int p2, float p3, float p4, float p5, float p6, DWORD p7, int p8) {
    (void)p1; (void)p2; (void)p3; (void)p4; (void)p5; (void)p6; (void)p7; (void)p8;
}
void __fastcall UI_RenderPopupButtonsB(int param_1) { (void)param_1; }

// UI_CheckMouseScrollTitle @ 0x0040E230 (~57 lines) — UI widget: check mouse in scroll/title area
int __fastcall UI_CheckMouseScrollTitle(int param_1) { (void)param_1; return 0; }

// UI_ProcessScrollbarInput @ 0x0040E400 (~69 lines) — UI widget: scrollbar + option button input
int __fastcall UI_ProcessScrollbarInput(int* param_1) { (void)param_1; return 1; }

// Chat_ParsePathComponents @ 0x0040E5B0 (~129 lines) — Chat: parse message into path components
void __fastcall Chat_ParsePathComponents(void* ecx, void* /*edx*/, char* param_1) {
    (void)ecx; (void)param_1;
}

// Chat_JoinPathComponents @ 0x0040E780 (~96 lines) — Chat: reassemble path components into string
void __fastcall Chat_JoinPathComponents(void* ecx, void* /*edx*/, char* param_1) {
    (void)ecx; (void)param_1;
}

// DSBufferB_Deinit @ 0x0040EAE0 (~62 lines) — UI widget destructor (type B, vtable 0x552760)
void __fastcall DSBufferB_Deinit(void* param_1) { (void)param_1; }

// UI_ListTreeWidgetCtor @ 0x0040F730 (~58 lines) — UI list/tree widget constructor
void* __fastcall UI_ListTreeWidgetCtor(void* param_1) { return param_1; }

// UI_ListClearItems @ 0x0040F860 (~55 lines) — UI list widget: clear items
void __fastcall UI_ListClearItems(void* param_1) { (void)param_1; }

// UI_ListWidgetDtor @ 0x0040F950 (~97 lines) — UI list widget destructor
void __fastcall UI_ListWidgetDtor(void* param_1) { (void)param_1; }

// Text_RenderLine @ 0x0040FB70 (~65 lines) — Text render: single line with alignment
float __fastcall Text_RenderLine(void* ecx, void* /*edx*/, int p2, int p3, char* p4,
                              int p5, LONG p6, int p7, DWORD p8, int p9) {
    (void)ecx; (void)p2; (void)p3; (void)p4; (void)p5; (void)p6; (void)p7; (void)p8; (void)p9;
    return 0.0f;
}

// ═══════════════════════════════════════════════════════════════════════════════
// END BATCH 14
// ═══════════════════════════════════════════════════════════════════════════════

// ═══════════════════════════════════════════════════════════════════════════════
// BATCH 15 — Font/Text rendering, BST (red-black tree) cache, KillGLWindow,
//            GenerateCheckSum, DestroyWindow, WinMain (0x0041E8A0 variant)
// ═══════════════════════════════════════════════════════════════════════════════

// Font_RenderText @ 0x0040FCD0 (~305 lines) — Font_RenderText: render string to GL texture,
// measures text extent, clears pixel buffer, calls TextOutA, builds GL tex via glTexImage2D,
// inserts into BST cache (red-black tree) keyed by first-4-byte checksum.
void __cdecl Font_RenderText(void* self, byte* param_1, int param_2, LONG param_3, int param_4) {
    (void)self; (void)param_1; (void)param_2; (void)param_3; (void)param_4;
}

// Font_SetColorCode @ 0x004102E0 (~58 lines) — Font_SetColorCode: interprets color-code byte
// (0xF0..0xF8, 1, 0xF4) and writes foreground/background DWORD colors into per-segment
// slot at this+0x2C + param_1*0x10.  Used by chat color markup (\x02 escape).
void __cdecl Font_SetColorCode(void* self, int param_1, unsigned char param_2) {
    (void)self; (void)param_1; (void)param_2;
}

// Font_ParseColorMarkup @ 0x004104B0 (~111 lines) — Font_ParseColorMarkup: scans string for \x02
// escape codes, builds segment table (up to 0x11 segments) at this+0x24, strips markup
// bytes from output, measures each segment via GetTextExtentPointA. Calls Font_SetColorCode
// per segment.
// Font_ParseColorMarkup (IDA-activated)
void __cdecl Font_ParseColorMarkup(void *self, char *Source)
{
  DWORD *cx; // edx
  int v3; // ebx
  int v4; // ecx
  int v5; // esi
  int v6; // edi
  int v7; // eax
  int v8; // esi
  int v9; // edx
  int v10; // ecx
  char v11; // al
  LONG *v12; // esi
  int v13; // ecx
  LONG v14; // eax
  DWORD *v15; // [esp+10h] [ebp-110h]
  struct tagSIZE sz; // [esp+14h] [ebp-10Ch] BYREF
  int v17; // [esp+1Ch] [ebp-104h]
  char Destination[253]; // [esp+20h] [ebp-100h] BYREF
  short v19; // [esp+11Dh] [ebp-3h]
  char v20; // [esp+11Fh] [ebp-1h]
  const uintptr_t selfAddr = (uintptr_t)self;

  cx = (DWORD *)selfAddr;
  if ( Source )
  {
    v3 = 0;
    memset((void *)(selfAddr + 36), 0, 0xA0u);
    v4 = strlen(Source);
    v5 = 0;
    v17 = v4;
    if ( v4 > 0 )
    {
      v6 = 0;
      v15 = cx + 9;
      do
      {
        if ( v6 >= 18 )
        {
          break;
        }
        if ( Source[v5] == 2 )
        {
          v7 = v5 - v6;
          ++v5;
          *v15 = v7;
          Font_SetColorCode(cx, v3, Source[v5]);
          cx = (DWORD *)selfAddr;
          v4 = v17;
          ++v3;
          v6 += 2;
          v15 += 4;
        }
        ++v5;
      }
      while ( v5 < v4 );
    }
    cx[49] = v3;
    if ( v3 )
    {
      memset(Destination, 0, sizeof(Destination));
      v19 = 0;
      v20 = 0;
      strncpy(Destination, Source, sizeof(Destination) - 1);
      v8 = v17;
      memset(Source, 0, 0x100u);
      v9 = 0;
      v10 = 0;
      if ( v17 > 0 )
      {
        do
        {
          if ( v9 >= v8 )
          {
            break;
          }
          v11 = Destination[v10];
          if ( v11 == 2 )
          {
            ++v10;
          }
          else
          {
            Source[v9++] = v11;
          }
          ++v10;
        }
        while ( v10 < v8 );
      }
      if ( v3 > 0 )
      {
        v12 = (LONG *)(selfAddr + 40);
        do
        {
          v13 = *(v12 - 1);
          sz.cx = 0;
          sz.cy = 0;
          gFont.MeasureText(gFont.GetTextDC(), Source, v13, &sz);
          v14 = sz.cx;
          if ( sz.cx )
          {
            v14 = sz.cx - 1;
          }
          *v12 = v14;
          v12 += 4;
          --v3;
        }
        while ( v3 );
      }
    }
  }
}


// Font_BuildColorBitmap @ 0x004105F0 (~55 lines) — Font_BuildColorBitmap: reads ppvBits pixel buffer
// (DAT_005590bc stride * 0x100 * 3 bpp), maps white(0xFF) pixels to m_dwTextColor and
// non-white to m_dwBackColor, applying per-segment color overrides from the segment table.
// Output goes to param_1 as DWORD array 0x100 wide per row.
void __cdecl Font_BuildColorBitmap(void* self, DWORD* param_1, int param_2, int param_3, int param_4) {
    (void)self; (void)param_1; (void)param_2; (void)param_3; (void)param_4;
}

// Font_CacheLookupAndRender @ 0x004106D0 (~110 lines) — Font_CacheLookupAndRender: looks up cached text
// entry by first-4-byte checksum + string match + color match. If found, decrements age
// counter and calls Font_RenderCachedBitmap (RenderBitmap) per texture page. Returns 1 on hit, 0 miss.
int __cdecl Font_CacheLookupAndRender(void* self, byte* param_1, int param_2, int param_3, float param_4) {
    (void)self; (void)param_1; (void)param_2; (void)param_3; (void)param_4;
    return 0;
}

// Font_RenderCachedBitmap @ 0x004108B0 (~19 lines) — Font_RenderCachedBitmap: clamps X to [0,WindowWidth-w],
// calls RenderBitmap with DAT_055c9b90 texture handle, screen coords, and UV from Bitmaps[8..9].
void __stdcall Font_RenderCachedBitmap(int param_1, int param_2, int param_3, int param_4) {
    (void)param_1; (void)param_2; (void)param_3; (void)param_4;
}












// KillGLWindow @ 0x00412AF0 (~35 lines) — Releases OpenGL context (wglMakeCurrent(NULL),
// wglDeleteContext), deletes font DC, releases g_hDC via ReleaseDC, restores display
// settings via ChangeDisplaySettingsA(NULL), shows cursor.
void KillGLWindow(void) {
    // Already implemented in WinMain.cpp as OpenGL_Release
}

// GenerateCheckSum @ 0x00412D50 (~36 lines) — Computes a DWORD checksum over a byte buffer:
// iterates 4 bytes at a time, applies XOR/ADD/shift based on (wKey + i/4) % 3, then
// scrambles with right-shift by ((i/4) & 0xF) + 3. Used for packet integrity.
DWORD __cdecl GenerateCheckSum(BYTE* pbyBuffer, DWORD dwSize, WORD wKey) {
    DWORD uVar5 = (DWORD)wKey << 9;
    DWORD uVar4 = 0;
    DWORD uVar2 = (DWORD)wKey;
    while (uVar4 <= dwSize - 4) {
        DWORD uVar1 = *(DWORD*)(pbyBuffer + uVar4);
        DWORD uVar3 = (uVar2 + (uVar4 >> 2)) % 3;
        if (uVar3 == 0) {
            uVar5 = uVar5 ^ uVar1;
        } else if (uVar3 == 1) {
            uVar5 = uVar5 + uVar1;
        } else if (uVar3 == 2) {
            uVar5 = (uVar5 << ((unsigned char)(uVar1 % 0xB))) ^ uVar1;
        }
        uVar5 = uVar5 ^ ((uVar5 + uVar2) >> (((BYTE)(uVar4 >> 2) & 0xF) + 3));
        uVar4 += 4;
    }
    return uVar5;
}

// Game_DestroyWindow @ 0x004145C0 (IDA `DestroyWindow`, 1039 bytes) — la limpieza
// de salida.  Su unico llamador es el final de WinMain (0x42207B), despues del
// bucle de mensajes.
//
// Se porta SOLO lo que tiene efecto observable o es trivialmente seguro.  Lo
// que sigue queda fuera A PROPOSITO:
//
//  - Los dos bloques de hash-table (re-encriptado de SkillAttribute y de
//    CharacterMachine): anti-tamper, fuera por politica del proyecto.
//
//  - `SystemParametersInfoA(SPI_SETSCREENSAVEACTIVE, g_iScreenSaverOldValue, 0, 0)`
//    y el `SystemParametersInfoA(0x61, 0, ...)`.  **Portarlos seria un bug, no
//    una mejora**: el lado de ARRANQUE que guarda el valor viejo es el port de
//    IDA gated por `IDA_PORT_00422074`, que nunca se compila (quedo en
//    docs/codigo-muerto/ida-ports/FUN_00422074.cpp del tag 0.97.21), asi que nunca
//    desactivamos el salvapantallas y `g_iScreenSaverOldValue` vale 0.
//    Restaurar ese 0 le DESACTIVARIA el salvapantallas al usuario de forma
//    permanente.  Si algun dia se porta ese arranque, estas dos lineas vuelven
//    junto con el.
//
//  - Los frees masivos (`BMD::Release` de los modelos 160..962, `UnloadImage`
//    de las 1450 texturas, ModelsDump, RendomMemoryDump, SkillAttribute,
//    CharacterMachine, GateAttribute).  El proceso termina inmediatamente
//    despues, asi que el SO los reclama igual; y nuestros pools no tienen los
//    mismos tamanos que el binario, con lo cual un recorrido a ciegas puede
//    crashear al cerrar.  Un crash de salida es peor que una limpieza que no
//    hace falta.
//
//  - `g_pRenderText`: en este arbol es un objeto stub (`g_RenderTextStubObj`),
//    no un objeto con vtable real, asi que no tiene destructor que llamar.
void Game_DestroyWindow(void) {
    // Fuentes GDI (IDA L1-12).
    gFont.Release();

    // Los dos widgets de lista, por el slot 0 de su vtable con flag 1
    // ("scalar deleting destructor": ademas libera la memoria).  IDA L~200.
    typedef void (__fastcall *FnDtor)(DWORD*, int /*edx*/, char);
    if (ChatHistoryWidget) {
        DWORD* obj = (DWORD*)ChatHistoryWidget;
        void** vt  = ChatWidget_GetVTable(obj);
        if (vt && vt[0]) ((FnDtor)vt[0])(obj, 0, 1);
        ChatHistoryWidget = 0;
    }
    if (WhisperChatWidget) {
        DWORD* obj = (DWORD*)WhisperChatWidget;
        void** vt  = ChatWidget_GetVTable(obj);
        if (vt && vt[0]) ((FnDtor)vt[0])(obj, 0, 1);
        WhisperChatWidget = 0;
    }

    // Corta la música (IDA cerraba acá la ventana de MuPlayer.exe; ahora el
    // reproductor es CSound, dentro del cliente).
    gSound.Shutdown();
}

// WinMain @ 0x0041E8A0 (~1493 lines) — This is the ACTUAL WinMain entry point.
// Already fully documented in src/WinMain.cpp at 0x0041FC00.
// Address 0x0041E8A0 is the Ghidra-identified start including anti-tamper preamble.
// No separate stub needed — covered by existing WinMain implementation.

// ═══════════════════════════════════════════════════════════════════════════════
// END BATCH 15
// ═══════════════════════════════════════════════════════════════════════════════

// ─────────────────────────────────────────────────────────────────────────────
// Sistema de tela (capa del MG) — destructores.
//
// Las vtables se leyeron del binario original (`Cliente armado/main.exe`,
// MD5 eb95ac0785e40a7ad60c9ddb5d8bef34), porque su contenido es data y no
// aparece en los decompiles:
//     off_552520  (widget) = { 0x0045AAA0, 0x00408780, 0x004089B0, 0x00408FF0 }
//     ClothNodeVtable (nodo)  = { 0x00408680 }
// ─────────────────────────────────────────────────────────────────────────────

void __cdecl    ClothNode_Dtor(void *_this);   // dtor de nodo   (0x407970, __cdecl)

// ClothNode_ScalarDtor @ 0x00408680 (IDA: Fn_00408680) - dtor "scalar deleting" del NODO (vtable[0] de
// ClothNodeVtable). Port FIEL de IDA `sub_408680`:
//   flags & 2 → array: el count vive en el DWORD previo al puntero, y se
//               destruye hacia atrás (`eh vector destructor iterator`).
//   flags & 1 → además libera la memoria.
// El iterador se despliega inline porque los dtors de elemento de las dos
// clases tienen convenciones distintas (__cdecl acá, __fastcall en el widget).
void __cdecl ClothNode_ScalarDtor(void *_this, char flags)
{
    char *lpMem = (char *)_this;
    if (!lpMem) return;
    if (flags & 2) {
        int count = *((int *)lpMem - 1);
        for (int i = count - 1; i >= 0; --i) ClothNode_Dtor(lpMem + sizeof(ClothNode) * i);
        if (flags & 1) operator_delete((unsigned char *)(lpMem - 4));
    } else {
        ClothNode_Dtor(lpMem);
        if (flags & 1) operator_delete((unsigned char *)lpMem);
    }
}

// FUN_0045aaa0 @ 0x0045AAA0 — dtor "scalar deleting" del WIDGET de tela
// (vtable[0] de off_552520). Igual, con stride 0x54 y dtor `sub_408070`.
void __fastcall FUN_0045aaa0_impl(void *_this, char flags)
{
    char *lpMem = (char *)_this;
    if (!lpMem) return;
    if (flags & 2) {
        int count = *((int *)lpMem - 1);
        for (int i = count - 1; i >= 0; --i) SoundWidget_Deinit(lpMem + sizeof(ClothWidget) * i);
        if (flags & 1) operator_delete((unsigned char *)(lpMem - 4));
    } else {
        SoundWidget_Deinit(lpMem);
        if (flags & 1) operator_delete((unsigned char *)lpMem);
    }
}

// UI_LegacyWidgetSystem.cpp

void __fastcall FUN_0045aaa0_impl(void *_this, char flags);
void __cdecl    ClothNode_ScalarDtor(void *_this, char flags);

// -- Declaraciones de funciones definidas en otros modulos ------------------
// Cloth_Integrate esta en Physics/Cloth_Simulation.cpp y Cloth_Solve en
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


// Widget / skill-beam system
// Widget_Release @ 0x004086E0 — Widget_Release(widget_ptr) [__fastcall]
// Releases a widget/beam linked-list container.  Clean decompile, 35 lines, __fastcall(int).
// Logic:
//   1. Walk forward-linked list from *(int**)(param1+0x4c)+8 to sentinel *(param1+0x50):
//      for each node: if node->vtable != 0, call vtable[0](1)  (decref child)
//   2. Clear back-pointer: *(*(param1+0x50)+4)+8 = 0
//   3. Free all list nodes (operator_delete each)
//   4. Relink sentinel: head->prev = param1+0x4c, tail->next = param1+0x50
//   5. *(param1+0x48) = 0  (count = 0)
//   6. operator_delete(*(param1+0x3c))  (free internal buffer)
//   7. if *(param1+0x34) != 0: call vtable[0](3) on it  (parent release)
//   8. Widget_NodeInit(param1)  (base widget destructor — not declared)
// Widget_NodeInit @ 0x004080F0 — Widget_NodeInit
// Zeros all node fields and sets the four scale floats to 1.0f.
void __cdecl Widget_NodeInit(void* widget)
{
    ClothPresentation_Forget(widget);
    ClothWidget& w = ClothSystem(widget);
    w.Owner = nullptr;
    w.Bone = w.FrontTexture = w.BackTexture = 0;
    w.Flags = 0;
    w.OriginU = w.OriginV = 0;
    w.Width = w.Height = 1;
    w.Columns = w.Rows = w.NodeCount = 0;
    w.Nodes = nullptr;
    w.SpringCount = 0;
    w.Springs = nullptr;
    w.StepU = w.StepV = 1;
}

// Widget_Release @ 0x004086E0 — Widget_Release(widget, 0, 0)
// Iterates linked list at (*(widget+0x4c)+8), calls vtable[0](1) on each node,
// frees list nodes, relinks head/tail sentinels, zeroes count, frees buffer at
// widget+0x3c, calls vtable[0](3) on widget+0x34, then calls Widget_BaseRelease.
void __cdecl Widget_Release(void* param_1, int, int) {
    ClothWidget& w = ClothSystem(param_1);
    ClothLink* entry = w.Head->Next;
    if (entry != w.Tail) {
        do {
            if (!entry) break;
            if (entry->Value) {
                void** vt = entry->Value->VTable;
                if (vt) reinterpret_cast<void (__cdecl *)(void*,char)>(vt[0])(entry->Value,1);
            }
            entry = entry->Next;
        } while (w.Tail != entry);
    }
    w.Tail->Previous->Next = nullptr;
    entry = w.Head->Next;
    while (entry) {
        ClothLink* next = entry->Next;
        operator_delete(entry);
        entry = next;
    }
    w.Head->Next = w.Tail;
    w.Tail->Previous = w.Head;
    w.AnchorCount = 0;
    operator_delete(w.Springs);
    if (w.Nodes) ClothNode_ScalarDtor(w.Nodes,3);
    Widget_NodeInit(param_1);
}

// IDA: Widget_CtorBase (0x00407FE0)
// Widget_CtorBase: allocate and cross-link two doubly-linked-list
// sentinel nodes, zero the count field, set vtable, then zero all widget node fields.
// List layout at param_1: [+0x4c]=head_sentinel*, [+0x50]=tail_sentinel*, [+0x48]=count.
// Sentinel node (0xc bytes): [+0]=unused, [+4]=prev, [+8]=next.
// Initially: head->+8 = tail; tail->+4 = head (empty list).
// Vtable de la tela (off_552520, leída del binario original):
//     { 0x0045AAA0, 0x00408780, 0x004089B0, 0x00408FF0 }
// El slot 0 (dtor) se llama directo en este build. Los slots 1 y 2 los invoca
// `sub_408CB0` en cada tick de simulación: 1 = re-fijar la fila superior al
// hueso (Cloth_PinTopRow), 2 = repartir viento/gravedad (Cloth_Wind).
void __cdecl Cloth_PinTopRow(void* widget, float (*Matrix)[4]);
void __cdecl Cloth_Wind(void *_this);
static void __cdecl Cloth_VSlot0(int a)  { (void)a; }  // dtor: se llama directo
static void *g_ClothVTable[4] = {
    (void *)Cloth_VSlot0,  (void *)Cloth_PinTopRow,
    (void *)Cloth_Wind,  (void *)BMD_RenderMesh
};

void* __fastcall Widget_CtorBase(void *param_1)
{
    ClothWidget& w = ClothSystem(param_1);
    auto* head = static_cast<ClothLink*>(operator_new(sizeof(ClothLink)));
    if (head) { head->Previous = nullptr; head->Next = nullptr; }
    w.Head = head;
    auto* tail = static_cast<ClothLink*>(operator_new(sizeof(ClothLink)));
    if (tail) { tail->Previous = nullptr; tail->Next = nullptr; }
    w.Tail = tail;
    if (head) head->Next = tail;
    if (tail) tail->Previous = head;
    w.AnchorCount = 0;
    w.VTable = g_ClothVTable;
    Widget_NodeInit(param_1);
    return param_1;
}

// L_YGXPAXIHP6EX0_Z1_Z @ 0x00541EC1 — Array_Construct(arr, elem_size, count, ctor): calls __fastcall ctor(elem) for each element.
void __cdecl L_YGXPAXIHP6EX0_Z1_Z(void *arr, int elem_size, int count, void *ctor) {
    typedef void* (__fastcall *CtorFn)(void*);
    CtorFn fn = (CtorFn)ctor;
    char *p = (char*)arr;
    for (int i = 0; i < count; i++, p += elem_size)
        fn(p);
}
// Forward declarations — physics helpers defined in VerletNode section below
void  __fastcall SpringNode_Ctor(void *node);   // ctor (thiscall en el original: arg en ECX)  // IDA-port: void return
void  __fastcall SpringNode_SetPos(void *node, float x, float y, float z, int pinned);
void  __fastcall SpringNode_GetPos(void *node, float *out);
float __fastcall SpringNode_Delta(void *nodeA, uintptr_t nodeB_ptr, float *out_delta);
void  __fastcall Spring_StoreEdge(void *sys, int idx, short na, short nb, float rest_scaled, float dist, BYTE flags);
DWORD* __cdecl   ClothAnchor_Ctor(DWORD *node); // IDA-port: returns this
void  __fastcall ClothAnchor_SetParams(void *node, float p1, float p2, float p3, float radius, int boneIdx);


// IDA: Widget_CheckState (0x00408900)
// Widget_CheckState(widget, hash, flags)
// __thiscall in original (this=widget via ECX). Calls Sound_UpdateChannel3D_Tick
// (sub_408940) `flags` times; returns 0 if any fails, 1 if all pass.
// Port FIEL de IDA `sub_408900` (Hex-Rays perdió el `this`, que viaja en ECX):
//     v2 = 0;
//     if (a2 <= 0) return 1;
//     while (sub_408940(a1)) { if (++v2 >= a2) return 1; }
//     return 0;
// `hash` son los BITS del dt (0x3ba3d70a = 0.005f) y `flags` el nº de
// iteraciones.
int __cdecl Sound_UpdateChannel3D_Tick(int *param_1, float dt);
int __cdecl Widget_CheckState(void *widget, unsigned int hash, int flags) {
    if (!widget || flags <= 0) return 1;
    float dt; memcpy(&dt, &hash, 4);
    ClothPresentation_Before(widget);
    int it = 0;
    while (Sound_UpdateChannel3D_Tick(static_cast<int*>(widget), dt)) {
        if (++it >= flags) { ClothPresentation_After(widget); return 1; }
    }
    ClothPresentation_Forget(widget);
    return 0;
}
// GridSpring_Create @ 0x00408130 — GridSpring_Create: builds cols×rows cloth spring system.
// Params: widget=system, entity=owner, p3=source bone index, p4/uRange,
//         p5/vRange, p6=grid columns, p7=grid rows, p8/uRange2,
//         p9/vOrigin, ta/type, tb=bone-data index, flags=flag_mask.
// Layout mirrors SpringMesh_Create: +4..+44 store params, +30=node_count, +34=node_array*, +38=spring_count, +3c=spring_array*.
// Nodes initialized from bone transform if entity+0x114 != 0, else from grid coords.
// Springs: vertical edges (col-to-col+W), horizontal (col-to-col+1), and diagonal shear springs.
void __cdecl GridSpring_Create(void *widget, OBJECT* entity, int p3, float p4, float p5,
                          int p6, int p7, float p8, float p9, int ta, int tb, int flags)
{
    ClothPresentation_Forget(widget);
    char *thiz = (char*)widget;
    ClothSystem(thiz).Owner = entity;
    ClothSystem(thiz).BackTexture = tb;
    // IDA `sub_408130` L78-89:
    //     this[6] (+0x18) = a4
    //     this[7] (+0x1C) = a5
    //     this[8] (+0x20) = a8   (ANCHO de la grilla)
    //     this[9] (+0x24) = a9
    ClothSystem(thiz).OriginU = *(float*)&p4;   // a4
    ClothSystem(thiz).OriginV = *(float*)&p5;   // a5
    // IDA `sub_408130` L80-90 guarda
    //     this[10] (+0x28) = a6   ← 6º param
    //     this[11] (+0x2c) = a7   ← 7º param
    //     this[12] (+0x30) = a7 * a6
    // El render (sub_408FF0 / sub_4091D0) lee +0x28 y +0x2c.
    ClothSystem(thiz).Columns = p6;             // cols
    int node_count = p6 * p7;
    ClothSystem(thiz).Bone = p3;
    ClothSystem(thiz).Rows = p7;             // rows
    ClothSystem(thiz).FrontTexture = ta;
    ClothSystem(thiz).Width = p8;             // a8 — ancho de la grilla
    ClothSystem(thiz).Flags |= (unsigned int)flags;
    ClothSystem(thiz).Height = *(float*)&p9;   // vOrigin

    ClothSystem(thiz).NodeCount = node_count;

    // allocate node array (same pattern as SpringMesh_Create)
    int *raw = (int*)operator_new(node_count * sizeof(ClothNode) + 4);
    ClothNode *nodes;
    if (raw == NULL) {
        nodes = NULL;
    } else {
        nodes = reinterpret_cast<ClothNode*>(raw + 1);
        *raw  = node_count;
        ClothConstruct(nodes, node_count, SpringNode_Ctor);
    }
    ClothSystem(thiz).Nodes = nodes;

    // spring count: (rows-1)*cols + (cols-1)*rows horizontal+vertical connections (×2)
    int sc = (p3 - 1) * p6 + (p3 - 1) * p3;  // per Ghidra: (cols-1)*rows + (cols-1)*cols — approximate
    {
        int W = ClothSystem(thiz).Columns;   // rows stored at +28
        int H = ClothSystem(thiz).Rows;   // cols stored at +2c
        sc = (H - 1) * W + (W - 1) * H;
    }
    ClothSystem(thiz).SpringCount = sc * 2;

    void *springs = operator_new(sc * 0x20);
    ClothSystem(thiz).Springs = static_cast<ClothSpring*>(springs);

    // cell spacing
    int W = ClothSystem(thiz).Columns;   // rows
    int H = ClothSystem(thiz).Rows;   // cols
    float cellU = ClothSystem(thiz).Width / (float)(W - 1);
    float cellV = ClothSystem(thiz).Height / (float)(H - 1);
    ClothSystem(thiz).StepU = cellU;
    ClothSystem(thiz).StepV = cellV;

    // IDA `sub_408130` first builds the orientation from the owner's angles,
    // then replaces only matrix[3], matrix[7] and matrix[11] with the source
    // bone translation.  Copying the full bone matrix changes the grid's
    // rotation basis and makes broad cloth surfaces shear/stretch.
    float local_3c[12] = {};
    OBJECT* entity_ptr = ClothSystem(thiz).Owner;
    AngleMatrix(entity_ptr->Angle, (float (*)[4])local_3c);
    const auto* boneBase = entity_ptr->BoneMatrices;
    if (boneBase) {
        const float *bone = reinterpret_cast<const float*>(boneBase + p3);
        local_3c[3]  = bone[3];
        local_3c[7]  = bone[7];
        local_3c[11] = bone[11];
    }

    // init node positions
    const auto* has_bone = entity_ptr->BoneMatrices;

    for (int row = 0; row < H; row++) {
        float scaleU = cellU;
        float uOrig  = ClothSystem(thiz).Width;

        // flag-based UV scale (from Ghidra conditional at +0x14 bits 2-3)
        if ((ClothSystem(thiz).Flags & 0xc) == 4) {
            float t = ((float)row * ClothGridUvScale) / (float)(H - 1) + 0.6f;
            uOrig  = t * ClothSystem(thiz).Width;
            scaleU = uOrig / (float)(W - 1);
        }

        float vOffset = -((float)row * cellV);
        float halfU   = uOrig * HalfScale;

        for (int col = 0; col < W; col++) {
            float lx = (float)col * scaleU - halfU;
            float ly = 20.0f;
            if ((ClothSystem(thiz).Flags & 3) == 1) {
                float frac = fabsf((float)col / (float)(W - 1) - HalfScale);
                frac += frac;
                ly = 20.0f - frac * frac * 10.0f;
            }
            float lz = vOffset;

            float nx, ny, nz;
            if (has_bone == 0) {
                nx = lx; ny = ly; nz = lz;
            } else {
                float out_pos[3] = {lx, ly, lz};
                float out_col[4] = {0};
                BMD_TransformPosition(static_cast<void*>(AsModel(ModelsBase) + entity_ptr->Type),
                             local_3c, out_pos, out_col, '\x01');
                // BMD__TransformPosition LEE del 3er arg (Pos) y ESCRIBE en el 4º
                // (WorldPos): el resultado transformado es out_col, no `out_pos`.
                nx = out_col[0]; ny = out_col[1]; nz = out_col[2];
            }

            // IDA `v31 = v30 + i * v29` con v29 = this[10] = W (columnas), no H.
            int ni = W * row + col;
            SpringNode_SetPos(nodes + ni, nx, ny, nz, 0);
        }
    }

    // build spring edges
    // IDA: `if ((this[5] & 0x300) != 256) { v58 = 4; v63 = 1; }`
    //   v58 -> springs VERTICALES (bit 4 = solver de rango, sub_407B90)
    //   v63 -> springs DIAGONALES (bit 1 = solver de igualdad, sub_407C60)
    BYTE vert_flag = (((ClothSystem(thiz).Flags & 0x300) != 0x100)) ? 4 : 0;
    BYTE diag_flag = (((ClothSystem(thiz).Flags & 0x300) != 0x100)) ? 1 : 0;
    int sp = 0;

    for (int row = 0; row < H; row++) {
        for (int col = 0; col < W; col++) {
            int ni = W * row + col;
            short sni = (short)ni;
            float delta[3];
            float dist;

            // vertical spring (row → row+1, same col)
            if (row < H - 1) {
                dist = SpringNode_Delta(nodes + ni,
                                   reinterpret_cast<uintptr_t>(nodes) + (W + ni) * sizeof(ClothNode), delta);
                Spring_StoreEdge(widget, sp, sni, sni + (short)W,
                             dist * 0.8f, dist, (BYTE)(vert_flag | 2));
                sp++;
            }

            // horizontal spring (col → col+1, same row)
            if (col < W - 1) {
                dist = SpringNode_Delta(nodes + ni,
                                   reinterpret_cast<uintptr_t>(nodes) + (ni + 1) * sizeof(ClothNode), delta);
                Spring_StoreEdge(widget, sp, sni, sni + 1,
                             dist * 0.8f, dist, 3);
                sp++;

                // diagonal shear spring down-right (to row+1, col+1)
                if (row < H - 1) {
                    dist = SpringNode_Delta(nodes + ni,
                                       reinterpret_cast<uintptr_t>(nodes) + (ni + 1 + W) * sizeof(ClothNode), delta);
                    Spring_StoreEdge(widget, sp, sni, sni + 1 + (short)W,
                                 dist * 0.8f, dist, diag_flag);
                    sp++;
                }

                // diagonal shear spring up-right (to row-1, col+1)
                if (row > 1) {
                    dist = SpringNode_Delta(nodes + ni,
                                       reinterpret_cast<uintptr_t>(nodes) + (ni - W + 1) * sizeof(ClothNode), delta);
                    Spring_StoreEdge(widget, sp, sni, (short)(sni - (short)W + 1),
                                 dist * 0.8f, dist, diag_flag);
                    sp++;
                }
            }
        }
    }
    ClothSystem(thiz).SpringCount = sp;
    // IDA invokes vtable slot 1 here to pin the top row immediately to the
    // source bone.  The same callback is used by the simulation on later ticks.
    Cloth_PinTopRow(widget, (float (*)[4])local_3c);
}

// Skills / teleport

// UI_PanelInput.cpp
// Hit-tests y entradas de los paneles por mouse: creación de guild, click en
// miembros de party, PIN del baúl, trade, cambio de server y grillas.
extern "C" const char* Guild_GetMarkName(int row);
void Terrain_BeginBufferedPass();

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

// Inventory_DropDispatch @ 0x004DF410 — dispatcher de drop sobre las 4
// inventories abiertas + sell-to-shop + drop-on-ground. Vive en
// `Item/Item_ClickHandler.cpp`.
// Sub-handlers de SecondPassword: funciones de render/tick por frame del
// subsistema del diálogo de 2da contraseña, implementadas a continuación.
static bool GetGuildCreatorOrigin(int& originX, int& originY)
{
    // El scratch del GuildCreator tiene globals propios (no vive en
    // Inventory[32], que es el slot 0 del pool de la tienda del original).
    originX = g_GuildCreatorScratchX;
    originY = g_GuildCreatorScratchY;
    return (originX != 0 || originY != 0);
}

// IDA: sub_4E4760 (0x004E4760) — hit-test del creador de guild.
//   - Chequea GuildCreatorOpened (hover habilitado). Si g_iKeyPadEnable==1: grilla de click para 8 botones
//     (8×0x0F tiles con origen en HudBtn1PosX/20+100), escribe el array GuildMarkGrid con GuildMarkColorIdx.
//   - Segunda pasada: itera los pasos de SourceInvSlot (+0x32 cada uno), los compara con la posición del mouse para encontrar
//     hovered button index, sets DAT_07ea51ed.
//   - SEH + llamadas a UI_SetScene(0x19/0x1c).
void __cdecl GuildCreator_HitTest(void) {
    // El sub_4E4760 de IDA es el hit-test del diálogo GuildCreator (gatea con
    // GuildCreatorOpened, usa Inventory[32].Level/Part como origen del panel).
    // Acá el gate es GuildCreatorOpened (= GuildCreatorOpened) y el origen sale de
    // GetGuildCreatorOrigin (globals propios); sin origen no se hace el
    // hit-test, para que no disparen clicks fantasma del lado izquierdo
    // (x=0..190) con su sonido.
    int originX = 0, originY = 0;
    if (GuildCreatorOpened == '\0' || !GetGuildCreatorOrigin(originX, originY))
        goto LAB_FUN_004e4760_end;

    // Zona de hover del mouse para todo el panel
    if ((int)MouseX >= originX &&
        (int)MouseX <  originX + 0xbe &&
        (int)MouseY >= originY &&
        (int)MouseY <  originY + 0x1b1) {
        MouseOnWindowFlag = 1;
    }

    if (g_iKeyPadEnable == 1) {
        // IDA: GuildCreator_HitTest. La grilla de edición tiene 8 filas de 8 celdas;
        // cada celda conserva un índice de color completo en GuildMarkGrid.
        // La compresión a 32 bytes ocurre únicamente al enviar el paquete 0x55.
        *(DWORD*)(Hero + 0x24) = 0x42e10000;
        const BYTE selectedColor = (BYTE)GuildMarkColorIdx;
        BYTE* const cells = (BYTE*)&GuildMarkGrid;
        for (int row = 0; row < 8; ++row) {
            const int cellY = originY + 100 + row * 15;
            for (int col = 0; col < 8; ++col) {
                const int cellX = originX + 50 + col * 15;
                if ((int)MouseX >= cellX && (int)MouseX < cellX + 15 &&
                    (int)MouseY >= cellY && (int)MouseY < cellY + 15) {
                    const int cellIndex = row * 8 + col;
                    if (MouseLButton != '\0') cells[cellIndex] = selectedColor;
                    if (MouseRButton != '\0') cells[cellIndex] = 0;
                }
            }
        }

        // IDA: GuildCreator_HitTest — paleta 2×8, índice lineal fila*8+col.
        for (int row = 0; row < 2; ++row) {
            const int colorY = originY + 260 + row * 20;
            for (int col = 0; col < 8; ++col) {
                const int colorX = originX + 15 + col * 20;
                if ((int)MouseX >= colorX && (int)MouseX < colorX + 20 &&
                    (int)MouseY >= colorY && (int)MouseY < colorY + 20 &&
                    IsClickPushed()) {
                    MouseLButtonPush = '\0';
                    PlayBuffer(0x19, 0, 0);
                    GuildMarkColorIdx = (char)(row * 8 + col);
                }
            }
        }
    }

    {
        // "OK" button [x+0x14, x+0x5a) x [y+0x15e, y+0x173)
        int iVar8 = MouseX;
        if (originX + 0x14 <= iVar8 &&
            iVar8 < originX + 0x5a &&
            originY + 0x15e <= (int)MouseY &&
            (int)MouseY < originY + 0x173 &&
            IsClickPushed()) {
            MouseLButtonPush = '\0';
            // Este boton — el izquierdo, rect [+20,+90) x [+350,+371) — es el de CREAR:
            // IDA `sub_4E4760` L210 manda aca el **0x55** (PMSG_GUILD_CREATE_RECV); el
            // 0x54 es el del boton derecho.
            //
            //   struct PMSG_GUILD_CREATE_RECV {   // Guild.h:218
            //       PBMSG_HEAD header;   // C1 : 43 : 0x55
            //       char GuildName[8];   // +3
            //       BYTE Mark[32];       // +11
            //   };
            //
            // `g_iKeyPadEnable` (= g_iKeyPadEnable, 0x7EAA144) distingue DOS MODOS del
            // mismo panel, no autoriza nada — `ProtocolCore` L1253-1258:
            //     0x54 recibido -> GuildCreatorOpened=1, g_iKeyPadEnable=0
            //                      (dialogo previo "¿crear guild?", OK/Cancel)
            //     0x55 recibido -> GuildCreatorOpened=1, g_iKeyPadEnable=1
            //                      (UI de creacion: nombre + marca)
            // y cada boton cambia de opcode segun el modo (IDA sub_4E4760):
            //     izquierdo: modo 0 -> 0x54 result=1   |  modo 1 -> 0x55 CREAR
            //     derecho:   modo 0 -> 0x54            |  modo 1 -> 0x57 cancelar
            //
            // La rama `== 0` de este gate es la del dialogo previo (manda su 0x54).
            if (g_iKeyPadEnable) {
                if (Chat_ValidateInputCommand()) {
                    // nombre invalido / vacio
                    SetErrorMessage(115);
                } else {
                    // Empaquetado de la marca, fiel a IDA L180-193: 64 celdas de la
                    // grilla 8x8 -> 32 bytes, celda PAR en el nibble alto e IMPAR en el
                    // bajo. `any` replica el flag `v71`: con la marca vacia el original
                    // no manda nada y muestra el error 127.
                    BYTE mark[32];
                    bool any = false;
                    for (int k = 0; k < 64; ++k) {
                        const unsigned char v = (unsigned char)GuildMarkGrid[k];
                        if (k & 1) mark[k >> 1] = (BYTE)(mark[k >> 1] + v);
                        else       mark[k >> 1] = (BYTE)(16 * v);
                        if (v) any = true;
                    }
                    if (!any) {
                        SetErrorMessage(127);
                        PlayBuffer(25, 0, 0);
                    } else {
                        // IDA: strcpy(&dword_7EA51EC, InputText[0])
                        memset(GuildName, 0, sizeof(GuildName));
                        TextEngine::CopyTruncated(GuildName, sizeof(GuildName), (const char*)InputTextBuffers[0]);
            
                        // El rango de guild entero es Encrypt=0 -> C1 plano, y
                        // `gNetwork.SendC1` aplica el mismo chain-XOR sobre 3..len-1
                        // que hace el original.
                        // PMSG_GUILD_CREATE_RECV (0.97.40): GuildName[32], Mark[32].
                        const int NAME = (int)NetText::GuildNameSize;
                        BYTE pkt[3 + NetText::GuildNameSize + 32];
                        memset(pkt, 0, sizeof(pkt));
                        pkt[0] = 0xC1;
                        pkt[1] = (BYTE)sizeof(pkt);
                        pkt[2] = 0x55;
                        NetText::ToServer(pkt + 3, NAME, GuildName);
                        memcpy(pkt + 3 + NAME, mark, 32);
                        gNetwork.SendC1(pkt, (int)sizeof(pkt));

                        // IDA: GuildCreator_HitTest cae al cierre común inmediatamente
                        // después de encolar 0x55: limpia el input, cierra el
                        // editor y reinicia el intervalo de mouse 0/6.
                        GuildCreator_CloseFromResult();
                        PlayBuffer(28, 0, 0);
                        MoveDebounceCounter = 0;
                        MouseUpdateTimeMax = 6;
                    }
                }
            } else {
                // Modo 0 = dialogo previo "¿crear guild?": el boton izquierdo
                // responde 0x54 con result=1 (PMSG_GUILD_MASTER_OPEN_RECV). El
                // server valida nivel y resets (Guild.cpp:37-45) y, si pasa,
                // contesta el 0x55 que abre la UI de creacion.
                // IDA: C1:04:54:01 confirma la pregunta previa al Guild Master.
                {
                    const BYTE pkt[4] = { 0xC1, 0x04, 0x54, 0x01 };
                    gNetwork.SendC1(pkt, sizeof(pkt));
                }
            }
            PlayBuffer(0x19, 0, 0);
        }
    }

    // "Cancel" button [x+0x64, x+0xaa) x [y+0x15e, y+0x173)
    {
        int iVar8 = MouseX;
        if (originX + 100 <= iVar8 &&
            iVar8 < originX + 0xaa &&
            originY + 0x15e <= (int)MouseY &&
            (int)MouseY < originY + 0x173 &&
            IsClickPushed()) {
            MouseLButtonPush = '\0';
            if (g_iKeyPadEnable == 0) {
                // IDA: C1:04:54:00 cancela la pregunta previa al Guild Master.
                const BYTE pkt2[4] = { 0xC1, 0x04, 0x54, 0x00 };
                gNetwork.SendC1(pkt2, sizeof(pkt2));
            } else {
                // IDA: C1:03:57 cancela el editor y libera INTERFACE_GUILD_CREATE.
                const BYTE pkt3[3] = { 0xC1, 0x03, 0x57 };
                gNetwork.SendC1(pkt3, sizeof(pkt3));
                *(short*)&((CHARACTER*)(uintptr_t)(Hero))->GuildMarkIndex = (short)0xffff;
            }
            PlayBuffer(0x19, 0, 0);
            // InputTextBuffers es char[10][256] — escribimos el primer byte del slot 0
            // explícitamente. (Los globals 8714/8718 son símbolos separados: también se
            // limpian, para terminar en NUL lo que haya quedado del username.)
            InputTextBuffers[0][0] = 0;
            InputFieldByte2 = 0;
            PinDataBase = 0;
            *(DWORD*)InputTextLengths = 0;
            InputTextMax = 10;
            GuildInputEnable = 0;
            GuildCreatorOpened = '\0';
            g_iKeyPadEnable = 0;
            PlayBuffer(0x1c, 0, 0);
            MoveDebounceCounter = 0;
            MouseUpdateTimeMax = 6;
        }
    }

LAB_FUN_004e4760_end:
    // GuildOpened NPC-window close button
    if (GuildOpened != '\0') {
        // vtable[+0x14] = slot 5 = ChatLB_tick, __fastcall (this en ECX +
        // argumento). Despacharlo como cdecl dejaría ECX con basura y ChatLB_tick
        // leería memoria random como `self[3]` (contador de list1).
        if (WhisperChatWidget && ChatWidget_GetVTable(WhisperChatWidget)) {
            DWORD* obj = (DWORD*)WhisperChatWidget;
            void** vt  = ChatWidget_GetVTable(obj);
            typedef int (__fastcall *FnTick)(DWORD*, int /*edx*/, int);
            ((FnTick)vt[5])(obj, 0, 0);
        }
        if ((int)(GuildListStartXStorage + 0x19) <= (int)MouseX &&
            (int)MouseX < (int)(GuildListStartXStorage + 0x31) &&
            (int)(GuildListStartYStorage + 0x18b) <= (int)MouseY &&
            (int)MouseY < (int)(GuildListStartYStorage + 0x1a3) &&
            IsClickPushed()) {
            MouseLButtonPush = '\0';
            GuildOpened = '\0';
            PlayBuffer(0x19, 0, 0);
            PlayBuffer(0x1c, 0, 0);
            MoveDebounceCounter = 0;
            MouseUpdateTimeMax = 6;
        }
    }
}
// Party_MemberClickHandler @ 0x004E5500 — Party panel input.
// The Party row action is gated by leader/self name matching and emits the
// server-owned delete request.  The close button only closes the panel.
void __cdecl Party_MemberClickHandler(void) {
    if (PartyOpened == '\0' || PartyStartXStorage == 0) return;

    if ((int)MouseX >= (int)PartyStartXStorage &&
        (int)MouseX <  (int)(PartyStartXStorage + 0xbe) &&
        (int)MouseY >= (int)PartyStartYStorage &&
        (int)MouseY <  (int)(PartyStartYStorage + 0x1b1)) {
        MouseOnWindowFlag = 1;
    }

    const char* const heroName = Hero ? EntityName::Get(Hero) : "";
    const bool heroLeads = PartyNumber > 0 && strcmp(Party_GetName(0), heroName) == 0;
    for (int row = 0; row < PartyNumber; ++row) {
        BYTE* const member = Party + row * 36;
        const bool mayRemove = heroLeads || strcmp(Party_GetName(row), heroName) == 0;
        const int rowY = (int)PartyStartYStorage + 55 + row * 35;
        if (mayRemove && (int)MouseX >= (int)PartyStartXStorage + 140 &&
            (int)MouseX < (int)PartyStartXStorage + 164 &&
            (int)MouseY >= rowY && (int)MouseY < rowY + 24 &&
            IsClickPushed()) {
            MouseLButtonPush = '\0';
            PlayBuffer(0x19, 0, 0);
            // The original click gate uses the visual row.  MuEmu validates
            // the wire party number, which is explicitly supplied by 0x42.
            const BYTE pkt[4] = { 0xC1, 0x04, 0x43, member[11] };
            gNetwork.SendC1(pkt, sizeof(pkt));
            return;
        }
    }

    if ((int)MouseX >= (int)(PartyStartXStorage + 0x19) &&
        (int)MouseX <  (int)(PartyStartXStorage + 0x31) &&
        (int)MouseY >= (int)(PartyStartYStorage + 0x18b) &&
        (int)MouseY <  (int)(PartyStartYStorage + 0x1a3) &&
        IsClickPushed()) {

        MouseLButtonPush = '\0';
        PartyOpened = '\0';
        PlayBuffer(0x19, 0, 0);
        PlayBuffer(0x1c, 0, 0);
        MoveDebounceCounter = 0;
        MouseUpdateTimeMax = 6;
    }
}
// IDA: sub_4E5DE0 (0x004E5DE0) — hit-test del panel de personaje.
// Envío del paquete de selección de personaje: por cada uno de los hasta 0x10 botones de personaje de la columna,
// chequea si el mouse clickeó en el área de la fila [CharacterInfoStartXStorage+0x7d,+0x95) x [CharacterInfoStartYStorage+0x73+row*15, +0x18).
// Guard de entrada: CharacterOpened tiene que ser distinto de cero. También chequea *(short*)(CharacterAttributePtr+0x54) != 0.
// On click: sends 4-byte packet {0xC1,0x01,0x00,opcode_xored}.
//   opcode plain byte = (byte)(row_index), XOR CNetwork::XorKey[3]=0x89, prev_plain_at[4]=4 → cipher = row^0x89^4
//   Después appendea el byte del índice de fila como byte 4 (si total_len+1 < 0x401).
//   El largo del paquete depende de los datos de cada fila. Clave: la misma de 32 bytes.
// After click: PlayBuffer(0x19,0,0).
// HashTable ref-count noise around CharacterMachinePtr is anti-tamper, skipped.
// Back button [CharacterInfoStartXStorage+0x19,+0x31) x [CharacterInfoStartYStorage+0x18b,+0x1a3):
//   → clear CharacterOpened, PlayBuffer(0x19/0x1c), MoveDebounceCounter=0, MouseUpdateTimeMax=6.
void __cdecl CharacterInfo_HitTest(void) {
    // IDA sub_4E5DE0 = hit-test del panel Character, con CharacterInfoStartX/Y
    // (CharacterInfoStartXStorage/30) como base. Mientras el origen no esté escrito (== 0) se
    // sale, para no disparar hit-tests fantasma del lado izquierdo.
    if (CharacterOpened == '\0' || CharacterInfoStartXStorage == 0) return;

    // Mouse hover zone
    if ((int)MouseX >= (int)CharacterInfoStartXStorage &&
        (int)MouseX <  (int)(CharacterInfoStartXStorage + 0xbe) &&
        (int)MouseY >= (int)CharacterInfoStartYStorage &&
        (int)MouseY <  (int)(CharacterInfoStartYStorage + 0x1b1)) {
        MouseOnWindowFlag = 1;
    }

    // Clave XOR (32 bytes, la misma que se usa en todo el archivo)

    int iRow     = 0;
    int iRowAccum = 0;
    int iX = MouseX;
    int iY = MouseY;

    // ── Botones [+] de stats ─────────────────────────────────────────────────
    // Fiel a IDA sub_4E5DE0 L85-244:
    //   1. Paso de fila **60 px y 4 filas** (`v8 += 60; while (v8 < 240)`) =
    //      Fuerza / Agilidad / Vitalidad / Energía.
    //   2. El paquete es `[C1][len][F3][06][statIdx]` (buf[2]=0xC1, buf[4]=0xF3,
    //      el subcode 6 y el índice al final) = PMSG_LEVEL_UP_POINT_RECV
    //      (Protocol.h:128) — y sale por el camino C3 con serial.
    //   3. No usar `send()` crudo: sin serial ni CSM el server cierra el socket
    //      ("Protocol size error").
    // Gate `*(short*)(CharacterAttribute + 0x54) != 0` = LevelUpPoint, fiel.
    if (*(short *)((BYTE*)CharacterAttributePtr + 0x54) != 0) {
        while (iRowAccum < 240) {
            int rowY = iRowAccum + (int)CharacterInfoStartYStorage + 115;
            if (iX >= (int)(CharacterInfoStartXStorage + 125) &&
                iX <  (int)(CharacterInfoStartXStorage + 149) &&
                iY >= rowY && iY < rowY + 24 &&
                IsClickPushed()) {

                MouseLButtonPush = '\0';

                BYTE pkt[5] = { 0xC1, 5, 0xF3, 0x06, (BYTE)iRow };
                gNetwork.Send(pkt, 5);

                PlayBuffer(0x19, 0, 0);
                iX = MouseX;
                iY = MouseY;
            }
            iRowAccum += 60;   // IDA `v8 += 60` (4 filas: Str/Agi/Vit/Ene)
            iRow++;
        }
    }

    // Back button
    if ((int)iX >= (int)(CharacterInfoStartXStorage + 0x19) &&
        (int)iX <  (int)(CharacterInfoStartXStorage + 0x31) &&
        (int)MouseY >= (int)(CharacterInfoStartYStorage + 0x18b) &&
        (int)MouseY <  (int)(CharacterInfoStartYStorage + 0x1a3) &&
        IsClickPushed()) {

        MouseLButtonPush = '\0';
        CharacterOpened = '\0';
        PlayBuffer(0x19, 0, 0);
        PlayBuffer(0x1c, 0, 0);
        MoveDebounceCounter = 0;
        MouseUpdateTimeMax = 6;
    }
}
// IDA: sub_4E6550 (0x004E6550) — hit-test de la ventana de inventario y de
// las ventanas que se abren junto a ella (tienda, baúl, trade, Chaos Mix):
// grilla de items, casilleros de equipo y botones del pie.
//   - Contiene una llamada a __ftol() (FPU ST0 → long) para el límite Y del botón, con origen float desconocido.
//     Casi toda la lógica (ruido de ref-count de HashTable + zonas de hover) está limpia, pero el origen del FPU
//     unresolvable without call-site context. STUB: __ftol() button region.
void __cdecl Inventory_HitTest(void) {
    // DESVIACION: publicar el origen antes del hit-test, sin esperar al draw.
    InventoryStartX = gWindow.PanelOrigin((CharacterOpened || PartyOpened) ? Ui::InventoryPair : Ui::RightPanel);
    InventoryStartY = 0;

    // Hit-test de la ventana de inventario.
    // Setea MouseOnWindowFlag=1 si el mouse está sobre el panel principal, resetea los arrays de visibilidad por personaje,
    // y llama a Item_RenderEquipSlots o Inventory_ClickHandler para renderizar la grilla.
    // __ftol() Y-boundary → approximated as (int)InventoryStartY (screen origin Y).

    if ((int)InventoryStartX <= (int)MouseX &&
        (int)MouseX < (int)(InventoryStartX + 0xbe) &&
        (int)InventoryStartY <= (int)MouseY &&
        (int)MouseY < (int)(InventoryStartY + 0x1b1)) {
        MouseOnWindowFlag = 1;
    }

    char sv1 = ShopOpened;
    if ((sv1 != '\0') &&
        (int)PinDialogOriginX <= (int)MouseX &&
        (int)MouseX < (int)(PinDialogOriginX + 0xbe) &&
        (int)PinDialogOriginY <= (int)MouseY &&
        (int)MouseY < (int)(PinDialogOriginY + 0x1b1)) {
        MouseOnWindowFlag = 1;
    }
    if (WarehouseOpened != '\0' &&
        (int)PinDialogOriginX <= (int)MouseX &&
        (int)MouseX < (int)(PinDialogOriginX + 0xbe) &&
        (int)PinDialogOriginY <= (int)MouseY &&
        (int)MouseY < (int)(PinDialogOriginY + 0x1b1)) {
        MouseOnWindowFlag = 1;
    }
    if (ChaosMixOpened != '\0' &&
        (int)PinDialogOriginX <= (int)MouseX &&
        (int)MouseX < (int)(PinDialogOriginX + 0xbe) &&
        (int)PinDialogOriginY <= (int)MouseY &&
        (int)MouseY < (int)(PinDialogOriginY + 0x1b1)) {
        MouseOnWindowFlag = 1;
    }

    char sv2 = TradeOpened;
    if (sv2 != '\0' &&
        (int)TradeInventoryStartX <= (int)MouseX &&
        (int)MouseX < (int)(TradeInventoryStartX + 0xbe) &&
        (int)TradeInventoryStartY <= (int)MouseY &&
        (int)MouseY < (int)(TradeInventoryStartY + 0x1b1)) {
        MouseOnWindowFlag = 1;
    }
    if (EventWindowOpened != '\0' &&
        (int)PinDialogOriginX <= (int)MouseX &&
        (int)MouseX < (int)(PinDialogOriginX + 0xbe) &&
        (int)PinDialogOriginY <= (int)MouseY &&
        (int)MouseY < (int)(PinDialogOriginY + 0x1b1)) {
        MouseOnWindowFlag = 1;
    }

    // Refresh char-list visibility arrays for all CharData slots (stride 0x44, 12 slots)
    for (int i = 0; i < 0x330; i += 0x44) {
        void* puVar8 = CharacterMachinePtr;
        uint uVar4 = HashTable_GetIndex(&MAIN_HASH_CLASS, (void*)CharacterMachinePtr);
        if (uVar4 == 0xffffffff) {
            void* pvVar10 = AntiTamper_HashNode();
            *(static_cast<BYTE*>(pvVar10) + 0x584) = 1;
            HashTable_Insert(&MAIN_HASH_CLASS, pvVar10, puVar8);
        }
        // Update slot visibility based on item type == -1
        if (*(short*)(static_cast<BYTE*>(CharacterMachinePtr) + 0x218 + i) == -1)
            *(static_cast<BYTE*>(CharacterMachinePtr) + 0x258 + i) = 0;
        else
            *(static_cast<BYTE*>(CharacterMachinePtr) + 0x258 + i) = 1;
    }

    // IDA sub_4E6550 L160-231: reset por frame del byte ITEM.Color (+0x40) de
    // todas las grillas, ANTES del hover (sub_4D23B0) y del marcado del drop
    // (sub_4DF410), que corren despues en UpdateWindowsMouse.  Celda ocupada
    // = 1, vacia = 0; en el pool de la tienda la marca 99 se conserva.
    {
        struct { BYTE* pool; int cells; } grids[] = {
            { OffsetInventoryItems, 64 }, { OffsetTradeItems, 32 },
            { OffsetWarehouseItems, 120 }, { OffsetMixItems, 32 },
            // IDA recorre tambien las 120 celdas de la tienda (L200-208);
            // sin esto las marcas de hover (Color 2, azul) nunca se borraban.
            { ShopItems, 120 },
        };
        for (auto& g : grids)
            for (int i = 0; i < g.cells; ++i) {
                BYTE* cell = g.pool + i * 0x44;
                cell[0x40] = (*(short*)cell != -1) ? 1 : 0;
            }
        for (int i = 0; i < 32; ++i) {
            BYTE* cell = Inventory + i * 0x44;
            if (*(short*)cell == -1)       cell[0x40] = 0;
            else if (cell[0x40] != 99)     cell[0x40] = 1;
        }
    }

    // IDA sub_4E6550 L232-240: por debajo de InventoryStartY + 200 esta la
    // grilla (sub_4D23B0); por arriba, los casilleros de equipo (sub_4D1FC0).
    InventorySpecialModeFlag = 0;
    int lVal = (int)((double)(int)InventoryStartY + 200.0);
    if ((int)MouseY < lVal) {
        Item_RenderEquipSlots();
    } else {
        // inv_base = OffsetInventoryItems: en el binario original LegacyInventoryItems ES la
        // base del pool de inventario; en nuestro build es un DWORD de 4 bytes en
        // globals.cpp y el pool es OffsetInventoryItems.
        Inventory_ClickHandler((char*)(uintptr_t)(InventoryStartX + 0xf),
                     (int)(InventoryStartY + 200),
                     (short*)OffsetInventoryItems, 8, 8, '\0');
    }

    RepairEnable = 0;
    // Char-count check and back-button
    char sv3 = TradeOpened;
    if (sv3 == '\0') {
        char sv4 = ShopOpened;
        if (sv4 == '\0' && WarehouseOpened == '\0' && ChaosMixOpened == '\0' && GoldenArcherOpenType == 0) {
            ushort uVar3 = *(ushort*)(static_cast<BYTE*>(CharacterAttributePtr) + 0xe);
            if (0x31 < uVar3) {
                RepairEnable = 1;
                if ((int)(InventoryStartX + 0x3c) <= (int)MouseX &&
                    (int)MouseX < (int)(InventoryStartX + 0x54) &&
                    (int)(InventoryStartY + 0x18b) <= (int)MouseY &&
                    (int)MouseY < (int)(InventoryStartY + 0x1a3) &&
                    IsClickPushed()) {
                    MouseLButtonPush = '\0';
                    RepairEnableFlag ^= 1;
                }
            }
            // Back button
            if ((int)(InventoryStartX + 0x19) <= (int)MouseX &&
                (int)MouseX < (int)(InventoryStartX + 0x31) &&
                (int)(InventoryStartY + 0x18b) <= (int)MouseY &&
                (int)MouseY < (int)(InventoryStartY + 0x1a3) &&
                IsClickPushed()) {
                MouseLButtonPush = '\0';
                InventoryOpened = 0;
                CloseInventoryRelatedWindows();
                MoveDebounceCounter = 0;
                MouseUpdateTimeMax = 6;
            }
        }
    }

    char sv5 = TradeOpened;
    if (sv5 != '\0') {
        // Trade — LegacyInventory / LegacyTradeItems son DWORDs (4 bytes)
        // en globals.cpp pero en el binario original son las bases de los
        // pools de trade. Tal como 004D23B0: Inventory es la oferta remota
        // de sólo lectura (arriba) y OffsetTradeItems la oferta local
        // editable (abajo).
        Inventory_ClickHandler((char*)(uintptr_t)(TradeInventoryStartX + 0xf),
                     (int)(TradeInventoryStartY + 0x46),
                     (short*)Inventory, 8, 4, '\0');
        Inventory_ClickHandler((char*)(uintptr_t)(TradeInventoryStartX + 0xf),
                     (int)(TradeInventoryStartY + 0x10e),
                     (short*)OffsetTradeItems, 8, 4, '\0');
    }
    // El render de shop/warehouse/chaos (RenderShopInterface, HUD_Pass6.cpp) usa
    // 260 / 0 como origen (PinDialogOriginX / PinDialogOriginY).  El hover de abajo lee
    // PinDialogOriginX, así que se sincroniza el global con los valores del render
    // para que coincidan.
    PinDialogOriginX = gWindow.PanelOrigin(Ui::InventoryPair);
    PinDialogOriginY = 0;
    char sv6 = ShopOpened;
    if (sv6 != '\0') {
        // Pool de TIENDA: ShopItems (en el original, el overlay
        // &Inventory[32].WalkSpeed, offset +24), el mismo que usa el render. Grid 8×15.
        Inventory_ClickHandler((char*)(uintptr_t)(PinDialogOriginX + 0xf),
                     (int)(PinDialogOriginY + 0x32),
                     (short*)ShopItems, 8, 0xf, '\x01');
    }
    if (WarehouseOpened != '\0') {
        Inventory_ClickHandler((char*)(uintptr_t)(PinDialogOriginX + 0xf),
                     (int)(PinDialogOriginY + 0x32),
                     (short*)OffsetWarehouseItems, 8, 0xf, '\0');
    }
    if (ChaosMixOpened != '\0' && MixState != 1) {
        // Chaos mix: 8x4 grid en OffsetMixItems.
        Inventory_ClickHandler((char*)(uintptr_t)(PinDialogOriginX + 0xf),
                     (int)(PinDialogOriginY + 0x6e),
                     (short*)OffsetMixItems, 8, 4, '\0');
    }
}
// IDA: sub_4E6C40 (0x004E6C40) — hit-test de la entrada a eventos.
//   - Click del selector de nivel de la ventana de evento (Devil Square /
//     Blood Castle); ver el detalle abajo.
void __cdecl EventEntrance_HitTest(void) {
    // Click del selector de nivel del evento.  El binario NO tiene aca ningun
    // teclado de PIN: son 4 filas (Devil Square) o 6 (Blood Castle) alineadas
    // con las que dibuja `RenderEventWindow` (0x4F3C50).
    //
    // Ojo con la CLAVE XOR anti-tamper que Hex-Rays emite inline
    // (`v59 = -25; v60 = 109; ...` = E7 6D 3A 89 ...): no son bytes del
    // paquete.  El chequeo de nivel usa `m_iDevilSquareLimitLevel` (ver
    // globals.h), no `(&LegacyDevilSquareLimitMin)[i*2]`.
    if (!EventWindowOpened) return;

    // ── Blood Castle ────────────────────────────────────────────────────────
    if (EventType == 1) {
        PinDialogOriginX = gWindow.PanelOrigin(Ui::Event);
        PinDialogOriginY = 0;
        if (!MouseLButtonPush) return;

        const WORD charLevel = *(WORD*)((BYTE*)CharacterAttribute + 14);
        const int mgOffset = ((((const BYTE*)Hero)[EntityOffset(444)] & 7) == 3) ? 6 : 0;

        int row = 0;
        for (; row < 6; ++row) {
            const int limitRow = row + mgOffset;
            // Fila fuera del rango de nivel: no es clickeable (y RenderEventWindow
            // la dibuja grisada).  Esto lo tiene Blood Castle y no Devil Square.
            if (charLevel > (unsigned)m_iBloodCastleLimitLevel[limitRow][1] ||
                charLevel < (unsigned)m_iBloodCastleLimitLevel[limitRow][0])
                continue;
            if (Ui::EventButton(true, row, gWindow.GetRightShift()).Contains((int)MouseX, (int)MouseY))
                break;
        }
        if (row >= 6) return;

        MouseLButtonPush = 0;
        if (ItemPickedFlag) return;

        const int itemSlot = GetItemSlot(434, row + 1);
        if (itemSlot == -1) { CreateOkMessageBox(GlobalText[854]); return; }

        // MuEmu PMSG_BLOOD_CASTLE_ENTER_RECV: el server hace `level -= 1` y
        // `slot -= INVENTORY_WEAR_SIZE`.
        const BYTE pkt[5] = { 0xC1, 0x05, 0x9A, (BYTE)(row + 1), (BYTE)(itemSlot + 12) };
        gNetwork.SendC1(pkt, 5);
        return;
    }

    if (EventType != 0) return;

    // ── Devil Square ────────────────────────────────────────────────────────
    PinDialogOriginX = gWindow.PanelOrigin(Ui::Event);
    PinDialogOriginY = 0;
    if (!MouseLButtonPush) return;

    int row = 0;
    for (; row < 4; ++row) {
        if (Ui::EventButton(false, row, gWindow.GetRightShift()).Contains((int)MouseX, (int)MouseY))
            break;
    }
    if (row >= 4) return;

    MouseLButtonPush = 0;
    if (ItemPickedFlag) return;

    int playerLevel = *(WORD*)((BYTE*)CharacterAttribute + 14);
    if ((*((BYTE*)CharacterAttribute + 11) & 7) == 3)   // Magic Gladiator
        playerLevel = 3 * ((playerLevel + 1) / 2);

    if (playerLevel > m_iDevilSquareLimitLevel[row][1]) {
        // Nivel demasiado alto: cierra el inventario, manda el cancel y avisa.
        InventoryOpened = 0;
        CloseInventoryRelatedWindows();
        const BYTE cancel[3] = { 0xC1, 0x03, 0x31 };
        gNetwork.SendC1(cancel, 3);
        Item_ReturnPickedItem();
        CreateOkMessageBox(GlobalText[686]);
        return;
    }
    if (playerLevel < m_iDevilSquareLimitLevel[row][0]) {
        InventoryOpened = 0;
        CloseInventoryRelatedWindows();
        const BYTE cancel[3] = { 0xC1, 0x03, 0x31 };
        gNetwork.SendC1(cancel, 3);
        Item_ReturnPickedItem();
        CreateOkMessageBox(GlobalText[687]);
        return;
    }

    int itemSlot = GetItemSlot(467, 0);
    if (itemSlot == -1) itemSlot = GetItemSlot(467, row + 1);
    if (itemSlot == -1) { CreateOkMessageBox(GlobalText[677]); return; }

    // MuEmu PMSG_DEVIL_SQUARE_ENTER_RECV.  Ojo: Devil Square suma **24** al
    // slot, no 12 como Blood Castle (IDA: `buf[size+2] = v20 + 24`).
    const BYTE pkt[5] = { 0xC1, 0x05, 0x90, (BYTE)row, (BYTE)(itemSlot + 24) };
    gNetwork.SendC1(pkt, 5);
}

// CheckGoldenArcherWindow vive en UI/GoldenArcher.cpp.
extern "C" int g_GoldenArcherCustom;
extern "C" bool __cdecl GoldenArcher_CustomNpcIdle(intptr_t c, int action);
// ServerTransfer_HitTest @ 0x004E8B70 -- IDA: sub_4E8B70, clicks de la ventana de
// transferencia de server (la etiqueta vieja "SecondPassword_Screen7" era falsa).
// Los dos `__ftol()` que el port no habia resuelto son `InventoryStartX + 35.0`:
// el hit-test de Aceptar y Cancelar estaba 35 px a la izquierda del boton.
void __cdecl ServerTransfer_HitTest(void) {
    if (!g_bServerDivisionEnable) return;

    int mx = (int)MouseX;   // MouseX
    int my = (int)MouseY;   // MouseY
    if (mx >= gWindow.PanelOrigin(Ui::RightPanel) && mx < gWindow.PanelOrigin(Ui::WindowRight) && my >= 0 && my < 433)
        MouseOnWindowFlag = 1;         // MouseOnWindow

    const int startX = (int)InventoryStartX;   // InventoryStartX
    const int startY = (int)InventoryStartY;   // InventoryStartY

    // Casilla "acepto".
    if (mx >= startX + 25 && mx < startX + 41 && my >= 240 && my < 256 && MouseLButtonPush) {
        MouseLButtonPush = 0;
        MouseLButton = 0;
        g_bServerDivisionAccept ^= 1;
    }

    const int buttonX = (int)((double)startX + 35.0);
    if (g_bServerDivisionAccept) {
        // Aceptar: confirmacion con ShowCheckBox.
        if (mx >= buttonX && mx < buttonX + 120 && my >= 320 && my < 344 && MouseLButtonPush) {
            MouseLButtonPush = 0;
            MouseLButton = 0;
            ItemActionMode = 4;
            MultiSelectResultA = (char)0xff;
            ShowCheckBox(1, 448, 151);
            mx = (int)MouseX;
            my = (int)MouseY;
        }
    }

    // Cancelar.
    if (mx >= buttonX && mx < buttonX + 120 && my >= 350 && my < 374 && MouseLButtonPush) {
        MouseLButtonPush = 0;
        MouseLButton = 0;
        InventoryOpened = 0;
        CloseInventoryRelatedWindows();
        const BYTE pkt[3] = { 0xC1, 0x03, 0x31 };
        gNetwork.SendC1(pkt, sizeof(pkt));
        MoveDebounceCounter = 0;         // MouseUpdateTime
        MouseUpdateTimeMax = 6;         // MouseUpdateTimeMax
        mx = (int)MouseX;
        my = (int)MouseY;
    }

    // X de cerrar.
    if (mx >= startX + 25 && mx < startX + 49 && my >= startY + 395 && my < startY + 419 && MouseLButtonPush) {
        MouseLButtonPush = 0;
        const BYTE pkt[3] = { 0xC1, 0x03, 0x31 };
        gNetwork.SendC1(pkt, sizeof(pkt));
        GoldenArcherOpenType = 0;         // g_bEventChipDialogEnable
        InventoryOpened = 0;
        CloseInventoryRelatedWindows();
        MoveDebounceCounter = 0;
        MouseUpdateTimeMax = 6;
    }
}
// IDA: sub_4E9050 (0x004E9050) — botón de combinar del Chaos Mix: valida el
// tipo de mezcla (MixType) y el espacio libre en el inventario y pide confirmar.
// Guard: ChaosMixOpened must be non-zero (button active flag).
// Hit-test: mouse within [PinDialogOriginX+0x4b, PinDialogOriginX+0x77) x [PinDialogOriginY+300, PinDialogOriginY+0x14c).
// MixState must be 0 (no timeout in progress), MouseLButtonPush must be non-zero (click pending).
// Switch on MixType:
//   0         → UIChatLogWindow_AddText(&UiMessageLabelA, &LegacyPinWrongMsg, 2) — show wrong-PIN message
//   1,2,3,4,5,6,7,8,0xb → Inventory_HasFreeSpace(0x7ea8410, 8, 8, iVar1, iVar3) — send auth
//     sub-switch: cases 1,7,0xb → iVar1=5 iVar3=4; case 8 → iVar1=2 iVar3=2; else → iVar1=ItemAttrMaxWidth iVar3=ItemAttrMaxHeight
//     si tiene éxito (retorno distinto de cero) y ItemPickedFlag < 1: setea ItemActionMode=2, MultiSelectResultA=0xff,
//     call ShowCheckBox(1, 0x21b, 0x97)
//   0xfffffff8, 0xfffffffe → UIChatLogWindow_AddText(&UiMessageLabelC, &LegacyPinErrorMsg, 2) — show error message
// After switch: PlayBuffer(0x19,0,0).
// "Back" button: [InventoryStartX+0x19,InventoryStartX+0x31) x [InventoryStartY+0x18b,InventoryStartY+0x1a3)
//   → ChaosMix_Close(); MoveDebounceCounter=0; MouseUpdateTimeMax=6; PlayBuffer(0x19,0,0).
void __cdecl ChaosMix_HitTest(void) {
    if (ChaosMixOpened == '\0') return;

    // OK button hit-test
    if (MixState == 0 &&
        (int)MouseX >= (int)(PinDialogOriginX + 0x4b) &&
        (int)MouseX <  (int)(PinDialogOriginX + 0x77) &&
        (int)MouseY >= (int)(PinDialogOriginY + 300) &&
        (int)MouseY <  (int)(PinDialogOriginY + 0x14c) &&
        IsClickPushed()) {

        MouseLButtonPush = '\0';
        switch ((int)MixType) {
        case 0:
            UIChatLogWindow_AddText(&UiMessageLabelA, &LegacyPinWrongMsg, 2);
            break;
        case 1: case 2: case 3: case 4: case 5: case 6: case 7: case 8: case 0xb: {
            int iVar1 = 5, iVar3 = 4;
            switch ((int)MixType) {
            case 1: case 7: case 0xb:
                break; // iVar1=5, iVar3=4 (defaults)
            case 8:
                iVar1 = 2; iVar3 = 2;
                break;
            default:
                iVar1 = ItemAttrMaxWidth;
                iVar3 = ItemAttrMaxHeight;
                break;
            }
            // 004E3DB0 comprueba que exista espacio en el inventario normal
            // para el resultado; en el binario el primer argumento era la
            // dirección absoluta de ese pool, no un literal portable.
            uint uVar2 = Inventory_HasFreeSpace(reinterpret_cast<uintptr_t>(OffsetInventoryItems), 8, 8, iVar1, iVar3);
            if ((char)uVar2 == '\0') {
                UIChatLogWindow_AddText(&UiMessageLabelB, &LegacyAuthFailMsg, 2);
            } else {
                if ((int)ItemPickedFlag < 1) {
                    ItemActionMode = 2;
                    MultiSelectResultA = 0xff;
                    ShowCheckBox(1, 0x21b, 0x97);
                }
            }
            break;
        }
        case (int)0xfffffff8:
        case (int)0xfffffffe:
            UIChatLogWindow_AddText(&UiMessageLabelC, &LegacyPinErrorMsg, 2);
            break;
        }
        PlayBuffer(0x19, 0, 0);
    }

    // Back button hit-test
    if ((int)MouseX >= (int)(InventoryStartX + 0x19) &&
        (int)MouseX <  (int)(InventoryStartX + 0x31) &&
        (int)MouseY >= (int)(InventoryStartY + 0x18b) &&
        (int)MouseY <  (int)(InventoryStartY + 0x1a3) &&
        IsClickPushed()) {

        MouseLButtonPush = '\0';
        ChaosMix_Close();
        MoveDebounceCounter = 0;
        MouseUpdateTimeMax = 6;
        PlayBuffer(0x19, 0, 0);
    }
}
// IDA: sub_4EB5D0 (0x004EB5D0) — botones del baúl (zen, candado, salir).
// Detección de fila del teclado numérico del diálogo de segunda contraseña.
// Chequea 4 filas de botones en los offsets x {0x1a, 0x4c, 0x7e, 0xd7} (0x18 de ancho cada uno)
// y los offsets y {0x186, 0x186, 0x186, 0x18b} relativos a PinDialogOriginX/0cc.
// Al hacer click (MouseLButtonPush != '\0'), despacha por índice de fila:
//   0 → new char: SetErrorMessage(0x74), ClearInput(0), set substate flags
//   1 → borrar carácter: igual que 0 pero StorageGoldFlag=1
//   2 → shuffle/new-PIN: shuffle PinShuffleDigits short[10] via Fisher-Yates (20 passes),
//        reset PinBytesPart0=0, PinBytes4to7=0, PinInputModeState = 4 - StoragePinOkFlag,
//        PinBytes8to9=0, PinByte10=0
//   3 → exit: Net_Disconnect_Clean(); MoveDebounceCounter=0; MouseUpdateTimeMax=6
void __cdecl Warehouse_HitTest(void) {
    if (WarehouseOpened == '\0') return;

    static const int xOff[4] = { 0x1a, 0x4c, 0x7e, 0xd7 };
    static const int yOff[4] = { 0x186, 0x186, 0x186, 0x18b };

    int iVar6 = 0;
    while (true) {
        int xMin = xOff[iVar6] + (int)PinDialogOriginX;
        int xMax = xMin + 0x18;
        int yMin = yOff[iVar6] + (int)PinDialogOriginY;
        int yMax = yMin + 0x18;
        if ((int)MouseX >= xMin && (int)MouseX < xMax &&
            (int)MouseY >= yMin && (int)MouseY < yMax)
            break;
        iVar6++;
        if (iVar6 > 3) return;
    }

    if (!IsClickPushed()) return;
    MouseLButtonPush = '\0';
    PlayBuffer(0x19, 0, 0);

    switch (iVar6) {
    case 0:
        SetErrorMessage(0x74);
        ClearInput(0);
        InputGold = 0;
        StorageGoldFlag = 0;
        // DESVIACION (fix del DLL, Patchs.cpp 0x004EB6C3): depósito de Zen con diez dígitos.
        InputTextMax = 10;
        InputNumber = 1;
        InputEnable = 0;
        GoldInputEnable = 1;
        break;
    case 1:
        SetErrorMessage(0x74);
        ClearInput(0);
        InputGold = 0;
        // DESVIACION (fix del DLL, Patchs.cpp 0x004EB6FE): extracción de Zen con diez dígitos.
        InputTextMax = 10;
        InputNumber = 1;
        InputEnable = 0;
        GoldInputEnable = 1;
        StorageGoldFlag = 1;
        break;
    case 2: {
        // Inicializa el array short[10] en PinShuffleDigits con 0..9 y después lo mezcla (Fisher-Yates, 20 pasadas)
        // Confirmado en Ghidra: el stride es psVar2+1 por iteración, el array termina antes de 0x7e913a8
        short *pArr = (short *)&PinShuffleDigits;
        for (short s = 0; s < 10; s++) pArr[s] = s;
        for (int pass = 0x14; pass != 0; pass--) {
            int i = rand() % 10;
            int j = rand() % 10;
            if (i != j) {
                pArr[i] = (short)(pArr[i] ^ pArr[j]);
                pArr[j] = (short)(pArr[j] ^ pArr[i]);
                pArr[i] = (short)(pArr[i] ^ pArr[j]);
            }
        }
        memset(PinBytesPart0Bits, 0, 11);   // el texto tipeado (10 + NUL)
        PinInputModeState = 4u - (StoragePinOkFlag != 0 ? 1u : 0u);
        break;
    }
    case 3:
        Net_Disconnect_Clean();
        MoveDebounceCounter = 0;
        MouseUpdateTimeMax = 6;
        break;
    }
}
// IDA: FUN_004EB7F0 — entrada de Trade: Zen, confirmación y cancelación.
//   - Usa TradeInventoryStartX/Y y TradeOpened como guard de la interfaz.
//   - Los botones envían C3 C1:04:3C:01 y C3 C1:03:3D según corresponda.
void __cdecl SecondPassword_ShowCheckBox(void) {
    // IDA: el guard lee TradeOpened; se omite únicamente el ruido de HashTable.

    char cGuard = TradeOpened;
    if (cGuard == '\0') return;

    // Botón Zen: [x+26,x+50) × [y+390,y+414).
    if ((int)(TradeInventoryStartX + 0x1a) <= (int)MouseX &&
        (int)MouseX < (int)(TradeInventoryStartX + 0x32) &&
        (int)(TradeInventoryStartY + 0x186) <= (int)MouseY &&
        (int)MouseY < (int)(TradeInventoryStartY + 0x19e) &&
        IsClickPushed()) {
        MouseLButtonPush = '\0';
        SetErrorMessage(0x74);
        ClearInput(0);
        // DESVIACION (fix del DLL, Patchs.cpp 0x004EB8C7): oferta de Zen con diez dígitos.
        InputTextMax = 10;
        InputNumber = 1;
        InputEnable = 0;
        GoldInputEnable = 1;
        InputGold = 0;
        StorageGoldFlag = 2;
        PlayBuffer(0x19, 0, 0);
    }

    // IDA: FUN_004EB7F0 — m_nMyTradeWait se descuenta una vez por tick
    // mientras Trade está abierto. No es m_nMyTradeWait, que corresponde a otro
    // estado de selección de interfaz.
    if (TradeMyWait > 0) --TradeMyWait;

    // Botón de confirmación: [x+97,x+121) × [y+390,y+414).
    if (TradeMyWait == 0 && ItemPickedFlag == 0 &&
        (int)(TradeInventoryStartX + 0x61) <= (int)MouseX &&
        (int)MouseX < (int)(TradeInventoryStartX + 0x79) &&
        (int)(TradeInventoryStartY + 0x186) <= (int)MouseY &&
        (int)MouseY < (int)(TradeInventoryStartY + 0x19e) &&
        IsClickPushed()) {
        MouseLButtonPush = '\0';
        PlayBuffer(0x19, 0, 0);

        if (TradeConfirmLatch == '\0') {
            if (m_bMyConfirm == '\0') {
                m_bMyConfirm = '\x01';
            } else {
                m_bMyConfirm = '\0';
            }
        } else {
            if (m_bMyConfirm == '\0') {
                ItemActionMode = 3;
                MultiSelectResultA = (char)0xff;
                ShowCheckBox(4, 0x173, 0x97);
                return;
            }
            m_bMyConfirm = '\0';
        }
        TradeConfirmLatch = '\x01';

        // PMSG_TRADE_OK_BUTTON_RECV: C1:3C, flag=1. El emisor compartido
        // aporta correctamente el envoltorio C3, chain-XOR y serial rotativo.
        BYTE pkt[4] = { 0xC1, 0x04, 0x3C, 0x01 };
        gNetwork.Send(pkt, sizeof(pkt));
    }

    // Botón de cancelación: [x+137,x+161) × [y+390,y+414).
    if ((int)(TradeInventoryStartX + 0x89) <= (int)MouseX &&
        (int)MouseX < (int)(TradeInventoryStartX + 0xa1) &&
        (int)(TradeInventoryStartY + 0x186) <= (int)MouseY &&
        (int)MouseY < (int)(TradeInventoryStartY + 0x19e) &&
        IsClickPushed()) {
        MouseLButtonPush = '\0';
        PlayBuffer(0x19, 0, 0);
        if (ItemPickedFlag == 0) {
            TradeConfirmLatch = '\0';
            // CGTradeCancelButtonRecv: C1:3D, no payload.
            BYTE pkt3[3] = { 0xC1, 0x03, 0x3D };
            gNetwork.Send(pkt3, sizeof(pkt3));
            MoveDebounceCounter = 0;
            MouseUpdateTimeMax = 6;
        }
    }
}

// Shop_HitTestControls @ 0x004EC330 — Shop controls and inventory close hit-test (389 lines)
//   - Handles shop bottom buttons (Buy, Repair, Repair All) when BKeyToggleGuard != 0
//   - Updates repair cost per-frame via Item_RecalculateRepairCost()
//   - Handles inventory close button click
void __cdecl Shop_HitTestControls(void) {
    uint uVar3 = HashTable_GetIndex(&MAIN_HASH_CLASS, &ShopOpened);
    if (uVar3 == 0xffffffff) {
        void* pv = AntiTamper_HashNode();
        static_cast<unsigned char*>(pv)[1] = 1;
        HashTable_Insert(&MAIN_HASH_CLASS, pv, &ShopOpened);
    }
    char cGuard = ShopOpened;

    if (cGuard != '\0') {
        if (BKeyToggleGuard != '\0') {
            // Button 1 (Buy): [panelX + 25, panelX + 49) x [panelY + 365, panelY + 389)
            int iX1 = (int)PinDialogOriginX + 0x19;
            int iY1 = (int)PinDialogOriginY + 0x16d;
            if (iX1 <= (int)MouseX && (int)MouseX < iX1 + 0x18 &&
                iY1 <= (int)MouseY && (int)MouseY < iY1 + 0x18 &&
                IsClickPushed()) {
                MouseLButtonPush = '\0';
                if (((BYTE*)&ServerContextId)[2] == 0) {
                    ((BYTE*)&ServerContextId)[2] = 2;
                    RepairEnableFlag = 1;
                } else {
                    ((BYTE*)&ServerContextId)[2] = 0;
                    RepairEnableFlag = 0;
                }
            }

            // Button 3 (Repair): [panelX + 85, panelX + 109) x [panelY + 365, panelY + 389)
            int iX2 = (int)PinDialogOriginX + 0x55;
            if (iX2 <= (int)MouseX && (int)MouseX < iX2 + 0x18 &&
                iY1 <= (int)MouseY && (int)MouseY < iY1 + 0x18 &&
                IsClickPushed()) {
                RepairEnableFlag ^= 1;
                MouseLButtonPush = '\0';
                ((BYTE*)&ServerContextId)[2] = RepairEnableFlag ? 2 : 0;
            }

            // IDA sub_4EC330: boton "reparar todo" (x+115, y+365).  Manda
            // C1:05:34:FF:00 (slot 0xFF = todo, 0 = reparacion en NPC).  Si no
            // se clickea, LABEL_71 recalcula el costo (sub_4C4080) cada frame.
            int iX3 = (int)PinDialogOriginX + 0x73;
            if (iX3 <= (int)MouseX && (int)MouseX < iX3 + 0x18 &&
                iY1 <= (int)MouseY && (int)MouseY < iY1 + 0x18 &&
                IsClickPushed()) {
                MouseLButtonPush = '\0';
                BYTE pkt[5] = { 0xC1, 0x05, 0x34, 0xFF, 0x00 };
                gNetwork.Send(pkt, sizeof(pkt));
            } else {
                Item_RecalculateRepairCost();   // sub_4C4080
            }

            // main.exe Shop_HitTestControls:004eca7c calls FUN_004c4080 per-frame when BKeyToggleGuard != 0
            Item_RecalculateRepairCost();
        }

        // Back/cancel button at [InventoryStartX+0x19, +0x31) x [InventoryStartY+0x18b, +0x1a3)
        if ((int)(InventoryStartX + 0x19) <= (int)MouseX &&
            (int)MouseX < (int)(InventoryStartX + 0x31) &&
            (int)(InventoryStartY + 0x18b) <= (int)MouseY &&
            (int)MouseY < (int)(InventoryStartY + 0x1a3) &&
            IsClickPushed()) {
            MouseLButtonPush = '\0';
            InventoryOpened = 0;
            CloseInventoryRelatedWindows();
            MoveDebounceCounter = 0;
            MouseUpdateTimeMax = 6;
        }
    }
}

// ShowCheckBox (0x0051E240) vive en src/Item_ClickHandler.cpp (port
// fiel, con GlobalText[166..169] en la rama del mensaje 153); no duplicarla acá.

// IDA: sub_4E3DB0 (0x004E3DB0)
// Escanea una grilla 2D (param_3×param_2 filas/columnas) en el array de inventario en param_1,
// con stride 0x44 por celda; devuelve 1 si alguna celda de la ventana está libre (slot==-1), si no 0.
uint __cdecl Inventory_HasFreeSpace(uintptr_t a1, int a2, int a3, int a4, int a5)
{
  int v5; // ebp
  int v6; // eax
  int v8; // esi
  char v10; // bl
  uintptr_t v11;
  WORD *v12; // ecx
  bool v13; // cc
  int v15; // [esp+10h] [ebp-Ch]
  int v16; // [esp+14h] [ebp-8h]
  int v17; // [esp+18h] [ebp-4h]
  int v18; // [esp+24h] [ebp+8h]
  int v19; // [esp+28h] [ebp+Ch]

  v5 = a5;
  v6 = a3 - a5 + 1;
  v16 = 0;
  v17 = v6;
  if ( v6 <= 0 )
  {
    return 0;
  }
  v8 = a4;
  v18 = 0;
  v15 = a2 - a4 + 1;
  while ( 1 )
  {
    v19 = 0;
    if ( v15 > 0 )
    {
      break;
    }
LABEL_16:
    v13 = ++v16 < v6;
    v18 += a2;
    if ( !v13 )
    {
      return 0;
    }
  }
  while ( 1 )
  {
    v10 = 1;
    if ( v5 <= 0 )
    {
      return 1;
    }
    v11 = a1 + 68 * (v19 + v18);
    do
    {
      if ( v8 > 0 )
      {
        v12 = (WORD *)v11;
        do
        {
          if ( *v12 != 0xFFFF )
          {
            v10 = 0;
          }
          v12 += 34;
          --v8;
        }
        while ( v8 );
        v8 = a4;
      }
      v11 += 68 * a2;
      --v5;
    }
    while ( v5 );
    if ( v10 )
    {
      return 1;
    }
    v5 = a5;
    if ( ++v19 >= v15 )
    {
      v6 = v17;
      goto LABEL_16;
    }
  }
}


// IDA: sub_4F6850 (0x004F6850) — cierra el Chaos Mix: si quedaron items en la
// mesa avisa; si no, manda C1 03 87.
undefined4 __cdecl ChaosMix_Close(void)
{
    if (!ChaosMixOpened) return 0;
    return ChaosBoxRequestClose() ? 1 : 0;
#if 0
    bool bVar1 = true;
    // El bound `< 0x7eaa0c8` es una direccion absoluta del binario
    // fuente.  Es el mismo pool de 32 slots de 0x44 que resetea Net_PacketSession
    // (LegacyMixItemsKey), abordado 0x38 antes: (0x7EAA0C8 - 0x7EA9848) / 0x44 = 32,
    // o sea 4 vueltas del bucle externo por 8 del interno.
    short *psVar2 = (short *)&ChaosMixItems;
    for (int nRow = 0; nRow < 4; ++nRow) {
        int iVar6 = 8;
        do {
            if ((*psVar2 != -1) && (0 < *(int *)((char*)psVar2 + 0x1c * 2))) bVar1 = false;
            psVar2 += 0x22;
            iVar6--;
        } while (iVar6 != 0);
    }
    if ((!bVar1) || (0 < (int)ItemPickedFlag)) {
        UIChatLogWindow_AddText((const char*)&lpDefault_00583d88, (const char*)&LegacyChatLogMsg, 2);
        return 0;
    }
    // Send C1 03 87 logout/cancel packet
    char pkt[3]; pkt[0] = (char)0xC1; pkt[1] = 3; pkt[2] = (char)0x87;
    unsigned int uVar8 = 3;
    int iVar6 = 0;
    if (Platform::GetSocket().IsOpen(SocketClientSocket)) {
        do {
            int iVar3 = send(SocketClientSocket, pkt + iVar6, 3 - iVar6, 0);
            if (iVar3 == -1) {
                iVar6 = Platform::GetSocket().LastError();
                if (iVar6 != 0x2733) { Net_Disconnect(SocketClient); break; }
                if (0x2000 < (int)(SocketClientSendBufferLength + 3)) { Net_Disconnect(SocketClient); break; }
                memcpy(SocketClientSendBuffer + SocketClientSendBufferLength, pkt, uVar8);
                SocketClientSendBufferLength += uVar8;
                break;
            }
            if (iVar3 == 0) break;
            if (SocketClientLogPrint != 0) Net_FlushQueue();
            uVar8 -= iVar3; iVar6 += iVar3;
        } while (0 < (int)uVar8);
    }
    return CONCAT31((int3)(SocketClientSocket >> 8), 1);
#endif
}

// Net_Disconnect_Clean @ 0x004F6A70 — Net_Disconnect_Clean
// Limpia el estado de la UI y después manda un paquete de desconexión (C1 03 82) por el socket.
uint __cdecl Net_Disconnect_Clean(void)
{
    if (ItemMoveInFlightFlag != '\0') return 0;
    InventoryOpened = 0;
    CloseInventoryRelatedWindows();
    if (0 < (int)ItemPickedFlag) Item_ReturnPickedItem();
    const char pkt[3] = { (char)0xC1, 3, (char)0x82 };
    gNetwork.SendRaw(pkt, 3);
    return 1;
}


// UI_OpenWindow alias (UI_AddNotice)
void __cdecl UI_OpenWindow(char* title, int mode) {
    UI_AddNotice(title, (unsigned char)mode);
}

// UI_SkillHotkeys.cpp


// FindHotKey @ 0x004B1170 (~202 lines)
// Looks up a skill ID in the CharacterMachine hotkey table via MAIN_HASH_CLASS.
// Returns hotkey slot index (0..19), or 0 if not found (igual que IDA).
// Original wraps access in anti-tamper encrypt/decrypt; we skip that.
// Ghidra: CharacterAttribute->Skill[iVar5+4] == unaff_retaddr (phantom param = Skill)
// Real access: *(BYTE*)(CharacterAttributePtr + 0x57 + iVar5) == Skill
// IDA: FindHotKey @ 0x004B1170 — int __cdecl FindHotKey(int Skill)
//   v17 = 0;                                        // <- valor por defecto
//   v4  = 0;
//   while ( *(unsigned char *)(CharacterAttribute + v4 + 87) != Skill )
//     if ( ++v4 >= 20 ) goto LABEL_22;
//   v17 = v4;
// LABEL_22:
//   return v17;
//
// OJO: no devolver -1 en el camino de no-encontrado.  El retorno termina en
// CreateEffect (MoveCharacter -> CreateArrows(c, o, 0, FindHotKey(skill), ...)
// -> CreateArrow -> `i[133] = (BYTE)SkillIndex`) y sub_466440 (MoveEffect, en
// cada tick del proyectil) lee `CharacterAttribute[ i[133] + 87 ]`: con 0xFF
// sale del array de 20 skills (87..106) y puede disparar
// `CreateJoint(1249, ...)` (la espiral de Penetration) en cada flecha.
// Ningun caller del arbol compara el retorno contra -1 ni contra < 0.
// IDA: FindHotKey (0x004B1170)
int __stdcall FindHotKey(int Skill) {
    // anti-tamper hash table — skipped (encrypt CharacterMachine before read)

    char* charAttr = (char*)CharacterAttributePtr;  // IDA: CharacterAttribute
    if (!charAttr)
        return 0;

    int slot = 0;                          // IDA: v4
    while ((unsigned char)charAttr[0x57 + slot] != (unsigned int)Skill) {
        if (++slot >= 0x14)
            return 0;                      // IDA: goto LABEL_22 con v17 = 0
    }

    // anti-tamper hash table — skipped (decrypt CharacterMachine after read)
    return slot;                           // IDA: v17 = v4
}

// RenderSkillIcon @ 0x004BB940 (~250 lines) — SUMMARY STUB
// Renders a skill icon bitmap at (x,y) with given dimensions.
// Reads CharacterAttribute->Skill[iIndex] via encrypted hash table access.
// If skill ID is 0, renders empty slot. Otherwise renders skill texture.
// IDA: sub_4BB940 (0x004BB940)
void __cdecl RenderSkillIcon(int iIndex, float x, float y, float width, float height) {
    // 0x004BB940 — Renders a skill icon bitmap at (x,y) with given dimensions.
    // ~80% of Ghidra output is anti-tamper hash table operations wrapping reads to
    // CharacterAttribute->Skill and ->HotKey arrays. Only real logic implemented.

    // anti-tamper hash table — skipped (encrypt CharacterMachine before read)

    // Skill ID = CharacterAttribute->Skill[iIndex] (CharacterAttribute = CharacterAttributePtr,
    // el array Skill arranca en +0x57; Ghidra lo muestra como Skill[unaff_retaddr + 4]).
    // Se acota iIndex (puede venir de Hero[913] con basura): sin eso
    // CA[0x57+iIndex] se sale del buffer y el skillId basura indexa
    // SkillAttribute fuera de rango.
    if (iIndex < 0 || iIndex >= 60) return;
    char* charAttr = (char*)CharacterAttributePtr;
    if (!charAttr) return;
    unsigned int skillId = (unsigned char)*(charAttr + 0x57 + iIndex);

    // Skip if skillId is invalid (0 = empty, >= 64 = OOB on SkillAttribute table).
    if (skillId == 0 || skillId >= 64) {
        return;
    }

    // Skill 0x2f (47, se usa montado): IDA sub_4BB940 L91-97 tiñe el icono
    // rojizo si el heroe no tiene Uniria (818) ni Dinorant (819) en el slot de
    // helper (Hero + 696 = c+0x2B8).
    if (skillId == 0x2f) {
        const BYTE* hero = (const BYTE*)(uintptr_t)Hero;
        const short helperType = hero ? *(const short*)(hero + EntityOffset(696)) : -1;
        if (helperType != 818 && helperType != 819)
            Gfx::Color3f(1.0f, 0.5f, 0.5f);
    }

    float fWidth = (float)(int)width;
    float fHeight = (float)(int)height;
    float fX = (float)(int)x;
    float fY = (float)(int)y;

    // 004BB940: skill icons are eight columns wide.  The original advances U
    // with the icon width and V with the icon height, then trims one pixel from
    // the V extent to avoid sampling the next atlas row.
    const int atlasIndex = (int)skillId - 1;
    const float atlasU = (float)((atlasIndex % 8) * (int)width);
    const float atlasV = (float)((atlasIndex / 8) * (int)height);

    // RenderBitmap(298, x, y, width, height, u, v, uWidth, vHeight, 1, 1)
    GL_DrawTexture(0x12a, fX, fY, fWidth, fHeight,
                 atlasU * 0.00390625f,
                 atlasV * 0.00390625f,
                 fWidth * 0.00390625f,
                 (fHeight - 1.0f) * 0.00390625f,
                 1, 1);

    // anti-tamper hash table — skipped (encrypt CharacterMachine before read)

    // Read hotkey assignment from CharacterAttribute->HotKey[SelectedHero][iIndex + 4]
    // Confirmed via Ghidra CHARACTER_ATTRIBUTE layout:
    //   0x53 Skill[64]      (iIndex+4 indexed here earlier)
    //   0x93 SkillLevel[64]
    //   0xD3 HotKey[4][64]  — 4 characters × 64 slots, stride 64 bytes
    // HotKey[SelectedHero][iIndex+4] = charAttr + 0xD3 + SelectedHero*64 + (iIndex + 4)
    unsigned int selectedHero = (unsigned int)SelectedHero;  // SelectedHero index (0..3)
    if (selectedHero > 3) selectedHero = 0;  // safety clamp
    int hotkey = (unsigned char)*(charAttr + 0xD3 + selectedHero * 64 + iIndex + 4);
    if (hotkey == 0) hotkey = 0xFF;  // empty slot → no-hotkey sentinel

    // anti-tamper hash table — skipped (decrypt CharacterMachine after read)

    if (hotkey != 0xFF) {
        RenderNumber2D(x + 4.0f, y + SkillHotkeyNumY, hotkey, 9.0f, 10.0f);
    }
    LastHotkeyChar = (char)hotkey;
}

// UI_StatsPanel.cpp
// RenderErrorMessage @ 0x0051af50 — UI_StatsPanel_Render

/* WARNING: Globals starting with '_' overlap smaller symbols at the same address */

int RenderErrorMessage(void)

{
  // NOTE: quitado el `return 0` auto-skip de Ghidra. Sin él, el menú ESC
  // (state 0x6e) no se dibujaba. Los únicos loops con end-bound absoluto
  // (`while ((int)piVar7 < 0x83a432c)` en estados 0x8b/0x97) son de 2 iters
  // con guards internos — seguros aunque el pool no esté inicializado.
  float fVar1;
  LPCSTR pCVar2;
  int iVar3;
  int iVar4;
  uint uVar5;
  LPCSTR pCVar6;
  int *piVar7;
  longlong lVar8;
  undefined8 uVar9;
  undefined4 uVar10;
  char *ppCVar11;
  LPSIZE ptVar12;
  char cVar13;
  char *pcVar14;
  undefined4 uVar15;
  undefined4 uVar16;
  tagSIZE *ptVar17;
  byte *pbVar18;
  tagSIZE local_e4;
  unsigned int local_dc;  // dual-use: integer, float bits, or pointer (Ghidra artifact)
  unsigned int local_d8;
  float local_d4;
  tagSIZE local_d0;
  char   local_c8 [100];  // text format buffer (was LPCSTR[25], corrected)
  CHAR local_64 [100];

  LegacyInputTextWidth = 0x100;
  gOptionsMenu.OnErrorMessageFrame();   // DESVIACION (DLL OptionsMenu, hook 0x0051AF65)
  GL_ResetState();
  Gfx::Color3f(1.0f, 1.0f, 1.0f);  // 0x3f800000 = bits de 1.0f
  gFont.SelectFont(gFont.GetTextDC(),(HGDIOBJ)gFont.GetFont(FONT_NORMAL));
  SetBackgroundTextColor = 0;
  m_dwTextColor = 0xffffffff;
  if (InGameUiState != 0) {
    if (InGameUiState == 0x6e) {
      int menuItemCount;
      if (SceneFlag == 5) {
        menuItemCount = 5;
      }
      else {
        menuItemCount = (SceneFlag == 4) + 3;
      }
      if (menuItemCount != 0) {
        local_dc = 0x3c;
        local_d8 = (unsigned int)menuItemCount;
        do {
          fVar1 = (float)(int)local_dc;
          local_e4.cx = (LONG)fVar1;
          GL_DrawTexture(0xf0,(float)gWindow.PanelOrigin(Ui::Menu),fVar1,120.0,22.0,0.0,0.0,0.83203125,1.0,'\x01','\x01');
          if ((((gWindow.PanelOrigin(Ui::Menu) - 1 < MouseX) && (MouseX < gWindow.PanelOrigin(Ui::Menu) + Ui::Menu.width)) && ((int)local_dc <= MouseY)
              ) && (MouseY < (int)local_dc + 0x16)) {
            Gfx::Color3f(0.8f, 0.6f, 0.4f);  // bits de IDA → float
            GL_SetBlendAdditive();
            GL_DrawTexture(0xf0,(float)gWindow.PanelOrigin(Ui::Menu),fVar1,120.0,22.0,0.0,0.0,0.83203125,1.0,'\x01','\x01');
            Gfx::Color3f(1.0f, 1.0f, 1.0f);  // 0x3f800000 = bits de 1.0f
            GL_ResetState();
          }
          local_dc = (int)local_dc + 0x1e;
          local_d8 = local_d8 + -1;
        } while (local_d8 != 0);
      }
      GL_SetBlendSrcOver('\x01');
      ptVar17 = &local_e4;
      iVar3 = Platform::TextLength((LPCSTR)DlgText6E_0);
      gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText6E_0,iVar3,ptVar17);
      UI_RenderText(0x140 - ((uint)(local_e4.cx * 0x280) / gWindow.GetWidth() >> 1),0x41,
                   (LPCSTR)DlgText6E_0,(LPSIZE)0x0,'\0',0);
      if (SceneFlag == 5) {
        ptVar17 = &local_e4;
        iVar3 = Platform::TextLength((LPCSTR)DlgText6E_1);
        gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText6E_1,iVar3,ptVar17);
        UI_RenderText(0x140 - ((uint)(local_e4.cx * 0x280) / gWindow.GetWidth() >> 1),0x5f,
                     (LPCSTR)DlgText6E_1,(LPSIZE)0x0,'\0',0);
        ptVar17 = &local_e4;
        iVar3 = Platform::TextLength((LPCSTR)DlgText6E_2);
        gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText6E_2,iVar3,ptVar17);
        UI_RenderText(0x140 - ((uint)(local_e4.cx * 0x280) / gWindow.GetWidth() >> 1),0x7d,
                     (LPCSTR)DlgText6E_2,(LPSIZE)0x0,'\0',0);
        ptVar17 = &local_e4;
        iVar3 = Platform::TextLength((LPCSTR)DlgText6E_4);
        gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText6E_4,iVar3,ptVar17);
        UI_RenderText(0x140 - ((uint)(local_e4.cx * 0x280) / gWindow.GetWidth() >> 1),0x9b,
                     (LPCSTR)DlgText6E_4,(LPSIZE)0x0,'\0',0);
        ptVar17 = &local_e4;
        iVar3 = Platform::TextLength((LPCSTR)DlgText6E_3);
        gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText6E_3,iVar3,ptVar17);
        uVar10 = 0xb9;
      }
      else if (SceneFlag == 4) {
        ptVar17 = &local_e4;
        iVar3 = Platform::TextLength((LPCSTR)DlgText6E_1);
        gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText6E_1,iVar3,ptVar17);
        UI_RenderText(0x140 - ((uint)(local_e4.cx * 0x280) / gWindow.GetWidth() >> 1),0x5f,
                     (LPCSTR)DlgText6E_1,(LPSIZE)0x0,'\0',0);
        ptVar17 = &local_e4;
        iVar3 = Platform::TextLength((LPCSTR)DlgText6E_4);
        gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText6E_4,iVar3,ptVar17);
        UI_RenderText(0x140 - ((uint)(local_e4.cx * 0x280) / gWindow.GetWidth() >> 1),0x7d,
                     (LPCSTR)DlgText6E_4,(LPSIZE)0x0,'\0',0);
        ptVar17 = &local_e4;
        iVar3 = Platform::TextLength((LPCSTR)DlgText6E_3);
        gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText6E_3,iVar3,ptVar17);
        uVar10 = 0x9b;
      }
      else {
        ptVar17 = &local_e4;
        iVar3 = Platform::TextLength((LPCSTR)DlgText6E_4);
        gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText6E_4,iVar3,ptVar17);
        UI_RenderText(0x140 - ((uint)(local_e4.cx * 0x280) / gWindow.GetWidth() >> 1),0x5f,
                     (LPCSTR)DlgText6E_4,(LPSIZE)0x0,'\0',0);
        ptVar17 = &local_e4;
        iVar3 = Platform::TextLength((LPCSTR)DlgText6E_3);
        gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText6E_3,iVar3,ptVar17);
        uVar10 = 0x7d;
      }
      UI_RenderText(0x140 - ((uint)(local_e4.cx * 0x280) / gWindow.GetWidth() >> 1),uVar10,
                   (LPCSTR)DlgText6E_3,(LPSIZE)0x0,'\0',0);
    }
    else if (InGameUiState == 0x96) {
      // DESVIACION (DLL OptionsMenu, hook 0x0051B3CA): menú de opciones expandido
      // en lugar de los 4 botones del 0.97k (volver, ataque automático, susurros, cerrar).
      gOptionsMenu.Render();
    }
    else if ((((InGameUiState == 0x8b) || (InGameUiState == 0x8e)) || (InGameUiState == 0x8d)) ||
            ((InGameUiState == 0x8c || (InGameUiState == 0x9a)))) {
      local_d8 = 0x3c;
      GL_DrawTexture(0xfc,213.0,60.0,213.0,5.0,0.0,0.0,0.83203125,0.625,'\x01','\x01');
      local_dc = 0x41;
      iVar3 = 7;
      switch(InGameUiState) {
      case 0x8b:
      case 0x8d:
      case 0x9a:
switchD_0051bea9_caseD_8b:
        iVar3 = 4;
        break;
      case 0x8e:
        iVar3 = ((DialogAnswerCountA + MessageBoxLineCount) * 0x12 + 0x31) / 0x28;
        if (iVar3 < 9) {
          if (iVar3 < 4) goto switchD_0051bea9_caseD_8b;
          if (iVar3 < 9) break;
        }
        iVar3 = 9;
      }
      if (0 < iVar3) {
        do {
          GL_DrawTexture(0xfb,213.0,(float)(int)local_dc,213.0,40.0,0.0,0.0,0.83203125,0.625,'\x01',
                       '\x01');
          local_dc = (int)local_dc + 0x28;
          iVar3 = iVar3 + -1;
        } while (iVar3 != 0);
      }
      GL_DrawTexture(0xfc,213.0,(float)(int)local_dc,213.0,5.0,0.0,0.0,0.83203125,0.625,'\x01','\x01')
      ;
      // 2 iteraciones (rects de botón, stride 5 ints): IDA acota con
      // 0x83a432c - 0x83a4304 = 0x28 = 2 × 20 bytes.
      piVar7 = &DialogButton0Width;
      for (int btnIdx = 0; btnIdx < 2; ++btnIdx) {
        if (0 < piVar7[-3]) {
          // Ancho y alto salen del mismo descriptor de ints (CreateOkMessageBox
          // escribe `v1[3] = 70; v1[4] = 21;`): los dos se convierten con `(float)`,
          // no se reinterpretan los bits.
          local_d4 = (float)piVar7[1];
          float local_dc_f = (float)*piVar7;
          GL_DrawTexture(piVar7[-3] + 0xf0,(float)piVar7[-2] + StatsPanelXOffset,
                       (float)piVar7[-1] + 60.0f,local_dc_f,local_d4,0.0,0.0,
                       local_dc_f * 0.0078125f,local_d4 * 0.03125f,'\x01','\x01');
        }
        piVar7 = piVar7 + 5;
      }
      if (InGameUiState == 0x8d) {
        // El render consulta el clic; sólo la lógica del diálogo debe consumirlo.
        GL_SetBlendSrcOver('\x01');
        Gfx::Color3f(1.0f, 1.0f, 1.0f);  // 0x3f800000 = bits de 1.0f
        if (DialogPageNum == '\0') {
          uVar16 = 0x3e4ccccd;
          uVar15 = 0x3e4ccccd;
          uVar10 = 0x3e4ccccd;
LAB_0051c08c:
          Gfx::Color3f(*(float*)&uVar10, *(float*)&uVar15, *(float*)&uVar16);
        }
        else if (((0xf8 < MouseX) && (0xc9 < MouseY)) &&
                ((MouseX < 0x109 && (MouseY < 0xdf)))) {
          if (MouseLButtonPush == '\0') {
            uVar16 = 0x3f333333;
            uVar15 = 0x3f333333;
            uVar10 = 0x3f333333;
            goto LAB_0051c08c;
          }
          Gfx::Color3f(0.5f, 0.5f, 0.5f);  // bits de IDA → float
        }
        GL_DrawRotatedRect(9,253.0,210.0,25.0,16.0,0x43870000);
        Gfx::Color3f(1.0f, 1.0f, 1.0f);  // 0x3f800000 = bits de 1.0f
        if (DialogPageNum == DialogPageMax) {
          uVar16 = 0x3e4ccccd;
          uVar15 = 0x3e4ccccd;
          uVar10 = 0x3e4ccccd;
LAB_0051c13d:
          Gfx::Color3f(*(float*)&uVar10, *(float*)&uVar15, *(float*)&uVar16);
        }
        else if ((((0x178 < MouseX) && (0xc9 < MouseY)) && (MouseX < 0x189)) &&
                (MouseY < 0xdf)) {
          if (MouseLButtonPush == '\0') {
            uVar16 = 0x3f333333;
            uVar15 = 0x3f333333;
            uVar10 = 0x3f333333;
            goto LAB_0051c13d;
          }
          Gfx::Color3f(0.5f, 0.5f, 0.5f);  // bits de IDA → float
        }
        GL_DrawRotatedRect(9,383.0,210.0,25.0,16.0,0x42b40000);
        Gfx::Color3f(1.0f, 1.0f, 1.0f);  // 0x3f800000 = bits de 1.0f
      }
    }
    else if (InGameUiState == 0x8f) {
      Gfx::Color3f(1.0f, 1.0f, 1.0f);  // 0x3f800000 = bits de 1.0f
      local_d8 = 0x78;
      GL_DrawTexture(0xfc,213.0,120.0,213.0,5.0,0.0,0.0,0.83203125,0.625,'\x01','\x01');
      local_dc = 0x7d;
      iVar3 = 5;
      do {
        GL_DrawTexture(0xfb,213.0,(float)(int)local_dc,213.0,40.0,0.0,0.0,0.83203125,0.625,'\x01',
                     '\x01');
        local_dc = (int)local_dc + 0x28;
        iVar3 = iVar3 + -1;
      } while (iVar3 != 0);
      GL_DrawTexture(0xfc,213.0,(float)(int)local_dc,213.0,5.0,0.0,0.0,0.83203125,0.625,'\x01','\x01')
      ;
      local_dc = 0x43340000u;
      iVar3 = 0;
      do {
        if ((((float)MouseY < *(float*)&local_dc) ||
            (*(float*)&local_dc + EntityPanelBtnWidth < (float)MouseY)) ||
           (((float)MouseX < InvCursorBoundXMin || (395.0f < (float)MouseX)))) {
          uVar16 = 0x3f333333;
          uVar15 = 0x3f333333;
          uVar10 = 0x3f333333;
        }
        else {
          uVar16 = 0x3f800000;
          uVar15 = 0x3f800000;
          uVar10 = 0x3f800000;
        }
			// IDA stores the hover tint as float bit patterns (0.7f/1.0f).
			// Preserve that representation when forwarding it to OpenGL.
			Gfx::Color3f(*(float*)&uVar10, *(float*)&uVar15, *(float*)&uVar16);
        GL_DrawTexture(0xf0,245.0,*(float*)&local_dc,150.0,35.0,0.0,0.0,0.83203125,1.0,'\x01','\x01');
        gFont.SelectFont(gFont.GetTextDC(),(HGDIOBJ)gFont.GetFont(FONT_BOLD));
        m_dwTextColor = 0xfffff0c8;
        ptVar17 = &local_e4;
        // IDA RenderErrorMessage (0x51AF50) indexes the text table directly:
        // button 0 = GlobalText[735], button 1 = GlobalText[736].  These were
        // mistakenly routed through unpopulated legacy buffers, so the selector
        // frame rendered but its labels were blank.
        pCVar6 = GlobalText[735 + iVar3];
        iVar4 = Platform::TextLength(pCVar6);
        gFont.MeasureText(gFont.GetTextDC(),pCVar6,iVar4,ptVar17);
        uVar10 = 0;
        cVar13 = '\0';
        ptVar12 = (LPSIZE)0x0;
        lVar8 = (longlong)(*(float*)&local_dc + 12.0f);   // IDA RenderErrorMessage case 143: (long long)(Height + 12.0)
        UI_RenderText(0x140 - ((uint)(local_e4.cx * 0x280) / gWindow.GetWidth() >> 1),(int)lVar8,pCVar6,
                     ptVar12,cVar13,uVar10);
        { float _fdc = *(float*)&local_dc + 85.0f; local_dc = *(unsigned int*)&_fdc; }
        gFont.SelectFont(gFont.GetTextDC(),(HGDIOBJ)gFont.GetFont(FONT_NORMAL));
        m_dwTextColor = 0xffffffff;
        if (iVar3 == 0) {
          // General: the two explanatory lines immediately above button 0.
          UI_RenderText(0xf8,0x96,GlobalText[872],(LPSIZE)0x0,'\0',0);
          pCVar6 = GlobalText[873];
          uVar10 = 0xa0;
        }
        else {
          // Chaos Weapon: the two explanatory lines immediately above button 1.
          UI_RenderText(0xf8,0xf0,GlobalText[870],(LPSIZE)0x0,'\0',0);
          pCVar6 = GlobalText[871];
          uVar10 = 0xfa;
        }
        UI_RenderText(0xf8,uVar10,pCVar6,(LPSIZE)0x0,'\0',0);
        iVar3 = iVar3 + 1;
      } while (iVar3 < 2);
      Gfx::Color3f(1.0f, 1.0f, 1.0f);  // 0x3f800000 = bits de 1.0f
    }
    else if ((InGameUiState == 0x97) || (InGameUiState == 0x99)) {
      local_d8 = 0x64;
      GL_DrawTexture(0xfc,213.0,100.0,213.0,5.0,0.0,0.0,0.83203125,0.625,'\x01','\x01');
      local_dc = 0x69;
      iVar3 = 3;
      do {
        GL_DrawTexture(0xfb,213.0,(float)(int)local_dc,213.0,40.0,0.0,0.0,0.83203125,0.625,'\x01',
                     '\x01');
        local_dc = (int)local_dc + 0x28;
        iVar3 = iVar3 + -1;
      } while (iVar3 != 0);
      GL_DrawTexture(0xfc,213.0,(float)(int)local_dc,213.0,5.0,0.0,0.0,0.83203125,0.625,'\x01','\x01')
      ;
      // Mismo bound que arriba: 2 rects de botón (stride 5 ints, 0x28 / 0x14 = 2).
      piVar7 = &DialogButton0Width;
      for (int btnIdx = 0; btnIdx < 2; ++btnIdx) {
        iVar3 = piVar7[-3];
        if ((0 < iVar3) && (iVar3 < 5)) {
          { float _fdc = (float)piVar7[1]; local_dc = *(unsigned int*)&_fdc; }
          local_d4 = (float)*piVar7;
          GL_DrawTexture(iVar3 + 0xf0,(float)piVar7[-2] + StatsPanelXOffset,
                       (float)piVar7[-1] + GridToWorldScale,local_d4,*(float*)&local_dc,0.0,0.0,
                       local_d4 * 0.0078125f,*(float*)&local_dc * 0.03125f,'\x01','\x01');
        }
        piVar7 = piVar7 + 5;
      }
    }
    else {
      local_d8 = 0x3c;
      GL_DrawTexture(0xf0,213.0,60.0,213.0,64.0,0.0,0.0,0.83203125,1.0,'\x01','\x01');
      if (InGameUiState == 0x74) {
        LegacyInputTextWidth = 100;
        UI_RenderInputField(0x116,0x62,0);
        LegacyInputTextWidth = 0x100;
      }
      else if (((InGameUiState == 0x72) || (InGameUiState == 0x7e)) || (InGameUiState == 0x98)) {
        LegacyInputTextWidth = 100;
        UI_RenderInputField(0xf3,0x62,0);
        LegacyInputTextWidth = 0x100;
        if (((MouseX < 0x143) || (0x16a < MouseX)) ||
           ((MouseY < 0x62 || (0x76 < MouseY)))) {
          iVar3 = 0xf1;
        }
        else {
          iVar3 = 0xf2;
        }
        GL_DrawTexture(iVar3,323.0,98.0,40.0,21.0,0.0,0.0,0.546875,0.65625,'\x01','\x01');
        if (((MouseX < 0x175) || (0x19c < MouseX)) ||
           ((MouseY < 0x62 || (0x76 < MouseY)))) {
          GL_DrawTexture(0xf3,373.0,98.0,40.0,21.0,0.0,0.0,0.546875,0.65625,'\x01','\x01');
        }
        else {
          GL_DrawTexture(0xf4,373.0,98.0,40.0,21.0,0.0,0.0,0.546875,0.65625,'\x01','\x01');
        }
      }
      else if ((((InGameUiState == 0x80) || (InGameUiState == 0x77)) || (InGameUiState == 0x78)) ||
              (InGameUiState == 0x79)) {
        if (((MouseX < 0xea) || (0x12f < MouseX)) ||
           ((MouseY < 0x62 || (0x76 < MouseY)))) {
          iVar3 = 0xf1;
        }
        else {
          iVar3 = 0xf2;
        }
        GL_DrawTexture(iVar3,234.0,98.0,70.0,21.0,0.0,0.0,0.546875,0.65625,'\x01','\x01');
        if (((MouseX < 0x14e) || (0x193 < MouseX)) ||
           ((MouseY < 0x62 || (0x76 < MouseY)))) {
          GL_DrawTexture(0xf3,334.0,98.0,70.0,21.0,0.0,0.0,0.546875,0.65625,'\x01','\x01');
        }
        else {
          GL_DrawTexture(0xf4,334.0,98.0,70.0,21.0,0.0,0.0,0.546875,0.65625,'\x01','\x01');
        }
      }
      else if ((((MouseX < 0x11c) || (0x161 < MouseX)) || (MouseY < 0x62)) ||
              (0x76 < MouseY)) {
        GL_DrawTexture(0xf1,284.0,98.0,70.0,21.0,0.0,0.0,0.546875,0.65625,'\x01','\x01');
      }
      else {
        GL_DrawTexture(0xf2,284.0,98.0,70.0,21.0,0.0,0.0,0.546875,0.65625,'\x01','\x01');
      }
    }
  }
  GL_SetBlendSrcOver('\x01');
  pCVar2 = (LPCSTR)(uintptr_t)local_d8;
  pCVar6 = (LPCSTR)(uintptr_t)(local_d8 + 0xf);
  switch(InGameUiState) {
  case 0x15:
  case 0x47:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText15);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText15,iVar3,ptVar17);
    ppCVar11 = DlgText15;
    break;
  case 0x16:
  case 0x3f:
  case 0x41:
  case 0x45:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText16);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText16,iVar3,ptVar17);
    ppCVar11 = DlgText16;
    break;
  case 0x17:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText17);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText17,iVar3,ptVar17);
    ppCVar11 = DlgText17;
    break;
  case 0x18:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText18);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText18,iVar3,ptVar17);
    ppCVar11 = DlgText18;
    break;
  case 0x19:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText19);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText19,iVar3,ptVar17);
    ppCVar11 = DlgText19;
    break;
  case 0x1a:
  case 0x70:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText1A_0);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText1A_0,iVar3,ptVar17);
    UI_RenderText(0x140 - ((uint)(local_e4.cx * 0x280) / gWindow.GetWidth() >> 1),(unsigned int)(uintptr_t)(pCVar2 + 9),
                 (LPCSTR)DlgText1A_0,(LPSIZE)0x0,'\0',0);
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText1A_1);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText1A_1,iVar3,ptVar17);
    pCVar6 = pCVar2 + 0x15;
    ppCVar11 = DlgText1A_1;
    break;
  case 0x1b:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText1B);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText1B,iVar3,ptVar17);
    ppCVar11 = DlgText1B;
    break;
  case 0x1c:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText1C);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText1C,iVar3,ptVar17);
    ppCVar11 = DlgText1C;
    break;
  case 0x1d:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText1D);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText1D,iVar3,ptVar17);
    ppCVar11 = DlgText1D;
    break;
  case 0x1e:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText1E);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText1E,iVar3,ptVar17);
    ppCVar11 = DlgText1E;
    break;
  case 0x1f:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText1F);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText1F,iVar3,ptVar17);
    ppCVar11 = DlgText1F;
    break;
  case 0x20:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText20);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText20,iVar3,ptVar17);
    ppCVar11 = DlgText20;
    break;
  default:
    return InGameUiState + -0x15;
  case 0x22:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText22);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText22,iVar3,ptVar17);
    ppCVar11 = DlgText22;
    break;
  case 0x23:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText23);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText23,iVar3,ptVar17);
    ppCVar11 = DlgText23;
    break;
  case 0x24:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText24);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText24,iVar3,ptVar17);
    ppCVar11 = DlgText24;
    break;
  case 0x25:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText25);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText25,iVar3,ptVar17);
    ppCVar11 = DlgText25;
    break;
  case 0x26:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText26);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText26,iVar3,ptVar17);
    ppCVar11 = DlgText26;
    break;
  case 0x36:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText36_0);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText36_0,iVar3,ptVar17);
    UI_RenderText(0x140 - ((uint)(local_e4.cx * 0x280) / gWindow.GetWidth() >> 1),(unsigned int)(uintptr_t)(pCVar2 + 9),
                 (LPCSTR)DlgText36_0,(LPSIZE)0x0,'\0',0);
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText36_1);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText36_1,iVar3,ptVar17);
    pCVar6 = pCVar2 + 0x15;
    ppCVar11 = DlgText36_1;
    goto LAB_0051ca70;
  case 0x37:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText37);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText37,iVar3,ptVar17);
    ppCVar11 = DlgText37;
    goto LAB_0051ca70;
  case 0x3a:
    if (DeleteCharResult == 0) {
      ptVar17 = &local_e4;
      iVar3 = Platform::TextLength((LPCSTR)DlgText3A_0);
      gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText3A_0,iVar3,ptVar17);
      ppCVar11 = DlgText3A_0;
    }
    else if (DeleteCharResult == 3) {
      ptVar17 = &local_e4;
      iVar3 = Platform::TextLength((LPCSTR)DlgText3A_3);
      gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText3A_3,iVar3,ptVar17);
      ppCVar11 = DlgText3A_3;
    }
    else {
      ptVar17 = &local_e4;
      iVar3 = Platform::TextLength((LPCSTR)DlgText8A);
      gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText8A,iVar3,ptVar17);
      ppCVar11 = DlgText8A;
    }
    goto LAB_0051ca70;
  case 100:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText64);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText64,iVar3,ptVar17);
    ppCVar11 = DlgText64;
    goto LAB_0051ca70;
  case 0x65:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText65);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText65,iVar3,ptVar17);
    ppCVar11 = DlgText65;
    goto LAB_0051ca70;
  case 0x71:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText71);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText71,iVar3,ptVar17);
    ppCVar11 = DlgText71;
    goto LAB_0051ca70;
  case 0x72:
    m_dwTextColor = 0xff0000ff;
    // IDA 0x51C36C: sprintf(String, GlobalText[397], CharactersClient + 916*SelectedHero + 0x1C1).
    // GlobalText[397] es "Si deseas eliminar a %s," y el %s es el nombre del
    // personaje seleccionado.  Sin ese argumento printf tomaba un slot cualquiera
    // de la pila como char* -> AV de lectura dentro de ucrtbase.
    crt_sprintf(local_c8,&LegacyLoginAccountFmt,
                EntityName::Get(CharactersClient + CHARACTER_STRIDE * SelectedHero));
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)local_c8);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)local_c8,iVar3,ptVar17);
    UI_RenderText(0x140 - ((uint)(local_e4.cx * 0x280) / gWindow.GetWidth() >> 1),(unsigned int)(uintptr_t)(pCVar2 + 9),
                 (LPCSTR)local_c8,(LPSIZE)0x0,'\0',0);
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText72_1);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText72_1,iVar3,ptVar17);
    pCVar6 = pCVar2 + 0x15;
    ppCVar11 = DlgText72_1;
    break;
  case 0x73:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText73_0);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText73_0,iVar3,ptVar17);
    UI_RenderText(0x140 - ((uint)(local_e4.cx * 0x280) / gWindow.GetWidth() >> 1),(unsigned int)(uintptr_t)(pCVar2 + 9),
                 (LPCSTR)DlgText73_0,(LPSIZE)0x0,'\0',0);
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText73_1);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText73_1,iVar3,ptVar17);
    pCVar6 = pCVar2 + 0x15;
    ppCVar11 = DlgText73_1;
    break;
  case 0x74:
    if (StorageGoldFlag == 0) {
      ptVar17 = &local_e4;
      iVar3 = Platform::TextLength((LPCSTR)DlgText74_0);
      gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText74_0,iVar3,ptVar17);
      ppCVar11 = DlgText74_0;
    }
    else if (StorageGoldFlag == 1) {
      ptVar17 = &local_e4;
      iVar3 = Platform::TextLength((LPCSTR)DlgText74_1);
      gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText74_1,iVar3,ptVar17);
      ppCVar11 = DlgText74_1;
    }
    else {
      ptVar17 = &local_e4;
      iVar3 = Platform::TextLength((LPCSTR)DlgText74_2);
      gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText74_2,iVar3,ptVar17);
      ppCVar11 = DlgText74_2;
    }
    goto LAB_0051ca70;
  case 0x75:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText75);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText75,iVar3,ptVar17);
    ppCVar11 = DlgText75;
    goto LAB_0051ca70;
  case 0x76:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText76);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText76,iVar3,ptVar17);
    ppCVar11 = DlgText76;
    goto LAB_0051ca70;
  case 0x77:
    // IDA 0x51CD64: el indice que devuelve FindCharacterIndex indexa
    // CharactersClient y el nombre (+0x1C1) es el %s del formato
    // (GlobalText[418] = "%s").  El port descartaba el indice y no pasaba el
    // argumento -> AV de lectura dentro de ucrtbase.
    {
    int nameIdx = FindCharacterIndex(GuildInviteKey);
    crt_sprintf(local_c8,(const char *)PartyRequestFormatA,
                EntityName::Get(CharactersClient + CHARACTER_STRIDE * nameIdx));
    }
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)local_c8);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)local_c8,iVar3,ptVar17);
    UI_RenderText(0x140 - ((uint)(local_e4.cx * 0x280) / gWindow.GetWidth() >> 1),(unsigned int)(uintptr_t)(pCVar2 + 9),
                 (LPCSTR)local_c8,(LPSIZE)0x0,'\0',0);
    crt_sprintf(local_c8,&LegacyDuelOfferFmt);
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)local_c8);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)local_c8,iVar3,ptVar17);
    ppCVar11 = local_c8;
    pCVar6 = pCVar2 + 0x15;
    goto LAB_0051ca70;
  case 0x78:
  {
    // 0051AF50 obtains the visible character slot from 0045AC80 before
    // expanding the localized invitation format.  The prior void stub lost
    // that return value, so the party prompt had no inviter name.
    const int characterIndex = FindCharacterIndex((int)PartyInviteKey);
    const char* inviterName = (characterIndex < 400 && CharactersClient)
        ? EntityName::Get(CharactersClient + characterIndex * CHARACTER_STRIDE)
        : "";
    Platform::TextFormatTruncated(local_c8, sizeof(local_c8), Platform::TruncateText,
                (const char*)&PartyRequestFormatA, inviterName);
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)local_c8);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)local_c8,iVar3,ptVar17);
    UI_RenderText(0x140 - ((uint)(local_e4.cx * 0x280) / gWindow.GetWidth() >> 1),(unsigned int)(uintptr_t)(pCVar2 + 9),
                 (LPCSTR)local_c8,(LPSIZE)0x0,'\0',0);
    Platform::TextFormatTruncated(local_c8, sizeof(local_c8), Platform::TruncateText,
                (const char*)&PartyRequestFormatB, inviterName);
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)local_c8);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)local_c8,iVar3,ptVar17);
    ppCVar11 = local_c8;
    pCVar6 = pCVar2 + 0x15;
    goto LAB_0051ca70;
  }
  case 0x79:
    // IDA: RenderErrorMessage 0x51C940 — solicitud entrante de Trade.
    // ProtocolCore guarda el nombre exacto de diez bytes en TradePartnerName;
    // GlobalText[418] aporta el formato localizado y GlobalText[419] la línea
    // de confirmación. ErrorMessage 128 es guerra de guild, no Trade.
    crt_sprintf(local_c8, (const char*)PartyRequestFormatA, TradePartnerName);
    gFont.SelectFont(gFont.GetTextDC(),(HGDIOBJ)gFont.GetFont(FONT_BIG));
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)local_c8);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)local_c8,iVar3,ptVar17);
    UI_RenderText(0x140 - ((uint)(local_e4.cx * 0x280) / gWindow.GetWidth() >> 1),(unsigned int)(uintptr_t)(pCVar2 + 4),
                 (LPCSTR)local_c8,(LPSIZE)0x0,'\0',0);
    gFont.SelectFont(gFont.GetTextDC(),(HGDIOBJ)gFont.GetFont(FONT_NORMAL));
    crt_sprintf(local_c8, GlobalText[419]);
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)local_c8);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)local_c8,iVar3,ptVar17);
    ppCVar11 = local_c8;
    pCVar6 = pCVar2 + 0x1a;
    goto LAB_0051ca70;
  case 0x7a:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText7A);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText7A,iVar3,ptVar17);
    ppCVar11 = DlgText7A;
    goto LAB_0051ca70;
  case 0x7b:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText7B);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText7B,iVar3,ptVar17);
    ppCVar11 = DlgText7B;
    goto LAB_0051ca70;
  case 0x7e:
    ptVar17 = &local_e4;
    m_dwTextColor = 0xff0000ff;
    iVar3 = Platform::TextLength((LPCSTR)DlgText7E_0);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText7E_0,iVar3,ptVar17);
    UI_RenderText(0x140 - ((uint)(local_e4.cx * 0x280) / gWindow.GetWidth() >> 1),(unsigned int)(uintptr_t)(pCVar2 + 9),
                 (LPCSTR)DlgText7E_0,(LPSIZE)0x0,'\0',0);
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText7E_1);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText7E_1,iVar3,ptVar17);
    pCVar6 = pCVar2 + 0x15;
    ppCVar11 = DlgText7E_1;
    break;
  case 0x7f:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText7F);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText7F,iVar3,ptVar17);
    ppCVar11 = DlgText7F;
    goto LAB_0051ca70;
  case 0x80:
    // IDA: RenderErrorMessage 0x51CE0D — invitación a guerra de guild.
    crt_sprintf(local_c8, GlobalText[430], GuildWarName);
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)local_c8);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)local_c8,iVar3,ptVar17);
    UI_RenderText(0x140 - ((uint)(local_e4.cx * 0x280) / gWindow.GetWidth() >> 1),(unsigned int)(uintptr_t)(pCVar2 + 9),
                 (LPCSTR)local_c8,(LPSIZE)0x0,'\0',0);
    crt_sprintf(local_c8, GlobalText[EnableSoccer ? 432 : 431]);
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)local_c8);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)local_c8,iVar3,ptVar17);
    ppCVar11 = local_c8;
    pCVar6 = pCVar2 + 0x15;
    break;
  case 0x84:
    ptVar17 = &local_e4;
    m_dwTextColor = 0xff0000ff;
    iVar3 = Platform::TextLength((LPCSTR)DlgText84_0);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText84_0,iVar3,ptVar17);
    UI_RenderText(0x140 - ((uint)(local_e4.cx * 0x280) / gWindow.GetWidth() >> 1),(unsigned int)(uintptr_t)(pCVar2 + 9),
                 (LPCSTR)DlgText84_0,(LPSIZE)0x0,'\0',0);
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText84_1);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText84_1,iVar3,ptVar17);
    pCVar6 = pCVar2 + 0x15;
    ppCVar11 = DlgText84_1;
    goto LAB_0051ca70;
  case 0x85:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText85);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText85,iVar3,ptVar17);
    ppCVar11 = DlgText85;
    break;
  case 0x86:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText86);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText86,iVar3,ptVar17);
    ppCVar11 = DlgText86;
    break;
  case 0x87:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText87);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText87,iVar3,ptVar17);
    ppCVar11 = DlgText87;
    break;
  case 0x88:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText88);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText88,iVar3,ptVar17);
    ppCVar11 = DlgText88;
    break;
  case 0x89:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText89);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText89,iVar3,ptVar17);
    ppCVar11 = DlgText89;
    break;
  case 0x8a:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText8A);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText8A,iVar3,ptVar17);
    ppCVar11 = DlgText8A;
    break;
  case 0x8b:
  case 0x8d:
  case 0x8e:
    iVar3 = (((7 - DialogAnswerCountA) - MessageBoxLineCount) * 0x12) / 2 + 0x4c;
    if ((InGameUiState == 0x8e) && (iVar3 < 0x46)) {
      iVar3 = 0x46;
    }
    local_dc = 0;
    if (0 < MessageBoxLineCount) {
      pCVar6 = (LPCSTR)&MessageBoxCustomBuf;
      do {
        ptVar17 = &local_e4;
        iVar4 = Platform::TextLength(pCVar6);
        gFont.MeasureText(gFont.GetTextDC(),pCVar6,iVar4,ptVar17);
        UI_RenderText(0x140 - ((uint)(local_e4.cx * 0x280) / gWindow.GetWidth() >> 1),iVar3,pCVar6,
                     (LPSIZE)0x0,'\0',0);
        iVar3 = iVar3 + 0x12;
        local_dc = local_dc + 1;
        pCVar6 = pCVar6 + 0x26;
      } while ((int)local_dc < MessageBoxLineCount);
    }
    local_d4 = (float)((MouseY - iVar3) / 0x12);
    if (MouseY - iVar3 < 0) {
      local_d4 = -NAN;
    }
    if ((InGameUiState == 0x8e) && (local_dc = 0, 0 < DialogAnswerCountA)) {
      const char* answer = (const char*)DialogAnswerBuffer;
      do {
        if (((int)local_d4 == (int)local_dc) &&
           (uVar5 = (int)(0x13fU - MouseX) >> 0x1f,
           (int)((0x13fU - MouseX ^ uVar5) - uVar5) < 0x6b)) {
          uVar10 = 0;
        }
        else {
          uVar10 = 0x3f800000;
        }
        Gfx::Color3f(1.0f, *(float*)&uVar10, 0.0f);
        local_e4.cx = 0;
        pCVar6 = answer;
        do {
          if (*pCVar6 == '\0') break;
          ptVar17 = &local_d0;
          iVar4 = Platform::TextLength(pCVar6);
          gFont.MeasureText(gFont.GetTextDC(),pCVar6,iVar4,ptVar17);
          UI_RenderText(0x140 - ((uint)(local_d0.cx * 0x280) / gWindow.GetWidth() >> 1),iVar3,pCVar6,
                       (LPSIZE)0x0,'\0',0);
          iVar3 = iVar3 + 0x12;
          local_e4.cx = local_e4.cx + 1;
          pCVar6 = pCVar6 + 0x26;
        } while (local_e4.cx < 1);
        local_dc = local_dc + 1;
        answer += 0x26;
      } while ((int)local_dc < DialogAnswerCountA);
    }
    Gfx::Color3f(1.0f, 1.0f, 1.0f);  // 0x3f800000 = bits de 1.0f
    return 0;
  case 0x8c:
    iVar3 = RenderMatchScore();
    return iVar3;
  case 0x8f:
    m_dwTextColor = 0xff0080ff;
    gFont.SelectFont(gFont.GetTextDC(),(HGDIOBJ)gFont.GetFont(FONT_BOLD));
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText8F);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText8F,iVar3,ptVar17);
    ppCVar11 = DlgText8F;
    break;
  case 0x90:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText8A);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText8A,iVar3,ptVar17);
    ppCVar11 = DlgText8A;
    break;
  case 0x91:
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)&StatsPanelLabel);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)&StatsPanelLabel,iVar3,ptVar17);
    ppCVar11 = StatsPanelLabel;
    break;
  case 0x97:
  case 0x99:
    local_dc = local_d8 + 0x1e;
    local_d8 = 0x15e;
    if (InGameUiState == 0x99) goto LAB_0051d371;
    if (ItemActionMode != 2) {
      if (ItemActionMode != 3) {
        if (ItemActionMode != 4) goto LAB_0051d371;
        pCVar6 = pCVar2 + 0x2d;
      }
      local_d8 = 0x140;
      local_dc = (unsigned int)(uintptr_t)pCVar6;
      goto LAB_0051d371;
    }
    local_d8 = 0x140;
    gFont.SelectFont(gFont.GetTextDC(),(HGDIOBJ)gFont.GetFont(FONT_BOLD));
    Gfx::Color3f(1.0f, 1.0f, 0.0f);
    uVar5 = ((int)MixType < 0) - 1 & MixType;
    if (MixType == 0xb) {
      uVar5 = 7;
LAB_0051d2dd:
      iVar3 = uVar5 + 0x25f;
    }
    else {
      iVar3 = uVar5 + 0x259;
      if (4 < (int)uVar5) goto LAB_0051d2dd;
    }
    ptVar17 = &local_d0;
    pCVar6 = GlobalText[iVar3];
    iVar3 = Platform::TextLength(pCVar6);
    gFont.MeasureText(gFont.GetTextDC(),pCVar6,iVar3,ptVar17);
    UI_RenderText(0x140 - ((uint)(local_d0.cx * 0x280) / gWindow.GetWidth() >> 1),(unsigned int)(uintptr_t)(pCVar2 + 0x19),pCVar6,
                 (LPSIZE)0x0,'\0',0);
    local_dc = (unsigned int)(uintptr_t)(pCVar2 + 0x3b);
    gFont.SelectFont(gFont.GetTextDC(),(HGDIOBJ)gFont.GetFont(FONT_NORMAL));
LAB_0051d371:
    iVar3 = 0;
    if (MessageBoxLineCount < 1) {
      return MessageBoxLineCount;
    }
    do {
      Gfx::Color3f(1.0f, 0.7f, 0.0f);
      gFont.SelectFont(gFont.GetTextDC(),(HGDIOBJ)gFont.GetFont(FONT_BOLD));
      if (iVar3 == 0) {
        if (ItemActionMode == 1) {
          uVar10 = 0;
LAB_0051d3cf:
          Gfx::Color3f(1.0f, *(float*)&uVar10, *(float*)&uVar10);
        }
      }
      else if ((iVar3 == 3) && (ItemActionMode == 3)) {
        uVar10 = 0x3dcccccd;
        goto LAB_0051d3cf;
      }
      if (ItemActionMode == 2) {
        Gfx::Color3f(0.9f, 0.9f, 1.0f);
      }
      ptVar17 = &local_d0;
      pCVar6 = MessageBoxCustomBuf + iVar3 * 0x26;
      iVar4 = Platform::TextLength(pCVar6);
      gFont.MeasureText(gFont.GetTextDC(),pCVar6,iVar4,ptVar17);
      pCVar2 = (LPCSTR)(uintptr_t)local_dc;
      UI_RenderText((int)local_d8 - ((uint)(local_d0.cx * 0x280) / gWindow.GetWidth() >> 1),local_dc,pCVar6
                   ,(LPSIZE)0x0,'\0',0);
      local_dc = (unsigned int)(uintptr_t)(pCVar2 + 0x12);
      iVar3 = iVar3 + 1;
      if (MessageBoxLineCount <= iVar3) {
        return MessageBoxLineCount;
      }
    } while( true );
  case 0x98:
    ptVar17 = &local_e4;
    m_dwTextColor = 0xff0000ff;
    iVar3 = Platform::TextLength((LPCSTR)DlgText98_0);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText98_0,iVar3,ptVar17);
    UI_RenderText(0x140 - ((uint)(local_e4.cx * 0x280) / gWindow.GetWidth() >> 1),(unsigned int)(uintptr_t)(pCVar2 + 9),
                 (LPCSTR)DlgText98_0,(LPSIZE)0x0,'\0',0);
    ptVar17 = &local_e4;
    iVar3 = Platform::TextLength((LPCSTR)DlgText98_1);
    gFont.MeasureText(gFont.GetTextDC(),(LPCSTR)DlgText98_1,iVar3,ptVar17);
    pCVar6 = pCVar2 + 0x15;
    ppCVar11 = DlgText98_1;
LAB_0051ca70:
    uVar9 = UI_RenderText(0x140 - ((uint)(local_e4.cx * 0x280) / gWindow.GetWidth() >> 1),(unsigned int)(uintptr_t)pCVar6,
                         (LPCSTR)ppCVar11,(LPSIZE)0x0,'\0',0);
    return (int)uVar9;
  case 0x9a:
    uVar9 = GuildOverview_Render();
    return (int)uVar9;
  }
  uVar9 = UI_RenderText(0x140 - ((uint)(local_e4.cx * 0x280) / gWindow.GetWidth() >> 1),(unsigned int)(uintptr_t)pCVar6,
                       (LPCSTR)ppCVar11,(LPSIZE)0x0,'\0',0);
  return (int)uVar9;
}

// UI_TextBitmap.cpp

#ifdef MU_SDL_FONTS

// DESVIACION (Fase 4, texto Unicode): en SDL3 la burbuja de chat no se
// rasteriza a una superficie de CPU para subirla como textura cada vez.
// Font_RenderTextToBitmap sólo anota qué hay que dibujar y con qué colores,
// y Font_RenderBitmapText lo dibuja por el atlas en el mismo lugar que el
// quad original: fondo m_dwBackColor hasta la columna de corte, prefijo
// (guild) en SetTextColor_0 y el resto en m_dwTextColor, modulado por el
// color del caller como RenderBitmap. Diferencia conocida: un texto con alfa
// parcial (el desvanecido de 0x80) ahora se mezcla con el fondo de la burbuja
// en vez de reemplazarlo píxel a píxel.
namespace pc_m13_1 {
struct PendingBubble {
    bool valid = false;
    bool text = false;
    int width = 0, height = 0, x = 0, split = 0, prefixWidth = 0;
    char prefix[256], main[1024];
    DWORD textColor = 0, prefixColor = 0, backColor = 0;
} pending;

void Channels(DWORD color, const float caller[4], unsigned char out[4])
{
    out[0] = (unsigned char)((float)( color        & 0xFF) * caller[0] + 0.5f);
    out[1] = (unsigned char)((float)((color >>  8) & 0xFF) * caller[1] + 0.5f);
    out[2] = (unsigned char)((float)((color >> 16) & 0xFF) * caller[2] + 0.5f);
    out[3] = (unsigned char)((float)((color >> 24) & 0xFF) * caller[3] + 0.5f);
}
}
using namespace pc_m13_1;
#endif

// FUN_0047f360 @ 0x0047F360 — Font_RenderTextToBitmap (~93 lines)
// TextOutA to m_hFontDC, then pixel-copy loop: nonzero->m_dwTextColor, zero->m_dwBackColor.
void __cdecl Font_RenderTextToBitmap(int p1, int p2, LPCSTR p3, int p4, int p5, int p6, int p7, int p8, LPCSTR p9) {
    // 0x0047F360 — text render to bitmap with color mask
    // Renders text string to m_hFontDC, then copies pixels to Bitmaps[0] pixel buffer
    // applying color mask: nonzero pixels → m_dwTextColor (or prefix color), zero → m_dwBackColor
    // p1 = bitmap width, p2 = bitmap height, p3 = main text, p6 = x offset
    // p8 = color split X (0 = use p1), p9 = prefix string (optional)
    (void)p4; (void)p5; (void)p7;

    RenderProfile::TextScope profileWholeText(RenderProfile::TextWork::Total);
#ifdef MU_SDL_FONTS
    {
        int width = p1;
        const int maxW = (int)(*(float*)(&BitmapsWidth));
        if (maxW > 0 && width > maxW) width = maxW;
        const int maxH = (int)(*(float*)(&BitmapsHeight));
        pending.valid = true;
        pending.text = *p3 != '\n';
        pending.width = width;
        pending.height = maxH < p2 ? maxH : p2;
        pending.x = p6;
        pending.split = p8 ? p8 : p1;
        snprintf(pending.prefix, sizeof(pending.prefix), "%s", (pending.text && p9) ? p9 : "");
        snprintf(pending.main, sizeof(pending.main), "%s", pending.text ? p3 : "");
        pending.prefixWidth = p1;
        if (pending.text) {
            SIZE sz = {};
            if (p9) gFont.MeasureText(gFont.GetTextDC(), p9, Platform::TextLength(p9), &sz);
            pending.prefixWidth = p9 ? sz.cx : 0;
        }
        pending.textColor = m_dwTextColor;
        pending.prefixColor = SetTextColor_0;
        pending.backColor = m_dwBackColor;
        return;
    }
#endif
    gFont.BeginTextMask();
    int bmpWidth = p1;
    // IDA inicializa `sz.cx = a1` ANTES del check de '\n' (sub_47F360 L21-23).
    // Si el texto empieza en '\n' la función saltea todo el TextOut y sz.cx
    // queda en a1, así que el split de color nunca se cruza y la fila entera se
    // pinta con SetTextColor_0.
    int prefixWidth = bmpWidth;

    if (*p3 != '\n') {
        // Render optional prefix string
        if (p9 == NULL) {
            prefixWidth = 0;
        } else {
            SIZE sz;
            int prefixLen = Platform::TextLength(p9);
            gFont.MeasureText(gFont.GetTextDC(), p9, prefixLen, &sz);
            prefixWidth = sz.cx;

            // Output prefix text at (p6, 0)
            int slen = Platform::TextLength(p9);
            gFont.DrawTextMask(gFont.GetTextDC(), p6, 0, p9, slen);
        }

        // Set text color to white for main text
        gFont.SetMaskColor(0xffffff);

        // Output main text at (prefixWidth + p6, 0)
        int mainLen = Platform::TextLength(p3);
        gFont.DrawTextMask(gFont.GetTextDC(), prefixWidth + p6, 0, p3, mainLen);
    }

    RenderProfile::TextScope profileText(RenderProfile::TextWork::Compose);

    // If p8 == 0, use p1 (bitmap width) as the color-split boundary
    if (p8 == 0) {
        p8 = bmpWidth;
    }

    // Clamp height to Bitmaps[0].Height (float → int)
    int maxH = (int)(*(float*)(&BitmapsHeight));
    int height = p2;
    if (maxH < p2) {
        height = maxH;
    }

    // DESBORDE (2026-10-02, issue #75): IDA sub_47F360 clampea el ALTO contra
    // Bitmaps[0].Height pero NO el ancho -- su loop corre `v16 < v10` con v10 = a1
    // crudo.  El destino es Bitmaps[0].Buffer, 256x32 DWORDs (stride 1024 B), asi
    // que el original se apoya en un invariante: que el texto nunca sea mas ancho
    // que el bitmap de fuente.  Nuestro port rompe ese invariante por dos motivos
    // propios -- el Text.bmd en espanol tiene filas de hasta 266 bytes, y
    // GetTextExtentPointA devuelve pixeles de VENTANA, asi que por encima de
    // 640x480 los anchos escalan.  Con eso cada linea larga escribia DWORDs fuera
    // del buffer y corrompia el heap; la victima cambiaba con el layout (de ahi
    // los crash en direcciones distintas, incluso dentro de gdi32 con handles
    // validos).  Desviacion deliberada: acotamos igual que el alto.
    const int maxW = (int)(*(float*)(&BitmapsWidth));
    if (maxW > 0 && bmpWidth > maxW) {
        bmpWidth = maxW;
    }

    // Pixel-copy loop: read 3-byte pixels from ppvBits, write 4-byte DWORD to Bitmaps[0] buffer
    // Bitmaps[0] buffer stride = 0x100 DWORDs per row (256 pixels * 4 bytes)
    // ppvBits stride = 0x600 bytes per row (512 pixels * 3 bytes, or 256 * 6 — double-height?)
    DWORD* dstRow = (DWORD*)Bitmaps[0].Buffer;
    char*  srcRow = (char*)gFont.GetTextBits();

    // Guard (no está en IDA): `srcRow = ppvBits_055c9e4c` es el puntero a los
    // bits del DIB de la fuente (lo crea Font_BuildLayout vía CreateDIBSection,
    // en Render/Font_Layout.cpp); si esa init no corrió todavía queda en nullptr.
    // Mismo guard que usa HUD_Pass4.cpp para este idéntico pixel-copy.
    if (!dstRow || !srcRow) {
        return;
    }

    if (height > 0) {
        int rowsLeft = height;
        do {
            int col = 0;
            DWORD* dst = dstRow;
            char* src = srcRow;
            if (bmpWidth > 0) {
                do {
                    DWORD color;
                    if (*src == '\0') {
                        // Background pixel: m_dwBackColor if col < p8, else 0 (transparent)
                        // asm: SETGE(col>=p8)→DEC→AND m_dwBackColor
                        color = (col < p8) ? m_dwBackColor : 0;
                    } else {
                        // Text pixel: use prefix color if col < prefixWidth, else m_dwTextColor
                        if (col < prefixWidth) {
                            // 0x00559C7C — IDA `SetTextColor_0`: color del prefijo (nombre de guild).
                            // LegacySetTextColor0 y SetTextColor_0 son la misma memoria (unificados en globals.h).
                            color = SetTextColor_0;
                        } else {
                            color = m_dwTextColor;  // m_dwTextColor
                        }
                    }
                    *dst = color;
                    src += 3;
                    dst++;
                    col++;
                } while (col < bmpWidth);
            }
            rowsLeft--;
            dstRow += 0x100;   // 256 DWORDs per row
            srcRow += 0x600;   // 1536 bytes per row (512 * 3)
        } while (rowsLeft != 0);
    }
}

// FUN_0047f4c0 @ 0x0047F4C0 — Font_RenderBitmapText (~64 lines)
// glTexImage2D uploads Bitmaps[0xd]. Clamps to screen bounds. RenderBitmap.
// Font_RenderBitmapText (IDA-activated)
void __cdecl Font_RenderBitmapText(int a1, int a2, float Width, float Height, int a5, int a6, float a7, int a8)
{
  int v8; // ecx
  DWORD v9; // eax
  int v10; // edi
  DWORD v11; // eax
  signed int v12; // esi
  float x; // [esp+0h] [ebp-34h]
  float y; // [esp+4h] [ebp-30h]
  float uWidth; // [esp+18h] [ebp-1Ch]
  float vHeight; // [esp+1Ch] [ebp-18h]
  float Widtha; // [esp+40h] [ebp+Ch]
  float Heighta; // [esp+44h] [ebp+10h]

  RenderProfile::TextScope profileWholeText(RenderProfile::TextWork::Total);
  RenderProfile::TextString(true);
#ifndef MU_SDL_FONTS
  { RenderProfile::TextScope profileText(RenderProfile::TextWork::Upload);
  Gfx::BindTexture(Bitmaps[0].TextureNumber);
  Gfx::TexImage2D(Bitmaps[0].Components, (long long)Bitmaps[0].Width, (long long)Bitmaps[0].Height, Gfx::Format::RGBA, Bitmaps[0].Buffer);
  }
#endif
  // DESVIACION (Fase 4, pantalla ancha): los límites son los de la ventana, no
  // los del 4:3 de la interfaz (`off` píxeles a cada lado; 0 en 4:3).
  const int off = (BYTE)(a7) ? gWindow.GetRightShift() : gWindow.GetUiOffsetX();
  v8 = a1;
  if ( a1 < -off )
  {
    v8 = -off;
    a1 = -off;
  }
  if ( (BYTE)(a7) )
  {
    v9 = 640 * LODWORD(Width) / gWindow.GetWidth();
    const int limit = a8 + gWindow.GetRightShift();
    if ( (int)(v9 + v8) > limit )
    {
      a1 = limit - v9;
    }
  }
  else if ( (int)LODWORD(Width) + v8 > (int)gWindow.GetWidth() + off )
  {
    a1 = (int)gWindow.GetWidth() + off - (int)LODWORD(Width);
  }
  if ( HudTextVisibleFlag )
  {
    v10 = a2;
    if ( a2 < 0 )
    {
      v10 = 0;
      a2 = 0;
    }
    if ( (BYTE)(a7) )
    {
      v11 = 480 * LODWORD(Height) / gWindow.GetHeight();
      if ( v11 + v10 > 0x1B1 )
      {
        a2 = 433 - v11;
      }
    }
    else
    {
      v12 = gWindow.GetHeight() - (int)(47 * gWindow.GetHeight()) / 640;
      if ( LODWORD(Height) + v10 > v12 )
      {
        a2 = v12 - LODWORD(Height);
      }
    }
  }
  Heighta = (float)SLODWORD(Height);
  Widtha = (float)SLODWORD(Width);
  vHeight = (Heighta + 0.0099999998) / Bitmaps[0].Height;
  uWidth = (Widtha + 0.0099999998) / Bitmaps[0].Width;
  y = (float)a2;
  x = (float)a1;
#ifdef MU_SDL_FONTS
  (void)uWidth; (void)vHeight;
  if (!pending.valid) return;
  pending.valid = false;
  // Mismo rectángulo que RenderBitmap(..., 0, a7): con a7 las coordenadas
  // están en el espacio 640x480 y se escalan; sin a7 ya son píxeles.
  if ((BYTE)(a7)) { x = Screen_ToGLX(x); y = Screen_ToGLY(y); }
  const float top = (float)gWindow.GetHeight() - y;
  float caller[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
  Gfx::CurrentColor(caller);
  const int rows = pending.height < (int)Heighta ? pending.height : (int)Heighta;
  const int cols = pending.width < (int)Widtha ? pending.width : (int)Widtha;
  const int backCols = pending.split < cols ? pending.split : cols;
  unsigned char c[4];
  Gfx::PushAttrib(Gfx::AttribEnable | Gfx::AttribCurrent);
  Channels(pending.backColor, caller, c);
  if (c[3] && backCols > 0 && rows > 0) {
      Gfx::Disable(Gfx::Cap::Texture2D);
      BufferedDraw::Color4ub(c[0], c[1], c[2], c[3]);
      BufferedDraw::Begin(BufferedDraw::Primitive::Quads);
      BufferedDraw::Vertex2f(x, top - rows);
      BufferedDraw::Vertex2f(x + backCols, top - rows);
      BufferedDraw::Vertex2f(x + backCols, top);
      BufferedDraw::Vertex2f(x, top);
      BufferedDraw::End();
  }
  if (pending.text) {
      TEXTMETRICA tm = {};
      const int ascent = gFont.TextMetrics(gFont.GetTextDC(), &tm) ? tm.tmAscent : 11;
      const float baseline = top - (float)ascent;
      RenderProfile::TextScope profileText(RenderProfile::TextWork::Draw);
      if (pending.prefix[0]) {
          Channels(pending.prefixColor, caller, c);
          if (const auto* shaped = gFont.Shape(gFont.GetTextDC(), pending.prefix, (int)strlen(pending.prefix)))
              TextAtlas::Draw(*shaped, x + pending.x, baseline, c[0], c[1], c[2], c[3]);
      }
      Channels(pending.textColor, caller, c);
      if (const auto* shaped = gFont.Shape(gFont.GetTextDC(), pending.main, (int)strlen(pending.main)))
          TextAtlas::Draw(*shaped, x + pending.x + pending.prefixWidth, baseline, c[0], c[1], c[2], c[3]);
  }
  Gfx::PopAttrib();
#else
  RenderBitmap(0, x, y, Widtha, Heighta, 0.0, 0.0, uWidth, vHeight, 0, SLOBYTE(a7));
#endif
}


extern "C" int Text_MeasureOrthoWidth(const char* text);   // UI/UI_LegacyExterns.cpp

// UI_Tooltip.cpp


extern "C" int Text_MeasureOrthoWidth(const char* text);

// RenderTipText vive en Render/HUD_Pass4.cpp.

namespace UIState {

bool HasTextInput()
{
    // DLL Defines.h: CheckInputInterfaces; ImeModeFlag es TabInputEnable.
    return InputEnable || GuildInputEnable || GoldInputEnable || ImeModeFlag;
}

bool HasModalDialog() { return InGameUiState != 0; } // ErrorMessage
bool IsItemMovePending() { return ItemMoveInFlightFlag != 0; } // EquipmentItem
bool IsMixBusy() { return MixState != 0; }

// IDA: GetScreenWidth (0x004CB520), flag de apertura de quest.
bool IsQuestPanelOpen()
{
    constexpr size_t OpenFlag = 0x1C87F;
    return g_csQuest && *((const BYTE*)(uintptr_t)g_csQuest + OpenFlag) != 0;
}

bool HasRightPanel()
{
    return InventoryOpened || CharacterOpened || GuildOpened || PartyOpened ||
        ShopOpened || WarehouseOpened || ChaosMixOpened || TradeOpened ||
        EventWindowOpened || GuildCreatorOpened || _g_bEventChipDialogEnable ||
        ServerDivisionOpened || IsQuestPanelOpen();
}

bool CanOpenInformationalPanel()
{
    // Conserva los bloqueos de M/H; la alternancia lateral se integra con su UI.
    return SceneFlag == 5 && !HasTextInput() && !HasModalDialog() &&
        !IsItemMovePending() && !HasRightPanel();
}

// Panel lateral (H): se alterna con inventario/personaje/guild/party, pero no se
// abre sobre una ventana de NPC, trade, creador de guild u otra con su propio cierre.
bool CanOpenSidePanel()
{
    return SceneFlag == 5 && !HasTextInput() && !HasModalDialog() && !IsItemMovePending() &&
        !(ShopOpened || WarehouseOpened || ChaosMixOpened || TradeOpened ||
          EventWindowOpened || GuildCreatorOpened || _g_bEventChipDialogEnable ||
          ServerDivisionOpened || IsQuestPanelOpen());
}

bool CanQueryChaosRate()
{
    // Chaos debe estar abierto; no comparte el bloqueo de paneles informativos.
    return ChaosMixOpened && !IsItemMovePending() && !IsMixBusy();
}

void CaptureMouseForUI() { MouseOnWindowFlag = 1; } // MouseOnWindow

} // namespace UIState
