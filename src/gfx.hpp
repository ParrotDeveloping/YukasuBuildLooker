// OpenGL yardımcıları: VBO/FBO, yazı tipi atlası, yumuşak kenarlı 2B şekiller, temalar.
#pragma once
#include <windows.h>
#include <GL/gl.h>

#include <cstdint>
#include <string>
#include <vector>

#include "scene.hpp"

bool glLoadExtensions();
bool glHasFbo();
int glMaxSamples();
float glMaxAniso();
void glSwapInterval(int n);

struct Mesh {
    GLuint vbo = 0;
    GLsizei count = 0;
    std::vector<Vtx> cpu;  // VBO desteklenmiyorsa
    void upload(std::vector<Vtx>& v);
    void release();
    void draw() const;
    size_t bytes() const { return (size_t)count * sizeof(Vtx); }
};

// Sahne ayrı bir tuvale çizilir: kenar yumuşatma ve çözünürlük ölçeği ayarlanabilir,
// arayüz değişince 3B sahnenin yeniden çizilmesi gerekmez.
struct SceneTarget {
    int w = 0, h = 0, samples = 0, asked = 0;
    GLuint fbo = 0, color = 0, depth = 0, resolveFbo = 0, resolveColor = 0;
    bool ensure(int w, int h, int samples);
    void bind() const;
    void resolve() const;
    void blitTo(int x, int y, int dw, int dh) const;                   // pencereye kopyala
    void readRgb(std::vector<uint8_t>& out) const;                     // alttan üste RGB
    void release();
};

// ---------------------------------------------------------------- Tema
struct Theme {
    const wchar_t* name;
    bool dark;
    uint32_t bg, side, card, hover, border, text, dim, faint;
    uint32_t accent, accentHi, onAccent, success, warn, danger;
    uint32_t viewTop, viewBottom, grid, glass;
    float glassA;
};
extern const Theme THEMES[3];
extern const Theme* T;

// ---------------------------------------------------------------- 2B çizim
enum FontId { F_BODY, F_BOLD, F_SMALL, F_H1, F_H2, F_ICON, F_ICON_S, F_ICON_L, F_COUNT };
extern float g_scale;                    // DPI ölçeği
inline int px(float v) { return (int)(v * g_scale + 0.5f); }

void uiInit(HDC dc);
void uiBegin(int w, int h);              // piksel koordinatlarına geç (sol üst 0,0)
void uiClip(int x, int y, int w, int h);
void uiNoClip();
int fontHeight(int font);
int textWidth(const std::wstring& s, int font = F_BODY);
void drawText(int x, int y, const std::wstring& s, uint32_t rgb, int font = F_BODY, float a = 1.f);
void drawTextC(int x, int y, int w, int h, const std::wstring& s, uint32_t rgb, int font = F_BODY);  // ortalı
std::wstring ellipsize(const std::wstring& s, int maxW, int font = F_BODY);      // sondan
std::wstring ellipsizeLeft(const std::wstring& s, int maxW, int font = F_BODY);  // baştan
void fillRect(float x, float y, float w, float h, uint32_t rgb, float a = 1.f);
void fillRound(float x, float y, float w, float h, float r, uint32_t rgb, float a = 1.f);
void strokeRound(float x, float y, float w, float h, float r, uint32_t rgb, float a = 1.f, float t = 1.f);
void drawSpinner(float cx, float cy, float r, float phase, uint32_t rgb, float t);
void drawImage(GLuint tex, float x, float y, float w, float h, float a = 1.f);
uint32_t mix(uint32_t a, uint32_t b, float t);
