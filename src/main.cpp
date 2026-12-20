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
#include <shlobj.h>
#include <commdlg.h>
#include <GL/gl.h>
#include <GL/glu.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "download.hpp"
#include "gfx.hpp"
#include "keys.hpp"
#include "scene.hpp"
#include "update.hpp"
#include "version.hpp"

#define WM_DOWNLOAD_DONE (WM_APP + 1)
#define WM_UPDATE_EVENT (WM_APP + 2)
#define WM_LOADER (WM_APP + 3)
#define WM_MESH (WM_APP + 4)
#define GL_BGR_EXT_ 0x80E0
static const ULONG_PTR COPYDATA_OPEN = 0x59424C31;  // "YBL1": başka örnekten gelen dosya listesi
static const wchar_t* WND_CLASS = L"YukasuBuildLooker";

// ---------------------------------------------------------------- Durum
struct Camera {
    float yaw = 0.7854f, pitch = 0.55f, dist = 30.f;
    float tx = 0, ty = 0, tz = 0;   // yörünge merkezi
    float ex = 0, ey = 0, ez = 0;   // FPS göz konumu
};

struct Chunk {
    Mesh opaque, trans;
    uint32_t epoch = 0, queuedEpoch = 0;   // 0 = yok
    SliceKey key, queuedKey;
};

struct Doc {
    enum State { WAITING, READY, FAILED };
    int id = 0;
    State state = WAITING;
    std::wstring path, title;
    std::string error;
    FILETIME mtime{};
    std::shared_ptr<const DocData> data;
    std::shared_ptr<const ModelSet> set;
    uint32_t setTag = ~0u, epoch = 0;
    bool building = false;                 // palet yeniden üretiliyor
    std::vector<Chunk> chunks;
    int usedChunks = 0, pending = 0;       // görünür parça / henüz hazır olmayan
    std::vector<Material> materials;
    Camera cam;
    int sliceMin = 0, sliceMax = 0;
    bool single = false, thumbDone = false, everComplete = false;
    int matScroll = 0;
    double loadMs = 0;
    std::chrono::steady_clock::time_point openedAt;
    double firstMs = 0, totalMs = 0;       // ilk parça / tamamı görünene kadar
};

static HWND g_hwnd;
static HDC g_hdc;
static int g_w = 1280, g_h = 800;
static std::vector<std::unique_ptr<Doc>> g_docs;
static int g_active = -1;                  // -1 = Home sekmesi
static int g_lastDocId = 0, g_nextId = 1;
static Loader g_loader;
static MeshPool g_pool;
static std::deque<MeshResult> g_ready;     // ekran kartına yüklenmeyi bekleyen parçalar
static GLuint g_atlasTex = 0;
static bool g_resOpen = false, g_resTried = false;
static double g_jarMs = 0;
static std::wstring g_resVersionName;
static DownloadState g_dl;
static bool g_exitAfterDownload = false, g_hideTexNotice = false;
static const float FOV = 50.f;

// Ayarlar
struct Quality { int msaa, aniso, ao, scale; };
static const Quality PRESETS[4] = {{0, 1, 0, 75}, {2, 4, 1, 100}, {4, 8, 1, 100}, {4, 16, 1, 150}};
static const wchar_t* PRESET_NAMES[4] = {L"Düşük", L"Orta", L"Yüksek", L"Ultra"};
static Quality g_q = PRESETS[2];
static int g_theme = 0;
static bool g_showGrid = true, g_showHelp = true, g_autoUpdate = true;
static float g_mouseSens = 1.0f, g_fpsSpeed = 10.f;
static bool g_persist = true;              // test modunda diske yazma

static bool g_showMaterials = false, g_fps = false;
static bool g_dragL = false, g_dragR = false;
static int g_lastMx = 0, g_lastMy = 0;
static long g_rawDx = 0, g_rawDy = 0;
static bool g_dirty = true, g_sceneDirty = true, g_animating = false;
static SceneTarget g_target;
static std::wstring g_toast;
static bool g_toastBad = false;
static ULONGLONG g_toastUntil = 0;
static bool g_fullscreen = false;
static WINDOWPLACEMENT g_prevPlacement = {sizeof(WINDOWPLACEMENT), 0, 0, {}, {}, {}};
static double g_drawMs = 0;
static int g_drawnChunks = 0;

// Arayüz
enum Page { PAGE_HOME, PAGE_SETTINGS, PAGE_KEYS };
static int g_page = PAGE_HOME;
static float g_scroll = 0, g_tabScroll = 0;
static int g_contentH = 0;
static bool g_tabReveal = false;
static int g_mouseX = -1, g_mouseY = -1;
static float g_dt = 0.016f, g_time = 0;
struct Hit { int x, y, w, h, id; };
static std::vector<Hit> g_hits;
static RECT g_clip{};
static std::unordered_map<int, float> g_hover;
struct Recent { std::wstring path; bool exists = true; GLuint thumb = 0; bool loaded = false; };
static std::vector<Recent> g_recent;
static const size_t MAX_RECENT = 12;
static bool g_assoc = false;               // .schem dosyaları bu programla mı açılıyor

enum Id {
    B_NONE, B_OPEN, B_HOME, B_NEWTAB, B_GEAR, B_NAV0 = 10, B_RECENT_CLEAR = 20, B_UPDATE, B_TEX_DOWNLOAD, B_TEX_DISMISS,
    B_SET_TEX, B_SET_GRID, B_SET_HELP, B_SET_AUTOUPD, B_SENS_MINUS, B_SENS_PLUS, B_SPEED_MINUS, B_SPEED_PLUS,
    B_SET_JAR, B_SET_DOWNLOAD, B_SET_AO, B_ASSOC, B_CLOSE_CURRENT, B_RETRY, B_SET_KEYS, B_KEYS_RESET,
    B_THEME0 = 60, B_PRESET0 = 70, B_MSAA0 = 80, B_ANISO0 = 90, B_SCALE0 = 100,
    B_RECENT0 = 200, B_RECENTX0 = 300, B_KEY0 = 400, B_KEYR0 = 450, B_TAB0 = 1000, B_TABX0 = 100000
};

// Kısayol atama
static int g_capture = AC_NONE;            // yeni tuşu beklenen işlem
static WPARAM g_swallow = 0;               // az önce atanan tuş: basılı kaldıkça çalışmasın
static ULONGLONG g_resetArmed = 0;         // "hepsini sıfırla" ikinci tıklamayı bekliyor

// Güncelleme
static UpdateState g_upd;
static bool g_updFromDownload = false, g_updateNow = false;

static void openPaths(const std::vector<std::wstring>& paths);
static void activate(int idx);

// ---------------------------------------------------------------- Yardımcılar
static std::wstring widen(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}
static std::string narrow(const std::wstring& w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}
static std::wstring fmtNum(uint64_t v) {
    std::wstring s = std::to_wstring(v);
    for (int i = (int)s.size() - 3; i > 0; i -= 3) s.insert((size_t)i, L".");
    return s;
}
static std::wstring fileNameOf(const std::wstring& p) {
    size_t sl = p.find_last_of(L"\\/");
    return sl == std::wstring::npos ? p : p.substr(sl + 1);
}
static std::wstring dirOf(const std::wstring& p) {
    size_t sl = p.find_last_of(L"\\/");
    return sl == std::wstring::npos ? L"" : p.substr(0, sl);
}
static std::wstring extOf(const std::wstring& p) {
    std::wstring n = fileNameOf(p);
    size_t d = n.find_last_of(L'.');
    std::wstring e = d == std::wstring::npos ? L"" : n.substr(d + 1);
    for (wchar_t& c : e) c = (wchar_t)towlower(c);
    return e;
}
static std::wstring fullPath(const std::wstring& p) {
    std::vector<wchar_t> b(32768);
    DWORD n = GetFullPathNameW(p.c_str(), (DWORD)b.size(), b.data(), nullptr);
    return n && n < b.size() ? std::wstring(b.data(), n) : p;
}
static FILETIME fileTime(const std::wstring& p) {
    WIN32_FILE_ATTRIBUTE_DATA a{};
    GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &a);
    return a.ftLastWriteTime;
}
static bool fileExists(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
static std::wstring dataFile(const wchar_t* name) {
    std::wstring d = appDataDir();
    return d.empty() ? L"" : d + L"\\" + name;
}
static std::string readAll(const std::wstring& p) {
    std::string all;
    FILE* f = p.empty() ? nullptr : _wfopen(p.c_str(), L"rb");
    if (!f) return all;
    char buf[8192];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) all.append(buf, n);
    fclose(f);
    return all;
}
static void writeAll(const std::wstring& p, const std::string& s) {
    if (!g_persist || p.empty()) return;
    if (FILE* f = _wfopen(p.c_str(), L"wb")) { fwrite(s.data(), 1, s.size(), f); fclose(f); }
}
// Her biçimin kendi rengi var; arayüzün tamamı mavi olmasın
static uint32_t formatColor(const std::wstring& path) {
    std::wstring e = extOf(path);
    if (e == L"schem") return 0x35A566;
    if (e == L"litematic") return 0x9266D9;
    if (e == L"bp") return 0xDD8034;
    if (e == L"schematic") return 0xB8921F;
    if (e == L"nbt") return 0x239C9C;
    return 0x7A8290;
}

static void sceneChanged() { g_sceneDirty = g_dirty = true; }

static void toast(const std::wstring& t, bool bad = false) {
    g_toast = t;
    g_toastBad = bad;
    g_toastUntil = GetTickCount64() + (bad ? 6000 : 3500);
    SetTimer(g_hwnd, 1, bad ? 6100 : 3600, nullptr);
    g_dirty = true;
}

static Doc* activeDoc() { return g_active >= 0 && g_active < (int)g_docs.size() ? g_docs[(size_t)g_active].get() : nullptr; }
static Doc* readyDoc() { Doc* d = activeDoc(); return d && d->state == Doc::READY ? d : nullptr; }
static Doc* findDoc(int id) {
    for (auto& d : g_docs) if (d->id == id) return d.get();
    return nullptr;
}
static int tabBarH() { return g_fps ? 0 : px(44); }
static int viewH() { return std::max(1, g_h - tabBarH()); }

// ---------------------------------------------------------------- Ayarlar
static void loadSettings() {
    std::wstring p = dataFile(L"settings.ini");
    keysLoad(p);
    if (p.empty()) return;
    auto geti = [&](const wchar_t* k, int def) { return (int)GetPrivateProfileIntW(L"ayarlar", k, def, p.c_str()); };
    auto getf = [&](const wchar_t* k, float def) {
        wchar_t b[64];
        GetPrivateProfileStringW(L"ayarlar", k, L"", b, 64, p.c_str());
        return b[0] ? (float)_wtof(b) : def;
    };
    g_loader.textures = geti(L"dokular", 1) != 0;
    g_theme = std::max(0, std::min(2, geti(L"tema", geti(L"koyu_arka_plan", 1) ? 0 : 1)));
    g_showGrid = geti(L"izgara", 1) != 0;
    g_showHelp = geti(L"yardim", 1) != 0;
    g_autoUpdate = geti(L"guncelleme_denetle", 1) != 0;
    g_mouseSens = std::max(0.1f, std::min(5.f, getf(L"fare_hassasiyeti", 1.0f)));
    g_fpsSpeed = std::max(1.f, std::min(200.f, getf(L"fps_hiz", 10.f)));
    g_q.msaa = std::max(0, std::min(8, geti(L"kenar_yumusatma", g_q.msaa)));
    g_q.aniso = std::max(1, std::min(16, geti(L"doku_filtre", g_q.aniso)));
    g_q.ao = geti(L"golgeleme", g_q.ao) != 0;
    g_q.scale = std::max(50, std::min(150, geti(L"cozunurluk", g_q.scale)));
    T = &THEMES[g_theme];
}

static void saveSettings() {
    std::wstring p = dataFile(L"settings.ini");
    if (p.empty() || !g_persist) return;
    auto put = [&](const wchar_t* k, const std::wstring& v) { WritePrivateProfileStringW(L"ayarlar", k, v.c_str(), p.c_str()); };
    auto putf = [&](const wchar_t* k, float v) { wchar_t b[64]; swprintf(b, 64, L"%.2f", v); put(k, b); };
    put(L"dokular", g_loader.textures ? L"1" : L"0");
    put(L"tema", std::to_wstring(g_theme));
    put(L"izgara", g_showGrid ? L"1" : L"0");
    put(L"yardim", g_showHelp ? L"1" : L"0");
    put(L"guncelleme_denetle", g_autoUpdate ? L"1" : L"0");
    putf(L"fare_hassasiyeti", g_mouseSens);
    putf(L"fps_hiz", g_fpsSpeed);
    put(L"kenar_yumusatma", std::to_wstring(g_q.msaa));
    put(L"doku_filtre", std::to_wstring(g_q.aniso));
    put(L"golgeleme", std::to_wstring(g_q.ao));
    put(L"cozunurluk", std::to_wstring(g_q.scale));
    keysSave(p);
}

static void applyTitleBarTheme() {
    static auto set = (HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD))(void*)GetProcAddress(LoadLibraryW(L"dwmapi.dll"), "DwmSetWindowAttribute");
    if (!set) return;
    BOOL dark = T->dark;
    if (FAILED(set(g_hwnd, 20, &dark, sizeof(dark)))) set(g_hwnd, 19, &dark, sizeof(dark));
    COLORREF cap = RGB(T->side >> 16 & 255, T->side >> 8 & 255, T->side & 255);
    set(g_hwnd, 35, &cap, sizeof(cap));  // Windows 11: başlık çubuğu sekmelerle aynı renk
}

static void setTheme(int i) {
    g_theme = i;
    T = &THEMES[i];
    applyTitleBarTheme();
    saveSettings();
    sceneChanged();
}

// ---------------------------------------------------------------- Son açılanlar ve önizlemeler
static const int THUMB_W = 320, THUMB_H = 180;

static std::wstring thumbPath(const std::wstring& path) {
    uint64_t h = 1469598103934665603ull;
    for (wchar_t c : path) { h ^= (uint64_t)towlower(c); h *= 1099511628211ull; }
    std::wstring d = dataFile(L"onizleme");
    if (d.empty()) return L"";
    if (g_persist) CreateDirectoryW(d.c_str(), nullptr);
    wchar_t b[32];
    swprintf(b, 32, L"\\%016llx.rgb", (unsigned long long)h);
    return d + b;
}

static void dropThumb(Recent& r) {
    if (r.thumb) glDeleteTextures(1, &r.thumb);
    r.thumb = 0;
    r.loaded = false;
}

static void ensureThumb(Recent& r) {
    if (r.loaded) return;
    r.loaded = true;
    std::string d = readAll(thumbPath(r.path));
    if (d.size() != (size_t)THUMB_W * THUMB_H * 3) return;
    glGenTextures(1, &r.thumb);
    glBindTexture(GL_TEXTURE_2D, r.thumb);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, THUMB_W, THUMB_H, 0, GL_RGB, GL_UNSIGNED_BYTE, d.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
}

static void loadRecent() {
    std::string all = readAll(dataFile(L"recent.txt"));
    size_t s = 0;
    while (s < all.size() && g_recent.size() < MAX_RECENT) {
        size_t e = all.find('\n', s);
        if (e == std::string::npos) e = all.size();
        std::string line = all.substr(s, e - s);
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (!line.empty()) { Recent r; r.path = widen(line); g_recent.push_back(r); }
        s = e + 1;
    }
}
static void saveRecent() {
    std::string s;
    for (auto& r : g_recent) s += narrow(r.path) + "\n";
    writeAll(dataFile(L"recent.txt"), s);
}
static void addRecent(const std::wstring& path) {
    if (!g_persist) return;
    Recent n;
    n.path = path;
    for (size_t i = 0; i < g_recent.size(); i++)
        if (_wcsicmp(g_recent[i].path.c_str(), path.c_str()) == 0) { n = g_recent[i]; g_recent.erase(g_recent.begin() + (ptrdiff_t)i); break; }
    n.exists = true;
    g_recent.insert(g_recent.begin(), n);
    while (g_recent.size() > MAX_RECENT) {
        dropThumb(g_recent.back());
        DeleteFileW(thumbPath(g_recent.back().path).c_str());
        g_recent.pop_back();
    }
    saveRecent();
}
static void removeRecent(size_t i) {
    dropThumb(g_recent[i]);
    if (g_persist) DeleteFileW(thumbPath(g_recent[i].path).c_str());
    g_recent.erase(g_recent.begin() + (ptrdiff_t)i);
    saveRecent();
}

// ---------------------------------------------------------------- Kamera
static void fitCamera(Doc& d) {
    if (!d.data) return;
    const Model& m = d.data->model;
    Camera& c = d.cam;
    c.tx = m.sx * 0.5f; c.ty = m.sy * 0.4f; c.tz = m.sz * 0.5f;
    float r = 0.5f * sqrtf((float)m.sx * m.sx + (float)m.sy * m.sy + (float)m.sz * m.sz);
    c.dist = std::max(6.f, r / tanf(FOV * 0.5f * 3.14159265f / 180.f) * 1.05f);
    c.yaw = 0.7854f;
    c.pitch = 0.55f;
    sceneChanged();
}

static void cameraVectors(const Camera& c, bool fps, float eye[3], float right[3], float up[3], float fwd[3]) {
    float cp = cosf(c.pitch), sp = sinf(c.pitch);
    fwd[0] = -cp * sinf(c.yaw); fwd[1] = -sp; fwd[2] = -cp * cosf(c.yaw);
    if (fps) { eye[0] = c.ex; eye[1] = c.ey; eye[2] = c.ez; }
    else { eye[0] = c.tx - c.dist * fwd[0]; eye[1] = c.ty - c.dist * fwd[1]; eye[2] = c.tz - c.dist * fwd[2]; }
    right[0] = cosf(c.yaw); right[1] = 0; right[2] = -sinf(c.yaw);
    up[0] = right[1] * fwd[2] - right[2] * fwd[1];
    up[1] = right[2] * fwd[0] - right[0] * fwd[2];
    up[2] = right[0] * fwd[1] - right[1] * fwd[0];
}

static void exitFps() {
    if (!g_fps) return;
    if (Doc* d = activeDoc()) {
        float eye[3], right[3], up[3], fwd[3];
        Camera& c = d->cam;
        cameraVectors(c, true, eye, right, up, fwd);
        c.dist = std::max(4.f, std::min(c.dist, 40.f));  // aynı görüşü koru
        c.tx = eye[0] + fwd[0] * c.dist; c.ty = eye[1] + fwd[1] * c.dist; c.tz = eye[2] + fwd[2] * c.dist;
    }
    g_fps = false;
    ClipCursor(nullptr);
    while (ShowCursor(TRUE) < 0) {}
    sceneChanged();
}

static void enterFps() {
    Doc* d = readyDoc();
    if (!d || g_fps) return;
    float eye[3], right[3], up[3], fwd[3];
    cameraVectors(d->cam, false, eye, right, up, fwd);
    d->cam.ex = eye[0]; d->cam.ey = eye[1]; d->cam.ez = eye[2];
    g_fps = true;
    g_dragL = g_dragR = false;
    ReleaseCapture();
    g_rawDx = g_rawDy = 0;
    POINT c{g_w / 2, g_h / 2};
    ClientToScreen(g_hwnd, &c);
    SetCursorPos(c.x, c.y);
    RECT clip{c.x - 1, c.y - 1, c.x + 1, c.y + 1};
    ClipCursor(&clip);
    while (ShowCursor(FALSE) >= 0) {}
    sceneChanged();
}

// ---------------------------------------------------------------- Parça yönetimi
static SliceKey desiredKey(const Doc& d, int cy) {
    SliceKey k;
    k.lo = std::max(cy * CHUNK, d.sliceMin);
    k.hi = std::min(std::min(cy * CHUNK + CHUNK - 1, d.data->model.sy - 1), d.sliceMax);
    if (k.empty()) { k = SliceKey(); return k; }
    k.below = k.lo > d.sliceMin;
    k.above = k.hi < d.sliceMax;
    return k;
}

static void releaseMeshes(Doc& d) {
    for (Chunk& c : d.chunks) { c.opaque.release(); c.trans.release(); c.epoch = c.queuedEpoch = 0; }
}

static void cancelMeshQueue() {
    for (const MeshJob& j : g_pool.clearQueue())
        if (Doc* d = findDoc(j.docId))
            if (j.chunk < (int)d->chunks.size()) d->chunks[(size_t)j.chunk].queuedEpoch = 0;
}

static void uploadAtlas() {
    std::lock_guard<std::mutex> lk(g_loader.resMtx);
    Resources& r = g_loader.res;
    if (!g_atlasTex) glGenTextures(1, &g_atlasTex);
    else if (!r.atlasDirty()) return;
    glBindTexture(GL_TEXTURE_2D, g_atlasTex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    for (int l = 0; l < Resources::LEVELS; l++)
        glTexImage2D(GL_TEXTURE_2D, l, GL_RGBA8, Resources::ATLAS >> l, Resources::ATLAS >> l, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                     r.atlasLevel(l).data());
    glTexParameteri(GL_TEXTURE_2D, 0x813C /*BASE_LEVEL*/, 0);
    glTexParameteri(GL_TEXTURE_2D, 0x813D /*MAX_LEVEL*/, Resources::LEVELS - 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F /*CLAMP_TO_EDGE*/);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
    r.clearDirty();
}

static double sinceOpen(const Doc& d) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - d.openedAt).count();
}

// Hazır parçaları ekran kartına yükler (kare başına süre sınırıyla) ve sıradaki parçaları,
// kameraya en yakından başlayarak, çekirdeklere dağıtır.
static void pumpMeshes() {
    g_pool.takeResults(g_ready);
    auto t0 = std::chrono::steady_clock::now();
    while (!g_ready.empty()) {
        MeshResult r = std::move(g_ready.front());
        g_ready.pop_front();
        Doc* d = findDoc(r.docId);
        if (!d || r.epoch != d->epoch || r.chunk >= (int)d->chunks.size()) continue;
        Chunk& c = d->chunks[(size_t)r.chunk];
        if (c.queuedEpoch != r.epoch || !(c.queuedKey == r.key)) continue;
        c.opaque.upload(r.opaque);
        c.trans.upload(r.trans);
        c.epoch = r.epoch; c.key = r.key; c.queuedEpoch = 0;
        if (d->firstMs == 0 && c.opaque.count) d->firstMs = sinceOpen(*d);
        if (d == activeDoc()) sceneChanged();
        if (std::chrono::steady_clock::now() - t0 > std::chrono::milliseconds(6)) break;
    }

    Doc* d = readyDoc();
    if (!d) return;
    if (d->setTag != g_loader.tag() && !d->building) {  // doku açıldı/kapandı ya da jar değişti
        d->building = true;
        LoadJob j;
        j.type = LoadJob::BUILD_SET; j.docId = d->id; j.data = d->data;
        g_loader.push(std::move(j), true);
    }
    int prevPending = d->pending;
    d->pending = d->usedChunks = 0;
    bool stale = d->building && (d->setTag >> 1) != g_loader.resVersion && d->set->textured;
    struct Cand { float dist; int i; };
    static std::vector<Cand> cand;
    cand.clear();
    float eye[3], rt[3], up[3], fw[3];
    cameraVectors(d->cam, g_fps, eye, rt, up, fw);
    const DocData& dd = *d->data;
    for (int cy = 0, i = 0; cy < dd.ncy; cy++) {
        SliceKey want = desiredKey(*d, cy);
        for (int cz = 0; cz < dd.ncz; cz++)
            for (int cx = 0; cx < dd.ncx; cx++, i++) {
                if (want.empty() || !dd.chunkUsed[(size_t)i]) continue;
                d->usedChunks++;
                const Chunk& c = d->chunks[(size_t)i];
                if (c.epoch == d->epoch && c.key == want) continue;
                d->pending++;
                if (stale || (c.queuedEpoch == d->epoch && c.queuedKey == want)) continue;
                float dx = (cx + 0.5f) * CHUNK - eye[0], dy = (cy + 0.5f) * CHUNK - eye[1], dz = (cz + 0.5f) * CHUNK - eye[2];
                cand.push_back({dx * dx + dy * dy + dz * dz, i});
            }
    }
    int room = g_pool.workers() * 8 - g_pool.outstanding() - (int)g_ready.size();
    if (room > 0 && !cand.empty()) {
        size_t n = std::min(cand.size(), (size_t)room);
        std::partial_sort(cand.begin(), cand.begin() + (ptrdiff_t)n, cand.end(), [](const Cand& a, const Cand& b) { return a.dist < b.dist; });
        std::vector<MeshJob> jobs;
        for (size_t k = 0; k < n; k++) {
            MeshJob j;
            j.docId = d->id; j.chunk = cand[k].i; j.epoch = d->epoch;
            j.key = desiredKey(*d, cand[k].i / (dd.ncx * dd.ncz));
            j.sliceMin = d->sliceMin; j.sliceMax = d->sliceMax; j.ao = g_q.ao != 0;
            j.data = d->data; j.set = d->set;
            Chunk& c = d->chunks[(size_t)j.chunk];
            c.queuedEpoch = d->epoch; c.queuedKey = j.key;
            jobs.push_back(std::move(j));
        }
        g_pool.push(jobs);
    }
    if (d->pending != prevPending) g_dirty = true;
    if (!d->pending && !d->everComplete) { d->everComplete = true; d->totalMs = sinceOpen(*d); g_dirty = true; }
}

static void applySlice(Doc& d) {
    int top = d.data->model.sy - 1;
    d.sliceMax = std::max(0, std::min(top, d.sliceMax));
    d.sliceMin = d.single ? d.sliceMax : 0;
    sceneChanged();
}

static bool busy() {
    if (g_loader.busy() || g_pool.outstanding() > 0 || !g_ready.empty()) return true;
    Doc* d = readyDoc();
    return d && (d->pending || d->building);
}

// ---------------------------------------------------------------- Sahne çizimi
static void drawGridAndBounds(const Doc& d) {
    const Model& m = d.data->model;
    auto c4 = [](uint32_t c, int a) { glColor4ub(c >> 16 & 255, c >> 8 & 255, c & 255, (GLubyte)a); };
    glLineWidth(1.0f);
    glBegin(GL_LINES);
    c4(T->grid, 150);
    int step = std::max(1, std::max(m.sx, m.sz) / 128);
    for (int x = 0; x <= m.sx; x += step) { glVertex3f((float)x, 0.f, 0.f); glVertex3f((float)x, 0.f, (float)m.sz); }
    for (int z = 0; z <= m.sz; z += step) { glVertex3f(0.f, 0.f, (float)z); glVertex3f((float)m.sx, 0.f, (float)z); }
    c4(T->warn, 190);
    float X = (float)m.sx, Y = (float)m.sy, Z = (float)m.sz;
    float e[12][6] = {{0, 0, 0, X, 0, 0}, {0, 0, Z, X, 0, Z}, {0, Y, 0, X, Y, 0}, {0, Y, Z, X, Y, Z},
                      {0, 0, 0, 0, Y, 0}, {X, 0, 0, X, Y, 0}, {0, 0, Z, 0, Y, Z}, {X, 0, Z, X, Y, Z},
                      {0, 0, 0, 0, 0, Z}, {X, 0, 0, X, 0, Z}, {0, Y, 0, 0, Y, Z}, {X, Y, 0, X, Y, Z}};
    for (auto& l : e) { glVertex3f(l[0], l[1], l[2]); glVertex3f(l[3], l[4], l[5]); }
    if (d.sliceMax < m.sy - 1 || d.single) {
        float yy = (float)d.sliceMax + 1.f;
        c4(T->accentHi, 230);
        glVertex3f(0, yy, 0); glVertex3f(X, yy, 0); glVertex3f(X, yy, 0); glVertex3f(X, yy, Z);
        glVertex3f(X, yy, Z); glVertex3f(0, yy, Z); glVertex3f(0, yy, Z); glVertex3f(0, yy, 0);
    }
    glEnd();
    glLineWidth(3.0f);  // eksenler: X kırmızı, Y yeşil, Z mavi
    glBegin(GL_LINES);
    float al = std::max(3.f, std::min(X, Z) * 0.25f);
    glColor3ub(230, 70, 70); glVertex3f(0, 0.01f, 0); glVertex3f(al, 0.01f, 0);
    glColor3ub(70, 120, 240); glVertex3f(0, 0.01f, 0); glVertex3f(0, 0.01f, al);
    glColor3ub(80, 210, 90); glVertex3f(0, 0, 0); glVertex3f(0, al, 0);
    glEnd();
    glLineWidth(1.0f);
}

struct Frustum {
    float p[6][4];
    void fromGl() {
        float P[16], M[16], C[16];
        glGetFloatv(GL_PROJECTION_MATRIX, P);
        glGetFloatv(GL_MODELVIEW_MATRIX, M);
        for (int c = 0; c < 4; c++)
            for (int r = 0; r < 4; r++) {
                C[c * 4 + r] = 0;
                for (int k = 0; k < 4; k++) C[c * 4 + r] += P[k * 4 + r] * M[c * 4 + k];
            }
        for (int i = 0; i < 6; i++)
            for (int c = 0; c < 4; c++) p[i][c] = C[c * 4 + 3] + (i & 1 ? -1.f : 1.f) * C[c * 4 + i / 2];
    }
    bool box(const float lo[3], const float hi[3]) const {
        for (auto& q : p)
            if (q[0] * (q[0] > 0 ? hi[0] : lo[0]) + q[1] * (q[1] > 0 ? hi[1] : lo[1]) + q[2] * (q[2] > 0 ? hi[2] : lo[2]) + q[3] < 0)
                return false;
        return true;
    }
};

static void renderScene(const Doc& d, const Camera& cam, bool fps, int vx, int vy, int vw, int vh, bool grid) {
    glDisable(GL_SCISSOR_TEST);
    glViewport(vx, vy, vw, vh);
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glDisable(GL_DEPTH_TEST); glDisable(GL_TEXTURE_2D); glDisable(GL_BLEND);
    glBegin(GL_QUADS);
    auto c3 = [](uint32_t c) { glColor3ub(c >> 16 & 255, c >> 8 & 255, c & 255); };
    c3(T->viewBottom); glVertex2f(-1, -1); glVertex2f(1, -1);
    c3(T->viewTop); glVertex2f(1, 1); glVertex2f(-1, 1);
    glEnd();

    const DocData& dd = *d.data;
    const Model& m = dd.model;
    float maxDim = (float)std::max(m.sx, std::max(m.sy, m.sz));
    float nearZ = fps ? 0.05f : std::max(0.05f, cam.dist * 0.01f);
    float farZ = fps ? maxDim * 4.f + 300.f : cam.dist * 4.f + maxDim * 4.f + 100.f;
    glMatrixMode(GL_PROJECTION);
    gluPerspective(fps ? 70.f : FOV, (double)vw / vh, nearZ, farZ);
    glMatrixMode(GL_MODELVIEW);
    float eye[3], right[3], up[3], fwd[3];
    cameraVectors(cam, fps, eye, right, up, fwd);
    gluLookAt(eye[0], eye[1], eye[2], eye[0] + fwd[0], eye[1] + fwd[1], eye[2] + fwd[2], up[0], up[1], up[2]);
    Frustum fr;
    fr.fromGl();

    // Görünen parçalar: opaklar yakından uzağa (gizli pikseller boyanmasın), saydamlar uzaktan yakına
    struct Vis { float dist; const Chunk* c; };
    static std::vector<Vis> vis;
    vis.clear();
    for (int cy = 0, i = 0; cy < dd.ncy; cy++) {
        SliceKey want = desiredKey(d, cy);
        for (int cz = 0; cz < dd.ncz; cz++)
            for (int cx = 0; cx < dd.ncx; cx++, i++) {
                const Chunk& c = d.chunks[(size_t)i];
                if (want.empty() || (!c.opaque.count && !c.trans.count)) continue;
                float lo[3] = {cx * (float)CHUNK - 1, cy * (float)CHUNK - 1, cz * (float)CHUNK - 1};
                float hi[3] = {lo[0] + CHUNK + 2, lo[1] + CHUNK + 2, lo[2] + CHUNK + 2};
                if (!fr.box(lo, hi)) continue;
                float dx = lo[0] + CHUNK / 2 - eye[0], dy = lo[1] + CHUNK / 2 - eye[1], dz = lo[2] + CHUNK / 2 - eye[2];
                vis.push_back({dx * dx + dy * dy + dz * dz, &c});
            }
    }
    std::sort(vis.begin(), vis.end(), [](const Vis& a, const Vis& b) { return a.dist < b.dist; });
    g_drawnChunks = (int)vis.size();

    auto begin = [] {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, g_atlasTex);
        if (glMaxAniso() > 1.f) glTexParameterf(GL_TEXTURE_2D, 0x84FE, std::min((float)g_q.aniso, glMaxAniso()));
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glMatrixMode(GL_TEXTURE); glLoadIdentity();
        glScalef(1.f / (Resources::ATLAS * UV_SCALE), 1.f / (Resources::ATLAS * UV_SCALE), 1.f);
        glMatrixMode(GL_MODELVIEW);
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glEnableClientState(GL_COLOR_ARRAY);
        glEnable(GL_ALPHA_TEST);
    };
    auto end = [] {
        glDisable(GL_ALPHA_TEST);
        glDisableClientState(GL_COLOR_ARRAY);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        glDisableClientState(GL_VERTEX_ARRAY);
        glDisable(GL_TEXTURE_2D);
        glMatrixMode(GL_TEXTURE); glLoadIdentity();
        glMatrixMode(GL_MODELVIEW);
    };
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    begin();
    glAlphaFunc(GL_GREATER, 0.35f);
    for (const Vis& v : vis) v.c->opaque.draw();
    end();
    glEnable(GL_BLEND);
    if (grid) drawGridAndBounds(d);
    glDepthMask(GL_FALSE);
    begin();
    glAlphaFunc(GL_GREATER, 0.01f);
    for (auto it = vis.rbegin(); it != vis.rend(); ++it) it->c->trans.draw();
    end();
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
}

// Son açılanlar için küçük önizleme: yapı ilk kez tamamen hazır olunca bir kare çizilip saklanır
static void captureThumb(Doc& d) {
    d.thumbDone = true;
    if (!g_persist || !glHasFbo()) return;
    SceneTarget t;
    if (!t.ensure(THUMB_W * 2, THUMB_H * 2, 4)) return;
    t.bind();
    Doc view;  // varsayılan açıdan, tüm katmanlarla
    view.data = d.data;
    fitCamera(view);
    view.cam.dist *= 0.95f;
    renderScene(d, view.cam, false, 0, 0, t.w, t.h, false);
    t.resolve();
    std::vector<uint8_t> big;
    t.readRgb(big);
    t.release();
    std::string s((size_t)THUMB_W * THUMB_H * 3, 0);
    for (int y = 0; y < THUMB_H; y++)
        for (int x = 0; x < THUMB_W * 3; x++) {
            size_t a = ((size_t)y * 2 * THUMB_W * 2) * 3 + (size_t)(x / 3) * 6 + x % 3, b = a + THUMB_W * 6;
            s[((size_t)y * THUMB_W) * 3 + x] = (char)((big[a] + big[a + 3] + big[b] + big[b + 3]) / 4);
        }
    writeAll(thumbPath(d.path), s);
    for (auto& r : g_recent) if (_wcsicmp(r.path.c_str(), d.path.c_str()) == 0) dropThumb(r);
}

// ---------------------------------------------------------------- Arayüz parçaları
enum { IC_HOME = 0xE80F, IC_GEAR = 0xE713, IC_OPEN = 0xE8E5, IC_CLOSE = 0xE8BB, IC_ADD = 0xE710, IC_SYNC = 0xE895,
       IC_KEYS = 0xE765, IC_FOLDER = 0xE8B7, IC_DOWNLOAD = 0xE896, IC_PICTURE = 0xE8B9, IC_ERROR = 0xE783, IC_MINUS = 0xE738, IC_UNDO = 0xE7A7 };
static std::wstring icon(int c) { return std::wstring(1, (wchar_t)c); }

static void setClip(int x, int y, int w, int h) { g_clip = {x, y, x + w, y + h}; uiClip(x, y, w, h); }
static void noClip() { g_clip = {0, 0, g_w, g_h}; uiNoClip(); }

static bool hot(int x, int y, int w, int h) {
    POINT p{g_mouseX, g_mouseY};
    return !g_fps && !g_dragL && !g_dragR && p.x >= x && p.x < x + w && p.y >= y && p.y < y + h && PtInRect(&g_clip, p);
}
// Üzerine gelince yumuşak geçiş (0..1)
static float hoverAnim(int id, bool on) {
    float target = on ? 1.f : 0.f;
    auto ins = g_hover.emplace(id, target);
    float& v = ins.first->second;
    float step = g_dt * 9.f;
    if (fabsf(v - target) <= step) v = target;
    else { v += v < target ? step : -step; g_animating = true; }
    return v;
}
static void addHit(int x, int y, int w, int h, int id) {
    int x1 = std::max<int>(x, g_clip.left), y1 = std::max<int>(y, g_clip.top);
    int x2 = std::min<int>(x + w, g_clip.right), y2 = std::min<int>(y + h, g_clip.bottom);
    if (x2 > x1 && y2 > y1) g_hits.push_back({x1, y1, x2 - x1, y2 - y1, id});
}

enum BtnStyle { BS_NORMAL, BS_PRIMARY, BS_SUCCESS, BS_GHOST };
static int buttonW(const std::wstring& label, int ic = 0) { return textWidth(label, F_BOLD) + px(32) + (ic ? px(24) : 0); }
static void button(int id, int x, int y, int w, int h, const std::wstring& label, int style = BS_NORMAL, int ic = 0) {
    float hv = hoverAnim(id, hot(x, y, w, h));
    uint32_t fg = T->text;
    if (style == BS_PRIMARY) { fillRound(x, y, w, h, px(8), mix(T->accent, T->accentHi, hv)); fg = T->onAccent; }
    else if (style == BS_SUCCESS) { fillRound(x, y, w, h, px(8), mix(T->success, 0xFFFFFF, hv * 0.14f)); fg = 0xFFFFFF; }
    else if (style == BS_GHOST) { if (hv > 0) fillRound(x, y, w, h, px(8), T->hover, hv); fg = mix(T->dim, T->text, hv); }
    else { fillRound(x, y, w, h, px(8), mix(T->card, T->hover, hv)); strokeRound(x, y, w, h, px(8), T->border); }
    int cw = textWidth(label, F_BOLD) + (ic ? px(24) : 0), tx = x + (w - cw) / 2;
    if (ic) { drawText(tx, y + (h - fontHeight(F_ICON)) / 2, icon(ic), fg, F_ICON); tx += px(24); }
    drawText(tx, y + (h - fontHeight(F_BOLD)) / 2, label, fg, F_BOLD);
    addHit(x, y, w, h, id);
}
static void iconButton(int id, int x, int y, int s, int ic, int font = F_ICON) {
    float hv = hoverAnim(id, hot(x, y, s, s));
    if (hv > 0) fillRound(x, y, s, s, px(6), mix(T->hover, T->faint, 0.25f), hv);
    drawTextC(x, y, s, s, icon(ic), mix(T->dim, T->text, hv), font);
    addHit(x, y, s, s, id);
}
static void toggle(int id, int right, int cy, bool on) {
    int w = px(42), h = px(24), x = right - w, y = cy - h / 2;
    float t = hoverAnim(id + 500000, on);
    fillRound(x, y, w, h, h / 2.f, mix(mix(T->border, T->faint, 0.35f), T->accent, t));
    float r = h - px(6);
    fillRound(x + px(3) + t * (w - h), y + px(3), r, r, r / 2, 0xFFFFFF);
    addHit(x, y, w, h, id);
}
// Yan yana seçenekler; sel = -1 ise hiçbiri seçili değil
static void segmented(int baseId, int right, int cy, const std::vector<std::wstring>& opts, int sel) {
    int h = px(32), w = px(6);
    std::vector<int> ws;
    for (auto& o : opts) { ws.push_back(std::max(px(52), textWidth(o, F_BOLD) + px(24))); w += ws.back(); }
    int x = right - w, y = cy - h / 2;
    fillRound(x, y, w, h, px(8), T->bg);
    strokeRound(x, y, w, h, px(8), T->border);
    int cx = x + px(3);
    for (size_t i = 0; i < opts.size(); i++) {
        int id = baseId + (int)i;
        float hv = hoverAnim(id, hot(cx, y, ws[i], h));
        bool on = (int)i == sel;
        if (on) fillRound(cx, y + px(3), ws[i], h - px(6), px(6), T->accent);
        else if (hv > 0) fillRound(cx, y + px(3), ws[i], h - px(6), px(6), T->hover, hv);
        drawTextC(cx, y, ws[i], h, opts[i], on ? T->onAccent : mix(T->dim, T->text, hv), F_BOLD);
        addHit(cx, y, ws[i], h, id);
        cx += ws[i];
    }
}
static void stepper(int idMinus, int idPlus, int right, int cy, const std::wstring& val) {
    int h = px(32), w = px(160), x = right - w, y = cy - h / 2;
    fillRound(x, y, w, h, px(8), T->bg);
    strokeRound(x, y, w, h, px(8), T->border);
    iconButton(idMinus, x + px(2), y + px(2), h - px(4), IC_MINUS, F_ICON_S);
    iconButton(idPlus, x + w - h + px(2), y + px(2), h - px(4), IC_ADD, F_ICON_S);
    drawTextC(x, y, w, h, val, T->text, F_BOLD);
}
static int keyChip(int x, int y, const std::wstring& k) {
    int w = textWidth(k, F_SMALL) + px(12), h = fontHeight(F_SMALL) + px(4);
    fillRound(x, y, w, h, px(4), T->hover);
    strokeRound(x, y, w, h, px(4), T->border);
    drawText(x + px(6), y + px(2), k, T->text, F_SMALL);
    return w;
}
static void cardBox(int x, int y, int w, int h) {
    fillRound(x, y, w, h, px(12), T->card);
    strokeRound(x, y, w, h, px(12), T->border);
}
static void glass(int x, int y, int w, int h) {
    fillRound(x, y, w, h, px(10), T->glass, T->glassA);
    strokeRound(x, y, w, h, px(10), T->border, 0.8f);
}
static void drawLogo(float cx, float cy, float s) {  // izometrik küçük blok
    float dx = s * 0.866f, h = s * 0.5f;
    auto quad = [](uint32_t c, float ax, float ay, float bx, float by, float ex, float ey, float fx, float fy) {
        glColor3ub(c >> 16 & 255, c >> 8 & 255, c & 255);
        glBegin(GL_QUADS); glVertex2f(ax, ay); glVertex2f(bx, by); glVertex2f(ex, ey); glVertex2f(fx, fy); glEnd();
    };
    quad(0x5FBF6E, cx, cy - s, cx + dx, cy - h, cx, cy, cx - dx, cy - h);
    quad(0xA9744A, cx - dx, cy - h, cx, cy, cx, cy + s, cx - dx, cy + h);
    quad(0x835635, cx, cy, cx + dx, cy - h, cx + dx, cy + h, cx, cy + s);
}

static std::wstring updateLabel() {
    std::string latest;
    { std::lock_guard<std::mutex> lk(g_upd.mtx); latest = g_upd.latest; }
    wchar_t b[96];
    switch (g_upd.phase.load()) {
    case UpdateState::CHECKING: return L"Denetleniyor…";
    case UpdateState::UPTODATE: return L"Yeniden denetle";
    case UpdateState::AVAILABLE: return L"v" + widen(latest) + L" sürümüne güncelle";
    case UpdateState::DOWNLOADING:
        swprintf(b, 96, L"İndiriliyor %.1f / %.1f MB", g_upd.got / 1048576.0, g_upd.total / 1048576.0);
        return b;
    case UpdateState::READY: return L"Yeniden başlatılıyor…";
    case UpdateState::FAILED: return L"Tekrar dene";
    default: return L"Güncelleme denetle";
    }
}

// ---------------------------------------------------------------- Sekme çubuğu
static void drawTabs() {
    int H = tabBarH();
    fillRect(0, 0, g_w, H, T->side);
    int pad = px(6), th = H - 2 * pad;
    int x = pad;
    auto tabBg = [&](int id, int tx, int tw, bool on) {
        float hv = hoverAnim(id, hot(tx, pad, tw, th));
        if (on) { fillRound(tx, pad, tw, th, px(8), T->dark ? T->hover : T->card); strokeRound(tx, pad, tw, th, px(8), T->border); }
        else if (hv > 0) fillRound(tx, pad, tw, th, px(8), T->hover, hv * 0.7f);
        addHit(tx, pad, tw, th, id);
        return hv;
    };
    bool home = g_active < 0;
    int hw = px(36) + textWidth(L"Ana Sayfa", F_BOLD) + px(14);
    float hv = tabBg(B_HOME, x, hw, home);
    uint32_t fg = home ? T->text : mix(T->dim, T->text, hv);
    drawText(x + px(12), pad + (th - fontHeight(F_ICON)) / 2, icon(IC_HOME), home ? T->accent : fg, F_ICON);
    drawText(x + px(36), pad + (th - fontHeight(F_BOLD)) / 2, L"Ana Sayfa", fg, F_BOLD);
    x += hw + px(6);

    int gear = g_w - pad - th;
    int n = (int)g_docs.size();
    int avail = std::max(0, gear - px(8) - x - th - px(4));
    int tw = n ? std::max(px(110), std::min(px(220), avail / n)) : 0;
    int total = n * tw, shown = std::min(total, avail);
    if (g_tabReveal && g_active >= 0) {  // etkin sekmeyi görünür alana kaydır
        g_tabScroll = std::max(g_tabScroll, (float)((g_active + 1) * tw - shown));
        g_tabScroll = std::min(g_tabScroll, (float)(g_active * tw));
    }
    g_tabReveal = false;
    g_tabScroll = std::max(0.f, std::min(g_tabScroll, (float)std::max(0, total - shown)));
    if (shown > 0) {
        setClip(x, 0, shown, H);
        for (int i = 0; i < n; i++) {
            Doc& d = *g_docs[(size_t)i];
            int tx = x + i * tw - (int)g_tabScroll, w = tw - px(4);
            if (tx + w < x || tx > x + shown) continue;
            bool on = i == g_active, over = hot(tx, pad, w, th);
            float h2 = tabBg(B_TAB0 + i, tx, w, on);
            int iy = pad + th / 2;
            if (d.state == Doc::WAITING || (on && d.pending && !d.everComplete)) {
                drawSpinner(tx + px(16), iy, px(6), g_time * 7.f, T->accent, g_scale * 2.f);
                g_animating = true;
            } else fillRound(tx + px(12), iy - px(4), px(8), px(8), px(3), d.state == Doc::FAILED ? T->danger : formatColor(d.path));
            drawText(tx + px(28), pad + (th - fontHeight(F_BODY)) / 2, ellipsize(d.title, w - px(60)),
                     on ? T->text : mix(T->dim, T->text, h2), F_BODY);
            if (on || over) iconButton(B_TABX0 + i, tx + w - px(27), iy - px(11), px(22), IC_CLOSE, F_ICON_S);
        }
        noClip();
    }
    iconButton(B_NEWTAB, x + shown + px(2), pad, th, IC_ADD, F_ICON_S);
    iconButton(B_GEAR, gear, pad, th, IC_GEAR);
    fillRect(0, H - 1, g_w, 1, T->border);
}

// ---------------------------------------------------------------- Bildirimler (sağ altta üst üste)
static void drawNotices(int right) {
    int y = g_h - px(16);
    auto card = [&](int ic, uint32_t color, const std::wstring& title, const std::wstring& text, int id, const std::wstring& label,
                    int dismissId, float progress) {
        int w = px(340), h = px(id ? 112 : 74), x = right - w;
        y -= h;
        cardBox(x, y, w, h);
        addHit(x, y, w, h, B_NONE);  // arkadaki öğeye tıklanmasın
        drawTextC(x + px(8), y + px(9), px(30), px(26), icon(ic), color, F_ICON);
        drawText(x + px(42), y + px(12), title, T->text, F_BOLD);
        drawText(x + px(42), y + px(34), ellipsize(text, w - px(54), F_SMALL), T->dim, F_SMALL);
        if (dismissId) iconButton(dismissId, x + w - px(32), y + px(8), px(24), IC_CLOSE, F_ICON_S);
        if (progress >= 0) {
            fillRound(x + px(42), y + px(57), w - px(58), px(4), px(2), T->border);
            if (progress > 0.01f) fillRound(x + px(42), y + px(57), (w - px(58)) * std::min(1.f, progress), px(4), px(2), color);
        }
        if (id) button(id, x + px(42), y + px(64), buttonW(label), px(34), label, id == B_UPDATE ? BS_SUCCESS : BS_PRIMARY);
        y -= px(10);
    };
    int up = g_upd.phase;
    if (up == UpdateState::AVAILABLE) card(IC_SYNC, T->success, L"Yeni sürüm hazır", L"Tek tıkla kurulur, açık sekmelerin geri gelir.", B_UPDATE, updateLabel(), 0, -1);
    else if (up == UpdateState::DOWNLOADING || up == UpdateState::READY)
        card(IC_SYNC, T->success, L"Güncelleniyor", updateLabel(), 0, L"", 0, g_upd.total ? (float)g_upd.got / (float)g_upd.total : 0.f);
    if (g_dl.phase == DownloadState::RUNNING) {
        wchar_t b[96];
        swprintf(b, 96, L"%.1f / %.1f MB", g_dl.got / 1048576.0, g_dl.total / 1048576.0);
        card(IC_DOWNLOAD, T->accent, L"Dokular indiriliyor", b, 0, L"", 0, g_dl.total ? (float)g_dl.got / (float)g_dl.total : 0.f);
    } else if (g_resTried && !g_resOpen && !g_hideTexNotice)
        card(IC_PICTURE, T->warn, L"Doku bulunamadı", L"Mojang'dan indirilebilir (yaklaşık 40 MB, tek sefer).", B_TEX_DOWNLOAD,
             L"Dokuları indir", B_TEX_DISMISS, -1);
}

// ---------------------------------------------------------------- Home sekmesi
static void drawRecent(int x, int& y, int w) {
    drawText(x, y, L"Son açılanlar", T->text, F_H2);
    if (!g_recent.empty()) {
        int bw = textWidth(L"Temizle", F_BOLD) + px(24);
        button(B_RECENT_CLEAR, x + w - bw, y - px(4), bw, px(30), L"Temizle", BS_GHOST);
    }
    y += px(38);
    if (g_recent.empty()) {
        int h = px(220);
        cardBox(x, y, w, h);
        drawTextC(x, y + px(46), w, px(50), icon(IC_FOLDER), T->faint, F_ICON_L);
        drawTextC(x, y + px(112), w, px(24), L"Henüz şematik açmadın", T->text, F_BOLD);
        drawTextC(x, y + px(138), w, px(24), L"Açtığın dosyalar önizlemeleriyle burada görünecek.", T->dim, F_BODY);
        y += h;
        return;
    }
    int gap = px(16), cols = std::max(1, (w + gap) / (px(230) + gap));
    int cw = (w - gap * (cols - 1)) / cols, ih = cw * 9 / 16, ch = ih + px(62);
    for (int i = 0; i < (int)g_recent.size(); i++) {
        Recent& r = g_recent[(size_t)i];
        int cx = x + i % cols * (cw + gap), cy = y + i / cols * (ch + gap);
        if (cy > g_h || cy + ch < 0) continue;
        bool over = hot(cx, cy, cw, ch);
        float hv = hoverAnim(B_RECENT0 + i, over);
        fillRound(cx, cy, cw, ch, px(12), mix(T->card, T->hover, hv));
        ensureThumb(r);
        uint32_t fc = formatColor(r.path);
        if (r.thumb) drawImage(r.thumb, cx + px(6), cy + px(6), cw - px(12), ih - px(6), r.exists ? 0.9f + 0.1f * hv : 0.35f);
        else {
            fillRound(cx + px(6), cy + px(6), cw - px(12), ih - px(6), px(8), mix(T->bg, fc, 0.16f));
            drawTextC(cx, cy + px(3), cw, ih, icon(IC_PICTURE), mix(T->faint, fc, 0.5f), F_ICON_L);
        }
        strokeRound(cx, cy, cw, ch, px(12), mix(T->border, T->faint, hv));
        std::wstring ext = extOf(r.path);
        int bw = textWidth(ext, F_SMALL) + px(14), bh = fontHeight(F_SMALL) + px(4);
        fillRound(cx + px(12), cy + px(12), bw, bh, px(5), fc);
        drawText(cx + px(19), cy + px(14), ext, 0xFFFFFF, F_SMALL);
        drawText(cx + px(12), cy + ih + px(10), ellipsize(fileNameOf(r.path), cw - px(24), F_BOLD), r.exists ? T->text : T->faint, F_BOLD);
        drawText(cx + px(12), cy + ih + px(33), r.exists ? ellipsizeLeft(dirOf(r.path), cw - px(24), F_SMALL) : std::wstring(L"Dosya bulunamadı"),
                 r.exists ? T->faint : T->danger, F_SMALL);
        addHit(cx, cy, cw, ch, B_RECENT0 + i);
        if (over) {
            int s = px(26), bx = cx + cw - s - px(12), by = cy + px(12);
            fillRound(bx, by, s, s, px(6), T->card, 0.92f);
            iconButton(B_RECENTX0 + i, bx, by, s, IC_CLOSE, F_ICON_S);
        }
    }
    y += ((int)g_recent.size() + cols - 1) / cols * (ch + gap);
}

struct Rows {  // ayar kartı: satırları çerçeve içinde alt alta dizer
    int x, y, w, rowH, left;
    void begin(const std::wstring& title, int n) {
        drawText(x, y, title, T->text, F_H2);
        y += px(34);
        cardBox(x, y, w, n * rowH);
        left = n;
    }
    int row(const std::wstring& label, const std::wstring& desc) {  // satırın orta çizgisini döner
        int cy = y + rowH / 2;
        drawText(x + px(18), cy - px(19), label, T->text, F_BOLD);
        drawText(x + px(18), cy + px(1), desc, T->dim, F_SMALL);
        y += rowH;
        if (--left) fillRect(x + px(18), y, w - px(36), 1, T->border, 0.7f);
        else y += px(28);
        return cy;
    }
};

static int optIndex(const std::vector<int>& v, int x) {
    for (size_t i = 0; i < v.size(); i++) if (v[i] == x) return (int)i;
    return -1;
}
static const std::vector<int> MSAA_OPTS = {0, 2, 4, 8}, ANISO_OPTS = {1, 4, 8, 16}, SCALE_OPTS = {50, 75, 100, 150};

static bool resetArmed() { return GetTickCount64() < g_resetArmed; }
static std::wstring resetLabel() { return resetArmed() ? L"Emin misin? Tekrar tıkla" : L"Varsayılana sıfırla"; }

static void drawSettings(int x, int& y, int w) {
    Rows r{x, y, w, px(62), 0};
    int right = x + w - px(18);
    wchar_t b[64];

    r.begin(L"Kalite", 5);
    int preset = -1;
    for (int i = 0; i < 4; i++)
        if (!memcmp(&PRESETS[i], &g_q, sizeof(Quality))) preset = i;
    segmented(B_PRESET0, right, r.row(L"Genel kalite", preset < 0 ? L"Özel: aşağıdaki ayarlar elle değiştirildi" : L"Aşağıdaki ayarların hepsini birden değiştirir"),
              {PRESET_NAMES[0], PRESET_NAMES[1], PRESET_NAMES[2], PRESET_NAMES[3]}, preset);
    segmented(B_MSAA0, right, r.row(L"Kenar yumuşatma", L"Blok kenarlarındaki tırtıkları giderir"), {L"Kapalı", L"2x", L"4x", L"8x"}, optIndex(MSAA_OPTS, g_q.msaa));
    segmented(B_ANISO0, right, r.row(L"Doku netliği", L"Uzaktaki ve yatık yüzeylerin netliği"), {L"Kapalı", L"4x", L"8x", L"16x"}, optIndex(ANISO_OPTS, g_q.aniso));
    segmented(B_SCALE0, right, r.row(L"Çözünürlük", L"Düşük değer hızlandırır, %150 daha keskin gösterir"), {L"%50", L"%75", L"%100", L"%150"}, optIndex(SCALE_OPTS, g_q.scale));
    toggle(B_SET_AO, right, r.row(L"Köşe gölgeleri", L"Blokların birleştiği yerleri hafifçe karartır"), g_q.ao != 0);

    r.begin(L"Görünüm", 3);
    segmented(B_THEME0, right, r.row(L"Tema", L"Arayüz ve arka plan renkleri"), {THEMES[0].name, THEMES[1].name, THEMES[2].name}, g_theme);
    toggle(B_SET_GRID, right, r.row(L"Izgara ve sınır kutusu", L"Yapının zemini ve dış sınırları"), g_showGrid);
    toggle(B_SET_HELP, right, r.row(L"Kısayol ipuçları", L"Görüntüleyicinin altında gösterilir"), g_showHelp);

    r.begin(L"Dokular", 2);
    toggle(B_SET_TEX, right, r.row(L"Minecraft dokuları", L"Kapalıyken bloklar düz renkle çizilir"), g_loader.textures);
    int cy = r.row(L"Doku kaynağı", g_resOpen ? L"Minecraft " + g_resVersionName : g_resTried ? L"Bulunamadı" : L"Aranıyor…");
    int bw = buttonW(L"İndir"), jw = buttonW(L".jar seç");
    button(B_SET_DOWNLOAD, right - bw, cy - px(16), bw, px(32), L"İndir");
    button(B_SET_JAR, right - bw - px(8) - jw, cy - px(16), jw, px(32), L".jar seç");

    r.begin(L"FPS modu", 2);
    swprintf(b, 64, L"%.1f", g_mouseSens);
    stepper(B_SENS_MINUS, B_SENS_PLUS, right, r.row(L"Fare hassasiyeti", L"Etrafa bakma hızı"), b);
    swprintf(b, 64, L"%.0f blok/sn", g_fpsSpeed);
    stepper(B_SPEED_MINUS, B_SPEED_PLUS, right, r.row(L"Hareket hızı", L"FPS modunda tekerlekle de değişir"), b);

    r.begin(L"Kısayollar", 1);
    int kcy = r.row(L"Klavye kısayolları", keysAllDefault() ? L"Varsayılan tuşlar kullanılıyor" : L"Bazı tuşlar değiştirildi");
    int kw = buttonW(L"Tuşları değiştir"), rw = buttonW(resetLabel());
    button(B_SET_KEYS, right - kw, kcy - px(16), kw, px(32), L"Tuşları değiştir");
    button(B_KEYS_RESET, right - kw - px(8) - rw, kcy - px(16), rw, px(32), resetLabel());

    r.begin(L"Program", 3);
    toggle(B_ASSOC, right, r.row(L"Şematik dosyalarını bununla aç", L"Çift tıklanan şematikler yeni sekmede açılır"), g_assoc);
    toggle(B_SET_AUTOUPD, right, r.row(L"Açılışta güncelleme denetle", L"GitHub'daki son sürüme bakar"), g_autoUpdate);
    cy = r.row(L"Sürüm " APP_VERSION_W, g_upd.phase == UpdateState::UPTODATE ? L"Program güncel" : L"github.com/" APP_REPO_W);
    std::wstring ul = updateLabel();
    int uw = buttonW(ul);
    button(B_UPDATE, right - uw, cy - px(16), uw, px(32), ul, g_upd.phase == UpdateState::AVAILABLE ? BS_SUCCESS : BS_NORMAL);
    y = r.y;
}

static void drawKeysPage(int x, int& y, int w) {
    struct Group { const wchar_t* title; int first, last; std::vector<std::pair<const wchar_t*, const wchar_t*>> fixed; };
    static const std::vector<Group> GROUPS = {
        {L"Sekmeler", AC_OPEN, AC_RELOAD, {{L"Ana Sayfa ile yapı arasında geç", L"Esc"}, {L"Sekmeyi kapat", L"Orta tık"}}},
        {L"Kamera", AC_FORWARD, AC_FPS, {{L"Döndür", L"Sol tık sürükle"}, {L"Kaydır", L"Sağ tık sürükle"}, {L"Yakınlaş", L"Tekerlek"}}},
        {L"Katmanlar", AC_LAYER_UP, AC_LAYER_BOTTOM, {}},
        {L"Görünüm", AC_MATERIALS, AC_FULLSCREEN, {}}};
    int cols = w > px(700) ? 2 : 1, gap = px(16), cw = (w - gap * (cols - 1)) / cols, rh = px(38);
    int colY[2] = {y, y};
    for (auto& g : GROUPS) {
        int c = cols == 2 && colY[1] < colY[0] ? 1 : 0;
        int cx = x + c * (cw + gap), cy = colY[c], h = px(50) + (g.last - g.first + 1 + (int)g.fixed.size()) * rh + px(10);
        cardBox(cx, cy, cw, h);
        drawText(cx + px(18), cy + px(14), g.title, T->text, F_H2);
        int ry = cy + px(50), right = cx + cw - px(14);
        for (int a = g.first; a <= g.last; a++, ry += rh) {
            bool cap = g_capture == a, none = !g_bind[a];
            std::wstring k = cap ? L"Tuşa bas…" : none ? L"Atanmadı" : keyName(g_bind[a]);
            int kw = std::max(px(92), textWidth(k, F_BOLD) + px(24)), kh = px(28), kx = right - kw, ky = ry + (rh - kh) / 2;
            float hv = hoverAnim(B_KEY0 + a, hot(kx, ky, kw, kh));
            fillRound(kx, ky, kw, kh, px(6), cap ? T->accent : mix(T->bg, T->hover, hv));
            strokeRound(kx, ky, kw, kh, px(6), cap ? T->accent : none ? T->warn : mix(T->border, T->faint, hv));
            drawTextC(kx, ky, kw, kh, k, cap ? T->onAccent : none ? T->warn : T->text, F_BOLD);
            addHit(kx, ky, kw, kh, B_KEY0 + a);
            int lw = kx - cx - px(28);
            if (g_bind[a] != ACTIONS[a].def && !cap) {  // bu tuşu varsayılana döndür
                iconButton(B_KEYR0 + a, kx - px(32), ky, kh, IC_UNDO, F_ICON_S);
                lw -= px(32);
            }
            drawText(cx + px(18), ry + (rh - fontHeight(F_BODY)) / 2, ellipsize(ACTIONS[a].label, lw), cap ? T->text : T->dim);
        }
        for (auto& f : g.fixed) {  // değiştirilemeyenler
            drawText(cx + px(18), ry + (rh - fontHeight(F_BODY)) / 2, f.first, T->dim);
            int kw = textWidth(f.second, F_SMALL) + px(12);
            keyChip(right - kw, ry + (rh - fontHeight(F_SMALL) - px(4)) / 2, f.second);
            ry += rh;
        }
        colY[c] += h + gap;
    }
    y = std::max(colY[0], colY[1]);
}

static void drawHome() {
    int top = tabBarH();
    fillRect(0, top, g_w, g_h - top, T->bg);
    bool narrow = g_w < px(960);
    int sw = narrow ? px(64) : px(224);
    fillRect(0, top, sw, g_h - top, T->side);
    fillRect(sw - 1, top, 1, g_h - top, T->border);
    int y = top + px(22);
    drawLogo(narrow ? sw / 2.f : px(34), y + px(14), px(13));
    if (!narrow) drawText(px(58), y + px(14) - fontHeight(F_BOLD) / 2, L"YukasuBuildLooker", T->text, F_BOLD);
    y += px(52);
    static const struct { int ic; const wchar_t* s; } NAV[3] = {{IC_FOLDER, L"Şematikler"}, {IC_GEAR, L"Ayarlar"}, {IC_KEYS, L"Kısayollar"}};
    for (int i = 0; i < 3; i++) {
        int bx = px(12), bw = sw - px(24), bh = px(40);
        bool on = g_page == i;
        float hv = hoverAnim(B_NAV0 + i, hot(bx, y, bw, bh));
        if (on) fillRound(bx, y, bw, bh, px(8), T->dark ? T->hover : T->card);
        else if (hv > 0) fillRound(bx, y, bw, bh, px(8), T->hover, hv * 0.6f);
        if (on) fillRound(bx, y + px(11), px(3), bh - px(22), px(1.5f), T->accent);
        uint32_t fg = on ? T->text : mix(T->dim, T->text, hv);
        if (narrow) drawTextC(bx, y, bw, bh, icon(NAV[i].ic), fg, F_ICON);
        else {
            drawText(bx + px(14), y + (bh - fontHeight(F_ICON)) / 2, icon(NAV[i].ic), fg, F_ICON);
            drawText(bx + px(42), y + (bh - fontHeight(F_BOLD)) / 2, NAV[i].s, fg, F_BOLD);
        }
        addHit(bx, y, bw, bh, B_NAV0 + i);
        y += bh + px(4);
    }
    drawText(narrow ? px(14) : px(24), g_h - px(34), L"v" APP_VERSION_W, T->faint, F_SMALL);

    // İçerik (kaydırılabilir)
    int vw = g_w - sw, vh = g_h - top;
    g_scroll = std::max(0.f, std::min(g_scroll, (float)std::max(0, g_contentH - vh)));
    setClip(sw, top, vw, vh);
    int m = narrow ? px(24) : px(40);
    int w = std::min(vw - 2 * m, px(g_page == PAGE_HOME ? 1240 : 820)), x = sw + m;
    int y0 = top + px(34) - (int)g_scroll;
    y = y0;
    drawText(x, y, NAV[g_page].s, T->text, F_H1);
    if (g_page == PAGE_HOME) {
        int bw = buttonW(L"Şematik aç", IC_OPEN) + px(8);
        button(B_OPEN, x + w - bw, y, bw, px(42), L"Şematik aç", BS_PRIMARY, IC_OPEN);
        y += px(44);
        drawText(x, y, ellipsize(L"Dosyaları pencereye bırakabilirsin: .schem  .litematic  .bp  .schematic  .nbt", w - bw - px(20)), T->dim);
        y += px(50);
        drawRecent(x, y, w);
    } else {
        if (g_page == PAGE_KEYS) {
            int bw = buttonW(resetLabel());
            button(B_KEYS_RESET, x + w - bw, y + px(2), bw, px(36), resetLabel());
            drawText(x, y + px(44), ellipsize(g_capture >= 0 ? L"Yeni tuşa bas.  Esc: vazgeç   Backspace: tuşu kaldır" : L"Değiştirmek için bir tuşa tıkla, sonra yeni tuşa bas.", w), T->dim);
            y += px(26);
        }
        y += px(58);
        if (g_page == PAGE_SETTINGS) drawSettings(x, y, w);
        else drawKeysPage(x, y, w);
    }
    g_contentH = y - y0 + px(60);
    if (g_contentH > vh) {
        float bh = std::max((float)px(40), (float)vh * vh / g_contentH), by = top + g_scroll * (vh - bh) / (g_contentH - vh);
        fillRound(g_w - px(9), by + px(3), px(5), bh - px(6), px(2.5f), T->faint, 0.5f);
    }
    noClip();
}

// ---------------------------------------------------------------- Görüntüleyici paneli
static int materialsW() { return std::min(g_w / 2, px(380)); }

struct Hint { std::wstring k, t; };
// Birkaç işlemin tuşlarını yan yana yazar; atanmamış olanlar atlanır
static std::wstring keysText(std::initializer_list<int> acts, const wchar_t* sep) {
    std::wstring s;
    for (int a : acts) if (g_bind[a]) s += (s.empty() ? L"" : sep) + keyName(g_bind[a]);
    return s;
}
static std::wstring moveKeys() {
    std::wstring s = keysText({AC_FORWARD, AC_LEFT, AC_BACK, AC_RIGHT}, L" ");
    return s.size() <= 7 ? s : keysText({AC_FORWARD, AC_LEFT, AC_BACK, AC_RIGHT}, L" / ");  // "W A S D", uzun adlarda ayraçlı
}
static int hintW(const Hint& h) { return textWidth(h.k, F_SMALL) + px(34) + textWidth(h.t, F_SMALL); }
static void hintBar(std::vector<Hint> hs, int maxW, bool center) {
    hs.erase(std::remove_if(hs.begin(), hs.end(), [](const Hint& h) { return h.k.empty(); }), hs.end());
    int w = px(14);
    size_t n = 0;
    while (n < hs.size() && w + hintW(hs[n]) <= maxW) w += hintW(hs[n++]);
    if (!n) return;
    int h = px(34), x = center ? (g_w - w) / 2 : px(12), y = g_h - h - px(12);
    glass(x, y, w, h);
    x += px(14);
    for (size_t i = 0; i < n; i++) {
        int cw = keyChip(x, y + (h - fontHeight(F_SMALL) - px(4)) / 2, hs[i].k);
        drawText(x + cw + px(6), y + (h - fontHeight(F_SMALL)) / 2, hs[i].t, T->dim, F_SMALL);
        x += hintW(hs[i]);
    }
}

static void drawViewer(Doc& d) {
    int top = tabBarH(), pad = px(12);
    if (d.state != Doc::READY) {
        fillRect(0, top, g_w, g_h - top, T->bg);
        int cy = top + (g_h - top) / 2;
        std::wstring title = ellipsize(d.title, g_w - px(80));
        if (d.state == Doc::WAITING) {
            drawSpinner(g_w / 2.f, cy - px(30), px(18), g_time * 6.f, T->accent, px(3));
            g_animating = true;
            drawTextC(0, cy + px(6), g_w, px(26), L"Yükleniyor", T->text, F_H2);
            drawTextC(0, cy + px(34), g_w, px(22), title, T->dim);
        } else {
            drawTextC(0, cy - px(96), g_w, px(50), icon(IC_ERROR), T->danger, F_ICON_L);
            drawTextC(0, cy - px(32), g_w, px(26), L"Şematik yüklenemedi", T->text, F_H2);
            drawTextC(0, cy - px(4), g_w, px(22), title, T->dim);
            drawTextC(0, cy + px(20), g_w, px(22), ellipsize(widen(d.error), g_w - px(80)), T->dim);
            int bw = px(150), bx = g_w / 2 - bw - px(5);
            button(B_RETRY, bx, cy + px(60), bw, px(38), L"Tekrar dene", BS_PRIMARY);
            button(B_CLOSE_CURRENT, bx + bw + px(10), cy + px(60), bw, px(38), L"Sekmeyi kapat");
        }
        return;
    }
    const Model& m = d.data->model;
    if (g_fps) {
        float cx = g_w / 2.f, cy = g_h / 2.f;
        fillRect(cx - px(8), cy - 1, px(16), 2, 0xFFFFFF, 0.8f);
        fillRect(cx - 1, cy - px(8), 2, px(16), 0xFFFFFF, 0.8f);
        wchar_t b[64];
        swprintf(b, 64, L"hız (%.0f blok/sn)", g_fpsSpeed);
        if (g_showHelp) hintBar({{moveKeys(), L"yürü"}, {keysText({AC_UP, AC_DOWN}, L" / "), L"yukarı / aşağı"}, {keyName(g_bind[AC_FAST]), L"hızlı"},
                                  {L"Tekerlek", b}, {g_bind[AC_FPS] ? keyName(g_bind[AC_FPS]) : L"Esc", L"çık"}}, g_w, true);
        return;
    }

    // Bilgi kartı
    std::vector<std::pair<std::wstring, std::wstring>> rows;
    if (!m.name.empty()) rows.push_back({L"Ad", widen(m.name)});
    if (!m.author.empty()) rows.push_back({L"Yapan", widen(m.author)});
    std::wstring sy = std::to_wstring(m.sy);
    rows.push_back({L"Boyut", std::to_wstring(m.sx) + L" × " + sy + L" × " + std::to_wstring(m.sz)});
    rows.push_back({L"Blok", fmtNum(m.blockCount) + L"  (" + std::to_wstring(d.materials.size()) + L" çeşit)"});
    bool sliced = d.single || d.sliceMax < m.sy - 1;
    std::wstring layer = std::to_wstring(d.sliceMax + 1) + L" / " + sy;
    rows.push_back({L"Katman", d.single ? L"sadece " + layer : sliced ? L"1 - " + layer : std::wstring(L"tümü")});
    rows.push_back({L"Doku", !g_loader.textures ? std::wstring(L"kapalı") : g_resOpen ? L"Minecraft " + g_resVersionName : std::wstring(L"yok")});
    int w = px(256), rh = px(22), lab = px(64), x = pad, y = top + pad;
    glass(x, y, w, px(62) + (int)rows.size() * rh);
    drawText(x + px(14), y + px(9), ellipsize(d.title, w - px(28), F_BOLD), T->text, F_BOLD);
    drawText(x + px(14), y + px(29), ellipsize(widen(m.format), w - px(28), F_SMALL), T->faint, F_SMALL);
    for (size_t i = 0; i < rows.size(); i++) {
        int ry = y + px(52) + (int)i * rh;
        drawText(x + px(14), ry, rows[i].first, T->faint, F_BODY);
        bool hi = sliced && rows[i].first == L"Katman";
        drawText(x + px(14) + lab, ry, ellipsize(rows[i].second, w - px(28) - lab), hi ? T->accentHi : T->text, F_BODY);
    }

    // Parça yükleme ilerlemesi
    if (d.pending && !d.everComplete && d.usedChunks) {
        int done = d.usedChunks - d.pending;
        fillRect(0, top, g_w * (float)done / d.usedChunks, px(3), T->accent);
        std::wstring s = L"Parçalar yükleniyor  " + std::to_wstring(done) + L" / " + std::to_wstring(d.usedChunks);
        int sw = textWidth(s, F_SMALL) + px(28);
        glass((g_w - sw) / 2, top + pad, sw, px(30));
        drawTextC((g_w - sw) / 2, top + pad, sw, px(30), s, T->dim, F_SMALL);
        g_animating = true;
    }

    if (g_showHelp)
        hintBar({{L"Sol tık", L"döndür"}, {L"Sağ tık", L"kaydır"}, {moveKeys(), L"hareket"}, {keyName(g_bind[AC_FPS]), L"FPS modu"},
                 {keysText({AC_LAYER_UP, AC_LAYER_DOWN}, L" / "), L"katman"}, {keyName(g_bind[AC_SINGLE]), L"tek katman"},
                 {keyName(g_bind[AC_MATERIALS]), L"malzemeler"}, {keyName(g_bind[AC_FIT]), L"sığdır"}, {keyName(g_bind[AC_HINTS]), L"gizle"}},
                g_w - 2 * pad - (g_showMaterials ? materialsW() + pad : 0), false);

    if (g_showMaterials) {
        int pw = materialsW(), mx = g_w - pw - pad, my = top + pad, ph = g_h - top - 2 * pad, r2 = px(28);
        glass(mx, my, pw, ph);
        drawText(mx + px(16), my + px(12), L"Malzemeler", T->text, F_H2);
        std::wstring cnt = std::to_wstring(d.materials.size()) + L" çeşit";
        drawText(mx + pw - px(16) - textWidth(cnt, F_SMALL), my + px(17), cnt, T->dim, F_SMALL);
        int vis = std::max(1, (ph - px(58)) / r2), maxS = std::max(0, (int)d.materials.size() - vis);
        d.matScroll = std::max(0, std::min(d.matScroll, maxS));
        for (int i = 0; i < vis && d.matScroll + i < (int)d.materials.size(); i++) {
            const Material& mt = d.materials[(size_t)(d.matScroll + i)];
            int ry = my + px(48) + i * r2;
            fillRound(mx + px(16), ry + px(6), px(16), px(16), px(4), mt.color);
            strokeRound(mx + px(16), ry + px(6), px(16), px(16), px(4), T->border);
            uint64_t st = mt.count / 64, rem = mt.count % 64;
            std::wstring c = fmtNum(mt.count), s;
            if (st) s = fmtNum(st) + L"×64" + (rem ? L" + " + std::to_wstring(rem) : L"");
            int cw = textWidth(c, F_BOLD), sw = s.empty() ? 0 : textWidth(s, F_SMALL) + px(10);
            drawText(mx + pw - px(16) - cw, ry + px(4), c, T->text, F_BOLD);
            if (sw) drawText(mx + pw - px(16) - cw - sw, ry + px(6), s, T->faint, F_SMALL);
            drawText(mx + px(42), ry + px(4), ellipsize(widen(mt.name), pw - px(66) - cw - sw), T->text);
        }
        if (maxS) {
            float th = (float)(ph - px(60)), bh = std::max((float)px(30), th * vis / d.materials.size());
            fillRound(mx + pw - px(8), my + px(48) + (th - bh) * d.matScroll / maxS, px(4), bh, px(2), T->faint, 0.6f);
        }
    }
}

static void drawToast() {
    if (g_toast.empty() || GetTickCount64() >= g_toastUntil) return;
    std::wstring s = ellipsize(g_toast, g_w - px(80), F_BOLD);
    int w = textWidth(s, F_BOLD) + px(46), h = px(40), x = (g_w - w) / 2, y = g_h - h - px(60);
    fillRound(x, y, w, h, px(10), T->card);
    strokeRound(x, y, w, h, px(10), T->border);
    fillRound(x + px(14), y + h / 2 - px(4), px(8), px(8), px(4), g_toastBad ? T->danger : T->success);
    drawText(x + px(30), y + (h - fontHeight(F_BOLD)) / 2, s, T->text, F_BOLD);
}

static void present(bool swap = true) {
    auto t0 = std::chrono::steady_clock::now();
    g_animating = false;
    Doc* d = activeDoc();
    bool scene = d && d->state == Doc::READY;
    if (scene) {
        if (!d->pending && d->everComplete && !d->thumbDone) captureThumb(*d);
        int vh = viewH();
        float s = g_q.scale / 100.f;
        int sw = std::max(1, (int)(g_w * s)), sh = std::max(1, (int)(vh * s));
        bool same = g_target.fbo && g_target.w == sw && g_target.h == sh;
        GLuint before = g_target.fbo;
        if (g_target.ensure(sw, sh, g_q.msaa)) {
            if (g_sceneDirty || !same || before != g_target.fbo) {
                g_target.bind();
                renderScene(*d, d->cam, g_fps, 0, 0, sw, sh, g_showGrid);
                g_target.resolve();
            }
            glDisable(GL_SCISSOR_TEST);
            g_target.blitTo(0, 0, g_w, vh);
        } else renderScene(*d, d->cam, g_fps, 0, 0, g_w, vh, g_showGrid);
        g_sceneDirty = false;
    }
    uiBegin(g_w, g_h);
    noClip();
    g_hits.clear();
    if (d) drawViewer(*d);
    else drawHome();
    if (!g_fps) {
        drawTabs();
        drawNotices(g_w - px(16) - (scene && g_showMaterials ? materialsW() + px(12) : 0));
    }
    drawToast();
    g_drawMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    if (swap) SwapBuffers(g_hdc);
}

// ---------------------------------------------------------------- Sekmeler
static void updateTitle() {
    Doc* d = activeDoc();
    SetWindowTextW(g_hwnd, d ? (d->title + L" - YukasuBuildLooker").c_str() : L"YukasuBuildLooker");
}

static void activate(int idx) {
    exitFps();
    g_capture = AC_NONE;
    g_dragL = g_dragR = false;
    idx = std::max(-1, std::min((int)g_docs.size() - 1, idx));
    if (idx != g_active) cancelMeshQueue();  // artık görünmeyen sekmenin parçaları bekleyebilir
    g_active = idx;
    g_tabReveal = true;
    if (Doc* d = activeDoc()) {
        g_lastDocId = d->id;
        g_loader.prioritize(d->id);
    } else {
        for (auto& r : g_recent) r.exists = fileExists(r.path);
        g_assoc = false;
        wchar_t b[128] = L"";
        DWORD sz = sizeof(b);
        if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Classes\\.schem", nullptr, RRF_RT_REG_SZ, nullptr, b, &sz) == ERROR_SUCCESS)
            g_assoc = wcscmp(b, L"YukasuBuildLooker.schematic") == 0;
    }
    updateTitle();
    sceneChanged();
}

static void closeTab(int i) {
    if (i < 0 || i >= (int)g_docs.size()) return;
    exitFps();
    Doc& d = *g_docs[(size_t)i];
    g_loader.cancelDoc(d.id);
    if (i == g_active) cancelMeshQueue();
    releaseMeshes(d);
    g_docs.erase(g_docs.begin() + i);
    int next = g_active;
    if (i < g_active) next--;
    else if (i == g_active) next = std::min(i, (int)g_docs.size() - 1);  // sağdaki, yoksa soldaki, yoksa Ana Sayfa
    g_active = -2;
    activate(next);
}

static void queueLoad(Doc& d) {
    d.error.clear();
    d.mtime = fileTime(d.path);
    d.openedAt = std::chrono::steady_clock::now();
    d.firstMs = d.totalMs = 0;
    d.everComplete = false;
    LoadJob j;
    j.type = LoadJob::LOAD_FILE; j.docId = d.id; j.path = d.path;
    g_loader.push(std::move(j));
    g_dirty = true;
}

static void openPaths(const std::vector<std::wstring>& paths) {
    int first = -2;
    for (const std::wstring& raw : paths) {
        if (raw.empty()) continue;
        std::wstring p = fullPath(raw);
        int at = -1;
        for (int i = 0; i < (int)g_docs.size(); i++)
            if (_wcsicmp(g_docs[(size_t)i]->path.c_str(), p.c_str()) == 0) at = i;
        if (at >= 0) {  // zaten açık: o sekmeye geç, dosya değiştiyse tazele
            Doc& d = *g_docs[(size_t)at];
            FILETIME t = fileTime(p);
            if (d.state != Doc::WAITING && CompareFileTime(&t, &d.mtime) != 0) queueLoad(d);
        } else {
            auto d = std::make_unique<Doc>();
            d->id = g_nextId++;
            d->path = p;
            d->title = fileNameOf(p);
            queueLoad(*d);
            g_docs.push_back(std::move(d));
            at = (int)g_docs.size() - 1;
        }
        if (first == -2) first = at;
    }
    if (first != -2) activate(first);
}

static void dropTexturedMeshes() {  // atlas sıfırlandı: eski doku koordinatları geçersiz
    for (auto& d : g_docs)
        if (d->set && d->set->textured) { releaseMeshes(*d); d->epoch++; d->pending = d->usedChunks; }
    sceneChanged();
}

static void onLoaderResults() {
    LoadResult r;
    while (g_loader.take(r)) {
        g_dirty = true;
        uploadAtlas();
        if (r.type == LoadJob::OPEN_JAR) {
            g_resTried = true;
            g_jarMs = r.ms;
            if (r.ok) {
                g_resOpen = true;
                g_resVersionName = widen(r.jarVersion);
                dropTexturedMeshes();
                if (r.user) {
                    writeAll(dataFile(L"jar.txt"), narrow(r.jarPath));
                    g_loader.textures = true;
                    toast(L"Dokular yüklendi: Minecraft " + g_resVersionName);
                }
            } else if (r.user) toast(L"Bu dosya geçerli bir Minecraft .jar dosyası değil", true);
            continue;
        }
        Doc* d = findDoc(r.docId);
        if (!d) continue;
        if (r.type == LoadJob::BUILD_SET) {
            d->building = false;
            if (!r.ok) { d->setTag = g_loader.tag(); toast(widen(r.error), true); continue; }
            if (r.data != d->data) continue;  // bu arada dosya yeniden yüklendi
        } else if (!r.ok) {
            if (d->state == Doc::READY) { toast(L"Yenilenemedi: " + widen(r.error), true); d->everComplete = true; continue; }
            d->state = Doc::FAILED;
            d->error = r.error;
            continue;
        } else {
            releaseMeshes(*d);
            const Model *o = d->data ? &d->data->model : nullptr, *n = &r.data->model;
            bool same = o && o->sx == n->sx && o->sy == n->sy && o->sz == n->sz;  // yenilemede görünüm korunur
            d->data = r.data;
            d->chunks = std::vector<Chunk>(d->data->chunkUsed.size());
            if (!same) {
                d->single = false;
                d->sliceMin = 0;
                d->sliceMax = n->sy - 1;
                d->matScroll = 0;
                fitCamera(*d);
            }
            d->state = Doc::READY;
            d->thumbDone = false;
            d->loadMs = r.ms;
            d->pending = 1;
            addRecent(d->path);
            if (n->blockCount == 0) toast(L"Bu yapıda hiç blok yok (tamamen hava)");
        }
        d->set = r.set;
        d->setTag = r.tag;
        d->materials = std::move(r.materials);
        d->epoch++;
        if (d == activeDoc()) sceneChanged();
    }
}

// ---------------------------------------------------------------- Dosya seçme, dokular
static void openDialog() {
    std::vector<wchar_t> buf(65536, 0);
    std::wstring initDir = g_recent.empty() ? L"" : dirOf(g_recent[0].path);
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hwnd;
    ofn.lpstrFilter = L"Minecraft şematikleri\0*.schem;*.litematic;*.bp;*.schematic;*.nbt\0Tüm dosyalar (*.*)\0*.*\0";
    ofn.lpstrFile = buf.data();
    ofn.nMaxFile = (DWORD)buf.size();
    if (!initDir.empty()) ofn.lpstrInitialDir = initDir.c_str();
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER | OFN_ALLOWMULTISELECT | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&ofn)) return;
    std::vector<std::wstring> parts;  // tek dosya: yol; çoklu: klasör, ad, ad...
    for (const wchar_t* p = buf.data(); *p; p += wcslen(p) + 1) parts.push_back(p);
    if (parts.size() > 1) {
        std::wstring dir = parts[0];
        if (!dir.empty() && dir.back() != L'\\') dir += L'\\';
        parts.erase(parts.begin());
        for (auto& p : parts) p = dir + p;
    }
    openPaths(parts);
}

static void openJars(std::vector<std::wstring> jars, bool user) {
    LoadJob j;
    j.type = LoadJob::OPEN_JAR; j.jars = std::move(jars); j.user = user;
    g_loader.push(std::move(j), true);
}

static void chooseJar() {
    wchar_t buf[MAX_PATH * 4] = {0}, appdata[MAX_PATH];
    std::wstring initDir;
    if (GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH)) initDir = std::wstring(appdata) + L"\\.minecraft\\versions";
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hwnd;
    ofn.lpstrFilter = L"Minecraft istemci jar'ı (*.jar)\0*.jar\0Tüm dosyalar (*.*)\0*.*\0";
    ofn.lpstrFile = buf;
    ofn.nMaxFile = (DWORD)(sizeof(buf) / sizeof(buf[0]));
    ofn.lpstrInitialDir = initDir.c_str();
    ofn.lpstrTitle = L"Dokular için Minecraft sürüm .jar dosyasını seç";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&ofn)) openJars({buf}, true);
}

static void beginDownload() {
    startTextureDownload(g_hwnd, WM_DOWNLOAD_DONE, &g_dl);
    SetTimer(g_hwnd, 2, 150, nullptr);
    g_dirty = true;
}

static void toggleTextures() {
    if (!g_resOpen) {
        if (g_dl.phase == DownloadState::RUNNING) toast(L"Dokular indiriliyor, biraz bekle");
        else if (g_resTried) beginDownload();
        return;
    }
    g_loader.textures = !g_loader.textures;
    saveSettings();
    toast(g_loader.textures ? L"Dokular açık" : L"Dokular kapalı");
}

static void saveScreenshot(const std::wstring& forced = L"") {
    present(false);
    int w = g_w, h = g_h, stride = (w * 3 + 3) & ~3;
    std::vector<uint8_t> img((size_t)stride * h);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, w, h, GL_BGR_EXT_, GL_UNSIGNED_BYTE, img.data());
    std::wstring out = forced;
    if (out.empty()) {
        Doc* d = activeDoc();
        wchar_t exe[MAX_PATH];
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        std::wstring base = d ? d->path.substr(0, d->path.find_last_of(L'.')) : dirOf(exe) + L"\\YukasuBuildLooker";
        SYSTEMTIME st;
        GetLocalTime(&st);
        wchar_t ts[64];
        swprintf(ts, 64, L"_%04d%02d%02d_%02d%02d%02d.bmp", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
        out = base + ts;
    }
    FILE* f = _wfopen(out.c_str(), L"wb");
    if (!f) { toast(L"Ekran görüntüsü kaydedilemedi", true); return; }
    BITMAPFILEHEADER bf{};
    BITMAPINFOHEADER bi{};
    bi.biSize = sizeof(bi); bi.biWidth = w; bi.biHeight = h; bi.biPlanes = 1; bi.biBitCount = 24; bi.biCompression = BI_RGB;
    bi.biSizeImage = (DWORD)img.size();
    bf.bfType = 0x4D42;
    bf.bfOffBits = sizeof(bf) + sizeof(bi);
    bf.bfSize = bf.bfOffBits + (DWORD)img.size();
    fwrite(&bf, sizeof(bf), 1, f);
    fwrite(&bi, sizeof(bi), 1, f);
    fwrite(img.data(), 1, img.size(), f);
    fclose(f);
    if (forced.empty()) toast(L"Kaydedildi: " + fileNameOf(out));
}

static void toggleFullscreen() {
    DWORD style = (DWORD)GetWindowLongW(g_hwnd, GWL_STYLE);
    if (!g_fullscreen) {
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        if (!GetWindowPlacement(g_hwnd, &g_prevPlacement) || !GetMonitorInfoW(MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTOPRIMARY), &mi)) return;
        SetWindowLongW(g_hwnd, GWL_STYLE, (LONG)(style & ~WS_OVERLAPPEDWINDOW));
        SetWindowPos(g_hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
                     mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    } else {
        SetWindowLongW(g_hwnd, GWL_STYLE, (LONG)(style | WS_OVERLAPPEDWINDOW));
        SetWindowPlacement(g_hwnd, &g_prevPlacement);
        SetWindowPos(g_hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }
    g_fullscreen = !g_fullscreen;
}

// ---------------------------------------------------------------- Dosya ilişkilendirme (yalnızca bu kullanıcı için)
static const wchar_t* PROGID = L"Software\\Classes\\YukasuBuildLooker.schematic";
static const wchar_t* ASSOC_EXT[4] = {L".schem", L".litematic", L".schematic", L".bp"};

static std::wstring regGet(const std::wstring& key, const wchar_t* name) {
    wchar_t b[1024] = L"";
    DWORD sz = sizeof(b);
    return RegGetValueW(HKEY_CURRENT_USER, key.c_str(), name, RRF_RT_REG_SZ, nullptr, b, &sz) == ERROR_SUCCESS ? b : L"";
}
static bool regSet(const std::wstring& key, const wchar_t* name, const std::wstring& v) {
    return RegSetKeyValueW(HKEY_CURRENT_USER, key.c_str(), name, REG_SZ, v.c_str(), (DWORD)((v.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
}
static void setAssoc(bool on) {
    const std::wstring id = L"YukasuBuildLooker.schematic", cls = L"Software\\Classes\\";
    bool ok = true;
    if (on) {
        wchar_t exe[MAX_PATH * 2];
        GetModuleFileNameW(nullptr, exe, MAX_PATH * 2);
        ok = regSet(PROGID, nullptr, L"Minecraft şematiği") && regSet(std::wstring(PROGID) + L"\\DefaultIcon", nullptr, std::wstring(exe) + L",0") &&
             regSet(std::wstring(PROGID) + L"\\shell\\open\\command", nullptr, L"\"" + std::wstring(exe) + L"\" \"%1\"");
        for (const wchar_t* e : ASSOC_EXT) {
            std::wstring old = regGet(cls + e, nullptr);
            if (old != id) regSet(std::wstring(PROGID) + L"\\onceki", e, old);  // kapatılınca geri konur
            ok = ok && regSet(cls + e, nullptr, id);
            regSet(cls + e + L"\\OpenWithProgids", id.c_str(), L"");
        }
    } else {
        for (const wchar_t* e : ASSOC_EXT) {
            if (regGet(cls + e, nullptr) == id) {
                std::wstring old = regGet(std::wstring(PROGID) + L"\\onceki", e);
                if (old.empty()) RegDeleteKeyValueW(HKEY_CURRENT_USER, (cls + e).c_str(), nullptr);
                else regSet(cls + e, nullptr, old);
            }
            RegDeleteKeyValueW(HKEY_CURRENT_USER, (cls + e + L"\\OpenWithProgids").c_str(), id.c_str());
        }
        RegDeleteTreeW(HKEY_CURRENT_USER, PROGID);
    }
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    g_assoc = regGet(cls + L".schem", nullptr) == id;
    toast(!ok ? L"İlişkilendirme yazılamadı" : on ? L"Şematikler artık bu programla açılacak" : L"İlişkilendirme kaldırıldı", !ok);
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
    std::string err;
    { std::lock_guard<std::mutex> lk(g_upd.mtx); err = g_upd.error; }
    g_dirty = true;
    if (ph == UpdateState::AVAILABLE && g_updateNow) beginUpdateDownload();
    else if (ph == UpdateState::UPTODATE && g_upd.manual) toast(L"Program güncel (v" APP_VERSION_W L")");
    else if (ph == UpdateState::FAILED && (g_updFromDownload || g_upd.manual)) toast(L"Güncelleme yapılamadı: " + widen(err), true);
    else if (ph == UpdateState::READY) {
        present();
        saveSettings();
        std::vector<std::wstring> files;
        for (auto& d : g_docs) if (d->state != Doc::FAILED) files.push_back(d->path);
        std::wstring e;
        if (applyUpdateAndRestart(&g_upd, files, e)) { DestroyWindow(g_hwnd); return; }
        g_upd.phase = UpdateState::FAILED;
        toast(L"Güncelleme uygulanamadı: " + e, true);
    }
}

static void onUpdateClicked() {
    int ph = g_upd.phase;
    if (ph == UpdateState::AVAILABLE || (ph == UpdateState::FAILED && g_updFromDownload)) beginUpdateDownload();
    else if (ph != UpdateState::CHECKING && ph != UpdateState::DOWNLOADING && ph != UpdateState::READY)
        startUpdateCheck(g_hwnd, WM_UPDATE_EVENT, &g_upd, true);
}

// ---------------------------------------------------------------- Tıklamalar
static void setQuality(Quality q) {
    if (q.ao != g_q.ao) for (auto& d : g_docs) d->epoch++;  // gölgeler mesh'in içinde
    g_q = q;
    saveSettings();
    sceneChanged();
}
static void showHome(int page) {
    if (g_page != page) g_scroll = 0;
    g_page = page;
    activate(-1);
}

// Tuşu ata, kaydet ve başka işlemden alındıysa söyle
static void assignKey(int action, int code) {
    int prev = keysAssign(action, code);
    saveSettings();
    if (prev >= 0) toast(keyName(code) + L" artık \"" + ACTIONS[action].label + L"\" için. \"" + ACTIONS[prev].label + L"\" tuşsuz kaldı.", true);
    g_dirty = true;
}
static void resetKeys() {
    if (keysAllDefault()) { toast(L"Tuşlar zaten varsayılan"); return; }
    if (!resetArmed()) {  // yanlışlıkla tıklamaya karşı ikinci tıklama iste
        g_resetArmed = GetTickCount64() + 4000;
        SetTimer(g_hwnd, 4, 4100, nullptr);
        return;
    }
    g_resetArmed = 0;
    keysReset();
    saveSettings();
    toast(L"Tüm tuşlar varsayılana döndü");
}

static void onButton(int id) {
    g_dirty = true;
    int wasCapturing = g_capture;
    g_capture = AC_NONE;
    if (id != B_KEYS_RESET) g_resetArmed = 0;
    Quality q = g_q;
    switch (id) {
    case B_NONE: return;
    case B_OPEN: case B_NEWTAB: openDialog(); return;
    case B_HOME: showHome(PAGE_HOME); return;
    case B_GEAR: showHome(PAGE_SETTINGS); return;
    case B_UPDATE: onUpdateClicked(); return;
    case B_TEX_DOWNLOAD: case B_SET_DOWNLOAD:
        if (g_dl.phase == DownloadState::RUNNING) toast(L"Dokular zaten indiriliyor");
        else beginDownload();
        return;
    case B_TEX_DISMISS: g_hideTexNotice = true; writeAll(dataFile(L"no_download.txt"), "1"); return;
    case B_SET_TEX: toggleTextures(); return;
    case B_SET_GRID: g_showGrid = !g_showGrid; break;
    case B_SET_HELP: g_showHelp = !g_showHelp; break;
    case B_SET_AUTOUPD: g_autoUpdate = !g_autoUpdate; break;
    case B_SET_AO: q.ao = !q.ao; setQuality(q); return;
    case B_SENS_MINUS: g_mouseSens = std::max(0.1f, roundf(g_mouseSens * 10.f - 1.f) / 10.f); break;
    case B_SENS_PLUS: g_mouseSens = std::min(5.f, roundf(g_mouseSens * 10.f + 1.f) / 10.f); break;
    case B_SPEED_MINUS: g_fpsSpeed = std::max(1.f, roundf(g_fpsSpeed) - (g_fpsSpeed > 20 ? 5.f : 1.f)); break;
    case B_SPEED_PLUS: g_fpsSpeed = std::min(200.f, roundf(g_fpsSpeed) + (g_fpsSpeed >= 20 ? 5.f : 1.f)); break;
    case B_SET_JAR: chooseJar(); return;
    case B_SET_KEYS: showHome(PAGE_KEYS); return;
    case B_KEYS_RESET: resetKeys(); return;
    case B_ASSOC: setAssoc(!g_assoc); return;
    case B_CLOSE_CURRENT: closeTab(g_active); return;
    case B_RETRY: if (Doc* d = activeDoc()) { d->state = Doc::WAITING; queueLoad(*d); } return;
    case B_RECENT_CLEAR: while (!g_recent.empty()) removeRecent(g_recent.size() - 1); return;
    default:
        if (id >= B_TABX0 && id < B_TABX0 + (int)g_docs.size()) closeTab(id - B_TABX0);
        else if (id >= B_TAB0 && id < B_TAB0 + (int)g_docs.size()) activate(id - B_TAB0);
        else if (id >= B_KEY0 && id < B_KEY0 + AC_COUNT) { if (wasCapturing != id - B_KEY0) g_capture = id - B_KEY0; }
        else if (id >= B_KEYR0 && id < B_KEYR0 + AC_COUNT) assignKey(id - B_KEYR0, ACTIONS[id - B_KEYR0].def);
        else if (id >= B_RECENTX0 && id < B_RECENTX0 + (int)g_recent.size()) removeRecent((size_t)(id - B_RECENTX0));
        else if (id >= B_RECENT0 && id < B_RECENT0 + (int)g_recent.size()) {
            Recent& r = g_recent[(size_t)(id - B_RECENT0)];
            r.exists = fileExists(r.path);
            if (r.exists) openPaths({std::wstring(r.path)});
            else toast(L"Dosya bulunamadı: " + fileNameOf(r.path), true);
        }
        else if (id >= B_SCALE0 && id < B_SCALE0 + 4) { q.scale = SCALE_OPTS[(size_t)(id - B_SCALE0)]; setQuality(q); }
        else if (id >= B_ANISO0 && id < B_ANISO0 + 4) { q.aniso = ANISO_OPTS[(size_t)(id - B_ANISO0)]; setQuality(q); }
        else if (id >= B_MSAA0 && id < B_MSAA0 + 4) { q.msaa = MSAA_OPTS[(size_t)(id - B_MSAA0)]; setQuality(q); }
        else if (id >= B_PRESET0 && id < B_PRESET0 + 4) setQuality(PRESETS[id - B_PRESET0]);
        else if (id >= B_THEME0 && id < B_THEME0 + 3) setTheme(id - B_THEME0);
        else if (id >= B_NAV0 && id < B_NAV0 + 3) { g_page = id - B_NAV0; g_scroll = 0; }
        return;
    }
    saveSettings();
    sceneChanged();
}

static const Hit* hitAt(int x, int y) {
    for (auto it = g_hits.rbegin(); it != g_hits.rend(); ++it)
        if (x >= it->x && x < it->x + it->w && y >= it->y && y < it->y + it->h) return &*it;
    return nullptr;
}

// Kısayol sayfasında yeni tuş beklenirken
static bool captureKey(int vk, int mods) {
    if ((mods & KM_ALT) && (vk == VK_F4 || vk == VK_SPACE)) return false;  // pencere kısayolları çalışmaya devam etsin
    int a = g_capture;
    bool held = ACTIONS[a].held;
    g_dirty = true;
    if (vk == VK_ESCAPE) { g_capture = AC_NONE; return true; }
    if (!held && (vk == VK_CONTROL || vk == VK_SHIFT || vk == VK_MENU)) return true;  // asıl tuşu bekle
    g_swallow = (WPARAM)vk;
    if (vk == VK_BACK && !mods) { g_capture = AC_NONE; assignKey(a, 0); return true; }
    int code = held ? vk : vk | mods;
    if (!keyAllowed(a, code)) { toast(L"Bu tuş kullanılamaz, başka bir tuş dene", true); return true; }
    g_capture = AC_NONE;
    assignKey(a, code);
    return true;
}

static void changeLayer(Doc& d, int by) {
    d.sliceMax += by;
    applySlice(d);
}

// Tuş kullanıldıysa true
static bool onKey(int k, bool repeat) {
    int mods = keysMods();
    if (repeat && g_swallow == (WPARAM)k) return true;
    g_swallow = 0;
    if (g_capture >= 0) return repeat || captureKey(k, mods);
    bool alt = mods & KM_ALT;
    if (k == VK_ESCAPE && !alt) {
        g_dirty = true;
        if (g_fps) exitFps();
        else if (g_active >= 0) showHome(PAGE_HOME);
        else if (g_page != PAGE_HOME) showHome(PAGE_HOME);
        else for (int i = 0; i < (int)g_docs.size(); i++) if (g_docs[(size_t)i]->id == g_lastDocId) { activate(i); break; }
        return true;
    }
    int a = keysFind(k, mods);
    bool layerKey = a >= AC_LAYER_UP && a <= AC_LAYER_DOWN10;
    if (a >= 0 && repeat && !layerKey && a != AC_TAB_NEXT && a != AC_TAB_PREV) return true;  // basılı tutunca tekrarlanmasın
    g_dirty = true;
    // Her yerde geçerli
    int n = (int)g_docs.size() + 1;
    switch (a) {
    case AC_TAB_NEXT: activate((g_active + 2) % n - 1); return true;
    case AC_TAB_PREV: activate((g_active + n) % n - 1); return true;
    case AC_TAB_CLOSE: closeTab(g_active); return true;
    case AC_FULLSCREEN: toggleFullscreen(); return true;
    case AC_SHOT: saveScreenshot(); return true;
    case AC_OPEN: exitFps(); openDialog(); return true;
    case AC_JAR: exitFps(); chooseJar(); return true;
    case AC_THEME: setTheme((g_theme + 1) % 3); return true;
    }

    Doc* d = activeDoc();
    if (!d) {
        if (alt) return false;
        if (k == VK_NEXT || k == VK_DOWN) g_scroll += px(k == VK_NEXT ? 400 : 60);
        if (k == VK_PRIOR || k == VK_UP) g_scroll -= px(k == VK_PRIOR ? 400 : 60);
        return true;
    }
    if (a == AC_RELOAD && d->state != Doc::WAITING) {
        if (d->state == Doc::FAILED) d->state = Doc::WAITING;
        queueLoad(*d);
        return true;
    }
    if (d->state != Doc::READY) return a >= 0;
    int top = d->data->model.sy - 1;
    switch (a) {
    case AC_FPS: if (g_fps) exitFps(); else enterFps(); break;
    case AC_TEXTURES: toggleTextures(); break;
    case AC_FIT: if (!g_fps) fitCamera(*d); break;
    case AC_GRID: g_showGrid = !g_showGrid; saveSettings(); sceneChanged(); break;
    case AC_HINTS: g_showHelp = !g_showHelp; saveSettings(); break;
    case AC_MATERIALS: g_showMaterials = !g_showMaterials; break;
    case AC_SINGLE:
        d->single = !d->single;
        if (d->single && d->sliceMax >= top) d->sliceMax = d->data->model.sy / 2;
        applySlice(*d);
        break;
    case AC_LAYER_UP: changeLayer(*d, 1); break;
    case AC_LAYER_DOWN: changeLayer(*d, -1); break;
    case AC_LAYER_UP10: changeLayer(*d, 10); break;
    case AC_LAYER_DOWN10: changeLayer(*d, -10); break;
    case AC_LAYER_ALL: d->single = false; d->sliceMax = top; applySlice(*d); break;
    case AC_LAYER_BOTTOM: d->sliceMax = 0; applySlice(*d); break;
    case AC_NONE: {  // ok tuşları başka işe atanmadıysa katman değiştirir
        bool used = alt || (k != VK_UP && k != VK_DOWN);
        for (int b : g_bind) used |= b == k;
        if (used) return !alt;
        changeLayer(*d, (k == VK_UP ? 1 : -1) * (mods & KM_CTRL ? 10 : 1));
        break;
    }
    }
    return true;
}

// ---------------------------------------------------------------- Pencere
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_SIZE:
        if (wp != SIZE_MINIMIZED) { g_w = std::max(1, (int)LOWORD(lp)); g_h = std::max(1, (int)HIWORD(lp)); g_tabReveal = true; }
        sceneChanged();
        return 0;
    case WM_GETMINMAXINFO:
        ((MINMAXINFO*)lp)->ptMinTrackSize = {px(720), px(480)};
        return 0;
    case WM_PAINT:
        ValidateRect(hwnd, nullptr);
        g_dirty = true;
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_TIMER:
        if (!(wp == 2 && g_dl.phase == DownloadState::RUNNING) && !(wp == 3 && g_upd.phase == UpdateState::DOWNLOADING)) KillTimer(hwnd, wp);
        g_dirty = true;
        return 0;
    case WM_LOADER: onLoaderResults(); return 0;
    case WM_MESH: return 0;  // ana döngüyü uyandırır
    case WM_UPDATE_EVENT: onUpdateEvent(); return 0;
    case WM_COPYDATA: {  // ikinci kez açılan program dosyalarını buraya yollar
        const COPYDATASTRUCT* cd = (const COPYDATASTRUCT*)lp;
        if (!cd || cd->dwData != COPYDATA_OPEN || cd->cbData > 1u << 20) return FALSE;
        std::wstring s((const wchar_t*)cd->lpData, cd->cbData / sizeof(wchar_t));
        std::vector<std::wstring> files;
        for (size_t a = 0; a < s.size();) {
            size_t b = std::min(s.size(), s.find(L'\n', a));
            if (b > a) files.push_back(s.substr(a, b - a));
            a = b + 1;
        }
        if (IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE);
        SetForegroundWindow(hwnd);
        openPaths(files);
        return TRUE;
    }
    case WM_INPUT:
        if (g_fps) {
            RAWINPUT ri;
            UINT sz = sizeof(ri);
            if (GetRawInputData((HRAWINPUT)lp, RID_INPUT, &ri, &sz, sizeof(RAWINPUTHEADER)) != (UINT)-1 && ri.header.dwType == RIM_TYPEMOUSE &&
                !(ri.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) {
                g_rawDx += ri.data.mouse.lLastX;
                g_rawDy += ri.data.mouse.lLastY;
            }
        }
        break;
    case WM_ACTIVATE: if (LOWORD(wp) == WA_INACTIVE) exitFps(); break;
    case WM_KILLFOCUS: exitFps(); if (g_capture >= 0) { g_capture = AC_NONE; g_dirty = true; } break;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            const Hit* h = hitAt(g_mouseX, g_mouseY);
            SetCursor(LoadCursor(nullptr, h && h->id != B_NONE ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_DOWNLOAD_DONE: {
        KillTimer(hwnd, 2);
        std::wstring path;
        std::string e;
        { std::lock_guard<std::mutex> lk(g_dl.mtx); path = g_dl.resultPath; e = g_dl.error; }
        bool ok = g_dl.phase == DownloadState::DONE;
        if (g_exitAfterDownload) {
            if (!ok) writeAll(dataFile(L"download_error.txt"), e);
            PostQuitMessage(ok ? 0 : 2);
            return 0;
        }
        if (ok) openJars({path}, true);
        else toast(L"Dokular indirilemedi: " + widen(e), true);
        g_dirty = true;
        return 0;
    }
    case WM_DROPFILES: {
        HDROP drop = (HDROP)wp;
        std::vector<std::wstring> files;
        UINT n = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
        for (UINT i = 0; i < n; i++) {
            std::wstring s(DragQueryFileW(drop, i, nullptr, 0) + 1, 0);
            s.resize(DragQueryFileW(drop, i, &s[0], (UINT)s.size()));
            files.push_back(s);
        }
        DragFinish(drop);
        SetForegroundWindow(hwnd);
        openPaths(files);
        return 0;
    }
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN: {
        if (g_fps) return 0;
        g_mouseX = GET_X_LPARAM(lp);
        g_mouseY = GET_Y_LPARAM(lp);
        if (const Hit* h = hitAt(g_mouseX, g_mouseY)) {
            int id = h->id;
            if (msg == WM_LBUTTONDOWN) onButton(id);
            else if (msg == WM_MBUTTONDOWN) {
                if (id >= B_TABX0) closeTab(id - B_TABX0);
                else if (id >= B_TAB0) closeTab(id - B_TAB0);
            }
            return 0;
        }
        g_capture = AC_NONE;
        g_dirty = true;
        if (!readyDoc() || g_mouseY < tabBarH()) return 0;
        SetCapture(hwnd);
        if (msg == WM_LBUTTONDOWN && !(GetKeyState(VK_SHIFT) & 0x8000)) g_dragL = true;
        else g_dragR = true;
        g_lastMx = g_mouseX;
        g_lastMy = g_mouseY;
        return 0;
    }
    case WM_LBUTTONUP: case WM_RBUTTONUP: case WM_MBUTTONUP:
        if (g_dragL || g_dragR) { g_dragL = g_dragR = false; ReleaseCapture(); g_dirty = true; }
        return 0;
    case WM_MOUSELEAVE: g_mouseX = g_mouseY = -1; g_dirty = true; return 0;
    case WM_MOUSEMOVE: {
        if (g_fps) return 0;
        int mx = GET_X_LPARAM(lp), my = GET_Y_LPARAM(lp);
        TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0};
        TrackMouseEvent(&tme);
        const Hit *a = hitAt(g_mouseX, g_mouseY), *b = hitAt(mx, my);
        if (a != b) g_dirty = true;  // vurgulama değişti
        g_mouseX = mx; g_mouseY = my;
        int dx = mx - g_lastMx, dy = my - g_lastMy;
        g_lastMx = mx; g_lastMy = my;
        Doc* d = readyDoc();
        if (!d || (!g_dragL && !g_dragR)) return 0;
        Camera& c = d->cam;
        if (g_dragL) {
            c.yaw -= dx * 0.008f;
            c.pitch = std::max(-1.55f, std::min(1.55f, c.pitch + dy * 0.008f));
        } else {
            float eye[3], right[3], up[3], fwd[3];
            cameraVectors(c, false, eye, right, up, fwd);
            float k = 2.f * c.dist * tanf(FOV * 0.5f * 3.14159265f / 180.f) / viewH();
            c.tx -= (right[0] * dx - up[0] * dy) * k;
            c.ty -= (right[1] * dx - up[1] * dy) * k;
            c.tz -= (right[2] * dx - up[2] * dy) * k;
        }
        sceneChanged();
        return 0;
    }
    case WM_MOUSEWHEEL: {
        float t = GET_WHEEL_DELTA_WPARAM(wp) / 120.f;
        g_dirty = true;
        if (g_fps) { g_fpsSpeed = std::max(1.f, std::min(200.f, g_fpsSpeed * powf(1.25f, t))); return 0; }
        POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ScreenToClient(hwnd, &pt);
        if (pt.y < tabBarH()) { g_tabScroll -= t * px(120); return 0; }
        Doc* d = activeDoc();
        if (!d) { g_scroll -= t * px(90); return 0; }
        if (d->state != Doc::READY) return 0;
        if (g_showMaterials && pt.x > g_w - materialsW() - px(12)) d->matScroll -= (int)roundf(t * 3);
        else { d->cam.dist = std::max(1.f, std::min(20000.f, d->cam.dist * powf(0.87f, t))); sceneChanged(); }
        return 0;
    }
    case WM_KEYDOWN: onKey((int)wp, lp & 0x40000000); return 0;
    case WM_SYSKEYDOWN:  // Alt'lı tuşlar ve F10
        if (onKey((int)wp, lp & 0x40000000)) return 0;
        break;
    case WM_SYSCHAR: if (wp != ' ') return 0; break;  // atanmış Alt+harf için uyarı sesi çıkmasın
    case WM_DESTROY:
        exitFps();
        saveSettings();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// Program zaten açıksa dosyaları ona yolla ve onu öne getir
static bool forwardToRunning(const std::vector<std::wstring>& files) {
    HWND w = nullptr;
    for (int i = 0; i < 100 && !(w = FindWindowW(WND_CLASS, nullptr)); i++) Sleep(50);  // ilk örnek henüz açılıyor olabilir
    if (!w) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    AllowSetForegroundWindow(pid);
    std::wstring s;
    for (auto& f : files) s += fullPath(f) + L"\n";
    COPYDATASTRUCT cd{COPYDATA_OPEN, (DWORD)(s.size() * sizeof(wchar_t)), (void*)s.data()};
    DWORD_PTR res = 0;
    if (!SendMessageTimeoutW(w, WM_COPYDATA, 0, (LPARAM)&cd, SMTO_ABORTIFHUNG, 10000, &res) || !res) return false;
    SetForegroundWindow(w);  // öne getirme hakkı kullanıcının yeni başlattığı bu süreçte
    return true;
}

static void pumpMessages(bool& quit, int& code) {
    MSG msg;
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) { quit = true; code = (int)msg.wParam; return; }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

static void writeStats(const std::wstring& path) {  // geliştirme: yükleme ve çizim süreleri
    std::string s;
    char b[400];
    for (auto& dp : g_docs) {
        Doc& d = *dp;
        if (d.state != Doc::READY) { s += "FAILED " + narrow(d.title) + ": " + d.error + "\n"; continue; }
        size_t quads = 0, bytes = 0;
        for (auto& c : d.chunks) { quads += (size_t)(c.opaque.count + c.trans.count) / 4; bytes += c.opaque.bytes() + c.trans.bytes(); }
        snprintf(b, sizeof(b), "%s blocks=%llu chunks=%d quads=%zu vram=%.1fMB load=%.0fms first=%.0fms all=%.0fms pending=%d\n", narrow(d.title).c_str(),
                 (unsigned long long)d.data->model.blockCount, d.usedChunks, quads, bytes / 1048576.0, d.loadMs, d.firstMs, d.totalMs, d.pending);
        s += b;
    }
    if (Doc* d = readyDoc()) {
        glSwapInterval(0);
        auto t0 = std::chrono::steady_clock::now();
        long drawn = 0;
        for (int i = 0; i < 120; i++) { d->cam.yaw += 0.0523599f; g_sceneDirty = true; present(); glFinish(); drawn += g_drawnChunks; }
        double scene = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 120;
        t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < 120; i++) { present(); glFinish(); }
        double ui = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 120;
        snprintf(b, sizeof(b), "jar=%.0fms frame=%.2fms ui_only=%.2fms drawn_chunks=%.0f size=%dx%d msaa=%d scale=%d\n", g_jarMs, scene, ui, drawn / 120.0, g_w, g_h, g_target.samples, g_q.scale);
        s += b;
    }
    if (FILE* f = _wfopen(path.c_str(), L"wb")) { fwrite(s.data(), 1, s.size(), f); fclose(f); }
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, PWSTR, int show) {
    SetProcessDPIAware();
    std::vector<std::wstring> files;
    std::wstring shotPath, statsPath, jarReq;
    int layerReq = -1, pageReq = -1, quality = -1, theme = -1, tabReq = -1, captureReq = -1, reqW = 0, reqH = 0;
    float cam[3] = {0, 0, 0}, scrollReq = 0;
    bool camReq = false, noTex = false, autoDownload = false, forceFps = false, updated = false, noUpdateCheck = false, noGrid = false;
    int argc = 0;
    if (LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc)) {
        for (int i = 1; i < argc; i++) {
            std::wstring a = argv[i];
            auto next = [&] { return i + 1 < argc ? argv[++i] : (LPWSTR)L"0"; };
            if (a == L"--shot") shotPath = next();
            else if (a == L"--stats") statsPath = next();
            else if (a == L"--jar") jarReq = next();
            else if (a == L"--cam") { camReq = true; for (float& c : cam) c = (float)_wtof(next()); }
            else if (a == L"--layer") layerReq = _wtoi(next());
            else if (a == L"--quality") quality = _wtoi(next());
            else if (a == L"--theme") theme = _wtoi(next());
            else if (a == L"--tab") tabReq = _wtoi(next());
            else if (a == L"--size") { reqW = _wtoi(next()); reqH = _wtoi(next()); }
            else if (a == L"--scroll") scrollReq = (float)_wtof(next());
            else if (a == L"--materials") g_showMaterials = true;
            else if (a == L"--notex") noTex = true;
            else if (a == L"--nogrid") noGrid = true;
            else if (a == L"--download") autoDownload = true;
            else if (a == L"--exit-after-download") g_exitAfterDownload = true;
            else if (a == L"--menu") pageReq = PAGE_HOME;
            else if (a == L"--settings") pageReq = PAGE_SETTINGS;
            else if (a == L"--keys") pageReq = PAGE_KEYS;
            else if (a == L"--fps") forceFps = true;
            else if (a == L"--capture") captureReq = _wtoi(next());
            else if (a == L"--updated") updated = true;
            else if (a == L"--no-update-check") noUpdateCheck = true;
            else if (a == L"--update-now") g_updateNow = true;
            else if (!a.empty() && a[0] != L'-') files.push_back(a);
        }
        LocalFree(argv);
    }
    bool test = !shotPath.empty() || !statsPath.empty();
    g_persist = !test;

    // Tek örnek: açık olan varsa dosyaları ona devret
    HANDLE mutex = nullptr;
    if (!test && !g_exitAfterDownload) {
        mutex = CreateMutexW(nullptr, FALSE, L"Local\\YukasuBuildLooker.TekOrnek");
        DWORD r = WaitForSingleObject(mutex, updated ? 10000 : 0);  // güncellemede eski sürümün kapanmasını bekle
        if (r == WAIT_TIMEOUT && forwardToRunning(files)) return 0;
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_OWNDC | CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hi;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = wc.hIconSm = LoadIconW(hi, MAKEINTRESOURCEW(1));
    wc.lpszClassName = test ? L"YukasuBuildLookerTest" : WND_CLASS;
    RegisterClassExW(&wc);
    loadSettings();
    if (quality >= 0 && quality < 4) g_q = PRESETS[quality];
    if (theme >= 0 && theme < 3) { g_theme = theme; T = &THEMES[theme]; }
    if (noTex) g_loader.textures = false;
    if (noGrid) g_showGrid = false;

    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    int ww = reqW ? reqW : std::min(1600, sw * 3 / 4), wh = reqH ? reqH : std::min(1000, sh * 3 / 4);
    g_hwnd = CreateWindowExW(WS_EX_ACCEPTFILES, wc.lpszClassName, L"YukasuBuildLooker", WS_OVERLAPPEDWINDOW, (sw - ww) / 2, (sh - wh) / 2, ww, wh,
                             nullptr, nullptr, hi, nullptr);
    if (!g_hwnd) return 1;
    g_hdc = GetDC(g_hwnd);
    PIXELFORMATDESCRIPTOR pfd{};
    pfd.nSize = sizeof(pfd); pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA; pfd.cColorBits = 32; pfd.cDepthBits = 24;
    SetPixelFormat(g_hdc, ChoosePixelFormat(g_hdc, &pfd), &pfd);
    HGLRC glrc = wglCreateContext(g_hdc);
    if (!glrc || !wglMakeCurrent(g_hdc, glrc)) {
        MessageBoxW(nullptr, L"OpenGL başlatılamadı. Ekran kartı sürücülerini güncelleyin.", L"YukasuBuildLooker", MB_ICONERROR);
        return 1;
    }
    glLoadExtensions();
    glSwapInterval(1);
    glDisable(GL_CULL_FACE);
    glShadeModel(GL_SMOOTH);
    uiInit(g_hdc);
    applyTitleBarTheme();
    loadRecent();
    cleanupOldExe();
    g_hideTexNotice = test || fileExists(dataFile(L"no_download.txt"));
    uploadAtlas();
    RAWINPUTDEVICE rid{0x01, 0x02, 0, g_hwnd};  // FPS modu için ham fare hareketi
    RegisterRawInputDevices(&rid, 1, sizeof(rid));

    g_pool.start(g_hwnd, WM_MESH);
    g_loader.start(g_hwnd, WM_LOADER);
    std::string cfg = readAll(dataFile(L"jar.txt"));
    while (!cfg.empty() && isspace((unsigned char)cfg.back())) cfg.pop_back();
    openJars({jarReq, widen(cfg), findMinecraftJar(), findDownloadedJar()}, false);
    activate(-1);
    openPaths(files);

    RECT rc;
    GetClientRect(g_hwnd, &rc);
    g_w = std::max(1, (int)rc.right);
    g_h = std::max(1, (int)rc.bottom);
    bool quit = false;
    int code = 0;

    if (test) {  // otomatik test: her şey hazır olana kadar bekle, çiz, kaydet, çık
        ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
        auto settle = [&] { do { pumpMessages(quit, code); pumpMeshes(); if (!g_docs.empty()) present(); else Sleep(1); } while (busy() && !quit); };
        settle();
        if (tabReq >= 0) { activate(tabReq - 1); settle(); }
        if (Doc* d = readyDoc()) {
            if (camReq) { d->cam.yaw = cam[0] * 3.14159265f / 180.f; d->cam.pitch = cam[1] * 3.14159265f / 180.f; d->cam.dist *= cam[2]; }
            if (layerReq >= 0) { d->single = true; d->sliceMax = layerReq; applySlice(*d); }
            if (forceFps) { g_fps = true; d->cam.ex = d->data->model.sx * 0.5f; d->cam.ey = 2.6f; d->cam.ez = d->data->model.sz * 0.5f; d->cam.pitch = 0.05f; }
            settle();
        }
        if (pageReq >= 0) showHome(pageReq);
        if (captureReq >= 0 && captureReq < AC_COUNT) g_capture = captureReq;
        g_dt = 10;  // geçiş animasyonlarını atla
        present(false);
        g_scroll = scrollReq;
        sceneChanged();
        if (!shotPath.empty()) saveScreenshot(shotPath);
        if (!statsPath.empty()) writeStats(statsPath);
        g_pool.stop();
        g_loader.stop();
        return 0;
    }

    if (pageReq >= 0) showHome(pageReq);
    pumpMeshes();
    present();  // pencere boş görünmeden ilk kare hazır olsun
    ShowWindow(g_hwnd, show);
    if (updated) toast(L"Güncelleme tamamlandı: v" APP_VERSION_W);
    if (autoDownload) beginDownload();
    if ((g_autoUpdate || g_updateNow) && !noUpdateCheck && !g_exitAfterDownload) startUpdateCheck(g_hwnd, WM_UPDATE_EVENT, &g_upd, g_updateNow);

    LARGE_INTEGER freq, last, now;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&last);
    for (;;) {
        pumpMessages(quit, code);
        if (quit) break;
        QueryPerformanceCounter(&now);
        g_dt = std::min(0.1f, (float)(now.QuadPart - last.QuadPart) / (float)freq.QuadPart);
        last = now;
        g_time = fmodf(g_time + g_dt, 1000.f);

        Doc* d = readyDoc();
        bool moving = false;
        if (d && GetForegroundWindow() == g_hwnd) {
            Camera& c = d->cam;
            if (g_fps && (g_rawDx || g_rawDy)) {
                float k = 0.0022f * g_mouseSens;
                c.yaw -= g_rawDx * k;
                c.pitch = std::max(-1.55f, std::min(1.55f, c.pitch + g_rawDy * k));
                g_rawDx = g_rawDy = 0;
                sceneChanged();
            }
            auto down = [](int k) { return (GetAsyncKeyState(k) & 0x8000) != 0; };
            float f = (float)keyHeld(AC_FORWARD) - (float)keyHeld(AC_BACK), r = (float)keyHeld(AC_RIGHT) - (float)keyHeld(AC_LEFT);
            float u = (float)keyHeld(AC_UP) - (float)keyHeld(AC_DOWN);
            if (down(VK_MENU) || down(VK_LWIN) || down(VK_RWIN)) f = r = u = 0;
            moving = (f != 0 || r != 0 || u != 0) && !g_dragL && !g_dragR;
            if (moving) {
                float speed = (g_fps ? g_fpsSpeed : std::max(8.f, c.dist * 0.9f)) * g_dt * (keyHeld(AC_FAST) ? 3.f : 1.f);
                float len = std::max(1.f, sqrtf(f * f + r * r));
                float sy = sinf(c.yaw), cy = cosf(c.yaw);
                float dx = (-sy * f + cy * r) / len * speed, dz = (-cy * f - sy * r) / len * speed, dy = u * speed;
                if (g_fps) { c.ex += dx; c.ey += dy; c.ez += dz; }
                else { c.tx += dx; c.ty += dy; c.tz += dz; }
                sceneChanged();
            }
        }
        pumpMeshes();
        if (IsIconic(g_hwnd)) { if (g_ready.empty()) WaitMessage(); continue; }
        if (g_dirty || g_animating) {
            g_dirty = false;
            auto t0 = std::chrono::steady_clock::now();
            present();
            // Pencere örtülüyken dikey eşitleme beklemeyebilir; işlemciyi boşa yakma
            if (std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(4)) Sleep(4);
        } else if (!moving && g_ready.empty()) {
            WaitMessage();
            QueryPerformanceCounter(&last);
        }
    }
    g_pool.stop();
    g_loader.stop();
    if (mutex) { ReleaseMutex(mutex); CloseHandle(mutex); }
    return code;
}
