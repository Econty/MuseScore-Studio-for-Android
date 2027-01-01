#!/usr/bin/env python3
"""Reject new hard-coded UI color literals outside the shared palette.

The remaining literals have a different job: native score/voice/music data,
export pixels, texture/stencil masks, actual white paper, or physical piano
keys. They use literal-color rendering where applicable. Do not extend the
allowlist for ordinary window chrome: add a role in ui_color_palette.h.
"""
from collections import Counter
from pathlib import Path
import re

app=Path(__file__).resolve().parents[1]/"app"
literal=re.compile(r'#[\da-fA-F]{6,8}\b|\bColor\s*\(\s*\d+\s*,|\bColor::(?:WHITE|BLACK|RED|GREEN|BLUE)\b')
# Audited literal-line count per file, rather than entire excluded UI files.
allowed={
    "engraving_configuration.h":17, # engraving voice, warnings, default paper
    "gles_image_provider.cpp":1,    # transparent image target
    "gles_painter.cpp":7,           # texture/stencil masks, not chrome
    "home_screen.cpp":2,            # actual white paper (ScopedLiteralColors)
    "native_activity.cpp":15,       # actual score/video/piano/voice/outline
    "score_editor.cpp":4,           # note colors and voice selection
    "score_page_cache.cpp":1,       # actual export page target
    "score_paper.h":1,              # default white paper
    "score_session.cpp":1,          # real page engraving boundary
    "vector_page_painter.cpp":1,    # printed PDF paper
}
observed=Counter()
for p in sorted(app.iterdir()):
    if p.suffix not in (".cpp",".h") or p.name in ("ui_color_palette.h","smoke.cpp"):
        continue
    for n,line in enumerate(p.read_text().splitlines(),1):
        if literal.search(line):
            observed[p.name]+=1
            if observed[p.name]>allowed.get(p.name,0):
                raise SystemExit(f"Unexpected literal UI color: {p.name}:{n}: {line.strip()}")
assert dict(observed)==allowed,(dict(observed),allowed)
print("UI_COLOR_AUDIT PASS:",sum(observed.values()),"documented literal lines; no extra literal color lines")
