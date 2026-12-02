#pragma once
#include <imgui.h>
#include <imgui_internal.h>
#include <string>
#include <vector>
namespace w {
extern float S; // DPI scale
ImU32 accent(float alpha = 1);
ImU32 col(int r, int g, int b, int a = 255);
float anim(ImGuiID id, bool on, float speed = 12);
float approach(ImGuiID id, float target, float speed = 14);
float ease(float t); // cubic ease out, clamped 0..1
void pageStart();    // restarts the staggered card entrance
void icon(ImDrawList* d, int which, ImVec2 c, float r, ImU32 color);
bool button(const char* label, bool primary = false, ImVec2 size = {0, 0}, bool enabled = true);
bool segmented(const char* id, const std::vector<const char*>& items, int& value);
bool toggle(const char* label, bool& v);
void progress(float frac, ImU32 color);
void beginCard(const char* id);
void glow(ImDrawList* d, ImVec2 center, float rx, float ry, ImU32 color);
extern ImTextureID glowTex;
void endCard();
void text(const std::string& s, ImU32 color, ImFont* font = nullptr);
std::string ellipsize(const std::string& s, float width);
}
