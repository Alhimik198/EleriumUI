"""Can the window skins be read: the contrast (WCAG) of every text colour on what it is drawn over.

  python tools/check_contrast.py [skin ...]      4.5 is asked for text, 3.0 for what is large or a mark

Fields a skin's file leaves out are the defaults of include/UI/MenuSkin.h.
"""
import json, pathlib, re, sys

REPO = pathlib.Path(__file__).resolve().parents[1]
FIELDS = {m[1]: tuple(float(x.rstrip("f")) for x in m[2].split(","))
          for m in re.finditer(r"\bC\(\w+, (\w+), ([-\d.f, ]+?), \"", (REPO / "include/UI/MenuSkin.h").read_text("utf-8"))}
BACKS = ("panelBg", "paneBg", "popupTop", "popupBottom")
PAIRS = [(t, b, 4.5) for t in ("title", "label", "desc", "effect") for b in BACKS]
PAIRS += [(t, b, 3.0) for t in ("gold", "good", "bad", "magicka") for b in BACKS]
PAIRS += [("tabText", "tabTop", 4.5), ("tabText", "tabBottom", 4.5), ("tabIdleText", "tabIdleTop", 4.5), ("tabIdleText", "tabIdleBottom", 4.5),
          ("label", "select", 4.5), ("label", "cellTop", 4.5), ("label", "cellBottom", 4.5), ("label", "emptyTop", 4.5), ("label", "emptyBottom", 4.5), ("label", "quickBg", 4.5),
          ("tweenText", "tweenPlateTop", 4.5), ("tweenText", "tweenPlateBottom", 4.5), ("tweenText", "tweenHeaderBg", 4.5),
          ("tweenTextActive", "tweenPlateTop", 4.5), ("tweenTextActive", "tweenPlateBottom", 4.5)]


def lum(c):
    f = [x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4 for x in c[:3]]
    return 0.2126 * f[0] + 0.7152 * f[1] + 0.0722 * f[2]


def over(a, b):
    k = a[3] if len(a) > 3 else 1.0
    return tuple(a[i] * k + b[i] * (1 - k) for i in range(3))


def ratio(text, back, under):
    b = over(back, under)
    a, c = lum(over(text, b)), lum(b)
    return (max(a, c) + 0.05) / (min(a, c) + 0.05)


def skin(path):
    j = json.loads(path.read_text("utf-8-sig"))
    flat = dict(FIELDS)

    def take(o):
        for k, v in o.items():
            if isinstance(v, dict):
                take(v)
            elif k in FIELDS and isinstance(v, list):
                flat[k] = tuple(v)
    take(j)
    return flat


def problems(s):
    for t, b, need in PAIRS:
        under = s["panelBg"] if not b.startswith("tween") else (0.25, 0.25, 0.25)
        r = ratio(s[t], s[b], under)
        if r < need:
            yield t, b, r, need


def main():
    files = sorted((REPO / "data/SKSE/Plugins/EleriumUI/MenuSkins").glob("*.json"))
    if len(sys.argv) > 1:
        files = [f for f in files if f.stem in sys.argv[1:]]
    bad = 0
    for f in files:
        for t, b, r, need in problems(skin(f)):
            bad += 1
            print(f"{f.stem}: {t} on {b}: {r:.2f} (needs {need})")
    print(f"{len(files)} skin(s), {bad} pair(s) too close.")
    sys.exit(bad > 0)


if __name__ == "__main__":
    main()
