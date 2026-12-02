// Minimal PNG çözücü -> RGBA8 (interlace desteklenmez)
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <vector>
#include "inflate.hpp"

inline bool decodePNG(const std::vector<uint8_t>& d, int& w, int& h, std::vector<uint8_t>& rgba) {
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 13, 10, 26, 10};
    if (d.size() < 33) return false;
    for (int i = 0; i < 8; i++) if (d[i] != sig[i]) return false;
    auto be32 = [&](size_t p) { return ((uint32_t)d[p] << 24) | ((uint32_t)d[p + 1] << 16) | ((uint32_t)d[p + 2] << 8) | d[p + 3]; };
    size_t p = 8;
    int bd = 0, ct = 0, interlace = 0;
    std::vector<uint8_t> idat, plte, trns;
    w = h = 0;
    while (p + 12 <= d.size()) {
        uint32_t len = be32(p);
        uint32_t type = be32(p + 4);
        if (p + 12 + len > d.size()) return false;
        const uint8_t* c = &d[p + 8];
        if (type == 0x49484452) { w = (int)be32(p + 8); h = (int)be32(p + 12); bd = c[8]; ct = c[9]; interlace = c[12]; }
        else if (type == 0x504C5445) plte.assign(c, c + len);
        else if (type == 0x74524E53) trns.assign(c, c + len);
        else if (type == 0x49444154) idat.insert(idat.end(), c, c + len);
        else if (type == 0x49454E44) break;
        p += 12 + len;
    }
    if (w <= 0 || h <= 0 || w > 8192 || h > 8192 || interlace) return false;
    int ch = ct == 0 ? 1 : ct == 2 ? 3 : ct == 3 ? 1 : ct == 4 ? 2 : ct == 6 ? 4 : 0;
    if (!ch) return false;
    std::vector<uint8_t> raw;
    try { raw = decompressAuto(idat.data(), idat.size()); } catch (...) { return false; }
    size_t stride = ((size_t)w * ch * bd + 7) / 8;
    size_t bpp = std::max<size_t>(1, (size_t)ch * bd / 8);
    if (raw.size() < (stride + 1) * h) return false;
    std::vector<uint8_t> img(stride * h);
    for (int y = 0; y < h; y++) {
        uint8_t f = raw[y * (stride + 1)];
        const uint8_t* src = &raw[y * (stride + 1) + 1];
        uint8_t* dst = &img[y * stride];
        const uint8_t* prev = y ? &img[(y - 1) * stride] : nullptr;
        for (size_t x = 0; x < stride; x++) {
            int a = x >= bpp ? dst[x - bpp] : 0;
            int b = prev ? prev[x] : 0;
            int cc = (prev && x >= bpp) ? prev[x - bpp] : 0;
            int v = src[x];
            switch (f) {
            case 1: v += a; break;
            case 2: v += b; break;
            case 3: v += (a + b) / 2; break;
            case 4: {
                int pp = a + b - cc, pa = abs(pp - a), pb = abs(pp - b), pc = abs(pp - cc);
                v += (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : cc);
                break;
            }
            }
            dst[x] = (uint8_t)v;
        }
    }
    rgba.assign((size_t)w * h * 4, 255);
    auto sample = [&](const uint8_t* row, int x, int c) -> int {
        if (bd == 8) return row[x * ch + c];
        if (bd == 16) return row[(x * ch + c) * 2];
        int idx = x * ch + c;
        int perByte = 8 / bd;
        int byte = row[idx / perByte];
        int shift = 8 - bd * (idx % perByte + 1);
        return (byte >> shift) & ((1 << bd) - 1);
    };
    int maxv = bd >= 8 ? 255 : (1 << bd) - 1;
    for (int y = 0; y < h; y++) {
        const uint8_t* row = &img[y * stride];
        for (int x = 0; x < w; x++) {
            uint8_t* o = &rgba[((size_t)y * w + x) * 4];
            if (ct == 3) {
                int i = sample(row, x, 0);
                if ((size_t)i * 3 + 2 < plte.size()) { o[0] = plte[i * 3]; o[1] = plte[i * 3 + 1]; o[2] = plte[i * 3 + 2]; }
                o[3] = (size_t)i < trns.size() ? trns[i] : 255;
            } else if (ct == 0 || ct == 4) {
                int g = sample(row, x, 0) * 255 / maxv;
                o[0] = o[1] = o[2] = (uint8_t)g;
                if (ct == 4) o[3] = (uint8_t)sample(row, x, 1);
                else if (trns.size() >= 2 && sample(row, x, 0) == ((trns[0] << 8 | trns[1]) & maxv)) o[3] = 0;
            } else {
                o[0] = (uint8_t)sample(row, x, 0); o[1] = (uint8_t)sample(row, x, 1); o[2] = (uint8_t)sample(row, x, 2);
                if (ct == 6) o[3] = (uint8_t)sample(row, x, 3);
            }
        }
    }
    return true;
}
