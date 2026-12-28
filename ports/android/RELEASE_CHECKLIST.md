# Release readiness · v2026.12.64 (testing draft)

[Russian checklist and previous release evidence](RELEASE_CHECKLIST.ru.md) · [Draft changelog](releases/v2026.12.64.md) · [General porting checklist](PORTING_CHECKLIST.md) · [Latest public v2026.12.63](https://github.com/Econty/MuseScore-Studio-for-Android/releases/tag/v2026.12.63)

**Do not mark this draft as released.** The signed ARM64 test APK v2026.12.64-test1 was structurally verified and sent privately to the maintainer. Maintainer testing of test1 revealed inverted recent-score thumbnails and missing interface text after returning from the splash browser link; fixes require device retesting. The Linux source build and native Linux testing have passed; a final v64 Linux archive and updated Windows preview have not been packaged as release artifacts.

## Verified work on the development branch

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

## Release gates

- [x] Draft bilingual changelog and README updates, no public v64 download claims.
- [x] Capture the new English development gallery from the rebuilt native Linux runner and label it correctly: [42 screenshots](docs/release64/README.md).
- [ ] Verify English screenshots against the final tested source/build and label Linux native screenshots as such, not Android hardware screenshots.
- [ ] Await the maintainer's explicit release decision and device-test notes. Resolve blocking regressions.
- [ ] Assign final manifest/source version and rebuild release APK (not the private test package); repeat package/ABI/API/debug/ZIP/ELF/signature and file checksum checks. Keep private signing material outside repository and public storage.
- [ ] Package final v64 Linux x86-64 archive; test CRC, extraction, launch, sample-score load and libc compatibility. If Windows v64 is planned, build and run the separate preview including sound downloads and verify its archive/checksum.
- [ ] Prepare public release notes, link to verified final artifact names/digests, update gallery and README download information; preserve known limitations and current device-test results.
- [ ] Publish only after approval. Verify uploaded public APK/Linux archive checksums and GitHub release metadata. Mirror only final requested build artifacts into the version-specific public folder. Do not upload key/password.
- [ ] Keep Google Play separate: the Android test APK is intended for sideloading. Store target-SDK/large-screen requirements and branding permission need separate verification/approval before any Google Play submission.

The v64 test replaces neither the public v63 APK nor its published Linux or Windows Preview. Service integration and desktop plugin parity are not implied by this update.
