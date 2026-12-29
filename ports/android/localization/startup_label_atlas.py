#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Rasterize the small bootstrap labels from the SAME reviewed language
catalog before the full runtime font engine is available. Alpha-only glyph
art is drawn with the active theme tint. No extra font files in the APK.
Generate on a development host with the official OFL Noto Sans CJK TTC.
"""
from pathlib import Path
import argparse
import json
from PIL import Image, ImageDraw, ImageFont
from import_catalogs import APP, REGISTRY, read_map, collect_locale

SOURCES=("File","File","Templates","Services","Engraving font","Engraving","Instruments","Workspaces","Score","Done")
WIDTH, ROW, DIGIT = 512,34,30
def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--cjk",type=Path,required=True,help="NotoSansCJK-Regular.ttc with JP, KR, SC, TC, HK faces")
    args=p.parse_args()
    here=Path(__file__).resolve().parent
    repo_font=here.parent/"fonts/NotoSans-Regular.ttf"
    out=here.parent/"branding/startup"
    out.mkdir(parents=True,exist_ok=True)
    rows=read_map()
    key={r["source"]:r["id"] for r in rows if r["domain"]=="interface"}
    assert all(s in key for s in SOURCES)
    coverage=json.loads((here/"translation-coverage.json").read_text(encoding="utf8"))
    codes=["en"]+[r["code"] for r in json.loads(REGISTRY.read_text(encoding="utf8"))
                  if not any(coverage[r["code"]][k] for k in ("original_missing","plural_missing","port_missing"))]
    face_index={"ja":0,"ko":1,"zh_CN":2,"zh_TW":3,"zh_HK":4}
    for code in codes:
        values=list(SOURCES)
        if code!="en":
            ports,*_=collect_locale(rows,code)
            values=[ports["interface"][key[s]] for s in SOURCES]
            assert all(values),code
        image=Image.new("RGBA",(WIDTH,ROW*(len(SOURCES)+1)),(255,255,255,0))
        draw=ImageDraw.Draw(image)
        font=ImageFont.truetype(str(args.cjk if code in face_index else repo_font),24,index=face_index.get(code,0))
        for i,label in enumerate(values):
            x0,y0,x1,y1=font.getbbox(label)
            assert x1-x0<WIDTH-4,(code,label)
            draw.text((2-x0,i*ROW+(ROW-(y1-y0))/2-y0),label,font=font,fill=(255,255,255,255))
        digits=ImageFont.truetype(str(repo_font),24)
        for i,char in enumerate("0123456789%"):
            x0,y0,x1,y1=digits.getbbox(char)
            draw.text((i*DIGIT+(DIGIT-(x1-x0))/2-x0,len(SOURCES)*ROW+(ROW-(y1-y0))/2-y0),
                      char,font=digits,fill=(255,255,255,255))
        image.save(out/(code+".png"),optimize=True)
    print(f"Generated {len(codes)} bootstrap atlases from existing locale IDs; {sum(x.stat().st_size for x in out.glob('*.png')):,} bytes")
if __name__=="__main__":main()
