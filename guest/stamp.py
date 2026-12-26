"""Runs a command, prints host milliseconds between BENCH lines, and stops it at `BENCH end`."""
import subprocess, sys, time, re
p = subprocess.Popen(sys.argv[1:], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, bufsize=0)
last = time.monotonic(); buf = b""
while True:
    ch = p.stdout.read(1)
    if not ch: break
    if ch not in b"\r\n": buf += ch; continue
    m = re.search(rb"BENCH (\w+) ?(\w*)", buf); buf = b""
    if not m: continue
    now = time.monotonic(); name = m[1].decode()
    if name not in ("start", "end"): print(f"{name:8} {m[2].decode():>8} {1000*(now-last):9.0f} ms", flush=True)
    last = now
    if name == "end": break
p.kill()
