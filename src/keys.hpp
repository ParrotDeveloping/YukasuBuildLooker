// Değiştirilebilir kısayollar: işlem listesi, atama, adlandırma ve kaydetme
#pragma once
#include <string>

enum Action {
    AC_NONE = -1,
    AC_OPEN, AC_TAB_NEXT, AC_TAB_PREV, AC_TAB_CLOSE, AC_RELOAD,
    AC_FORWARD, AC_BACK, AC_LEFT, AC_RIGHT, AC_UP, AC_DOWN, AC_FAST, AC_FIT, AC_FPS,
    AC_LAYER_UP, AC_LAYER_DOWN, AC_LAYER_UP10, AC_LAYER_DOWN10, AC_SINGLE, AC_LAYER_ALL, AC_LAYER_BOTTOM,
    AC_MATERIALS, AC_TEXTURES, AC_JAR, AC_GRID, AC_THEME, AC_HINTS, AC_SHOT, AC_FULLSCREEN,
    AC_COUNT
};

// Atama = sanal tuş kodu | değiştirici tuşlar; 0 = atanmamış
enum { KM_CTRL = 0x100, KM_SHIFT = 0x200, KM_ALT = 0x400, KM_ALL = 0x700 };

struct ActionInfo {
    const wchar_t* id;     // settings.ini'deki adı
    const wchar_t* label;
    int def;
    bool held;             // basılı tutulan hareket tuşu: tek tuş, Ctrl/Shift de olabilir
};
extern const ActionInfo ACTIONS[AC_COUNT];
extern int g_bind[AC_COUNT];

void keysLoad(const std::wstring& ini);
void keysSave(const std::wstring& ini);
void keysReset();
bool keysAllDefault();

// Tuşu atar; aynı tuşu kullanan başka işlem varsa ondan alır ve onu döner (yoksa AC_NONE)
int keysAssign(int action, int code);
// Basılan tuşa karşılık gelen işlem. Tam eşleşme yoksa fazladan basılı Ctrl/Shift yok sayılır
// (hareket ederken Shift basılıyken de V, M vb. çalışsın). Hareket tuşlarını döndürmez.
int keysFind(int vk, int mods);
int keysMods();            // şu an basılı değiştirici tuşlar
bool keyHeld(int action);  // hareket tuşu şu an basılı mı
bool keyAllowed(int action, int code);

std::wstring keyName(int code);  // "Ctrl+Shift+Tab"; atanmamışsa boş
