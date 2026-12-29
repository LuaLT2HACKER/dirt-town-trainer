#define IMGUI_DEFINE_MATH_OPERATORS
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include "imgui.h"
#include "imgui_internal.h"
#include "ui.h"

namespace {
Shared* shm;
Cmd* cmd;
Status st;
bool live = false, inGameUi = false;
float S = 1;
ImFont *body, *title, *huge_;
int page = 0, menuKey = VK_INSERT;
bool picking = false, storm = false, sunLapse = false, loadedFile = false;
float spots[3][2]; bool spotSet[3];
struct Ripple { ImVec2 at; float t; } ripple{{0, 0}, 10};

#define C(r,g,b,a) IM_COL32(r,g,b,a)
const ImU32 VOID_ = C(9,11,22,255), ICE = C(232,238,255,255), DIM = C(132,142,176,255),
            STAR = C(255,196,120,255), PANEL = C(150,170,255,16), EDGE = C(160,180,255,38), GOOD = C(126,226,170,255);

// ------------------------------------------------------------- settings file
std::wstring file() {
    wchar_t b[MAX_PATH] = L"."; GetEnvironmentVariableW(L"LOCALAPPDATA", b, MAX_PATH);
    std::wstring d = std::wstring(b) + L"\\DirtTownTrainer"; CreateDirectoryW(d.c_str(), 0);
    return d + L"\\menu.bin";
}
struct Saved { int magic, menuKey; float spots[3][2]; bool set[3]; };
void save() {
    Saved s{0x44543301, menuKey, {}, {}};
    memcpy(s.spots, spots, sizeof spots); memcpy(s.set, spotSet, sizeof spotSet);
    FILE* f = _wfopen(file().c_str(), L"wb"); if (f) { fwrite(&s, sizeof s, 1, f); fclose(f); }
}
void load() {
    loadedFile = true;
    FILE* f = _wfopen(file().c_str(), L"rb"); if (!f) return;
    Saved s{};
    if (fread(&s, sizeof s, 1, f) == 1 && s.magic == 0x44543301) {
        menuKey = s.menuKey; memcpy(spots, s.spots, sizeof spots); memcpy(spotSet, s.set, sizeof spotSet);
    }
    fclose(f);
}

// ------------------------------------------------------------- actions
void savePos(int i) { if (st.onFoot) { spots[i][0] = (float)st.x; spots[i][1] = (float)st.z; spotSet[i] = true; save(); } }
void goPos(int i) { if (spotSet[i]) { cmd->tpX = spots[i][0]; cmd->tpZ = spots[i][1]; cmd->tpSeq++; } }
void switchOff() {
    cmd->speed = 1; cmd->walk = 1; storm = sunLapse = false;
    cmd->fly = cmd->charges = cmd->noDelay = cmd->noSafety = cmd->fullPack = cmd->holdWeather = cmd->holdHour = false;
    cmd->drill = cmd->blast = 1;
}

// ------------------------------------------------------------- sky
float rnd(int i, int k) { float v = sinf(i * 127.1f + k * 311.7f) * 43758.545f; return v - floorf(v); }
// A soft round glow: solid in the middle, fading to nothing.
void glow(ImDrawList* d, ImVec2 c, float r, ImU32 col) {
    const int n = 40; ImVec2 uv = ImGui::GetFontTexUvWhitePixel(); ImU32 out = col & ~IM_COL32_A_MASK;
    d->PrimReserve(n * 3, n + 1);
    ImDrawIdx base = (ImDrawIdx)d->_VtxCurrentIdx;
    d->PrimWriteVtx(c, uv, col);
    for (int i = 0; i < n; i++) { float a = i * 6.28318f / n; d->PrimWriteVtx(c + ImVec2(cosf(a), sinf(a)) * r, uv, out); }
    for (int i = 0; i < n; i++) {
        d->PrimWriteIdx(base); d->PrimWriteIdx((ImDrawIdx)(base + 1 + i)); d->PrimWriteIdx((ImDrawIdx)(base + 1 + (i + 1) % n));
    }
}
void sky(ImDrawList* d, ImVec2 p, ImVec2 sz) {
    ImGuiIO& io = ImGui::GetIO();
    float t = (float)ImGui::GetTime();
    d->AddRectFilled(p, p + sz, VOID_, 16 * S);
    d->PushClipRect(p + ImVec2(2, 2), p + sz - ImVec2(2, 2), true);
    static ImVec2 look(0, 0);
    ImVec2 m = io.MousePos - p - sz * 0.5f;
    if (m.x < -sz.x || m.x > sz.x || m.y < -sz.y || m.y > sz.y) m = ImVec2(0, 0);
    look += (m - look) * std::min(1.f, io.DeltaTime * 4);
    // Nebula clouds.
    glow(d, p + ImVec2(sz.x * .82f, sz.y * .12f) - look * .03f, 300 * S, C(92,58,190,70));
    glow(d, p + ImVec2(sz.x * .66f, sz.y * .30f) - look * .05f, 190 * S, C(40,110,200,48));
    glow(d, p + ImVec2(sz.x * .10f, sz.y * .98f) - look * .02f, 320 * S, C(20,104,140,58));
    glow(d, p + ImVec2(sz.x * .42f, sz.y * .76f) - look * .04f, 170 * S, C(150,50,120,34));
    // A ringed planet rising in the corner.
    ImVec2 pc = p + ImVec2(sz.x - 40 * S, sz.y + 30 * S) - look * .06f;
    glow(d, pc, 170 * S, C(255,150,90,46));
    d->AddCircleFilled(pc, 108 * S, C(24,22,44,255), 64);
    d->PathArcTo(pc, 108 * S, 3.5f, 5.3f, 40); d->PathStroke(C(255,176,120,150), 2 * S);
    for (int i = 0; i <= 60; i++) { float a = i * 6.28318f / 60; d->PathLineTo(pc + ImVec2(cosf(a) * 178 * S, sinf(a) * 46 * S - cosf(a) * 40 * S)); }
    d->PathStroke(C(255,190,150,44), 1.5f * S);
    // Three depths of stars. They drift, lean away from the mouse and jump when you click.
    ripple.t += io.DeltaTime;
    for (int i = 0; i < 240; i++) {
        int layer = i % 3; float depth = 0.25f + layer * 0.38f;
        ImVec2 q(fmodf(rnd(i, 1) * sz.x + t * (2 + layer * 3) * S, sz.x), rnd(i, 2) * sz.y);
        q = p + q - look * (depth * 0.07f);
        ImVec2 off = q - io.MousePos; float dist = sqrtf(off.x * off.x + off.y * off.y) + 0.001f;
        if (dist < 90 * S) q += off / dist * ((90 * S - dist) * 0.22f * depth);
        if (ripple.t < 0.8f) {
            ImVec2 o = q - ripple.at; float r = sqrtf(o.x * o.x + o.y * o.y) + 0.001f, wave = ripple.t * 520 * S;
            if (fabsf(r - wave) < 40 * S) q += o / r * ((40 * S - fabsf(r - wave)) * 0.3f * (1 - ripple.t / 0.8f));
        }
        float tw = 0.65f + 0.35f * sinf(t * (0.8f + rnd(i, 3) * 2) + i);
        int a = (int)((70 + layer * 70) * tw);
        d->AddCircleFilled(q, (0.6f + layer * 0.45f + (i % 41 == 0 ? 1.0f : 0)) * S, i % 11 == 0 ? C(255,205,150,a) : C(215,228,255,a));
        if (i % 41 == 0) glow(d, q, 9 * S, C(190,210,255,(int)(60 * tw)));
    }
    // Now and then, a shooting star.
    float cyc = fmodf(t, 7.f); int k = (int)(t / 7.f);
    if (cyc < 0.9f) {
        ImVec2 h = p + ImVec2(rnd(k, 5) * sz.x * .7f, rnd(k, 6) * sz.y * .4f) + ImVec2(1, .42f) * (cyc * 420 * S);
        float fade = sinf(cyc / 0.9f * 3.14159f);
        for (int i = 0; i < 14; i++)
            d->AddLine(h - ImVec2(1, .42f) * (i * 6 * S), h - ImVec2(1, .42f) * ((i + 1) * 6 * S), C(220,232,255,(int)((200 - i * 14) * fade)), 1.6f * S);
    }
    d->PopClipRect();
    d->AddRect(p, p + sz, EDGE, 16 * S, 1.f);
}

// ------------------------------------------------------------- widgets
float anim(ImGuiID id, float target, float rate = 14) {
    float* v = ImGui::GetStateStorage()->GetFloatRef(id, target);
    *v += (target - *v) * std::min(1.f, ImGui::GetIO().DeltaTime * rate);
    return *v;
}
ImU32 mix(ImU32 a, ImU32 b, float t) {
    return ImGui::ColorConvertFloat4ToU32(ImLerp(ImGui::ColorConvertU32ToFloat4(a), ImGui::ColorConvertU32ToFloat4(b), t));
}
void text(ImDrawList* d, ImFont* f, ImVec2 at, ImU32 c, const char* s) { d->AddText(f, f->LegacySize * S, at, c, s); }
ImVec2 measure(ImFont* f, const char* s) { return f->CalcTextSizeA(f->LegacySize * S, FLT_MAX, 0, s); }
bool chip(const char* label, bool on = false, float w = 0) {
    const char* end = ImGui::FindRenderedTextEnd(label);
    ImVec2 t = ImGui::CalcTextSize(label, end), p = ImGui::GetCursorScreenPos(), sz(w > 0 ? w * S : t.x + 28 * S, 32 * S);
    bool hit = ImGui::InvisibleButton(label, sz);
    float h = anim(ImGui::GetItemID(), ImGui::IsItemHovered() ? 1.f : 0.f);
    auto* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(p, p + sz, on ? STAR : mix(PANEL, C(150,170,255,52), h), 16 * S);
    if (!on) d->AddRect(p, p + sz, mix(EDGE, C(255,196,120,150), h), 16 * S);
    d->AddText(p + (sz - t) * 0.5f, on ? VOID_ : ICE, label, end);
    return hit;
}
bool toggle(const char* label, const char* hint, bool* v) {
    ImVec2 p = ImGui::GetCursorScreenPos(), sz(ImGui::GetContentRegionAvail().x, 48 * S);
    bool hit = ImGui::InvisibleButton(label, sz);
    if (hit) *v = !*v;
    float t = anim(ImGui::GetItemID(), *v ? 1.f : 0.f), h = anim(ImGui::GetItemID() + 1, ImGui::IsItemHovered() ? 1.f : 0.f);
    auto* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(p, p + sz, mix(PANEL, C(150,170,255,34), h), 10 * S);
    d->AddText(p + ImVec2(14, 6) * S, ICE, label);
    d->AddText(p + ImVec2(14, 25) * S, DIM, hint);
    // The switch is a little orbit: a moon swings across when it is on.
    ImVec2 a(p.x + sz.x - 60 * S, p.y + 13 * S);
    d->AddRectFilled(a, a + ImVec2(44, 22) * S, mix(C(20,24,44,255), C(96,70,48,255), t), 11 * S);
    d->AddRect(a, a + ImVec2(44, 22) * S, mix(EDGE, STAR, t), 11 * S);
    ImVec2 knob = a + ImVec2(11 + 22 * t, 11) * S;
    if (t > 0.05f) glow(d, knob, 18 * S, C(255,180,100,(int)(110 * t)));
    d->AddCircleFilled(knob, 7 * S, mix(DIM, STAR, t));
    return hit;
}
void head(const char* s) {
    ImGui::Dummy(ImVec2(0, 4 * S));
    auto* d = ImGui::GetWindowDrawList(); ImVec2 p = ImGui::GetCursorScreenPos();
    d->AddCircleFilled(p + ImVec2(3 * S, ImGui::GetTextLineHeight() / 2), 2.5f * S, STAR);
    ImGui::Indent(14 * S); ImGui::TextUnformatted(s); ImGui::Unindent(14 * S);
}
bool slider(const char* label, float* v, float lo, float hi, const char* fmt) {
    ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(label);
    ImGui::SameLine(140 * S); ImGui::SetNextItemWidth(-1);
    ImGui::PushID(label);
    bool c = ImGui::SliderFloat("##v", v, lo, hi, fmt, ImGuiSliderFlags_AlwaysClamp);
    ImGui::PopID();
    return c;
}
void note(const char* s) { ImGui::PushStyleColor(ImGuiCol_Text, DIM); ImGui::TextWrapped("%s", s); ImGui::PopStyleColor(); }
void need(bool have) {
    bool ok = live && st.inSite && have;
    if (!ok) note(!live ? "Start Dirt Town to use this." : !st.inSite ? "Load into a site to use this." : "Not supported by this game version.");
    ImGui::BeginDisabled(!ok);
}
void done() { ImGui::EndDisabled(); }

// ------------------------------------------------------------- pages
void pageSpeed() {
    ImVec2 p = ImGui::GetCursorScreenPos(); float w = ImGui::GetContentRegionAvail().x;
    ImVec2 c(p.x + w / 2, p.y + 112 * S);
    auto* d = ImGui::GetWindowDrawList();
    float v = anim(ImGui::GetID("spd"), (float)cmd->speed, 8), frac = (v - 0.25f) / 4.75f;
    static float orbit = 0; orbit += ImGui::GetIO().DeltaTime * v * 1.4f;
    glow(d, c, 70 * S, C(255,170,90,(int)(50 + frac * 110)));
    d->AddCircle(c, 92 * S, EDGE, 96, 1.5f * S);
    d->PathArcTo(c, 92 * S, -1.5708f, -1.5708f + 6.2832f * std::max(frac, 0.004f), 96); d->PathStroke(STAR, 4 * S);
    d->AddCircle(c, 70 * S, C(160,180,255,24), 96, 1);
    for (int i = 24; i >= 0; i--) {   // a comet circling as fast as the game runs
        float a = orbit - i * 0.05f * std::min(v, 3.f);
        d->AddCircleFilled(c + ImVec2(cosf(a), sinf(a)) * (70 * S), (4.f - i * 0.14f) * S, C(200,218,255,235 - i * 9));
    }
    char b[16]; snprintf(b, sizeof b, "%.2fx", cmd->speed);
    ImVec2 ts = measure(huge_, b); text(d, huge_, c - ts * 0.5f, ICE, b);
    ImGui::Dummy(ImVec2(w, 222 * S));
    const float presets[] = {0.5f, 1, 2, 3, 5};
    ImGui::SetCursorPosX((w - (5 * 74 + 4 * 8) * S) / 2);
    for (float x : presets) {
        char l[16]; snprintf(l, sizeof l, "%gx##g", x);
        if (chip(l, fabs(cmd->speed - x) < 0.01, 74)) cmd->speed = x;
        ImGui::SameLine();
    }
    ImGui::NewLine();
    head("On foot");
    need(st.walk); slider("Walk and run", &cmd->walk, 0.25f, 10, "%.2fx"); done();
    note("F6 slower, F7 normal, F8 faster.");
}
void pageTravel() {
    head("Flight");
    need(st.teleport);
    toggle("Fly  (F5)", "WASD move, Space up, Ctrl down, Shift fast", &cmd->fly);
    if (cmd->fly && !st.flyCam) note("Camera not found: WASD follows the map, not your view.");
    done();
    head("Saved spots");
    need(st.teleport);
    for (int i = 0; i < 3; i++) {
        ImGui::PushID(i);
        ImGui::AlignTextToFramePadding();
        if (spotSet[i]) ImGui::Text("Spot %d    %.0f, %.0f", i + 1, spots[i][0], spots[i][1]);
        else ImGui::Text("Spot %d    empty", i + 1);
        ImGui::SameLine(250 * S); if (chip("Save here", false, 104)) savePos(i);
        ImGui::SameLine(); if (chip("Go", false, 80)) goPos(i);
        ImGui::PopID();
    }
    done();
    note("F9 saves spot 1, F10 goes there.");
    head("Machines on this site");
    need(st.teleport);
    for (int i = 0; i < st.machineCount && i < 48; i++) {
        char l[80]; snprintf(l, sizeof l, "%.47s##%d", st.machines[i].name, i);
        if (chip(l, false, 440)) {
            cmd->machineId = st.machines[i].id; snprintf(cmd->machineName, 48, "%.47s", st.machines[i].name); cmd->machineSeq++;
        }
    }
    if (!st.machineCount) note("None found yet. Be on foot to jump to one.");
    done();
}
void money(double v) { cmd->moneyAdd = v; cmd->moneySeq++; }
void pageMoney() {
    head("Bank balance");
    need(st.money);
    static double shown = 0; shown += (st.balance - shown) * std::min(1.f, ImGui::GetIO().DeltaTime * 8);
    char b[48]; snprintf(b, sizeof b, "$%.0f", fabs(shown - st.balance) < 1 ? st.balance : shown);
    ImVec2 p = ImGui::GetCursorScreenPos(); text(ImGui::GetWindowDrawList(), huge_, p, ICE, b);
    ImGui::Dummy(ImVec2(0, 52 * S));
    head("Add");
    if (chip("+ $1,000", false, 136)) money(1000); ImGui::SameLine();
    if (chip("+ $10,000", false, 136)) money(10000); ImGui::SameLine();
    if (chip("+ $100,000", false, 136)) money(100000);
    head("Take away");
    if (chip("- $1,000", false, 136)) money(-1000); ImGui::SameLine();
    if (chip("- $10,000", false, 136)) money(-10000); ImGui::SameLine();
    if (chip("- $100,000", false, 136)) money(-100000);
    done();
}
void pageWork() {
    head("Drilling and dynamite");
    need(st.blast);
    toggle("50 charges at once", "Normally 3", &cmd->charges);
    toggle("No firing delay", "Blasts the moment you press fire", &cmd->noDelay);
    toggle("No safety distance", "Fire from right next to the charges", &cmd->noSafety);
    slider("Drill speed", &cmd->drill, 1, 50, "%.0fx");
    slider("Blast size", &cmd->blast, 1, 5, "%.1fx");
    done();
    head("Roller");
    need(st.roller); toggle("One-pass packing", "Ground under the drum goes to 100%", &cmd->fullPack); done();
    head("Truck bed");
    need(st.truck);
    for (auto m : {"dirt", "gravel", "sand"}) { if (chip(m, !strcmp(cmd->material, m), 92)) snprintf(cmd->material, 32, "%s", m); ImGui::SameLine(); }
    ImGui::NewLine();
    slider("Amount", &cmd->amount, 0.5f, 20, "%.1f m3");
    if (chip("Fill the truck I'm in", false, 220)) cmd->fillSeq++;
    done();
}
void pageSky() {
    head("Weather");
    need(st.weather);
    struct W { const char* n; float t, r, s; };
    static const W w[] = {{"Clear",20,0,0},{"Rain",14,4,0},{"Downpour",12,16,0},{"Snow",-4,0,.02f},{"Blizzard",-12,0,.08f}};
    for (auto& x : w) {
        bool on = cmd->holdWeather && cmd->temp == x.t && cmd->rain == x.r;
        if (chip(x.n, on, 90)) { storm = false; cmd->holdWeather = !on; cmd->temp = x.t; cmd->rain = x.r; cmd->snow = x.s; }
        ImGui::SameLine();
    }
    ImGui::NewLine();
    if (toggle("Wild weather", "New weather every 8 seconds", &storm) && !storm) cmd->holdWeather = false;
    head("Season");
    const char* s[] = {"Summer", "Fall", "Winter", "Spring"};
    for (int i = 0; i < 4; i++) { if (chip(s[i], false, 100)) { cmd->season = i; cmd->seasonSeq++; } ImGui::SameLine(); }
    ImGui::NewLine();
    head("Time of day");
    toggle("Hold the sun", "Keeps the hour you pick", &cmd->holdHour);
    if (slider("Hour", &cmd->hour, 0, 23.9f, "%.1f")) { cmd->holdHour = true; sunLapse = false; }
    if (toggle("Time-lapse", "A whole day every 6 seconds", &sunLapse) && !sunLapse) cmd->holdHour = false;
    done();
}
std::string keyName(int vk) {
    switch (vk) {
    case VK_INSERT: return "Insert"; case VK_RSHIFT: return "Right Shift";
    case VK_RCONTROL: return "Right Ctrl"; case VK_RMENU: return "Right Alt";
    }
    char n[32] = {};
    if (GetKeyNameTextA(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC) << 16, n, sizeof n)) return n;
    return "Key " + std::to_string(vk);
}
void pageSystem() {
    head("Versions");
    ImGui::Text("Trainer build %d", shm->build);
    ImGui::Text("Game: %s", shm->gameVer[0] ? shm->gameVer : "not running");
    head("Menu key");
    std::string l = (picking ? std::string("Press a key...") : keyName(menuKey)) + "##k";
    if (chip(l.c_str(), picking, 170)) picking = true;
    note("Insert always works too.");
    head("Start with Steam");
    note("In Steam: right-click Dirt Town, Properties, Launch options. Paste the line. Steam then starts the trainer with the game.");
    if (chip("Copy launch option", false, 200)) {
        std::wstring line = L"\"" + std::wstring(shm->exePath) + L"\" %command%";
        char u[1600] = {}; WideCharToMultiByte(CP_UTF8, 0, line.c_str(), -1, u, sizeof u - 1, 0, 0);
        ImGui::SetClipboardText(u);
    }
    head("Reset");
    if (chip("Switch everything off", false, 200)) switchOff();
    note("Made for single player.");
}
void party(float dt) {
    static float next = 0, hour = 0;
    if (storm && (next -= dt) <= 0) {
        static const float w[][3] = {{14,4,0},{12,16,0},{-4,0,.02f},{-12,0,.08f},{20,0,0}};
        static int i = 0; i = (i + 1 + rand() % 3) % 5;
        cmd->holdWeather = true; cmd->temp = w[i][0]; cmd->rain = w[i][1]; cmd->snow = w[i][2];
        next = 8;
    }
    if (sunLapse) { hour = fmodf(hour + dt * 4, 23.9f); cmd->holdHour = true; cmd->hour = hour; }
}
}  // namespace

float UiWidth() { return 760; }
float UiHeight() { return 540; }

void UiSetup(float scale) {
    S = scale;
    if (!loadedFile) load();
    ImGuiIO& io = ImGui::GetIO(); io.IniFilename = 0;
    auto font = [&](const char* path, float px) {
        ImFontConfig cfg; cfg.SizePixels = px;   // fallback when Windows fonts are missing
        return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES ? io.Fonts->AddFontFromFileTTF(path, px) : io.Fonts->AddFontDefaultVector(&cfg);
    };
    body = font("C:\\Windows\\Fonts\\segoeui.ttf", 16);
    title = font("C:\\Windows\\Fonts\\bahnschrift.ttf", 24);
    huge_ = font("C:\\Windows\\Fonts\\bahnschrift.ttf", 40);
    ImGuiStyle& g = ImGui::GetStyle();
    g = ImGuiStyle();
    g.WindowPadding = ImVec2(0, 0); g.WindowBorderSize = 0; g.FrameRounding = 14; g.GrabRounding = 14;
    g.ItemSpacing = ImVec2(8, 8); g.FramePadding = ImVec2(10, 6); g.GrabMinSize = 14; g.ScrollbarSize = 8;
    g.ScaleAllSizes(S);
    g.FontSizeBase = 16; g.FontScaleMain = S;
    auto col = [&](int i, ImU32 c) { g.Colors[i] = ImGui::ColorConvertU32ToFloat4(c); };
    col(ImGuiCol_WindowBg, 0); col(ImGuiCol_ChildBg, 0); col(ImGuiCol_Text, ICE);
    col(ImGuiCol_FrameBg, C(150,170,255,24)); col(ImGuiCol_FrameBgHovered, C(150,170,255,44)); col(ImGuiCol_FrameBgActive, C(150,170,255,60));
    col(ImGuiCol_SliderGrab, STAR); col(ImGuiCol_SliderGrabActive, ICE);
    col(ImGuiCol_ScrollbarBg, 0); col(ImGuiCol_ScrollbarGrab, EDGE);
}

bool UiIsMenuKey(int vk) { return vk == VK_INSERT || vk == menuKey; }
bool UiPickKey(int vk) {
    if (!picking) return false;
    if (vk != VK_ESCAPE) { menuKey = vk; save(); }
    picking = false;
    return true;
}
void UiKey(Shared* s, int vk) {
    Cmd& c = s->cmd; cmd = &c; shm = s; st = s->st;
    if (vk == VK_F5) c.fly = !c.fly;
    if (vk == VK_F6) c.speed = std::max(0.25, c.speed - 0.25);
    if (vk == VK_F7) c.speed = 1;
    if (vk == VK_F8) c.speed = std::min(5.0, c.speed + 0.25);
    if (vk == VK_F9) savePos(0);
    if (vk == VK_F10) goPos(0);
}

void UiFrame(Shared* s, bool inGame, bool* open) {
    shm = s; cmd = &s->cmd; inGameUi = inGame;
    st = s->st;
    live = st.beat && GetTickCount64() - st.beat < 2000;
    if (!live) st = Status{};
    ImGuiIO& io = ImGui::GetIO();
    party(io.DeltaTime);
    static float fade = 0;
    if (open && !*open) { fade = 0; return; }
    fade = std::min(1.f, fade + io.DeltaTime * 6);
    if (ImGui::IsMouseClicked(0)) ripple = {io.MousePos, 0};

    ImVec2 size = inGame ? ImVec2(UiWidth(), UiHeight()) * S : io.DisplaySize;
    if (inGame) ImGui::SetNextWindowPos((io.DisplaySize - size) * 0.5f, ImGuiCond_Appearing);
    else ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(size);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, fade);
    ImGui::Begin("##trainer", 0, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
                 (inGame ? 0 : ImGuiWindowFlags_NoMove));
    auto* d = ImGui::GetWindowDrawList();
    ImVec2 o = ImGui::GetWindowPos();
    sky(d, o, size);
    text(d, title, o + ImVec2(24, 18) * S, ICE, "DIRT TOWN");
    d->AddText(o + ImVec2(25, 46) * S, DIM, "orbital site control");

    const char* status = !live ? "Waiting for the game" : st.inSite ? "On site" : "In game menus";
    ImVec2 ts = ImGui::CalcTextSize(status), at = o + ImVec2(size.x - ts.x - (inGame ? 62 : 24) * S, 24 * S);
    d->AddText(at, ICE, status);
    ImVec2 dot = at + ImVec2(-14 * S, ts.y / 2);
    glow(d, dot, 12 * S, live ? C(126,226,170,120) : C(255,196,120,(int)(70 + 60 * sinf((float)ImGui::GetTime() * 3))));
    d->AddCircleFilled(dot, 4 * S, live ? GOOD : STAR);
    if (inGame && open) {
        ImGui::SetCursorScreenPos(o + ImVec2(size.x - 44 * S, 18 * S));
        if (chip("x##close", false, 30)) *open = false;
    }

    const char* tabs[] = {"Speed", "Travel", "Money", "Work", "Sky", "System"};
    ImVec2 top = o + ImVec2(16, 90) * S;
    float sel = anim(ImGui::GetID("tab"), (float)page);
    d->AddRectFilled(top + ImVec2(0, sel * 44) * S, top + ImVec2(128, sel * 44 + 38) * S, C(255,196,120,30), 19 * S);
    d->AddRect(top + ImVec2(0, sel * 44) * S, top + ImVec2(128, sel * 44 + 38) * S, C(255,196,120,120), 19 * S);
    d->AddLine(top + ImVec2(20, 8) * S, top + ImVec2(20, 5 * 44 + 30) * S, EDGE);   // constellation
    for (int i = 0; i < 6; i++) {
        ImVec2 r = top + ImVec2(0, i * 44) * S;
        ImGui::SetCursorScreenPos(r);
        if (ImGui::InvisibleButton(tabs[i], ImVec2(128, 38) * S)) page = i;
        bool hov = ImGui::IsItemHovered();
        if (page == i) glow(d, r + ImVec2(20, 19) * S, 16 * S, C(255,190,110,130));
        d->AddCircleFilled(r + ImVec2(20, 19) * S, (page == i ? 5.f : hov ? 4.f : 3.f) * S, page == i ? STAR : hov ? ICE : DIM);
        d->AddText(r + ImVec2(36 * S, 19 * S - ImGui::GetTextLineHeight() / 2), page == i || hov ? ICE : DIM, tabs[i]);
    }

    static int last = -1; static float slide = 0;
    if (page != last) { last = page; slide = 1; }
    slide = std::max(0.f, slide - io.DeltaTime * 5);
    ImGui::SetCursorScreenPos(o + ImVec2(166 * S, (80 + slide * slide * 18) * S));
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, fade * (1 - slide));
    ImGui::PushID(page);
    ImGui::BeginChild("page", ImVec2(size.x - 186 * S, size.y - 122 * S));
    ImGui::PushTextWrapPos(0);
    (page == 0 ? pageSpeed : page == 1 ? pageTravel : page == 2 ? pageMoney : page == 3 ? pageWork : page == 4 ? pageSky : pageSystem)();
    ImGui::PopTextWrapPos();
    ImGui::EndChild();
    ImGui::PopID();
    ImGui::PopStyleVar();
    if (live && st.message[0]) d->AddText(o + ImVec2(24 * S, size.y - 28 * S), DIM, st.message);
    char ver[32]; snprintf(ver, sizeof ver, "build %d", s->build);
    d->AddText(o + ImVec2(size.x - ImGui::CalcTextSize(ver).x - 24 * S, size.y - 28 * S), DIM, ver);
    ImGui::End();
    ImGui::PopStyleVar();
}
