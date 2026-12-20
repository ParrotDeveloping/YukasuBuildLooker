// Basit ZIP/JAR okuyucu (stored + deflate)
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>
#include "inflate.hpp"

class ZipArchive {
public:
    bool open(const std::wstring& path) {
        entries_.clear();
        data_.clear();
        FILE* f = _wfopen(path.c_str(), L"rb");
        if (!f) return false;
        fseek(f, 0, SEEK_END);
        long long sz = _ftelli64(f);
        fseek(f, 0, SEEK_SET);
        if (sz <= 22 || sz > (1LL << 31)) { fclose(f); return false; }
        data_.resize((size_t)sz);
        bool ok = fread(data_.data(), 1, (size_t)sz, f) == (size_t)sz;
        fclose(f);
        if (!ok) { data_.clear(); return false; }
        // End of central directory
        size_t n = data_.size();
        size_t minPos = n > 65557 ? n - 65557 : 0;
        size_t eocd = SIZE_MAX;
        for (size_t p = n - 22 + 1; p-- > minPos;)
            if (u32(p) == 0x06054b50) { eocd = p; break; }
        if (eocd == SIZE_MAX) { data_.clear(); return false; }
        uint16_t count = u16(eocd + 10);
        size_t cd = u32(eocd + 16);
        for (uint16_t i = 0; i < count; i++) {
            if (cd + 46 > n || u32(cd) != 0x02014b50) break;
            Entry e;
            e.method = u16(cd + 10);
            e.compSize = u32(cd + 20);
            e.size = u32(cd + 24);
            uint16_t nl = u16(cd + 28), xl = u16(cd + 30), cl = u16(cd + 32);
            e.local = u32(cd + 42);
            if (cd + 46 + nl > n) break;
            std::string name((const char*)&data_[cd + 46], nl);
            if (wanted(name)) entries_.emplace(std::move(name), e);
            cd += 46 + nl + xl + cl;
        }
        compact();
        return !entries_.empty();
    }
    bool isOpen() const { return !entries_.empty(); }
    bool has(const std::string& name) const { return entries_.count(name) != 0; }
    bool read(const std::string& name, std::vector<uint8_t>& out) const {
        auto it = entries_.find(name);
        if (it == entries_.end()) return false;
        const Entry& e = it->second;
        size_t p = e.local;
        if (p + 30 > data_.size() || u32(p) != 0x04034b50) return false;
        size_t start = p + 30 + u16(p + 26) + u16(p + 28);
        if (start + e.compSize > data_.size()) return false;
        out.clear();
        try {
            if (e.method == 0) out.assign(data_.begin() + start, data_.begin() + start + e.compSize);
            else if (e.method == 8) { out.reserve(e.size); inflate_impl::inflateRaw(&data_[start], e.compSize, out); }
            else return false;
        } catch (...) { return false; }
        return true;
    }

private:
    // Jar'ın yalnızca blok model ve dokuları gerekir (40 MB yerine birkaç MB bellek)
    static bool wanted(const std::string& n) {
        for (const char* p : {"assets/minecraft/blockstates/", "assets/minecraft/models/", "assets/minecraft/textures/block",
                              "assets/minecraft/textures/item", "assets/minecraft/textures/entity"})
            if (n.compare(0, strlen(p), p) == 0) return true;
        return false;
    }
    void compact() {
        std::vector<uint8_t> out;
        for (auto it = entries_.begin(); it != entries_.end();) {
            Entry& e = it->second;
            size_t p = e.local;
            size_t end = p + 30 <= data_.size() ? p + 30 + u16(p + 26) + u16(p + 28) + (size_t)e.compSize : SIZE_MAX;
            if (end > data_.size()) { it = entries_.erase(it); continue; }
            e.local = (uint32_t)out.size();
            out.insert(out.end(), data_.begin() + (ptrdiff_t)p, data_.begin() + (ptrdiff_t)end);
            ++it;
        }
        out.shrink_to_fit();
        data_.swap(out);
    }
    struct Entry { uint16_t method; uint32_t compSize, size, local; };
    std::vector<uint8_t> data_;
    std::unordered_map<std::string, Entry> entries_;
    uint32_t u32(size_t p) const { return data_[p] | (data_[p + 1] << 8) | (data_[p + 2] << 16) | ((uint32_t)data_[p + 3] << 24); }
    uint16_t u16(size_t p) const { return (uint16_t)(data_[p] | (data_[p + 1] << 8)); }
};
