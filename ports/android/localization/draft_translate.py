#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Resumable local draft translation of only still-untranslated catalog entries.

Uses CTranslate2 with a locally supplied translation model. Outputs separate
supplement records; original TS files and reviewed translations are untouched.
Unsafe placeholder/markup changes are rejected and remain in the review queue.
Draft provenance is retained for native-speaker review.
"""
from collections import Counter,defaultdict
import argparse,json,re,time,unicodedata,hashlib
from pathlib import Path
import import_catalogs as catalogs
from fill_translation_memory import load,save,invariant

DRAFTS=catalogs.PORT/"localization"/"drafts"
def load_draft(locale):
    path=DRAFTS/f"{locale}.json"
    return json.loads(path.read_text()) if path.is_file() else {"schema":1,"locale":locale,"original":{},"plural":{},"port":{}}
def save_draft(locale,data):
    DRAFTS.mkdir(exist_ok=True)
    path=DRAFTS/f"{locale}.json"
    temporary=path.with_suffix(".tmp")
    temporary.write_text(json.dumps(data,ensure_ascii=False,separators=(",",":"))+"\n",encoding="utf-8")
    temporary.replace(path)

# Official M2M100 target codes. Regional variants use their base language;
# languages not supported by this model are explicitly left for a different
# model/reviewer rather than substituted with an unrelated language.
M2M=set("af ar ast be bg br ca cs cy da de el es et fa fi fr gd ga gl hi hr hu hy id ig it ja ka ko lt lv ml mn nl pl pt ro ru sk sl sr sv th tr uk uz vi zh".split())
ALIAS={"nb":"no","fil":"tl","ca@valencia":"ca","hi_IN":"hi","mn_MN":"mn","uz@Latn":"uz","pt_BR":"pt","sv_SE":"sv","sr_RS":"sr",
       "ar_DZ":"ar","ar_EG":"ar","ar_SD":"ar","zh_CN":"zh","zh_HK":"zh","zh_TW":"zh"}
# Markup, Qt arguments, product names and file-format identifiers are literal.
PROTECT=re.compile(r"%L?[1-9][0-9]*|%n|<[^<>]+>|https?://[^\s<>]+|\b(?:MuseScore(?: Studio|Sounds)?|MS Basic|MusicXML|MIDI|MEI|OpenAL|OpenGL ES|GitHub|MusicXML|MSCZ|MSCX|PDF|SVG|PNG|JPG|FLAC|MP3|WAV|OGG|UTF-8)\b")
def target_code(locale):
    if locale.startswith("en_") or locale in {"zh_HK","zh_TW","sr"}:return None
    if locale in ALIAS:return ALIAS[locale]
    return locale if locale in M2M else None

def protect(source):
    substitutions=[]
    def sub(match):
        # Digits survive neural translation more reliably than invented words.
        n=87654000+len(substitutions)
        while str(n) in source:n+=1000
        marker=str(n)
        substitutions.append((marker,match.group()))
        return marker
    return PROTECT.sub(sub,source),substitutions

def restore(source,translated,substitutions):
    # Restore Unicode decimal digits without changing any unrelated content.
    def digits(m):
        try:return ''.join(str(unicodedata.digit(c)) for c in m.group())
        except (ValueError,TypeError):return m.group()
    value=re.sub(r"\d+",digits,translated).strip()
    for marker,literal in substitutions:
        if value.count(marker)!=1:return None
        value=value.replace(marker,literal,1)
    if not value or not catalogs.valid_supplement(source,value):return None
    if Counter(re.findall(r"<[^<>]+>",source))!=Counter(re.findall(r"<[^<>]+>",value)):return None
    if Counter(PROTECT.findall(source))!=Counter(PROTECT.findall(value)):return None
    # Preserve whitespace used for concatenation and common UI punctuation.
    value=catalogs.adapt(source,source,value)
    if source.rstrip().endswith(":") and not value.rstrip().endswith(":"):
        value=value.rstrip()+":"
    if not source.rstrip().endswith((".","…","!","?")) and value.rstrip().endswith(".") and not value.endswith("..."):
        value=value.rstrip()[:-1]
    # No untranslated English prose marked as a completed translation.
    if value.strip().casefold()==source.strip().casefold() and not invariant(source):return None
    if len(value)>max(250,6*len(source)):return None
    return value

def translate_rows(locale,rows,canonical,translator,deadline,max_batch=96,engine="m2m"):
    data=load_draft(locale)
    rejections=set(data.setdefault("rejections",{}).get(engine,[]))
    port,original,plural,counts,missing=catalogs.collect_locale(rows,locale)
    groups=defaultdict(list)
    # Current port first; translation memory already resolved unambiguous terms.
    for row in missing:
        if row["id"] not in data["port"]:groups[row["source"]].append(("port",row["id"]))
    for id_,value in original.items():
        if not value and id_ not in data["original"]:
            groups[canonical[id_]["source"]].append(("original",id_))
    # Persist successful individual phrases immediately after each batch.
    key_for=lambda s:hashlib.sha256(s.encode("utf-8")).hexdigest()
    jobs=[s for s in groups if key_for(s) not in rejections]
    jobs.sort(key=lambda s:(not any(section=="port" for section,_ in groups[s]),len(s)))
    done=0;rejected=0
    for offset in range(0,len(jobs),max_batch):
        if time.monotonic()>=deadline:break
        block=jobs[offset:offset+max_batch]
        prepared=[protect(s) for s in block]
        result=translator(locale,[p[0] for p in prepared])
        for source,value,(_,subs) in zip(block,result,prepared):
            value=restore(source,value,subs)
            if value is None:
                rejected+=len(groups[source]);rejections.add(key_for(source));continue
            for section,id_ in groups[source]:
                data[section][id_]={"text":value,"provenance":"machine-draft-"+engine}
                done+=1
        data["rejections"][engine]=sorted(rejections)
        save_draft(locale,data)
        if offset% (max_batch*5)==0:print(locale,offset+len(block),"/",len(jobs),"filled",done,"rejected",rejected,flush=True)
    return done,rejected

def main():
    p=argparse.ArgumentParser()
    p.add_argument("--model",type=Path,required=True)
    p.add_argument("--engine",choices=("m2m","madlad"),default="m2m")
    p.add_argument("--locale",action="append")
    p.add_argument("--seconds",type=int,default=900)
    args=p.parse_args()
    import ctranslate2
    import sentencepiece
    model=ctranslate2.Translator(str(args.model),device="cpu",compute_type="int8",inter_threads=1,intra_threads=8)
    sp=sentencepiece.SentencePieceProcessor(model_file=str(args.model/("sentencepiece.bpe.model" if args.engine=="m2m" else "spiece.model")))
    def translate(locale,texts):
        code=target_code(locale) if args.engine=="m2m" else {"zh_CN":"zh","zh_HK":"zh_Hant","zh_TW":"zh_Hant","ca@valencia":"ca","uz@Latn":"uz","sr_RS":"sr","pt_BR":"pt","hi_IN":"hi","mn_MN":"mn","ar_DZ":"ar","ar_SD":"ar","ar_EG":"ar","sv_SE":"sv"}.get(locale,locale)
        if args.engine=="madlad":
            tag=f"<2{code}>"
            if sp.piece_to_id(tag)==sp.unk_id():return [""]*len(texts)
            tokens=[sp.encode(tag+" "+t,out_type=str)+["</s>"] for t in texts]
            result=model.translate_batch(tokens,beam_size=1,batch_type="tokens",max_batch_size=128)
            return [sp.decode(x.hypotheses[0]) for x in result]
        tokens=[["__en__"]+sp.encode(t,out_type=str)+["</s>"] for t in texts]
        # The source catalog is public and is processed locally; no calls to a
        # remote inference API.
        results=model.translate_batch(tokens,target_prefix=[[f"__{code}__"]]*len(tokens),beam_size=2,batch_type="tokens",max_batch_size=1024)
        decoded=[sp.decode(x.hypotheses[0][1:]) for x in results]
        return decoded
    rows=catalogs.read_map();canonical=catalogs.complete_original_catalog()
    locales=args.locale or [p.stem.removeprefix("musescore_") for p in sorted(catalogs.CATALOG.glob("musescore_*.ts")) if p.stem!="musescore_en"]
    deadline=time.monotonic()+args.seconds
    for locale in locales:
        if time.monotonic()>=deadline:break
        if args.engine=="m2m" and not target_code(locale):
            print("Unsupported/done:",locale,flush=True);continue
        if args.engine=="madlad":
            code={"zh_HK":"zh_Hant","zh_TW":"zh_Hant","zh_CN":"zh","ca@valencia":"ca","uz@Latn":"uz","sr_RS":"sr","pt_BR":"pt","hi_IN":"hi","mn_MN":"mn","ar_DZ":"ar","ar_SD":"ar","ar_EG":"ar","sv_SE":"sv"}.get(locale,locale)
            if locale=="sr" or sp.piece_to_id(f"<2{code}>")==sp.unk_id():
                print("Unsupported script/locale:",locale,flush=True);continue
        done,rej=translate_rows(locale,rows,canonical,translate,deadline,max_batch=24 if args.engine=="madlad" else 96,engine=args.engine)
        print("RESULT",locale,done,rej,flush=True)
if __name__=="__main__":main()
