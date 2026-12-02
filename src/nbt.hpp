// Minimal NBT (Named Binary Tag) okuyucu - Java Edition, big-endian
#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <stdexcept>

namespace nbt {

enum : uint8_t {
    TAG_END = 0, TAG_BYTE, TAG_SHORT, TAG_INT, TAG_LONG, TAG_FLOAT, TAG_DOUBLE,
    TAG_BYTE_ARRAY, TAG_STRING, TAG_LIST, TAG_COMPOUND, TAG_INT_ARRAY, TAG_LONG_ARRAY
};

struct Tag {
    uint8_t type = TAG_END;
    uint8_t listType = TAG_END;
    int64_t num = 0;
    double dbl = 0;
    std::string str;
    std::vector<int8_t> bytes;
    std::vector<int32_t> ints;
    std::vector<int64_t> longs;
    std::vector<Tag> list;           // TAG_LIST elemanları
    std::vector<std::string> keys;   // TAG_COMPOUND anahtarları
    std::vector<Tag> vals;           // TAG_COMPOUND değerleri

    const Tag* get(const char* key) const {
        if (type != TAG_COMPOUND) return nullptr;
        for (size_t i = 0; i < keys.size(); i++)
            if (keys[i] == key) return &vals[i];
        return nullptr;
    }
    const Tag* get(const char* key, uint8_t t) const {
        const Tag* p = get(key);
        return (p && p->type == t) ? p : nullptr;
    }
    bool isNum() const { return type >= TAG_BYTE && type <= TAG_DOUBLE; }
    int64_t asInt(int64_t def = 0) const {
        if (type >= TAG_BYTE && type <= TAG_LONG) return num;
        if (type == TAG_FLOAT || type == TAG_DOUBLE) return (int64_t)dbl;
        return def;
    }
    // Sayısal alt etiket (yoksa def)
    int64_t getInt(const char* key, int64_t def = 0) const {
        const Tag* p = get(key);
        return (p && p->isNum()) ? p->asInt(def) : def;
    }
    std::string getStr(const char* key) const {
        const Tag* p = get(key, TAG_STRING);
        return p ? p->str : std::string();
    }
};

class Reader {
public:
    Reader(const uint8_t* data, size_t len) : p_(data), n_(len) {}

    Tag readRoot(std::string* rootName = nullptr) {
        uint8_t type = u8();
        if (type != TAG_COMPOUND) throw std::runtime_error("NBT kök etiketi compound değil (dosya bozuk veya yanlış format)");
        std::string nm = readStr();
        if (rootName) *rootName = nm;
        Tag t;
        payload(t, type, 0);
        return t;
    }
    size_t position() const { return pos_; }

private:
    const uint8_t* p_;
    size_t n_;
    size_t pos_ = 0;

    void need(size_t k) {
        if (pos_ + k > n_ || pos_ + k < pos_) throw std::runtime_error("NBT verisi beklenenden önce bitti");
    }
    uint8_t u8() { need(1); return p_[pos_++]; }
    int16_t i16() { need(2); int16_t v = (int16_t)((p_[pos_] << 8) | p_[pos_ + 1]); pos_ += 2; return v; }
    int32_t i32() {
        need(4);
        uint32_t v = ((uint32_t)p_[pos_] << 24) | ((uint32_t)p_[pos_ + 1] << 16) | ((uint32_t)p_[pos_ + 2] << 8) | p_[pos_ + 3];
        pos_ += 4;
        return (int32_t)v;
    }
    int64_t i64() {
        uint64_t hi = (uint32_t)i32();
        uint64_t lo = (uint32_t)i32();
        return (int64_t)((hi << 32) | lo);
    }
    std::string readStr() {
        uint16_t len = (uint16_t)i16();
        need(len);
        std::string s((const char*)p_ + pos_, len);
        pos_ += len;
        return s;
    }
    size_t arrLen(size_t elem) {
        int32_t len = i32();
        if (len < 0) throw std::runtime_error("NBT: negatif dizi uzunluğu");
        need((size_t)len * elem);
        return (size_t)len;
    }

    void payload(Tag& t, uint8_t type, int depth) {
        if (depth > 512) throw std::runtime_error("NBT çok derin iç içe");
        t.type = type;
        switch (type) {
        case TAG_BYTE: t.num = (int8_t)u8(); break;
        case TAG_SHORT: t.num = i16(); break;
        case TAG_INT: t.num = i32(); break;
        case TAG_LONG: t.num = i64(); break;
        case TAG_FLOAT: { uint32_t v = (uint32_t)i32(); float f; std::memcpy(&f, &v, 4); t.dbl = f; t.num = (int64_t)f; break; }
        case TAG_DOUBLE: { uint64_t v = (uint64_t)i64(); double d; std::memcpy(&d, &v, 8); t.dbl = d; t.num = (int64_t)d; break; }
        case TAG_BYTE_ARRAY: {
            size_t len = arrLen(1);
            t.bytes.assign((const int8_t*)p_ + pos_, (const int8_t*)p_ + pos_ + len);
            pos_ += len;
            break;
        }
        case TAG_STRING: t.str = readStr(); break;
        case TAG_LIST: {
            t.listType = u8();
            int32_t len = i32();
            if (len < 0) throw std::runtime_error("NBT: negatif liste uzunluğu");
            if (t.listType == TAG_END && len > 0) len = 0;
            if ((size_t)len > n_ - pos_ + 1) throw std::runtime_error("NBT: liste çok uzun");
            t.list.resize((size_t)len);
            for (int32_t i = 0; i < len; i++) payload(t.list[i], t.listType, depth + 1);
            break;
        }
        case TAG_COMPOUND: {
            for (;;) {
                uint8_t ct = u8();
                if (ct == TAG_END) break;
                if (ct > TAG_LONG_ARRAY) throw std::runtime_error("NBT: bilinmeyen etiket türü");
                t.keys.push_back(readStr());
                t.vals.emplace_back();
                payload(t.vals.back(), ct, depth + 1);
            }
            break;
        }
        case TAG_INT_ARRAY: {
            size_t len = arrLen(4);
            t.ints.resize(len);
            for (size_t i = 0; i < len; i++) t.ints[i] = i32();
            break;
        }
        case TAG_LONG_ARRAY: {
            size_t len = arrLen(8);
            t.longs.resize(len);
            for (size_t i = 0; i < len; i++) t.longs[i] = i64();
            break;
        }
        default: throw std::runtime_error("NBT: bilinmeyen etiket türü");
        }
    }
};

} // namespace nbt
