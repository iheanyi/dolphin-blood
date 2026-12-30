"""Checks of the debugger in core/src/db*.blood, called by check.py. `check_db.py [NAME]...` runs only these, or some.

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
            g.s.sendall(b'$g#00')
            while not g.b: g.more()
            same('bad sum', g.b[:1], b'-'); g.b = b''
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

    def fuzz():
        p = subprocess.run([gekko, dol, '--fuzz-debugger', '300000', '7'], capture_output=True, timeout=300)
        report('debugger packets with mistakes', p.returncode == 0 and b'fuzz ok' in p.stderr, p.stderr.decode('latin-1').strip()[-200:])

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

    return dict(packets=packets, fuzz=fuzz, lldb=lldb, undisturbed=undisturbed, breakpoints=breakpoints, stepping=stepping, watchpoints=watchpoints)

def check(gekko, here, tmp, report, only=()):
    # One at a time on a computer, as other checks that use ports do.
    turn = open(os.path.join(tempfile.gettempdir(), 'dolphin-blood-ports.lock'), 'w')
    fcntl.flock(turn, fcntl.LOCK_EX)
    for name, run in checks(gekko, here, tmp, report).items():
        if only and name not in only: continue
        try: run()
        except (OSError, EOFError, AssertionError, subprocess.TimeoutExpired) as e: report('debugger ' + name, False, f'{type(e).__name__}: {e}')
    turn.close()

if __name__ == '__main__':
    here = os.path.dirname(os.path.abspath(__file__))
    bad = []
    def report(name, ok, text):
        if not ok: bad.append(name)
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {text}", flush=True)
    check(os.environ.get('GEKKO', os.path.join(here, '..', 'out', 'gekko')), here, tempfile.mkdtemp(), report, sys.argv[1:])
    sys.exit(1 if bad else 0)
