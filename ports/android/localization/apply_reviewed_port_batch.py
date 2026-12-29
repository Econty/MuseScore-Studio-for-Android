#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Import hand-reviewed, pipe-delimited port translation batches.

Header: domain|source|locale1|locale2...  Rows must use exact native keys.
A blank locale cell skips that language. This never overwrites a present
translation. Each target is validated before any supplement is written.
Use explicit duplicate columns for a reviewed regional variant.
"""
import argparse
import csv
import json
from pathlib import Path
import import_catalogs as c

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("batch",type=Path)
    args=parser.parse_args()
    with args.batch.open(encoding="utf8",newline="") as f:
        table=list(csv.reader(f,delimiter="|",quoting=csv.QUOTE_NONE))
    header=table.pop(0)
    assert header[:2]==["domain","source"] and len(header)>2
    locales=header[2:]
    assert len(locales)==len(set(locales))
    rows=c.read_map()
    keys={(r["domain"],r["source"]):r for r in rows}
    seen=set()
    data={loc:c.read_supplement(loc) for loc in locales}
    missing={loc:{r["id"] for r in c.collect_locale(rows,loc)[4]} for loc in locales}
    counts={loc:0 for loc in locales}
    for line in table:
        assert len(line)==len(header),line
        domain,source,*translations=line
        source=source.replace("§","|")
        key=(domain,source)
        assert key not in seen,key
        seen.add(key)
        # Shared batches may include labels absent from this pinned revision.
        if key not in keys:
            print("Unknown key",repr(key))
            continue
        row=keys[key]
        for loc,translation in zip(locales,translations):
            if not translation or row["id"] not in missing[loc]:continue
            value=translation.replace("§","|")
            assert c.valid_supplement(source,value),(loc,source,value)
            # Preserve whitespace at concatenation boundaries.
            assert len(source)-len(source.lstrip())==len(value)-len(value.lstrip()),(loc,source,value)
            assert len(source)-len(source.rstrip())==len(value)-len(value.rstrip()),(loc,source,value)
            data[loc]["port"][row["id"]]={"text":value,"provenance":"reviewed-manual"}
            counts[loc]+=1
    for loc in locales:
        path=c.SUPPLEMENTS/f"{loc}.json"
        temporary=path.with_suffix(".tmp")
        temporary.write_text(json.dumps(data[loc],ensure_ascii=False,separators=(",",":"))+"\n",encoding="utf8")
        temporary.replace(path)
    print(counts)
if __name__=="__main__":main()
