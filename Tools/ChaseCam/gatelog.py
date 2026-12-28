#!/usr/bin/env python3
"""gatelog.py [-f frames] game.log [name ...]   Of each part of a playtest (PALM_PLAYTEST say <name>): the frame in which the boom behind the car gets shorter by the most,
how far and how fast the car had gone by then and where the player looked. Needs palm.DriveCam.Trace 1. A car that is put elsewhere (go) does not count. -f: so many frames before and after it as well."""
import re, sys
num = re.compile(r'(\w+)=(-?[\d.]+)')
def read(path):
    seg, out, gone = '-', {}, False
    for l in open(path, errors='replace'):
        m = re.search(r'PALM_PLAYTEST say (\S+)', l)
        if m: seg = m.group(1); out[seg] = []; continue
        if 'PALM_PLAYTEST go ' in l: gone = True
        if 'PALM_DRIVECAM mode=chase' not in l: continue
        d = dict(num.findall(l)); r = {k: float(d[k]) for k in ('kmh', 'boom', 'wanted', 'free', 'off_tail', 'height', 'lift', 'dt')}
        r['go'] = gone; gone = False; out.setdefault(seg, []).append(r)
    return out
def tell(name, R, full):
    y = 0.; 
    for i, r in enumerate(R):
        y = 0. if r['go'] else y + r['kmh'] / 3.6 * r['dt']; r['y'] = y; r['step'] = 0. if i == 0 or r['go'] or abs(r['boom'] - R[i-1]['boom']) > 1.5 else R[i-1]['boom'] - r['boom']
    if not R: return
    i = max(range(len(R)), key=lambda n: R[n]['step']); r = R[i]
    look = next((n for n in range(len(R)) if abs(R[n]['free']) > 2.), None)
    print(f"{name:10s} 最大一帧 {r['step']*100:5.1f} 厘米  第 {i} 帧 走了 {r['y']:.1f} 米 {r['kmh']:.1f} km/h 视角 {r['free']:.0f}° 杆 {R[i-1]['boom']:.2f}→{r['boom']:.2f}（想要 {r['wanted']:.2f}）  最短 {min(q['boom'] for q in R[max(0,i-5):i+60]):.2f}"
          + (f"；视角从第 {look} 帧、{R[look]['y']:.1f} 米处开始转，早 {(i-look)*r['dt']:.2f} 秒" if look is not None else ''))
    if full:
        for q in R[max(0, i-full):i+full+1:2]: print(f"     {q['y']:5.1f} 米 {q['kmh']:4.1f} km/h 视角 {q['free']:6.1f} 杆 {q['boom']:.2f}/{q['wanted']:.2f} 这帧 {q['step']*100:+5.1f} 高 {q['height']:.2f} 抬 {q['lift']:.1f}")
if __name__ == '__main__':
    full = 0; a = sys.argv[1:]
    if a[0] == '-f': full = int(a[1]); a = a[2:]
    S = read(a[0])
    for k, R in S.items():
        if len(a) < 2 or k in a[1:]: tell(k, R, full)
