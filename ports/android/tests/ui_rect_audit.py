#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Guard the native UI against bypassing central rounded surfaces.

The allowlist records explicitly reviewed rectangular primitives (not widget
backgrounds). A new direct call, deleted call, or changed expression requires
reviewing the manifest rather than silently introducing another square control.
"""
from collections import Counter
from pathlib import Path
import json
import re

app = Path(__file__).resolve().parents[1] / "app"
manifest_path = Path(__file__).with_name("ui_rect_audit.json")
pattern = re.compile(r"\b\w+\.(?:fillRect|drawRect|drawRects|drawRoundedRect)\s*\(.*?\);", re.S)

def inventory():
    result = Counter()
    for path in sorted(app.rglob("*")):
        if path.suffix not in {".cpp", ".h"} or path.name == "smoke.cpp":
            continue
        for m in pattern.finditer(path.read_text()):
            expression = " ".join(m.group().split())
            result[(str(path.relative_to(app)), expression)] += 1
    return result

reviewed = json.loads(manifest_path.read_text())
allowed = Counter()
for entry in reviewed:
    assert entry["reason"] in {"fixed-surface", "modal-scrim", "separator", "score-geometry",
                               "timeline-data", "meter-scale", "icon-glyph", "paper-thumbnail",
                               "text-selection", "theme-primitive", "dock-indicator", "table-grid"}
    allowed[(entry["file"], entry["expression"])] = entry["count"]

actual = inventory()
assert actual == allowed, ("Direct rectangle draws need UI review",
                           list((actual - allowed).items()), list((allowed - actual).items()))
categories = Counter()
for entry in reviewed:
    categories[entry["reason"]] += entry["count"]
print(f"{sum(actual.values())} deliberately rectangular draws audited in {len(set(k[0] for k in actual))} source files")
print(", ".join(f"{key}: {value}" for key, value in sorted(categories.items())))
