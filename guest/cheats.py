"""cheats.py: prints cheattest.ini, with every kind of code that the test uses."""
import os, re
# Encrypts Action Replay codes: the inverse of core/src/pe_ar.blood, with its tables.
tables = [int(v, 16) for v in re.findall(r"0x[0-9A-F]{8}\b", open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../core/src/pe_ar.blood")).read())]
KEYS, BOXES = tables[:32], tables[32:544]
M = 0xFFFFFFFF
def rotl(v, n): return (v << n | v >> 32 - n) & M
def bswap(v): return int.from_bytes(v.to_bytes(4, "big"), "little")
def swap(a, b, mask): t = (a ^ b) & mask; return a ^ t, b ^ t
def half(v, k):
    a, b, out = rotl(v, 28) ^ KEYS[k], v ^ KEYS[k + 1], 0
    for n in range(4): out ^= BOXES[n * 128 + (a >> 24 - n * 8 & 63)] ^ BOXES[n * 128 + 64 + (b >> 24 - n * 8 & 63)]
    return out
def encrypt(x, y):
    b, a = bswap(x), rotl(bswap(y), 4)
    for mask, turn in (0xF0F0F0F0, 12), (0xFFFF0000, 14), (0x33333333, 26), (0x00FF00FF, 9):
        a, b = swap(a, b, mask); a = rotl(a, turn)
    a, b = swap(a, b, 0xAAAAAAAA); b = rotl(b, 1)
    for i in range(7, -1, -1): b ^= half(a, i * 4 + 2); a ^= half(b, i * 4)
    a = rotl(a, 31)
    a, b = swap(a, b, 0xAAAAAAAA)
    for mask, turn in (0x00FF00FF, 23), (0x33333333, 6), (0xFFFF0000, 18), (0xF0F0F0F0, 20):
        b = rotl(b, turn); a, b = swap(a, b, mask)
    return bswap(a), bswap(rotl(b, 28))
def letters(x, y, wrong=0):
    v = (x << 32 | y) << 1 | bin(x ^ y).count("1") & 1 ^ wrong
    t = "".join("0123456789ABCDEFGHJKMNPQRTUVWXYZ"[v >> 60 - 5 * k & 31] for k in range(13))
    return f"{t[:4]}-{t[4:8]}-{t[8:]}"
def crc(lines):
    c = 0
    for w in (w for l in lines for w in l):
        for i in range(4):
            c ^= w >> i * 8 & 255
            for _ in range(8): c = c >> 1 ^ (0x8408 if c & 1 else 0)
    return (c >> 12 ^ c >> 8 ^ c >> 4 ^ c) & 15
def hide(name, *lines, sure=True):
    """With `sure` a line goes in front that says which game the code is for, with a checksum."""
    if sure: lines = [(0x0123456, 0x789ABCDE), *lines]; lines[0] = (lines[0][0] | crc(lines) << 28, lines[0][1])
    print("$" + name); [print(letters(*encrypt(*l))) for l in lines]
def ar(sub, kind, size, a): return sub << 30 | kind << 27 | size << 25 | a
def show(name, *lines): print(f"${name}"); [print("%08X %08X" % l) for l in lines]
B = 0x400000
gecko = {
    "write": [(0x00000000 | B, 0x00030011), (0x02000000 | B + 0x10, 0x00022233), (0x04000000 | B + 0x20, 0xDEADBEEF),
              (0x06000000 | B + 0x24, 12), (0x11223344, 0x55667788), (0x99AABBCC, 0), (0x08000000 | B + 0x40, 5), (0x20030004, 7)],
    "if": [(0x20000000 | B + 0x60, 0x18181818), (0x04000000 | B + 0x64, 0x1111), (0xE0000000, 0x80008000),
           (0x20000000 | B + 0x60, 0x18181819), (0x04000000 | B + 0x68, 0x2222), (0xE0000000, 0x80008000),
           (0x28000000 | B + 0x62, 0x00001818), (0x04000000 | B + 0x6C, 0x3333), (0xE0000000, 0x80008000)],
    "registers": [(0x80000001, 5), (0x86000001, 7), (0x84200001, B + 0x80 | 0x80000000), (0x82200002, B + 0x20 | 0x80000000), (0x84200002, B + 0x84 | 0x80000000)],
    "pointer": [(0x48000000, 0x80000000 | B + 0x200), (0x14000004, 0x4444), (0xE0000000, 0x80008000)],
    "replace": [(0x04300000, 0x38630010)],
    "insert": [(0xC2300020, 2), (0x38630020, 0x38630001), (0x60000000, 0)],
    # Only the handler knows where this one goes: into the fourth function, which has been compiled by then.
    "through a pointer": [(0x4A000000, 0x80300060), (0x14000000, 0x38630080), (0xE0000000, 0x80008000)],
    "off": [(0x04000000 | B + 0x90, 0x5555)],
}
replay = {
    "ram": [(ar(0, 0, 0, B + 0x100), 0x00000512), (ar(0, 0, 1, B + 0x110), 0x00021234), (ar(0, 0, 2, B + 0x120), 0xCAFEF00D)],
    "pointers": [(ar(1, 0, 0, B + 0x200), 0x00000777), (ar(1, 0, 1, B + 0x200), 0x00089999), (ar(1, 0, 2, B + 0x200), 0xABCD1234)],
    # Adding stops at a limit, because the number of fields until the program looks isn't the same everywhere.
    "add": [(ar(0, 5, 2, B + 0x204), 6), (ar(2, 0, 2, B + 0x204), 1), (ar(0, 5, 2, B + 0x208), 0x40A00000), (ar(2, 0, 3, B + 0x208), 1),
            (ar(0, 5, 1, B + 0x20C), 9), (ar(2, 0, 1, B + 0x20C), 3)],
    "conditions": [l for k in range(1, 8) for l in ((ar(k & 1, k, 1, B + 0x140), 0x5051 if k & 2 else 0x5050), (ar(0, 0, 2, B + 0x144 + k * 8), k), (ar(0, 0, 2, B + 0x148 + k * 8), k + 16))],
    "until": [(ar(2, 1, 2, B + 0x140), 1), (ar(0, 0, 2, B + 0x190), 1), (0, 0x40000000), (ar(0, 0, 2, B + 0x194), 2), (ar(2, 1, 2, B + 0x1F8), 1), (0, 0), (0, 0x40000000), (ar(0, 0, 2, B + 0x19C), 2)],
    "rest": [(ar(3, 1, 2, B + 0x140), 1), (ar(0, 0, 2, B + 0x198), 1)],
    "slide": [(0, 0x80000000 | 2 << 25 | B + 0x1A0), (0x100, 0x03060002), (0, 0x80000000 | B + 0x1D8), (0x20, 0xFF04FFFF)],
    "copy": [(0, 0x86000000 | B + 0x360), (0x00000000 | B + 0x100, 0x00000010), (0, 0x86000000 | B + 0x210), (B + 0x214, 0x01000008)],
    "end": [(ar(0, 0, 2, B + 0x1F0), 3), (0, 0), (ar(0, 0, 2, B + 0x1F4), 4)],
    "code": [(ar(0, 0, 2, 0x300040), 0x38630040)],
}
for title, codes in ("Gecko", gecko), ("ActionReplay", replay):
    print(f"[{title}]")
    for n, l in codes.items(): show(n + (" [someone]" if title == "Gecko" else ""), *l)
    hidden = {"coded": True, "coded, no checksum": False, "coded, mistyped": True} if title == "ActionReplay" else {}
    if hidden:
        hide("coded", (ar(0, 0, 2, B + 0x3A0), 0x12345678), (ar(0, 0, 1, B + 0x3A4), 0x0001ABCD))
        hide("coded, no checksum", (ar(0, 0, 2, B + 0x3B0), 0x600DC0DE), (ar(0, 0, 2, B + 0x3B4), 0x0BADF00D), sure=False)
        print("$coded, mistyped\n" + letters(*encrypt(ar(0, 0, 2, B + 0x3C0), 1), wrong=1))
    print(f"[{title}_Enabled]")
    for n in [*codes, *hidden]: n != "off" and print("$" + n)
