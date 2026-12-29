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
float cardTop = 0, cardW = 0;
ImDrawListSplitter split;
int page = 0, menuKey = VK_INSERT;
bool picking = false, storm = false, sunLapse = false, loadedFile = false;
float spots[3][2]; bool spotSet[3];
struct Ripple { ImVec2 at; float t; } ripple{{0, 0}, 10};

#define C(r,g,b,a) IM_COL32(r,g,b,a)
const ImU32 VOID_ = C(8,10,19,255), ICE = C(237,241,252,255), DIM = C(139,148,176,255),
            STAR = C(255,193,128,255), PANEL = C(255,255,255,9), EDGE = C(255,255,255,22), GOOD = C(120,222,170,255);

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
    d->AddRectFilled(p, p + sz, VOID_, 14 * S);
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
    for (int i = 0; i < 170; i++) {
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
        int a = (int)((40 + layer * 52) * tw);
        d->AddCircleFilled(q, (0.55f + layer * 0.28f + (i % 41 == 0 ? 0.7f : 0)) * S, i % 11 == 0 ? C(255,205,150,a) : C(215,228,255,a), 12);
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
    d->AddRect(p + ImVec2(.5f, .5f), p + sz - ImVec2(.5f, .5f), EDGE, 14 * S, 1.f);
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
void text(ImDrawList* d, ImFont* f, ImVec2 at, ImU32 c, const char* s) { d->AddText(f, f->LegacySize * S, ImVec2(floorf(at.x), floorf(at.y)), c, s); }
ImVec2 measure(ImFont* f, const char* s) { return f->CalcTextSizeA(f->LegacySize * S, FLT_MAX, 0, s); }
bool chip(const char* label, bool on = false, float w = 0) {
    const char* end = ImGui::FindRenderedTextEnd(label);
    ImVec2 t = ImGui::CalcTextSize(label, end), p = ImGui::GetCursorScreenPos(), sz(w > 0 ? w * S : t.x + 28 * S, 32 * S);
    bool hit = ImGui::InvisibleButton(label, sz);
    float h = anim(ImGui::GetItemID(), ImGui::IsItemHovered() ? 1.f : 0.f);
    float sel = anim(ImGui::GetItemID() + 1, on ? 1.f : 0.f);
    auto* d = ImGui::GetWindowDrawList();
    float press = ImGui::IsItemActive() ? 1 * S : 0;
    ImVec2 a = p + ImVec2(press, press), b = p + sz - ImVec2(press, press);
    d->AddRectFilled(a, b, mix(mix(C(255,255,255,12), C(255,255,255,26), h), STAR, sel), 8 * S);
    d->AddRect(a, b, mix(EDGE, STAR, sel), 8 * S, 1.f);
    text(d, body, p + (sz - t) * 0.5f, mix(ICE, C(24,16,10,255), sel), std::string(label, end).c_str());
    return hit;
}
bool toggle(const char* label, const char* hint, bool* v) {
    ImVec2 p = ImGui::GetCursorScreenPos(), sz(ImGui::GetContentRegionAvail().x - 14 * S, 46 * S);
    bool hit = ImGui::InvisibleButton(label, sz);
    if (hit) *v = !*v;
    float t = anim(ImGui::GetItemID(), *v ? 1.f : 0.f), h = anim(ImGui::GetItemID() + 1, ImGui::IsItemHovered() ? 1.f : 0.f);
    auto* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(p - ImVec2(8 * S, 0), p + sz + ImVec2(8 * S, 0), C(255,255,255,(int)(12 * h)), 8 * S);
    std::string name(label, ImGui::FindRenderedTextEnd(label));
    text(d, semi, p + ImVec2(0, 5) * S, ICE, name.c_str());
    text(d, body, p + ImVec2(0, 24) * S, DIM, hint);
    ImVec2 a(p.x + sz.x - 40 * S, p.y + 12 * S);
    d->AddRectFilled(a, a + ImVec2(40, 22) * S, mix(C(255,255,255,30), STAR, t), 11 * S);
    ImVec2 knob = a + ImVec2(11 + 18 * t, 11) * S;
    d->AddCircleFilled(knob + ImVec2(0, 1 * S), 8.5f * S, C(0,0,0,50), 32);
    d->AddCircleFilled(knob, 8 * S, C(255,255,255,255), 32);
    return hit;
}
// A glass card around a section. The background is drawn after the contents, once its height is known.
void cardEnd() {
    if (cardW <= 0) return;
    ImGui::Unindent(16 * S);
    auto* d = ImGui::GetWindowDrawList();
    ImVec2 a(ImGui::GetCursorScreenPos().x, cardTop), b(a.x + cardW, ImGui::GetCursorScreenPos().y + 4 * S);
    split.SetCurrentChannel(d, 0);
    d->AddRectFilled(a + ImVec2(0, 3 * S), b + ImVec2(0, 3 * S), C(0,0,0,40), 12 * S);
    d->AddRectFilled(a, b, C(16,20,38,190), 12 * S);
    d->AddRect(a, b, EDGE, 12 * S, 1.f);
    split.Merge(d);
    cardW = 0;
    ImGui::Dummy(ImVec2(0, 14 * S));
}
void head(const char* s) {
    cardEnd();
    auto* d = ImGui::GetWindowDrawList();
    split.Split(d, 2); split.SetCurrentChannel(d, 1);
    cardTop = ImGui::GetCursorScreenPos().y; cardW = ImGui::GetContentRegionAvail().x - 2 * S;
    ImGui::Indent(16 * S);
    ImGui::Dummy(ImVec2(0, 4 * S));
    ImGui::PushFont(semi, semi->LegacySize); ImGui::TextUnformatted(s); ImGui::PopFont();
}
bool slider(const char* label, float* v, float lo, float hi, const char* fmt) {
    ImVec2 p = ImGui::GetCursorScreenPos(); float w = ImGui::GetContentRegionAvail().x - 16 * S;
    char val[32]; snprintf(val, sizeof val, fmt, *v);
    ImGui::PushID(label);
    ImGui::InvisibleButton("##s", ImVec2(w, 40 * S));
    bool held = ImGui::IsItemActive(), changed = false;
    if (held) {
        float n = ImClamp((ImGui::GetIO().MousePos.x - p.x - 8 * S) / (w - 16 * S), 0.f, 1.f), x = lo + n * (hi - lo);
        changed = x != *v; *v = x;
    }
    float h = anim(ImGui::GetItemID(), ImGui::IsItemHovered() || held ? 1.f : 0.f);
    float f = anim(ImGui::GetItemID() + 1, ImClamp((*v - lo) / (hi - lo), 0.f, 1.f), 20);
    auto* d = ImGui::GetWindowDrawList();
    text(d, body, p, ICE, label);
    text(d, semi, p + ImVec2(w - measure(semi, val).x, 0), STAR, val);
    ImVec2 a = p + ImVec2(8 * S, 28 * S), b = p + ImVec2(w - 8 * S, 28 * S), k(a.x + (b.x - a.x) * f, a.y);
    d->AddRectFilled(a - ImVec2(0, 2 * S), b + ImVec2(0, 2 * S), C(255,255,255,26), 2 * S);
    d->AddRectFilled(a - ImVec2(0, 2 * S), k + ImVec2(0, 2 * S), STAR, 2 * S);
    d->AddCircleFilled(k, (10 + 3 * h) * S, C(255,193,128,(int)(50 * h)), 32);
    d->AddCircleFilled(k, 7 * S, C(255,255,255,255), 32);
    ImGui::PopID();
    return changed;
}
void note(const char* s) { ImGui::PushStyleColor(ImGuiCol_Text, DIM); ImGui::TextWrapped("%s", s); ImGui::PopStyleColor(); }
void need(bool have) {
    bool ok = live && st.inSite && have;
    if (!ok) note(!live ? "Start Dirt Town to use this." : !st.inSite ? "Load into a site to use this." : "Not supported by this game version.");
    ImGui::BeginDisabled(!ok);
}
void done() { ImGui::EndDisabled(); }

// Line icons for the sidebar, drawn as vectors so they stay sharp at any size.
void icon(ImDrawList* d, int i, ImVec2 c, ImU32 col) {
    float w = 1.6f * S;
    auto P = [&](float x, float y) { return c + ImVec2(x, y) * S; };
    auto line = [&](float x0, float y0, float x1, float y1) { d->AddLine(P(x0, y0), P(x1, y1), col, w); };
    switch (i) {
    case 0: d->PathArcTo(c, 8 * S, 2.4f, 7.02f, 32); d->PathStroke(col, w); line(0, 0, 4, -4); break;          // speed
    case 1: line(-8, -1, 8, -8); line(8, -8, 1, 8); line(1, 8, -1, 1); line(-1, 1, -8, -1); break;             // travel
    case 2: d->AddCircle(c, 8 * S, col, 32, w); line(0, -4.5f, 0, 4.5f); line(-2.5f, -2, 2.5f, -2); line(-2.5f, 2, 2.5f, 2); break;
    case 3: line(-7, 7, 2, -2); d->PathArcTo(P(4, -4), 4.5f * S, 0.0f, 4.7f, 24); d->PathStroke(col, w); break; // work
    case 4: d->AddCircle(c, 4 * S, col, 24, w);                                                                // sky
        for (int k = 0; k < 8; k++) { float a = k * 0.7854f; d->AddLine(c + ImVec2(cosf(a), sinf(a)) * (6.5f * S), c + ImVec2(cosf(a), sinf(a)) * (9 * S), col, w); }
        break;
    default:
        for (int k = 0; k < 3; k++) { float y = -5.f + k * 5; line(-8, y, 8, y); d->AddCircleFilled(P(k == 1 ? 3.f : -3.f, y), 2.4f * S, col, 16); }
    }
}

// ------------------------------------------------------------- pages
void pageSpeed() {
    head("Game speed");
    ImVec2 p = ImGui::GetCursorScreenPos(); float w = ImGui::GetContentRegionAvail().x - 16 * S;
    ImVec2 c(p.x + w / 2, p.y + 104 * S);
    auto* d = ImGui::GetWindowDrawList();
    float v = anim(ImGui::GetID("spd"), (float)cmd->speed, 8), frac = (v - 0.25f) / 4.75f;
    static float orbit = 0; orbit += ImGui::GetIO().DeltaTime * v * 0.9f;
    const float a0 = 2.3562f, sweep = 4.7124f;   // a 270 degree dial
    glow(d, c, 100 * S, C(255,170,100,(int)(18 + frac * 60)));
    d->PathArcTo(c, 90 * S, a0, a0 + sweep, 128); d->PathStroke(C(255,255,255,24), 6 * S);
    float end = a0 + sweep * std::max(frac, 0.004f);
    d->PathArcTo(c, 90 * S, a0, end, 128); d->PathStroke(STAR, 6 * S);
    d->AddCircleFilled(c + ImVec2(cosf(a0), sinf(a0)) * (90 * S), 3 * S, STAR, 24);
    ImVec2 tip = c + ImVec2(cosf(end), sinf(end)) * (90 * S);
    glow(d, tip, 18 * S, C(255,193,128,150));
    d->AddCircleFilled(tip, 6 * S, C(255,255,255,255), 32);
    d->AddCircle(c, 70 * S, C(255,255,255,16), 128, 1.f);
    ImVec2 moon = c + ImVec2(cosf(orbit), sinf(orbit)) * (70 * S);
    glow(d, moon, 10 * S, C(190,210,255,170)); d->AddCircleFilled(moon, 2.5f * S, C(225,235,255,255), 24);
    char b[16]; snprintf(b, sizeof b, "%.2f\xC3\x97", cmd->speed);
    ImVec2 ts = measure(huge_, b); text(d, huge_, c - ts * 0.5f - ImVec2(0, 8 * S), ICE, b);
    const char* sub = "time scale";
    text(d, body, c + ImVec2(-measure(body, sub).x / 2, 20 * S), DIM, sub);
    ImGui::Dummy(ImVec2(w, 190 * S));
    const float presets[] = {0.5f, 1, 2, 3, 5};
    float each = 76, total = (5 * each + 4 * 8) * S;
    ImGui::SetCursorScreenPos(ImVec2(p.x + (w - total) / 2, ImGui::GetCursorScreenPos().y));
    for (float x : presets) {
        char l[16]; snprintf(l, sizeof l, "%g\xC3\x97##g", x);
        if (chip(l, fabs(cmd->speed - x) < 0.01, each)) cmd->speed = x;
        ImGui::SameLine();
    }
    ImGui::NewLine();
    note("F6 slower, F7 normal, F8 faster.");
    head("On foot");
    need(st.walk); slider("Walk and run", &cmd->walk, 0.25f, 10, "%.2fx"); done();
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
        if (chip(l, false, 420)) {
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
    title = font(12, 20);
    huge_ = font(12, 40);
    ImGuiStyle& g = ImGui::GetStyle();
    g = ImGuiStyle();
    g.WindowPadding = ImVec2(0, 0); g.WindowBorderSize = 0; g.FrameRounding = 14; g.GrabRounding = 14;
    g.ItemSpacing = ImVec2(8, 8); g.FramePadding = ImVec2(10, 6); g.GrabMinSize = 14; g.ScrollbarSize = 6;
    g.ScaleAllSizes(S);
    g.CircleTessellationMaxError = 0.1f; g.CurveTessellationTol = 0.5f;
    g.FontSizeBase = 15; g.FontScaleMain = S;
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
    d->AddRectFilled(o, o + ImVec2(200 * S, size.y), C(6,8,16,170), 14 * S, ImDrawFlags_RoundCornersLeft);
    d->AddLine(o + ImVec2(200 * S, 1), o + ImVec2(200 * S, size.y - 1), EDGE, 1.f);
    // Logo: a small planet with its ring.
    ImVec2 logo = o + ImVec2(36, 38) * S;
    glow(d, logo, 26 * S, C(255,170,100,70));
    d->AddCircleFilled(logo, 9 * S, STAR, 40);
    for (int i = 0; i <= 48; i++) { float a = i * 6.28318f / 48; d->PathLineTo(logo + ImVec2(cosf(a) * 16 - sinf(a) * 2, sinf(a) * 5 - cosf(a) * 6) * S); }
    d->PathStroke(C(255,255,255,190), 1.4f * S);
    text(d, title, o + ImVec2(60, 19) * S, ICE, "Dirt Town");
    text(d, body, o + ImVec2(60, 43) * S, DIM, "Site control");

    const char* tabs[] = {"Speed", "Travel", "Money", "Work", "Sky", "System"};
    ImVec2 top = o + ImVec2(12, 92) * S;
    float sel = anim(ImGui::GetID("tab"), (float)page, 18);
    d->AddRectFilled(top + ImVec2(0, sel * 46) * S, top + ImVec2(176, sel * 46 + 40) * S, C(255,255,255,18), 10 * S);
    d->AddRectFilled(top + ImVec2(0, sel * 46 + 11) * S, top + ImVec2(3, sel * 46 + 29) * S, STAR, 2 * S);
    for (int i = 0; i < 6; i++) {
        ImVec2 r = top + ImVec2(0, i * 46) * S;
        ImGui::SetCursorScreenPos(r);
        if (ImGui::InvisibleButton(tabs[i], ImVec2(176, 40) * S)) page = i;
        float h = anim(ImGui::GetItemID(), ImGui::IsItemHovered() || page == i ? 1.f : 0.f);
        icon(d, i, r + ImVec2(26, 20) * S, page == i ? STAR : mix(DIM, ICE, h));
        ImFont* f = page == i ? semi : body;
        text(d, f, r + ImVec2(48 * S, 20 * S - measure(f, tabs[i]).y / 2), mix(DIM, ICE, h), tabs[i]);
    }

    // Status pill at the foot of the sidebar.
    const char* status = !live ? "Waiting for game" : st.inSite ? "On site" : "In game menus";
    ImVec2 pill = o + ImVec2(12 * S, size.y - 72 * S);
    d->AddRectFilled(pill, pill + ImVec2(176, 56) * S, PANEL, 10 * S);
    ImVec2 dot = pill + ImVec2(20, 19) * S;
    glow(d, dot, 11 * S, live ? C(120,222,170,130) : C(255,193,128,(int)(70 + 60 * sinf((float)ImGui::GetTime() * 3))));
    d->AddCircleFilled(dot, 3.5f * S, live ? GOOD : STAR, 24);
    text(d, semi, pill + ImVec2(34, 10) * S, ICE, status);
    char ver[32]; snprintf(ver, sizeof ver, "Trainer build %d", s->build);
    text(d, body, pill + ImVec2(34, 30) * S, DIM, ver);

    text(d, title, o + ImVec2(224, 24) * S, ICE, tabs[page]);
    if (live && st.message[0]) text(d, body, o + ImVec2(224 * S, size.y - 24 * S), DIM, st.message);

    // Minimise (backup window only) and close.
    auto winButton = [&](const char* id, float x, bool cross) {
        ImGui::SetCursorScreenPos(o + ImVec2(size.x - x * S, 20 * S));
        bool hit = ImGui::InvisibleButton(id, ImVec2(30, 30) * S);
        bool hov = ImGui::IsItemHovered();
        ImVec2 c = o + ImVec2(size.x - (x - 15) * S, 35 * S);
        d->AddCircleFilled(c, 15 * S, hov ? (cross ? C(232,84,84,230) : C(255,255,255,40)) : PANEL, 40);
        if (cross) { d->AddLine(c - ImVec2(4, 4) * S, c + ImVec2(4, 4) * S, ICE, 1.5f * S); d->AddLine(c + ImVec2(-4, 4) * S, c + ImVec2(4, -4) * S, ICE, 1.5f * S); }
        else d->AddLine(c - ImVec2(5 * S, 0), c + ImVec2(5 * S, 0), ICE, 1.5f * S);
        return hit;
    };
    if (winButton("##close", 48, true)) {
        if (inGame && open) *open = false; else PostMessageW(GetActiveWindow(), WM_CLOSE, 0, 0);
    }
    if (!inGame && winButton("##min", 84, false)) ShowWindow(GetActiveWindow(), SW_MINIMIZE);

    static int last = -1; static float slide = 0;
    if (page != last) { last = page; slide = 1; }
    slide = std::max(0.f, slide - io.DeltaTime * 5);
    ImGui::SetCursorScreenPos(o + ImVec2(224 * S, (68 + slide * slide * 18) * S));
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, fade * (1 - slide));
    ImGui::PushID(page);
    ImGui::BeginChild("page", ImVec2(size.x - 244 * S, size.y - 98 * S));
    ImGui::PushTextWrapPos(0);
    (page == 0 ? pageSpeed : page == 1 ? pageTravel : page == 2 ? pageMoney : page == 3 ? pageWork : page == 4 ? pageSky : pageSystem)();
    cardEnd();
    ImGui::PopTextWrapPos();
    ImGui::EndChild();
    ImGui::PopID();
    ImGui::PopStyleVar();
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
    ImVec2 o = ImGui::GetWindowPos(), size = ImGui::GetWindowSize(), c = o + ImVec2(size.x / 2, size.y * 0.38f);
    sky(d, o, size);
    float t = (float)ImGui::GetTime();
    glow(d, c, 120 * S, C(255,170,100,60));
    d->AddCircleFilled(c, 36 * S, STAR, 96);
    for (int i = 0; i <= 96; i++) { float a = i * 6.28318f / 96; d->PathLineTo(c + ImVec2(cosf(a) * 66 - sinf(a) * 8, sinf(a) * 19 - cosf(a) * 22) * S); }
    d->PathStroke(C(255,255,255,170), 2.f * S);
    d->PathArcTo(c, 92 * S, t * 1.6f, t * 1.6f + 1.9f, 64); d->PathStroke(STAR, 3 * S);
    auto centre = [&](ImFont* f, float y, ImU32 col, const char* str) { text(d, f, ImVec2(o.x + (size.x - measure(f, str).x) / 2, o.y + y * S), col, str); };
    centre(title, 366, ICE, head_);
    centre(body, 404, DIM, line);
    centre(body, size.y / S - 72, DIM, "Keep this window open while you play. Made for single player.");
    char ver[32]; snprintf(ver, sizeof ver, "Build %d", build);
    centre(body, size.y / S - 46, DIM, ver);
    auto button = [&](const char* id, float x, bool cross) {
        ImGui::SetCursorScreenPos(o + ImVec2(size.x - x * S, 20 * S));
        bool hit = ImGui::InvisibleButton(id, ImVec2(30, 30) * S);
        ImVec2 m = o + ImVec2(size.x - (x - 15) * S, 35 * S);
        d->AddCircleFilled(m, 15 * S, ImGui::IsItemHovered() ? (cross ? C(232,84,84,230) : C(255,255,255,40)) : PANEL, 40);
        if (cross) { d->AddLine(m - ImVec2(4, 4) * S, m + ImVec2(4, 4) * S, ICE, 1.5f * S); d->AddLine(m + ImVec2(-4, 4) * S, m + ImVec2(4, -4) * S, ICE, 1.5f * S); }
        else d->AddLine(m - ImVec2(5 * S, 0), m + ImVec2(5 * S, 0), ICE, 1.5f * S);
        return hit;
    };
    if (button("##close", 48, true)) PostMessageW(GetActiveWindow(), WM_CLOSE, 0, 0);
    if (button("##min", 84, false)) ShowWindow(GetActiveWindow(), SW_MINIMIZE);
    ImGui::End();
    ImGui::PopStyleVar();
}
