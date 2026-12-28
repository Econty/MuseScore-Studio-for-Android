# Desktop interface comparison · v2026.12.63

[Russian translation](INTERFACE_PARITY.ru.md) · [Porting checklist](PORTING_CHECKLIST.md)

Reference: MuseScore Studio 4.7.8 for Linux, Amazing Grace (two pages). The port uses the 4.7.7 engraving engine. At 100% scale, the original Preferences content measures 880 × 640. The new port uses the same space when available, plus a draggable title bar. The old port used 568 × 280.

## v2026.12.64 — development preview

See the [new English screenshot gallery](docs/release64/README.md) for 40 captures of the native ribbon splash, portrait reading mode, tempo overlay, floating toolbars, live palette drop and updated dialogs. The preview is captured on Linux, not physical Android. v2026.12.63 remains the latest public release.

## v2026.12.63 – current English screenshot gallery

29 screenshots of the native Linux runner, in English, with a synthetic test score. These are real GUI captures of the shared editor used by the Android APK; they are not Android-device screenshots. Earlier captures further down are preserved as comparisons with the original desktop application or previous releases.

| Score editor and toolbar | Master palette |
| --- | --- |
| ![Score editor and toolbar](docs/release63/score.png) | ![Master palette](docs/release63/palettes.png) |

| Note Properties | Style |
| --- | --- |
| ![Note Properties](docs/release63/properties.png) | ![Style](docs/release63/style.png) |

| Staff/Part properties | Multiline name editor |
| --- | --- |
| ![Staff/Part properties](docs/release63/staff.png) | ![Multiline name editor](docs/release63/multiline.png) |

| Graphical drag magnifier | Floating windows |
| --- | --- |
| ![Graphical drag magnifier](docs/release63/drag-loupe.png) | ![Floating windows](docs/release63/floating.png) |

**More English screenshots:** [Score Properties](docs/release63/properties-score.png) · [Layout panel](docs/release63/layout.png) · [Page setup](docs/release63/page.png) · [System layout](docs/release63/systems.png) · [Text styles](docs/release63/text-style.png) · [Measure properties](docs/release63/measure.png) · [Windows and panels](docs/release63/windows.png) · [Instrument tree](docs/release63/instruments.png) · [Instrument settings](docs/release63/instrument-settings.png) · [Staff gear popup](docs/release63/staff-settings.png) · [Home / recent scores](docs/release63/home.png) · [Mixer](docs/release63/mixer.png) · [Playback controls](docs/release63/playback.png) · [Parts](docs/release63/parts.png) · [Publish preview](docs/release63/publish.png) · [Preferences](docs/release63/preferences.png) · [Add or remove instruments](docs/release63/add-instruments.png) · [Mixer effects controls](docs/release63/mixer-effects.png) · [Cloud scores entry (offline)](docs/release63/cloud-scores.png) · [Learn](docs/release63/learn.png) · [Master accidental palette](docs/release63/accidentals.png)

**Release highlights:** all 175 requested IDs accounted for (47 direct inspector bindings + 3 command routes + 3 metadata IDs; 122 direct style bindings), all 126 new/related style controls checked, 1,716 default/master palette cells rendered, graphical drag preview and live magnifier, multiline names, staged Staff/Part form with one Undo, and safe floating-window bounds with simulated touch checks. This does not assert complete widget-by-widget visual parity or physical Android testing.

[Release notes](releases/v2026.12.63.md) · [Verification checklist](RELEASE_CHECKLIST.ru.md) · [Remaining differences](PARITY_GAPS.ru.md).


| Area | Implemented in the port | Remaining differences |
| --- | --- | --- |
| Main window | Home / Score / Publish tabs sized to the translated text, active underline, Noto Sans regular and bold | Extra touch controls, different toolbar groups and partially translated palette and wizard labels |
| Preferences | All 15 categories, independent scrolling, reset, cancel and apply | New pages cover a subset of options. Folders uses system pickers. Video controls opening lessons |
| General and Appearance | Language, startup, splash, theme previews, high contrast, accents, inversion, RGB and eight bundled textures plus custom local paper images | Startup offers Home or a new score. Font and advanced interface color controls are missing |
| Canvas and Save & publish | Initial zoom, wheel precision, swipe option and recovery interval | Other navigation settings, publication and account controls |
| Note input, Score and Audio & MIDI | Note audition duration, follow playback, MIDI, sound downloads, SF2/SF3 installation and Android output selection | More engraving and input options and mixer routing |
| Shortcuts and Advanced | Inline key assignment, conflict detection, reset, diagnostics and help | Full desktop command list, filtering, import/export and advanced preference table |


## v2026.12.63: multiline text, staff/part properties, floating panels

Resizable multiline fields, desktop-like staff/instrument settings, safe floating bounds and larger touch grips. [Comparison and test report (Russian)](STAFF_WINDOWS_PARITY.ru.md).

## v2026.12.63: palette rendering and drag magnifier

Reused desktop palette magnification and per-category grids; real graphical drag preview and a live 2× placement magnifier. All 1,716 default/master cells passed rendering checks; Linux drag tested. [Comparison and test report (Russian)](PALETTE_PARITY.ru.md).

## v2026.12.63: desktop header and Publish preview

Compared the native Linux runner and the official MuseScore Studio 4.7.8 AppImage offline on the same 1280 × 800 virtual display (the desktop window occupied 1150 × 800). Used the repository's Adeste Fideles sample. The app now follows the desktop Home / Score / Publish strip, Parts/Mixer controls, right-aligned transport, position, measure and quarter-note BPM. The real score tabs include close controls and dirty markers. Visible dock tabs have active bold labels and management options, and the status bar has the desktop-style icons and separators.

| Score editing | Publish preview |
| --- | --- |
| ![Updated score editor](docs/parity-next/header/score.png) | ![Updated Publish page](docs/parity-next/header/publish.png) |

[Reference desktop Publish page](docs/parity-next/header/desktop-publish.png) · [400 × 760 compact Linux window](docs/parity-next/header/compact.png)

Publish uses the printing renderer on white paper and hides editing panels. The test clicked a note and pressed Delete in Publish: the score-region captures matched pixel for pixel before and after. Returning to Score restored the previous view with no changed pixels in the tested score region. The Print (PDF) control generated a valid one-page A4 PDF through a disposable local file-picker callback. The native runner was resized to 800 × 600 and 400 × 760 and closed the score with its tab's X. The header layout regression checks translated navigation widths and non-overlapping complete icon slots. The full native score smoke suite passed, including actual BPM changes across playback speeds.

Native system printing, direct MuseScore.com and Audio.com uploads, full desktop layout parity, and physical Android touch/printing checks remain open. The Publish website button opens the official site only when selected.

## v2026.12.63: desktop comparison (2026-12-25)

Built `musescore_linux` and `android_score_smoke` from source on Debian Linux, GCC 14, software OpenGL ES. Ran the official MuseScore Studio 4.7.8 AppImage and the native port offline on an Xvfb 1280 × 800 display, opening the repository's `adeste.mscx` in both. The desktop app applied its legacy engraving migration; the port preserved its own legacy layout, so page spacing still differs.

| Original MuseScore Studio 4.7.8 | Updated native port |
| --- | --- |
| ![Original desktop editor](docs/parity-next/original-score.png) | ![Native port with all four voice buttons](docs/parity-next/port-score.png) |

The updated toolbar uses icon-sized touch controls at typical landscape tablet widths, leaving all four voice buttons visible at 1280 × 800. At the time of this intermediate capture, the desktop Publish tab, migration options, some menus, typography and detailed panel layout remained different. The later header comparison above documents the native Publish preview.

- [Extension manager](docs/parity-next/extension-manager.png): imported a local test macro via the Linux picker callback, enabled it, and verified saved state.
- [Cloud scores page](docs/parity-next/cloud-scores.png): verified the new account/file entry points; no real account credentials or upload were used. [Cloud workflow and limitations](CLOUD_ACCOUNT.md).
- [Custom paper after restart](docs/parity-next/custom-paper.png): imported an image via the Linux picker callback, saved preferences, reopened the editor and confirmed the retained image bytes and displayed texture.

The picker callbacks above used disposable local files in a test harness, not the Android document provider. Core smoke and native extension regression tests passed, including linked parts, MusicXML and courtesy accidentals with pitch preservation and undo. Android installation, system picker, touch and audio still require a physical device. These captures are from Linux, not an Android device. Full desktop plugin ABI and automatic MuseScore.com sync remain open.


## v2026.12.62

These captures show the Russian interface of the Linux build at 1280 × 800. Physical audio output selection is available on Android.

| Audio preferences | Import defaults |
| --- | --- |
| ![Install SoundFont](docs/release62/audio.png) | ![Quantization and lyrics](docs/release62/import.png) |
| ![MIDI track selection](docs/release62/midi.png) | ![Selected part export](docs/release62/parts.png) |

The wide playback toolbar adds return to start and five-second jumps. Context submenus group staff, measure, note and voice commands. See the [property inventory](INSPECTOR_MODELS.md) and [style bindings](LAYOUT_STYLES.md) for coverage.

## v2026.12.61

Compared with MuseScore Studio 4.7.8 on Linux. Screenshots show the Linux build of the port using the same C++ and OpenGL ES interface as the APK.

- **View → Mixer** or **F10** opens part, metronome and master strips. Drag the fader up or down. Drag a pan or send knob up or right to increase its value. Use **…** for both auxiliary returns and the second send.
- Tap **MS Basic** to select a preset. Tap an empty **Audio FX** slot and choose **Muse → Muse Reverb**. Tap its power icon for bypass or choose **No effect** to remove it. Playback and audio export share the mixer. Save as MSCZ to keep mixer settings.
- Enable **Edit score**. Use **Note** for individual notes or **Chord** to add pitches above or below a note at the same horizontal position. Switch voices with **1–4**. Tap the active mode to finish entry. Narrow toolbars use **N** and **N+**.
- In **1–2** mode tap the first and last measures, optionally on different staves. A blue outline marks the selected passage. Select a note, text or a range and tap the trash icon. Undo restores deleted content. Deleting a passage leaves its measures in place.

![Mixer](docs/mixer/mixer.png)

![Choosing Muse Reverb](docs/mixer/fx.png)

![Range spanning two staves](docs/mixer/range.png)

![Chord entry and voice switches](docs/mixer/chord.png)

Font metrics and touch targets differ. MS Basic uses a scrolling preset list. The metronome has a fixed sound. Narrow screens use scrolling strips and compact entry buttons. Section visibility applies to the current session. The port reads its own saved mix separately from desktop plugin settings.

## v2026.12.60

The Linux comparison used MuseScore Studio 4.7.8. The screenshots below show the C++ and OpenGL ES port at 1280 × 800.

| Area | What to check |
| --- | --- |
| [Instrument settings](docs/motion/settings.png) | Open the gear for names, three empty-staff options and instrument replacement. Multi-staff instruments also have a group option. The ellipsis opens additional port controls. |
| [Add](docs/motion/instruments.png) and [replace](docs/motion/replace.png) | Check genres, families, search, instrument variants and the existing roster. Tap the arrow or double-tap a row to add. S toggles soloist status. Cancel discards the plan. OK commits the roster, order and soloists in a single undo step. |
| [Selection](docs/motion/range.png) | Use 1 for a single item, + to toggle items and 1–2 to tap the boundaries of a passage across measures and staves. Pan between taps if needed. |
| [Preferences](docs/motion/preferences-close.png) and [Style](docs/motion/style-close.png) | The screenshots show the windows shrinking and fading during dismissal. Dialogs and panels use PanelDeck::closeFrame. |
| [Menus](docs/motion/menu.png) | Top-level and context menus reveal vertically. Submenus slide horizontally. Withdrawing layers ignore clicks. |

Run `python3 tests/window_inventory.py` to check registration of 15 panels and 25 dialog dismissal actions. Several layout dialogs share a single action. The inline editor and two menu levels have separate checks. This checks source paths. Visual verification covered the examples above. The gesture test in `tests/window_gestures.cpp` checks 60 and 120 Hz inertial travel, touch interruption and reduced motion.

Text metrics, narrow layouts and part-specific controls still differ from desktop. Search uses the port's text editor. The instrument dialog hides inline formatting tags from older scores. Installation and frame pacing on physical Android devices remain unverified. Android controls system windows.

## v2026.12.59

- **Preferences → Appearance → Interface scale** offers 20% to 120% in 5% steps. Desktop size maps one UI unit to one screen pixel independently of Android density. Choose OK to save.
- **Home → Scores**. Recent scores and Library offer grid and list views, search and sorting. The app uses the MSCZ cover or renders the first page from the local copy and caches the thumbnail separately. Recents holds up to 32 entries within 128 MB. Library holds up to 128 entries within 512 MB.
- **Learn** opens with F1. Search 34 lessons from the MuseScore Get started playlist and open videos on YouTube. Classes links to Mastering MuseScore.
- **Instruments** displays parts and staves in a tree with visibility and settings controls. **Selection filter** keeps voices independent of bulk actions. The Chords section appears for ranges containing multi-note chords.
- **Palettes** uses Russian headings, a compact grid and bilingual search in the Russian interface.
- Editor panels and dialogs shrink, fade and blur on close. Switching docked tabs briefly shows both layers and keeps the sidebar width.

Compared with MuseScore Studio 4.7.8 for Linux using the Linux build of the port. Checked scaling, thumbnail generation, opening staff properties and toggling filters. Gesture and animation tests, Amazing Grace and Adeste smoke tests, APK signature checks and 16 KB alignment checks passed.

Spacing, fonts and available commands still differ. Library is local. The playlist is bundled. Android fetches covers from YouTube and shows a play icon when unavailable. Android system windows control their own animations. Installation, animation performance and network cover loading on a physical Android device remain unverified.

<details>
<summary>Russian interface captured on the Linux build of the port</summary>

![Interface scale](docs/home/scale.png)

![Scores](docs/home/scores.png)

![Get started](docs/home/learn.png)

![Classes](docs/home/classes.png)

![Instruments](docs/home/instruments.png)

![Selection filter](docs/home/filter.png)

![Palettes](docs/home/palettes.png)

</details>

## v2026.12.58

The Layout panel opens six localized dialogs. Style now offers 232 settings across all 40 desktop sections. [Native style settings](LAYOUT_STYLES.md)

The Page settings dialog supports millimeters and inches. Select Apply to all parts and confirm with OK to update the parts. The Measures per system dialog sets an interval, locks the current systems or removes locks. The Measure properties dialog shows a staff table on wide screens. The Staff properties dialog in the full score supports long and short instrument names. Search text styles by English or Russian name.

Compared with MuseScore Studio 4.7.8 for Linux. Some settings are missing, Text styles opens separately and instrument and pitch range settings are incomplete. Narrow windows use tabs and pages. Russian labels use musescore_ru.ts with additions for the port. Untested on a physical device.

<details>
<summary>Russian interface captured on the Linux build of the port</summary>

![Page settings](docs/layout/page.png)

![Style](docs/layout/style.png)

![Measures per system](docs/layout/systems.png)

![Measure properties](docs/layout/measure.png)

![Staff and part properties](docs/layout/staff.png)

![Text styles](docs/layout/text.png)

</details>

## v2026.12.57

Properties (F8) adds a responsive notehead grid, color swatches and style saving for supported settings. Compared the score and note panels with MuseScore Studio 4.7.8 for Linux. Spacing, fonts and grid scrolling differ. Specialized ornament and volta editors remain incomplete. [Model inventory](INSPECTOR_MODELS.md)

## Properties panel · v2026.12.56

The reference is the 4.7.7 inspector in `src/inspector/qml/MuseScore/Inspector`. The C++ implementation in `app/inspector_panel.cpp` follows its section order, 12 px margins, general settings grid and note tabs. The engraving engine handles edits, resets and undo. The panel uses the port’s OpenGL ES renderer.

Choices, Playback and Appearance expand inline. Colors use hex entry. Some specialized controls, including exact beam endpoint heights and setting a style from a property menu, remain unavailable.

## Panel docking · v2026.12.55

Palettes, Layout, Instruments, Properties, Selection Filter and History share left or right tabs. Mixer, Timeline, Piano and Percussion share top or bottom tabs. Drumset stays at the bottom. Drag the dotted grip to detach a movable panel. Note input docks at the top. Playback and Extensions snap to the top or bottom. Navigator retains corner snapping. Dialogs stay floating.

Hold an edge for 230 ms and drag with one finger. A floating corner changes both dimensions. Drag the inner boundary of a docked group. Early swipes remain available for scrolling.

The C++ port adapts the group rules from NotationPage.qml without Qt. Linux checks on Amazing Grace covered tab switching, moving Mixer to the top, resizing and restoring after relaunch. Touch was tested in the C++ model only. Physical Android checks and multiple independent splits on a single edge remain open.

## Antialiasing · v2026.12.55

Thin staff lines retain a minimum weight at overview zoom. Downscaled text, icons and music symbols use filtered alpha masks. Window rendering requests 4× MSAA with 2× and single-sample fallbacks.

Checked Amazing Grace at 25% and 100% and the Appearance controls on Linux. Core checks passed on four inputs. Verified APK signature, version and alignment. No physical Android tests. Staff lines can merge when their spacing drops below one pixel.

## Appearance changes in v2026.12.55

The shared C++ implementation adapts the grid and control dependencies from [PageSection.qml](../../src/preferences/qml/MuseScore/Preferences/internal/PageSection.qml) and [ColorAndWallpaperSection.qml](../../src/preferences/qml/MuseScore/Preferences/internal/ColorAndWallpaperSection.qml), the inversion rule and colors from [NotationConfiguration](../../src/notation/internal/notationconfiguration.cpp) and the page fill from [NotationPainting](../../src/notation/internal/notationpainting.cpp). It uses the engraving engine's invertColors option. Print rendering stays independent of screen appearance.

On Amazing Grace in Studio 4.7.8, inversion disabled paper controls and displayed light notation on a black page. In the port, tested both inversion modes, theme changes, an RGB slider, paper3.png and background1.png. At 1280 × 800 the score screenshots after canceling an appearance reset, scrolling away and back and relaunching the unpacked build each matched the initial textured view pixel for pixel. Checked Russian labels and scrolling at 640 × 360. Navigator and magnifier checks on a touch device remain open.

At 100% the first staff originally showed two of five lines. Accounting for partial pixel coverage restored all five. In the inverted 1280 × 800 capture the lines fell near rows 306, 313, 319, 326 and 333 in the port and 305, 312, 319, 325 and 332 in Studio. All five were also visible at 80% and 125% in the port. Glyph metrics and antialiasing still differ.

## Earlier Linux checks · v2026.12.52

Compared General, Appearance, Canvas, Save & publish, Note input and Audio & MIDI visually with the reference. Opened all nine port categories by mouse at 1280 × 800. Checked Russian labels and Page Down at 640 × 360. At that size the footer stays visible while the content scrolls. The two builds still differ in icon details, control rendering and page contents.

In the port, Ctrl+, opened Preferences. Undo rejected Ctrl+X, which was already assigned, and accepted Ctrl+K. Escape left the previous settings file unchanged. Confirming the edits in the unpacked build saved the shortcut and the new settings. After restart the wizard opened with no file argument. Passing Amazing Grace opened the score at 105% in the Russian dark interface with warm paper. Reset followed by Escape kept the saved settings.

Core checks passed on four inputs. Android signature, version and archive checks passed. Touch handling, physical keyboard input, audio and display scaling on an Android device still need verification.

## Desktop parity development branch: Properties and formatting indicators

Compared the Linux port and MuseScore Studio 4.7.8 with real mouse input at 1280 × 800. The score and note inspectors now follow the desktop spacing and group hierarchy more closely: the Show rows, empty-staves popup, General controls, note tabs, independent notehead grid, numeric fields and Playback/Appearance menus. Measure width, leading space, drawing order, flag style, feathering and persistent configurable snap-to-grid preferences are wired to the score and engraving engine.

Fixed missing non-printing formatting indicators: the native engraving configuration now supplies the icon font and enables icon layout. The displayed system/page/section/no-break indicators, system locks and hidden-staff markers respond to the Formatting toggle, and their hit targets disappear when hidden. These glyphs are excluded from printed/exported pages.

The Linux smoke suite checks the five Show toggles, all 26 notehead shape buttons at three panel widths, supported property edits and undo, grid settings, glyph rendering and hit testing, hide/show and print exclusion. The window inventory test passes (27 dialogs). Physical Android testing and complete coverage of every specialized desktop inspector model remain open.

| Desktop | Port |
| --- | --- |
| ![Score properties](docs/parity-next/inspector/desktop-score.jpg) | ![Score properties](docs/parity-next/inspector/port-score.jpg) |
| ![Note properties](docs/parity-next/inspector/desktop-note.jpg) | ![Note properties](docs/parity-next/inspector/port-note.jpg) |

[Before the fix](docs/parity-next/inspector/formatting-before.jpg) · [Formatting on](docs/parity-next/inspector/formatting-on.jpg) · [Formatting off](docs/parity-next/inspector/formatting-off.jpg) · [System locks and hidden staves](docs/parity-next/inspector/formatting-system.jpg)

### Notehead parentheses regression

The Notehead parentheses buttons previously set only the note property, leaving the actual engraving objects absent. They now call Studio's undoable add/remove parentheses commands, including range selection. The regression failed on the old implementation and passes on the fix: two real curves are drawn around the selected note in both screen and print rendering; remove, reset, range edits, undo/redo and MSCZ reopening are checked. The Linux editor was also clicked directly.

[Parentheses enabled](docs/parity-next/inspector/parentheses-enabled.jpg) · [Parentheses disabled](docs/parity-next/inspector/parentheses-disabled.jpg)

### Irregular measures visibility

Properties → Show has a sixth eye button, **Irregular measures**, linked to the existing View → Mark irregular measures command. Short measures show a minus above the ending barline and long measures a plus. The button toggles those indicators independently of Formatting, does not change the meter or measure duration, and does not affect printing. Checked actual Linux mouse input, both marks in buffered drawing, Russian narrow layout, and persistence in MSCZ.

[Marks enabled](docs/parity-next/inspector/irregular-measures-on.jpg) · [Marks disabled](docs/parity-next/inspector/irregular-measures-off.jpg)

## Scrollable layout dialogs and desktop visual comparison

Compared the actual Style, Text styles (desktop Style subpage), Staff/Part properties and Measure properties dialogs in MuseScore Studio 4.7.8 on Linux with the native port. The Style and Text Styles lists and form bodies now scroll independently by mouse wheel, drag/swipe, or draggable scrollbar, with clipped hit targets; the six standard layout dialog bodies no longer use numbered pagination. The measure staff table scrolls when necessary, while previous/next measure navigation remains a separate explicitly labeled action. Narrow screens retain essential category navigation.

Style now uses compact desktop-like rows, gray category panels, radio buttons for first/subsequent instrument names and swing, separate musical text font, and dependent controls for indentation, empty staves and swing ratio. Text Styles shows font, placement and frame together with real font-style/alignment icons and color swatches; staff/part properties have a grouped, two-column form on wide screens; Measure properties separately labels the staves, duration and other options. Existing engine bindings are retained. This is a visual/functional improvement, not yet pixel-identical: Studio uses Qt widget-specific controls and additional advanced staff/part and text-style options. The port retains responsive touch layouts and separate text-style navigation.

Linux smoke tests pass: independent scroll regions, scrollbar dragging and clamping, filtered text styles, an eight-staff measure table, desktop radio-style bindings, six dialogs in Russian and compact layouts. Mouse wheel and scrollbar dragging were also checked in the running Linux port. Android physical touch testing remains open.

| Original MuseScore Studio | Port |
| --- | --- |
| ![Style](docs/parity-next/dialogs/desktop-style.jpg) | ![Style](docs/parity-next/dialogs/port-style.jpg) |
| ![Text styles](docs/parity-next/dialogs/desktop-text-styles.jpg) | ![Text styles](docs/parity-next/dialogs/port-text-styles.jpg) |
| ![Staff/Part properties](docs/parity-next/dialogs/desktop-staff.jpg) | ![Staff/Part properties](docs/parity-next/dialogs/port-staff.jpg) |
| ![Measure properties](docs/parity-next/dialogs/desktop-measure.jpg) | ![Measure properties](docs/parity-next/dialogs/port-measure.jpg) |

[Scrolled category list](docs/parity-next/dialogs/port-sidebar-bottom.jpg) · [Scrolled text-style fields](docs/parity-next/dialogs/port-text-bottom.jpg).

## Specialized inspector and style parity: the 53/122 target

The original target list is frozen in [PARITY_TARGETS.json](PARITY_TARGETS.json), with a reproducible [static audit](PARITY_TARGET_STATUS.md). All 122 target Style IDs have typed engine bindings and native controls; four additional related settings are implemented (capo visibility, two multivoice-rest controls, graphical/rhythmic tuplet-number alignment). All 126 are exercised through painted controls, applied to the engraving engine, read back, undone, and round-tripped through MSCZ/MSS. The desktop visual order and groups were revised across 17 pages, including conditional controls, percentages, actual point X/Y values, choices, and paired tablature flags.

Of the 53 inspector IDs, 47 are direct mappings, three are existing native commands and three are non-editable metadata/notifications; no original target ID is unaccounted for. See [individual ledger](INSPECTOR_PARITY_53.md). Added functional placement radios, paired ornament interval and time-signature controls, barline presets/defaults, 13×33 native tremolo point grid, individual string fingering fields, and other typed properties.

A diagnostic stack trace showed system-start measure numbering queried backing measures without a layout system during multimeasure-rest style changes. Fixed that specific membership check while preserving the original assertion elsewhere. Final Linux build and full smoke suite passed, with zero of the previously reproduced measure-system assertions. The specialized inspector regression checks real controls and undo (reselecting a non-note object when undo clears selection). Actual Linux mouse clicks also changed the tremolo curve and restored it with Undo.

The visual comparison is **not a claim of pixel-perfect 1:1 for every original widget**. The port uses its responsive native rendering rather than Qt. Specialized contexts, the separate desktop time-signature properties dialog, remaining original graphical groups, and physical Android behavior require more comparison. The static audit deliberately distinguishes direct bindings from command routes and metadata.

| Original Studio 4.7.8 | Native Linux port |
| --- | --- |
| ![Cue sizes](docs/parity-next/specialized/desktop-sizes.jpg) | ![Cue sizes](docs/parity-next/specialized/port-sizes.jpg) |
| ![Rests](docs/parity-next/specialized/desktop-rests.jpg) | ![Rests](docs/parity-next/specialized/port-rests.jpg) |
| ![Tuplets](docs/parity-next/specialized/desktop-tuplets.jpg) | ![Tuplets](docs/parity-next/specialized/port-tuplets.jpg) |
| ![Ottavas](docs/parity-next/specialized/desktop-ottava.jpg) | ![Ottavas](docs/parity-next/specialized/port-ottava.jpg) |
| ![Ornament](docs/parity-next/specialized/desktop-ornament.jpg) | ![Ornament](docs/parity-next/specialized/port-ornament.jpg) |
| ![Articulation](docs/parity-next/specialized/desktop-articulation.jpg) | ![Articulation](docs/parity-next/specialized/port-articulation.jpg) |
| ![Barline](docs/parity-next/specialized/desktop-barline.jpg) | ![Barline](docs/parity-next/specialized/port-barline.jpg) |
| ![Meter](docs/parity-next/specialized/desktop-meter.jpg) | ![Meter](docs/parity-next/specialized/port-meter.jpg) |
| ![Tremolo](docs/parity-next/specialized/desktop-tremolo.jpg) | ![Tremolo](docs/parity-next/specialized/port-tremolo.jpg) |

Actual mouse test: [edited tremolo curve](docs/parity-next/specialized/port-tremolo-edited.jpg) · [restored with Undo](docs/parity-next/specialized/port-tremolo-undo.jpg) · [individual fretboard fingering controls](docs/parity-next/specialized/port-fingerings.jpg).
