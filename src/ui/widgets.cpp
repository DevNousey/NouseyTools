#include "widgets.h"
#include "ui.h"
#include "../core/app.h"
#include <cmath>
namespace w {
float S = 1;
ImTextureID glowTex = 0;
static double pageT = 0;
static int cardIndex = 0, cardFrame = -1;
float ease(float t) { t = ImClamp(t, 0.f, 1.f); return 1 - (1 - t) * (1 - t) * (1 - t); }
void pageStart() { pageT = ImGui::GetTime(); }
void glow(ImDrawList* d, ImVec2 c, float rx, float ry, ImU32 color) {
    if (glowTex) d->AddImage(glowTex, {c.x - rx, c.y - ry}, {c.x + rx, c.y + ry}, {0, 0}, {1, 1}, color);
}
float approach(ImGuiID id, float target, float speed) {
    float* v = ImGui::GetStateStorage()->GetFloatRef(id, target);
    if (!g_settings.animations) return *v = target;
    *v += (target - *v) * ImMin(1.f, ImGui::GetIO().DeltaTime * speed);
    return *v;
}
ImU32 col(int r, int g, int b, int a) { return IM_COL32(r, g, b, a); }
ImU32 accent(float a) {
    const int c[3][3] = {{206, 154, 104}, {232, 211, 184}, {201, 112, 82}};
    int i = g_settings.accent;
    return IM_COL32(c[i][0], c[i][1], c[i][2], (int)(ImClamp(a, 0.f, 1.f) * 255));
}
float anim(ImGuiID id, bool on, float speed) {
    float* v = ImGui::GetStateStorage()->GetFloatRef(id, on ? 1.f : 0.f);
    if (!g_settings.animations) return *v = on ? 1.f : 0.f;
    *v += ((on ? 1.f : 0.f) - *v) * ImMin(1.f, ImGui::GetIO().DeltaTime * speed);
    return *v;
}
static ImU32 mix(ImU32 a, ImU32 b, float t) {
    ImVec4 x = ImGui::ColorConvertU32ToFloat4(a), y = ImGui::ColorConvertU32ToFloat4(b);
    return ImGui::ColorConvertFloat4ToU32({x.x + (y.x - x.x) * t, x.y + (y.y - x.y) * t, x.z + (y.z - x.z) * t, x.w + (y.w - x.w) * t});
}
// Line icons drawn on a [-1,1] grid.
void icon(ImDrawList* d, int which, ImVec2 c, float r, ImU32 k) {
    float t = 1.6f * S;
    auto P = [&](float x, float y) { return ImVec2(c.x + x * r, c.y + y * r); };
    auto L = [&](float a, float b, float x, float y) { d->AddLine(P(a, b), P(x, y), k, t); };
    auto R = [&](float a, float b, float x, float y) { d->AddRect(P(a, b), P(x, y), k, r * .25f, 0, t); };
    switch (which) {
    case 0: R(-1, -1, -.15f, -.15f); R(.15f, -1, 1, -.15f); R(-1, .15f, -.15f, 1); R(.15f, .15f, 1, 1); break; // dashboard
    case 1: L(0, -1, 0, .35f); L(-.5f, -.15f, 0, .35f); L(.5f, -.15f, 0, .35f); L(-.9f, .9f, .9f, .9f); break; // download
    case 2: L(-.9f, -.45f, .8f, -.45f); L(.4f, -.85f, .85f, -.45f); L(.9f, .45f, -.8f, .45f); L(-.4f, .85f, -.85f, .45f); break; // convert
    case 3: L(-.9f, -.9f, -.25f, -.25f); L(-.25f, -.75f, -.25f, -.25f); L(-.75f, -.25f, -.25f, -.25f);
            L(.9f, .9f, .25f, .25f); L(.25f, .75f, .25f, .25f); L(.75f, .25f, .25f, .25f); break; // compress
    case 4: R(-1, -.85f, 1, .85f); d->AddCircle(P(-.4f, -.3f), r * .2f, k, 12, t); L(-.7f, .6f, .15f, -.1f); L(.15f, -.1f, .9f, .55f); break; // image
    case 5: for (int i = 0; i < 5; i++) { float h[] = {.35f, .75f, 1, .55f, .25f}; L(-.9f + i * .45f, -h[i], -.9f + i * .45f, h[i]); } break; // audio
    case 6: d->AddCircle(c, r, k, 24, t); L(0, -.55f, 0, 0); L(0, 0, .45f, .25f); break; // history
    case 7: d->AddCircle(c, r * .42f, k, 16, t); for (int i = 0; i < 8; i++) { float a = i * 3.14159f / 4; L(cosf(a) * .7f, sinf(a) * .7f, cosf(a), sinf(a)); }
            d->AddCircle(c, r * .72f, k, 24, t); break; // settings
    }
}
bool button(const char* label, bool primary, ImVec2 size, bool enabled) {
    ImGuiWindow* win = ImGui::GetCurrentWindow();
    if (win->SkipItems) return false;
    ImGuiID id = win->GetID(label);
    const char* end = ImGui::FindRenderedTextEnd(label);
    ImVec2 ts = ImGui::CalcTextSize(label, end);
    if (size.x <= 0) size.x = ts.x + 30 * S;
    if (size.y <= 0) size.y = 34 * S;
    ImVec2 p = win->DC.CursorPos;
    ImRect bb(p, ImVec2(p.x + size.x, p.y + size.y));
    ImGui::ItemSize(size);
    if (!ImGui::ItemAdd(bb, id)) return false;
    bool hov = false, held = false, clicked = false;
    if (enabled) clicked = ImGui::ButtonBehavior(bb, id, &hov, &held);
    float h = anim(id, hov), push = anim(id + 7, held, 22);
    ImDrawList* d = win->DrawList;
    ImVec2 a = {bb.Min.x + push * 1.5f * S, bb.Min.y + push * 1.5f * S - (primary ? h * 1.5f * S : 0)};
    ImVec2 b = {bb.Max.x - push * 1.5f * S, bb.Max.y - push * 1.5f * S - (primary ? h * 1.5f * S : 0)};
    ImU32 bg = primary ? mix(accent(), col(255, 244, 230), h * .22f) : mix(col(66, 51, 41), col(94, 73, 58), h);
    if (!enabled) bg = col(52, 41, 34, 190);
    if (primary && enabled) glow(d, {(a.x + b.x) / 2, b.y}, size.x * .62f, size.y * (.9f + h * .5f), accent(.16f + .26f * h));
    d->AddRectFilled(a, b, bg, 9 * S);
    if (!primary && enabled) d->AddRect(a, b, accent(.12f + .5f * h), 9 * S);
    d->PushClipRect({a.x + 6 * S, a.y + 1}, {b.x - 6 * S, b.y - 1}, true);
    if (enabled && g_settings.animations) {
        float* clickT = ImGui::GetStateStorage()->GetFloatRef(id + 11, -10);
        ImGuiStorage* st = ImGui::GetStateStorage();
        if (clicked) {
            *clickT = (float)ImGui::GetTime();
            st->SetFloat(id + 12, ImGui::GetIO().MousePos.x);
            st->SetFloat(id + 13, ImGui::GetIO().MousePos.y);
        }
        float rt = ((float)ImGui::GetTime() - *clickT) / .55f;
        if (rt >= 0 && rt < 1)
            d->AddCircleFilled({st->GetFloat(id + 12), st->GetFloat(id + 13)}, 8 * S + ease(rt) * size.x, col(255, 246, 235, (int)(70 * (1 - rt))), 40);
        if (primary) { // light sweep across primary buttons
            float t = fmodf((float)ImGui::GetTime() * (hov ? .9f : .35f), 1.6f) - .3f, x = a.x + (b.x - a.x) * t, wd = 26 * S;
            ImU32 c0 = col(255, 255, 255, 0), c1 = col(255, 255, 255, 60);
            d->AddRectFilledMultiColor({x - wd, a.y}, {x, b.y}, c0, c1, c1, c0);
            d->AddRectFilledMultiColor({x, a.y}, {x + wd, b.y}, c1, c0, c0, c1);
        }
    }
    d->PopClipRect();
    if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ImU32 fg = !enabled ? col(138, 120, 105) : primary ? col(34, 22, 14) : col(246, 238, 228);
    d->AddText(ImVec2((a.x + b.x - ts.x) / 2, (a.y + b.y - ts.y) / 2), fg, label, end);
    return clicked;
}
bool segmented(const char* id, const std::vector<const char*>& items, int& value) {
    ImGui::PushID(id);
    ImDrawList* d = ImGui::GetWindowDrawList();
    float h = 32 * S, total = 6 * S;
    std::vector<float> wd;
    for (auto s : items) wd.push_back(ImGui::CalcTextSize(s).x + 24 * S), total += wd.back();
    float avail = ImGui::GetContentRegionAvail().x;
    float k = total > avail ? (avail - 6 * S) / (total - 6 * S) : 1;
    ImVec2 p = ImGui::GetCursorScreenPos();
    d->AddRectFilled(p, ImVec2(p.x + ImMin(total, avail), p.y + h), col(24, 17, 13, 220), 10 * S);
    float x = p.x + 3 * S;
    bool changed = false;
    float selX = 3 * S, selW = wd.empty() ? 0 : wd[0] * k, acc = 3 * S;
    for (int i = 0; i < (int)items.size(); i++) {
        if (i == value) selX = acc, selW = wd[i] * k;
        acc += wd[i] * k;
    }
    float ax = approach(ImGui::GetID("selx"), selX), aw = approach(ImGui::GetID("selw"), selW);
    glow(d, {p.x + ax + aw / 2, p.y + h / 2}, aw * .8f, h, accent(.22f));
    d->AddRectFilled(ImVec2(p.x + ax, p.y + 3 * S), ImVec2(p.x + ax + aw, p.y + h - 3 * S), accent(), 8 * S);
    for (int i = 0; i < (int)items.size(); i++) {
        float iw = wd[i] * k;
        ImGui::SetCursorScreenPos(ImVec2(x, p.y + 3 * S));
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("s", ImVec2(iw, h - 6 * S))) value = i, changed = true;
        bool hov = ImGui::IsItemHovered();
        float hv = anim(ImGui::GetItemID(), hov);
        ImGui::PopID();
        if (hv > .02f && value != i) d->AddRectFilled(ImVec2(x, p.y + 3 * S), ImVec2(x + iw, p.y + h - 3 * S), col(255, 236, 214, (int)(18 * hv)), 8 * S);
        if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        ImVec2 ts = ImGui::CalcTextSize(items[i]);
        bool under = x + iw / 2 >= p.x + ax && x + iw / 2 <= p.x + ax + aw;
        d->AddText(ImVec2(x + (iw - ts.x) / 2, p.y + (h - ts.y) / 2),
                   under ? col(34, 22, 14) : hov ? col(250, 242, 232) : col(176, 157, 141), items[i]);
        x += iw;
    }
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(ImMin(total, avail), h));
    ImGui::PopID();
    return changed;
}
bool toggle(const char* label, bool& v) {
    ImVec2 p = ImGui::GetCursorScreenPos(), sz(40 * S, 22 * S);
    bool changed = ImGui::InvisibleButton(label, ImVec2(sz.x + 10 * S + ImGui::CalcTextSize(label).x, sz.y));
    if (changed) v = !v;
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    float a = anim(ImGui::GetItemID(), v);
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(p, ImVec2(p.x + sz.x, p.y + sz.y), mix(col(82, 64, 51), accent(), a), sz.y / 2);
    d->AddCircleFilled(ImVec2(p.x + sz.y / 2 + a * (sz.x - sz.y), p.y + sz.y / 2), sz.y / 2 - 3 * S, col(255, 255, 255));
    d->AddText(ImVec2(p.x + sz.x + 10 * S, p.y + (sz.y - ImGui::GetFontSize()) / 2), col(234, 222, 208), label);
    return changed;
}
void progress(float f, ImU32 color) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    float wd = ImGui::GetContentRegionAvail().x, h = 7 * S, now = (float)ImGui::GetTime();
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(p, ImVec2(p.x + wd, p.y + h), col(22, 15, 11), h / 2);
    float a = 0, b = 0;
    if (f < 0) { // unknown duration: sliding segment
        float t = fmodf(now * .7f, 1.3f) - .3f;
        a = ImClamp(t, 0.f, 1.f), b = ImClamp(t + .3f, 0.f, 1.f);
    } else {
        float v = approach(ImGui::GetID("bar"), ImMin(f, 1.f), 8);
        b = v > .001f ? ImMax(h / wd, v) : 0;
    }
    if (b > a) {
        ImVec2 q = {p.x + wd * a, p.y}, r = {p.x + wd * b, p.y + h};
        glow(d, {(q.x + r.x) / 2, p.y + h / 2}, (r.x - q.x) * .6f + 8 * S, h * 2.4f, (color & 0x00FFFFFF) | 0x46000000);
        d->AddRectFilled(q, r, color, h / 2);
        if ((f < 0 || f < 1) && g_settings.animations) { // shimmer
            d->PushClipRect(q, r, true);
            float x = q.x + fmodf(now * 180 * S, (r.x - q.x) + 80 * S) - 40 * S;
            ImU32 c0 = col(255, 255, 255, 0), c1 = col(255, 255, 255, 110);
            d->AddRectFilledMultiColor({x - 30 * S, q.y}, {x, r.y}, c0, c1, c1, c0);
            d->AddRectFilledMultiColor({x, q.y}, {x + 30 * S, r.y}, c1, c0, c0, c1);
            d->PopClipRect();
        }
    }
    ImGui::Dummy(ImVec2(wd, h));
}
void beginCard(const char* id) {
    if (cardFrame != ImGui::GetFrameCount()) cardFrame = ImGui::GetFrameCount(), cardIndex = 0;
    float t = g_settings.animations ? ease((float)(ImGui::GetTime() - pageT - ImMin(cardIndex, 8) * .07) / .45f) : 1.f;
    cardIndex++;
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (1 - t) * 26 * S);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * (.02f + .98f * t));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, col(52, 39, 31, 200));
    ImGui::PushStyleColor(ImGuiCol_Border, col(122, 96, 76, 110));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18 * S, 16 * S));
    ImGui::BeginChild(id, ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
}
void endCard() {
    ImVec2 p = ImGui::GetWindowPos(), sz = ImGui::GetWindowSize();
    ImDrawList* d = ImGui::GetWindowDrawList();
    // thin top highlight, brighter near the mouse
    float mx = ImClamp(ImGui::GetIO().MousePos.x, p.x + 60 * S, p.x + sz.x - 60 * S);
    float h = anim(ImGui::GetID("cardhover"), ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows), 8);
    ImU32 c0 = accent(0), c1 = accent(.15f + .55f * h);
    d->AddRectFilledMultiColor({p.x + 14 * S, p.y}, {mx, p.y + 1.5f * S}, c0, c1, c1, c0);
    d->AddRectFilledMultiColor({mx, p.y}, {p.x + sz.x - 14 * S, p.y + 1.5f * S}, c1, c0, c0, c1);
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar();
    ImGui::Dummy(ImVec2(0, 4 * S));
}
void text(const std::string& s, ImU32 color, ImFont* font) {
    if (font) ImGui::PushFont(font);
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted(s.c_str());
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
    if (font) ImGui::PopFont();
}
std::string ellipsize(const std::string& s, float width) {
    if (ImGui::CalcTextSize(s.c_str()).x <= width) return s;
    std::string r = s;
    while (!r.empty() && ImGui::CalcTextSize((r + "...").c_str()).x > width) {
        r.pop_back();
        while (!r.empty() && ((unsigned char)r.back() & 0xC0) == 0x80) r.pop_back();
        if (!r.empty() && (unsigned char)r.back() >= 0xC0) r.pop_back();
    }
    return r + "...";
}
}
