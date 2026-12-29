#define IMGUI_DEFINE_MATH_OPERATORS
#include <windows.h>
#include <tlhelp32.h>
#include <d3d11.h>
#include <string>
#include <cmath>
#include <cstdio>
#include <algorithm>
#include "shared.h"
#include "update.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "backends/imgui_impl_win32.h"
#include "backends/imgui_impl_dx11.h"
#include "inject.inl"

static Cmd cmd;
static bool relaunched = false;
static Status st{};
static std::string gameVer = "not running";
static int menuKey = VK_INSERT;
static bool picking = false;
static float spots[3][2]; static bool spotSet[3];
#define C(r,g,b) IM_COL32(r,g,b,255)
static const ImU32 YELLOW = C(255,190,32), INK = C(22,19,17), PANEL = C(36,31,27), LINE = C(68,58,48),
                   TEXT = C(240,232,220), MUTED = C(158,144,128), GREEN = C(112,208,120);
static ImFont* big;
static float S = 1;   // DPI scale

// ---------------------------------------------------------------- game link
static void tick() {
    shm->beat = GetTickCount64();
    DWORD pid = findGame();
    attached = false;
    if (!pid) { if (!IsWindowVisible(win)) ShowWindow(win, SW_SHOW); injected = 0; status = "Waiting for Dirt Town"; return; }
    std::string v = gameVersion(pid);
    if (!v.empty()) {
        gameVer = v;
        if (gameChanged(v)) { status = "Off: Dirt Town updated, waiting for a new release"; return; }
    }
    if (pid != injected) {
        if (loaded(pid, L"dtspeed")) { status = "Restart Dirt Town to load the new version"; return; }
        if (loaded(pid, L"dtcore") || inject(pid)) injected = pid;
        else { status = "Couldn't attach. Try Run as administrator"; return; }
    }
    attached = true;
    status = "Attached to Dirt Town";
}
static void savePos(int i) {
    if (!st.onFoot) return;
    spots[i][0] = (float)st.x; spots[i][1] = (float)st.z; spotSet[i] = true;
}
static void goPos(int i) { if (spotSet[i]) { cmd.tpX = spots[i][0]; cmd.tpZ = spots[i][1]; cmd.tpSeq++; } }
static void money(double v) { cmd.moneyAdd = v; cmd.moneySeq++; }

struct Saved { int magic; Cmd cmd; float spots[3][2]; bool set[3]; int menuKey; };
static std::wstring savePath() {
    wchar_t b[MAX_PATH] = L"."; GetEnvironmentVariableW(L"LOCALAPPDATA", b, MAX_PATH);
    std::wstring d = std::wstring(b) + L"\\DirtTownTrainer"; CreateDirectoryW(d.c_str(), 0);
    return d + L"\\settings.bin";
}
static void save(bool keepToggles) {
    Saved s{(int)sizeof(Saved), keepToggles ? cmd : Cmd(), {}, {}, menuKey};
    memcpy(s.spots, spots, sizeof spots); memcpy(s.set, spotSet, sizeof spotSet);
    writeFile(savePath(), &s, sizeof s);
}
static void load(bool keepToggles) {
    FILE* f = _wfopen(savePath().c_str(), L"rb"); if (!f) return;
    Saved s{};
    if (fread(&s, sizeof s, 1, f) == 1 && s.magic == (int)sizeof(Saved)) {
        if (keepToggles) cmd = s.cmd;   // only after a self-update
        menuKey = s.menuKey;
        memcpy(spots, s.spots, sizeof spots); memcpy(spotSet, s.set, sizeof spotSet);
    }
    fclose(f);
}

// ---------------------------------------------------------------- widgets
static float anim(ImGuiID id, float target, float rate = 14) {
    float* v = ImGui::GetStateStorage()->GetFloatRef(id, target);
    *v += (target - *v) * std::min(1.f, ImGui::GetIO().DeltaTime * rate);
    return *v;
}
static ImU32 mix(ImU32 a, ImU32 b, float t) {
    ImVec4 x = ImGui::ColorConvertU32ToFloat4(a), y = ImGui::ColorConvertU32ToFloat4(b);
    return ImGui::ColorConvertFloat4ToU32(ImLerp(x, y, t));
}
static bool chip(const char* label, bool on = false, float w = 0) {
    ImVec2 t = ImGui::CalcTextSize(label, 0, true), p = ImGui::GetCursorScreenPos();
    ImVec2 sz(w > 0 ? w * S : t.x + 26 * S, 34 * S);
    bool hit = ImGui::InvisibleButton(label, sz);
    float h = anim(ImGui::GetItemID(), ImGui::IsItemHovered() ? 1.f : 0.f);
    auto* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(p, p + sz, on ? YELLOW : mix(LINE, C(100,84,64), h), 8 * S);
    d->AddText(ImVec2(p.x + (sz.x - t.x) / 2, p.y + (sz.y - t.y) / 2), on ? INK : TEXT, label, ImGui::FindRenderedTextEnd(label));
    return hit;
}
static bool toggle(const char* label, const char* hint, bool* v) {
    ImVec2 p = ImGui::GetCursorScreenPos(), sz(ImGui::GetContentRegionAvail().x, 52 * S);
    bool hit = ImGui::InvisibleButton(label, sz);
    if (hit) *v = !*v;
    float t = anim(ImGui::GetItemID(), *v ? 1.f : 0.f);
    auto* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(p, p + sz, ImGui::IsItemHovered() ? C(48,41,35) : PANEL, 10 * S);
    d->AddText(p + ImVec2(14, 8) * S, TEXT, label);
    d->AddText(p + ImVec2(14, 28) * S, MUTED, hint);
    ImVec2 a(p.x + sz.x - 62 * S, p.y + 14 * S);
    d->AddRectFilled(a, a + ImVec2(46, 24) * S, mix(LINE, YELLOW, t), 12 * S);
    d->AddCircleFilled(a + ImVec2(12 + 22 * t, 12) * S, 9 * S, mix(MUTED, INK, t));
    return hit;
}
static void head(const char* text) {
    ImGui::Dummy(ImVec2(0, 6 * S));
    ImGui::PushStyleColor(ImGuiCol_Text, YELLOW); ImGui::TextUnformatted(text); ImGui::PopStyleColor();
}
static bool slider(const char* label, float* v, float lo, float hi, const char* fmt) {
    ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(label);
    ImGui::SameLine(150 * S); ImGui::SetNextItemWidth(-1);
    ImGui::PushID(label);
    bool c = ImGui::SliderFloat("##v", v, lo, hi, fmt, ImGuiSliderFlags_AlwaysClamp);
    ImGui::PopID();
    return c;
}
static bool need(bool have) {   // greys a section out until the game supports it
    bool ok = attached && st.inSite && have;
    if (!ok) {
        ImGui::PushStyleColor(ImGuiCol_Text, MUTED);
        ImGui::TextWrapped(!attached ? "Start Dirt Town to use this." : !st.inSite ? "Load into a site to use this."
                           : "Not supported by this game version.");
        ImGui::PopStyleColor();
    }
    ImGui::BeginDisabled(!ok);
    return ok;
}

// ---------------------------------------------------------------- pages
static void pageDrive() {
    // Tachometer for game speed.
    ImVec2 p = ImGui::GetCursorScreenPos(); float w = ImGui::GetContentRegionAvail().x;
    ImVec2 c(p.x + w / 2, p.y + 118 * S); float r = 104 * S;
    auto* d = ImGui::GetWindowDrawList();
    const float a0 = IM_PI * 0.8f, a1 = IM_PI * 2.2f;
    float shown = anim(ImGui::GetID("needle"), ((float)cmd.speed - 0.25f) / 4.75f, 9);
    d->PathArcTo(c, r, a0, a1, 64); d->PathStroke(LINE, 0, 12 * S);
    d->PathArcTo(c, r, a0, a0 + (a1 - a0) * std::max(shown, 0.001f), 64); d->PathStroke(YELLOW, 0, 12 * S);
    for (int i = 0; i <= 19; i++) {
        float a = a0 + (a1 - a0) * i / 19; ImVec2 u(cosf(a), sinf(a));
        d->AddLine(c + u * (r - 18 * S), c + u * (r - (i % 4 == 3 ? 30 : 24) * S), MUTED, 2 * S);
    }
    float a = a0 + (a1 - a0) * shown;
    d->AddLine(c, c + ImVec2(cosf(a), sinf(a)) * (r - 34 * S), C(255,96,56), 4 * S);
    d->AddCircleFilled(c, 9 * S, TEXT);
    char b[16]; snprintf(b, sizeof b, "%.2fx", cmd.speed);
    ImGui::PushFont(big); ImVec2 t = ImGui::CalcTextSize(b); d->AddText(ImVec2(c.x - t.x / 2, c.y + 30 * S), TEXT, b); ImGui::PopFont();
    ImGui::Dummy(ImVec2(w, 200 * S));
    const float presets[] = {0.5f, 1, 2, 3, 5};
    for (float v : presets) {
        char l[16]; snprintf(l, sizeof l, "%gx##g", v);
        if (chip(l, fabs(cmd.speed - v) < 0.01, 76)) cmd.speed = v;
        ImGui::SameLine();
    }
    ImGui::NewLine();
    head("ON-FOOT SPEED");
    need(st.walk); slider("Walk and run", &cmd.walk, 0.25f, 10, "%.2fx"); ImGui::EndDisabled();
}
static void pageMoney() {
    head("BANK BALANCE");
    bool ok = need(st.money);
    static float shownBal = 0; shownBal += ((float)st.balance - shownBal) * std::min(1.f, ImGui::GetIO().DeltaTime * 8);
    ImGui::PushFont(big); ImGui::Text("$%.0f", ok ? (fabs(shownBal - st.balance) < 1 ? st.balance : shownBal) : 0.0); ImGui::PopFont();
    head("ADD");
    if (chip("+$1,000", false, 126)) money(1000); ImGui::SameLine();
    if (chip("+$10,000", false, 126)) money(10000); ImGui::SameLine();
    if (chip("+$100,000", false, 126)) money(100000);
    head("REMOVE");
    if (chip("-$1,000", false, 126)) money(-1000); ImGui::SameLine();
    if (chip("-$10,000", false, 126)) money(-10000); ImGui::SameLine();
    if (chip("-$100,000", false, 126)) money(-100000);
    ImGui::EndDisabled();
}
static void pageTravel() {
    head("FLY (F5, on foot)");
    need(st.teleport);
    toggle("Fly", "WASD move, Space up, Ctrl down, Shift fast", &cmd.fly);
    if (cmd.fly && !st.flyCam) ImGui::TextDisabled("Camera not found: WASD follows the map, not your view.");
    ImGui::EndDisabled();
    head("SAVED SPOTS");
    need(st.teleport);
    for (int i = 0; i < 3; i++) {
        ImGui::PushID(i);
        ImGui::AlignTextToFramePadding();
        if (spotSet[i]) ImGui::Text("Spot %d   %.0f, %.0f", i + 1, spots[i][0], spots[i][1]);
        else ImGui::Text("Spot %d   empty", i + 1);
        ImGui::SameLine(220 * S); if (chip("Save here", false, 100)) savePos(i);
        ImGui::SameLine(); if (chip("Teleport", false, 100)) goPos(i);
        ImGui::PopID();
    }
    head("JUMP TO A MACHINE (be on foot)");
    ImGui::BeginChild("m", ImVec2(0, 110 * S));
    for (int i = 0; i < st.machineCount; i++) {
        char l[80]; snprintf(l, sizeof l, "%.47s##%d", st.machines[i].name, i);
        if (chip(l, false, 400)) {
            cmd.machineId = st.machines[i].id; snprintf(cmd.machineName, 48, "%.47s", st.machines[i].name); cmd.machineSeq++;
        }
    }
    ImGui::EndChild();
    ImGui::EndDisabled();
}
static void pageWorld() {
    head("WEATHER");
    need(st.weather);
    struct W { const char* n; float t, r, s; };
    static const W w[] = {{"Clear",20,0,0},{"Rain",14,4,0},{"Downpour",12,16,0},{"Snow",-4,0,.02f},{"Blizzard",-12,0,.08f}};
    for (auto& x : w) {
        bool on = cmd.holdWeather && cmd.temp == x.t && cmd.rain == x.r;
        if (chip(x.n, on, 76)) { cmd.holdWeather = !on; cmd.temp = x.t; cmd.rain = x.r; cmd.snow = x.s; }
        ImGui::SameLine();
    }
    ImGui::NewLine();
    head("SEASON");
    const char* s[] = {"Summer", "Fall", "Winter", "Spring"};
    for (int i = 0; i < 4; i++) { if (chip(s[i], false, 96)) { cmd.season = i; cmd.seasonSeq++; } ImGui::SameLine(); }
    ImGui::NewLine();
    head("TIME OF DAY");
    toggle("Freeze the sun", "Holds the hour you pick below", &cmd.holdHour);
    if (slider("Hour", &cmd.hour, 0, 23.9f, "%.1f")) cmd.holdHour = true;
    ImGui::EndDisabled();
}
static void pageWork() {
    head("ROCK AND DIRT");
    need(st.blast);
    toggle("50 charges at once", "Normally 3", &cmd.charges);
    toggle("No firing delay", "Blasts the moment you press fire", &cmd.noDelay);
    toggle("No safety distance", "Fire from right next to the charges", &cmd.noSafety);
    slider("Drill speed", &cmd.drill, 1, 50, "%.0fx");
    slider("Blast size", &cmd.blast, 1, 5, "%.1fx");
    ImGui::EndDisabled();
    head("ROLLER");
    need(st.roller); toggle("One-pass packing", "Ground under the drum goes to 100%", &cmd.fullPack); ImGui::EndDisabled();
    head("TRUCK BED (sit in the dump truck)");
    need(st.truck);
    const char* mats[] = {"dirt", "gravel", "sand"};
    for (auto m : mats) { if (chip(m, !strcmp(cmd.material, m), 90)) snprintf(cmd.material, 32, "%s", m); ImGui::SameLine(); }
    if (chip("Fill it", false, 110)) cmd.fillSeq++;
    slider("Amount", &cmd.amount, 0.5f, 20, "%.1f m3");
    ImGui::EndDisabled();
}

// World effects for your own lobby, driven from the window.
static bool storm = false, disco = false;
static void party(float dt) {
    static float next = 0, sun = 0;
    if (storm && (next -= dt) <= 0) {
        static const float w[][3] = {{14,4,0},{12,16,0},{-4,0,.02f},{-12,0,.08f},{20,0,0}};
        static int i = 0; i = (i + 1 + rand() % 3) % 5;
        cmd.holdWeather = true; cmd.temp = w[i][0]; cmd.rain = w[i][1]; cmd.snow = w[i][2];
        next = 8;
    }
    if (disco) { sun = fmodf(sun + dt * 4, 23.9f); cmd.holdHour = true; cmd.hour = sun; }
}
static void switchOff() {
    cmd.speed = 1; cmd.walk = 1; storm = disco = false;
    cmd.fly = cmd.charges = cmd.noDelay = cmd.noSafety = cmd.fullPack = cmd.holdWeather = cmd.holdHour = false;
    cmd.drill = cmd.blast = 1;
}
static std::string keyName(int vk) {
    switch (vk) {
    case VK_INSERT: return "Insert"; case VK_RSHIFT: return "Right Shift";
    case VK_RCONTROL: return "Right Ctrl"; case VK_RMENU: return "Right Alt";
    }
    UINT sc = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
    char n[32] = {};
    if (GetKeyNameTextA(sc << 16, n, sizeof n)) return n;
    return "Key " + std::to_string(vk);
}
static void pageGame() {
    head("VERSIONS");
    ImGui::Text("Trainer build %d     Game: %s", BUILD, gameVer.c_str());
    if (chip("Switch everything off", false, 220)) switchOff();
    head("MENU KEY");
    std::string l = picking ? "Press a key...##k" : keyName(menuKey) + "##k";
    if (chip(l.c_str(), picking, 160)) picking = true;
    ImGui::SameLine(); ImGui::TextDisabled("Insert always works too");
    head("PARTY");
    need(st.weather);
    if (toggle("Wild weather", "New weather every 8 seconds", &storm) && !storm) cmd.holdWeather = false;
    if (toggle("Time-lapse sun", "A whole day every 6 seconds", &disco) && !disco) cmd.holdHour = false;
    ImGui::EndDisabled();
    need(st.blast);
    bool mega = cmd.charges && cmd.blast >= 5;
    if (toggle("Fireworks mode", "50 charges, 5x blasts, no delay", &mega)) {
        cmd.charges = cmd.noDelay = mega; cmd.blast = mega ? 5.f : 1.f;
    }
    ImGui::EndDisabled();
}

static int page = 0;
static void frame() {
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(0, 0)); ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin("root", 0, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove);
    auto* d = ImGui::GetWindowDrawList();
    float W = io.DisplaySize.x, H = io.DisplaySize.y;
    // Hazard stripe that crawls while attached.
    static float scroll = 0; if (attached) scroll = fmodf(scroll + io.DeltaTime * 14 * S, 28 * S);
    d->AddRectFilled(ImVec2(0, 0), ImVec2(W, 8 * S), YELLOW);
    d->PushClipRect(ImVec2(0, 0), ImVec2(W, 8 * S), true);
    for (float x = -28 * S + scroll; x < W + 28 * S; x += 28 * S)
        d->AddQuadFilled(ImVec2(x, 8 * S), ImVec2(x + 8 * S, 0), ImVec2(x + 22 * S, 0), ImVec2(x + 14 * S, 8 * S), INK);
    d->PopClipRect();
    ImGui::PushFont(big); d->AddText(ImVec2(18 * S, 20 * S), TEXT, "DIRT TOWN"); ImGui::PopFont();
    d->AddText(ImVec2(19 * S, 58 * S), YELLOW, "SITE CONTROL");
    float pulse = 0.6f + 0.4f * sinf((float)ImGui::GetTime() * 3);
    ImVec2 ts = ImGui::CalcTextSize(status.c_str());
    d->AddText(ImVec2(W - ts.x - 18 * S, 30 * S), TEXT, status.c_str());
    d->AddCircleFilled(ImVec2(W - ts.x - 32 * S, 30 * S + ts.y / 2), 5 * S, attached ? GREEN : mix(PANEL, YELLOW, pulse));

    const char* tabs[] = {"Drive", "Money", "Travel", "World", "Work", "Game"};
    float ty = 96 * S;
    float sel = anim(ImGui::GetID("tab"), (float)page);
    d->AddRectFilled(ImVec2(12 * S, ty + sel * 46 * S), ImVec2(112 * S, ty + sel * 46 * S + 40 * S), YELLOW, 9 * S);
    for (int i = 0; i < 6; i++) {
        ImGui::SetCursorScreenPos(ImVec2(12 * S, ty + i * 46 * S));
        if (ImGui::InvisibleButton(tabs[i], ImVec2(100, 40) * S)) page = i;
        d->AddText(ImVec2(28 * S, ty + i * 46 * S + 11 * S), page == i ? INK : ImGui::IsItemHovered() ? TEXT : MUTED, tabs[i]);
    }
    // Pages slide in when you switch.
    static int last = -1; static float slide = 0;
    if (page != last) { last = page; slide = 1; }
    slide = std::max(0.f, slide - io.DeltaTime * 5);
    ImGui::SetCursorScreenPos(ImVec2(130 * S + slide * slide * 30 * S, 92 * S));
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 1 - slide);
    ImGui::BeginChild("page", ImVec2(W - 146 * S, H - 126 * S));
    static const char* who[] = {
        "Co-op sync untested. Game speed may only change your PC.",
        "Host your own lobby so changes can reach friends (untested).",
        "Moves only you. Saved spots are kept on your PC.",
        "World effect: host so friends can see it (untested).",
        "World effect: host so friends can see it (untested).",
        "Made for single player."};
    ImGui::PushStyleColor(ImGuiCol_Text, MUTED); ImGui::TextWrapped("%s", who[page]); ImGui::PopStyleColor();
    (page == 0 ? pageDrive : page == 1 ? pageMoney : page == 2 ? pageTravel : page == 3 ? pageWorld : page == 4 ? pageWork : pageGame)();
    ImGui::EndChild();
    ImGui::PopStyleVar();
    char foot[200];
    snprintf(foot, sizeof foot, "%s", st.message[0] ? st.message : "F6/F7/F8 speed   F9 save spot 1   F10 teleport to it");
    d->AddText(ImVec2(18 * S, H - 26 * S), MUTED, foot);
    char ver[32]; snprintf(ver, sizeof ver, "build %d", BUILD);
    d->AddText(ImVec2(W - ImGui::CalcTextSize(ver).x - 16 * S, H - 26 * S), MUTED, ver);
    ImGui::End();
}

// ---------------------------------------------------------------- window
static ID3D11Device* dev; static ID3D11DeviceContext* ctx; static IDXGISwapChain* swap_; static ID3D11RenderTargetView* rtv;
static void target() {
    ID3D11Texture2D* b = 0;
    if (SUCCEEDED(swap_->GetBuffer(0, IID_PPV_ARGS(&b)))) { dev->CreateRenderTargetView(b, 0, &rtv); b->Release(); }
}
static bool initD3D() {
    DXGI_SWAP_CHAIN_DESC s{}; s.BufferCount = 2; s.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    s.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; s.OutputWindow = win; s.SampleDesc.Count = 1; s.Windowed = TRUE;
    HRESULT h = D3D11CreateDeviceAndSwapChain(0, D3D_DRIVER_TYPE_HARDWARE, 0, 0, 0, 0, D3D11_SDK_VERSION, &s, &swap_, &dev, 0, &ctx);
    if (FAILED(h)) h = D3D11CreateDeviceAndSwapChain(0, D3D_DRIVER_TYPE_WARP, 0, 0, 0, 0, D3D11_SDK_VERSION, &s, &swap_, &dev, 0, &ctx);
    if (FAILED(h)) return false;
    target();
    return true;
}
static DWORD WINAPI checkUpdate(void*) {
    if (update()) PostMessageW(win, WM_UPDATED, 0, 0);
    else InterlockedExchange(&updating, 0);
    return 0;
}
static void startCheck() {
    if (!InterlockedExchange(&updating, 1)) CloseHandle(CreateThread(0, 0, checkUpdate, 0, 0, 0));
}
// Shows or hides the window. Only reacts while the game or the trainer is in front.
static void pollMenuKey() {
    static bool was = true;
    HWND front = GetForegroundWindow(); DWORD pid = 0; GetWindowThreadProcessId(front, &pid);
    if (picking) {
        if (front != win) return;
        for (int vk = 8; vk < 255; vk++) {
            if (vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU) continue;   // use left/right codes
            if (GetAsyncKeyState(vk) & 0x8000) {
                if (vk != VK_ESCAPE) menuKey = vk;
                picking = false; was = true; return;
            }
        }
        return;
    }
    bool down = (GetAsyncKeyState(VK_INSERT) & 0x8000) || (GetAsyncKeyState(menuKey) & 0x8000);
    if (down && !was && (front == win || (injected && pid == injected))) {
        if (IsWindowVisible(win) && !IsIconic(win) && front == win) {
            if (!injected) return;   // nothing to bring it back from without the game
            ShowWindow(win, SW_HIDE);
            HWND game = 0;
            while ((game = FindWindowExW(0, game, 0, 0))) {
                DWORD p = 0; GetWindowThreadProcessId(game, &p);
                if (p == injected && IsWindowVisible(game)) { SetForegroundWindow(game); break; }
            }
        } else {
            ShowWindow(win, SW_RESTORE);
            SetWindowPos(win, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
            SetForegroundWindow(win);
        }
    }
    was = down;
}
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (ImGui::GetCurrentContext() && ImGui_ImplWin32_WndProcHandler(h, m, w, l)) return 1;
    switch (m) {
    case WM_HOTKEY:
        if (w == 1) cmd.speed = std::max(0.25, cmd.speed - 0.25);
        if (w == 2) cmd.speed = 1;
        if (w == 3) cmd.speed = std::min(5.0, cmd.speed + 0.25);
        if (w == 4) savePos(0);
        if (w == 5) goPos(0);
        if (w == 6) cmd.fly = !cmd.fly;
        return 0;
    case WM_TIMER: if (w == 1) tick(); else startCheck(); return 0;
    case WM_SIZE:
        if (swap_ && w != SIZE_MINIMIZED) {
            if (rtv) { rtv->Release(); rtv = 0; }
            swap_->ResizeBuffers(0, LOWORD(l), HIWORD(l), DXGI_FORMAT_UNKNOWN, 0); target();
        }
        return 0;
    case WM_UPDATED: {
        // Relaunch the new exe, keeping the current settings.
        save(true);
        wchar_t me[MAX_PATH]; GetModuleFileNameW(0, me, MAX_PATH);
        std::wstring path = me;
        if (path.size() > 4 && path.substr(path.size() - 4) == L".old") path.resize(path.size() - 4);
        std::wstring line = L"\"" + path + L"\" updated";
        STARTUPINFOW si{sizeof(si)}; PROCESS_INFORMATION pi{};
        for (int i = 1; i <= 6; i++) UnregisterHotKey(h, i);
        if (CreateProcessW(path.c_str(), &line[0], 0, 0, FALSE, 0, 0, 0, &si, &pi)) { relaunched = true; DestroyWindow(h); }
        return 0;
    }
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, PWSTR args, int) {
    bool afterUpdate = wcsstr(args, L"updated") != 0;
    HANDLE map = CreateFileMappingW(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, sizeof(Shared), SHM_NAME);
    shm = map ? (Shared*)MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Shared)) : 0;
    if (!shm) return 1;
    wchar_t me[MAX_PATH]; GetModuleFileNameW(0, me, MAX_PATH);
    DeleteFileW((std::wstring(me) + L".old").c_str());
    load(afterUpdate);
    // Don't replay one-off actions the game has already seen.
    cmd.moneySeq = shm->cmd.moneySeq; cmd.seasonSeq = shm->cmd.seasonSeq; cmd.tpSeq = shm->cmd.tpSeq;
    cmd.machineSeq = shm->cmd.machineSeq; cmd.fillSeq = shm->cmd.fillSeq;

    ImGui_ImplWin32_EnableDpiAwareness();
    HDC dc = GetDC(0); S = GetDeviceCaps(dc, LOGPIXELSX) / 96.f; ReleaseDC(0, dc);
    WNDCLASSW wc{}; wc.lpfnWndProc = proc; wc.hInstance = hi; wc.lpszClassName = L"DTTrainer";
    wc.hCursor = LoadCursorW(0, (LPCWSTR)IDC_ARROW);
    RegisterClassW(&wc);
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT rc{0, 0, (LONG)(580 * S), (LONG)(600 * S)}; AdjustWindowRect(&rc, style, FALSE);
    win = CreateWindowW(L"DTTrainer", L"Dirt Town Trainer", style, CW_USEDEFAULT, CW_USEDEFAULT,
                        rc.right - rc.left, rc.bottom - rc.top, 0, 0, hi, 0);
    if (!initD3D()) { MessageBoxW(0, L"Could not start graphics (Direct3D 11).", L"Dirt Town Trainer", 0); return 1; }
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); io.IniFilename = 0;
    const char* font = "C:\\Windows\\Fonts\\segoeui.ttf", *bold = "C:\\Windows\\Fonts\\bahnschrift.ttf";
    if (GetFileAttributesA(font) != INVALID_FILE_ATTRIBUTES) io.Fonts->AddFontFromFileTTF(font, 16 * S);
    else io.Fonts->AddFontDefault();
    big = GetFileAttributesA(bold) != INVALID_FILE_ATTRIBUTES ? io.Fonts->AddFontFromFileTTF(bold, 34 * S) : io.Fonts->Fonts[0];
    ImGuiStyle& g = ImGui::GetStyle();
    g.WindowPadding = ImVec2(0, 0); g.WindowBorderSize = 0; g.FrameRounding = 8; g.GrabRounding = 8;
    g.ItemSpacing = ImVec2(8, 8); g.FramePadding = ImVec2(10, 7); g.GrabMinSize = 14; g.ScaleAllSizes(S);
    auto col = [&](int i, ImU32 c) { g.Colors[i] = ImGui::ColorConvertU32ToFloat4(c); };
    col(ImGuiCol_WindowBg, INK); col(ImGuiCol_Text, TEXT); col(ImGuiCol_FrameBg, PANEL);
    col(ImGuiCol_FrameBgHovered, LINE); col(ImGuiCol_FrameBgActive, LINE);
    col(ImGuiCol_SliderGrab, YELLOW); col(ImGuiCol_SliderGrabActive, TEXT);
    ImGui_ImplWin32_Init(win); ImGui_ImplDX11_Init(dev, ctx);
    const int keys[] = {VK_F6, VK_F7, VK_F8, VK_F9, VK_F10, VK_F5};
    for (int i = 0; i < 6; i++) RegisterHotKey(win, i + 1, 0, keys[i]);
    ShowWindow(win, SW_SHOW);
    SetTimer(win, 1, 500, 0);
    SetTimer(win, 2, 15 * 60 * 1000, 0);
    tick();
    startCheck();
    for (bool run = true; run;) {
        MSG msg;
        while (PeekMessageW(&msg, 0, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) run = false;
            TranslateMessage(&msg); DispatchMessageW(&msg);
        }
        if (!run) break;
        pollMenuKey();
        party(ImGui::GetIO().DeltaTime);
        memcpy(&shm->cmd, &cmd, sizeof cmd);
        shm->beat = GetTickCount64();
        if (attached) st = shm->st; else st = Status{};
        if (st.beat && GetTickCount64() - st.beat > 2000) st = Status{};
        if (IsIconic(win) || !IsWindowVisible(win)) { Sleep(100); continue; }
        ImGui_ImplDX11_NewFrame(); ImGui_ImplWin32_NewFrame(); ImGui::NewFrame();
        frame();
        ImGui::Render();
        const float bg[4] = {0, 0, 0, 1};
        ctx->OMSetRenderTargets(1, &rtv, 0); ctx->ClearRenderTargetView(rtv, bg);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        swap_->Present(1, 0);
        Sleep(5);
    }
    if (!relaunched) { shm->beat = 0; save(false); }   // the game goes back to normal at once
    return 0;
}
