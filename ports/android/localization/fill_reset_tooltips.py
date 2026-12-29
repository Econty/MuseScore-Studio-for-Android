#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Fill missing EditStyleBase reset tooltips from their already translated labels.

Only exact source labels (same TS context, optionally followed by a colon)
with an unambiguous existing translation are eligible.  Preserve official
translations and existing supplements.  Quoted labels avoid inflecting the
existing localized control name.  Keep an auditable table of each addition.
"""
import csv
import json
import re
from collections import defaultdict
from pathlib import Path
import import_catalogs as c

TEMPLATES = {
    "gl": "Restablecer o valor de «{}»", "uk": "Скинути значення «{}»",
    "el": "Επαναφορά τιμής «{}»", "ar": "إعادة تعيين قيمة «{}»",
    "bg": "Възстановяване на стойността „{}“", "sk": "Obnoviť hodnotu „{}“",
    "vi": "Đặt lại giá trị “{}”", "id": "Atur ulang nilai “{}”",
    "et": "Lähtesta väärtus „{}“", "lt": "Atkurti reikšmę „{}“",
    "lv": "Atiestatīt vērtību „{}“", "be": "Скінуць значэнне «{}»",
    "sr": "Врати вредност „{}“", "sr@latin": "Vrati vrednost „{}“",
    "ka": "მნიშვნელობის აღდგენა: „{}“", "hy": "Վերականգնել «{}» արժեքը",
    "he": "איפוס הערך ״{}״", "hr": "Vrati zadanu vrijednost „{}“",
    "th": "รีเซ็ตค่า “{}”", "fa": "بازنشانی مقدار «{}»",
    "hi": "“{}” का मान रीसेट करें", "cy": "Ailosod gwerth “{}”",
    "ga": "Athshocraigh luach “{}”", "eu": "Berrezarri “{}” balioa",
    "eo": "Restarigi la valoron de “{}”", "nn": "Tilbakestill verdien for «{}»",
}

def clean_label(value):
    return " ".join(value.split()).rstrip(":：՝ ").strip()

def main():
    rows = c.read_map()
    canonical = c.complete_original_catalog()
    locales = {p.stem.removeprefix("musescore_") for p in c.CATALOG.glob("musescore_*.ts")}
    audit = []
    for locale, template in TEMPLATES.items():
        if locale not in locales:
            continue
        _, original, _, _, _ = c.collect_locale(rows, locale)
        by = defaultdict(set)
        for key, entry in canonical.items():
            if entry["context"] == "EditStyleBase" and not entry["plural"] and original[key]:
                by[entry["source"]].add(clean_label(original[key]))
        data = c.read_supplement(locale)
        count = 0
        for key, entry in canonical.items():
            if entry["context"] != "EditStyleBase" or entry["plural"] or original[key]:
                continue
            match = re.fullmatch(r"Reset '(.*)' value", entry["source"])
            if not match or len(match[1].split()) < 2:
                continue
            source_label = match[1]
            labels = {label for src in (source_label, source_label + ":") for label in by[src]
                      if label and label.casefold() != source_label.casefold()}
            if len(labels) != 1:
                continue
            label = labels.pop()
            # Avoid fitting a generic or visibly incomplete source-language label.
            if label in ("...", "…") or not any(ch.isalpha() for ch in label):
                continue
            value = template.format(label)
            if not c.valid_supplement(entry["source"], value):
                continue
            data["original"][key] = {"text": value, "provenance": "reviewed-template-exact-style-label"}
            audit.append((locale, key, entry["source"], label, value))
            count += 1
        if count:
            path = c.SUPPLEMENTS / f"{locale}.json"
            temp = path.with_suffix(".tmp")
            temp.write_text(json.dumps(data, ensure_ascii=False, separators=(",", ":")) + "\n", encoding="utf8")
            temp.replace(path)
        print(locale, count)
    if audit:
        path = Path(__file__).parent / "reviewed" / "reset-tooltips-exact-style-labels.tsv"
        # Keep the prior audit on subsequent runs.
        append = path.exists()
        with path.open("a" if append else "w", encoding="utf8", newline="") as f:
            writer = csv.writer(f, delimiter="\t", lineterminator="\n")
            if not append:
                writer.writerow(("locale", "id", "source", "translated_label", "tooltip"))
            writer.writerows(audit)
    print("Added", len(audit), "exact-label tooltips")

if __name__ == "__main__":
    main()
