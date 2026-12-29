#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Prepare a release catalog from the verified full language-pack staging.

Only complete locale catalogs enter the first public package selection.
Original dictionaries and incomplete packs remain in the development
catalog, and their persisted locale enum values never change. Do not
include the output folder in the APK. A concrete remote tag is explicit
release configuration; an empty tag supports local fixture tests only.
"""
from pathlib import Path
import argparse
import hashlib
import json
import re
import shutil
import struct
import zlib

from import_catalogs import APP, REGISTRY, read_map
from stage_language_packs import GROUPS, MAGIC, fingerprint, orders

SCHEMA = 1
TAG = re.compile(r"[A-Za-z0-9][A-Za-z0-9_.-]{0,127}\Z")

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("staged",type=Path)
    p.add_argument("output",type=Path)
    p.add_argument("--version",required=True)
    p.add_argument("--remote-tag",default="",help="Existing/explicitly authorized immutable Git tag; unset for fixtures")
    p.add_argument("--header",type=Path,default=APP/"localization_generated"/"release_language_packages.inc")
    args=p.parse_args()
    assert TAG.fullmatch(args.version)
    assert not args.remote_tag or TAG.fullmatch(args.remote_tag)
    coverage=json.loads((Path(__file__).with_name("translation-coverage.json")).read_text(encoding="utf8"))
    report=json.loads((args.staged/"language-pack-report.json").read_text(encoding="utf8"))
    registry=json.loads(REGISTRY.read_text(encoding="utf8"))
    order=orders(read_map())
    identity=fingerprint(order)
    sizes=[len(order[g]) for g in GROUPS]
    args.output.mkdir(parents=True,exist_ok=True)
    records=[]
    for entry in registry:
        code=entry["code"]
        if not entry.get("asset"): continue
        counts=coverage[code]
        if any(counts[field] for field in ("original_missing","plural_missing","port_missing")):continue
        assert re.fullmatch(r"[A-Za-z0-9_@]+",code)
        filename=code+".mlp"
        path=args.staged/"localization"/filename
        raw=path.read_bytes()
        stat=report[code]
        assert len(raw)==stat["bytes"] and 42<=len(raw)<=4*1024*1024,code
        assert stat["port_translations"]==sum(sizes[:2]) and stat["missing_port"]==0,code
        assert stat["original_plain_translations"]==sizes[2] and stat["original_plural_translations"]==sizes[3],code
        assert raw[:8]==MAGIC,code
        fp,n=struct.unpack_from("<QB",raw,8)
        encoded=code.encode("ascii")
        assert fp==identity and n==len(encoded) and raw[17:17+n]==encoded,code
        count0,count1,count2,count3,payload,crc=struct.unpack_from("<IIIIII",raw,17+n)
        assert [count0,count1,count2,count3]==sizes and payload==len(raw)-(41+n),code
        assert zlib.crc32(raw[41+n:])&0xffffffff==crc,code
        digest=hashlib.sha256(raw).hexdigest()
        shutil.copyfile(path,args.output/filename)
        records.append(dict(kind="language",locale=code,id=entry["enum"],autonym=entry["name"],
                            filename=filename,bytes=len(raw),sha256=digest,version=args.version,
                            fingerprint=f"{identity:016x}"))
    expected={e["code"] for e in registry if e.get("asset") and not any(coverage[e["code"]][k] for k in ("original_missing","plural_missing","port_missing"))}
    assert {r["locale"] for r in records}==expected
    # Separate checked manifest for upload/release verification; never include a key.
    manifest=dict(schema=SCHEMA,version=args.version,remote_tag=args.remote_tag,
                  fingerprint=f"{identity:016x}",packages=records)
    (args.output/"language-packages.json").write_text(json.dumps(manifest,ensure_ascii=False,indent=2)+"\n",encoding="utf8")
    header=["// Generated from complete staged locale packs; do not edit.\n",
            f'inline constexpr char languagePackageVersion[] = "{args.version}";\n',
            f'inline constexpr char languagePackageRemoteTag[] = "{args.remote_tag}";\n',
            f'inline constexpr char languagePackageFingerprint[] = "{identity:016x}";\n',
            "inline constexpr LanguagePackage languagePackages[] = {\n"]
    for r in records:
        header.append(f'    {{ InterfaceLanguage::{r["id"]}, "{r["locale"]}", "{r["filename"]}", {r["bytes"]}ULL, "{r["sha256"]}" }},\n')
    header.append("};\n")
    args.header.parent.mkdir(parents=True,exist_ok=True)
    args.header.write_text("".join(header),encoding="utf8")
    print(f"Prepared {len(records)} complete downloadable locale packs ({sum(r['bytes'] for r in records):,} bytes); remote tag: {args.remote_tag or 'not configured'}")
if __name__=="__main__":main()
