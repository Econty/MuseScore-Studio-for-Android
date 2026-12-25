# Requested specialized-property parity · Статическая сверка 53/122

Reference: MuseScore Studio 4.7.8; target baseline: `9d3eeb9f8235dde508e147c3995ebc8e0dd63dd8`.
The exact target IDs are preserved in [PARITY_TARGETS.json](PARITY_TARGETS.json).
This is a direct registry-name comparison. It does not prove that every setting is visible, interactive, correct, or visually identical. A single ID can require multiple element-specific controls.

## Inspector: 47/53 direct bindings

Direct binding present (not a claim of full parity):
`ARTICULATION_ANCHOR`, `BARLINE_TYPE`, `BEGIN_HOOK_TYPE`, `BEGIN_TEXT_OFFSET`, `BEND_SHOW_HOLD_LINE`, `BRACKET_COLUMN`, `BRACKET_HOOK_POS`, `BRACKET_SPAN`, `CONTINUE_TEXT_OFFSET`, `END_HOOK_TYPE`, `END_TEXT_OFFSET`, `FBPARENTHESIS1`, `FBPARENTHESIS2`, `FBPARENTHESIS3`, `FBPARENTHESIS4`, `FRET_FINGERING`, `FRET_FRAME_H_ALIGN`, `GUITAR_DIVE_TAB_POS`, `HARMONY_DURATION`, `HARMONY_VOICING`, `INTERVAL_ABOVE`, `INTERVAL_BELOW`, `KEYSIG_MODE`, `LINE_STYLE`, `MARKER_TYPE`, `ORIENTATION`, `ORNAMENT_SHOW_ACCIDENTAL`, `OTTAVA_TYPE`, `PITCH`, `PLAY_COUNT_TEXT`, `PLAY_COUNT_TEXT_SETTING`, `POSITION`, `SCALE`, `SCORE_FONT`, `STAFF_COLOR`, `SYMBOL`, `TEMPO_EASING_METHOD`, `TEXT_SCRIPT_ALIGN`, `TPC1`, `TREMOLOBAR_CURVE`, `TREMOLOBAR_TYPE`, `TREMOLO_STYLE`, `USER_MODIFIED`, `VIBRATO_LINE_TYPE`, `VIBRATO_TYPE`, `VOICE`, `VOLTA_ENDING`

Alternative command or non-editable metadata recorded — behavior must be validated independently:

- `DURATION` — metadata: Read-only duration-dependent availability, not an extra editable control.
- `DURATION_TYPE_WITH_DOTS` — metadata: Native eligibility of duration-dependent beam controls.
- `FRET_FRAME_DIAGRAMS_ORDER` — command: Inspector opens the undoable fret legend order editor.
- `SIZE` — metadata: Image size notification in desktop, editable image dimensions use width/height.
- `STAFF_BARLINE_SPAN_FROM` — command: Set as staff default; engine staff start endpoint.
- `STAFF_BARLINE_SPAN_TO` — command: Set as staff default; engine staff end endpoint.

No direct binding or recorded alternative route:
—

## Style: 122/122 direct bindings

Direct binding present (not a claim of full parity):
`accentShowTabCommon`, `accentShowTabSimple`, `articulationMag`, `articulationMinDistance`, `articulationStemHAlign`, `capoPosition`, `chordsXmlFile`, `dividerLeftAlignToSystemBarline`, `dividerLeftSize`, `dividerLeftSym`, `dividerRightAlignToSystemBarline`, `dividerRightSize`, `dividerRightSym`, `dotMag`, `dynamicsFont`, `dynamicsHairpinVoiceBasedPlacement`, `dynamicsMinDistance`, `dynamicsOverrideFont`, `dynamicsPosAbove`, `dynamicsPosBelow`, `dynamicsShowTabCommon`, `dynamicsShowTabSimple`, `dynamicsSize`, `fermataPosAbove`, `fermataPosBelow`, `fermataShowTabCommon`, `fermataShowTabSimple`, `figuredBassAlignment`, `figuredBassStyle`, `golpeShowTabCommon`, `golpeShowTabSimple`, `graceNoteMag`, `hairpinPosAbove`, `hairpinPosBelow`, `hairpinShowTabCommon`, `hairpinShowTabSimple`, `harmonicMarkShowTabCommon`, `harmonicMarkShowTabSimple`, `harmonyDuration`, `harmonyVoicing`, `keySigCourtesyBarlineMode`, `lastSystemFillLimit`, `letRingShowTabCommon`, `letRingShowTabSimple`, `lyricsDashPosAtStartOfSystem`, `lyricsMaxDashCount`, `lyricsMelismaMinLength`, `lyricsPlacement`, `lyricsPosAbove`, `lyricsPosBelow`, `maxChordShiftAbove`, `maxChordShiftBelow`, `maxHarmonyBarDistance`, `minEmptyMeasures`, `minHarmonyDistance`, `mmRestConstantWidth`, `mmRestMaxWidthIncrease`, `mmRestOldStyleMaxMeasures`, `mmRestReferenceWidth`, `mordentShowTabCommon`, `mordentShowTabSimple`, `oldStyleMultiMeasureRests`, `ottavaDashGapLen`, `ottavaDashLineLen`, `ottavaLineStyle`, `ottavaPosAbove`, `ottavaPosBelow`, `palmMuteShowTabCommon`, `palmMuteShowTabSimple`, `pedalLineStyle`, `pedalPlacement`, `pedalPosAbove`, `pedalPosBelow`, `rasgueadoShowTabCommon`, `rasgueadoShowTabSimple`, `rehearsalMarkPlacement`, `rehearsalMarkPosAbove`, `rehearsalMarkPosBelow`, `shortestStem`, `singleMeasureMMRestUseNormalRest`, `slurShowTabCommon`, `slurShowTabSimple`, `smallClefMag`, `smallNoteMag`, `staccatoShowTabCommon`, `staccatoShowTabSimple`, `staffTextPlacement`, `staffTextPosAbove`, `staffTextPosBelow`, `systemHeaderMinStartOfSystemDistance`, `systemTextLineDashGapLen`, `systemTextLineDashLineLen`, `systemTextLineLineStyle`, `systemTextLinePlacement`, `systemTextLinePosAbove`, `systemTextLinePosBelow`, `tabParenthesizeTiedFret`, `tabShowTiedFret`, `tempoPlacement`, `tempoPosAbove`, `tempoPosBelow`, `textLineDashGapLen`, `textLineDashLineLen`, `textLineLineStyle`, `textLinePlacement`, `textLinePosAbove`, `textLinePosBelow`, `timeSigCourtesyBarlineMode`, `trillPlacement`, `trillPosAbove`, `trillPosBelow`, `tupletBracketType`, `tupletDirection`, `tupletMaxSlope`, `tupletNumberType`, `turnShowTabCommon`, `turnShowTabSimple`, `vibratoPlacement`, `vibratoPosAbove`, `vibratoPosBelow`, `wahShowTabCommon`, `wahShowTabSimple`

No direct binding or recorded alternative route:
—

Total: 169/175 direct bindings; 6 recorded alternatives or metadata; 0 unaccounted for.

For behavior and actual visual validation, consult [the gap register](PARITY_GAPS.ru.md) and [interface comparison](INTERFACE_PARITY.ru.md).
