#include <windows.h>
#include <tlhelp32.h>
#include <string>
#include "shared.h"
#include "update.h"

static const wchar_t* GAME = L"dirttown.exe";
static Shared* shm;
static HWND win, label, status;
static double cur = 1.0;
static DWORD injected = 0;
static volatile LONG updating = 0;
#define WM_UPDATED (WM_APP + 1)

static DWORD findGame() {
    DWORD pid = 0; PROCESSENTRY32W e{sizeof(e)};
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (Process32FirstW(s, &e)) do if (!lstrcmpiW(e.szExeFile, GAME)) pid = e.th32ProcessID;
    while (!pid && Process32NextW(s, &e));
    CloseHandle(s);
    return pid;
}
// True if any version of our DLL is already in the game (e.g. after a self-update).
static bool loaded(DWORD pid) {
    bool found = false; MODULEENTRY32W m{sizeof(m)};
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, pid);
    if (s == INVALID_HANDLE_VALUE) return false;
    if (Module32FirstW(s, &m)) do if (!wcsncmp(m.szModule, L"dtspeed", 7)) found = true;
    while (!found && Module32NextW(s, &m));
    CloseHandle(s);
    return found;
}
static std::wstring extractDll() {
    wchar_t base[MAX_PATH];
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH)) return L"";
    std::wstring dir = std::wstring(base) + L"\\DirtTownTrainer";
    CreateDirectoryW(dir.c_str(), 0);
    std::wstring path = dir + L"\\dtspeed" + std::to_wstring(BUILD) + L".dll";
    HRSRC r = FindResourceW(0, MAKEINTRESOURCEW(1), (LPCWSTR)RT_RCDATA);
    if (!r) return L"";
    writeFile(path, LockResource(LoadResource(0, r)), SizeofResource(0, r));
    return GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES ? L"" : path;
}
static bool inject(DWORD pid) {
    std::wstring dll = extractDll();
    if (dll.empty()) return false;
    HANDLE p = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ, FALSE, pid);
    if (!p) return false;
    SIZE_T n = (dll.size() + 1) * sizeof(wchar_t);
    void* mem = VirtualAllocEx(p, 0, n, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    bool ok = false;
    if (mem && WriteProcessMemory(p, mem, dll.c_str(), n, 0)) {
        FARPROC load = GetProcAddress(GetModuleHandleW(L"kernel32"), "LoadLibraryW");
        HANDLE t = CreateRemoteThread(p, 0, 0, (LPTHREAD_START_ROUTINE)(void*)load, mem, 0, 0);
        if (t) {
            if (WaitForSingleObject(t, 5000) == WAIT_OBJECT_0) {
                DWORD code = 0; GetExitCodeThread(t, &code); ok = code != 0;
                VirtualFreeEx(p, mem, 0, MEM_RELEASE);
            }
            CloseHandle(t);
        }
    }
    CloseHandle(p);
    return ok;
}
static void setSpeed(double s) {
    cur = s < 0.25 ? 0.25 : s > 5 ? 5 : s;
    shm->speed = cur;
    wchar_t b[64]; swprintf(b, 64, L"Game speed: %.2fx", cur);
    SetWindowTextW(label, b);
}
static void tick() {
    shm->beat = GetTickCount64();
    DWORD pid = findGame();
    if (!pid) { injected = 0; SetWindowTextW(status, L"Waiting for Dirt Town..."); return; }
    if (pid != injected) {
        if (loaded(pid) || inject(pid)) injected = pid;
        else { SetWindowTextW(status, L"Couldn't attach. Try Run as administrator."); return; }
    }
    SetWindowTextW(status, L"Attached to Dirt Town");
}
static DWORD WINAPI checkUpdate(void*) {
    if (update()) PostMessageW(win, WM_UPDATED, 0, 0);
    else InterlockedExchange(&updating, 0);
    return 0;
}
static void startCheck() {
    if (!InterlockedExchange(&updating, 1)) CloseHandle(CreateThread(0, 0, checkUpdate, 0, 0, 0));
}
static HWND make(const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id) {
    HWND c = CreateWindowW(cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h, win, (HMENU)(INT_PTR)id, 0, 0);
    SendMessageW(c, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
    return c;
}
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_COMMAND || m == WM_HOTKEY) {
        int id = m == WM_HOTKEY ? (int)w : LOWORD(w);
        if (id == 1) setSpeed(cur - 0.25);
        if (id == 2) setSpeed(1.0);
        if (id == 3) setSpeed(cur + 0.25);
        return 0;
    }
    if (m == WM_TIMER) { if (w == 1) tick(); else startCheck(); return 0; }
    if (m == WM_UPDATED) {
        // Relaunch the new exe, keeping the chosen speed. The running file was renamed to .old,
        // so strip that suffix if Windows reports it.
        wchar_t me[MAX_PATH]; GetModuleFileNameW(0, me, MAX_PATH);
        std::wstring path = me;
        if (path.size() > 4 && path.substr(path.size() - 4) == L".old") path.resize(path.size() - 4);
        std::wstring cmd = L"\"" + path + L"\" " + std::to_wstring((int)(cur * 100));
        STARTUPINFOW si{sizeof(si)}; PROCESS_INFORMATION pi{};
        for (int i = 1; i <= 3; i++) UnregisterHotKey(h, i);
        if (CreateProcessW(path.c_str(), &cmd[0], 0, 0, FALSE, 0, 0, 0, &si, &pi)) DestroyWindow(h);
        return 0;
    }
    if (m == WM_DESTROY) { shm->speed = 1.0; PostQuitMessage(0); return 0; }
    return DefWindowProcW(h, m, w, l);
}
int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, PWSTR args, int) {
    HANDLE map = CreateFileMappingW(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, sizeof(Shared), SHM_NAME);
    shm = map ? (Shared*)MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Shared)) : 0;
    if (!shm) return 1;
    wchar_t me[MAX_PATH]; GetModuleFileNameW(0, me, MAX_PATH);
    DeleteFileW((std::wstring(me) + L".old").c_str());

    WNDCLASSW wc{}; wc.lpfnWndProc = proc; wc.hInstance = hi; wc.lpszClassName = L"DTTrainer";
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); wc.hCursor = LoadCursorW(0, (LPCWSTR)IDC_ARROW);
    RegisterClassW(&wc);
    std::wstring title = L"Dirt Town Trainer (build " + std::to_wstring(BUILD) + L")";
    win = CreateWindowW(L"DTTrainer", title.c_str(), WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                        CW_USEDEFAULT, CW_USEDEFAULT, 320, 200, 0, 0, hi, 0);
    status = make(L"STATIC", L"", SS_CENTER, 10, 10, 285, 20, 0);
    label = make(L"STATIC", L"", SS_CENTER, 10, 40, 285, 20, 0);
    make(L"BUTTON", L"Slower (F6)", 0, 10, 70, 90, 32, 1);
    make(L"BUTTON", L"Normal (F7)", 0, 107, 70, 90, 32, 2);
    make(L"BUTTON", L"Faster (F8)", 0, 204, 70, 90, 32, 3);
    make(L"STATIC", L"Solo or with friends who agree. Range 0.25x - 5x.", SS_CENTER, 10, 120, 285, 20, 0);
    RegisterHotKey(win, 1, 0, VK_F6);
    RegisterHotKey(win, 2, 0, VK_F7);
    RegisterHotKey(win, 3, 0, VK_F8);
    int start = _wtoi(args);
    setSpeed(start ? start / 100.0 : 1.0);
    tick();
    ShowWindow(win, SW_SHOW);
    SetTimer(win, 1, 500, 0);
    SetTimer(win, 2, 15 * 60 * 1000, 0);
    startCheck();
    MSG msg;
    while (GetMessageW(&msg, 0, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    return 0;
}
