#include "update.hpp"

#include <cstdio>
#include <thread>
#include <vector>

#include "download.hpp"
#include "json.hpp"
#include "version.hpp"

namespace {

const wchar_t* API_LATEST = L"https://api.github.com/repos/" APP_REPO_W L"/releases/latest";
const char* ASSET_NAME = "YukasuBuildLooker.exe";

std::wstring widenU(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}

std::wstring exePath() {
    wchar_t buf[MAX_PATH * 4];
    DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof(buf) / sizeof(buf[0])));
    return n ? std::wstring(buf, n) : L"";
}

void parseVer(const std::string& s, int v[3]) {
    v[0] = v[1] = v[2] = 0;
    size_t i = 0;
    while (i < s.size() && !isdigit((unsigned char)s[i])) i++;
    for (int k = 0; k < 3 && i < s.size(); k++) {
        int x = 0;
        while (i < s.size() && isdigit((unsigned char)s[i])) x = x * 10 + (s[i++] - '0');
        v[k] = x;
        if (i < s.size() && s[i] == '.') i++;
        else break;
    }
}

void checkWorker(HWND wnd, UINT msg, UpdateState* st) {
    std::vector<uint8_t> data;
    std::string err;
    auto fail = [&](const std::string& e) {
        { std::lock_guard<std::mutex> lk(st->mtx); st->error = e; }
        st->phase = UpdateState::FAILED;
        PostMessageW(wnd, msg, 0, 0);
    };
    if (!httpsGet(API_LATEST, data, err)) return fail(err);
    std::string txt(data.begin(), data.end());
    JVal rel;
    if (!JParser(txt).parse(rel)) return fail("Sürüm bilgisi okunamadı");
    std::string tag = rel.str("tag_name");
    if (tag.empty()) return fail("Sürüm bilgisi okunamadı");
    std::string url, sha;
    if (const JVal* as = rel.get("assets"); as && as->type == JVal::ARR)
        for (const JVal& a : as->arr)
            if (a.str("name") == ASSET_NAME) {
                url = a.str("browser_download_url");
                std::string dg = a.str("digest");
                if (dg.rfind("sha256:", 0) == 0) sha = dg.substr(7);
                break;
            }
    std::string ver = tag[0] == 'v' || tag[0] == 'V' ? tag.substr(1) : tag;
    std::string notes = rel.str("body");
    if (notes.size() > 600) notes = notes.substr(0, 600) + "...";
    {
        std::lock_guard<std::mutex> lk(st->mtx);
        st->latest = ver;
        st->notes = notes;
        st->assetUrl = widenU(url);
        st->sha256 = sha;
    }
    bool newer = compareVersions(ver, APP_VERSION) > 0 && !url.empty();
    st->phase = newer ? UpdateState::AVAILABLE : UpdateState::UPTODATE;
    PostMessageW(wnd, msg, 0, 0);
}

void downloadWorker(HWND wnd, UINT msg, UpdateState* st) {
    std::wstring url;
    std::string sha;
    { std::lock_guard<std::mutex> lk(st->mtx); url = st->assetUrl; sha = st->sha256; }
    std::vector<uint8_t> data;
    std::string err;
    auto fail = [&](const std::string& e) {
        { std::lock_guard<std::mutex> lk(st->mtx); st->error = e; }
        st->phase = UpdateState::FAILED;
        PostMessageW(wnd, msg, 0, 0);
    };
    if (!httpsGet(url, data, err, &st->got, &st->total)) return fail(err);
    if (data.size() < 64 * 1024 || data[0] != 'M' || data[1] != 'Z') return fail("İndirilen dosya geçerli bir program değil");
    if (!sha.empty() && sha256Hex(data) != sha) return fail("İndirilen dosya bozuk (SHA256 eşleşmedi), tekrar dene");
    std::wstring exe = exePath();
    if (exe.empty()) return fail("Program konumu bulunamadı");
    std::wstring out = exe + L".new";
    FILE* f = _wfopen(out.c_str(), L"wb");
    if (!f) return fail("Programın klasörüne yazılamıyor (yönetici izni gerekebilir)");
    bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
    fclose(f);
    if (!ok) { DeleteFileW(out.c_str()); return fail("Dosya kaydedilemedi"); }
    { std::lock_guard<std::mutex> lk(st->mtx); st->newExe = out; }
    st->phase = UpdateState::READY;
    PostMessageW(wnd, msg, 1, 0);
}

} // namespace

int compareVersions(const std::string& a, const std::string& b) {
    int x[3], y[3];
    parseVer(a, x);
    parseVer(b, y);
    for (int i = 0; i < 3; i++)
        if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1;
    return 0;
}

void startUpdateCheck(HWND notifyWnd, UINT notifyMsg, UpdateState* st, bool manual) {
    int ph = st->phase;
    if (ph == UpdateState::CHECKING || ph == UpdateState::DOWNLOADING || ph == UpdateState::READY) return;
    st->manual = manual;
    st->phase = UpdateState::CHECKING;
    std::thread(checkWorker, notifyWnd, notifyMsg, st).detach();
}

void startUpdateDownload(HWND notifyWnd, UINT notifyMsg, UpdateState* st) {
    if (st->phase != UpdateState::AVAILABLE && st->phase != UpdateState::FAILED) return;
    { std::lock_guard<std::mutex> lk(st->mtx); if (st->assetUrl.empty()) return; }
    st->got = 0;
    st->total = 0;
    st->phase = UpdateState::DOWNLOADING;
    std::thread(downloadWorker, notifyWnd, notifyMsg, st).detach();
}

bool applyUpdateAndRestart(UpdateState* st, const std::vector<std::wstring>& reopenFiles, std::wstring& err) {
    std::wstring exe = exePath(), neu;
    { std::lock_guard<std::mutex> lk(st->mtx); neu = st->newExe; }
    if (exe.empty() || neu.empty()) { err = L"Güncelleme dosyası bulunamadı"; return false; }
    std::wstring old = exe + L".old";
    DeleteFileW(old.c_str());
    // Çalışan exe silinemez ama yeniden adlandırılabilir
    if (!MoveFileExW(exe.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        err = L"Program dosyası değiştirilemedi (yönetici izni gerekebilir)";
        return false;
    }
    if (!MoveFileExW(neu.c_str(), exe.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        MoveFileExW(old.c_str(), exe.c_str(), MOVEFILE_REPLACE_EXISTING);
        err = L"Yeni sürüm yerine konamadı";
        return false;
    }
    std::wstring cmd = L"\"" + exe + L"\" --updated";
    for (const std::wstring& f : reopenFiles)
        if (cmd.size() + f.size() < 30000) cmd += L" \"" + f + L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(0);
    if (!CreateProcessW(exe.c_str(), buf.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        // Geri al
        MoveFileExW(exe.c_str(), neu.c_str(), MOVEFILE_REPLACE_EXISTING);
        MoveFileExW(old.c_str(), exe.c_str(), MOVEFILE_REPLACE_EXISTING);
        err = L"Yeni sürüm başlatılamadı";
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

void cleanupOldExe() {
    std::wstring exe = exePath();
    if (exe.empty()) return;
    std::wstring old = exe + L".old", neu = exe + L".new";
    if (GetFileAttributesW(old.c_str()) == INVALID_FILE_ATTRIBUTES && GetFileAttributesW(neu.c_str()) == INVALID_FILE_ATTRIBUTES)
        return;
    // Eski süreç birkaç yüz ms içinde kapanır; arka planda tekrar dene
    std::thread([old, neu] {
        for (int i = 0; i < 40; i++) {
            bool a = GetFileAttributesW(old.c_str()) == INVALID_FILE_ATTRIBUTES || DeleteFileW(old.c_str());
            bool b = GetFileAttributesW(neu.c_str()) == INVALID_FILE_ATTRIBUTES || DeleteFileW(neu.c_str());
            if (a && b) return;
            Sleep(250);
        }
    }).detach();
}
