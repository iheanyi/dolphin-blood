"""mkgames.py DOLPHIN/Data/Sys/GameSettings > core/src/pgdata.blood: what Dolphin sets and offers for GameCube games.

Kept are the settings of core/src/pg.blood, the patches, and the Action Replay and Gecko codes, all as they stand in
Dolphin's files but for comments and notes. A key that is in neither list below stops the script: decide about it."""
import glob, os, re, sys

# As in pg.blood.
KEPT = {'Core': 'MMU FPRF DivByZeroExceptions MemoryCardSize ProgressiveScan',
        'Video_Settings': 'SafeTextureCacheColorSamples FastDepthCalc SuggestedAspectRatio WidescreenHeuristicAspectRatioSlop '
                          'WidescreenHeuristicStandardRatio WidescreenHeuristicWidescreenRatio MSAA EnablePixelLighting CPUCull',
        'Video_Enhancements': 'ForceTextureFiltering ArbitraryMipmapDetection',
        'Video_Hacks': 'EFBAccessEnable EFBToTextureEnable XFBToTextureEnable DeferEFBCopies EFBEmulateFormatChanges BBoxEnable '
                       'VertexRounding ImmediateXFBEnable EarlyXFBOutput MissingColorValue FastTextureSampling',
        'Video': 'PerfQueriesEnable'}
# Not needed here, and why.
LEFT_OUT = {
    'Core.CPUThread': 'the graphics FIFO is always read in step with the processor',
    'Core.SyncOnSkipIdle': 'only matters with CPUThread',
    'Core.DisableICache': 'code is always read from memory, as this asks for',
    'Core.HLE_BS2': 'there is no boot ROM image to start from, so always so',
    'Core.JITFollowBranch': "about Dolphin's translator",
    'Core.PageTableFastmem': "about how Dolphin's translator finds pages",
    'Core.HSPDevice': 'the Game Boy Player needs a Game Boy Advance, which is missing',
    'Core.Overclock': 'for the Game Boy Player only', 'Core.OverclockEnable': 'the same',
    'Core.RealWiiRemoteRepeatReports': 'Wii',
    'Video_Hacks.CapImmediateXFB': 'pictures are never shown at once',
    'Video_Hacks.EFBAccessTileSize': 'the processor always reads single pixels',
    'Video_Hacks.VISkip': 'no field is skipped for speed',
    'Video_Hacks.wideScreenHack': "in the wrong section, so Dolphin doesn't read it",
    'Video_Stereoscopy.StereoConvergence': 'no stereoscopy', 'Video_Stereoscopy.StereoEFBMonoDepth': 'no stereoscopy'}
CODES = ['OnFrame', 'OnFrame_Enabled', 'OnFrame_Disabled', 'ActionReplay', 'ActionReplay_Enabled', 'ActionReplay_Disabled',
         'Gecko', 'Gecko_Enabled', 'Gecko_Disabled']
kept = {f'{s}.{k}' for s, ks in KEPT.items() for k in ks.split()}

def read(path):
    """What a file has for us: settings by section, lines by section."""
    values, lines, section = {}, {}, None
    for l in open(path, encoding='utf-8-sig').read().splitlines():
        if l.startswith('[') and ']' in l:
            section = l[1:l.index(']')]
        elif section in CODES:
            l = l.strip()
            if section != 'Gecko': l = l.split('#')[0].strip()
            if l and l[0] not in '#*': lines.setdefault(section, []).append(' '.join(l.split()) if l[0] not in '$+' else l)
        elif section and '=' in l and l[0] not in '#$+*':
            k, v = (x.strip() for x in l.split('=', 1))
            if f'{section}.{k}' in kept: values.setdefault(section, {})[k] = v.strip('"')
            elif f'{section}.{k}' not in LEFT_OUT: sys.exit(f'{path}: {section}.{k} is new')
    for s in 'OnFrame', 'ActionReplay', 'Gecko':
        # Names with nothing after them are headings, and three Gecko codes have a digit that isn't one.
        codes = []
        for l in lines.get(s, []):
            if l[0] in '$+': codes.append([l])
            elif s == 'OnFrame' or '-' in l.split()[0]: codes[-1].append(l)
            else: codes[-1].append(' '.join(x.zfill(8) for x in l.split()[:2]))
        lines[s] = [l for c in codes if len(c) > 1 and (s != 'Gecko' or all(re.fullmatch('[0-9A-Fa-f]{8} [0-9A-Fa-f]{8}', x) for x in c[1:])) for l in c]
    return values, {s: ls for s, ls in lines.items() if ls}

HEAD = """/// Made by guest/mkgames.py from Dolphin's Data/Sys/GameSettings, whose authors these settings, patches and codes
/// are from. GPL-2.0-or-later, like the rest.
namespace gekko

/// Name of the file, in order, and what it says.
const PG_FILES: [(str, str); %d] = [
"""

if __name__ == '__main__':
    rows = []
    for path in sorted(glob.glob(os.path.join(sys.argv[1], '*.ini')), key=lambda p: os.path.basename(p)[:-4]):
        name = os.path.basename(path)[:-4]
        # The first letters of GameCube discs. All of Dolphin's files under P are for bonus discs of the GameCube.
        if not re.fullmatch(r'[GDPU](\w\w(\w\w\w(r\d+)?)?)?', name): continue
        values, lines = read(path)
        text = ''.join(f'[{s}]\n' + ''.join(f'{k}={v}\n' for k, v in kv.items()) for s, kv in values.items())
        text += ''.join(f'[{s}]\n' + ''.join(l + '\n' for l in ls) for s, ls in lines.items())
        if not text: continue
        for a, b in ('\\', '\\\\'), ('"', '\\"'), ('$', '$$'), ('\t', ' '), ('\n', '\\n'): text = text.replace(a, b)
        rows.append(f'    ("{name}", "{text}"),\n')
    if not rows: sys.exit('no files there')
    sys.stdout.write(HEAD % len(rows) + ''.join(rows) + ']\n')
