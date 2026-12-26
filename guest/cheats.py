"""cheats.py: prints cheattest.ini, with every kind of code that the test uses."""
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
    print(f"[{title}_Enabled]")
    for n in codes: n != "off" and print("$" + n)
