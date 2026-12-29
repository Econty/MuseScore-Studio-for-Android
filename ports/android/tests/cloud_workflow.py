#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Verify explicit browser and file-picker account workflow wiring."""
from pathlib import Path

port = Path(__file__).resolve().parents[1]
app = port / "app"
source = (app / "native_activity.cpp").read_text()
home = (app / "home_screen.cpp").read_text()
header = (app / "home_screen.h").read_text()
actions = (app / "editor_controls.h").read_text()
assert "HomeCloud, CloudAccountWebsite" in actions
assert "Tab { Recent, Library, Help, Cloud }" in header
assert "action == Action::HomeCloud ? HomeScreen::Tab::Cloud" in source
account = source.split("case Action::CloudAccountWebsite:", 1)[1].split("case Action::", 1)[0]
assert 'openWebPage(m_activity, "https://musescore.com/my-scores")' in account
assert account.count("openWebPage(") == 1
assert 'case Action::OpenScore:' in source
assert 'requestFile(FileRequest::Open, DocumentPicker::Open)' in source
assert 'case Action::SaveCopy: chooseSaveLocation(FileRequest::SaveCopy);' in source
assert 'requestFile(request, DocumentPicker::Create, scoreMime' in source
body = home.split("if (cloud) {", 1)[1].split("const double toolbar", 1)[0]
assert "Action::CloudAccountWebsite, true" in body
assert "Action::OpenScore, scoreOperationsAvailable" in body
assert "Action::SaveCopy, scoreOperationsAvailable && scoreAvailable" in body
assert "Native MuseScore.com sign-in and automatic score synchronization are not available" in body
assert "scoreAvailable" in header
assert "openWebPage(" not in home  # drawing the page never initiates network activity
assert "desktop.musescore.com" not in body  # do not use private desktop API
assert 'uiText(u"Cloud scores")' in home
assert '{ u"Cloud scores", u"Облачные партитуры" }' in (app / "interface_ru.inc").read_text()
assert (port / "CLOUD_ACCOUNT.md").is_file()
print("Cloud workflow: explicit browser account action, open/save provider actions, honest limitations, English/Russian")
