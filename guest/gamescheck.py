"""gamescheck.py DOLPHIN: compares what `gekko --game` says with Dolphin's own files, read here the way Dolphin's
IniFile, GameConfigLoader, PatchEngine, ActionReplay and GeckoCodeConfig do, for every GameCube game in Dolphin's
list of titles and every file, in revisions 0 to 3. Shares nothing with mkgames.py."""
import contextlib, io, os, re, subprocess, sys
here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, here)
with contextlib.redirect_stdout(io.StringIO()): import cheats
top = os.path.join(sys.argv[1], 'Data', 'Sys')
folder = os.path.join(top, 'GameSettings')
there = set(os.listdir(folder))

# Settings: how to read them and what they are otherwise.
B, N = 'bool', 'number'
SETTINGS = {
    ('Core', 'MMU'): (B, 0), ('Core', 'FPRF'): (B, 0), ('Core', 'DivByZeroExceptions'): (B, 0),
    ('Core', 'MemoryCardSize'): (N, 0xFFFFFFFF), ('Core', 'ProgressiveScan'): (B, 1),
    ('Video_Settings', 'SafeTextureCacheColorSamples'): (N, 128), ('Video_Settings', 'FastDepthCalc'): (B, 1),
    ('Video_Settings', 'SuggestedAspectRatio'): (N, 0), ('Video_Settings', 'WidescreenHeuristicAspectRatioSlop'): (1000, 110),
    ('Video_Settings', 'WidescreenHeuristicStandardRatio'): (1000, 1000), ('Video_Settings', 'WidescreenHeuristicWidescreenRatio'): (1000, 1333),
    ('Video_Settings', 'MSAA'): (N, 1), ('Video_Settings', 'EnablePixelLighting'): (B, 0), ('Video_Settings', 'CPUCull'): (B, 0),
    ('Video_Enhancements', 'ForceTextureFiltering'): (N, 0xFFFFFFFF), ('Video_Enhancements', 'ArbitraryMipmapDetection'): (B, 0),
    ('Video_Hacks', 'EFBAccessEnable'): (B, 0), ('Video_Hacks', 'EFBToTextureEnable'): (B, 1), ('Video_Hacks', 'XFBToTextureEnable'): (B, 1),
    ('Video_Hacks', 'DeferEFBCopies'): (B, 1), ('Video_Hacks', 'EFBEmulateFormatChanges'): (B, 0), ('Video_Hacks', 'BBoxEnable'): (B, 0),
    ('Video_Hacks', 'VertexRounding'): (B, 0), ('Video_Hacks', 'ImmediateXFBEnable'): (B, 0), ('Video_Hacks', 'EarlyXFBOutput'): (B, 1),
    ('Video_Hacks', 'MissingColorValue'): (N, 0xFFFFFFFF), ('Video_Hacks', 'FastTextureSampling'): (B, 1), ('Video', 'PerfQueriesEnable'): (B, 0)}

def load(sections, name):
    if name not in there: return
    now = None
    for k, l in enumerate(open(os.path.join(folder, name), 'rb').read().decode().split('\n')):
        l = l.lstrip('\ufeff') if k == 0 else l
        l = l.removesuffix('\r')
        if not l: continue
        if l[0] == '[' and ']' in l:
            now = sections.setdefault(l[1:l.index(']')].lower(), ({}, []))
        elif now is not None and l[0] != '[':
            if l[0] in '$+*' or l[0] == '#' or '=' not in l: now[1].append(l)
            else: now[0][l.split('=', 1)[0].strip().lower()] = l.split('=', 1)[1].strip().strip('"')

def value(text, kind, usual):
    try:
        if kind == B: return {'true': 1, 'false': 0, '1': 1, '0': 0}[text.lower()]
        if kind == N: return int(text, 0) & 0xFFFFFFFF
        return round(float(text) * kind)
    except (ValueError, KeyError): return usual

def codes(sections, section, gecko):
    lines, out = sections.get(section.lower(), ({}, []))[1], []
    for l in lines:
        l = l.strip()
        if gecko and l[:1] == '#': continue
        if not gecko: l = l.split('#')[0].strip()
        if not l: continue
        if l[0] == '$' or gecko and l[0] == '+':
            name = l[l.index('$') + 1:]
            out.append([name.split('[')[0].strip() if gecko else name.strip(), l[0] == '+', []])
        elif l[0] != '*' and out: out[-1][2].append(l)
    for what in 'enabled', 'disabled':
        for l in sections.get(f'{section}_{what}'.lower(), ({}, []))[1]:
            for c in out:
                if l.strip() == '$' + c[0]: c[1] = what == 'enabled'
    return [c for c in out if c[2]]

def plain(l):
    """An encrypted line without the letters that can be taken for one another."""
    return l.upper().translate(str.maketrans('ILOS', '1105'))

def uncover(rows, hidden):
    """Takes the codes in `hidden` out of `rows` if they are what the encrypted lines hold: ours, encrypted again, are
    those lines, but for a first one that only says which game it is for."""
    for row in list(rows):
        name, *lines = row.split('|')
        if name not in hidden: continue
        again = [cheats.letters(*cheats.encrypt(*map(int, l.split()))) for l in lines]
        if again and again in (hidden[name], hidden[name][1:]):
            rows.remove(row)
            del hidden[name]

def expect(game, rev):
    sections, hidden = {}, {}
    for name in game[0], game[:3], game, f'{game}r{rev}': load(sections, name + '.ini')
    head = f'{game} {rev}'
    for (s, k), (kind, usual) in SETTINGS.items():
        have = sections.get(s.lower(), ({}, []))[0]
        v = value(have[k.lower()], kind, usual) if k.lower() in have else usual
        if v != usual: head += f' {k}={v}'
    out = set()
    for letter, s in ('P', 'OnFrame'), ('A', 'ActionReplay'), ('G', 'Gecko'):
        for name, on, lines in codes(sections, s, letter == 'G'):
            text = ''
            broken = False
            if letter == 'A' and any('-' in l for l in lines):
                hidden[('+' if on else '-') + 'A ' + name] = [plain(l) for l in lines]
                continue
            for l in lines:
                if letter == 'P':
                    w = l.replace('=', ':', 1).split(':')
                    text += f"|{int(w[0], 16)} {dict(byte=1, word=2, dword=4)[w[1]] | 256 * (len(w) > 3)}|{int(w[2], 16)} {int(w[3], 16) if len(w) > 3 else 0}"
                else:
                    w = l.split()
                    if len(w) >= 2 and all(re.fullmatch('[0-9A-Fa-f]{1,8}', x) for x in w[:2]): text += f'|{int(w[0], 16)} {int(w[1], 16)}'
                    else:
                        odd.add((game, name, l))
                        broken = letter == 'G'
                if broken: break
            if not broken: out.add(('+' if on else '-') + letter + ' ' + name + text)
    return head, out, hidden

odd = set()
if __name__ == '__main__':
    games = {l[:6] for l in open(os.path.join(top, 'wiitdb-en.txt'), encoding='utf8') if re.match(r'[GDPU]\w{5} = ', l)}
    games |= {n[:6] for n in there if re.fullmatch(r'[GDPU]\w{5}(r\d)?\.ini', n)} | {n[:3] + 'E99' for n in there if re.fullmatch(r'[GDPU]\w\w\.ini', n)}
    ask = [(g, r) for g in sorted(games) for r in range(4)]
    bad = settings = total = on = coded = 0
    for k in range(0, len(ask), 400):
        part = ask[k:k + 400]
        got = subprocess.run([os.path.join(here, '..', 'out', 'gekko'), *(x for g, r in part for x in ('--game', f'{g}r{r}'))], capture_output=True, check=True).stdout.decode()
        got = re.split(r'\n(?=[GDPU]\w{5} \d)', got.rstrip('\n'))
        assert len(got) == len(part)
        for (g, r), text in zip(part, got):
            head, *rows = text.split('\n')
            want, want_rows, hidden = expect(g, r)
            total += len(hidden)
            coded += len(hidden)
            rows = set(rows)
            uncover(rows, hidden)
            settings += want.count('=')
            total += len(want_rows)
            on += sum(x[0] == '+' for x in want_rows)
            if sorted(head.split()) != sorted(want.split()) or rows != want_rows or hidden:
                bad += 1
                if bad < 6: print(g, r, head, '/', want, sorted(rows ^ want_rows)[:4], hidden)
    print(f'{len(games)} games in 4 revisions: {bad} differ; {settings} settings, {total} patches and codes, {on} of them on, {coded} encrypted; lines not in the usual form: {len(odd)} {sorted(odd)}')
    sys.exit(bad != 0)
