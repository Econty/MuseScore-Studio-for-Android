#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
import shutil
import sys
import xml.etree.ElementTree as ET
import zipfile
from pathlib import Path


root = Path(__file__).resolve().parents[2]
assets = Path(sys.argv[1])
engraving = root / 'src/engraving'
resources = [engraving / 'engraving.qrc', *sorted((engraving / 'data/fonts').glob('fonts_*.qrc'))]
files = {
    'examples/Amazing Grace.mscz': root / 'demos/Amazing_grace.mscz',
    'fonts/MusescoreIcon.ttf': root / 'src/framework/ui/data/MusescoreIcon.ttf',
}
for resource in resources:
    for group in ET.parse(resource).getroot().findall('qresource'):
        prefix = group.get('prefix', '/').strip('/')
        for entry in group.findall('file'):
            name = Path(prefix, entry.get('alias', entry.text))
            if name.is_absolute() or '..' in name.parts:
                raise ValueError(f'Invalid asset path {name} in {resource}')
            files[name.as_posix()] = resource.parent / entry.text
for name, source in files.items():
    target = assets / name
    target.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source, target)
templates = {
    'templates/Treble Clef.mscz': root / 'share/templates/01-General/01-Treble_Clef',
    'templates/Piano.mscz': root / 'share/templates/04-Solo/04-Piano',
}
for name, source in templates.items():
    target = assets / name
    target.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(target, 'w', compression=zipfile.ZIP_DEFLATED) as archive:
        for path in sorted(source.rglob('*')):
            if path.is_file():
                archive.write(path, path.relative_to(source).as_posix())
(assets / 'engraving-assets.txt').write_text(''.join(f'{name}\n' for name in sorted(files.keys() | templates.keys())), encoding='utf-8')

notices = {
    'MuseScore.txt': root / 'LICENSE.txt',
    'MuseScore-fonts.md': root / 'fonts/README.md',
}
for font_file in (root / 'fonts').glob('*/*'):
    if font_file.name in {'LICENSE', 'LICENSE.txt', 'OFL.txt', 'readme.txt'}:
        notices[f'{font_file.parent.name}-{font_file.name}'] = font_file
for name, source in notices.items():
    target = assets / 'notices' / name
    target.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source, target)
