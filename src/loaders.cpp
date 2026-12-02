// .schem (Sponge v1/v2/v3), .schematic (Sponge veya eski MCEdit), .litematic,
// Axiom .bp blueprint ve vanilla yapı .nbt dosya yükleyicileri
#include "model.hpp"
#include "nbt.hpp"
#include "inflate.hpp"

#include <algorithm>
#include <climits>
#include <cstdio>
#include <stdexcept>
#include <unordered_map>

using nbt::Tag;

namespace {

[[noreturn]] void fail(const std::string& m) { throw std::runtime_error(m); }

std::vector<uint8_t> readFile(const std::wstring& path) {
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) fail("Dosya açılamadı");
    std::vector<uint8_t> data;
    fseek(f, 0, SEEK_END);
    long long sz = _ftelli64(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 0) { fclose(f); fail("Dosya okunamadı"); }
    data.resize((size_t)sz);
    if (sz > 0 && fread(data.data(), 1, (size_t)sz, f) != (size_t)sz) { fclose(f); fail("Dosya okunamadı"); }
    fclose(f);
    return data;
}

bool isAirName(const std::string& s) {
    size_t b = s.find('[');
    std::string n = s.substr(0, b);
    size_t c = n.find(':');
    if (c != std::string::npos) n = n.substr(c + 1);
    return n == "air" || n == "cave_air" || n == "void_air" || n.empty();
}

struct PaletteBuilder {
    Model& m;
    std::unordered_map<std::string, uint16_t> map;
    explicit PaletteBuilder(Model& model) : m(model) {
        m.palette.clear();
        m.palette.push_back("minecraft:air");
    }
    uint16_t id(const std::string& state) {
        if (isAirName(state)) return 0;
        auto it = map.find(state);
        if (it != map.end()) return it->second;
        if (m.palette.size() >= 65535) fail("Çok fazla farklı blok türü");
        uint16_t i = (uint16_t)m.palette.size();
        m.palette.push_back(state);
        map.emplace(state, i);
        return i;
    }
};

// {Name:"minecraft:x", Properties:{a:"b"}} -> "minecraft:x[a=b]"
std::string stateFromCompound(const Tag& t) {
    std::string s = t.getStr("Name");
    if (s.empty()) s = "minecraft:air";
    const Tag* props = t.get("Properties", nbt::TAG_COMPOUND);
    if (props && !props->keys.empty()) {
        s += '[';
        for (size_t i = 0; i < props->keys.size(); i++) {
            if (i) s += ',';
            s += props->keys[i];
            s += '=';
            const Tag& v = props->vals[i];
            if (v.type == nbt::TAG_STRING) s += v.str;
            else s += std::to_string(v.asInt());
        }
        s += ']';
    }
    return s;
}

void allocate(Model& m, long long sx, long long sy, long long sz) {
    if (sx <= 0 || sy <= 0 || sz <= 0) fail("Yapının boyutu geçersiz (0 veya negatif)");
    unsigned long long total = (unsigned long long)sx * sy * sz;
    if (sx > 30000 || sy > 30000 || sz > 30000 || total > 1500000000ULL)
        fail("Yapı çok büyük (" + std::to_string(sx) + "x" + std::to_string(sy) + "x" + std::to_string(sz) + ")");
    m.sx = (int)sx; m.sy = (int)sy; m.sz = (int)sz;
    m.cells.assign((size_t)total, 0);
}

int ceilLog2(size_t n) {
    int b = 0;
    while (((size_t)1 << b) < n) b++;
    return b;
}

void finalizeCount(Model& m) {
    uint64_t c = 0;
    for (uint16_t v : m.cells) c += (v != 0);
    m.blockCount = c;
}

// Boş kenarları kırpar (Axiom bölümleri 16'lık blok halinde gelir).
void cropToContent(Model& m) {
    int minX = INT_MAX, minY = INT_MAX, minZ = INT_MAX, maxX = -1, maxY = -1, maxZ = -1;
    for (int y = 0; y < m.sy; y++)
        for (int z = 0; z < m.sz; z++) {
            const uint16_t* row = &m.cells[m.idx(0, y, z)];
            for (int x = 0; x < m.sx; x++)
                if (row[x]) {
                    if (x < minX) minX = x;
                    if (x > maxX) maxX = x;
                    if (y < minY) minY = y;
                    if (y > maxY) maxY = y;
                    if (z < minZ) minZ = z;
                    if (z > maxZ) maxZ = z;
                }
        }
    if (maxX < 0) return;
    int nx = maxX - minX + 1, ny = maxY - minY + 1, nz = maxZ - minZ + 1;
    if (nx == m.sx && ny == m.sy && nz == m.sz) return;
    std::vector<uint16_t> nc((size_t)nx * ny * nz);
    for (int y = 0; y < ny; y++)
        for (int z = 0; z < nz; z++)
            std::copy_n(&m.cells[m.idx(minX, y + minY, z + minZ)], nx, &nc[((size_t)y * nz + z) * nx]);
    m.cells.swap(nc);
    m.sx = nx; m.sy = ny; m.sz = nz;
}

// ---------------------------------------------------------------- Litematica
Model loadLitematic(const Tag& root) {
    Model m;
    m.format = "Litematica (.litematic)";
    if (const Tag* meta = root.get("Metadata", nbt::TAG_COMPOUND)) {
        m.name = meta->getStr("Name");
        m.author = meta->getStr("Author");
    }
    const Tag* regions = root.get("Regions", nbt::TAG_COMPOUND);
    if (!regions || regions->vals.empty()) fail("Litematic dosyasında bölge (Regions) yok");

    struct R { const Tag* t; long long mx, my, mz, sx, sy, sz; };
    std::vector<R> rs;
    long long gx0 = LLONG_MAX, gy0 = LLONG_MAX, gz0 = LLONG_MAX, gx1 = LLONG_MIN, gy1 = LLONG_MIN, gz1 = LLONG_MIN;
    for (const Tag& r : regions->vals) {
        const Tag* pos = r.get("Position", nbt::TAG_COMPOUND);
        const Tag* size = r.get("Size", nbt::TAG_COMPOUND);
        if (!pos || !size) continue;
        long long px = pos->getInt("x"), py = pos->getInt("y"), pz = pos->getInt("z");
        long long sx = size->getInt("x"), sy = size->getInt("y"), sz = size->getInt("z");
        if (!sx || !sy || !sz) continue;
        R rr{&r, px + (sx < 0 ? sx + 1 : 0), py + (sy < 0 ? sy + 1 : 0), pz + (sz < 0 ? sz + 1 : 0),
             llabs(sx), llabs(sy), llabs(sz)};
        gx0 = std::min(gx0, rr.mx); gy0 = std::min(gy0, rr.my); gz0 = std::min(gz0, rr.mz);
        gx1 = std::max(gx1, rr.mx + rr.sx); gy1 = std::max(gy1, rr.my + rr.sy); gz1 = std::max(gz1, rr.mz + rr.sz);
        rs.push_back(rr);
    }
    if (rs.empty()) fail("Litematic dosyasında geçerli bölge yok");
    allocate(m, gx1 - gx0, gy1 - gy0, gz1 - gz0);
    PaletteBuilder pb(m);

    for (const R& r : rs) {
        const Tag* pal = r.t->get("BlockStatePalette", nbt::TAG_LIST);
        const Tag* states = r.t->get("BlockStates", nbt::TAG_LONG_ARRAY);
        if (!pal || !states || pal->list.empty()) continue;
        std::vector<uint16_t> map(pal->list.size());
        for (size_t i = 0; i < pal->list.size(); i++) map[i] = pb.id(stateFromCompound(pal->list[i]));
        int bits = std::max(2, ceilLog2(pal->list.size()));
        uint64_t mask = (bits >= 64) ? ~0ULL : ((1ULL << bits) - 1);
        const std::vector<int64_t>& L = states->longs;
        const size_t nl = L.size();
        long long ox = r.mx - gx0, oy = r.my - gy0, oz = r.mz - gz0;
        uint64_t index = 0;
        for (long long y = 0; y < r.sy; y++)
            for (long long z = 0; z < r.sz; z++)
                for (long long x = 0; x < r.sx; x++, index++) {
                    uint64_t startBit = index * (uint64_t)bits;
                    size_t sl = (size_t)(startBit >> 6);
                    int off = (int)(startBit & 63);
                    if (sl >= nl) continue;
                    uint64_t v = (uint64_t)L[sl] >> off;
                    if (off + bits > 64 && sl + 1 < nl) v |= (uint64_t)L[sl + 1] << (64 - off);
                    v &= mask;
                    if (v < map.size() && map[v])
                        m.cells[m.idx((int)(x + ox), (int)(y + oy), (int)(z + oz))] = map[v];
                }
    }
    finalizeCount(m);
    return m;
}

// ---------------------------------------------------------------- Sponge
Model loadSponge(const Tag& rootIn) {
    const Tag* s = &rootIn;
    if (const Tag* inner = rootIn.get("Schematic", nbt::TAG_COMPOUND)) s = inner;
    Model m;
    int version = (int)s->getInt("Version", 0);
    const Tag* palette = nullptr;
    const Tag* data = nullptr;
    if (const Tag* blocks = s->get("Blocks", nbt::TAG_COMPOUND)) {
        palette = blocks->get("Palette", nbt::TAG_COMPOUND);
        data = blocks->get("Data", nbt::TAG_BYTE_ARRAY);
        if (!version) version = 3;
    } else {
        palette = s->get("Palette", nbt::TAG_COMPOUND);
        data = s->get("BlockData", nbt::TAG_BYTE_ARRAY);
        if (!version) version = 2;
    }
    m.format = "Sponge Schematic v" + std::to_string(version) + " (.schem)";
    if (const Tag* meta = s->get("Metadata", nbt::TAG_COMPOUND)) {
        m.name = meta->getStr("Name");
        m.author = meta->getStr("Author");
    }
    long long W = s->getInt("Width") & 0xFFFF, H = s->getInt("Height") & 0xFFFF, Lz = s->getInt("Length") & 0xFFFF;
    if (!palette || !data) fail("Sponge şematiğinde Palette/BlockData bulunamadı");
    allocate(m, W, H, Lz);
    PaletteBuilder pb(m);

    int maxIdx = 0;
    for (const Tag& v : palette->vals) maxIdx = std::max(maxIdx, (int)v.asInt());
    std::vector<uint16_t> map((size_t)maxIdx + 1, 0);
    for (size_t i = 0; i < palette->keys.size(); i++) {
        int v = (int)palette->vals[i].asInt();
        if (v >= 0 && v <= maxIdx) map[v] = pb.id(palette->keys[i]);
    }
    const std::vector<int8_t>& b = data->bytes;
    size_t total = (size_t)W * H * Lz;
    size_t i = 0, p = 0;
    // Sponge sırası (y*L + z)*W + x, bizim sıramızla aynı
    while (i < total && p < b.size()) {
        uint32_t value = 0;
        int shift = 0;
        uint8_t byte;
        do {
            if (p >= b.size()) break;
            byte = (uint8_t)b[p++];
            value |= (uint32_t)(byte & 0x7F) << shift;
            shift += 7;
            if (shift > 35) fail("Sponge varint verisi bozuk");
        } while (byte & 0x80);
        if (value < map.size()) m.cells[i] = map[value];
        i++;
    }
    finalizeCount(m);
    return m;
}

// ---------------------------------------------------------------- MCEdit (eski .schematic)
const char* const DYES[16] = {"white", "orange", "magenta", "light_blue", "yellow", "lime", "pink", "gray",
                              "light_gray", "cyan", "purple", "blue", "brown", "green", "red", "black"};
const char* const WOODS[6] = {"oak", "spruce", "birch", "jungle", "acacia", "dark_oak"};

std::string legacyState(int id, int data) {
    auto dye = [&](const char* suf) { return std::string(DYES[data & 15]) + suf; };
    auto wood = [&](int i, const char* suf) { return std::string(WOODS[i % 6]) + suf; };
    auto stairs = [&](const char* n) {
        static const char* f[4] = {"east", "west", "south", "north"};
        return std::string(n) + "[facing=" + f[data & 3] + ",half=" + ((data & 4) ? "top" : "bottom") + "]";
    };
    auto slab = [&](const std::string& n, bool dbl) {
        return n + "[type=" + (dbl ? "double" : ((data & 8) ? "top" : "bottom")) + "]";
    };
    static const char* stoneSlabs[8] = {"smooth_stone_slab", "sandstone_slab", "petrified_oak_slab", "cobblestone_slab",
                                        "brick_slab", "stone_brick_slab", "nether_brick_slab", "quartz_slab"};
    switch (id) {
    case 0: return "air";
    case 1: { static const char* s[7] = {"stone", "granite", "polished_granite", "diorite", "polished_diorite", "andesite", "polished_andesite"}; return s[(data & 7) < 7 ? (data & 7) : 0]; }
    case 2: return "grass_block";
    case 3: return data == 1 ? "coarse_dirt" : data == 2 ? "podzol" : "dirt";
    case 4: return "cobblestone";
    case 5: return wood(data & 7, "_planks");
    case 6: return wood(data & 7, "_sapling");
    case 7: return "bedrock";
    case 8: case 9: return "water";
    case 10: case 11: return "lava";
    case 12: return data == 1 ? "red_sand" : "sand";
    case 13: return "gravel";
    case 14: return "gold_ore";
    case 15: return "iron_ore";
    case 16: return "coal_ore";
    case 17: return wood(data & 3, "_log");
    case 18: return wood(data & 3, "_leaves");
    case 19: return "sponge";
    case 20: return "glass";
    case 21: return "lapis_ore";
    case 22: return "lapis_block";
    case 23: return "dispenser";
    case 24: return data == 1 ? "chiseled_sandstone" : data == 2 ? "cut_sandstone" : "sandstone";
    case 25: return "note_block";
    case 26: return "red_bed";
    case 27: return "powered_rail";
    case 28: return "detector_rail";
    case 29: return "sticky_piston";
    case 30: return "cobweb";
    case 31: return data == 2 ? "fern" : "short_grass";
    case 32: return "dead_bush";
    case 33: return "piston";
    case 35: return dye("_wool");
    case 37: return "dandelion";
    case 38: return "poppy";
    case 39: return "brown_mushroom";
    case 40: return "red_mushroom";
    case 41: return "gold_block";
    case 42: return "iron_block";
    case 43: return slab(stoneSlabs[data & 7], true);
    case 44: return slab(stoneSlabs[data & 7], false);
    case 45: return "bricks";
    case 46: return "tnt";
    case 47: return "bookshelf";
    case 48: return "mossy_cobblestone";
    case 49: return "obsidian";
    case 50: return "torch";
    case 51: return "fire";
    case 52: return "spawner";
    case 53: return stairs("oak_stairs");
    case 54: return "chest";
    case 55: return "redstone_wire";
    case 56: return "diamond_ore";
    case 57: return "diamond_block";
    case 58: return "crafting_table";
    case 59: return "wheat";
    case 60: return "farmland";
    case 61: case 62: return "furnace";
    case 63: return "oak_sign";
    case 64: return "oak_door";
    case 65: return "ladder";
    case 66: return "rail";
    case 67: return stairs("cobblestone_stairs");
    case 68: return "oak_wall_sign";
    case 69: return "lever";
    case 70: return "stone_pressure_plate";
    case 71: return "iron_door";
    case 72: return "oak_pressure_plate";
    case 73: case 74: return "redstone_ore";
    case 75: case 76: return "redstone_torch";
    case 77: return "stone_button";
    case 78: return "snow[layers=" + std::to_string((data & 7) + 1) + "]";
    case 79: return "ice";
    case 80: return "snow_block";
    case 81: return "cactus";
    case 82: return "clay";
    case 83: return "sugar_cane";
    case 84: return "jukebox";
    case 85: return "oak_fence";
    case 86: return "pumpkin";
    case 87: return "netherrack";
    case 88: return "soul_sand";
    case 89: return "glowstone";
    case 90: return "nether_portal";
    case 91: return "jack_o_lantern";
    case 92: return "cake";
    case 93: case 94: return "repeater";
    case 95: return dye("_stained_glass");
    case 96: return "oak_trapdoor";
    case 97: return "infested_stone";
    case 98: { static const char* s[4] = {"stone_bricks", "mossy_stone_bricks", "cracked_stone_bricks", "chiseled_stone_bricks"}; return s[data & 3]; }
    case 99: return "brown_mushroom_block";
    case 100: return "red_mushroom_block";
    case 101: return "iron_bars";
    case 102: return "glass_pane";
    case 103: return "melon";
    case 104: return "pumpkin_stem";
    case 105: return "melon_stem";
    case 106: return "vine";
    case 107: return "oak_fence_gate";
    case 108: return stairs("brick_stairs");
    case 109: return stairs("stone_brick_stairs");
    case 110: return "mycelium";
    case 111: return "lily_pad";
    case 112: return "nether_bricks";
    case 113: return "nether_brick_fence";
    case 114: return stairs("nether_brick_stairs");
    case 115: return "nether_wart";
    case 116: return "enchanting_table";
    case 117: return "brewing_stand";
    case 118: return "cauldron";
    case 119: return "end_portal";
    case 120: return "end_portal_frame";
    case 121: return "end_stone";
    case 122: return "dragon_egg";
    case 123: case 124: return "redstone_lamp";
    case 125: return slab(wood(data & 7, "_slab"), true);
    case 126: return slab(wood(data & 7, "_slab"), false);
    case 127: return "cocoa";
    case 128: return stairs("sandstone_stairs");
    case 129: return "emerald_ore";
    case 130: return "ender_chest";
    case 131: return "tripwire_hook";
    case 132: return "tripwire";
    case 133: return "emerald_block";
    case 134: return stairs("spruce_stairs");
    case 135: return stairs("birch_stairs");
    case 136: return stairs("jungle_stairs");
    case 137: return "command_block";
    case 138: return "beacon";
    case 139: return data == 1 ? "mossy_cobblestone_wall" : "cobblestone_wall";
    case 140: return "flower_pot";
    case 141: return "carrots";
    case 142: return "potatoes";
    case 143: return "oak_button";
    case 144: return "skeleton_skull";
    case 145: return "anvil";
    case 146: return "trapped_chest";
    case 147: return "light_weighted_pressure_plate";
    case 148: return "heavy_weighted_pressure_plate";
    case 149: case 150: return "comparator";
    case 151: case 178: return "daylight_detector";
    case 152: return "redstone_block";
    case 153: return "nether_quartz_ore";
    case 154: return "hopper";
    case 155: return data == 1 ? "chiseled_quartz_block" : data >= 2 ? "quartz_pillar" : "quartz_block";
    case 156: return stairs("quartz_stairs");
    case 157: return "activator_rail";
    case 158: return "dropper";
    case 159: return dye("_terracotta");
    case 160: return dye("_stained_glass_pane");
    case 161: return wood(4 + (data & 1), "_leaves");
    case 162: return wood(4 + (data & 1), "_log");
    case 163: return stairs("acacia_stairs");
    case 164: return stairs("dark_oak_stairs");
    case 165: return "slime_block";
    case 166: return "barrier";
    case 167: return "iron_trapdoor";
    case 168: return data == 1 ? "prismarine_bricks" : data == 2 ? "dark_prismarine" : "prismarine";
    case 169: return "sea_lantern";
    case 170: return "hay_block";
    case 171: return dye("_carpet");
    case 172: return "terracotta";
    case 173: return "coal_block";
    case 174: return "packed_ice";
    case 175: return "sunflower";
    case 176: return "white_banner";
    case 177: return "white_wall_banner";
    case 179: return "red_sandstone";
    case 180: return stairs("red_sandstone_stairs");
    case 181: return slab("red_sandstone_slab", true);
    case 182: return slab("red_sandstone_slab", false);
    case 183: return "spruce_fence_gate";
    case 184: return "birch_fence_gate";
    case 185: return "jungle_fence_gate";
    case 186: return "dark_oak_fence_gate";
    case 187: return "acacia_fence_gate";
    case 188: return "spruce_fence";
    case 189: return "birch_fence";
    case 190: return "jungle_fence";
    case 191: return "dark_oak_fence";
    case 192: return "acacia_fence";
    case 193: return "spruce_door";
    case 194: return "birch_door";
    case 195: return "jungle_door";
    case 196: return "acacia_door";
    case 197: return "dark_oak_door";
    case 198: return "end_rod";
    case 199: return "chorus_plant";
    case 200: return "chorus_flower";
    case 201: return "purpur_block";
    case 202: return "purpur_pillar";
    case 203: return stairs("purpur_stairs");
    case 204: return slab("purpur_slab", true);
    case 205: return slab("purpur_slab", false);
    case 206: return "end_stone_bricks";
    case 207: return "beetroots";
    case 208: return "dirt_path";
    case 209: return "end_gateway";
    case 210: return "repeating_command_block";
    case 211: return "chain_command_block";
    case 212: return "frosted_ice";
    case 213: return "magma_block";
    case 214: return "nether_wart_block";
    case 215: return "red_nether_bricks";
    case 216: return "bone_block";
    case 217: return "structure_void";
    case 218: return "observer";
    case 251: return dye("_concrete");
    case 252: return dye("_concrete_powder");
    case 255: return "structure_block";
    default:
        if (id >= 219 && id <= 234) return std::string(DYES[id - 219]) + "_shulker_box";
        if (id >= 235 && id <= 250) return std::string(DYES[id - 235]) + "_glazed_terracotta";
        return "stone";
    }
}

Model loadMCEdit(const Tag& root) {
    Model m;
    m.format = "MCEdit Schematic (eski .schematic)";
    const Tag* blocks = root.get("Blocks", nbt::TAG_BYTE_ARRAY);
    const Tag* data = root.get("Data", nbt::TAG_BYTE_ARRAY);
    const Tag* add = root.get("AddBlocks", nbt::TAG_BYTE_ARRAY);
    long long W = root.getInt("Width") & 0xFFFF, H = root.getInt("Height") & 0xFFFF, Lz = root.getInt("Length") & 0xFFFF;
    if (!blocks) fail("MCEdit şematiğinde Blocks verisi yok");
    allocate(m, W, H, Lz);
    PaletteBuilder pb(m);
    std::unordered_map<int, uint16_t> cache;
    size_t total = std::min(m.cells.size(), blocks->bytes.size());
    for (size_t i = 0; i < total; i++) {
        int id = (uint8_t)blocks->bytes[i];
        if (add) {
            size_t ai = i >> 1;
            if (ai < add->bytes.size()) {
                uint8_t a = (uint8_t)add->bytes[ai];
                id |= ((i & 1) ? (a & 0x0F) : ((a >> 4) & 0x0F)) << 8;
            }
        }
        if (!id) continue;
        int d = (data && i < data->bytes.size()) ? (data->bytes[i] & 15) : 0;
        int key = (id << 4) | d;
        auto it = cache.find(key);
        uint16_t g;
        if (it == cache.end()) { g = pb.id("minecraft:" + legacyState(id, d)); cache.emplace(key, g); }
        else g = it->second;
        m.cells[i] = g;
    }
    finalizeCount(m);
    return m;
}

// ---------------------------------------------------------------- Vanilla yapı (.nbt)
Model loadStructure(const Tag& root) {
    Model m;
    m.format = "Vanilla Yapı Bloğu (.nbt)";
    m.author = root.getStr("author");
    const Tag* size = root.get("size", nbt::TAG_LIST);
    const Tag* blocks = root.get("blocks", nbt::TAG_LIST);
    const Tag* pal = root.get("palette", nbt::TAG_LIST);
    if (!pal) {
        if (const Tag* pals = root.get("palettes", nbt::TAG_LIST))
            if (!pals->list.empty()) pal = &pals->list[0];
    }
    if (!size || size->list.size() < 3 || !blocks || !pal) fail("Yapı dosyasında size/blocks/palette eksik");
    allocate(m, size->list[0].asInt(), size->list[1].asInt(), size->list[2].asInt());
    PaletteBuilder pb(m);
    std::vector<uint16_t> map(pal->list.size());
    for (size_t i = 0; i < pal->list.size(); i++) map[i] = pb.id(stateFromCompound(pal->list[i]));
    for (const Tag& b : blocks->list) {
        const Tag* pos = b.get("pos", nbt::TAG_LIST);
        if (!pos || pos->list.size() < 3) continue;
        long long x = pos->list[0].asInt(), y = pos->list[1].asInt(), z = pos->list[2].asInt();
        long long st = b.getInt("state", -1);
        if (x < 0 || y < 0 || z < 0 || x >= m.sx || y >= m.sy || z >= m.sz) continue;
        if (st < 0 || (size_t)st >= map.size()) continue;
        m.cells[m.idx((int)x, (int)y, (int)z)] = map[(size_t)st];
    }
    finalizeCount(m);
    return m;
}

// ---------------------------------------------------------------- Axiom blueprint (.bp)
uint32_t be32(const std::vector<uint8_t>& d, size_t p) {
    if (p + 4 > d.size()) fail("Axiom blueprint dosyası kısa/bozuk");
    return ((uint32_t)d[p] << 24) | ((uint32_t)d[p + 1] << 16) | ((uint32_t)d[p + 2] << 8) | d[p + 3];
}

long long gcdLL(long long a, long long b) { a = llabs(a); b = llabs(b); while (b) { long long t = a % b; a = b; b = t; } return a; }

Model loadAxiom(const std::vector<uint8_t>& file) {
    Model m;
    m.format = "Axiom Blueprint (.bp)";
    size_t p = 4;
    uint32_t headerLen = be32(file, p); p += 4;
    if (p + headerLen > file.size()) fail("Axiom başlığı bozuk");
    try {
        nbt::Reader hr(file.data() + p, headerLen);
        Tag header = hr.readRoot();
        m.name = header.getStr("Name");
        m.author = header.getStr("Author");
    } catch (...) { /* başlık okunamasa da devam */ }
    p += headerLen;
    uint32_t thumbLen = be32(file, p); p += 4;
    p += thumbLen;
    uint32_t blockLen = be32(file, p); p += 4;
    if (p + blockLen > file.size()) fail("Axiom blok verisi bozuk");
    std::vector<uint8_t> raw = decompressAuto(file.data() + p, blockLen);
    nbt::Reader br(raw.data(), raw.size());
    Tag root = br.readRoot();
    const Tag* regions = root.get("BlockRegion", nbt::TAG_LIST);
    if (!regions || regions->list.empty()) fail("Blueprint içinde blok bölgesi (BlockRegion) yok");

    // Koordinatlar bölüm (16'lık) koordinatı; eski/alternatif sürümlerde blok koordinatı olabilir.
    long long gx = 0, gy = 0, gz = 0;
    bool first = true;
    long long x0 = 0, y0 = 0, z0 = 0;
    for (const Tag& r : regions->list) {
        long long X = r.getInt("X"), Y = r.getInt("Y"), Z = r.getInt("Z");
        if (first) { x0 = X; y0 = Y; z0 = Z; first = false; }
        gx = gcdLL(gx, X - x0); gy = gcdLL(gy, Y - y0); gz = gcdLL(gz, Z - z0);
    }
    long long g = gcdLL(gcdLL(gx, gy), gz);
    long long scale = (g != 0 && g % 16 == 0) ? 1 : 16;

    long long minX = LLONG_MAX, minY = LLONG_MAX, minZ = LLONG_MAX, maxX = LLONG_MIN, maxY = LLONG_MIN, maxZ = LLONG_MIN;
    for (const Tag& r : regions->list) {
        long long X = r.getInt("X") * scale, Y = r.getInt("Y") * scale, Z = r.getInt("Z") * scale;
        minX = std::min(minX, X); minY = std::min(minY, Y); minZ = std::min(minZ, Z);
        maxX = std::max(maxX, X + 16); maxY = std::max(maxY, Y + 16); maxZ = std::max(maxZ, Z + 16);
    }
    allocate(m, maxX - minX, maxY - minY, maxZ - minZ);
    PaletteBuilder pb(m);

    for (const Tag& r : regions->list) {
        long long ox = r.getInt("X") * scale - minX, oy = r.getInt("Y") * scale - minY, oz = r.getInt("Z") * scale - minZ;
        const Tag* bs = r.get("BlockStates", nbt::TAG_COMPOUND);
        if (!bs) continue;
        const Tag* pal = bs->get("palette", nbt::TAG_LIST);
        if (!pal || pal->list.empty()) continue;
        std::vector<uint16_t> map(pal->list.size());
        for (size_t i = 0; i < pal->list.size(); i++) {
            const Tag& e = pal->list[i];
            map[i] = pb.id(e.type == nbt::TAG_STRING ? e.str : stateFromCompound(e));
        }
        const Tag* dataT = bs->get("data", nbt::TAG_LONG_ARRAY);
        auto put = [&](int i, uint16_t v) {
            if (!v) return;
            int x = i & 15, z = (i >> 4) & 15, y = i >> 8;
            m.cells[m.idx((int)(ox + x), (int)(oy + y), (int)(oz + z))] = v;
        };
        if (!dataT || dataT->longs.empty() || pal->list.size() == 1) {
            if (map[0]) for (int i = 0; i < 4096; i++) put(i, map[0]);
            continue;
        }
        const std::vector<int64_t>& L = dataT->longs;
        // PalettedContainer paketlemesi: değerler long sınırını aşmaz.
        int vpl = (int)((4096 + L.size() - 1) / L.size());
        int bits = 64 / std::max(1, vpl);
        if (bits < 1) bits = 1;
        int needBits = std::max(4, ceilLog2(pal->list.size()));
        if (bits < ceilLog2(pal->list.size())) bits = needBits;
        vpl = 64 / bits;
        uint64_t mask = (bits >= 64) ? ~0ULL : ((1ULL << bits) - 1);
        for (int i = 0; i < 4096; i++) {
            size_t li = (size_t)(i / vpl);
            if (li >= L.size()) break;
            uint64_t v = ((uint64_t)L[li] >> ((i % vpl) * bits)) & mask;
            if (v < map.size()) put(i, map[v]);
        }
    }
    cropToContent(m);
    finalizeCount(m);
    return m;
}

std::string lowerExt(const std::wstring& path) {
    size_t dot = path.find_last_of(L'.');
    size_t slash = path.find_last_of(L"\\/");
    if (dot == std::wstring::npos || (slash != std::wstring::npos && dot < slash)) return "";
    std::string e;
    for (size_t i = dot + 1; i < path.size(); i++) e += (char)towlower(path[i]);
    return e;
}

} // namespace

Model loadModelFile(const std::wstring& path) {
    std::vector<uint8_t> file = readFile(path);
    if (file.size() < 4) fail("Dosya boş veya çok küçük");

    if (be32(file, 0) == 0x0AE5BB36u) return loadAxiom(file);
    std::string ext = lowerExt(path);
    if (ext == "bp") fail("Geçersiz Axiom blueprint (sihirli bayt eşleşmedi)");

    std::vector<uint8_t> raw = decompressAuto(file.data(), file.size());
    nbt::Reader r(raw.data(), raw.size());
    Tag root = r.readRoot();

    if (root.get("Regions", nbt::TAG_COMPOUND)) return loadLitematic(root);
    const Tag* s = root.get("Schematic", nbt::TAG_COMPOUND);
    const Tag& sr = s ? *s : root;
    if (sr.get("BlockData", nbt::TAG_BYTE_ARRAY) || sr.get("Blocks", nbt::TAG_COMPOUND) ||
        sr.get("Palette", nbt::TAG_COMPOUND))
        return loadSponge(root);
    if (root.get("Blocks", nbt::TAG_BYTE_ARRAY)) return loadMCEdit(root);
    if (root.get("blocks", nbt::TAG_LIST) && root.get("size", nbt::TAG_LIST)) return loadStructure(root);
    fail("Dosya formatı tanınamadı. Desteklenenler: .schem, .schematic, .litematic, .bp (Axiom), .nbt");
}
