#!/usr/bin/env python3
"""Generate v67→v68 language pack migration values from the shared stable-ID registry."""
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent
IDS = ("9249715ca8bc16ba", "ae68c12e1c7269bf", "d76d2d8bfc413b0d", "e5d601c659461e26")

def main():
    rows = []
    for path in sorted((ROOT / "supplements").glob("*.json")):
        data = json.loads(path.read_text(encoding="utf-8"))
        values = [data.get("port", {}).get(key, {}).get("text", "") for key in IDS]
        if path.stem == "ru" and not any(values):
            continue # base dictionary is authoritative
        if not all(values):
            raise ValueError(f"Missing reviewed migration value for {path.stem}")
        rows.append((path.stem, values))
    # Russian is the maintained base dictionary, not a supplement.
    russian = (ROOT.parent / "app/localization_generated/ru_interface_ids.inc").read_text(encoding="utf-8")
    values = []
    for key in IDS:
        match = re.search(r'\{ 0x' + key + r'ULL, u("(?:[^"\\]|\\.)*") \}', russian)
        if not match:
            raise ValueError(f"Russian base missing {key}")
        values.append(json.loads(match.group(1)))
    if not any(locale == "ru" for locale, _ in rows):
        rows.append(("ru", values))
    elif next(value for locale, value in rows if locale == "ru") != values:
        raise ValueError("Russian base/supplement mismatch")
    rows.sort()
    if len(rows) != 70:
        raise ValueError(f"Expected 70 locale supplements, got {len(rows)}")
    def quote(text):
        return json.dumps(text, ensure_ascii=False)
    out = ["// Generated from reviewed locale supplements; do not edit.",
           "inline constexpr std::array<MessageId,4> v67AddedInterfaceIds {{",
           "    " + ", ".join(f"0x{key}ULL" for key in IDS), "}};",
           "struct V67MigrationRow { std::string_view locale; std::array<std::u16string_view,4> values; };",
           "inline constexpr V67MigrationRow v67MigrationRows[] {"]
    for locale, values in rows:
        out.append("    { " + quote(locale) + ", { " + ", ".join("u" + quote(value) for value in values) + " } },")
    out.append("};")
    (ROOT.parent / "app/localization_generated/v67_pack_migration.inc").write_text("\n".join(out) + "\n", encoding="utf-8")

if __name__ == "__main__":
    main()
