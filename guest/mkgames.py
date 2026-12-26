"""mkgames.py DOLPHIN/Data/Sys/GameSettings: prints the table in core/src/retail.blood, from what Dolphin sets for
GameCube games."""
import collections, glob, os, re, sys
FLAGS = [
    ("RT_MMU", "MMU", "True"), ("RT_IN_STEP", "CPUThread", "False"), ("RT_FP_TRAPS", "DivByZeroExceptions", "True"),
    ("RT_EFB_ACCESS", "EFBAccessEnable", "True"), ("RT_EFB_TO_RAM", "EFBToTextureEnable", "False"),
    ("RT_XFB_TO_RAM", "XFBToTextureEnable", "False"), ("RT_EFB_FORMATS", "EFBEmulateFormatChanges", "True"),
    ("RT_BBOX", "BBoxEnable", "True"), ("RT_PERF", "PerfQueriesEnable", "True"), ("RT_HASH_ALL", "SafeTextureCacheColorSamples", "0"),
    ("RT_HASH_MORE", "SafeTextureCacheColorSamples", "512 2048 4096"), ("RT_ROUND", "VertexRounding", "True"),
    ("RT_NO_FILTER", "ForceTextureFiltering", "0"), ("RT_MIPS", "ArbitraryMipmapDetection", "True"),
    ("RT_CARD_59", "MemoryCardSize", "0"), ("RT_CARD_251", "MemoryCardSize", "2")]
games = collections.defaultdict(set)
for path in sorted(glob.glob(os.path.join(sys.argv[1], "*.ini"))):
    name = os.path.basename(path)[:-4]
    if not re.fullmatch(r"[GDPU]\w\w(\w\w\w)?", name): continue
    for key, value in re.findall(r"(?m)^\s*(\w+)\s*=\s*([^\s#]+)", open(path, encoding="utf8", errors="replace").read()):
        hits = [f for f, k, v in FLAGS if k == key and value in v.split()]
        for f in hits: games[f].add(name)
        if not hits and len(name) == 6 and any(k == key and name[:3] in games[f] for f, k, _ in FLAGS):
            sys.exit(f"{name} undoes {key}, which the table can't say")
for f, _, _ in FLAGS: print(f'    ({f}, "{" ".join(sorted(games[f]))}"),')
