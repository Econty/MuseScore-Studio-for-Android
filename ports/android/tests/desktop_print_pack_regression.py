#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Validate desktop print key overlays and all three previous exact pack schemas."""
import argparse,hashlib,json,re,sys,subprocess
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument("output",type=Path);args=p.parse_args()
PORT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(PORT/"localization"))
import import_catalogs as c
import stage_language_packs as s
from generate_preprint_pack_migration import KEYS as PRINT
from generate_components_pack_migration import KEYS as COMPONENTS
from generate_v68_pack_migration import KEYS as HOME
rows=c.read_map();c.validate_map(rows)
order=s.orders(rows)
def excluding(base,ids):
    result={k:list(v) for k,v in base.items()}
    result["interface"]=[id_ for id_ in result["interface"] if id_ not in ids]
    return result
touch={c.hexid(["android-port","interface",k]) for k in ("Fraction","Range of notes and rests","Tap the first and last notes or rests","Tap the last note or rest")}
preTouch=excluding(order,touch);preComponents=excluding(preTouch,COMPONENTS);preprint=excluding(preComponents,PRINT);old68=excluding(preprint,HOME)
old67=excluding(old68,{"9249715ca8bc16ba","ae68c12e1c7269bf","d76d2d8bfc413b0d","e5d601c659461e26"})
assert s.fingerprint(preTouch)==0xb290c9aed13f37ab
assert s.fingerprint(preComponents)==0x6e957022a4084a29
assert s.fingerprint(preprint)==0x5bdd484df08a529d
assert s.fingerprint(old68)==0x288f0c3734e93691
assert s.fingerprint(old67)==0xf337dc0294c5b010
for group,ids in order.items():
    generated=(c.APP/"localization_generated"/f"pack_{group}_ids.inc").read_text()
    assert re.findall(r"0x([0-9a-f]{16})ULL",generated)==ids
registry=json.loads(c.REGISTRY.read_text());coverage=json.loads((PORT/"localization"/"translation-coverage.json").read_text())
manifest=(c.APP/"localization_generated"/"release_language_packages.inc").read_text()
public={m[0]:(int(m[1]),m[2]) for m in re.findall(r'\{ InterfaceLanguage::\w+, "([^"]+)", "[^"]+", (\d+)ULL, "([0-9a-f]{64})" \}',manifest)}
assert len(public)==43
for folder in ("current","v24","precomponents","preprint","v68","v67"):(args.output/folder).mkdir(parents=True,exist_ok=True)
matched=0;checked=0
for item in registry:
    code=item["code"];data=c.collect_locale(rows,code);ports,original,plurals,_,missing=data
    for id_,source in {**PRINT,**HOME,**COMPONENTS}.items():
        expected=c.read_supplement(code)["port"][id_]["text"]
        assert c.valid_supplement(source,expected) and ports["interface"][id_]==expected
    actual=(sum(not v for v in original.values()),sum(not v for v in plurals.values()),len(missing))
    assert actual==tuple(coverage[code][k] for k in ("original_missing","plural_missing","port_missing")),(code,actual,coverage[code])
    for folder,schema in (("current",order),("v24",preTouch),("precomponents",preComponents),("preprint",preprint),("v68",old68),("v67",old67)):
        pack=s.make_pack(code,schema,data)
        if folder=="v68" and code in public:
            assert (len(pack),hashlib.sha256(pack).hexdigest())==public[code],("published v68 bytes changed",code)
            matched+=1
        (args.output/folder/(code+".mlp")).write_bytes(pack)
    checked+=1
    print(code,"PASS",flush=True)
assert checked==70 and matched==43
print("PASS 280 print/components translations, 70 x 6 exact pack schemas, 43 frozen published v68 SHA-256 matches")
