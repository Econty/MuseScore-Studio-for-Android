#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
import argparse
import json
import shutil
import sys
import subprocess
import xml.etree.ElementTree as ET
import zipfile
from pathlib import Path


root = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser()
parser.add_argument("assets", type=Path)
parser.add_argument("--bundle-locales", action="store_true",
                    help="Developer/test only: include every staged locale pack")
args = parser.parse_args()
assets = args.assets
engraving = root / 'src/engraving'
resources = [engraving / 'engraving.qrc', *sorted((engraving / 'data/fonts').glob('fonts_*.qrc'))]
files = {
    'examples/Amazing Grace.mscz': root / 'demos/Amazing_grace.mscz',
    'fonts/NotoSans-Regular.ttf': root / 'ports/android/fonts/NotoSans-Regular.ttf',
    'fonts/NotoSans-Bold.ttf': root / 'ports/android/fonts/NotoSans-Bold.ttf',
    'fonts/MusescoreIcon.ttf': root / 'src/framework/ui/data/MusescoreIcon.ttf',
    'branding/splash_brand.png': root / 'ports/android/branding/splash_brand.png',
    'branding/splash_brand_light.png': root / 'ports/android/branding/splash_brand_light.png',
    'branding/splash_github.png': root / 'ports/android/branding/splash_github.png',
}
startup_dir = root / 'ports/android/branding/startup'
default_atlas = startup_dir / 'en.png'
default_atlas_bytes = default_atlas.read_bytes()
for atlas in startup_dir.glob('*.png'):
    # The renderer already falls back to en.png for a missing locale atlas.
    # Skip only byte-identical aliases, not distinct translations.
    if atlas != default_atlas and atlas.read_bytes() == default_atlas_bytes:
        (assets / 'branding/startup' / atlas.name).unlink(missing_ok=True)
        continue
    files[f'branding/startup/{atlas.name}'] = atlas
for wallpaper in (root / 'share/wallpapers').glob('*.png'):
    files[f'wallpapers/{wallpaper.name}'] = wallpaper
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
templates_root = root / 'share/templates'
templates = {}
catalog = []
for group in json.loads((templates_root / 'categories.json').read_text(encoding='utf-8')):
    for entry in group['files']:
        score = Path(entry)
        name = score.stem.split('-', 1)[1].replace('_', ' ')
        path = Path('templates', score.with_suffix('.mscz')).as_posix()
        templates[path] = (templates_root / score).parent
        catalog.append(f'{group["title"]}\t{name}\t{path}\n')

(assets / 'templates/catalog.tsv').parent.mkdir(parents=True, exist_ok=True)
(assets / 'templates/catalog.tsv').write_text(''.join(catalog), encoding='utf-8')
for name, source in templates.items():
    target = assets / name
    target.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(target, 'w', compression=zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
        for path in sorted(source.rglob('*')):
            if path.is_file():
                archive.write(path, path.relative_to(source).as_posix())
(assets / 'engraving-assets.txt').write_text(
    ''.join(f'{name}\n' for name in sorted(files.keys() | templates.keys() | {'templates/catalog.tsv'}) if not name.startswith('branding/startup/')), encoding='utf-8')

notices = {
    'Wallpapers.txt': root / 'share/wallpapers/COPYRIGHT',
    'NotoSans-OFL.txt': root / 'ports/android/fonts/OFL.txt',
    'Octicons-MIT.txt': root / 'ports/android/branding/splash_github_LICENSE.txt',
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

# Production contains only source-language English. The remaining compatible packs
# are distributed separately by the common package manager. A test build can
# opt in to the full catalog, including incomplete locales for language QA.
if args.bundle_locales:
    subprocess.run([sys.executable, str(root / "ports/android/localization/stage_language_packs.py"), str(assets)], check=True)
else:
    for old_pack in (assets / "localization").glob("*.mlp"):
        old_pack.unlink()
