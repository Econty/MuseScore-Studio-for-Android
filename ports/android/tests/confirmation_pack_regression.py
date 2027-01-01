#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Private stage/verify: existing release bytes must stay unchanged, new schema adds three keys."""
import argparse,json,re,sys,hashlib
from pathlib import Path
p=argparse.ArgumentParser()
p.add_argument("output",type=Path)
args=p.parse_args()
PORT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(PORT/"localization"))
import import_catalogs as c
import stage_language_packs as s
from generate_v68_pack_migration import KEYS
from generate_preprint_pack_migration import KEYS as PRINT_KEYS
from generate_components_pack_migration import KEYS as COMPONENTS_KEYS
rows=c.read_map();c.validate_map(rows)
registry=json.loads(c.REGISTRY.read_text(encoding="utf8"))
order=s.orders(rows)
old68={k:list(v) for k,v in order.items()}
old68["interface"]=[id_ for id_ in order["interface"] if id_ not in KEYS and id_ not in PRINT_KEYS and id_ not in COMPONENTS_KEYS]
old67={k:list(v) for k,v in old68.items()}
old67["interface"]=[id_ for id_ in old68["interface"] if id_ not in {"9249715ca8bc16ba","ae68c12e1c7269bf","d76d2d8bfc413b0d","e5d601c659461e26"}]
assert s.fingerprint(old68)==0x288f0c3734e93691
assert s.fingerprint(old67)==0xf337dc0294c5b010
for k,v in order.items():
    generated=(c.APP/"localization_generated"/f"pack_{k}_ids.inc").read_text()
    assert re.findall(r"0x([0-9a-f]{16})ULL",generated)==v
manifest=(c.APP/"localization_generated"/"release_language_packages.inc").read_text()
public={m[0]:(int(m[1]),m[2]) for m in re.findall(r'\{ InterfaceLanguage::\w+, "([^"]+)", "[^"]+", (\d+)ULL, "([0-9a-f]{64})" \}',manifest)}
assert len(public)==43
coverage=json.loads((PORT/"localization"/"translation-coverage.json").read_text())
stats={};complete=set();matching=0
for d in ["localization","v68","v67"]:(args.output/d).mkdir(parents=True,exist_ok=True)
for entry in registry:
    code=entry["code"];data=c.collect_locale(rows,code)
    ports,original,plurals,counts,missing=data
    for id_,source in {**KEYS,**PRINT_KEYS,**COMPONENTS_KEYS}.items():
        assert ports["interface"][id_]==c.read_supplement(code)["port"][id_]["text"]
    expected=coverage[code]
    actual=(sum(not v for v in original.values()),sum(not v for v in plurals.values()),len(missing))
    assert actual==tuple(expected[k] for k in ["original_missing","plural_missing","port_missing"]), (code,actual,expected)
    if not any(actual):complete.add(code)
    pack=s.make_pack(code,order,data);previous=s.make_pack(code,old68,data);previous67=s.make_pack(code,old67,data)
    if code in public:
        assert (len(previous),hashlib.sha256(previous).hexdigest())==public[code], ("v68 published bytes changed",code)
        matching+=1
    for group,raw in [("localization",pack),("v68",previous),("v67",previous67)]:
        (args.output/group/(code+".mlp")).write_bytes(raw)
    stats[code]={"bytes":len(pack),"port_translations":sum(map(len,ports.values())),"original_plain_translations":sum(bool(x) for x in original.values()),"original_plural_translations":sum(bool(x) for x in plurals.values()),"missing_port":len(missing),"counts":dict(counts)}
    print(code,"PASS",flush=True)
assert len(stats)==70 and complete==set(public) and matching==43
(args.output/"language-pack-report.json").write_text(json.dumps(stats,ensure_ascii=False,indent=2)+"\n")
print("PASS 490 translated fields, 70 staged packs, 43 complete and byte-identical original v68 public packs")
print("Current fingerprint",f"{s.fingerprint(order):016x}","prior v68",f"{s.fingerprint(old68):016x}","prior v67",f"{s.fingerprint(old67):016x}")
