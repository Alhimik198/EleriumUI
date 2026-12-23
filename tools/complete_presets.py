"""Brings the shipped HUD presets (data/.../Presets/*.json) to one standard, as the plugin's own
CompletePreset / HarmonizeStyle do for its built-in ones:
  * every widget kind a full HUD has (missing ones are taken from a complete donor preset, placed
    where they overlap nothing on 1920x1080 and 3440x1440, and given the preset's colours);
  * one look: every widget's frame (background, border, text, effects) follows the preset's health
    bar; bars also take its shape details. Fill colours stay each widget's own.
Run: python tools/complete_presets.py [--dry]"""
import copy
import json
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DATA = os.path.join(ROOT, 'data', 'SKSE', 'Plugins', 'EleriumUI')
PRESETS = os.path.join(DATA, 'Presets')
SKINS = os.path.join(DATA, 'Skins')
DONOR = 'ArcaneCollegium'

FULL = [0, 1, 2, 3, 4, 5, 6, 7, 9, 13, 14, 15, 16, 17, 18, 19, 20, 22]
BARS = {0, 1, 2, 3, 4, 10, 12, 13, 14, 15, 16, 19}
NAMES = {13: 'survival', 14: 'weapon_charge', 15: 'oxygen', 16: 'xp_progress', 17: 'hands', 18: 'companions',
         20: 'loot_feed', 22: 'quick_slots', 3: 'shout', 4: 'target_bar', 5: 'compass_main', 6: 'stealth_eye',
         7: 'active_effects', 9: 'info_clock', 19: 'boss_bar', 0: 'health', 1: 'magicka', 2: 'stamina'}
# which skin colours a bar of this kind takes (start, end)
FILL = {13: ('neutralStart', 'neutralEnd'), 14: ('magickaStart', 'magickaEnd'), 15: ('magickaStart', 'magickaEnd'),
        16: ('neutralStart', 'neutralEnd'), 19: ('targetStart', 'targetEnd'), 4: ('targetStart', 'targetEnd')}


def pivot(a):
    return [(0, 0), (.5, 0), (1, 0), (0, .5), (.5, .5), (1, .5), (0, 1), (.5, 1), (1, 1)][a]


def anchor_point(a, w, h, mx, my):
    mx = min(max(mx, 0), .35)
    my = min(max(my, 0), .35)
    l, r, t, b = w * mx, w * (1 - mx), h * my, h * (1 - my)
    return [(l, t), (w / 2, t), (r, t), (l, h / 2), (w / 2, h / 2), (r, h / 2), (l, b), (w / 2, b), (r, b)][a]


def rect(wd, w, h, mx, my):
    sc = min(max(wd.get('scale', 1.0), .4), 3.0)
    ew, eh = max(6, wd['width'] * sc), max(6, wd['height'] * sc)
    ax, ay = anchor_point(wd['anchor'], w, h, mx, my)
    fx, fy = pivot(wd['anchor'])
    x0, y0 = ax + wd['offsetX'] - fx * ew, ay + wd['offsetY'] - fy * eh
    return x0, y0, x0 + ew, y0 + eh


def overlaps(p, wd):
    for (w, h) in ((1920, 1080), (3440, 1440)):
        r = rect(wd, w, h, p.get('safeZoneMarginX', 0), p.get('safeZoneMarginY', 0))
        if r[0] < 0 or r[1] < 0 or r[2] > w or r[3] > h:
            return True
        for o in p['widgets']:
            if o is wd or not o.get('enabled', True) or o['kind'] == 11:
                continue
            q = rect(o, w, h, p.get('safeZoneMarginX', 0), p.get('safeZoneMarginY', 0))
            if r[0] < q[2] + 4 and r[2] + 4 > q[0] and r[1] < q[3] + 4 and r[3] + 4 > q[1]:
                return True
    return False


def place_free(p, wd):
    bottom = wd['anchor'] in (6, 7, 8)
    step = -8 if bottom else 8
    y0 = wd['offsetY']
    for i in range(90):
        if not overlaps(p, wd):
            return True
        wd['offsetY'] = y0 + step * (i + 1)
    # sideways too, before giving up
    wd['offsetY'] = y0
    x0 = wd['offsetX']
    for i in range(60):
        wd['offsetX'] = x0 + (8 if wd['anchor'] in (0, 3, 6) else -8) * (i + 1)
        if not overlaps(p, wd):
            return True
    wd['offsetX'] = x0
    return False


def harmonize(p, only=None):
    ref = next((w for w in p['widgets'] if w['kind'] == 0 and w.get('enabled', True)), None)
    if not ref:
        return 0
    rs = ref['style']
    n = 0
    for w in p['widgets']:
        if w is ref or (only is not None and w is not only):
            continue
        s = w['style']
        before = json.dumps(s, sort_keys=True)
        for k in ('bgColor', 'borderColor', 'textColor', 'borderThickness', 'showTextShadow', 'gloss', 'sheen', 'glow'):
            if k in rs:
                s[k] = copy.deepcopy(rs[k])
        if rs.get('rounding', 0) <= 12:
            s['rounding'] = rs.get('rounding', s.get('rounding'))
        if w['kind'] in BARS:
            # the thin level-progress line keeps its own (no frame texture on a hairline)
            keys = ('leadingEdge', 'skewDeg') if w['kind'] == 16 else ('leadingEdge', 'skewDeg', 'sliceMargin', 'bgTexturePath', 'frameTexturePath')
            for k in keys:
                if k in rs:
                    s[k] = copy.deepcopy(rs[k])
        n += before != json.dumps(s, sort_keys=True)
    return n


def main():
    dry = '--dry' in sys.argv
    donor = json.load(open(os.path.join(PRESETS, DONOR + '.json'), encoding='utf-8'))
    donor_by_kind = {w['kind']: w for w in donor['widgets']}
    for f in sorted(os.listdir(PRESETS)):
        if not f.endswith('.json') or 'backup' in f:
            continue
        path = os.path.join(PRESETS, f)
        p = json.load(open(path, encoding='utf-8'))
        skin = {}
        sp = os.path.join(SKINS, p.get('activeSkin', '') + '.json')
        if os.path.exists(sp):
            skin = json.load(open(sp, encoding='utf-8')).get('colors', {})
        have = {w['kind'] for w in p['widgets']}
        added, unplaced = [], []
        z = max([w.get('zOrder', 0) for w in p['widgets']] + [0])
        for k in FULL:
            if k in have:
                # present but switched off: on (a full HUD), except the old text summary of the hands
                for w in p['widgets']:
                    if w['kind'] == k and not w.get('enabled', True) and k != 8:
                        w['enabled'] = True
                        added.append(NAMES.get(k, str(k)) + '(on)')
                continue
            if k not in donor_by_kind:
                continue
            w = copy.deepcopy(donor_by_kind[k])
            z += 1
            w['id'] = f"{NAMES.get(k, 'w')}_{z}"
            w['zOrder'] = z
            w['enabled'] = True
            if k in FILL and skin.get(FILL[k][0]):
                w['style']['fillColorStart'] = skin[FILL[k][0]]
                w['style']['fillColorEnd'] = skin.get(FILL[k][1], skin[FILL[k][0]])
            p['widgets'].append(w)
            if not place_free(p, w):
                unplaced.append(NAMES.get(k, str(k)))
            harmonize(p, only=w)
            added.append(NAMES.get(k, str(k)))
        restyled = harmonize(p)
        if added or restyled:
            print(f"{f[:-5]:24} added: {', '.join(added) or '-':60} restyled: {restyled}" + (f"  NO ROOM: {unplaced}" if unplaced else ''))
            if not dry:
                with open(path, 'w', encoding='utf-8') as fh:
                    json.dump(p, fh, ensure_ascii=False, indent=2)


if __name__ == '__main__':
    main()
