// Arka planda yükleme ve parça parça (32x32x32) mesh üretimi. OpenGL içermez.
#pragma once
#include <windows.h>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "blocks.hpp"
#include "model.hpp"
#include "resources.hpp"

struct Vtx { float x, y, z; int16_t u, v; uint32_t rgba; };  // 20 bayt; u,v = atlas pikseli * UV_SCALE
static const int UV_SCALE = 8;
static const int CHUNK = 32;

struct Material { std::string name; uint64_t count; uint32_t color; };

// Dosyadan gelen, yüklendikten sonra değişmeyen veri
struct DocData {
    Model model;
    std::vector<BlockInfo> info;
    std::vector<int> cullGroup;
    std::vector<uint64_t> perId;
    int ncx = 0, ncy = 0, ncz = 0;        // parça sayıları
    std::vector<uint8_t> chunkUsed;       // parçada blok var mı
};

// Paletin geometrisi (dokulu ya da renkli)
struct ModelSet {
    std::vector<BlockModel> models;
    std::vector<uint8_t> opaque, solidFaces, fullFaces, needMask;
    bool textured = false;
};

// Parçanın hangi katmanlarının görüneceği; katman değişince sadece anahtarı değişen parçalar yenilenir
struct SliceKey {
    int lo = 0, hi = -1;        // parçada çizilecek y aralığı (boşsa hi < lo)
    bool below = false, above = false;
    bool operator==(const SliceKey& o) const { return lo == o.lo && hi == o.hi && below == o.below && above == o.above; }
    bool empty() const { return hi < lo; }
};

struct MeshJob {
    int docId = 0, chunk = 0;
    uint32_t epoch = 0;
    SliceKey key;
    int sliceMin = 0, sliceMax = 0;
    bool ao = true;
    std::shared_ptr<const DocData> data;
    std::shared_ptr<const ModelSet> set;
};

struct MeshResult {
    int docId = 0, chunk = 0;
    uint32_t epoch = 0;
    SliceKey key;
    std::vector<Vtx> opaque, trans;
};

void meshChunk(const MeshJob& job, MeshResult& out);

// İşleri tüm çekirdeklere dağıtır. Sonuç geldikçe wakeMsg gönderir.
class MeshPool {
public:
    void start(HWND wnd, UINT wakeMsg);
    void stop();
    int workers() const { return (int)threads_.size(); }
    void push(std::vector<MeshJob>& jobs);
    std::vector<MeshJob> clearQueue();             // başlamamış işleri geri alır
    void takeResults(std::deque<MeshResult>& out);
    int outstanding() const { return outstanding_; }

private:
    void run();
    std::vector<std::thread> threads_;
    std::mutex mtx_;
    std::condition_variable cv_;
    std::deque<MeshJob> jobs_;
    std::deque<MeshResult> results_;
    std::atomic<int> outstanding_{0};
    std::atomic<bool> wakePending_{false};
    bool quit_ = false;
    HWND wnd_ = nullptr;
    UINT msg_ = 0;
};

struct LoadJob {
    enum Type { OPEN_JAR, LOAD_FILE, BUILD_SET } type = LOAD_FILE;
    int docId = 0;
    std::wstring path;                        // LOAD_FILE
    std::vector<std::wstring> jars;           // OPEN_JAR: sırayla denenir
    bool user = false;                        // OPEN_JAR: kullanıcı seçti (sonucu bildir)
    std::shared_ptr<const DocData> data;      // BUILD_SET
};

struct LoadResult {
    LoadJob::Type type = LoadJob::LOAD_FILE;
    int docId = 0;
    bool ok = false, user = false;
    std::string error;
    std::shared_ptr<const DocData> data;
    std::shared_ptr<const ModelSet> set;
    std::vector<Material> materials;
    uint32_t tag = 0;                         // hangi doku durumuyla üretildi
    std::string jarVersion;
    std::wstring jarPath;
    double ms = 0;
};

// Dosyaları sırayla, tek tek yükler (arayüzü dondurmadan)
class Loader {
public:
    void start(HWND wnd, UINT msg);
    void stop();
    void push(LoadJob job, bool front = false);
    void cancelDoc(int docId);
    void prioritize(int docId);
    bool take(LoadResult& out);
    bool busy() const { return pending_ > 0; }

    // Doku durumu etiketi: jar sürümü * 2 + dokulu mu
    uint32_t tag() const { return resVersion * 2 + (textures ? 1 : 0); }
    std::atomic<uint32_t> resVersion{0};
    std::atomic<bool> textures{true};

    std::mutex resMtx;                        // res'e erişirken kilitle
    Resources res;

private:
    void run();
    void buildSet(const DocData& d, LoadResult& r);
    std::thread thread_;
    std::mutex mtx_;
    std::condition_variable cv_;
    std::deque<LoadJob> jobs_;
    std::deque<LoadResult> results_;
    std::atomic<int> pending_{0};
    bool quit_ = false;
    HWND wnd_ = nullptr;
    UINT msg_ = 0;
};
