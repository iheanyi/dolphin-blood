"""Checks of netplay (core/src/np*.blood), called by check.py; `check_np.py` alone runs only these.

Players are processes on this computer that reach each other through `Line`, which delays what it passes on. Lost packets
can't be made without the system's help, so it does what TCP makes of one: everything behind it comes late."""
import fcntl, os, random, re, socket, struct, subprocess, sys, tempfile, threading, time
from check_pe import gci

HOST, LINE = 26411, 26412

class Line(threading.Thread):
    """Passes connections on, `delay` seconds later and up to `jitter` more, in pieces of any size. One piece in a hundred
    times `loss` is lost and sent again after a quarter of a second. After `spoil` bytes to the host, it changes some."""
    def __init__(self, delay=0, jitter=0, loss=0, spoil=None, seed=1):
        super().__init__(daemon=True)
        self.delay, self.jitter, self.loss, self.spoil, self.random = delay, jitter, loss, spoil, random.Random(seed)
        self.lost = self.passed = 0
        self.door = socket.create_server(('127.0.0.1', LINE))
        self.start()
    def close(self):
        try: self.door.shutdown(socket.SHUT_RDWR)
        except OSError: pass
        self.door.close()
    def run(self):
        while True:
            try: a = self.door.accept()[0]
            except OSError: return
            try: b = socket.create_connection(('127.0.0.1', HOST))
            except OSError: a.close(); continue
            for s in a, b: s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            for x, y, up in (a, b, True), (b, a, False): threading.Thread(target=self.carry, args=(x, y, up), daemon=True).start()
    def carry(self, x, y, up):
        waiting, more = [], threading.Condition()
        def out():
            while True:
                with more:
                    while not waiting: more.wait()
                    due, b = waiting.pop(0)
                time.sleep(max(0, due - time.time()))
                if b is None: break
                try: y.sendall(b)
                except OSError: return
            try: y.shutdown(socket.SHUT_WR)
            except OSError: pass
        threading.Thread(target=out, daemon=True).start()
        due, n = 0, 0
        while True:
            try: b = x.recv(self.random.choice([1, 3, 50, 1000, 65536]))
            except OSError: b = b''
            due = max(due, time.time() + self.delay + self.random.random() * self.jitter)
            if self.random.random() * 100 < self.loss: due += .25; self.lost += 1
            n += len(b)
            self.passed += len(b)
            if up and self.spoil and n > self.spoil and b: b = self.random.randbytes(len(b))
            with more:
                waiting.append((due, b or None))
                more.notify()
            if not b: return

def check(gekko, here, tmp, report):
    dol = lambda name: os.path.join(here, name)
    here_again = [0]
    def trail(): here_again[0] += 1; return os.path.join(tmp, f'np{here_again[0]}')
    class Player:
        def __init__(self, *args, file='padtest.dol'):
            self.trail = trail()
            self.p = subprocess.Popen([gekko, '--netplay', '--trail', self.trail, *map(str, args), dol(file)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        def end(self):
            try: self.said = self.p.communicate(timeout=240)[0].decode('latin-1')
            except subprocess.TimeoutExpired:
                self.p.kill()
                self.said = self.p.communicate()[0].decode('latin-1') + '\nstopped after four minutes'
            self.code = self.p.returncode
            self.hashes = open(self.trail).read().split('\n')[:-1] if os.path.exists(self.trail) else []
            m = re.search(r'state (\d+)', self.said)
            self.state = m and m[1]
            return self
    def host(*args, **more):
        p = Player('--host', HOST, *args, **more)
        for _ in range(500):
            # Asking whether the port is taken doesn't connect to it.
            s = socket.socket()
            s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            try: s.bind(('0.0.0.0', HOST))
            except OSError: return p
            finally: s.close()
            if p.p.poll() is not None: return p
            time.sleep(.02)
        return p
    def join(*args, port=HOST, **more): return Player('--join', f'127.0.0.1:{port}', *args, **more)
    def alike(*players): return len(players[0].hashes) > 0 and all(p.hashes == players[0].hashes and p.state == players[0].state and p.state for p in players)
    A, B, X, START = '01008080', '02008080', '04008080', '10008080'

    # One machine first. What the GPU answers may not reach the game, whichever draws; the last program asks 6,550 times.
    for file, fields in ('pgdraw.dol', 600), ('peektest.dol', 1500):
        got = {}
        for r in ['gl-fast', 'gl-fast --scale 3', 'vulkan-fast'] + ['metal-fast', 'metal-fast --scale 2'] * (sys.platform == 'darwin'):
            p = Player('--alone', '--fields', fields, '--renderer', *r.split(), file=file).end()
            if 'no usable' not in p.said: got[r] = p
        asked = [int(re.search(r'asked (\d+)', p.said)[1]) for p in got.values() if p.state]
        report(f'one machine for every GPU, {file[:-4]}', len(got) > 1 and min(asked, default=0) > 50 and alike(*got.values()), f'{fields} fields with {", ".join(got)}; asked {asked[:1]} times')
    # Without a GPU it gets its answers, which are the same for any number of threads and with the interpreter.
    got = [Player('--alone', '--fields', 600, *how, file='pgdraw.dol').end() for how in (['--threads', 0], ['--threads', 1], ['--threads', 3])]
    report('one machine without a GPU, 0, all and 3 threads', alike(*got), f'{len(got[0].hashes)} fields')

    turn = open(os.path.join(tempfile.gettempdir(), 'dolphin-blood-ports.lock'), 'w')
    fcntl.flock(turn, fcntl.LOCK_EX)

    # Two players on a bad line. The buttons have to have arrived: without them the machine is another one.
    line = Line(.03, .02, 1)
    a = host('--fields', 1500, '--press', 60, 20, A, '--press', 700, 9, X, '--reset', 1200, '--stop-at', 500, 300)
    b = join('--fields', 1500, '--press', 90, 20, B, '--press', 710, 9, START, '--stop-at', 900, 200, '--slow', 2, port=LINE).end()
    a.end()
    line.close()
    quiet = Player('--alone', '--fields', 1500).end()
    delay = re.search(r'delay (\d+)', a.said)
    report('netplay on a bad line', a.code == b.code == 0 and alike(a, b) and len(a.hashes) == 1500 and a.state != quiet.state and line.lost > 5,
           f'1500 fields the same, delay {delay and delay[1]}, 30 to 50 ms each way, {line.lost} packets late' if alike(a, b) else a.said[-400:] + b.said[-400:])
    report('pausing is told', 'stopped the game for a moment' in a.said and 'stopped the game for a moment' in b.said and 'goes on' in a.said, '')

    # Four, one of whom has nothing to press and one of whom leaves; the host has the last port, and no two draw alike.
    line = Line(.01, .01, .5, seed=2)
    fast = ['gl-fast', 'vulkan-fast' if 'vulkan-fast' in got_gpu(gekko, dol) else 'gl-fast', 'metal-fast' if sys.platform == 'darwin' else 'gl-fast', 'gl-fast']
    a = host('--fields', 900, '--players', 4, '--ports', '1,2,-,0', '--press', 100, 30, A, '--renderer', fast[0], '--name', 'Ada', '--chat', 'hello')
    others = [join('--fields', n, '--press', 100 + 20 * k, 30, w, '--renderer', fast[k + 1], '--scale', k + 1, '--name', f'P{k}', port=q) for k, (n, w, q) in enumerate([(900, B, LINE), (400, X, HOST), (900, START, LINE)])]
    for p in [a, *others]: p.end()
    line.close()
    stay, gone = sorted([a, *others], key=lambda p: -len(p.hashes))[:3], [p for p in others if len(p.hashes) == 400]
    good = all(p.code == 0 for p in [a, *others]) and alike(*stay) and len(gone) == 1 and gone[0].hashes == a.hashes[:400] and len(a.hashes) == 900
    report('four players, one leaves', good and 'P1 left' in a.said + others[0].said, f'900 and 400 fields the same with {", ".join(fast)}' if good else '\n'.join(p.said[-300:] for p in [a, *others]))

    # A byte of memory that changes on one machine shows within 64 fields, to both and with the same number.
    a, b = host('--fields', 600), join('--fields', 600, '--plant', 200)
    said = [re.search(r'Out of step with \w+ at field (\d+)', p.end().said) for p in (a, b)]
    first = next((k for k, (x, y) in enumerate(zip(a.hashes, b.hashes)) if x != y), None)
    report('a desync is noticed', None not in said and a.code == b.code == 5 and said[0][1] == said[1][1] == str(first) and 200 <= first < 264, f'planted after field 200, told at {said[0] and said[0][1]}')

    # The host's card for all, and nobody's own files touched.
    saves, cards = [os.path.join(tmp, f'npsaves{k}') for k in range(2)], []
    for k, d in enumerate(saves):
        os.makedirs(d)
        r = random.Random(k)
        card = bytearray(b'\xff' * 0x80000)
        card[:0x9000], card[0x20000:0x21000] = r.randbytes(0x9000), r.randbytes(0x1000)
        for name, data in ('card-a.raw', card), ('sram.raw', r.randbytes(0x44)), ('devices.txt', b'slot-b = mic\n'): open(os.path.join(d, name), 'wb').write(data)
    def files(d): return {n: open(os.path.join(d, n), 'rb').read() for n in sorted(os.listdir(d)) if os.path.isfile(os.path.join(d, n))}
    before = [files(d) for d in saves]
    pads = ['--fields', 900]
    a = host(*pads, '--saves', saves[0], '--card-a', os.path.join(saves[0], 'card-a.raw'), '--sram', os.path.join(saves[0], 'sram.raw'), file='iotest.dol')
    b = join(*pads, '--saves', saves[1], file='iotest.dol').end()
    a.end()
    copies = [files(os.path.join(d, 'netplay')) if os.path.isdir(os.path.join(d, 'netplay')) else {} for d in saves]
    report('cards', alike(a, b) and before == [files(d) for d in saves] and copies[0] == copies[1] and list(copies[0]) == ['card-a.raw'] and copies[0]['card-a.raw'] != before[0]['card-a.raw'],
           'written to by the game in copies of the host\'s that are the same for both; everybody\'s own files are as before')

    # Who can't take part is told so.
    said = []
    for args, file in (['--fields', 9], 'pgtest.dol'), (['--fields', 9, '--renderer', 'gl-fast'], 'padtest.dol'):
        a = host('--fields', 9)
        said.append(join(*args, file=file).end())
        a.p.kill(); a.end()
    report('players who don\'t fit', [p.code for p in said] == [4, 4] and 'not the same as yours' in said[0].said and 'without the GPU' in said[1].said, '')

    # Noise, half a message, one that is far too long, silence and too many of all of them; then somebody joins.
    a = host('--fields', 300)
    r, held = random.Random(5), []
    for k in range(300):
        try: s = socket.create_connection(('127.0.0.1', HOST), timeout=2)
        except OSError: continue
        noise = [r.randbytes(r.randrange(1, 3000)), b'\x01\x20', b'\x01\xff\xff\xff' + b'x' * 5000, b'\x07\x10\x80\x00' + b'\0' * 9000, b'\x01\x06\0\0DBNP\x09\0', b''][k % 6]
        try: s.sendall(noise)
        except OSError: pass
        if k % 7 == 0: held.append(s)
        else: s.close()
    alive = a.p.poll() is None
    for s in held: s.close()
    time.sleep(.5)
    b = join('--fields', 300).end()
    a.end()
    report('noise on the port', alive and a.code == b.code == 0 and alike(a, b), '300 connections of it, then a game')

    # A player whose messages turn to noise during the game is gone from it, and the host plays on.
    line = Line(spoil=9000, seed=4)
    a = host('--fields', 900)
    b = join('--fields', 900, port=LINE)
    a.end(); b.end()
    line.close()
    report('noise from a player', a.code == 0 and 'makes no sense' in a.said and len(a.hashes) == 900 and b.code != -9, 'who is then taken out')
    # Nobody can listen in on a game that has begun, or join it: the port is closed.
    a, b = host('--fields', 4000), join('--fields', 4000, '--slow', 3)
    time.sleep(3)
    try: socket.create_connection(('127.0.0.1', HOST), timeout=1).close(); shut = False
    except OSError: shut = b.p.poll() is None and a.p.poll() is None
    # One that is killed is noticed as well.
    b.p.kill(); b.end(); a.end()
    report('port closed during the game, and a player who is killed', shut and a.code == 0 and 'left' in a.said and len(a.hashes) == 4000, 'the other plays on' if shut else a.said[-300:])

    # The Mac app, in windows: hosting with the menu, typing an address with a gamepad's buttons, chatting and pausing during
    # the game, and the same picture at the end. Nobody's own cards or console settings are written.
    app = os.path.join(here, '..', 'out', 'desktop')
    if os.path.exists(app):
        UP, DOWN, LEFT, RIGHT, SOUTH, START, F1, keys = 1011, 1012, 1013, 1014, 1000, 1006, 58, '1234567890.:'
        joins, at = [DOWN, SOUTH], 0
        for ch in f'127.0.0.1:{HOST}':
            to = keys.index(ch)
            joins += [RIGHT if to > at else LEFT] * abs(to - at) + [SOUTH]
            at = to
        # First tenths of a second, then fields, then tenths since the menu opened.
        plays = [(20, SOUTH), (300, F1), (3, DOWN), (5, SOUTH), (8, SOUTH), (12, START), (15, UP), (17, SOUTH)], [(5 + k, key) for k, key in enumerate(joins + [START, SOUTH])]
        def apps(dirs, plays, fields, file):
            pair, said, shots = [], [], []
            for d, name, press in zip(dirs, ('Ada', 'Bob'), plays):
                open(os.path.join(d, 'netplay.ini'), 'w').write(f'[Netplay]\nAddress = 127.0.0.1:{HOST}\nPort = {HOST}\nName = {name}\n' if fields == 900 else f'[Netplay]\nPort = {HOST}\nName = {name}\n')
                pair.append(subprocess.Popen([app, '--renderer', 'software', '--saves', d, '--netplay', '--players', '2', '--shot', os.path.join(d, 'shot.bmp'), str(fields), *(x for p in press for x in ('--key', str(p[0]), str(p[1]))), dol(file)],
                                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env={**os.environ, 'SDL_AUDIO_DRIVER': 'dummy'}))
            for p in pair:
                try: said.append(p.communicate(timeout=90)[0].decode('latin-1'))
                except subprocess.TimeoutExpired: p.kill(); said.append(p.communicate()[0].decode('latin-1') + 'stopped after 90 s')
            for d in dirs: shots.append(open(os.path.join(d, 'shot.bmp'), 'rb').read() if os.path.exists(os.path.join(d, 'shot.bmp')) else b'')
            return said, shots
        # Everybody has saves already: cards as files, and one of the host's as a folder.
        def owned(d): return {n: b for n, b in ((os.path.relpath(os.path.join(at, n), d), open(os.path.join(at, n), 'rb').read()) for at, _, names in os.walk(d) for n in names) if n not in ('netplay.ini', 'shot.bmp', 'log.txt') and not n.startswith('netplay/')}
        def changed(was, d): return sorted(n for n in {**was, **owned(d)} if was.get(n) != owned(d).get(n))
        def used(d): return files(os.path.join(d, 'netplay', 'program')) if os.path.isdir(os.path.join(d, 'netplay', 'program')) else {}
        def seeded(k, folder=False):
            d = os.path.join(tmp, f'npapp{k}')
            os.makedirs(d)
            for name in ('card-a.raw', 'card-b.raw', 'sram.raw'): open(os.path.join(d, name), 'wb').write(before[k % 2]['sram.raw' if name == 'sram.raw' else 'card-a.raw'])
            if folder:
                open(os.path.join(d, 'devices.txt'), 'w').write('slot-a = folder\n')
                os.makedirs(os.path.join(d, 'card-a'))
                open(os.path.join(d, 'card-a', 'mine.gci'), 'wb').write(gci('GZZE01', b'a save', 3, 5))
            return d
        dirs = [seeded(0, True), seeded(1)]
        mine = [owned(d) for d in dirs]
        said, shots = apps(dirs, plays, 600, 'gxSprites.dol')
        new = [changed(m, d) for m, d in zip(mine, dirs)]
        kept = new == [[], []] and len(mine[0]) == 5
        good = shots[0] == shots[1] != b'' and 'Ada stopped the game' in said[1] and 'Ada: A' in said[1] and 'Ada goes on' in said[1] and 'Out of step' not in ''.join(said) and kept
        first = [used(d) for d in dirs]
        report('netplay in the Mac app', good, 'an address typed with a gamepad, chat, a pause, and the same picture after 600 fields' if good else f'{new} ' + ' / '.join(x[-300:] for x in said))

        dirs = [seeded(2, True), seeded(3)]
        mine = [owned(d) for d in dirs]
        said, shots = apps(dirs, ([(20, SOUTH)], [(38, DOWN), (42, SOUTH), (48, START), (52, SOUTH)]), 900, 'iotest.dol')
        new, copies = [changed(m, d) for m, d in zip(mine, dirs)], [used(d) for d in dirs]
        kept = new == [[], []] and len(mine[0]) == 5
        # The save in the host's folder was on the first game's card for both; the second game writes all over its card.
        good = kept and first[0] == first[1] and gci('GZZE01', b'a save', 3, 5)[0x40:] in first[0].get('card-a.raw', b'') \
            and copies[0] == copies[1] and copies[0].get('card-a.raw', b'') not in (b'', first[0]['card-a.raw']) and 'Out of step' not in ''.join(said)
        report('nobody\'s own saves are written by the Mac app', good, f'{len(mine[0])} and {len(mine[1])} files as before, a folder of saves among them; the games had copies' if good else f'{new} {[sorted(x) for x in copies]} ' + ' / '.join(x[-300:] for x in said))
    turn.close()

    # Two versions of the emulator don't fit together, so netplay has to know its own.
    manifest = re.search(r'versionName="([^"]+)"', open(os.path.join(here, '..', 'android', 'AndroidManifest.xml')).read())[1]
    own = re.search(r'NP_VERSION: str = "([^"]+)"', open(os.path.join(here, '..', 'core', 'src', 'np_wire.blood')).read())[1]
    report('netplay knows its version', manifest == own, own)

def got_gpu(gekko, dol):
    p = subprocess.run([gekko, '--netplay', '--alone', '--fields', '1', '--renderer', 'vulkan-fast', dol('pgtest.dol')], capture_output=True)
    return [] if b'no usable' in p.stderr else ['vulkan-fast']

if __name__ == '__main__':
    here = os.path.dirname(os.path.abspath(__file__))
    failed = []
    def report(name, ok, text):
        if not ok: failed.append(name)
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {text}", flush=True)
    check(os.path.join(here, '..', 'out', 'gekko'), here, tempfile.mkdtemp(), report)
    sys.exit(1 if failed else 0)
