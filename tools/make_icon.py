# İzometrik çimen bloğu ikonu üretir (Pillow gerekmez)
import struct, sys

def render(n):
    px = [[(0, 0, 0, 0)] * n for _ in range(n)]
    cx = n / 2.0
    s = n * 0.46          # küp yarı genişliği
    h = s * 0.58          # izometrik yükseklik oranı
    top_y = n * 0.06
    # Üç yüz için köşeler
    T = (cx, top_y); R = (cx + s, top_y + h); B = (cx, top_y + 2 * h); L = (cx - s, top_y + h)
    depth = s * 1.15
    def inside(p, poly):
        x, y = p; c = False; j = len(poly) - 1
        for i in range(len(poly)):
            xi, yi = poly[i]; xj, yj = poly[j]
            if ((yi > y) != (yj > y)) and (x < (xj - xi) * (y - yi) / (yj - yi + 1e-9) + xi):
                c = not c
            j = i
        return c
    top = [T, R, B, L]
    left = [L, B, (B[0], B[1] + depth), (L[0], L[1] + depth)]
    right = [B, R, (R[0], R[1] + depth), (B[0], B[1] + depth)]
    ss = 4
    for y in range(n):
        for x in range(n):
            acc = [0, 0, 0, 0]
            for sy in range(ss):
                for sx in range(ss):
                    p = (x + (sx + 0.5) / ss, y + (sy + 0.5) / ss)
                    col = None
                    if inside(p, top):
                        col = (122, 190, 77)
                    elif inside(p, left):
                        # üst kısmı çimen kenarı
                        col = (95, 150, 60) if p[1] < L[1] + (p[0] - L[0]) * (h / s) + depth * 0.22 else (134, 96, 67)
                        col = tuple(int(c * 0.85) for c in col)
                    elif inside(p, right):
                        col = (95, 150, 60) if p[1] < B[1] - (p[0] - B[0]) * (h / s) + depth * 0.22 else (134, 96, 67)
                        col = tuple(int(c * 0.65) for c in col)
                    if col:
                        acc[0] += col[0]; acc[1] += col[1]; acc[2] += col[2]; acc[3] += 255
            k = ss * ss
            a = acc[3] // k
            if a:
                cnt = acc[3] // 255
                px[y][x] = (acc[0] // cnt, acc[1] // cnt, acc[2] // cnt, a)
    return px

def dib(n):
    px = render(n)
    hdr = struct.pack('<IiiHHIIiiII', 40, n, n * 2, 1, 32, 0, 0, 0, 0, 0, 0)
    data = bytearray()
    for y in range(n - 1, -1, -1):
        for x in range(n):
            r, g, b, a = px[y][x]
            data += bytes((b, g, r, a))
    mask_row = ((n + 31) // 32) * 4
    data += bytes(mask_row * n)
    return hdr + bytes(data)

sizes = [16, 24, 32, 48, 64, 128, 256]
imgs = [dib(n) for n in sizes]
out = bytearray(struct.pack('<HHH', 0, 1, len(sizes)))
off = 6 + 16 * len(sizes)
for n, d in zip(sizes, imgs):
    out += struct.pack('<BBBBHHII', n % 256, n % 256, 0, 0, 1, 32, len(d), off)
    off += len(d)
for d in imgs:
    out += d
open(sys.argv[1], 'wb').write(out)
