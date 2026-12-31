#!/usr/bin/env python3
"""Static regression for Android score VIEW associations. Not a device resolver test."""
from pathlib import Path
from xml.etree import ElementTree as ET
from urllib.parse import unquote, urlsplit
import re

port = Path(__file__).resolve().parents[1]
ns = "{http://schemas.android.com/apk/res/android}"
activity = ET.parse(port / "AndroidManifest.xml").find("./application/activity")
assert activity is not None
assert activity.get(ns + "launchMode") == "singleTask"
filters = []
for intent_filter in activity.findall("intent-filter"):
    if not any(action.get(ns + "name") == "android.intent.action.VIEW" for action in intent_filter.findall("action")):
        continue
    assert any(category.get(ns + "name") == "android.intent.category.DEFAULT" for category in intent_filter.findall("category"))
    data = intent_filter.findall("data")
    values = lambda key: {element.get(ns + key) for element in data if element.get(ns + key) is not None}
    schemes, types = values("scheme"), values("mimeType")
    suffixes, patterns, hosts = values("pathSuffix"), values("pathPattern"), values("host")
    assert schemes == {"content", "file"}
    assert not any("*" in mime for mime in types)
    if types & {"application/octet-stream", "application/zip", "application/xml", "text/plain"} or not types:
        assert suffixes and patterns and hosts == {"*"}
    assert ".xml" not in suffixes  # generic XML != MusicXML
    filters.append((schemes, types, suffixes, patterns))

def matched(uri, mime, api=31):
    parsed = urlsplit(uri)
    path = unquote(parsed.path)
    for schemes, types, suffixes, patterns in filters:
        if parsed.scheme not in schemes or (mime not in types if types else mime is not None):
            continue
        if not suffixes and not patterns:
            return True
        if api >= 31 and any(path.endswith(suffix) for suffix in suffixes):
            return True
        # This checks our generated simple-glob pattern shapes, not Android's
        # proprietary PackageManager/chooser policy. API 30 uses pathPattern.
        if any(re.fullmatch(pattern.replace("\\\\", "\\"), path) for pattern in patterns):
            return True
    return False

for api in (30, 31, 35):
    for suffix in ("mscz", "mscx", "musicxml", "mxl", "mid", "midi"):
        assert matched("content://provider/document/score." + suffix, "application/octet-stream", api)
        assert matched("content://provider/document/score.backup." + suffix.upper(), "application/octet-stream", api)
        assert matched("file:///storage/score." + suffix, None, api)
    assert matched("content://downloads/1234", "application/vnd.musescore.mscz", api)
    assert matched("content://downloads/1234", "application/vnd.recordare.musicxml+xml", api)
    assert matched("content://downloads/1234", "application/vnd.recordare.musicxml+zip", api)
    assert matched("content://provider/score.mscz", "application/zip", api)
    assert not matched("content://downloads/1234", "application/octet-stream", api)
    assert not matched("content://provider/archive.zip", "application/zip", api)
    assert not matched("content://provider/data.xml", "application/xml", api)
    assert not matched("content://provider/readme.txt", "text/plain", api)
    assert not matched("https://example.com/score.mscz", "application/vnd.musescore.mscz", api)

java = (port / "java/org/musescore/studio/androidport/FileActivity.java").read_text()
native = (port / "app/native_activity.cpp").read_text()
assert "Intent.ACTION_VIEW.equals(intent.getAction())" in java
assert "setIntent(intent);" in java and "onExternalScore(nativeHandle, intent);" in java
assert '"launchScoreUri", "()Landroid/net/Uri;"' in native
assert '"onExternalScore"), const_cast<char*>("(JLandroid/content/Intent;)V")' in native
assert "m_externalDocument.reset();" in native and "openDocument(Action::OpenScore);" in native
print("Score VIEW declarations, restricted generic MIME paths, cold/warm JNI wiring: static PASS.")
