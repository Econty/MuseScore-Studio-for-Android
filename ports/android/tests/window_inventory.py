#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Check the window registration paths, independently of the GPU capture tests."""
from pathlib import Path
import re

app = Path(__file__).resolve().parents[1] / 'app'
source = (app / 'native_activity.cpp').read_text()
deck = (app / 'panel_deck.cpp').read_text()
panel_enum = (app / 'panel_placement.h').read_text().split('enum class Panel : size_t {')[1].split('Count')[0]
panels = re.findall(r'\w+', panel_enum)
assert 'case Animation::Closing: closeFrame(frame, elapsed)' in deck
for name in panels:
    assert f'Panel::{name}' in source, name

# Child editors (e.g. Style and Page Settings) share a dismissal action.
layers = source.split('std::optional<Action> dismissAction() const')[1].split('};')[0]
actions = set(re.findall(r'Action::(\w+)', layers))
inline = {'InlineDone'}
assert 'key = Action::InlineDone;' in source
registered = set(re.findall(r'dialogBounds\(\w+, Action::(\w+)', source))
for match in re.finditer(r'const(?:expr)? (?:Action|auto) close = ([^;]+);', source):
    if re.search(r'dialogBounds\(\w+, close,', source[match.end():match.end() + 250]):
        registered.update(re.findall(r'Action::(\w+)', match[1]))
assert registered == actions - inline, (actions - inline - registered, registered - actions)
assert 'm_visibleDialogs.insert(dialogKey(close))' in source
assert 'PanelDeck::closeFrame(frame, now - outgoing.start)' in source
assert 'animateDialogClose(painter, size, now)' in source

# Score context and application menus have their own reveal/withdraw transition.
assert 'activate(Action::Menu, int(Menu::ScoreContext))' in source
assert 'transitionMenu(painter, 0, m_menu' in source
assert 'transitionMenu(painter, 1,' in source
print(f'{len(panels)} panels:', ', '.join(panels))
print(f'{len(registered)} dialog actions:', ', '.join(sorted(registered)))
print('Inline editor, top-level and context menus, submenus')

# The workspace panel title and the customization dialog use different capitalization.
toolbar = (app / 'editor_controls.cpp').read_text().split('std::to_array<ToolbarItem>({')[1].split('});')[0]
titles = set(re.findall(r'u"([^"]+)"', toolbar))
titles.update({'Note Input Toolbar', 'Customize Note Input Toolbar…', 'Customize note input toolbar',
               'Select', 'Edit score', 'Single selection', 'Add or remove items', 'Range of measures and staves'})
translations = (app / 'interface_ru.inc').read_text()
keys = re.findall(r'^    \{ u"(.+?)", u".+" \},', translations, re.MULTILINE)
assert keys == sorted(set(keys)), 'Russian translation keys must be unique and sorted for binary search'
assert titles and not titles.difference(keys), titles.difference(keys)
print(f'{len(titles)} toolbar labels and commands have Russian translations')

# The tab/status surfaces are drawn with one primitive, not individually
# filled or underlined rectangular tabs. Fixed strip backgrounds stay square.
for start, stop in [('void renderPartTabs(', 'std::vector<EditorMenuChoice> currentMenuChoices('),
                    ('void renderFooter(', 'void renderMixer('),
                    ('void renderPanelDeck(', 'void paintPanelContent('),
                    ('void renderHeader(', 'void renderPublishToolbar(')]:
    assert 'windowTheme::segmentedSurface(' in source.split(start, 1)[1].split(stop, 1)[0], start
for name in ['home_screen.cpp', 'inspector_panel.cpp', 'catalog_picker.cpp', 'layout_dialog.cpp']:
    assert 'windowTheme::segmentedSurface(' in (app / name).read_text(), name
print('Dock tabs, score tabs, status controls, navigation and inspector/dialog tabs share segmentedSurface')

# Every remaining direct rectangle is an intentional non-widget exception.
import runpy
runpy.run_path(str(Path(__file__).with_name('ui_rect_audit.py')))
