"""Checks the translations in data/SKSE/Plugins/EleriumUI/Lang/<code>.json against template.json:
missing and stale strings, placeholders (%d %s %.1f %zu %% {} {:.0f} ...), ImGui ids (text##id / ###id),
leading / trailing spaces, line breaks, a BOM, upper case in the file name.
Run: python tools/check_lang.py [code ...]      exit code 1 if anything is wrong."""
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LANG = os.path.join(ROOT, 'data', 'SKSE', 'Plugins', 'EleriumUI', 'Lang')
PH = re.compile(r'%%|%[-+#0]*\d*(?:\.\d+)?(?:ll|l|z|h)?[diuxXfFeEgGsScp]|\{[^{}]*\}')


def placeholders(s):
    i = s.find('##')  # an ImGui id is not text
    return PH.findall(s if i < 0 else s[:i])


def imgui_id(s):
    i = s.find('##')
    return s[i:] if i >= 0 else ''


def edges(s):
    return (len(s) - len(s.lstrip(' ')), len(s) - len(s.rstrip(' ')))


def main():
    template = json.load(open(os.path.join(LANG, 'template.json'), encoding='utf-8'))['strings']
    only = set(sys.argv[1:])
    bad = 0
    for f in sorted(os.listdir(LANG)):
        if not f.endswith('.json') or f.startswith('template'):
            continue
        code = f[:-5]
        if only and code not in only:
            continue
        raw = open(os.path.join(LANG, f), 'rb').read()
        problems = []
        if code != code.lower():
            problems.append('file name not in lower case')
        if raw.startswith(b'\xef\xbb\xbf'):
            problems.append('BOM')
        try:
            j = json.loads(raw.decode('utf-8-sig'))
        except Exception as e:
            print(f'{f}: not JSON: {e}')
            bad += 1
            continue
        if j.get('language') != code:
            problems.append(f'"language" is {j.get("language")!r}, the file is {code!r}')
        strings = j.get('strings', {})
        missing = [k for k in template if not strings.get(k)]
        stale = [k for k in strings if k not in template]
        for k, v in strings.items():
            if k not in template or not v:
                continue
            if sorted(placeholders(k)) != sorted(placeholders(v)):
                problems.append(f'placeholders {placeholders(k)} -> {placeholders(v)}: {k!r}')
            if imgui_id(k) != imgui_id(v):
                problems.append(f'the ##id differs ({imgui_id(k)!r} -> {imgui_id(v)!r}): {k!r}')
            if edges(k) != edges(v):
                problems.append(f'leading / trailing spaces differ: {k!r}')
            if k.count('\n') != v.count('\n'):
                problems.append(f'line breaks {k.count(chr(10))} -> {v.count(chr(10))}: {k!r}')
        print(f'{f}: {len(strings) - len(stale)}/{len(template)} translated, {len(missing)} missing, {len(stale)} stale, {len(problems)} problem(s)')
        for p in problems[:40]:
            print('   ', p)
        if '-v' in os.environ.get('CHECK_LANG', '') and missing:
            for k in missing:
                print('    missing:', repr(k))
        bad += bool(missing or stale or problems)
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
