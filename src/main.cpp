// YukasuBuildLooker - Minecraft şematik 3D görüntüleyici
// Win32 + OpenGL, harici bağımlılık yok.
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <commdlg.h>
#include <GL/gl.h>
#include <GL/glu.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include "blocks.hpp"
#include "model.hpp"
#include "resources.hpp"
#include "download.hpp"
#include "update.hpp"
#include "version.hpp"

#define WM_DOWNLOAD_DONE (WM_APP + 1)
#define WM_UPDATE_EVENT (WM_APP + 2)

// ---------------------------------------------------------------- GL uzantıları
#ifndef GL_ARRAY_BUFFER
#define GL_ARRAY_BUFFER 0x8892
#define GL_STATIC_DRAW 0x88E4
#endif
#define GL_MULTISAMPLE_ARB 0x809D
#define GL_BGR_EXT_ 0x80E0
typedef ptrdiff_t GLsizeiptr_;
typedef void(APIENTRY* PFNGLGENBUFFERS)(GLsizei, GLuint*);
typedef void(APIENTRY* PFNGLBINDBUFFER)(GLenum, GLuint);
typedef void(APIENTRY* PFNGLBUFFERDATA)(GLenum, GLsizeiptr_, const void*, GLenum);
typedef void(APIENTRY* PFNGLDELETEBUFFERS)(GLsizei, const GLuint*);
typedef BOOL(WINAPI* PFNWGLCHOOSEPIXELFORMATARB)(HDC, const int*, const FLOAT*, UINT, int*, UINT*);
typedef BOOL(WINAPI* PFNWGLSWAPINTERVALEXT)(int);

static PFNGLGENBUFFERS pglGenBuffers;
static PFNGLBINDBUFFER pglBindBuffer;
static PFNGLBUFFERDATA pglBufferData;
static PFNGLDELETEBUFFERS pglDeleteBuffers;

// ---------------------------------------------------------------- Durum
struct Vtx { float x, y, z, u, v; uint32_t rgba; };

struct Mesh {
    std::vector<Vtx> cpu;  // VBO yoksa
    GLuint vbo = 0;
    GLsizei count = 0;
    void upload(std::vector<Vtx>& v) {
        release();
        count = (GLsizei)v.size();
        if (pglGenBuffers && count) {
            pglGenBuffers(1, &vbo);
            pglBindBuffer(GL_ARRAY_BUFFER, vbo);
            pglBufferData(GL_ARRAY_BUFFER, (GLsizeiptr_)(v.size() * sizeof(Vtx)), v.data(), GL_STATIC_DRAW);
            pglBindBuffer(GL_ARRAY_BUFFER, 0);
            std::vector<Vtx>().swap(v);
        } else {
            cpu.swap(v);
        }
    }
    void release() {
        if (vbo && pglDeleteBuffers) pglDeleteBuffers(1, &vbo);
        vbo = 0;
        count = 0;
        std::vector<Vtx>().swap(cpu);
    }
    void draw() const {
        if (!count) return;
        if (vbo) {
            pglBindBuffer(GL_ARRAY_BUFFER, vbo);
            glVertexPointer(3, GL_FLOAT, sizeof(Vtx), (void*)0);
            glTexCoordPointer(2, GL_FLOAT, sizeof(Vtx), (void*)12);
            glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(Vtx), (void*)20);
        } else {
            glVertexPointer(3, GL_FLOAT, sizeof(Vtx), &cpu[0].x);
            glTexCoordPointer(2, GL_FLOAT, sizeof(Vtx), &cpu[0].u);
            glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(Vtx), &cpu[0].rgba);
        }
        glDrawArrays(GL_QUADS, 0, count);
        if (vbo) pglBindBuffer(GL_ARRAY_BUFFER, 0);
    }
};

struct Material { std::string name; uint64_t count; uint32_t color; };

static HWND g_hwnd;
static HDC g_hdc;
static HGLRC g_rc;
static HFONT g_fonts[3];               // 0 normal, 1 kalın, 2 başlık
static GLuint g_fontBases[3] = {0, 0, 0};
static int g_fontAscents[3] = {14, 14, 30}, g_fontHeights[3] = {16, 16, 36};
static int g_lineH = 20;
static int g_w = 1280, g_h = 800;

static Model g_model;
static bool g_hasModel = false;
static std::wstring g_path, g_fileName;
static std::vector<BlockInfo> g_info;
static std::vector<BlockModel> g_models;
static std::vector<uint8_t> g_opaque;      // tam opak küp (AO için)
static std::vector<uint8_t> g_solidFaces;  // yön bit maskesi
static std::vector<uint8_t> g_fullFaces;
static std::vector<int> g_cullGroup;
static Resources g_res;
static bool g_textures = true;
static GLuint g_atlasTex = 0;
static float g_maxAniso = 0;
static DownloadState g_dl;
static bool g_exitAfterDownload = false;
static std::vector<Material> g_materials;
static Mesh g_meshOpaque, g_meshTrans;
static int g_sliceMax = 0, g_sliceMin = 0;  // görünür katman aralığı
static bool g_singleLayer = false;

// Kamera
static float g_yaw = 0.7854f, g_pitch = 0.55f, g_dist = 30.f;
static float g_tx = 0, g_ty = 0, g_tz = 0;
static const float FOV = 50.f;

static bool g_showGrid = true, g_showHelp = true, g_showMaterials = false, g_darkBg = true;
static int g_matScroll = 0;
static bool g_dragL = false, g_dragR = false;
static int g_lastMx = 0, g_lastMy = 0;
static bool g_dirty = true;
static std::wstring g_toast;
static ULONGLONG g_toastUntil = 0;
static double g_lastMeshMs = 0, g_lastCpuMs = 0;
static bool g_fullscreen = false;
static WINDOWPLACEMENT g_prevPlacement = {sizeof(WINDOWPLACEMENT)};

// FPS modu
static bool g_fps = false;
static float g_ex = 0, g_ey = 0, g_ez = 0;  // göz konumu
static float g_mouseSens = 1.0f, g_fpsSpeed = 10.f;
static long g_rawDx = 0, g_rawDy = 0;

// Menü
enum MenuPage { PAGE_MAIN, PAGE_SETTINGS };
static bool g_menu = true;
static int g_menuPage = PAGE_MAIN;
static int g_mouseX = -1, g_mouseY = -1;
struct UiButton { int x, y, w, h, id; };
static std::vector<UiButton> g_buttons;
static std::vector<std::wstring> g_recent;
enum ButtonId {
    B_OPEN = 1, B_RESUME, B_SETTINGS, B_UPDATE, B_QUIT, B_BACK, B_RECENT_CLEAR, B_UPD_BANNER,
    B_SET_TEX, B_SET_BG, B_SET_GRID, B_SET_HELP, B_SET_AUTOUPD, B_SENS_MINUS, B_SENS_PLUS, B_SPEED_MINUS,
    B_SPEED_PLUS, B_SET_JAR, B_SET_DOWNLOAD, B_RECENT0 = 100
};

// Güncelleme
static UpdateState g_upd;
static bool g_autoUpdate = true;
static bool g_updFromDownload = false;
static bool g_updateNow = false;  // --update-now: yeni sürüm varsa sormadan kur

// ---------------------------------------------------------------- Yardımcılar
static std::wstring widen(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}

static std::wstring fmtNum(uint64_t v) {
    std::wstring s = std::to_wstring(v);
    for (int i = (int)s.size() - 3; i > 0; i -= 3) s.insert((size_t)i, L".");
    return s;
}

static void toast(const std::wstring& t) {
    g_toast = t;
    g_toastUntil = GetTickCount64() + 3500;
    SetTimer(g_hwnd, 1, 3600, nullptr);
    g_dirty = true;
}

static inline uint32_t packColor(uint32_t rgb, float k, uint8_t a) {
    int r = (int)(((rgb >> 16) & 255) * k);
    int g = (int)(((rgb >> 8) & 255) * k);
    int b = (int)((rgb & 255) * k);
    r = r > 255 ? 255 : r; g = g > 255 ? 255 : g; b = b > 255 ? 255 : b;
    return (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16) | ((uint32_t)a << 24);
}

static inline uint32_t hash3(int x, int y, int z) {
    uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u;
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
    return h;
}

// ---------------------------------------------------------------- Mesh üretimi
static const float FACE_LIGHT[6] = {0.62f, 0.62f, 1.0f, 0.50f, 0.80f, 0.80f};  // +x -x +y -y +z -z
static const float AO_LEVEL[4] = {0.52f, 0.68f, 0.84f, 1.0f};

static inline bool solidAt(int x, int y, int z) {
    if (x < 0 || y < g_sliceMin || z < 0 || x >= g_model.sx || y > g_sliceMax || z >= g_model.sz) return false;
    return g_opaque[g_model.at(x, y, z)] != 0;
}

static inline uint16_t idAt(int x, int y, int z) {
    if (x < 0 || y < g_sliceMin || z < 0 || x >= g_model.sx || y > g_sliceMax || z >= g_model.sz) return 0;
    return g_model.at(x, y, z);
}

// yüz f: 0:+x 1:-x 2:+y 3:-y 4:+z 5:-z
static const int FDIR[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};

static void emitModel(std::vector<Vtx>& out, int x, int y, int z, uint16_t id, float noise) {
    const BlockModel& bm = g_models[id];
    for (const MQuad& q : bm.quads) {
        if (q.cull >= 0) {
            uint16_t nid = idAt(x + FDIR[q.cull][0], y + FDIR[q.cull][1], z + FDIR[q.cull][2]);
            if (nid) {
                int opp = q.cull ^ 1;
                if (g_solidFaces[nid] & (1 << opp)) continue;
                if (bm.groupCull && g_cullGroup[nid] == g_cullGroup[id] && (g_fullFaces[nid] & (1 << opp))) continue;
            }
        }
        float light = q.shade * noise;
        Vtx v[4];
        int aov[4] = {3, 3, 3, 3};
        bool doAO = q.ao && q.aoDir >= 0 && !bm.translucent;
        int a = 0, u = 0, w = 0, bx = x, by = y, bz = z;
        if (doAO) {
            a = q.aoDir >> 1; u = (a + 1) % 3; w = (a + 2) % 3;
            if (q.onBoundary) { bx += FDIR[q.aoDir][0]; by += FDIR[q.aoDir][1]; bz += FDIR[q.aoDir][2]; }
        }
        for (int c = 0; c < 4; c++) {
            int lvl = 3;
            if (doAO) {
                int su = q.p[c][u] > 0.99f ? 1 : q.p[c][u] < 0.01f ? -1 : 0;
                int sv = q.p[c][w] > 0.99f ? 1 : q.p[c][w] < 0.01f ? -1 : 0;
                int d1[3] = {0, 0, 0}, d2[3] = {0, 0, 0};
                d1[u] = su; d2[w] = sv;
                bool s1 = su && solidAt(bx + d1[0], by + d1[1], bz + d1[2]);
                bool s2 = sv && solidAt(bx + d2[0], by + d2[1], bz + d2[2]);
                bool cr = su && sv && solidAt(bx + d1[0] + d2[0], by + d1[1] + d2[1], bz + d1[2] + d2[2]);
                lvl = (s1 && s2) ? 0 : 3 - (int)s1 - (int)s2 - (int)cr;
            }
            aov[c] = lvl;
            v[c].x = x + q.p[c][0]; v[c].y = y + q.p[c][1]; v[c].z = z + q.p[c][2];
            v[c].u = q.uv[c][0]; v[c].v = q.uv[c][1];
            v[c].rgba = packColor(q.color, light * AO_LEVEL[lvl], q.alpha);
        }
        if (aov[0] + aov[2] < aov[1] + aov[3]) {
            out.push_back(v[1]); out.push_back(v[2]); out.push_back(v[3]); out.push_back(v[0]);
        } else {
            out.push_back(v[0]); out.push_back(v[1]); out.push_back(v[2]); out.push_back(v[3]);
        }
    }
}

static void rebuildMesh() {
    auto t0 = std::chrono::steady_clock::now();
    std::vector<Vtx> op, tr;
    if (g_hasModel) {
        op.reserve(std::min<size_t>((size_t)g_model.blockCount * 8 + 1024, 32u << 20));
        const Model& m = g_model;
        bool tex = g_textures && g_res.isOpen();
        int y0 = g_singleLayer ? g_sliceMax : g_sliceMin;
        for (int y = y0; y <= g_sliceMax; y++)
            for (int z = 0; z < m.sz; z++) {
                const uint16_t* row = &m.cells[m.idx(0, y, z)];
                for (int x = 0; x < m.sx; x++) {
                    uint16_t id = row[x];
                    if (!id || g_models[id].quads.empty()) continue;
                    float noise = tex && g_models[id].fromJar ? 1.0f : 0.95f + (hash3(x, y, z) & 255) / 255.f * 0.08f;
                    emitModel(g_models[id].translucent ? tr : op, x, y, z, id, noise);
                }
            }
    }
    auto t1 = std::chrono::steady_clock::now();
    g_meshOpaque.upload(op);
    g_meshTrans.upload(tr);
    g_lastMeshMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    g_lastCpuMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    g_dirty = true;
}

static void applySlice() {
    if (!g_hasModel) return;
    g_sliceMax = std::max(0, std::min(g_model.sy - 1, g_sliceMax));
    g_sliceMin = g_singleLayer ? g_sliceMax : 0;
    rebuildMesh();
}

// ---------------------------------------------------------------- Kamera
static void fitCamera() {
    if (!g_hasModel) { g_tx = g_ty = g_tz = 0; g_dist = 30; return; }
    g_tx = g_model.sx * 0.5f;
    g_ty = g_model.sy * 0.4f;
    g_tz = g_model.sz * 0.5f;
    float r = 0.5f * sqrtf((float)g_model.sx * g_model.sx + (float)g_model.sy * g_model.sy + (float)g_model.sz * g_model.sz);
    g_dist = std::max(6.f, r / tanf(FOV * 0.5f * 3.14159265f / 180.f) * 1.05f);
    g_yaw = 0.7854f;
    g_pitch = 0.55f;
    g_dirty = true;
}

static void cameraVectors(float eye[3], float right[3], float up[3], float fwd[3]) {
    float cp = cosf(g_pitch), sp = sinf(g_pitch);
    // Yörünge ve FPS aynı yaw/pitch'i kullanır: bakış yönü = -(cp*sin yaw, sp, cp*cos yaw)
    fwd[0] = -cp * sinf(g_yaw); fwd[1] = -sp; fwd[2] = -cp * cosf(g_yaw);
    if (g_fps) {
        eye[0] = g_ex; eye[1] = g_ey; eye[2] = g_ez;
    } else {
        eye[0] = g_tx - g_dist * fwd[0];
        eye[1] = g_ty - g_dist * fwd[1];
        eye[2] = g_tz - g_dist * fwd[2];
    }
    right[0] = -fwd[2]; right[1] = 0; right[2] = fwd[0];
    float l = sqrtf(right[0] * right[0] + right[2] * right[2]);
    if (l < 1e-6f) { right[0] = 1; right[2] = 0; l = 1; }
    right[0] /= l; right[2] /= l;
    up[0] = right[1] * fwd[2] - right[2] * fwd[1];
    up[1] = right[2] * fwd[0] - right[0] * fwd[2];
    up[2] = right[0] * fwd[1] - right[1] * fwd[0];
}

// ---------------------------------------------------------------- Metin
static void buildFonts() {
    int dpi = GetDeviceCaps(g_hdc, LOGPIXELSY);
    int sizes[3] = {10, 10, 24}, weights[3] = {FW_NORMAL, FW_BOLD, FW_BOLD};
    for (int i = 0; i < 3; i++) {
        g_fonts[i] = CreateFontW(-MulDiv(sizes[i], dpi, 72), 0, 0, 0, weights[i], 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS,
                                 CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
        g_fontBases[i] = glGenLists(0x180);
        SelectObject(g_hdc, g_fonts[i]);
        wglUseFontBitmapsW(g_hdc, 0, 0x180, g_fontBases[i]);
        TEXTMETRICW tm;
        GetTextMetricsW(g_hdc, &tm);
        g_fontAscents[i] = tm.tmAscent;
        g_fontHeights[i] = tm.tmHeight;
    }
    SelectObject(g_hdc, g_fonts[0]);
    g_lineH = g_fontHeights[0] + MulDiv(4, dpi, 96);
}

static int textWidth(const std::wstring& s, int font = 0) {
    SelectObject(g_hdc, g_fonts[font]);
    SIZE sz{};
    GetTextExtentPoint32W(g_hdc, s.c_str(), (int)s.size(), &sz);
    SelectObject(g_hdc, g_fonts[0]);
    return sz.cx;
}

static void drawText(int x, int y, const std::wstring& s, uint32_t rgb = 0xFFFFFF, int font = 0) {
    if (s.empty() || y + g_fontHeights[font] < 0 || y > g_h) return;
    std::vector<unsigned short> codes(s.size());
    for (size_t i = 0; i < s.size(); i++) codes[i] = s[i] < 0x180 ? (unsigned short)s[i] : (unsigned short)'?';
    glColor3ub((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255);
    glRasterPos2i(std::max(0, x), y + g_fontAscents[font]);
    glListBase(g_fontBases[font]);
    glCallLists((GLsizei)codes.size(), GL_UNSIGNED_SHORT, codes.data());
}

// Metni soldan kısaltır: "...\klasör\alt"
static std::wstring ellipsizeLeft(const std::wstring& s, int maxW, int font = 0) {
    if (textWidth(s, font) <= maxW) return s;
    for (size_t cut = 1; cut < s.size(); cut++) {
        std::wstring t = L"..." + s.substr(cut);
        if (textWidth(t, font) <= maxW) return t;
    }
    return L"...";
}

static void fillRect(int x, int y, int w, int h, uint32_t rgb, float a) {
    glColor4ub((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255, (GLubyte)(a * 255));
    glBegin(GL_QUADS);
    glVertex2i(x, y); glVertex2i(x + w, y); glVertex2i(x + w, y + h); glVertex2i(x, y + h);
    glEnd();
}

// ---------------------------------------------------------------- Çizim
static void drawGridAndBounds() {
    if (!g_hasModel) return;
    const Model& m = g_model;
    glLineWidth(1.0f);
    glBegin(GL_LINES);
    // Zemin ızgarası
    int pad = 0;
    uint32_t gc = g_darkBg ? 0x3A4250 : 0xB8BEC8;
    glColor4ub((gc >> 16) & 255, (gc >> 8) & 255, gc & 255, 160);
    int step = std::max(1, std::max(m.sx, m.sz) / 128);
    for (int x = -pad; x <= m.sx + pad; x += step) { glVertex3f((float)x, 0.f, (float)-pad); glVertex3f((float)x, 0.f, (float)(m.sz + pad)); }
    for (int z = -pad; z <= m.sz + pad; z += step) { glVertex3f((float)-pad, 0.f, (float)z); glVertex3f((float)(m.sx + pad), 0.f, (float)z); }
    // Sınır kutusu
    glColor4ub(255, 190, 60, 200);
    float X = (float)m.sx, Y = (float)m.sy, Z = (float)m.sz;
    float e[12][6] = {{0, 0, 0, X, 0, 0}, {0, 0, Z, X, 0, Z}, {0, Y, 0, X, Y, 0}, {0, Y, Z, X, Y, Z},
                      {0, 0, 0, 0, Y, 0}, {X, 0, 0, X, Y, 0}, {0, 0, Z, 0, Y, Z}, {X, 0, Z, X, Y, Z},
                      {0, 0, 0, 0, 0, Z}, {X, 0, 0, X, 0, Z}, {0, Y, 0, 0, Y, Z}, {X, Y, 0, X, Y, Z}};
    for (auto& l : e) { glVertex3f(l[0], l[1], l[2]); glVertex3f(l[3], l[4], l[5]); }
    // Kesit düzlemi
    if (g_sliceMax < m.sy - 1 || g_singleLayer) {
        float yy = (float)g_sliceMax + 1.f;
        glColor4ub(90, 200, 255, 220);
        glVertex3f(0, yy, 0); glVertex3f(X, yy, 0);
        glVertex3f(X, yy, 0); glVertex3f(X, yy, Z);
        glVertex3f(X, yy, Z); glVertex3f(0, yy, Z);
        glVertex3f(0, yy, Z); glVertex3f(0, yy, 0);
    }
    glEnd();
    // Eksen okları (X kırmızı, Z mavi)
    glLineWidth(3.0f);
    glBegin(GL_LINES);
    float al = std::max(3.f, std::min(X, Z) * 0.25f);
    glColor3ub(230, 70, 70); glVertex3f(0, 0.01f, 0); glVertex3f(al, 0.01f, 0);
    glColor3ub(70, 120, 240); glVertex3f(0, 0.01f, 0); glVertex3f(0, 0.01f, al);
    glColor3ub(80, 210, 90); glVertex3f(0, 0, 0); glVertex3f(0, al, 0);
    glEnd();
    glLineWidth(1.0f);
}

static void drawBackground() {
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); glOrtho(0, 1, 0, 1, -1, 1);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glBegin(GL_QUADS);
    if (g_darkBg) { glColor3ub(18, 22, 30); glVertex2f(0, 0); glVertex2f(1, 0); glColor3ub(44, 54, 72); glVertex2f(1, 1); glVertex2f(0, 1); }
    else { glColor3ub(196, 206, 220); glVertex2f(0, 0); glVertex2f(1, 0); glColor3ub(150, 190, 235); glVertex2f(1, 1); glVertex2f(0, 1); }
    glEnd();
}

// ---------------------------------------------------------------- Arayüz (menü)
static void strokeRect(int x, int y, int w, int h, uint32_t rgb, float a) {
    glColor4ub((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255, (GLubyte)(a * 255));
    glBegin(GL_LINE_LOOP);
    glVertex2f(x + 0.5f, y + 0.5f); glVertex2f(x + w - 0.5f, y + 0.5f);
    glVertex2f(x + w - 0.5f, y + h - 0.5f); glVertex2f(x + 0.5f, y + h - 0.5f);
    glEnd();
}

static bool isHot(int x, int y, int w, int h) {
    return g_mouseX >= x && g_mouseX < x + w && g_mouseY >= y && g_mouseY < y + h;
}

enum BtnStyle { BS_NORMAL, BS_PRIMARY, BS_ACCENT, BS_GHOST };

static void uiButton(int id, int x, int y, int w, int h, const std::wstring& label, int style = BS_NORMAL, bool center = true) {
    bool hot = isHot(x, y, w, h);
    uint32_t bg = 0x2A3446, border = 0x4A5870, fg = 0xF0F0F0;
    if (style == BS_PRIMARY) { bg = 0x2F6FD6; border = 0x5A93F0; }
    else if (style == BS_ACCENT) { bg = 0x1E8A4A; border = 0x3FC07A; }
    else if (style == BS_GHOST) { bg = 0x1A2130; border = 0x2E384A; fg = 0xC8D0DC; }
    if (hot) {
        bg = ((std::min(255u, ((bg >> 16) & 255) + 28)) << 16) | ((std::min(255u, ((bg >> 8) & 255) + 28)) << 8) |
             std::min(255u, (bg & 255) + 28);
        border = 0xFFC34A;
    }
    fillRect(x, y, w, h, bg, 0.95f);
    strokeRect(x, y, w, h, border, 1.0f);
    int tw = textWidth(label, 1);
    drawText(center ? x + (w - tw) / 2 : x + g_lineH / 2, y + (h - g_fontHeights[1]) / 2, label, fg, 1);
    g_buttons.push_back({x, y, w, h, id});
}

static std::wstring fileNameOf(const std::wstring& p) {
    size_t sl = p.find_last_of(L"\\/");
    return sl == std::wstring::npos ? p : p.substr(sl + 1);
}
static std::wstring dirOf(const std::wstring& p) {
    size_t sl = p.find_last_of(L"\\/");
    return sl == std::wstring::npos ? L"" : p.substr(0, sl);
}

static std::wstring updateButtonLabel() {
    std::string latest;
    { std::lock_guard<std::mutex> lk(g_upd.mtx); latest = g_upd.latest; }
    switch (g_upd.phase.load()) {
    case UpdateState::CHECKING: return L"Denetleniyor...";
    case UpdateState::UPTODATE: return L"Program güncel (v" APP_VERSION_W L")";
    case UpdateState::AVAILABLE: return L"Güncelle: v" + widen(latest);
    case UpdateState::DOWNLOADING: {
        wchar_t b[96];
        double got = g_upd.got / 1048576.0, tot = g_upd.total / 1048576.0;
        if (tot > 0) swprintf(b, 96, L"İndiriliyor %.1f / %.1f MB", got, tot);
        else swprintf(b, 96, L"İndiriliyor...");
        return b;
    }
    case UpdateState::READY: return L"Yeniden başlatılıyor...";
    case UpdateState::FAILED: return g_updFromDownload ? L"Güncelleme başarısız - tekrar dene" : L"Denetlenemedi - tekrar dene";
    default: return L"Güncellemeleri denetle";
    }
}

static void drawMenu() {
    int L = g_lineH;
    int bh = L * 2;                 // buton yüksekliği
    int gap = L / 2;
    // Arka plan karartma
    fillRect(0, 0, g_w, g_h, 0x0B0F16, g_hasModel ? 0.72f : 0.35f);

    int leftW = std::max(L * 14, textWidth(L"Güncelleme başarısız - tekrar dene", 1) + L * 2);
    int rightW = std::max(L * 22, std::min(g_w - leftW - L * 6, L * 34));
    int totalW = leftW + L * 2 + rightW;
    int panelH = std::min(g_h - L, L * 27);
    int px = std::max(L, (g_w - totalW) / 2 - L), py = std::max(L, (g_h - panelH) / 2);
    fillRect(px, py, totalW + L * 2, panelH, 0x121826, 0.92f);
    strokeRect(px, py, totalW + L * 2, panelH, 0x2E384A, 1.0f);

    int x = px + L, y = py + L;
    drawText(x, y, L"YukasuBuildLooker", 0xFFC34A, 2);
    int tw = textWidth(L"YukasuBuildLooker", 2);
    drawText(x + tw + L / 2, y + g_fontHeights[2] - g_fontHeights[0] - 4, L"v" APP_VERSION_W, 0x8890A0);
    drawText(x, y + g_fontHeights[2], L"Minecraft şematik 3D görüntüleyici", 0x9AA4B4);
    int top = y + g_fontHeights[2] + L * 3;

    if (g_menuPage == PAGE_MAIN) {
        int by = top;
        uiButton(B_OPEN, x, by, leftW, bh, L"Şematik Aç", BS_PRIMARY); by += bh + gap;
        if (g_hasModel) { uiButton(B_RESUME, x, by, leftW, bh, L"Görüntülemeye Dön"); by += bh + gap; }
        uiButton(B_SETTINGS, x, by, leftW, bh, L"Ayarlar"); by += bh + gap;
        int ph = g_upd.phase;
        uiButton(B_UPDATE, x, by, leftW, bh, updateButtonLabel(), ph == UpdateState::AVAILABLE ? BS_ACCENT : BS_NORMAL);
        by += bh + gap;
        if (ph == UpdateState::AVAILABLE) {
            drawText(x, by - gap / 2, L"Tek tıkla indirip yeniden başlatır", 0x7FD89F);
            by += L;
        }
        uiButton(B_QUIT, x, by, leftW, bh, L"Çıkış", BS_GHOST);

        // Son açılanlar
        int rx = x + leftW + L * 2;
        drawText(rx, top - L - 2, L"Son açılanlar", 0xE8E8E8, 1);
        int rowH = L * 2 + L / 3;
        int maxRows = std::max(1, (py + panelH - L * 3 - top) / (rowH + 4));
        if (g_recent.empty()) {
            fillRect(rx, top, rightW, rowH * 2, 0x1A2130, 0.9f);
            drawText(rx + L / 2, top + L / 2, L"Henüz açılmış şematik yok.", 0x9AA4B4);
            drawText(rx + L / 2, top + L / 2 + L, L"Şematik Aç'a bas ya da dosyayı pencereye sürükle.", 0x9AA4B4);
        } else {
            for (int i = 0; i < (int)g_recent.size() && i < maxRows; i++) {
                const std::wstring& p = g_recent[(size_t)i];
                int ry = top + i * (rowH + 4);
                bool exists = GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES;
                bool hot = isHot(rx, ry, rightW, rowH);
                fillRect(rx, ry, rightW, rowH, hot ? 0x2A3446 : 0x1A2130, 0.95f);
                if (hot) strokeRect(rx, ry, rightW, rowH, 0xFFC34A, 1.0f);
                std::wstring num = std::to_wstring(i + 1);
                drawText(rx + L / 2, ry + (rowH - g_fontHeights[1]) / 2, num, 0x6A7488, 1);
                int tx = rx + L * 3 / 2 + textWidth(L"10", 1) / 2;
                drawText(tx, ry + 3, ellipsizeLeft(fileNameOf(p), rightW - (tx - rx) - L, 1), exists ? 0xFFFFFF : 0x80808A, 1);
                std::wstring sub = exists ? dirOf(p) : L"(dosya bulunamadı) " + dirOf(p);
                drawText(tx, ry + 3 + L, ellipsizeLeft(sub, rightW - (tx - rx) - L), exists ? 0x8C96A8 : 0xB86A6A);
                g_buttons.push_back({rx, ry, rightW, rowH, B_RECENT0 + i});
            }
            int cy = top + std::min((int)g_recent.size(), maxRows) * (rowH + 4) + 4;
            std::wstring cl = L"Listeyi temizle";
            int cw = textWidth(cl) + L;
            bool hot = isHot(rx + rightW - cw, cy, cw, L + 4);
            drawText(rx + rightW - cw + L / 2, cy + 2, cl, hot ? 0xFFC34A : 0x7A8496);
            g_buttons.push_back({rx + rightW - cw, cy, cw, L + 4, B_RECENT_CLEAR});
        }
        drawText(x, py + panelH - L * 3 / 2, L"İpucu: dosyayı pencereye sürükleyip bırakabilirsin.  Desteklenen: .schem  .litematic  .bp (Axiom)  .schematic  .nbt",
                 0x6A7488);
    } else {
        // Ayarlar
        drawText(x, top - L - 2, L"Ayarlar", 0xE8E8E8, 1);
        int rowH = L * 17 / 10, y2 = top;
        int labelW = L * 16, valW = L * 12;
        auto onOff = [](bool b) { return std::wstring(b ? L"Açık" : L"Kapalı"); };
        auto row = [&](const std::wstring& label, int id, const std::wstring& val) {
            drawText(x, y2 + (rowH - g_fontHeights[0]) / 2, label, 0xD8DEE8);
            uiButton(id, x + labelW, y2, valW, rowH - 6, val);
            y2 += rowH + 2;
        };
        auto stepper = [&](const std::wstring& label, int idMinus, int idPlus, const std::wstring& val) {
            drawText(x, y2 + (rowH - g_fontHeights[0]) / 2, label, 0xD8DEE8);
            int sw = rowH - 6;
            uiButton(idMinus, x + labelW, y2, sw, rowH - 6, L"-");
            int vw = valW - 2 * sw - 8;
            int vtw = textWidth(val, 1);
            fillRect(x + labelW + sw + 4, y2, vw, rowH - 6, 0x1A2130, 0.95f);
            drawText(x + labelW + sw + 4 + (vw - vtw) / 2, y2 + (rowH - 6 - g_fontHeights[1]) / 2, val, 0xFFFFFF, 1);
            uiButton(idPlus, x + labelW + valW - sw, y2, sw, rowH - 6, L"+");
            y2 += rowH + 2;
        };
        row(L"Dokular", B_SET_TEX, onOff(g_textures));
        row(L"Arka plan", B_SET_BG, g_darkBg ? L"Koyu" : L"Açık");
        row(L"Zemin ızgarası", B_SET_GRID, onOff(g_showGrid));
        row(L"Yardım metni", B_SET_HELP, onOff(g_showHelp));
        wchar_t b[32];
        swprintf(b, 32, L"%.1f", g_mouseSens);
        stepper(L"FPS fare hassasiyeti", B_SENS_MINUS, B_SENS_PLUS, b);
        swprintf(b, 32, L"%.0f blok/sn", g_fpsSpeed);
        stepper(L"FPS hareket hızı", B_SPEED_MINUS, B_SPEED_PLUS, b);
        row(L"Açılışta güncelleme denetle", B_SET_AUTOUPD, onOff(g_autoUpdate));
        // Doku kaynağı
        std::wstring src;
        if (g_dl.phase == DownloadState::RUNNING) src = L"İndiriliyor...";
        else if (g_res.isOpen()) src = L"Minecraft " + widen(g_res.versionName());
        else src = L"Yok (renkli mod)";
        drawText(x, y2 + (rowH - g_fontHeights[0]) / 2, L"Doku kaynağı: " + src, 0xD8DEE8);
        y2 += rowH;
        int hw = (labelW + valW - L / 2) / 2;
        uiButton(B_SET_JAR, x, y2, hw, rowH - 6, L"Minecraft .jar seç...");
        uiButton(B_SET_DOWNLOAD, x + hw + L / 2, y2, hw, rowH - 6, L"Mojang'dan indir");
        y2 += rowH + L / 2;
        uiButton(B_BACK, x, y2, L * 10, bh, L"< Geri", BS_GHOST);

        // Sağ tarafta kısayol özeti
        int rx = x + labelW + valW + L * 2;
        if (rx + L * 14 < px + totalW + L) {
            static const wchar_t* keys[] = {
                L"Kısayollar", L"", L"V  -  FPS modu (fare + WASD)", L"Esc  -  menü / FPS'ten çık", L"Ctrl+O  -  dosya aç",
                L"T  -  doku aç/kapa", L"M  -  malzeme listesi", L"L  -  tek katman", L"PgUp/PgDn  -  katman",
                L"F  -  kamerayı sığdır", L"F2  -  ekran görüntüsü", L"F11  -  tam ekran"};
            for (int i = 0; i < 12; i++) drawText(rx, top - L - 2 + i * L, keys[i], i == 0 ? 0xE8E8E8 : 0x9AA4B4, i == 0 ? 1 : 0);
        }
    }
}

static void drawToast() {
    if (!g_toast.empty() && GetTickCount64() < g_toastUntil) {
        int L = g_lineH;
        int tw = textWidth(g_toast, 1);
        int tx = (g_w - tw) / 2;
        fillRect(tx - 14, 14, tw + 28, L + 12, 0x1E7A3C, 0.9f);
        drawText(tx, 20, g_toast, 0xFFFFFF, 1);
    }
}

static void drawOverlay() {
    glMatrixMode(GL_PROJECTION); glLoadIdentity(); glOrtho(0, g_w, g_h, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    int pad = 10, L = g_lineH;
    g_buttons.clear();

    if (g_menu) {
        drawMenu();
        drawToast();
        glDisable(GL_BLEND);
        return;
    }

    if (g_fps) {
        // Nişangah
        int cx = g_w / 2, cy = g_h / 2, s = 8;
        glLineWidth(2.0f);
        glColor4ub(255, 255, 255, 200);
        glBegin(GL_LINES);
        glVertex2i(cx - s, cy); glVertex2i(cx + s + 1, cy);
        glVertex2i(cx, cy - s); glVertex2i(cx, cy + s + 1);
        glEnd();
        glLineWidth(1.0f);
    }

    // Güncelleme bildirimi (sağ üst, tıklanabilir)
    int uph = g_upd.phase;
    if (!g_fps && (uph == UpdateState::AVAILABLE || uph == UpdateState::DOWNLOADING || uph == UpdateState::READY)) {
        std::wstring lbl = uph == UpdateState::AVAILABLE ? L"Yeni sürüm hazır - " + updateButtonLabel() : updateButtonLabel();
        int bw = textWidth(lbl, 1) + L * 2;
        int bx = g_showMaterials ? (g_w - bw) / 2 : g_w - bw - pad;
        uiButton(B_UPD_BANNER, bx, pad, bw, L + 12, lbl, BS_ACCENT);
    }

    if (!g_hasModel) {
        std::vector<std::wstring> lines = {
            L"YukasuBuildLooker",
            L"Bir şematik dosyasını pencereye sürükleyip bırak",
            L"veya Ctrl+O ile aç",
            L"",
            L"Desteklenen: .schem  .litematic  .bp (Axiom)  .schematic  .nbt"};
        int bw = 0;
        for (auto& s : lines) bw = std::max(bw, textWidth(s, true));
        int bh = (int)lines.size() * L + 2 * pad;
        int bx = (g_w - bw) / 2 - 20, by = (g_h - bh) / 2;
        fillRect(bx, by, bw + 40, bh + 10, 0x000000, 0.45f);
        for (size_t i = 0; i < lines.size(); i++) {
            int tw = textWidth(lines[i], i == 0);
            drawText((g_w - tw) / 2, by + pad + (int)i * L, lines[i], i == 0 ? 0xFFC34A : 0xE8E8E8, i == 0);
        }
    } else {
        std::vector<std::pair<std::wstring, uint32_t>> info;
        info.push_back({g_fileName, 0xFFC34A});
        info.push_back({widen(g_model.format), 0xBFD7FF});
        if (!g_model.name.empty()) info.push_back({L"Ad: " + widen(g_model.name), 0xE8E8E8});
        if (!g_model.author.empty()) info.push_back({L"Yapan: " + widen(g_model.author), 0xE8E8E8});
        info.push_back({L"Boyut: " + std::to_wstring(g_model.sx) + L" x " + std::to_wstring(g_model.sy) + L" x " +
                            std::to_wstring(g_model.sz) + L"  (G x Y x U)", 0xE8E8E8});
        info.push_back({L"Blok sayısı: " + fmtNum(g_model.blockCount) + L"   Çeşit: " + std::to_wstring(g_materials.size()), 0xE8E8E8});
        std::wstring layer;
        if (g_singleLayer) layer = L"Katman: sadece Y=" + std::to_wstring(g_sliceMax) + L" / " + std::to_wstring(g_model.sy - 1);
        else if (g_sliceMax < g_model.sy - 1) layer = L"Katman: 0 - " + std::to_wstring(g_sliceMax) + L" / " + std::to_wstring(g_model.sy - 1);
        else layer = L"Katman: tümü";
        info.push_back({layer, g_sliceMax < g_model.sy - 1 || g_singleLayer ? 0x7FD8FF : 0xE8E8E8});
        if (g_dl.phase == DownloadState::RUNNING) {
            double got = g_dl.got / 1048576.0, tot = g_dl.total / 1048576.0;
            wchar_t b[128];
            if (tot > 0) swprintf(b, 128, L"Doku: indiriliyor %.1f / %.1f MB", got, tot);
            else swprintf(b, 128, L"Doku: indirme başlıyor...");
            info.push_back({b, 0x7FD8FF});
        } else if (!g_res.isOpen()) info.push_back({L"Doku: yok (T ile indir)", 0xFF9A7A});
        else if (!g_textures) info.push_back({L"Doku: kapalı (T)", 0x9AA4B4});
        else info.push_back({L"Doku: Minecraft " + widen(g_res.versionName()), 0x9FE29F});
        uint64_t faces = ((uint64_t)g_meshOpaque.count + g_meshTrans.count) / 4;
        info.push_back({L"Yüz: " + fmtNum(faces) + L"   Mesh: " + std::to_wstring((int)g_lastMeshMs) + L" ms (cpu " +
                            std::to_wstring((int)g_lastCpuMs) + L")", 0x9AA4B4});
        int bw = 0;
        for (auto& s : info) bw = std::max(bw, textWidth(s.first, true));
        fillRect(pad, pad, bw + 2 * pad, (int)info.size() * L + pad, 0x000000, 0.45f);
        for (size_t i = 0; i < info.size(); i++) drawText(2 * pad, pad + pad / 2 + (int)i * L, info[i].first, info[i].second, i == 0);
    }

    if (g_fps) {
        wchar_t b[200];
        swprintf(b, 200, L"FPS modu   Fare: bak   WASD: yürü   Space/Shift: yukarı/aşağı   Ctrl: hızlı   Tekerlek: hız (%.0f)   V/Esc: çık",
                 g_fpsSpeed);
        int bw = textWidth(b) + 2 * pad;
        fillRect((g_w - bw) / 2, g_h - L - 2 * pad, bw, L + pad, 0x000000, 0.45f);
        drawText((g_w - bw) / 2 + pad, g_h - L - pad - pad / 2 + 2, b, 0xD0D6E0);
    } else if (g_showHelp) {
        std::vector<std::wstring> help = {
            L"Sol tık sürükle: döndür    Sağ/orta tık sürükle: kaydır    Tekerlek: yakınlaş",
            L"WASD: hareket   Space/Shift: yukarı/aşağı   Ctrl: hızlı   V: FPS modu (fare ile bak)",
            L"PgUp/PgDn veya Yukarı/Aşağı ok: katman   L: tek katman   Home: tüm katmanlar",
            L"F: kamerayı sığdır   G: ızgara   M: malzeme listesi   B: arka plan   T: doku aç/kapa   Ctrl+J: jar seç",
            L"Esc: menü   Ctrl+O: dosya aç   F2: ekran görüntüsü   F11: tam ekran   H: yardımı gizle"};
        int bw = 0;
        for (auto& s : help) bw = std::max(bw, textWidth(s));
        int bh = (int)help.size() * L + pad;
        int by = g_h - bh - pad;
        fillRect(pad, by, bw + 2 * pad, bh, 0x000000, 0.45f);
        for (size_t i = 0; i < help.size(); i++) drawText(2 * pad, by + pad / 2 + (int)i * L, help[i], 0xD0D6E0);
    } else {
        drawText(pad, g_h - L - pad, L"H: yardım   Esc: menü", g_darkBg ? 0x8890A0 : 0x404650);
    }

    if (g_showMaterials && g_hasModel) {
        int pw = std::max(300, textWidth(L"minecraft:polished_blackstone_brick_stairs") + 30);
        int px = g_w - pw - pad, py = pad;
        int ph = g_h - 2 * pad;
        fillRect(px, py, pw, ph, 0x000000, 0.55f);
        drawText(px + pad, py + pad / 2, L"Malzeme listesi (" + std::to_wstring(g_materials.size()) + L" çeşit)", 0xFFC34A, true);
        int rows = std::max(1, (ph - L - pad) / L);
        int maxScroll = std::max(0, (int)g_materials.size() - rows);
        g_matScroll = std::max(0, std::min(g_matScroll, maxScroll));
        for (int i = 0; i < rows && g_matScroll + i < (int)g_materials.size(); i++) {
            const Material& mt = g_materials[(size_t)(g_matScroll + i)];
            int ry = py + pad / 2 + (i + 1) * L;
            fillRect(px + pad, ry + 3, L - 8, L - 8, mt.color, 1.0f);
            uint64_t st = mt.count / 64, rem = mt.count % 64;
            std::wstring cnt = fmtNum(mt.count);
            if (st) cnt += L"  (" + fmtNum(st) + L"x64" + (rem ? L" + " + std::to_wstring(rem) : L"") + L")";
            int cw = textWidth(cnt);
            drawText(px + pad + L, ry, widen(mt.name), 0xE8E8E8);
            drawText(px + pw - pad - cw, ry, cnt, 0x9FE29F);
        }
        if (maxScroll > 0)
            drawText(px + pad, py + ph - L, L"Tekerlek ile kaydır (" + std::to_wstring(g_matScroll + 1) + L"/" +
                                                 std::to_wstring(maxScroll + 1) + L")", 0x9AA4B4);
    }

    drawToast();
    glDisable(GL_BLEND);
}

static void render() {
    glViewport(0, 0, g_w, g_h);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    drawBackground();

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    float maxDim = g_hasModel ? (float)std::max(g_model.sx, std::max(g_model.sy, g_model.sz)) : 50.f;
    float nearZ = g_fps ? 0.05f : std::max(0.05f, g_dist * 0.01f);
    float farZ = g_fps ? maxDim * 4.f + 300.f : g_dist * 4.f + maxDim * 4.f + 100.f;
    gluPerspective(g_fps ? 70.f : FOV, (double)g_w / std::max(1, g_h), nearZ, farZ);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    float eye[3], right[3], up[3], fwd[3];
    cameraVectors(eye, right, up, fwd);
    gluLookAt(eye[0], eye[1], eye[2], eye[0] + fwd[0], eye[1] + fwd[1], eye[2] + fwd[2], 0, 1, 0);

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    auto beginMesh = [] {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, g_atlasTex);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glEnableClientState(GL_COLOR_ARRAY);
        glEnable(GL_ALPHA_TEST);
    };
    auto endMesh = [] {
        glDisable(GL_ALPHA_TEST);
        glDisableClientState(GL_COLOR_ARRAY);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        glDisableClientState(GL_VERTEX_ARRAY);
        glDisable(GL_TEXTURE_2D);
    };
    beginMesh();
    glAlphaFunc(GL_GREATER, 0.35f);
    g_meshOpaque.draw();
    endMesh();

    if (g_showGrid) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        drawGridAndBounds();
        glDisable(GL_BLEND);
    }

    if (g_meshTrans.count) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        beginMesh();
        glAlphaFunc(GL_GREATER, 0.01f);
        g_meshTrans.draw();
        endMesh();
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }

    drawOverlay();
}

static void present() {
    render();
    SwapBuffers(g_hdc);
}

// ---------------------------------------------------------------- Yükleme
static void uploadAtlas() {
    if (!g_res.atlasDirty() && g_atlasTex) return;
    if (!g_atlasTex) glGenTextures(1, &g_atlasTex);
    glBindTexture(GL_TEXTURE_2D, g_atlasTex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    for (int l = 0; l < Resources::LEVELS; l++)
        glTexImage2D(GL_TEXTURE_2D, l, GL_RGBA8, Resources::ATLAS >> l, Resources::ATLAS >> l, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                     g_res.atlasLevel(l).data());
    glTexParameteri(GL_TEXTURE_2D, 0x813C /*BASE_LEVEL*/, 0);
    glTexParameteri(GL_TEXTURE_2D, 0x813D /*MAX_LEVEL*/, Resources::LEVELS - 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F /*CLAMP_TO_EDGE*/);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
    if (g_maxAniso > 1.f) glTexParameterf(GL_TEXTURE_2D, 0x84FE, std::min(8.f, g_maxAniso));
    g_res.clearDirty();
}

// Palet girişlerinin geometrisini (dokulu veya renkli) yeniden üretir
static void buildModels() {
    bool tex = g_textures && g_res.isOpen();
    g_models.clear();
    g_opaque.clear();
    g_solidFaces.clear();
    g_fullFaces.clear();
    for (size_t i = 0; i < g_model.palette.size(); i++) {
        BlockModel bm = g_res.build(g_model.palette[i], g_info[i], tex);
        g_solidFaces.push_back(bm.solidFaces);
        g_fullFaces.push_back(bm.fullFaces);
        g_opaque.push_back(bm.solidFaces == 0x3F ? 1 : 0);
        g_models.push_back(std::move(bm));
    }
    g_opaque[0] = 0; g_solidFaces[0] = 0; g_fullFaces[0] = 0;
    uploadAtlas();
}

static void buildPaletteInfo() {
    g_info.clear();
    g_cullGroup.clear();
    std::unordered_map<std::string, int> groups;
    for (const std::string& s : g_model.palette) {
        BlockInfo bi = makeBlockInfo(s);
        auto it = groups.find(bi.baseName);
        int gid;
        if (it == groups.end()) { gid = (int)groups.size(); groups.emplace(bi.baseName, gid); }
        else gid = it->second;
        g_cullGroup.push_back(gid);
        g_info.push_back(std::move(bi));
    }
    buildModels();

    // Malzeme listesi (özellikler olmadan ada göre)
    std::vector<uint64_t> perId(g_model.palette.size(), 0);
    for (uint16_t v : g_model.cells) perId[v]++;
    std::unordered_map<std::string, size_t> byName;
    g_materials.clear();
    for (size_t i = 1; i < perId.size(); i++) {
        if (!perId[i]) continue;
        const std::string& n = g_info[i].baseName;
        auto it = byName.find(n);
        if (it == byName.end()) {
            byName.emplace(n, g_materials.size());
            g_materials.push_back({n, perId[i], g_models[i].fromJar ? g_models[i].avgColor : g_info[i].color});
        } else {
            g_materials[it->second].count += perId[i];
        }
    }
    std::sort(g_materials.begin(), g_materials.end(), [](const Material& a, const Material& b) {
        return a.count != b.count ? a.count > b.count : a.name < b.name;
    });
}

// ---------------------------------------------------------------- Ayarlar ve son açılanlar
static std::wstring settingsPath() {
    std::wstring d = appDataDir();
    return d.empty() ? L"" : d + L"\\settings.ini";
}

static void loadSettings() {
    std::wstring p = settingsPath();
    if (p.empty()) return;
    auto geti = [&](const wchar_t* k, int def) { return (int)GetPrivateProfileIntW(L"ayarlar", k, def, p.c_str()); };
    auto getf = [&](const wchar_t* k, float def) {
        wchar_t b[64];
        GetPrivateProfileStringW(L"ayarlar", k, L"", b, 64, p.c_str());
        return b[0] ? (float)_wtof(b) : def;
    };
    g_textures = geti(L"dokular", 1) != 0;
    g_darkBg = geti(L"koyu_arka_plan", 1) != 0;
    g_showGrid = geti(L"izgara", 1) != 0;
    g_showHelp = geti(L"yardim", 1) != 0;
    g_autoUpdate = geti(L"guncelleme_denetle", 1) != 0;
    g_mouseSens = std::max(0.1f, std::min(5.f, getf(L"fare_hassasiyeti", 1.0f)));
    g_fpsSpeed = std::max(1.f, std::min(200.f, getf(L"fps_hiz", 10.f)));
}

static void saveSettings() {
    std::wstring p = settingsPath();
    if (p.empty()) return;
    auto puti = [&](const wchar_t* k, int v) { WritePrivateProfileStringW(L"ayarlar", k, std::to_wstring(v).c_str(), p.c_str()); };
    auto putf = [&](const wchar_t* k, float v) {
        wchar_t b[64];
        swprintf(b, 64, L"%.2f", v);
        WritePrivateProfileStringW(L"ayarlar", k, b, p.c_str());
    };
    puti(L"dokular", g_textures);
    puti(L"koyu_arka_plan", g_darkBg);
    puti(L"izgara", g_showGrid);
    puti(L"yardim", g_showHelp);
    puti(L"guncelleme_denetle", g_autoUpdate);
    putf(L"fare_hassasiyeti", g_mouseSens);
    putf(L"fps_hiz", g_fpsSpeed);
}

static std::wstring recentPath() {
    std::wstring d = appDataDir();
    return d.empty() ? L"" : d + L"\\recent.txt";
}

static void loadRecent() {
    g_recent.clear();
    std::wstring p = recentPath();
    FILE* f = p.empty() ? nullptr : _wfopen(p.c_str(), L"rb");
    if (!f) return;
    std::string all;
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) all.append(buf, n);
    fclose(f);
    size_t s = 0;
    while (s < all.size() && g_recent.size() < 10) {
        size_t e = all.find('\n', s);
        if (e == std::string::npos) e = all.size();
        std::string line = all.substr(s, e - s);
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (!line.empty()) g_recent.push_back(widen(line));
        s = e + 1;
    }
}

static void saveRecent() {
    std::wstring p = recentPath();
    FILE* f = p.empty() ? nullptr : _wfopen(p.c_str(), L"wb");
    if (!f) return;
    for (const std::wstring& r : g_recent) {
        int n = WideCharToMultiByte(CP_UTF8, 0, r.c_str(), (int)r.size(), nullptr, 0, nullptr, nullptr);
        std::string s((size_t)n, 0);
        WideCharToMultiByte(CP_UTF8, 0, r.c_str(), (int)r.size(), &s[0], n, nullptr, nullptr);
        s += "\n";
        fwrite(s.data(), 1, s.size(), f);
    }
    fclose(f);
}

static void addRecent(const std::wstring& path) {
    wchar_t full[MAX_PATH * 4];
    DWORD n = GetFullPathNameW(path.c_str(), (DWORD)(sizeof(full) / sizeof(full[0])), full, nullptr);
    std::wstring p = n ? std::wstring(full, n) : path;
    g_recent.erase(std::remove_if(g_recent.begin(), g_recent.end(),
                                  [&](const std::wstring& r) { return _wcsicmp(r.c_str(), p.c_str()) == 0; }),
                   g_recent.end());
    g_recent.insert(g_recent.begin(), p);
    if (g_recent.size() > 10) g_recent.resize(10);
    saveRecent();
}

// ---------------------------------------------------------------- FPS modu
static void exitFps() {
    if (!g_fps) return;
    float eye[3], right[3], up[3], fwd[3];
    cameraVectors(eye, right, up, fwd);
    g_fps = false;
    // Yörünge kamerasını bakılan noktaya taşı (aynı görüş korunur)
    g_dist = std::max(4.f, std::min(g_dist, 40.f));
    g_tx = eye[0] + fwd[0] * g_dist;
    g_ty = eye[1] + fwd[1] * g_dist;
    g_tz = eye[2] + fwd[2] * g_dist;
    ClipCursor(nullptr);
    while (ShowCursor(TRUE) < 0) {}
    g_dirty = true;
}

static void enterFps() {
    if (!g_hasModel || g_fps || g_menu) return;
    float eye[3], right[3], up[3], fwd[3];
    cameraVectors(eye, right, up, fwd);
    g_ex = eye[0]; g_ey = eye[1]; g_ez = eye[2];
    g_fps = true;
    g_dragL = g_dragR = false;
    ReleaseCapture();
    g_rawDx = g_rawDy = 0;
    // İmleci gizle ve pencerenin ortasına kilitle
    RECT rc;
    GetClientRect(g_hwnd, &rc);
    POINT c{(rc.right - rc.left) / 2, (rc.bottom - rc.top) / 2};
    ClientToScreen(g_hwnd, &c);
    SetCursorPos(c.x, c.y);
    RECT clip{c.x - 1, c.y - 1, c.x + 1, c.y + 1};
    ClipCursor(&clip);
    while (ShowCursor(FALSE) >= 0) {}
    g_dirty = true;
}

static void loadFile(const std::wstring& path) {
    size_t sl = path.find_last_of(L"\\/");
    std::wstring fname = sl == std::wstring::npos ? path : path.substr(sl + 1);
    exitFps();
    toast(L"Yükleniyor: " + fname);
    present();
    SetCursor(LoadCursor(nullptr, IDC_WAIT));
    try {
        Model m = loadModelFile(path);
        g_model = std::move(m);
        g_hasModel = true;
        g_path = path;
        g_fileName = fname;
        buildPaletteInfo();
        g_singleLayer = false;
        g_sliceMin = 0;
        g_sliceMax = g_model.sy - 1;
        g_matScroll = 0;
        fitCamera();
        rebuildMesh();
        SetWindowTextW(g_hwnd, (L"YukasuBuildLooker - " + fname).c_str());
        g_toast.clear();
        addRecent(path);
        g_menu = false;
        g_menuPage = PAGE_MAIN;
        if (g_model.blockCount == 0) toast(L"Uyarı: yapıda hiç blok yok (tamamen hava)");
    } catch (const std::bad_alloc&) {
        g_toast.clear();
        MessageBoxW(g_hwnd, L"Bellek yetersiz: yapı çok büyük.", L"YukasuBuildLooker - Hata", MB_OK | MB_ICONERROR);
    } catch (const std::exception& e) {
        g_toast.clear();
        std::wstring msg = L"Dosya yüklenemedi:\n" + fname + L"\n\n" + widen(e.what());
        MessageBoxW(g_hwnd, msg.c_str(), L"YukasuBuildLooker - Hata", MB_OK | MB_ICONERROR);
    }
    SetCursor(LoadCursor(nullptr, IDC_ARROW));
    g_dirty = true;
}

// ---------------------------------------------------------------- Doku kaynağı (Minecraft .jar)
static std::wstring configPath() {
    wchar_t appdata[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH);
    if (!n || n >= MAX_PATH) return L"";
    std::wstring dir = std::wstring(appdata) + L"\\YukasuBuildLooker";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir + L"\\jar.txt";
}

static std::wstring readConfigJar() {
    std::wstring p = configPath();
    FILE* f = p.empty() ? nullptr : _wfopen(p.c_str(), L"rb");
    if (!f) return L"";
    char buf[4096];
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    std::string s(buf, n);
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
    return widen(s);
}

static void writeConfigJar(const std::wstring& jar) {
    std::wstring p = configPath();
    FILE* f = p.empty() ? nullptr : _wfopen(p.c_str(), L"wb");
    if (!f) return;
    int n = WideCharToMultiByte(CP_UTF8, 0, jar.c_str(), (int)jar.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)n, 0);
    WideCharToMultiByte(CP_UTF8, 0, jar.c_str(), (int)jar.size(), &s[0], n, nullptr, nullptr);
    fwrite(s.data(), 1, s.size(), f);
    fclose(f);
}

static void initTextures() {
    std::wstring jar = readConfigJar();
    if (!jar.empty() && g_res.open(jar)) return;
    jar = findMinecraftJar();
    if (!jar.empty() && g_res.open(jar)) return;
    jar = findDownloadedJar();
    if (!jar.empty()) g_res.open(jar);
}

static std::wstring noDownloadFlag() {
    std::wstring d = appDataDir();
    return d.empty() ? L"" : d + L"\\no_download.txt";
}

static void beginDownload() {
    startTextureDownload(g_hwnd, WM_DOWNLOAD_DONE, &g_dl);
    SetTimer(g_hwnd, 2, 150, nullptr);
    g_dirty = true;
}

// Dokular yoksa Mojang'dan indirmeyi teklif eder
static void offerDownload(bool force) {
    if (g_res.isOpen() || g_dl.phase == DownloadState::RUNNING) return;
    std::wstring flag = noDownloadFlag();
    if (!force && !flag.empty() && GetFileAttributesW(flag.c_str()) != INVALID_FILE_ATTRIBUTES) return;
    int r = MessageBoxW(g_hwnd,
        L"Blokları oyundaki gibi dokulu görmek için Minecraft'ın doku dosyaları gerekiyor.\n\n"
        L"Bilgisayarında Minecraft bulunamadı. Dokular Mojang'ın resmi sunucusundan şimdi indirilsin mi? (yaklaşık 40 MB, sadece bir kez)\n\n"
        L"Hayır dersen bloklar renkli gösterilir; sonra T tuşuyla indirebilirsin.",
        L"YukasuBuildLooker - Dokular", MB_YESNO | MB_ICONQUESTION);
    if (r == IDYES) beginDownload();
    else if (!flag.empty()) {
        if (FILE* f = _wfopen(flag.c_str(), L"wb")) fclose(f);
    }
}

static void refreshModels() {
    if (!g_hasModel) return;
    buildModels();
    std::unordered_map<std::string, uint32_t> col;
    for (size_t i = 1; i < g_models.size(); i++)
        col.emplace(g_info[i].baseName, g_models[i].fromJar ? g_models[i].avgColor : g_info[i].color);
    for (Material& mt : g_materials) { auto it = col.find(mt.name); if (it != col.end()) mt.color = it->second; }
    rebuildMesh();
}

static void chooseJar() {
    wchar_t buf[MAX_PATH * 4] = {0};
    std::wstring initDir;
    wchar_t appdata[MAX_PATH];
    if (GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH)) initDir = std::wstring(appdata) + L"\\.minecraft\\versions";
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hwnd;
    ofn.lpstrFilter = L"Minecraft istemci jar'ı (*.jar)\0*.jar\0Tüm dosyalar (*.*)\0*.*\0";
    ofn.lpstrFile = buf;
    ofn.nMaxFile = (DWORD)(sizeof(buf) / sizeof(buf[0]));
    ofn.lpstrInitialDir = initDir.c_str();
    ofn.lpstrTitle = L"Dokular için Minecraft sürüm .jar dosyasını seç";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER;
    if (!GetOpenFileNameW(&ofn)) return;
    if (g_res.open(buf)) {
        writeConfigJar(buf);
        g_textures = true;
        refreshModels();
        toast(L"Dokular yüklendi: " + widen(g_res.versionName()));
    } else {
        MessageBoxW(g_hwnd, L"Bu dosya geçerli bir Minecraft istemci .jar'ı değil.\n(.minecraft\\versions\\<sürüm>\\<sürüm>.jar seçmelisin)",
                    L"YukasuBuildLooker", MB_OK | MB_ICONWARNING);
    }
}

static void openDialog() {
    wchar_t buf[MAX_PATH * 4] = {0};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hwnd;
    ofn.lpstrFilter = L"Minecraft Şematikleri (*.schem;*.litematic;*.bp;*.schematic;*.nbt)\0*.schem;*.litematic;*.bp;*.schematic;*.nbt\0"
                      L"Tüm dosyalar (*.*)\0*.*\0";
    ofn.lpstrFile = buf;
    ofn.nMaxFile = (DWORD)(sizeof(buf) / sizeof(buf[0]));
    std::wstring initDir = g_recent.empty() ? L"" : dirOf(g_recent[0]);
    if (!initDir.empty()) ofn.lpstrInitialDir = initDir.c_str();
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER;
    if (GetOpenFileNameW(&ofn)) loadFile(buf);
}

// ---------------------------------------------------------------- Güncelleme
static void beginUpdateDownload() {
    g_updFromDownload = true;
    startUpdateDownload(g_hwnd, WM_UPDATE_EVENT, &g_upd);
    SetTimer(g_hwnd, 3, 150, nullptr);
    g_dirty = true;
}

static void onUpdateEvent() {
    KillTimer(g_hwnd, 3);
    int ph = g_upd.phase;
    std::string latest, err;
    { std::lock_guard<std::mutex> lk(g_upd.mtx); latest = g_upd.latest; err = g_upd.error; }
    if (ph == UpdateState::AVAILABLE && g_updateNow) {
        beginUpdateDownload();
    } else if (ph == UpdateState::AVAILABLE) {
        toast(L"Yeni sürüm mevcut: v" + widen(latest) + L"  (güncellemek için yeşil butona tıkla)");
    } else if (ph == UpdateState::UPTODATE) {
        if (g_upd.manual) toast(L"Program güncel (v" APP_VERSION_W L")");
    } else if (ph == UpdateState::FAILED) {
        if (g_updFromDownload)
            MessageBoxW(g_hwnd, (L"Güncelleme indirilemedi:\n" + widen(err)).c_str(), L"YukasuBuildLooker", MB_OK | MB_ICONWARNING);
        else if (g_upd.manual)
            toast(L"Güncelleme denetlenemedi: " + widen(err));
    } else if (ph == UpdateState::READY) {
        present();
        saveSettings();
        std::wstring e;
        if (applyUpdateAndRestart(&g_upd, g_hasModel ? g_path : L"", e)) {
            DestroyWindow(g_hwnd);
            return;
        }
        g_upd.phase = UpdateState::FAILED;
        { std::lock_guard<std::mutex> lk(g_upd.mtx); g_upd.error = std::string(); }
        MessageBoxW(g_hwnd, (L"Güncelleme uygulanamadı:\n" + e).c_str(), L"YukasuBuildLooker", MB_OK | MB_ICONWARNING);
    }
    g_dirty = true;
}

static void onUpdateClicked() {
    int ph = g_upd.phase;
    if (ph == UpdateState::AVAILABLE) beginUpdateDownload();
    else if (ph == UpdateState::FAILED && g_updFromDownload) beginUpdateDownload();
    else if (ph != UpdateState::CHECKING && ph != UpdateState::DOWNLOADING && ph != UpdateState::READY) {
        g_updFromDownload = false;
        startUpdateCheck(g_hwnd, WM_UPDATE_EVENT, &g_upd, true);
    }
    g_dirty = true;
}

// ---------------------------------------------------------------- Buton işlemleri
static void onButton(int id) {
    switch (id) {
    case B_OPEN: openDialog(); break;
    case B_RESUME: if (g_hasModel) g_menu = false; break;
    case B_SETTINGS: g_menuPage = PAGE_SETTINGS; break;
    case B_BACK: g_menuPage = PAGE_MAIN; break;
    case B_QUIT: DestroyWindow(g_hwnd); return;
    case B_UPDATE: case B_UPD_BANNER: onUpdateClicked(); break;
    case B_RECENT_CLEAR: g_recent.clear(); saveRecent(); break;
    case B_SET_TEX:
        if (!g_res.isOpen()) { offerDownload(true); break; }
        g_textures = !g_textures;
        refreshModels();
        saveSettings();
        break;
    case B_SET_BG: g_darkBg = !g_darkBg; saveSettings(); break;
    case B_SET_GRID: g_showGrid = !g_showGrid; saveSettings(); break;
    case B_SET_HELP: g_showHelp = !g_showHelp; saveSettings(); break;
    case B_SET_AUTOUPD: g_autoUpdate = !g_autoUpdate; saveSettings(); break;
    case B_SENS_MINUS: g_mouseSens = std::max(0.1f, roundf((g_mouseSens - 0.1f) * 10.f) / 10.f); saveSettings(); break;
    case B_SENS_PLUS: g_mouseSens = std::min(5.f, roundf((g_mouseSens + 0.1f) * 10.f) / 10.f); saveSettings(); break;
    case B_SPEED_MINUS: g_fpsSpeed = std::max(1.f, g_fpsSpeed - (g_fpsSpeed > 20 ? 5.f : 1.f)); saveSettings(); break;
    case B_SPEED_PLUS: g_fpsSpeed = std::min(200.f, g_fpsSpeed + (g_fpsSpeed >= 20 ? 5.f : 1.f)); saveSettings(); break;
    case B_SET_JAR: chooseJar(); break;
    case B_SET_DOWNLOAD:
        if (g_dl.phase == DownloadState::RUNNING) toast(L"Dokular zaten indiriliyor...");
        else beginDownload();
        break;
    default:
        if (id >= B_RECENT0 && id < B_RECENT0 + (int)g_recent.size()) {
            std::wstring p = g_recent[(size_t)(id - B_RECENT0)];
            if (GetFileAttributesW(p.c_str()) == INVALID_FILE_ATTRIBUTES) {
                g_recent.erase(g_recent.begin() + (id - B_RECENT0));
                saveRecent();
                toast(L"Dosya bulunamadı, listeden kaldırıldı");
            } else {
                loadFile(p);
            }
        }
    }
    g_dirty = true;
}

static bool hitButton(int x, int y) {
    for (auto it = g_buttons.rbegin(); it != g_buttons.rend(); ++it)
        if (x >= it->x && x < it->x + it->w && y >= it->y && y < it->y + it->h) {
            onButton(it->id);
            return true;
        }
    return false;
}

static void saveScreenshot() {
    render();
    int w = g_w, h = g_h;
    int stride = (w * 3 + 3) & ~3;
    std::vector<uint8_t> px((size_t)stride * h);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, w, h, GL_BGR_EXT_, GL_UNSIGNED_BYTE, px.data());
    std::wstring dir;
    if (!g_path.empty()) {
        size_t sl = g_path.find_last_of(L"\\/");
        dir = g_path.substr(0, sl + 1);
    } else {
        wchar_t exe[MAX_PATH];
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        dir = exe;
        dir = dir.substr(0, dir.find_last_of(L"\\/") + 1);
    }
    std::wstring base = g_fileName.empty() ? L"YukasuBuildLooker" : g_fileName.substr(0, g_fileName.find_last_of(L'.'));
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t ts[64];
    swprintf(ts, 64, L"_%04d%02d%02d_%02d%02d%02d.bmp", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    std::wstring out = dir + base + ts;
    FILE* f = _wfopen(out.c_str(), L"wb");
    if (!f) { toast(L"Ekran görüntüsü kaydedilemedi"); return; }
    BITMAPFILEHEADER bf{};
    BITMAPINFOHEADER bi{};
    bi.biSize = sizeof(bi); bi.biWidth = w; bi.biHeight = h; bi.biPlanes = 1; bi.biBitCount = 24; bi.biCompression = BI_RGB;
    bi.biSizeImage = (DWORD)px.size();
    bf.bfType = 0x4D42;
    bf.bfOffBits = sizeof(bf) + sizeof(bi);
    bf.bfSize = bf.bfOffBits + (DWORD)px.size();
    fwrite(&bf, sizeof(bf), 1, f);
    fwrite(&bi, sizeof(bi), 1, f);
    fwrite(px.data(), 1, px.size(), f);
    fclose(f);
    size_t sl = out.find_last_of(L"\\/");
    toast(L"Ekran görüntüsü kaydedildi: " + out.substr(sl + 1));
}

static void toggleFullscreen() {
    DWORD style = (DWORD)GetWindowLongW(g_hwnd, GWL_STYLE);
    if (!g_fullscreen) {
        MONITORINFO mi{sizeof(mi)};
        if (GetWindowPlacement(g_hwnd, &g_prevPlacement) &&
            GetMonitorInfoW(MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTOPRIMARY), &mi)) {
            SetWindowLongW(g_hwnd, GWL_STYLE, style & ~WS_OVERLAPPEDWINDOW);
            SetWindowPos(g_hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
                         mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
            g_fullscreen = true;
        }
    } else {
        SetWindowLongW(g_hwnd, GWL_STYLE, style | WS_OVERLAPPEDWINDOW);
        SetWindowPlacement(g_hwnd, &g_prevPlacement);
        SetWindowPos(g_hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        g_fullscreen = false;
    }
}

// ---------------------------------------------------------------- Pencere
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_SIZE:
        g_w = std::max(1, (int)LOWORD(lp));
        g_h = std::max(1, (int)HIWORD(lp));
        g_dirty = true;
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        EndPaint(hwnd, &ps);
        g_dirty = true;
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_TIMER:
        if (!(wp == 2 && g_dl.phase == DownloadState::RUNNING) && !(wp == 3 && g_upd.phase == UpdateState::DOWNLOADING))
            KillTimer(hwnd, wp);
        g_dirty = true;
        return 0;
    case WM_UPDATE_EVENT:
        onUpdateEvent();
        return 0;
    case WM_INPUT: {
        if (g_fps) {
            RAWINPUT ri;
            UINT sz = sizeof(ri);
            if (GetRawInputData((HRAWINPUT)lp, RID_INPUT, &ri, &sz, sizeof(RAWINPUTHEADER)) != (UINT)-1 &&
                ri.header.dwType == RIM_TYPEMOUSE && !(ri.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) {
                g_rawDx += ri.data.mouse.lLastX;
                g_rawDy += ri.data.mouse.lLastY;
                g_dirty = true;
            }
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE) exitFps();
        break;
    case WM_KILLFOCUS:
        exitFps();
        break;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            bool overBtn = false;
            for (auto& b : g_buttons)
                if (g_mouseX >= b.x && g_mouseX < b.x + b.w && g_mouseY >= b.y && g_mouseY < b.y + b.h) overBtn = true;
            SetCursor(LoadCursor(nullptr, overBtn ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_DOWNLOAD_DONE: {
        KillTimer(hwnd, 2);
        if (g_exitAfterDownload) {
            if (g_dl.phase != DownloadState::DONE) {
                std::wstring p = appDataDir() + L"\\download_error.txt";
                if (FILE* f = _wfopen(p.c_str(), L"wb")) { fputs(g_dl.error.c_str(), f); fclose(f); }
            }
            PostQuitMessage(g_dl.phase == DownloadState::DONE ? 0 : 2);
            return 0;
        }
        if (g_dl.phase == DownloadState::DONE) {
            std::wstring path;
            { std::lock_guard<std::mutex> lk(g_dl.mtx); path = g_dl.resultPath; }
            if (g_res.open(path)) {
                g_textures = true;
                refreshModels();
                toast(L"Dokular yüklendi: Minecraft " + widen(g_res.versionName()));
            } else {
                MessageBoxW(hwnd, L"İndirilen dosya açılamadı.", L"YukasuBuildLooker", MB_OK | MB_ICONWARNING);
            }
        } else {
            std::string e;
            { std::lock_guard<std::mutex> lk(g_dl.mtx); e = g_dl.error; }
            MessageBoxW(hwnd, (L"Dokular indirilemedi:\n" + widen(e) + L"\n\nT tuşuyla tekrar deneyebilirsin.").c_str(),
                        L"YukasuBuildLooker", MB_OK | MB_ICONWARNING);
        }
        g_dirty = true;
        return 0;
    }
    case WM_DROPFILES: {
        HDROP drop = (HDROP)wp;
        wchar_t buf[MAX_PATH * 4];
        if (DragQueryFileW(drop, 0, buf, (UINT)(sizeof(buf) / sizeof(buf[0])))) {
            DragFinish(drop);
            SetForegroundWindow(hwnd);
            loadFile(buf);
        } else DragFinish(drop);
        return 0;
    }
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
    case WM_MBUTTONDOWN:
        if (g_fps) return 0;
        g_mouseX = GET_X_LPARAM(lp);
        g_mouseY = GET_Y_LPARAM(lp);
        if (msg == WM_LBUTTONDOWN && hitButton(g_mouseX, g_mouseY)) return 0;
        if (g_menu) return 0;
        SetCapture(hwnd);
        if (msg == WM_LBUTTONDOWN && !(GetKeyState(VK_SHIFT) & 0x8000)) g_dragL = true;
        else g_dragR = true;
        g_lastMx = GET_X_LPARAM(lp);
        g_lastMy = GET_Y_LPARAM(lp);
        return 0;
    case WM_LBUTTONUP:
    case WM_RBUTTONUP:
    case WM_MBUTTONUP:
        g_dragL = g_dragR = false;
        ReleaseCapture();
        return 0;
    case WM_MOUSEMOVE: {
        int mx = GET_X_LPARAM(lp), my = GET_Y_LPARAM(lp);
        if (g_fps) return 0;
        bool wasHot = false, nowHot = false;
        for (auto& b : g_buttons) {
            if (g_mouseX >= b.x && g_mouseX < b.x + b.w && g_mouseY >= b.y && g_mouseY < b.y + b.h) wasHot = true;
            if (mx >= b.x && mx < b.x + b.w && my >= b.y && my < b.y + b.h) nowHot = true;
        }
        g_mouseX = mx; g_mouseY = my;
        if (wasHot || nowHot) g_dirty = true;  // vurgulamayı güncelle
        if (g_menu) return 0;
        int dx = mx - g_lastMx, dy = my - g_lastMy;
        g_lastMx = mx; g_lastMy = my;
        if (g_dragL) {
            g_yaw -= dx * 0.008f;
            g_pitch += dy * 0.008f;
            g_pitch = std::max(-1.55f, std::min(1.55f, g_pitch));
            g_dirty = true;
        } else if (g_dragR) {
            float eye[3], right[3], up[3], fwd[3];
            cameraVectors(eye, right, up, fwd);
            float k = 2.f * g_dist * tanf(FOV * 0.5f * 3.14159265f / 180.f) / (float)g_h;
            g_tx -= (right[0] * dx - up[0] * dy) * k;
            g_ty -= (right[1] * dx - up[1] * dy) * k;
            g_tz -= (right[2] * dx - up[2] * dy) * k;
            g_dirty = true;
        }
        return 0;
    }
    case WM_MOUSEWHEEL: {
        int d = GET_WHEEL_DELTA_WPARAM(wp);
        if (g_menu) return 0;
        if (g_fps) {
            g_fpsSpeed = std::max(1.f, std::min(200.f, g_fpsSpeed * powf(1.25f, d / 120.f)));
            g_dirty = true;
            return 0;
        }
        POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ScreenToClient(hwnd, &pt);
        int pw = std::max(300, textWidth(L"minecraft:polished_blackstone_brick_stairs") + 30);
        if (g_showMaterials && pt.x > g_w - pw - 10) {
            g_matScroll -= d / 40;
        } else {
            g_dist *= powf(0.87f, d / 120.f);
            g_dist = std::max(1.0f, std::min(20000.f, g_dist));
        }
        g_dirty = true;
        return 0;
    }
    case WM_KEYDOWN: {
        bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        if (wp == VK_ESCAPE) {
            if (g_fps) exitFps();
            else if (g_menu) {
                if (g_menuPage != PAGE_MAIN) g_menuPage = PAGE_MAIN;
                else if (g_hasModel) g_menu = false;
            } else { g_menu = true; g_menuPage = PAGE_MAIN; g_dragL = g_dragR = false; ReleaseCapture(); }
            g_dirty = true;
            return 0;
        }
        if (g_menu) {
            // Menüdeyken sadece genel kısayollar
            if (wp == 'O' && ctrl) openDialog();
            else if (wp == VK_F11) toggleFullscreen();
            else if (wp >= '1' && wp <= '9' && g_menuPage == PAGE_MAIN) onButton(B_RECENT0 + (int)(wp - '1'));
            return 0;
        }
        if (wp == 'V') {
            if (g_fps) exitFps();
            else enterFps();
            return 0;
        }
        switch (wp) {
        case 'O': if (ctrl) openDialog(); break;
        case 'J': if (ctrl) chooseJar(); break;
        case 'T':
            if (!g_res.isOpen()) {
                if (g_dl.phase == DownloadState::RUNNING) toast(L"Dokular indiriliyor, biraz bekle...");
                else offerDownload(true);
                break;
            }
            g_textures = !g_textures;
            refreshModels();
            saveSettings();
            toast(g_textures ? L"Dokular açık" : L"Dokular kapalı (renkli mod)");
            break;
        case 'F': if (!g_fps) fitCamera(); break;
        case 'G': g_showGrid = !g_showGrid; saveSettings(); g_dirty = true; break;
        case 'H': g_showHelp = !g_showHelp; saveSettings(); g_dirty = true; break;
        case 'M': g_showMaterials = !g_showMaterials; g_dirty = true; break;
        case 'B': g_darkBg = !g_darkBg; saveSettings(); g_dirty = true; break;
        case 'L':
            if (g_hasModel) {
                g_singleLayer = !g_singleLayer;
                if (g_singleLayer && g_sliceMax >= g_model.sy - 1) g_sliceMax = g_model.sy / 2;
                applySlice();
            }
            break;
        case VK_PRIOR: case VK_UP:
            if (g_hasModel) { g_sliceMax += ctrl ? 10 : 1; applySlice(); }
            break;
        case VK_NEXT: case VK_DOWN:
            if (g_hasModel) { g_sliceMax -= ctrl ? 10 : 1; applySlice(); }
            break;
        case VK_HOME:
            if (g_hasModel) { g_singleLayer = false; g_sliceMax = g_model.sy - 1; applySlice(); }
            break;
        case VK_END:
            if (g_hasModel) { g_sliceMax = 0; applySlice(); }
            break;
        case VK_F2: saveScreenshot(); break;
        case VK_F11: toggleFullscreen(); break;
        }
        return 0;
    }
    case WM_DESTROY:
        exitFps();
        saveSettings();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static int chooseMsaaFormat(HINSTANCE hi) {
    WNDCLASSW wc{};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = hi;
    wc.lpszClassName = L"YBLDummy";
    RegisterClassW(&wc);
    HWND w = CreateWindowW(L"YBLDummy", L"", WS_OVERLAPPEDWINDOW, 0, 0, 16, 16, nullptr, nullptr, hi, nullptr);
    if (!w) return 0;
    HDC dc = GetDC(w);
    PIXELFORMATDESCRIPTOR pfd{};
    pfd.nSize = sizeof(pfd); pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA; pfd.cColorBits = 32; pfd.cDepthBits = 24;
    SetPixelFormat(dc, ChoosePixelFormat(dc, &pfd), &pfd);
    HGLRC rc = wglCreateContext(dc);
    int fmt = 0;
    if (rc && wglMakeCurrent(dc, rc)) {
        auto choose = (PFNWGLCHOOSEPIXELFORMATARB)wglGetProcAddress("wglChoosePixelFormatARB");
        if (choose) {
            for (int samples : {8, 4, 2}) {
                int attrs[] = {0x2001, 1, 0x2010, 1, 0x2011, 1, 0x2013, 0x202B, 0x2014, 32, 0x2022, 24, 0x2023, 8,
                               0x2041, 1, 0x2042, samples, 0};
                UINT n = 0;
                int f = 0;
                if (choose(dc, attrs, nullptr, 1, &f, &n) && n > 0) { fmt = f; break; }
            }
        }
        wglMakeCurrent(nullptr, nullptr);
    }
    if (rc) wglDeleteContext(rc);
    ReleaseDC(w, dc);
    DestroyWindow(w);
    UnregisterClassW(L"YBLDummy", hi);
    return fmt;
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, PWSTR, int show) {
    SetProcessDPIAware();
    int msaaFmt = chooseMsaaFormat(hi);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_OWNDC | CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hi;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1));
    wc.hIconSm = wc.hIcon;
    wc.lpszClassName = L"YukasuBuildLooker";
    RegisterClassExW(&wc);

    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    int ww = std::min(1600, sw * 3 / 4), wh = std::min(1000, sh * 3 / 4);
    g_hwnd = CreateWindowExW(WS_EX_ACCEPTFILES, L"YukasuBuildLooker", L"YukasuBuildLooker", WS_OVERLAPPEDWINDOW,
                             (sw - ww) / 2, (sh - wh) / 2, ww, wh, nullptr, nullptr, hi, nullptr);
    if (!g_hwnd) return 1;
    g_hdc = GetDC(g_hwnd);

    PIXELFORMATDESCRIPTOR pfd{};
    pfd.nSize = sizeof(pfd); pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA; pfd.cColorBits = 32; pfd.cDepthBits = 24; pfd.cStencilBits = 8;
    int fmt = msaaFmt;
    if (fmt) DescribePixelFormat(g_hdc, fmt, sizeof(pfd), &pfd);
    else fmt = ChoosePixelFormat(g_hdc, &pfd);
    if (!SetPixelFormat(g_hdc, fmt, &pfd)) {
        fmt = ChoosePixelFormat(g_hdc, &pfd);
        SetPixelFormat(g_hdc, fmt, &pfd);
        msaaFmt = 0;
    }
    g_rc = wglCreateContext(g_hdc);
    if (!g_rc || !wglMakeCurrent(g_hdc, g_rc)) {
        MessageBoxW(nullptr, L"OpenGL başlatılamadı. Ekran kartı sürücülerini güncelleyin.", L"YukasuBuildLooker", MB_ICONERROR);
        return 1;
    }
    pglGenBuffers = (PFNGLGENBUFFERS)wglGetProcAddress("glGenBuffers");
    pglBindBuffer = (PFNGLBINDBUFFER)wglGetProcAddress("glBindBuffer");
    pglBufferData = (PFNGLBUFFERDATA)wglGetProcAddress("glBufferData");
    pglDeleteBuffers = (PFNGLDELETEBUFFERS)wglGetProcAddress("glDeleteBuffers");
    if (!pglGenBuffers || !pglBindBuffer || !pglBufferData || !pglDeleteBuffers) {
        pglGenBuffers = (PFNGLGENBUFFERS)wglGetProcAddress("glGenBuffersARB");
        pglBindBuffer = (PFNGLBINDBUFFER)wglGetProcAddress("glBindBufferARB");
        pglBufferData = (PFNGLBUFFERDATA)wglGetProcAddress("glBufferDataARB");
        pglDeleteBuffers = (PFNGLDELETEBUFFERS)wglGetProcAddress("glDeleteBuffersARB");
        if (!pglGenBuffers || !pglBindBuffer || !pglBufferData || !pglDeleteBuffers) pglGenBuffers = nullptr;
    }
    if (auto swap = (PFNWGLSWAPINTERVALEXT)wglGetProcAddress("wglSwapIntervalEXT")) swap(1);
    if (msaaFmt) glEnable(GL_MULTISAMPLE_ARB);
    glDisable(GL_CULL_FACE);
    glShadeModel(GL_SMOOTH);
    glHint(GL_LINE_SMOOTH_HINT, GL_NICEST);
    if (const char* ext = (const char*)glGetString(GL_EXTENSIONS))
        if (strstr(ext, "GL_EXT_texture_filter_anisotropic")) glGetFloatv(0x84FF, &g_maxAniso);
    buildFonts();
    loadSettings();
    loadRecent();
    cleanupOldExe();
    initTextures();
    uploadAtlas();
    {
        RAWINPUTDEVICE rid{0x01, 0x02, 0, g_hwnd};  // fare (FPS modu için ham hareket)
        RegisterRawInputDevices(&rid, 1, sizeof(rid));
    }

    ShowWindow(g_hwnd, show);
    UpdateWindow(g_hwnd);
    RECT rc;
    GetClientRect(g_hwnd, &rc);
    g_w = std::max(1, (int)(rc.right - rc.left));
    g_h = std::max(1, (int)(rc.bottom - rc.top));

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::wstring shotPath;
    int layerReq = -1;
    bool autoDownload = false, forceMenu = false, forceFps = false, updated = false, noUpdateCheck = false;
    int menuPageReq = PAGE_MAIN;
    if (argv) {
        for (int i = 1; i < argc; i++) {
            std::wstring a = argv[i];
            if (a == L"--shot" && i + 1 < argc) shotPath = argv[++i];
            else if (a == L"--materials") g_showMaterials = true;
            else if (a == L"--notex") { g_textures = false; if (g_hasModel) refreshModels(); }
            else if (a == L"--jar" && i + 1 < argc) { if (g_res.open(argv[++i]) && g_hasModel) refreshModels(); }
            else if (a == L"--download") { autoDownload = true; }
            else if (a == L"--exit-after-download") { g_exitAfterDownload = true; }
            else if (a == L"--cam" && i + 3 < argc) {
                g_yaw = (float)_wtof(argv[++i]) * 3.14159265f / 180.f;
                g_pitch = (float)_wtof(argv[++i]) * 3.14159265f / 180.f;
                g_dist *= (float)_wtof(argv[++i]);
                g_dirty = true;
            }
            else if (a == L"--layer" && i + 1 < argc) layerReq = _wtoi(argv[++i]);
            else if (a == L"--menu") forceMenu = true;
            else if (a == L"--settings") { forceMenu = true; menuPageReq = PAGE_SETTINGS; }
            else if (a == L"--fps") forceFps = true;
            else if (a == L"--updated") updated = true;
            else if (a == L"--no-update-check") noUpdateCheck = true;
            else if (a == L"--update-now") g_updateNow = true;
            else if (!a.empty() && a[0] != L'-') loadFile(a);
        }
        LocalFree(argv);
    }
    if (layerReq >= 0 && g_hasModel) { g_singleLayer = true; g_sliceMax = layerReq; applySlice(); }
    if (forceMenu) { g_menu = true; g_menuPage = menuPageReq; }
    if (forceFps && g_hasModel) {
        // Test için: imleci kilitlemeden FPS görünümü (yapının içinden, yerden 2 blok yukarıda)
        float eye[3], right[3], up[3], fwd[3];
        cameraVectors(eye, right, up, fwd);
        g_ex = g_model.sx * 0.5f; g_ey = 2.6f; g_ez = g_model.sz * 0.5f;
        g_fps = true;
        g_pitch = 0.05f;
    }
    if (!shotPath.empty()) {
        // Otomatik test: tek kare çizip BMP kaydeder ve çıkar
        render();
        int w = g_w, h = g_h, stride = (w * 3 + 3) & ~3;
        std::vector<uint8_t> px((size_t)stride * h);
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        glReadBuffer(GL_BACK);
        glReadPixels(0, 0, w, h, GL_BGR_EXT_, GL_UNSIGNED_BYTE, px.data());
        if (FILE* f = _wfopen(shotPath.c_str(), L"wb")) {
            BITMAPFILEHEADER bf{}; BITMAPINFOHEADER bi{};
            bi.biSize = sizeof(bi); bi.biWidth = w; bi.biHeight = h; bi.biPlanes = 1; bi.biBitCount = 24;
            bf.bfType = 0x4D42; bf.bfOffBits = sizeof(bf) + sizeof(bi); bf.bfSize = bf.bfOffBits + (DWORD)px.size();
            fwrite(&bf, sizeof(bf), 1, f); fwrite(&bi, sizeof(bi), 1, f); fwrite(px.data(), 1, px.size(), f);
            fclose(f);
        }
        return 0;
    }
    if (autoDownload) beginDownload();
    else offerDownload(false);
    if (updated) toast(L"Güncelleme tamamlandı: v" APP_VERSION_W);
    if ((g_autoUpdate || g_updateNow) && !noUpdateCheck && !g_exitAfterDownload)
        startUpdateCheck(g_hwnd, WM_UPDATE_EVENT, &g_upd, g_updateNow);

    LARGE_INTEGER freq, last, now;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&last);
    MSG msg;
    for (;;) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) return (int)msg.wParam;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        QueryPerformanceCounter(&now);
        float dt = (float)(now.QuadPart - last.QuadPart) / (float)freq.QuadPart;
        last = now;
        dt = std::min(dt, 0.1f);

        bool active = GetForegroundWindow() == g_hwnd;
        float mvF = 0, mvR = 0, mvU = 0;
        if (g_fps && (g_rawDx || g_rawDy)) {
            float k = 0.0022f * g_mouseSens;
            g_yaw -= g_rawDx * k;
            g_pitch += g_rawDy * k;
            g_pitch = std::max(-1.55f, std::min(1.55f, g_pitch));
            g_rawDx = g_rawDy = 0;
            g_dirty = true;
        }
        if (active && !g_menu) {
            if (GetAsyncKeyState('W') & 0x8000) mvF += 1;
            if (GetAsyncKeyState('S') & 0x8000) mvF -= 1;
            if (GetAsyncKeyState('D') & 0x8000) mvR += 1;
            if (GetAsyncKeyState('A') & 0x8000) mvR -= 1;
            if (GetAsyncKeyState(VK_SPACE) & 0x8000) mvU += 1;
            if (GetAsyncKeyState(VK_SHIFT) & 0x8000) mvU -= 1;
            if (GetAsyncKeyState(VK_CONTROL) & 0x8000) { /* hız çarpanı aşağıda */ }
        }
        bool moving = (mvF != 0 || mvR != 0 || mvU != 0) && !(g_dragL || g_dragR);
        if (moving && g_fps) {
            float speed = g_fpsSpeed * dt;
            if (GetAsyncKeyState(VK_CONTROL) & 0x8000) speed *= 3.f;
            float fx = -sinf(g_yaw), fz = -cosf(g_yaw);   // yatay ileri
            float rx = cosf(g_yaw), rz = -sinf(g_yaw);
            float len = sqrtf(mvF * mvF + mvR * mvR);
            if (len > 1.f) { mvF /= len; mvR /= len; }
            g_ex += (fx * mvF + rx * mvR) * speed;
            g_ez += (fz * mvF + rz * mvR) * speed;
            g_ey += mvU * speed;
            g_dirty = true;
        } else if (moving) {
            float speed = std::max(8.f, g_dist * 0.9f) * dt;
            if (GetAsyncKeyState(VK_CONTROL) & 0x8000) speed *= 3.f;
            float fx = -sinf(g_yaw), fz = -cosf(g_yaw);
            float rx = cosf(g_yaw), rz = -sinf(g_yaw);
            g_tx += (fx * mvF + rx * mvR) * speed;
            g_tz += (fz * mvF + rz * mvR) * speed;
            g_ty += mvU * speed;
            g_dirty = true;
        }
        if (g_dirty) {
            g_dirty = false;
            present();
        } else if (!moving) {
            WaitMessage();
            QueryPerformanceCounter(&last);
        }
    }
}
