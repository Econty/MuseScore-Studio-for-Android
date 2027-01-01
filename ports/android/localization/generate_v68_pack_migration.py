#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Generate the v68→v2027.01.01 confirmation-string overlay without changing published packs."""
from pathlib import Path
import json
from import_catalogs import APP, REGISTRY, read_map, read_supplement, valid_supplement, hexid

KEYS={
    "1595a4dc8ec894c6":"Only Recent entries are removed. Original files are kept.",
    "1cb9cbf2ac73d2ec":"Only Library copies are deleted. Original files are kept.",
    "431b475b4a9a8862":"Remove from Recent scores?",
}

def main():
    ids=tuple(sorted(KEYS))
    sources={r["id"]:r for r in read_map()}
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
            assert rec["provenance"]=="reviewed-manual" and valid_supplement(KEYS[id_],rec["text"]), (locale,id_)
            values.append(rec["text"])
        rows.append((locale,values))
    assert len(rows)==70
    quote=lambda v:json.dumps(v,ensure_ascii=False)
    out=["// Generated from reviewed locale supplements; do not edit.",
         "inline constexpr std::array<MessageId,3> v68AddedInterfaceIds {{",
         "    "+", ".join(f"0x{id_}ULL" for id_ in ids),"}};",
         "struct V68MigrationRow { std::string_view locale; std::array<std::u16string_view,3> values; };",
         "inline constexpr V68MigrationRow v68MigrationRows[] {"]
    for locale,values in rows:out.append("    { "+quote(locale)+", { "+", ".join("u"+quote(v) for v in values)+" } },")
    out.append("};")
    (APP/"localization_generated"/"v68_pack_migration.inc").write_text("\n".join(out)+"\n",encoding="utf-8")
if __name__=="__main__":main()
