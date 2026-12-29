// Logging, plus empty versions of the upstream features this trainer leaves out.
#include <windows.h>
#include <cstdio>
#include <mutex>
#include "log.h"
#include "minimap.h"
#include "waypoints.h"
#include "shop.h"

static std::mutex g_m;
std::wstring ModFilePath(const wchar_t* name) {
    wchar_t base[MAX_PATH] = L".";
    GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
    std::wstring dir = std::wstring(base) + L"\\DirtTownTrainer";
    CreateDirectoryW(dir.c_str(), 0);
    return dir + L"\\" + name;
}
void Log(const char* fmt, ...) {
    std::lock_guard<std::mutex> l(g_m);
    FILE* f = _wfopen(ModFilePath(L"trainer.log").c_str(), L"a");
    if (!f) return;
    va_list ap; va_start(ap, fmt); vfprintf(f, fmt, ap); va_end(ap);
    fputc('\n', f); fclose(f);
}

void MinimapTick(void*, float (*)(void*, float, float), const float[4]) {}
void WaypointsTick(void*, float (*)(void*, float, float)) {}
void ShopOnTick(void*) {}
