"""mkdisc.py APPLOADER.bin PROGRAM.dol OUT.iso [REGION [NUMBER]]: builds a GameCube disc image.

The image holds pseudo-random data, zeros, padding from the generator real discs use, and ADPCM
streams at 16 MiB, so every path of a compressed image reader gets used."""
import random, struct, sys
app, dol, out = (open(p, "rb").read() for p in sys.argv[1:3]) if False else (open(sys.argv[1], "rb").read(), open(sys.argv[2], "rb").read(), sys.argv[3])
region = sys.argv[4] if len(sys.argv) > 4 else "E"
number = int(sys.argv[5]) if len(sys.argv) > 5 else 0
SIZE = 0x1800000
rng = random.Random(7 + number)
img = bytearray(SIZE)

def junk(seed, skip, n):
    w = list(seed)
    for i in range(17, 521): w.append(((w[i-17] << 23) ^ (w[i-16] >> 9) ^ w[i-1]) & 0xFFFFFFFF)
    w = [(x & 0xFF00FFFF) | ((x >> 2) & 0xFF0000) for x in w]
    def fwd():
        for i in range(32): w[i] ^= w[i + 489]
        for i in range(32, 521): w[i] ^= w[i - 32]
    for _ in range(4): fwd()
    r = b""
    while len(r) < skip + n:
        r += struct.pack(">521I", *w); fwd()
    return r[skip:skip + n]

words = [rng.randbytes(rng.randrange(3, 24)) for _ in range(500)]
at = 0x100000
while at < SIZE:
    kind = rng.randrange(5); n = rng.randrange(1, 9) * 0x8000 + rng.choice([0, 0x120, 0x4444])
    if kind == 0: d = rng.randbytes(n)
    elif kind == 1: d = bytes(n)
    elif kind in (2, 3): d = b"".join(rng.choice(words) for _ in range(n // 8))[:n]
    else:
        d = b""; p = at
        while len(d) < n:
            m = min(0x8000 - p % 0x8000, n - len(d))
            d += junk([rng.getrandbits(32) for _ in range(17)], p % 0x8000, m); p += m
    img[at:at + len(d)] = d; at += len(d)
del img[SIZE:]
for base, blocks in ((0x1000000, 0x1000), (0x1040000, 0x800)):
    for b in range(blocks):
        h = bytes([rng.randrange(4) << 4 | rng.randrange(2, 11), rng.randrange(4) << 4 | rng.randrange(2, 11)])
        img[base + b * 32:base + b * 32 + 32] = h + h + rng.randbytes(28)
img[0:6] = b"DBL" + region.encode() + b"00"
struct.pack_into(">I", img, 0x1C, 0xC2339F3D)
img[6] = number
img[8] = 1
img[0x20:0x2E] = b"disc drive test"[:14]
fst = struct.pack(">III", 0x01000000, 0, 2) + struct.pack(">III", 0, 0x100000, 0x20000) + b"data.bin\0"
dol_at, fst_at = 0x20000, 0x1E000
struct.pack_into(">IIIII", img, 0x420, dol_at, fst_at, len(fst), len(fst), 0)
struct.pack_into(">I", img, 0x458, {"E": 1, "J": 0, "P": 2}[region])
img[fst_at:fst_at + len(fst)] = fst
img[dol_at:dol_at + len(dol)] = dol
app += bytes(-len(app) % 32)
img[0x2440:0x2460] = b"2026/12/26".ljust(16, b"\0") + struct.pack(">IIII", 0x81200000, len(app), 0, 0)
img[0x2460:0x2460 + len(app)] = app
open(out, "wb").write(img)
