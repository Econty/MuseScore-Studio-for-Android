#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Read all real language assets through the C++ parser and compare all French TS messages."""
from pathlib import Path
import sys,subprocess,tempfile
import xml.etree.ElementTree as ET
import re
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"localization"))
import import_catalogs as catalogs
import stage_language_packs as staging
port=Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix="language-validation-") as temp:
    root=Path(temp)
    # Accept pre-staged assets to avoid rebuilding packs twice in CI.
    assets=Path(sys.argv[1]) if len(sys.argv)>1 else root
    if len(sys.argv)==1:staging.stage(assets)
    exe=root/"language-test"
    subprocess.run(["g++","-std=c++20","-O2",str(port/"tests/language_pack.cpp"),"-o",str(exe)],check=True)
    got=subprocess.check_output([str(exe),str(assets/"localization"),"--dump-fr"],text=True)
    tables={section:{} for section in "TPIN"}
    for line in got.splitlines():
        section,id_,value=line.split(" ",2)
        tables[section][id_]=value
    # Independent oracle directly from original French TS XML. No use of
    # generated pack values to determine expected contents.
    expected_plain={};expected_plural={}
    def hextext(s):return s.encode("utf-16-be").hex()
    for resource in ("musescore","instruments"):
        root_ts=ET.parse(catalogs.CATALOG/f"{resource}_fr.ts").getroot()
        for ctx in root_ts.findall("context"):
            for message in ctx.findall("message"):
                translation=message.find("translation")
                if translation is None or translation.get("type") in {"obsolete","vanished"}:continue
                source=message.findtext("source","")
                if not source:continue
                identity=catalogs.original_parts(resource,ctx.findtext("name",""),source,message.findtext("comment",""),message.get("id",""))
                id_=catalogs.hexid(identity)
                if message.get("numerus")=="yes":
                    expected_plural[id_]="".join(hextext(form.text or "")+":" for form in translation.findall("numerusform"))
                else:expected_plain[id_]=hextext(translation.text or "")
    assert len(expected_plain)==10276 and len(expected_plural)==319
    assert tables["T"]==expected_plain,[(i,expected_plain.get(i),tables["T"].get(i)) for i in expected_plain if expected_plain[i]!=tables["T"].get(i)][:10]
    assert tables["P"]==expected_plural
    rows=catalogs.read_map()
    ports,_,_,counts,missing=catalogs.collect_locale(rows,"fr")
    for selected,domain in [("I","interface"),("N","instrument")]:
        expected={r["id"]:hextext(ports[domain].get(r["id"],"")) for r in rows if r["domain"]==domain}
        assert tables[selected]==expected
    print(f"French: all {len(expected_plain)+len(expected_plural)} original IDs and exact TS texts/forms match. Port overlay: {sum(map(len,ports.values()))} imported, {len(missing)} explicitly English fallback.")
