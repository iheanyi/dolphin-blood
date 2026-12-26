"""mkwia.py IN.iso OUT.wia: a WIA with "purge" compression, which Dolphin reads but no longer writes."""
import hashlib, re, struct, sys

def purge(d):
    out = b"".join(struct.pack(">II", m.start(), len(m[0])) + m[0]
                   for m in re.finditer(rb"(?s)[^\0](?:(?!\0{8}).)*", d))
    return out + hashlib.sha1(out).digest()

def build(iso, chunk=0x200000):
    out, groups = bytearray(0x48 + 0xDC), []
    for at in range(0, len(iso), chunk):
        block = iso[at:at + chunk]
        d = purge(block) if any(block) else b""
        groups.append(struct.pack(">II", len(out) >> 2 if d else 0, len(d)))
        out += d + bytes(-len(d) % 4)
    def table(d):
        at = len(out); d = purge(d); out.extend(d + bytes(-len(d) % 4))
        return at, len(d)
    raw_at, raw_len = table(struct.pack(">QQII", 0x80, len(iso) - 0x80, 0, len(groups)))
    group_at, group_len = table(b"".join(groups))
    h2 = struct.pack(">IIiI", 1, 1, 0, chunk) + iso[:0x80] + struct.pack(">IIQ", 0, 0x30, 0) + hashlib.sha1(b"").digest() \
        + struct.pack(">IQIIQI", 1, raw_at, raw_len, len(groups), group_at, group_len) + bytes(8)
    h1 = b"WIA\1" + struct.pack(">III", 0x01000000, 0x00090000, len(h2)) + hashlib.sha1(h2).digest() + struct.pack(">QQ", len(iso), len(out))
    out[:0x48 + 0xDC] = h1 + hashlib.sha1(h1).digest() + h2
    return bytes(out)

if __name__ == "__main__":
    open(sys.argv[2], "wb").write(build(open(sys.argv[1], "rb").read()))
