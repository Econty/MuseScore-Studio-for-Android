#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Generate reviewed desktop-print overlay for the pre-print private schema and older packs."""
from import_catalogs import APP, REGISTRY, read_map, read_supplement, valid_supplement, hexid
import json

KEYS={
    "0a52492e0b6dbd33":"Could not print the score. Check your system print service.",
    "4709e521d3aad635":"Could not prepare the score for printing",
    "e30cc307aacf0573":"Printing is unavailable on this device",
}

def main():
    ids=tuple(sorted(KEYS)); sources={r["id"]:r for r in read_map()}
    for id_,source in KEYS.items():
        assert id_==hexid(["android-port","interface",source])
        assert sources[id_]["source"]==source and sources[id_]["domain"]=="interface"
    registry=json.loads(REGISTRY.read_text(encoding="utf-8"))
    rows=[]
    for locale in sorted(e["code"] for e in registry):
        supplement=read_supplement(locale)["port"]
        values=[]
        for id_ in ids:
            rec=supplement[id_]
            assert rec["provenance"]=="reviewed-manual" and valid_supplement(KEYS[id_],rec["text"]),(locale,id_)
            values.append(rec["text"])
        rows.append((locale,values))
    assert len(rows)==70
    quote=lambda value:json.dumps(value,ensure_ascii=False)
    out=["// Generated from reviewed locale supplements; do not edit.",
         "inline constexpr std::array<MessageId,3> prePrintAddedInterfaceIds {{",
         "    "+", ".join(f"0x{id_}ULL" for id_ in ids),"}};",
         "struct PrePrintMigrationRow { std::string_view locale; std::array<std::u16string_view,3> values; };",
         "inline constexpr PrePrintMigrationRow prePrintMigrationRows[] {"]
    for locale,values in rows:out.append("    { "+quote(locale)+", { "+", ".join("u"+quote(v) for v in values)+" } },")
    out.append("};")
    (APP/"localization_generated"/"preprint_pack_migration.inc").write_text("\n".join(out)+"\n",encoding="utf-8")
if __name__=="__main__":main()
