# Inspector model inventory

Reference: MuseScore Studio 4.7.8. The inspector sources match the bundled 4.7.7 tree.
This static inventory compares property names. A match does not establish identical behavior.

## Desktop model types

ACCIDENTAL, AMBITUS, ARPEGGIO, ARTICULATION, A_TEMPO, BARLINE, BEAM, BEND, BRACKET, BREATH, CHORD, CHORD_BRACKET, CHORD_SYMBOL, CLEF, CRESCENDO, DIMINUENDO, DYNAMIC, EXPRESSION, FERMATA, FRET_DIAGRAM, FRET_FRAME, FRET_FRAME_CHORDS, FRET_FRAME_SETTINGS, GLISSANDO, GRADUAL_TEMPO_CHANGE, HAIRPIN, HAMMER_ON_PULL_OFF, HOOK, HORIZONTAL_FRAME, IMAGE, INSTRUMENT_NAME, JUMP, KEYSIGNATURE, LAISSEZ_VIB, LYRICS, LYRICS_LINE, MARKER, MEASURE_REPEAT, MMREST, NOTE, NOTEHEAD, ORNAMENT, OTTAVA, PARTIAL_LYRICS_LINE, PARTIAL_TIE, PEDAL, PLAY_COUNT_TEXT, REST, REST_BEAM, REST_REST, SECTIONBREAK, SLUR, SPACER, STAFF_TYPE_CHANGES, STEM, STRING_TUNINGS, SYMBOL, TAPPING, TEMPO, TEMPO_PRIMO, TEXT_FRAME, TEXT_LINE, TIE, TIME_SIGNATURE, TREMOLO, TREMOLOBAR, TUPLET, VERTICAL_FRAME, VIBRATO, VOLTA

## Property bindings by source

| Desktop source | Matching IDs | IDs without a direct binding |
| --- | ---: | --- |
| abstractinspectormodel.cpp | 2/2 | — |
| general/appearance/appearancesettingsmodel.cpp | 5/6 | USER_STRETCH |
| general/generalsettingsmodel.cpp | 4/4 | — |
| general/playback/internal/arpeggioplaybackmodel.cpp | 1/1 | — |
| general/playback/internal/breathplaybackmodel.cpp | 1/1 | — |
| general/playback/internal/fermataplaybackmodel.cpp | 1/1 | — |
| general/playback/internal/glissandoplaybackmodel.cpp | 1/1 | — |
| general/playback/internal/gradualtempochangeplaybackmodel.cpp | 1/2 | TEMPO_EASING_METHOD |
| general/playback/internal/noteplaybackmodel.cpp | 2/2 | — |
| inspectormodelwithvoiceandpositionoptions.cpp | 3/4 | VOICE |
| notation/accidentals/accidentalsettingsmodel.cpp | 3/3 | — |
| notation/ambituses/ambitussettingsmodel.cpp | 4/10 | FBPARENTHESIS1, FBPARENTHESIS2, FBPARENTHESIS3, FBPARENTHESIS4, PITCH, TPC1 |
| notation/articulations/articulationsettingsmodel.cpp | 0/1 | ARTICULATION_ANCHOR |
| notation/barlines/barlinesettingsmodel.cpp | 6/11 | BARLINE_TYPE, PLAY_COUNT_TEXT, PLAY_COUNT_TEXT_SETTING, STAFF_BARLINE_SPAN_FROM, STAFF_BARLINE_SPAN_TO |
| notation/beams/beammodesmodel.cpp | 1/2 | DURATION_TYPE_WITH_DOTS |
| notation/bends/bendsettingsmodel.cpp | 4/8 | BEND_SHOW_HOLD_LINE, GUITAR_DIVE_TAB_POS, LINE_STYLE, VIBRATO_LINE_TYPE |
| notation/brackets/bracketsettingsmodel.cpp | 0/2 | BRACKET_COLUMN, BRACKET_SPAN |
| notation/chordsymbols/chordsymbolsettingsmodel.cpp | 4/6 | HARMONY_DURATION, HARMONY_VOICING |
| notation/clefs/clefsettingsmodel.cpp | 2/2 | — |
| notation/dynamics/dynamicsettingsmodel.cpp | 9/9 | — |
| notation/expressions/expressionsettingsmodel.cpp | 1/1 | — |
| notation/fermatas/fermatasettingsmodel.cpp | 1/1 | — |
| notation/frames/fretframe/fretframechordlistmodel.cpp | 1/1 | — |
| notation/frames/fretframe/fretframechordssettingsmodel.cpp | 1/2 | FRET_FRAME_DIAGRAMS_ORDER |
| notation/frames/fretframe/fretframesettingsmodel.cpp | 14/15 | FRET_FRAME_H_ALIGN |
| notation/frames/horizontalframesettingsmodel.cpp | 5/5 | — |
| notation/frames/textframesettingsmodel.cpp | 9/9 | — |
| notation/frames/verticalframesettingsmodel.cpp | 11/11 | — |
| notation/fretdiagrams/fretdiagramsettingsmodel.cpp | 8/10 | FRET_FINGERING, ORIENTATION |
| notation/images/imagesettingsmodel.cpp | 6/7 | SIZE |
| notation/jumps/jumpsettingsmodel.cpp | 4/4 | — |
| notation/keysignatures/keysignaturesettingsmodel.cpp | 1/2 | KEYSIG_MODE |
| notation/lines/chordbracketsettingsmodel.cpp | 2/3 | BRACKET_HOOK_POS |
| notation/lines/glissandosettingsmodel.cpp | 6/7 | LINE_STYLE |
| notation/lines/gradualtempochangesettingsmodel.cpp | 2/2 | — |
| notation/lines/hairpinlinesettingsmodel.cpp | 2/2 | — |
| notation/lines/hairpinsettingsmodel.cpp | 5/5 | — |
| notation/lines/lyricslinesettingsmodel.cpp | 2/2 | — |
| notation/lines/ottavasettingsmodel.cpp | 1/2 | OTTAVA_TYPE |
| notation/lines/pedalsettingsmodel.cpp | 2/3 | END_HOOK_TYPE |
| notation/lines/slurandtiesettingsmodel.cpp | 4/4 | — |
| notation/lines/textlinesettingsmodel.cpp | 20/26 | BEGIN_HOOK_TYPE, BEGIN_TEXT_OFFSET, CONTINUE_TEXT_OFFSET, END_HOOK_TYPE, END_TEXT_OFFSET, LINE_STYLE |
| notation/lines/vibratosettingsmodel.cpp | 1/2 | VIBRATO_TYPE |
| notation/lines/voltasettingsmodel.cpp | 0/1 | VOLTA_ENDING |
| notation/lyrics/lyricssettingsmodel.cpp | 2/2 | — |
| notation/markers/markersettingsmodel.cpp | 2/4 | MARKER_TYPE, POSITION |
| notation/measurerepeats/measurerepeatsettingsmodel.cpp | 1/1 | — |
| notation/mmrests/mmrestsettingsmodel.cpp | 2/2 | — |
| notation/notes/beams/beamsettingsmodel.cpp | 7/8 | USER_MODIFIED |
| notation/notes/chords/chordsettingsmodel.cpp | 3/3 | — |
| notation/notes/hooks/hooksettingsmodel.cpp | 3/5 | DURATION, DURATION_TYPE_WITH_DOTS |
| notation/notes/noteheads/noteheadsettingsmodel.cpp | 9/9 | — |
| notation/notes/stems/stemsettingsmodel.cpp | 6/8 | DURATION, DURATION_TYPE_WITH_DOTS |
| notation/ornaments/ornamentsettingsmodel.cpp | 2/6 | ARTICULATION_ANCHOR, INTERVAL_ABOVE, INTERVAL_BELOW, ORNAMENT_SHOW_ACCIDENTAL |
| notation/playcounttext/playcounttextsettingsmodel.cpp | 0/2 | PLAY_COUNT_TEXT, PLAY_COUNT_TEXT_SETTING |
| notation/rests/restsettingsmodel.cpp | 1/1 | — |
| notation/sectionbreaks/sectionbreaksettingsmodel.cpp | 5/5 | — |
| notation/spacers/spacersettingsmodel.cpp | 1/1 | — |
| notation/stafftype/stafftypesettingsmodel.cpp | 14/15 | STAFF_COLOR |
| notation/symbols/symbolsettingsmodel.cpp | 2/4 | SCORE_FONT, SYMBOL |
| notation/tempos/temposettingsmodel.cpp | 2/2 | — |
| notation/timesignatures/timesignaturesettingsmodel.cpp | 1/2 | SCALE |
| notation/tremolobars/tremolobarsettingsmodel.cpp | 2/4 | TREMOLOBAR_CURVE, TREMOLOBAR_TYPE |
| notation/tremolos/tremolosettingsmodel.cpp | 1/2 | TREMOLO_STYLE |
| notation/tuplets/tupletsettingsmodel.cpp | 4/4 | — |
| parts/partssettingsmodel.cpp | 4/4 | — |
| text/textsettingsmodel.cpp | 17/19 | POSITION, TEXT_SCRIPT_ALIGN |
