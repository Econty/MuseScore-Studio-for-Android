#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Generate integer cardinal rules from Babel 2.17 (Unicode CLDR data).

Regeneration only: pip install Babel==2.17.0. No runtime Python/Babel dependency.
The original TS form count is checked before selecting a CLDR category. The
known older two-form Catalan/Sicilian data uses one/other; Welsh mismatch uses
source fallback. Maltese supports legacy Qt four forms and reviewed CLDR five.
"""
from pathlib import Path
import xml.etree.ElementTree as ET
from collections import defaultdict
from babel import Locale
import babel

assert babel.__version__=="2.17.0"
PORT=Path(__file__).resolve().parents[1]
CATALOG=PORT.parents[1]/"share"/"locale"
OUT=PORT/"app"/"localization_generated"/"plural_rules.inc"
ORDER=("zero","one","two","few","many","other")

def cpp(node):
    op,args=node
    if op in ("n","i"):return "n"
    if op in ("v","w","f","t","c","e"):return "0"
    if op=="value":return str(args[0])
    if op=="mod":return f"({cpp(args[0])} % {cpp(args[1])})"
    if op in ("and","or"):return f"({cpp(args[0])} {'&&' if op=='and' else '||'} {cpp(args[1])})"
    if op=="not":return f"(!{cpp(args[0])})"
    if op=="relation":
        _,value,ranges=args
        value=cpp(value)
        clauses=[]
        for low,high in ranges[1]:
            low,high=cpp(low),cpp(high)
            clauses.append(f"({value} == {low})" if low==high else f"({value} >= {low} && {value} <= {high})")
        return "("+" || ".join(clauses)+")"
    raise ValueError(node)

def main():
    grouped=defaultdict(list)
    for path in sorted(CATALOG.glob("musescore_*.ts")):
        code=path.stem.removeprefix("musescore_")
        rule=Locale.parse(code).plural_form
        tags=[x for x in ORDER if x in rule.tags or x=="other"]
        forms={len(m.findall("translation/numerusform")) for m in ET.parse(path).getroot().iter("message") if m.get("numerus")=="yes"}
        forms.discard(0)
        if code=="cy":
            # Newly reviewed Welsh supplements use CLDR zero/one/two/few/many/other.
            # Do not guess the category order of incompatible historical Qt forms.
            assert tags==["zero","one","two","few","many","other"]
            lines=["if (count != 6) return -1;",
                   "if (n == 0) return 0;","if (n == 1) return 1;",
                   "if (n == 2) return 2;","if (n == 3) return 3;",
                   "if (n == 6) return 4;","return 5;"]
        elif code=="mt":
            # Existing Qt TS has one/few/many/other. New reviewed supplements
            # have CLDR one/two/few/many/other; preserve the original 4 forms.
            lines=["if (count == 4) {",
                   "    if (n == 1) return 0;",
                   "    if (n == 0 || (n % 100 >= 2 && n % 100 <= 10)) return 1;",
                   "    if (n % 100 >= 11 && n % 100 <= 19) return 2;",
                   "    return 3;",
                   "}","if (count != 5) return -1;"]
            assert tags==["one","two","few","many","other"]
            lines.extend(["if (n == 1) return 0;","if (n == 2) return 1;",
                          "if (n == 0 || (n % 100 >= 3 && n % 100 <= 10)) return 2;",
                          "if (n % 100 >= 11 && n % 100 <= 19) return 3;",
                          "return 4;"])
        elif forms=={1}:lines=["return count == 1 ? 0 : -1;"]
        elif forms=={2} and len(tags)==3 and code in {"ca","ca@valencia","scn"}:
            lines=["if (count != 2) return -1;",f"return {cpp(dict(rule.abstract)['one'])} ? 0 : 1;"]
        elif forms and forms!={len(tags)}:
            lines=["return -1;"] # incompatible older category count, do not guess
        else:
            lines=[f"if (count != {len(tags)}) return -1;"]
            for tag,expr in rule.abstract:lines.append(f"if ({cpp(expr)}) return {tags.index(tag)};")
            lines.append(f"return {tags.index('other')};")
        grouped[tuple(lines)].append(code)
    text="// Generated from Babel 2.17 / Unicode CLDR cardinal rules; integer n only.\n"
    for lines,codes in grouped.items():
        text+="if ("+" || ".join('locale == "'+code+'"' for code in codes)+") {\n"
        text+="".join("    "+line+"\n" for line in lines)+"}\n"
    OUT.write_text(text,encoding="utf-8")
    print(f"Plural rule blocks: {len(grouped)} across {sum(map(len,grouped.values()))} original locales")
if __name__=="__main__":main()
