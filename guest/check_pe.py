"""Checks of the devices in core/src/pe*.blood, called by check.py. References come from Dolphin (66d5cd2).

`check_pe.py folder DIR` makes the folder of saves that `folder.txt.gz` was recorded on, and `check_pe.py files DIR`
lists one the way that reference does."""
import fcntl, glob, hashlib, os, random, re, socket, struct, sys, tempfile, threading, time, zlib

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

class Echo:
    """What exitest.c talks to over the network, all on this computer."""
    PORT = 47001
    def __init__(self):
        self.said = []
        self.udp, self.other = (socket.socket(socket.AF_INET, socket.SOCK_DGRAM) for _ in range(2))
        self.udp.bind(('127.0.0.1', self.PORT))
        self.other.bind(('127.0.0.1', self.PORT + 1))
        self.door = socket.create_server(('127.0.0.1', self.PORT))
        for f in self.packets, self.calls: threading.Thread(target=f, daemon=True).start()
    def close(self):
        # shutdown wakes the thread in accept, which would keep the port otherwise.
        for s in self.door, self.udp, self.other:
            try: s.shutdown(socket.SHUT_RDWR)
            except OSError: pass
            s.close()
    def packets(self):
        while True:
            try: b, who = self.udp.recvfrom(2000)
            except OSError: return
            if not b: return
            self.said.append(b[:5])
            if b == b'other': self.other.sendto(b'from another', who)
            elif b == b'calls': self.other.sendto(b'incoming', ('127.0.0.1', 26502))
            else: self.udp.sendto(b[::-1], who)
    def calls(self):
        while True:
            try: s = self.door.accept()[0]
            except OSError: return
            threading.Thread(target=self.call, args=(s,), daemon=True).start()
    def call(self, s):
        answers = {b'hello': b'HELLO', b'much!': bytes(k * k >> 3 & 255 for k in range(5000)), b'piece': bytes(range(200))}
        try:
            while b := s.recv(5):
                self.said.append(b)
                if b not in answers: break
                s.sendall(answers[b])
        except OSError: pass
        s.close()

def cartridge(d, size):
    """A made up ROM and a save of `size` bytes."""
    os.makedirs(d, exist_ok=True)
    noise = lambda n, name: b''.join(hashlib.sha256(b'%s %d' % (name, k)).digest() for k in range(n // 32))
    open(os.path.join(d, 'cart.gba'), 'wb').write(noise(0x40000, b'rom'))
    open(os.path.join(d, 'cart.sav'), 'wb').write(noise(size, b'save'))
    return os.path.join(d, 'cart.gba')

def sd_image(path):
    """An SD card of 64 MiB: a FAT16 file system with hello.txt, and noise in the blocks that sdtest.c reads."""
    b = bytearray(1 << 26)
    b[:62] = struct.pack('<3s8sHBHBHHBHHHIIBBBI11s8s', b'\xEB\x3C\x90', b'DBLOOD  ', 512, 4, 600, 1, 512, 0, 0xF8, 128, 63, 255, 0, 1 << 17, 0x80, 0, 0x29, 1, b'NO NAME    ', b'FAT16   ')
    b[510:512] = b'\x55\xAA'
    for k in 1, 100, 300: b[k * 512:k * 512 + 4608] = b''.join(hashlib.sha256(b'%d %d' % (k, i)).digest() for i in range(144))
    b[600 * 512:600 * 512 + 6] = b'\xF8\xFF\xFF\xFF\xFF\xFF'
    text = b'from the SD card'
    b[728 * 512:728 * 512 + 32] = struct.pack('<11sB14xHI', b'HELLO   TXT', 0x20, 2, len(text))
    b[760 * 512:760 * 512 + len(text)] = text
    open(path, 'wb').write(b)
    return bytes(b)
def sd_file(b, name):
    """A file of such a card, by its short name."""
    for k in range(728 * 512, 760 * 512, 32):
        if b[k:k + 11] != name or b[k + 11] == 15: continue
        n, size = struct.unpack('<HI', b[k + 26:k + 32])
        out = b''
        while 2 <= n < 0xFFF0:
            out += b[(760 + (n - 2) * 4) * 512:][:2048]
            n = struct.unpack('<H', b[600 * 512 + n * 2:][:2])[0]
        return out[:size]
def rolled(b):
    v = 0
    for x in b: v = ((v << 5 | v >> 27) + x) & 0xFFFFFFFF
    return v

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

    # Everything else that goes into a controller port, all worked by one pad and three keys; then by its other buttons.
    for n in 'bongos', 'wheel', 'mat':
        ports = [x for k, v in enumerate((n, 'keyboard', 'mat', 'bongos')) for x in ('--device', f'port{k + 1}', v)]
        for more, pad in ('', ('0508C080', '80DF994D')), ('_2', ('0A518080', '8080FF00')):
            compare(f'controller ports, first the {n}{more}', ref(f'si_{n}{more}.txt.gz'), run('--pad', *pad, '--keys', '4,5,40,41', '--fields', 900, *ports, dol('sitest.dol')))
    # The ports are the same for every run of this, so one at a time from here to the end of `echo`.
    turn = open(os.path.join(tempfile.gettempdir(), 'dolphin-blood-ports.lock'), 'w')
    fcntl.flock(turn, fcntl.LOCK_EX)
    boy = GameBoy()
    compare('Game Boy Advance on the link cable', ref('si_gba.txt.gz'), run('--fields', 6000, '--device', 'port1', 'gba', dol('sitest.dol')))
    boy.over = True
    n = len(boy.said)
    # In the Game Boy's cycles, 2^24 a second; the first is a sixtieth of a second.
    report('what the Game Boy got', n > 160 and len(boy.told) == n and boy.told[0] == (1 << 24) // 60 and [s[0] for s in boy.said[-160:]] == [0xFF, 0, 0x15, 0x14] * 40, f'{n} commands, {len(boy.told)} times')

    # What goes into the card slots and serial port 1. The packets are the same as Dolphin's to the last byte.
    echo = Echo()
    for size in 512, 8192, 32768:
        name = cartridge(os.path.join(tmp, f'cart{size}'), size)
        net = ['--device', 'serial1', 'network'] if size == 512 else []
        want = ref(f'exi_{size}.txt.gz')
        compare(f'cartridge with a save of {size} bytes' + (', and the network adapter' if net else ''), want, run('--fields', 6000, '--device', 'slot-a', 'cartridge ' + name, *net, dol('exitest.dol')))
        report('its save', f'FILE {hashlib.sha256(open(name[:-4] + ".sav", "rb").read()).hexdigest()}' in want, '')
    report('what the server got', echo.said == [b'small', b'a som', b'other', b'calls', bytes(k * 7 & 255 for k in range(5)), b'hello', b'much!', b'piece', b'leave'], f'{len(echo.said)} messages')
    echo.close()
    turn.close()

    # Dolphin would use a real microphone, so this is held against what the numbers in its source say.
    name = os.path.join(tmp, 'voice.raw')
    open(name, 'wb').write(struct.pack('<32000h', *range(32000)))
    out = run('--fields', 900, '--device', 'slot-a', 'mic', '--device', 'slot-b', 'mic', '--mic', name, dol('exitest.dol'))
    got, times = bench(out), [int(v, 16) for v in re.findall(r'BENCH t[0-9a-f]{4} ([0-9a-f]{8})', out)]
    good, at, last, late, held, fresh = len(times) == 66, 0x1800, -1, 0, [0] * 64, 0
    for k in range(6):
        size, rate = 32 << k % 3, 11025 << k // 2
        ticks = 486000000 // rate * (size // 2) / 12
        late = max([late] + [abs(t - ticks) for t in times[k * 11:k * 11 + 11]])
        for i in range(12):
            status, b = got.get(f'd{at:04x}', 0) >> 16, [got.get(f'd{at + 1 + j:04x}', 0) for j in range(size // 4)]
            at += 1 + size // 4
            # The numbers after the last, or without enough new sound what is still in the buffer.
            now = [v >> s & 0xFFFF for v in b for s in (16, 0)]
            good &= status == (0x8000 | (k % 3) << 13 | (k // 2) << 11)
            if now != held[:size // 2]:
                good &= now == list(range(now[0], now[0] + size // 2)) and now[0] > last
                held[:size // 2], last, fresh = now, now[-1], fresh + 1
    report('microphone, listened to', bool(good) and fresh > 36 and late < 200, f'{len(times)} times, up to {late:.0f} ticks off, {fresh} of 72 buffers with new sound')

    name = os.path.join(tmp, 'sd.img')
    old = sd_image(name)
    card = ['--device', 'slot-a', 'sd ' + name]
    others = []
    for k, slot in enumerate(('slot-b', 'serial2')):
        others.append(os.path.join(tmp, f'sd{k}.img'))
        sd_image(others[k])
        card += ['--device', slot, 'sd ' + others[k]]
    out = run('--fields', 6000, *card, dol('sdtest.dol'))
    said = re.findall(r'SD ([^\r\n]*)', out)
    want = ['start']
    for n in 'ab2': want += [f'{n} there 1', f'{n} one 1 {rolled(old[2560:3072]):08x}', f'{n} nine 1 {rolled(old[51200:51200 + 4608]):08x}', f'{n} write 1', f'{n} write one 1', f'{n} same 1 1', f'{n} same 1 1']
    new = open(name, 'rb').read()
    report('SD cards in three places', said == want + ['file from the SD card', 'end'], f'{len(said)} lines' + ('' if said == want + ['file from the SD card', 'end'] else str(said)))
    report('a file written to one', sd_file(new, b'MADEHE~1TXT') == b''.join(b'%d\n' % k for k in range(5000)), '')

if __name__ == '__main__':
    if sys.argv[1] == 'folder': folder(sys.argv[2])
    elif sys.argv[1] == 'gba':
        boy = GameBoy()
        while not boy.over: time.sleep(.1)
        print(len(boy.said), boy.told[:3], boy.told[-160:][:8])
    elif sys.argv[1] == 'echo':
        echo = Echo()
        time.sleep(float(sys.argv[2]))
        print(echo.said)
    elif sys.argv[1] == 'cartridge': print(cartridge(sys.argv[2], int(sys.argv[3])))
    else: print(files(sys.argv[2]), end='')
