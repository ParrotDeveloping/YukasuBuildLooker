// Bağımlılıksız DEFLATE / GZIP / ZLIB açıcı (RFC 1950/1951/1952)
#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>
#include <stdexcept>

namespace inflate_impl {

constexpr int MAXBITS = 15;

struct State {
    const uint8_t* in;
    size_t inlen;
    size_t incnt;
    uint32_t bitbuf;
    int bitcnt;
    std::vector<uint8_t>* out;
};

struct Huffman {
    short count[MAXBITS + 1];
    short symbol[320];
};

[[noreturn]] inline void fail(const char* m) { throw std::runtime_error(m); }

inline int bits(State& s, int need) {
    uint32_t val = s.bitbuf;
    while (s.bitcnt < need) {
        if (s.incnt >= s.inlen) fail("Sıkıştırılmış veri beklenenden önce bitti");
        val |= (uint32_t)s.in[s.incnt++] << s.bitcnt;
        s.bitcnt += 8;
    }
    s.bitbuf = val >> need;
    s.bitcnt -= need;
    return (int)(val & ((1u << need) - 1));
}

inline void stored(State& s) {
    s.bitbuf = 0;
    s.bitcnt = 0;
    if (s.incnt + 4 > s.inlen) fail("Bozuk stored blok");
    unsigned len = s.in[s.incnt] | (s.in[s.incnt + 1] << 8);
    unsigned nlen = s.in[s.incnt + 2] | (s.in[s.incnt + 3] << 8);
    s.incnt += 4;
    if (len != (~nlen & 0xffffu)) fail("Bozuk stored blok uzunluğu");
    if (s.incnt + len > s.inlen) fail("Stored blok veri dışına taşıyor");
    s.out->insert(s.out->end(), s.in + s.incnt, s.in + s.incnt + len);
    s.incnt += len;
}

inline int decode(State& s, const Huffman& h) {
    int code = 0, first = 0, index = 0, len = 1;
    uint32_t bitbuf = s.bitbuf;
    int left = s.bitcnt;
    const short* next = h.count + 1;
    for (;;) {
        while (left--) {
            code |= bitbuf & 1;
            bitbuf >>= 1;
            int count = *next++;
            if (code - count < first) {
                s.bitbuf = bitbuf;
                s.bitcnt = (s.bitcnt - len) & 7;
                return h.symbol[index + (code - first)];
            }
            index += count;
            first += count;
            first <<= 1;
            code <<= 1;
            len++;
        }
        left = (MAXBITS + 1) - len;
        if (left == 0) break;
        if (s.incnt >= s.inlen) fail("Sıkıştırılmış veri beklenenden önce bitti");
        bitbuf = s.in[s.incnt++];
        if (left > 8) left = 8;
    }
    fail("Geçersiz Huffman kodu");
}

inline int construct(Huffman& h, const short* length, int n) {
    for (int len = 0; len <= MAXBITS; len++) h.count[len] = 0;
    for (int sym = 0; sym < n; sym++) h.count[length[sym]]++;
    if (h.count[0] == n) return 0;
    int left = 1;
    for (int len = 1; len <= MAXBITS; len++) {
        left <<= 1;
        left -= h.count[len];
        if (left < 0) return left;
    }
    short offs[MAXBITS + 1];
    offs[1] = 0;
    for (int len = 1; len < MAXBITS; len++) offs[len + 1] = offs[len] + h.count[len];
    for (int sym = 0; sym < n; sym++)
        if (length[sym] != 0) h.symbol[offs[length[sym]]++] = (short)sym;
    return left;
}

inline void codes(State& s, const Huffman& lencode, const Huffman& distcode) {
    static const short lbase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
                                    35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const short lext[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
                                   3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const short dists[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
                                    257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145,
                                    8193, 12289, 16385, 24577};
    static const short dext[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
                                   7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    std::vector<uint8_t>& out = *s.out;
    int symbol;
    do {
        symbol = decode(s, lencode);
        if (symbol < 256) {
            out.push_back((uint8_t)symbol);
        } else if (symbol > 256) {
            symbol -= 257;
            if (symbol >= 29) fail("Geçersiz uzunluk kodu");
            size_t len = lbase[symbol] + bits(s, lext[symbol]);
            int ds = decode(s, distcode);
            if (ds < 0 || ds >= 30) fail("Geçersiz mesafe kodu");
            size_t dist = (size_t)dists[ds] + bits(s, dext[ds]);
            if (dist > out.size()) fail("Mesafe çok uzak");
            size_t start = out.size() - dist;
            for (size_t i = 0; i < len; i++) out.push_back(out[start + i]);
        }
    } while (symbol != 256);
}

inline void fixedBlock(State& s) {
    static Huffman lencode, distcode;
    static bool virgin = true;
    if (virgin) {
        short lengths[288];
        int sym = 0;
        for (; sym < 144; sym++) lengths[sym] = 8;
        for (; sym < 256; sym++) lengths[sym] = 9;
        for (; sym < 280; sym++) lengths[sym] = 7;
        for (; sym < 288; sym++) lengths[sym] = 8;
        construct(lencode, lengths, 288);
        for (sym = 0; sym < 30; sym++) lengths[sym] = 5;
        construct(distcode, lengths, 30);
        virgin = false;
    }
    codes(s, lencode, distcode);
}

inline void dynamicBlock(State& s) {
    static const short order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    short lengths[320];
    Huffman lencode, distcode;
    int nlen = bits(s, 5) + 257;
    int ndist = bits(s, 5) + 1;
    int ncode = bits(s, 4) + 4;
    if (nlen > 286 || ndist > 30) fail("Bozuk dinamik blok");
    int index = 0;
    for (; index < ncode; index++) lengths[order[index]] = (short)bits(s, 3);
    for (; index < 19; index++) lengths[order[index]] = 0;
    if (construct(lencode, lengths, 19) != 0) fail("Bozuk kod uzunlukları");
    index = 0;
    while (index < nlen + ndist) {
        int symbol = decode(s, lencode);
        if (symbol < 16) {
            lengths[index++] = (short)symbol;
        } else {
            short len = 0;
            if (symbol == 16) {
                if (index == 0) fail("Bozuk tekrar kodu");
                len = lengths[index - 1];
                symbol = 3 + bits(s, 2);
            } else if (symbol == 17) {
                symbol = 3 + bits(s, 3);
            } else {
                symbol = 11 + bits(s, 7);
            }
            if (index + symbol > nlen + ndist) fail("Çok fazla uzunluk");
            while (symbol--) lengths[index++] = len;
        }
    }
    if (lengths[256] == 0) fail("Blok sonu kodu yok");
    int err = construct(lencode, lengths, nlen);
    if (err < 0 || (err > 0 && nlen - lencode.count[0] != 1)) fail("Eksik uzunluk kodları");
    err = construct(distcode, lengths + nlen, ndist);
    if (err < 0 || (err > 0 && ndist - distcode.count[0] != 1)) fail("Eksik mesafe kodları");
    codes(s, lencode, distcode);
}

// Ham deflate akışını açar, tüketilen bayt sayısını döndürür.
inline size_t inflateRaw(const uint8_t* src, size_t len, std::vector<uint8_t>& out) {
    State s{src, len, 0, 0, 0, &out};
    int last;
    do {
        last = bits(s, 1);
        int type = bits(s, 2);
        if (type == 0) stored(s);
        else if (type == 1) fixedBlock(s);
        else if (type == 2) dynamicBlock(s);
        else fail("Geçersiz blok türü");
    } while (!last);
    return s.incnt;
}

} // namespace inflate_impl

// GZIP / ZLIB / ham veriyi otomatik algılayıp açar.
inline std::vector<uint8_t> decompressAuto(const uint8_t* d, size_t n) {
    std::vector<uint8_t> out;
    if (n >= 2 && d[0] == 0x1f && d[1] == 0x8b) {
        out.reserve(n * 6);
        size_t pos = 0;
        while (pos + 10 <= n && d[pos] == 0x1f && d[pos + 1] == 0x8b) {
            if (d[pos + 2] != 8) throw std::runtime_error("Desteklenmeyen gzip yöntemi");
            uint8_t flg = d[pos + 3];
            size_t p = pos + 10;
            if (flg & 4) { if (p + 2 > n) break; size_t xl = d[p] | (d[p + 1] << 8); p += 2 + xl; }
            if (flg & 8) { while (p < n && d[p]) p++; p++; }
            if (flg & 16) { while (p < n && d[p]) p++; p++; }
            if (flg & 2) p += 2;
            if (p > n) throw std::runtime_error("Bozuk gzip başlığı");
            size_t used = inflate_impl::inflateRaw(d + p, n - p, out);
            pos = p + used + 8;
        }
        return out;
    }
    if (n >= 2 && (d[0] & 0x0f) == 8 && (((d[0] << 8) | d[1]) % 31) == 0) {
        out.reserve(n * 6);
        inflate_impl::inflateRaw(d + 2, n - 2, out);
        return out;
    }
    out.assign(d, d + n);
    return out;
}
