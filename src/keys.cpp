#include "keys.hpp"
#include <windows.h>

const ActionInfo ACTIONS[AC_COUNT] = {
    {L"ac", L"Şematik aç", KM_CTRL | 'O', false},
    {L"sonraki_sekme", L"Sonraki sekme", KM_CTRL | VK_TAB, false},
    {L"onceki_sekme", L"Önceki sekme", KM_CTRL | KM_SHIFT | VK_TAB, false},
    {L"sekme_kapat", L"Sekmeyi kapat", KM_CTRL | VK_F4, false},
    {L"yeniden_yukle", L"Dosyayı yeniden yükle", VK_F5, false},

    {L"ileri", L"İleri", 'W', true},
    {L"geri", L"Geri", 'S', true},
    {L"sol", L"Sola", 'A', true},
    {L"sag", L"Sağa", 'D', true},
    {L"yukari", L"Yukarı", VK_SPACE, true},
    {L"asagi", L"Aşağı", VK_SHIFT, true},
    {L"hizli", L"Hızlı hareket", VK_CONTROL, true},
    {L"sigdir", L"Yapıyı ekrana sığdır", 'F', false},
    {L"fps", L"FPS modu", 'V', false},

    {L"katman_yukari", L"Bir katman yukarı", VK_PRIOR, false},
    {L"katman_asagi", L"Bir katman aşağı", VK_NEXT, false},
    {L"katman_yukari_10", L"On katman yukarı", KM_CTRL | VK_PRIOR, false},
    {L"katman_asagi_10", L"On katman aşağı", KM_CTRL | VK_NEXT, false},
    {L"tek_katman", L"Sadece tek katman", 'L', false},
    {L"tum_katmanlar", L"Tüm katmanlar", VK_HOME, false},
    {L"en_alt_katman", L"En alt katman", VK_END, false},

    {L"malzemeler", L"Malzeme listesi", 'M', false},
    {L"dokular", L"Dokuları aç / kapat", 'T', false},
    {L"jar", L"Doku .jar dosyası seç", KM_CTRL | 'J', false},
    {L"izgara", L"Izgara", 'G', false},
    {L"tema", L"Temayı değiştir", 'B', false},
    {L"ipuclari", L"İpuçlarını gizle / göster", 'H', false},
    {L"ekran_goruntusu", L"Ekran görüntüsü", VK_F2, false},
    {L"tam_ekran", L"Tam ekran", VK_F11, false},
};
int g_bind[AC_COUNT];

static bool isModifier(int vk) {
    return vk == VK_CONTROL || vk == VK_SHIFT || vk == VK_MENU || (vk >= VK_LSHIFT && vk <= VK_RMENU);
}

bool keyAllowed(int action, int code) {
    int vk = code & 0xFF;
    if (!code) return true;
    if ((code & ~(0xFF | KM_ALL)) || vk < 8 || vk >= 0xE5 || vk == VK_ESCAPE || vk == VK_LWIN || vk == VK_RWIN || vk == VK_MENU) return false;
    if (ACTIONS[action].held) return !(code & KM_ALL);
    if (isModifier(vk)) return false;
    return !((code & KM_ALT) && (vk == VK_F4 || vk == VK_SPACE || vk == VK_TAB));  // Windows'un kendi kısayolları
}

void keysReset() {
    for (int i = 0; i < AC_COUNT; i++) g_bind[i] = ACTIONS[i].def;
}
bool keysAllDefault() {
    for (int i = 0; i < AC_COUNT; i++) if (g_bind[i] != ACTIONS[i].def) return false;
    return true;
}

void keysLoad(const std::wstring& ini) {
    keysReset();
    if (ini.empty()) return;
    for (int i = 0; i < AC_COUNT; i++) {
        int c = (int)GetPrivateProfileIntW(L"tuslar", ACTIONS[i].id, ACTIONS[i].def, ini.c_str());
        if (keyAllowed(i, c)) g_bind[i] = c;
    }
    // Aynı tuş iki işlemde kalmasın; kullanıcının değiştirdiği öncelikli
    for (int i = 0; i < AC_COUNT; i++)
        for (int j = 0; j < AC_COUNT; j++)
            if (i != j && g_bind[i] && g_bind[i] == g_bind[j] && (g_bind[j] == ACTIONS[j].def || j > i) && g_bind[i] != ACTIONS[i].def) g_bind[j] = 0;
}

void keysSave(const std::wstring& ini) {
    if (ini.empty()) return;
    for (int i = 0; i < AC_COUNT; i++)  // varsayılanlar yazılmaz
        WritePrivateProfileStringW(L"tuslar", ACTIONS[i].id, g_bind[i] == ACTIONS[i].def ? nullptr : std::to_wstring(g_bind[i]).c_str(), ini.c_str());
}

int keysAssign(int action, int code) {
    int prev = AC_NONE;
    if (code)
        for (int i = 0; i < AC_COUNT; i++)
            if (i != action && g_bind[i] == code) { g_bind[i] = 0; prev = i; }
    g_bind[action] = code;
    return prev;
}

int keysFind(int vk, int mods) {
    int best = AC_NONE, bestMods = -1;
    for (int i = 0; i < AC_COUNT; i++) {
        if (ACTIONS[i].held || (g_bind[i] & 0xFF) != vk || !vk) continue;
        int m = g_bind[i] & KM_ALL;
        if ((m & KM_ALT) != (mods & KM_ALT) || (m & ~mods)) continue;
        if (m > bestMods) { best = i; bestMods = m; }
        if (m == mods) return i;
    }
    return best;
}

int keysMods() {
    return (GetKeyState(VK_CONTROL) & 0x8000 ? KM_CTRL : 0) | (GetKeyState(VK_SHIFT) & 0x8000 ? KM_SHIFT : 0) |
           (GetKeyState(VK_MENU) & 0x8000 ? KM_ALT : 0);
}

bool keyHeld(int action) {
    int vk = g_bind[action] & 0xFF;
    if (!vk || !(GetAsyncKeyState(vk) & 0x8000)) return false;
    int mods = keysMods();
    if (mods && !isModifier(vk))  // Ctrl+W gibi bir kısayol atanmışsa ona basınca yürüme
        for (int i = 0; i < AC_COUNT; i++)
            if (g_bind[i] == (vk | mods)) return false;
    return true;
}

static std::wstring vkName(int vk) {
    if (vk >= VK_F1 && vk <= VK_F24) return L"F" + std::to_wstring(vk - VK_F1 + 1);
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return L"Num " + std::to_wstring(vk - VK_NUMPAD0);
    switch (vk) {
    case VK_CONTROL: return L"Ctrl";
    case VK_SHIFT: return L"Shift";
    case VK_MENU: return L"Alt";
    case VK_SPACE: return L"Space";
    case VK_TAB: return L"Tab";
    case VK_RETURN: return L"Enter";
    case VK_BACK: return L"Backspace";
    case VK_PRIOR: return L"PgUp";
    case VK_NEXT: return L"PgDn";
    case VK_HOME: return L"Home";
    case VK_END: return L"End";
    case VK_INSERT: return L"Insert";
    case VK_DELETE: return L"Delete";
    case VK_UP: return L"Yukarı ok";
    case VK_DOWN: return L"Aşağı ok";
    case VK_LEFT: return L"Sol ok";
    case VK_RIGHT: return L"Sağ ok";
    case VK_CAPITAL: return L"Caps Lock";
    case VK_NUMLOCK: return L"Num Lock";
    case VK_SCROLL: return L"Scroll Lock";
    case VK_PAUSE: return L"Pause";
    case VK_APPS: return L"Menü";
    case VK_ADD: return L"Num +";
    case VK_SUBTRACT: return L"Num -";
    case VK_MULTIPLY: return L"Num *";
    case VK_DIVIDE: return L"Num /";
    case VK_DECIMAL: return L"Num ,";
    }
    wchar_t c = (wchar_t)(MapVirtualKeyW((UINT)vk, MAPVK_VK_TO_CHAR) & 0xFFFF);  // klavye düzenindeki harf (Ğ, Ş, Ö…)
    if (c > 32) {
        wchar_t up = c;
        LCMapStringEx(L"tr-TR", LCMAP_UPPERCASE | LCMAP_LINGUISTIC_CASING, &c, 1, &up, 1, nullptr, nullptr, 0);
        return std::wstring(1, up);
    }
    return L"Tuş " + std::to_wstring(vk);
}

std::wstring keyName(int code) {
    if (!code) return L"";
    std::wstring s;
    if (code & KM_CTRL) s += L"Ctrl+";
    if (code & KM_ALT) s += L"Alt+";
    if (code & KM_SHIFT) s += L"Shift+";
    return s + vkName(code & 0xFF);
}
