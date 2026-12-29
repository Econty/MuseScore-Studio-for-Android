#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Export machine candidates and unresolved entries for manual review.

Machine drafts are deliberately separate from production supplements. A
reviewer can add the verified text to a review JSON and import it explicitly.
"""
from pathlib import Path
import argparse,json
import import_catalogs as catalogs

def export(locale,out):
    rows=catalogs.read_map();original=catalogs.complete_original_catalog()
    ports,upstream,plural,_,missing=catalogs.collect_locale(rows,locale)
    path=catalogs.PORT/"localization"/"drafts"/f"{locale}.json"
    drafts=json.loads(path.read_text()) if path.exists() else {"original":{},"plural":{},"port":{}}
    queue=[]
    for id_,value in upstream.items():
        if not value:
            item=original[id_]
            queue.append({"scope":"original","id":id_,"source":item["source"],"context":item["context"],"comment":item["comment"],"draft":drafts["original"].get(id_,{}).get("text",""),"approved":False})
    for id_,value in plural.items():
        if not value:
            item=original[id_]
            queue.append({"scope":"plural","id":id_,"source":item["source"],"context":item["context"],"comment":item["comment"],"draft":drafts["plural"].get(id_,{}).get("forms",[]),"approved":False})
    for row in missing:
        queue.append({"scope":"port","id":row["id"],"source":row["source"],"context":row["domain"],"draft":drafts["port"].get(row["id"],{}).get("text",""),"approved":False})
    out.write_text(json.dumps({"locale":locale,"entries":queue},ensure_ascii=False,indent=2)+"\n",encoding="utf-8")
    print(locale,len(queue),"review entries;",sum(bool(x["draft"])for x in queue),"machine candidates")
def apply(file):
    from fill_translation_memory import load,save
    data=json.loads(file.read_text());locale=data["locale"];supplement=load(locale)
    original=catalogs.complete_original_catalog();rows={r["id"]:r for r in catalogs.read_map()}
    count=0
    for row in data["entries"]:
        if not row.get("approved"):continue
        scope,id_,value=row["scope"],row["id"],row["draft"]
        source=(rows[id_] if scope=="port" else original[id_])["source"]
        if scope=="plural":
            assert isinstance(value,list) and all(catalogs.valid_supplement(source,v,True)for v in value)
            record={"forms":value,"provenance":"reviewed-manual"}
        else:
            assert catalogs.valid_supplement(source,value)
            record={"text":value,"provenance":"reviewed-manual"}
        supplement[scope][id_]=record;count+=1
    save(locale,supplement);print("Approved",count)
if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--locale");p.add_argument("--output",type=Path);p.add_argument("--apply",type=Path)
    a=p.parse_args()
    if a.apply:apply(a.apply)
    else:export(a.locale,a.output)
