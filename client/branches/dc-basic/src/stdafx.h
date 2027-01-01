#pragma once
#include <cstdarg>

#ifdef __DREAMCAST__
#include <stdio.h>
#include <sys/socket.h>
#endif
#include "PlatformHeaders.h"

// OpenGL no se incluye acá: sólo el backend, con Platform/GL/glad.h (3.3 core).

// CRT
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include "DebugHeaders.h"

// Plain C min/max/clamp helpers (replacing std:: templates).
#define MU_MIN(a,b) ((a)<(b)?(a):(b))
#define MU_MAX(a,b) ((a)>(b)?(a):(b))
#define MU_CLAMP(x,lo,hi) ((x)<(lo)?(lo):((x)>(hi)?(hi):(x)))

// Ghidra intrinsic stubs (not available in MSVC)
#define _rand() rand()
static inline double    fsin(double x) { return sin(x); }
#ifndef SQRT
#define SQRT sqrtf
#endif
#if defined(__DREAMCAST__)
static inline double fcos(double x) { return cos(x); }
#elif !defined(fcos)
#define fcos cosf
#endif

// -----------------------------------------------------------------------
// Game state (SceneFlag)
// State 1 = Intro (Webzen logo)
// State 2 = Login
// State 3 = Loading
// State 4 = CharSelect
// State 5 = InGame
// -----------------------------------------------------------------------
extern int SceneFlag; // IDA: SceneFlag (0x005615C0)

// Ventana, instancia, DC de OpenGL (el que recibe SwapBuffers) y tamaño:
// CWindow (Core/Window.h), a través de gWindow. IDA: g_hWnd 0x055C9FFC,
// g_hInst 0x055CA000, g_hDC 0x055CA004, WindowWidth/Height 0x0056156C/70.
// Fuentes y DC de memoria del texto: CFont (Core/Font.h), a través de gFont.
// El DC de OpenGL NO es el DC de memoria del texto (gFont.GetTextDC()).
#include "Window.h"
#include "Network.h"
#include "Font.h"
#include "MapManager.h"

// ── Primitive type aliases (Ghidra pseudo-types) ─────────────────────────────
#include "types.h"
#include "EntityTypes.h"
#include "ModelTypes.h"
#include "ChatTypes.h"
#include "JointTypes.h"

// ── Game type definitions (structs, enums, constants) ────────────────────────
#include "structs.h"
#include "ghidra_compat.h"   // macros del decompile (LODWORD, qmemcpy, ...)

// ── All DAT_ globals and FUN_ forward declarations ──────────────────────────
#include "globals.h"
#include "functions.h"

// ── MuEmu auto-encrypt send() hook ──────────────────────────────────────────
// Redirect every send() call to our MuEmu_send_hook which auto-applies
// MuEmu::EncryptSend if the buffer starts with a plain MuEmu header byte.
// This is a SAFETY NET — explicit MuEmu::EncryptSend calls in send paths
// must still happen.  See src/MuEmu.cpp for the wrapper body.
#if !defined(__DREAMCAST__)
#include "MuEmu.h"
#define send(s, buf, len, flags)  MuEmu_send_hook((s), (buf), (len), (flags))
#endif

#include "Gfx.h"
#include "RenderProfile.h"
