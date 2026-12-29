// Injected into the game: scales the clocks the game reads.
#include <windows.h>
#include "MinHook.h"
#include "shared.h"

static Shared* shm;
static BOOL (WINAPI *realQpc)(LARGE_INTEGER*);
static ULONGLONG (WINAPI *realTick64)();
static DWORD (WINAPI *realTick)();
static DWORD (WINAPI *realTime)();

// Each clock keeps its own base so changing speed never makes time jump backwards.
struct Clock { LONGLONG real = 0; double fake = 0; bool on = false; SRWLOCK lock = SRWLOCK_INIT; };
static Clock cQpc, cTick64, cTime;

static double speed() {
    // Fall back to normal speed if the trainer is closed or has crashed.
    if (realTick64() - shm->beat > 2000) return 1.0;
    double s = shm->speed;
    return (s >= 0.25 && s <= 5.0) ? s : 1.0;
}
static LONGLONG scale(Clock& c, LONGLONG now) {
    AcquireSRWLockExclusive(&c.lock);
    if (!c.on) { c.real = now; c.fake = (double)now; c.on = true; }
    if (now > c.real) { c.fake += (now - c.real) * speed(); c.real = now; }
    LONGLONG r = (LONGLONG)c.fake;
    ReleaseSRWLockExclusive(&c.lock);
    return r;
}
static BOOL WINAPI hQpc(LARGE_INTEGER* p) {
    BOOL ok = realQpc(p);
    if (ok) p->QuadPart = scale(cQpc, p->QuadPart);
    return ok;
}
static ULONGLONG WINAPI hTick64() { return scale(cTick64, realTick64()); }
static DWORD WINAPI hTick() { return (DWORD)hTick64(); }
static DWORD WINAPI hTime() { return (DWORD)scale(cTime, realTime()); }

static DWORD WINAPI init(void*) {
    HANDLE m = CreateFileMappingW(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, sizeof(Shared), SHM_NAME);
    if (!m) return 1;
    shm = (Shared*)MapViewOfFile(m, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Shared));
    if (!shm || MH_Initialize() != MH_OK) return 1;
    // realTick64 must be valid before any hook runs.
    realTick64 = GetTickCount64;
    MH_CreateHookApi(L"kernel32", "GetTickCount64", (void*)hTick64, (void**)&realTick64);
    MH_CreateHookApi(L"kernel32", "GetTickCount", (void*)hTick, (void**)&realTick);
    MH_CreateHookApi(L"kernel32", "QueryPerformanceCounter", (void*)hQpc, (void**)&realQpc);
    if (LoadLibraryW(L"winmm.dll"))
        MH_CreateHookApi(L"winmm", "timeGetTime", (void*)hTime, (void**)&realTime);
    MH_EnableHook(MH_ALL_HOOKS);
    return 0;
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD why, void*) {
    if (why == DLL_PROCESS_ATTACH) { DisableThreadLibraryCalls(h); CloseHandle(CreateThread(0, 0, init, 0, 0, 0)); }
    return TRUE;
}
