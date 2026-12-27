"""Build the release archives of Elerium UI straight from the repository.

    python tools/package.py              # dist/EleriumUI-<version>.zip and dist/EleriumUI-<version>-source.zip
    python tools/package.py --no-source  # the mod archive only
    python tools/package.py --skip-checks

The mod archive is made from what the repository holds, never from a deployed MO2 folder, so the
author's own EleriumUI.ini, presets saved in game, the icon cache and other runtime files stay out:

    SKSE/Plugins/EleriumUI.dll          build/Release (run build.bat first)
    SKSE/Plugins/EleriumUI.ini          config/EleriumUI.ini (the defaults)
    SKSE/Plugins/EleriumUI/...          data/SKSE/Plugins/EleriumUI
    EleriumUI - README.txt, LICENSE.txt, THIRD_PARTY.md

The source archive (GPL-3: the source must be offered with the DLL) holds the code, the build
files, the tools and the docs, without build output.
"""
import argparse
import datetime
import fnmatch
import os
import re
import subprocess
import sys
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DATA = os.path.join(ROOT, 'data', 'SKSE', 'Plugins', 'EleriumUI')
DLL = os.path.join(ROOT, 'build', 'Release', 'EleriumUI.dll')
INI = os.path.join(ROOT, 'config', 'EleriumUI.ini')
DIST = os.path.join(ROOT, 'dist')

# written by the plugin while playing: never shipped, even if one slipped into data/
RUNTIME = [
    'ItemIcons', 'inventory_order.json', 'doll_layout.json', 'craft_favorites.json',
    'survival_needs.json', 'AutoProfiles.json', 'EleriumUI_UI.ini', '*_backup.json',
    '*.log', '*.rar', '*.zip', '*.7z', '*.bak', '*.tmp', 'Thumbs.db', 'desktop.ini', '__pycache__', '*.pyc',
]

SOURCE_DIRS = ['src', 'include', 'extern', 'cmake', 'config', 'tools', 'docs']
SOURCE_FILES = ['CMakeLists.txt', 'CMakePresets.json', 'build.bat', 'LICENSE', 'README.md']
SOURCE_SKIP = ['__pycache__', '*.pyc', 'AUDIT_*', 'build', 'build_*', 'dist', '.vs', '*.user']

README = """Elerium UI {version}
=================

A native HUD, a visual layout studio and old-school windows (inventory, magic, crafting,
trading) for Skyrim Special Edition / Anniversary Edition.

Requirements
  - Skyrim SE 1.5.97 or AE 1.6.x (not VR)
  - SKSE64 for your game version
  - Address Library for SKSE Plugins

Install
  Install the archive with Mod Organizer 2 / Vortex, or copy the SKSE folder into Skyrim's Data.

Keys (EleriumUI.ini, [Hotkeys])
  F8        Elerium Studio (move, resize and style the HUD)
  Shift+F8  HUD on / off
  F7        the Elerium inventory

Your files (presets, skins, layouts, a copy of the settings) are apart from the mod, so an update
or its removal does not touch them:
  Documents/My Games/<Skyrim>/EleriumUI/<the game's folder>/
  In the game: Settings > Advanced > Your files. "Everything in one file" there saves the HUD, the
  skins and the inventory layout as one .elerium file, to move or to share.
In the mod's folder only SKSE/Plugins/EleriumUI.ini and ItemIcons/ (the 3D icon cache) are written.

License: GPL-3.0 (LICENSE.txt). Third-party code and credits: THIRD_PARTY.md.
The source code is published next to this archive (EleriumUI-{version}-source.zip).

Built {date}.
"""


def skipped(name, patterns):
    return any(fnmatch.fnmatch(name, p) for p in patterns)


def walk(base, patterns):
    for dirpath, dirnames, filenames in os.walk(base):
        dirnames[:] = sorted(d for d in dirnames if not skipped(d, patterns))
        for f in sorted(filenames):
            if not skipped(f, patterns):
                yield os.path.join(dirpath, f)


def version():
    text = open(os.path.join(ROOT, 'CMakeLists.txt'), encoding='utf-8').read()
    m = re.search(r'project\([^)]*VERSION\s+([0-9.]+)', text)
    if not m:
        sys.exit('no VERSION in CMakeLists.txt')
    return m.group(1)


def check_ini():
    """Every key the plugin writes must be in config/EleriumUI.ini (it is the shipped default)."""
    code = open(os.path.join(ROOT, 'src', 'Core', 'Config.cpp'), encoding='utf-8').read()
    start = code.find('std::ostringstream ss;')
    if start < 0:
        sys.exit('check_ini: the writer of the settings was not found in Config.cpp')
    body = code[start:]
    written = set(re.findall(r'"([a-z_0-9]+) = ', body))
    written |= {f'outfit_{i}' for i in range(1, 6)} | {f'weapon_{i}' for i in range(1, 11)}
    written -= {'outfit_', 'weapon_', 'quick_', 'personal'}  # personal marks a player's own file: a fresh one has none
    ini = set(re.findall(r'^([a-z_0-9]+)\s*=', open(INI, encoding='utf-8').read(), re.M))
    missing = sorted(written - ini)
    if missing:
        sys.exit('config/EleriumUI.ini lacks keys the plugin writes: ' + ', '.join(missing))


def check_dll():
    if not os.path.isfile(DLL):
        sys.exit('build/Release/EleriumUI.dll is missing: run build.bat first')
    built = os.path.getmtime(DLL)
    newer = [p for d in ('src', 'include') for p in walk(os.path.join(ROOT, d), SOURCE_SKIP) if os.path.getmtime(p) > built]
    if newer:
        sys.exit('the DLL is older than ' + os.path.relpath(newer[0], ROOT) + f' (and {len(newer) - 1} more): run build.bat first')


def add(z, path, arc):
    z.write(path, arc.replace(os.sep, '/'))


def make_mod(ver, out):
    n = 0
    with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        add(z, DLL, 'SKSE/Plugins/EleriumUI.dll')
        add(z, INI, 'SKSE/Plugins/EleriumUI.ini')
        for p in walk(DATA, RUNTIME):
            add(z, p, 'SKSE/Plugins/EleriumUI/' + os.path.relpath(p, DATA))
            n += 1
        add(z, os.path.join(ROOT, 'LICENSE'), 'EleriumUI - LICENSE.txt')
        add(z, os.path.join(ROOT, 'docs', 'THIRD_PARTY.md'), 'EleriumUI - THIRD_PARTY.md')
        z.writestr('EleriumUI - README.txt', README.format(version=ver, date=datetime.date.today().isoformat()).replace('\n', '\r\n'))
    return n


def make_source(ver, out):
    n = 0
    top = f'EleriumUI-{ver}-source/'
    with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for f in SOURCE_FILES:
            p = os.path.join(ROOT, f)
            if os.path.isfile(p):
                add(z, p, top + f)
                n += 1
        for d in SOURCE_DIRS:
            for p in walk(os.path.join(ROOT, d), SOURCE_SKIP):
                add(z, p, top + os.path.relpath(p, ROOT))
                n += 1
        z.writestr(top + 'DATA.txt', 'The mod data (presets, skins, icons, bundles) is data/ in the repository and\r\n'
                                     'SKSE/Plugins/EleriumUI/ in the mod archive; it is not repeated here.\r\n')
    return n


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--no-source', action='store_true', help='skip the source archive')
    ap.add_argument('--skip-checks', action='store_true', help='skip the bundle check and the DLL age check')
    a = ap.parse_args()

    ver = version()
    check_ini()
    if not a.skip_checks:
        check_dll()
        r = subprocess.run([sys.executable, '-I', os.path.join(ROOT, 'tools', 'check_bundles.py')], cwd=ROOT, capture_output=True, text=True)
        if r.returncode != 0:
            print(r.stdout[-2000:], r.stderr[-2000:])
            sys.exit('tools/check_bundles.py failed')

    os.makedirs(DIST, exist_ok=True)
    mod = os.path.join(DIST, f'EleriumUI-{ver}.zip')
    n = make_mod(ver, mod)
    print(f'{os.path.relpath(mod, ROOT)}: DLL, ini, {n} data files, {os.path.getsize(mod) / 1048576:.1f} MB')
    if not a.no_source:
        src = os.path.join(DIST, f'EleriumUI-{ver}-source.zip')
        n = make_source(ver, src)
        print(f'{os.path.relpath(src, ROOT)}: {n} files, {os.path.getsize(src) / 1048576:.1f} MB')


if __name__ == '__main__':
    main()
