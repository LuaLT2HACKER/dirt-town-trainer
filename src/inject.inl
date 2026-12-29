static const wchar_t* GAME = L"dirttown.exe";
static Shared* shm;
static HWND win;
static std::string status = "Looking for Dirt Town...";
static bool attached = false;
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
static bool loaded(DWORD pid, const wchar_t* prefix) {
    bool found = false; MODULEENTRY32W m{sizeof(m)};
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, pid);
    if (s == INVALID_HANDLE_VALUE) return false;
    if (Module32FirstW(s, &m)) do if (!wcsncmp(m.szModule, prefix, wcslen(prefix))) found = true;
    while (!found && Module32NextW(s, &m));
    CloseHandle(s);
    return found;
}
// The game's version: Steam's build number, else the exe's date and size.
static std::string gameVersion(DWORD pid) {
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p) return "";
    wchar_t exe[MAX_PATH]; DWORD n = MAX_PATH;
    bool ok = QueryFullProcessImageNameW(p, 0, exe, &n);
    CloseHandle(p);
    if (!ok) return "";
    std::wstring dir = exe;
    size_t at = dir.rfind(L"\\common\\");
    if (at != std::wstring::npos) {
        FILE* f = _wfopen((dir.substr(0, at) + L"\\appmanifest_5275590.acf").c_str(), L"rb");
        if (f) {
            std::string text(16384, 0); text.resize(fread(&text[0], 1, text.size(), f)); fclose(f);
            size_t k = text.find("\"buildid\"");
            if (k != std::string::npos) {
                size_t a = text.find_first_of("0123456789", k + 9);
                if (a != std::string::npos) return "Steam " + text.substr(a, text.find('"', a) - a);
            }
        }
    }
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExW(exe, GetFileExInfoStandard, &d)) return "";
    return "file " + std::to_string(d.ftLastWriteTime.dwHighDateTime) + "-" +
           std::to_string(d.ftLastWriteTime.dwLowDateTime) + "-" + std::to_string(d.nFileSizeLow);
}
// Each trainer release remembers the first game version it saw. A different one later means
// Dirt Town updated, so this release stays off.
static bool gameChanged(const std::string& now) {
    wchar_t base[MAX_PATH] = L"."; GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
    std::wstring dir = std::wstring(base) + L"\\DirtTownTrainer"; CreateDirectoryW(dir.c_str(), 0);
    std::wstring path = dir + L"\\gameversion.txt";
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (f) {
        int build = -1; char ver[128] = {};
        int got = fscanf(f, "%d\n%127[^\n]", &build, ver);
        fclose(f);
        if (got == 2 && build == BUILD) return now != ver;
    }
    std::string rec = std::to_string(BUILD) + "\n" + now;
    writeFile(path, rec.data(), (DWORD)rec.size());
    return false;
}
static std::wstring extractDll() {
    wchar_t base[MAX_PATH];
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH)) return L"";
    std::wstring dir = std::wstring(base) + L"\\DirtTownTrainer";
    CreateDirectoryW(dir.c_str(), 0);
    std::wstring path = dir + L"\\dt3core" + std::to_wstring(BUILD) + L".dll";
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
