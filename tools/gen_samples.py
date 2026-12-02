# Test için aynı küçük evi her formatta üretir: .litematic, .schem (v2, v3), .bp (Axiom), .nbt, .schematic (MCEdit)
import gzip, io, math, os, struct, sys, zlib

out_dir = sys.argv[1] if len(sys.argv) > 1 else "samples"
os.makedirs(out_dir, exist_ok=True)

# ---------------- NBT yazıcı
class L(list):  # liste etiketi (tür ipucu ile)
    def __init__(self, t, items): super().__init__(items); self.t = t
class LA(list): pass   # long array
class IA(list): pass   # int array
class BA(bytes): pass  # byte array
class Sh(int): pass
class By(int): pass
class Lg(int): pass

def tag_type(v):
    if isinstance(v, By): return 1
    if isinstance(v, Sh): return 2
    if isinstance(v, Lg): return 4
    if isinstance(v, bool): return 1
    if isinstance(v, int): return 3
    if isinstance(v, float): return 6
    if isinstance(v, BA): return 7
    if isinstance(v, str): return 8
    if isinstance(v, L): return 9
    if isinstance(v, dict): return 10
    if isinstance(v, IA): return 11
    if isinstance(v, LA): return 12
    raise TypeError(type(v))

def wstr(s):
    b = s.encode('utf-8'); return struct.pack('>H', len(b)) + b

def payload(v):
    t = tag_type(v)
    if t == 1: return struct.pack('>b', int(v))
    if t == 2: return struct.pack('>h', v)
    if t == 3: return struct.pack('>i', v)
    if t == 4: return struct.pack('>q', v)
    if t == 6: return struct.pack('>d', v)
    if t == 7: return struct.pack('>i', len(v)) + bytes(v)
    if t == 8: return wstr(v)
    if t == 9:
        return struct.pack('>bi', v.t if v else (v.t or 0), len(v)) + b''.join(payload(x) for x in v)
    if t == 10:
        o = b''
        for k, x in v.items(): o += struct.pack('>b', tag_type(x)) + wstr(k) + payload(x)
        return o + b'\x00'
    if t == 11: return struct.pack('>i', len(v)) + b''.join(struct.pack('>i', x) for x in v)
    if t == 12: return struct.pack('>i', len(v)) + b''.join(struct.pack('>q', x) for x in v)

def nbt(root, name=''):
    return b'\x0a' + wstr(name) + payload(root)

def s64(u):
    u &= (1 << 64) - 1
    return u - (1 << 64) if u >= (1 << 63) else u

# ---------------- Ev
W, H, D = 12, 9, 10
blocks = {}
def put(x, y, z, s): blocks[(x, y, z)] = s
for x in range(W):
    for z in range(D):
        put(x, 0, z, "minecraft:stone_bricks")
for y in range(1, 5):
    for x in range(1, W - 1):
        for z in (1, D - 2):
            put(x, y, z, "minecraft:oak_planks")
    for z in range(1, D - 1):
        for x in (1, W - 2):
            put(x, y, z, "minecraft:oak_planks")
for x in (1, W - 2):
    for z in (1, D - 2):
        for y in range(1, 5): put(x, y, z, "minecraft:oak_log[axis=y]")
for x in (4, 7):
    put(x, 2, 1, "minecraft:glass_pane[east=true,west=true,north=false,south=false]")
    put(x, 3, 1, "minecraft:light_blue_stained_glass")
put(5, 1, 1, "minecraft:oak_door[facing=north,half=lower,hinge=left,open=false]")
put(5, 2, 1, "minecraft:oak_door[facing=north,half=upper,hinge=left,open=false]")
# Çatı merdivenleri
for i in range(4):
    y = 5 + i
    for x in range(i, W - i):
        put(x, y, i, "minecraft:spruce_stairs[facing=south,half=bottom,shape=straight]")
        put(x, y, D - 1 - i, "minecraft:spruce_stairs[facing=north,half=bottom,shape=straight]")
    for z in range(i + 1, D - 1 - i):
        put(i, y, z, "minecraft:spruce_stairs[facing=east,half=bottom,shape=straight]")
        put(W - 1 - i, y, z, "minecraft:spruce_stairs[facing=west,half=bottom,shape=straight]")
    for x in range(i + 1, W - 1 - i):
        for z in range(i + 1, D - 1 - i):
            if i == 3: put(x, y, z, "minecraft:spruce_slab[type=bottom]")
put(6, 1, 5, "minecraft:red_bed[facing=north,part=foot]")
put(3, 1, 3, "minecraft:crafting_table")
put(3, 2, 3, "minecraft:torch")
put(8, 1, 7, "minecraft:chest[facing=north]")
put(0, 1, 0, "minecraft:oak_fence[east=true,south=true]")
put(1, 1, 0, "minecraft:oak_fence[west=true]")
put(0, 1, 1, "minecraft:poppy")
put(10, 1, 0, "minecraft:water")
put(11, 1, 0, "minecraft:grass_block[snowy=false]")
put(11, 2, 0, "minecraft:short_grass")

palette = ["minecraft:air"] + sorted(set(blocks.values()))
pidx = {s: i for i, s in enumerate(palette)}
EXPECTED = len(blocks)

def parse_state(s):
    if '[' in s:
        n, p = s[:-1].split('[', 1)
        props = dict(kv.split('=') for kv in p.split(','))
    else:
        n, props = s, {}
    d = {"Name": n}
    if props: d["Properties"] = props
    return d

def ceil_log2(n):
    b = 0
    while (1 << b) < n: b += 1
    return b

# ---------------- Litematic (bölge negatif boyutlu - test için)
def litematic():
    bits = max(2, ceil_log2(len(palette)))
    total = W * H * D
    longs = [0] * ((total * bits + 63) // 64)
    i = 0
    for y in range(H):
        for z in range(D):
            for x in range(W):
                v = pidx.get(blocks.get((x, y, z), "minecraft:air"))
                bit = i * bits
                li, off = bit >> 6, bit & 63
                longs[li] |= (v << off) & ((1 << 64) - 1)
                if off + bits > 64:
                    longs[li + 1] |= v >> (64 - off)
                i += 1
    # Konum köşesi + negatif boyut: min = pos + size + 1
    region = {
        "Position": {"x": W - 1, "y": 0, "z": D - 1},
        "Size": {"x": -W, "y": H, "z": -D},
        "BlockStatePalette": L(10, [parse_state(s) for s in palette]),
        "BlockStates": LA([s64(v) for v in longs]),
        "TileEntities": L(10, []), "Entities": L(10, []),
    }
    # Not: negatif boyutta veri yine de min köşeden itibaren saklanır
    root = {
        "MinecraftDataVersion": 3953, "Version": 6,
        "Metadata": {"Name": "Test Evi", "Author": "Yukasu", "EnclosingSize": {"x": W, "y": H, "z": D},
                     "RegionCount": 1, "TotalBlocks": EXPECTED, "TotalVolume": W * H * D},
        "Regions": {"Ev": region},
    }
    open(os.path.join(out_dir, "test_ev.litematic"), "wb").write(gzip.compress(nbt(root)))

def varints(vals):
    o = bytearray()
    for v in vals:
        while True:
            b = v & 0x7F; v >>= 7
            if v: o.append(b | 0x80)
            else: o.append(b); break
    return BA(bytes(o))

def sponge_data():
    vals = []
    for y in range(H):
        for z in range(D):
            for x in range(W):
                vals.append(pidx[blocks.get((x, y, z), "minecraft:air")])
    return varints(vals)

def sponge_v2():
    root = {"Version": 2, "DataVersion": 3953, "Width": Sh(W), "Height": Sh(H), "Length": Sh(D),
            "PaletteMax": len(palette), "Palette": {s: i for i, s in enumerate(palette)},
            "BlockData": sponge_data(), "Metadata": {"Name": "Test Evi v2"}}
    open(os.path.join(out_dir, "test_ev_v2.schem"), "wb").write(gzip.compress(nbt(root, "Schematic")))

def sponge_v3():
    root = {"Schematic": {"Version": 3, "DataVersion": 3953, "Width": Sh(W), "Height": Sh(H), "Length": Sh(D),
                          "Blocks": {"Palette": {s: i for i, s in enumerate(palette)}, "Data": sponge_data(),
                                     "BlockEntities": L(10, [])}}}
    open(os.path.join(out_dir, "test_ev_v3.schem"), "wb").write(gzip.compress(nbt(root)))

def structure():
    bl = []
    for (x, y, z), s in blocks.items():
        bl.append({"pos": L(3, [x, y, z]), "state": pidx[s] - 1})
    root = {"DataVersion": 3953, "size": L(3, [W, H, D]), "palette": L(10, [parse_state(s) for s in palette[1:]]),
            "blocks": L(10, bl), "entities": L(10, [])}
    open(os.path.join(out_dir, "test_ev.nbt"), "wb").write(gzip.compress(nbt(root)))

def axiom():
    # Yapıyı (3,1,-2) blok ofsetiyle bölümlere yerleştir (bölüm sınırlarını test eder)
    OX, OY, OZ = 13, 1, -5
    sections = {}
    for (x, y, z), s in blocks.items():
        wx, wy, wz = x + OX, y + OY, z + OZ
        key = (wx >> 4, wy >> 4, wz >> 4)
        sections.setdefault(key, {})[(wx & 15, wy & 15, wz & 15)] = s
    regions = []
    for (sx, sy, sz), cells in sections.items():
        pal = ["minecraft:air"] + sorted(set(cells.values()))
        pi = {s: i for i, s in enumerate(pal)}
        bits = max(4, ceil_log2(len(pal)))
        vpl = 64 // bits
        longs = [0] * ((4096 + vpl - 1) // vpl)
        for (x, y, z), s in cells.items():
            i = y * 256 + z * 16 + x
            longs[i // vpl] |= pi[s] << ((i % vpl) * bits)
        regions.append({"X": sx, "Y": sy, "Z": sz,
                        "BlockStates": {"palette": L(10, [parse_state(s) for s in pal]),
                                        "data": LA([s64(v) for v in longs])}})
    block_nbt = gzip.compress(nbt({"BlockRegion": L(10, regions), "BlockEntities": L(10, []), "DataVersion": 3953}))
    header = nbt({"Name": "Axiom Test Evi", "Author": "Yukasu", "Tags": L(8, []), "BlockCount": EXPECTED,
                  "Version": 1, "ContainsAir": By(0), "ThumbnailYaw": 135.0, "ThumbnailPitch": 30.0})
    thumb = b""
    data = struct.pack('>I', 0x0AE5BB36) + struct.pack('>I', len(header)) + header + \
        struct.pack('>I', len(thumb)) + thumb + struct.pack('>I', len(block_nbt)) + block_nbt
    open(os.path.join(out_dir, "test_ev.bp"), "wb").write(data)

def mcedit():
    ids = {"minecraft:stone_bricks": (98, 0), "minecraft:oak_planks": (5, 0), "minecraft:oak_log[axis=y]": (17, 0),
           "minecraft:light_blue_stained_glass": (95, 3)}
    b = bytearray(W * H * D); d = bytearray(W * H * D)
    n = 0
    for (x, y, z), s in blocks.items():
        if s in ids:
            i = (y * D + z) * W + x
            b[i], d[i] = ids[s]; n += 1
    root = {"Width": Sh(W), "Height": Sh(H), "Length": Sh(D), "Materials": "Alpha",
            "Blocks": BA(bytes(b)), "Data": BA(bytes(d)), "Entities": L(10, []), "TileEntities": L(10, [])}
    open(os.path.join(out_dir, "test_ev_eski.schematic"), "wb").write(gzip.compress(nbt(root, "Schematic")))
    return n

# ---------------- Büyük performans testi (Sponge, 256x128x256 arazi + kuleler)
def big():
    BW, BH, BD = 256, 96, 256
    pal = ["minecraft:air", "minecraft:stone", "minecraft:dirt", "minecraft:grass_block", "minecraft:water",
           "minecraft:oak_log[axis=y]", "minecraft:oak_leaves[persistent=true]", "minecraft:sand",
           "minecraft:white_concrete", "minecraft:glass"]
    vals = bytearray()
    import random
    random.seed(1)
    hm = [[int(30 + 10 * math.sin(x / 17.0) * math.cos(z / 23.0) + 6 * math.sin((x + z) / 9.0)) for x in range(BW)] for z in range(BD)]
    o = bytearray()
    for y in range(BH):
        for z in range(BD):
            row = hm[z]
            for x in range(BW):
                h = row[x]
                if y < h - 3: v = 1
                elif y < h: v = 2
                elif y == h: v = 3 if h > 28 else 7
                elif y <= 28: v = 4
                else: v = 0
                if v == 0 and (x // 32) % 2 == 0 and (z // 32) % 2 == 0 and 8 < x % 32 < 24 and 8 < z % 32 < 24 and y < 80:
                    edge = x % 32 in (9, 23) or z % 32 in (9, 23)
                    if edge: v = 9 if (y % 4 == 2 and not (x % 32 in (9, 23) and z % 32 in (9, 23))) else 8
                o.append(v)
    root = {"Version": 2, "DataVersion": 3953, "Width": Sh(BW), "Height": Sh(BH), "Length": Sh(BD),
            "PaletteMax": len(pal), "Palette": {s: i for i, s in enumerate(pal)}, "BlockData": BA(bytes(o))}
    open(os.path.join(out_dir, "buyuk_arazi.schem"), "wb").write(gzip.compress(nbt(root, "Schematic"), 6))

litematic(); sponge_v2(); sponge_v3(); structure(); axiom()
n_mcedit = mcedit()
big()
print("EXPECTED", EXPECTED, "PALETTE", len(palette) - 1, "MCEDIT", n_mcedit)
