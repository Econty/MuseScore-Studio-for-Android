#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Generate exact legacy pack overlay for the renamed package manager."""
import json
from import_catalogs import APP, REGISTRY, read_map, read_supplement, valid_supplement, hexid
COMPONENTS_ID=hexid(["android-port","interface","Components"])
KEYS={COMPONENTS_ID:"Components"}
def main():
    row=next(r for r in read_map() if r["id"]==COMPONENTS_ID)
    assert row["source"]=="Components" and row["domain"]=="interface"
    locales=sorted(e["code"] for e in json.loads(REGISTRY.read_text(encoding="utf-8")))
    assert len(locales)==70
    out=["// Generated from reviewed locale supplements; do not edit.",
         f"inline constexpr MessageId componentsInterfaceId=0x{COMPONENTS_ID}ULL;",
         "struct ComponentsMigrationRow { std::string_view locale; std::u16string_view value; };",
         "inline constexpr ComponentsMigrationRow componentsMigrationRows[] {"]
    for locale in locales:
        record=read_supplement(locale)["port"][COMPONENTS_ID]
        value=record["text"]
        assert record["provenance"]=="reviewed-manual" and valid_supplement("Components",value)
        out.append("    { "+json.dumps(locale)+", u"+json.dumps(value,ensure_ascii=False)+" },")
    out.append("};")
    (APP/"localization_generated"/"components_pack_migration.inc").write_text("\n".join(out)+"\n",encoding="utf-8")
if __name__=="__main__":main()
