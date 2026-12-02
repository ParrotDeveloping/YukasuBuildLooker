// Küçük JSON okuyucu (Minecraft model/blockstate dosyaları için)
#pragma once
#include <cstdlib>
#include <string>
#include <vector>

struct JVal {
    enum Type { NUL, BOOL, NUM, STR, ARR, OBJ } type = NUL;
    bool b = false;
    double n = 0;
    std::string s;
    std::vector<JVal> arr;
    std::vector<std::string> keys;
    std::vector<JVal> vals;

    const JVal* get(const char* k) const {
        if (type != OBJ) return nullptr;
        for (size_t i = 0; i < keys.size(); i++) if (keys[i] == k) return &vals[i];
        return nullptr;
    }
    double num(const char* k, double def) const { const JVal* v = get(k); return v && v->type == NUM ? v->n : def; }
    std::string str(const char* k) const { const JVal* v = get(k); return v && v->type == STR ? v->s : std::string(); }
    bool boolean(const char* k, bool def) const { const JVal* v = get(k); return v && v->type == BOOL ? v->b : def; }
};

class JParser {
public:
    explicit JParser(const std::string& t) : t_(t) {}
    bool parse(JVal& out) { try { ws(); value(out, 0); return true; } catch (...) { return false; } }

private:
    const std::string& t_;
    size_t p_ = 0;
    void ws() {
        for (;;) {
            while (p_ < t_.size() && (t_[p_] == ' ' || t_[p_] == '\n' || t_[p_] == '\r' || t_[p_] == '\t')) p_++;
            if (p_ + 1 < t_.size() && t_[p_] == '/' && t_[p_ + 1] == '/') { while (p_ < t_.size() && t_[p_] != '\n') p_++; continue; }
            break;
        }
    }
    char peek() { if (p_ >= t_.size()) throw 0; return t_[p_]; }
    void expect(char c) { ws(); if (peek() != c) throw 0; p_++; }
    std::string string() {
        expect('"');
        std::string r;
        while (true) {
            char c = peek(); p_++;
            if (c == '"') break;
            if (c == '\\') {
                char e = peek(); p_++;
                switch (e) {
                case 'n': r += '\n'; break;
                case 't': r += '\t'; break;
                case 'r': r += '\r'; break;
                case 'b': r += '\b'; break;
                case 'f': r += '\f'; break;
                case 'u': {
                    if (p_ + 4 > t_.size()) throw 0;
                    unsigned cp = (unsigned)strtoul(t_.substr(p_, 4).c_str(), nullptr, 16);
                    p_ += 4;
                    if (cp < 0x80) r += (char)cp;
                    else if (cp < 0x800) { r += (char)(0xC0 | (cp >> 6)); r += (char)(0x80 | (cp & 63)); }
                    else { r += (char)(0xE0 | (cp >> 12)); r += (char)(0x80 | ((cp >> 6) & 63)); r += (char)(0x80 | (cp & 63)); }
                    break;
                }
                default: r += e;
                }
            } else r += c;
        }
        return r;
    }
    void value(JVal& v, int depth) {
        if (depth > 64) throw 0;
        ws();
        char c = peek();
        if (c == '{') {
            v.type = JVal::OBJ; p_++; ws();
            if (peek() == '}') { p_++; return; }
            for (;;) {
                v.keys.push_back(string());
                expect(':');
                v.vals.emplace_back();
                value(v.vals.back(), depth + 1);
                ws();
                if (peek() == ',') { p_++; ws(); continue; }
                expect('}');
                return;
            }
        } else if (c == '[') {
            v.type = JVal::ARR; p_++; ws();
            if (peek() == ']') { p_++; return; }
            for (;;) {
                v.arr.emplace_back();
                value(v.arr.back(), depth + 1);
                ws();
                if (peek() == ',') { p_++; continue; }
                expect(']');
                return;
            }
        } else if (c == '"') {
            v.type = JVal::STR; v.s = string();
        } else if (t_.compare(p_, 4, "true") == 0) { v.type = JVal::BOOL; v.b = true; p_ += 4; }
        else if (t_.compare(p_, 5, "false") == 0) { v.type = JVal::BOOL; v.b = false; p_ += 5; }
        else if (t_.compare(p_, 4, "null") == 0) { v.type = JVal::NUL; p_ += 4; }
        else {
            const char* s = t_.c_str() + p_;
            char* e = nullptr;
            v.n = strtod(s, &e);
            if (e == s) throw 0;
            v.type = JVal::NUM;
            p_ += (size_t)(e - s);
        }
    }
};
