// Dokular için Minecraft istemci jar'ını Mojang'ın resmi sunucusundan indirir.
#pragma once
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>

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
