#pragma once
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <string>
#include <cstdlib>

#ifndef REPO
#define REPO ""
#endif
#ifndef BUILD
#define BUILD 0
#endif

static bool httpGet(const std::wstring& path, std::string& out) {
    out.clear();
    bool ok = false;
    HINTERNET s = WinHttpOpen(L"DirtTownTrainer", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, 0, 0, 0);
    if (!s) return false;
    WinHttpSetTimeouts(s, 10000, 10000, 20000, 30000);
    HINTERNET c = WinHttpConnect(s, L"github.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    HINTERNET r = c ? WinHttpOpenRequest(c, L"GET", path.c_str(), 0, 0, 0, WINHTTP_FLAG_SECURE) : 0;
    DWORD code = 0, len = sizeof(code);
    if (r && WinHttpSendRequest(r, 0, 0, 0, 0, 0, 0) && WinHttpReceiveResponse(r, 0) &&
        WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, 0, &code, &len, 0) && code == 200) {
        char buf[16384]; DWORD n = 0;
        while ((ok = WinHttpReadData(r, buf, sizeof(buf), &n)) && n) {
            out.append(buf, n);
            if (out.size() > 20u << 20) { ok = false; break; }
        }
    }
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    WinHttpCloseHandle(s);
    return ok;
}
static std::string sha256(const std::string& d) {
    BCRYPT_ALG_HANDLE a; unsigned char h[32]; std::string hex;
    if (BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, 0, 0)) return hex;
    if (!BCryptHash(a, 0, 0, (PUCHAR)d.data(), (ULONG)d.size(), h, 32))
        for (unsigned char b : h) { hex += "0123456789abcdef"[b >> 4]; hex += "0123456789abcdef"[b & 15]; }
    BCryptCloseAlgorithmProvider(a, 0);
    return hex;
}
static bool writeFile(const std::wstring& p, const void* d, DWORD n) {
    HANDLE f = CreateFileW(p.c_str(), GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD w = 0; bool ok = WriteFile(f, d, n, &w, 0) && w == n;
    CloseHandle(f);
    return ok;
}
// Returns true if a newer exe is now in place of the running one.
static bool update() {
    std::string repo = REPO;
    if (repo.empty()) return false;
    std::wstring base = L"/" + std::wstring(repo.begin(), repo.end()) + L"/releases/latest/download/";
    std::string ver, sum, exe;
    if (!httpGet(base + L"version.txt", ver)) return false;
    int v = atoi(ver.c_str());
    if (v <= BUILD) return false;
    // Fetch by tag so the exe and checksum come from the same release.
    base = L"/" + std::wstring(repo.begin(), repo.end()) + L"/releases/download/v" + std::to_wstring(v) + L"/";
    if (!httpGet(base + L"DirtTownTrainer.exe", exe) || !httpGet(base + L"DirtTownTrainer.exe.sha256", sum)) return false;
    if (sum.size() < 64 || sha256(exe) != sum.substr(0, 64)) return false;
    wchar_t me[MAX_PATH]; GetModuleFileNameW(0, me, MAX_PATH);
    std::wstring cur = me, neu = cur + L".new", old = cur + L".old";
    if (!writeFile(neu, exe.data(), (DWORD)exe.size())) return false;
    DeleteFileW(old.c_str());
    if (!MoveFileW(cur.c_str(), old.c_str())) return false;
    if (!MoveFileW(neu.c_str(), cur.c_str())) { MoveFileW(old.c_str(), cur.c_str()); return false; }
    return true;
}
