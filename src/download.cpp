#include "download.hpp"

#include <winhttp.h>
#include <bcrypt.h>

#include <cstdio>
#include <thread>
#include <vector>

#include "json.hpp"
#include "version.hpp"

namespace {

const wchar_t* MANIFEST = L"https://piston-meta.mojang.com/mc/game/version_manifest_v2.json";

std::wstring widenA(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}

// Sadece Mojang alan adlarına izin ver
bool allowedHost(const std::wstring& host) {
    auto ends = [&](const wchar_t* suf) {
        size_t n = wcslen(suf);
        return host.size() >= n && _wcsicmp(host.c_str() + host.size() - n, suf) == 0;
    };
    return ends(L".mojang.com") || ends(L".minecraft.net") || _wcsicmp(host.c_str(), L"api.github.com") == 0 ||
           _wcsicmp(host.c_str(), L"github.com") == 0 || ends(L".githubusercontent.com");
}

bool httpGetImpl(const std::wstring& url, std::vector<uint8_t>& out, std::string& err, std::atomic<uint64_t>* got,
                 std::atomic<uint64_t>* total) {
    out.clear();
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256] = {0}, path[2048] = {0};
    uc.lpszHostName = host; uc.dwHostNameLength = 255;
    uc.lpszUrlPath = path; uc.dwUrlPathLength = 2047;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc) || uc.nScheme != INTERNET_SCHEME_HTTPS || !allowedHost(host)) {
        err = "Geçersiz indirme adresi";
        return false;
    }
    HINTERNET ses = WinHttpOpen(L"YukasuBuildLooker/" APP_VERSION_W, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                                WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) ses = WinHttpOpen(L"YukasuBuildLooker/" APP_VERSION_W, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME,
                                WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) { err = "İnternet bağlantısı başlatılamadı"; return false; }
    bool ok = false;
    HINTERNET con = WinHttpConnect(ses, host, uc.nPort, 0);
    HINTERNET req = con ? WinHttpOpenRequest(con, L"GET", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                             WINHTTP_FLAG_SECURE) : nullptr;
    if (req && WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(req, nullptr)) {
        DWORD status = 0, sz = sizeof(status);
        WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                            &status, &sz, WINHTTP_NO_HEADER_INDEX);
        if (status == 200) {
            DWORD len = 0;
            sz = sizeof(len);
            if (WinHttpQueryHeaders(req, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                                    &len, &sz, WINHTTP_NO_HEADER_INDEX)) {
                if (total) *total = len;
                out.reserve(len);
            }
            ok = true;
            std::vector<uint8_t> buf(64 * 1024);
            for (;;) {
                DWORD n = 0;
                if (!WinHttpReadData(req, buf.data(), (DWORD)buf.size(), &n)) { ok = false; err = "İndirme yarıda kesildi"; break; }
                if (!n) break;
                out.insert(out.end(), buf.begin(), buf.begin() + n);
                if (got) *got = out.size();
            }
        } else {
            err = "Sunucu hata döndürdü (HTTP " + std::to_string(status) + ")";
        }
    } else {
        err = "Mojang sunucusuna bağlanılamadı (internet bağlantını kontrol et)";
    }
    if (req) WinHttpCloseHandle(req);
    if (con) WinHttpCloseHandle(con);
    WinHttpCloseHandle(ses);
    return ok;
}

std::string hashHex(const std::vector<uint8_t>& d, LPCWSTR algName, ULONG len) {
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE h = nullptr;
    unsigned char out[64] = {0};
    std::string hex;
    if (BCryptOpenAlgorithmProvider(&alg, algName, nullptr, 0) == 0) {
        if (BCryptCreateHash(alg, &h, nullptr, 0, nullptr, 0, 0) == 0) {
            BCryptHashData(h, (PUCHAR)d.data(), (ULONG)d.size(), 0);
            BCryptFinishHash(h, out, len, 0);
            BCryptDestroyHash(h);
            static const char* X = "0123456789abcdef";
            for (ULONG i = 0; i < len; i++) { hex += X[out[i] >> 4]; hex += X[out[i] & 15]; }
        }
        BCryptCloseAlgorithmProvider(alg, 0);
    }
    return hex;
}

bool httpGet(const std::wstring& url, std::vector<uint8_t>& out, std::string& err, DownloadState* st) {
    return httpGetImpl(url, out, err, st ? &st->got : nullptr, st ? &st->total : nullptr);
}
std::string sha1Hex(const std::vector<uint8_t>& d) { return hashHex(d, BCRYPT_SHA1_ALGORITHM, 20); }

bool safeVersionId(const std::string& v) {
    if (v.empty() || v.size() > 64) return false;
    for (char c : v)
        if (!(isalnum((unsigned char)c) || c == '.' || c == '-' || c == '_')) return false;
    return true;
}

void worker(HWND wnd, UINT msg, DownloadState* st) {
    std::string err;
    std::vector<uint8_t> data;
    auto fail = [&](const std::string& e) {
        { std::lock_guard<std::mutex> lk(st->mtx); st->error = e; }
        st->phase = DownloadState::FAILED;
        PostMessageW(wnd, msg, 0, 0);
    };
    // 1) Sürüm listesi
    if (!httpGet(MANIFEST, data, err, nullptr)) return fail(err);
    std::string txt(data.begin(), data.end());
    JVal man;
    if (!JParser(txt).parse(man)) return fail("Sürüm listesi okunamadı");
    std::string latest;
    if (const JVal* l = man.get("latest")) latest = l->str("release");
    std::string verUrl;
    if (const JVal* vs = man.get("versions"); vs && vs->type == JVal::ARR)
        for (const JVal& v : vs->arr)
            if (v.str("id") == latest) { verUrl = v.str("url"); break; }
    if (!safeVersionId(latest) || verUrl.empty()) return fail("Güncel sürüm bulunamadı");
    // 2) Sürüm bilgisi
    if (!httpGet(widenA(verUrl), data, err, nullptr)) return fail(err);
    txt.assign(data.begin(), data.end());
    JVal ver;
    if (!JParser(txt).parse(ver)) return fail("Sürüm bilgisi okunamadı");
    const JVal* dl = ver.get("downloads");
    const JVal* client = dl ? dl->get("client") : nullptr;
    if (!client) return fail("İstemci dosyası bulunamadı");
    std::string url = client->str("url"), sha = client->str("sha1");
    { std::lock_guard<std::mutex> lk(st->mtx); st->version = latest; }
    // 3) Jar
    data.clear();
    if (!httpGet(widenA(url), data, err, st)) return fail(err);
    if (!sha.empty() && sha1Hex(data) != sha) return fail("İndirilen dosya bozuk (SHA1 eşleşmedi), tekrar dene");
    std::wstring dir = appDataDir();
    if (dir.empty()) return fail("Kayıt klasörü oluşturulamadı");
    std::wstring final = dir + L"\\minecraft-" + widenA(latest) + L".jar";
    std::wstring tmp = final + L".part";
    FILE* f = _wfopen(tmp.c_str(), L"wb");
    if (!f) return fail("Dosya kaydedilemedi");
    bool wrote = fwrite(data.data(), 1, data.size(), f) == data.size();
    fclose(f);
    if (!wrote || !MoveFileExW(tmp.c_str(), final.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(tmp.c_str());
        return fail("Dosya kaydedilemedi");
    }
    { std::lock_guard<std::mutex> lk(st->mtx); st->resultPath = final; }
    st->phase = DownloadState::DONE;
    PostMessageW(wnd, msg, 1, 0);
}

} // namespace

bool httpsGet(const std::wstring& url, std::vector<uint8_t>& out, std::string& err, std::atomic<uint64_t>* got,
              std::atomic<uint64_t>* total) {
    return httpGetImpl(url, out, err, got, total);
}

std::string sha256Hex(const std::vector<uint8_t>& d) { return hashHex(d, BCRYPT_SHA256_ALGORITHM, 32); }

std::wstring appDataDir() {
    wchar_t appdata[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH);
    if (!n || n >= MAX_PATH) return L"";
    std::wstring dir = std::wstring(appdata) + L"\\YukasuBuildLooker";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
}

std::wstring findDownloadedJar() {
    std::wstring dir = appDataDir();
    if (dir.empty()) return L"";
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\minecraft-*.jar").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return L"";
    std::wstring best;
    FILETIME bt{};
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        if (best.empty() || CompareFileTime(&fd.ftLastWriteTime, &bt) > 0) { best = dir + L"\\" + fd.cFileName; bt = fd.ftLastWriteTime; }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return best;
}

void startTextureDownload(HWND notifyWnd, UINT notifyMsg, DownloadState* st) {
    if (st->phase == DownloadState::RUNNING) return;
    st->got = 0;
    st->total = 0;
    st->phase = DownloadState::RUNNING;
    std::thread(worker, notifyWnd, notifyMsg, st).detach();
}
