#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Generate complete, ordered language packs, compressed by the APK/archive.

All packs share the original 10,595 IDs and port ID order. IDs are stored once
in the executable rather than repeated for every language. Only the selected
pack is loaded into RAM. Asset contents are UTF-16LE and length-prefixed.
"""
from pathlib import Path
import argparse
import json
import re
import struct
import zlib
from import_catalogs import (APP, CATALOG, REGISTRY, RESOURCE, collect_locale,
                             complete_original_catalog, read_map, validate_map,
                             write_registry, fmt_id)

GROUPS = ("interface", "instrument", "upstream", "plural")
MAGIC = b"MSLP2\0\0\0"

def orders(rows):
    original=complete_original_catalog()
    return {
        "interface": sorted(r["id"] for r in rows if r["domain"]=="interface"),
        "instrument": sorted(r["id"] for r in rows if r["domain"]=="instrument"),
        "upstream": sorted(i for i,v in original.items() if not v["plural"]),
        "plural": sorted(i for i,v in original.items() if v["plural"])
    }

def fingerprint(order):
    h=14695981039346656037
    for group in GROUPS:
        for n in [len(order[group]),*(int(x,16) for x in order[group])]:
            for shift in range(0,64,8):
                h=((h ^ ((n>>shift)&255))*1099511628211)&0xffffffffffffffff
    return h

def write_order(order, folder):
    for group,ids in order.items():
        (folder/f"pack_{group}_ids.inc").write_text("// Generated shared message ID order.\n"+"".join(f"    {fmt_id(id_)},\n" for id_ in ids),encoding="utf-8")

def enable_all(rows):
    names=json.loads((CATALOG/"languages.json").read_text(encoding="utf-8"))
    registry=json.loads(REGISTRY.read_text(encoding="utf-8"))
    existing={r["code"] for r in registry}
    codes={p.stem.removeprefix("musescore_") for p in CATALOG.glob("musescore_*.ts")}-{ "en" }
    for code in sorted(codes-existing):
        assert re.fullmatch(r"[a-zA-Z0-9_@]+",code)
        registry.append({"code":code,"enum":"Locale_"+re.sub(r"[^A-Za-z0-9_]","_",code),
                         "name":names.get(code,code),"asset":True})
    # Protect persisted enum IDs and keep Russian compiled as an offline fallback.
    for entry in registry:
        if entry["code"]!="ru":entry["asset"]=True
    assert set(r["code"] for r in registry)==codes
    REGISTRY.write_text(json.dumps(registry,ensure_ascii=False,indent=2)+"\n",encoding="utf-8")
    folder=APP/"localization_generated"
    write_registry(folder,registry)
    write_order(orders(rows),folder)
    return registry

def make_pack(locale, order, data):
    ports,original,plurals,_,_=data
    assert len(locale.encode("ascii"))<32
    payload=bytearray()
    def text(value):
        raw=value.encode("utf-16-le")
        assert len(raw)//2<=65535
        payload.extend(struct.pack("<H",len(raw)//2));payload.extend(raw)
    for group in GROUPS:
        for id_ in order[group]:
            if group=="plural":
                forms=plurals[id_]
                assert len(forms)<=6
                payload.append(len(forms))
                for form in forms:text(form)
            else:
                value=original[id_] if group=="upstream" else ports[group].get(id_,"")
                text(value)
    code=locale.encode("ascii")
    header=MAGIC+struct.pack("<QB",fingerprint(order),len(code))+code
    header+=struct.pack("<IIIIII",*(len(order[g]) for g in GROUPS),len(payload),zlib.crc32(payload)&0xffffffff)
    return header+payload

def stage(output, write_report=False):
    rows=read_map();validate_map(rows)
    registry=json.loads(REGISTRY.read_text(encoding="utf-8"))
    order=orders(rows)
    # Prevent staging a pack with an ID order different from the executable.
    for group, ids in order.items():
        generated=(APP/"localization_generated"/f"pack_{group}_ids.inc").read_text()
        assert re.findall(r"0x([0-9a-f]{16})ULL",generated)==ids, f"Regenerate shared IDs for {group}"
    folder=output/"localization"
    folder.mkdir(parents=True,exist_ok=True)
    stats={}
    for entry in registry:
        if not entry.get("asset"):continue
        code=entry["code"]
        data=collect_locale(rows,code)
        pack=make_pack(code, order, data)
        (folder/f"{code}.mlp").write_bytes(pack)
        ports,original,plurals,counts,missing=data
        stats[code]={"bytes":len(pack),"port_translations":sum(map(len,ports.values())),
                     "original_plain_translations":sum(bool(x) for x in original.values()),
                     "original_plural_translations":sum(bool(x) for x in plurals.values()),
                     "missing_port":len(missing),"counts":dict(counts)}
    if write_report:(output/"language-pack-report.json").write_text(json.dumps(stats,ensure_ascii=False,indent=2)+"\n",encoding="utf-8")
    print(f"Staged {len(stats)} external language packs (Russian is compiled): {sum(v['bytes'] for v in stats.values()):,} raw bytes")
    return stats

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("output",type=Path)
    parser.add_argument("--enable-all",action="store_true")
    parser.add_argument("--report",action="store_true")
    args=parser.parse_args()
    if args.enable_all:enable_all(read_map())
    stage(args.output,args.report)

if __name__=="__main__":main()
