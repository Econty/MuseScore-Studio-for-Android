# Inspector: closure ledger for the 53 previously unbound IDs

This ledger tracks the unique IDs in the prior 4.7.8 desktop model inventory. It is not a claim of visual or behavioral 1:1 parity: the port renders its own inspector instead of running the original Qt Quick widgets. All changes use the engraving engine and its undo stack; complex controls that still use a functional fallback are identified explicitly.

| Desktop IDs | Implementation |
| --- | --- |
| TEMPO_EASING_METHOD | Native easing enum in Playback, on gradual tempo change |
| VOICE | Voice numbers with current-voice assignment, available to eligible voice/position model elements |
| TPC1, FBPARENTHESIS1, PITCH, FBPARENTHESIS2, FBPARENTHESIS3, FBPARENTHESIS4 | Ambitus top/bottom spelled pitch and octave; raw pitch IDs participate in the desktop “Update to match notes on staff” operation |
| ARTICULATION_ANCHOR | Auto/Above/Below placement buttons |
| BARLINE_TYPE | Actual native barline type, mapped from bitflag storage |
| PLAY_COUNT_TEXT, PLAY_COUNT_TEXT_SETTING | Automatic/custom/hidden repeat labels; custom text when enabled |
| STAFF_BARLINE_SPAN_FROM, STAFF_BARLINE_SPAN_TO | “Set as staff default” commits staff span and endpoints using the same native staff properties; desktop presets Default / Tick 1 / Tick 2 / Short 1 / Short 2 set the native span values, grouped under Show more |
| DURATION, DURATION_TYPE_WITH_DOTS | Not writable inspector fields in desktop; duration-dependent stem/hook availability is obtained from engraving objects, and feathering eligibility follows the original duration rules |
| BEND_SHOW_HOLD_LINE, GUITAR_DIVE_TAB_POS, VIBRATO_LINE_TYPE | Bend/hold-line, dive placement, dip vibrato controls |
| LINE_STYLE | Native line style enum |
| BRACKET_COLUMN, BRACKET_SPAN | Real BracketItem, overlapping-bracket column limit and stave count limit |
| HARMONY_DURATION, HARMONY_VOICING | Playback duration and voicing |
| FRET_FRAME_DIAGRAMS_ORDER | Inspector button opens existing Fret legend reorder dialog; validates permutation, uses engraving undo reorder |
| FRET_FRAME_H_ALIGN | Native horizontal alignment |
| FRET_FINGERING | Per-string numbered inputs in reverse string order (as desktop), native numeric input and Clear command |
| ORIENTATION | Native orientation |
| SIZE | Desktop notification for image dimensions; actual editable IMAGE_WIDTH/IMAGE_HEIGHT controls already exist |
| KEYSIG_MODE | Native key mode |
| BRACKET_HOOK_POS | Native bracket hook position |
| OTTAVA_TYPE | Native octave line type |
| BEGIN_HOOK_TYPE, END_HOOK_TYPE | Native hook types |
| BEGIN_TEXT_OFFSET, CONTINUE_TEXT_OFFSET, END_TEXT_OFFSET | X/Y controls for each native PointF property, preserving the other component |
| VIBRATO_TYPE | Native vibrato type |
| VOLTA_ENDING | Validated native repeat-ending list |
| MARKER_TYPE, POSITION | Native marker type and position |
| USER_MODIFIED | Custom beam-position toggle in expanded Beam tab |
| INTERVAL_ABOVE, INTERVAL_BELOW | Native OrnamentInterval, with eligibility and compatible interval qualities; trill quality and step arranged side-by-side |
| ORNAMENT_SHOW_ACCIDENTAL | Native accidental-visibility choice |
| STAFF_COLOR | Native staff line color with independent color-picker state |
| SCORE_FONT, SYMBOL | Native musical font dropdown; SYMBOL is internal reset metadata and is not shown in the original SymbolSettings.qml |
| SCALE | Paired time-signature width/height scale using native ScaleF, same increment and range as desktop, combined reset/style; shared courtesy checkbox uses native SHOW_COURTESY. The separate Time signature properties dialog is a follow-up (not one of the 53 missing PIDs). |
| TREMOLOBAR_CURVE, TREMOLOBAR_TYPE | Native 13-column/33-row click-to-edit curve, matching GridCanvas point insertion/removal, red path, blue points, 300 px height, plus native preset types and undo |
| TREMOLO_STYLE | Native tremolo style |
| TEXT_SCRIPT_ALIGN | Native superscript/subscript alignment |

47 missing IDs are direct bindings. 3 are surfaced through the original native commands (two staff defaults and fret-legend order). The other 3 are metadata/notification IDs, not additional editable fields in the original. Static inventories only recognize the 47 direct bindings, so six IDs are expected to remain in that report. Individual working property bindings do not establish a screenshot match: desktop conditional visibility, spacing, popovers, and iconography still require broader interactive comparison.

Regression tests use an original synthetic MusicXML fixture with articulation, trill, time signature, final barline a second sixteenth-note beam fixture, and a synthetic guitar score with a tremolo bar and fret diagram. Tests exercise actual inspector buttons or property input, engine state and undo. Run the integrated Linux android_score_smoke suite before declaring these controls verified.

Integrated verification (Linux): the full `android_score_smoke` passed, including the native articulation, ornament, barline presets/staff defaults, time-signature scale, tremolo grid point edit and per-string fingering scenarios. Undo of a non-note control can clear selection, so the regression reselects that object and checks its full original state. Mouse clicks in the running port also confirmed the tremolo graph changes and restores. Full per-model visual/interaction parity and physical Android verification remain open.
