#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Fail on new unregistered UI literals or locale-specific rendering branches."""
from pathlib import Path
import re
from collections import Counter

port = Path(__file__).resolve().parents[1]
app = port / "app"
dictionary = (app / "interface_ru.inc").read_text(encoding="utf-8")
keys = set(re.findall(r'\{\s*u"((?:\\.|[^"\\])*)"', dictionary))
# Format arguments must be retained even if a translator reorders them.
for key, value in re.findall(r'\{\s*u"((?:\\.|[^"\\])*)",\s*u"((?:\\.|[^"\\])*)"\s*\}', dictionary):
    assert Counter(re.findall(r"%[1-9]\d*|%n", key)) == Counter(re.findall(r"%[1-9]\d*|%n", value)), key

# Exceptions are technical identifiers or externally defined notation/content, not UI captions.
fonts = {"Studio UI", "MusescoreIcon", "Bravura", "Leland", "Emmentaler", "Gonville", "MuseJazz",
         "Petaluma", "Finale Maestro", "Finale Broadway", "FreeSans", "FreeSerif", "MScore Text", "Gootville Text"}
exceptions = {
    "engraving_configuration.h": set(),
    "editor_shortcuts.h": {"Ctrl+", "Shift+"},
    "editor_menus.h": {"Alt+F11", "Alt+Shift+B", "Ctrl+,", "Ctrl+3", "Ctrl+A", "Ctrl+B", "Ctrl+C", "Ctrl+Del, Ctrl+Backspace", "Ctrl+F", "Ctrl+Ins", "Ctrl+J", "Ctrl+N", "Ctrl+O", "Ctrl+S", "Ctrl+Shift+S", "Ctrl+Shift+Z", "Ctrl+Space", "Ctrl+Tab", "Ctrl+V", "Ctrl+W", "Ctrl+X", "Ctrl+Z", "Del / Backspace", "Enter", "Shift+F9", "Shift+Space"},
    "layout_dialog.cpp": {"  ·  MIDI ", " — Common", " — Simple", "Ab", "Bb", "Eb", "musescore", "engraving/drumset"},
    "inspector_panel.cpp": {"HEX"},
    "home_screen.cpp": {" Marc Sabatella "},
    "native_activity.cpp": {".gp", ".gp3", ".gp4", ".gp5", ".gpx", ".gtp", ".kar", ".mei", ".mid", ".midi", ".mscx", ".mscz", ".musicxml", ".mxl", ".ptb", ".tef",
        "MuseScore drumset.drm", "MuseScore palette.mpal", "MuseScore part.mscz", "MuseScore score copy.mscz", "MuseScore score.mscz", "MuseScore selection.mscz", "MuseScore style.mss", "MuseScore unrolled score.mscz", "Parts.pdf", "Parts.zip", "Партитура / Score", "Connected · "},
    "score_properties.cpp": {"15ma", "15mb", "22ma", "22mb", "8va", "8vb"},
    "editor_text_entry.h": {"EN", "RU", "asdfghjkl", "qwertyuiop", "zxcvbnm"},
    "score_layout.cpp": {" Text", "systemDivider", "systemDividerExtraLong", "systemDividerLong"},
    "score_instruments.cpp": {"&amp;", "&apos;", "&gt;", "&lt;", "&quot;", "</sym>", "<sym>", "<sym>metAugmentationDot</sym>", "br", "custom", "metNote16thUp", "metNote8thUp", "metNoteHalfUp", "metNoteQuarterUp", "workTitle"},
    "score_session.cpp": {"Excerpts/", "MuseScore Studio Android", "composer", "score.mscx", "workTitle"},
    "score_metadata.h": {"arranger", "composer", "copyright", "creationDate", "lyricist", "movementNumber", "movementTitle", "source", "subtitle", "translator", "workNumber", "workTitle"},
    "score_metadata.cpp": {"audioComUrl", "platform", "sourceRevisionId"},
    "catalog_picker.cpp": {"common", "musescore", "notation", "traitName", "Transposing instrument displayed in the UI", "String instrument displayed in the UI", "Tuned instrument displayed in the UI"},
    "interface_preferences.cpp": {"instruments", "engraving/instruments", "engraving/scoreorder", "project/template", "project/templatecategory", "musescore"},
    "interface_preferences.h": {"trackName"},
}
skip = {"smoke.cpp", "interface_ru.inc", "instrument_names_ru.inc", "interface_localization.h", "interface_language.h"}
literal = re.compile(r'\bu"((?:\\.|[^"\\\n])*)"')
missing = []
files = 0
for path in sorted(app.rglob("*")):
    if "localization_generated" in path.parts or path.suffix not in {".cpp", ".h", ".inc"} or path.name in skip:
        continue
    files += 1
    source = path.read_text(encoding="utf-8")
    assert "russianInterface(" not in source and "systemRussian" not in source, path
    for match in literal.finditer(source):
        key = match.group(1)
        if re.search("[А-Яа-яЁё]", key):
            assert path.name == "editor_text_entry.h" or (path.name == "native_activity.cpp" and key == "Партитура / Score"), (path, key)
        if not re.search("[A-Za-z]{2,}", key):
            continue
        if key not in keys and key not in fonts and key not in exceptions.get(path.name, set()):
            missing.append((str(path.relative_to(app)), key))
assert not missing, missing
for path in (port / "java").rglob("*.java"):
    for key in re.findall(r'deliverMidiStatus\("([^"]+)"\)', path.read_text()):
        assert key in keys, (path, key)
print(f"{files} source files audited; {len(keys)} interface keys; no direct Russian caption branches")
