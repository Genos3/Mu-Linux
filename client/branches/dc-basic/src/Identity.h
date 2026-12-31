#pragma once
#include "IIdentity.h"
#ifdef _WIN32
#include "Win32Identity.h"
#else
#include "PosixIdentity.h"
#endif
namespace Platform {
inline IIdentity& GetIdentity() {
#ifdef _WIN32
    static Win32Identity identity;
#else
    static PosixIdentity identity;
#endif
    return identity;
}
}
