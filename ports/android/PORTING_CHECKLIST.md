# MuseScore Studio porting checklist

**Released improvements through v2027.01.01 (not additional counted entries):** [v65](releases/v2026.12.65.md) unified sound/language downloads; [v66](releases/v2026.12.66.md) free windows, consistent controls, learning previews and E-Ink; [v67](releases/v2026.12.67.md) engine 4.7.8, six native FX, optional VST3 and new export formats; [v67.1](releases/v2026.12.67.1.md) four-edge docking and adaptive Navigator; [v68](releases/v2026.12.68.md) performance, TAB entry, Android file associations, immersive system bars and cutout layout. [v2027.01.01](releases/v2027.01.01.md) keyboard and mouse editing, 271/274 action IDs mapped and 314 binding records, 59/59 targeted Linux mouse checks, revised score wizard, Home gallery and Components. 45 downloadable language packs plus bundled English. APK 16.54 MB; Linux 17.51 MB. Physical Android HID testing remains open. Linux fixture/build results are distinguished from physical Android verification. The 250-entry denominator is preserved; one entry stays open when any functional requirement remains.


[Russian translation](PORTING_CHECKLIST.ru.md) · [Desktop interface comparison](INTERFACE_PARITY.md)

**80.4% of checklist tasks complete** · 201 of 250 counted entries (not a desktop parity score)

✅ Complete · ❌ Open

<!-- Recalculate the summary from all ✅ and ❌ task entries when updating the checklist. -->

Release **v2027.01.01** for Android arm64-v8a and Linux x86-64. Visual comparisons use **MuseScore Studio 4.7.8 for Linux**. [Port release](https://github.com/Econty/MuseScore-Studio-for-Android/releases/tag/v2027.01.01) · [Desktop release](https://github.com/musescore/MuseScore/releases/tag/v4.7.8) · [Release checklist](RELEASE_CHECKLIST.md) · [Release checks in Russian](RELEASE_CHECKLIST.ru.md)

The Android port supports basic editing and engraving, 41 templates, an instrument catalog, linked parts, playback with a moving cursor and scrolling, mixer sends, Muse Reverb, pan, mute and solo. It opens MSCZ, MSCX, MusicXML, MXL, MEI, MIDI and KAR, saves MSCZ, and exports MusicXML, MXL, and MEI. The Android target builds without Qt. [Build and feature documentation](README.md)

## 1. Files and projects

- ✅ Open MSCZ, MSCX, and other supported files through the Android system file picker. Support the Android Open with menu.
- ✅ Add recent files, document closing, and opening and switching between multiple scores.
- ✅ Use the system picker for the name and folder in Save As and Save a Copy. Canceling the picker keeps the current score open.
- ✅ Add **File → Save Selection**. Save selected measures and staves from a score or part to a separate MSCZ through the system file picker.
- ✅ Add Save to write to the original file and confirm overwriting it.
- ❌ On Android, test opening MSCZ and MSCX from different document providers, canceling the picker, and saving before opening another score.
- ✅ Use MSCZ covers and automatically render and cache the first page for scores without a cover.
- ✅ Add autosave, backups, and session recovery after the process exits.
- ✅ Add **File → Project Properties** for title, subtitle, composer, lyricist, arranger, translator, copyright, and source. Verify MSCZ saving, editing from a part tab, undo, and redo.
- ✅ Add creation date, work number, movement title, and movement number to **Project Properties**. Validate the date and store the values in standard MSCZ tags.
- ✅ View, add, rename, and remove custom fields in **Project Properties → Custom fields**. Save them in MSCZ, validate field names, and support undo.
- ✅ Test metadata exchange with MuseScore Studio 4.7.7 on desktop. Verify reading and resaving the date, work number, and a Cyrillic custom field in both directions through MSCZ.
- ✅ Compare the original bytes immediately before replacement, including same-size edits. Read back in-place Android writes before marking a score saved.
- ✅ Skip redundant recovery writes for an unchanged score and mixer. Verify across two 30-second intervals on Linux.
- ✅ Warn on pre-4.0 scores and route Save to a new file. Compare all 175 pitches and durations in the MuseScore 2.0.2 Amazing Grace demo with the 4.7.8 conversion.
- ❌ Add batch conversion and an import warning summary. Native scores now run compatibility passes before and after layout, undergo consistency checks and use Save As for older formats.

## 2. New score wizard, instruments, and parts

- ✅ Add title, subtitle, composer, lyricist, and copyright fields to the new score wizard for instrument-based and template-based scores. Put the title, subtitle, composer, and lyricist in a frame on the first page.
- ✅ Port search by name, category, and genre, category filtering, manual ordering, and soloists. Configure tempo, beat unit, and dotted beats. Apply the selected time signature, key signature, measure count, pickup, and tempo when creating a score from a template.
- ✅ Support instrument replacement and instrument changes within a score. Allow editing long and short instrument names. Expand staves in the instrument tree, toggle visibility and open staff properties. Edit empty-staff policies in instrument settings. Apply roster changes as one undo step and choose from 11 instrument orders.
- ✅ Add creating, removing, and linking staves, staff types, string tunings, drumsets, brackets, and joined barlines.
- ✅ Add empty and composite parts, copying instrumentation, style, and visibility, renaming parts, and resetting their formatting.
- ✅ Configure part instrumentation and staff and voice visibility. Open selected parts or all parts at once.
- ✅ Add multiline instrument names, compact instrument/staff gear popups, native pitch ranges, transposition, linked-staff creation, staged replacement and string editing. Confirm changes as one Undo operation; Cancel leaves the score unchanged. Verify Linux UI and MSCZ readback. [Details](STAFF_WINDOWS_PARITY.ru.md).
- ❌ On a physical Android device, test long instrument lists, name entry, part creation and settings, and instrument changes during playback.

## 3. Selection, clipboard, and editing

- ✅ Add measure and staff range selection in the score and Timeline, multiple selection, Select All, and Select Section. Use single, additive and two-tap range selection without a keyboard. Turn off selection and editing to navigate the score. Draw a range outline with the desktop selection geometry.
- ✅ Add Go to Measure and search by rehearsal mark name, select similar elements across the score or within a staff, and the selection filter. Separate voice toggles, chord note filters and notation element checkboxes.
- ✅ Integrate the Android system clipboard for cutting, copying, and exchanging passages between scores. Support normal paste and pasting at half or double duration.
- ✅ Add Copy Lyrics, context menus on long press or right click, and dragging selected elements and handles. Animate top-level, nested and score context menus on open and close.
- ✅ Show an animated touch magnifier over notation and inline text. Update dragged items and handles during the gesture and make the result undoable.
- ✅ Add undo history with the ability to jump to a specific edit, mouse and keyboard navigation, and remappable editing shortcuts.
- ❌ Test the system clipboard, touch, dragging, an external keyboard, and a mouse on physical Android devices.

- ✅ Separate quick swipe scrolling from intentional notation drag by a 350 ms hold and a 5-logical-unit threshold. Keep immediate note input, mouse and palette gestures; test against score selection and Undo on Linux.
- ✅ Share a magnetic position grid between Score Controls and Properties. Default to half a spatium in both axes for new profiles, preserve explicit existing settings, and test accumulated tiny movements, free positioning and undo.
- ❌ Confirm intentional notation drag, touch scrolling, snapping and cancelling on physical Android devices.

## 4. Note input, rhythm, and score structure

- ✅ Add **Repitch**, **Rhythm**, **Real-time (automatic/manual)**, and **Timewise**. Automatic input advances the cursor according to duration and tempo. Manual input advances it on command or Enter.
- ✅ Add an on-screen piano with octave switching, percussion selection, and note input from percussion pads. Expose single notes, chords, voices 1–4 and deletion on the touch toolbar.
- ✅ Add OpenAL auditioning for notes and percussion with installed sound packs. Port pad row, column, and position settings to the drumset editor.
- ✅ Add USB MIDI and Bluetooth LE MIDI input. Add MIDI Remote learning by note or CC for 16 commands.
- ✅ Add durations from longa to 1/1024, up to four augmentation dots, tuplets from duplets to nonuplets, and a custom ratio dialog.
- ✅ Add grace notes before and after the main note, standard and partial ties, laissez vibrer ties, beam grouping, and all four voices.
- ✅ Insert measures before or after a selection, append measures, delete measures or selected time, split at the selected position, and join a range.
- ✅ Add measure and staff properties, multimeasure rests, and forced breaks in multimeasure rests.
- ✅ Add start and end repeats, repeat counts, voltas, D.C./D.S., codas, and rehearsal marks. Port editing of text, jump markers, and volta numbers, and saving an unrolled MSCZ copy.
- ❌ Test USB and Bluetooth LE MIDI, key releases, pedals, audition latency, and automatic input on physical Android devices.
- ❌ Match the desktop MIDI port picker, advanced assignments, controller profiles, MMC, metronome settings, and real-time input tempo settings.

## 5. Palettes, symbols, and specialized notation

- ✅ Use the desktop clef, key signature, time signature, dynamics, and articulation sets in the basic and advanced Android palettes.
- ✅ Add palettes for tempo, pitch, accidentals, text, and keyboard notation.
- ✅ Add palettes for repeats, barlines, layout, brackets, beams, and lines.
- ✅ Add palettes for ornaments, breaths and caesuras, grace notes, noteheads, arpeggios, and tremolos.
- ✅ Add palettes for harp, guitar, fingering, fretboard diagrams, accordion, bagpipes, and handbells.
- ✅ Add the Master Palette, name and SMuFL symbol search, More elements, applying a palette item to a selection, and dragging onto a staff. Localize palette groups and items, support Russian search and use a compact grid.
- ✅ Store a custom palette and allow adding and removing cells. Import and export notation elements in .mpal format.
- ✅ Add guitar bends, slides, and hammer-ons and pull-offs from palettes. Edit bend timing, slide appearance and playback, tablature staves, tuning, capo settings, harp pedals, and drumset layouts.
- ✅ Port shared desktop palette scaling and per-category grids; verify rendering all 1,716 default/master cells and 71 original action glyphs, including equal 2/4 and 16/32 glyph scaling. Show a graphical drag preview and live 2× magnifier; apply, Escape, blank drop and Undo verified on Linux. [Details](PALETTE_PARITY.ru.md).
- ❌ Port the remaining graphical bend editor (the tremolo-bar editor is implemented), full management of multiple custom palettes, and .mpal archives with embedded images.
- ❌ Test rendering, touch, scrolling, and dragging palette items on a physical Android device.

- ✅ Preview a palette drop with the actual glyph and a magnifier. On a valid target render the real placement command in an independent score copy, keep the original score/Undo untouched until release and test cancellation, drop and Undo.
- ❌ Confirm live drop preview and responsiveness on physical Android, including large scores.

## 6. Text, harmony, and note tools

- ✅ Use the Android on-screen keyboard for metadata fields, library search, and workspace names. Keep the in-app keyboard available.
- ✅ Preserve explicit multiline names, UTF-16 caret/selection, CRLF paste and scrolling in the native text editor. Send multiline state to Android IME; verify two/three-line names and MSCZ round trips on Linux.
- ❌ Test the system keyboard on physical Android devices. Check autocorrect, language switching, on-screen and hardware keyboards, selection, and dismissing the keyboard while editing a score.
- ✅ Edit text directly on the score. Add text selection, canceling changes, bold, italic, underline, strikethrough, superscript, and subscript.
- ✅ Add the title, subtitle, composer and lyricist names, system and staff text, expressions, tempo, rehearsal marks, fingering, string numbers, and percussion indications.
- ✅ Enter and edit lyrics. Switch verses, navigate between notes, connect syllables with hyphens, and extend them with melismas.
- ✅ Enter standard chord symbols, Roman numerals, Nashville numbers, and figured bass.
- ✅ Add and edit fretboard diagrams, including dots, open and muted strings, barrés, and starting fret. Insert a legend from the score's diagrams.
- ✅ Transpose a selection or the whole score by interval or key. Toggle concert and written pitch and change enharmonic spelling.
- ✅ Exchange voices, use Explode and Implode, realize chord symbols as notes, fill measures with slashes, and toggle rhythmic slash notation.
- ✅ Reset note and rest grouping, renumber rehearsal marks, and remove empty trailing measures.
- ✅ Choose chord interpretation, voicing, and duration when realizing chords, or use the chord symbols' own options.
- ✅ Choose fingering variants from the built-in catalog and change fret marker types and diagram order in the legend.

## 7. Properties, style, and layout

[Remaining differences from 4.7.8](INTERFACE_PARITY.md)

- ✅ Edit score, selection and measure settings in the scrollable Properties panel (F8), including note tabs, empty staff visibility and part synchronization. Properties (F8) adds a responsive notehead grid, color swatches and style saving for supported settings.
- ✅ Bulk-edit shared properties of selected elements in **Element Properties**. The dialog supports offsets, padding, color, visibility, autoplace, playback, and resetting supported properties.
- ✅ Add basic measure and staff properties, text font size, tuplet number and bracket display, and transposition by interval or key.
- ✅ Edit dynamics velocity, capo position, the seven harp pedals, and string pitches in a selected tuning indication. **Staff Properties** supports scale, extra distance, hiding staff lines, and joined barlines.
- ✅ Add **Format → Page Settings** for paper size, orientation, odd and even page margins, staff size, and the first page number. Support inches, millimeters and applying settings to parts.
- ✅ Add **Format → Style** for staff and system spacing, headers and footers, numbering, music font, text sizes, hiding empty staves, and multimeasure rests. The Layout panel opens six localized dialogs. Style covers all 40 desktop sections; the original 122 missing target IDs and four related settings are accounted for below.
- ✅ Import and export **.mss** through the Android system file picker. Support resetting **Style** values, score positions, text overrides, and beams.
- ✅ Add system, page, and section breaks and horizontal, vertical, text, and fretboard diagram frames.
- ✅ Port measure stretch, measures per system, system locks, and moving measures between systems.
- ✅ Add **Format → Drumset** for sound MIDI numbers, names, staff positions, voices, stem directions, noteheads, and shortcuts. **.drm** import and export preserve custom noteheads and variants from the original drumset. Single-letter keys work in note input mode.
- ✅ Add **Format → Text Styles** with MuseScore's built-in text styles. Support font family and size, line spacing, font style, color, alignment, offset, and frame formatting.
- ✅ Add line and beam thickness, note spacing, minimum measure width, and courtesy clefs, key signatures, and time signatures to **Format → Style → Engraving**. Expand the choice of music fonts.
- ✅ Add staff line count and spacing to **Staff Properties**. Add **Capo Settings** with string selection, transposition mode, placement, and label.
- ✅ Divide **Element Properties** into **General**, **Notation**, **Text**, and **Playback**. Add option lists and support editing mixed selections with undo.
- ✅ Add properties for noteheads, stems, accidentals, slurs and ties, hairpins, barlines, clefs, and tuplet bracket direction and thickness. Show tuplet properties when a note in the tuplet is selected.
- ✅ Add selected text properties for font family, size, and style, alignment, scaling with the staff, frame, and frame colors. Add dynamics placement and volume settings.
- ✅ Add tempo and velocity overrides, individual note tuning, fermata duration, and breath pause duration. Preserve the tuning of a sounding note when seeking.
- ✅ Add a visual custom notehead picker in **Drumset** for whole, half, quarter, and double whole notes. Group glyphs by SMuFL category and support name search and previews in the score's music font.
- ✅ Create, edit, and remove drumset variants based on articulation, tremolo, or both. Save variants and noteheads in **.drm** and **MSCZ**. Add single-note tremolo and rolls to **Palettes → Tremolos**.
- ✅ Add actual duration, measure numbering offset, and navigation between measures to **Measure Properties**. Set local visibility, stemless notation, and hiding empty staves separately for each staff in the measure.
- ✅ Add staff type name and color, clef, time signature, key signature, staff line and barline display, notehead scheme, and rest merging to **Staff Properties**. Add tablature formatting and separate fonts for fret numbers and duration symbols.
- ✅ Select the style of regular, staff, and system text in **Properties → Text**. Restore its original formatting on undo.
- ✅ Add compatible presets and a reset option in **Staff Properties → Presets**. Preserve staff placement when switching presets. Match tablature presets to string count.
- ✅ Restore non-printing formatting glyphs, desktop Show controls and hit testing: system/page/section/no-break, system locks and hidden staves. Check actual Linux rendering, visibility toggling and print exclusion.
- ✅ Account for all **175 requested IDs**: 122 direct Style target IDs, 47 direct Inspector bindings, three native Inspector command routes and three metadata IDs. Verify the 126 total new/related Style controls via UI, native application, undo and MSCZ/MSS; verify specialized inspector scenarios (barlines, ornaments, articulation, meter, tremolo/fingering). [Static audit](PARITY_TARGET_STATUS.md) · [Inspector ledger](INSPECTOR_PARITY_53.md) · [Style registry](LAYOUT_STYLES.md).
- ✅ Add desktop Show controls, notehead parentheses and irregular-measure marking; fix the system-membership check for unlaid backing measures when changing multimeasure-rest settings.
- ❌ Continue visual comparison and complete remaining specialized editor/context/dialog differences (including the separate desktop time-signature properties dialog); direct binding counts do not establish pixel-perfect parity. [Model inventory](INSPECTOR_MODELS.md)
- ❌ On physical devices, test paper settings, system picking of **.mss** and **.drm** files, context properties, and hardware percussion shortcuts. Compare engraving and custom styles with desktop MuseScore Studio.

- ✅ Unify individual Properties and Style default-value reset arrows, including inheritance and mixed selections, and verify their enabled state and Undo; keep ordinary Undo distinct.
- ✅ Add a persistent Back row to nested Properties subpages while retaining selection and scroll position.

## 8. Interface and navigation

This section lists implemented features and remaining Android tests.

### Menus, toolbars, and status bar

- ✅ Group Edit commands, add desktop icons and verify submenu navigation by mouse and keyboard. Check Russian translation key ordering at compile time.
- ✅ Expand File, Edit, View, and Add and add working commands to Format, Tools, and Help.
- ✅ Add menu scrolling, keyboard navigation, and view mode and zoom controls in the status bar.
- ✅ Port the **View → Toolbars**, **Workspaces**, and **Show** submenus for mouse, touch, and keyboard use. Verify mouse and keyboard operation on Linux.
- ✅ Port the **Insert measures** context submenu for insertion after or before the selection and at the start or end of the score. Match the desktop shortcuts and verify insertion and undo on Linux.
- ✅ Translate the available score context menus and menu bar commands into Russian. Size popups to their contents and add padding between menu tabs and rows.
- ✅ Add the **File → Open recent** submenu with direct opening, recent-first order, and a command to clear the list. Disable the submenu when the list is empty.
- ✅ Group **Save a copy…** and **Save selection…** under **File → Save other**. Verify the full copy and selected passage against the desktop on Linux.
- ✅ Port **Tools → Voices** with all six voice exchange commands. Verify voice assignments and undo on Linux.
- ✅ Port **Tools → Measures** for splitting before the selected note or rest and joining selected measures. Verify both edits and undo against desktop score output on Linux.
- ✅ Port **Tools → Enharmonic spelling**, both desktop shortcuts, and respelling with sharps or flats. Verify concert and written spelling on a transposing instrument in Linux.
- ✅ Match **Tools → Remove selected range** and its two shortcuts. Check range deletion, barline joining, and undo against the desktop on Linux.
- ✅ Port **Tools → Copy lyrics to clipboard**. Compare copied lyrics with the desktop and verify the menu and shortcut on Linux.
- ✅ Port **Edit → Swap with clipboard**, its score context menu entry, and **Ctrl+Shift+X**. Verify the replacement, displaced clipboard contents, and undo against the desktop on Linux.
- ✅ Match desktop half-duration (**Ctrl+Shift+Q**) and double-duration (**Ctrl+Shift+W**) paste shortcuts. Keep **Ctrl+W** for closing scores and test migration of saved shortcuts.
- ✅ Toggle page margins, frames, irregular measure markers, and sound flags. Save status bar visibility for each workspace.
- ✅ Implement closing a score, selecting all or a section, cutting, copying, pasting, and pasting at half or double duration through the app clipboard.
- ✅ Add voice exchange, rhythmic slashes, grouping, enharmonic spelling, renumbering rehearsal marks, removing empty trailing measures, resetting beams, and resetting text styles.
- ❌ Port the remaining desktop commands and submenus, panel settings, and shortcuts. Verify copying notation between apps on Android and the Linux system clipboard. Added note, voice, measure and staff submenus.
- ✅ Add the Plugins menu, controls for enabling built-in extensions, and a native Color Notes port with undo.
- ❌ Port third-party extension installation and a compatible JavaScript extension and QML form runtime without Qt. The port adds a 32-entry native macro library and Courtesy Accidentals Add with passing tests.

- ✅ Increase the main menu text from 12 to 14 logical units; measure actual glyph widths and fit compact screens. Add desktop glyphs for the six Layout commands.

### View modes

- ✅ Cache three or more visible pages within 8,388,608 pixels. Measure repeated menu redraws on a 120-page score on Linux.
- ✅ Port page, continuous horizontal, continuous vertical, single-system, and floating layouts through the MuseScore engine. Verify rendering, playback cursor placement, and export after switching views on Linux.
- ✅ Display adjacent pages and select notes on any visible page. Port zoom around the pointer, horizontal scrolling with Shift, screen and page navigation, and the **Two pages** preset. Repeat the workflows on Linux.

- ✅ Add read-only Sight-reading mode with both scroll axes, pinch-to-zoom, fit/page number, tap-to-seek, play/pause and restoration of the editor state. Test native rendering and playback on Linux.
- ✅ Float the reader controls above the sheet, hide after 3.5 seconds, prevent invisible-button taps, keep controls visible during finger hold and enable keyboard/accessibility interaction. Add live listening tempo from 25% to 200% in 5% steps, retaining position, pause and loop boundaries.
- ❌ Confirm portrait request, fullscreen, wake lock, actual finger gestures, live tempo/audio, Android 16 tablet rotation/resizing and restoration of system/editor state on devices.

### Navigator and Timeline

- ✅ Add page thumbnails, Go to Measure by number, zoom selection, and toggles for invisible and non-printing elements.
- ✅ Show measure numbers and instrument activity in the Timeline and add scrolling and click-to-jump navigation.
- ✅ Add Timeline rows for tempo, key signatures, time signatures, rehearsal marks, and repeats. Switch between them with Marks and Parts.
- ✅ Highlight selected and currently playing measures in the Timeline. Verify repeat jumps and scrolling to the current measure.
- ✅ Implement two-way selection through the Timeline. Tapping a cell selects the part's measure. **Range** mode selects a range with two taps. Selections in the score are highlighted in the Timeline.
- ❌ Test selection on Android across multiple parts, in reverse order, across multimeasure rests, and with Shift+click.

### Dock panels and workspaces

- ✅ Add swapping dock sides, showing and hiding the note input toolbar, and resetting the layout.
- ✅ Add Editing and Review workspaces with independent saved layouts and restore the selected workspace on restart.
- ✅ Create and rename workspaces. Save the position, size, stacking order, visibility, and docking of each panel.
- ✅ Resize panels with two fingers or by dragging any edge with a mouse. Corners resize both dimensions.
- ✅ Allow mouse resizing from any edge for Windows & Tabs, Display Mode, Zoom, Workspaces, and Customize Note Input Toolbar.
- ✅ Move editor panels to a common native window system. The independent Score Controls Toolbar brings the workspace inventory to 16 panels, with independent visibility, position, resizing, docking and v5/v6→v7 profile migration. Test broad and narrow docking, floating and reopening on Linux.
- ✅ Group Palettes, Layout, and Properties in a tabbed sidebar with adjustable width. Dock the note input toolbar at the top.
- ✅ Allow floating windows beyond all four screen edges without resizing, while retaining magnetic docking, recovery and enlarged resize handles. Linux regression checks cover compact layouts, touch gestures and four-edge movement in v66–v67.1. [Window report](STAFF_WINDOWS_PARITY.ru.md) · [v67.1](releases/v2026.12.67.1.md).
- ❌ Port the remaining desktop panel groups and layout import.
- ❌ On devices, test saved layout migration, rotation, and overlapping floating panels.
- ✅ Implement choosing individual note input toolbar buttons, resetting the selection, and saving it per workspace.
- ❌ Test note input toolbar customization on Android, including keyboard navigation, persistence across restart, and upgrading from v2026.12.07.

### Windows and tabs

- ✅ Add visibility controls for every editor panel in the **View** menu and **Windows & Tabs** overview.
- ✅ Close the top dialog with the system Back button and close tabs with an upward swipe. Horizontal swipes scroll the tab strip. Closing a part tab keeps the part in the document and available from the window overview. Closing a changed score prompts to save.
- ✅ Port gestures and animations from the HTML prototype to OpenGL ES. Drag the title bar to move a window or double-tap it to close. Resize and move with two fingers. Docking shows an edge preview. Closing a panel collapses it toward the title bar as the content fades and blurs. Share the closing effect across dialogs and panels. Animate layer changes when switching docked tabs. Check window registration with window_inventory.py and share kinetic scrolling and scrollbar drawing across lists.
- ✅ Apply common theme geometry and color: radii 4/7/11/14 for compact controls, fields/buttons, menus and floating windows; square docked outer edges and notation geometry. Unify tabs, status controls, focus markers and auxiliary surfaces; audit intentionally rectangular primitives.
- ✅ Replace the static startup image with a native interactive C++/OpenGL ES scene: 220 sequential ribbon departures, 2× idle width, fixed arc-length chain travel, opaque rear bands, fine front/late ribbons, 3.5× camera push-in, 1.2× speed, real editor reveal, local randomized string synthesis in just-intonation D major pentatonic, default-on audio, replay, links, skip, reduced-motion fade and a configurable idle duration.
- ✅ Palettes, Layout, Instruments, Properties, Selection Filter and History share docked tabs; Mixer and Timeline support top/bottom. Drumset Tools now float, dock and resize; Playback detaches by a shared grip; Navigator docks on all four edges with responsive preview grid. Dialogs remain floating. [v67](releases/v2026.12.67.md) · [v67.1](releases/v2026.12.67.1.md).
- ✅ Hold an edge for 230 ms and drag with one finger. Show the selected accent-color resize outline growing over 150 ms and remove on release/cancel. Preserve square outer dock edges and rounded floating outlines, corner resizing, early swipes and normal mouse behavior. Unify six-point handling, including the playback grip.
- ❌ Verify native splash cold/warm start on physical Android API 30 / recent Android, both orientations, interactive bending, audio/focus, repeated replay/skip and reduced motion.
- ✅ Add a larger adaptive MuseScore icon with a solid blue background for Android icon masks.
- ✅ Add fallback fonts for UI text. Verify the checkmark, Shift, and Delete indicators in OpenGL ES.
- ❌ Test corner docking, title bar gestures, resizing, the system Back button, and mouse operation on physical Android devices.

- ✅ Use a common capsule scrollbar geometry and touch drag mapping for all long lists, preserving scroll-wheel/swipe and hiding the thumb when not needed.

### Home and help

- ✅ Show recent and library scores on Home with grid and list views, search and sorting.
- ✅ Add a local Home library with independent copies, title search, sorting, reopening, and confirmation before deleting a copy.
- ✅ Add **File → Open from Downloads** for scores in `Download/MuseScore` that the app can access through MediaStore.
- ✅ Add **Home → Open other…** and **File → Open…** to pick scores from local storage and available Android document providers.
- ❌ On Android, test the library and opening from Downloads across restarts, Cyrillic file names, storage quotas, missing files, and the prompt for unsaved changes.
- ✅ Support lesson search, video links and Classes in Learn.
- ✅ Link to the full MuseScore Studio handbook in Help and add a tutorial on saving scores to the library.
- ❌ Move the complete tutorials into the app and add context-sensitive help for individual tools.

### Interface testing

- ✅ Check the syntax of changed Android C++ sources without building an APK.
- ✅ Build the implemented changes in section 8 and run editing, clipboard, Color Notes, and navigation tests on Linux.
- ✅ On Linux, verify hit targets on Home, menus, and navigation dialogs at several window sizes.
- ✅ Build and run the port's interface on Linux and test all eight top-level menus, dialogs, tabs, and palette scrolling with an open score.
- ❌ Match the desktop interface and behavior. Compare the remaining context menus, playback panel layout, inspector contents, and first-run wizard. The port now matches the main navigation, wide transport grouping, dock/status tab styling and a read-only Publish preview with local export. Full desktop publishing and Android device testing remain open.

On Linux, testing covered note and measure context menus, element, measure, and staff properties, and moving and resizing windows with a mouse. The system picker opened an MSCZ and saved a two-page PDF. These results apply to the Linux build.

- ❌ Test control placement, hit targets, and landscape gestures on physical Android phones and tablets.
- ❌ Test mouse, stylus, and external keyboard inputs on physical Android devices.

## 9. Playback, sound, and mixer

- ✅ Reuse OpenAL during seeks and remove consumed buffers on starvation. Exercise a forced synthesis delay on Linux.
- ✅ Add pause, resume, stop, seeking, playback from the current position or selection, elapsed time, and measure and beat indicators. On Linux, test the OpenAL playback clock during pause and seek, restarting sustained notes that span a seek, and trailing rest duration.
- ✅ Add **Follow Playback** to toggle automatic scrolling.
- ❌ Test playback controls on Android while switching apps, pausing, seeking, and changing audio output.
- ✅ Add **Play Repeats**. Recalculate playback duration and cursor position when repeats are toggled.
- ✅ Adjust listening tempo from 25% to 200% with pitch preserved, and keep the cursor, selection, and seeking synchronized. In Sight-reading mode apply live updates after releasing the slider, preserving the score and the musical playhead.
- ✅ Add **View → Play Chord Symbols** to play the score with or without sound for chord symbols.
- ✅ Add A–B looping over the selected range with playback panel markers, pause, and seeking within the loop.
- ✅ Add a metronome and count-in.
- ✅ Port MS Basic preset selection, pan, stereo meters, master, Audio FX with Muse Reverb and two sends. Verify bypass and decay with an impulse test.
- ✅ Save and restore mixer settings in the project.
- ❌ Add sound profiles, expressive playback, sound flags and online sounds. One local SF2/SF3 can now be installed and toggled against MS Basic.
- ❌ Port Muse Sounds once an Android-compatible MuseSampler library and distribution terms are available.
- ❌ Verify output switching, audio focus and wired and Bluetooth disconnection on devices. Output selection, focus change handling and pause on disconnect are implemented.

- ✅ Seek to a touched note during playback using its actual performance time (including repeats and tempo); retain active part, selection and A–B loop. Keep swift scrolling distinct from seek and editing.

### APK size and on-demand sounds

- ✅ Measure the contribution of MS Basic and other large files. In the v2026.12.04 APK, the bank used 48.9 MiB of 70.3 MiB. The native library used 12.9 MiB and the largest font used 1.7 MiB.
- ✅ Publish 17 MS Basic packs grouped by sound family on GitHub with a license and catalog. Preserve all 309 sounds and drumsets. [Packs and license](https://github.com/Econty/MuseScore-Studio-for-Android/tree/ms-basic-1)
- ✅ When Play is pressed, show **Download missing sounds**, the instruments affected, and the download size. Support background downloading, progress, cancellation, error handling, and retrying.
- ✅ Store downloaded packs inside the app for offline playback.
- ✅ Add **Preferences → Audio & MIDI → Sounds** to download all 17 packs or those for selected instruments. Shared and previously installed packs download once.
- ✅ Keep partial files between launches, reconnect automatically, and resume with HTTP Range. Download up to four packs in parallel and check SHA-256 before installation. Test interrupted connections, pausing, and resuming from the saved byte.
- ✅ On Linux, compare all 309 sounds with the full bank and verify cursor movement with multiple packs. OpenAL reported the playback position without draining its queue. The APK dropped from 70.3 to 21.4 MiB.
- ❌ On a physical Android device, test clean installation, the download dialog, connection loss, replay in airplane mode, and smooth cursor movement.

## 10. Formats, export, and printing

- ✅ Export MIDI (`.mid`) from the current score or part. Provide a toggle to expand repeats.
- ✅ Port the RPN setting for MIDI export.
- ✅ Import MIDI (.mid and .midi) and KAR with track selection, quantization from 1/8 to 1/64 and optional lyrics. Supports SMF types 0 and 1 with ticks per quarter note.
- ❌ Complete MNX import, MusicXML/MEI options, import warnings and remaining batch operations. MNX export via the upstream serializer and batch audio export are implemented in v67; do not count this compound entry complete yet.
- ✅ Add Guitar Pro (`gtp`, `gp3`, `gp4`, `gp5`, `gpx`, `gp`) and Power Tab (`ptb`) import through the desktop importers.
- ✅ Import unencrypted TablEdit (`tef`, format version 10).
- ❌ Test Guitar Pro, Power Tab, and TablEdit accuracy with complex scores and opening files through the Android system picker.
- ❌ Port Capella (`cap`, `capx`), Band-in-a-Box (`mgu`, `sgu`), Bagpipe Music Writer (`bmw`, `bww`), MuseData (`md`), and Overture (`ove`, `scw`) import.
- ✅ Export the current page or all pages to PDF using the physical paper size and vector outlines for notes and text. Render pages containing raster artwork as raster images.
- ✅ Export the current page or all pages as separate PNG and SVG files. Support white and transparent backgrounds and 150 or 300 dpi for PNG.
- ❌ Add Android system printing with page ranges and margin cropping options. Test complex graphics and file saving on a physical device.
- ✅ Export WAV and FLAC from the current score or part using MS Basic and mixer settings, with progress and cancellation.
- ✅ Add MP3 (192 kbps) and OGG Opus (128 kbps) to background audio export.
- ✅ Add AAC audio and MP4 H.264/AAC video export, including page, reflow and full-page-width fixed-camera modes. Also support WAV/FLAC parameters, MP3/Opus bitrate and 32-bit floating-point WAV. Real Linux exports verified in [v67](releases/v2026.12.67.md); physical Android verification remains separate.
- ❌ On Android, test saving WAV and FLAC to Downloads, cancellation, low disk space, and exporting after downloading a sound pack.
- ✅ Export standard LRC from the current score or part with timestamps, repeats, and Unicode.
- ✅ Export enhanced LRC with word and syllable timestamps.
- ✅ Add BRF braille export in [v67](releases/v2026.12.67.md). The full interactive music-braille implementation remains a separate open task.
- ✅ Use the system picker for export names and locations, including separate MSCZ parts. Allow picking a folder when exporting several PNG or SVG files.
- ✅ Select individual pages and ranges for PDF, PNG, and SVG. Write selected PDF pages to one document and multiple images to the chosen folder.
- ✅ Export selected parts as separate MSCZ files, a ZIP archive or a combined PDF in score order.

## 11. Preferences, accessibility, plugins, and services

- ✅ Add Preferences with live interface scaling from 20% to 120% and 1:1 desktop sizing (90% by default), gesture controls under Canvas, save, cancel and reset.
- ✅ Add light and dark themes, high contrast and warm score paper. Save note audition and follow playback settings. Open MIDI settings from **Audio & MIDI**.
- ✅ Align Home and Score tabs with the desktop, measure localized labels and use Noto Sans for regular and bold interface text.
- ✅ Adapt the 880 × 640 Preferences layout with nine icon categories, independent scrolling, a language list, startup choices, theme previews and seven accent colors.
- ✅ Persist initial score zoom, wheel precision, audition duration and the recovery interval. Read earlier preference files.
- ✅ Edit shortcuts in Preferences, reject duplicate assignments and discard unconfirmed changes with Escape.
- ✅ Port desktop score inversion including dark theme only. Use the same page settings in the magnifier and navigator.
- ✅ Add RGB page and background colors, eight bundled textures, a background per theme and a separate appearance reset.
- ✅ Pick custom page and background images using the system file browser and retain local copies across restarts. Verified on Linux; the Android provider still needs device verification.
- ❌ Port the remaining color, canvas, input, percussion, audio, MIDI, path, import, saving, and publishing settings. All 15 sections now open. New pages expose a subset of desktop options.
- ✅ Support system language and optional locale selection. English is bundled; Russian and 44 other completed locale variants are available as downloadable packs in v2027.01.01, with stable IDs and migration. Main menus, Preferences, and primary controls are translated.
- ❌ Complete the remaining 24 of the 70 locale variants, including compound labels, messages, help and catalogs. v2027.01.01 ships 45 downloadable packs and bundled English, adding Scottish Gaelic and Vietnamese; all 45 public pack checksums were verified. Review translation quality, RTL and long-label layout separately.
- ✅ Add an Android accessibility tree for named OpenGL controls, button activation, keyboard focus, and a high-contrast toggle.
- ❌ Test TalkBack on a device. Add semantics for the score area, input fields, and scrolling lists.
- ✅ Add a braille panel that reads selected notes and rests, navigates between notes, and accepts input from on-screen dots or six-key chords.
- ❌ Port the full music braille symbol set and navigation through the braille version of a complete score. Test with an external braille display.
- ✅ Import, replace, run, and remove one local extension with an approved score command. Keep the built-in Color Notes toggle.
- ❌ Port the full extension manager and score API. Support desktop QML extensions.
- ❌ Expand compatibility of the optional VST3 host introduced in v67. Linux fixtures and a private Android ARM64 Gain test passed; broader compatible Android plug-ins, platform/ABI and redistribution constraints remain open. No proprietary MuseFX or arbitrary desktop binaries bundled.
- ❌ Port MuseScore accounts, opening and saving from the cloud, publishing scores and audio to Audio.com, upload progress, and cloud file management. The port provides browser account access, system file providers and a mock-tested desktop API protocol core; live authorization and sync await approved configuration and transport. [Details](CLOUD_ACCOUNT.md).
- ✅ Link to the MuseScore Studio handbook, provide a local report for the version, OpenGL, sounds, and storage, and add a manual GitHub update check for the Android port.

## 12. Build and release engineering

- ❌ Separate the Android port into its own source tree without desktop Qt/QML dependencies if the Qt-free requirement applies to the entire repository. Verify it with a clean build.
- ✅ Support desktop-compatible MSCZ attachment names and render embedded SVG and SVGZ paths, transforms, solid fills, and strokes. Preserve original attachments when editing and export supported paths to PDF and SVG.
- ❌ Add SVG gradients, masks, filters, text, and references. Verify remaining embedded images, fonts, and complex elements in OpenGL ES.
- ✅ Use Android system font fallback for Chinese, Japanese, and Korean text in the interface, score, PDF, and SVG. Verify sizes, bitmap glyphs, and vector outlines from font collections.
- ✅ Preserve subpixel staff lines in OpenGL ES. Check all five lines at 80%, 100% and 125% on Linux. Thin staff lines retain a minimum weight at overview zoom. Downscaled text, icons and music symbols use filtered alpha masks. Window rendering requests 4× MSAA with 2× and single-sample fallbacks.
- ✅ Use offscreen OpenGL ES for `painterForImage` and `saveAsPng`, page thumbnails in the Navigator, and embedded MSCZ thumbnails. Share framebuffer readback between thumbnails and tiled PNG export.
- ✅ Open sample MSCX 1.14 and 2.06 files and save them as MSCZ. Verify pitches, playback event and measure counts, metadata, and part names after reopening.
- ❌ Test two-way interchange with desktop MuseScore. Compare ties and slurs, formatting, linked parts, and sound settings across score versions.
- ❌ Test interface behavior, responsiveness, audio latency, memory usage, backgrounding, and restoration on physical devices.
- ❌ Test clean installation and in-place upgrade from earlier supported public releases to v2027.01.01 on physical Android; preserve scores and settings. Production signing/lineage, ZIP/DEX/ELF and alignment checks passed; device coverage is still open. [Release verification](RELEASE_CHECKLIST.md).

- ✅ Verified final v2027.01.01 APK and Linux archive: unchanged signing certificate, SHA-256 of both published assets, targeted Linux UI checks and extracted Linux launch; all 59 mouse checks passed. Windows v63 preview remains separate. [v2027.01.01 verification](releases/v2027.01.01.md).

## Proposed work order

1. Finish desktop mouse/keyboard workflows and specialized dialogs; prioritize large-score responsiveness and physical Android input checks.
2. Complete graphical guitar bends, custom palettes, advanced MIDI and remaining file imports/batch workflows.
3. Complete localization, workspace/preferences parity, accessibility and music braille; expand compatible plug-ins and authorized services.

## Reference source files

- [Desktop menus and commands](../../src/appshell/qml/MuseScore/AppShell/appmenumodel.cpp)
- [Desktop palettes](../../src/palette/internal/palettecreator.cpp)
- [Desktop playback controller](../../src/playback/internal/playbackcontroller.cpp)
- [Desktop export dialog](../../src/project/qml/MuseScore/Project/internal/Export/exportdialogmodel.cpp)
- [Import and export modules](../../src/importexport/CMakeLists.txt)
- [Current Android interface](app/native_activity.cpp)
- [Android build configuration](CMakeLists.txt)
