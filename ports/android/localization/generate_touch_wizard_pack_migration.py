#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Render the stable touch/wizard pack migration from reviewed seed data."""
import csv, json
from import_catalogs import APP, REGISTRY, read_map, read_supplement, valid_supplement, hexid, literal, fmt_id
from pathlib import Path
KEYS={hexid(["android-port","interface",key]):key for key in (
    "Fraction", "Range of notes and rests", "Tap the first and last notes or rests", "Tap the last note or rest")}
def main():
    locales=sorted(e["code"] for e in json.loads(REGISTRY.read_text(encoding="utf-8")))
    assert len(locales)==70
    mapping={row["id"]:row for row in read_map() if row["id"] in KEYS}
    assert set(mapping)==set(KEYS) and all(mapping[id]["source"]==key for id,key in KEYS.items())
    lines=["// Generated from reviewed locale supplements; do not edit.",
        "inline constexpr std::array<MessageId,4> touchWizardAddedInterfaceIds { "+", ".join(fmt_id(x) for x in sorted(KEYS))+" };",
        "struct TouchWizardMigrationRow { std::string_view locale; std::array<std::u16string_view,4> values; };",
        "inline constexpr TouchWizardMigrationRow touchWizardMigrationRows[] {"]
    for locale in locales:
        values=[]
        for id in sorted(KEYS):
            record=read_supplement(locale)["port"][id]
            assert record["provenance"]=="reviewed-manual" and valid_supplement(KEYS[id],record["text"])
            values.append("u"+literal(record["text"]))
        lines.append("    { "+json.dumps(locale)+", { "+", ".join(values)+" } },")
    lines+=["};","struct WizardFallbackRow { std::string_view locale; size_t group; MessageId id; std::u16string_view value; };",
            "inline constexpr WizardFallbackRow wizardFallbackRows[] {"]
    source=Path(__file__).with_name("reviewed")/"touch-wizard-legacy-fallbacks.tsv"
    records=list(csv.reader(source.open(encoding="utf-8"),delimiter="\t"))
    identities=[(locale,int(group),id) for locale,group,id,value in records]
    assert identities==sorted(set(identities))
    for locale,group,id,value in records:
        assert locale in locales and group in ("0","1","2") and len(id)==16 and value
        lines.append(f"    {{ {json.dumps(locale)}, {group}, {fmt_id(id)}, u{literal(value)} }},")
    lines+=["};","struct WizardPluralFallbackRow { std::string_view locale; MessageId id; size_t count; std::array<std::u16string_view,6> forms; };",
            "inline constexpr WizardPluralFallbackRow wizardPluralFallbackRows[] {"]
    source=Path(__file__).with_name("reviewed")/"wizard-roster-plural-fallbacks.tsv"
    rows=list(csv.reader(source.open(encoding="utf-8"),delimiter="\t"))
    assert [(row[0],row[1]) for row in rows]==sorted({(row[0],row[1]) for row in rows})
    for locale,id,*forms in rows:
        assert locale in locales and id=="39ec792bf3bf8236" and 1<=len(forms)<=6
        assert all(valid_supplement("%Ln measure(s),",v,True) and v.count("%Ln")==1 for v in forms)
        assert read_supplement(locale)["plural"][id]=={"forms":forms,"provenance":"reviewed-manual"}
        lines.append(f"    {{ {json.dumps(locale)}, {fmt_id(id)}, {len(forms)}, {{ "+", ".join("u"+literal(v) for v in forms)+" } },")
    lines+=["};"]
    (APP/"localization_generated"/"touch_wizard_pack_migration.inc").write_text("\n".join(lines)+"\n",encoding="utf-8")
if __name__=="__main__":main()
