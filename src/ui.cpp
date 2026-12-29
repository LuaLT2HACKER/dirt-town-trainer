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
ImFont *body, *semi, *title, *huge_;
int page = 0, menuKey = VK_INSERT;
bool picking = false, storm = false, sunLapse = false, loadedFile = false;
float spots[3][2]; bool spotSet[3];

#define C(r,g,b,a) IM_COL32(r,g,b,a)
const ImU32 BG = C(11,13,18,255), SIDE = C(14,16,23,255), CARD = C(17,20,28,255), LINE = C(34,39,52,255),
            ICE = C(235,240,250,255), DIM = C(126,136,158,255), BLUE = C(48,132,255,255), GOOD = C(90,205,150,255);
int sel[8] = {};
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
    cmd->fly = cmd->charges = cmd->noDelay = cmd->noSafety = cmd->fullPack = cmd->noSnap = cmd->holdWeather = cmd->holdHour = false;
    cmd->drill = cmd->blast = cmd->camDist = 1;
}

// ------------------------------------------------------------- drawing
float anim(ImGuiID id, float target, float rate = 16) {
    float* v = ImGui::GetStateStorage()->GetFloatRef(id, target);
    *v += (target - *v) * std::min(1.f, ImGui::GetIO().DeltaTime * rate);
    return *v;
}
ImU32 mix(ImU32 a, ImU32 b, float t) {
    return ImGui::ColorConvertFloat4ToU32(ImLerp(ImGui::ColorConvertU32ToFloat4(a), ImGui::ColorConvertU32ToFloat4(b), t));
}
void text(ImDrawList* d, ImFont* f, ImVec2 at, ImU32 c, const char* s) { d->AddText(f, f->LegacySize * S, ImVec2(floorf(at.x), floorf(at.y)), c, s); }
ImVec2 measure(ImFont* f, const char* s) { return f->CalcTextSizeA(f->LegacySize * S, FLT_MAX, 0, s); }
void glow(ImDrawList* d, ImVec2 c, float r, ImU32 col) {
    const int n = 48; ImVec2 uv = ImGui::GetFontTexUvWhitePixel(); ImU32 out = col & ~IM_COL32_A_MASK;
    d->PrimReserve(n * 3, n + 1);
    ImDrawIdx base = (ImDrawIdx)d->_VtxCurrentIdx;
    d->PrimWriteVtx(c, uv, col);
    for (int i = 0; i < n; i++) { float a = i * 6.28318f / n; d->PrimWriteVtx(c + ImVec2(cosf(a), sinf(a)) * r, uv, out); }
    for (int i = 0; i < n; i++) {
        d->PrimWriteIdx(base); d->PrimWriteIdx((ImDrawIdx)(base + 1 + i)); d->PrimWriteIdx((ImDrawIdx)(base + 1 + (i + 1) % n));
    }
}
// ------------------------------------------------------------- controls
void pill(ImDrawList* d, ImVec2 a, float t) {
    d->AddRectFilled(a, a + ImVec2(34, 18) * S, mix(C(36,41,54,255), BLUE, t), 9 * S);
    d->AddCircleFilled(a + ImVec2(9 + 16 * t, 9) * S, 6 * S, mix(C(140,148,166,255), C(255,255,255,255), t), 24);
}
bool button(const char* label, float w, bool on = false) {
    const char* end = ImGui::FindRenderedTextEnd(label);
    std::string name(label, end);
    ImVec2 p = ImGui::GetCursorScreenPos(), sz(w * S, 30 * S);
    bool hit = ImGui::InvisibleButton(label, sz);
    float h = anim(ImGui::GetItemID(), ImGui::IsItemHovered() ? 1.f : 0.f);
    auto* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(p, p + sz, on ? BLUE : mix(C(25,29,40,255), C(36,44,64,255), h), 6 * S);
    d->AddRect(p, p + sz, on ? BLUE : mix(LINE, BLUE, h * 0.6f), 6 * S, 1.f);
    text(d, body, p + (sz - measure(body, name.c_str())) * 0.5f, ICE, name.c_str());
    return hit;
}
bool slider(const char* label, float* v, float lo, float hi, const char* fmt) {
    ImVec2 p = ImGui::GetCursorScreenPos(); float w = ImGui::GetContentRegionAvail().x;
    char val[32]; snprintf(val, sizeof val, fmt, *v);
    ImGui::InvisibleButton(label, ImVec2(w, 40 * S));
    bool held = ImGui::IsItemActive(), changed = false;
    if (held) {
        float n = ImClamp((ImGui::GetIO().MousePos.x - p.x - 7 * S) / (w - 14 * S), 0.f, 1.f), x = lo + n * (hi - lo);
        changed = x != *v; *v = x;
    }
    float f = ImClamp((*v - lo) / (hi - lo), 0.f, 1.f);
    auto* d = ImGui::GetWindowDrawList();
    std::string name(label, ImGui::FindRenderedTextEnd(label));
    text(d, body, p, ICE, name.c_str());
    text(d, semi, p + ImVec2(w - measure(semi, val).x, 0), BLUE, val);
    ImVec2 a = p + ImVec2(7 * S, 28 * S), b = p + ImVec2(w - 7 * S, 28 * S), k(a.x + (b.x - a.x) * f, a.y);
    d->AddRectFilled(a - ImVec2(0, 2 * S), b + ImVec2(0, 2 * S), C(36,41,54,255), 2 * S);
    d->AddRectFilled(a - ImVec2(0, 2 * S), k + ImVec2(0, 2 * S), BLUE, 2 * S);
    d->AddCircleFilled(k, 7 * S, C(255,255,255,255), 24);
    return changed;
}
void note(const char* s) { ImGui::PushStyleColor(ImGuiCol_Text, DIM); ImGui::TextWrapped("%s", s); ImGui::PopStyleColor(); }
void gap(float h = 6) { ImGui::Dummy(ImVec2(0, h * S)); }
std::string keyName(int vk);

// ------------------------------------------------------------- features
void money(double v) { cmd->moneyAdd = v; cmd->moneySeq++; }
struct Item {
    const char* name; const char* desc;
    bool Status::*need;          // greyed out until the game offers it (null: always usable)
    bool (*get)(); void (*set)(bool);   // the row's switch (null: no switch)
    void (*extra)();             // settings shown on the right
    bool soon;
};
#define FLAG(field) []{ return cmd->field; }, [](bool v){ cmd->field = v; }
#define LEVEL(field, onValue) []{ return cmd->field > 1.01f; }, [](bool v){ cmd->field = v ? onValue : 1.f; }

const Item cheats[] = {
    {"Game speed", "Runs the whole game faster or slower. F6 slower, F7 normal, F8 faster.", nullptr,
     []{ return fabs(cmd->speed - 1) > 0.01; }, [](bool v){ cmd->speed = v ? 2 : 1; }, []{
        float v = (float)cmd->speed; if (slider("Speed", &v, 0.25f, 5, "%.2fx")) cmd->speed = v;
        const float p[] = {0.5f, 1, 2, 3, 5};
        for (float x : p) { char l[16]; snprintf(l, sizeof l, "%gx", x); if (button(l, 52, fabs(cmd->speed - x) < 0.01)) cmd->speed = x; ImGui::SameLine(); }
        ImGui::NewLine(); }},
    {"Run speed", "Walk, run and sprint faster on foot.", &Status::walk, LEVEL(walk, 2.f),
     []{ slider("Multiplier", &cmd->walk, 1, 10, "%.2fx"); }},
    {"Fly", "Lift off and fly on foot. WASD move, Space up, Ctrl down, Shift fast. F5 toggles.", &Status::teleport, FLAG(fly),
     []{ if (cmd->fly && !st.flyCam) note("Camera not found: WASD follows the map, not your view."); }},
    {"Zoom out further", "Moves the camera further back when you are on foot, so you see far more of the site. Your scroll wheel still works on top.",
     &Status::camera, LEVEL(camDist, 6.f), []{ slider("Distance", &cmd->camDist, 1, 60, "%.0fx"); }},
    {"Unlimited dynamite", "Set down up to 200 charges at once instead of 3.", &Status::blast, FLAG(charges), nullptr},
    {"No firing delay", "Charges go off the moment you press fire.", &Status::blast, FLAG(noDelay), nullptr},
    {"No safety distance", "Fire while standing right next to the charges.", &Status::blast, FLAG(noSafety), nullptr},
    {"Fast drilling", "Drill holes much quicker.", &Status::blast, LEVEL(drill, 10.f),
     []{ slider("Drill speed", &cmd->drill, 1, 50, "%.0fx"); }},
    {"Bigger blasts", "Each charge clears a wider, deeper crater.", &Status::blast, LEVEL(blast, 2.f),
     []{ slider("Blast size", &cmd->blast, 1, 5, "%.1fx"); }},
    {"Rock ESP", "Highlights rock through the ground. Not built yet: it has no switch until it works.", nullptr, nullptr, nullptr, nullptr, true},
    {"Terrain tool", "Bird's-eye view to shape ground, lay culverts, set stakes and spawn vehicles. Not built yet.", nullptr, nullptr, nullptr, nullptr, true},
};
const Item vehicle[] = {
    {"No chain snap", "Your tow chains stop breaking, even dragging big pipes.", &Status::chain, FLAG(noSnap), nullptr},
    {"One-pass packing", "Ground under the roller drum packs to 100% in one go.", &Status::roller, FLAG(fullPack), nullptr},
    {"Fill truck bed", "Loads the truck you are sitting in.", &Status::truck, nullptr, nullptr, []{
        for (auto m : {"dirt", "gravel", "sand"}) { if (button(m, 80, !strcmp(cmd->material, m))) snprintf(cmd->material, 32, "%s", m); ImGui::SameLine(); }
        ImGui::NewLine(); gap();
        slider("Amount", &cmd->amount, 0.5f, 20, "%.1f m3"); gap();
        if (button("Fill the truck", 160)) cmd->fillSeq++; }},
};
const Item world[] = {
    {"Weather", "Pick the weather and keep it that way.", &Status::weather,
     []{ return cmd->holdWeather; }, [](bool v){ cmd->holdWeather = v; if (!v) storm = false; }, []{
        struct W { const char* n; float t, r, s; };
        static const W w[] = {{"Clear",20,0,0},{"Rain",14,4,0},{"Downpour",12,16,0},{"Snow",-4,0,.02f},{"Blizzard",-12,0,.08f}};
        int i = 0;
        for (auto& x : w) {
            bool on = cmd->holdWeather && cmd->temp == x.t && cmd->rain == x.r;
            if (button(x.n, 88, on)) { storm = false; cmd->holdWeather = true; cmd->temp = x.t; cmd->rain = x.r; cmd->snow = x.s; }
            if (++i % 3) ImGui::SameLine();
        }
        ImGui::NewLine(); gap();
        if (button("Wild: changes every 8 s", 200, storm)) { storm = !storm; if (!storm) cmd->holdWeather = false; } }},
    {"Season", "Jump straight to another season.", &Status::weather, nullptr, nullptr, []{
        const char* n[] = {"Summer", "Fall", "Winter", "Spring"};
        for (int i = 0; i < 4; i++) { if (button(n[i], 88)) { cmd->season = i; cmd->seasonSeq++; } if (i != 2) ImGui::SameLine(); }
        ImGui::NewLine(); }},
    {"Hold time of day", "Stops the sun at the hour you choose.", &Status::weather, FLAG(holdHour), []{
        if (slider("Hour", &cmd->hour, 0, 23.9f, "%.1f")) { cmd->holdHour = true; sunLapse = false; }
        gap(); if (button("Time-lapse", 140, sunLapse)) { sunLapse = !sunLapse; if (!sunLapse) cmd->holdHour = false; } }},
};
const Item travel[] = {
    {"Saved spots", "Save where you stand and jump back later. F9 saves spot 1, F10 goes there.", &Status::teleport, nullptr, nullptr, []{
        for (int i = 0; i < 3; i++) {
            ImGui::PushID(i);
            if (spotSet[i]) ImGui::Text("Spot %d:  %.0f, %.0f", i + 1, spots[i][0], spots[i][1]); else ImGui::Text("Spot %d:  empty", i + 1);
            if (button("Save here", 110)) savePos(i); ImGui::SameLine(); if (button("Go", 80)) goPos(i);
            gap(); ImGui::PopID();
        } }},
    {"Jump to machine", "Teleport next to any machine on the site. You need to be on foot.", &Status::teleport, nullptr, nullptr, []{
        for (int i = 0; i < st.machineCount && i < 48; i++) {
            char l[80]; snprintf(l, sizeof l, "%.47s##%d", st.machines[i].name, i);
            if (button(l, 300)) { cmd->machineId = st.machines[i].id; snprintf(cmd->machineName, 48, "%.47s", st.machines[i].name); cmd->machineSeq++; }
        }
        if (!st.machineCount) note("No machines found yet."); }},
};
const Item cash[] = {
    {"Bank balance", "Add or take away money.", &Status::money, nullptr, nullptr, []{
        char b[48]; snprintf(b, sizeof b, "$%.0f", st.balance);
        text(ImGui::GetWindowDrawList(), huge_, ImGui::GetCursorScreenPos(), ICE, b); gap(40);
        const double v[] = {1000, 10000, 100000};
        for (double x : v) { char l[24]; snprintf(l, sizeof l, "+ $%.0f", x); if (button(l, 100)) money(x); ImGui::SameLine(); }
        ImGui::NewLine();
        for (double x : v) { char l[24]; snprintf(l, sizeof l, "- $%.0f", x); if (button(l, 100)) money(-x); ImGui::SameLine(); }
        ImGui::NewLine(); }},
};
const Item binds[] = {
    {"Open / close menu", "The key that shows and hides this menu. Insert always works too.", nullptr, nullptr, nullptr, []{
        std::string l = (picking ? std::string("Press a key...") : keyName(menuKey)) + "##k";
        if (button(l.c_str(), 170, picking)) picking = true; }},
    {"Hotkeys", "Keys that work while you play.", nullptr, nullptr, nullptr, []{
        note("F5   Fly on or off\nF6   Slower\nF7   Normal speed\nF8   Faster\nF9   Save spot 1\nF10  Go to spot 1"); }},
};
const Item system_[] = {
    {"Switch everything off", "Puts every setting back to the game's normal.", nullptr, nullptr, nullptr, []{
        if (button("Switch everything off", 200)) switchOff(); }},
    {"Start with Steam", "Lets Steam start this together with the game.", nullptr, nullptr, nullptr, []{
        note("In Steam: right-click Dirt Town, Properties, Launch options, then paste the line."); gap();
        if (button("Copy launch option", 180)) {
            std::wstring line = L"\"" + std::wstring(shm->exePath) + L"\" %command%";
            char u[1600] = {}; WideCharToMultiByte(CP_UTF8, 0, line.c_str(), -1, u, sizeof u - 1, 0, 0);
            ImGui::SetClipboardText(u);
        } }},
    {"About", "Made for single player. Updates itself when a new release is out.", nullptr, nullptr, nullptr, []{
        ImGui::Text("Build %d", shm->build);
        ImGui::Text("Game: %s", shm->gameVer[0] ? shm->gameVer : "not running"); }},
};
struct Tab { const char* group; const char* name; const Item* items; int n; };
#define TAB(g, n, a) {g, n, a, IM_ARRAYSIZE(a)}
const Tab tabs[] = { TAB("Main", "Cheats", cheats), TAB(nullptr, "Vehicle", vehicle), TAB(nullptr, "World", world),
                     TAB("Game", "Travel", travel), TAB(nullptr, "Money", cash),
                     TAB("Settings", "Binds", binds), TAB(nullptr, "System", system_) };

void icon(ImDrawList* d, int i, ImVec2 c, ImU32 col) {
    float w = 1.5f * S;
    auto P = [&](float x, float y) { return c + ImVec2(x, y) * S; };
    auto line = [&](float x0, float y0, float x1, float y1) { d->AddLine(P(x0, y0), P(x1, y1), col, w); };
    switch (i) {
    case 0: d->AddCircle(c, 6 * S, col, 24, w); d->AddCircleFilled(c, 2 * S, col, 12); break;
    case 1: d->AddRect(P(-7, -3), P(7, 3), col, 2 * S, w); d->AddCircleFilled(P(-4, 4), 2 * S, col, 12); d->AddCircleFilled(P(4, 4), 2 * S, col, 12); break;
    case 2: d->AddCircle(c, 6.5f * S, col, 24, w); line(-6, 0, 6, 0); d->AddEllipse(c, ImVec2(3, 6.5f) * S, col, 0, 24, w); break;
    case 3: line(-6, 0, 6, -6); line(6, -6, 0, 6); line(0, 6, -1, 1); line(-1, 1, -6, 0); break;
    case 4: d->AddCircle(c, 6.5f * S, col, 24, w); line(0, -3.5f, 0, 3.5f); break;
    case 5: d->AddRect(P(-7, -5), P(7, 5), col, 2 * S, w); line(-3, 2, 3, 2); break;
    default: for (int k = 0; k < 3; k++) line(-6, -4.f + k * 4, 6, -4.f + k * 4);
    }
}
void logo(ImDrawList* d, ImVec2 at, float k) {
    ImFont* f = huge_; float px = f->LegacySize * S * k;
    d->AddText(f, px, at, ICE, "E161s");
    float x = f->CalcTextSizeA(px, FLT_MAX, 0, "E161s ").x;
    d->AddText(f, px, at + ImVec2(x, 0), BLUE, "MAYHEM");
}
// Flat dark panel with a soft blue light in the lower right.
void backdrop(ImDrawList* d, ImVec2 o, ImVec2 size) {
    d->AddRectFilled(o, o + size, BG, 10 * S);
    d->PushClipRect(o + ImVec2(1, 1), o + size - ImVec2(1, 1), true);
    glow(d, o + size - ImVec2(30, 40) * S, 380 * S, C(30,100,235,85));
    d->PopClipRect();
}
bool windowButton(ImDrawList* d, const char* id, ImVec2 at, bool cross) {
    ImGui::SetCursorScreenPos(at);
    bool hit = ImGui::InvisibleButton(id, ImVec2(24, 24) * S);
    ImVec2 c = at + ImVec2(12, 12) * S;
    ImU32 col = ImGui::IsItemHovered() ? ICE : DIM;
    if (cross) { d->AddLine(c - ImVec2(4, 4) * S, c + ImVec2(4, 4) * S, col, 1.4f * S); d->AddLine(c + ImVec2(-4, 4) * S, c + ImVec2(4, -4) * S, col, 1.4f * S); }
    else d->AddLine(c - ImVec2(4 * S, 0), c + ImVec2(4 * S, 0), col, 1.4f * S);
    return hit;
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

float UiWidth() { return 860; }
float UiHeight() { return 600; }

void UiSetup(float scale) {
    S = scale;
    if (!loadedFile) load();
    ImGuiIO& io = ImGui::GetIO(); io.IniFilename = 0;
    // Inter is built into the program, so it looks the same on every PC.
    HMODULE self = 0;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&UiSetup, &self);
    auto font = [&](int id, float px) {
        HRSRC r = FindResourceW(self, MAKEINTRESOURCEW(id), (LPCWSTR)RT_RCDATA);
        ImFontConfig cfg; cfg.SizePixels = px;
        if (!r) return io.Fonts->AddFontDefaultVector(&cfg);
        cfg.FontDataOwnedByAtlas = false;
        return io.Fonts->AddFontFromMemoryTTF(LockResource(LoadResource(self, r)), (int)SizeofResource(self, r), px, &cfg);
    };
    body = font(10, 15);
    semi = font(11, 15);
    title = font(12, 17);
    huge_ = font(12, 30);
    ImGuiStyle& g = ImGui::GetStyle();
    g = ImGuiStyle();
    g.WindowPadding = ImVec2(0, 0); g.WindowBorderSize = 0; g.FrameRounding = 14; g.GrabRounding = 14;
    g.ItemSpacing = ImVec2(8, 8); g.FramePadding = ImVec2(10, 6); g.GrabMinSize = 14; g.ScrollbarSize = 6;
    g.ScaleAllSizes(S);
    g.CircleTessellationMaxError = 0.1f; g.CurveTessellationTol = 0.5f;
    g.FontSizeBase = 15; g.FontScaleMain = S;
    auto col = [&](int i, ImU32 c) { g.Colors[i] = ImGui::ColorConvertU32ToFloat4(c); };
    col(ImGuiCol_WindowBg, 0); col(ImGuiCol_ChildBg, 0); col(ImGuiCol_Text, ICE);
    col(ImGuiCol_ScrollbarBg, 0); col(ImGuiCol_ScrollbarGrab, LINE);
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
    fade = std::min(1.f, fade + io.DeltaTime * 8);

    ImVec2 size = inGame ? ImVec2(UiWidth(), UiHeight()) * S : io.DisplaySize;
    if (inGame) ImGui::SetNextWindowPos((io.DisplaySize - size) * 0.5f, ImGuiCond_Appearing);
    else ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(size);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, fade);
    ImGui::Begin("##trainer", 0, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
                 (inGame ? 0 : ImGuiWindowFlags_NoMove));
    auto* d = ImGui::GetWindowDrawList();
    ImVec2 o = ImGui::GetWindowPos();
    const float SIDE_W = 184, HEAD = 46, FOOT = 30;
    backdrop(d, o, size);
    d->AddRectFilled(o, o + ImVec2(SIDE_W * S, size.y - FOOT * S), SIDE, 10 * S, ImDrawFlags_RoundCornersTopLeft);
    d->AddLine(o + ImVec2(SIDE_W * S, 0), o + ImVec2(SIDE_W * S, size.y - FOOT * S), LINE);
    d->AddLine(o + ImVec2(0, HEAD * S), o + ImVec2(size.x, HEAD * S), LINE);
    d->AddRectFilledMultiColor(o + ImVec2(size.x * .55f, HEAD * S), o + ImVec2(size.x, HEAD * S + 1.5f * S), C(48,132,255,0), BLUE, BLUE, C(48,132,255,0));
    d->AddLine(o + ImVec2(0, size.y - FOOT * S), o + ImVec2(size.x, size.y - FOOT * S), LINE);
    d->AddRect(o + ImVec2(.5f, .5f), o + size - ImVec2(.5f, .5f), LINE, 10 * S, 1.f);
    logo(d, o + ImVec2(20, 13) * S, 0.66f);

    // Sidebar, in groups.
    float y = HEAD + 16;
    for (int i = 0; i < IM_ARRAYSIZE(tabs); i++) {
        if (tabs[i].group) { if (i) y += 14; text(d, body, o + ImVec2(20, y) * S, DIM, tabs[i].group); y += 24; }
        ImGui::SetCursorScreenPos(o + ImVec2(10, y) * S);
        if (ImGui::InvisibleButton(tabs[i].name, ImVec2(SIDE_W - 20, 32) * S)) page = i;
        float h = anim(ImGui::GetItemID(), page == i ? 1.f : ImGui::IsItemHovered() ? 0.5f : 0.f);
        d->AddRectFilled(o + ImVec2(10, y) * S, o + ImVec2(SIDE_W - 10, y + 32) * S, C(48,132,255,(int)(34 * h)), 6 * S);
        if (page == i) d->AddRectFilled(o + ImVec2(2, y + 7) * S, o + ImVec2(5, y + 25) * S, BLUE, 2 * S);
        icon(d, i, o + ImVec2(30, y + 16) * S, page == i ? BLUE : DIM);
        text(d, page == i ? semi : body, o + ImVec2(48, y + 7) * S, page == i ? ICE : DIM, tabs[i].name);
        y += 34;
    }
    const Tab& tab = tabs[page];
    int& chosen = sel[page];
    text(d, title, o + ImVec2(SIDE_W + 20, 13) * S, ICE, tab.name);
    if (windowButton(d, "##close", o + ImVec2(size.x - 36 * S, 11 * S), true)) {
        if (inGame && open) *open = false; else PostMessageW(GetActiveWindow(), WM_CLOSE, 0, 0);
    }
    if (!inGame && windowButton(d, "##min", o + ImVec2(size.x - 66 * S, 11 * S), false)) ShowWindow(GetActiveWindow(), SW_MINIMIZE);

    // Two cards: the list on the left, the chosen option on the right.
    float top = HEAD + 14, h = size.y / S - top - FOOT - 14, lw = 290, rx = SIDE_W + 14 + lw + 12, rw = size.x / S - rx - 14;
    auto card = [&](float x, float w) {
        d->AddRectFilled(o + ImVec2(x, top) * S, o + ImVec2(x + w, top + h) * S, C(17,20,28,225), 8 * S);
        d->AddRect(o + ImVec2(x, top) * S, o + ImVec2(x + w, top + h) * S, LINE, 8 * S, 1.f);
        d->AddLine(o + ImVec2(x + 12, top + 42) * S, o + ImVec2(x + w - 12, top + 42) * S, LINE);
    };
    card(SIDE_W + 14, lw); card(rx, rw);
    text(d, semi, o + ImVec2(SIDE_W + 28, top + 13) * S, ICE, "Options");

    ImGui::PushID(page);
    ImGui::SetCursorScreenPos(o + ImVec2(SIDE_W + 18, top + 48) * S);
    ImGui::BeginChild("list", ImVec2(lw - 8, h - 54) * S);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 2 * S));
    for (int i = 0; i < tab.n; i++) {
        const Item& it = tab.items[i];
        bool usable = !it.need || (live && st.inSite && st.*(it.need));
        ImGui::PushID(i);
        ImVec2 p = ImGui::GetCursorScreenPos(); float w = ImGui::GetContentRegionAvail().x - 4 * S;
        bool hit = ImGui::InvisibleButton("row", ImVec2(w, 34 * S));
        bool hov = ImGui::IsItemHovered();
        auto* l = ImGui::GetWindowDrawList();
        if (i == chosen || hov) l->AddRectFilled(p, p + ImVec2(w, 34 * S), C(48,132,255,i == chosen ? 30 : 14), 6 * S);
        if (i == chosen) l->AddRectFilled(p + ImVec2(0, 8 * S), p + ImVec2(3 * S, 26 * S), BLUE, 2 * S);
        text(l, i == chosen ? semi : body, p + ImVec2(12, 8) * S, it.soon ? DIM : ICE, it.name);
        ImVec2 sw = p + ImVec2(w - 44 * S, 8 * S);
        bool onSwitch = it.get && usable && io.MousePos.x >= sw.x - 8 * S;
        if (it.get) {
            float t = anim(ImGui::GetID("sw"), it.get() ? 1.f : 0.f);
            ImGui::PushStyleVar(ImGuiStyleVar_Alpha, fade * (usable ? 1.f : 0.45f));
            pill(l, sw, t);
            if (!usable) l->AddRectFilled(sw, sw + ImVec2(34, 18) * S, C(11,13,18,140), 9 * S);
            ImGui::PopStyleVar();
        } else if (it.soon) text(l, body, p + ImVec2(w - 44 * S, 8 * S), BLUE, "Soon");
        if (hit) { chosen = i; if (onSwitch) it.set(!it.get()); }
        ImGui::PopID();
    }
    ImGui::PopStyleVar();
    ImGui::EndChild();

    const Item& it = tab.items[chosen < tab.n ? chosen : 0];
    bool usable = !it.need || (live && st.inSite && st.*(it.need));
    text(d, semi, o + ImVec2(rx + 14, top + 13) * S, ICE, it.name);
    if (it.get) {
        ImVec2 sw = o + ImVec2(rx + rw - 48, top + 12) * S;
        ImGui::SetCursorScreenPos(sw);
        if (ImGui::InvisibleButton("##head", ImVec2(34, 18) * S) && usable) it.set(!it.get());
        pill(d, sw, anim(ImGui::GetItemID(), it.get() ? 1.f : 0.f));
    }
    ImGui::SetCursorScreenPos(o + ImVec2(rx + 14, top + 54) * S);
    ImGui::BeginChild("detail", ImVec2(rw - 28, h - 64) * S);
    ImGui::PushTextWrapPos(0);
    note(it.desc);
    gap(8);
    if (!usable) {
        const char* why = !live ? "Start Dirt Town to use this." : !st.inSite ? "Load into a site to use this." : "Not supported by this game version.";
        ImGui::PushStyleColor(ImGuiCol_Text, BLUE); ImGui::TextWrapped("%s", why); ImGui::PopStyleColor(); gap();
    }
    if (it.extra) { ImGui::BeginDisabled(!usable); it.extra(); ImGui::EndDisabled(); }
    ImGui::PopTextWrapPos();
    ImGui::EndChild();
    ImGui::PopID();

    // Footer.
    float fy = size.y - 22 * S;
    text(d, body, ImVec2(o.x + 16 * S, o.y + fy), DIM, "Click a name for details. The switch turns it on.");
    const char* status = !live ? "Waiting for game" : st.inSite ? "Connected" : "Connected, in menus";
    text(d, body, ImVec2(o.x + size.x * .62f, o.y + fy), live ? GOOD : BLUE, status);
    char ver[24]; snprintf(ver, sizeof ver, "build %d", s->build);
    text(d, body, ImVec2(o.x + size.x - measure(body, ver).x - 14 * S, o.y + fy), DIM, ver);
    ImGui::End();
    ImGui::PopStyleVar();
}

void UiLauncher(const char* head_, const char* line, int build) {
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("##launcher", 0, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
    ImDrawList* d = ImGui::GetWindowDrawList();
    ImVec2 o = ImGui::GetWindowPos(), size = ImGui::GetWindowSize(), c = o + ImVec2(size.x / 2, size.y * 0.5f);
    backdrop(d, o, size);
    float t = (float)ImGui::GetTime();
    logo(d, ImVec2(c.x - measure(huge_, "E161s MAYHEM").x * 0.75f, o.y + 150 * S), 1.5f);
    d->PathArcTo(c - ImVec2(0, 24 * S), 26 * S, t * 4, t * 4 + 4.2f, 48); d->PathStroke(BLUE, 3 * S);
    auto centre = [&](ImFont* f, float y, ImU32 col, const char* str) { text(d, f, ImVec2(o.x + (size.x - measure(f, str).x) / 2, o.y + y * S), col, str); };
    centre(title, 340, ICE, head_);
    centre(body, 372, DIM, line);
    centre(body, size.y / S - 62, DIM, "Keep this window open while you play. Made for single player.");
    char ver[32]; snprintf(ver, sizeof ver, "build %d", build);
    centre(body, size.y / S - 38, DIM, ver);
    if (windowButton(d, "##close", o + ImVec2(size.x - 36 * S, 11 * S), true)) PostMessageW(GetActiveWindow(), WM_CLOSE, 0, 0);
    if (windowButton(d, "##min", o + ImVec2(size.x - 66 * S, 11 * S), false)) ShowWindow(GetActiveWindow(), SW_MINIMIZE);
    ImGui::End();
    ImGui::PopStyleVar();
}
