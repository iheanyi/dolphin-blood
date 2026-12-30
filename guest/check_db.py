"""Checks of the debugger in core/src/db*.blood, called by check.py. `check_db.py [NAME]...` runs only these, or some;
`check_db.py --mistakes [NUMBER]...` puts mistakes into a copy of the sources and sees that the checks notice.

The client here speaks GDB's protocol over dbgtest.dol, a program of our own; what is right comes from its ELF file,
from the interpreter and from a run without a debugger."""
import fcntl, os, re, shutil, signal, socket, struct, subprocess, sys, tempfile, time

class Gdb:
    """Starts the emulator with a debugger's port and talks to it."""
    def __init__(self, gekko, *args, acks=False):
        self.p = subprocess.Popen([gekko, '--gdb', '0', *map(str, args)], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        self.text = b''
        try:
            while b'on port ' not in self.text or not self.text.endswith(b'\n'):
                line = self.p.stderr.readline()
                if not line: raise OSError(f'no port: {self.text}')
                self.text += line
            self.port = int(re.search(rb'on port (\d+)', self.text)[1])
            self.join(acks)
        except BaseException:
            self.close()
            raise
    def join(self, acks=False):
        self.s = socket.create_connection(('127.0.0.1', self.port), 5)
        self.s.settimeout(60)
        self.acks, self.b, self.said = True, b'', b''
        self.ask('qSupported:swbreak+;xmlRegisters=i386')
        if not acks:
            self.ask('QStartNoAckMode')
            self.acks = False
    def __enter__(self): return self
    def __exit__(self, *_): self.close()
    def close(self):
        if hasattr(self, 's'): self.s.close()
        if self.p.poll() is None: self.p.kill()
        out, err = self.p.communicate()
        return out + self.text + err
    def more(self):
        b = self.s.recv(65536)
        if not b: raise EOFError
        self.b += b
    def send(self, body):
        if isinstance(body, str): body = body.encode()
        self.s.sendall(b'$' + body + b'#%02x' % (sum(body) & 255))
        if self.acks:
            while not self.b: self.more()
            assert self.b[:1] == b'+', self.b
            self.b = self.b[1:]
    def get(self):
        """The next packet, after collecting what is meant for the console."""
        while True:
            while (m := re.match(rb'[+]*\$([^#]*)#(..)', self.b, re.S)) is None: self.more()
            self.b = self.b[m.end():]
            assert sum(m[1]) & 255 == int(m[2], 16), m[0]
            if self.acks: self.s.sendall(b'+')
            if m[1][:1] == b'O' and m[1] != b'OK': self.said += bytes.fromhex(m[1][1:].decode())
            else: return m[1].decode('latin-1')
    def ask(self, body):
        self.send(body)
        return self.get()
    def go(self, body='c'):
        """Lets the program run and returns why it stopped, and where."""
        r = self.ask(body)
        m = re.match(r'T(..)40:(.{8});01:.{8};thread:1;(.*)$', r)
        return (m[1], int(m[2], 16), m[3]) if m else (r, 0, '')
    def halt(self):
        self.s.sendall(b'\x03')
        return self.get()
    def reg(self, n): return int(self.ask(f'p{n:x}'), 16)
    def read(self, at, n): return bytes.fromhex(self.ask(f'm{at:x},{n:x}'))
    def tell(self, command):
        self.said = b''
        r = self.ask('qRcmd,' + command.encode().hex())
        assert r == 'OK', r
        return self.said.decode('latin-1')

def symbols(path):
    """Names in an ELF file: address by name, and the bytes of its one segment with their address."""
    b = open(path, 'rb').read()
    off, = struct.unpack_from('>I', b, 32)
    size, count = struct.unpack_from('>HH', b, 46)
    heads = [struct.unpack_from('>10I', b, off + k * size) for k in range(count)]
    out = {}
    for h in heads:
        if h[1] != 2: continue
        names = heads[h[6]][4]
        for at in range(h[4], h[4] + h[5], 16):
            name, value, _, info, _, section = struct.unpack_from('>IIIBBH', b, at)
            if name and section and info & 15 < 3: out[b[names + name:b.index(b'\0', names + name)].decode()] = value
    return out

def checks(gekko, here, tmp, report):
    dol, elf = os.path.join(here, 'dbgtest.dol'), os.path.join(here, 'dbgtest.elf')
    at = symbols(elf)
    end = ['--fields', 40, '--hash', '--clock', 1]
    def plain(*args): return subprocess.run([gekko, dol, *map(str, args)], capture_output=True, timeout=300)
    def result(b): return [l for l in b.decode('latin-1').splitlines() if l.startswith(('BENCH', 'state '))]
    want = plain(*end)
    want = result(want.stdout + want.stderr)

    def packets():
        with Gdb(gekko, dol, acks=True) as g:
            bad = []
            def same(what, got, right):
                if got != right: bad.append((what, got, right))
            same('?', g.ask('?')[:3], 'T05')
            # A bad sum is refused, a refused answer comes again.
            g.s.sendall(b'$M81000000,1:ff#00')
            while not g.b: g.more()
            same('bad sum', g.b[:1], b'-'); g.b = g.b[1:]
            same('bad sum does nothing', g.read(0x81000000, 1), b'\0')
            pc = g.ask('p40')
            g.s.sendall(b'-')
            same('again', g.get(), pc)
            same('pc', int(pc, 16), at['_start'])
            # Registers, each and all at once.
            for n in list(range(71)) + list(range(71, 87)) + [104, 106, 107, 108, 111, 112, 113, 117, *range(143, 183)]:
                if n in (64, 65, 70): continue
                v = 0x3FF0000000000000 + n if 32 <= n < 64 or 143 <= n < 175 else 0x01234560 + n
                if n == 69: v &= 0xE000007F
                same(f'P{n}', g.ask(f'P{n:x}={v:0{16 if v >> 32 else 8}x}'), 'OK')
                same(f'p{n}', g.reg(n), v)
            all_of = g.ask('g')
            same('g size', len(all_of), 2 * (32 * 4 + 32 * 8 + 7 * 4))
            same('g r5', all_of[40:48], '01234565')
            same('g f1', all_of[256 + 16:256 + 32], '3ff0000000000021')
            same('g pc', all_of[768:776], pc)
            changed = '0000beef' * 32 + all_of[256:]
            same('G', g.ask('G' + changed), 'OK'); same('g after G', g.ask('g'), changed)
            for n in (105, 122, 187, 999): same(f'p{n}', g.ask(f'p{n:x}'), 'E01')
            # Memory, through every way in there is, and where there is none.
            code = open(dol, 'rb').read()
            off, to = struct.unpack_from('>I', code, 0)[0], struct.unpack_from('>I', code, 0x48)[0]
            same('m', g.read(to, 1000), code[off:off + 1000])
            same('m uncached', g.read(to + 0x40000000, 64), code[off:off + 64])
            data = bytes(range(256)) * 4
            same('M', g.ask(f'M81000003,400:' + data.hex()), 'OK'); same('M read', g.read(0x81000003, 1024), data)
            raw = b''.join(bytes([125, b ^ 32]) if b in b'#$}*' else bytes([b]) for b in data)
            same('X', g.ask(b'X81002001,400:' + raw), 'OK'); same('X read', g.read(0x81002001, 1024), data)
            same('X empty', g.ask('X81002001,0:'), 'OK')
            same('short', len(g.ask('m817ffff0,40')) , 32 * 4)
            for q in ('mcc003000,4', 'm0,4', 'm10000000,4', 'M10000000,1:00', 'M817fffff,2:0000'): same(q, g.ask(q)[:1], 'E' if 'm0,' not in q and '817' not in q else g.ask(q)[:1])
            for q in ('m', 'm8', 'm80004000', 'm80004000,', 'm180004000,4', 'M80004000,2:00', 'M80004000,1:0g', 'P1', 'P1=', 'P1=12', 'p', 'pzz', 'Z0', 'Z0,80004001,4', 'Z2,80004000,0', 'Z0,80004000,4x', 'G1', 'C', 'qRcmd,1'):
                same(q, g.ask(q)[:1], 'E')
        report('debugger packets', not bad, f'{len(bad)} wrong {bad[:3]}')

    def undisturbed():
        """Stopping, looking and going on changes nothing, however often."""
        with Gdb(gekko, dol, *end) as g:
            g.send('c')
            n = 0
            for _ in range(20):
                time.sleep(.002)
                try: r = g.halt()
                except (EOFError, OSError): break
                if r[:1] == 'W': break
                n += 1
                g.ask('g'); g.read(0x80004000, 1024); g.reg(116); g.reg(132)
                g.send('c')
            try: g.get()
            except (EOFError, OSError): pass
            g.p.wait(120)
            got = result(g.close())
        report('debugger leaves the program as it was', got == want and n > 0, f'{n} stops, {len(got)} lines, {"the same" if got == want else (got, want)}')

    def breakpoints():
        with Gdb(gekko, dol, *end) as g:
            bad = []
            # In a hot loop: 200 times a round.
            loop = at['hot_loop']
            g.ask(f'Z0,{loop:x},4')
            for k in range(450):
                why, pc, rest = g.go()
                ctr = g.reg(68)
                if (why, pc, rest, ctr) != ('05', loop, 'swbreak:;', 200 - k % 200): bad.append((k, why, hex(pc), rest, ctr))
            g.ask(f'z0,{loop:x},4')
            # In the middle of a block, at its end, and in code that is written anew each round.
            fresh = at['fresh']
            for where in (loop + 8, loop + 12, at['leaf'] + 24):
                g.ask(f'Z1,{where:x},4')
                for _ in range(5):
                    if (r := g.go())[1] != where: bad.append((hex(where), r))
                g.ask(f'z1,{where:x},4')
            g.ask(f'Z0,{fresh + 4:x},4')
            seen = []
            for _ in range(40):
                r = g.go()
                if r[1] != fresh + 4: bad.append(r)
                seen.append(g.reg(3))
            first = seen[0]
            if seen != list(range(first, first + 40)): bad.append(seen)
            g.ask(f'z0,{fresh + 4:x},4')
            # Removed ones don't stop it, and the program ends as ever.
            g.send('c')
            try: g.get()
            except (EOFError, OSError): pass
            g.p.wait(120)
            got = result(g.close())
        lines = lambda t: [l for l in t if l.startswith('BENCH')]
        report('breakpoints', not bad and lines(got) == lines(want), f'505 stops, {len(bad)} wrong {bad[:3]}, the program {"prints the same" if lines(got) == lines(want) else "DIFFERS"}')

    def stepping():
        """Every register after each step equals the interpreter's."""
        n = 3000
        with Gdb(gekko, dol) as g:
            g.ask(f'Z0,{at["cmain"]:x},4'); g.go(); g.ask(f'z0,{at["cmain"]:x},4')
            seen, whys = [], set()
            for _ in range(n):
                r = g.go('s'); whys.add(r[0])
                seen.append(g.ask('g'))
        with Gdb(gekko, dol) as g:
            # The same by breakpoints: the translator runs up to every 50th place.
            g.ask(f'Z0,{at["cmain"]:x},4'); g.go(); g.ask(f'z0,{at["cmain"]:x},4')
            bad, counts = [], {}
            pcs = [int(s[768:776], 16) for s in seen]
            k = -1
            for goal in range(0, n, 50):
                here_ = pcs[goal]
                times = pcs[k + 1:goal + 1].count(here_)
                g.ask(f'Z0,{here_:x},4')
                for _ in range(times): g.go()
                g.ask(f'z0,{here_:x},4')
                if g.ask('g') != seen[goal]: bad.append((goal, hex(here_)))
                k = goal
        report('stepping', whys == {'05'} and not bad, f'{n} steps, {n // 50} places reached by translated code too, {len(bad)} differ {bad[:3]}')

    def watchpoints():
        cell, real = at['cell'], at['real']
        # What touches it: its address and size, whether it writes, and the instruction.
        touches = [('store_1', cell + 1, 1, 1), ('store_2', cell + 6, 2, 1), ('store_4', cell + 8, 4, 1), ('store_x', cell + 16, 4, 1), ('store_r', cell + 20, 4, 1),
                   ('store_m', cell + 32, 16, 1), ('store_z', cell + 32, 32, 1), ('load_1', cell + 1, 1, 0), ('load_2', cell + 6, 2, 0), ('load_4', cell + 8, 4, 0), ('load_x', cell + 16, 4, 0),
                   ('store_d', real + 8, 8, 1), ('load_d', real + 8, 8, 0), ('store_p', real + 16, 8, 1), ('store_s', real + 24, 4, 1), ('load_h', real + 8, 4, 0)]
        bad, n = [], 0
        with Gdb(gekko, dol) as g:
            g.ask(f'Z0,{at["hot"]:x},4'); g.go(); g.go()
            for base, span in ((cell, 64), (real, 32)):
                for size in range(1, 9):
                    for off in range(0, span - size + 1, 1 if size in (1, 4, 8) else 3):
                        for kind in (2, 3, 4):
                            a = base + off
                            due = [t for t in touches if t[1] < a + size and a < t[1] + t[2] and (kind == 4 or t[3] == (kind == 2))]
                            g.ask(f'Z{kind},{a:x},{size:x}')
                            # The program would come to its end before this does.
                            g.ask(f'M{at["rounds"]:x},4:00000001')
                            got = []
                            while True:
                                why, pc, rest = g.go()
                                if pc == at['hot']: break
                                got.append((pc, rest))
                            g.ask(f'z{kind},{a:x},{size:x}')
                            name = {2: 'watch', 3: 'rwatch', 4: 'awatch'}[kind]
                            right = [(at[t[0]], f'{name}:{a:08x};') for t in due]
                            n += len(right)
                            if got != right: bad.append((kind, hex(a), size, [hex(q[0]) for q in got], [t[0] for t in due]))
        report('watchpoints of 1 to 8 bytes', not bad and n > 300, f'{n} accesses, {len(bad)} wrong {bad[:3]}')

    def accesses():
        """Every instruction that loads or stores: the first and last byte it touches, and those beside them."""
        D = lambda op, rd, n, load: (op << 26 | rd << 21 | 4 << 16 | 16, n, load)
        X = lambda xo, rd, n, load, rb=5: (31 << 26 | rd << 21 | 4 << 16 | rb << 11 | xo << 1, n, load)
        P = lambda op, w, i, n, load: (op << 26 | 3 << 21 | 4 << 16 | w << 15 | i << 12 | 16, n, load)
        PX = lambda xo, w, i, n, load: (4 << 26 | 3 << 21 | 4 << 16 | 5 << 11 | w << 10 | i << 7 | xo << 1, n, load)
        todo = [D(op, 8, n, op < 36 or 40 <= op < 44 or 48 <= op < 52) for op, n in
                zip([*range(32, 46), *range(48, 56)], [4, 4, 1, 1, 4, 4, 1, 1, 2, 2, 2, 2, 2, 2, 4, 4, 8, 8, 4, 4, 8, 8])]
        todo += [D(46, 26, 24, 1), D(47, 26, 24, 0), D(46, 31, 4, 1), D(47, 14, 72, 0)]
        todo += [X(xo, 8, n, 1) for xo, n in ((23, 4), (55, 4), (87, 1), (119, 1), (279, 2), (311, 2), (343, 2), (375, 2), (535, 4), (567, 4), (599, 8), (631, 8), (534, 4), (790, 2), (20, 4), (533, 7))]
        todo += [X(xo, 8, n, 0) for xo, n in ((151, 4), (183, 4), (215, 1), (247, 1), (407, 2), (439, 2), (663, 4), (695, 4), (727, 8), (759, 8), (983, 4), (662, 4), (918, 2), (1014, 32), (661, 7))]
        todo += [X(597, 8, 5, 1, 5), X(725, 8, 32, 0, 0)]
        for w, i, n in ((0, 0, 8), (1, 0, 4), (0, 1, 2), (1, 1, 1), (0, 2, 4), (1, 2, 2)):
            todo += [P(56, w, i, n, 1), P(57, w, i, n, 1), P(60, w, i, n, 0), P(61, w, i, n, 0), PX(6, w, i, n, 1), PX(38, w, i, n, 1), PX(7, w, i, n, 0), PX(39, w, i, n, 0)]
        code, data, bad, n = 0x81400000, 0x81500100, [], 0
        with Gdb(gekko, dol) as g:
            g.ask(f'Z0,{at["hot"]:x},4'); g.go()
            g.ask(f'P41={g.reg(65) | 0x2000:08x}')
            g.ask('Pb0=00040004'); g.ask('Pb1=00050005')
            g.ask(f'M{code:x},4:48000000'); g.ask(f'Z0,{code:x},4')
            for i, size, load in todo:
                first = data + (0 if i >> 26 == 31 and i >> 1 & 0x3FF in (597, 725) else 16)
                if i >> 26 == 31 and i >> 1 & 0x3FF == 1014: first &= ~31
                for a, hit in ((first - 1, 0), (first, 1), (first + size - 1, 1), (first + size, 0)):
                    # Another place each time: a debugger that goes on from a watchpoint wants past it.
                    n += 1
                    pc = code + 16 + n * 8
                    g.ask(f'M{pc:x},8:{i:08x}{0x48000000 | (code - pc - 4) & 0x3FFFFFC:08x}')
                    for q, v in ((4, data), (5, 16), (69, 7), (64, pc)): g.ask(f'P{q:x}={v:08x}')
                    kind = 3 if load else 2
                    g.ask(f'Z{kind},{a:x},1'); g.ask(f'Z{5 - kind},{a:x},1')
                    got = g.go()
                    g.ask(f'z{kind},{a:x},1'); g.ask(f'z{5 - kind},{a:x},1')
                    right = (pc, f'{"rwatch" if load else "watch"}:{a:08x};') if hit else (code, 'swbreak:;')
                    if got[1:] != right: bad.append((f'{i:08x}', size, hex(a), got, right))
        report('what loads and stores touch', not bad, f'{len(todo)} instructions, {n} bytes watched, {len(bad)} wrong {bad[:3]}')

    def overwritten():
        """Code that has been translated, changed by the debugger while it stands elsewhere."""
        with Gdb(gekko, dol) as g:
            back = at['patched']
            g.ask(f'Z0,{back:x},4'); g.go(); g.go()
            # hot is behind; its next result is that of the changed loop.
            def hot(xor):
                s, k = 0, 200
                for _ in range(200): s, k = (s + k & 0xFFFFFFFF) ^ xor, k + 3
                return s
            got = []
            g.ask(f'Z0,{at["outer"]:x},4')
            leave = at['hot_loop'] + 16
            for xor in (0x55, 0x5A, 0x55, 0x1234):
                g.ask(f'z0,{leave:x},4'); g.go()
                g.ask(f'M{at["hot_loop"] + 8:x},4:{0x68630000 | xor:08x}')
                g.go(); g.ask(f'Z0,{leave:x},4')
                while g.go()[1] != leave: pass
                got.append(g.reg(3) == hot(xor))
            # Without a breakpoint being set or taken away in between, which makes everything be translated anew.
            for xor in (0x55, 0x5A):
                while g.go()[1] != back: pass
                g.ask(f'M{at["hot_loop"] + 8:x},4:{0x68630000 | xor:08x}')
                while g.go()[1] != leave: pass
                got.append(g.reg(3) == hot(xor))
            # Where the program itself never says that code has changed: li r3,VALUE in a loop.
            for a in (*at.values(),): g.ask(f'z0,{a:x},4')
            g.ask(f'z0,{leave:x},4')
            loop = 0x81400000
            g.ask(f'M{loop:x},c:38600001600000004bfffff8'); g.ask(f'Z0,{loop + 8:x},4'); g.ask(f'P40={loop:x}')
            for v in (1, 1, 2, 3):
                g.ask(f'M{loop:x},4:3860{v:04x}'); g.go(); got.append(g.reg(3) == v)
        report('code changed by the debugger', all(got), f'{got.count(True)} of {len(got)} results are the changed code\'s')

    def commands():
        """Every command, against what the program is known to do and what a debugger reads itself."""
        bad, n = [], 0
        def same(what, got, right):
            nonlocal n
            n += 1
            if got != right: bad.append((what, got, right))
        def has(what, text, *parts):
            nonlocal n
            for q in parts:
                n += 1
                if not re.search(q, text, re.M): bad.append((what, q, text[:300]))
        f = lambda name: os.path.join(tmp, 'db_' + name)
        word = lambda g, a: int.from_bytes(g.read(a, 4), 'big')
        with Gdb(gekko, dol, '--clock', 1) as g:
            t = g.tell
            same('sym load', t(f'sym load {elf}'), '42 symbols from an ELF file\n')
            for name, a in at.items():
                same('sym at ' + name, t(f'print {name}').split()[1], f'0x{a:08x}')
            has('help', t('help'), 'search new', 'state save')
            # Expressions, with C's precedence.
            for e, v in (('1+2*3', 7), ('(1+2)*3', 9), ('1<<4|3', 19), ('7&3==3', 1), ('10-2-3', 5), ('-5+2', -3), ('!0+~0', 0), ('2**10', 1024), ('7%4', 3), ('0x10+010', 26), ('1.5*2', 3), ('u8(257)', 1), ('s8(255)', -1),
                         ('1||r99', None), ('1+', None), ('(1', None), ('80000000', 0x80000000), ('0&&(r5=1)', 0), ('f32(1.5)', 1.5), ('3>2&&2>=2', 1), ('5/2', 2.5), ('0xffffffff>>4', 0xfffffff), ('6^3', 5), ('1+1<<3', 16), ('1|2^2&3', 1), ('2*3%4', 2), ('1<2==1', 1), ('1!=1', 0)):
                r = t('print ' + e)
                same('print ' + e, None if 'nothing' in r else float(r.split()[0]), v)
            t('print r5=0x1234'); same('r5=', g.reg(5), 0x1234); t('print f3=2.25'); same('f3=', g.ask('p23'), '4002000000000000')
            # Breakpoints with conditions, logs, once.
            has('break', t('break leaf log go if r3 == 5'), rf'^\d+ at {at["leaf"]:08x}  leaf$')
            same('break bad', t('break leaf if r3 =='), 'r3 == means nothing here\n')
            has('break once', t('break outer once if r3 >= 10'), 'outer')
            has('breaks', t('breaks'), 'leaf, logs, goes on, hit 0 times, if r3 == 5', 'outer, once')
            g.said = b''
            why, pc, _ = g.go()
            same('stops at', (why, pc, g.reg(3)), ('05', at['outer'], 10))
            # leaf gets 5 from middle(4), middle(5) in rounds 4, 5; middle(11 and 12) are later.
            logs = g.said.decode().splitlines()
            same('logs', [bool(re.match(rf'break \d+: {at["leaf"]:08x} leaf \(r3-r12 00000005 ', l)) for l in logs], [True] * 2)
            has('once is gone', t('breaks'), 'hit 2 times'); same('once', 'once' in t('breaks'), False)
            t('delete all'); same('breaks', t('breaks'), 'none\n')
            # A watchpoint that logs writes of one value only.
            t('watch w total 4 log go'); t('break outer once'); g.said = b''; g.go()
            logs = g.said.decode().splitlines(); total = word(g, at['total'])
            same('watch logs', len(logs), 4); has('watch log', logs[0], r'writes 4 at \w+ total, which held \w{8}: stw')
            t('disable all'); t('break outer once'); g.said = b''; g.go(); same('disabled', g.said, b'')
            t('delete all')
            # One at a time, a condition on a watchpoint, and all with a number.
            t('break leaf'); t('watch w total 4 if r3 == 0x7fffffff'); ids = re.findall(r'^ *(\d+)', t('breaks'), re.M)
            same('two', len(ids), 2)
            t('break outer'); t(f'disable {ids[0]}'); same('leaf is off', g.go()[1], at['outer'])
            t(f'enable {ids[0]}'); same('leaf is on', g.go()[1], at['leaf']); t(f'delete {ids[0]}'); same('leaf is gone', g.go()[1], at['outer'])
            t('delete all')
            # Stack, threads, registers.
            t('break leaf once'); g.go()
            has('bt', t('bt'), '^pc .* leaf$', r'^lr .* middle\+', r'^from .* outer\+', r'^from .* cmain\+')
            has('threads', t('threads'), r'^> \w+  running   16 .* leaf$', r'ready     15 .* leaf\+0x4$', r'waiting\*  14 .* leaf\+0x8$')
            has('thread', t(f'thread {at["threads"]:08x}'), r'^priority 16 \(own 16\)', r'^lr .* leaf'); has('bt thread', t(f'bt {at["threads"]:08x}'), r'^pc .* leaf$', 'outer')
            same('no thread', t('thread 81000000'), 'no thread at 81000000\n')
            regs = t('regs all')
            for k in (1, 3, 31): has('regs', regs, rf'r{k} +{g.reg(k):08x}')
            has('regs', regs, f'pc {g.reg(64):08x}', f'srr0 +{g.reg(112):08x}', 'f31')
            same('regs float', [n for n in range(32) if not re.search(rf'\bf{n}\b', t('regs float'))], [])
            # Memory.
            a = 0x81200000
            t(f'poke u16 {a:08x} 0xbeef'); t(f'poke f32 {a + 4:08x} -1.5'); t(f'poke f64 {a + 8:08x} 0.1'); t(f'poke s32 {a + 16:08x} -2'); t(f'fill {a + 32:08x} 5 0xab')
            same('poke', g.read(a, 38), struct.pack('>H2xfdi12x5s1x', 0xbeef, -1.5, 0.1, -2, b'\xab' * 5))
            has('mem', t(f'mem {a:08x} 32'), rf'^{a:08x}  beef0000 bfc00000 3fb99999 9999999a  \.\.\.\.')
            same('poke nowhere', t('poke u8 10 1'), 'no memory at 0000000a\n')
            same('fill nowhere', t('fill 0x10 9 1'), 'no memory at 00000010, or not enough\n')
            for q in ('ram', 'aram', 'tmem'): has('dump ' + q, t(f'dump {q} {f(q)}'), 'wrote')
            ram = open(f('ram'), 'rb').read()
            same('dump sizes', [os.path.getsize(f(q)) for q in ('ram', 'aram', 'tmem')], [0x1800000, 0x1000000, 0x100000])
            same('dump ram', ram[a - 0x80000000:a - 0x80000000 + 64], g.read(a, 64))
            t(f'dump {at["leaf"]:08x} 28 {f("part")}'); same('dump part', open(f('part'), 'rb').read(), g.read(at['leaf'], 28))
            # Devices.
            has('hw', t('hw VI_V'), rf'cc002000  VI_VERTICAL_TIMING +{0x0006:04x}'); t('hw VI_FB_LEFT_TOP 0x123400'); has('hw set', t('hw VI_FB_LEFT_TOP'), '00123400')
            has('hw none', t('hw nothing'), 'no register'); has('gfx', t('gfx bp GENMODE'), 'bp 00 +GENMODE +000000'); has('gfx cp', t('gfx cp VCD'), '^cp \\w+ +VCD'); has('gfx xf', t('gfx xf VIEWPORT'), 'xf 101f +VIEWPORT5')
            has('dsp', t('dsp 8000 1'), r"8000  0092 00ff  LRI         \$CR, #0x00ff")
            has('dis', t('dis hot 20'), '^hot:$', '^hot_loop:$', rf'xori +r3,r3,85', rf'bdnz +0x{at["hot_loop"]:08x} <hot_loop>')
            for q in ('nonsense', 'dis zork', 'delete 99', 'watch x', 'sym load /nowhere', 'state load /nowhere', 'poke u7 1 2', 'search < 1'):
                has(q, t(q), 'no |nothing|could not|watch r')
        report('debugger commands', not bad, f'{n} things looked at, {len(bad)} wrong {bad[:4]}')

    def searches():
        """The memory search against the same done here on dumps of memory."""
        import operator, random
        ops = {'=': operator.eq, '!=': operator.ne, '<': operator.lt, '<=': operator.le, '>': operator.gt, '>=': operator.ge}
        kinds = {'u8': 'B', 'u16': 'H', 'u32': 'I', 'u64': 'Q', 's8': 'b', 's16': 'h', 's32': 'i', 's64': 'q', 'f32': 'f', 'f64': 'd'}
        r, bad, n, base = random.Random(5), [], 0, 0x81300000
        with Gdb(gekko, dol) as g:
            for kind, c in kinds.items():
                size = struct.calcsize(c)
                for loose in ('', 'any '):
                    step = 1 if loose else size
                    span = 512 + (3 if loose else 0)
                    def fill(old=None):
                        b = bytearray(old or bytes(r.choice((0, 1, 127, 128, 255, 63, 192)) for _ in range(span)))
                        if old:
                            for _ in range(span // 3): b[r.randrange(span)] = r.randrange(256)
                        for k in range(0, span, 256): assert g.ask(f'M{base + k:x},{len(b[k:k + 256]):x}:' + b[k:k + 256].hex()) == 'OK'
                        return bytes(b)
                    old = fill()
                    left = list(range(0, span - size + 1, step))
                    said = g.tell(f'search new {kind} {loose}{base:08x} {span}')
                    if said != f'{len(left)} addresses\n': bad.append((kind, loose, 'new', said))
                    at_ = lambda b, k: struct.unpack_from('>' + c, b, k)[0]
                    for _ in range(4):
                        now = fill(old)
                        op = r.choice(list(ops))
                        given = None if r.random() < .5 else r.choice((0, 1, 3, 100)) if c not in 'fd' else r.choice((0, 1.5, -2))
                        left = [k for k in left if ops[op](at_(now, k), at_(old, k) if given is None else given) and not (op == '!=' and at_(now, k) != at_(now, k)) and not (op == '!=' and given is None and at_(old, k) != at_(old, k))]
                        old = now
                        g.tell(f'search {op}' + ('' if given is None else f' {given}'))
                        said = g.tell('search list 1000').splitlines()
                        n += 1
                        if said[0] != f'{len(left)} addresses' or [int(l[:8], 16) - base for l in said[1:]] != left: bad.append((kind, loose, op, given, said[0], len(left)))
            # And all of memory at once: what the program counts goes up.
            g.ask(f'Z0,{at["outer"]:x},4'); g.go()
            g.tell('search new u32'); g.go(); g.tell('search >'); g.go(); g.tell('search >')
            if f'{at["rounds"]:08x}' not in g.tell('search list 100'): bad.append('rounds')
            left = g.tell('search all'); again = g.tell('search all'); g.tell('search end')
            if left != again or 'no search' not in g.tell('search list'): bad.append(('all, end', left, again))
        report('debugger memory search', not bad, f'{n} searches of {len(kinds)} types, {len(bad)} wrong {bad[:3]}')

    def states():
        with Gdb(gekko, dol, *end) as g:
            f = os.path.join(tmp, 'db_state')
            g.ask(f'Z0,{at["outer"]:x},4')
            for _ in range(5): g.go()
            g.tell(f'state save {f}')
            def on(): return [(g.go()[1], g.ask('g')) for _ in range(5)]
            a = on()
            g.tell(f'state load {f}')
            b = on()
            g.tell(f'state load {f}'); g.ask(f'z0,{at["outer"]:x},4'); g.send('c')
            try: g.get()
            except (EOFError, OSError): pass
            g.p.wait(120)
            got = result(g.close())
        report('debugger states', a == b and got[:-1] == want[:-1], f'the same after going back: {a == b}, the program prints {"the same" if got[:-1] == want[:-1] else "OTHER THINGS"}')

    def maps():
        """Map files of every kind, signatures, and what is wrong with files that aren't any."""
        leaf, mid, out = at['leaf'], at['middle'], at['outer']
        head = '.text section layout\n  Starting        Virtual\n  address  Size   address\n  -----------------------\n'
        three = head + f'  00000000 00001c {leaf:08x}  1 .text \tgame.a one.c\n  00000000 00001c {leaf:08x}  4 leaf_ \tgame.a one.c\n  0000001c 000044 {mid:08x}  4 mid_(int) \tgame.a one.c\n' \
            f'  UNUSED   000044 ........ dropped game.a one.c\n  00000024 000000 {mid + 8:08x} inner (entry of mid_(int)) \tgame.a one.c\n\n.data section layout\n  00000000 000040 {at["cell"]:08x}  32 cell_ \tgame.a one.c\n'
        four = three.replace(f'{leaf:08x}  ', f'{leaf:08x} 00000100  ').replace(f'{mid:08x}  ', f'{mid:08x} 00000200  ').replace(f'{mid + 8:08x} ', f'{mid + 8:08x} 00000208 ').replace(f'{at["cell"]:08x}  ', f'{at["cell"]:08x} 00000300  ')
        two = f'.text section layout\n{leaf:08x} leaf_\n{mid:08x} mid_(int)\n'
        bad, n = [], 0
        with Gdb(gekko, dol) as g:
            g.ask(f'Z0,{out:x},4'); g.go()
            def load(text, more=''):
                f = os.path.join(tmp, 'db_map')
                open(f, 'wb').write(text if isinstance(text, bytes) else text.encode())
                g.tell('sym clear'); return g.tell(f'sym load {f}{more}')
            def named(a, right):
                nonlocal n
                n += 1
                got = g.tell(f'sym at {a:08x}').split(None, 1)[1].strip()
                if got != right: bad.append((hex(a), got, right))
            for text, k in ((three, 3), (four, 4), (two, 2)):
                load(text); named(leaf + 4, 'leaf_+0x4'); named(mid + 4, 'mid_(int)+0x4' if k != 2 else 'mid_(int)')if k != 2 else named(leaf, 'leaf_')
                if k != 2: named(mid + 8, 'mid_(int)::inner'); named(mid + 12, 'mid_(int)+0xc'); named(at['cell'] + 3, 'cell_+0x3'); named(mid + 0x44, 'no name')
            g.tell(f'sym save {os.path.join(tmp, "db_saved.map")}')
            load(three); g.tell(f'sym save {os.path.join(tmp, "db_saved.map")}'); again = open(os.path.join(tmp, 'db_saved.map')).read()
            load(again); named(leaf + 4, 'leaf_+0x4'); named(mid + 8, 'mid_(int)::inner'); named(at['cell'], 'cell_')
            # Of another version: only functions between two returns are taken.
            wrong = three.replace(f'{leaf:08x}  4', f'{leaf + 4:08x}  4')
            said = load(wrong, ' other'); named(leaf + 8, 'no name'); named(mid + 4, 'mid_(int)+0x4')
            # Found functions, and names by signatures: checked against the checksum as Dolphin computes it, done here.
            g.tell('sym clear'); found = g.tell('sym find'); named(leaf + 4, f'zz_{leaf:08x}_+0x4'); named(out, f'zz_{out:08x}_')
            def total(a, size):
                s = 0
                for (i,) in struct.iter_unpack('>I', g.read(a, size)):
                    op, x = i >> 26, 0
                    if op == 4: x = i & 0x3F; x |= i & 0x7C0 if x in (0, 8, 16, 21, 22) else 0
                    elif op in (7, 8, *range(10, 16)) or 32 <= op < 56: x = i & 0x3FF0000
                    elif op in (19, 31, 63): x = i & 0x7FF
                    elif op == 59: x = i & 0x3F; x |= i & 0x7C0 if x < 16 else 0
                    s = ((s << 17 | s >> 15) & 0xFFFFFFFF) ^ (i & 0xFC000000 | x)
                return s
            signs = struct.pack('<I', 2) + b''.join(struct.pack('<II128s', total(a, size), size, name) for a, size, name in ((leaf, 28, b'known_leaf'), (mid, 68, b'known_middle')))
            said = load(signs); named(leaf + 8, 'known_leaf+0x8'); named(mid, 'known_middle'); named(out, f'zz_{out:08x}_')
            f = os.path.join(tmp, 'db_saved.dsy'); g.tell(f'sym save {f}'); n += 1
            if sorted(open(f, 'rb').read()[4:][k * 136:k * 136 + 136] for k in range(2)) != sorted(signs[4:][k * 136:k * 136 + 136] for k in range(2)): bad.append('saved signatures')
            for junk in (b'', b'\x7fELF', b'\x7fELF' + bytes(60), os.urandom(5000), open(elf, 'rb').read()[:3000]): load(junk); g.tell('sym list')
        report('debugger symbols', not bad, f'{n} names, {len(bad)} wrong {bad[:3]}')

    def profile():
        """Runs, which are known, and cycles, which must add up to what the machine counted."""
        f = os.path.join(tmp, 'db_profile')
        with Gdb(gekko, dol) as g:
            g.tell(f'sym load {elf}'); g.tell(f'break middle go'); g.tell('break leaf if r3 >= 200')
            g.tell('delete all'); g.ask(f'Z0,{at["outer"]:x},4'); g.go()
            g.tell('profile on'); g.tell('profile clear')
            began = int(g.tell('cycles'))
            for _ in range(100): g.go()
            ran = int(g.tell('cycles')) - began
            g.tell(f'profile save {f}')
            rows = {l.split('\t')[0]: l.split('\t') for l in open(f).read().splitlines()[1:]}
            runs, cycles = int(rows[f'{at["hot_loop"]:08x}'][1]), sum(int(q[2]) for q in rows.values())
            name = rows[f'{at["hot_loop"]:08x}'][8]
            ms = sum(int(q[5]) for q in rows.values()) / 1e6
            g.tell('profile off'); g.go(); off = g.tell('profile list')
        ok = runs == 199 * 100 and 0.98 * ran < cycles <= ran and name == 'hot_loop' and ms > 0 and 'begins it' in off
        got = subprocess.run([gekko, dol, *map(str, end), '--profile', f, '--symbols', elf], capture_output=True, timeout=100)
        whole = {l.split('\t')[0]: int(l.split('\t')[1]) for l in open(f).read().splitlines()[1:]}
        same = result(got.stdout + got.stderr) == want
        report('block profiler', ok and same and whole[f'{at["hot_loop"]:08x}'] == 199 * 300, f'the hot loop ran {runs} times of {199 * 100}, {cycles} of {ran} cycles in blocks, {ms:.2f} ms; a whole run {"is the same with it" if same else "DIFFERS"}')

    def prompt():
        script = f'sym load {elf}\nbreak middle once\nc\nn\ns 3\nout\nregs pc\nbreak leaf once\nc\nout\ndis pc 1\nbreak outer once\nc\ns 3\nn\nregs pc\nq\n'
        out = subprocess.run([gekko, dol, '--debug'], input=script.encode(), capture_output=True, timeout=60).stdout.decode()
        # A loop that does nothing: time passes instruction by instruction, not to the next event at once.
        # The breakpoint is reached in translated code first, as nothing is skipped before there is any.
        spin = ''.join(f'poke u32 {0x81400000 + 4 * k:#x} {v:#x}\n' for k, v in enumerate((0x60000000, 0x48000000, 0, 0, 0x4800000D, 0x60000000, 0x4BFFFFF8, 0x7C832378, 0x4E800020)))
        spin += 'break 0x81400004\nprint pc=0x81400000\nc\nprint pc=0x81400010\n'
        spin = subprocess.run([gekko, dol, '--debug'], input=spin.encode() + b'cycles\ns 3000000\ncycles\nq\n', capture_output=True, timeout=60).stdout.decode()
        spun = [int(q) for q in re.findall(r'^(\d+)$', spin, re.M)]
        need = [rf'^breakpoint at {at["middle"]:08x}$', r'^middle\+0x4:$', r'^middle\+0x10:$', r'^pc \w+  outer\+0x1c$', r'^breakpoint at %08x$' % at['leaf'], r'^middle\+0x\w+:$']
        gone = [q for q in need if not re.search(q, out, re.M)]
        # `n` over a call: the instruction after it, whatever happens inside.
        last = re.findall(r'^pc (\w+)  outer\+0x(\w+)$', out, re.M)
        plain_ = subprocess.run([gekko, dol, '--debug', *map(str, end)], input=b'c\n', capture_output=True, timeout=60)
        same = [l for l in result(plain_.stdout + plain_.stderr) if l.startswith('BENCH')] == [l for l in want if l.startswith('BENCH')]
        report('the prompt', not gone and len(last) == 2 and same and len(spun) == 2 and spun[1] - spun[0] == 3000000, f'{len(need) - len(gone)} of {len(need)} things seen {gone}, stops in {last}, 3000000 steps in a loop take {spun[-1] - spun[0] if spun else None} cycles, the program prints {"the same" if same else "OTHER THINGS"}')

    def strangers():
        """What a web page can send here does nothing, and a debugger is let in after it."""
        with Gdb(gekko, dol) as g:
            g.ask('M81000000,4:01020304'); g.s.close()
            s = socket.create_connection(('127.0.0.1', g.port), 5)
            evil = b'$M81000000,4:ffffffff#' + b'%02x' % (sum(b'M81000000,4:ffffffff') & 255)
            s.sendall(b'POST / HTTP/1.1\r\nHost: x\r\n\r\n' + evil); s.settimeout(5)
            try: said = s.recv(100)
            except OSError: said = b''
            s.close()
            # Only this computer can connect, not others by the network's address of this one.
            probe = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); outside = ''
            try: probe.connect(('192.0.2.1', 9)); outside = probe.getsockname()[0]
            except OSError: pass
            probe.close()
            if outside and not outside.startswith('127.'):
                try: socket.create_connection((outside, g.port), 2).close(); said = b'let in from outside'
                except OSError: pass
            g.join(); left = g.read(0x81000000, 4)
        report('debugger and strangers', said == b'' and left == b'\1\2\3\4', f'answered {said}, memory has {left.hex()}')

    def fuzz():
        p = subprocess.run([gekko, dol, '--fuzz-debugger', '300000', '7'], capture_output=True, timeout=300)
        report('debugger packets with mistakes', p.returncode == 0 and b'fuzz ok' in p.stderr, p.stderr.decode('latin-1').strip()[-200:])
        # The first is that of Dolphin's own disassembler; objdump agreed to the second's but for what isn't in this processor.
        texts = re.search(rb'texts (\w+) (\w+)', p.stderr)
        report('disassembly of both processors', bool(texts) and texts.groups() == (b'4ce71219', b'f4161c0a'), f'{texts and texts[0].decode()}')

    def lldb():
        if not shutil.which('lldb'):
            print('--   lldb: not on this computer'); return
        with Gdb.__new__(Gdb) as g:
            g.p = subprocess.Popen([gekko, '--gdb', '0', dol], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            g.text = g.p.stderr.readline()
            port = re.search(rb'port (\d+)', g.text)[1].decode()
            script = [f'gdb-remote {port}', 'b leaf', 'c', 'bt', 'si', 'register read pc', 'breakpoint delete 1',
                      f'watchpoint set expression -w write -s 4 -- {at["cell"] + 8:#x}', 'c', 'register read pc', 'memory write 0x81000000 0x12 0x34', 'memory read -c 2 0x81000000', 'detach']
            out = subprocess.run(['lldb', '--no-lldbinit', '-b', *sum((['-o', q] for q in [f'target create {elf}'] + script), [])], capture_output=True, text=True, timeout=120).stdout
        # lldb itself steps over the access, to show what it changed.
        need = ['stop reason = breakpoint 1.1', f'frame #0: {at["leaf"]:#x}', '`middle + 28', f'pc = {at["leaf"] + 4:#x}', 'stop reason = watchpoint 1', f'pc = {at["store_4"] + 4:#x}', '0x81000000: 12 34', 'detached']
        gone = [q for q in need if q not in out]
        if gone: print(out)
        report('a session with lldb', not gone, f'{len(need) - len(gone)} of {len(need)} things seen {gone}')

    return dict(packets=packets, fuzz=fuzz, lldb=lldb, undisturbed=undisturbed, breakpoints=breakpoints, stepping=stepping, watchpoints=watchpoints,
                accesses=accesses, overwritten=overwritten, commands=commands, searches=searches, states=states, maps=maps, profile=profile, prompt=prompt, strangers=strangers)

def check(gekko, here, tmp, report, only=(), quick=False):
    # One at a time on a computer, as other checks that use ports do.
    turn = open(os.path.join(tempfile.gettempdir(), 'dolphin-blood-ports.lock'), 'w')
    fcntl.flock(turn, fcntl.LOCK_EX)
    for name, run in checks(gekko, here, tmp, report).items():
        if only and name not in only: continue
        if quick and name == 'lldb': continue
        try: run()
        except (OSError, EOFError, AssertionError, subprocess.TimeoutExpired, IndexError, KeyError, ValueError, TypeError) as e: report('debugger ' + name, False, f'{type(e).__name__}: {e}')
    turn.close()

# Mistakes that some check has to notice: file, what is there, what to put instead.
MISTAKES = [
    ('jit', 'if j.stops.len() != 0 && j.stops.contains(at) {', 'if false {'),
    ('db', 'd.pass = db_stop_at(d, pc) || d.why is .Watch { .. } && d.told == pc', 'd.pass = false'),
    ('db', 'if d.steps == 0 && d.level is .None && !db_armed(d) { sp_skip', 'if true { sp_skip'),
    ('db', '(i & 1) != 0 { n += 1 }', '(i & 1) != 0 { n += 0 }'),
    ('db', 'put(c, O_FLUSH, 1) // it may be code', ''),
    ('db', '|| d.watches[k].at - ea < n)', ')'),
    ('db', '46 => return (DB_READ, ea_d(c, i), (32 - rd(i)) * 4)', '46 => return (DB_READ, ea_d(c, i), 4)'),
    ('db', 'if one { n } else { n * 2 }', 'n'),
    ('db', 'return ps1b(c, n - 143)', 'return ps0b(c, n - 143)'),
    ('db', '&& db_true(d, c, d.stops[k].cond)', ''),
    ('db_gdb', 'if sum != good { continue }', ''),
    ('db_gdb', 'if !d.met && b[0] != 36', 'if false && b[0] != 36'),
    ('db_prof', 'e(mut j, 0x9100_0442) // add x2, x2, #1', 'e(mut j, 0x9100_0842)'),
    ('db_prof', 'e(mut j, a64.r3(a64.SUB, 2, 2, DOWN))', ''),
    ('db_expr', '(7, "<<")', '(9, "<<")'),
    ('db_ppc', '(31, 40, 9, "subf", "rAB", 3)', '(31, 40, 9, "subf", "rBA", 3)'),
    ('db_sym', 'sum << 17 & 0xFFFE_0000 | sum >> 15', 'sum << 15 & 0xFFFF_8000 | sum >> 17'),
    ('db_sym', 'while last > k + 11 && w[last - 1] != 41', 'while last > k + 12 && w[last - 1] != 40'),
    ('db_cmd', '">=" => 5,', '">=" => 4,'),
    ('db_cmd', 'if !std.sys.Stdio.is_tty(0) || !db_typed(0) { return }', 'if !db_typed(0) { return }'),
]
def mistakes(only=()):
    """Builds each of these in a copy of the sources and wants a check to fail. About half a minute each."""
    here = os.path.dirname(os.path.abspath(__file__))
    top = os.path.join(tempfile.mkdtemp(), 'copy')
    shutil.copytree(os.path.join(here, '..'), top, ignore=shutil.ignore_patterns('.git', 'out', '*.iso', '*.rvz'), symlinks=True)
    missed = 0
    for n, (name, there, instead) in enumerate(MISTAKES):
        if only and str(n) not in only: continue
        f = os.path.join(top, 'core', 'src', name + '.blood')
        text = open(f).read()
        assert text.count(there) == 1, (name, there, text.count(there))
        open(f, 'w').write(text.replace(there, instead))
        exe = os.path.join(top, 'gekko')
        built = subprocess.run(['blood', 'build', 'gekko.main', '--release', '--lto', 'thin', '-o', exe], cwd=top, capture_output=True, text=True)
        assert built.returncode == 0, (there, built.stdout[-500:] + built.stderr[-1500:])
        bad = []
        check(exe, here, tempfile.mkdtemp(), lambda what, ok, text: ok or bad.append(what), quick=True)
        open(f, 'w').write(text)
        missed += not bad
        print(f"{'ok  ' if bad else 'FAIL'} {n} {name}: {instead or 'without ' + there}: {', '.join(bad) or 'NOBODY NOTICED'}", flush=True)
    print(f'{missed} mistakes missed')
    return missed

if __name__ == '__main__':
    if sys.argv[1:2] == ['--mistakes']: sys.exit(1 if mistakes(sys.argv[2:]) else 0)
    here = os.path.dirname(os.path.abspath(__file__))
    bad = []
    def report(name, ok, text):
        if not ok: bad.append(name)
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {text}", flush=True)
    check(os.environ.get('GEKKO', os.path.join(here, '..', 'out', 'gekko')), here, tempfile.mkdtemp(), report, sys.argv[1:])
    sys.exit(1 if bad else 0)
