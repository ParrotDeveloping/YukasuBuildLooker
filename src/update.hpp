// GitHub Releases üzerinden program güncellemesi.
#pragma once
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

struct UpdateState {
    enum Phase { IDLE, CHECKING, UPTODATE, AVAILABLE, DOWNLOADING, READY, FAILED };
    std::atomic<int> phase{IDLE};
    std::atomic<uint64_t> got{0}, total{0};
    std::atomic<bool> manual{false};  // kullanıcı elle denetledi mi (sonucu bildir)
    std::mutex mtx;
    std::string latest;       // "1.3.0"
    std::string notes;        // sürüm notları (ilk satırlar)
    std::wstring assetUrl;
    std::string sha256;       // GitHub'ın verdiği özet (varsa)
    std::wstring newExe;      // READY olunca indirilen dosya
    std::string error;
};

// "1.2.0" / "v1.2.0" karşılaştırması: a<b → -1, eşit → 0, a>b → 1
int compareVersions(const std::string& a, const std::string& b);

// Arka planda son sürümü denetler; bitince notifyMsg gönderir.
void startUpdateCheck(HWND notifyWnd, UINT notifyMsg, UpdateState* st, bool manual);

// AVAILABLE durumundaki sürümü indirir (exe'nin yanına .new olarak); bitince notifyMsg gönderir.
void startUpdateDownload(HWND notifyWnd, UINT notifyMsg, UpdateState* st);

// İndirilen exe'yi çalışan exe'nin yerine koyar ve yeni sürümü başlatır.
// Başarılıysa true döner; çağıran program hemen kapanmalıdır.
bool applyUpdateAndRestart(UpdateState* st, const std::vector<std::wstring>& reopenFiles, std::wstring& err);

// Önceki güncellemeden kalan .old dosyasını siler.
void cleanupOldExe();
