"""Moves the widgets of the shipped HUD presets apart, by what they really draw.

The bench draws every widget alone and tells its box with the text, plates and marks around it (`boxes`, in
both languages). A widget that lies on a more important one, or hangs over the screen's edge, goes to the
nearest free place - free on 16:9 and 21:9. The player's bars and the compass stay where they are.

Run after a build:   python tools/arrange_presets.py [--check]
--check only tells the overlaps. Writes the shipped .json files and src/HUD/BuiltInPlacement.inc: the same
places for the presets the plugin makes itself when their file is missing.
"""
import json, pathlib, re, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
import numpy as np

HERE = pathlib.Path(__file__).resolve().parent
REPO = HERE.parent
PRESETS = REPO / 'data/SKSE/Plugins/EleriumUI/Presets'
BENCH = REPO / 'build/bench'
sys.path[:0] = [str(HERE), str(HERE / 'bench')]
import run as bench
from complete_presets import rect

KIND = ('health magicka stamina shout target compass stealth effects summary info global perf value survival charge '
        'oxygen level hands companions boss feed external quick').split()
FIXED = ('health', 'magicka', 'stamina', 'compass')
ORDER = ('health magicka stamina compass boss target quick hands shout effects stealth value companions feed oxygen '
         'info charge survival level summary global external').split()
SCREENS = ((1920, 1080), (2560, 1440), (3440, 1440))
GAP = 4


def part(job):
    i, names, lang = job
    place = BENCH / 'boxes' / f'{lang}{i}'
    shutil.rmtree(place, ignore_errors=True)
    shutil.copytree(REPO / 'data', place / 'Data', ignore=shutil.ignore_patterns('Bundles'))
    (place / 'User').mkdir()
    script = place / 'script.txt'
    script.write_text(''.join(f'load {n}\nboxes\n' for n in names), 'utf-8')
    r = subprocess.run([str(BENCH / 'bench.exe'), str(script), lang, names[0]], cwd=place, capture_output=True, timeout=300)
    text = r.stdout.decode('utf-8', 'replace')
    if 'DONE' not in text:
        sys.exit(f'the bench failed: {text[-500:]}{r.stderr[-500:]}')
    return [l.strip().split('|')[1:] for l in text.splitlines() if l.startswith('BOX')]


def pads(names, jobs=6):
    """{(preset, widget): how far its drawing goes over its rectangle: left, up, right, down}"""
    out = {}
    with ThreadPoolExecutor(jobs) as pool:
        for rows in pool.map(part, [(i, names[i::jobs // 2], lang) for lang in ('en', 'ru') for i in range(jobs // 2)]):
            for p, w, _, *n in rows:
                n = list(map(float, n))
                d = (n[0] - n[4], n[1] - n[5], n[6] - n[2], n[7] - n[3])
                out[p, w] = tuple(max(0.0, a, b) for a, b in zip(d, out.get((p, w), (0,) * 4)))
    return out


def boxes(p, w, pad):
    out = []
    for sw, sh in SCREENS:
        a = rect(w, sw, sh, p.get('safeZoneMarginX', 0), p.get('safeZoneMarginY', 0))
        out.append((a[0] - pad[0], a[1] - pad[1], a[2] + pad[2], a[3] + pad[3]))
    return out


def hits(a, b, gap=0):
    return any(x[0] < y[2] + gap and x[2] + gap > y[0] and x[1] < y[3] + gap and x[3] + gap > y[1] for x, y in zip(a, b))


def outside(a):
    return any(x[0] < 0 or x[1] < 0 or x[2] > s[0] or x[3] > s[1] for x, s in zip(a, SCREENS))


def problems(p, pad):
    ws = [w for w in p['widgets'] if w.get('enabled', True) and KIND[w['kind']] != 'perf']
    bx = [boxes(p, w, pad.get((p['name'], w['id']), (0,) * 4)) for w in ws]
    out = [f"{KIND[w['kind']]} off the screen" for w, b in zip(ws, bx) if outside(b)]
    # the player's bars are one group: a hair's breadth between them, a long text under an upright one
    def group(a, b):
        return KIND[a['kind']] in FIXED[:3] and KIND[b['kind']] in FIXED[:3]
    upright = any(w['kind'] == 0 and w['height'] > w['width'] for w in ws)
    out += [f"{KIND[ws[j]['kind']]} / {KIND[ws[i]['kind']]}" for i in range(len(ws)) for j in range(i) 
            if (not (group(ws[i], ws[j]) and upright)) and hits(bx[i], bx[j], -4 if group(ws[i], ws[j]) else -1)]
    return out


def arrange(p, pad):
    ws = [w for w in p['widgets'] if w.get('enabled', True) and KIND[w['kind']] != 'perf']
    ws.sort(key=lambda w: ORDER.index(KIND[w['kind']]))
    bx = {w['id']: boxes(p, w, pad.get((p['name'], w['id']), (0,) * 4)) for w in ws}
    dy, dx = np.meshgrid(np.arange(-900, 901, 2), np.arange(-600, 601, 6), indexing='ij')
    moved, done = {}, []
    middle = [(w / 2 - 260, h / 2 - 150, w / 2 + 260, h / 2 + 190) for w, h in SCREENS]  # the crosshair and round it
    for n, w in enumerate(ws):
        me = bx[w['id']]
        if KIND[w['kind']] in FIXED or not (outside(me) or any(hits(me, o, -1) for o in done)):
            done.append(me)
            continue
        centred = w['anchor'] in (1, 4, 7)
        cost = np.abs(dy) + np.abs(dx) * (8.0 if centred else 1.3)
        free = np.ones(dy.shape, bool)
        later = [bx[o['id']] for o in ws[n + 1:]]
        for s, (sw, sh) in enumerate(SCREENS):
            x0, y0, x1, y1 = me[s][0] + dx, me[s][1] + dy, me[s][2] + dx, me[s][3] + dy
            free &= (x0 >= 2) & (y0 >= 2) & (x1 <= sw - 2) & (y1 <= sh - 2)
            over = lambda b: (x0 < b[2] + GAP) & (x1 + GAP > b[0]) & (y0 < b[3] + GAP) & (y1 + GAP > b[1])
            for o in done:
                free &= ~over(o[s])
            free &= ~over(middle[s])
            for o in later:
                cost = cost + over(o[s]) * 60.0  # better not where it would push the next one away
        if not free.any():
            print(f"  {p['name']}: no room for {w['id']}")
            done.append(me)
            continue
        i = np.unravel_index(np.argmin(np.where(free, cost, 1e9)), cost.shape)
        w['offsetX'] = float(round(w['offsetX'] + dx[i], 2))
        w['offsetY'] = float(round(w['offsetY'] + dy[i], 2))
        bx[w['id']] = boxes(p, w, pad.get((p['name'], w['id']), (0,) * 4))
        done.append(bx[w['id']])
        moved[w['id']] = (w['offsetX'], w['offsetY'])
    return moved


def main():
    check = '--check' in sys.argv
    if '--no-build' not in sys.argv:
        bench.build()
    presets = {f: json.loads(f.read_text('utf-8')) for f in sorted(PRESETS.glob('*.json'))}
    pad = pads([f.stem for f in presets])
    bad, places = 0, {}
    rev = re.search(r'kPresetsRev = "([^"]+)"', (REPO / 'src/HUD/HudLayoutEngine.cpp').read_text('utf-8'))[1]
    for f, p in presets.items():
        assert p['name'] == f.stem, f
        before = problems(p, pad)
        if not check and before:
            moved = arrange(p, pad)
            print(f"{f.stem:24} {len(before)} -> {len(problems(p, pad))}  moved: {', '.join(moved)}")
        builtin = (p.get('author') or '').startswith('Elerium UI (')
        if not check:
            if builtin:
                p['author'] = f'Elerium UI ({rev})'  # an older one is written anew by the plugin
            text = json.dumps(p, ensure_ascii=False, indent=2)
            if json.loads(f.read_text('utf-8')) != p:
                f.write_text(text, 'utf-8', newline='\n')
        left = problems(p, pad)
        bad += len(left)
        if left:
            print(f"{f.stem:24} {'; '.join(left)}")
        if builtin:
            kinds = [w['kind'] for w in p['widgets'] if w.get('enabled', True)]
            for w in p['widgets']:
                if KIND[w['kind']] not in FIXED + ('perf',) and w.get('enabled', True) and kinds.count(w['kind']) == 1:
                    size = (0, 0) if KIND[w['kind']] in ('hands', 'quick') else (w['width'], w['height'])  # squares: by their icons
                    places[f.stem, w['kind']] = w['anchor'], w['offsetX'], w['offsetY'], *size, w['textLayout']
    if not check:
        inc = ''.join('{ "%s", %d, %d, %.2ff, %.2ff, %.2ff, %.2ff, %d },\n' % (*k, *v) for k, v in sorted(places.items()))
        (REPO / 'src/HUD/BuiltInPlacement.inc').write_text('// made by tools/arrange_presets.py\n' + inc, 'utf-8', newline='\n')
    print(f'{len(presets)} presets, {bad} overlaps')
    sys.exit(bad > 0)


if __name__ == '__main__':
    main()
