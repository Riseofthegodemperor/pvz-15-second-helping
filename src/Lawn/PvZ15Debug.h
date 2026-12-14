// PvZ 1.5: in-game debug logging to pvz_debug.log next to the exe
#pragma once
#include <cstdio>
#include <cstdarg>
#include <filesystem>
#include <fstream>

static inline void PvZ15Log(const char* fmt, ...)
{
    // One static log file per session, opened at first call
    static std::ofstream gDebugLog;
    if (!gDebugLog.is_open())
    {
        auto aPath = std::filesystem::current_path() / "pvz_debug.log";
        gDebugLog.open(aPath, std::ios::out | std::ios::trunc);
        gDebugLog << "=== PvZ 1.5 debug log ===\n";
        gDebugLog.flush();
    }
    if (!gDebugLog.is_open())
        return;
    char aBuf[512];
    va_list aArgs;
    va_start(aArgs, fmt);
    vsnprintf(aBuf, sizeof(aBuf), fmt, aArgs);
    va_end(aArgs);
    gDebugLog << aBuf << '\n';
    gDebugLog.flush();
}
