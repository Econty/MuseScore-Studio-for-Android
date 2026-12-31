# MuseScore Studio for Android and Linux · v2026.12.68

[Russian translation](README.ru.md) · [Porting checklist](PORTING_CHECKLIST.md) · [Release checklist](RELEASE_CHECKLIST.md)

This port is based on MuseScore Studio `v4.7.8` (`f40e076428f6d549a05bb20cba7ac155c449a057`). The interface, file handling, and editor use C++20. The Java `FileActivity` class passes results from the system file picker and text from Android's on-screen keyboard to C++. The `musescore_android` target builds the MuseScore engraving engine without Qt. EGL and OpenGL ES 2.0 render the interface and score. FreeType and HarfBuzz prepare glyphs, and OpenAL Soft plays audio through Android OpenSL ES. Manual device selection routes OpenAL output through AAudio.

**Release v2026.12.68** · [Android 11+ APK (arm64-v8a)](https://github.com/Econty/MuseScore-Studio-for-Android/releases/download/v2026.12.68/MuseScore-Android-v2026.12.68-arm64-v8a.apk) · [Linux x86-64 archive](https://github.com/Econty/MuseScore-Studio-for-Android/releases/download/v2026.12.68/MuseScore-Linux-v2026.12.68-x86_64.tar.gz) · [GitHub release](https://github.com/Econty/MuseScore-Studio-for-Android/releases/tag/v2026.12.68) · [Release notes](releases/v2026.12.68.md) · [v67 interface screenshots](docs/release67/README.md) · [Release checklist](RELEASE_CHECKLIST.md)

The separate Windows preview remains v2026.12.63. Physical-device installation and upgrading of the final Android release still need confirmation. Back up important scores before updating.

## v2026.12.68 — New Year's Workspace & Performance Update

Large-score performance, touch TAB input, Android file associations and immersive navigation, adaptive cutout layout by default, 43 downloadable language packs and corrected aggregate download progress. [Release notes](releases/v2026.12.68.md).

## Previous release v2026.12.67.1 — Workspace & Navigator Hotfix

Free-floating windows on all four edges, responsive Navigator grid, unified playback grip and live interface-scale preview. [Hotfix notes](releases/v2026.12.67.1.md). Existing v67 packages are unchanged.

## Previous release v2026.12.67 — The Sound & Studio Update

Six native audio effects, optional authorized VST3 support, categorized mixer, 37 complete optional language packs, AAC/MNX/BRF/MP4 export, improved compact toolbars and optional score page corners. [All 33 improvements](releases/v2026.12.67.md).

## Previous release v2026.12.66 — The Floating Workspace & E-Ink Update

Free-floating windows may cross the screen edges, while magnetic docking remains. Two independent General preferences disable animations and show only a window outline while dragging. The new release has 34 populated locale catalogs (33 downloadable packs), plus centered scores, a playback camera toggle and adaptive learning thumbnails. [All 17 improvements](releases/v2026.12.66.md).

## New in v2026.12.65 — The International Update

31 complete locale catalogs across 25 distinct languages, 30 optional downloadable packs, and a unified sound/language manager. See the [24 improvements and fixes](releases/v2026.12.65.md) and [native UI recording](docs/release65/README.md).


## Previous release v2026.12.64

![Interactive startup](docs/release64/splash-animation.gif)

[Full splash video (MP4)](https://github.com/Econty/MuseScore-Studio-for-Android/releases/download/v2026.12.64/MuseScore-v2026.12.64-Splash.mp4)

- **Interactive startup:** a native C++20/OpenGL ES 2.0 scene with 220 independently departing ribbons. The ribbons are twice as thick and depart at 1.2× animation speed, with the real editor revealed behind them. Touch and drag pluck synthesized strings from a just-intonation D major pentatonic scale (D, E, F♯, A, B across three octaves). No WebView or recorded soundtrack.
- **Sight-reading mode:** View → Sight-reading mode opens clean score pages without editing chrome; Android requests portrait/fullscreen and prevents screen sleep. Swipe horizontally or vertically, pinch to zoom, tap notes to seek, and exit without editing the score. The floating controls hide after 3.5 seconds of inactivity. Live 25–200% listening tempo in 5% increments preserves musical position, pause, loop boundaries and score tempo.
- **Touch workspace:** 230 ms edge/corner hold with accent-color resize feedback; double-tap header to close; common six-dot grips; independent Score Controls Toolbar with v5/v6-to-v7 workspace migration. A 350 ms hold distinguishes moving notation from scrolling. A shared magnetic grid, nested Properties back row and larger top-menu text improve access.
- **Visual consistency:** common rounded UI surfaces and draggable capsule scrollbars, with square docked outer edges. Style/Properties reset arrows indicate changed values and reset using one Undo-capable operation.
- **Faithful palette previews:** free dragging shows the actual graphic and magnifier. On a valid target, a temporary independent score renders the result of the real engine command before release; the original score and Undo history are untouched until the drop.

[New English screenshot gallery](docs/release64/README.md) · [Detailed changelog](releases/v2026.12.64.md) · [Release and Android test checklist](RELEASE_CHECKLIST.md) · [Development verification log (Russian)](NEXT_TOUCH_UPDATE.ru.md)

## Retained improvements from v2026.12.63

- **175 requested inspector/style IDs accounted for:** 122/122 requested style IDs have native typed bindings; four related controls are also implemented. All 126 style controls were exercised via rendered UI controls, engine state, undo, and MSCZ/MSS round trips. Of 53 inspector IDs, 47 are direct bindings, three use existing native commands, and three are non-editable duration/image metadata. This is a coverage ledger, not a claim of pixel-perfect parity for every desktop widget. [Audit](PARITY_TARGET_STATUS.md) · [Inspector ledger](INSPECTOR_PARITY_53.md).
- **Properties and notation:** restored notehead parentheses, formatting symbols and the irregular-measure visibility control; added barline presets, paired ornament intervals/time-signature scales, the 13×33 tremolo curve editor and per-string fingering fields. Scroll long lists normally instead of paging.
- **Palette:** 29 categories, 1,716 default/master cells and 71 original action glyphs render with desktop-style shared scale factors. Drag the actual notation glyph onto the score; a live 2× magnifier shows its drop target. Linux tests cover scroll, apply, Escape, blank-drop cancellation and Undo.
- **Instrument and staff editing:** compact gear popups, separate long and abbreviated multiline names, independent staff settings and linked staff creation. The Staff/Part Properties form includes usable pitch ranges, transposition and string tuning; instrument replacement stays in a draft until Apply/OK. Cancel leaves the score unchanged and one Undo reverses a committed form.
- **Floating windows and text:** taller multiline editing fields preserve explicit breaks, use a scrolling caret/selection editor and pass multiline information to Android's keyboard. Floating panels stay below fixed score bars and above the status bar; touch grips are enlarged, with responsive scrolling on compact displays. Simulated SDL touch and real Linux mouse tests were used, not a physical Android phone.
- **Home / Score / Publish:** desktop-style header and complete score tabs, local read-only publishing preview, browser account entry, and supported native extensions. Live account authentication, automatic cloud synchronization/uploads and third-party JavaScript/QML plugin compatibility still require approved integration and additional runtime work.

[English screenshots and detailed comparisons](INTERFACE_PARITY.md) · [Release verification](RELEASE_CHECKLIST.ru.md).

## Features

- Edit and view scores in landscape orientation. The release also provides a non-editing portrait Sight-reading mode. Home opens with recent scores, the Amazing Grace example, and Learn (F1). Local copies of recent scores are available offline. Android can open MSCZ, MSCX, MusicXML, MXL, MEI, MIDI, KAR, Guitar Pro, Power Tab, and TablEdit files in the app through Open with. The format is detected from the file contents.
- For MIDI and KAR, select tracks, a 1/8 to 1/64 grid and whether to import lyrics. Save the result as MSCZ. SMF types 0 and 1 with ticks per quarter note support up to four voices per track channel.
- In **Parts**, create the parts, tap **Select parts**, mark the rows and choose separate MSCZ files, a ZIP archive or a combined PDF. PDF pages follow the order of the parts list.
- Under **Preferences → Audio & MIDI**, install an SF2 or SF3 file. The app validates the new bank before replacing the old one. Clear **Use installed SoundFont** to return to MS Basic.
- Tablature import uses the desktop importers for Guitar Pro (`gtp`, `gp3`, `gp4`, `gp5`, `gpx`, `gp`), Power Tab (`ptb`), and unencrypted TablEdit (`tef`, format version 10). You can edit the imported score and save it as MSCZ.
- `File → New Score…` and `Ctrl+N` open a wizard with an instrument catalog and 41 built-in templates in eight categories. When starting from instruments, you can set the measure count, time and key signatures, pickup, and tempo. When replacing a changed score, the app offers to save a copy.
- **Score details** in the wizard lets you enter a title, subtitle, composer, lyricist, arranger, translator, copyright, and source. The title, subtitle, composer, and lyricist appear on the first page.
- **File → Project Properties…** edits score metadata from the main score or a part tab. It also supports the creation date in YYYY-MM-DD format, work number, movement title, and movement number. **Apply** makes all changes in one operation that you can undo through **Edit → Undo**. Switch between the system and in-app keyboards when typing. The system keyboard is also available for library search and workspace names.
- **Project Properties → Custom fields…** opens custom metadata. Tap a name or value to edit it. **Add field…** creates a field, **Remove** deletes it, and **Apply** saves the changes to the project.
- The `Tools → Editor controls → Instruments` panel adds, reorders, hides, and removes parts. `I` opens instrument selection for the current score. Changes support undo and redo.
- `Parts…` creates linked parts for one instrument or for all instruments that have no part yet. Tabs switch between the full score and parts. Note edits are linked across tabs, and playback uses the active tab. `File → Export Part as MSCZ…` saves the active part as a separate file. `File → Save a Copy…` saves the full score and its parts.
- The note input toolbar follows MuseScore 4.7.7's icons, colors, and ordering for its main tools. Tap the staff to enter notes. On a keyboard, `N` starts pitch-based input and `M` starts duration-based input. `A`–`G` enter pitches, `1`–`9` set duration, `0` enters a rest, and `Shift` plus a letter adds a note to a chord.
- The MuseScore engine handles durations, dots, accidentals, voices, ties, triplets, and articulations. Actions support undo and redo. `Palettes` applies clefs, key signatures, time signatures, dynamics, and articulations to the selection. `Properties` shows the selected element and gives access to its visibility and note pitch.
- `Home → Open other…`, `File → Open…`, and `Ctrl+O` open the system file picker for MSCZ, MSCX, and other supported formats. Open files from local storage or an available Android document provider.
- **File → Switch score** and **Ctrl+Tab** switch between open documents with independent undo histories. **Ctrl+W** closes the active document.
- **Ctrl+S** asks before replacing an open MSCZ or MSCX. New scores, imported formats and cached copies use the system picker. **Ctrl+Shift+S** saves under a new name. Use **Save As** if another program changed the original or the Android provider cannot update it in place.
- **File → Recover unsaved scores** opens local snapshots. The app checks for changes every 30 seconds by default and on pause. Periodic writes wait during playback, dragging and text editing. **File → Open backup** opens the previous version from before an overwrite. The app keeps backups of up to eight recent files within a 128 MB limit.
- **File → Save Selection…** saves selected measures and staves as a separate MSCZ. Select them on the score or in the Timeline, including from a part tab.
- `File → Export…` asks for a format, then a file name and location. Android asks for a folder when exporting multiple PNG or SVG files. MIDI export lets you configure repeat expansion and RPN. LRC exports the first available lyrics with timestamps and follows repeats. **Enhanced LRC** adds word and syllable timestamps.
- Choose 32, 44.1 or 48 kHz and 16 or 24 bits for WAV and FLAC. MP3 and Ogg Opus support bitrates from 96 to 320 kbps. Tap the value below the selected format to cycle through the options. Export follows repeats and mixer settings and can be cancelled.
- PDF saves the current page or all pages in one file with the physical paper dimensions. Notes and text use vector outlines. Pages with raster illustrations render as raster images in PDF. PNG and SVG save each page as a separate file. PNG supports 150 or 300 dpi, and both formats support white or transparent backgrounds. Export from continuous view uses the print layout.
- Playback uses the MuseScore engine's MIDI events, the MS Basic sound bank from MuseScore Studio, and FluidSynth. OpenAL Soft outputs stereo PCM. The blue cursor follows audio playback, accounts for repeats, and scrolls the score. `View → Mixer` or `F10` gives access to per-part gain, pan, effects, sends, Mute and Solo during playback. MSCZ stores the port’s mix by part ID in `Android/audiosettings.json`. Use MSCZ to retain mixer edits to an MSCX. The playback panel and **Tools → Editor controls** offer a metronome and one measure of count-in. Neither is mixed into exports.

Work continues on exact desktop UI and unimplemented specialized contexts, full workspaces, Muse Sounds, third-party plugin compatibility, authorized cloud transport and broader SVG/format fidelity. The reported Linux checks do not replace physical Android installation, touch, IME, file-picker or audio testing. The Android target builds without Qt. The repository also contains the MuseScore Studio desktop sources. [Porting checklist](PORTING_CHECKLIST.md)

## Interface and navigation

- The editor follows the desktop **Home / Score / Publish** navigation. The wide score toolbar contains Parts, Mixer, restart/play/loop/metronome, playback position, measure/beat, quarter-note BPM and Undo/Redo; narrow layouts retain complete icon targets. The note toolbar and touch-specific mode switches remain available in Score.
- Score and part tabs have visible close controls and measured labels. **Publish** provides a separate read-only white-paper preview without editing panels, with PDF preparation, audio export, regular export and the MuseScore.com website entry point. It does not upload automatically or implement system printing. The existing export pipeline writes the PDF to the chosen local destination. Returning to Score restores the editor's view and mode switches.

- **View** includes **Toolbars**, **Workspaces**, and **Show** submenus. Hover or click to open a submenu. The right arrow enters a submenu, and the left arrow returns to its parent. **View → Toolbars → Status bar** saves visibility in the active workspace.

- In the Editing workspace, the note input toolbar is docked above the score, and `Palettes` (`F9`), `Layout` (`F7`), and `Properties` (`F8`) are tabs in the left sidebar. Drag the inner edge to resize the sidebar. Use the header to detach the active tab.
- Right-click or long-press near a note to open its context menu. Clicking an empty area inside a measure selects it and opens measure and staff commands.
- The measure context menu's **Insert measures** submenu inserts a chosen number of measures after or before the selection or at the start or end of the score. **Ctrl+Insert** opens the dialog for insertion before the selection. **Alt+Shift+B** opens it for appending.

- **Format → Drumset…** opens the selected instrument's drumset. In **Sound**, choose a notehead group or **Custom** to edit noteheads by duration. Search previews glyphs in the score's music font. In **Variants**, map an articulation, tremolo, or both to a different MIDI sound. **Palettes → Tremolos** adds single-note tremolo and rolls to the selected note. Open and save **.drm** files through the system file picker.
- **Format → Text Styles…** edits the selected text style's font, style, color, alignment, offset, and frame. **Style → Engraving** includes note spacing, beams, barlines, and courtesy notation settings.
- In **Staff/Part Properties…**, the main form edits staff and part settings; **Advanced style properties…** opens the notation, presets and tablature settings that control the staff type name and color, staff lines, clefs, key and time signatures, stems, and barlines. Tablature staves add **Tablature** and **Tab fonts** for fret numbers, strings, durations, and fonts. **Capo Settings…** controls individual strings, transposition mode, and the capo label.
- **Staff/Part Properties → Advanced style properties → Presets** applies a compatible preset. Tablature presets match the number of strings. **Reset current preset** restores that preset's formatting and **Apply** updates the staff.

- **Format → Page Settings** sets paper size and orientation, margins for odd and even pages, staff size, and the first page number.
- **Format → Style** sets staff and system spacing, numbering, headers and footers, music font, and text sizes. **Load Style…** and **Save Style…** import and export **.mss** files.
- **Format → System Layout** sets the number of measures per system and manages system locks. **Format** adds or removes breaks and **Add** inserts frames. **Tools → Transpose…** transposes the selection or score by interval or key.
- In **Properties**, tap a heading to collapse a section. Open **Playback** or **Appearance** in **General**. For notes, switch between **Head**, **Stem** and **Beam**. Step buttons apply relative changes. Tap the number for an absolute value across the selection. The undo arrow beside a field restores the default. Edit noteheads and stems, accidentals, slurs, ties, hairpins, tuplet brackets, text, and frames. **Playback** includes tempo overrides, dynamics, fermata duration, breath pauses, and note tuning in cents. Changes apply when selected and support **Edit → Undo**. Measure and staff properties are available from **Format**. Use **String Tuning…** and **Harp Pedals…** when the relevant tuning indication or harp diagram is selected.
- **Format → Measure Properties…** shows the nominal time signature and allows changing the actual duration and measure numbering offset. **Staves** sets visibility, stems, and hiding an empty staff for the current measure. Navigating to an adjacent measure applies the current changes and keeps the dialog open.

- The gear icon, **Edit → Preferences…** and **Ctrl+,** open Preferences. Choose the language and startup behavior in **General**. **Appearance** previews light and dark themes, high contrast, seven accent colors, warm paper and interface scaling from 20% to 120% in 5% steps (90% by default). **OK** saves changes. **Cancel** or **Esc** discards them, including an unconfirmed reset. Select Desktop size for 1:1 pixel sizing.
- In **Appearance**, invert the score in all themes or only in dark mode. Inversion forces black paper. Otherwise, press a color swatch and adjust the RGB channels with sliders or the − and + buttons. Choose **Image** to open the gallery of eight bundled textures, or use the file-picker icon to choose a custom raster image (up to 16 MiB and 4096 × 4096). The port retains a private local copy; Cancel restores the previous image. Each theme remembers its own background. Resetting appearance keeps other settings including interface scale.
- **Canvas** sets the initial score zoom and Ctrl+wheel precision. **Save & publish** sets the recovery interval from 30 seconds to 30 minutes. **Note input** controls note audition and preview duration from 50 to 2,000 ms. **Score** controls playback following. In **Shortcuts**, select a command and press a new key combination. **Advanced** opens diagnostics, the handbook and update checks.
- When the interface or score font lacks a Chinese, Japanese, or Korean character, the app selects a glyph from Android system fonts based on the device language. PDF and SVG use outlines from the same glyphs. The fallback fonts are provided by Android.
- MSCZ scores display embedded SVG and SVGZ with curves, shapes, transforms, and translucent fills and strokes. OpenGL ES draws these paths on screen, and PDF and SVG preserve them as vectors. Saving MSCZ packages the original attachment. SVG gradients, masks, filters, text, and references are tracked in the checklist.
- With TalkBack enabled, Android receives the names and states of OpenGL buttons and menus. On an external keyboard, **F6** starts control navigation, **Tab** and **Shift+Tab** move focus, **Enter** or **Space** activates a command, and **Esc** exits.
- **View → Braille** shows the selected note or rest in braille. The arrow keys navigate between notes. In input mode, select dots on screen and press **Insert cell**, or hold **F D S J K L** for dots **1 2 3 4 5 6**. **Short values** selects durations from 1/16 to 1/128.
- **Plugins → Manage Extensions…** installs, enables, disables, replaces and removes up to 32 local native macros. The original single-command format and the new bounded multi-command format are supported. [Native extension format and tests](NATIVE_EXTENSIONS.md). Desktop JavaScript/QML extensions are not yet supported.
- **Home → Scores → Cloud scores** opens the official MuseScore.com account in the system browser and provides separate controls for opening or saving files through the system document picker. Native MuseScore.com sign-in and automatic synchronization require an approved service integration. [Account and cloud workflow](CLOUD_ACCOUNT.md).
- Double-tap a title bar to close a panel or in-app dialog. The system Back button closes the top window. Swipe up on a tab to close it, or swipe sideways to scroll the tab strip. Closing a changed score prompts to save it.
- The **New score** wizard includes instrument and template search, categories, instrument ordering, and a soloist option. Keep the template's settings or specify a time signature, key signature, measure count, pickup, and tempo marking.
- **Tools → Editor controls → Instruments → Setup** edits names and replaces instruments, adds standard or linked staves, and configures staff type, brackets, connected barlines, string tunings, and percussion. **Add → Instrument Change at Selection** inserts an instrument change from the selected note or rest.
- In **Parts**, create an empty part and add multiple instruments in its **Setup**. Change staff and voice visibility, rename the part, copy its instrumentation and style, or reset its formatting. **Select parts → Open selected** opens checked tabs. **Open all** opens every part that contains instruments.
- **Tools → Note Input Modes** opens Repitch, Rhythm, Timewise, and the two real-time input modes. In manual mode, Enter or **Advance Real-time Input** advances the cursor by the selected duration. In automatic mode, the duration and tempo set the step. Held MIDI notes continue with a tie.
- **Add → Rhythm and Tuplets** contains grace notes, ties, beam grouping, additional durations, and tuplets. In **Custom Tuplet**, enter the ratio of actual to normal notes, such as **5:4**.
- **Add** inserts measures before or after the selection or appends them. **Tools** can delete time, split at the selected note, or join a range of measures. **Add → Repeats and Rehearsal Marks** adds repeats and jumps and shows editable fields for the selected mark. **Save with Repeats Unrolled** opens the picker to save a separate MSCZ copy.
- **Tools → MIDI Input and Remote** connects to a USB keyboard or searches for a Bluetooth LE keyboard. To learn an assignment, select a command, play the note or move the controller, and close the dialog. Note audition uses installed sound packs. **Format → Drumset → Sound** sets pad positions, and **Kit** sets the number of columns.
- **Tools → Editor controls → Windows & Tabs** lists the full score, open and closed part tabs, and panel visibility controls. Closing a tab keeps the part in the document. Reopen it from this overview or **Parts…**. **Preferences → Canvas** can disable swipe-to-close for tabs.
- **Tools → Editor controls → Display Mode** offers five MuseScore layout modes. The mode picker is also available in the wide status bar. Click the zoom percentage for Page width, Whole page, and Two pages presets. Page view places adjacent pages in the same viewport. The wheel scrolls vertically, **Shift + wheel** scrolls horizontally, and **Ctrl + wheel** zooms around the pointer. **PgUp** and **PgDown** scroll by a screen. Add **Ctrl** to move by a page.
- **View → Navigator** shows page thumbnails. **Edit → Go to Measure** (Ctrl+F) jumps by measure number. **View → Timeline** (F12) shows instrument activity, score metadata, and the current playback measure. **Marks** switches to tempo, key signatures, time signatures, rehearsal marks, and repeats. Swipe the Timeline or use Shift with the wheel to scroll horizontally.
- Saving a new or changed MSCZ embeds a PNG thumbnail of the first page with a 512-pixel long edge. Exporting a part as MSCZ embeds that part's thumbnail. Thumbnail rendering uses a separate EGL surface and restores the window context afterward. Large PNG exports are tiled to preserve transparency and resolution.
- Recent scores and Library offer grid and list views, search and sorting. The app uses the MSCZ cover or renders the first page from the local copy and caches the thumbnail separately. Recents holds up to 32 entries within 128 MB. Library holds up to 128 entries within 512 MB.
- **File → Export** supports the current page, all pages, or individual numbers and ranges for PDF, PNG, and SVG. For example, **1, 3–5, 8** uses positions counted from the first page. PDF combines selected pages in one file. PNG and SVG prompt for a folder when multiple pages are selected.
- Palettes, Layout, Instruments, Properties, Selection Filter and History share left or right tabs. Mixer, Timeline, Piano and Percussion share top or bottom tabs. Drumset stays at the bottom. Drag the dotted grip to detach a movable panel. Note input docks at the top. Playback and Extensions snap to the top or bottom. Navigator retains corner snapping. Dialogs stay floating.
- Pinch a window with two fingers to resize it, or move both fingers in the same direction to reposition it. With a mouse, drag any edge or corner. Tap the visible part of a covered panel to bring it forward. With one score open, **Ctrl+Tab** cycles through panels, **Alt+arrow keys** moves the selected panel, and **Alt+Enter** closes it.
- Workspaces save panel visibility, position, size, docking, and stacking order. In-app dialogs retain their position, size, and docking until the app restarts. In v2026.12.64, the interactive native ribbon splash replaces the original static desktop image after the Android system splash. **Preferences → General** sets 1–15 seconds of inactivity before the animated departure, or disables it with **Turn off**. **OK** saves the setting for future launches, and **Reset preferences** restores five seconds. The launcher icon uses the original mark on a solid blue background and follows the launcher's chosen shape.
- Menus support Alt mnemonics, arrow keys, and Enter. **Format** changes or resets the stretch of selected measures. **Tools** contains the available editing commands, and **Help** opens the built-in guide.

### Additional interface features

- Tap an instrument row in the **Timeline** to select its measure. For a range, enable **Range** and tap both ends. Selections in the score appear in the Timeline.
- **Tools → Editor controls → Customize Note Input Toolbar** shows or hides individual buttons. Button sets are saved per workspace. Arrow keys move focus, Space toggles a button, and Enter closes the dialog.
- **View → Workspaces → Manage workspaces…** creates and renames layouts. **Detach Palettes** and **Detach Properties** in **Tools → Editor controls** undock their panels.
- **File → Save to Library** saves an independent local copy. **Home → Library** supports searching by title and changing the sort order. **File → Open from Downloads** opens the app's scores from `Download/MuseScore`.
- **Selection Actions** provides similar item and section selection. Select range mode and tap the first and last measures on the relevant staves. **Add or remove items** and Ctrl+click add or remove elements, and Shift+click extends the range.
- On touch, hold a selected notation element or handle for 350 ms before dragging; a quick swipe scrolls the score. Mouse, note entry and palette drag keep their immediate behavior. The change applies when you release the finger or mouse button. Left and right arrows move between notes and rests, and holding Shift extends the selection. Page Up and Page Down scroll through the score.
- **Edit** includes the selection filter, Go to Measure, rehearsal mark search, undo history, and shortcut settings. Copy and cut use the Android clipboard. Large passages are kept within MuseScore. **Copy Lyrics** copies lyrics for pasting into other apps.
- **Plugins** enables the built-in **Color Notes**. **Help → MuseScore Studio Handbook** opens the full official handbook.

## Palettes and specialized notation

**View → Palettes** uses 29 desktop palette sets. **Master** and **More elements…** show additional elements. **Search** finds items by name, and **Symbols** opens the SMuFL glyph catalog. Select a note or range and tap a palette cell. Drag a palette cell onto a note or rest to apply it at the drop location.

**Edit mine** lets you add and remove cells in **My palette**. **Import** and **Export** open the system file picker for .mpal palettes containing notation elements. Guitar bends, slides, and hammer-ons and pull-offs appear in **Guitar**, **Pitch**, and **Lines**. **Format → Element Properties** includes bend timing, line appearance, and slide playback style.

## Text, harmony, and note tools

- **Add → Text and Harmony…** adds text to the score. Double-tap text or use **Edit → More commands → Edit Selected Text** or **F2** to open the editor. Tap to place the cursor or drag over the text to select it. Formatting controls are in the top toolbar. **Done** applies the edit, and **Cancel** restores the original text.
- **Properties → Text → Text style** applies a style to selected regular, staff, or system text. The list includes custom styles from the score.
- For lyrics, select a note and **Lyrics** or press **Ctrl+L**. The toolbar arrows move between notes, **Hyphen** connects syllables, **Extend** extends a melisma, and **−/+** switch verses. Space, hyphen, and underscore at the end of a syllable also advance the cursor.
- **Chord Symbol** (**Ctrl+K**), **Roman Numeral Analysis**, **Nashville Number**, and **Figured Bass** are available in the same menu. In chord symbol entry, **Tab** and **Shift+Tab** move between notes. **Tools → Realize Chord Symbols…** converts selected chord symbols into notes using the symbols' settings or a chosen interpretation, voicing, and duration.
- **Add → Fretboard Diagram** opens a grid for dots, markers, and barrés. Double-tap a diagram to edit it. The shape picker cycles through built-in fingerings for the chord. **Add → Fretboard Diagram Legend** inserts a frame with diagrams from the score. Select the legend and open **Format → Fretboard Diagram Legend…** to reorder it.
- **Tools → Transpose…** accepts a key or interval and offers **Transpose entire score**. **Tools → Editor controls → Concert Pitch** toggles concert pitch. **Tools** also includes **Enharmonic Spelling**, **Explode**, **Implode**, and renumbering rehearsal marks.

## Building the APK

Install a JDK with `javac` and `keytool`, Python 3, CMake 3.22 or later, Ninja, `zip`, Android SDK Platform 35, Build Tools 35.0.0, and NDK r28c. `d8` packages the Activity bridge into the APK. During configuration, CMake downloads the pinned HarfBuzz 12.3.0 and OpenAL Soft 1.24.3 dependencies.

```sh
export ANDROID_SDK_ROOT=/path/to/android-sdk
ports/android/build-apk.sh
```

By default the script builds and debug-signs an APK for `arm64-v8a` and Android 11 (API 30) or later. The package uses the manifest's version and is saved under `ports/android/build/`. Override paths with `ANDROID_NDK_HOME`, `ANDROID_BUILD_TOOLS_DIR`, `ANDROID_PORT_BUILD_DIR`, and `ANDROID_PORT_CMAKE_DIR`.

For a release, set `ANDROID_RELEASE_SIGNING_DIR` to a private directory containing `studio.p12` with alias `studio`, `studio.lineage` and the `password` file. This disables debug mode and uses APK Signature Scheme v3. Preserve the existing signing lineage for updates. Keep the key and password outside the source tree.

## Sight-reading mode (v2026.12.64)

Open **View → Sight-reading mode**, or choose it from the display-mode picker, to enter a read-only sheet view. Android requests portrait orientation and fullscreen system bars and keeps the screen awake while reading. The bottom overlay contains **Exit**, playback/pause, horizontal/vertical scrolling, fit-to-page and page number. It hides after 3.5 seconds of inactivity without shifting or resizing the sheet. Touch, swipe, wheel or key input brings it back, and it stays visible while a finger is held down or keyboard/accessibility control is in use. A first touch where a hidden control used to be does not activate that invisible control.

Use two fingers to zoom or swipe to move through pages. Tap a note during playback to seek without editing the score; at pause, change position without starting playback; while stopped, prepare playback from the tapped note. Manual scrolling temporarily suspends following the playhead. Tap the percentage to open a listening-tempo control (25–200%, step 5%, ± buttons or reset by tapping the displayed value). The selected value previews during slider movement and applies on release. Musical position, pause and A–B boundaries are retained; score tempo and exported audio are unchanged. Exit returns the original editing layout, zoom and Android system settings.

System orientation, real multitouch and keeping the screen awake still need physical Android confirmation. The Linux runner has exercised the native reader geometry, both axes, playback, hiding controls and live tempo.

## Interactive startup (v2026.12.64)

Tap a ribbon or run a finger over it to bend the surface and pluck a synthesized string. Three fast taps start the ribbon departure, and tapping the logo replays the introduction. Startup sound is enabled by default, without a speaker control; the links open MuseScore.org and GitHub. **Escape**, **Back** or **Enter** skips to the editor; **Space** holds the pose and **R** restarts the introduction. When reduced-motion settings are enabled, startup uses a short fade. Sounds are generated locally and their audio context is released on entering the editor.

## Playback controls

Starting playback opens a panel with pause, resume, stop, and a position slider. **Space** toggles playback and pause, **Ctrl+Space** stops, and **Shift+Space** starts from the selected note or the beginning of the selection. **View → Toolbars → Playback controls** shows the panel before playback begins. **Tools → Editor controls → Follow Playback** controls automatic scrolling in the score and Timeline.

Seeking restarts sustained notes that span the target position using the current MIDI settings. **Tools → Editor controls → Play Repeats** and the corresponding button in the wide playback panel determine whether playback follows repeats. Changing the setting stops playback. The next run uses the selected setting. The timeline includes trailing rests.

**Tools → Editor controls → Playback Tempo…** and the percentage button in the wide panel set listening tempo from 25% to 200%. In the normal editor the change applies on the next run and preserves pitch. In Sight-reading mode (v2026.12.64), the listening-tempo overlay also applies changes live, preserving musical position and pause. Audio, MIDI, and LRC exports use the score tempo.

**Tools → Editor controls → Play Chord Symbols** controls chord symbol sound during playback. Changes apply on the next run. Exports use the score's chord symbol settings.

To loop, select a range in the score or Timeline and enable **Tools → Editor controls → Loop Selection (A–B)**. The wide playback panel has an **A–B** button. Seeking stays within the loop. Selecting the command again turns the loop off.

## On-demand sounds

**Preferences → Audio & MIDI → Sounds → Download all sounds** downloads the full 54.1 MiB MS Basic library. **Choose instruments…** offers search and multiple instrument selection. On first playback of a score, **Download missing sounds** fetches its required sounds. Instruments share MS Basic packs, so each pack is downloaded once.

Up to four packs download in parallel. After an interruption, the app reconnects automatically and requests the remaining bytes with HTTP Range. **Pause** closes the dialog and saves progress. Starting the download again resumes from the saved position, including after an app restart. After a SHA-256 check, the pack is available for offline playback.

The bank occupied 48.9 MiB in the earlier APK. In v2026.12.05, the APK dropped from 70.3 to 21.4 MiB. The `ms-basic-1` catalog contains 17 groups covering 309 sound variants and drumsets, along with the MS Basic license. [Sound packs](https://github.com/Econty/MuseScore-Studio-for-Android/tree/ms-basic-1)

Generate the published files and C++ catalog from the original SF3 with this command.

```sh
python3 ports/android/split_soundfont.py build-sound-packs --header ports/android/app/sound_pack_catalog.h
```

When updating MS Basic, change `RELEASE` in the generator and publish the result under a new tag. Keep the files used by already installed app versions.

## Testing the core on Linux

```sh
cmake -S ports/android -B build-android-host -G Ninja -DCMAKE_BUILD_TYPE=MinSizeRel
cmake --build build-android-host --target android_score_smoke
python3 ports/android/stage_assets.py build-android-host/assets --bundle-locales
build-android-host/app/android_score_smoke build-android-host/assets
build-android-host/app/android_score_smoke build-android-host/assets demos/adeste.mscx
build-android-host/app/android_score_smoke build-android-host/assets demos/goldberg.mscz
build-android-host/app/android_score_smoke build-android-host/assets --tablature src/importexport
```

The smoke test loads scores, lays out pages, and checks note entry, undo and redo, saving MSCZ, and reimporting MusicXML. Wizard and part tests cover 41 templates, initial settings, instrument editing, linked notes, and exporting separate parts. Playback testing checks the cursor within a measure and across a repeat. Reopening MSCZ, MXL, and MEI checks notes, repeats, and a Cyrillic title. LRC and MIDI tests cover Unicode and repeats. Tablature samples are opened by file name and file contents, saved as MSCZ, and reopened. Installation and Android Activity behavior still require testing on a device.

## Running the port's interface on Linux

The [v2026.12.68 release page](https://github.com/Econty/MuseScore-Studio-for-Android/releases/tag/v2026.12.68) is the distribution location for the Linux x86-64 archive. The packaged Linux binary was built on Debian 13 and requires glibc 2.38 or newer and libstdc++ with GLIBCXX_3.4.32. Extract the archive and run `./start.sh`. You can pass a score path as its first argument.

The `musescore_linux` target uses the same editor, OpenGL ES, and OpenAL as the Android port. To build on Debian or Ubuntu, install `libsdl2-dev`, `libegl-dev`, `libgles-dev`, `libopenal-dev`, `libstb-dev`, `libcurl4-openssl-dev`, `libssl-dev`, `libfontconfig-dev` (optional system font fallback), and `pkg-config`, and set `ANDROID_NDK_HOME` to the installed Android NDK. The system file pickers use `zenity`.

```sh
cmake -S ports/android -B build-linux -G Ninja -DCMAKE_BUILD_TYPE=MinSizeRel -DMUSE_BUILD_LINUX_UI=ON
cmake --build build-linux --target musescore_linux android_score_smoke
python3 ports/android/stage_assets.py build-linux/assets
mkdir -p build-linux/assets/branding
cp src/framework/learn/qml/Muse/Learn/resources/marc_sabatella.jpg build-linux/assets/branding/
build-linux/app/musescore_linux build-linux/assets build-linux/profile
```

To open a score at startup, add its file path after the profile directory. The Linux target uses local files. Android sound downloads, MediaStore, Android MIDI, and TalkBack require testing on Android; no physical-device result is asserted here.

## Performance

Touch movement requests a frame through Android Choreographer. Scrolling uses a texture of the visible score with extra coverage around the edges. The texture updates when scrolling outside that area, zooming, or editing. Direct rendering gives the engine the visible page bounds. OpenGL ES batches primitives in one vertex buffer, uses a shared glyph atlas, and clears the stencil within the bounds of complex paths.

A Linux test with software OpenGL ES rendered 50 frames after warmup at 1280 × 720. The scene included a page and the note input toolbar. For the second page of `goldberg.mscz`, median frame time fell from 95.0 to 5.3 ms, the 95th percentile from 122.8 to 6.0 ms, and OpenGL draw calls from 4,402 to four per frame. A longer scroll that refreshed the cache four times over 50 frames had a 95th percentile of 19.8 ms. Image comparisons checked note placement while scrolling, zooming, and refreshing after edits.

The audio thread decodes samples for the required sounds before filling the OpenAL queue. Sound changes reuse loaded samples. Prepared MIDI events are reused until the next score edit. A 12-second test on a Linux OpenAL software device with 128 simultaneous notes and two load threads completed without draining the queue. Thirty rapid stop and restart cycles passed. Output latency and memory usage still need to be measured on physical Android devices.
