#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Exercise deterministic mapping and enable a language in an isolated copy."""
from pathlib import Path
import json
import shutil
import subprocess
import tempfile

port=Path(__file__).resolve().parents[1]
catalog=port.parents[1]/"share"/"locale"
with tempfile.TemporaryDirectory(prefix="muse-i18n-") as tmp:
    root=Path(tmp)
    copy=root/"ports"/"android"
    (copy/"app"/"localization_generated").mkdir(parents=True)
    shutil.copy2(port/"app"/"localization_generated"/"plural_rules.inc",copy/"app"/"localization_generated"/"plural_rules.inc")
    shutil.copytree(port/"localization",copy/"localization")
    (copy/"localization"/"enabled_locales.json").write_text(json.dumps([{"code":"ru","enum":"Russian","name":"Russian"}]))
    for f in ("interface_language.h","interface_localization.h","interface_ru.inc","instrument_names_ru.inc"):
        shutil.copy2(port/"app"/f,copy/"app"/f)
    (root/"share").mkdir()
    (root/"share"/"locale").symlink_to(catalog,target_is_directory=True)
    script=copy/"localization"/"import_catalogs.py"
    subprocess.run(["python3",str(script),"--rebuild-map"],check=True)
    assert (copy/"localization"/"message_map.json").read_bytes()==(port/"localization"/"message_map.json").read_bytes()
    assert (copy/"localization"/"upstream_message_map.json").read_bytes()==(port/"localization"/"upstream_message_map.json").read_bytes()
    subprocess.run(["python3",str(script),"--locale","fr","--enable","Français"],check=True)
    registry=json.loads((copy/"localization"/"enabled_locales.json").read_text())
    assert registry[0]["enum"]=="Russian" and registry[-1]["code"]=="fr"
    assert (copy/"app"/"localization_generated"/"port_fr_missing.ts").is_file()
    import re
    full=json.loads((port/"localization"/"upstream_message_map.json").read_text())["messages"]
    for lang in ("ru","fr"):
        for suffix, plural in (("upstream",False),("plural",True)):
            ids=set(re.findall(r"0x([0-9a-f]{16})ULL",(copy/"app"/"localization_generated"/f"{lang}_{suffix}_ids.inc").read_text()))
            assert ids=={r["id"] for r in full if r["plural"]==plural}
    source=root/"test.cpp"
    source.write_text('''#include "interface_localization.h"
#include <cassert>
using namespace muse::android;
using namespace muse::android::localization;
int main() {
    static_assert(static_cast<int>(InterfaceLanguage::Russian)==2);
    static_assert(resolve(InterfaceLanguage::System,"fr-FR")==InterfaceLanguage::Locale_fr);
    assert(lookup(InterfaceLanguage::Locale_fr,u"Cancel") != u"Cancel");
    assert(lookupOriginal(InterfaceLanguage::Locale_fr,u"instruments",u"engraving/instruments",u"Winds",u"winds trackName") != u"Winds");
    assert(lookup(InterfaceLanguage::Russian,u"Cloud scores")==u"Облачные партитуры");
    assert(lookup(InterfaceLanguage::Locale_fr,u"Cloud scores")==u"Partitions dans le cloud"); // reviewed port translation
}
''')
    exe=root/"test"
    subprocess.run(["g++","-std=c++20","-I"+str(copy/"app"),str(source),"-o",str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
print("Deterministic manifest; automatically enabled French, preserving Russian and fallback.")
