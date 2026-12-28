# MuseScore Studio for Android – Free Sheet Music Editor

![MuseScore Studio](share/icons/musescore_logo_full.png)

An independent, open-source community port of **MuseScore Studio 4.7.7** for Android phones and tablets, with a Linux build for development and testing. Create, edit, play back and export sheet music directly on Android. The port uses the MuseScore engraving engine and a touch-oriented native C++20 / OpenGL ES interface, without Qt, Wine or a Linux container on Android.

[![Download Android APK](https://img.shields.io/badge/Download-Android%20APK-green?logo=android)](https://github.com/Econty/MuseScore-Studio-for-Android/releases/latest)
[![License: GPL v3](https://img.shields.io/badge/License-GPL%20v3-blue.svg)](https://www.gnu.org/licenses/gpl-3.0.en.html)

## Download MuseScore Studio for Android

**Latest public release: v2026.12.63.** The upcoming v2026.12.64 is being tested and is not published yet.

- **[v2026.12.63 – Android APK and Linux x86-64 archive](https://github.com/Econty/MuseScore-Studio-for-Android/releases/tag/v2026.12.63)** — Android 11 or later, arm64-v8a; Linux runs the same native editor.
- **[Download Android APK v2026.12.63 (Google Drive)](https://drive.google.com/file/d/1F6wixsT9ABTB6UL7AkEmwmUFsGqZNFII/view?usp=drivesdk)** · **[Download Linux x86-64 archive (Google Drive)](https://drive.google.com/file/d/1rQWYXO-dZkWJEqphdQJ2Z9UQyLeAeV9-/view?usp=drivesdk)**
- [English release notes](ports/android/releases/v2026.12.63.md) · [Русское описание выпуска](ports/android/releases/v2026.12.63.ru.md)
- [Screenshots and interface comparison](ports/android/INTERFACE_PARITY.md)
- [Android features and build instructions](ports/android/README.md) · [Porting checklist](ports/android/PORTING_CHECKLIST.md) · [Документация на русском](ports/android/README.ru.md)

Both release assets are published on GitHub and mirrored on Google Drive; their SHA-256 checksums match the verified builds. See the release notes for exact artifact checksums and the Android signing certificate. Download the APK from the release page and install it on a supported Android device. This is an unofficial community port, not the MuseScore.com mobile app. Back up important scores before trying new versions; Android hardware testing and desktop feature parity are still in progress.

![MuseScore Studio for Android and Linux – SATB score, note input and palettes](ports/android/docs/release63/score.png)

*English-language editor screenshot captured using the Linux build of v2026.12.63, which shares the APK's native C++/OpenGL ES UI. It is not a photograph of an Android device.*

**What changed in v2026.12.63:** 175 previously missing inspector/style property IDs accounted for; 1,716 palette cells tested; graphical palette dragging with a placement magnifier; multi-line instrument names; desktop-inspired staff/part properties; floating windows constrained to the editing workspace. See the [comparison and validation report](ports/android/INTERFACE_PARITY.md). This is an independent port, not complete desktop or service parity.

## Next update: v2026.12.64 (development preview)

The development branch adds an interactive native ribbon splash with original synthesized string sounds, a portrait **Sight-reading mode** with floating auto-hiding playback controls and live listening tempo, more touch-friendly movable panels, a dedicated **Score Controls Toolbar**, and live score-engine previews of palette drops.

- [New English screenshot gallery](ports/android/docs/release64/README.md)
- [English draft changelog](ports/android/releases/v2026.12.64.md) · [Проект списка изменений](ports/android/releases/v2026.12.64.ru.md)
- [Release readiness and device-test checklist](ports/android/RELEASE_CHECKLIST.md) · [Чек-лист выпуска](ports/android/RELEASE_CHECKLIST.ru.md)

The maintainer's signed Android test APK has been built and checked structurally. The Linux interface and regression suites have been exercised. Physical Android verification is in progress; final v2026.12.64 public downloads are not available yet.

## What you can do on Android

- Create and edit scores with touch note entry, multiple voices, articulations and dynamics.
- Open and save MSCZ and MSCX files; import MusicXML, MIDI and other documented score formats.
- Play back scores, adjust individual parts in the mixer and work with linked instrument parts.
- Export scores to PDF and images, or to MIDI and supported audio formats.
- Open locally stored scores offline and use a physical keyboard if desired.

For the current limitations and tested workflows, see the [Android documentation](ports/android/README.md) and the release notes. To report an Android-port bug, use [this repository's issue tracker](https://github.com/Econty/MuseScore-Studio-for-Android/issues) and include your device model, Android version, app version and steps to reproduce.

### MuseScore Studio для Android

Неофициальный бесплатный порт редактора нот MuseScore Studio для Android. Позволяет создавать, редактировать, воспроизводить и экспортировать партитуры на телефоне или планшете. [Скачать APK для Android и сборку Linux](https://github.com/Econty/MuseScore-Studio-for-Android/releases/tag/v2026.12.63) · [Документация на русском](ports/android/README.ru.md).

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
