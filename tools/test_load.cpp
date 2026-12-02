// Komut satırı testi: dosyaları yükler, boyut / blok sayısı / içerik özeti yazdırır.
#include "../src/model.hpp"
#include "../src/blocks.hpp"
#include <chrono>
#include <cstdio>
#include <windows.h>

int wmain(int argc, wchar_t** argv) {
    int fails = 0;
    for (int i = 1; i < argc; i++) {
        try {
            auto t0 = std::chrono::steady_clock::now();
            Model m = loadModelFile(argv[i]);
            double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            uint64_t h = 1469598103934665603ULL;
            for (int y = 0; y < m.sy; y++)
                for (int z = 0; z < m.sz; z++)
                    for (int x = 0; x < m.sx; x++) {
                        uint16_t v = m.at(x, y, z);
                        if (!v) continue;
                        const std::string& s = m.palette[v];
                        std::string base = s.substr(0, s.find('['));
                        for (char c : base) { h ^= (uint8_t)c; h *= 1099511628211ULL; }
                        h ^= (uint64_t)(x * 73856093 ^ y * 19349663 ^ z * 83492791);
                        h *= 1099511628211ULL;
                    }
            int unknownShape = 0;
            for (auto& s : m.palette) { BlockInfo bi = makeBlockInfo(s); (void)bi; }
            wprintf(L"%-28ls %-36hs %3dx%3dx%3d blok=%-8llu palet=%-3zu ozet=%016llx %.1fms\n", argv[i] + std::wstring(argv[i]).find_last_of(L"\\/") + 1,
                    m.format.c_str(), m.sx, m.sy, m.sz, (unsigned long long)m.blockCount, m.palette.size() - 1,
                    (unsigned long long)h, ms);
            (void)unknownShape;
        } catch (const std::exception& e) {
            wprintf(L"%ls HATA: %hs\n", argv[i], e.what());
            fails++;
        }
    }
    return fails;
}
