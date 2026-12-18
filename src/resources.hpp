// Minecraft .jar içinden blockstate / model / doku okuyup blok geometrisi üretir.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "blocks.hpp"

// Blok içi (0..1) dörtgen
struct MQuad {
    float p[4][3];
    float uv[4][2];      // atlas koordinatı
    uint32_t color;      // 0xRRGGBB (renk tonu)
    uint8_t alpha;
    float shade;         // yüz parlaklığı
    int8_t cull;         // -1 veya yön (0:+x 1:-x 2:+y 3:-y 4:+z 5:-z)
    int8_t aoDir;        // eksen hizalıysa yön, değilse -1
    bool onBoundary;
    bool ao;
};

struct BlockModel {
    std::vector<MQuad> quads;
    uint8_t solidFaces = 0;  // komşunun bu yöndeki yüzünü gizleyen yüzler
    uint8_t fullFaces = 0;   // tam kaplayan yüzler (saydam olsa da)
    bool translucent = false;
    bool groupCull = false;  // aynı tür komşuyla arasındaki yüzü gizle (cam, su)
    bool fromJar = false;
    uint32_t avgColor = 0x808080;
};

class Resources {
public:
    Resources();
    ~Resources();
    bool open(const std::wstring& jarPath);
    bool isOpen() const;
    const std::wstring& jarPath() const { return jarPath_; }
    std::string versionName() const;

    // textured=false ise sadece renkli basit şekiller
    BlockModel build(const std::string& state, const BlockInfo& fb, bool textured);

    // Her doku 32x32 hücrenin ortasında (16x16) durur; çevresindeki 8 px kenar
    // pikselleriyle doldurulur, böylece mipmap/anizotropik örneklemede komşu
    // dokular sızmaz (blok kenarlarındaki beyaz çizgileri önler).
    static const int ATLAS = 2048, TILE = 16, PAD = 8, CELL = 32, LEVELS = 4;
    bool atlasDirty() const { return atlasDirty_; }
    void clearDirty() { atlasDirty_ = false; }
    const std::vector<uint8_t>& atlasLevel(int l) const { return atlas_[l]; }

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::wstring jarPath_;
    std::vector<uint8_t> atlas_[LEVELS];
    bool atlasDirty_ = true;
    friend struct Impl;
};

// %APPDATA%\.minecraft içindeki en yeni sürüm .jar'ını bulur (yoksa boş)
std::wstring findMinecraftJar();
