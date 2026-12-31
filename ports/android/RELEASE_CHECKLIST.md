# Release checklist · v2026.12.68

- [x] Adaptive mode defaults to 0 for fresh / pre-v14 preferences; explicitly saved modes 0/1/2 preserved, invalid data falls back safely.
- [x] Actual production APK 16,452,472 bytes, SHA-256 `cbd381bf45b8dc87c4ad28c4552f19ebc8f566b70a6d98d2fb633b314a4fd2ec`; versionCode 202612680, release cert and lineage identical to v67.1, 16 KB alignment, DEX/ELF/ZIP CRC and exact 32-font roundtrip.
- [x] Linux archive 17,219,925 bytes, SHA-256 `827527ed1e5187d2076ad2d35be0ec6ff9aa8f46488dfc44fec5d7e9847ba476`; extracted launch, GL recreation, production build without test fixtures, legacy profile preserved.
- [x] 43 current language packages, 17 sound packages and one authorized Gain test plug-in in catalogs; C++ decoder, hash, stable IDs and corrupt/wrong-schema rejection passed for 43 packs. RU/FR/EL runtime lookup passed.
- [x] 25 actual Linux GUI regression cases (Test4) plus Test5 targeted aggregate download progress and synthetic moving cutout/system bar cases.
- [x] Authentic test-interface GIF and bilingual New Year release notes.
- [ ] Physical Android installation/update and device-specific cutout/navigation/file association confirmation.
- [ ] Public release assets and current package URLs verified after publication.

---

# Release checklist · v2026.12.67.1

## Hotfix validation
- [x] Four-edge floating windows and magnetic docking; shared playback grip and single transport ownership.
- [x] Actual 112-frame Linux GLES regression: Navigator on all four edges, responsive grid, scale preview and reduced-motion behavior.
- [x] 420 thumbnail geometry combinations; rendered page margins 6/6/6 and optical caption centering within one pixel on every dock side.
- [x] Android release APK 18,333,830 bytes, SHA-256 `8f0ec5ef0c260520d4f96014db044658859f6501b7dd706f0bfb68cc0de2e5aa`; existing release certificate, versionCode 202612671, zipalign and ZIP CRC checks passed.
- [x] Linux production archive 17,200,811 bytes, SHA-256 `82752c7df59ad25a5619faf2a413e29262798f7da754506c60d90d3e50caca8d`; fixture disabled, no embedded RUNPATH, shared libraries resolved, packaged example opened with 2 pages.
- [x] Existing v67 downloadable package catalogs unchanged; no unfinished locales included.
- [ ] Installation and upgrade of this exact APK on a physical Android device.
- [ ] GitHub release asset and source tag verification after publication.

---

# Release checklist · v2026.12.67

## v67 pre-release validation
- [x] MuseScore Studio 4.7.8 engraving engine; 39 distinct Linux native regression targets passed after correcting test fixtures.
- [x] Actual native mixer/cascade, all six effects, E-Ink docking, keyboard avoidance simulation, optional rounded paper, export formats, and three real 1080p H.264/AAC video exports with discrete camera cuts.
- [x] 70 language binaries decoded; 37 complete downloadable variants, 14,828 stable IDs per variant, fingerprint `f337dc0294c5b010`; every release package checked for required records, plurals, CRC, size and SHA-256. English source bundled; Russian optional.
- [x] Private ARM64 test APK 18,756,147 bytes; native VST3 Gain and keyboard verified on user device. Debug test package is not the final release.
- [x] Linux archive 17,201,380 bytes, SHA-256 `b4c06678a60f180c1367bb12f08dcacf5cec1d576c905eb8643266d4ea238636`; full rebuild, launch, score smoke and GL-context recreation, fixture-free.
- [x] Native three-edge navigator touch docking and unified required-package manager, cancellation and playback resume verified.
- [x] Production APK 18,325,638 bytes, SHA-256 `29bf321cf4620c69648c611f85b7ec41230c6e33a4f8220e34337746cedf51a1`; ARM64, 16 KiB ELF alignment, compressed native library, no debug mode or bundled optional packs.
- [x] Verified v3 release signature and certificate matching v66, manifest/ZIP alignment passed.
- [ ] Installation/update and launch of this exact final APK on physical Android.
- [x] 82-frame real interface GIF including test VST3 Gain, bilingual notes with 33 improvements.
- [ ] Immutable package catalog publication and published release asset verification.

---

# Release checklist · v2026.12.66

## v66 release validation
- [x] 34 populated locale catalogs and 33 optional packs, 14,642 ordered records, new fingerprint and per-package SHA-256/CRC.
- [x] Host shared window/gesture tests, static splash geometry, outline-only drag target and syntax checks.
- [x] Integrated Linux editor and gesture/framebuffer tests, actual GIF, smoke and archive start.
- [x] Compact Android APK build, signature/lineage, 16 KiB ELF alignment, ZIP structure and manifest check.
  - APK: 18,354,227 bytes; SHA-256 `850063e330c123db432c101d1935e3691a59642e8b8bec6a55c2b7ed9f915be6`; same certificate as v65.
  - Linux: 17,285,043 bytes; SHA-256 `d9bd6b7d01b0098dc3addccc6d1bd275ce90a1058414d47595bbd26ac40c786a`.
- [x] Maintainer confirmed installation, launch, sound and language downloads on his physical Android device.
- [ ] Broader physical Android and e-paper testing, including gestures, upgrades on other devices and refresh behavior.
- [x] [Release published](https://github.com/Econty/MuseScore-Studio-for-Android/releases/tag/v2026.12.66); downloaded and SHA-256 verified APK, Linux, GIF and all 50 server packages.

---

# Release checklist · v2026.12.64

[Russian checklist and previous release evidence](RELEASE_CHECKLIST.ru.md) · [Changelog](releases/v2026.12.64.md) · [General porting checklist](PORTING_CHECKLIST.md) · [Release v2026.12.64](https://github.com/Econty/MuseScore-Studio-for-Android/releases/tag/v2026.12.64)

The maintainer authorized the main v2026.12.64 release of Android APK and Linux archive. Test1 device testing revealed inverted recent-score thumbnails and missing interface text when returning from a splash browser link; native Linux tests cover the fixes. Physical Android retesting of the final APK is outstanding. Windows Preview is not included in this release.

## Verified native-interface work

| Area | Completed | Still required |
| --- | --- | --- |
| Splash | Native OpenGL ES scene, 220 departures preserving real fan edges, 2× idle width, fixed arc-length travel, opaque rear bands, fine foreground/late ribbons, 3.5× camera push-in and 1.2× speed. `android_splash_scene_test`, `android_splash_audio_test`, Linux rendered transition, generated plucked-string pitches and audio-context release passed; updated chain-path, depth-dependent widths and zoom tests; distinct seeded replays, continuous spline tangents, theme color contrast and Linux light/dark/high-contrast rendering passed. | Android startup, sound focus, lifecycle, system reduced motion and performance. |
| Read-only reading mode | `android_reader_page_layout_test` and native portrait-shaped SDL viewport; two scroll axes, fit, tap-to-seek during playback/pause, 3.5 s overlay hide, safe hidden-control first touch, held slider, live tempo 50→100% while playing and 105% paused. `android_openal_seek_test` passed (null audio output). | Android orientation, system bars/screen awake, actual pinch/swipe, audio, rotate/resize, accessibility and controller/hardware testing. |
| Window gestures and navigation | `android_window_gestures_test` and real SDL render tested double-tap closing, 230 ms border hold, accent resize feedback, six Layout glyphs, nested Back, grip detaching/returning. | Real single/multi-touch, mouse/stylus, compact phone, keyboard/resume. |
| Intentional score gestures / grid / seek | `android_score_touch_drag_test`, `android_score_drag_grid_test`, `android_openal_seek_test` and actual rendered tap/drag, pause/seek, loop boundaries, selection and Undo. | Phone/tablet touch, timing and audio-device behavior. |
| UI surfaces | Unified corner radius, capsule scrollbar, tab/status surfaces and reset glyph/state. `android_ui_shape_test`, `android_scrollbar_geometry_test`, window/rectangle audit, Linux render checks. | Android density, theme/accent, TalkBack/hit targets. |
| Score Controls Toolbar | `android_workspace_score_controls_test`, `android_desktop_header_test` and rendered wide/narrow/very narrow dock geometry, float/snap/close/reopen; workspace v5/v6→v7 migration. | Upgrade on devices, positions/visibility after restart and rotate/resize. |
| Palette placement | Free and snapped glyph/score preview, identical trial/commit output, safe Cancel/Undo, genuine Linux rendering. | Android large-score gesture performance, touch cancellation. |
| Regressions | Full Linux source build and `android_score_smoke` passed. See [development log](NEXT_TOUCH_UPDATE.ru.md) for specific tests/evidence. | Android file providers, real IME, device-specific GPU/audio/memory and installation/upgrade. |

## Verified test artifact, not final release package

- [x] All 524 Android build targets compiled and linked; Java/D8 bridge and APK package generated.
- [x] Test package: `MuseScore-Android-v2026.12.64-test1-arm64-v8a.apk`; versionName v2026.12.64-test1, versionCode 20261264; 27,850,148 bytes.
- [x] Source baseline: `675e810d64c08ae55729b162e78e9f097dd33fda` plus test-only manifest version. No debug flag; arm64-v8a, minSdkVersion 30, targetSdkVersion 34.
- [x] CRC, ZIP 16 KiB alignment, ELF LOAD alignment (0x4000) and APK Signature Scheme v3 checked.
- [x] SHA-256: `ce3560b8c924f8d4a015af9a0b8582e04be07528ebbcac6cbc8be19f30a98e9f`.
- [x] Signing certificate SHA-256: `67b9983ef0e2c9e101a7ecd8126fcaeb6786bdd282bd16d2b4f18bad3fa6c645`, matching v63.
- [x] Private Drive test transfer; uploaded size and SHA-256 agree. No public or key/password links are included here.
- [ ] Confirm device installation/upgrade; Linux or package-level evidence cannot establish that Android features work on hardware.

## Physical-device smoke checklist (awaiting maintainer result)

Back up important scores separately before testing. **Do not uninstall an installed app to bypass a signature conflict.** Check the package source and signing lineage first.

- [ ] Record device, Android version, model, screen/density, app version, outcome and exact reproduction steps for bugs.
- [ ] Install fresh on Android 11 (API 30) and a recent Android version; update in place from v63. Confirm existing scores, Recent/Library, preferences, saved workspace layouts and downloaded sound packs remain.
- [ ] On physical Android, retest opening GitHub/MuseScore.org from splash and returning (including native window recreation); verify all text/icons remain visible. Check new and pre-existing recent-score thumbnails in light and dark themes. Verify cold/warm startup with saved light/dark/high-contrast preferences (independent of Android system day/night).
- [ ] Start cold/warm both orientations; tap/drag ribbons, triple tap to depart, replay logo, default-on sound and skip. Adjust duration/off; check reduced-motion mode, audio focus, audio stopping before editor, no audio stuck after background/resume. Verify frame pacing and touch on a real phone/tablet.
- [ ] Open a four-page score in editor, enter Sight-reading mode through View, try vertical and horizontal page scrolling, pinch, fit and page count. Verify requested portrait/fullscreen and keep-screen-on; Android may ignore orientation requests on some tablets.
- [ ] In reader, let controls hide after ~3.5 s without page jump, tap where a button was hidden without executing it, then operate the visible controls. Hold the slider, adjust live tempo 25–200% with ±/reset; verify correct musical position and A–B loop, paused/stopped states, seek by tapping a note, continuous playback/pitch and no document edits. Exit and verify previous editor layout, scale, system bars, screen policy and orientation return. Rotate/resize in editor and reader, including a larger-screen device/Android 16 where available.
- [ ] In editor, fast-swipe over a note without moving it; hold and drag intentionally with grid on/off; Cancel/Undo. During playback, tap notes to seek within the loop and ensure fast swipe scrolls.
- [ ] Resize/dock a dialog and panel with one/two fingers; confirm outline/close, Back, six-dot grip, saved position, narrow/wide header and independent Score Controls Toolbar visibility after restart/rotation. Check no overlap or accidental adjacent action.
- [ ] Open nested Appearance/Playback/Visibility properties, scroll and return with Back; reset individual inspector/style fields and confirm Undo. Test palette free-drag, valid/invalid hover, drop, cancellation, Undo and smoothness with a long score.
- [ ] Try touch and hardware keyboard/mouse/stylus; verify portrait/landscape and dark/light/accent contrast, IME multiline names, TalkBack, menu/list scrolling, grip hit targets and tab close.
- [ ] Open via Android documents / Download folder, save and reopen MSCZ, PDF/image/MusicXML/MIDI export, backup and recovery. Verify MIDI, on-device sound pack download and playback/mixer, headphone/Bluetooth output, audio focus interruptions and app background/resume where supported.
- [ ] Record reproducible failures and retest fixes against newly signed APK. Compare score metadata/notes after critical actions; no unverified workflows marked complete.

## Final release checks

- [x] Maintainer has explicitly authorized the main Android/Linux release.
- [x] Bilingual README and changelog prepared; [42 English screenshots](docs/release64/README.md) captured from the native Linux runner.
- [x] Verify gallery against the native build and check the 42 PNGs, 114-frame splash GIF and MP4.
- [x] Build and verify final APK (version, ABI/API/debug, ZIP/ELF alignment, signature, SHA-256); keep the private signing material outside repository/public storage.
- [x] Package and verify final Linux archive (integrity, extraction, launch, score load, glibc, SHA-256).
- [x] Record exact final artifact verification in the [release notes](releases/v2026.12.64.md).
- [x] Verified public GitHub release v2026.12.64 (Latest, source tag c4426421); APK, Linux, MP4 and SHA256SUMS downloaded back from GitHub, all size and SHA-256 digests match. Signing key/password were not uploaded.
- [ ] Retest final APK on physical Android using the checklist above; document and resolve failures.
- [ ] Google Play is separate: check current target-SDK/large-screen rules and branding approval before store submission.

Windows Preview remains the separate v2026.12.63 release. Service integration and complete desktop plugin parity are not implied by this release.
