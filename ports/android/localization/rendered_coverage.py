#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Summarize opt-in native I18N_LOOKUP traces, not the whole translation table.

A trace counts actual lookup calls, not pixels. Capture separate logs for
separate visited screens. Missing contextual entries may still resolve via
the native alias table; same-as-source entries may be intentional names or
symbols. Unknown keys are intentionally not recorded as user text.
"""
import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parent

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("logs", nargs="+", type=Path)
    args = parser.parse_args()
    port = json.loads((ROOT / "message_map.json").read_text())["messages"]
    upstream = json.loads((ROOT / "upstream_message_map.json").read_text())["messages"]
    keys = {(r["domain"], r["id"]): r for r in port}
    keys.update({("plural" if r["plural"] else "original", r["id"]): r for r in upstream})
    for log in args.logs:
        seen = defaultdict(set)
        candidates = defaultdict(list)
        for line in log.read_text(errors="replace").splitlines():
            if not line.startswith("I18N_LOOKUP\t"): continue
            fields = line.split("\t")
            if len(fields) != 5: raise ValueError(f"malformed trace: {fields}")
            _, locale, group, key, outcome = fields
            seen[locale].add((group, key, outcome))
        for locale, records in sorted(seen.items()):
            for group, key, outcome in sorted(records):
                if outcome in {"missing_value", "same_as_source"}:
                    r = keys.get((group, key), {})
                    candidates[locale].append(dict(domain=group, id=key, outcome=outcome,
                        source=r.get("source"), context=r.get("context"), comment=r.get("comment")))
        print(json.dumps({"capture": log.name, "locales": {code: {
            "unique_known_keys": len({(domain,key) for domain,key,_ in records if key != "0000000000000000"}),
            "lookup_outcomes": dict(Counter(outcome for _,_,outcome in records)),
            "review_candidates": candidates[code],
            "unknown_key_lookup_seen": any(outcome=="unregistered" for _,_,outcome in records),
        } for code, records in sorted(seen.items())}}, ensure_ascii=False))
if __name__ == "__main__": main()
