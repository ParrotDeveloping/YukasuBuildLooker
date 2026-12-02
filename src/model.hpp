#pragma once
#include <cstdint>
#include <string>
#include <vector>

// Yüklenmiş yapı: blok hücreleri global palete indeks tutar. 0 = hava.
struct Model {
    int sx = 0, sy = 0, sz = 0;
    std::vector<uint16_t> cells;        // indeks = (y * sz + z) * sx + x
    std::vector<std::string> palette;   // [0] = "minecraft:air"
    std::string format;                 // "Litematica", "Sponge Schematic v2", ...
    std::string name, author;
    uint64_t blockCount = 0;            // hava olmayan blok sayısı

    size_t idx(int x, int y, int z) const { return ((size_t)y * sz + z) * sx + x; }
    uint16_t at(int x, int y, int z) const { return cells[idx(x, y, z)]; }
};

// Dosyayı yükler; hata durumunda std::runtime_error (Türkçe mesaj) fırlatır.
Model loadModelFile(const std::wstring& path);
