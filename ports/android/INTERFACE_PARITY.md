# Desktop interface comparison · v2026.12.52

[Russian translation](INTERFACE_PARITY.ru.md) · [Porting checklist](PORTING_CHECKLIST.md)

Reference: MuseScore Studio 4.7.8 for Linux, Amazing Grace (two pages). The port uses the 4.7.7 engraving engine. At 100% scale, the original Preferences content measures 880 × 640. The new port uses the same space when available, plus a draggable title bar. The old port used 568 × 280.

| Area | Implemented in the port | Remaining differences |
| --- | --- | --- |
| Main window | Home and Score tabs sized to the translated text, active underline, Noto Sans regular and bold | Extra touch controls, different toolbar groups and partially translated palette and wizard labels |
| Preferences | Sidebar with icons, separate scrolling, Reset preferences, Cancel and OK | Nine of fifteen categories. MIDI mappings, Video, Percussion, Import, Folders and Braille have no dedicated pages |
| General and Appearance | Language list, startup and splash controls, two theme previews, high contrast and seven accents | Startup offers Home or a new score. Page and background images and individual colors are missing. The port adds warm paper and interface scaling |
| Canvas and Save & publish | Initial zoom, wheel precision, swipe option and recovery interval | Other navigation settings, publication and account controls |
| Note input, Score and Audio & MIDI | Note audition duration, follow playback, MIDI input and sound downloads | Full input and engraving options, device selection and mixer routing |
| Shortcuts and Advanced | Inline key assignment, conflict detection, reset, diagnostics and help | Full desktop command list, filtering, import/export and advanced preference table |

## Linux checks

Compared General, Appearance, Canvas, Save & publish, Note input and Audio & MIDI visually with the reference. Opened all nine port categories by mouse at 1280 × 800. Checked Russian labels and Page Down at 640 × 360. At that size the footer stays visible while the content scrolls. The two builds still differ in icon details, control rendering and page contents.

In the port, Ctrl+, opened Preferences. Undo rejected Ctrl+X, which was already assigned, and accepted Ctrl+K. Escape left the previous settings file unchanged. Confirming the edits in the unpacked build saved the shortcut and the new settings. After restart the wizard opened with no file argument. Passing Amazing Grace opened the score at 105% in the Russian dark interface with warm paper. Reset followed by Escape kept the saved settings.

Core checks passed on four inputs. Android signature, version and archive checks passed. Touch handling, physical keyboard input, audio and display scaling on an Android device still need verification.
