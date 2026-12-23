# SPDX-License-Identifier: GPL-3.0-only
"""Compare the native Style sections against editstyle.ui and list bound style IDs."""
from collections import Counter
from itertools import groupby
from pathlib import Path
import re
import sys
import xml.etree.ElementTree as ET

port = Path(__file__).resolve().parents[1]
desktop = (Path(sys.argv[1]) if len(sys.argv) > 1 else
           port.parents[1] / "src/notationscene/widgets/editstyle.ui")
pages = ET.parse(desktop).find('.//widget[@name="pageList"]')
expected = [item.findtext("property/string") for item in pages.findall("item")]
translations = dict(re.findall(r'\{ u"([^"]+)", u"([^"]+)" \}',
                               (port / "app/interface_ru.inc").read_text(encoding="utf-8")))
bindings = (port / "app/layout_styles.inc").read_text(encoding="utf-8")
fields = re.findall(r'^LAYOUT_STYLE\(\w+, (\w+), u"([^"]+)", u"([^"]+)"', bindings, re.M)
sections = [section for section, _ in groupby(fields, key=lambda field: field[1])]
if sections != expected:
    sys.exit("Style section names or order differ from editstyle.ui")
duplicates = [sid for sid, count in Counter(sid for sid, _, _ in fields).items() if count > 1]
if duplicates:
    sys.exit(f"Duplicate style bindings: {duplicates}")
missing = {text for _, section, label in fields for text in (section, label) if not translations.get(text)}
if missing:
    sys.exit(f"Missing Russian translations: {sorted(missing)}")

print("# Style settings · Параметры стиля")
print()
print("MuseScore Studio 4.7.8 · Android")
print()
print("This list covers native bindings. Section names and order match the desktop form.")
print("Список показывает доступные параметры. Совпадение названий разделов не означает полной функциональности.")
print()
print("| Section | Раздел | Style IDs |")
print("| --- | --- | --- |")
for section in sections:
    ids = ", ".join(f"`{sid}`" for sid, page, _ in fields if page == section)
    print(f"| {section} | {translations[section]} | {ids} |")
