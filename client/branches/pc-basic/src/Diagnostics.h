#pragma once
#include "IDiagnostics.h"
#ifdef _WIN32
#include "Win32Diagnostics.h"
#else
#include "PosixDiagnostics.h"
#endif
namespace Platform {
inline IDiagnostics& GetDiagnostics() {
#ifdef _WIN32
    static Win32Diagnostics diagnostics;
#else
    static PosixDiagnostics diagnostics;
#endif
    return diagnostics;
}
}
