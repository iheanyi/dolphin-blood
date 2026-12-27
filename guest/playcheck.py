#!/usr/bin/env python3
"""Plays with the Mac app as a player would, by --key: hotkeys, slots, settings and changing a control. It opens a window for
a few seconds. Prints what is wrong, or "ok" and how much was right."""
import os, shutil, subprocess, sys, tempfile
here = os.path.dirname(os.path.abspath(__file__))
app, game = os.path.join(here, '..', 'out', 'desktop'), os.path.join(here, 'gxSprites.dol')
F = {f'F{k}': 57 + k for k in range(1, 13)}
UP, DOWN, RETURN, ESC, P = 82, 81, 40, 41, 19
saves = tempfile.mkdtemp()
good, bad = 0, []

def play(keys, *args, renderer='software'):
    """`keys` are pressed one every four fields from field 30 on, or all at once from F1 on, as no fields pass in the menu; Escape
    leaves. The same key in fields that follow each other is held."""
    menu = keys.index('F1') if 'F1' in keys else len(keys) + 1
    k = [x for n, key in enumerate(keys + [ESC]) for x in ('--key', str(30 + 4 * min(n, menu)), str(F.get(key, key)))]
    if '-v' in sys.argv: print(' '.join(map(str, keys)), *args, file=sys.stderr, flush=True)
    r = subprocess.run([app, '--renderer', renderer, '--no-splash', '--saves', saves, *args, *k, game], capture_output=True, text=True, timeout=120, env={**os.environ, 'SDL_AUDIO_DRIVER': 'dummy'})
    return r.stderr.splitlines()
def expect(what, ok, about=''):
    global good
    if ok: good += 1
    else: bad.append(f'{what} {about}'.strip())
def file(name): return os.path.join(saves, name)
def read(name): return open(file(name), 'rb').read() if os.path.exists(file(name)) else b''
def pages(b):
    k, n, out = 24, 0, {}
    while k < len(b):
        if b[k]: out[n] = b[k + 1:k + 4097]; k += 4096
        k += 1; n += 1
    return out
# HOST_PARTS in save.blood: addresses in this run of the app.
HOST = [(0x318, 8), (0x330, 24), (0x368, 0x90), (0x13A40, 8), (0x14500, 16), (0x14600, 16), (0x1DFF8, 8), (0x1F000, 8), (0x29C98, 8), (0x29CA8, 8)]
def differ(x, y, runs=False):
    """Where two states differ, but for the marks that loading one leaves to have things made anew from memory: translated code,
    vertex plans, the rasteriser's registers and what was overwritten when; and for two `runs`, host addresses."""
    a, b = pages(x), pages(y)
    at = [n * 4096 + i for n in a.keys() | b.keys() if a.get(n) != b.get(n) for i in range(0, 4096, 4) if a.get(n, bytes(4096))[i:i + 4] != b.get(n, bytes(4096))[i:i + 4]]
    return [hex(k) for k in sorted(at) if not (k == 0x2FC or 0x1C000 <= k < 0x1D010 or k == 0x29C84 or 0x2F100 <= k < 0x2F180 or runs and any(p <= k < p + n for p, n in HOST))] if x and y else ['missing']
def state(name): return read('gxSprites.dol.' + name)

for renderer in 'software', 'metal-fast':
    shutil.rmtree(saves); os.mkdir(saves)
    # Stopped, so that nothing changes but by the keys: slot 1, three fields on, slot 2; back to 1, written again to 3; undone,
    # written to 4.
    said = play(['F10', 'F5', 'F8', 'F8', 'F8', 'F4', 'F5', 'F3', 'F7', 'F4', 'F4', 'F5', 'F6', 'F4', 'F5', 'F10'], renderer=renderer)
    s = [state(f's0{k}') for k in range(5)]
    expect(renderer + ': states', all(s[1:]) and s[1] != s[2], str(said))
    expect(renderer + ': a loaded state is the one that was saved', not differ(s[1], s[3]) and len(differ(s[1], s[2])) > 100, str(differ(s[1], s[3])[:8]))
    expect(renderer + ': undoing that', not differ(s[2], s[4]), str(differ(s[2], s[4])[:8]))
    small = state('s01.bmp')
    expect(renderer + ': its picture', len(small) == 54 + 160 * 120 * 4 and len(set(small[54:])) > 50, f'{len(small)} {len(set(small[54:]))}')

# Saving over a slot, and undoing it.
first = state('s01')
said = play(['F10', 'F5', 'F6'])
expect('the state saved over is kept', state('undo') == first and state('s01') != first)
# A state that is cut short: the game goes on as it was.
open(file('gxSprites.dol.s01'), 'wb').write(first[:len(first) // 2])
said = play(['F10', 'F4', 'F5', 'F3', 'F7', 'F4', 'F4', 'F5'])
expect('a damaged state', any('another version' in l for l in said) and not differ(state('s02'), state('s03')), str(said) + str(differ(state('s02'), state('s03'))[:8]))
# The only state of versions without slots.
shutil.rmtree(saves); os.mkdir(saves)
open(file('gxSprites.dol.state'), 'wb').write(first)
said = play(['F10', 'F7', 'F5'])
expect('a state from before there were slots', 'State loaded' in said and not differ(state('s01'), first, True), str(said) + str(differ(state('s01'), first, True)))
# A texture pack is used if there is one for the game, and nothing is looked for otherwise.
play([], renderer='metal-fast'); expect('no texture pack', read('log.txt') and b'texture packs:' not in read('log.txt'))
os.makedirs(file('Load/Textures/ID-gxSprites')); open(file('Load/Textures/ID-gxSprites/tex1_4x4_0000000000000000_6.png'), 'wb').write(b'no picture')
play([], renderer='metal-fast'); expect('a texture pack', b'texture packs: 1 pictures for ID-gxSprites' in read('log.txt'), read('log.txt')[-300:])
play([], '--set', 'Video_Settings.HiresTextures=False', renderer='metal-fast'); expect('a texture pack that is switched off', read('log.txt') and b'texture packs:' not in read('log.txt'))
# Leaving and coming back, if that is wanted.
both = ['--set', 'App.StateOnExit=True', '--set', 'App.ResumeOnStart=True']
said = play([]); expect('nothing unless it is wanted', not state('auto') and 'Resumed' not in said)
play([], *both); left = state('auto')
said = play(['F10', 'F4', 'F5'], *both)
expect('resuming', len(left) > 1000 and 'Resumed' in said, str(said))
# Speed, and the settings of a run stay out of the files.
said = play(['F12', 'F12', 45, 45, 46], '--set', 'App.Speed=60')
expect('speeds', [l for l in said if 'Speed' in l or 'Fast' in l] == ['Fast forward: no limit', 'Fast forward off', 'Speed: 50%', 'Speed: 40%', 'Speed: 50%'] and not read('settings.ini'), str(said))
# The menu: Settings, Resolution, 3x.
play(['F1', DOWN, DOWN, DOWN, DOWN, RETURN, DOWN, DOWN, DOWN, RETURN, DOWN, RETURN, ESC, ESC])
expect('a setting changed in the menu', read('settings.ini') == b'[Video_Settings]\nInternalResolution = 3\n', str(read('settings.ini')))
# The menu: Settings, Devices, Card slot A, a folder; which a game started after that uses.
play(['F1', DOWN, DOWN, DOWN, DOWN, RETURN, DOWN, RETURN, DOWN, DOWN, DOWN, DOWN, RETURN, DOWN, RETURN, ESC, ESC, ESC])
play([])
expect('a device changed in the menu', read('devices.txt') == b'slot-a = folder\n' and os.path.isdir(file('card-a')), str(read('devices.txt')) + str(os.listdir(saves)))
# Controls, Port 1, A, "Press what to use", P.
play(['F1', DOWN, DOWN, DOWN, RETURN, RETURN, RETURN, RETURN, P, ESC, ESC, ESC])
text = read('pads.ini').decode()
expect('a control changed in the menu', text.startswith('[GCPad1]\nButtons/A = `P`\nButtons/B = `Button W` | `Z`\n'), text)
shutil.rmtree(saves)
print('\n'.join(bad) if bad else f'ok: {good} things')
sys.exit(bool(bad))
