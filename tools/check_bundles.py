#!/usr/bin/env python3
"""
Strict validator for Elerium UI bundles ("HUD + Windows + Icons").
Uses ONLY Python 3 standard library modules.

Checks for every data/SKSE/Plugins/EleriumUI/Bundles/<Id>/bundle.json:
  - Bundle manifest schema, EN/RU localization, existing references & preview.png (960x540)
  - Skins/<Id>.json (format, version, enum bounds, 21 colors incl. accentStart/End, frame texture)
  - MenuSkins/<Id>.json parsed dynamically against ELUI_MENU_SKIN_FIELDS in include/UI/MenuSkin.h
    (no unknown groups/fields, numeric ranges respected, WCAG >= 4.5:1 contrast, colorblind delta)
  - Presets/<Id>.json (format v3, activeSkin, all 19 vanillaHud fields, worldHud, all 18 required
    WidgetKinds enabled, EquipSlotWidget SlotSquares, zero out-of-bounds & zero overlap on
    1920x1080, 2560x1440, 3840x2160, 3440x1440)
  - IconPacks/<Id>/ containing all 47 IconKey PNGs parsed dynamically from src/HUD/IconRenderer.cpp
    (128x128 RGBA, transparent corners, bright tintable luminance, <= 8 px margin on major axis)
  - IconPacks/README.txt entry present for each bundle pack
  - At least one high-contrast accessibility bundle (large MenuSkin sizes & >= 10:1 title contrast)
"""

from __future__ import annotations

import json
import math
import re
import struct
import sys
import zlib
from pathlib import Path
from typing import Any

REPO_ROOT = Path(__file__).resolve().parent.parent
DATA_ROOT = REPO_ROOT / "data" / "SKSE" / "Plugins" / "EleriumUI"
MENU_SKIN_H = REPO_ROOT / "include" / "UI" / "MenuSkin.h"
ICON_RENDERER_CPP = REPO_ROOT / "src" / "HUD" / "IconRenderer.cpp"

HEX8_RE = re.compile(r"^#[0-9A-F]{8}$")
ID_RE = re.compile(r"^[A-Za-z0-9_]+$")

REQUIRED_SKIN_COLORS = {
    "healthStart", "healthMid", "healthEnd",
    "magickaStart", "magickaMid", "magickaEnd",
    "staminaStart", "staminaMid", "staminaEnd",
    "shoutStart", "shoutEnd",
    "targetStart", "targetEnd",
    "neutralStart", "neutralEnd",
    "phantomColor", "bgColor", "borderColor", "textColor",
    "accentStart", "accentEnd",
}

REQUIRED_VANILLA_HUD_KEYS = {
    "hideHealth", "hideMagicka", "hideStamina", "hideCompass",
    "hideShout", "hideStealth", "hideCrosshair", "hideEnemyHealth",
    "hideChargeMeters", "hideActivatePrompt", "hideSubtitles",
    "hideNotifications", "hideQuestUpdates", "hideLevelMeter",
    "hideLocationName", "hideArrowCount", "hideQuestMarker",
    "hideTutorials", "hiddenExternal",
}

REQUIRED_WIDGET_KINDS = {
    0,   # HealthBar
    1,   # MagickaBar
    2,   # StaminaBar
    3,   # ShoutCooldown
    4,   # TargetBar
    5,   # CompassStrip
    6,   # StealthIndicator
    7,   # ActiveEffectsList
    9,   # PlayerInfoClock
    13,  # SurvivalBar
    14,  # WeaponChargeBar
    15,  # OxygenBar
    16,  # XpProgressBar
    17,  # EquipSlotWidget (SlotSquares)
    18,  # CompanionBars
    19,  # BossBar
    20,  # NotificationFeed
    22,  # QuickSlotBar
}

COMPASS_CORE_KEYS = (
    "quest", "quest_misc", "quest_door", "waypoint", "enemy", "enemy_boss"
)

RESOLUTIONS = (
    (1920.0, 1080.0),
    (2560.0, 1440.0),
    (3840.0, 2160.0),
    (3440.0, 1440.0),
)


# ---------------------------------------------------------------------------
# Source-code parsers (MenuSkin.h + IconRenderer.cpp)
# ---------------------------------------------------------------------------


def parse_menu_skin_fields(header_path: Path) -> list[dict[str, Any]]:
    text = header_path.read_text(encoding="utf-8")
    macro_start = text.find("#define ELUI_MENU_SKIN_FIELDS")
    if macro_start < 0:
        raise RuntimeError(f"ELUI_MENU_SKIN_FIELDS not found in {header_path}")
    struct_pos = text.find("struct MenuSkin", macro_start)
    block = text[macro_start : struct_pos if struct_pos > 0 else len(text)]

    # Match C/F/B macros cleanly, ignoring any parentheses inside the quoted RU/EN strings
    pat = re.compile(r'^\s*([CFB])\s*\(\s*(\w+)\s*,\s*(\w+)\s*,\s*([^"]+?)\s*,\s*"', re.MULTILINE)
    fields: list[dict[str, Any]] = []
    for m in pat.finditer(block):
        kind, group, name, args_str = m.group(1), m.group(2), m.group(3), m.group(4)
        entry: dict[str, Any] = {"kind": kind, "group": group, "name": name}
        if kind == "F":
            nums = [float(x.rstrip("f")) for x in re.findall(r"[-+]?\d+(?:\.\d+)?f?", args_str)]
            if len(nums) != 3:
                raise RuntimeError(f"Unexpected F macro args for {group}.{name}: {args_str}")
            entry["min"] = nums[1]
            entry["max"] = nums[2]
        elif kind == "C":
            entry["min"] = 0.0
            entry["max"] = 1.0
        fields.append(entry)
    if len(fields) < 50:
        raise RuntimeError(f"Parsed suspiciously few MenuSkin fields ({len(fields)}) from {header_path}")
    return fields


def parse_icon_keys(cpp_path: Path) -> list[str]:
    text = cpp_path.read_text(encoding="utf-8")
    m_fn = re.search(r"const\s+char\*\s+IconKey\s*\([^)]*\)\s*noexcept\s*\{(.*?)\n\t\}", text, re.S)
    if not m_fn:
        raise RuntimeError(f"IconKey function not found in {cpp_path}")
    keys = re.findall(r'case\s+IconId::\w+\s*:\s*return\s+"([a-z0-9_]+)"', m_fn.group(1))
    if len(keys) != 47:
        raise RuntimeError(f"Expected 47 IconKey entries in {cpp_path}, found {len(keys)}")
    return keys


# ---------------------------------------------------------------------------
# Pure-stdlib PNG reader & pixel decoder (RGBA8 non-interlaced)
# ---------------------------------------------------------------------------


def _paeth(a: int, b: int, c: int) -> int:
    p = a + b - c
    pa = abs(p - a)
    pb = abs(p - b)
    pc = abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    if pb <= pc:
        return b
    return c


def inspect_png(path: Path, decode_pixels: bool = False) -> dict[str, Any]:
    data = path.read_bytes()
    if not data.startswith(b"\x89PNG\r\n\x1a\n"):
        raise ValueError(f"{path}: invalid PNG signature")

    pos = 8
    width = height = bit_depth = color_type = interlace = -1
    idat_chunks: list[bytes] = []
    saw_iend = False

    while pos + 8 <= len(data):
        length = struct.unpack(">I", data[pos : pos + 4])[0]
        ctype = data[pos + 4 : pos + 8]
        payload = data[pos + 8 : pos + 8 + length]
        pos += 12 + length
        if ctype == b"IHDR":
            width, height, bit_depth, color_type, _, _, interlace = struct.unpack(">IIBBBBB", payload)
        elif ctype == b"IDAT":
            idat_chunks.append(payload)
        elif ctype == b"IEND":
            saw_iend = True
            break

    if width <= 0 or height <= 0 or not saw_iend:
        raise ValueError(f"{path}: malformed PNG chunks")
    if bit_depth != 8 or color_type != 6:
        raise ValueError(f"{path}: expected RGBA 8-bit PNG (bit_depth={bit_depth}, color_type={color_type})")

    info: dict[str, Any] = {"width": width, "height": height}
    if not decode_pixels:
        return info

    if interlace != 0:
        raise ValueError(f"{path}: interlaced PNG not supported by strict decoder")

    raw = zlib.decompress(b"".join(idat_chunks))
    bpp = 4
    stride = width * bpp
    expected = (stride + 1) * height
    if len(raw) != expected:
        raise ValueError(f"{path}: decompressed length {len(raw)} != {expected}")

    recon = bytearray(width * height * bpp)
    for y in range(height):
        src_row = y * (stride + 1)
        ftype = raw[src_row]
        dst_row = y * stride
        for x in range(stride):
            val = raw[src_row + 1 + x]
            a = recon[dst_row + x - bpp] if x >= bpp else 0
            b = recon[dst_row - stride + x] if y > 0 else 0
            c = recon[dst_row - stride + x - bpp] if (y > 0 and x >= bpp) else 0
            if ftype == 0:
                recon[dst_row + x] = val
            elif ftype == 1:
                recon[dst_row + x] = (val + a) & 0xFF
            elif ftype == 2:
                recon[dst_row + x] = (val + b) & 0xFF
            elif ftype == 3:
                recon[dst_row + x] = (val + ((a + b) >> 1)) & 0xFF
            elif ftype == 4:
                recon[dst_row + x] = (val + _paeth(a, b, c)) & 0xFF
            else:
                raise ValueError(f"{path}: unsupported filter {ftype}")

    min_x, min_y = width, height
    max_x, max_y = -1, -1
    opaque_lums: list[float] = []
    opaque_px = 0
    for y in range(height):
        row_off = y * stride
        for x in range(width):
            i = row_off + x * 4
            r, g, b, a = recon[i], recon[i + 1], recon[i + 2], recon[i + 3]
            if a > 16:
                opaque_px += 1
                if x < min_x:
                    min_x = x
                if x > max_x:
                    max_x = x
                if y < min_y:
                    min_y = y
                if y > max_y:
                    max_y = y
            if a > 200:
                opaque_lums.append(0.299 * r + 0.587 * g + 0.114 * b)

    info["corner_alphas"] = (recon[3], recon[(width * height - 1) * 4 + 3])
    info["bbox"] = (min_x, min_y, max_x, max_y) if max_x >= 0 else None
    info["opaque_ratio"] = opaque_px / float(width * height)
    if opaque_lums:
        opaque_lums.sort()
        info["p75_lum"] = opaque_lums[int(0.75 * (len(opaque_lums) - 1))]
    else:
        info["p75_lum"] = 0.0
    return info


# ---------------------------------------------------------------------------
# Color / Contrast & Rect Geometry Helpers
# ---------------------------------------------------------------------------


def srgb_to_linear(c: float) -> float:
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def rel_lum(rgba: list[float]) -> float:
    return (
        0.2126 * srgb_to_linear(rgba[0])
        + 0.7152 * srgb_to_linear(rgba[1])
        + 0.0722 * srgb_to_linear(rgba[2])
    )


def contrast_ratio(fg: list[float], bg: list[float]) -> float:
    l1 = rel_lum(fg)
    l2 = rel_lum(bg)
    hi, lo = max(l1, l2), min(l1, l2)
    return (hi + 0.05) / (lo + 0.05)


def compute_widget_rect(
    w: dict[str, Any], disp_w: float, disp_h: float, mx: float, my: float
) -> tuple[float, float, float, float]:
    eff_w = max(6.0, float(w["width"]) * max(0.4, min(3.0, float(w["scale"]))))
    eff_h = max(6.0, float(w["height"]) * max(0.4, min(3.0, float(w["scale"]))))
    anchor = int(w["anchor"])
    safe_l = disp_w * max(0.0, min(0.35, mx))
    safe_r = disp_w * (1.0 - max(0.0, min(0.35, mx)))
    safe_t = disp_h * max(0.0, min(0.35, my))
    safe_b = disp_h * (1.0 - max(0.0, min(0.35, my)))
    mid_x = disp_w * 0.5
    mid_y = disp_h * 0.5

    anc_pts = {
        0: (safe_l, safe_t), 1: (mid_x, safe_t), 2: (safe_r, safe_t),
        3: (safe_l, mid_y),  4: (mid_x, mid_y),  5: (safe_r, mid_y),
        6: (safe_l, safe_b), 7: (mid_x, safe_b), 8: (safe_r, safe_b),
    }
    pivots = {
        0: (0.0, 0.0), 1: (0.5, 0.0), 2: (1.0, 0.0),
        3: (0.0, 0.5), 4: (0.5, 0.5), 5: (1.0, 0.5),
        6: (0.0, 1.0), 7: (0.5, 1.0), 8: (1.0, 1.0),
    }
    ax, ay = anc_pts[anchor]
    fx, fy = pivots[anchor]
    min_x = ax + float(w["offsetX"]) - fx * eff_w
    min_y = ay + float(w["offsetY"]) - fy * eff_h
    max_x = min_x + eff_w
    max_y = min_y + eff_h

    tl = int(w["textLayout"])
    is_linear_bar = int(w["kind"]) in (0, 1, 2, 3, 4, 10, 12, 13, 14, 15, 16, 19)
    if is_linear_bar and bool(w["style"].get("showValueNumbers", True)):
        if tl == 3:
            min_y -= 15.0
        elif tl == 4:
            max_y += 15.0
        elif tl == 5:
            min_x -= 64.0
        elif tl == 6:
            max_x += 64.0
    elif is_linear_bar and tl == 3:
        min_y -= 15.0
    elif is_linear_bar and tl == 4:
        max_y += 15.0
    return (min_x, min_y, max_x, max_y)


def rects_overlap(a: tuple[float, float, float, float], b: tuple[float, float, float, float], pad: float = 2.0) -> bool:
    return not (a[2] + pad <= b[0] or b[2] + pad <= a[0] or a[3] + pad <= b[1] or b[3] + pad <= a[1])


# ---------------------------------------------------------------------------
# Per-artifact Validators
# ---------------------------------------------------------------------------


def validate_json_file(path: Path) -> Any:
    raw_bytes = path.read_bytes()
    if raw_bytes.startswith(b"\xef\xbb\xbf"):
        raise ValueError(f"{path}: UTF-8 BOM is forbidden")
    return json.loads(raw_bytes.decode("utf-8"))


def validate_skin(skin_name: str, errors: list[str]) -> dict[str, Any] | None:
    p = DATA_ROOT / "Skins" / f"{skin_name}.json"
    if not p.is_file():
        errors.append(f"Missing HUD Skin: {p}")
        return None
    s = validate_json_file(p)
    if s.get("format") != "EleriumUI-Skin" or s.get("version") != 1:
        errors.append(f"{p.name}: bad format/version")
    if s.get("name") != skin_name:
        errors.append(f"{p.name}: name mismatch ({s.get('name')})")
    if not (0 <= int(s.get("barShape", -1)) <= 12):
        errors.append(f"{p.name}: barShape out of 0..12")
    if not (0 <= int(s.get("gradient", -1)) <= 4):
        errors.append(f"{p.name}: gradient out of 0..4")
    if not (0.0 <= float(s.get("rounding", -1)) <= 32.0):
        errors.append(f"{p.name}: rounding out of 0..32")
    if not (-25.0 <= float(s.get("skewDeg", 99)) <= 25.0):
        errors.append(f"{p.name}: skewDeg out of -25..25")
    if not (0.0 <= float(s.get("borderThickness", -1)) <= 8.0):
        errors.append(f"{p.name}: borderThickness out of 0..8")
    if not (2 <= int(s.get("segments", 0)) <= 40):
        errors.append(f"{p.name}: segments out of 2..40")

    cols = s.get("colors", {})
    missing = REQUIRED_SKIN_COLORS - set(cols.keys())
    if missing:
        errors.append(f"{p.name}: missing color keys {sorted(missing)}")
    for ck, cv in cols.items():
        if not isinstance(cv, str) or not HEX8_RE.match(cv):
            errors.append(f"{p.name}: invalid #RRGGBBAA for {ck}={cv}")
    for req_nz in ("accentStart", "accentEnd"):
        if req_nz in cols and cols[req_nz].endswith("00"):
            errors.append(f"{p.name}: {req_nz} must be explicit (non-zero alpha)")

    ftex = s.get("frameTexturePath", "")
    if ftex:
        tp = DATA_ROOT / "Textures" / ftex
        if not tp.is_file():
            errors.append(f"{p.name}: missing frameTexturePath {tp}")
        else:
            info = inspect_png(tp, decode_pixels=False)
            w = info["width"]
            if w & (w - 1) != 0:
                errors.append(f"{tp.name}: width {w} is not power-of-two")
    return s


def validate_menu_skin(
    ms_name: str, schema: list[dict[str, Any]], errors: list[str]
) -> dict[str, Any] | None:
    p = DATA_ROOT / "MenuSkins" / f"{ms_name}.json"
    if not p.is_file():
        errors.append(f"Missing MenuSkin: {p}")
        return None
    ms = validate_json_file(p)
    if ms.get("name") != ms_name or not isinstance(ms.get("author"), str) or not ms["author"]:
        errors.append(f"{p.name}: invalid name/author")

    expected_by_group: dict[str, dict[str, dict[str, Any]]] = {}
    for f in schema:
        expected_by_group.setdefault(f["group"], {})[f["name"]] = f

    allowed_top = {"name", "author"} | set(expected_by_group.keys())
    unknown_top = set(ms.keys()) - allowed_top
    if unknown_top:
        errors.append(f"{p.name}: unknown top-level keys {sorted(unknown_top)}")

    for grp, gfields in expected_by_group.items():
        if grp not in ms or not isinstance(ms[grp], dict):
            errors.append(f"{p.name}: missing group '{grp}'")
            continue
        unknown_inner = set(ms[grp].keys()) - set(gfields.keys())
        if unknown_inner:
            errors.append(f"{p.name}: unknown fields in {grp}: {sorted(unknown_inner)}")
        for fname, meta in gfields.items():
            if fname not in ms[grp]:
                errors.append(f"{p.name}: missing field {grp}.{fname}")
                continue
            val = ms[grp][fname]
            if meta["kind"] == "C":
                if not isinstance(val, list) or len(val) != 4 or any(not isinstance(x, (int, float)) or not (0.0 <= float(x) <= 1.0) for x in val):
                    errors.append(f"{p.name}: {grp}.{fname} invalid RGBA array {val}")
            elif meta["kind"] == "F":
                if isinstance(val, bool) or not isinstance(val, (int, float)) or not (meta["min"] <= float(val) <= meta["max"]):
                    errors.append(f"{p.name}: {grp}.{fname}={val} out of [{meta['min']}, {meta['max']}]")
            else:
                if not isinstance(val, bool):
                    errors.append(f"{p.name}: {grp}.{fname} must be bool")

    # Contrast & colorblind accessibility checks
    if "panel" in ms and "text" in ms and "cells" in ms:
        pbg = ms["panel"]["panelBg"]
        ctop = ms["cells"]["cellTop"]
        for tkey in ("title", "label"):
            cr_panel = contrast_ratio(ms["text"][tkey], pbg)
            cr_cell = contrast_ratio(ms["text"][tkey], ctop)
            if cr_panel < 4.5 or cr_cell < 4.5:
                errors.append(
                    f"{p.name}: WCAG contrast < 4.5:1 for text.{tkey} (vs panel={cr_panel:.2f}, cell={cr_cell:.2f})"
                )
        lum_diff = abs(rel_lum(ms["text"]["good"]) - rel_lum(ms["text"]["bad"]))
        if lum_diff < 0.11:
            errors.append(f"{p.name}: good/bad luminance diff too small ({lum_diff:.3f}) for colorblind clarity")
    return ms


def validate_preset(
    preset_name: str, expected_skin: str, errors: list[str]
) -> dict[str, Any] | None:
    p = DATA_ROOT / "Presets" / f"{preset_name}.json"
    if not p.is_file():
        errors.append(f"Missing Preset: {p}")
        return None
    pr = validate_json_file(p)
    if pr.get("format") != "EleriumUI-Preset" or pr.get("version") != 3:
        errors.append(f"{p.name}: expected EleriumUI-Preset v3")
    if pr.get("name") != preset_name:
        errors.append(f"{p.name}: name mismatch ({pr.get('name')})")
    if pr.get("activeSkin") != expected_skin:
        errors.append(f"{p.name}: activeSkin '{pr.get('activeSkin')}' != '{expected_skin}'")

    vh = pr.get("vanillaHud", {})
    missing_vh = REQUIRED_VANILLA_HUD_KEYS - set(vh.keys())
    if missing_vh:
        errors.append(f"{p.name}: missing vanillaHud keys {sorted(missing_vh)}")
    if vh.get("hideCrosshair") is not False:
        errors.append(f"{p.name}: hideCrosshair should be false")

    wh = pr.get("worldHud", {})
    eb = wh.get("enemyBars", {})
    if not (0 <= int(eb.get("barShape", -1)) <= 4):
        errors.append(f"{p.name}: worldHud.enemyBars.barShape must be 0..4")

    widgets = pr.get("widgets", [])
    enabled = [w for w in widgets if w.get("enabled")]
    seen_ids: set[str] = set()
    kinds_present: set[int] = set()
    found_slot_squares = False

    for w in enabled:
        wid = w.get("id", "")
        if not wid or wid in seen_ids:
            errors.append(f"{p.name}: invalid/duplicate widget id '{wid}'")
        seen_ids.add(wid)
        k = int(w.get("kind", -1))
        kinds_present.add(k)
        if k == 17 and int(w.get("itemOpts", {}).get("displayMode", -1)) == 5:
            found_slot_squares = True

    missing_kinds = REQUIRED_WIDGET_KINDS - kinds_present
    if missing_kinds:
        errors.append(f"{p.name}: missing required enabled WidgetKinds {sorted(missing_kinds)}")
    if not found_slot_squares:
        errors.append(f"{p.name}: EquipSlotWidget(17) must use displayMode=5 (SlotSquares)")

    mx = float(pr.get("safeZoneMarginX", 0.0))
    my = float(pr.get("safeZoneMarginY", 0.0))
    for rw, rh in RESOLUTIONS:
        rects: list[tuple[str, tuple[float, float, float, float]]] = []
        for w in enabled:
            r = compute_widget_rect(w, rw, rh, mx, my)
            if r[0] < 0.0 or r[1] < 0.0 or r[2] > rw or r[3] > rh:
                errors.append(f"{p.name}@{int(rw)}x{int(rh)}: out-of-bounds widget '{w['id']}': {r}")
            rects.append((w["id"], r))
        for i in range(len(rects)):
            for j in range(i + 1, len(rects)):
                if rects_overlap(rects[i][1], rects[j][1], pad=2.0):
                    errors.append(
                        f"{p.name}@{int(rw)}x{int(rh)}: overlap '{rects[i][0]}' {rects[i][1]} vs '{rects[j][0]}' {rects[j][1]}"
                    )
    return pr


def validate_icon_pack(
    pack_name: str, icon_keys: list[str], readme_text: str, errors: list[str]
) -> None:
    pdir = DATA_ROOT / "IconPacks" / pack_name
    if not pdir.is_dir():
        errors.append(f"Missing IconPack dir: {pdir}")
        return
    if pack_name not in readme_text:
        errors.append(f"IconPacks/README.txt does not list '{pack_name}'")

    for k in icon_keys:
        ip = pdir / f"{k}.png"
        if not ip.is_file():
            errors.append(f"{pack_name}: missing icon {ip.name}")
            continue
        info = inspect_png(ip, decode_pixels=True)
        if info["width"] != 128 or info["height"] != 128:
            errors.append(f"{pack_name}/{k}.png: size {info['width']}x{info['height']} != 128x128")
        if info["corner_alphas"] != (0, 0):
            errors.append(f"{pack_name}/{k}.png: non-transparent corner {info['corner_alphas']}")
        if not (0.04 <= info["opaque_ratio"] <= 0.90):
            errors.append(f"{pack_name}/{k}.png: opaque ratio {info['opaque_ratio']:.3f} invalid")
        if info["p75_lum"] < 195.0:
            errors.append(f"{pack_name}/{k}.png: too dark for multiplicative tint (p75={info['p75_lum']:.1f})")
        bbox = info["bbox"]
        if not bbox:
            errors.append(f"{pack_name}/{k}.png: empty icon")
        else:
            span_w = bbox[2] - bbox[0] + 1
            span_h = bbox[3] - bbox[1] + 1
            if max(span_w, span_h) < 110:
                errors.append(
                    f"{pack_name}/{k}.png: padding > 8 px on major axis (span={span_w}x{span_h})"
                )


def main() -> int:
    schema = parse_menu_skin_fields(MENU_SKIN_H)
    icon_keys = parse_icon_keys(ICON_RENDERER_CPP)

    bundles_dir = DATA_ROOT / "Bundles"
    if not bundles_dir.is_dir():
        print(f"ERROR: Bundles directory missing: {bundles_dir}", file=sys.stderr)
        return 1

    bundle_dirs = sorted(p for p in bundles_dir.iterdir() if p.is_dir())
    if len(bundle_dirs) < 10:
        print(f"ERROR: Found {len(bundle_dirs)} bundles (< 10 required)", file=sys.stderr)
        return 1

    readme_path = DATA_ROOT / "IconPacks" / "README.txt"
    readme_text = readme_path.read_text(encoding="utf-8") if readme_path.is_file() else ""

    errors: list[str] = []
    high_contrast_bundles: list[str] = []
    report_rows: list[str] = []

    for bdir in bundle_dirs:
        bjson = bdir / "bundle.json"
        if not bjson.is_file():
            errors.append(f"Missing bundle.json in {bdir}")
            continue
        b = validate_json_file(bjson)
        bid = b.get("id", "")
        if bid != bdir.name or not ID_RE.match(bid):
            errors.append(f"{bjson}: id '{bid}' invalid or != folder '{bdir.name}'")
        if b.get("format") != "EleriumBundle" or b.get("version") != 1:
            errors.append(f"{bid}/bundle.json: invalid format/version")
        for loc_field in ("name", "description"):
            obj = b.get(loc_field, {})
            if not isinstance(obj, dict) or not obj.get("en") or not obj.get("ru"):
                errors.append(f"{bid}/bundle.json: {loc_field} missing en/ru")

        preview_p = bdir / "preview.png"
        if preview_p.is_file():
            pinfo = inspect_png(preview_p, decode_pixels=False)
            if (pinfo["width"], pinfo["height"]) != (960, 540):
                errors.append(f"{bid}/preview.png: size {pinfo['width']}x{pinfo['height']} != 960x540")
        else:
            errors.append(f"{bid}: missing preview.png")

        for rel_tex in b.get("textures", []):
            tp = DATA_ROOT / rel_tex
            if not tp.is_file():
                errors.append(f"{bid}/bundle.json: missing listed texture '{rel_tex}'")

        hud_skin = b.get("hudSkin", "")
        hud_preset = b.get("hudPreset", "")
        menu_skin = b.get("menuSkin", "")
        icon_pack = b.get("iconPack", "")
        compass_set = b.get("compassSet", "")

        skin_obj = validate_skin(hud_skin, errors)
        ms_obj = validate_menu_skin(menu_skin, schema, errors)
        pr_obj = validate_preset(hud_preset, hud_skin, errors)
        validate_icon_pack(icon_pack, icon_keys, readme_text, errors)

        if compass_set:
            cdir = DATA_ROOT / "Icons" / "compass_sets" / compass_set
            if not cdir.is_dir():
                errors.append(f"{bid}: missing compassSet dir {cdir}")
            else:
                for ck in COMPASS_CORE_KEYS:
                    cp = cdir / f"{ck}.png"
                    if not cp.is_file():
                        errors.append(f"{bid}: missing compass icon {cp}")
                    else:
                        inspect_png(cp, decode_pixels=False)

        wcag = contrast_ratio(ms_obj["text"]["title"], ms_obj["panel"]["panelBg"]) if ms_obj else 0.0
        if ms_obj and wcag >= 10.0 and float(ms_obj["sizes"]["listRow"]) >= 1.25:
            high_contrast_bundles.append(bid)

        n_w = len([w for w in pr_obj["widgets"] if w.get("enabled")]) if pr_obj else 0
        shape = skin_obj.get("barShape") if skin_obj else -1
        report_rows.append(
            f"  - {bid:16s} | shape={shape:2d} | widgets={n_w:2d} | title_WCAG={wcag:5.2f}:1 | compass={compass_set or '*drawn'}"
        )

    if not high_contrast_bundles:
        errors.append("No high-contrast accessibility bundle found (title WCAG >= 10:1 and listRow >= 1.25)")

    print(f"Schema parsed: {len(schema)} MenuSkin fields, {len(icon_keys)} IconKey entries.")
    print(f"Checked {len(bundle_dirs)} bundles:")
    for line in report_rows:
        print(line)
    print(f"High-contrast accessible bundle(s): {', '.join(high_contrast_bundles) or 'NONE'}")

    if errors:
        print(f"\nFAILED with {len(errors)} error(s):", file=sys.stderr)
        for err in errors:
            print(f"  * {err}", file=sys.stderr)
        return 1

    print("\nALL BUNDLE CHECKS PASSED (0 errors).")
    return 0


if __name__ == "__main__":
    sys.exit(main())
