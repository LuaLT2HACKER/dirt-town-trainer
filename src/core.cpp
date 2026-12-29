// Injected into the game: scales the clocks the game reads.
#include <windows.h>
#include "MinHook.h"
#include <cstdio>
#include "shared.h"
#include "game/game.h"
#include "game/walk.h"
#include "game/teleport.h"
#include "game/weather.h"
#include "game/blast.h"
#include "game/truckload.h"
#include "game/tweaks.h"
#include "game/compact.h"
#include "game/control.h"
#include "game/log.h"
#include "game/overlay.h"
#include "game/camera.h"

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
    double s = shm->cmd.speed;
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

unsigned long long RealMs() { return realTick64(); }

static void copy(char* out, size_t n, const std::string& s) { snprintf(out, n, "%s", s.c_str()); }

// Runs ten times a second: passes the window's settings to the game features and reports back.
static void pump(const Status& have, Cmd& seen) {
    bool alive = realTick64() - shm->beat <= 2000;
    Cmd c = alive ? shm->cmd : Cmd();   // window closed: everything goes back to normal
    SpeedSetMultiplier(c.walk >= 0.25f && c.walk <= 10 ? c.walk : 1);
    BlastControl(c.charges, c.noDelay, c.noSafety, c.drill, c.blast);
    CompactControl(c.fullPack);
    FlyControl(c.fly);
    TweaksControl(c.noSnap, c.camDist);
    WeatherControl(c.holdWeather, c.temp, c.rain, c.snow, c.holdHour, c.hour);
    TeleportStatus t = TeleportGetStatus();
    GameStatus g = GameGetStatus();
    if (alive) {
        if (c.moneySeq != seen.moneySeq && g.in_site) {
            if (c.moneyAdd >= 0) GameAddMoney(c.moneyAdd); else GameRemoveMoney(-c.moneyAdd, true);
        }
        if (c.seasonSeq != seen.seasonSeq) WeatherSeason(c.season);
        if (c.tpSeq != seen.tpSeq) TeleportTo(c.tpX, c.tpZ);
        c.machineName[47] = c.material[31] = 0;
        if (c.machineSeq != seen.machineSeq) TeleportToMachine((uintptr_t)c.machineId, c.machineName);
        if (c.fillSeq != seen.fillSeq) TruckFill(c.material, c.amount);
        seen = c;
    }
    Status st = have;
    st.beat = realTick64();
    st.inSite = g.in_site || t.in_site; st.onFoot = t.on_foot;
    st.balance = g.balance; st.x = t.x; st.z = t.z;
    st.teleport = t.available; st.walk = SpeedGetStatus().available; st.money = g.hooked;
    st.flyCam = CameraReady();
    st.machineCount = 0;
    for (auto& m : t.machines) {
        if (st.machineCount == 48) break;
        Machine& o = st.machines[st.machineCount++];
        o.id = m.id; copy(o.name, sizeof o.name, m.name);
    }
    std::string fill = TruckStatus();
    copy(st.message, sizeof st.message, fill.empty() ? t.last : fill);
    st.overlayBeat = shm->st.overlayBeat;
    shm->st = st;
}

static DWORD WINAPI init(void*) {
    HANDLE m = CreateFileMappingW(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, sizeof(Shared), SHM_NAME);
    if (!m) return 1;
    shm = (Shared*)MapViewOfFile(m, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Shared));
    if (!shm || MH_Initialize() != MH_OK) return 1;
    realTick64 = GetTickCount64;
    Cmd seen = shm->cmd;   // don't replay actions from before this attach
    MH_CreateHookApi(L"kernel32", "GetTickCount64", (void*)hTick64, (void**)&realTick64);
    MH_CreateHookApi(L"kernel32", "GetTickCount", (void*)hTick, (void**)&realTick);
    MH_CreateHookApi(L"kernel32", "QueryPerformanceCounter", (void*)hQpc, (void**)&realQpc);
    if (LoadLibraryW(L"winmm.dll"))
        MH_CreateHookApi(L"winmm", "timeGetTime", (void*)hTime, (void**)&realTime);
    MH_EnableHook(MH_ALL_HOOKS);

    // Each feature switches itself off if this game version doesn't match.
    static Status have{};
    GameInit();
    have.weather = WeatherInit();
    have.blast = BlastInit();
    have.truck = TruckLoadInit();
    have.roller = CompactInit();
    TweaksInit();
    have.chain = TweaksChain();
    have.camera = TweaksCamera();
    CameraInit();
    OverlayInit(shm);
    for (;;) { pump(have, seen); Sleep(100); }
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD why, void*) {
    if (why == DLL_PROCESS_ATTACH) { DisableThreadLibraryCalls(h); CloseHandle(CreateThread(0, 0, init, 0, 0, 0)); }
    return TRUE;
}
