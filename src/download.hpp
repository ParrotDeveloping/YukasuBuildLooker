// Dokular için Minecraft istemci jar'ını Mojang'ın resmi sunucusundan indirir.
#pragma once
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

struct DownloadState {
    enum Phase { IDLE, RUNNING, DONE, FAILED };
    std::atomic<int> phase{IDLE};
    std::atomic<uint64_t> got{0}, total{0};
    std::mutex mtx;
    std::wstring resultPath;  // DONE olunca
    std::string version;
    std::string error;        // FAILED olunca (Türkçe)
};

// Arka planda indirir; bitince notifyWnd'ye notifyMsg gönderir.
void startTextureDownload(HWND notifyWnd, UINT notifyMsg, DownloadState* st);

// %APPDATA%\YukasuBuildLooker (yoksa oluşturur)
std::wstring appDataDir();

// Daha önce indirilmiş en yeni jar (yoksa boş)
std::wstring findDownloadedJar();

// Genel HTTPS GET (sadece izinli alan adları: Mojang ve GitHub)
bool httpsGet(const std::wstring& url, std::vector<uint8_t>& out, std::string& err,
              std::atomic<uint64_t>* got = nullptr, std::atomic<uint64_t>* total = nullptr);
std::string sha256Hex(const std::vector<uint8_t>& d);
