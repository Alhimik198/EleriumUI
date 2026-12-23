"""Collects every Tr("English", "Russian") and TrP("English", "Russian") pair of the plugin's sources into
data/SKSE/Plugins/EleriumUI/Lang/template.json - the starting point of a translation:
copy it to Lang/<code>.json, set "language" and "name", fill "strings" (the Russian of each
string is in "reference_ru"). Keep %d / %s / {} and line breaks in place.
Run: python tools/export_strings.py"""
import json
import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BS = chr(92)  # a backslash, spelt out so no tool in between can eat it
LIT = '"(?:[^"' + BS + BS + ']|' + BS + BS + '.)*"'   # a C++ string literal: "..." with \" escapes
SEQ = '((?:' + LIT + r'\s*)+)'                          # adjacent literals ("a" "b") are one string
PAT = re.compile(r'\bTrP?\(\s*' + SEQ + r',\s*' + SEQ + r'\)', re.S)
# TrN(n, one, many, ru one, ru 2-4, ru 5+): "one", "many" and "many:few" (2-4 in Slavic languages)
PATN = re.compile(r'\bTrN\(\s*[^,"]+,\s*' + SEQ + r',\s*' + SEQ + r',\s*' + SEQ + r',\s*' + SEQ + r',\s*' + SEQ + r'\)', re.S)


def unquote(seq):
    out = ''
    for lit in re.findall(LIT, seq):
        out += bytes(lit[1:-1], 'utf-8').decode('unicode_escape').encode('latin-1').decode('utf-8')
    return out


def main():
    pairs = {}
    for base in ('src', 'include'):
        for dirpath, _, files in os.walk(os.path.join(ROOT, base)):
            for f in files:
                if not f.endswith(('.cpp', '.h')):
                    continue
                text = open(os.path.join(dirpath, f), encoding='utf-8').read()
                for en, ru in PAT.findall(text):
                    try:
                        e, r = unquote(en), unquote(ru)
                    except Exception:
                        continue
                    pairs.setdefault(e, r)
                for one, many, r1, rfew, rmany in PATN.findall(text):
                    pairs.setdefault(unquote(one), unquote(r1))
                    pairs.setdefault(unquote(many), unquote(rmany))
                    pairs.setdefault(unquote(many) + ':few', unquote(rfew))
    out = {
        "language": "xx",
        "name": "Language name",
        "_help": "Copy to Lang/<code>.json. Translate the values of \"strings\" (empty = stays English). "
                 "Keep %d %s %.0f {} and line breaks.",
        "strings": {k: "" for k in sorted(pairs)},
        "reference_ru": {k: pairs[k] for k in sorted(pairs)},
    }
    dst = os.path.join(ROOT, 'data', 'SKSE', 'Plugins', 'EleriumUI', 'Lang', 'template.json')
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    with open(dst, 'w', encoding='utf-8') as fh:
        json.dump(out, fh, ensure_ascii=False, indent=2)
    print(f'{len(pairs)} strings -> {dst}')


if __name__ == '__main__':
    main()
