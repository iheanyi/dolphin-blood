#!/usr/bin/env python3
"""Runs the test programs and compares them with what Dolphin (66d5cd2, LLE sound, software renderer) gave.
The DSP is interpreted (--dsp lle) except where noted.

guest/ref holds Dolphin's own output, except for sound.txt and state.txt: those are hashes of our output, the
first of runs whose samples were compared with Dolphin's, the second only to notice a change."""
import gzip, hashlib, os, random, re, subprocess, sys, tempfile
here = os.path.dirname(os.path.abspath(__file__))
gekko = os.path.join(here, '..', 'out', 'gekko')
tmp = tempfile.mkdtemp()
failed = False

def report(name, ok, text):
    global failed
    failed |= not ok
    print(f"{'ok  ' if ok else 'FAIL'} {name}: {text}", flush=True)

def run(*args, dsp='lle', **env):
    p = subprocess.run([gekko, '--dsp', dsp, *map(str, args)], capture_output=True, env={**os.environ, **env})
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
# Seek times depend on where the last read ended to the nearest sector, hence the slack.
compare('disc', ref('disc.txt.gz'), run(dol('disctest.iso')), slack=20)

a, b = lines(ref('gx.txt.gz')), lines(run(dol('gxtest.dol')))
bad = sorted(k for k in a if a[k] != b.get(k))
report('graphics', len(a) == 12500 and len(bad) <= 2, f'{len(a)} hashes, {len(bad)} differ {bad[:6]} (2 known)')

# What a renderer hands back to the processor. Dolphin's software renderer ignores pixels written by the
# processor and its Metal one rounds depths up, so ours has to agree with either. At six pixels both differ
# because of that and what was drawn next.
sw, metal, ours, gl, fast = (bench(t) for t in (ref('gl_sw.txt.gz'), ref('gl_metal.txt.gz'), *(run('--fields', 900, '--renderer', r, dol('gltest.dol')) for r in ('software', 'gl', 'gl-fast'))))
bad = [k for k in sw if ours.get(k) not in (sw[k], metal[k])]
report('framebuffer access', len(sw) == 236 and len(bad) == len(set(bad) & {'d006a', 'd006c', 'd00a4', 'd00ae', 'd00e0', 'd00e2', 'd0060', 'd0061', 'd0062', 'd00d6', 'd00d7', 'd00d8'}), f'{len(sw)} results, {len(bad)} differ')
# A GPU doesn't count what arrives at the early depth test, only what passes.
bad = [k for k in sw if ours[k] != gl.get(k) and k not in ('d001c', 'd0092')]
report('framebuffer access, OpenGL', not bad, f'{len(bad)} differ from the software renderer {bad[:6]}')
def near(a, b): return abs(a - b) <= 1 or all(abs((a >> s & 255) - (b >> s & 255)) <= 1 for s in (0, 8, 16, 24))
# In fast mode depths round differently, which two pixels here carry into 6-bit colours.
bad = [k for k in sw if not near(gl.get(k, 0), fast.get(k, 99)) and k not in ('d00d7', 'd00d8')]
report('framebuffer access, fast OpenGL', not bad, f'{len(bad)} differ by more than one step {bad[:6]}')
if sys.platform == 'darwin':
    # Metal's own checks stop the program at the first complaint. Fast mode has to be exact here as well.
    for r in 'metal', 'metal-fast':
        got = bench(run('--fields', 900, '--renderer', r, dol('gltest.dol'), MTL_DEBUG_LAYER='1'))
        bad = [k for k in sw if ours[k] != got.get(k) and k not in ('d001c', 'd0092')]
        report('framebuffer access, ' + r, len(sw) == 236 and not bad, f'{len(bad)} differ from the software renderer {bad[:6]}')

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
def graphics(name, how, known, most):
    s = scenes(run('--renderer', how, dol('gxtest.dol')))
    far = [k for k, o in sorted(s.items()) if max(o[:2]) >= .01]
    bad = [k for k in far if s[k][2] == 0]
    report('graphics, ' + name, len(s) >= 2500 and len(bad) <= known and len(far) <= most, f'{len(s) - len(far)} of {len(s)} scenes close; {len(bad)} others can\'t be excused ({known} known) {bad[:6]}')
graphics('OpenGL', 'both', 27, 220)
if sys.platform == 'darwin': graphics('Metal', 'metal-both', 14, 189)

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

for n in 'acube', 'lesson06', 'texturetest', 'triangle', 'gxSprites':
    for how in [], ['--threads', 0]:
        h = hashlib.sha256('\n'.join(l for l in run('--hash', '--clock', 1000, '--fields', 200, *how, dol(n + '.dol')).splitlines() if l.startswith(('gpu', 'state'))).encode()).hexdigest()
        report('state ' + n, stored('state.txt', n, h, update and not how), 'same as before' + (', one thread' if how else ''))
t = run('--lockstep', 100000, dol('bench.dol'))
report('translator against interpreter', 'ok' in t.lower() and 'mismatch' not in t.lower(), t.strip().splitlines()[-1][:120])
t = run('--fuzz', 1000, 7, dol('bench.dol'))
report('random instructions', 'mismatch' not in t.lower(), t.strip().splitlines()[-1][:120])
sys.exit(failed)
