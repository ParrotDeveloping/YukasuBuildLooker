# Çok çeşitli blok içeren vitrin şematiği (Sponge v2) - doku/model testleri için
import gzip, os, struct, sys
sys.path.insert(0, os.path.dirname(__file__))

out = sys.argv[1] if len(sys.argv) > 1 else "samples/vitrin.schem"
blocks = {}
def put(x, y, z, s): blocks[(x, y, z)] = "minecraft:" + s

W, H, D = 16, 6, 12
for x in range(W):
    for z in range(D):
        put(x, 0, z, "grass_block[snowy=false]" if (x + z) % 5 else "dirt_path")
row = [
    "oak_log[axis=y]", "oak_log[axis=x]", "oak_log[axis=z]", "birch_log[axis=y]", "stripped_spruce_log[axis=y]",
    "observer[facing=up,powered=false]", "observer[facing=south,powered=false]", "piston[extended=false,facing=up]",
    "piston[extended=false,facing=east]", "furnace[facing=south,lit=false]", "crafting_table", "bookshelf",
    "tnt[unstable=false]", "pumpkin", "jack_o_lantern[facing=south]", "dispenser[facing=south,triggered=false]",
]
for i, s in enumerate(row): put(i, 1, 0, s)
# Merdiven köşeleri ve basamaklar
put(0, 1, 2, "oak_stairs[facing=north,half=bottom,shape=straight,waterlogged=false]")
put(1, 1, 2, "oak_stairs[facing=north,half=bottom,shape=outer_right,waterlogged=false]")
put(0, 1, 3, "oak_stairs[facing=west,half=bottom,shape=straight,waterlogged=false]")
put(2, 1, 2, "stone_brick_stairs[facing=south,half=top,shape=straight,waterlogged=false]")
put(3, 1, 2, "smooth_stone_slab[type=bottom,waterlogged=false]")
put(4, 1, 2, "smooth_stone_slab[type=top,waterlogged=false]")
put(5, 1, 2, "quartz_slab[type=double,waterlogged=false]")
# Çit, duvar, cam panel bağlantıları
for x in range(6, 10): put(x, 1, 2, "oak_fence[east=%s,west=%s,north=false,south=false,waterlogged=false]" % (str(x < 9).lower(), str(x > 6).lower()))
for x in range(10, 14): put(x, 1, 2, "cobblestone_wall[east=%s,west=%s,north=none,south=none,up=true,waterlogged=false]" % ("low" if x < 13 else "none", "low" if x > 10 else "none"))
for x in range(6, 10): put(x, 2, 4, "glass_pane[east=%s,west=%s,north=false,south=false,waterlogged=false]" % (str(x < 9).lower(), str(x > 6).lower()))
for x in range(6, 10): put(x, 1, 4, "red_stained_glass")
put(10, 1, 4, "glass"); put(11, 1, 4, "glass"); put(10, 2, 4, "glass")
put(12, 1, 4, "ice"); put(13, 1, 4, "slime_block")
# Bitkiler ve küçük bloklar
plants = ["poppy", "dandelion", "short_grass", "fern", "oak_sapling[stage=0]", "wheat[age=7]", "sugar_cane[age=0]",
          "red_mushroom", "torch", "lantern[hanging=false,waterlogged=false]", "white_carpet", "redstone_wire[east=side,west=side,north=none,south=none,power=15]",
          "rail[shape=north_south,waterlogged=false]", "flower_pot", "potted_cactus", "cobweb"]
for i, s in enumerate(plants): put(i, 1, 6, s)
# Kapı, tuzak kapı, merdiven, sandık, yatak
put(0, 1, 8, "oak_door[facing=south,half=lower,hinge=left,open=false,powered=false]")
put(0, 2, 8, "oak_door[facing=south,half=upper,hinge=left,open=false,powered=false]")
put(1, 1, 8, "spruce_trapdoor[facing=south,half=bottom,open=false,powered=false,waterlogged=false]")
put(2, 1, 8, "iron_trapdoor[facing=south,half=top,open=true,powered=false,waterlogged=false]")
put(3, 1, 8, "chest[facing=south,type=single,waterlogged=false]")
put(4, 1, 8, "red_bed[facing=south,occupied=false,part=foot]")
put(5, 1, 8, "anvil[facing=south]"); put(6, 1, 8, "hopper[enabled=true,facing=down]")
put(7, 1, 8, "enchanting_table"); put(8, 1, 8, "cauldron"); put(9, 1, 8, "brewing_stand[has_bottle_0=false,has_bottle_1=false,has_bottle_2=false]")
put(10, 1, 8, "oak_leaves[distance=1,persistent=true,waterlogged=false]"); put(11, 1, 8, "cherry_leaves[distance=1,persistent=true,waterlogged=false]")
put(10, 2, 8, "birch_leaves[distance=1,persistent=true,waterlogged=false]")
put(12, 1, 8, "white_wool"); put(13, 1, 8, "orange_concrete"); put(14, 1, 8, "cyan_terracotta"); put(15, 1, 8, "blue_glazed_terracotta[facing=north]")
# Su ve lav havuzu
for x in range(0, 4):
    for z in range(10, 12):
        put(x, 0, z, "water[level=0]")
for x in range(5, 7):
    for z in range(10, 12):
        put(x, 0, z, "lava[level=0]")
put(8, 1, 10, "diamond_block"); put(9, 1, 10, "gold_block"); put(10, 1, 10, "emerald_block"); put(11, 1, 10, "iron_ore")
put(12, 1, 10, "deepslate_diamond_ore"); put(13, 1, 10, "copper_block"); put(14, 1, 10, "oxidized_cut_copper"); put(15, 1, 10, "amethyst_block")
put(8, 2, 10, "end_rod[facing=up]"); put(9, 2, 10, "chain[axis=y,waterlogged=false]"); put(10, 2, 10, "lever[face=floor,facing=north,powered=false]")
put(11, 2, 10, "stone_button[face=floor,facing=north,powered=false]"); put(12, 2, 10, "oak_sign[rotation=0,waterlogged=false]")
put(13, 2, 10, "skeleton_skull[rotation=0]"); put(14, 2, 10, "bell[attachment=floor,facing=north,powered=false]"); put(15, 2, 10, "campfire[facing=north,lit=true,signal_fire=false,waterlogged=false]")

palette = ["minecraft:air"] + sorted(set(blocks.values()))
idx = {s: i for i, s in enumerate(palette)}
vals = bytearray()
def varint(v):
    o = bytearray()
    while True:
        b = v & 0x7F; v >>= 7
        if v: o.append(b | 0x80)
        else: o.append(b); return o
for y in range(H):
    for z in range(D):
        for x in range(W):
            vals += varint(idx[blocks.get((x, y, z), "minecraft:air")])

def wstr(s): b = s.encode(); return struct.pack('>H', len(b)) + b
body = b''
body += b'\x03' + wstr("Version") + struct.pack('>i', 2)
body += b'\x03' + wstr("DataVersion") + struct.pack('>i', 4000)
body += b'\x02' + wstr("Width") + struct.pack('>h', W)
body += b'\x02' + wstr("Height") + struct.pack('>h', H)
body += b'\x02' + wstr("Length") + struct.pack('>h', D)
pal = b''.join(b'\x03' + wstr(s) + struct.pack('>i', i) for i, s in enumerate(palette)) + b'\x00'
body += b'\x0a' + wstr("Palette") + pal
body += b'\x07' + wstr("BlockData") + struct.pack('>i', len(vals)) + bytes(vals)
data = b'\x0a' + wstr("Schematic") + body + b'\x00'
open(out, "wb").write(gzip.compress(data))
print("ok", len(palette) - 1, "türler")
