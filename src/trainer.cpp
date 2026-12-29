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
#include "ui.h"
#include <shellapi.h>
#include "inject.inl"
static HANDLE mutex = 0;

static std::string gameVer;
static bool overlayOn = false;     // the menu is being drawn inside the game
static HANDLE steamGame = 0;       // set when Steam started us: leave when the game does
static ULONGLONG attachedAt = 0;   // when the menu went into the game
// The game gets a few seconds with its window up before we load the menu into it.
static bool gameSettled(DWORD pid) {
    static DWORD who = 0; static ULONGLONG since = 0;
    struct Find { DWORD pid; bool ok; } f{pid, false};
    EnumWindows([](HWND h, LPARAM l) -> BOOL {
        Find* f = (Find*)l; DWORD p = 0; RECT r;
        GetWindowThreadProcessId(h, &p);
        if (p != f->pid || !IsWindowVisible(h) || !GetClientRect(h, &r) || r.right < 320 || r.bottom < 240) return TRUE;
        f->ok = true; return FALSE;
    }, (LPARAM)&f);
    // A minimised window has no size, so keep the first time we saw it.
    if (who != pid) { who = pid; since = 0; }
    if (f.ok && !since) since = GetTickCount64();
    return since && GetTickCount64() - since >= 6000;
}
// ---------------------------------------------------------------- game link
static void tick() {
    shm->beat = GetTickCount64();
    DWORD pid = findGame();
    attached = false;
    if (!pid) { injected = 0; gameVer.clear(); status = "Waiting for Dirt Town"; return; }
    std::string v = gameVersion(pid);
    if (!v.empty()) {
        gameVer = v;
        if (gameChanged(v)) { status = "Off: Dirt Town updated, waiting for a new release"; return; }
    }
    if (pid != injected) {
        if (loaded(pid, L"dtspeed") || loaded(pid, L"dtcore") || loaded(pid, L"dt3core")) { status = "Restart Dirt Town to load the new version"; return; }
        bool already = loaded(pid, L"dt4core");
        if (!already && !gameSettled(pid)) { status = "Dirt Town found, loading the menu in a few seconds"; return; }
        if (already || inject(pid)) { injected = pid; attachedAt = GetTickCount64(); }
        else { status = "Couldn't attach. Try Run as administrator"; return; }
    }
    attached = true;
    status = "Attached to Dirt Town";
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
// Backup window only (the in-game menu handles its own key): the menu key brings it up or puts it away
// while the game or this window is in front.
static void pollMenuKey() {
    static bool was[256];
    HWND front = GetForegroundWindow(); DWORD pid = 0; GetWindowThreadProcessId(front, &pid);
    bool ours = front == win || (injected && pid == injected);
    for (int vk = 8; vk < 255; vk++) {
        if (!UiIsMenuKey(vk)) continue;
        bool down = GetAsyncKeyState(vk) & 0x8000;
        if (down && !was[vk] && ours && !overlayOn) {
            if (front == win && !IsIconic(win)) ShowWindow(win, SW_MINIMIZE);
            else { ShowWindow(win, SW_RESTORE); SetForegroundWindow(win); }
        }
        was[vk] = down;
    }
}
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
static bool hotkeys = false;
static void setHotkeys(bool on) {
    if (on == hotkeys) return;
    hotkeys = on;
    for (int vk = VK_F5; vk <= VK_F10; vk++) on ? (void)RegisterHotKey(win, vk, 0, vk) : (void)UnregisterHotKey(win, vk);
}
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (ImGui::GetCurrentContext() && ImGui_ImplWin32_WndProcHandler(h, m, w, l)) return 1;
    switch (m) {
    case WM_KEYDOWN: if (UiPickKey((int)w)) return 0; break;
    case WM_NCHITTEST: {   // drag the window by its top strip, clear of the two buttons
        POINT pt{(short)LOWORD(l), (short)HIWORD(l)}; ScreenToClient(h, &pt);
        RECT c; GetClientRect(h, &c);
        float k = c.bottom / UiHeight();
        if (pt.y < 64 * k && pt.x < c.right - 96 * k) return HTCAPTION;
        return HTCLIENT;
    }
    case WM_HOTKEY: UiKey(shm, (int)w); return 0;
    case WM_TIMER: if (w == 1) tick(); else startCheck(); return 0;
    case WM_SIZE:
        if (swap_ && w != SIZE_MINIMIZED) {
            if (rtv) { rtv->Release(); rtv = 0; }
            swap_->ResizeBuffers(0, LOWORD(l), HIWORD(l), DXGI_FORMAT_UNKNOWN, 0); target();
        }
        return 0;
    case WM_UPDATED: {
        wchar_t me[MAX_PATH]; GetModuleFileNameW(0, me, MAX_PATH);
        std::wstring path = me;
        if (path.size() > 4 && path.substr(path.size() - 4) == L".old") path.resize(path.size() - 4);
        std::wstring line = L"\"" + path + L"\" updated";
        STARTUPINFOW si{sizeof(si)}; PROCESS_INFORMATION pi{};
        setHotkeys(false);
        if (mutex) { CloseHandle(mutex); mutex = 0; }
        if (CreateProcessW(path.c_str(), &line[0], 0, 0, FALSE, 0, 0, 0, &si, &pi)) DestroyWindow(h);
        return 0;
    }
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
// Steam launch option:  "...\DirtTownTrainer.exe" %command%
// Steam then passes the game's own command line to us, and we start it.
static void startFromSteam() {
    int n = 0; LPWSTR* v = CommandLineToArgvW(GetCommandLineW(), &n);
    if (!v || n < 2 || !wcsstr(v[1], L".exe")) return;
    std::wstring line;
    for (int i = 1; i < n; i++) line += (i > 1 ? L" \"" : L"\"") + std::wstring(v[i]) + L"\"";
    std::wstring dir = v[1]; dir.resize(dir.find_last_of(L"\\/") == std::wstring::npos ? 0 : dir.find_last_of(L"\\/"));
    STARTUPINFOW si{sizeof(si)}; PROCESS_INFORMATION pi{};
    if (CreateProcessW(0, &line[0], 0, 0, FALSE, 0, 0, dir.empty() ? 0 : dir.c_str(), &si, &pi)) { steamGame = pi.hProcess; CloseHandle(pi.hThread); }
    LocalFree(v);
}
int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, PWSTR, int show) {
    startFromSteam();
    // One trainer at a time.
    mutex = CreateMutexW(0, FALSE, L"Local\\DirtTownTrainerRunning");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (steamGame) WaitForSingleObject(steamGame, INFINITE);   // keep Steam's "running" state right
        return 0;
    }
    HANDLE map = CreateFileMappingW(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, sizeof(Shared), SHM_NAME);
    bool fresh = GetLastError() != ERROR_ALREADY_EXISTS;
    shm = map ? (Shared*)MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Shared)) : 0;
    if (!shm) return 1;
    if (fresh) shm->cmd = Cmd();   // otherwise the game still holds the current settings
    shm->build = BUILD;
    wchar_t me[MAX_PATH]; GetModuleFileNameW(0, me, MAX_PATH);
    wcsncpy(shm->exePath, me, 519);
    DeleteFileW((std::wstring(me) + L".old").c_str());

    ImGui_ImplWin32_EnableDpiAwareness();
    HDC dc = GetDC(0); float scale = GetDeviceCaps(dc, LOGPIXELSX) / 96.f; ReleaseDC(0, dc);
    WNDCLASSW wc{}; wc.lpfnWndProc = proc; wc.hInstance = hi; wc.lpszClassName = L"DTTrainer";
    wc.hCursor = LoadCursorW(0, (LPCWSTR)IDC_ARROW);
    RegisterClassW(&wc);
    DWORD style = WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX;   // no system title bar
    RECT rc{0, 0, (LONG)(UiWidth() * scale), (LONG)(UiHeight() * scale)};
    win = CreateWindowW(L"DTTrainer", L"E161s Mayhem", style, (GetSystemMetrics(SM_CXSCREEN) - rc.right) / 2, (GetSystemMetrics(SM_CYSCREEN) - rc.bottom) / 2,
                        rc.right - rc.left, rc.bottom - rc.top, 0, 0, hi, 0);
    // Smooth rounded corners from Windows 11 (does nothing on older Windows).
    if (HMODULE dwm = LoadLibraryW(L"dwmapi.dll")) {
        auto set = (HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD))(void*)GetProcAddress(dwm, "DwmSetWindowAttribute");
        int round = 2; if (set) set(win, 33, &round, sizeof round);
    }
    if (!initD3D()) { MessageBoxW(0, L"Could not start graphics (Direct3D 11).", L"E161s Mayhem", 0); return 1; }
    ImGui::CreateContext();
    UiSetup(scale);
    ImGui_ImplWin32_Init(win); ImGui_ImplDX11_Init(dev, ctx);
    ShowWindow(win, steamGame ? SW_SHOWMINNOACTIVE : SW_SHOW);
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
        ULONGLONG now = GetTickCount64();
        shm->beat = now;
        snprintf(shm->gameVer, sizeof shm->gameVer, "%s", gameVer.c_str());
        // When the menu appears inside the game, this window steps out of the way.
        bool on = attached && shm->st.overlayBeat && now - shm->st.overlayBeat < 3000;
        if (on && !overlayOn) ShowWindow(win, SW_MINIMIZE);
        // If the menu cannot draw inside the game, this window becomes the menu.
        bool fallback = attached && !on && !shm->st.overlayBeat && now - attachedAt > 15000;
        static bool wasFallback = false;
        if (fallback && !wasFallback) ShowWindow(win, SW_RESTORE);
        wasFallback = fallback;
        overlayOn = on;
        setHotkeys(!on);
        if (steamGame && WaitForSingleObject(steamGame, 0) == WAIT_OBJECT_0) break;
        if (IsIconic(win)) { Sleep(100); continue; }
        ImGui_ImplDX11_NewFrame(); ImGui_ImplWin32_NewFrame(); ImGui::NewFrame();
        if (overlayOn) {
            ImGui::GetBackgroundDrawList()->AddText(ImVec2(24, 80), IM_COL32(237,241,252,255),
                "The menu is inside the game. Press Insert there.\n\nLeave this window open (minimised) while you play.");
        } else if (fallback) UiFrame(shm, false, 0);
        else if (status == "Waiting for Dirt Town") UiLauncher("E161s Mayhem ready", "Open the game..", BUILD);
        else UiLauncher(attached ? "Menu loaded" : "Please wait", status.c_str(), BUILD);
        ImGui::Render();
        const float bg[4] = {0.035f, 0.040f, 0.055f, 1};
        ctx->OMSetRenderTargets(1, &rtv, 0); ctx->ClearRenderTargetView(rtv, bg);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        swap_->Present(1, 0);
        Sleep(5);
    }
    return 0;
}
