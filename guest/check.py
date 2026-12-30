#!/usr/bin/env python3
"""Runs the test programs and compares them with what Dolphin (66d5cd2, LLE sound, software renderer) gave.
The DSP is interpreted (--dsp lle) except where noted.

guest/ref holds Dolphin's own output, except for sound.txt and state.txt: those are hashes of our output, the
first of runs whose samples were compared with Dolphin's, the second only to notice a change."""
import collections, gzip, hashlib, os, random, re, struct, subprocess, sys, tempfile, zlib
here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, here)
import check_db, check_np, check_pe, mkwia, speakers
gekko = os.path.join(here, '..', 'out', 'gekko')
# Sample programs of devkitPro and others, which aren't in the repository.
samples = [n + '.dol' for n in ('snd_mp3player', 'snd_oggplayer', 'snd_modplay', 'acube', 'lesson06', 'texturetest', 'triangle', 'gxSprites')]
absent = [n for n in samples if not os.path.exists(os.path.join(here, n))]
if absent: sys.exit(f'Missing from guest/: {", ".join(absent)}. In a new worktree, copy them from the main one.')
tmp = tempfile.mkdtemp()
failed = False

def report(name, ok, text):
    global failed
    failed |= not ok
    print(f"{'ok  ' if ok else 'FAIL'} {name}: {text}", flush=True)

def finish(command, env, idle=300, pass_fds=()):
    """Runs a command to its end, but stops one whose threads all sleep: no CPU time used for `idle` seconds."""
    p = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=env, pass_fds=pass_fds)
    used, still = '', 0
    while True:
        try:
            out, err = p.communicate(timeout=30)
            return subprocess.CompletedProcess(command, p.returncode, out, err)
        except subprocess.TimeoutExpired:
            now = subprocess.run(['ps', '-o', 'time=', '-p', str(p.pid)], capture_output=True, text=True).stdout
            still = still + 30 if now == used else 0
            used = now
            if still >= idle:
                p.kill()
                p.communicate()
                sys.exit(f'HUNG {" ".join(command)}: no CPU time used for {idle} seconds')


def run(*args, dsp='lle', vk='', pass_fds=(), **more):
    env = {**os.environ, 'GEKKO_VK': vk, **more}
    # Where Homebrew has Vulkan's validation layers. macOS doesn't pass DYLD_LIBRARY_PATH on to Python.
    layers = '/opt/homebrew/opt/vulkan-validationlayers'
    if 'validate' in vk and os.path.isdir(layers): env = {'VK_LAYER_PATH': layers + '/share/vulkan/explicit_layer.d', 'DYLD_LIBRARY_PATH': layers + '/lib', **env}
    p = finish([gekko, '--dsp', dsp, *map(str, args)], env, pass_fds=pass_fds)
    return p.stdout.decode('latin-1') + p.stderr.decode('latin-1')

def dol(name): return os.path.join(here, name)
def ref(name): return gzip.open(os.path.join(here, 'ref', name), 'rt', encoding='latin-1').read()

def bench(text):
    return {m[1]: int(m[2], 16) for m in re.finditer(r'BENCH ([a-z]+[0-9a-f]{4}) ([0-9a-f]{8})', text)}

def compare(name, want, got, known=(), slack=0):
    """d, s, l and h are results; t (and h, a count of polls, for iotest) are times in ticks."""
    a, b = bench(want), bench(got)
    results = [k for k in a if k[0] in 'dsl']
    bad = [k for k in results if a[k] != b.get(k)]
    times = [abs(a[k] - b[k]) for k in a if k[0] in 'th' and k in b]
    near = sum(t <= 10 for t in times)
    report(name, len(results) > 0 and set(bad) <= set(known) and len(times) - near <= slack,
           f"{len(results)} results, {len(bad)} differ {sorted(set(bad) - set(known))[:6]}; {len(times)} timings, {near} within 10 ticks")
    return bad

def cards():
    out = []
    for n in 'ab':
        r = random.Random(n)
        b = bytearray(b'\xff' * 0x80000)
        b[:0x3000] = r.randbytes(0x3000)
        out.append(os.path.join(tmp, f'card_{n}.raw'))
        open(out[-1], 'wb').write(b)
    return out

def lines(text):
    return {m[1]: m[2] for m in re.finditer(r'(?m)^(?:BENCH )?([cztxb][0-9a-f]{3}) +([0-9a-f]{8})', text)}

def stored(name, key, value, update):
    path = os.path.join(here, 'ref', name)
    have = dict(l.split() for l in open(path)) if os.path.exists(path) else {}
    if update: have[key] = value; open(path, 'w').write(''.join(f'{k} {v}\n' for k, v in sorted(have.items())))
    return have.get(key) == value

def heard(wav, frames=200000):
    b = open(wav, 'rb').read()[44:]
    first = next((i for i in range(0, len(b), 4) if any(b[i:i + 4])), 0)
    return hashlib.sha256(b[first:first + frames * 4]).hexdigest() if len(b) >= first + frames * 4 else 'short'

update = '--update' in sys.argv
for region in 'ntsc', 'pal':
    a, b = cards()
    got = run(*(['--pal'] if region == 'pal' else []), '--pad', '0508C080', '80DF994D', '--fields', 3000, '--card-a', a, '--card-b', b,
              '--sram', os.path.join(tmp, f'sram_{region}'), dol('iotest.dol'))
    # Three results depend on the time of day, and one timing on when the machine started.
    compare(f'devices, {region}', ref(f'io_{region}.txt.gz'), got, known=('d0164', 'd0165', 'd0166'), slack=1)
# Dolphin's interpreter: its translator gives one other sum (d005f).
compare('gather pipe aimed at memory', ref('gather.txt.gz'), run('--fields', 60, dol('gathertest.dol')))
# Seek times depend on where the last read ended to the nearest sector, hence the slack.
# The discs aren't in the repository, only the programs on them.
for args in [('disctest.dol', 'disctest.iso'), ('swaptest.dol', 'swap0.iso', 'E', '0'), ('swaptest.dol', 'swap1.iso', 'E', '1'), ('cheattest.dol', 'cheattest.iso', 'E'), ('cardtest.dol', 'cardtest.iso', 'E'), ('pgtest.dol', 'pgtest.iso', 'E')] + [('boottest.dol', f'boot{r}.iso', r) for r in 'EJP']:
    subprocess.run([sys.executable, 'mkdisc.py', 'apploader.bin', *args], cwd=here, check=True, stdout=subprocess.DEVNULL)
compare('disc', ref('disc.txt.gz'), run(dol('disctest.iso')), slack=20)
purged = os.path.join(tmp, 'purge.wia')
open(purged, 'wb').write(mkwia.build(open(dol('disctest.iso'), 'rb').read()))
compare('disc, purged image', ref('disc.txt.gz'), run(purged), slack=20)
swap = ['--fields', 6000, '--resets', 1, '--disc2', dol('swap1.iso')]
whole = run(*swap, dol('swap0.iso'))
compare('two discs', ref('swap.txt.gz'), whole, slack=8)
state = os.path.join(tmp, 'swap.state')
for field, what in (200, 'lid open'), (450, 'second disc'):
    run('--save-state', state, field, *swap, dol('swap0.iso'))
    rest = bench(run('--load-state', state, *swap, dol('swap0.iso')))
    report('state with the ' + what, len(rest) > 100 and rest == {k: v for k, v in bench(whole).items() if k in rest}, f'{len(rest)} results after loading')

for f in 'boottest.dol', 'bootE.iso', 'bootJ.iso', 'bootP.iso':
    compare('start of ' + f, ref(f[:-4] + '.txt.gz'), run('--fields', 400, dol(f)))
compare('start in French', ref('boot_french.txt.gz'), run('--fields', 400, '--language', 2, dol('bootP.iso')))
compare('start with a component cable', ref('boot_component.txt.gz'), run('--fields', 400, '--component', dol('bootE.iso')))
compare('Action Replay and Gecko codes', ref('cheats.txt.gz'), run('--fields', 200, '--cheats', dol('cheattest.ini'), dol('cheattest.iso')))
# Settings and patches: one program as the disc of several games. With 1, a file of the player's changes things.
# Of ps_sum1, Dolphin's translator describes the wrong half; its interpreter and we don't.
half = [f'd{m}0b{k}' for m in '4c' for k in '012389ab']
for part in ref('games.txt.gz').split('game ')[1:]:
    code, own = part.split()[:2]
    disc = os.path.join(tmp, code + '.iso')
    b = bytearray(open(dol('pgtest.iso'), 'rb').read()); b[:6] = code.encode(); open(disc, 'wb').write(b)
    compare(f'settings of {code}' + (" and the player's" if own == '1' else ''), part, run('--fields', 150, *(['--cheats', dol('pgtest.ini')] if own == '1' else []), disc),
            known=half if own == '1' or code == 'GM2E8P' else ())
# Settings about graphics: at a higher resolution, too, the game has to find what the console gives. The last four
# results of the mipmaps are of a picture that may be sharper, and the very last is the colour that pgdraw.ini gives.
want = ref('draw.txt.gz')
compare('pictures', want, run('--fields', 120, dol('pgdraw.dol')))
for how, scale in [('gl-fast', 2), ('vulkan-fast', 2)] + ([('metal-fast', 2), ('metal-fast', 3)] if sys.platform == 'darwin' else []):
    for who in 'gpu', 'cpu':
        draw = ['--fields', 120, '--renderer', how, '--scale', scale, dol('pgdraw.dol')]
        t = run(*draw, GEKKO_VERTICES=who)
        if 'no usable Vulkan' in t: continue
        a, got, off = bench(want), bench(run('--cheats', dol('pgdraw.ini'), *draw, GEKKO_VERTICES=who)), bench(t)
        bad, without = ({k for k in a if o.get(k) != a[k]} for o in (got, off))
        report(f'pictures, {how} at {scale}, vertices by the {who.upper()}', bad == {'d0212', 'd0213', 'd0214', 'd0215', 'd0300'} and got['d0300'] == 0xFF123456 and len(without) > 50, f'{len(a) - len(bad)} of {len(a)} as at the size of the console, {len(a) - len(without)} without the settings')
# All of the table at once. gamescheck.py compares it with Dolphin's files, which aren't here.
names = sorted(set(re.findall(r'(?m)^\s*\("([0-9A-Z]{1,6})(?:r\d+)?"', open(os.path.join(here, '..', 'core', 'src', 'pgdata.blood'), encoding='utf-8').read())))
t = run(*(x for n in names for x in ('--game', n.ljust(6, '0'))))
report('settings of every game', len(names) > 500 and stored('state.txt', 'games', hashlib.sha256(t.encode()).hexdigest(), update), f'{len(names)} games, same as before')
compare('graphics FIFO', ref('fifo.txt.gz'), run('--fields', 600, dol('fifotest.dol')), slack=8)

# Blank cards: text encoding by region, and a size that the game takes. Then a save in, out and refused twice.
def blank(name, code, *args):
    disc = os.path.join(tmp, code + '.iso')
    b = bytearray(open(dol(name), 'rb').read()); b[:6] = code.encode(); open(disc, 'wb').write(b)
    return run('--card-a', os.path.join(tmp, code + '.raw'), *args, '--fields', 2, disc)
def header(name):
    b = open(os.path.join(tmp, name), 'rb').read()
    return len(b) >> 17, b[0x22] << 8 | b[0x23], b[0x24] << 8 | b[0x25]
for name, code in ('bootE.iso', 'GZZE01'), ('bootJ.iso', 'GZZJ01'), ('bootE.iso', 'GDKE01'), ('bootJ.iso', 'GPXJ01'): blank(name, code)
got = [header(n) for n in ('GZZE01.raw', 'GZZJ01.jp.raw', 'GDKE01.251.raw', 'GPXJ01.jp.59.raw')]
report('blank cards', got == [(128, 128, 0), (128, 128, 1), (16, 16, 0), (4, 4, 1)], str(got))
r = random.Random(3)
gci = bytearray(b'GZZE01\xff\0' + b'a save'.ljust(32, b'\0') + r.randbytes(24)) + r.randbytes(5 * 0x2000)
gci[0x38:0x3A] = b'\0\5'
save = os.path.join(tmp, 'a.gci'); open(save, 'wb').write(gci)
first = blank('bootE.iso', 'GZZE01', '--import-save', save, '--export-saves', os.path.join(tmp, 'out'))
again = blank('bootE.iso', 'GZZE01', '--import-save', save)
back = bytearray(open(os.path.join(tmp, 'out0.gci'), 'rb').read()); back[0x36:0x38] = gci[0x36:0x38]
report('save in and out of a card', back == gci and 'could not add' not in first and 'could not add' in again, f'{len(back)} bytes')

check_pe.check(gekko, here, tmp, run, ref, bench, compare, report)
check_db.check(gekko, here, tmp, report)
check_np.check(gekko, here, tmp, report)

# What the apps know of a game before it runs: its code, disc number and title, whatever the image's format.
def gcz(b, size=0x4000):
    parts, table, at = [], [], 0
    for k in range(0, len(b), size):
        z, plain = zlib.compress(b[k:k + size]), b[k:k + size]
        table.append(at | (len(z) >= size) << 63)
        parts.append(plain if len(z) >= size else z)
        at += len(parts[-1])
    return struct.pack('<IIQQII', 0xB10BC001, 0, at, len(b), size, len(table)) + struct.pack(f'<{len(table)}Q', *table) + bytes(4 * len(table)) + b''.join(parts)
def ciso(b, size=0x200000):
    used = [any(b[k:k + size]) for k in range(0, len(b), size)]
    return b'CISO' + struct.pack('<I', size) + bytes(used).ljust(0x7FF8, b'\0') + b''.join(b[k * size:(k + 1) * size].ljust(size, b'\0') for k, u in enumerate(used) if u)
second = open(dol('swap1.iso'), 'rb').read()
got = []
for kind, data in ('iso', second), ('gcz', gcz(second)), ('ciso', ciso(second)), ('wia', mkwia.build(second)), ('bad.gcz', gcz(second)[:0x9000]), ('dol', open(dol('bench.dol'), 'rb').read()):
    f = os.path.join(tmp, 'about.' + kind); open(f, 'wb').write(data)
    got.append(run('--about', f).strip())
report('which game an image holds', got == ['DBLE00 1 disc drive tes'] * 4 + ['', ''], str(got))
# The Mac app moves saves without a game or a window: in, once only, and out as they were.
desktop, cards_dir, out = os.path.join(here, '..', 'out', 'desktop'), os.path.join(tmp, 'saves'), os.path.join(tmp, 'gci')
japan = os.path.join(tmp, 'j.gci'); open(japan, 'wb').write(b'GPXJ' + gci[4:])
move = subprocess.run([desktop, '--saves', cards_dir, *(x for f in (save, save, japan, dol('bench.dol')) for x in ('--import-save', f)), '--export-saves', out], capture_output=True, text=True).stderr
def same(a, b): return a[:0x36] + a[0x38:] == b[:0x36] + b[0x38:]
files = sorted(os.listdir(out))
report('saves in and out of the Mac app', move.count('added') == 2 and 'already' in move and 'not a .gci' in move and files == ['GPXJ01-a save-2.gci', 'GZZE01-a save-1.gci']
       and same(open(os.path.join(out, files[1]), 'rb').read(), gci) and same(open(os.path.join(out, files[0]), 'rb').read(), open(japan, 'rb').read())
       and sorted(f for f in os.listdir(cards_dir) if 'card' in f) == ['card-a.jp.59.raw', 'card-a.raw'], str(files))
t = subprocess.run(['blood', 'test', 'core/src/app_tests.blood', 'core/src/input_tests.blood', 'core/src/np_tests.blood'], cwd=os.path.join(here, '..'), capture_output=True, text=True, env={**os.environ, 'PATH': os.path.expanduser('~/.blood/bin') + ':' + os.environ['PATH']})
report('lists of cheats and games, settings, controls and slots', t.returncode == 0, (t.stdout + t.stderr).strip().splitlines()[-1][:120])
# Dead zones, gates, calibration and thresholds against Dolphin's own code: see padref.sh. A diagonal exactly between two
# bytes may come out as the other one, because of the last bit of a sine.
want = ref('pad.txt.gz').splitlines()
cases = os.path.join(tmp, 'pad.txt'); open(cases, 'w').write('\n'.join(l.split(' -> ')[0] for l in want))
got = run('--try-pads', cases).splitlines()
def pad(l): return bytes.fromhex(l.split(' -> ')[1].replace(' ', ''))
bad = [max(abs(x - y) for x, y in zip(pad(a), pad(b))) for a, b in zip(want, got) if a != b]
report("sticks and triggers as Dolphin's", len(want) == len(got) == 20000 and len(bad) <= 9 and max(bad, default=0) <= 1, f'{len(got)} cases, {len(bad)} differ, by {max(bad, default=0)} at most')
p = subprocess.run([sys.executable, os.path.join(here, 'playcheck.py')], capture_output=True, text=True)
report('hotkeys, slots, settings and controls in the Mac app', p.returncode == 0, (p.stdout + p.stderr).strip()[:300])
p = subprocess.run([os.path.join(here, 'droidcheck', 'run.sh')], capture_output=True, text=True)
if p.returncode == 77: print('skipped: the Android app\'s library and controls,', p.stdout.strip())
else: report("the Android app's library and controls, without Android", p.returncode == 0, (p.stdout if p.stdout.strip() else p.stderr).strip().replace('\n', ', ')[-300:])

# Address translation and exceptions, without and with Dolphin's MMU option. Dolphin's interpreter and its
# translator disagree here and there; every result has to be what one of them gives. Its translator stops
# early, when an interrupt it should take doesn't come. Where both raise an exception some instructions late
# (alignment, illegal and privileged instructions), ours is on time as on hardware: those are `late`.
late = {f'd{k:04x}' for k in [*range(0x122E, 0x1232), *range(0x1234, 0x1238), *range(0x1242, 0x1246), *range(0x1247, 0x124A), 0x1306, 0x2001, 0x2002, 0x2004, 0x2005, 0x200D, 0x200E, *range(0x2011, 0x2027, 3)]}
for name, args in ('off', []), ('on', ['--mmu']):
    jit, interp = bench(ref(f'mmu_{name}_jit.txt.gz')), bench(ref(f'mmu_{name}_int.txt.gz'))
    runs = []
    for how in [], ['--interp']:
        got = bench(run('--fields', 100, *args, *how, dol('mmutest.dol')))
        runs.append(got)
        bad = sorted(k for k in interp if got.get(k) not in (interp[k], jit.get(k)))
        report(f'MMU {name}' + (', interpreter' if how else ''), len(interp) == 1121 and set(bad) <= late,
               f"{len(interp)} results, {sum(got.get(k) == v for k, v in interp.items())} as Dolphin's interpreter, {len(bad)} as neither {[k for k in bad if k not in late][:6]}")
    t = run(*args, '--lockstep', 15000000, dol('mmutest.dol'))
    report(f'MMU {name}, translator against interpreter', runs[0] == runs[1] and 'lockstep ok' in t, t.strip().splitlines()[-1][:120])
a, b = lines(ref('gx.txt.gz')), lines(run(dol('gxtest.dol')))
bad = sorted(k for k in a if a[k] != b.get(k))
report('graphics', len(a) == 12500 and len(bad) <= 2, f'{len(a)} hashes, {len(bad)} differ {bad[:6]} (2 known)')

# What a renderer hands back to the processor. Dolphin's software renderer ignores pixels written by the
# processor and its Metal one rounds depths up, so ours has to agree with either. At six pixels both differ
# because of that and what was drawn next. At six more (d0060 to d0062, d00d6 to d00d8), depth copied to a
# texture, its software renderer has red and blue the other way round from Metal, and ours is as Metal but for
# the rounding.
sw, metal, ours, gl, fast = (bench(t) for t in (ref('gl_sw.txt.gz'), ref('gl_metal.txt.gz'), *(run('--fields', 900, '--renderer', r, dol('gltest.dol')) for r in ('software', 'gl', 'gl-fast'))))
bad = [k for k in sw if ours.get(k) not in (sw[k], metal[k])]
report('framebuffer access', len(sw) == 236 and len(bad) == len(set(bad) & {'d006a', 'd006c', 'd00a4', 'd00ae', 'd00e0', 'd00e2', 'd0060', 'd0061', 'd0062', 'd00d6', 'd00d7', 'd00d8'}), f'{len(sw)} results, {len(bad)} differ')
# A GPU doesn't count what arrives at the early depth test, only what passes.
bad = [k for k in sw if ours[k] != gl.get(k) and k not in ('d001c', 'd0092')]
report('framebuffer access, OpenGL', not bad, f'{len(bad)} differ from the software renderer {bad[:6]}')
def near(a, b): return abs(a - b) <= 1 or all(abs((a >> s & 255) - (b >> s & 255)) <= 1 for s in (0, 8, 16, 24))
# In fast mode depths round differently: two pixels show 0x400000, dithered to 6 bits, instead of 0x3fffff.
bad = [k for k in sw if not near(gl.get(k, 0), fast.get(k, 99)) and k not in ('d00d7', 'd00d8')]
report('framebuffer access, fast OpenGL', not bad, f'{len(bad)} differ by more than one step {bad[:6]}')
if sys.platform == 'darwin':
    # Metal's own checks stop the program at the first complaint. Fast mode has to be exact here as well.
    # The two counts lie between those of Dolphin's renderers, which leaves 222 of the 224 that ours has.
    for r in 'metal', 'metal-fast':
        got = bench(run('--fields', 900, '--renderer', r, dol('gltest.dol'), MTL_DEBUG_LAYER='1'))
        bad = [k for k in sw if ours[k] != got.get(k) and k not in ('d001c', 'd0092')]
        near_dolphin = sum(got.get(k) in (sw[k], metal[k]) for k in sw)
        report('framebuffer access, ' + r, len(sw) == 236 and not bad and near_dolphin == 222, f"{len(bad)} differ from the software renderer {bad[:6]}, {near_dolphin} are one of Dolphin's answers")

# Reads between draws, copies, clears and writes in random order. Metal and Vulkan ask for squares before the game reads
# them, which must not show. Fast OpenGL leaves depths to the hardware, whose range from -1 to 1 rounds a fraction of a
# step to the nearest where the console cuts it off: those (from d8000) may be one higher.
# Nothing here covers part of a pixel, so antialiasing must not show either.
def reads(how): return bench(run('--fields', 3000, '--renderer', *how.split(), dol('peektest.dol')))
want = reads('software')
for r in ['gl', 'gl-fast', 'gl-fast --msaa 4', 'vulkan-fast', 'vulkan-fast --msaa 4'] + (['metal', 'metal-fast', 'metal-fast --msaa 4'] if sys.platform == 'darwin' else []):
    got = reads(r)
    above = [k for k in want if r.startswith('gl-fast') and k >= 'd8000' and got.get(k) == want[k] + 1]
    bad = [k for k in want if want[k] != got.get(k) and k not in above]
    report('framebuffer read ahead of time, ' + r, len(want) == 6550 and not bad, f'{len(want)} results, {len(bad)} differ from the software renderer {bad[:6]}, {len(above)} depths are a step higher')

# Every scene of the graphics test drawn by both renderers and compared at each copy, five to a scene. A scene
# is close if under 1% of the pixels are more than 8 of 255 off, and 256 steps in depth. Bit 0 of the note
# marks programs using what the pixel drawn before left behind, bit 1 mipmaps after those of one pixel: a GPU
# can know neither, so only the other scenes have to be close.
def scenes(text):
    out = {}
    for m in re.finditer(r'GLCMP (\d+) (\d+) (\d+) color \d+ \d+ (\d+) \d+ \d+ depth \d+ \d+ (\d+) \d+ \d+ note (\d+)', text):
        n, w, h, color, depth, note = map(int, m.groups())
        o = out.setdefault((n - 1) // 5, [0, 0, 0])
        o[0], o[1], o[2] = max(o[0], color / (w * h)), max(o[1], depth / (w * h)), o[2] | note
    return out
def graphics(name, how, known, most, **env):
    s = scenes(run('--renderer', how, dol('gxtest.dol'), **env))
    far = [k for k, o in sorted(s.items()) if max(o[:2]) >= .01]
    bad = [k for k in far if s[k][2] == 0]
    report('graphics, ' + name, len(s) >= 2500 and len(bad) <= known and len(far) <= most, f'{len(s) - len(far)} of {len(s)} scenes close; {len(bad)} others can\'t be excused ({known} known) {bad[:6]}')
graphics('OpenGL', 'both', 27, 220)
if sys.platform == 'darwin':
    graphics('Metal', 'metal-both', 14, 189)
    # For the games that say so, fast mode leaves sampling, or the time of the depth test, to nobody's hardware. With
    # both it is as good as the exact one, and with either alone it isn't. As good but for a few pixels in 5 copies:
    # fast mode lets Metal's compiler rearrange arithmetic. Without that all 775 are the same.
    def quick(how, *off):
        own = os.path.join(tmp, 'quick.ini')
        open(own, 'w').write(''.join(f'[{s}]\n{k} = False\n' for s, k in off))
        return re.findall(r'GLCMP (.*?) note', run('--fields', 60, '--renderer', how, '--cheats', own, dol('gxtest.dol'), GEKKO_VERTICES='cpu'))
    sampling, depth = ('Video_Hacks', 'FastTextureSampling'), ('Video_Settings', 'FastDepthCalc')
    want = quick('metal-both')
    same = [sum(x == y for x, y in zip(want, quick('metal-both-fast', *off))) for off in ((sampling, depth), (sampling,), (depth,), ())]
    report('graphics, fast Metal made exact', len(want) - 5 <= same[0] > 700 and max(same[1:]) < same[0], f'{same[0]} of {len(want)} copies the same, {same[1]} and {same[2]} with one of the settings, {same[3]} without')
# The same with the GPU moving the vertices, as the fast renderers have it. What that adds on Metal: 38 scenes where
# colours vary over a whole triangle, not over each piece the screen's edges leave of it, and 9 where what lies
# beyond the far plane goes, both as in Dolphin's hardware renderers and not its software one; and 17 with triangles
# crossing the near or far plane, mostly small differences in depth, whose reason isn't known: see TODO.md.
# OpenGL has the same but for one more and one less.
graphics('OpenGL, vertices too', 'both', 90, 317, GEKKO_VERTICES='gpu')
if sys.platform == 'darwin': graphics('Metal, vertices too', 'metal-both', 78, 295, GEKKO_VERTICES='gpu')

# The general program has to draw every scene exactly as the special ones do, also while those are made by other
# threads and change places with it. That is with vertices from the processor, from which they always come while a
# special program is missing; with the GPU's, all have to be there from the start, by way of the list of an earlier
# run, and then nothing may differ either. Then a list of programs that was cut short and one with a damaged entry:
# neither may change anything, and what is left of them has to be as before.
for r in ['gl-fast'] + ['metal-fast'] * (sys.platform == 'darwin'):
    folder = tempfile.mkdtemp()
    for vertices, modes in ('cpu', [['general'], ['background']]), ('gpu', [['background', '--warm', '--programs', folder]] * 2):
        want = lines(run('--renderer', r, dol('gxtest.dol'), GEKKO_VERTICES=vertices))
        for k, mode in enumerate(modes):
            got = lines(run('--renderer', r, '--shaders', *mode, dol('gxtest.dol'), GEKKO_VERTICES=vertices))
            if vertices == 'gpu' and k == 0: continue
            bad = [k for k in want if want[k] != got.get(k)]
            report(f'{mode[0] if vertices == "cpu" else "listed"} programs, {r}', len(want) == 12500 and not bad, f'{len(want)} hashes, {len(bad)} differ from those of special ones {bad[:6]}')
    folder = tempfile.mkdtemp()
    def listed():
        t = run('--renderer', r, '--shaders', 'background', '--warm', '--programs', folder, '--fields', 900, dol('gltest.dol'), MTL_DEBUG_LAYER='1')
        names = [n for n in os.listdir(folder) if n.endswith('.list')]
        return bench(t), os.path.join(folder, names[0]) if len(names) == 1 else None
    first, name = listed()
    # Which general ones were needed, 8 in the third word, depends on how quick the others were.
    def entries(b): return {b[i:i + 512] for i in range(0, len(b), 512) if b[i + 8:i + 12] != b'\x08\0\0\0'}
    whole = open(name, 'rb').read() if name else b''
    good = len(first) == 236 and len(entries(whole)) > 3 and len(whole) % 512 == 0
    for harm in whole[:512 * 5 + 100], whole[:512 * 5 + 40] + b'\xff' * 4 + whole[512 * 5 + 44:]:
        open(name or os.devnull, 'wb').write(harm)
        again, _ = listed()
        now = open(name, 'rb').read() if name else b''
        good = good and again == first and len(now) % 512 == 0 and entries(now) == entries(whole) and harm[2560:3072] not in {now[i:i + 512] for i in range(0, len(now), 512)}
    report('list of programs, ' + r, good, f'{len(entries(whole))} programs, the same after damage')

# The same with Vulkan, watched by its validation layers if they are installed: a complaint ends the emulator with 3.
# "fetch" blends in the program by reading the framebuffer, as on a phone that does so in order; elsewhere it draws
# one triangle at a time.
def vulkan(renderer, name, vk, *how, **env):
    for v in vk + ',validate', vk:
        t = run('--renderer', renderer, *how, dol(name), vk=v, **env)
        if 'vulkan: no instance' not in t: break
    said = [l for l in t.splitlines() if l.startswith('vulkan: ')][2:]
    return t, said, 'watched' if 'validate' in v else 'not watched: no validation layers'
t, said, how = vulkan('vulkan', 'gltest.dol', 'fetch')
if 'no usable Vulkan' in t: print('skip Vulkan: none here')
else:
    vk = bench(t)
    bad = [k for k in sw if ours[k] != vk.get(k) and k not in ('d001c', 'd0092')]
    near_dolphin = sum(vk.get(k) in (sw[k], metal[k]) for k in sw)
    report('framebuffer access, Vulkan', len(sw) == 236 and not bad and near_dolphin == 222 and not said, f'{len(bad)} differ from the software renderer {bad[:6]}, {near_dolphin} are one of Dolphin\'s answers; {how}, {len(said)} complaints {said[:1]}')
    t, said, how = vulkan('vulkan-fast', 'gltest.dol', '')
    bad = [k for k in sw if not near(vk.get(k, 0), bench(t).get(k, 99))]
    report('framebuffer access, fast Vulkan', not bad and not said, f'{len(bad)} differ by more than one step {bad[:6]}; {how}, {len(said)} complaints {said[:1]}')
    # The files with pipelines for the next run, if they are damaged or another driver's. They have to be whole again after.
    folder = tempfile.mkdtemp()
    def kept():
        t, said, _ = vulkan('vulkan-fast', 'gltest.dol', '', '--programs', folder)
        return bench(t), said, [open(os.path.join(folder, 'vulkan.' + f), 'rb').read() for f in ('cache', 'keys')]
    first, said, whole = kept()
    good = len(first) == 236 and not said and min(map(len, whole)) > 1000
    for k, f in enumerate(('cache', 'keys')):
        w = whole[k]
        for harm in w[:len(w) * 2 // 3], w[:len(w) // 2] + bytes([w[len(w) // 2] ^ 1]) + w[len(w) // 2 + 1:], w[:4] + b'\1\2\3\4' + w[8:], b'':
            open(os.path.join(folder, 'vulkan.' + f), 'wb').write(harm)
            again, said, now = kept()
            good = good and again == first and len(said) == (k == 0 and harm != b'') and now[1] == whole[1] and len(now[0]) == len(whole[0])
            again, said, _ = kept()
            good = good and again == first and not said
    report('kept pipelines, Vulkan', good, f'{len(whole[0])} bytes, the same after damage')
    # The general programs, as above. Lists are only for the GPU's vertices, and the first run with one makes it.
    folder = tempfile.mkdtemp()
    listed = ['background', '--warm', '--programs', folder]
    for vk, vertices, modes in ('fetch', 'cpu', [['general'], ['background']]), ('nofetch', 'cpu', [['general'], ['background']]), ('nofetch', 'gpu', [listed] * 3):
        want = lines(vulkan('vulkan-fast', 'gxtest.dol', vk, GEKKO_VERTICES=vertices)[0])
        for k, mode in enumerate(modes):
            t, said, how = vulkan('vulkan-fast', 'gxtest.dol', vk, '--shaders', *mode, GEKKO_VERTICES=vertices)
            if mode == listed and k < 2: continue
            got = lines(t)
            bad = [k for k in want if want[k] != got.get(k)]
            report(f'{mode[0] if vertices == "cpu" else "listed"} programs, vulkan-fast {vk}', len(want) == 12500 and not bad and not said, f'{len(want)} hashes, {len(bad)} differ from those of special ones {bad[:6]}; {how}, {len(said)} complaints {said[:1]}')
    # Without reading the framebuffer, logic operations need the driver's help. MoltenVK offers none, which spoils
    # 32 scenes; one that does has OpenGL's 27.
    # "Vertices too" adds what it does on Metal, see above.
    for name, vk, known, most, env in (('Vulkan reading the framebuffer', 'fetch', 14, 195, {}), ('Vulkan with two source colours', 'nofetch', 59, 275, {}),
            ('Vulkan reading the framebuffer, vertices too', 'fetch', 77, 294, {'GEKKO_VERTICES': 'gpu'}), ('Vulkan with two source colours, vertices too', 'nofetch', 115, 365, {'GEKKO_VERTICES': 'gpu'})):
        t, said, how = vulkan('vulkan-both', 'gxtest.dol', vk, **env)
        s = scenes(t)
        far = [k for k, o in sorted(s.items()) if max(o[:2]) >= .01]
        bad = [k for k in far if s[k][2] == 0]
        report('graphics, ' + name, len(s) >= 2500 and len(bad) <= known and len(far) <= most and not said, f'{len(s) - len(far)} of {len(s)} scenes close; {len(bad)} others can\'t be excused ({known} known) {bad[:6]}; {how}, {len(said)} complaints {said[:1]}')

# Settings that make pictures nicer. The first scene filters in every way the console has, the next two as forced
# filtering should make it, and the fourth is a floor that anisotropic filtering makes sharper. The fifth is made for
# 4:3 and the sixth is the same for 16:9, so showing more of the one's world has to give the other. The seventh is a
# slanted square in one colour on another, and the ninth shows its depths.
def scene(r, k, *how, **env):
    run('--renderer', r, *how, '--shot', os.path.join(tmp, 'nice'), 40 * k + 30, '--fields', 40 * k + 30, dol('nicetest.dol'), **env)
    p = os.path.join(tmp, f'nice{40 * k + 30}.bmp')
    if not os.path.exists(p): return None
    b = open(p, 'rb').read()
    os.remove(p)
    return b
def colours(b):
    # How often each colour is there. Four bytes a pixel, the last of them unused.
    at = struct.unpack_from('<I', b, 10)[0]
    return collections.Counter(b[i:i + 3] for i in range(at, len(b), 4))
for r in ['gl'] + ['metal'] * (sys.platform == 'darwin') + ['vulkan'] * (scene('vulkan', 0) is not None):
    own = [scene(r, k) for k in range(4)]
    near, far = scene(r, 0, '--filter', 'nearest'), scene(r, 0, '--filter', 'linear')
    report('forced filtering, ' + r, None not in own and len(set(own)) == 4 and (near, far) == (own[1], own[2]), 'as if the game had asked for it')
    # Only what the game filters somehow may change.
    own = [scene(r + '-fast', k) for k in (1, 3)]
    sharp = [scene(r + '-fast', k, '--anisotropy', 16) for k in (1, 3)]
    report('anisotropic filtering, ' + r, None not in own and own[0] == sharp[0] and own[1] != sharp[1], 'changes the floor and leaves unfiltered textures alone')
    # The general program filters like the special ones.
    twice = lambda mode, *how: scene(r + '-fast', 3, '--scale', 2, '--shaders', mode, *how, GEKKO_VERTICES='cpu')
    a, b, plain = twice('wait', '--anisotropy', 16), twice('general', '--anisotropy', 16), twice('general')
    report('general program with anisotropic filtering, ' + r, None not in (a, plain) and a == b != plain, 'as the special ones')
    wide = [scene(r + '-fast', k, '--aspect', '16:9') for k in (4, 5)]
    auto = [scene(r + '-fast', k, '--aspect', 'auto') for k in (4, 5)]
    more = scene(r + '-fast', 4, '--aspect', '16:9', '--widescreen-hack', 'on')
    report('wide pictures, ' + r, None not in wide and wide[0] != wide[1] == more == auto[1] and auto[0] != wide[0], 'found by themselves, and made from narrow ones')
    # The edge of the square may only mix the two colours in quarters (every GPU has 4 samples), and depths never mix.
    flat, mixed, each = [colours(scene(r + '-fast', 6, *how)) for how in ([], ['--msaa', 4], ['--msaa', 4, '--ssaa', 'on'])]
    a, b = [c for c, n in flat.most_common(2)]
    quarters = {bytes((p * k + q * (4 - k)) // 4 for p, q in zip(a, b)) for k in range(5)}
    deep = colours(scene(r + '-fast', 8, '--msaa', 4))
    report('antialiasing, ' + r, len(flat) == 2 and set(mixed) == quarters and each == mixed and len(deep) == 2, 'the edge is mixed from 4 samples, the depths are not')

# What is done to the finished picture. The seventh scene has two flat colours, for which it is known what each
# correction and effect makes of them; the numbers are those of Dolphin's shaders. Smoothing may only touch the edge.
def corrected(c, space, gamma, to):
    c = [(v / 255) ** 2.35 for v in c]
    if space: c = [sum(v * row[k] for v, row in zip(c, space)) for k in range(3)]
    c = [max(v, 0) for v in c]
    return [(v * 12.92 if v <= .0031308 else 1.055 * v ** (1 / 2.4) - .055) if to == 'srgb' else v ** (1 / to) for v in c]
def television(c, column):
    # Pixels as large as the console's all are in the middle of a line.
    return [((v / 255) ** 2.4 * (1 + 2 / 3) / 3 * 1.5) ** (1 / 2.2) * (1 if column % 3 == k else .7) for k, v in enumerate(c)]
american = [[.939497, .050227, .010276], [.017756, .965825, .016420], [-.001622, -.004374, 1.005996]]
japanese = [[.768498, -.210804, .000297], [.039790, 1.048254, .005558], [.001475, .032879, 1.365151]]
def alike(got, want): return all(abs(g - min(max(w, 0), 1) * 255) <= 1.01 for g, w in zip(got, want))
for r in ['gl'] + ['metal'] * (sys.platform == 'darwin') + ['vulkan'] * (scene('vulkan', 0) is not None):
    own = scene(r + '-fast', 6)
    pixel = lambda b, x, y: tuple(b[54 + (y * 640 + x) * 4 + k] for k in (2, 1, 0))
    spots = [(x, y) for y in (100, 240, 380) for x in (100, 101, 102, 320, 321, 322, 500, 501, 502)] if own else []
    flat = {pixel(own, *q) for q in spots}
    def right(want, *how):
        got = scene(r + '-fast', 6, *how)
        return got is not None and all(alike(pixel(got, *q), want(pixel(own, *q), q[0])) for q in spots)
    fix = lambda **v: [w for k, x in v.items() for w in ('--set', f'Graphics.ColorCorrection.{k}={x}')]
    report('corrected colours, ' + r, len(flat) == 2 and right(lambda c, x: corrected(c, american, 0, 2.35), *fix(CorrectColorSpace=True))
           and right(lambda c, x: corrected(c, None, 1, 'srgb'), *fix(CorrectGamma=True)) and right(lambda c, x: corrected(c, japanese, 1, 2.4), *fix(CorrectColorSpace=True, GameColorSpace=1, CorrectGamma=True, SDRDisplayGammaSRGB=False, SDRDisplayCustomGamma=2.4)), 'as Dolphin does')
    smooth = scene(r + '-fast', 6, '--effect', 'fxaa')
    changed = sum(own[k:k + 3] != smooth[k:k + 3] for k in range(54, len(own), 4)) if own and smooth else 0
    grey = lambda c, x: [sum(c) / 765] * 3
    brown = lambda c, x: [(.222 * c[0] + .707 * c[1] + .071 * c[2]) / 255 * k for k in (1, .75, .5)]
    report('effects, ' + r, len(flat) == 2 and right(grey, '--effect', 'grey') and right(brown, '--effect', 'sepia') and right(television, '--effect', 'tv') and 0 < changed < 9000, f'as Dolphin\'s; smoothing changes {changed} pixels')

# Textures from files. What is dumped has to be what Dolphin dumps: names and texels. Put back as it is, that changes
# nothing; packs of one colour show that PNG and the compressed kinds are read alike, by the GPU and by us.
def png(w, h, texels):
    part = lambda kind, b: struct.pack('>I', len(b)) + kind + b + struct.pack('>I', zlib.crc32(kind + b))
    rows = b''.join(b'\0' + texels[y * w * 4:(y + 1) * w * 4] for y in range(h))
    return b'\x89PNG\r\n\x1a\n' + part(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0)) + part(b'IDAT', zlib.compress(rows)) + part(b'IEND', b'')
def texels(b):
    # Of the PNGs we write, whose rows are never filtered.
    w, h = struct.unpack_from('>II', b, 16)
    at, rows = 8, b''
    while at < len(b):
        n, kind = struct.unpack_from('>I4s', b, at)
        if kind == b'IDAT': rows += b[at + 8:at + 8 + n]
        at += n + 12
    rows = zlib.decompress(rows)
    return w, h, b''.join(rows[y * (w * 4 + 1) + 1:(y + 1) * (w * 4 + 1)] for y in range(h))
def dds(w, h, code, block):
    head = struct.pack('<7I44x2I4s20x5I', 124, 0x81007, h, w, 0, 0, 1, 32, 4, b'DX10' if code else b'DXT1', 0x1000, 0, 0, 0, 0)
    return b'DDS ' + head + (struct.pack('<5I', code, 3, 0, 1, 0) if code else b'') + block * (((w + 3) // 4) * ((h + 3) // 4))
def pack(name, make):
    for f, (w, h, t) in dumped.items():
        ending, b = make(w, h, t)
        p = os.path.join(tmp, name, 'ID-nicetest', f[:-4] + ending)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        open(p, 'wb').write(b)
    return '--textures', os.path.join(tmp, name)
for r in ['gl'] + ['metal'] * (sys.platform == 'darwin') + ['vulkan'] * (scene('vulkan', 0) is not None):
    to = os.path.join(tmp, 'dump-' + r)
    run('--renderer', r + '-fast', '--dump-textures', to, '--fields', 400, dol('nicetest.dol'))
    to = os.path.join(to, 'ID-nicetest')
    dumped = {f: texels(open(os.path.join(to, f), 'rb').read()) for f in sorted(os.listdir(to))} if os.path.isdir(to) else {}
    report('dumped textures, ' + r, ''.join(f'{f} {hashlib.sha256(t[2]).hexdigest()}\n' for f, t in dumped.items()) == open(dol('ref/textures.txt')).read(), f'{len(dumped)} files as Dolphin writes them')
    same = pack('same', lambda w, h, t: ('.png', png(w, h, t)))
    red = pack('red', lambda w, h, t: ('.png', png(w, h, b'\xff\0\0\xff' * (w * h))))
    bc1 = pack('bc1', lambda w, h, t: ('.dds', dds(w, h, 0, struct.pack('<HHI', 0xF800, 0xF800, 0))))
    # The seventh kind keeps the lowest bit of a colour for all four parts at once, so red comes with a trace of the rest.
    near = pack('near', lambda w, h, t: ('.png', png(w, h, b'\xff\1\1\xff' * (w * h))))
    bc7 = pack('bc7', lambda w, h, t: ('.dds', dds(w, h, 98, (0x40 | 0x3FFF << 7 | 0x3FFF << 49 | 3 << 63).to_bytes(16, 'little'))))
    bad = pack('bad', lambda w, h, t: ('.png', png(w, h, t)[:60]))
    own = scene(r + '-fast', 3)
    show = lambda p, how='wait': scene(r + '-fast', 3, *p, GEKKO_TEXTURES=how)
    a, b = show(red), show(near)
    report('texture packs, ' + r, own is not None and show(same) == show(bad) == own != a != b and show(bc1) == show(bc1, 'unpack') == a and show(bc7) == show(bc7, 'unpack') == b, 'PNG and compressed ones, unpacked by the GPU or by us')
    # Twice the size, with every level the other way round in brightness.
    def double(w, h, t):
        rows = [b''.join(bytes(255 - v for v in t[k:k + 3]) + t[k + 3:k + 4] for k in range(y * w * 4, (y + 1) * w * 4, 4) for _ in range(2)) for y in range(h)]
        return '.png', png(2 * w, 2 * h, b''.join(row * 2 for row in rows))
    large = pack('large', double)
    seen = [[scene(r + how, k, '--shaders', m, *large, GEKKO_VERTICES='cpu', GEKKO_TEXTURES='wait') for k in (0, 3)] for how in ('', '-fast') for m in ('wait', 'general')]
    report('general program with texture packs, ' + r, None not in seen[0] and seen[0] == seen[1] and seen[2] == seen[3] and own != seen[2][1], 'as the special ones')

for n in 'mp3player', 'oggplayer', 'modplay':
    wav = os.path.join(tmp, n + '.wav')
    run('--fields', 480, '--wav', wav, dol(f'snd_{n}.dol'))
    report('sound ' + n, stored('sound.txt', n, hashlib.sha256(open(wav, 'rb').read()).hexdigest(), update), 'same samples as before')

# High-level audio against Dolphin's: every sound program it knows, driven with random voices and commands.
compare('high-level sound programs', ref('hle.txt.gz'), run('--fields', 60000, dol('hletest.dol'), dsp='hle'))
save = os.path.join(tmp, 'hle.sav')
run('--fields', 35, '--save-state', save, 35, dol('hletest.dol'), dsp='hle')
a, b = bench(ref('hle.txt.gz')), bench(run('--fields', 60000, '--load-state', save, dol('hletest.dol')))
report('high-level sound after loading a state', 100 < len(b) < len(a) and all(a[k] == v for k, v in b.items()), f'{len(b)} results')
t = run('--fields', 3000, dol('hleback.dol'), dsp='hle')
report('unknown sound program', t.count('BENCH ok') == 16 and 'WRONG' not in t and 'BENCH end' in t, 'interpreted; known ones are not')
for n in 'mp3player', 'oggplayer', 'modplay':
    # The reference is Dolphin's own speaker dump (high-level, PAL) from its first sound on.
    wav = os.path.join(tmp, n + '.wav')
    run('--pal', '--fields', 480, '--wav', wav, dol(f'snd_{n}.dol'), dsp='hle')
    report('high-level sound ' + n, stored('sound.txt', 'dolphin_hle_' + n, heard(wav), False), "Dolphin's samples")

speakers.check(report)

for n in 'acube', 'lesson06', 'texturetest', 'triangle', 'gxSprites':
    for how in [], ['--threads', 0]:
        h = hashlib.sha256('\n'.join(l for l in run('--hash', '--clock', 1000, '--fields', 200, *how, dol(n + '.dol')).splitlines() if l.startswith(('gpu', 'state'))).encode()).hexdigest()
        report('state ' + n, stored('state.txt', n, h, update and not how), 'same as before' + (', one thread' if how else ''))
t = run('--lockstep', 100000, dol('bench.dol'))
report('translator against interpreter', 'ok' in t.lower() and 'mismatch' not in t.lower(), t.strip().splitlines()[-1][:120])
t = run('--fuzz', 1000, 7, dol('bench.dol'))
report('random instructions', 'fuzz ok' in t, t.strip().splitlines()[-1][:120])
t = run('--fuzz-vertices', 20000, 3, dol('bench.dol'))
report('random vertices', 'fuzz ok' in t, t.strip().splitlines()[-1][:120])
t = run('--cheats', dol('pgtest.ini'), '--fuzz', 3000, 7, dol('bench.dol'))
report('random instructions, FPSCR in full', 'fuzz ok' in t, t.strip().splitlines()[-1][:120])
t = run('--mmu', '--fuzz', 10000, 5, dol('bench.dol'))
report('random instructions in pages', 'fuzz ok' in t, t.strip().splitlines()[-1][:120])
sys.exit(failed)
