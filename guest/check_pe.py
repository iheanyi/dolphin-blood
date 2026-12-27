"""Checks of the devices in core/src/pe*.blood, called by check.py. References come from Dolphin (66d5cd2).

`check_pe.py folder DIR` makes the folder of saves that `folder.txt.gz` was recorded on, and `check_pe.py files DIR`
lists one the way that reference does."""
import glob, hashlib, os, random, socket, struct, sys, threading, time, zlib

def gci(code, name, blocks, seed, size=None):
    r = random.Random(seed)
    e = bytearray(code.encode() + b'\xff\0' + name.ljust(32, b'\0') + r.randbytes(24))
    struct.pack_into('>HH', e, 0x36, r.randrange(5, 99), blocks)
    return bytes(e) + r.randbytes((size or blocks) * 0x2000)

def folder(to):
    """Saves for the game DBLE00: tied to their card, unfit in every way, and more than there is room for."""
    os.makedirs(to)
    r = random.Random(1)
    head = bytearray(b'\xff' * 0x2000)
    head[:0x26] = r.randbytes(0x26); head[0x22:0x26] = b'\0\x80\0\0'
    files = {'MC_SYSTEM_AREA': bytes(head), 'mine.gci': gci('DBLE00', b'mine', 3, 2), 'an old one.GCI': gci('DBLE00', b'old', 2, 3),
             'z-note.gci': gci('DBLE00', b'note', 1, 4), 'fzero.gci': gci('GFZE8P', b'f_zero.dat', 4, 5), 'gzero.gci': gci('GFZE8P', b'f_zero.dat', 1, 6),
             'pso.gci': gci('GPOE8P', b'PSO_SYSTEM', 2, 7), 'pso3.gci': gci('GPSE8P', b'PSO3_SYSTEM', 3, 8),
             'short.gci': gci('DBLE00', b'short', 3, 9, 2), 'tiny.gci': b'DBLE00', '00-DBLE-there.gci': gci('GABE01', b'other', 1, 10),
             'huge.gci': gci('GABE01', b'huge', 1840, 11), 'notes.txt': b'not a save'}
    for k in range(115): files[f's{k:03}.gci'] = gci('GABE01', b'save%d' % k, 1, 100 + k)
    for name, data in files.items(): open(os.path.join(to, name), 'wb').write(data)

def files(d):
    return ''.join(f'FILE {n} {hashlib.sha256(open(os.path.join(d, n), "rb").read()).hexdigest()}\n' for n in sorted(os.listdir(d)))

class GameBoy(threading.Thread):
    """Another emulator's side of the link cable: connects to this computer's two ports and answers every command but 99."""
    def __init__(self):
        super().__init__(daemon=True)
        self.told, self.said, self.over = [], [], False
        self.start()
    def door(self, port):
        while not self.over:
            try: return socket.create_connection(('127.0.0.1', port))
            except OSError: time.sleep(.01)
    def run(self):
        line, clock = self.door(0xD6BA), self.door(0xC10C)
        if self.over: return
        def read(s, n):
            b = b''
            while len(b) < n:
                more = s.recv(n - len(b))
                if not more: raise OSError
                b += more
            return b
        word = b'\x12\x34\x56\x78'
        try:
            while True:
                what = read(line, 1)
                self.told.append(struct.unpack('>I', read(clock, 4))[0])
                if what == b'\x15': word = read(line, 4)
                self.said.append(what + word)
                if what == b'\x99': continue
                line.sendall({b'\x15': b'\x32', b'\x14': bytes(v ^ 0xA5 for v in word) + b'\x38'}.get(what, b'\x00\x04\x28'))
        except OSError: self.over = True

def check(gekko, here, tmp, run, ref, bench, compare, report):
    dol = lambda name: os.path.join(here, name)
    want = ref('folder.txt.gz')
    listed = ''.join(l + '\n' for l in want.splitlines() if l.startswith('FILE'))
    for how, args in ('', []), (', interpreter', ['--interp']):
        d = os.path.join(tmp, 'folder' + how[:3].strip(', '))
        folder(d)
        compare('folder as a card' + how, want, run('--fields', 6000, *args, '--folder-a', d, dol('cardtest.iso')))
        a, b = set(listed.splitlines()), set(files(d).splitlines())
        report('files in the folder' + how, len(a) > 100 and a == b, f'{len(a)} files, {len(a ^ b)} differ {sorted(a ^ b)[:4]}')

    # A folder that isn't there yet starts with what is on the card image.
    name = os.path.join(tmp, 'image.raw')
    saves = {n: gci(c, t, b, k) for k, (n, c, t, b) in enumerate([('mine', 'DBLE00', b'mine', 3), ('fzero', 'GFZE8P', b'f_zero.dat', 4), ('pso', 'GPOE8P', b'PSO_SYSTEM', 2), ('pso3', 'GPSE8P', b'PSO3_SYSTEM', 3)])}
    paths = []
    for n, data in saves.items():
        paths += ['--import-save', os.path.join(tmp, n + '.in.gci')]
        open(paths[-1], 'wb').write(data)
    run('--fields', 1, '--card-a', name, *paths, dol('cardtest.iso'))
    # The saves that are tied to a card have to be as this makes them; the reference above has them from Dolphin.
    card = open(name, 'rb').read()
    serial = [0] * 8
    for k in range(32): serial[k % 8] ^= card[k]
    def tied(n, data):
        b = bytearray(data[64:])
        if n == 'fzero':
            b[0x2066:0x2068], b[0x7580:0x7582], b[0x2060:0x2062], b[0x2200:0x2202] = (bytes(serial[k:k + 2]) for k in (0, 4, 2, 6))
            crc = 0xFFFF
            for v in b[2:]:
                crc ^= v
                for _ in range(8): crc = crc >> 1 ^ (0x8408 if crc & 1 else 0)
            b[:2] = struct.pack('>H', crc ^ 0xFFFF)
        if n[:3] == 'pso':
            b[0x2158:0x2160] = bytes(serial)
            b[0x2048:0x204C] = struct.pack('>I', zlib.crc32(b[0x204C:0x2174 if n == 'pso3' else 0x2164], 0x2144DF1C))
        return bytes(b)
    d = os.path.join(tmp, 'filled')
    run('--fields', 1, '--folder-a', d, '--folder-image', name, dol('cardtest.iso'))
    got = {f: open(os.path.join(d, f), 'rb').read() for f in os.listdir(d)} if os.path.isdir(d) else {}
    want = {'00-DBLE-mine.gci': 'mine', '8P-GFZE-f_zero.dat.gci': 'fzero', '8P-GPOE-PSO_SYSTEM.gci': 'pso', '8P-GPSE-PSO3_SYSTEM.gci': 'pso3'}
    report('saves tied to a card, and a folder from an image', set(got) == set(want) and all(got[f][64:] == tied(n, saves[n]) and got[f][:0x36] == saves[n][:0x36] for f, n in want.items()), str(sorted(got)))
    # Cards that the app has open already: a new one is made, a used one kept.
    f = os.path.join(tmp, 'open.raw')
    sums = []
    for _ in range(2):
        fd = os.open(f, os.O_RDWR | os.O_CREAT)
        run('--fields', 1, '--card-a', f'fd:{fd}', *paths[:2], '--export-saves', os.path.join(tmp, 'fd'), dol('cardtest.iso'), pass_fds=[fd])
        os.close(fd)
        sums.append(open(f, 'rb').read())
    out = os.path.join(tmp, 'fd0.gci')
    report('card already open', len(sums[0]) == 1 << 24 and sums[0] == sums[1] and os.path.exists(out) and open(out, 'rb').read()[64:] == saves['mine'][64:], f'{len(sums[0])} bytes')

    # Everything else that goes into a controller port, all worked by one pad and three keys.
    for n in 'bongos', 'wheel', 'mat':
        ports = [x for k, v in enumerate((n, 'keyboard', 'mat', 'bongos')) for x in ('--device', f'port{k + 1}', v)]
        compare('controller ports, first the ' + n, ref(f'si_{n}.txt.gz'), run('--pad', '0508C080', '80DF994D', '--keys', '4,5,40,41', '--fields', 900, *ports, dol('sitest.dol')))
    boy = GameBoy()
    compare('Game Boy Advance on the link cable', ref('si_gba.txt.gz'), run('--fields', 6000, '--device', 'port1', 'gba', dol('sitest.dol')))
    boy.over = True
    n = len(boy.said)
    # In the Game Boy's cycles, 2^24 a second; the first is a sixtieth of a second.
    report('what the Game Boy got', n > 160 and len(boy.told) == n and boy.told[0] == (1 << 24) // 60 and [s[0] for s in boy.said[-160:]] == [0xFF, 0, 0x15, 0x14] * 40, f'{n} commands, {len(boy.told)} times')

if __name__ == '__main__':
    if sys.argv[1] == 'folder': folder(sys.argv[2])
    elif sys.argv[1] == 'gba':
        boy = GameBoy()
        while not boy.over: time.sleep(.1)
        print(len(boy.said), boy.told[:3], boy.told[-160:][:8])
    else: print(files(sys.argv[2]), end='')
