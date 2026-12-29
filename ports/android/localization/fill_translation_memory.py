#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Fill gaps from existing official catalogs without modifying those catalogs.

Regional and context fallback records retain provenance. Ambiguous matches
are not silently guessed; unresolved keys are exported for translation.
"""
from collections import defaultdict,Counter
import json,re
from pathlib import Path
import import_catalogs as catalogs

REGIONAL = {
    "ar":["ar_EG","ar_SD","ar_DZ"], "ar_DZ":["ar","ar_EG","ar_SD"],
    "ar_EG":["ar","ar_SD","ar_DZ"], "ar_SD":["ar","ar_EG","ar_DZ"],
    "ca":["ca@valencia"], "ca@valencia":["ca"], "pt":["pt_BR"], "pt_BR":["pt"],
    "sv":["sv_SE"], "sv_SE":["sv"], "zh_HK":["zh_TW"], "zh_TW":["zh_HK"],
    "en_US":["en_GB"], "en_GB":["en_US"],
}
# Only things that are intentionally the same in musical notation / software
# (not English labels that merely look like terms).
INVARIANTS={"MuseScore","MuseScore Studio","MuseSounds","MS Basic","OpenAL","MIDI","MEI","MusicXML","OpenGL ES",
            "GitHub","SATB","CC","WAV","MP3","FLAC","OGG","PDF","SVG","PNG","JPG","XML",
            "a tempo","arco","col legno","pizz.","sul pont.","sul tasto","D.C. al Fine","D.C. al Coda","D.S. al Fine",
            "tempo primo","rit.","rall.","accel.","allarg.","morendo","calando","smorz.","sost."}
def invariant(text):
    t=text.strip()
    if t in INVARIANTS:return True
    clean=re.sub(r"%[1-9]\d*|%n","",t)
    if not any(c.isalpha() for c in clean):return True
    # Note/chord literals and numerical format strings, not actual words.
    return bool(re.fullmatch(r"[A-G](?:[#b♭♯])?(?:[0-9]|m|maj|min|dim|aug|sus[24])*",clean))

def norm(text):
    s=re.sub(r"(?<!&)&(?!&)","",text)
    return re.sub(r"\s+"," ",s).strip().strip(":;…").removesuffix("...").strip().casefold()

def load(locale):
    data=catalogs.read_supplement(locale)
    data.setdefault("schema",1);data.setdefault("locale",locale)
    return data
def save(locale,data):
    p=catalogs.SUPPLEMENTS/f"{locale}.json"
    p.parent.mkdir(exist_ok=True)
    if not any(data[x] for x in ("original","plural","port")):return
    p.write_text(json.dumps(data,ensure_ascii=False,separators=(",",":"))+"\n",encoding="utf-8")

def consensus(candidates):
    candidates=[x for x in candidates if x[0]]
    values={x[0] for x in candidates}
    return next(iter(values)) if len(values)==1 else None

def preferred_contexts(rows):
    # Context evidence comes from actual source files, not from a translation's
    # spelling alone. When a port caption appears in unrelated UI regions, do
    # not guess which original context it intended.
    patterns={
        "inspector_panel.cpp":("inspector",),
        "score_properties.cpp":("inspector","engraving"),
        "editor_controls.cpp":("action","notation"),
        "editor_menus.h":("action","appshell"),
        "editor_shortcuts.h":("action",),
        "mixer_panel.h":("playback","mixer"),
        "home_screen.cpp":("project","appshell"),
        "window_controls.cpp":("appshell","preferences"),
        "layout_dialog.cpp":("notation","inspector","engraving"),
        "layout_styles.inc":("notation","engraving"),
        "catalog_picker.cpp":("project/newscore","notation"),
    }
    found=defaultdict(set)
    for filename,prefixes in patterns.items():
        source=catalogs.APP/filename
        if not source.is_file():continue
        for literal in re.findall(r'\bu"((?:\\.|[^"\\\n])*)"',source.read_text(encoding="utf-8")):
            try:label=json.loads('"'+literal+'"')
            except ValueError:continue
            found[label].update(prefixes)
    return found

CONTEXTS=None

def fill_locale(rows,canonical,locale):
    global CONTEXTS
    if CONTEXTS is None:CONTEXTS=preferred_contexts(rows)
    data=load(locale)
    # Rebuild memory-generated supplements, without dropping manually reviewed
    # or machine-draft entries from a previous pass.
    for section in ("original","plural","port"):
        data[section]={k:v for k,v in data[section].items() if not v.get("provenance","").startswith("memory-")}
    # Save cleaned state before rereading; otherwise collect_locale would see
    # obsolete generated entries and fail to recompute them.
    path=catalogs.SUPPLEMENTS/f"{locale}.json"
    if path.exists():path.write_text(json.dumps(data,ensure_ascii=False,separators=(",",":"))+"\n",encoding="utf-8")
    official={k:v for res in catalogs.RESOURCE.values() for k,v in catalogs.read_ts(res,locale).items()}
    variants=[{k:v for res in catalogs.RESOURCE.values() for k,v in catalogs.read_ts(res,l).items()} for l in REGIONAL.get(locale,[])]
    exact=defaultdict(list);normalized=defaultdict(list);plural=defaultdict(list)
    for id_,msg in official.items():
        if msg["translation"]:
            exact[msg["source"]].append((msg["translation"],id_))
            normalized[norm(msg["source"])].append((msg["source"],msg["translation"],id_))
        if msg["forms"]:plural[msg["source"]].append(tuple(msg["forms"]))
    for id_,msg in canonical.items():
        src=msg["source"]; current=official.get(id_,{})
        if msg["plural"]:
            if current.get("forms") or id_ in data["plural"]:continue
            options={tuple(x[id_]["forms"]) for x in variants if id_ in x and x[id_]["forms"]}
            source_options=set(plural.get(src,[]))
            forms=next(iter(source_options)) if len(source_options)==1 else next(iter(options)) if len(options)==1 else None
            # Only copy forms if source catalog shape agrees (even unfinished
            # TS contains the expected form slots). Do not synthesize grammar.
            target_count=0
            # count is loaded below in the source locale's TS metadata
            target_count=current.get("form_count",0)
            if forms and (not target_count or len(forms)==target_count) and all(catalogs.valid_supplement(src,x,True) for x in forms):
                data["plural"][id_]={"forms":list(forms),"provenance":"memory-plural"}
            continue
        if current.get("translation") or id_ in data["original"]:continue
        value=None; provenance=""
        if locale.startswith("en_") or invariant(src):
            value=src;provenance="memory-invariant"
        if not value:
            value=consensus(exact.get(src,[]));provenance="memory-exact"
        if not value:
            value=consensus([(x[id_]["translation"],id_) for x in variants if id_ in x]);provenance="memory-regional"
        if not value and norm(src) and len(norm(src))>2:
            value=consensus([(catalogs.adapt(src,s,t),id_) for s,t,id_ in normalized.get(norm(src),[])])
            provenance="memory-normalized"
        if value and catalogs.valid_supplement(src,value):
            data["original"][id_]={"text":value,"provenance":provenance}
    save(locale,data)
    _,_,_,_,missing=catalogs.collect_locale(rows,locale)
    for row in missing:
        key=row["source"];id_=row["id"]
        if id_ in data["port"]:continue
        if locale.startswith("en_") or invariant(key):
            value=key;provenance="memory-invariant"
        else:
            value=consensus(exact.get(key,[]));provenance="memory-exact"
            if not value and norm(key) and len(norm(key))>2:
                value=consensus([(catalogs.adapt(key,s,t),i) for s,t,i in normalized.get(norm(key),[])])
                provenance="memory-normalized"
        if not value and row["references"]:
            prefixes=CONTEXTS.get(key,set())
            choices=[]
            for ref in row["references"]:
                original=official.get(ref["id"],{})
                if not original.get("translation"):continue
                context=ref["context"].casefold()
                context_matches=[p for p in prefixes if context==p or context.startswith(p+"/")]
                if context_matches:
                    choices.append((catalogs.adapt(key,ref["source"],original["translation"]),ref["id"]))
            value=consensus(choices);provenance="memory-context-verified"
        if value and catalogs.valid_supplement(key,value):
            data["port"][id_]={"text":value,"provenance":provenance}
    save(locale,data)
    ports,o,pl,counts,missing=catalogs.collect_locale(rows,locale)
    return {"original_missing":sum(not v for v in o.values()),"plural_missing":sum(not v for v in pl.values()),
            "port_missing":len(missing),"memory_additions":sum(v["provenance"].startswith("memory-") for s in ("original","plural","port") for v in data[s].values())}

def main():
    rows=catalogs.read_map();canonical=catalogs.complete_original_catalog()
    results={}
    for path in sorted(catalogs.CATALOG.glob("musescore_*.ts")):
        locale=path.stem.removeprefix("musescore_")
        if locale=="en":continue
        results[locale]=fill_locale(rows,canonical,locale)
        print(locale,results[locale],flush=True)
    report=catalogs.PORT/"localization"/"translation-coverage.json"
    report.write_text(json.dumps(results,ensure_ascii=False,indent=2)+"\n",encoding="utf-8")
    print("TOTAL",{k:sum(x[k] for x in results.values()) for k in next(iter(results.values()))},flush=True)

if __name__=="__main__":main()
