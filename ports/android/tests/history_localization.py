#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Ensure actual undo command labels are registered without English fallback."""
import re
import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"localization"))
import import_catalogs as c

sources=set()
for path in sorted(c.APP.glob("score_*.cpp")):
    text=path.read_text(encoding="utf-8")
    # Include both branches of a ternary edit/startCmd expression, but
    # never inspect arbitrary score text or callback function bodies.
    for line in text.splitlines():
        if re.search(r'\bedit\(',line) or 'startCmd(TranslatableString::untranslatable(' in line:
            prefix=line.split('[&]')[0]
            sources.update(re.findall(r'"([^"]+)"',prefix))
    if path.name=="score_editor.cpp":
        match=re.search(r'const auto label = steps == 0 \? ([^;]+);',text)
        assert match, "Reaudit computed history labels"
        sources.update(re.findall(r'"([^"]+)"',match[1]))
rows=c.read_map()
assert "Initial state" in {r["source"] for r in rows}
assert sources <= {r["source"] for r in rows if r["domain"]=="interface"}, sources-{r["source"] for r in rows}
ru=c.collect_locale(rows,"ru")
interface={r["source"]:ru[0]["interface"].get(r["id"]) for r in rows if r["domain"]=="interface"}
assert all(interface.get(s) and interface[s]!=s for s in sources)
assert len(c.history_action_map())==119
print(f"{len(sources)} score history labels registered with reviewed Russian translations")
