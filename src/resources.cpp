#include "resources.hpp"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>

#include "json.hpp"
#include "png.hpp"
#include "zip.hpp"

namespace {

// Yön vektörleri: 0:+x(east) 1:-x(west) 2:+y(up) 3:-y(down) 4:+z(south) 5:-z(north)
const int DIRV[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};

int dirFromName(const std::string& s) {
    if (s == "east") return 0;
    if (s == "west") return 1;
    if (s == "up") return 2;
    if (s == "down" || s == "bottom") return 3;
    if (s == "south") return 4;
    if (s == "north") return 5;
    return -1;
}

int dirFromVec(float x, float y, float z) {
    float ax = fabsf(x), ay = fabsf(y), az = fabsf(z);
    if (ax > 0.999f) return x > 0 ? 0 : 1;
    if (ay > 0.999f) return y > 0 ? 2 : 3;
    if (az > 0.999f) return z > 0 ? 4 : 5;
    return -1;
}

std::string stripNs(const std::string& s) {
    size_t c = s.find(':');
    return c == std::string::npos ? s : s.substr(c + 1);
}

using Props = std::map<std::string, std::string>;

void parseState(const std::string& state, std::string& name, Props& props) {
    std::string s = state;
    size_t br = s.find('[');
    if (br != std::string::npos) {
        std::string ps = s.substr(br + 1);
        if (!ps.empty() && ps.back() == ']') ps.pop_back();
        s = s.substr(0, br);
        size_t start = 0;
        while (start < ps.size()) {
            size_t comma = ps.find(',', start);
            if (comma == std::string::npos) comma = ps.size();
            std::string kv = ps.substr(start, comma - start);
            size_t eq = kv.find('=');
            if (eq != std::string::npos) props[kv.substr(0, eq)] = kv.substr(eq + 1);
            start = comma + 1;
        }
    }
    size_t c = s.find(':');
    std::string ns = c == std::string::npos ? "minecraft" : s.substr(0, c);
    name = c == std::string::npos ? s : s.substr(c + 1);
    if (ns != "minecraft") name = ns + ":" + name;  // modlu blok -> bulunamaz, renkli çizilir
    for (char& ch : name) ch = (char)tolower((unsigned char)ch);
}

struct Face {
    bool on = false;
    bool hasUv = false;
    float uv[4] = {0, 0, 16, 16};
    std::string tex;
    int cull = -1;
    int rot = 0;
    int tint = -1;
};

struct Element {
    float from[3] = {0, 0, 0}, to[3] = {16, 16, 16};
    bool hasRot = false;
    float origin[3] = {8, 8, 8};
    int axis = 1;
    float angle = 0;
    bool rescale = false;
    bool shade = true;
    int shadeDir = -1;
    Face faces[6];
};

struct Model {
    std::vector<std::pair<std::string, std::string>> textures;
    std::vector<Element> elements;
    bool hasElements = false;
    bool ao = true;
};

struct Apply {
    std::string model;
    int x = 0, y = 0;
    bool uvlock = false;
};

struct TexInfo {
    int tile = 0;
    bool transparent = false;  // tamamen saydam pikseller var (kesme)
    bool translucent = false;  // yarı saydam pikseller var
    uint32_t avg = 0x808080;
};

uint32_t mulColor(uint32_t a, uint32_t b) {
    uint32_t r = (((a >> 16) & 255) * ((b >> 16) & 255)) / 255;
    uint32_t g = (((a >> 8) & 255) * ((b >> 8) & 255)) / 255;
    uint32_t bl = ((a & 255) * (b & 255)) / 255;
    return (r << 16) | (g << 8) | bl;
}

uint32_t tintFor(const std::string& n, const Props& p) {
    if (n.find("leaves") != std::string::npos) {
        if (n.find("birch") != std::string::npos) return 0x80A755;
        if (n.find("spruce") != std::string::npos) return 0x619961;
        if (n.find("mangrove") != std::string::npos) return 0x92C735;
        return 0x77AB2F;
    }
    if (n == "water" || n == "bubble_column" || n == "water_cauldron") return 0x3F76E4;
    if (n == "redstone_wire") {
        auto it = p.find("power");
        int pw = it == p.end() ? 15 : atoi(it->second.c_str());
        float f = pw / 15.f;
        int r = (int)(255 * (f * 0.6f + (pw > 0 ? 0.4f : 0.3f)));
        int g = (int)(255 * std::max(0.f, f * f * 0.7f - 0.5f));
        return ((uint32_t)std::min(255, r) << 16) | ((uint32_t)std::max(0, g) << 8);
    }
    if (n.find("stem") != std::string::npos && (n.find("melon") != std::string::npos || n.find("pumpkin") != std::string::npos)) {
        auto it = p.find("age");
        int age = it == p.end() ? 7 : atoi(it->second.c_str());
        if (n.find("attached") != std::string::npos) age = 7;
        return ((uint32_t)(age * 32) << 16) | ((uint32_t)(255 - age * 8) << 8) | (uint32_t)(age * 4);
    }
    if (n == "lily_pad") return 0x208030;
    return 0x91BD59;  // çimen (ova biyomu)
}

} // namespace

// ---------------------------------------------------------------- Impl
struct Resources::Impl {
    Resources* self;
    ZipArchive zip;
    std::unordered_map<std::string, std::shared_ptr<JVal>> stateCache;
    std::unordered_map<std::string, std::shared_ptr<Model>> modelCache;
    std::unordered_map<std::string, TexInfo> texCache;
    int nextTile = 1;

    bool readText(const std::string& path, std::string& out) {
        std::vector<uint8_t> b;
        if (!zip.read(path, b)) return false;
        out.assign(b.begin(), b.end());
        return true;
    }

    std::shared_ptr<JVal> blockstate(const std::string& name) {
        auto it = stateCache.find(name);
        if (it != stateCache.end()) return it->second;
        std::shared_ptr<JVal> v;
        std::string txt;
        if (readText("assets/minecraft/blockstates/" + name + ".json", txt)) {
            v = std::make_shared<JVal>();
            if (!JParser(txt).parse(*v)) v.reset();
        }
        stateCache.emplace(name, v);
        return v;
    }

    std::shared_ptr<Model> model(const std::string& refIn, int depth = 0) {
        std::string ref = stripNs(refIn);
        if (ref.find('/') == std::string::npos) ref = "block/" + ref;
        auto it = modelCache.find(ref);
        if (it != modelCache.end()) return it->second;
        std::shared_ptr<Model> m;
        std::string txt;
        JVal j;
        if (depth < 32 && readText("assets/minecraft/models/" + ref + ".json", txt) && JParser(txt).parse(j)) {
            m = std::make_shared<Model>();
            std::string parent = j.str("parent");
            if (!parent.empty()) {
                if (auto pm = model(parent, depth + 1)) *m = *pm;
            }
            if (const JVal* ao = j.get("ambientocclusion"); ao && ao->type == JVal::BOOL) m->ao = ao->b;
            if (const JVal* tx = j.get("textures"); tx && tx->type == JVal::OBJ) {
                for (size_t i = 0; i < tx->keys.size(); i++) {
                    std::string val = tx->vals[i].type == JVal::STR ? tx->vals[i].s
                                    : tx->vals[i].type == JVal::OBJ ? tx->vals[i].str("sprite") : std::string();
                    bool found = false;
                    for (auto& kv : m->textures)
                        if (kv.first == tx->keys[i]) { kv.second = val; found = true; }
                    if (!found) m->textures.push_back({tx->keys[i], val});
                }
            }
            if (const JVal* els = j.get("elements"); els && els->type == JVal::ARR) {
                m->elements.clear();
                m->hasElements = true;
                for (const JVal& e : els->arr) {
                    Element el;
                    const JVal* f = e.get("from");
                    const JVal* t = e.get("to");
                    if (f && f->type == JVal::ARR && f->arr.size() >= 3)
                        for (int k = 0; k < 3; k++) el.from[k] = (float)f->arr[k].n;
                    if (t && t->type == JVal::ARR && t->arr.size() >= 3)
                        for (int k = 0; k < 3; k++) el.to[k] = (float)t->arr[k].n;
                    if (const JVal* r = e.get("rotation"); r && r->type == JVal::OBJ) {
                        el.hasRot = true;
                        if (const JVal* o = r->get("origin"); o && o->type == JVal::ARR && o->arr.size() >= 3)
                            for (int k = 0; k < 3; k++) el.origin[k] = (float)o->arr[k].n;
                        std::string ax = r->str("axis");
                        el.axis = ax == "x" ? 0 : ax == "z" ? 2 : 1;
                        el.angle = (float)r->num("angle", 0);
                        el.rescale = r->boolean("rescale", false);
                    }
                    el.shade = e.boolean("shade", true);
                    el.shadeDir = dirFromName(e.str("shade_direction_override"));
                    if (const JVal* fs = e.get("faces"); fs && fs->type == JVal::OBJ) {
                        for (size_t k = 0; k < fs->keys.size(); k++) {
                            int d = dirFromName(fs->keys[k]);
                            if (d < 0) continue;
                            const JVal& fv = fs->vals[k];
                            Face& fc = el.faces[d];
                            fc.on = true;
                            fc.tex = fv.str("texture");
                            if (const JVal* uv = fv.get("uv"); uv && uv->type == JVal::ARR && uv->arr.size() >= 4) {
                                fc.hasUv = true;
                                for (int q = 0; q < 4; q++) fc.uv[q] = (float)uv->arr[q].n;
                            }
                            fc.cull = dirFromName(fv.str("cullface"));
                            fc.rot = ((int)fv.num("rotation", 0) / 90) & 3;
                            fc.tint = (int)fv.num("tintindex", -1);
                        }
                    }
                    m->elements.push_back(el);
                }
            }
        }
        modelCache.emplace(ref, m);
        return m;
    }

    std::string resolveTex(const Model& m, std::string ref) {
        for (int i = 0; i < 16 && !ref.empty() && ref[0] == '#'; i++) {
            std::string key = ref.substr(1);
            std::string next;
            for (auto& kv : m.textures)
                if (kv.first == key) { next = kv.second; break; }
            ref = next;
        }
        if (ref.empty() || ref[0] == '#') return "";
        return stripNs(ref);
    }

    TexInfo texture(const std::string& path) {
        auto it = texCache.find(path);
        if (it != texCache.end()) return it->second;
        TexInfo ti;
        std::vector<uint8_t> bytes, rgba;
        int w = 0, h = 0;
        const int perRow = ATLAS / CELL;
        if (nextTile < perRow * perRow && zip.read("assets/minecraft/textures/" + path + ".png", bytes) &&
            decodePNG(bytes, w, h, rgba)) {
            int fw = w, fh = std::min(w, h);  // animasyonlu dokularda ilk kare
            ti.tile = nextTile++;
            int tx = (ti.tile % perRow) * CELL + PAD, ty = (ti.tile / perRow) * CELL + PAD;
            std::vector<uint8_t>& L0 = self->atlas_[0];
            uint64_t sr = 0, sg = 0, sb = 0, sa = 0;
            int semi = 0, clear = 0;
            for (int y = 0; y < TILE; y++)
                for (int x = 0; x < TILE; x++) {
                    // kutu örnekleme
                    int x0 = x * fw / TILE, x1 = std::max(x0 + 1, (x + 1) * fw / TILE);
                    int y0 = y * fh / TILE, y1 = std::max(y0 + 1, (y + 1) * fh / TILE);
                    uint32_t r = 0, g = 0, b = 0, a = 0, n = 0;
                    for (int yy = y0; yy < y1; yy++)
                        for (int xx = x0; xx < x1; xx++) {
                            const uint8_t* s = &rgba[((size_t)yy * w + xx) * 4];
                            r += s[0] * s[3]; g += s[1] * s[3]; b += s[2] * s[3]; a += s[3]; n++;
                        }
                    uint8_t* o = &L0[((size_t)(ty + y) * ATLAS + tx + x) * 4];
                    if (a) { o[0] = (uint8_t)(r / a); o[1] = (uint8_t)(g / a); o[2] = (uint8_t)(b / a); }
                    else { o[0] = o[1] = o[2] = 0; }
                    o[3] = (uint8_t)(a / n);
                    if (o[3] < 10) clear++;
                    else if (o[3] < 245) semi++;
                    sr += o[0] * o[3]; sg += o[1] * o[3]; sb += o[2] * o[3]; sa += o[3];
                }
            ti.transparent = clear > 0;
            ti.translucent = semi > TILE * TILE / 8;
            if (sa) ti.avg = (uint32_t)((sr / sa) << 16 | (sg / sa) << 8 | (sb / sa));
            // Kenar payı: en yakın kenar pikselini kopyala
            int cx = tx - PAD, cy = ty - PAD;
            for (int y = 0; y < CELL; y++)
                for (int x = 0; x < CELL; x++) {
                    int sx = std::min(TILE - 1, std::max(0, x - PAD)), sy = std::min(TILE - 1, std::max(0, y - PAD));
                    if (sx == x - PAD && sy == y - PAD) continue;
                    memcpy(&L0[((size_t)(cy + y) * ATLAS + cx + x) * 4], &L0[((size_t)(ty + sy) * ATLAS + tx + sx) * 4], 4);
                }
            buildMips(ti.tile);
            self->atlasDirty_ = true;
        }
        texCache.emplace(path, ti);
        return ti;
    }

    void buildMips(int tile) {
        // Hücrenin tamamı (kenar payı dahil) küçültülür
        const int perRow = ATLAS / CELL;
        for (int l = 1; l < LEVELS; l++) {
            int ts = CELL >> l, ps = CELL >> (l - 1);
            int S = ATLAS >> l, PS = ATLAS >> (l - 1);
            int tx = (tile % perRow) * ts, ty = (tile / perRow) * ts;
            int px = (tile % perRow) * ps, py = (tile / perRow) * ps;
            for (int y = 0; y < ts; y++)
                for (int x = 0; x < ts; x++) {
                    uint32_t r = 0, g = 0, b = 0, a = 0;
                    for (int k = 0; k < 4; k++) {
                        const uint8_t* s = &self->atlas_[l - 1][((size_t)(py + y * 2 + (k >> 1)) * PS + px + x * 2 + (k & 1)) * 4];
                        r += s[0] * s[3]; g += s[1] * s[3]; b += s[2] * s[3]; a += s[3];
                    }
                    uint8_t* o = &self->atlas_[l][((size_t)(ty + y) * S + tx + x) * 4];
                    if (a) { o[0] = (uint8_t)(r / a); o[1] = (uint8_t)(g / a); o[2] = (uint8_t)(b / a); }
                    o[3] = (uint8_t)(a / 4);
                }
        }
    }

    static bool condMatch(const JVal& when, const Props& p) {
        if (when.type != JVal::OBJ) return true;
        if (const JVal* o = when.get("OR"); o && o->type == JVal::ARR) {
            for (const JVal& c : o->arr) if (condMatch(c, p)) return true;
            return false;
        }
        if (const JVal* a = when.get("AND"); a && a->type == JVal::ARR) {
            for (const JVal& c : a->arr) if (!condMatch(c, p)) return false;
            return true;
        }
        for (size_t i = 0; i < when.keys.size(); i++) {
            const JVal& v = when.vals[i];
            std::string want = v.type == JVal::STR ? v.s : v.type == JVal::BOOL ? (v.b ? "true" : "false")
                             : std::to_string((long long)v.n);
            bool neg = !want.empty() && want[0] == '!';
            if (neg) want = want.substr(1);
            auto it = p.find(when.keys[i]);
            std::string have = it == p.end() ? std::string() : it->second;
            bool ok = false;
            size_t s = 0;
            while (s <= want.size()) {
                size_t bar = want.find('|', s);
                if (bar == std::string::npos) bar = want.size();
                std::string opt = want.substr(s, bar - s);
                if (have.empty() ? (opt == "false" || opt == "none") : opt == have) { ok = true; break; }
                s = bar + 1;
            }
            if (neg) ok = !ok && !have.empty();
            if (!ok) return false;
        }
        return true;
    }

    static Apply readApply(const JVal& v) {
        const JVal* o = &v;
        if (v.type == JVal::ARR && !v.arr.empty()) o = &v.arr[0];
        Apply a;
        a.model = o->str("model");
        a.x = ((int)o->num("x", 0) / 90) & 3;
        a.y = ((int)o->num("y", 0) / 90) & 3;
        a.uvlock = o->boolean("uvlock", false);
        return a;
    }

    std::vector<Apply> select(const std::string& name, const Props& p) {
        std::vector<Apply> out;
        auto bs = blockstate(name);
        if (!bs) return out;
        if (const JVal* vars = bs->get("variants"); vars && vars->type == JVal::OBJ) {
            int best = -1, bestMissing = 1 << 30;
            for (size_t i = 0; i < vars->keys.size(); i++) {
                const std::string& k = vars->keys[i];
                bool ok = true;
                int missing = 0;
                size_t s = 0;
                while (s < k.size() && ok) {
                    size_t comma = k.find(',', s);
                    if (comma == std::string::npos) comma = k.size();
                    std::string kv = k.substr(s, comma - s);
                    size_t eq = kv.find('=');
                    if (eq != std::string::npos) {
                        auto it = p.find(kv.substr(0, eq));
                        if (it == p.end()) missing++;
                        else if (it->second != kv.substr(eq + 1)) ok = false;
                    }
                    s = comma + 1;
                }
                if (ok && missing < bestMissing) { best = (int)i; bestMissing = missing; if (!missing) break; }
            }
            if (best >= 0) out.push_back(readApply(vars->vals[(size_t)best]));
        } else if (const JVal* mp = bs->get("multipart"); mp && mp->type == JVal::ARR) {
            for (const JVal& part : mp->arr) {
                const JVal* when = part.get("when");
                if (when && !condMatch(*when, p)) continue;
                if (const JVal* ap = part.get("apply")) out.push_back(readApply(*ap));
            }
        }
        return out;
    }
};

// ---------------------------------------------------------------- Geometri yardımcıları
namespace {

void rotX(float& y, float& z, int k) {  // yukarı -> kuzey (merkez 8)
    for (int i = 0; i < k; i++) { float ny = z - 8 + 8, nz = -(y - 8) + 8; y = ny; z = nz; }
}
void rotY(float& x, float& z, int k) {  // doğu -> güney
    for (int i = 0; i < k; i++) { float nx = -(z - 8) + 8, nz = (x - 8) + 8; x = nx; z = nz; }
}
void rotVecX(float& y, float& z, int k) { for (int i = 0; i < k; i++) { float ny = z, nz = -y; y = ny; z = nz; } }
void rotVecY(float& x, float& z, int k) { for (int i = 0; i < k; i++) { float nx = -z, nz = x; x = nx; z = nz; } }

void elemRotate(const Element& e, float p[3]) {
    if (!e.hasRot || e.angle == 0) return;
    float a = e.angle * 3.14159265f / 180.f, c = cosf(a), s = sinf(a);
    float x = p[0] - e.origin[0], y = p[1] - e.origin[1], z = p[2] - e.origin[2];
    float nx = x, ny = y, nz = z;
    if (e.axis == 0) { ny = y * c - z * s; nz = y * s + z * c; }
    else if (e.axis == 1) { nx = x * c + z * s; nz = -x * s + z * c; }
    else { nx = x * c - y * s; ny = x * s + y * c; }
    if (e.rescale) {
        float k = 1.f / c;
        if (e.axis != 0) nx *= k;
        if (e.axis != 1) ny *= k;
        if (e.axis != 2) nz *= k;
    }
    p[0] = nx + e.origin[0]; p[1] = ny + e.origin[1]; p[2] = nz + e.origin[2];
}

void elemRotateVec(const Element& e, float v[3]) {
    if (!e.hasRot || e.angle == 0) return;
    float a = e.angle * 3.14159265f / 180.f, c = cosf(a), s = sinf(a);
    float x = v[0], y = v[1], z = v[2];
    if (e.axis == 0) { v[1] = y * c - z * s; v[2] = y * s + z * c; }
    else if (e.axis == 1) { v[0] = x * c + z * s; v[2] = -x * s + z * c; }
    else { v[0] = x * c - y * s; v[1] = x * s + y * c; }
}

float shadeOf(float nx, float ny, float nz) {
    return nx * nx * 0.6f + ny * ny * (ny > 0 ? 1.0f : 0.5f) + nz * nz * 0.8f;
}

// Yüz köşeleri (eleman uzayında), sıra: sol üst, sağ üst, sağ alt, sol alt
void faceCorners(int d, const float f[3], const float t[3], float c[4][3]) {
    float x1 = f[0], y1 = f[1], z1 = f[2], x2 = t[0], y2 = t[1], z2 = t[2];
    float q[4][3];
    switch (d) {
    case 2: { float a[4][3] = {{x1, y2, z1}, {x2, y2, z1}, {x2, y2, z2}, {x1, y2, z2}}; memcpy(q, a, sizeof q); break; }
    case 3: { float a[4][3] = {{x1, y1, z2}, {x2, y1, z2}, {x2, y1, z1}, {x1, y1, z1}}; memcpy(q, a, sizeof q); break; }
    case 5: { float a[4][3] = {{x2, y2, z1}, {x1, y2, z1}, {x1, y1, z1}, {x2, y1, z1}}; memcpy(q, a, sizeof q); break; }
    case 4: { float a[4][3] = {{x1, y2, z2}, {x2, y2, z2}, {x2, y1, z2}, {x1, y1, z2}}; memcpy(q, a, sizeof q); break; }
    case 1: { float a[4][3] = {{x1, y2, z1}, {x1, y2, z2}, {x1, y1, z2}, {x1, y1, z1}}; memcpy(q, a, sizeof q); break; }
    default: { float a[4][3] = {{x2, y2, z2}, {x2, y2, z1}, {x2, y1, z1}, {x2, y1, z2}}; memcpy(q, a, sizeof q); break; }
    }
    memcpy(c, q, sizeof q);
}

// Konuma göre otomatik UV (piksel)
void autoUV(int d, const float p[3], float& u, float& v) {
    switch (d) {
    case 2: u = p[0]; v = p[2]; break;
    case 3: u = p[0]; v = 16 - p[2]; break;
    case 5: u = 16 - p[0]; v = 16 - p[1]; break;
    case 4: u = p[0]; v = 16 - p[1]; break;
    case 1: u = p[2]; v = 16 - p[1]; break;
    default: u = 16 - p[2]; v = 16 - p[1]; break;
    }
}

void finalizeFlags(MQuad& q) {
    // normal
    float ax = q.p[1][0] - q.p[0][0], ay = q.p[1][1] - q.p[0][1], az = q.p[1][2] - q.p[0][2];
    float bx = q.p[3][0] - q.p[0][0], by = q.p[3][1] - q.p[0][1], bz = q.p[3][2] - q.p[0][2];
    (void)ax; (void)ay; (void)az; (void)bx; (void)by; (void)bz;
    q.onBoundary = false;
    if (q.aoDir >= 0) {
        int axis = q.aoDir >> 1;
        float plane = (q.aoDir & 1) ? 0.f : 1.f;
        bool all = true;
        for (int i = 0; i < 4; i++) if (fabsf(q.p[i][axis] - plane) > 0.001f) all = false;
        q.onBoundary = all;
    }
}

bool coversFace(const MQuad& q) {
    if (q.aoDir < 0 || !q.onBoundary) return false;
    int axis = q.aoDir >> 1, u = (axis + 1) % 3, v = (axis + 2) % 3;
    float mnu = 1, mxu = 0, mnv = 1, mxv = 0;
    for (int i = 0; i < 4; i++) {
        mnu = std::min(mnu, q.p[i][u]); mxu = std::max(mxu, q.p[i][u]);
        mnv = std::min(mnv, q.p[i][v]); mxv = std::max(mxv, q.p[i][v]);
    }
    return mnu < 0.001f && mxu > 0.999f && mnv < 0.001f && mxv > 0.999f;
}

} // namespace

Resources::Resources() : impl_(new Impl) {
    impl_->self = this;
    for (int l = 0; l < LEVELS; l++) atlas_[l].assign((size_t)(ATLAS >> l) * (ATLAS >> l) * 4, 0);
    // 0 numaralı karo beyaz (renkli mod için)
    for (int l = 0; l < LEVELS; l++) {
        int ts = CELL >> l, S = ATLAS >> l;
        for (int y = 0; y < ts; y++)
            for (int x = 0; x < ts; x++) memset(&atlas_[l][((size_t)y * S + x) * 4], 255, 4);
    }
}
Resources::~Resources() = default;

bool Resources::open(const std::wstring& path) {
    ZipArchive z;
    if (!z.open(path) || !z.has("assets/minecraft/blockstates/stone.json")) return false;
    impl_->zip = std::move(z);
    impl_->stateCache.clear();
    impl_->modelCache.clear();
    impl_->texCache.clear();
    impl_->nextTile = 1;
    for (int l = 0; l < LEVELS; l++) {
        int ts = CELL >> l, S = ATLAS >> l;
        std::fill(atlas_[l].begin(), atlas_[l].end(), 0);
        for (int y = 0; y < ts; y++)
            for (int x = 0; x < ts; x++) memset(&atlas_[l][((size_t)y * S + x) * 4], 255, 4);
    }
    atlasDirty_ = true;
    jarPath_ = path;
    return true;
}

bool Resources::isOpen() const { return impl_->zip.isOpen(); }

std::string Resources::versionName() const {
    size_t sl = jarPath_.find_last_of(L"\\/");
    std::wstring f = sl == std::wstring::npos ? jarPath_ : jarPath_.substr(sl + 1);
    size_t dot = f.find_last_of(L'.');
    if (dot != std::wstring::npos) f = f.substr(0, dot);
    if (f.rfind(L"minecraft-", 0) == 0) f = f.substr(10);
    return std::string(f.begin(), f.end());
}

BlockModel Resources::build(const std::string& state, const BlockInfo& fb, bool textured) {
    BlockModel bm;
    std::string name;
    Props props;
    parseState(state, name, props);
    const float INV = 1.f / 16.f;
    const float px = 1.f / ATLAS;
    const int perRow = ATLAS / CELL;
    auto uvOf = [&](int tile, float u, float v, float out[2]) {
        u = std::min(15.99f, std::max(0.01f, u));
        v = std::min(15.99f, std::max(0.01f, v));
        out[0] = ((tile % perRow) * CELL + PAD + u * INV * TILE) * px;
        out[1] = ((tile / perRow) * CELL + PAD + v * INV * TILE) * px;
    };

    if (fb.kind == SH_INVISIBLE) return bm;

    // ---- Jar modeli
    if (textured && isOpen()) {
        std::vector<Apply> applies = impl_->select(name, props);
        if (applies.empty()) {
            static const std::pair<const char*, const char*> ALIAS[] = {
                {"grass", "short_grass"}, {"short_grass", "grass"}, {"grass_path", "dirt_path"},
                {"chain", "iron_chain"}, {"iron_chain", "chain"}};
            for (auto& a : ALIAS)
                if (name == a.first) { applies = impl_->select(a.second, props); if (!applies.empty()) break; }
        }
        bool any = false;
        uint32_t tint = tintFor(name, props);
        bool avgSet = false;
        for (const Apply& ap : applies) {
            auto m = impl_->model(ap.model);
            if (!m || !m->hasElements || m->elements.empty()) continue;
            any = true;
            for (const Element& e : m->elements) {
                for (int d = 0; d < 6; d++) {
                    const Face& fc = e.faces[d];
                    if (!fc.on) continue;
                    std::string tpath = impl_->resolveTex(*m, fc.tex);
                    if (tpath.empty()) continue;
                    TexInfo ti = impl_->texture(tpath);
                    if (!ti.tile) continue;
                    MQuad q{};
                    float c[4][3];
                    faceCorners(d, e.from, e.to, c);
                    float U[4], V[4];
                    if (fc.hasUv) { U[0] = fc.uv[0]; V[0] = fc.uv[1]; U[2] = fc.uv[2]; V[2] = fc.uv[3]; }
                    else {
                        float a, b;
                        autoUV(d, c[0], a, b); U[0] = a; V[0] = b;
                        autoUV(d, c[2], a, b); U[2] = a; V[2] = b;
                    }
                    float cu[4] = {U[0], U[2], U[2], U[0]}, cv[4] = {V[0], V[0], V[2], V[2]};
                    // Dönüştür
                    float n[3] = {(float)DIRV[d][0], (float)DIRV[d][1], (float)DIRV[d][2]};
                    elemRotateVec(e, n);
                    rotVecX(n[1], n[2], ap.x);
                    rotVecY(n[0], n[2], ap.y);
                    int finalDir = dirFromVec(n[0], n[1], n[2]);
                    for (int i = 0; i < 4; i++) {
                        float p[3] = {c[i][0], c[i][1], c[i][2]};
                        elemRotate(e, p);
                        rotX(p[1], p[2], ap.x);
                        rotY(p[0], p[2], ap.y);
                        float u, v;
                        if (ap.uvlock && (ap.x || ap.y) && finalDir >= 0) autoUV(finalDir, p, u, v);
                        else { int k = (i + 4 - fc.rot) & 3; u = cu[k]; v = cv[k]; }
                        uvOf(ti.tile, u, v, q.uv[i]);
                        q.p[i][0] = p[0] * INV; q.p[i][1] = p[1] * INV; q.p[i][2] = p[2] * INV;
                    }
                    if (fc.cull >= 0) {
                        float cvn[3] = {(float)DIRV[fc.cull][0], (float)DIRV[fc.cull][1], (float)DIRV[fc.cull][2]};
                        rotVecX(cvn[1], cvn[2], ap.x);
                        rotVecY(cvn[0], cvn[2], ap.y);
                        q.cull = (int8_t)dirFromVec(cvn[0], cvn[1], cvn[2]);
                    } else q.cull = -1;
                    q.aoDir = (int8_t)finalDir;
                    q.ao = m->ao;
                    if (!e.shade) q.shade = 1.0f;
                    else if (e.shadeDir >= 0) q.shade = shadeOf((float)DIRV[e.shadeDir][0], (float)DIRV[e.shadeDir][1], (float)DIRV[e.shadeDir][2]);
                    else q.shade = shadeOf(n[0], n[1], n[2]);
                    q.color = fc.tint >= 0 ? tint : 0xFFFFFF;
                    q.alpha = 255;
                    finalizeFlags(q);
                    if (ti.translucent) bm.translucent = true;
                    if (coversFace(q) && q.cull == q.aoDir) {
                        bm.fullFaces |= (uint8_t)(1 << q.aoDir);
                        if (!ti.transparent && !ti.translucent) bm.solidFaces |= (uint8_t)(1 << q.aoDir);
                    }
                    if (!avgSet || d == 2) { bm.avgColor = mulColor(ti.avg, q.color); avgSet = d == 2 || avgSet; avgSet = true; }
                    bm.quads.push_back(q);
                }
            }
        }
        if (any) {
            bm.fromJar = true;
            bm.groupCull = bm.translucent || name.find("glass") != std::string::npos;
            return bm;
        }
    }

    // ---- Basit şekil (renkli veya parçacık dokulu)
    int tile = 0;
    bool tinted = false;
    if (textured && isOpen()) {
        std::string tp;
        if (name == "water" || name == "bubble_column") { tp = "block/water_still"; tinted = true; }
        else if (name == "lava") tp = "block/lava_still";
        else if (!(fb.baseName.size() > 4 && (fb.baseName.find("_bed") != std::string::npos ||
                                               fb.baseName.find("banner") != std::string::npos ||
                                               fb.baseName.find("_head") != std::string::npos ||
                                               fb.baseName.find("_skull") != std::string::npos))) {
            std::vector<Apply> applies = impl_->select(name, props);
            if (!applies.empty())
                if (auto m = impl_->model(applies[0].model)) tp = impl_->resolveTex(*m, "#particle");
        }
        if (!tp.empty()) {
            TexInfo ti = impl_->texture(tp);
            tile = ti.tile;
            if (tile) { bm.translucent = ti.translucent; bm.avgColor = tinted ? mulColor(ti.avg, 0x3F76E4) : ti.avg; }
        }
    }
    uint32_t sideCol = tile ? (tinted ? 0x3F76E4u : 0xFFFFFFu) : fb.color;
    uint32_t topCol = tile ? sideCol : fb.topColor;
    uint8_t alpha = tile ? 255 : fb.alpha;
    if (!tile) { bm.avgColor = fb.color; bm.translucent = fb.translucent; }

    auto addBox = [&](const Box& b, bool full) {
        float f[3] = {(float)b.x0, (float)b.y0, (float)b.z0}, t[3] = {(float)b.x1, (float)b.y1, (float)b.z1};
        for (int d = 0; d < 6; d++) {
            MQuad q{};
            float c[4][3];
            faceCorners(d, f, t, c);
            for (int i = 0; i < 4; i++) {
                float u, v;
                autoUV(d, c[i], u, v);
                uvOf(tile, u, v, q.uv[i]);
                for (int k = 0; k < 3; k++) q.p[i][k] = c[i][k] * INV;
            }
            q.aoDir = (int8_t)d;
            finalizeFlags(q);
            q.cull = q.onBoundary ? (int8_t)d : (int8_t)-1;
            q.ao = full;
            q.shade = shadeOf((float)DIRV[d][0], (float)DIRV[d][1], (float)DIRV[d][2]);
            q.color = d == 2 ? topCol : sideCol;
            q.alpha = alpha;
            if (full && coversFace(q)) {
                bm.fullFaces |= (uint8_t)(1 << d);
                if (!bm.translucent) bm.solidFaces |= (uint8_t)(1 << d);
            }
            bm.quads.push_back(q);
        }
    };
    if (fb.kind == SH_FULL) addBox(Box{0, 0, 0, 16, 16, 16}, true);
    else if (fb.kind == SH_BOXES) for (const Box& b : fb.boxes) addBox(b, false);
    else if (fb.kind == SH_CROSS) {
        float h = fb.crossH * INV;
        float pts[2][4][3] = {{{0.15f, h, 0.15f}, {0.85f, h, 0.85f}, {0.85f, 0, 0.85f}, {0.15f, 0, 0.15f}},
                              {{0.85f, h, 0.15f}, {0.15f, h, 0.85f}, {0.15f, 0, 0.85f}, {0.85f, 0, 0.15f}}};
        for (auto& pq : pts) {
            MQuad q{};
            for (int i = 0; i < 4; i++) {
                memcpy(q.p[i], pq[i], sizeof(float) * 3);
                uvOf(tile, (i == 1 || i == 2) ? 16.f : 0.f, (i >= 2) ? 16.f : 0.f, q.uv[i]);
            }
            q.cull = -1; q.aoDir = -1; q.ao = false; q.shade = 0.85f;
            q.color = sideCol; q.alpha = alpha;
            bm.quads.push_back(q);
        }
    }
    bm.groupCull = bm.translucent || name.find("glass") != std::string::npos || name == "water" || name == "lava";
    return bm;
}

// ---------------------------------------------------------------- Jar bulma
std::wstring findMinecraftJar() {
    wchar_t appdata[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH);
    if (!n || n >= MAX_PATH) return L"";
    std::wstring versions = std::wstring(appdata) + L"\\.minecraft\\versions\\";
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((versions + L"*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return L"";
    std::wstring best;
    FILETIME bestTime{};
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue;
        std::wstring jar = versions + fd.cFileName + L"\\" + fd.cFileName + L".jar";
        WIN32_FILE_ATTRIBUTE_DATA a;
        if (!GetFileAttributesExW(jar.c_str(), GetFileExInfoStandard, &a)) continue;
        if (a.nFileSizeLow < 5 * 1024 * 1024 && a.nFileSizeHigh == 0) continue;  // modloader stub'ları
        if (best.empty() || CompareFileTime(&a.ftLastWriteTime, &bestTime) > 0) { best = jar; bestTime = a.ftLastWriteTime; }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return best;
}
