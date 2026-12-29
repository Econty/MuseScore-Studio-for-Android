#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Compact deterministic root-alphabet folding for displayed package names.

Casefold Latin, Cyrillic and Greek; group accented letters with their base
letters and use the original spelling as secondary order. Other scripts keep
their Unicode code-point order. This is not a language-specific ICU collator,
avoids a new dependency and produces the same order on Android and Linux.
"""
from pathlib import Path
import unicodedata as u
import json
root=Path(__file__).resolve().parents[1]
out=root/'app'/'localization_generated'/'package_sort_fold.inc'
extra={'æ':'ae','œ':'oe','ø':'o','ł':'l','đ':'d','ð':'d','þ':'th','ı':'i'}
rows=[]
for start,end in [(0x0041,0x052f),(0x1e00,0x1fff)]:
 for cp in range(start,end+1):
    ch=chr(cp)
    if not u.category(ch).startswith('L'):continue
    folded=''.join(c for c in u.normalize('NFKD',ch.casefold()) if not u.category(c).startswith('M'))
    folded=''.join(extra.get(c,c) for c in folded)
    if folded!=ch and folded:
      rows.append(f'    {{0x{cp:04x},u{json.dumps(folded,ensure_ascii=False)}}},')
out.write_text('// Generated Unicode fold table; run localization/generate_package_sort_keys.py.\n'+'\n'.join(rows)+'\n',encoding='utf-8')
print(f'{len(rows)} compact fold records')
