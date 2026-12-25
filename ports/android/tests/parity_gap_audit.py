#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Track the exact original 53/122 gap candidates; do not equate a binding with tested parity."""
import json
from pathlib import Path
import re
import sys

port = Path(__file__).resolve().parents[1]
target = json.loads((port / "PARITY_TARGETS.json").read_text(encoding="utf-8"))
props = (port / "app/score_properties.cpp").read_text(encoding="utf-8")
binding_table = props.split("constexpr Binding bindings[]", 1)[1].split("static_assert", 1)[0]
direct_pids = set(re.findall(r"\{\s*Pid::(\w+)\s*,", binding_table))
style_src = (port / "app/layout_styles.inc").read_text(encoding="utf-8")
direct_styles = set(re.findall(r"^LAYOUT_STYLE\(\w+,\s*(\w+)\s*,", style_src, re.M))

routes = target.get("inspector_alternative_routes", {})
present_routes = {name: item for name, item in routes.items()
                  if item["evidence"] in (port / item["evidence_file"]).read_text(encoding="utf-8")}

def audit(group, names, bindings, alternatives=None):
    alternatives = alternatives or {}
    direct = sorted(set(names) & bindings)
    routed = sorted(set(names) & alternatives.keys() - set(direct))
    pending = sorted(set(names) - bindings - set(routed))
    print(f"## {group}: {len(direct)}/{len(names)} direct bindings")
    print()
    print("Direct binding present (not a claim of full parity):")
    print(", ".join(f"`{name}`" for name in direct) or "—")
    print()
    if routed:
        print("Alternative command or non-editable metadata recorded — behavior must be validated independently:")
        print()
        for name in routed:
            item = alternatives[name]
            print(f"- `{name}` — {item['kind']}: {item['note']}.")
        print()
    print("No direct binding or recorded alternative route:")
    print(", ".join(f"`{name}`" for name in pending) or "—")
    print()
    return len(direct), len(routed), len(pending)

print("# Requested specialized-property parity · Статическая сверка 53/122")
print()
print(f"Reference: {target['reference']}; target baseline: `{target['baseline_commit']}`.")
print("The exact target IDs are preserved in [PARITY_TARGETS.json](PARITY_TARGETS.json).")
print("This is a direct registry-name comparison. It does not prove that every setting is visible, interactive, correct, or visually identical. A single ID can require multiple element-specific controls.")
print()
i = audit("Inspector", target["inspector"], direct_pids, present_routes)
s = audit("Style", target["style"], direct_styles)
print(f"Total: {i[0]+s[0]}/{len(target['inspector'])+len(target['style'])} direct bindings; {i[1]+s[1]} recorded alternatives or metadata; {i[2]+s[2]} unaccounted for.")
print()
print("For behavior and actual visual validation, consult [the gap register](PARITY_GAPS.ru.md) and [interface comparison](INTERFACE_PARITY.ru.md).")
if "--require-direct" in sys.argv and i[1]+s[1]+i[2]+s[2]:
    sys.exit(1)
if "--require-accounted" in sys.argv and i[2]+s[2]:
    sys.exit(1)
