#pragma once
#include <string>
#include <vector>
struct ImFont;
struct ID3D11Device;
namespace ui {
struct Fonts { ImFont *body, *small, *bold, *title, *hero; };
extern Fonts fonts;
void loadFonts(float scale);
void createTextures(ID3D11Device* dev);
void applyTheme(float scale);
void draw(void* hwnd);
void drop(const std::vector<std::string>& files);
void setPage(int p);
}
