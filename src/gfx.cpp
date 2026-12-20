#include "gfx.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <unordered_map>

#define GLX_FN(ret, name, args) typedef ret(APIENTRY* PFN_##name) args; static PFN_##name p##name;
typedef ptrdiff_t GLsizeiptr_;
GLX_FN(void, glGenBuffers, (GLsizei, GLuint*))
GLX_FN(void, glBindBuffer, (GLenum, GLuint))
GLX_FN(void, glBufferData, (GLenum, GLsizeiptr_, const void*, GLenum))
GLX_FN(void, glDeleteBuffers, (GLsizei, const GLuint*))
GLX_FN(void, glGenFramebuffers, (GLsizei, GLuint*))
GLX_FN(void, glBindFramebuffer, (GLenum, GLuint))
GLX_FN(void, glDeleteFramebuffers, (GLsizei, const GLuint*))
GLX_FN(GLenum, glCheckFramebufferStatus, (GLenum))
GLX_FN(void, glGenRenderbuffers, (GLsizei, GLuint*))
GLX_FN(void, glBindRenderbuffer, (GLenum, GLuint))
GLX_FN(void, glDeleteRenderbuffers, (GLsizei, const GLuint*))
GLX_FN(void, glRenderbufferStorageMultisample, (GLenum, GLsizei, GLenum, GLsizei, GLsizei))
GLX_FN(void, glFramebufferRenderbuffer, (GLenum, GLenum, GLenum, GLuint))
GLX_FN(void, glBlitFramebuffer, (GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum))
typedef BOOL(WINAPI* PFN_SWAPINT)(int);

enum {
    ARRAY_BUFFER = 0x8892, STATIC_DRAW = 0x88E4, FRAMEBUFFER = 0x8D40, READ_FB = 0x8CA8, DRAW_FB = 0x8CA9,
    RENDERBUFFER = 0x8D41, COLOR_ATT = 0x8CE0, DEPTH_ATT = 0x8D00, FB_COMPLETE = 0x8CD5, DEPTH24 = 0x81A6,
    MAX_SAMPLES_ = 0x8D57, MAX_ANISO = 0x84FF
};

static bool s_fbo = false;
static int s_maxSamples = 0;
static float s_maxAniso = 1.f;
static PFN_SWAPINT s_swap;

template <class F> static void load(F& f, const char* name, const char* ext = nullptr) {
    f = (F)(void*)wglGetProcAddress(name);
    if (!f && ext) f = (F)(void*)wglGetProcAddress(ext);
}

bool glLoadExtensions() {
    load(pglGenBuffers, "glGenBuffers", "glGenBuffersARB");
    load(pglBindBuffer, "glBindBuffer", "glBindBufferARB");
    load(pglBufferData, "glBufferData", "glBufferDataARB");
    load(pglDeleteBuffers, "glDeleteBuffers", "glDeleteBuffersARB");
    if (!pglBindBuffer || !pglBufferData || !pglDeleteBuffers) pglGenBuffers = nullptr;
    load(pglGenFramebuffers, "glGenFramebuffers");
    load(pglBindFramebuffer, "glBindFramebuffer");
    load(pglDeleteFramebuffers, "glDeleteFramebuffers");
    load(pglCheckFramebufferStatus, "glCheckFramebufferStatus");
    load(pglGenRenderbuffers, "glGenRenderbuffers");
    load(pglBindRenderbuffer, "glBindRenderbuffer");
    load(pglDeleteRenderbuffers, "glDeleteRenderbuffers");
    load(pglRenderbufferStorageMultisample, "glRenderbufferStorageMultisample");
    load(pglFramebufferRenderbuffer, "glFramebufferRenderbuffer");
    load(pglBlitFramebuffer, "glBlitFramebuffer");
    load(s_swap, "wglSwapIntervalEXT");
    s_fbo = pglGenFramebuffers && pglBindFramebuffer && pglDeleteFramebuffers && pglCheckFramebufferStatus &&
            pglGenRenderbuffers && pglBindRenderbuffer && pglDeleteRenderbuffers && pglRenderbufferStorageMultisample &&
            pglFramebufferRenderbuffer && pglBlitFramebuffer;
    if (s_fbo) glGetIntegerv(MAX_SAMPLES_, &s_maxSamples);
    const char* ext = (const char*)glGetString(GL_EXTENSIONS);
    if (ext && strstr(ext, "GL_EXT_texture_filter_anisotropic")) glGetFloatv(MAX_ANISO, &s_maxAniso);
    return pglGenBuffers != nullptr;
}
bool glHasFbo() { return s_fbo; }
int glMaxSamples() { return s_maxSamples; }
float glMaxAniso() { return s_maxAniso; }
void glSwapInterval(int n) { if (s_swap) s_swap(n); }

// ---------------------------------------------------------------- Mesh
void Mesh::upload(std::vector<Vtx>& v) {
    release();
    count = (GLsizei)v.size();
    if (!count) return;
    if (pglGenBuffers) {
        pglGenBuffers(1, &vbo);
        pglBindBuffer(ARRAY_BUFFER, vbo);
        pglBufferData(ARRAY_BUFFER, (GLsizeiptr_)(v.size() * sizeof(Vtx)), v.data(), STATIC_DRAW);
        pglBindBuffer(ARRAY_BUFFER, 0);
    } else cpu.swap(v);
}
void Mesh::release() {
    if (vbo) pglDeleteBuffers(1, &vbo);
    vbo = 0; count = 0;
    std::vector<Vtx>().swap(cpu);
}
void Mesh::draw() const {
    if (!count) return;
    const char* base = nullptr;
    if (vbo) pglBindBuffer(ARRAY_BUFFER, vbo);
    else base = (const char*)cpu.data();
    glVertexPointer(3, GL_FLOAT, sizeof(Vtx), base + offsetof(Vtx, x));
    glTexCoordPointer(2, GL_SHORT, sizeof(Vtx), base + offsetof(Vtx, u));
    glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(Vtx), base + offsetof(Vtx, rgba));
    glDrawArrays(GL_QUADS, 0, count);
    if (vbo) pglBindBuffer(ARRAY_BUFFER, 0);
}

// ---------------------------------------------------------------- SceneTarget
bool SceneTarget::ensure(int nw, int nh, int ns) {
    if (!s_fbo) return false;
    ns = std::min(ns, s_maxSamples);
    if (fbo && nw == w && nh == h && ns == asked) return true;
    release();
    w = nw; h = nh; samples = asked = ns;
    auto make = [&](GLuint& fb, GLuint& col, GLuint* dep, int smp) {
        pglGenFramebuffers(1, &fb);
        pglBindFramebuffer(FRAMEBUFFER, fb);
        pglGenRenderbuffers(1, &col);
        pglBindRenderbuffer(RENDERBUFFER, col);
        pglRenderbufferStorageMultisample(RENDERBUFFER, smp, GL_RGBA8, w, h);
        pglFramebufferRenderbuffer(FRAMEBUFFER, COLOR_ATT, RENDERBUFFER, col);
        if (dep) {
            pglGenRenderbuffers(1, dep);
            pglBindRenderbuffer(RENDERBUFFER, *dep);
            pglRenderbufferStorageMultisample(RENDERBUFFER, smp, DEPTH24, w, h);
            pglFramebufferRenderbuffer(FRAMEBUFFER, DEPTH_ATT, RENDERBUFFER, *dep);
        }
        return pglCheckFramebufferStatus(FRAMEBUFFER) == FB_COMPLETE;
    };
    bool ok = make(fbo, color, &depth, samples);
    if (ok && samples) ok = make(resolveFbo, resolveColor, nullptr, 0);
    pglBindFramebuffer(FRAMEBUFFER, 0);
    if (!ok) {
        release();
        if (ns > 0) { ok = ensure(nw, nh, ns > 2 ? ns / 2 : 0); asked = ns; return ok; }
        s_fbo = false;  // doğrudan pencereye çiz
    }
    return ok;
}
void SceneTarget::bind() const { pglBindFramebuffer(FRAMEBUFFER, fbo); }
void SceneTarget::resolve() const {
    if (resolveFbo) {
        pglBindFramebuffer(READ_FB, fbo);
        pglBindFramebuffer(DRAW_FB, resolveFbo);
        pglBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }
    pglBindFramebuffer(FRAMEBUFFER, 0);
}
void SceneTarget::blitTo(int x, int y, int dw, int dh) const {
    pglBindFramebuffer(READ_FB, resolveFbo ? resolveFbo : fbo);
    pglBindFramebuffer(DRAW_FB, 0);
    pglBlitFramebuffer(0, 0, w, h, x, y, x + dw, y + dh, GL_COLOR_BUFFER_BIT, dw == w && dh == h ? GL_NEAREST : GL_LINEAR);
    pglBindFramebuffer(FRAMEBUFFER, 0);
}
void SceneTarget::readRgb(std::vector<uint8_t>& out) const {
    out.resize((size_t)w * h * 3);
    pglBindFramebuffer(FRAMEBUFFER, resolveFbo ? resolveFbo : fbo);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, out.data());
    pglBindFramebuffer(FRAMEBUFFER, 0);
}
void SceneTarget::release() {
    if (!fbo && !resolveFbo) return;
    GLuint fb[2] = {fbo, resolveFbo}, rb[3] = {color, depth, resolveColor};
    pglDeleteFramebuffers(2, fb);
    pglDeleteRenderbuffers(3, rb);
    *this = SceneTarget();
}

// ---------------------------------------------------------------- Tema
const Theme THEMES[3] = {
    {L"Koyu", true, 0x17191E, 0x1C1F25, 0x22262D, 0x2B3039, 0x333943, 0xECEEF2, 0xA6AEBB, 0x727B89,
     0x3B82F6, 0x5C9AFF, 0xFFFFFF, 0x2FA96B, 0xF0A93B, 0xE5605E, 0x323844, 0x17191E, 0x3F4754, 0x1C1F25, 0.88f},
    {L"Açık", false, 0xF5F6F8, 0xEBEDF1, 0xFFFFFF, 0xEEF1F5, 0xD8DCE3, 0x1B1F26, 0x5A6371, 0x8A93A1,
     0x2563EB, 0x3F7BFF, 0xFFFFFF, 0x1E8E55, 0xB97708, 0xCF3F3D, 0xE3EAF2, 0xB7C2D0, 0x98A4B4, 0xFFFFFF, 0.90f},
    {L"Siyah", true, 0x000000, 0x0B0C0D, 0x131416, 0x1E2023, 0x2A2D31, 0xEDEEF0, 0x9DA3AC, 0x6A7079,
     0x4C8DFF, 0x73A6FF, 0xFFFFFF, 0x34B776, 0xF0A93B, 0xEA6A68, 0x101113, 0x000000, 0x2C3036, 0x0B0C0D, 0.88f},
};
const Theme* T = &THEMES[0];

// ---------------------------------------------------------------- Yazı atlası
float g_scale = 1.f;

namespace {
struct Glyph { float u0, v0, u1, v1; int w, h, adv; };
struct FontInfo { HFONT h; int height; int pad; };
FontInfo s_fonts[F_COUNT];
std::unordered_map<uint32_t, Glyph> s_glyphs;
GLuint s_fontTex = 0;
const int FA = 1024, CELLMAX = 160;
int s_ax = 1, s_ay = 1, s_rowH = 0;
HDC s_dc = nullptr;
uint32_t* s_bits = nullptr;
int s_viewH = 0;

const Glyph& glyph(int font, wchar_t c) {
    uint32_t key = (uint32_t)font << 16 | (uint16_t)c;
    auto it = s_glyphs.find(key);
    if (it != s_glyphs.end()) return it->second;
    const FontInfo& f = s_fonts[font];
    SelectObject(s_dc, f.h);
    SIZE sz{};
    GetTextExtentPoint32W(s_dc, &c, 1, &sz);
    int w = std::min(CELLMAX, (int)sz.cx + 2 * f.pad), h = std::min(CELLMAX, f.height);
    RECT rc{0, 0, CELLMAX, CELLMAX};
    FillRect(s_dc, &rc, (HBRUSH)GetStockObject(BLACK_BRUSH));
    TextOutW(s_dc, f.pad, 0, &c, 1);
    GdiFlush();
    if (s_ax + w + 1 > FA) { s_ax = 1; s_ay += s_rowH + 1; s_rowH = 0; }
    if (s_ay + h + 1 > FA) { s_glyphs.clear(); s_ax = s_ay = 1; s_rowH = 0; }
    std::vector<uint8_t> a((size_t)w * h);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) a[(size_t)y * w + x] = (uint8_t)(s_bits[y * CELLMAX + x] >> 8 & 255);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D(GL_TEXTURE_2D, 0, s_ax, s_ay, w, h, GL_ALPHA, GL_UNSIGNED_BYTE, a.data());
    Glyph g{(float)s_ax / FA, (float)s_ay / FA, (float)(s_ax + w) / FA, (float)(s_ay + h) / FA, w, h, (int)sz.cx};
    s_ax += w + 1;
    s_rowH = std::max(s_rowH, h);
    return s_glyphs.emplace(key, g).first->second;
}

void col(uint32_t rgb, float a) {
    glColor4ub((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255, (GLubyte)(std::max(0.f, std::min(1.f, a)) * 255));
}

// Yuvarlatılmış dikdörtgenin çevre noktaları (normalleriyle)
int outline(float x, float y, float w, float h, float r, float (*p)[4]) {
    r = std::max(0.f, std::min(r, std::min(w, h) * 0.5f));
    const int seg = r < 0.5f ? 1 : std::min(10, 3 + (int)(r * 0.5f));
    float cx[4] = {x + w - r, x + r, x + r, x + w - r}, cy[4] = {y + r, y + r, y + h - r, y + h - r};
    int n = 0;
    for (int k = 0; k < 4; k++)
        for (int i = 0; i <= seg; i++) {
            float t = (k + (float)i / seg) * 1.5707963f, c = cosf(t), s = -sinf(t);
            p[n][0] = cx[k] + c * r; p[n][1] = cy[k] + s * r; p[n][2] = c; p[n][3] = s;
            n++;
        }
    return n;
}

void ring(float (*p)[4], int n, float d0, float a0, float d1, float a1, uint32_t rgb) {
    glBegin(GL_QUAD_STRIP);
    for (int i = 0; i <= n; i++) {
        const float* q = p[i % n];
        col(rgb, a0); glVertex2f(q[0] + q[2] * d0, q[1] + q[3] * d0);
        col(rgb, a1); glVertex2f(q[0] + q[2] * d1, q[1] + q[3] * d1);
    }
    glEnd();
}
} // namespace

void uiInit(HDC dc) {
    g_scale = GetDeviceCaps(dc, LOGPIXELSY) / 96.f;
    s_dc = CreateCompatibleDC(dc);
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = CELLMAX; bi.bmiHeader.biHeight = -CELLMAX;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    SelectObject(s_dc, CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void**)&s_bits, nullptr, 0));
    SetTextColor(s_dc, RGB(255, 255, 255));
    SetBkMode(s_dc, TRANSPARENT);
    auto make = [&](int id, float size, int weight, const wchar_t* face) {
        HFONT f = CreateFontW(-px(size), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                              ANTIALIASED_QUALITY, DEFAULT_PITCH, face);
        SelectObject(s_dc, f);
        TEXTMETRICW tm;
        GetTextMetricsW(s_dc, &tm);
        s_fonts[id] = {f, tm.tmHeight, std::max(2, px(size) / 6)};
    };
    make(F_BODY, 14, FW_NORMAL, L"Segoe UI");
    make(F_BOLD, 14, FW_SEMIBOLD, L"Segoe UI");
    make(F_SMALL, 12, FW_NORMAL, L"Segoe UI");
    make(F_H1, 27, FW_SEMIBOLD, L"Segoe UI");
    make(F_H2, 17, FW_SEMIBOLD, L"Segoe UI");
    // Simge yazı tipi: Windows 11'de Fluent, Windows 10'da MDL2
    const wchar_t* icon = L"Segoe Fluent Icons";
    make(F_ICON, 16, FW_NORMAL, icon);
    wchar_t face[64] = L"";
    GetTextFaceW(s_dc, 64, face);
    if (_wcsicmp(face, icon) != 0) icon = L"Segoe MDL2 Assets";
    make(F_ICON, 16, FW_NORMAL, icon);
    make(F_ICON_S, 10, FW_NORMAL, icon);
    make(F_ICON_L, 40, FW_NORMAL, icon);
    glGenTextures(1, &s_fontTex);
    glBindTexture(GL_TEXTURE_2D, s_fontTex);
    std::vector<uint8_t> zero((size_t)FA * FA, 0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA8, FA, FA, 0, GL_ALPHA, GL_UNSIGNED_BYTE, zero.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
}

void uiBegin(int w, int h) {
    s_viewH = h;
    glViewport(0, 0, w, h);
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); glOrtho(0, w, h, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}
void uiClip(int x, int y, int w, int h) {
    glEnable(GL_SCISSOR_TEST);
    glScissor(x, s_viewH - y - h, std::max(0, w), std::max(0, h));
}
void uiNoClip() { glDisable(GL_SCISSOR_TEST); }

int fontHeight(int font) { return s_fonts[font].height; }

int textWidth(const std::wstring& s, int font) {
    glBindTexture(GL_TEXTURE_2D, s_fontTex);
    int w = 0;
    for (wchar_t c : s) w += glyph(font, c).adv;
    return w;
}

void drawText(int x, int y, const std::wstring& s, uint32_t rgb, int font, float a) {
    if (s.empty()) return;
    glBindTexture(GL_TEXTURE_2D, s_fontTex);
    for (wchar_t c : s) glyph(font, c);  // eksik karakterler glBegin dışında yüklenmeli
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    col(rgb, a);
    int pad = s_fonts[font].pad;
    glBegin(GL_QUADS);
    for (wchar_t c : s) {
        auto it = s_glyphs.find((uint32_t)font << 16 | (uint16_t)c);
        if (it == s_glyphs.end()) continue;
        const Glyph& g = it->second;
        int gx = x - pad;
        glTexCoord2f(g.u0, g.v0); glVertex2i(gx, y);
        glTexCoord2f(g.u1, g.v0); glVertex2i(gx + g.w, y);
        glTexCoord2f(g.u1, g.v1); glVertex2i(gx + g.w, y + g.h);
        glTexCoord2f(g.u0, g.v1); glVertex2i(gx, y + g.h);
        x += g.adv;
    }
    glEnd();
    glDisable(GL_TEXTURE_2D);
}

void drawTextC(int x, int y, int w, int h, const std::wstring& s, uint32_t rgb, int font) {
    drawText(x + (w - textWidth(s, font)) / 2, y + (h - fontHeight(font)) / 2, s, rgb, font);
}

std::wstring ellipsize(const std::wstring& s, int maxW, int font) {
    if (textWidth(s, font) <= maxW) return s;
    int w = textWidth(L"…", font);
    size_t n = 0;
    while (n < s.size() && (w += textWidth(s.substr(n, 1), font)) <= maxW) n++;
    return s.substr(0, n) + L"…";
}
std::wstring ellipsizeLeft(const std::wstring& s, int maxW, int font) {
    if (textWidth(s, font) <= maxW) return s;
    int w = textWidth(L"…", font);
    size_t n = s.size();
    while (n > 0 && (w += textWidth(s.substr(n - 1, 1), font)) <= maxW) n--;
    return L"…" + s.substr(n);
}

void fillRect(float x, float y, float w, float h, uint32_t rgb, float a) {
    col(rgb, a);
    glBegin(GL_QUADS);
    glVertex2f(x, y); glVertex2f(x + w, y); glVertex2f(x + w, y + h); glVertex2f(x, y + h);
    glEnd();
}

void fillRound(float x, float y, float w, float h, float r, uint32_t rgb, float a) {
    if (w <= 0 || h <= 0) return;
    float p[64][4];
    int n = outline(x, y, w, h, r, p);
    col(rgb, a);
    glBegin(GL_TRIANGLE_FAN);
    for (int i = 0; i < n; i++) glVertex2f(p[i][0] - p[i][2] * 0.5f, p[i][1] - p[i][3] * 0.5f);
    glEnd();
    ring(p, n, -0.5f, a, 0.5f, 0.f, rgb);
}

void strokeRound(float x, float y, float w, float h, float r, uint32_t rgb, float a, float t) {
    float p[64][4];
    int n = outline(x, y, w, h, r, p);
    ring(p, n, 0.5f, 0.f, -0.5f, a, rgb);
    if (t > 1.f) ring(p, n, -0.5f, a, 0.5f - t, a, rgb);
    ring(p, n, 0.5f - t, a, -0.5f - t, 0.f, rgb);
}

void drawSpinner(float cx, float cy, float r, float phase, uint32_t rgb, float t) {
    const int N = 28;
    for (int pass = 0; pass < 3; pass++) {
        float d0 = pass == 0 ? -t / 2 - 0.5f : pass == 1 ? -t / 2 + 0.5f : t / 2 - 0.5f;
        float d1 = pass == 0 ? -t / 2 + 0.5f : pass == 1 ? t / 2 - 0.5f : t / 2 + 0.5f;
        glBegin(GL_QUAD_STRIP);
        for (int i = 0; i <= N; i++) {
            float f = (float)i / N, an = phase + f * 4.4f, c = cosf(an), s = sinf(an);
            col(rgb, pass == 0 ? 0.f : f); glVertex2f(cx + c * (r + d0), cy + s * (r + d0));
            col(rgb, pass == 2 ? 0.f : f); glVertex2f(cx + c * (r + d1), cy + s * (r + d1));
        }
        glEnd();
    }
}

void drawImage(GLuint tex, float x, float y, float w, float h, float a) {
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    col(0xFFFFFF, a);
    glBegin(GL_QUADS);  // görüntüler alttan üste saklanır
    glTexCoord2f(0, 1); glVertex2f(x, y);
    glTexCoord2f(1, 1); glVertex2f(x + w, y);
    glTexCoord2f(1, 0); glVertex2f(x + w, y + h);
    glTexCoord2f(0, 0); glVertex2f(x, y + h);
    glEnd();
    glDisable(GL_TEXTURE_2D);
}

uint32_t mix(uint32_t a, uint32_t b, float t) {
    uint32_t o = 0;
    for (int s = 0; s <= 16; s += 8) {
        int x = a >> s & 255, y = b >> s & 255;
        o |= (uint32_t)(x + (y - x) * t + 0.5f) << s;
    }
    return o;
}
