#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
import json
from pathlib import Path
import import_catalogs as catalogs
rows=catalogs.read_map()
stats={}
for path in sorted(catalogs.CATALOG.glob("musescore_*.ts")):
    locale=path.stem.removeprefix("musescore_")
    if locale=="en":continue
    _,original,plural,_,missing=catalogs.collect_locale(rows,locale)
    draft_file=catalogs.PORT/"localization"/"drafts"/f"{locale}.json"
    draft=json.loads(draft_file.read_text())if draft_file.exists()else {"original":{},"plural":{},"port":{}}
    missing_port={r["id"] for r in missing}
    stats[locale]={"original_missing":sum(not x for x in original.values()),"plural_missing":sum(not x for x in plural.values()),"port_missing":len(missing),
                   "drafts":sum(k in original and not original[k] for k in draft["original"])+sum(k in plural and not plural[k] for k in draft["plural"])+sum(k in missing_port for k in draft["port"])}
(catalogs.PORT/"localization"/"translation-coverage.json").write_text(json.dumps(stats,ensure_ascii=False,indent=2)+"\n")
print({k:sum(v[k] for v in stats.values())for k in next(iter(stats.values()))})
print("Russian",stats["ru"],"French",stats["fr"])
