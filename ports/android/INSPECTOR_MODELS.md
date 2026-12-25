# Inspector model inventory

Reference: MuseScore Studio 4.7.8. The inspector sources match the bundled 4.7.7 tree.
This static inventory compares property names. A match does not establish identical behavior.

## Desktop model types

ACCIDENTAL, AMBITUS, ARPEGGIO, ARTICULATION, A_TEMPO, BARLINE, BEAM, BEND, BRACKET, BREATH, CHORD, CHORD_BRACKET, CHORD_SYMBOL, CLEF, CRESCENDO, DIMINUENDO, DYNAMIC, EXPRESSION, FERMATA, FRET_DIAGRAM, FRET_FRAME, FRET_FRAME_CHORDS, FRET_FRAME_SETTINGS, GLISSANDO, GRADUAL_TEMPO_CHANGE, HAIRPIN, HAMMER_ON_PULL_OFF, HOOK, HORIZONTAL_FRAME, IMAGE, INSTRUMENT_NAME, JUMP, KEYSIGNATURE, LAISSEZ_VIB, LYRICS, LYRICS_LINE, MARKER, MEASURE_REPEAT, MMREST, NOTE, NOTEHEAD, ORNAMENT, OTTAVA, PARTIAL_LYRICS_LINE, PARTIAL_TIE, PEDAL, PLAY_COUNT_TEXT, REST, REST_BEAM, REST_REST, SECTIONBREAK, SLUR, SPACER, STAFF_TYPE_CHANGES, STEM, STRING_TUNINGS, SYMBOL, TAPPING, TEMPO, TEMPO_PRIMO, TEXT_FRAME, TEXT_LINE, TIE, TIME_SIGNATURE, TREMOLO, TREMOLOBAR, TUPLET, VERTICAL_FRAME, VIBRATO, VOLTA

## Property bindings by source

| Desktop source | Matching IDs | IDs without a direct binding |
| --- | ---: | --- |
| abstractinspectormodel.cpp | 2/2 | — |
| general/appearance/appearancesettingsmodel.cpp | 6/6 | — |
| general/generalsettingsmodel.cpp | 4/4 | — |
| general/playback/internal/arpeggioplaybackmodel.cpp | 1/1 | — |
| general/playback/internal/breathplaybackmodel.cpp | 1/1 | — |
| general/playback/internal/fermataplaybackmodel.cpp | 1/1 | — |
| general/playback/internal/glissandoplaybackmodel.cpp | 1/1 | — |
| general/playback/internal/gradualtempochangeplaybackmodel.cpp | 2/2 | — |
| general/playback/internal/noteplaybackmodel.cpp | 2/2 | — |
| inspectormodelwithvoiceandpositionoptions.cpp | 4/4 | — |
| notation/accidentals/accidentalsettingsmodel.cpp | 3/3 | — |
| notation/ambituses/ambitussettingsmodel.cpp | 10/10 | — |
| notation/articulations/articulationsettingsmodel.cpp | 1/1 | — |
| notation/barlines/barlinesettingsmodel.cpp | 9/11 | STAFF_BARLINE_SPAN_FROM, STAFF_BARLINE_SPAN_TO |
| notation/beams/beammodesmodel.cpp | 1/2 | DURATION_TYPE_WITH_DOTS |
| notation/bends/bendsettingsmodel.cpp | 8/8 | — |
| notation/brackets/bracketsettingsmodel.cpp | 2/2 | — |
| notation/chordsymbols/chordsymbolsettingsmodel.cpp | 6/6 | — |
| notation/clefs/clefsettingsmodel.cpp | 2/2 | — |
| notation/dynamics/dynamicsettingsmodel.cpp | 9/9 | — |
| notation/expressions/expressionsettingsmodel.cpp | 1/1 | — |
| notation/fermatas/fermatasettingsmodel.cpp | 1/1 | — |
| notation/frames/fretframe/fretframechordlistmodel.cpp | 1/1 | — |
| notation/frames/fretframe/fretframechordssettingsmodel.cpp | 1/2 | FRET_FRAME_DIAGRAMS_ORDER |
| notation/frames/fretframe/fretframesettingsmodel.cpp | 15/15 | — |
| notation/frames/horizontalframesettingsmodel.cpp | 5/5 | — |
| notation/frames/textframesettingsmodel.cpp | 9/9 | — |
| notation/frames/verticalframesettingsmodel.cpp | 11/11 | — |
| notation/fretdiagrams/fretdiagramsettingsmodel.cpp | 10/10 | — |
| notation/images/imagesettingsmodel.cpp | 6/7 | SIZE |
| notation/jumps/jumpsettingsmodel.cpp | 4/4 | — |
| notation/keysignatures/keysignaturesettingsmodel.cpp | 2/2 | — |
| notation/lines/chordbracketsettingsmodel.cpp | 3/3 | — |
| notation/lines/glissandosettingsmodel.cpp | 7/7 | — |
| notation/lines/gradualtempochangesettingsmodel.cpp | 2/2 | — |
| notation/lines/hairpinlinesettingsmodel.cpp | 2/2 | — |
| notation/lines/hairpinsettingsmodel.cpp | 5/5 | — |
| notation/lines/lyricslinesettingsmodel.cpp | 2/2 | — |
| notation/lines/ottavasettingsmodel.cpp | 2/2 | — |
| notation/lines/pedalsettingsmodel.cpp | 3/3 | — |
| notation/lines/slurandtiesettingsmodel.cpp | 4/4 | — |
| notation/lines/textlinesettingsmodel.cpp | 26/26 | — |
| notation/lines/vibratosettingsmodel.cpp | 2/2 | — |
| notation/lines/voltasettingsmodel.cpp | 1/1 | — |
| notation/lyrics/lyricssettingsmodel.cpp | 2/2 | — |
| notation/markers/markersettingsmodel.cpp | 4/4 | — |
| notation/measurerepeats/measurerepeatsettingsmodel.cpp | 1/1 | — |
| notation/mmrests/mmrestsettingsmodel.cpp | 2/2 | — |
| notation/notes/beams/beamsettingsmodel.cpp | 8/8 | — |
| notation/notes/chords/chordsettingsmodel.cpp | 3/3 | — |
| notation/notes/hooks/hooksettingsmodel.cpp | 3/5 | DURATION, DURATION_TYPE_WITH_DOTS |
| notation/notes/noteheads/noteheadsettingsmodel.cpp | 9/9 | — |
| notation/notes/stems/stemsettingsmodel.cpp | 6/8 | DURATION, DURATION_TYPE_WITH_DOTS |
| notation/ornaments/ornamentsettingsmodel.cpp | 6/6 | — |
| notation/playcounttext/playcounttextsettingsmodel.cpp | 2/2 | — |
| notation/rests/restsettingsmodel.cpp | 1/1 | — |
| notation/sectionbreaks/sectionbreaksettingsmodel.cpp | 5/5 | — |
| notation/spacers/spacersettingsmodel.cpp | 1/1 | — |
| notation/stafftype/stafftypesettingsmodel.cpp | 15/15 | — |
| notation/symbols/symbolsettingsmodel.cpp | 4/4 | — |
| notation/tempos/temposettingsmodel.cpp | 2/2 | — |
| notation/timesignatures/timesignaturesettingsmodel.cpp | 2/2 | — |
| notation/tremolobars/tremolobarsettingsmodel.cpp | 4/4 | — |
| notation/tremolos/tremolosettingsmodel.cpp | 2/2 | — |
| notation/tuplets/tupletsettingsmodel.cpp | 4/4 | — |
| parts/partssettingsmodel.cpp | 4/4 | — |
| text/textsettingsmodel.cpp | 19/19 | — |
