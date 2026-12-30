#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Map native UI keys to MuseScore TS identities and generate ID-indexed packs.

Use English TS files as the canonical list of upstream messages, with Russian
translations as additional evidence. No fuzzy guesses are silently imported.
Ambiguous references stay explicit; target translations are imported only when
all available referenced translations agree (or a reviewed mapping is supplied).
"""
from __future__ import annotations
import argparse
from collections import Counter, defaultdict
from functools import lru_cache
from pathlib import Path
import json
import re
import unicodedata
import xml.etree.ElementTree as ET

PORT = Path(__file__).resolve().parents[1]
APP = PORT / "app"
ROOT = PORT.parents[1]
CATALOG = ROOT / "share" / "locale"
MAP = PORT / "localization" / "message_map.json"
REGISTRY = PORT / "localization" / "enabled_locales.json"
UPSTREAM_MAP = PORT / "localization" / "upstream_message_map.json"
RESOURCE = {"interface": "musescore", "instrument": "instruments"}
OLD = {"interface": "interface_ru.inc", "instrument": "instrument_names_ru.inc"}
PLACEHOLDER = re.compile(r"%[1-9][0-9]*|%n")
PAIR = re.compile(r'\{\s*u"((?:\\.|[^"\\])*)",\s*u"((?:\\.|[^"\\])*)"\s*\}')

def canonical_id(parts):
    # FNV-1a over UTF-16 code units, with NUL separators. Stable across builds,
    # platforms and languages; collisions are fatal in the manifest generator.
    h = 14695981039346656037
    for part in parts:
        for i in range(0, len(raw := (part + "\0").encode("utf-16-le")), 2):
            h = ((h ^ (raw[i] | raw[i+1] << 8)) * 1099511628211) & 0xffffffffffffffff
    if h in (0,0xffffffffffffffff): raise ValueError("reserved message ID collision")
    return h

def original_parts(resource, context, source, comment, explicit_id=""):
    return [resource, "@id", explicit_id] if explicit_id else [resource, context, source, comment]

def hexid(parts):
    return f"{canonical_id(parts):016x}"

def literal(s):
    return json.dumps(s, ensure_ascii=False)

def fmt_id(s):
    return f"0x{s}ULL"

def read_pairs(file):
    return {json.loads('"'+k+'"'): json.loads('"'+v+'"') for k,v in PAIR.findall(file.read_text(encoding="utf-8"))}

@lru_cache(maxsize=8)
def read_ts(resource, locale):
    file = CATALOG / f"{resource}_{locale}.ts"
    if not file.exists(): return {}
    root = ET.parse(file).getroot()
    result = {}
    for ctx in root.findall("context"):
        context = ctx.findtext("name", "")
        for msg in ctx.findall("message"):
            tr = msg.find("translation")
            if tr is not None and tr.get("type") in {"vanished", "obsolete"}: continue
            source, comment = msg.findtext("source", ""), msg.findtext("comment", "")
            if not source: continue
            explicit = msg.get("id", "")
            parts = original_parts(resource, context, source, comment, explicit)
            id_ = hexid(parts)
            plural = msg.get("numerus") == "yes"
            text = tr.text if tr is not None and tr.get("type") != "unfinished" and not plural and not list(tr) else None
            if text is not None and Counter(PLACEHOLDER.findall(text)) != Counter(PLACEHOLDER.findall(source)):
                text = None
            # Keep the full original identity; location and translator notes are not part of the key.
            # Numerus translations may legitimately omit %n for a singular
            # phrase ("one note"); all positional arguments must be retained.
            forms = []
            if plural and tr is not None and tr.get("type") != "unfinished":
                positionals = Counter(x for x in PLACEHOLDER.findall(source) if x != "%n")
                forms = [form.text or "" for form in tr.findall("numerusform")]
                if not forms or any(not form or Counter(x for x in PLACEHOLDER.findall(form) if x != "%n") != positionals for form in forms):
                    forms = []
            item = {"id": id_, "resource": resource, "context": context, "source": source,
                    "comment": comment, "explicit_id": explicit, "plural": plural, "translation": text, "forms": forms, "form_count": len(tr.findall("numerusform")) if tr is not None and plural else 0}
            if id_ in result and any(result[id_][k] != item[k] for k in ("resource","context","source","comment","explicit_id")):
                raise ValueError(f"upstream hash collision: {id_}")
            result[id_] = item
    return result

def normalized(s):
    # Only case, spaces, punctuation and accelerator differences; do not use
    # edit distance or arbitrary semantic similarity.
    return re.sub(r"[^\w%]+", "", unicodedata.normalize("NFKC", s).casefold())

@lru_cache(maxsize=1)
def complete_original_catalog():
    result={}
    for resource in RESOURCE.values():
        for id_, item in read_ts(resource,"en").items():
            if id_ in result:raise ValueError(f"upstream resource ID collision {id_}")
            result[id_]=item
    return result

def write_original_map():
    catalog=complete_original_catalog()
    fields=("id","resource","context","source","comment","explicit_id","plural")
    header='{"schema":1,"description":"Complete original MuseScore Studio English TS catalog, including unused features","messages":[\n'
    body=",\n".join(json.dumps({k:item[k] for k in fields},ensure_ascii=False,separators=(",",":"))
                    for item in sorted(catalog.values(),key=lambda x:(x["resource"],x["context"],x["source"],x["comment"])))
    UPSTREAM_MAP.write_text(header+body+"\n]}\n",encoding="utf-8")
    print(f"Complete upstream inventory: {len(catalog)} identities, {sum(x['plural'] for x in catalog.values())} numerus")

@lru_cache(maxsize=1)
def history_action_map():
    path = PORT / "localization" / "history_action_map.json"
    return json.loads(path.read_text(encoding="utf-8")) if path.is_file() else {}

def build_map():
    rows = []
    all_ids = {}
    for domain, resource in RESOURCE.items():
        en, ru = read_ts(resource, "en"), read_ts(resource, "ru")
        exact, norm = defaultdict(list), defaultdict(list)
        for item in en.values():
            if item["plural"]: continue
            exact[item["source"]].append(item)
            norm[normalized(item["source"])].append(item)
        local = read_pairs(APP / OLD[domain])
        for key, translation in local.items():
            # History labels have independent stable native IDs, even if they
            # share an upstream undo action with an existing menu caption.
            action = history_action_map().get(key) if domain == "interface" else None
            if action:
                parts = ["android-port", domain, key]
                id_ = hexid(parts)
                if id_ in all_ids and all_ids[id_] != parts:
                    raise ValueError(f"key collision for history action {key!r}")
                all_ids[id_] = parts
                rows.append({"domain": domain, "id": id_, "source": key,
                             "identity": parts, "match": "history-reviewed",
                             "references": [action["reference"]] if "reference" in action else []})
                continue
            refs = exact.get(key, [])
            method = "exact"
            if not refs and normalized(key):
                refs = [x for x in norm.get(normalized(key), []) if Counter(PLACEHOLDER.findall(x["source"])) == Counter(PLACEHOLDER.findall(key))]
                method = "normalized"
            if refs:
                matching = [x for x in refs if ru.get(x["id"], {}).get("translation") == translation]
                if len(refs) > 1 and len(matching) == 1:
                    refs = matching
                    method += "-ru-evidence"
                elif len(matching) > 1:
                    refs = matching
                    method += "-ru-evidence"
            else:
                method = "port"
            # Do not claim that identical English wording determines context.
            # Canonical upstream ID is used directly only when exactly one
            # original reference has the exact same source.
            true_original = len(refs) == 1 and refs[0]["source"] == key
            parts = original_parts(**{k:refs[0][k] for k in ("resource","context","source","comment","explicit_id")}) if true_original else ["android-port", domain, key]
            id_ = hexid(parts)
            if id_ in all_ids and all_ids[id_] != parts:
                raise ValueError(f"key collision for {key!r}")
            all_ids[id_] = parts
            rows.append({"domain": domain, "id": id_, "source": key,
                         "identity": parts, "match": method, "references": [
                             {k:x[k] for k in ("id","resource","context","source","comment","explicit_id")}
                             for x in sorted(refs,key=lambda x:(x["context"],x["source"],x["comment"]))]})
    # A canonical ID can appear in multiple domains only if both actually use
    # the same resource identity; dictionaries otherwise stay independent.
    return sorted(rows,key=lambda x:(x["domain"],x["source"].encode("utf-16-be")))

def read_map():
    return json.loads(MAP.read_text(encoding="utf-8"))["messages"]

def write_map(rows):
    # One record per line keeps future mapping edits reviewable in Git.
    header = '{"schema":1,"canonical_identity":["resource","context","source","comment"],"messages":[\n'
    body = ",\n".join(json.dumps(row,ensure_ascii=False,separators=(",",":")) for row in rows)
    MAP.write_text(header+body+"\n]}\n",encoding="utf-8")

def validate_map(rows):
    sources = {(r["domain"],r["source"]) for r in rows}
    expected = {(d,k) for d in RESOURCE for k in read_pairs(APP / OLD[d])}
    assert sources == expected and len(sources)==len(rows), (len(sources),len(expected))
    upstream = complete_original_catalog()
    if UPSTREAM_MAP.is_file():
        inv=json.loads(UPSTREAM_MAP.read_text(encoding="utf-8"))["messages"]
        assert len(inv)==len(upstream) and {r["id"] for r in inv}==set(upstream), "Rebuild complete upstream map"
        for row in inv:
            assert all(upstream[row["id"]][k]==v for k,v in row.items()), row
    ids = {}
    for row in rows:
        assert row["id"] == hexid(row["identity"])
        assert row["id"] not in ids or ids[row["id"]] == row["identity"]
        ids[row["id"]] = row["identity"]
        if row["id"] in upstream:
            record=upstream[row["id"]]
            assert row["identity"]==original_parts(**{k:record[k] for k in ("resource","context","source","comment","explicit_id")})
        for ref in row["references"]:
            item = upstream[ref["id"]]
            assert all(item[k] == ref[k] for k in ref), (row["source"],ref)
    print(f"Manifest: {len(rows)} keys; {len(ids)} collision-free stable IDs; {sum(bool(r['references']) for r in rows)} mapped; {sum(r['identity'][0]=='android-port' for r in rows)} port aliases/IDs")

def adapt(key, original, translated):
    # Drop desktop keyboard mnemonic markup if port source has none.
    if "&" not in key and "&" in original:
        translated = re.sub(r"(?<!&)&(?!&)", "", translated).replace("&&","&")
    # Preserve explicit leading/trailing spaces, such as numeric-unit labels.
    if key != key.strip():
        translated = key[:len(key)-len(key.lstrip())] + translated.strip() + key[len(key.rstrip()):]
    if key.endswith("…") and not translated.endswith(("…","...")):
        translated += "…"
    return translated

def write_sources(rows, output):
    for domain in RESOURCE:
        file = output / f"source_{domain}_ids.inc"
        file.write_text("// Generated from message_map.json; do not edit.\n" + "".join(
            f"    {{ u{literal(r['source'])}, {fmt_id(r['id'])} }},\n" for r in rows if r["domain"] == domain), encoding="utf-8")

def write_pack_orders(rows,output):
    original=complete_original_catalog()
    order={"interface":sorted(r["id"] for r in rows if r["domain"]=="interface"),
           "instrument":sorted(r["id"] for r in rows if r["domain"]=="instrument"),
           "upstream":sorted(i for i,v in original.items() if not v["plural"]),
           "plural":sorted(i for i,v in original.items() if v["plural"])}
    for group,ids in order.items():
        (output/f"pack_{group}_ids.inc").write_text("// Generated shared message ID order.\n"+"".join(f"    {fmt_id(id_)},\n" for id_ in ids),encoding="utf-8")

def load_port_overrides(locale):
    file = PORT / "localization" / f"port_{locale}.ts"
    if not file.exists():return {}
    out={}
    for msg in ET.parse(file).getroot().iter("message"):
        tr=msg.find("translation")
        if tr is not None and tr.text and tr.get("type")!="unfinished":
            if Counter(PLACEHOLDER.findall(tr.text))==Counter(PLACEHOLDER.findall(msg.findtext("source",""))):
                out[msg.get("id")]=tr.text
    return out

SUPPLEMENTS = PORT / "localization" / "supplements"

def read_supplement(locale):
    path = SUPPLEMENTS / f"{locale}.json"
    if not path.is_file():
        return {"original": {}, "plural": {}, "port": {}}
    data = json.loads(path.read_text(encoding="utf-8"))
    assert data["schema"] == 1 and data["locale"] == locale, path
    return data

def valid_supplement(source, value, plural=False):
    if not isinstance(value,str) or not value.strip():
        return False
    args = lambda text: Counter(x for x in PLACEHOLDER.findall(text) if not plural or x != "%n")
    return args(source) == args(value)

def collect_locale(rows, locale):
    canonical = complete_original_catalog()
    originals = {id_: v for resource in RESOURCE.values() for id_, v in read_ts(resource,locale).items()}
    # Every enabled locale has exactly the same upstream ID set (including
    # unimplemented app features and unfinished source translations).
    # Empty values are explicit English fallbacks, not invented translations.
    original_entries={id_:originals.get(id_,{}).get("translation") or ""
                      for id_,entry in canonical.items() if not entry["plural"]}
    supplemental = read_supplement(locale)
    for id_, record in supplemental.get("original",{}).items():
        if id_ in original_entries and not original_entries[id_]:
            value=record["text"]
            if valid_supplement(canonical[id_]["source"],value):
                original_entries[id_]=value
    # Explicit reviewed corrections to upstream entries left in English.
    # Keep the TS files intact; never substitute names merely because the
    # translation equals the source. Stop applying a correction if upstream
    # supplies a real translation in a subsequent catalog revision.
    for id_, record in supplemental.get("reviewed_identical_original",{}).items():
        if (id_ in original_entries and original_entries[id_] == canonical[id_]["source"]
            and record.get("provenance") == "reviewed-manual"
            and valid_supplement(canonical[id_]["source"], record["text"])):
            original_entries[id_] = record["text"]
    overrides=load_port_overrides(locale)
    counts=Counter()
    missing=[]
    port_entries={}
    for domain in RESOURCE:
        translated={}
        baseline=read_pairs(APP/OLD[domain]) if locale=="ru" else {}
        for row in (r for r in rows if r["domain"]==domain):
            key,id_=row["source"],row["id"]
            if key in baseline:
                value=baseline[key]; counts["native-preserved"]+=1
            elif id_ in overrides:
                value=overrides[id_];counts["port-override"]+=1
            else:
                candidates={adapt(key,ref["source"],original_entries[ref["id"]]) for ref in row["references"] if original_entries.get(ref["id"])}
                if len(candidates)==1:
                    value=candidates.pop();counts["upstream-import"]+=1
                else:
                    value=None
                    counts["conflicting" if candidates else "missing"]+=1
                    missing.append(row)
            if not value and id_ in supplemental.get("port",{}):
                candidate=supplemental["port"][id_]["text"]
                if valid_supplement(key,candidate):
                    value=candidate
                    counts["supplement"]+=1
                    counts["conflicting" if candidates else "missing"]-=1
                    if missing and missing[-1]["id"]==id_:missing.pop()
            if value:
                if id_ in translated and translated[id_]!=value:raise ValueError(f"Conflicting port IDs {id_}: {key}")
                translated[id_]=value
        # Reuse an explicitly reviewed equivalent UI caption only if that
        # exact caption already has a value. Never invent or copy a missing
        # English label. This second pass is order-independent.
        if domain == "interface":
            source_rows = {r["source"]: r for r in rows if r["domain"] == domain}
            for row in list(missing):
                action = history_action_map().get(row["source"])
                if row["domain"] != domain or not action or "native_alias" not in action:
                    continue
                alias = source_rows.get(action["native_alias"])
                if not alias or alias["id"] not in translated:
                    continue
                value = adapt(row["source"], alias["source"], translated[alias["id"]])
                if alias["source"].endswith("…") and not row["source"].endswith("…"):
                    value=value.removesuffix("…").removesuffix("...").rstrip()
                if not valid_supplement(row["source"], value):
                    continue
                translated[row["id"]] = value
                missing.remove(row)
                counts["history-alias"] += 1
                counts["missing"] -= 1
        port_entries[domain]=translated
    plural_entries={id_:originals.get(id_,{}).get("forms") or [] for id_,entry in canonical.items() if entry["plural"]}
    for id_, record in supplemental.get("plural",{}).items():
        if id_ in plural_entries and not plural_entries[id_]:
            forms=record["forms"]
            if forms and len(forms)<=6 and all(valid_supplement(canonical[id_]["source"],x,True) for x in forms):
                plural_entries[id_]=forms
    return port_entries, original_entries, plural_entries, counts, missing

def export_locale(rows, locale, output, write_missing=True):
    output.mkdir(parents=True,exist_ok=True)
    port_entries, original_entries, plural_entries, counts, missing=collect_locale(rows,locale)
    for domain,translated in port_entries.items():
        (output/f"{locale}_{domain}_ids.inc").write_text("// Generated by localization/import_catalogs.py; do not edit.\n"+"".join(
            f"    {{ {fmt_id(id_)}, u{literal(value)} }},\n" for id_,value in sorted(translated.items())),encoding="utf-8")
    (output/f"{locale}_upstream_ids.inc").write_text("// Generated original MuseScore TS entries; do not edit.\n"+"".join(
        f"    {{ {fmt_id(id_)}, u{literal(value)} }},\n" for id_,value in sorted(original_entries.items())),encoding="utf-8")
    (output/f"{locale}_plural_ids.inc").write_text("// Generated original TS numerus entries; do not edit.\n"+"".join(
        f"    {{ {fmt_id(id_)}, {{ "+", ".join("u"+literal(form) for form in forms)+" }, "+str(len(forms))+" },\n"
        for id_,forms in sorted(plural_entries.items())),encoding="utf-8")
    if write_missing:
        ts=ET.Element("TS",{"version":"2.1","language":locale})
        ctx=ET.SubElement(ts,"context");ET.SubElement(ctx,"name").text="android-port"
        for row in missing:
            msg=ET.SubElement(ctx,"message",{"id":row["id"]})
            ET.SubElement(msg,"source").text=row["source"]
            ET.SubElement(msg,"extracomment").text=row["domain"]+"; "+row["match"]
            ET.SubElement(msg,"translation",{"type":"unfinished"})
        ET.indent(ts)
        ET.ElementTree(ts).write(output/f"port_{locale}_missing.ts",encoding="utf-8",xml_declaration=True)
    print(f"{locale}: {dict(counts)}; {len(original_entries)} original plain IDs ({sum(bool(v) for v in original_entries.values())} translated); {len(plural_entries)} numerus IDs ({sum(bool(v) for v in plural_entries.values())} translated)")
    return counts

def write_registry(output, registry):
    languages = "// Generated from enabled_locales.json; preserve order (persisted IDs).\n"
    packs = "// Generated from enabled_locales.json.\n"
    for locale in registry:
        code, enum, name = locale["code"],locale["enum"],locale["name"]
        prefix = re.sub(r"[^A-Za-z0-9_]","_",code) + "_"
        if locale.get("asset"):
            languages += f'MUSE_ASSET_LOCALE({enum}, "{code}", u{literal(name)})\n'
            continue
        languages += f'MUSE_LOCALE({enum}, "{code}", u{literal(name)}, {prefix})\n'
        for suffix, filename in (("Interface","interface"),("Instruments","instrument"),("Upstream","upstream")):
            # Keep empty packs legal (fallback to English).
            packs += f'inline constexpr Entry {prefix}{suffix}[] {{\n#include "{code}_{filename}_ids.inc"\n    {{ 0xffffffffffffffffULL, u"" }}\n}};\n'
            packs += f'static_assert(sortedUnique({prefix}{suffix}));\n'
        packs += f'inline constexpr PluralEntry {prefix}Plural[] {{\n#include "{code}_plural_ids.inc"\n    {{ 0xffffffffffffffffULL, {{}}, 0 }}\n}};\n'
        packs += f'static_assert(sortedUniquePlural({prefix}Plural));\n'
    (output/"enabled_languages.inc").write_text(languages,encoding="utf-8")
    (output/"enabled_packs.inc").write_text(packs,encoding="utf-8")

def enable_locale(output, locale, name):
    if locale in {"en", "ru"}:
        raise ValueError("English and Russian are already enabled")
    if not (CATALOG / f"musescore_{locale}.ts").is_file():
        raise ValueError(f"No original MuseScore TS catalog for {locale}")
    registry=json.loads(REGISTRY.read_text(encoding="utf-8"))
    if any(r["code"]==locale for r in registry):
        raise ValueError(f"Locale {locale} is already registered")
    # Append only: existing persisted language enum values remain unchanged.
    registry.append({"code":locale,"enum":"Locale_"+re.sub(r"[^A-Za-z0-9_]","_",locale),"name":name})
    REGISTRY.write_text(json.dumps(registry,ensure_ascii=False,indent=2)+"\n",encoding="utf-8")
    write_registry(output,registry)

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("--rebuild-map",action="store_true")
    parser.add_argument("--locale",default="ru")
    parser.add_argument("--output",type=Path,default=APP/"localization_generated")
    parser.add_argument("--enable", metavar="DISPLAY_NAME", help="append an imported locale to the compiled registry (default output only)")
    args=parser.parse_args()
    if not re.fullmatch(r"[A-Za-z0-9_@]+",args.locale):parser.error("Use an upstream locale code")
    if args.rebuild_map:
        rows=build_map();write_map(rows);write_original_map()
    else:rows=read_map()
    validate_map(rows)
    if not UPSTREAM_MAP.is_file(): write_original_map()
    args.output.mkdir(parents=True,exist_ok=True)
    write_sources(rows,args.output)
    write_pack_orders(rows,args.output)
    export_locale(rows,args.locale,args.output,args.locale!="ru")
    if args.enable:
        if args.output.resolve() != (APP/"localization_generated").resolve():
            parser.error("--enable requires default output directory")
        enable_locale(args.output,args.locale,args.enable)
    elif args.output.resolve() == (APP/"localization_generated").resolve():
        registry=json.loads(REGISTRY.read_text(encoding="utf-8"))
        if args.rebuild_map:
            for item in registry:
                if item["code"]!=args.locale and not item.get("asset"):
                    export_locale(rows,item["code"],args.output,item["code"]!="ru")
        write_registry(args.output,registry)
if __name__=="__main__":main()
