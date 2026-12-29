#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Ensure every available TS locale has the complete, identical original ID set."""
import contextlib
import io
from pathlib import Path
import re
import sys
import tempfile

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"localization"))
import import_catalogs as catalogs

rows=catalogs.read_map()
original=catalogs.complete_original_catalog()
plain={key for key,value in original.items() if not value["plural"]}
plural={key for key,value in original.items() if value["plural"]}
languages=sorted(path.stem.removeprefix("musescore_") for path in catalogs.CATALOG.glob("musescore_*.ts"))
with tempfile.TemporaryDirectory() as temp:
    output=Path(temp)
    for locale in languages:
        with contextlib.redirect_stdout(io.StringIO()):
            catalogs.export_locale(rows,locale,output,False)
        for suffix,expected in (("upstream",plain),("plural",plural)):
            ids=set(re.findall(r"^\s*\{ 0x([0-9a-f]{16})ULL,",(output/f"{locale}_{suffix}_ids.inc").read_text(),re.M))
            assert ids==expected,(locale,suffix,len(ids),len(expected))
print(f"{len(languages)} complete locale packs: {len(plain)} plain and {len(plural)} plural IDs each.")
