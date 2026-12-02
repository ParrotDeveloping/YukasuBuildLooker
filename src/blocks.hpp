#pragma once
#include <cstdint>
#include <string>
#include <vector>

// 1/16 blok biriminde kutu
struct Box { uint8_t x0, y0, z0, x1, y1, z1; };

enum ShapeKind : uint8_t { SH_INVISIBLE, SH_FULL, SH_BOXES, SH_CROSS };

struct BlockInfo {
    ShapeKind kind = SH_FULL;
    std::vector<Box> boxes;     // SH_BOXES için
    uint8_t crossH = 16;        // SH_CROSS yüksekliği
    uint32_t color = 0x808080;  // 0xRRGGBB
    uint32_t topColor = 0x808080;
    uint8_t alpha = 255;
    bool opaqueFull = false;    // komşu yüzleri gizler
    bool translucent = false;
    std::string baseName;       // "oak_stairs" (ad alanı ve özellikler olmadan)
};

BlockInfo makeBlockInfo(const std::string& state);
