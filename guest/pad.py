"""Pads a DOL's sections to 32 bytes, which real loaders (and Dolphin) require."""
import struct, sys
b = bytearray(open(sys.argv[1], "rb").read())
for s in range(18):
    n = struct.unpack_from(">I", b, 0x90 + 4 * s)[0]
    struct.pack_into(">I", b, 0x90 + 4 * s, (n + 31) & ~31)
b += bytes(-len(b) % 32 + 32)
open(sys.argv[1], "wb").write(b)
