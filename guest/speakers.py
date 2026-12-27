#!/usr/bin/env python3
"""What the speakers play when a game runs too slowly or too fast: known signals through `gekko --heard`, which are
compared with Dolphin's mixer sample by sample and measured for gaps, clicks, pitch and level.

guest/ref/mixer.txt has the hashes of what Dolphin's mixer makes of the same signals. To record them again:
    guest/mixer/build.sh DOLPHIN_SOURCE PROGRAM && guest/speakers.py --record PROGRAM"""
import array, hashlib, math, os, random, struct, subprocess, sys, tempfile
here = os.path.dirname(os.path.abspath(__file__))
gekko = os.path.join(here, '..', 'out', 'gekko')
SPEEDS = '50', '75', '95', '100', '105', '200', '100,40,130,90'
SETTINGS = [], ['buffer=16'], ['buffer=512'], ['fill=0'], ['limit=50'], ['limit=50', 'pitch=1'], ['running=0']

def wave(path, rate, frames):
    data = b''.join(struct.pack('<hh', *f) for f in frames)
    open(path, 'wb').write(struct.pack('<4sI4s4sIHHIIHH4sI', b'RIFF', len(data) + 36, b'WAVE', b'fmt ', 16, 1, 2, rate, rate * 4, 4, 16, b'data', len(data)) + data)

def signals(where):
    """Tones at the console's real rates, and noise at full strength from the game and the disc together."""
    r = random.Random(1)
    tone = lambda rate, hz, size: lambda k: round(size * math.sin(2 * math.pi * hz * k / rate))
    a, b = tone(108e6 / 3372, 440, 12000), tone(108e6 / 3372, 1000, 9000)
    c = tone(108e6 / 2248, 440, 12000)
    wave(os.path.join(where, 'tone32.wav'), 32000, ((a(k), b(k)) for k in range(32000 * 6)))
    wave(os.path.join(where, 'tone48.wav'), 48000, ((c(k), -c(k)) for k in range(48000 * 2)))
    wave(os.path.join(where, 'noise.wav'), 32000, ((r.randint(-32768, 32767), r.randint(-32768, 32767)) for _ in range(32000 * 2)))
    wave(os.path.join(where, 'noise.wav.disc.wav'), 48000, ((r.randint(-32768, 32767), r.randint(-9000, 9000)) for _ in range(48000)))

def heard(where, name, speed, settings=(), program=None):
    out = os.path.join(where, 'heard.wav')
    source = os.path.join(where, name + '.wav')
    if os.path.exists(out): os.remove(out)
    subprocess.run([program, source, out, speed, *settings] if program else
                   [gekko, '--heard', out, '--speed', speed, *(x for s in settings for x in ('--set' if '.' in s else '--sound', s)), source], capture_output=True, check=True)
    return open(out, 'rb').read()[44:]

def cases():
    for name in 'tone32', 'tone48', 'noise':
        for speed in SPEEDS:
            for settings in SETTINGS: yield ' '.join([name, speed, *settings]).replace(' ', '/'), name, speed, settings

def measure(data, rate=48000, hz=440, size=12000):
    """Of the left side after the first second: the longest silence in ms, the largest step between two samples over
    a pure tone's, the strongest frequency within a fifth of `hz`, and the level in dB."""
    s = array.array('h', data)[::2][rate:]
    longest = quiet = 0
    for v in s:
        quiet = quiet + 1 if abs(v) < size / 100 else 0
        longest = max(longest, quiet)
    step = max(abs(a - b) for a, b in zip(s, s[1:])) / (2 * math.pi * hz / rate * size)
    # The pitch is heard over a tenth of a second or so; over longer ones a repeat's new phase would blur it.
    n = rate // 10
    power = {}
    for f in range(int(hz * .8), int(hz * 1.2), 2):
        w = 2 * math.cos(2 * math.pi * f / rate)
        total = 0
        for at in range(0, len(s) - n, n * 4):
            a = b = 0.
            for v in s[at:at + n]: a, b = v + w * a - b, a
            total += a * a + b * b - w * a * b
        power[f] = total
    level = 10 * math.log10(max(sum(v * v for v in s) / len(s), 1e-9) / (size * size / 2))
    return longest * 1000 / rate, step, max(power, key=power.get), level

def smooth(m, hz=440): return m[0] < 5 and m[1] < 1.6 and abs(m[2] - hz) <= 6 and m[3] > -3

def check(report):
    want = dict(l.split() for l in open(os.path.join(here, 'ref', 'mixer.txt')))
    with tempfile.TemporaryDirectory() as where:
        signals(where)
        got = {key: hashlib.sha256(heard(where, name, speed, settings)).hexdigest() for key, name, speed, settings in cases()}
        bad = [k for k in got if want.get(k) != got[k]]
        report("speakers, against Dolphin's mixer", not bad and len(got) == len(want) == 147, f'{len(got) - len(bad)} of {len(got)} the same {bad[:4]}')
        for speed in '50', '75', '95', '100', '105':
            m = measure(heard(where, 'tone32', speed))
            report(f'speakers at {speed}% speed', smooth(m) and (speed != '100' or abs(m[3]) < .01 and m[1] < 1.01), 'silent for %.1f ms at most, steps %.2f of a tone\'s, %d Hz, %+.1f dB' % m)
        m = measure(heard(where, 'tone32', '75', ['fill=0']))
        report('speakers, gaps left open are noticed', not smooth(m), 'silent for %.1f ms, steps %.2f, %d Hz, %+.1f dB' % m)
        m = measure(heard(where, 'tone32', '50', ['limit=50']), hz=220)
        report('speakers, a limit of 50% halves the pitch', smooth(m, 220), 'silent for %.1f ms, steps %.2f, %d Hz, %+.1f dB' % m)
        m = measure(heard(where, 'tone32', '100', ['volume=50']))
        silent = [any(heard(where, 'tone32', '300', s)[48000 * 4:]) for s in (['muted=1'], ['hush=1', 'fast=1'], ['hush=1'], ['fast=1'])]
        report('speakers, volume and silence', abs(m[3] + 6.02) < .05 and silent == [False, False, True, True], 'half is %+.2f dB; silent when muted, and when fast if asked' % m[3])
        # By the names that both apps' settings have, and by the mixer's own.
        same = [('50', 'DSP.Volume=35', 'volume=35'), ('50', 'DSP.Muted=True', 'muted=1'), ('75', 'Core.AudioFillGaps=False', 'fill=0'), ('75', 'Core.AudioBufferSize=200', 'buffer=200')]
        both = [('50', ['limit=50'], 'Core.AudioPreservePitch=True', 'pitch=1'), ('100', ['fast=1'], 'DSP.MuteOnDisabledSpeedLimit=True', 'hush=1')]
        tried = [(speed, [], a, b) for speed, a, b in same] + both
        bad = []
        for speed, more, a, b in tried:
            plain, one, other = (heard(where, 'tone32', speed, more + x) for x in ([], [a], [b]))
            if one != other or one == plain: bad.append(a)
        report('speakers, settings by name', not bad, f'{len(tried) - len(bad)} of {len(tried)} change the sound as they should {bad}')

if __name__ == '__main__':
    if len(sys.argv) == 3 and sys.argv[1] == '--record':
        with tempfile.TemporaryDirectory() as where, open(os.path.join(here, 'ref', 'mixer.txt'), 'w') as f:
            signals(where)
            for key, name, speed, settings in cases(): f.write(f'{key} {hashlib.sha256(heard(where, name, speed, settings, sys.argv[2])).hexdigest()}\n')
    else:
        failed = []
        check(lambda name, ok, text: (print('ok  ' if ok else 'FAIL', name + ':', text), ok or failed.append(name)))
        sys.exit(bool(failed))
