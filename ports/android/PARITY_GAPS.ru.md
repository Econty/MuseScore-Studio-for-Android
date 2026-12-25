# Реестр различий с MuseScore Studio

Сверка на 25.12.2026, ветка `feature/desktop-parity-next`, базовый коммит `4924407940bf`. Эталон: исходники настольного MuseScore Studio 4.7.8, поставляемые в репозитории. Здесь учитываются **оставшиеся различия**, а не только реализованные возможности.

- [Общий чек-лист всех этапов](PORTING_CHECKLIST.ru.md).
- [История изменений и фактических проверок интерфейса](INTERFACE_PARITY.ru.md).
- [Перечень реализованных параметров стиля](LAYOUT_STYLES.md).
- [Сверка моделей инспектора с оригиналом](INSPECTOR_MODELS.md).

## Состояние на текущую дату

| Область | Результат статической сверки | Что ещё не доказано |
| --- | --- | --- |
| Инспектор | 255 совпадений из 318 ссылок на свойства в 67 файлах моделей; 53 уникальных ID без прямой привязки | Даже совпадающие ID требуют проверки реальной отрисовки, кнопок и отмены. |
| Стиль | 40 разделов, 265 уникальных реализованных ID; из 304 ID, перечисленных в массиве виджетов оригинала, 122 отсутствуют в прямом списке привязок порта | Часть параметров может быть доступна через другие окна; нужна проверка соответствующих элементов управления. |
| Диалоги | Сравнены свойства, стиль, стили текста, свойства стана/партии и такта; обычная прокрутка проверена в Linux | Нативный Qt-интерфейс, специализированные редакторы, сенсорная проверка на физическом Android. |

Количество совпадений не является процентом функциональной или визуальной полноты. Отсутствие прямой привязки означает кандидат на проверку, не доказательство полного отсутствия возможности. Источники: `app/score_properties.cpp`, `app/layout_styles.inc`, `src/inspector`, массив `styleWidgets` в `src/notationscene/widgets/editstyle.cpp`.

## Инспектор: открытые прямые привязки

| Файл модели оригинала | Совпадающие ID | ID без прямой привязки |
| --- | ---: | --- |
| general/playback/internal/gradualtempochangeplaybackmodel.cpp | 1/2 | TEMPO_EASING_METHOD |
| inspectormodelwithvoiceandpositionoptions.cpp | 3/4 | VOICE |
| notation/ambituses/ambitussettingsmodel.cpp | 4/10 | FBPARENTHESIS1, FBPARENTHESIS2, FBPARENTHESIS3, FBPARENTHESIS4, PITCH, TPC1 |
| notation/articulations/articulationsettingsmodel.cpp | 0/1 | ARTICULATION_ANCHOR |
| notation/barlines/barlinesettingsmodel.cpp | 6/11 | BARLINE_TYPE, PLAY_COUNT_TEXT, PLAY_COUNT_TEXT_SETTING, STAFF_BARLINE_SPAN_FROM, STAFF_BARLINE_SPAN_TO |
| notation/beams/beammodesmodel.cpp | 1/2 | DURATION_TYPE_WITH_DOTS |
| notation/bends/bendsettingsmodel.cpp | 4/8 | BEND_SHOW_HOLD_LINE, GUITAR_DIVE_TAB_POS, LINE_STYLE, VIBRATO_LINE_TYPE |
| notation/brackets/bracketsettingsmodel.cpp | 0/2 | BRACKET_COLUMN, BRACKET_SPAN |
| notation/chordsymbols/chordsymbolsettingsmodel.cpp | 4/6 | HARMONY_DURATION, HARMONY_VOICING |
| notation/frames/fretframe/fretframechordssettingsmodel.cpp | 1/2 | FRET_FRAME_DIAGRAMS_ORDER |
| notation/frames/fretframe/fretframesettingsmodel.cpp | 14/15 | FRET_FRAME_H_ALIGN |
| notation/fretdiagrams/fretdiagramsettingsmodel.cpp | 8/10 | FRET_FINGERING, ORIENTATION |
| notation/images/imagesettingsmodel.cpp | 6/7 | SIZE |
| notation/keysignatures/keysignaturesettingsmodel.cpp | 1/2 | KEYSIG_MODE |
| notation/lines/chordbracketsettingsmodel.cpp | 2/3 | BRACKET_HOOK_POS |
| notation/lines/glissandosettingsmodel.cpp | 6/7 | LINE_STYLE |
| notation/lines/ottavasettingsmodel.cpp | 1/2 | OTTAVA_TYPE |
| notation/lines/pedalsettingsmodel.cpp | 2/3 | END_HOOK_TYPE |
| notation/lines/textlinesettingsmodel.cpp | 20/26 | BEGIN_HOOK_TYPE, BEGIN_TEXT_OFFSET, CONTINUE_TEXT_OFFSET, END_HOOK_TYPE, END_TEXT_OFFSET, LINE_STYLE |
| notation/lines/vibratosettingsmodel.cpp | 1/2 | VIBRATO_TYPE |
| notation/lines/voltasettingsmodel.cpp | 0/1 | VOLTA_ENDING |
| notation/markers/markersettingsmodel.cpp | 2/4 | MARKER_TYPE, POSITION |
| notation/notes/beams/beamsettingsmodel.cpp | 7/8 | USER_MODIFIED |
| notation/notes/hooks/hooksettingsmodel.cpp | 3/5 | DURATION, DURATION_TYPE_WITH_DOTS |
| notation/notes/stems/stemsettingsmodel.cpp | 6/8 | DURATION, DURATION_TYPE_WITH_DOTS |
| notation/ornaments/ornamentsettingsmodel.cpp | 2/6 | ARTICULATION_ANCHOR, INTERVAL_ABOVE, INTERVAL_BELOW, ORNAMENT_SHOW_ACCIDENTAL |
| notation/playcounttext/playcounttextsettingsmodel.cpp | 0/2 | PLAY_COUNT_TEXT, PLAY_COUNT_TEXT_SETTING |
| notation/stafftype/stafftypesettingsmodel.cpp | 14/15 | STAFF_COLOR |
| notation/symbols/symbolsettingsmodel.cpp | 2/4 | SCORE_FONT, SYMBOL |
| notation/timesignatures/timesignaturesettingsmodel.cpp | 1/2 | SCALE |
| notation/tremolobars/tremolobarsettingsmodel.cpp | 2/4 | TREMOLOBAR_CURVE, TREMOLOBAR_TYPE |
| notation/tremolos/tremolosettingsmodel.cpp | 1/2 | TREMOLO_STYLE |
| text/textsettingsmodel.cpp | 17/19 | POSITION, TEXT_SCRIPT_ALIGN |

Часть функций (например отдельные настройки символов аккордов или грифов) уже доступна через другие диалоги. Перед реализацией проверить альтернативный маршрут и целевую семантику.

## Стиль: открытые ID прямых виджетов

Список из 122 уникальных `StyleId`, найденных в массиве `styleWidgets` оригинала, но отсутствующих в прямом `layout_styles.inc`. Он не включает прочие настройки, подключаемые динамически, и не отменяет ручную сверку.

- [ ] `accentShowTabCommon`
- [ ] `accentShowTabSimple`
- [ ] `articulationMag`
- [ ] `articulationMinDistance`
- [ ] `articulationStemHAlign`
- [ ] `capoPosition`
- [ ] `chordsXmlFile`
- [ ] `dividerLeftAlignToSystemBarline`
- [ ] `dividerLeftSize`
- [ ] `dividerLeftSym`
- [ ] `dividerRightAlignToSystemBarline`
- [ ] `dividerRightSize`
- [ ] `dividerRightSym`
- [ ] `dotMag`
- [ ] `dynamicsFont`
- [ ] `dynamicsHairpinVoiceBasedPlacement`
- [ ] `dynamicsMinDistance`
- [ ] `dynamicsOverrideFont`
- [ ] `dynamicsPosAbove`
- [ ] `dynamicsPosBelow`
- [ ] `dynamicsShowTabCommon`
- [ ] `dynamicsShowTabSimple`
- [ ] `dynamicsSize`
- [ ] `fermataPosAbove`
- [ ] `fermataPosBelow`
- [ ] `fermataShowTabCommon`
- [ ] `fermataShowTabSimple`
- [ ] `figuredBassAlignment`
- [ ] `figuredBassStyle`
- [ ] `golpeShowTabCommon`
- [ ] `golpeShowTabSimple`
- [ ] `graceNoteMag`
- [ ] `hairpinPosAbove`
- [ ] `hairpinPosBelow`
- [ ] `hairpinShowTabCommon`
- [ ] `hairpinShowTabSimple`
- [ ] `harmonicMarkShowTabCommon`
- [ ] `harmonicMarkShowTabSimple`
- [ ] `harmonyDuration`
- [ ] `harmonyVoicing`
- [ ] `keySigCourtesyBarlineMode`
- [ ] `lastSystemFillLimit`
- [ ] `letRingShowTabCommon`
- [ ] `letRingShowTabSimple`
- [ ] `lyricsDashPosAtStartOfSystem`
- [ ] `lyricsMaxDashCount`
- [ ] `lyricsMelismaMinLength`
- [ ] `lyricsPlacement`
- [ ] `lyricsPosAbove`
- [ ] `lyricsPosBelow`
- [ ] `maxChordShiftAbove`
- [ ] `maxChordShiftBelow`
- [ ] `maxHarmonyBarDistance`
- [ ] `minEmptyMeasures`
- [ ] `minHarmonyDistance`
- [ ] `mmRestConstantWidth`
- [ ] `mmRestMaxWidthIncrease`
- [ ] `mmRestOldStyleMaxMeasures`
- [ ] `mmRestReferenceWidth`
- [ ] `mordentShowTabCommon`
- [ ] `mordentShowTabSimple`
- [ ] `oldStyleMultiMeasureRests`
- [ ] `ottavaDashGapLen`
- [ ] `ottavaDashLineLen`
- [ ] `ottavaLineStyle`
- [ ] `ottavaPosAbove`
- [ ] `ottavaPosBelow`
- [ ] `palmMuteShowTabCommon`
- [ ] `palmMuteShowTabSimple`
- [ ] `pedalLineStyle`
- [ ] `pedalPlacement`
- [ ] `pedalPosAbove`
- [ ] `pedalPosBelow`
- [ ] `rasgueadoShowTabCommon`
- [ ] `rasgueadoShowTabSimple`
- [ ] `rehearsalMarkPlacement`
- [ ] `rehearsalMarkPosAbove`
- [ ] `rehearsalMarkPosBelow`
- [ ] `shortestStem`
- [ ] `singleMeasureMMRestUseNormalRest`
- [ ] `slurShowTabCommon`
- [ ] `slurShowTabSimple`
- [ ] `smallClefMag`
- [ ] `smallNoteMag`
- [ ] `staccatoShowTabCommon`
- [ ] `staccatoShowTabSimple`
- [ ] `staffTextPlacement`
- [ ] `staffTextPosAbove`
- [ ] `staffTextPosBelow`
- [ ] `systemHeaderMinStartOfSystemDistance`
- [ ] `systemTextLineDashGapLen`
- [ ] `systemTextLineDashLineLen`
- [ ] `systemTextLineLineStyle`
- [ ] `systemTextLinePlacement`
- [ ] `systemTextLinePosAbove`
- [ ] `systemTextLinePosBelow`
- [ ] `tabParenthesizeTiedFret`
- [ ] `tabShowTiedFret`
- [ ] `tempoPlacement`
- [ ] `tempoPosAbove`
- [ ] `tempoPosBelow`
- [ ] `textLineDashGapLen`
- [ ] `textLineDashLineLen`
- [ ] `textLineLineStyle`
- [ ] `textLinePlacement`
- [ ] `textLinePosAbove`
- [ ] `textLinePosBelow`
- [ ] `timeSigCourtesyBarlineMode`
- [ ] `trillPlacement`
- [ ] `trillPosAbove`
- [ ] `trillPosBelow`
- [ ] `tupletBracketType`
- [ ] `tupletDirection`
- [ ] `tupletMaxSlope`
- [ ] `tupletNumberType`
- [ ] `turnShowTabCommon`
- [ ] `turnShowTabSimple`
- [ ] `vibratoPlacement`
- [ ] `vibratoPosAbove`
- [ ] `vibratoPosBelow`
- [ ] `wahShowTabCommon`
- [ ] `wahShowTabSimple`

## Отдельные функциональные различия

- [ ] Стиль: автозагрузка параметров по музыкальному шрифту, полноценные специализированные редакторы размеров, размещения линий/обозначений и всех параметров табулатуры.
- [ ] Стили текста: полный набор музыкальных размеров и масштабов символов, имена, индивидуальный сброс и все связанные настройки оригинала.
- [ ] Свойства нотоносца/партии: замена инструмента непосредственно из окна, рабочие диапазоны, транспозиция и выбор предпочтения знаков альтерации, продвинутые настройки типа стана.
- [ ] Свойства такта: сверить штатные редакторы числителя и знаменателя, переключения и локальные свойства становой строки; текущий компактный редактор длительности отличается от Qt.
- [ ] Проверить оставшиеся специализированные модели инспектора, в особенности орнаменты, вольты, скобки, бенды, трели, тремоло и линии текста.
- [ ] Сверить оставшиеся меню, настройку панелей, воспроизведение, плагины, облачные функции и другие области с общим чек-листом.
- [ ] Провести сквозную проверку на физическом Android, включая касания, масштаб, свайпы, клавиатуру, сохранение и обмен с настольной версией.

## Как поддерживать реестр

После каждой партии изменений: обновить исходный перечень привязок и чек-лист, повторно сравнить с моделями и виджетами оригинала, исключить подтверждённо реализованные ID из списков, записать результаты настоящих проверок. Различать статическое присутствие ID, рабочее поведение, визуальное совпадение и проверку Android. Не отмечать пункт 1:1 выполненным только по совпадению имени свойства.
