# Реестр различий с MuseScore Studio

Сверка на 25.12.2026, ветка `feature/desktop-parity-next`, базовый коммит `4924407940bf`. Эталон: исходники настольного MuseScore Studio 4.7.8, поставляемые в репозитории. Здесь учитываются **оставшиеся различия**, а не только реализованные возможности.

- [Общий чек-лист всех этапов](PORTING_CHECKLIST.ru.md).
- [История изменений и фактических проверок интерфейса](INTERFACE_PARITY.ru.md).
- [Перечень реализованных параметров стиля](LAYOUT_STYLES.md).
- [Сверка моделей инспектора с оригиналом](INSPECTOR_MODELS.md).

## Последнее обновление: текст, нотоносец и плавающие окна

В Linux проверены многострочные поля, окна настроек нотоносца/партии и ограничения плавающих панелей. Физический Android ещё требует проверки. [Отчёт](STAFF_WINDOWS_PARITY.ru.md).

## Последнее обновление: палитра и лупа

Исправлен индивидуальный масштаб символов, восстановлены сетки и значки действий оригинала. 1 716 ячеек основной и расширенной палитр прошли тест отрисовки; перенос с лупой проверен в Linux. Физический Android и прочие отличия интерфейса остаются открыты. [Отчёт](PALETTE_PARITY.ru.md).

## Последнее обновление: перенос исходных 175 позиций

Первоначальные 53 ID инспектора и 122 ID стиля зафиксированы без потери истории в [PARITY_TARGETS.json](PARITY_TARGETS.json). Актуальную статическую сверку формирует [PARITY_TARGET_STATUS.md](PARITY_TARGET_STATUS.md).

- 122/122 параметров стиля имеют прямые привязки. Кроме них добавлены переключатель показа аккордов каподастра, два параметра пауз в нескольких голосах и графическое/ритмическое центрирование номера мультиоли.
- 47/53 ID инспектора имеют прямые привязки. Три ID соответствуют штатным операциям (два параметра стана для тактовой черты и порядок диаграмм), ещё три — не самостоятельные редактируемые поля, а метаданные длительности или уведомление о размере изображения. [Подробная сверка 53 ID](INSPECTOR_PARITY_53.md).
- 175/175 исходных ID учтены; это не означает, что каждый экран полностью совпал с оригиналом. Для инспектора проверены специализированные сценарии (см. интеграционный отчёт), а оставшиеся нюансы визуального соответствия и Android-проверки перечислены ниже.

## Исходное состояние до переноса (исторический срез)

| Область | Результат статической сверки | Что ещё не доказано |
| --- | --- | --- |
| Инспектор | 255 совпадений из 318 ссылок на свойства в 67 файлах моделей; 53 уникальных ID без прямой привязки | Даже совпадающие ID требуют проверки реальной отрисовки, кнопок и отмены. |
| Стиль | 40 разделов, 265 уникальных реализованных ID; из 304 ID, перечисленных в массиве виджетов оригинала, 122 отсутствуют в прямом списке привязок порта | Часть параметров может быть доступна через другие окна; нужна проверка соответствующих элементов управления. |
| Диалоги | Сравнены свойства, стиль, стили текста, свойства стана/партии и такта; обычная прокрутка проверена в Linux | Нативный Qt-интерфейс, специализированные редакторы, сенсорная проверка на физическом Android. |

Количество совпадений не является процентом функциональной или визуальной полноты. Отсутствие прямой привязки означает кандидат на проверку, не доказательство полного отсутствия возможности. Источники: `app/score_properties.cpp`, `app/layout_styles.inc`, `src/inspector`, массив `styleWidgets` в `src/notationscene/widgets/editstyle.cpp`.

## Инспектор: исходные 53 прямых привязки до переноса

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

## Стиль: исходные 122 ID прямых виджетов до переноса

Список из 122 уникальных `StyleId`, найденных в массиве `styleWidgets` оригинала, которые отсутствовали до этой партии и теперь присутствуют в прямом `layout_styles.inc`. Отметки ниже отражают наличие прямой привязки, не обещают пиксельного совпадения.

- [x] `accentShowTabCommon`
- [x] `accentShowTabSimple`
- [x] `articulationMag`
- [x] `articulationMinDistance`
- [x] `articulationStemHAlign`
- [x] `capoPosition`
- [x] `chordsXmlFile`
- [x] `dividerLeftAlignToSystemBarline`
- [x] `dividerLeftSize`
- [x] `dividerLeftSym`
- [x] `dividerRightAlignToSystemBarline`
- [x] `dividerRightSize`
- [x] `dividerRightSym`
- [x] `dotMag`
- [x] `dynamicsFont`
- [x] `dynamicsHairpinVoiceBasedPlacement`
- [x] `dynamicsMinDistance`
- [x] `dynamicsOverrideFont`
- [x] `dynamicsPosAbove`
- [x] `dynamicsPosBelow`
- [x] `dynamicsShowTabCommon`
- [x] `dynamicsShowTabSimple`
- [x] `dynamicsSize`
- [x] `fermataPosAbove`
- [x] `fermataPosBelow`
- [x] `fermataShowTabCommon`
- [x] `fermataShowTabSimple`
- [x] `figuredBassAlignment`
- [x] `figuredBassStyle`
- [x] `golpeShowTabCommon`
- [x] `golpeShowTabSimple`
- [x] `graceNoteMag`
- [x] `hairpinPosAbove`
- [x] `hairpinPosBelow`
- [x] `hairpinShowTabCommon`
- [x] `hairpinShowTabSimple`
- [x] `harmonicMarkShowTabCommon`
- [x] `harmonicMarkShowTabSimple`
- [x] `harmonyDuration`
- [x] `harmonyVoicing`
- [x] `keySigCourtesyBarlineMode`
- [x] `lastSystemFillLimit`
- [x] `letRingShowTabCommon`
- [x] `letRingShowTabSimple`
- [x] `lyricsDashPosAtStartOfSystem`
- [x] `lyricsMaxDashCount`
- [x] `lyricsMelismaMinLength`
- [x] `lyricsPlacement`
- [x] `lyricsPosAbove`
- [x] `lyricsPosBelow`
- [x] `maxChordShiftAbove`
- [x] `maxChordShiftBelow`
- [x] `maxHarmonyBarDistance`
- [x] `minEmptyMeasures`
- [x] `minHarmonyDistance`
- [x] `mmRestConstantWidth`
- [x] `mmRestMaxWidthIncrease`
- [x] `mmRestOldStyleMaxMeasures`
- [x] `mmRestReferenceWidth`
- [x] `mordentShowTabCommon`
- [x] `mordentShowTabSimple`
- [x] `oldStyleMultiMeasureRests`
- [x] `ottavaDashGapLen`
- [x] `ottavaDashLineLen`
- [x] `ottavaLineStyle`
- [x] `ottavaPosAbove`
- [x] `ottavaPosBelow`
- [x] `palmMuteShowTabCommon`
- [x] `palmMuteShowTabSimple`
- [x] `pedalLineStyle`
- [x] `pedalPlacement`
- [x] `pedalPosAbove`
- [x] `pedalPosBelow`
- [x] `rasgueadoShowTabCommon`
- [x] `rasgueadoShowTabSimple`
- [x] `rehearsalMarkPlacement`
- [x] `rehearsalMarkPosAbove`
- [x] `rehearsalMarkPosBelow`
- [x] `shortestStem`
- [x] `singleMeasureMMRestUseNormalRest`
- [x] `slurShowTabCommon`
- [x] `slurShowTabSimple`
- [x] `smallClefMag`
- [x] `smallNoteMag`
- [x] `staccatoShowTabCommon`
- [x] `staccatoShowTabSimple`
- [x] `staffTextPlacement`
- [x] `staffTextPosAbove`
- [x] `staffTextPosBelow`
- [x] `systemHeaderMinStartOfSystemDistance`
- [x] `systemTextLineDashGapLen`
- [x] `systemTextLineDashLineLen`
- [x] `systemTextLineLineStyle`
- [x] `systemTextLinePlacement`
- [x] `systemTextLinePosAbove`
- [x] `systemTextLinePosBelow`
- [x] `tabParenthesizeTiedFret`
- [x] `tabShowTiedFret`
- [x] `tempoPlacement`
- [x] `tempoPosAbove`
- [x] `tempoPosBelow`
- [x] `textLineDashGapLen`
- [x] `textLineDashLineLen`
- [x] `textLineLineStyle`
- [x] `textLinePlacement`
- [x] `textLinePosAbove`
- [x] `textLinePosBelow`
- [x] `timeSigCourtesyBarlineMode`
- [x] `trillPlacement`
- [x] `trillPosAbove`
- [x] `trillPosBelow`
- [x] `tupletBracketType`
- [x] `tupletDirection`
- [x] `tupletMaxSlope`
- [x] `tupletNumberType`
- [x] `turnShowTabCommon`
- [x] `turnShowTabSimple`
- [x] `vibratoPlacement`
- [x] `vibratoPosAbove`
- [x] `vibratoPosBelow`
- [x] `wahShowTabCommon`
- [x] `wahShowTabSimple`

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
