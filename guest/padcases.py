#!/usr/bin/env python3
"""Random settings of sticks and triggers, one a line, for padref.sh."""
import math, random
r = random.Random(5)
def n(v): return f'{v:.4f}'.rstrip('0').rstrip('.')
def stick(name):
    out = []
    # Anywhere, along the edges and on the axes, where rounding and notches matter.
    kind, a, d = r.randrange(5), r.random() * math.tau, r.random() ** .5
    if kind == 1: a = r.randrange(16) * math.tau / 16
    if kind == 2: d = 1
    if kind == 3: x, y = r.choice([-1, 0, 1]), r.choice([-1, 0, 1])
    else: x, y = d * math.cos(a), d * math.sin(a)
    for v, more, less in (x, 'Right', 'Left'), (y, 'Up', 'Down'):
        if v: out.append((more if v > 0 else less, n(abs(v))))
    if r.random() < .2: out.append(('Modifier', r.choice(['1', n(r.random())])))
    if r.random() < .1: out.append(('Modifier/Range', n(r.random() * 100)))
    if r.random() < .5: out.append(('Dead Zone', n(r.random() * 50)))
    if r.random() < .4: out.append(('Gate Size', n(1 + r.random() * 99)))
    if r.random() < .4: out.append(('Virtual Notches', n(r.random() * 45)))
    if r.random() < .3: out.append(('Center', f'{r.uniform(-20, 20):.2f} {r.uniform(-20, 20):.2f}'))
    c = r.randrange(4)
    if c == 1: out.append(('Calibration', '100.00'))
    if c == 2: out.append(('Calibration', ' '.join(['100.00', '141.42'] * 4)))
    if c == 3: out.append(('Calibration', ' '.join(f'{r.uniform(60, 120):.2f}' for _ in range(r.choice([1, 2, 3, 8, 32])))))
    return [(name + '/' + k, v) for k, v in out]
def triggers():
    out = []
    for k in 'L', 'R', 'L-Analog', 'R-Analog':
        if r.random() < .8: out.append((k, r.choice(['0', '1', '0.9', n(r.random()), n(r.random())])))
        if r.random() < .1: out.append((k + '/Range', n(r.random() * 200)))
    if r.random() < .5: out.append(('Dead Zone', n(r.random() * 25)))
    if r.random() < .5: out.append(('Threshold', n(1 + r.random() * 99)))
    return [('Triggers/' + k, v) for k, v in out]
for _ in range(20000): print(';'.join(k + '=' + v for k, v in stick('Main Stick') + stick('C-Stick') + triggers()))
