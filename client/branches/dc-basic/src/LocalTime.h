#pragma once
#include "ITimer.h"
#ifdef _WIN32
#include <windows.h>
#else
#include <chrono>
#include <ctime>
#include <stdexcept>
#endif
namespace Platform {
inline LocalDateTime ReadLocalTime() {
#ifdef _WIN32
    SYSTEMTIME t; GetLocalTime(&t);
    return {t.wYear,t.wMonth,t.wDayOfWeek,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds};
#else
    SYSTEMTIME st = {};
    GetLocalTime(&st);
    const DWORD millis = GetTickCount64() % 1000;
    return {static_cast<uint16_t>(t.tm_year+1900),static_cast<uint16_t>(t.tm_mon+1),
        static_cast<uint16_t>(t.tm_wday),static_cast<uint16_t>(st.wDay),
        static_cast<uint16_t>(st.wHour),static_cast<uint16_t>(st.wMinute),
        static_cast<uint16_t>(st.wSecond),static_cast<uint16_t>((millis%1000+1000)%1000)};
#endif
}
}
