# MuseScore Studio for Android – Free Sheet Music Editor

![MuseScore Studio](share/icons/musescore_logo_full.png)

An independent, open-source community port of **MuseScore Studio 4.7.8** for Android phones and tablets, with a Linux build for development and testing. Create, edit, play back and export sheet music directly on Android. The port uses the MuseScore engraving engine and a touch-oriented native C++20 / OpenGL ES interface, without Qt, Wine or a Linux container on Android.

[![Download Android APK](https://img.shields.io/badge/Download-Android%20APK-green?logo=android)](https://github.com/Econty/MuseScore-Studio-for-Android/releases/latest)
[![License: GPL v3](https://img.shields.io/badge/License-GPL%20v3-blue.svg)](https://www.gnu.org/licenses/gpl-3.0.en.html)

## Download MuseScore Studio for Android

**Release v2027.01.01 — The Keyboard & Mouse Update**

- **[Download Android APK (ARM64, Android 11+)](https://github.com/Econty/MuseScore-Studio-for-Android/releases/download/v2027.01.01/MuseScore-Android-v2027.01.01-arm64-v8a.apk)** · **[Download Linux x86-64 archive](https://github.com/Econty/MuseScore-Studio-for-Android/releases/download/v2027.01.01/MuseScore-Linux-v2027.01.01-x86_64.tar.gz)** (APK 16.54 MB · Linux 17.51 MB)
- [GitHub release](https://github.com/Econty/MuseScore-Studio-for-Android/releases/tag/v2027.01.01) · [English release notes](ports/android/releases/v2027.01.01.md) · [Описание выпуска на русском](ports/android/releases/v2027.01.01.ru.md)
- [v67 English interface screenshots](ports/android/docs/release67/README.md) · [Light and dark splash screenshots](ports/android/docs/release65/README.md) · [Previous release interface gallery](ports/android/docs/release64/README.md)
- [Android features and build instructions](ports/android/README.md) · [Porting checklist](ports/android/PORTING_CHECKLIST.md) · [Документация на русском](ports/android/README.ru.md)

This is an unofficial community port, not the MuseScore.com mobile app. Back up important scores before installing or updating. Linux native-interface testing and Android package checks do not establish complete physical Android device compatibility. Consult the release checklist and known limitations. The separate Windows preview remains on v2026.12.63.

![MuseScore Studio for Android and Linux — interactive ribbon splash](ports/android/docs/release64/splash-animation.gif)

## v2027.01.01 — The Keyboard & Mouse Update

Desktop-oriented keyboard and mouse editing, 271 of 274 upstream action IDs mapped and 314 binding records, editable shortcut preferences, clipboard and exact range selection, simultaneous touch pan/pinch, a revised new-score workflow, compact Home gallery and Components manager. All 59 targeted Linux mouse checks passed; physical Android keyboard, mouse and stylus testing remains open. 45 downloadable language packs plus bundled English (new Scottish Gaelic and Vietnamese). [Full release notes](ports/android/releases/v2027.01.01.md).

## Previous release v2026.12.68 — New Year's Workspace & Performance Update

The final release of 2026 improves large-score performance, touch guitar/TAB input, Android file associations and immersive workspace behavior. Adaptive display-cutout layout is now the default; existing saved choices are retained. 43 downloadable language packs plus bundled English, and corrected download progress. [Full release notes](ports/android/releases/v2026.12.68.md). Happy New Year 2027!

## Previous release v2026.12.67.1 — Workspace & Navigator Hotfix

Free-floating windows on all four edges, responsive Navigator grid, unified playback grip and live interface-scale preview. [Hotfix notes](ports/android/releases/v2026.12.67.1.md). Existing v67 packages are unchanged.

## Previous release v2026.12.67
- Updated MuseScore Studio 4.7.8 engraving engine.
- Six native audio effects with rotary controls and three expertise modes, category-based mixer, colored meters and optional VST3 host for authorized compatible modules.
- AAC, MNX, BRF and MP4 export, including instant full-page-width camera cuts and batch audio export.
- 37 complete downloadable locale variants; Russian is optional, English source is bundled.
- Compact touch toolbars, optional paper rounding and improved on-screen keyboard handling.
- [All 33 improvements](ports/android/releases/v2026.12.67.md).

## Previous release v2026.12.66
- Free-floating panels can move outside the screen without resizing; magnetic docking remains.
- Optional Disable all animations and outline-only window dragging for E-Ink, with a static startup image and real progress.
- Centered scores, adaptive learning thumbnails, a playback follow switch and consistent controls.
- 34 populated locale catalogs including regional variants, with 33 optional language packs.
- [All 17 improvements](ports/android/releases/v2026.12.66.md).

## Previous release v2026.12.65: The International Update

- **31 complete locale catalogs across 25 distinct languages**, including regional variants; 30 optional language packs in the unified downloads center.
- Sound libraries and translations now have a shared searchable downloader with multi-selection, real byte progress, pause/resume and verified installation/removal.
- 24 improvements and fixes, including a real startup progress indicator, refined branded launch cards, rounded menu/window animation and cached video lesson thumbnails.
- [All 24 changes and complete language list](ports/android/releases/v2026.12.65.md).

## Previous release v2026.12.64

- Interactive native 220-ribbon splash, following the selected light/dark/high-contrast theme, cinematic curved departures with seamless editor reveal, and synthesized pentatonic string sounds.
- Portrait **Sight-reading mode** with vertical/horizontal scrolling, pinch zoom, note-to-playback seeking, 3.5-second auto-hiding controls and 25–200% live playback tempo.
- Unified rounded surfaces, capsule scrollbars, floating-window resize highlighting, six-dot grips, dedicated **Score Controls Toolbar**, magnetic grid and touch gestures which prevent accidental score edits.
- Live score-engine previews when dropping elements from the palette, including the real graphic and magnifier.
- Fixes for theme-independent recent-score thumbnails and missing text after browser return, with physical Android retesting still open.

![MuseScore Studio — score editor](ports/android/docs/release64/score.png)

*English-language native Linux interface capture, sharing its C++/OpenGL ES UI with the Android target; not a physical Android screenshot.*

[Release and device-test checklist](ports/android/RELEASE_CHECKLIST.md) · [Чек-лист выпуска](ports/android/RELEASE_CHECKLIST.ru.md) · [Desktop comparison and earlier v63 verification](ports/android/INTERFACE_PARITY.md)

## What you can do on Android

- Create and edit scores with touch note entry, multiple voices, articulations and dynamics.
- Open and save MSCZ and MSCX files; import MusicXML, MIDI and other documented score formats.
- Play back scores, adjust individual parts in the mixer and work with linked instrument parts.
- Export scores to PDF and images, or to MIDI and supported audio formats.
- Open locally stored scores offline and use a physical keyboard if desired.

For the current limitations and tested workflows, see the [Android documentation](ports/android/README.md) and the release notes. To report an Android-port bug, use [this repository's issue tracker](https://github.com/Econty/MuseScore-Studio-for-Android/issues) and include your device model, Android version, app version and steps to reproduce.

### MuseScore Studio для Android

Неофициальный бесплатный порт редактора нот MuseScore Studio для Android. Позволяет создавать, редактировать, воспроизводить и экспортировать партитуры на телефоне или планшете. [Скачать APK для Android и сборку Linux](https://github.com/Econty/MuseScore-Studio-for-Android/releases/tag/v2026.12.65) · [Документация на русском](ports/android/README.ru.md).

## About the upstream MuseScore Studio project

MuseScore Studio is free and open-source music notation software. This independent community port is based on the [upstream MuseScore Studio project](https://github.com/musescore/MuseScore). The following upstream feature and build information is retained for reference; Android-specific support and build steps are documented above.

[![Upstream test coverage](https://s3.us-east-1.amazonaws.com/extensions.musescore.org/test/code_coverage/coverage_badge.svg?)](https://github.com/musescore/MuseScore/actions/workflows/check_unit_tests.yml)

### Upstream features

- WYSIWYG design, notes are entered on a "virtual notepaper"
- TrueType font(s) for printing & display allows for high quality scaling to all sizes
- Easy & fast note entry
- Many editing functions
- MusicXML import/export
- MIDI (SMF) import/export
- MEI import/export
- MuseData import
- MIDI input for note entry
- Integrated sequencer and software synthesizer to play the score
- Print or create PDF files

### More upstream information

- [MuseScore Homepage](https://musescore.org)
- [MuseScore Git workflow instructions](https://musescore.org/en/developers-handbook/git-workflow)
- [How to compile MuseScore?](https://github.com/musescore/MuseScore/wiki/Set-up-developer-environment)

## License

MuseScore Studio is licensed under GPL version 3.0. See [license file](https://github.com/musescore/MuseScore/blob/master/LICENSE.txt) in the same directory.

## Packages

See [Code Structure on Wiki](https://github.com/musescore/MuseScore/wiki/CodeStructure)

## Building upstream desktop MuseScore Studio

**Read the [Compilation section](https://github.com/musescore/MuseScore/wiki/Set-up-developer-environment) of the [MuseScore Wiki](https://github.com/musescore/MuseScore/wiki) for a complete build walkthrough and a list of dependencies.**

### Getting sources

If using git to download repo of entire code history, type:

    git clone https://github.com/musescore/MuseScore.git
    cd MuseScore

Otherwise, you can just download the latest source release tarball from the [Releases page](https://github.com/musescore/MuseScore/releases), and then from your download directory type:

    tar xzf MuseScore-x.x.x.tar.gz
    cd MuseScore-x.x.x

### Release Build

To compile MuseScore Studio for release, type:

    cmake -P build.cmake -DCMAKE_BUILD_TYPE=Release

If something goes wrong, append the word "clean" to the above command to delete the build subdirectory:

    cmake -P build.cmake -DCMAKE_BUILD_TYPE=Release clean

Then try running the first command again.

### Running

To start MuseScore Studio, type:

    cmake -P build.cmake -DCMAKE_BUILD_TYPE=Release run

Or run the compiled executable directly.

### Debug Build

A debug version can be built and run by replacing `-DCMAKE_BUILD_TYPE=Release`
with `-DCMAKE_BUILD_TYPE=Debug` in the above commands.

If you omit the `-DCMAKE_BUILD_TYPE` option entirely then `RelWithDebInfo` is
used by default, as it provides a useful compromise between Release and Debug.

### Testing

See the [Unit tests section](https://github.com/musescore/MuseScore/wiki/Unit-tests) of the [MuseScore Wiki](https://github.com/musescore/MuseScore/wiki) for instructions on how to run the test suite.

### Code Formatting

Run `./hooks/install.sh` to install a pre-commit hook that will format your staged files. Requires that you install `uncrustify`.

If you have problems, please report them. To uninstall, run `./hooks/uninstall.sh`.
