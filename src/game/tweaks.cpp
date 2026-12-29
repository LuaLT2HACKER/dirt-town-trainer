#include "tweaks.h"
#include "walk.h"
#include "sig.h"
#include "log.h"
#include <windows.h>
#include <atomic>
#include <cstring>

namespace {
// The game reads each setting with:  lea r8,[rbx+FIELD] ; lea rdx,[rip+"name"] ; call read
struct Field { const char* name; uint32_t off; float orig; bool written; };
Field g_f[] = { {"chain.break_kn"}, {"chain.break_stretch"}, {"chain.snap_kn"}, {"camera.distance"} };
std::atomic<bool> g_noSnap{false};
std::atomic<float> g_cam{1.f};
void* g_state = nullptr;
}

bool TweaksInit()
{
    for (uint8_t* h : SigFindAll("4C 8D 83 ?? ?? ?? ?? 48 8D 15")) {
        const char* s = (const char*)SigRel32(h + 10);
        if (IsBadReadPtr(s, 24)) continue;
        for (auto& f : g_f)
            if (!strcmp(s, f.name)) { uint32_t o = SigU32(h + 3); if (o > 0x100 && o < 0x2000) f.off = o; }
    }
    for (auto& f : g_f) Log("tweaks: %s %s (+0x%X)", f.name, f.off ? "found" : "not found", f.off);
    return TweaksChain() || TweaksCamera();
}
bool TweaksChain() { return g_f[0].off && g_f[1].off && g_f[2].off && SpeedAvatarOffset(); }
bool TweaksCamera() { return g_f[3].off && SpeedAvatarOffset(); }

void TweaksControl(bool noSnap, float camScale)
{
    g_noSnap = noSnap;
    g_cam = (camScale >= 1.f && camScale <= 100.f) ? camScale : 1.f;
}

void TweaksOnTick(void* state)
{
    uint32_t base = SpeedAvatarOffset();
    if (!state || !base) return;
    if (state != g_state) { g_state = state; for (auto& f : g_f) f.written = false; }
    float cam = g_cam;
    for (int i = 0; i < 4; i++) {
        Field& f = g_f[i];
        if (!f.off) continue;
        float* p = (float*)((uint8_t*)state + base + f.off);
        bool on = i < 3 ? g_noSnap.load() : cam > 1.01f;
        if (on) {
            if (!f.written) { f.orig = *p; f.written = true; }
            // Only touch a value that looks like the game's own: positive and finite.
            if (f.orig > 0 && f.orig < 1e7f) *p = i < 3 ? 1e9f : f.orig * cam;
        } else if (f.written) {
            if (f.orig > 0 && f.orig < 1e7f) *p = f.orig;
            f.written = false;
        }
    }
}
