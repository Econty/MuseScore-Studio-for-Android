#include "ui_cutout_controls.h"
// SPDX-License-Identifier: GPL-3.0-only
#include "window_theme.h"
#include "form_controls.h"
#include "layout_dialog.h"
#include "list_scrollbar.h"
#include "multiline_text.h"
#include "reset_arrow.h"
#include "draw/types/pixmap.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <type_traits>

#include "engraving/dom/articulation.h"
#include "engraving/dom/realizedharmony.h"
#include "engraving/types/symnames.h"
#include "engraving/types/typesconv.h"
#include "interface_preferences.h"
#include "score_session.h"

namespace muse::android {
namespace {
using namespace draw;
using mu::engraving::DirectionV;
using mu::engraving::DRUM_INSTRUMENTS;
using mu::engraving::NoteHeadGroup;
using mu::engraving::NoteHeadType;
using mu::engraving::SymId;
using mu::engraving::SymNames;
using mu::engraving::TConv;
using mu::engraving::TremoloType;
using mu::engraving::Voicing;
using mu::engraving::HDuration;

enum DrumTab { DrumSoundsTab, DrumSoundTab, DrumVariantsTab, DrumKitTab };
enum DrumField {
    ShowUnassigned = DRUM_INSTRUMENTS, Assigned, DrumName, DrumShortcut, DrumLine, DrumVoice, DrumStem, DrumHead, DrumColumns,
    DrumSearch, DrumChoiceSearch, DrumCustomHeads, VariantPitch, VariantArticulation, VariantTremolo, RemoveVariant, DrumPadRow, DrumPadColumn
};
enum MeasureField {
    AdjacentMeasure, MeasureLength, MeasureOffset, MeasureStretch, MeasureRepeatCount, MeasureNumbering, MeasureIrregular, MeasureBreak,
    MeasureStaff, MeasureStaffVisible, MeasureStaffStemless, MeasureStaffHideEmpty
};
enum StaffField {
    StaffScale, StaffDistance, StaffLines, StaffLineSpacing, StaffSmall, StaffInvisible, StaffSpan, StaffBarlineFrom, StaffBarlineTo,
    StaffName, StaffColor, StaffClef, StaffTime, StaffKey, StaffBarlines, StaffLedgerLines, StaffStemless, StaffSystemBarline,
    StaffCutaway, StaffMergeRests, StaffReflectTransposition, StaffHeadScheme, TabDurationMode, TabNumbers, TabOnLines,
    TabThroughLines, TabReverse, TabRests, TabFingerings, TabTied, TabStemsDown, TabStemsThrough, TabMinim, TabRepeat,
    TabDurationFont, TabDurationSize, TabDurationOffset, TabFretStyle, TabFretPreset, TabFretSize, TabFretOffset, StaffLongName, StaffShortName,
    StaffMinAmateur, StaffMaxAmateur, StaffMinProfessional, StaffMaxProfessional,
    StaffTransposeOctaves, StaffTransposeInterval, StaffTransposeUp, StaffTransposeDown, StaffPreferSharpFlat, StaffAdjacent,
    StaffDropdownClose, StaffStringData, StaffIntervalFirst=100, StaffMergeFirst=130, StaffPreferFirst=140
};
constexpr const char16_t* staffIntervals[] {
    u"0 - Perfect unison",u"1 - Augmented unison",u"0 - Diminished second",u"1 - Minor second",u"2 - Major second",u"3 - Augmented second",
    u"2 - Diminished third",u"3 - Minor third",u"4 - Major third",u"5 - Augmented third",u"4 - Diminished fourth",u"5 - Perfect fourth",
    u"6 - Augmented fourth",u"6 - Diminished fifth",u"7 - Perfect fifth",u"8 - Augmented fifth",u"7 - Diminished sixth",u"8 - Minor sixth",
    u"9 - Major sixth",u"10 - Augmented sixth",u"9 - Diminished seventh",u"10 - Minor seventh",u"11 - Major seventh",u"12 - Augmented seventh",
    u"11 - Diminished octave",u"12 - Perfect octave"
};
// Images are not recolored by the interface theme. A one-pixel BMP
// provides an exact engraving color swatch in dark and high-contrast themes.
void literalStaffColor(Painter& painter,const RectF& bounds,const Color& color)
{
    const uint8_t pixels[] {
        'B','M',58,0,0,0,0,0,0,0,54,0,0,0,40,0,0,0,
        1,0,0,0,1,0,0,0,1,0,24,0,0,0,0,0,4,0,0,0,
        0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
        uint8_t(color.blue()),uint8_t(color.green()),uint8_t(color.red()),0
    };
    const Pixmap pixmap(ByteArray(pixels,sizeof(pixels)),Size(1,1));
    painter.save();painter.translate(bounds.left(),bounds.top());painter.scale(bounds.width(),bounds.height());
    painter.drawPixmap(PointF(),pixmap);painter.restore();
}
constexpr const char16_t* staffPreferences[] {u"None",u"Sharps",u"Flats",u"Auto"};
String staffPitchName(int pitch) {
    constexpr const char16_t* names[]{u"C",u"C#",u"D",u"Eb",u"E",u"F",u"F#",u"G",u"Ab",u"A",u"Bb",u"B"};
    pitch=std::clamp(pitch,0,127);
    return String(names[pitch%12])+String::number(pitch/12-1);
}
std::optional<int> staffPitch(const String& input) {
    const auto text=input.trimmed();bool ok=false;int pitch=text.toInt(&ok);
    if(ok) return pitch>=0&&pitch<=127?std::optional<int>(pitch):std::nullopt;
    if(text.size()<2) return {};
    int note=-1;
    switch(text[0]) {case u'C':case u'c':note=0;break;case u'D':case u'd':note=2;break;case u'E':case u'e':note=4;break;
    case u'F':case u'f':note=5;break;case u'G':case u'g':note=7;break;case u'A':case u'a':note=9;break;case u'B':case u'b':note=11;break;default:return {};}
    size_t pos=1;if(text[pos]==u'#'||text[pos]==u'♯'){++note;++pos;}else if(text[pos]==u'b'||text[pos]==u'♭'){--note;++pos;}
    const int octave=text.mid(pos).toInt(&ok);pitch=(octave+1)*12+note;
    return ok&&pitch>=0&&pitch<=127?std::optional<int>(pitch):std::nullopt;
}
constexpr const char16_t* settingOverrides[] { u"Auto", u"On", u"Off" };
constexpr const char16_t* tabDurationModes[] { u"None", u"Symbols", u"Stems" };
constexpr const char16_t* tabMinimStyles[] { u"None", u"Short stem", u"Slashed stem" };
constexpr const char16_t* tabRepeatModes[] { u"Never", u"New system", u"New measure", u"Always" };

constexpr struct StaffToggle {
    StaffField field;
    const char16_t* label;
    bool StaffSettings::* member;
    int tab;
    bool standardOnly = false;
} staffToggles[] {
    { StaffSmall, u"Small staff", &StaffSettings::small, 0 },
    { StaffInvisible, u"Hide staff lines", &StaffSettings::invisible, 0 },
    { StaffClef, u"Show clef", &StaffSettings::showClef, 1 },
    { StaffTime, u"Show time signature", &StaffSettings::showTime, 1 },
    { StaffKey, u"Show key signature", &StaffSettings::showKey, 1, true },
    { StaffBarlines, u"Show barlines", &StaffSettings::showBarlines, 1 },
    { StaffLedgerLines, u"Show ledger lines", &StaffSettings::showLedgerLines, 1, true },
    { StaffStemless, u"Stemless", &StaffSettings::stemless, 1, true },
    { StaffSpan, u"Extend barlines to next staff", &StaffSettings::spanBarlines, 1 },
    { StaffSystemBarline, u"Hide initial system barline", &StaffSettings::hideInitialBarline, 1 },
    { StaffCutaway, u"Hide empty measures", &StaffSettings::cutaway, 1 },
    { StaffReflectTransposition, u"Reflect transposition in linked tab", &StaffSettings::reflectTransposition, 1 }
};
constexpr struct TablatureToggle {
    StaffField field;
    const char16_t* label;
    bool TablatureSettings::* member;
    bool stemsOnly = false;
} tabToggles[] {
    { TabNumbers, u"Use numbers for frets", &TablatureSettings::useNumbers },
    { TabOnLines, u"Place frets on lines", &TablatureSettings::onLines },
    { TabThroughLines, u"Draw lines through frets", &TablatureSettings::linesThrough },
    { TabReverse, u"Reverse string order", &TablatureSettings::upsideDown },
    { TabRests, u"Show rests", &TablatureSettings::showRests },
    { TabFingerings, u"Show fingerings", &TablatureSettings::showFingerings },
    { TabTied, u"Show tied fret marks", &TablatureSettings::showTiedNotes },
    { TabStemsDown, u"Stems below staff", &TablatureSettings::stemsDown, true },
    { TabStemsThrough, u"Stems through staff", &TablatureSettings::stemsThrough, true },
    { TabFretStyle, u"Use score text style for frets", &TablatureSettings::fretTextStyle },
};
constexpr int addVariant = -1;
constexpr size_t textStyleSearch = static_cast<size_t>(TextStyleField::Count);

constexpr const char16_t* horizontalTextAlignment[] { u"Left", u"Right", u"Center", u"Justify" };
constexpr const char16_t* verticalTextAlignment[] { u"Top", u"Center", u"Bottom", u"Baseline" };
constexpr const char16_t* textFrameShapes[] { u"None", u"Rectangle", u"Circle" };
constexpr const char16_t* engravingFonts[] {
    u"Leland", u"Bravura", u"Emmentaler", u"Gonville", u"MuseJazz", u"Petaluma", u"Finale Maestro", u"Finale Broadway"
};

String textStyleChoice(TextStyleField field, double value)
{
    const auto index = static_cast<size_t>(std::max(0., value));
    switch (field) {
    case TextStyleField::HorizontalAlign: return horizontalTextAlignment[std::min(index, std::size(horizontalTextAlignment) - 1)];
    case TextStyleField::VerticalAlign: return verticalTextAlignment[std::min(index, std::size(verticalTextAlignment) - 1)];
    case TextStyleField::FrameShape: return textFrameShapes[std::min(index, std::size(textFrameShapes) - 1)];
    default: return {};
    }
}

constexpr struct DrumArticulation {
    const char16_t* label;
    SymId symbol;
} drumArticulations[] {
    { u"None", SymId::noSym },
    { u"Accent", SymId::articAccentAbove },
    { u"Staccato", SymId::articStaccatoAbove },
    { u"Staccatissimo", SymId::articStaccatissimoAbove },
    { u"Tenuto", SymId::articTenutoAbove },
    { u"Marcato", SymId::articMarcatoAbove },
    { u"Accent and staccato", SymId::articAccentStaccatoAbove },
    { u"Accent and tenuto", SymId::articTenutoAccentAbove },
    { u"Marcato and staccato", SymId::articMarcatoStaccatoAbove },
    { u"Marcato and tenuto", SymId::articMarcatoTenutoAbove },
    { u"Tenuto and staccato", SymId::articTenutoStaccatoAbove },
    { u"Open", SymId::brassMuteOpen },
    { u"Closed", SymId::brassMuteClosed },
    { u"Harmonic", SymId::stringsHarmonic },
    { u"Mordent", SymId::ornamentMordent },
    { u"Sforzato", SymId::dynamicSforzato },
};

String drumArticulationKey(SymId symbol)
{
    return symbol == SymId::noSym ? String() : mu::engraving::Articulation::symId2ArticulationName(symbol);
}

String drumArticulationLabel(const String& key)
{
    const auto item = std::find_if(std::begin(drumArticulations), std::end(drumArticulations), [&](const auto& candidate) {
        return drumArticulationKey(candidate.symbol) == key;
    });
    return item == std::end(drumArticulations) ? key : String(item->label);
}

String drumTremoloLabel(TremoloType tremolo)
{
    return tremolo == TremoloType::INVALID_TREMOLO ? String(u"None") : uiOriginal(TConv::userName(tremolo));
}

String drumPitchLabel(const mu::engraving::Drumset& kit, int pitch)
{
    auto caption = String(u"%1").arg(pitch);
    if (kit.isValid(pitch)) {
        caption += u"  ·  " + uiOriginal(u"musescore", u"engraving/drumset", kit.name(pitch).toStdU16String());
    }
    return caption;
}

String drumVariantTrigger(const mu::engraving::DrumInstrumentVariant& variant)
{
    if (variant.articulationName.empty()) {
        return variant.tremolo == TremoloType::INVALID_TREMOLO ? String(u"Unmarked note") : drumTremoloLabel(variant.tremolo);
    }
    const auto name = drumArticulationLabel(variant.articulationName);
    return variant.tremolo == TremoloType::INVALID_TREMOLO ? name : name + u" + " + drumTremoloLabel(variant.tremolo);
}

enum class Control { Step, Toggle, Pick, Radio, Heading, StyleChoices, StylePoint, StyleTabPair, TextFontStyle, TextAlign };
struct Row {
    String label;
    String value;
    Action action;
    int id = 0;
    Control control = Control::Pick;
    bool enabled = true;
    SymId glyph = SymId::noSym;
};

constexpr struct Paper {
    const char16_t* name;
    double width;
    double height;
} papers[] {
    { u"A5", 148., 210. }, { u"A4", 210., 297. }, { u"A3", 297., 420. },
    { u"Letter", 215.9, 279.4 }, { u"Legal", 215.9, 355.6 }, { u"Tabloid", 279.4, 431.8 },
    { u"A6", 105., 148. }, { u"A2", 420., 594. }, { u"A1", 594., 841. }, { u"A0", 841., 1189. },
    { u"B4", 250., 353. }, { u"B5", 176., 250. }, { u"Executive", 184.15, 266.7 }, { u"Folio", 210., 330. }
};

constexpr struct PageField {
    const char16_t* label;
    double PageSettings::* member;
    double step;
    double minimum;
    double maximum;
} pageFields[] {
    { u"Width:", &PageSettings::width, 1., 30., 2000. },
    { u"Height:", &PageSettings::height, 1., 30., 2000. },
    { u"Staff space (sp):", &PageSettings::staffSpace, .05, .3, 12. },
    { u"Left margin", &PageSettings::left, 1., 0., 1000. },
    { u"Right margin", &PageSettings::right, 1., 0., 1000. },
    { u"Top margin", &PageSettings::top, 1., 0., 1000. },
    { u"Bottom margin", &PageSettings::bottom, 1., 0., 1000. },
    { u"Even left margin", &PageSettings::evenLeft, 1., 0., 1000. },
    { u"Even top margin", &PageSettings::evenTop, 1., 0., 1000. },
    { u"Even bottom margin", &PageSettings::evenBottom, 1., 0., 1000. },
};

constexpr const char16_t* intervals[] {
    u"Perfect unison", u"Augmented unison", u"Diminished second", u"Minor second", u"Major second",
    u"Augmented second", u"Diminished third", u"Minor third", u"Major third", u"Augmented third",
    u"Diminished fourth", u"Perfect fourth", u"Augmented fourth", u"Diminished fifth", u"Perfect fifth",
    u"Augmented fifth", u"Diminished sixth", u"Minor sixth", u"Major sixth", u"Augmented sixth",
    u"Diminished seventh", u"Minor seventh", u"Major seventh", u"Augmented seventh", u"Diminished octave", u"Perfect octave"
};

constexpr const char16_t* keys[] {
    u"C♭ major", u"G♭ major", u"D♭ major", u"A♭ major", u"E♭ major", u"B♭ major", u"F major", u"C major",
    u"G major", u"D major", u"A major", u"E major", u"B major", u"F♯ major", u"C♯ major"
};

constexpr const char16_t* measureNumbers[] { u"Auto", u"Always show", u"Always hide" };
constexpr const char16_t* directions[] { u"Up", u"Down", u"Closest" };
constexpr const char* colorNames[] { "Black", "Red", "Blue", "Green", "Purple", "Orange" };
constexpr unsigned colors[] { 0x000000, 0xc52b39, 0x315fbb, 0x288052, 0x7b4ba8, 0xb65c22 };

size_t paperIndex(const PageSettings& page)
{
    const auto preset = std::find_if(std::begin(papers), std::end(papers), [&](const auto& paper) {
        return std::abs(paper.width - std::min(page.width, page.height)) < .1
               && std::abs(paper.height - std::max(page.width, page.height)) < .1;
    });
    return static_cast<size_t>(preset - std::begin(papers));
}

String number(double value)
{
    return String::number(value, 2);
}

const char16_t* onOff(bool value)
{
    return value ? u"On" : u"Off";
}

const char16_t* title(LayoutDialogKind kind)
{
    switch (kind) {
    case LayoutDialogKind::Page: return u"Page Settings";
    case LayoutDialogKind::Style: return u"Style";
    case LayoutDialogKind::Measure: return u"Measure Properties";
    case LayoutDialogKind::Elements: return u"Element Properties";
    case LayoutDialogKind::Systems: return u"System Layout";
    case LayoutDialogKind::Transpose: return u"Transpose";
    case LayoutDialogKind::Staff: return u"Staff/Part properties";
    case LayoutDialogKind::Harp: return u"Harp Pedals";
    case LayoutDialogKind::Strings: return u"String Tuning";
    case LayoutDialogKind::Drums: return u"Drumset";
    case LayoutDialogKind::TextStyles: return u"Text Styles";
    case LayoutDialogKind::Capo: return u"Capo Settings";
    case LayoutDialogKind::Harmony: return u"Realize Chord Symbols";
    case LayoutDialogKind::FretLegend: return u"Fretboard Diagram Legend";
    }
    return u"";
}

void groupRow(std::vector<Row>& rows, const String& label)
{
    rows.push_back({ label, {}, Action::BlockInput, 0, Control::Heading, false });
}

constexpr int styleChoiceBase = 10000;
constexpr int styleOptionBase = 30000;
constexpr int styleOptionStride = 16;
constexpr int styleYBase = 1000;
constexpr int styleOptimizeFontAction = 65536;
int styleOptionAction(StyleField field, int option)
{
    return -styleOptionBase - int(field) * styleOptionStride - option;
}
bool optionSelected(const StyleOption& option, const StyleSetting& setting)
{
    return option.text ? setting.text == option.text : setting.number == option.value;
}
String selectedStyleOption(StyleField field, const StyleSetting& setting)
{
    for (const auto& option : styleFieldOptions(field)) if (optionSelected(option, setting)) return option.label;
    return setting.text.empty() ? String::number(setting.number, 2) : setting.text;
}
bool simpleTabField(StyleField field)
{
    const auto name = std::u16string_view(styleFieldSpec(field).label);
    return name.ends_with(u" — Simple");
}
bool commonTabField(StyleField field)
{
    const auto name = std::u16string_view(styleFieldSpec(field).label);
    return name.ends_with(u" — Common");
}
bool styleDashFieldVisible(StyleField field, const StyleSettings& values)
{
    const auto dashed = [&](StyleField style) { return values[size_t(style)].number == 1.; };
    switch (field) {
    case StyleField::Parity_ottavaDashLineLen:
    case StyleField::Parity_ottavaDashGapLen: return dashed(StyleField::Parity_ottavaLineStyle);
    case StyleField::Studio_pedalDashLineLen:
    case StyleField::Studio_pedalDashGapLen: return dashed(StyleField::Parity_pedalLineStyle);
    case StyleField::Parity_textLineDashLineLen:
    case StyleField::Parity_textLineDashGapLen: return dashed(StyleField::Parity_textLineLineStyle);
    case StyleField::Parity_systemTextLineDashLineLen:
    case StyleField::Parity_systemTextLineDashGapLen: return dashed(StyleField::Parity_systemTextLineLineStyle);
    default: return true;
    }
}
// Preserve stable StyleField IDs while following the desktop's control group order.
std::vector<StyleField> orderedStyleFields(std::u16string_view section)
{
    std::vector<StyleField> order;
#define STYLE_PAGE_ORDER(page, ...) if (section == page) { order = { __VA_ARGS__ }; }
#include "style_page_order.inc"
#undef STYLE_PAGE_ORDER
    for (size_t i = 0; i < size_t(StyleField::Count); ++i) {
        const auto field = StyleField(i);
        if (section == styleFieldSpec(field).section && std::find(order.begin(), order.end(), field) == order.end()) {
            order.push_back(field);
        }
    }
    return order;
}

const char16_t* desktopStyleGroup(StyleField field)
{
    switch (field) {
    case StyleField::SmallStaffScale: return u"Cue sizes";
    case StyleField::BracketWidth: return u"Brackets and braces";
    case StyleField::Studio_dividerLeft: return u"Left system divider";
    case StyleField::Studio_dividerRight: return u"Right system divider";
    case StyleField::Visual_multiVoiceRestTwoSpaceOffset: return u"Rests (multiple voices)";
    case StyleField::Extra_mmRestNumberPos: return u"Number layout";
    case StyleField::Extra_mmRestHBarThickness: return u"H-bar";
    case StyleField::Parity_tupletDirection: return u"Properties";
    case StyleField::Parity_tupletBracketType: return u"Brackets";
    case StyleField::Parity_tupletMaxSlope: return u"Vertical distance from notes";
    case StyleField::Extra_tupletStemLeftDistance: return u"Horizontal distance from notes";
    case StyleField::Parity_dynamicsHairpinVoiceBasedPlacement: return u"Default positions of dynamics and hairpins";
    case StyleField::Parity_dynamicsOverrideFont: return u"Dynamics";
    case StyleField::Parity_hairpinPosAbove: return u"Hairpins";
    case StyleField::Extra_ottavaNumbersOnly: return u"Ottavas";
    default: return nullptr;
    }
}

bool styleFieldEnabled(StyleField field, const StyleSettings& values)
{
    const auto on = [&](StyleField style) { return values[size_t(style)].number != 0.; };
    switch (field) {
    case StyleField::Parity_dividerLeftSize:
    case StyleField::Parity_dividerLeftAlignToSystemBarline:
    case StyleField::Parity_dividerLeftSym:
    case StyleField::Extra_dividerLeftX:
    case StyleField::Extra_dividerLeftY: return on(StyleField::Studio_dividerLeft);
    case StyleField::Parity_dividerRightSize:
    case StyleField::Parity_dividerRightAlignToSystemBarline:
    case StyleField::Parity_dividerRightSym:
    case StyleField::Extra_dividerRightX:
    case StyleField::Extra_dividerRightY: return on(StyleField::Studio_dividerRight);
    case StyleField::Parity_minEmptyMeasures:
    case StyleField::Parity_mmRestConstantWidth:
    case StyleField::Extra_minMMRestWidth:
    case StyleField::Extra_multiMeasureRestMargin:
    case StyleField::Parity_oldStyleMultiMeasureRests:
    case StyleField::Extra_mmRestBetweenStaves:
    case StyleField::Extra_mmRestNumberPos:
    case StyleField::Extra_mmRestNumberMaskHBar:
    case StyleField::Studio_mmRestShowMeasureNumberRange: return on(StyleField::MultiMeasureRests);
    case StyleField::Parity_mmRestReferenceWidth:
        return on(StyleField::MultiMeasureRests) && on(StyleField::Parity_mmRestConstantWidth);
    case StyleField::Parity_mmRestMaxWidthIncrease:
        return on(StyleField::MultiMeasureRests);
    case StyleField::Parity_singleMeasureMMRestUseNormalRest:
        return on(StyleField::MultiMeasureRests) && values[size_t(StyleField::Parity_minEmptyMeasures)].number == 1.;
    case StyleField::Extra_singleMeasureMMRestShowNumber:
        return on(StyleField::MultiMeasureRests) && values[size_t(StyleField::Parity_minEmptyMeasures)].number == 1.
               && on(StyleField::Parity_singleMeasureMMRestUseNormalRest);
    case StyleField::Parity_mmRestOldStyleMaxMeasures:
    case StyleField::Extra_mmRestOldStyleSpacing:
        return on(StyleField::MultiMeasureRests) && on(StyleField::Parity_oldStyleMultiMeasureRests);
    case StyleField::Extra_mmRestHBarThickness:
    case StyleField::Extra_mmRestHBarVStrokeThickness:
    case StyleField::Extra_mmRestHBarVStrokeHeight:
        return on(StyleField::MultiMeasureRests);
    case StyleField::Parity_lyricsMaxDashCount: return on(StyleField::Extra_lyricsLimitDashCount);
    case StyleField::Extra_lyricsDashMaxDistance: return !on(StyleField::Extra_lyricsLimitDashCount)
        || values[size_t(StyleField::Parity_lyricsMaxDashCount)].number > 1.;
    case StyleField::Parity_dynamicsFont: return on(StyleField::Parity_dynamicsOverrideFont);
    case StyleField::Parity_tabParenthesizeTiedFret:
    case StyleField::Extra_parenthesizeTiedFretIfArticulation: return on(StyleField::Parity_tabShowTiedFret);
    case StyleField::Parity_capoPosition: return on(StyleField::Parity_displayCapoChords);
    default: return true;
    }
}
constexpr int textAlignChoiceBase = 20000;
const std::array<const char16_t*, 3> instrumentNameChoices { u"Long name", u"Short name", u"Hide" };
const std::array<const char16_t*, 3> swingChoices { u"Off", u"Eighth", u"Sixteenth" };

int swingChoice(const StyleSetting& setting)
{
    auto unit = TConv::fromXml(setting.text.toAscii().constChar(), mu::engraving::DurationType::V_INVALID);
    return unit == mu::engraving::DurationType::V_EIGHTH ? 1 : unit == mu::engraving::DurationType::V_16TH ? 2 : 0;
}

void toggleRow(std::vector<Row>& rows, const String& label, bool state, Action action, int argument)
{
    rows.push_back({ label, onOff(state), action, argument, Control::Toggle });
}
}

LayoutDialog::LayoutDialog(LayoutDialogKind kind, const ScoreSession& score)
    : m_kind(kind), m_page(score.pageSettings()), m_style(score.layoutStyle()), m_measure(score.measureSettings().value_or(MeasureSettings{})),
    m_staff(score.staffSettings().value_or(StaffSettings{})), m_capo(score.capoSettings().value_or(CapoSettings{})),
    m_harp(score.harpPedals().value_or(std::array<int, 7>{})),
    m_strings(score.stringTuningSettings().value_or(StringTuningSettings{}))
{
    m_transpose.interval = 4;
    if (kind == LayoutDialogKind::TextStyles && !scoreTextStyles().empty()) {
        m_textStyle = score.textStyleSettings(scoreTextStyles().front().id);
        m_tab = m_textStyle ? 1 : 0;
    }
    if (kind == LayoutDialogKind::Staff && score.canChangeLayout()) {
        size_t staff = 0;
        const auto parts = score.scoreInstruments();
        for (size_t i = 0; i < parts.size(); ++i) {
            staff += parts[i].staffCount;
            if (staff >= size_t(m_staff.number)) {
                m_partIndex = i;
                m_longName = score.instrumentName(i, false);
                m_shortName = score.instrumentName(i, true);
                m_instrumentPart = score.instrumentPartSettings(i);
                break;
            }
        }
    }
    if (kind == LayoutDialogKind::FretLegend) {
        m_legendOrder = score.fretLegendOrder();
    }
    if (kind == LayoutDialogKind::Elements) {
        readElementProperties(score);
    } else if (kind == LayoutDialogKind::Drums && score.drumset()) {
        m_drumset = std::make_unique<mu::engraving::Drumset>(*score.drumset());
        for (int pitch = 0; pitch < DRUM_INSTRUMENTS; ++pitch) {
            if (m_drumset->isValid(pitch)) {
                m_drumPitch = pitch;
                break;
            }
        }
    }
}

void LayoutDialog::readElementProperties(const ScoreSession& score)
{
    m_itemProperties = score.itemProperties();
    int firstTab = static_cast<int>(ItemPropertySection::Count);
    for (size_t i = 0; i < m_itemProperties.size(); ++i) {
        if (m_itemProperties[i].supported) {
            const int tab = static_cast<int>(itemPropertySpec(static_cast<ItemProperty>(i)).section);
            if (tab == m_tab) {
                return;
            }
            firstTab = std::min(firstTab, tab);
        }
    }
    m_tab = firstTab < static_cast<int>(ItemPropertySection::Count) ? firstTab : 0;
    m_firstPage = 0;
}

SizeF LayoutDialog::preferredSize() const
{
    switch (m_kind) {
    case LayoutDialogKind::Page: return { 758., 450. };
    case LayoutDialogKind::Style: return { 956., 656. };
    case LayoutDialogKind::Systems: return { 466., 228. };
    case LayoutDialogKind::Measure: return { 702., 494. };
    case LayoutDialogKind::Staff: return { 788., 673. };
    case LayoutDialogKind::TextStyles: return { 798., 526. };
    default: return { 552., 394. };
    }
}

void LayoutDialog::setPageField(size_t field, double value)
{
    m_page.*(pageFields[field].member) = value;
    if (field == 7 && m_page.twoSided) {
        m_page.right = value;
    } else if (field == 3 || field == 4) {
        m_page.evenLeft = m_page.twoSided ? m_page.right : m_page.left;
    }
}

bool LayoutDialog::stageInstrumentReplacement(size_t catalog,const ScoreSession& score)
{
    if(m_kind!=LayoutDialogKind::Staff||!m_partIndex)return false;
    auto preview=score.instrumentReplacementDraft(catalog,m_staff);
    if(!preview)return false;
    m_replacementCatalog=catalog;
    m_staff=std::move(preview->staff);
    m_staffPreset.reset();
    m_instrumentPart=std::move(preview->instrument);
    m_longName=std::move(preview->longName);m_shortName=std::move(preview->shortName);
    m_tab=0;m_popup=-1;m_error.clear();
    return true;
}

bool LayoutDialog::textMultiline(size_t field) const
{
    if(m_kind==LayoutDialogKind::Staff) return field==StaffLongName||field==StaffShortName;
    if(m_kind==LayoutDialogKind::Elements && field<m_itemProperties.size()) {
        const auto property=static_cast<ItemProperty>(field);
        return property==ItemProperty::BeginText || property==ItemProperty::ContinueText || property==ItemProperty::EndText;
    }
    return false;
}

String LayoutDialog::textLabel(size_t field) const
{
    if (m_kind == LayoutDialogKind::Page) {
        if (field == 11) { return u"Even right margin"; }
        if (field < std::size(pageFields)) {
            return uiText(pageFields[field].label) + (m_inches ? uiText(u" (in)") : uiText(u" (mm)"));
        }
        return field == std::size(pageFields) ? String(u"First page number:") : String();
    }
    if (m_kind == LayoutDialogKind::Systems && field == 0) {
        return u"Number of measures";
    }
    if (m_kind == LayoutDialogKind::Measure) {
        switch (field) {
        case MeasureLength: return u"Actual duration (e.g. 3/4)";
        case MeasureStretch: return u"Layout stretch:";
        case MeasureRepeatCount: return u"Play count:";
        case MeasureOffset: return u"Measure number offset";
        default: return {};
        }
    }
    if (m_kind == LayoutDialogKind::Staff) {
        switch (field) {
        case StaffScale: return u"Scale (%)";
        case StaffDistance: return u"Extra distance (sp)";
        case StaffLines: return u"Staff lines";
        case StaffLineSpacing: return u"Line spacing (sp)";
        case StaffBarlineFrom: return u"Barline start (half spaces)";
        case StaffBarlineTo: return u"Barline end (half spaces)";
        case StaffLongName: return u"Long instrument name:";
        case StaffShortName: return u"Short instrument name:";
        case StaffName: return u"Staff type name";
        case StaffColor: return u"Staff line color (hex)";
        case StaffMinAmateur: return u"Amateur range: lowest pitch";
        case StaffMaxAmateur: return u"Amateur range: highest pitch";
        case StaffMinProfessional: return u"Professional range: lowest pitch";
        case StaffMaxProfessional: return u"Professional range: highest pitch";
        case StaffTransposeOctaves: return u"Octave(s)";
        case StaffStringData: return u"String pitches (comma-separated notes or MIDI)";
        default: return {};
        }
    }
    if (m_kind == LayoutDialogKind::Elements && field < m_itemProperties.size() && m_itemProperties[field].supported) {
        const auto& spec = itemPropertySpec(static_cast<ItemProperty>(field));
        return spec.control == ItemPropertyControl::Text ? String(spec.label) : String();
    }
    if (m_kind == LayoutDialogKind::Drums && field == DrumSearch) {
        return u"Find sound or MIDI number";
    }
    if (m_kind == LayoutDialogKind::Drums && field == DrumChoiceSearch) {
        return m_drumPage == DrumPage::Glyphs ? String(u"Find notehead") : String(u"Find sound or MIDI number");
    }
    if (m_kind == LayoutDialogKind::TextStyles && field == textStyleSearch) {
        return u"Find text style";
    }
    if (m_kind == LayoutDialogKind::Capo && !m_capo.automaticLabel && field == 0) {
        return u"Capo label";
    }
    if (m_kind == LayoutDialogKind::Style) {
        const bool second = field >= size_t(styleYBase);
        const size_t index = second ? field - styleYBase : field;
        if (index >= m_style.size()) return {};
        const auto& spec = styleFieldSpec(StyleField(index));
        if (second && spec.kind != StyleKind::Point) return {};
        if (spec.kind == StyleKind::Point) return String(spec.label) + (second ? u" · Y" : u" · X");
        return spec.kind == StyleKind::Text || isNumericStyle(spec.kind) ? String(spec.label) : String();
    }
    if (m_textStyle && field < m_textStyle->fields.size() && m_textStyle->fields[field]) {
        const auto& spec = textStyleFieldSpec(static_cast<TextStyleField>(field));
        return spec.control == TextStyleControl::Text || spec.control == TextStyleControl::Number ? String(spec.label) : String();
    }
    if (m_drumset && m_drumset->isValid(m_drumPitch)) {
        if (field == DrumName) {
            return u"Drum sound name";
        }
        if (field == DrumShortcut) {
            return u"Drum sound shortcut";
        }
    }
    return {};
}

String LayoutDialog::textValue(size_t field) const
{
    if (m_kind == LayoutDialogKind::Page) {
        if (field == 11) {
            const double right = m_page.left + m_page.right - m_page.evenLeft;
            return String::number(right / (m_inches ? 25.4 : 1.), m_inches ? 5 : 3);
        }
        if (field >= std::size(pageFields)) {
            return String::number(m_page.firstPage);
        }
        return String::number(m_page.*(pageFields[field].member) / (m_inches ? 25.4 : 1.), m_inches ? 5 : 3);
    }
    if (m_kind == LayoutDialogKind::Systems) {
        return String::number(m_measuresPerSystem);
    }
    if (m_kind == LayoutDialogKind::Measure && field == MeasureStretch) {
        return number(m_measure.stretch);
    }
    if (m_kind == LayoutDialogKind::Measure && field == MeasureRepeatCount) {
        return String::number(m_measure.repeatCount);
    }
    if (m_kind == LayoutDialogKind::Measure) {
        return field == MeasureLength ? String(u"%1/%2").arg(m_measure.actualNumerator, m_measure.actualDenominator)
                                      : String::number(m_measure.numberOffset);
    }
    if (m_kind == LayoutDialogKind::Staff) {
        switch (field) {
        case StaffScale: return number(m_staff.scale);
        case StaffDistance: return number(m_staff.extraDistance);
        case StaffLines: return String::number(m_staff.lines);
        case StaffLineSpacing: return number(m_staff.lineDistance);
        case StaffBarlineFrom: return String::number(m_staff.barlineFrom);
        case StaffBarlineTo: return String::number(m_staff.barlineTo);
        default: break;
        }
        if (m_instrumentPart) {
            switch(field) {
            case StaffMinAmateur:return staffPitchName(m_instrumentPart->minAmateur);
            case StaffMaxAmateur:return staffPitchName(m_instrumentPart->maxAmateur);
            case StaffMinProfessional:return staffPitchName(m_instrumentPart->minProfessional);
            case StaffMaxProfessional:return staffPitchName(m_instrumentPart->maxProfessional);
            case StaffTransposeOctaves:return String::number(m_instrumentPart->octaves);
            case StaffStringData:{
                String result;
                for(int pitch:m_instrumentPart->stringPitches){if(!result.empty())result+=u",";result+=staffPitchName(pitch);}
                return result;
            }
            default:break;
            }
        }
        if (field == StaffLongName) { return m_longName; }
        if (field == StaffShortName) { return m_shortName; }
        return field == StaffName ? m_staff.typeName : m_staff.lineColor;
    }
    if (m_kind == LayoutDialogKind::Elements) {
        const auto& item = m_itemProperties[field];
        return item.mixed ? String() : item.text;
    }
    if ((m_kind == LayoutDialogKind::Drums && field == DrumSearch)
        || (m_kind == LayoutDialogKind::TextStyles && field == textStyleSearch)) {
        return m_filter;
    }
    if (m_kind == LayoutDialogKind::Drums && field == DrumChoiceSearch) {
        return m_drumChoiceFilter;
    }
    if (m_kind == LayoutDialogKind::Capo) {
        return m_capo.label;
    }
    if (m_kind == LayoutDialogKind::Style) {
        const bool second = field >= size_t(styleYBase);
        const size_t index = second ? field - styleYBase : field;
        if (index >= m_style.size()) return {};
        const auto& spec = styleFieldSpec(StyleField(index));
        return isNumericStyle(spec.kind) ? number((second ? m_style[index].second : m_style[index].number) * spec.displayScale)
                                         : m_style[index].text;
    }
    if (m_textStyle) {
        const auto& value = *m_textStyle->fields[field];
        return textStyleFieldSpec(TextStyleField(field)).control == TextStyleControl::Number ? number(value.number) : value.text;
    }
    const auto& drum = m_drumset->drum(m_drumPitch);
    return field == DrumName ? drum.name : drum.shortcut;
}

bool LayoutDialog::setTextValue(size_t field, const String& value, ScoreSession& score)
{
    if (textLabel(field).empty()) {
        return false;
    }
    const auto numeric = [&](double low, double high, bool integer = false) -> std::optional<double> {
        auto input = value.trimmed();
        const auto bytes = input.replace(u',', u'.').toStdString();
        char* end = nullptr;
        const double n = std::strtod(bytes.c_str(), &end);
        if (bytes.empty() || end != bytes.c_str() + bytes.size() || !std::isfinite(n)
            || n < low || n > high || (integer && n != std::trunc(n))) {
            return {};
        }
        return n;
    };
    if (m_kind == LayoutDialogKind::Page) {
        if (field == std::size(pageFields)) {
            auto n = numeric(1, 9999, true);
            if (n) { m_page.firstPage = int(*n); }
            return n.has_value();
        }
        if (field == 11) { field = 3; }
        const auto& spec = pageFields[field];
        const double factor = m_inches ? 25.4 : 1.;
        auto n = numeric(spec.minimum / factor, spec.maximum / factor);
        if (n && value != textValue(field)) { setPageField(field, *n * factor); }
        return n.has_value();
    }
    if (m_kind == LayoutDialogKind::Systems) {
        auto n = numeric(1, 64, true);
        if (n) { m_measuresPerSystem = int(*n); }
        return n.has_value();
    }
    if (m_kind == LayoutDialogKind::Style) {
        const bool second = field >= size_t(styleYBase);
        const size_t index = second ? field - styleYBase : field;
        if (index >= m_style.size()) return false;
        const auto& spec = styleFieldSpec(StyleField(index));
        if (isNumericStyle(spec.kind)) {
            auto n = numeric(spec.minimum * spec.displayScale, spec.maximum * spec.displayScale,
                             spec.kind == StyleKind::Integer || index == size_t(StyleField::MeasureNumberInterval));
            if (n) (second ? m_style[index].second : m_style[index].number) = *n / spec.displayScale;
            return n.has_value();
        }
    }
    if (m_textStyle && field < m_textStyle->fields.size()) {
        const auto& spec = textStyleFieldSpec(TextStyleField(field));
        if (spec.control == TextStyleControl::Number) {
            auto n = numeric(spec.minimum, spec.maximum, field == size_t(TextStyleField::FrameRound));
            if (n) { m_textStyle->fields[field]->number = *n; }
            return n.has_value();
        }
    }
    if (m_kind == LayoutDialogKind::Measure && field == MeasureStretch) {
        auto n = numeric(0, 20);
        if (n) { m_measure.stretch = *n; }
        return n.has_value();
    }
    if (m_kind == LayoutDialogKind::Measure && field == MeasureRepeatCount) {
        auto n = numeric(2, 99, true);
        if (n) { m_measure.repeatCount = int(*n); }
        return n.has_value();
    }
    if (m_kind == LayoutDialogKind::Measure) {
        const auto text = value.trimmed();
        bool ok = false;
        if (field == MeasureLength) {
            const auto parts = text.split(u'/');
            if (parts.size() != 2) {
                return false;
            }
            bool denominatorOk = false;
            const int numerator = parts[0].trimmed().toInt(&ok);
            const int denominator = parts[1].trimmed().toInt(&denominatorOk);
            if (!ok || !denominatorOk || !validMeasureLength(numerator, denominator)) {
                return false;
            }
            m_measure.actualNumerator = numerator;
            m_measure.actualDenominator = denominator;
        } else {
            const int number = text.toInt(&ok);
            if (!ok || number < -9999 || number > 9999) {
                return false;
            }
            m_measure.numberOffset = number;
        }
        return true;
    }
    if (m_kind == LayoutDialogKind::Staff) {
        const auto set = [&](auto& target, double minimum, double maximum) {
            using Value = std::remove_reference_t<decltype(target)>;
            auto n = numeric(minimum, maximum, std::is_integral_v<Value>);
            if (n) { target = static_cast<Value>(*n); }
            return n.has_value();
        };
        switch (field) {
        case StaffScale: return set(m_staff.scale, 10., 1000.);
        case StaffDistance: return set(m_staff.extraDistance, -50., 50.);
        case StaffLines: return set(m_staff.lines, 1., 14.);
        case StaffLineSpacing: return set(m_staff.lineDistance, .25, 20.);
        case StaffBarlineFrom: return set(m_staff.barlineFrom, -32., 32.);
        case StaffBarlineTo: return set(m_staff.barlineTo, -32., 32.);
        default: break;
        }
        if(m_instrumentPart) {
            if(field==StaffTransposeOctaves) return set(m_instrumentPart->octaves,0.,7.);
            if(field==StaffStringData){
                std::vector<int> pitches;
                for(const auto& token:value.split(u',')){auto pitch=staffPitch(token);if(!pitch)return false;pitches.push_back(*pitch);}
                if(pitches.size()!=m_instrumentPart->stringPitches.size())return false;
                m_instrumentPart->stringPitches=std::move(pitches);return true;
            }
            if(field>=StaffMinAmateur&&field<=StaffMaxProfessional) {
                const auto pitch=staffPitch(value);if(!pitch)return false;
                if(field==StaffMinAmateur)m_instrumentPart->minAmateur=*pitch;
                if(field==StaffMaxAmateur)m_instrumentPart->maxAmateur=*pitch;
                if(field==StaffMinProfessional)m_instrumentPart->minProfessional=*pitch;
                if(field==StaffMaxProfessional)m_instrumentPart->maxProfessional=*pitch;
                return true;
            }
        }
        auto text = value.trimmed();
        if (field == StaffLongName || field == StaffShortName) {
            if (!m_partIndex || value.size() > 256) { return false; }
            (field == StaffLongName ? m_longName : m_shortName) = value;
            return true;
        }
        if (field == StaffName) {
            if (text.size() > 160) {
                return false;
            }
            m_staff.typeName = text;
        } else {
            if (!text.empty() && text[0] != u'#') {
                text.prepend(u'#');
            }
            const auto color = Color::fromString(text);
            if (!color.isValid()) {
                return false;
            }
            m_staff.lineColor = String::fromStdString(color.toString());
        }
        return true;
    }
    if (m_kind == LayoutDialogKind::Elements) {
        if (!score.changeItemPropertyText(static_cast<ItemProperty>(field), value)) {
            return false;
        }
        readElementProperties(score);
        return true;
    }
    if ((m_kind == LayoutDialogKind::Drums && field == DrumSearch)
        || (m_kind == LayoutDialogKind::TextStyles && field == textStyleSearch)) {
        m_filter = value.trimmed();
        m_sidebar.offset = 0.;
        m_content.offset = 0.;
        m_firstPage = 0;
        return true;
    }
    if (m_kind == LayoutDialogKind::Drums && field == DrumChoiceSearch) {
        m_drumChoiceFilter = value.trimmed();
        m_firstPage = 0;
        return true;
    }
    if (m_kind == LayoutDialogKind::Style) {
        m_style[field].text = value;
        return true;
    }
    if (m_kind == LayoutDialogKind::Capo) {
        m_capo.label = value;
        return true;
    }
    if (m_textStyle) {
        String text = value.trimmed();
        if (field != static_cast<size_t>(TextStyleField::Family) && !text.empty() && text[0] != u'#') {
            text.prepend(u'#');
        }
        if (field == static_cast<size_t>(TextStyleField::Family) ? text.empty() || text.size() > 120
            : !Color::fromString(text).isValid()) {
            return false;
        }
        m_textStyle->fields[field]->text = text;
        return true;
    }
    String text = value.trimmed();
    auto& drum = m_drumset->drum(m_drumPitch);
    if (field == DrumName) {
        if (text.empty() || text.size() > 160) {
            return false;
        }
        drum.name = text;
    } else {
        if (text.size() > 64) {
            return false;
        }
        if (text.size() == 1 && text[0] >= u'a' && text[0] <= u'z') {
            text[0] -= u'a' - u'A';
        }
        const int existing = m_drumset->pitchForShortcut(text);
        if (existing >= 0 && existing != m_drumPitch) {
            return false;
        }
        drum.shortcut = text;
    }
    return true;
}

bool LayoutDialog::importDrumset(const ByteArray& data)
{
    if (!m_drumset) {
        return false;
    }
    const auto imported = readDrumset(data);
    if (!imported) {
        m_error = u"Could not read this drumset";
        return false;
    }
    *m_drumset = *imported;
    m_filter.clear();
    for (int pitch = 0; pitch < DRUM_INSTRUMENTS; ++pitch) {
        if (m_drumset->isValid(pitch)) {
            m_drumPitch = pitch;
            break;
        }
    }
    m_tab = DrumSoundsTab;
    showDrumPage(DrumPage::Main);
    return true;
}

ByteArray LayoutDialog::exportDrumset() const
{
    return m_drumset ? writeDrumset(*m_drumset) : ByteArray();
}

void LayoutDialog::showDrumPage(DrumPage page)
{
    m_drumPage = page;
    m_drumChoiceFilter.clear();
    m_error.clear();
    m_firstPage = 0;
}

bool LayoutDialog::goBack()
{
    if (m_popup >= 0) {
        m_popup = -1;
        return true;
    }
    switch (m_drumPage) {
    case DrumPage::Main: return false;
    case DrumPage::Glyphs: showDrumPage(DrumPage::Heads); break;
    case DrumPage::VariantPitch: case DrumPage::Articulation: case DrumPage::Tremolo:
        showDrumPage(DrumPage::Variant);
        break;
    default: showDrumPage(DrumPage::Main); break;
    }
    return true;
}

void LayoutDialog::changeDrumField(int field, int sign)
{
    if (!m_drumset) {
        return;
    }
    auto& drum = m_drumset->drum(m_drumPitch);
    switch (m_drumPage) {
    case DrumPage::Groups: {
        const auto group = static_cast<NoteHeadGroup>(field);
        const auto choices = drumHeadGroups();
        if (std::find(choices.begin(), choices.end(), group) != choices.end()) {
            setDrumHeadGroup(drum, group);
            showDrumPage(group == NoteHeadGroup::HEAD_CUSTOM ? DrumPage::Heads : DrumPage::Main);
        }
        return;
    }
    case DrumPage::Heads:
        if (static_cast<size_t>(field) < drum.noteheads.size()) {
            m_drumHeadDuration = static_cast<NoteHeadType>(field);
            showDrumPage(DrumPage::Glyphs);
        }
        return;
    case DrumPage::Glyphs: {
        const auto glyph = static_cast<SymId>(field);
        const auto& choices = drumHeadSymbols();
        if (std::find(choices.begin(), choices.end(), glyph) != choices.end()) {
            drum.noteheads[static_cast<size_t>(m_drumHeadDuration)] = glyph;
            showDrumPage(DrumPage::Heads);
        }
        return;
    }
    case DrumPage::Variant:
        if (field == VariantPitch) {
            showDrumPage(DrumPage::VariantPitch);
        } else if (field == VariantArticulation) {
            showDrumPage(DrumPage::Articulation);
        } else if (field == VariantTremolo) {
            showDrumPage(DrumPage::Tremolo);
        } else if (field == RemoveVariant && m_variantIndex && *m_variantIndex < drum.variants.size()) {
            drum.variants.erase(drum.variants.begin() + *m_variantIndex);
            showDrumPage(DrumPage::Main);
        }
        return;
    case DrumPage::VariantPitch:
        if (field >= 0 && field < DRUM_INSTRUMENTS) {
            m_variant.pitch = field;
            showDrumPage(DrumPage::Variant);
        }
        return;
    case DrumPage::Articulation:
        if (static_cast<size_t>(field) < std::size(drumArticulations)) {
            m_variant.articulationName = drumArticulationKey(drumArticulations[field].symbol);
            showDrumPage(DrumPage::Variant);
        }
        return;
    case DrumPage::Tremolo:
        if (field >= static_cast<int>(TremoloType::INVALID_TREMOLO) && field <= static_cast<int>(TremoloType::C64)) {
            m_variant.tremolo = static_cast<TremoloType>(field);
            showDrumPage(DrumPage::Variant);
        }
        return;
    case DrumPage::Main:
        break;
    }
    switch (m_tab) {
    case DrumSoundsTab:
        if (field >= 0 && field < DRUM_INSTRUMENTS) {
            m_drumPitch = field;
            m_tab = DrumSoundTab;
            m_firstPage = 0;
        }
        break;
    case DrumSoundTab:
        if (field == Assigned) {
            drum = m_drumset->isValid(m_drumPitch)
                   ? mu::engraving::DrumInstrument{}
                   : mu::engraving::DrumInstrument{ String(u"Drum %1").arg(m_drumPitch), NoteHeadGroup::HEAD_NORMAL, 0, DirectionV::AUTO };
        } else if (m_drumset->isValid(m_drumPitch)) {
            if (field == DrumLine) {
                drum.line = std::clamp(drum.line + sign, -127, 127);
            } else if (field == DrumVoice) {
                drum.voice = std::clamp(drum.voice + sign, 0, 3);
            } else if (field == DrumPadRow) {
                drum.panelRow = std::clamp(drum.panelRow + sign, -1, 127);
                if (drum.panelRow >= 0 && drum.panelColumn < 0) {
                    drum.panelColumn = 0;
                }
            } else if (field == DrumPadColumn) {
                drum.panelColumn = std::clamp(drum.panelColumn + sign, -1, 127);
                if (drum.panelColumn >= 0 && drum.panelRow < 0) {
                    drum.panelRow = 0;
                }
            } else if (field == DrumStem) {
                drum.stemDirection = static_cast<DirectionV>((static_cast<int>(drum.stemDirection) + 1) % 3);
            } else if (field == DrumHead) {
                showDrumPage(DrumPage::Groups);
            } else if (field == DrumCustomHeads) {
                showDrumPage(DrumPage::Heads);
            }
        }
        break;
    case DrumVariantsTab:
        if (m_drumset->isValid(m_drumPitch)) {
            if (field == addVariant) {
                m_variantIndex.reset();
                m_variant = { m_drumPitch, TremoloType::INVALID_TREMOLO, {} };
                showDrumPage(DrumPage::Variant);
            } else if (static_cast<size_t>(field) < drum.variants.size()) {
                m_variantIndex = static_cast<size_t>(field);
                m_variant = drum.variants[*m_variantIndex];
                showDrumPage(DrumPage::Variant);
            }
        }
        break;
    case DrumKitTab:
        if (field == ShowUnassigned) {
            m_showUnassignedDrums = !m_showUnassignedDrums;
        } else if (field == DrumColumns) {
            const auto columns = std::clamp(static_cast<int>(m_drumset->percussionPanelColumns()) + sign, 1, DRUM_INSTRUMENTS);
            m_drumset->setPercussionPanelColumns(columns);
        }
        break;
    }
}

void LayoutDialog::changeTablatureField(int field, int sign)
{
    auto& tab = *m_staff.tablature;
    const auto toggle = std::find_if(std::begin(tabToggles), std::end(tabToggles), [field](const auto& item) { return item.field == field; });
    if (toggle != std::end(tabToggles)) {
        tab.*(toggle->member) = !(tab.*(toggle->member));
        if (field == TabStemsThrough && tab.stemsThrough && tab.halfNoteStyle == 1) {
            tab.halfNoteStyle = 2;
        }
        return;
    }
    switch (field) {
    case TabDurationMode: tab.noteValues = static_cast<TabNoteValues>((int(tab.noteValues) + 1) % 3); break;
    case TabMinim:
        tab.halfNoteStyle = (tab.halfNoteStyle + 1) % 3;
        if (tab.stemsThrough && tab.halfNoteStyle == 1) {
            tab.halfNoteStyle = 2;
        }
        break;
    case TabRepeat: tab.repeatSymbols = (tab.repeatSymbols + 1) % 4; break;
    case TabDurationFont: {
        const auto fonts = tablatureFontNames(true);
        if (!fonts.empty()) {
            const auto it = std::find(fonts.begin(), fonts.end(), tab.durationFont);
            tab.durationFont = it == fonts.end() ? fonts.front() : fonts[(it - fonts.begin() + 1) % fonts.size()];
        }
        break;
    }
    case TabFretPreset: {
        const auto fonts = tablatureFontNames(false);
        if (!fonts.empty()) {
            tab.fretPreset = (tab.fretPreset + 1) % fonts.size();
        }
        break;
    }
    case TabDurationSize: tab.durationFontSize = std::clamp(tab.durationFontSize + .5 * sign, 3., 48.); break;
    case TabDurationOffset: tab.durationOffset = std::clamp(tab.durationOffset + .25 * sign, -8., 8.); break;
    case TabFretSize: tab.fretFontSize = std::clamp(tab.fretFontSize + .5 * sign, 3., 48.); break;
    case TabFretOffset: tab.fretOffset = std::clamp(tab.fretOffset + .25 * sign, -8., 8.); break;
    default: break;
    }
}

LayoutDialog::ScrollArea LayoutDialog::scrollAreaAt(const PointF& point) const
{
    if (m_popup >= 0) {
        // The staff/part dropdown replaces the sidebar with its own list.
        if (m_kind == LayoutDialogKind::Staff && m_tab == 0 && m_sidebar.scrollable() && m_sidebar.viewport.contains(point)) return ScrollArea::Sidebar;
        return ScrollArea::None;
    }
    if (m_sidebar.scrollable() && m_sidebar.viewport.contains(point)) return ScrollArea::Sidebar;
    if (m_content.scrollable() && m_content.viewport.contains(point)) return ScrollArea::Content;
    return ScrollArea::None;
}

bool LayoutDialog::scrollbarAt(ScrollArea area, const PointF& point) const
{
    if (area == ScrollArea::None) return false;
    const auto& view = pane(area);
    const auto geometry = listScrollGeometry(view.viewport, view.content, view.offset);
    return geometry.valid() && geometry.hit.contains(point);
}

bool LayoutDialog::scroll(ScrollArea area, double distance)
{
    if (area == ScrollArea::None || !std::isfinite(distance)) return false;
    auto& view = pane(area);
    if (!view.scrollable()) return false;
    const double old = view.offset;
    view.offset = std::clamp(old + distance, 0., view.overflow());
    return old != view.offset;
}

bool LayoutDialog::dragScrollbar(ScrollArea area, double distance)
{
    if (area == ScrollArea::None) return false;
    const auto& view = pane(area);
    if (!view.scrollable()) return false;
    const auto geometry = listScrollGeometry(view.viewport, view.content, view.offset);
    return geometry.valid() && scroll(area, geometry.contentDelta(distance));
}

bool LayoutDialog::pageScroll(int direction)
{
    if (m_kind != LayoutDialogKind::Style && m_kind != LayoutDialogKind::TextStyles
        && m_kind != LayoutDialogKind::Staff && m_kind != LayoutDialogKind::Measure
        && m_kind != LayoutDialogKind::Page && m_kind != LayoutDialogKind::Systems) return false;
    if (m_content.scrollable()) scroll(ScrollArea::Content, direction * m_content.viewport.height() * .9);
    else if (m_sidebar.scrollable()) scroll(ScrollArea::Sidebar, direction * m_sidebar.viewport.height() * .9);
    return true;
}

RectF LayoutDialog::paintStaffPart(Painter& painter,std::vector<EditorButton>& buttons,const RectF& screen,const RectF& panel,const ScoreSession& score)
{
    const Color ink=windowTheme::title,muted(windowTheme::disabled),border=windowTheme::stroke,fill(windowTheme::raised),selected(windowTheme::active);
    const double left=panel.left()+11., right=panel.right()-19., width=right-left;
    const bool wide=width>=690.;
    const bool namesBeside=width>=470.;
    const double footer=panel.bottom()-44., top=panel.top()+36.;
    const RectF view(panel.left()+4.,top,panel.width()-8.,std::max(1.,footer-top-4.));
    const bool hasPart=m_instrumentPart.has_value();
    const bool showPrefer=hasPart && m_instrumentPart->interval!=0&&m_instrumentPart->interval!=25;
    const bool hasStrings=hasPart&&m_instrumentPart->strings>0;
    // Desktop uses three columns above two large text boxes; on a small
    // screen stack the same controls into one continuous, scrollable form.
    const double staffH=wide?214.:444.;
    const double nameH=wide?std::clamp(view.height()-staffH-214.-(showPrefer?32.:0.)-(hasStrings?36.:0.),92.,184.):85.;
    const double partH=hasPart? (namesBeside?nameH+205.:2*nameH+238.)+(showPrefer?34.:0.)+(hasStrings?36.:0.)+(wide?0.:58.):0.;
    const double height=staffH+partH+8.+(uiFitRow(painter,view,24.)!=view?view.height()*.5:0.);
    m_content.layout(view,height);m_sidebar.viewport={};
    painter.fillRect(screen,windowTheme::scrim(85));
    buttons.clear();buttons.push_back({screen,Action::BlockInput});
    windowTheme::frame(painter,panel);
    label(painter,RectF(left+2.,panel.top()+3.,width-4.,30.),u"Staff/Part properties",16,ink);
    const double y0=view.top()-m_content.offset;
    RectF dropdownAnchor;
    painter.save();painter.setClipRect(view);
    auto hit=[&](const RectF& r,Action a,int arg,const String& text={},bool enabled=true,bool active=false) {
        const auto h=r.intersected(view);if(h.isValid()&&enabled)buttons.push_back({h,a,arg,text,active});
    };
    auto group=[&](double y,double h,const char16_t* title) {
        label(painter,RectF(left+2.,y,width-4.,20.),title,12,ink);
        const RectF r(left,y+22.,width,h-23.);
        painter.setPen(Pen(border));painter.setBrush(Brush(windowTheme::background));
        windowTheme::outline(painter, r, border, 1., windowTheme::controlRadius);
    };
    auto button=[&](const RectF& original,const String& text,Action action,int id=0,bool enabled=true) {
        const auto r=uiFitRow(painter,original,std::min(48.,original.width())); if(!r.isValid())return;
        windowTheme::fill(painter,r,fill);label(painter,r,text,12,enabled?ink:muted,AlignCenter);
        hit(r,action,id,text,enabled);
    };
    auto spin=[&](const RectF& original,int id,String suffix={}) {
        const auto r=uiFitRow(painter,original,std::min(48.,original.width())); if(!r.isValid())return;
        drawFormStepper(painter,buttons,r,textValue(id)+suffix,Action::LayoutAdjust,-(id+1),id+1,
                        true,true,true,FormEditBinding{Action::LayoutText,id,textLabel(id)},false,view);
    };
    auto check=[&](const RectF& original,const String& text,int id,bool state,bool radio=false) {
        const auto r=uiFitRow(painter,original,std::min(48.,original.width())); if(!r.isValid())return;
        const RectF mark(r.left(),r.center().y()-10.,20.,20.);
        if(radio) {
            drawFormRadio(painter,mark,state,true,{},radioMotionKey(Action::LayoutPick,id,uint32_t(m_kind)));
        } else {
            drawCheckbox(painter,mark,state,false,true,{windowTheme::check,windowTheme::onCheck},controlMotionKey(Action::LayoutPick,id,3));
        }
        multilineLabel(painter,r.adjusted(26.,0.,0.,0.),text,12,ink);
        hit(r,Action::LayoutPick,id,text,true,state);
    };
    auto dropdown=[&](const RectF& original,const String& text,int id) {
        const auto r=uiFitRow(painter,original,std::min(48.,original.width())); if(!r.isValid())return;
        drawFormField(painter,r,text,true,FormAffordance::Choice,m_popup==id);
        hit(r,Action::LayoutPick,id,text);if(m_popup==id)dropdownAnchor=r;
    };
    group(y0,staffH,u"Staff properties");
    const double inset=left+12., body=width-24.;
    const double c1=wide?body*.38:body;
    const double c2=wide?body*.30:body;
    const double c3=wide?body-c1-c2:body;
    const double fx=inset, fy=y0+34., sx=wide?fx+c1+3.:fx, sy=wide?fy:fy+166., tx=wide?sx+c2:fx, ty=wide?fy:sy+132.;
    const double spinW=std::min(140.,c1*.46), stepX=fx+c1-spinW-12.;
    label(painter,RectF(fx,fy,c1-spinW,26.),u"Style group:",12,ink);
    label(painter,RectF(stepX,fy,spinW+5.,26.),m_staff.tablature?u"Tablature":m_staff.noteHeadScheme?u"Standard":u"Percussion",12,ink);
    const int staffNums[]={StaffLines,StaffLineSpacing,StaffDistance,StaffScale};
    const char16_t* labels[]={u"Lines:",u"Line distance:",u"Extra distance above staff:",u"Scale:"};
    for(int i=0;i<4;++i) {
        const double y=fy+33.+i*33.;
        multilineLabel(painter,RectF(fx,y,stepX-fx-3.,29.),uiText(labels[i]),12,ink);
        spin(RectF(stepX,y+2.,spinW,25.),staffNums[i],i==3?String(u"%"):i>0?String(u"sp"):String());
    }
    const int checks[]={StaffClef,StaffTime,StaffBarlines,StaffSystemBarline};
    const bool states[]={m_staff.showClef,m_staff.showTime,m_staff.showBarlines,m_staff.hideInitialBarline};
    const char16_t* captions[]={u"Show clef",u"Show time signature",u"Show barlines",u"Hide system barline"};
    for(int i=0;i<4;++i) check(RectF(sx,sy+i*(wide?33.:24.),c2-8.,26.),uiText(captions[i]),checks[i],states[i]);
    const double mergeY=sy+(wide?132.:100.);
    label(painter,RectF(sx,mergeY,c2-60.,27.),u"Merge matching rests:",12,ink);
    dropdown(RectF(sx+c2-65.,mergeY,57.,27.),uiText(settingOverrides[size_t(m_staff.mergeRests)]),StaffMergeRests);
    check(RectF(tx,ty,c3-8.,26.),uiText(u"Invisible staff lines"),StaffInvisible,m_staff.invisible);
    label(painter,RectF(tx,ty+32.,c3*.55,28.),u"Staff line color:",12,ink);
    const auto color=uiFitRow(painter,RectF(tx+c3*.55,ty+32.,c3*.4,28.),24.);
    if(color.isValid()){literalStaffColor(painter,color,Color::fromString(m_staff.lineColor));
    hit(color,Action::LayoutText,StaffColor,u"Staff line color");}
    button(RectF(tx,ty+66.,c3-8.,32.),uiText(u"Advanced style properties…"),Action::LayoutTab,1);
    if(hasPart) {
        const double py=y0+staffH+5.;
        group(py,partH,u"Part properties");
        double y=py+32.;
        label(painter,RectF(inset,y,wide?c1:body*.56,30.),uiText(u"Instrument:")+u" "+uiInstrument(m_instrumentPart->instrument),12,ink);
        button(RectF(inset+(wide?c1:body*.56),y,wide?c2:body*.44-3.,30.),uiText(u"Replace instrument…"),Action::InstrumentReplace,0,score.canEditInstruments());
        y+=39.;
        const double nameW=namesBeside?(body-8.)/2.:body;
        for(int i=0;i<2;++i) {
            const double nx=inset+(namesBeside?i*(nameW+8.):0.);
            label(painter,RectF(nx,y,nameW,21.),i?u"Short instrument name:":u"Long instrument name:",12,ink);
            const auto box=uiFitControl(painter,RectF(nx,y+23.,nameW,nameH),48.,28.);
            if(box.isValid()){drawFormFieldSurface(painter,box);
            multilineLabel(painter,box.adjusted(6.,5.,-6.,-5.),i?m_shortName:m_longName,13,ink,draw::AlignTop);
            hit(box,Action::LayoutText,i?StaffShortName:StaffLongName,i?m_shortName:m_longName);}
            if(!namesBeside)y+=nameH+29.;
        }
        if(namesBeside)y+=nameH+29.;
        label(painter,RectF(inset,y,body,20.),u"Usable pitch range:",12,ink);y+=23.;
        const double rangeW=wide?body*.5:body;
        const double rangeLabel=std::max(75., std::max(localizedWidth(u"Professional:",12),localizedWidth(u"Amateur:",12))+8.);
        for(int i=0;i<2;++i) {
            const double rx=inset+(wide?i*rangeW:0.);
            label(painter,RectF(rx,y,rangeLabel-3.,29.),i?u"Professional:":u"Amateur:",12,ink);
            const double fieldW=std::max(35.,(rangeW-rangeLabel-7.-16.-48.)/2.);
            for(int j=0;j<2;++j) {
                const int id=StaffMinAmateur+2*i+j;
                const RectF original(rx+rangeLabel+j*(fieldW+34.),y+2.,fieldW,26.);
                const auto field=uiFitRow(painter,original,24.);
                if(!field.isValid())continue;
                drawFormField(painter,field,textValue(id));
                hit(field,Action::LayoutText,id,textLabel(id));
                const auto pencil=uiFitRow(painter,RectF(original.right()+3.,original.top(),24.,26.),20.);
                if(!pencil.isValid())continue;
                windowTheme::fill(painter,pencil,fill);drawEditorIcon(painter,pencil,ui::IconCode::Code::EDIT,true);
                hit(pencil,Action::LayoutText,id,textLabel(id));
            }
            if(!wide)y+=34.;
        }
        if(wide)y+=34.;
        painter.fillRect(RectF(inset,y,body,1.),border);y+=6.;
        const double transpLabel=std::min(std::max(94.,localizedWidth(u"Transposition:",12)+8.),std::max(94.,body*.38));
        label(painter,RectF(inset,y,transpLabel-2.,28.),u"Transposition:",12,ink);
        const double octaveW=std::clamp(body-transpLabel-80.,60.,100.);
        spin(RectF(inset+transpLabel,y+2.,octaveW,24.),StaffTransposeOctaves);
        const double intervalX=transpLabel+octaveW+80.;
        label(painter,RectF(inset+transpLabel+octaveW+4.,y,76.,28.),u"Octave(s) +",12,ink);
        if(wide) {
            const double dropdownW=std::max(48.,std::min(std::max(140.,localizedWidth(staffIntervals[m_instrumentPart->interval],12)+32.),body-intervalX-165.));
            dropdown(RectF(inset+intervalX,y,dropdownW,28.),uiText(staffIntervals[m_instrumentPart->interval]),StaffTransposeInterval);
            const double rx=inset+intervalX+dropdownW+9.;
            check(RectF(rx,y,76.,28.),uiText(u"Up"),StaffTransposeUp,m_instrumentPart->up,true);
            check(RectF(rx+78.,y,76.,28.),uiText(u"Down"),StaffTransposeDown,!m_instrumentPart->up,true);
            y+=33.;
        } else {
            y+=32.;dropdown(RectF(inset,y,body-151.,28.),uiText(staffIntervals[m_instrumentPart->interval]),StaffTransposeInterval);
            check(RectF(inset+body-147.,y,72.,28.),uiText(u"Up"),StaffTransposeUp,m_instrumentPart->up,true);
            check(RectF(inset+body-73.,y,72.,28.),uiText(u"Down"),StaffTransposeDown,!m_instrumentPart->up,true);y+=34.;
        }
        if(showPrefer) {
            multilineLabel(painter,RectF(inset,y,body-102.,30.),uiText(u"Prefer sharps or flats for transposed key signatures:"),12,ink);
            dropdown(RectF(inset+body-98.,y,98.,28.),uiText(staffPreferences[std::clamp(m_instrumentPart->preferSharpFlat,0,3)]),StaffPreferSharpFlat);y+=34.;
        }
        if(hasStrings) {
            label(painter,RectF(inset,y,body*.42,29.),String(uiText(u"Number of strings:"))+u" "+String::number(m_instrumentPart->strings),12,ink);
            button(RectF(inset+body*.43,y,body*.56,29.),uiText(u"Edit string data…"),Action::LayoutText,StaffStringData,true);
        }
    }
    painter.restore();
    drawListScrollBar(painter,view,height,m_content.offset, &buttons);
    windowTheme::fillRadius(painter,RectF(panel.left()+1.,footer,panel.width()-2.,std::max(0.,panel.bottom()-footer-1.)),windowTheme::background,windowTheme::windowRadius-1.,windowTheme::BottomCorners);
    const auto parts=score.scoreInstruments();
    size_t count=0;for(const auto& part:parts)count+=part.staffCount;
    iconButton(painter,buttons,RectF(left,footer+6.,30.,30.),ui::IconCode::Code::ARROW_UP,Action::LayoutAdjust,-(StaffAdjacent+1),false,m_staff.number>1);
    iconButton(painter,buttons,RectF(left+36.,footer+6.,30.,30.),ui::IconCode::Code::ARROW_DOWN,Action::LayoutAdjust,StaffAdjacent+1,false,size_t(m_staff.number)<count);
    const double w=std::min(132.,(width-79.)/3.);
    for(int i=0;i<3;++i) {
        const auto r=uiFitRow(painter,RectF(right-(3-i)*w-(2-i)*6.,footer+6.,w,30.),24.);
        if(!r.isValid())continue;
        windowTheme::fill(painter,r,i==2?selected:fill);
        const auto text=uiText(i==0?u"Apply":i==1?u"Cancel":u"OK");
        label(painter,r,text,12,ink,AlignCenter);
        buttons.push_back({r,i==1?Action::LayoutCancel:Action::LayoutApply,i==0?1:0,text});
    }
    if(!m_error.empty()) label(painter,RectF(left+70.,footer,width-70.-3*w-12.,42.),uiMessage(m_error),11,windowTheme::error);
    if(m_popup>=0 && dropdownAnchor.isValid()) {
        const int n=m_popup==StaffTransposeInterval?int(std::size(staffIntervals)):m_popup==StaffMergeRests?3:4;
        const int first=m_popup==StaffTransposeInterval?StaffIntervalFirst:m_popup==StaffMergeRests?StaffMergeFirst:StaffPreferFirst;
        const double itemH=29.,popupW=std::min(std::max(dropdownAnchor.width(),220.),panel.width()-18.), popupH=std::min(itemH*n+8.,panel.height()-22.);
        const double px=std::clamp(dropdownAnchor.left(),panel.left()+8.,panel.right()-popupW-8.);
        const double py=std::clamp(dropdownAnchor.bottom()+3.,panel.top()+8.,panel.bottom()-popupH-8.);
        const RectF popup(px,py,popupW,popupH);
        windowTheme::menuFrame(painter,popup);
        buttons.clear();buttons.push_back({screen,Action::LayoutPick,StaffDropdownClose});
        const RectF list=popup.adjusted(4.,4.,-4.,-4.);
        m_sidebar.layout(list,itemH*n);painter.save();painter.setClipRect(list);
        const int current=m_popup==StaffTransposeInterval?m_instrumentPart->interval:m_popup==StaffMergeRests?int(m_staff.mergeRests):m_instrumentPart->preferSharpFlat;
        std::vector<RectF> cells;
        for(int i=0;i<n;++i)cells.push_back(uiFitRow(painter,RectF(list.left(),list.top()+i*itemH-m_sidebar.offset,listScrollContent(list,itemH*n).width(),itemH),40.));
        drawSelectionGroup(painter,cells,current,controlMotionKey(Action::LayoutPick,m_popup,111),false,true,SelectionGroupStyle::SettingsRail);
        for(int i=0;i<n;++i) {
            const auto r=cells[i];
            if(!r.isValid())continue;
            const auto row=r.intersected(list);if(!row.isValid())continue;
            const auto title=uiText(m_popup==StaffTransposeInterval?staffIntervals[i]:m_popup==StaffMergeRests?settingOverrides[i]:staffPreferences[i]);
            // The common selection indicator has already painted the active row.
            label(painter,r.adjusted(5.,0.,-3.,0.),title,12,ink);
            buttons.push_back({row,Action::LayoutPick,first+i,title,i==current});
        }
        painter.restore();drawListScrollBar(painter,list,itemH*n,m_sidebar.offset, &buttons);
    }
    return panel;
}

RectF LayoutDialog::paint(Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
                          const RectF& panel, const ScoreSession& score)
{
    m_sidebar.viewport = {};
    m_content.viewport = {};
    if(m_kind==LayoutDialogKind::Staff && m_tab==0) return paintStaffPart(painter,buttons,screen,panel,score);
    const bool spread = panel.width() >= 648. && panel.height() >= 400.;
    const bool inlineInterval = m_kind == LayoutDialogKind::Systems && m_tab == 0 && panel.width() >= 425.;
    const bool pageSpread = m_kind == LayoutDialogKind::Page && spread;
    const bool measureTable = m_kind == LayoutDialogKind::Measure && panel.width() >= 550. && panel.height() >= 405.;
    const std::array<const char16_t*, 2> systemTabs { u"Measures per system", u"Tools" };
    const std::array<const char16_t*, 2> pageTabs { u"Paper", u"Margins" };
    static const auto styleTabs = [] {
        std::vector<const char16_t*> result;
        for (size_t i = 0; i < size_t(StyleField::Count); ++i) {
            const auto section = styleFieldSpec(StyleField(i)).section;
            if (result.empty() || std::u16string_view(result.back()) != section) { result.push_back(section); }
        }
        return result;
    }();
    const std::array<const char16_t*, 4> drumTabs { u"Sounds", u"Sound", u"Variants", u"Kit" };
    const std::array<const char16_t*, 4> textTabs { u"Styles", u"Font", u"Placement", u"Frame" };
    const std::array<const char16_t*, 2> capoTabs { u"General", u"Strings" };
    const std::array<const char16_t*, 2> measureTabs { u"Measure", u"Staves" };
    const std::array<const char16_t*, 5> staffTabs { u"Staff", u"Notation", u"Presets", u"Tablature", u"Tab fonts" };
    const std::array<const char16_t*, 4> propertyTabs { u"General", u"Notation", u"Text", u"Playback" };
    std::array<bool, propertyTabs.size()> propertyTabsEnabled {};
    const std::span<const char16_t* const> tabs = m_kind == LayoutDialogKind::Systems ? std::span<const char16_t* const>(systemTabs)
                                                : m_kind == LayoutDialogKind::Page && !pageSpread ? std::span<const char16_t* const>(pageTabs)
                                                : m_kind == LayoutDialogKind::Style ? std::span<const char16_t* const>(styleTabs)
                                                : m_kind == LayoutDialogKind::Drums && m_drumPage == DrumPage::Main
                                                ? std::span<const char16_t* const>(drumTabs)
                                                : m_kind == LayoutDialogKind::TextStyles && m_textStyle ? std::span<const char16_t* const>(textTabs)
                                                : m_kind == LayoutDialogKind::Capo ? std::span<const char16_t* const>(capoTabs)
                                                : m_kind == LayoutDialogKind::Measure && !measureTable ? std::span<const char16_t* const>(measureTabs)
                                                : m_kind == LayoutDialogKind::Staff ? std::span<const char16_t* const>(staffTabs).first(m_staff.tablature ? 5 : 3)
                                                : m_kind == LayoutDialogKind::Elements && !m_itemChoice ? std::span<const char16_t* const>(propertyTabs)
                                                : std::span<const char16_t* const>();
    std::vector<Row> rows;
    switch (m_kind) {
    case LayoutDialogKind::Page: {
        if (pageSpread) { break; }
        if (m_tab == 0) {
            const size_t paper = paperIndex(m_page);
            rows.push_back({ u"Page size", paper < std::size(papers) ? papers[paper].name : u"Custom", Action::LayoutPick, 0 });
            rows.push_back({ u"Orientation", m_page.width <= m_page.height ? u"Portrait" : u"Landscape", Action::LayoutPick, 1 });
            rows.push_back({ u"Unit", m_inches ? u"Inch (in)" : u"Millimeter (mm)", Action::LayoutPick, 3 });
            for (int i = 0; i < 3; ++i) {
                rows.push_back({ pageFields[i].label, textValue(i), Action::LayoutAdjust, i + 1, Control::Step });
            }
            rows.push_back({ u"First page number:", textValue(10), Action::LayoutAdjust, 11, Control::Step });
        }
        if (m_tab == 1) {
            toggleRow(rows, u"Two sided", m_page.twoSided, Action::LayoutPick, 2);
            toggleRow(rows, u"Apply to all parts", m_includeParts, Action::LayoutPick, -1);
            for (int i = 3; i < (m_page.twoSided ? 10 : 7); ++i) {
                rows.push_back({ pageFields[i].label, textValue(i), Action::LayoutAdjust, i + 1, Control::Step });
            }
        }
        break;
    }
    case LayoutDialogKind::Style: {
        for (const auto key : orderedStyleFields(styleTabs[m_tab])) {
            const auto& spec = styleFieldSpec(key);
            if (!styleDashFieldVisible(key, m_style)) continue;
            const auto& value = m_style[size_t(key)];
            const int id = static_cast<int>(key);
            if (const auto group = desktopStyleGroup(key)) groupRow(rows, group);
            if (key == StyleField::Extra_hideInstrumentNameIfOneInstrument) groupRow(rows, u"Instrument names");
            if (key == StyleField::Studio_swingUnit) groupRow(rows, u"Swing settings");
            if (key == StyleField::Extra_minVerticalDistance) groupRow(rows, u"Autoplace");
            const bool enabled = styleFieldEnabled(key, m_style)
                                 && !(key == StyleField::Extra_firstSystemIndentationValue && !m_style[size_t(StyleField::Extra_enableIndentationOnFirstSystem)].number)
                                 && !((key == StyleField::KeepFirstSystem || key == StyleField::SingleStaffBrackets) && !m_style[size_t(StyleField::EmptyStaves)].number)
                                 && !(key == StyleField::Studio_swingRatio && !swingChoice(m_style[size_t(StyleField::Studio_swingUnit)]));
            if (simpleTabField(key)) {
                // The original Tablature page has a matrix: one row per mark and a checkbox for
                // each staff preset. Keep independent engine styles for Simple and Common.
                if (key == StyleField::Parity_slurShowTabSimple) groupRow(rows, u"Select the elements displayed in common and simple tablature staves");
                const auto name = std::u16string_view(spec.label);
                rows.push_back({ String(std::u16string(name.substr(0, name.size() - 9)).c_str()), {}, Action::LayoutPick, id, Control::StyleTabPair });
                continue;
            }
            if (commonTabField(key)) continue;
            switch (spec.kind) {
            case StyleKind::Integer:
            case StyleKind::PointY:
            case StyleKind::Number: {
                const double displayed = value.number * spec.displayScale;
                const auto display = spec.displayScale == 100. ? String::number(std::lround(displayed)) + u"%"
                                     : spec.kind == StyleKind::Integer ? String::number(std::lround(displayed)) : number(displayed);
                rows.push_back({ spec.label, display, Action::LayoutAdjust, id + 1, Control::Step, enabled });
                break;
            }
            case StyleKind::Point: rows.push_back({ spec.label, {}, Action::LayoutAdjust, id, Control::StylePoint, enabled }); break;
            case StyleKind::Toggle: rows.push_back({ spec.label, onOff(value.number != 0.), Action::LayoutPick, id, Control::Toggle, enabled }); break;
            case StyleKind::Text: rows.push_back({ spec.label, value.text.empty() ? String(u"Edit…") : value.text, Action::LayoutText, id, Control::Pick, enabled }); break;
            case StyleKind::MusicFont:
                rows.push_back({ spec.label, value.text, Action::LayoutPick, id, Control::Pick, enabled });
                rows.push_back({uiOriginal(u"musescore",u"EditStyleBase",u"Automatically load style settings based on font"),
                                onOff(m_optimizeFontStyle),Action::LayoutPick,styleOptimizeFontAction,Control::Toggle,enabled});
                break;
            case StyleKind::Combo: rows.push_back({ spec.label, selectedStyleOption(key, value), Action::LayoutPick, id, Control::Pick, enabled }); break;
            case StyleKind::Choice: {
                const auto options = styleFieldOptions(key);
                if (options.empty()) {
                    rows.push_back({ spec.label, {}, Action::LayoutPick, id, Control::StyleChoices, enabled });
                    break;
                }
                // Long desktop radio groups are vertical so labels and their targets fit on a phone.
                rows.push_back({ spec.label, {}, Action::LayoutReset, id + 1, Control::Heading, enabled });
                for (size_t i = 0; i < options.size(); ++i) {
                    const bool permitted = key != StyleField::Parity_singleMeasureMMRestUseNormalRest
                                           || options[i].value != 0 || !m_style[size_t(StyleField::Parity_oldStyleMultiMeasureRests)].number;
                    rows.push_back({ options[i].label, onOff(optionSelected(options[i], value)), Action::LayoutPick,
                                     styleOptionAction(key, int(i)), Control::Radio, enabled && permitted });
                }
                break;
            }
            }
        }
        break;
    }
    case LayoutDialogKind::Measure:
        if (m_tab == 0 || measureTable) {
            rows.push_back({ u"Adjacent measure", String::number(m_measure.number), Action::LayoutAdjust, AdjacentMeasure + 1, Control::Step,
                             m_measure.hasPrevious || m_measure.hasNext });
            rows.push_back({ u"Nominal time signature", String(u"%1/%2").arg(m_measure.nominalNumerator, m_measure.nominalDenominator),
                             Action::BlockInput, 0, Control::Pick, false });
            rows.push_back({ u"Actual duration", textValue(MeasureLength), Action::LayoutText, MeasureLength });
            rows.push_back({ u"Measure number offset", textValue(MeasureOffset), Action::LayoutText, MeasureOffset });
            rows.push_back({ u"Layout stretch", number(m_measure.stretch), Action::LayoutAdjust, MeasureStretch + 1, Control::Step });
            rows.push_back({ u"Measure number mode:", measureNumbers[static_cast<size_t>(m_measure.numbering)], Action::LayoutPick, MeasureNumbering });
            toggleRow(rows, u"Exclude from numbering", m_measure.excludeFromNumbering, Action::LayoutPick, MeasureIrregular);
            toggleRow(rows, u"Break multi-measure rest", m_measure.breakMultiRest, Action::LayoutPick, MeasureBreak);
            if (m_measure.repeatEnd) {
                rows.push_back({ u"Repeat count", String::number(m_measure.repeatCount), Action::LayoutAdjust, MeasureRepeatCount + 1,
                                 Control::Step });
            }
        } else if (m_measureStaff < m_measure.staves.size()) {
            const auto& staff = m_measure.staves[m_measureStaff];
            const auto visibleCount = std::count_if(m_measure.staves.begin(), m_measure.staves.end(), [](const auto& item) { return item.visible; });
            rows.push_back({ u"Staff", String(u"%1 / %2").arg(m_measureStaff + 1, m_measure.staves.size()), Action::LayoutAdjust,
                             MeasureStaff + 1, Control::Step, m_measure.staves.size() > 1 });
            rows.push_back({ u"Visible in this measure", onOff(staff.visible), Action::LayoutPick, MeasureStaffVisible, Control::Toggle,
                             !staff.visible || visibleCount > 1 });
            toggleRow(rows, u"Stemless in this measure", staff.stemless, Action::LayoutPick, MeasureStaffStemless);
            rows.push_back({ u"Hide staff if empty", settingOverrides[static_cast<size_t>(staff.hideWhenEmpty)], Action::LayoutPick,
                             MeasureStaffHideEmpty });
        }
        break;
    case LayoutDialogKind::Elements: {
        if (m_itemChoice) {
            const auto& spec = itemPropertySpec(*m_itemChoice);
            const auto& current = m_itemProperties[static_cast<size_t>(*m_itemChoice)];
            for (int option = static_cast<int>(spec.minimum); option <= spec.maximum; ++option) {
                const bool selected = !current.mixed && current.number == option;
                rows.push_back({ score.itemPropertyChoice(*m_itemChoice, option), selected ? u"Selected" : u"Select", Action::LayoutPick,
                                 option, Control::Pick, !selected });
            }
            break;
        }
        for (size_t index = 0; index < m_itemProperties.size(); ++index) {
            const auto field = static_cast<ItemProperty>(index);
            const auto& value = m_itemProperties[index];
            if (!value.supported) {
                continue;
            }
            const auto& spec = itemPropertySpec(field);
            propertyTabsEnabled[static_cast<size_t>(spec.section)] = true;
            if (static_cast<int>(spec.section) != m_tab) {
                continue;
            }
            const int id = static_cast<int>(index);
            Row row { uiText(spec.label), {}, Action::LayoutPick, id };
            switch (spec.control) {
            case ItemPropertyControl::Toggle:
                row.value = field == ItemProperty::Visible ? (value.number ? u"Visible" : u"Hidden") : onOff(value.number != 0.);
                row.control = Control::Toggle;
                break;
            case ItemPropertyControl::Number:
                row = { spec.label, number(value.number), Action::LayoutAdjust, id + 1, Control::Step };
                break;
            case ItemPropertyControl::Choice:
                row.value = score.itemPropertyChoice(field, static_cast<int>(value.number));
                break;
            case ItemPropertyControl::Color: {
                const auto color = std::find(std::begin(colors), std::end(colors), static_cast<unsigned>(value.number));
                row.value = color == std::end(colors) ? value.text : String::fromAscii(colorNames[color - std::begin(colors)]);
                break;
            }
            case ItemPropertyControl::Text:
                row.value = value.text.empty() ? String(u"Edit…") : value.text;
                row.action = Action::LayoutText;
                break;
            }
            if (value.mixed) {
                row.value = u"Mixed";
            }
            rows.push_back(std::move(row));
        }
        if (!rows.empty() && (m_tab == static_cast<int>(ItemPropertySection::General)
                              || (m_tab == static_cast<int>(ItemPropertySection::Notation) && !propertyTabsEnabled[0]))) {
            rows.push_back({ u"Reset selected properties", u"Reset", Action::LayoutPick, static_cast<int>(ItemProperty::Reset) });
        }
        if (rows.empty()) {
            rows.push_back({ u"No editable properties in this tab", {}, Action::BlockInput, 0, Control::Pick, false });
        }
        break;
    }
    case LayoutDialogKind::Systems:
        if (m_tab == 0) {
            rows.push_back({ inlineInterval ? u"Lock layout with" : u"Lock layout with X measures per system",
                             onOff(m_lockMode == LockMode::Interval), Action::LayoutPick, 0, Control::Radio });
            if (!inlineInterval) {
                rows.push_back({ u"Number of measures", textValue(0), Action::LayoutAdjust, 1, Control::Step, m_lockMode == LockMode::Interval });
            }
            rows.push_back({ u"Add system locks to each system", onOff(m_lockMode == LockMode::Each), Action::LayoutPick, 1, Control::Radio });
            rows.push_back({ u"Remove current system locks", onOff(m_lockMode == LockMode::Remove), Action::LayoutPick, 2, Control::Radio });
            break;
        }
        rows.push_back({ u"Selection as one system", u"Apply", Action::RunLayoutCommand, int(LayoutCommand::MakeSystem), Control::Pick,
                         score.canRunLayoutCommand(LayoutCommand::MakeSystem) });
        rows.push_back({ u"Lock / unlock selected systems", u"Toggle", Action::RunLayoutCommand, int(LayoutCommand::LockSelectedSystems),
                         Control::Pick, score.canRunLayoutCommand(LayoutCommand::LockSelectedSystems) });
        rows.push_back({ u"Lock / unlock all systems", u"Toggle", Action::RunLayoutCommand, int(LayoutCommand::LockAllSystems) });
        rows.push_back({ u"Move selection to previous system", u"Move", Action::RunLayoutCommand, int(LayoutCommand::PreviousSystem),
                         Control::Pick, score.canRunLayoutCommand(LayoutCommand::PreviousSystem) });
        rows.push_back({ u"Move selection to next system", u"Move", Action::RunLayoutCommand, int(LayoutCommand::NextSystem),
                         Control::Pick, score.canRunLayoutCommand(LayoutCommand::NextSystem) });
        break;
    case LayoutDialogKind::Harmony: {
        constexpr const char16_t* voicings[] { u"Auto", u"Root only", u"Close", u"Drop two", u"Six note", u"Four note", u"Three note" };
        constexpr const char16_t* durations[] { u"Until next chord", u"Until measure end", u"Attached duration" };
        toggleRow(rows, u"Use chord symbol settings", m_useChordSettings, Action::LayoutPick, 0);
        if (!m_useChordSettings) {
            rows.push_back({ u"Interpretation", m_harmonyLiteral ? u"Literal" : u"Jazz", Action::LayoutPick, 1 });
            rows.push_back({ u"Voicing", voicings[m_harmonyVoicing], Action::LayoutAdjust, 1, Control::Step });
            rows.push_back({ u"Duration", durations[m_harmonyDuration], Action::LayoutAdjust, 2, Control::Step });
        }
        break;
    }
    case LayoutDialogKind::FretLegend:
        for (size_t index = 0; index < m_legendOrder.size(); ++index) {
            const auto position = String::number(index + 1);
            rows.push_back({ m_legendOrder[index], position, Action::LayoutAdjust, static_cast<int>(index + 1), Control::Step });
        }
        break;
    case LayoutDialogKind::Transpose:
        rows.push_back({ u"Transpose", m_transpose.byKey ? u"To key" : u"By interval", Action::LayoutPick, 0 });
        rows.push_back({ u"Direction", directions[m_transpose.direction], Action::LayoutPick, 1 });
        rows.push_back({ m_transpose.byKey ? u"Target key" : u"Interval",
                         m_transpose.byKey ? keys[m_transpose.fifths + 7] : intervals[m_transpose.interval],
                         Action::LayoutAdjust, 1, Control::Step });
        toggleRow(rows, u"Transpose key signatures", m_transpose.keys, Action::LayoutPick, 2);
        toggleRow(rows, u"Transpose chord symbols", m_transpose.chords, Action::LayoutPick, 3);
        toggleRow(rows, u"Allow double sharps / flats", m_transpose.doubleAccidentals, Action::LayoutPick, 4);
        toggleRow(rows, u"Transpose entire score", m_transpose.wholeScore, Action::LayoutPick, 5);
        break;
    case LayoutDialogKind::Staff:
        if (m_tab == 0) {
            groupRow(rows, u"Staff properties");
            rows.push_back({ u"Staff type name", m_staff.typeName.empty() ? String(u"Edit…") : m_staff.typeName, Action::LayoutText, StaffName });
            rows.push_back({ u"Staff lines", String::number(m_staff.lines), Action::LayoutAdjust, StaffLines + 1, Control::Step });
            rows.push_back({ u"Line spacing (sp)", number(m_staff.lineDistance), Action::LayoutAdjust, StaffLineSpacing + 1, Control::Step });
            rows.push_back({ u"Extra distance (sp)", number(m_staff.extraDistance), Action::LayoutAdjust, StaffDistance + 1, Control::Step });
            rows.push_back({ u"Scale (%)", number(m_staff.scale), Action::LayoutAdjust, StaffScale + 1, Control::Step });
            for (const auto& field : staffToggles) {
                if (field.tab == 0 || field.field == StaffClef || field.field == StaffTime || field.field == StaffBarlines || field.field == StaffSystemBarline) {
                    toggleRow(rows, field.label, m_staff.*(field.member), Action::LayoutPick, field.field);
                }
            }
            rows.push_back({ u"Merge matching rests", settingOverrides[static_cast<size_t>(m_staff.mergeRests)], Action::LayoutPick, StaffMergeRests });
            rows.push_back({ u"Staff line color", m_staff.lineColor, Action::LayoutText, StaffColor });
            if (m_partIndex) {
                groupRow(rows, u"Part properties");
                rows.push_back({ u"Long instrument name:", m_longName, Action::LayoutText, StaffLongName });
                rows.push_back({ u"Short instrument name:", m_shortName, Action::LayoutText, StaffShortName });
            }
        } else if (m_tab == 1) {
            for (const auto& field : staffToggles) {
                if (field.tab == 1 && (!field.standardOnly || !m_staff.tablature)) toggleRow(rows, field.label, m_staff.*(field.member), Action::LayoutPick, field.field);
            }
            rows.push_back({ u"Barline start (half spaces)", String::number(m_staff.barlineFrom), Action::LayoutAdjust,
                             StaffBarlineFrom + 1, Control::Step });
            rows.push_back({ u"Barline end (half spaces)", String::number(m_staff.barlineTo), Action::LayoutAdjust,
                             StaffBarlineTo + 1, Control::Step });
            rows.push_back({ u"Merge matching rests", settingOverrides[static_cast<size_t>(m_staff.mergeRests)], Action::LayoutPick, StaffMergeRests });
            if (m_staff.noteHeadScheme) {
                rows.push_back({ u"Notehead system", TConv::translatedUserName(static_cast<mu::engraving::NoteHeadScheme>(*m_staff.noteHeadScheme)),
                                 Action::LayoutPick, StaffHeadScheme });
            }
        } else if (m_tab == 2) {
            rows.push_back({ uiText(u"Reset current preset"), uiText(u"Restore"), Action::LayoutPick, -1, Control::Pick,
                             m_staffPreset.has_value() || score.staffResetPreset().has_value() });
            for (const auto& [id, name] : score.staffPresetOptions()) {
                rows.push_back({ name, uiText(u"Select"), Action::LayoutPick, id });
            }
        } else if (m_staff.tablature) {
            const auto& tab = *m_staff.tablature;
            if (m_tab == 3) {
                rows.push_back({ u"Note values", tabDurationModes[static_cast<size_t>(tab.noteValues)], Action::LayoutPick, TabDurationMode });
                for (const auto& field : tabToggles) {
                    if (field.field != TabFretStyle && (!field.stemsOnly || tab.noteValues == TabNoteValues::Stems)) {
                        toggleRow(rows, field.label, tab.*(field.member), Action::LayoutPick, field.field);
                    }
                }
                if (tab.noteValues == TabNoteValues::Stems) {
                    rows.push_back({ u"Half notes", tabMinimStyles[static_cast<size_t>(tab.halfNoteStyle)], Action::LayoutPick, TabMinim });
                } else if (tab.noteValues == TabNoteValues::Symbols) {
                    rows.push_back({ u"Repeat duration symbols", tabRepeatModes[static_cast<size_t>(tab.repeatSymbols)], Action::LayoutPick,
                                     TabRepeat });
                }
            } else {
                const auto fonts = tablatureFontNames(false);
                toggleRow(rows, u"Use score text style for frets", tab.fretTextStyle, Action::LayoutPick, TabFretStyle);
                if (!tab.fretTextStyle && !fonts.empty()) {
                    rows.push_back({ u"Fret font", fonts[std::min(tab.fretPreset, fonts.size() - 1)], Action::LayoutPick, TabFretPreset });
                    rows.push_back({ u"Fret font size (pt)", number(tab.fretFontSize), Action::LayoutAdjust, TabFretSize + 1, Control::Step });
                    rows.push_back({ u"Fret vertical offset (sp)", number(tab.fretOffset), Action::LayoutAdjust, TabFretOffset + 1, Control::Step });
                }
                if (tab.noteValues == TabNoteValues::Symbols) {
                    rows.push_back({ u"Duration symbol font", tab.durationFont, Action::LayoutPick, TabDurationFont });
                    rows.push_back({ u"Duration font size (pt)", number(tab.durationFontSize), Action::LayoutAdjust, TabDurationSize + 1, Control::Step });
                    rows.push_back({ u"Duration vertical offset (sp)", number(tab.durationOffset), Action::LayoutAdjust, TabDurationOffset + 1,
                                     Control::Step });
                }
            }
        }
        break;
    case LayoutDialogKind::Harp: {
        constexpr const char16_t* pedalNames[] { u"D", u"C", u"B", u"E", u"F", u"G", u"A" };
        constexpr const char16_t* pedalValues[] { u"Flat", u"Natural", u"Sharp" };
        for (size_t i = 0; i < m_harp.size(); ++i) {
            rows.push_back({ pedalNames[i], pedalValues[std::clamp(m_harp[i], 0, 2)], Action::LayoutPick, static_cast<int>(i) });
        }
        break;
    }
    case LayoutDialogKind::Strings: {
        constexpr const char16_t* pitchNames[] { u"C", u"C♯", u"D", u"E♭", u"E", u"F", u"F♯", u"G", u"A♭", u"A", u"B♭", u"B" };
        rows.push_back({ u"Frets", String::number(m_strings.frets), Action::LayoutAdjust, 1, Control::Step });
        for (size_t i = 0; i < m_strings.pitches.size(); ++i) {
            const size_t string = m_strings.pitches.size() - 1 - i;
            const int pitch = std::clamp(m_strings.pitches[string], 0, 127);
            rows.push_back({ String(u"String %1").arg(i + 1), String(pitchNames[pitch % 12]) + String::number(pitch / 12 - 1),
                             Action::LayoutAdjust, static_cast<int>(string) + 2, Control::Step });
        }
        break;
    }
    case LayoutDialogKind::Drums: {
        if (!m_drumset) {
            break;
        }
        const auto& drum = m_drumset->drum(m_drumPitch);
        const auto choiceRow = [&](String name, int id, bool selected, SymId glyph = SymId::noSym) {
            rows.push_back({ std::move(name), selected ? u"Selected" : u"Select", Action::LayoutPick, id, Control::Pick, !selected, glyph });
        };
        switch (m_drumPage) {
        case DrumPage::Groups: {
            mu::engraving::DrumInstrument sample;
            sample.noteheads = drum.noteheads;
            sample.stemDirection = drum.stemDirection;
            for (const auto group : drumHeadGroups()) {
                sample.notehead = group;
                choiceRow(uiOriginal(TConv::userName(group)), static_cast<int>(group), drum.notehead == group,
                          drumHeadSymbol(sample, NoteHeadType::HEAD_QUARTER));
            }
            break;
        }
        case DrumPage::Heads:
            for (size_t i = 0; i < drum.noteheads.size(); ++i) {
                const auto duration = static_cast<NoteHeadType>(i);
                const auto symbol = drumHeadSymbol(drum, duration);
                rows.push_back({ TConv::translatedUserName(duration), u"Choose…", Action::LayoutPick, static_cast<int>(i), Control::Pick,
                                 true, symbol });
            }
            break;
        case DrumPage::Glyphs: {
            rows.push_back({ textLabel(DrumChoiceSearch), m_drumChoiceFilter.empty() ? String(u"Search…") : m_drumChoiceFilter,
                             Action::LayoutText, DrumChoiceSearch });
            const auto current = drumHeadSymbol(drum, m_drumHeadDuration);
            for (const auto symbol : drumHeadSymbols()) {
                const auto name = SymNames::translatedUserNameForSymId(symbol);
                const auto code = String::fromAscii(SymNames::nameForSymId(symbol).ascii());
                if (m_drumChoiceFilter.empty() || name.contains(m_drumChoiceFilter, CaseInsensitive)
                    || code.contains(m_drumChoiceFilter, CaseInsensitive)) {
                    choiceRow(name, static_cast<int>(symbol), symbol == current, symbol);
                }
            }
            if (rows.size() == 1) {
                rows.push_back({ u"No matching noteheads", {}, Action::BlockInput, 0, Control::Pick, false });
            }
            break;
        }
        case DrumPage::Variant:
            rows.push_back({ u"Playback MIDI note", drumPitchLabel(*m_drumset, m_variant.pitch), Action::LayoutPick, VariantPitch });
            rows.push_back({ u"Articulation", drumArticulationLabel(m_variant.articulationName), Action::LayoutPick, VariantArticulation });
            rows.push_back({ u"Tremolo", drumTremoloLabel(m_variant.tremolo), Action::LayoutPick, VariantTremolo });
            if (m_variantIndex) {
                rows.push_back({ u"Delete this variant", u"Delete", Action::LayoutPick, RemoveVariant });
            }
            break;
        case DrumPage::VariantPitch:
            rows.push_back({ textLabel(DrumChoiceSearch), m_drumChoiceFilter.empty() ? String(u"Search…") : m_drumChoiceFilter,
                             Action::LayoutText, DrumChoiceSearch });
            for (int pitch = 0; pitch < DRUM_INSTRUMENTS; ++pitch) {
                const auto name = drumPitchLabel(*m_drumset, pitch);
                if (m_drumChoiceFilter.empty() || name.contains(m_drumChoiceFilter, CaseInsensitive)) {
                    choiceRow(name, pitch, pitch == m_variant.pitch);
                }
            }
            if (rows.size() == 1) {
                rows.push_back({ u"No matching MIDI notes", {}, Action::BlockInput, 0, Control::Pick, false });
            }
            break;
        case DrumPage::Articulation:
            for (size_t index = 0; index < std::size(drumArticulations); ++index) {
                const auto& articulation = drumArticulations[index];
                choiceRow(articulation.label, static_cast<int>(index), m_variant.articulationName == drumArticulationKey(articulation.symbol),
                          articulation.symbol);
            }
            break;
        case DrumPage::Tremolo:
            for (int index = static_cast<int>(TremoloType::INVALID_TREMOLO); index <= static_cast<int>(TremoloType::C64); ++index) {
                const auto tremolo = static_cast<TremoloType>(index);
                choiceRow(drumTremoloLabel(tremolo), index, m_variant.tremolo == tremolo);
            }
            break;
        case DrumPage::Main:
            break;
        }
        if (m_drumPage != DrumPage::Main) {
            break;
        }
        if (m_tab == DrumSoundsTab) {
            rows.push_back({ u"Find sound or MIDI number", m_filter.empty() ? String(u"Search…") : m_filter, Action::LayoutText, DrumSearch });
            for (int pitch = 0; pitch < DRUM_INSTRUMENTS; ++pitch) {
                const bool mapped = m_drumset->isValid(pitch);
                if (mapped || m_showUnassignedDrums) {
                    const String name = mapped ? uiOriginal(u"musescore", u"engraving/drumset", m_drumset->name(pitch).toStdU16String())
                                               : uiText(u"Unassigned");
                    const auto caption = String(u"%1  ·  %2").arg(pitch).arg(name);
                    if (m_filter.empty() || caption.contains(m_filter, CaseInsensitive)) {
                        rows.push_back({ caption, u"Edit…", Action::LayoutPick, pitch });
                    }
                }
            }
        } else if (m_tab == DrumSoundTab) {
            const bool mapped = m_drumset->isValid(m_drumPitch);
            toggleRow(rows, u"Assigned to drumset", mapped, Action::LayoutPick, Assigned);
            if (mapped) {
                constexpr const char16_t* stems[] { u"Auto", u"Up", u"Down" };
                rows.push_back({ u"Notehead group", uiOriginal(TConv::userName(drum.notehead)), Action::LayoutPick, DrumHead, Control::Pick,
                                 true, drumHeadSymbol(drum, NoteHeadType::HEAD_QUARTER) });
                if (drum.notehead == NoteHeadGroup::HEAD_CUSTOM) {
                    rows.push_back({ u"Custom noteheads", u"Edit…", Action::LayoutPick, DrumCustomHeads });
                }
                rows.push_back({ u"Name", drum.name, Action::LayoutText, DrumName });
                rows.push_back({ u"Staff position (half steps)", String::number(drum.line), Action::LayoutAdjust, DrumLine + 1, Control::Step });
                rows.push_back({ u"Voice", String::number(drum.voice + 1), Action::LayoutAdjust, DrumVoice + 1, Control::Step });
                rows.push_back({ u"Stem direction", stems[std::clamp(static_cast<int>(drum.stemDirection), 0, 2)], Action::LayoutPick, DrumStem });
                rows.push_back({ u"Pad row", drum.panelRow < 0 ? String(u"Auto") : String::number(drum.panelRow + 1),
                                 Action::LayoutAdjust, DrumPadRow + 1, Control::Step });
                rows.push_back({ u"Pad column", drum.panelColumn < 0 ? String(u"Auto") : String::number(drum.panelColumn + 1),
                                 Action::LayoutAdjust, DrumPadColumn + 1, Control::Step });
                rows.push_back({ u"Keyboard shortcut", drum.shortcut.empty() ? String(u"Set…") : drum.shortcut, Action::LayoutText, DrumShortcut });
            }
        } else if (m_tab == DrumVariantsTab) {
            if (m_drumset->isValid(m_drumPitch)) {
                rows.push_back({ u"Playback variant", u"Add…", Action::LayoutPick, addVariant });
                for (size_t i = 0; i < drum.variants.size(); ++i) {
                    const auto& variant = drum.variants[i];
                    rows.push_back({ drumVariantTrigger(variant), String(u"MIDI %1  ·  Edit…").arg(variant.pitch),
                                     Action::LayoutPick, static_cast<int>(i) });
                }
            } else {
                rows.push_back({ u"Assign a sound to edit its variants", {}, Action::BlockInput, 0, Control::Pick, false });
            }
        } else {
            toggleRow(rows, u"Show unassigned MIDI notes", m_showUnassignedDrums, Action::LayoutPick, ShowUnassigned);
            rows.push_back({ u"Import drumset", u"Open .drm…", Action::DrumsetImport });
            rows.push_back({ u"Export drumset", u"Save .drm…", Action::DrumsetExport });
            rows.push_back({ u"Percussion panel columns", String::number(m_drumset->percussionPanelColumns()),
                             Action::LayoutAdjust, DrumColumns + 1, Control::Step });
        }
        break;
    }
    case LayoutDialogKind::Capo: {
        if (m_tab == 0) {
            constexpr const char16_t* transposeModes[] { u"Playback only", u"Standard notation", u"Tablature" };
            toggleRow(rows, u"Capo active", m_capo.active, Action::LayoutPick, 0);
            rows.push_back({ u"Fret", String::number(m_capo.fret), Action::LayoutAdjust, 1, Control::Step });
            rows.push_back({ u"Transpose for", transposeModes[std::clamp(m_capo.transposeMode, 0, 2)], Action::LayoutPick, 1 });
            rows.push_back({ u"Placement", m_capo.aboveStaff ? u"Above staff" : u"Below staff", Action::LayoutPick, 2 });
            toggleRow(rows, u"Automatic label", m_capo.automaticLabel, Action::LayoutPick, 3);
            if (!m_capo.automaticLabel) {
                rows.push_back({ u"Custom label", m_capo.label.empty() ? String(u"Edit…") : m_capo.label, Action::LayoutText, 0 });
            }
        } else {
            for (size_t i = 0; i < m_capo.stringCount; ++i) {
                const int string = static_cast<int>(i);
                const auto found = std::find(m_capo.ignoredStrings.begin(), m_capo.ignoredStrings.end(), string);
                toggleRow(rows, String(u"Apply capo to string %1").arg(i + 1), found == m_capo.ignoredStrings.end(), Action::LayoutPick, string);
            }
        }
        break;
    }
    case LayoutDialogKind::TextStyles:
        if (!m_textStyle || m_tab == 0) {
            rows.push_back({ u"Find text style", m_filter.empty() ? String(u"Search…") : m_filter,
                             Action::LayoutText, static_cast<int>(textStyleSearch) });
            const auto& styles = scoreTextStyles();
            for (size_t i = 0; i < styles.size(); ++i) {
                if (m_filter.empty() || uiMessage(styles[i].name).contains(m_filter, CaseInsensitive) || styles[i].name.contains(m_filter, CaseInsensitive)) {
                    rows.push_back({ styles[i].name, u"Edit…", Action::LayoutPick, static_cast<int>(i) });
                }
            }
        } else {
            const auto section = static_cast<TextStyleSection>(m_tab - 1);
            const bool combined = panel.width() >= 610. && panel.height() >= 320.;
            std::optional<TextStyleSection> previous;
            for (size_t i = 0; i < m_textStyle->fields.size(); ++i) {
                const auto& setting = m_textStyle->fields[i];
                const auto field = static_cast<TextStyleField>(i);
                const auto& spec = textStyleFieldSpec(field);
                if (!setting || (!combined && spec.section != section)) {
                    continue;
                }
                if (combined && previous != spec.section) {
                    groupRow(rows, textTabs[1 + size_t(spec.section)]);
                    previous = spec.section;
                }
                const int id = static_cast<int>(i);
                if (combined && field >= TextStyleField::Bold && field <= TextStyleField::Strike) {
                    if (field == TextStyleField::Bold) rows.push_back({ u"Style", {}, Action::LayoutPick, id, Control::TextFontStyle });
                    continue;
                }
                if (combined && (field == TextStyleField::HorizontalAlign || field == TextStyleField::VerticalAlign)) {
                    rows.push_back({ spec.label, {}, Action::LayoutPick, id, Control::TextAlign });
                    continue;
                }
                const auto& shape = m_textStyle->fields[size_t(TextStyleField::FrameShape)];
                const bool enabled = field <= TextStyleField::FrameShape || (shape && shape->number != 0.);
                switch (spec.control) {
                case TextStyleControl::Toggle: toggleRow(rows, spec.label, setting->number != 0., Action::LayoutPick, id); break;
                case TextStyleControl::Choice: rows.push_back({ spec.label, textStyleChoice(field, setting->number), Action::LayoutPick, id, Control::Pick, enabled }); break;
                case TextStyleControl::Text: rows.push_back({ spec.label, setting->text, Action::LayoutText, id, Control::Pick, enabled }); break;
                case TextStyleControl::Number:
                    rows.push_back({ spec.label, number(setting->number), Action::LayoutAdjust, id + 1, Control::Step, enabled });
                    break;
                }
            }
        }
        break;
    }

    painter.fillRect(screen, windowTheme::scrim(85));
    buttons.clear();
    buttons.push_back({ screen, Action::BlockInput });
    windowTheme::frame(painter, panel);
    const double left = panel.left() + 10., right = panel.right() - 10.;
    String heading = uiText(title(m_kind));
    if (m_kind == LayoutDialogKind::Measure) {
        heading = uiText(u"Properties for measure %1").arg(m_measure.number);
    } else if (m_itemChoice) {
        heading = itemPropertySpec(*m_itemChoice).label;
    } else if (m_kind == LayoutDialogKind::Elements) {
        const auto name = score.selectedItemName();
        if (!name.empty()) {
            heading += u"  ·  " + name;
        }
    } else if (m_kind == LayoutDialogKind::Staff) {
        heading += u"  ·  " + String::number(m_staff.number);
    } else if (m_kind == LayoutDialogKind::Drums) {
        switch (m_drumPage) {
        case DrumPage::Groups: heading = u"Notehead group"; break;
        case DrumPage::Heads: heading = u"Custom noteheads"; break;
        case DrumPage::Glyphs: heading = uiText(u"%1 notehead").arg(uiMessage(TConv::translatedUserName(m_drumHeadDuration))); break;
        case DrumPage::Variant: heading = u"Playback variant"; break;
        case DrumPage::VariantPitch: heading = u"Playback MIDI note"; break;
        case DrumPage::Articulation: heading = u"Articulation"; break;
        case DrumPage::Tremolo: heading = u"Tremolo"; break;
        case DrumPage::Main: break;
        }
        if (m_tab == DrumSoundTab || m_tab == DrumVariantsTab) {
            heading += u"  ·  MIDI " + String::number(m_drumPitch);
        }
    } else if (m_kind == LayoutDialogKind::TextStyles && m_textStyle && m_tab != 0) {
        const auto& styles = scoreTextStyles();
        const auto it = std::find_if(styles.begin(), styles.end(), [&](const auto& style) { return style.id == m_textStyle->id; });
        if (it != styles.end()) {
            heading += u"  ·  " + uiMessage(it->name);
        }
    }
    const bool isStyle = m_kind == LayoutDialogKind::Style;
    const auto styleDefaults = isStyle ? std::optional(score.layoutStyle(true)) : std::nullopt;
    const bool isText = m_kind == LayoutDialogKind::TextStyles;
    const bool isPage = m_kind == LayoutDialogKind::Page;
    const bool isMeasure = m_kind == LayoutDialogKind::Measure;
    const bool isStaff = m_kind == LayoutDialogKind::Staff;
    const bool systems = m_kind == LayoutDialogKind::Systems;
    if (isStyle || isText || isPage || isMeasure || isStaff || systems) {
        const auto ink = windowTheme::title;
        const auto border = windowTheme::stroke;
        const Color muted(windowTheme::muted);
        const Color selected(windowTheme::active);
        const Color listBackground(windowTheme::secondary);
        const double width = right - left;
        const double footer = panel.bottom() - 44.;
        double top = panel.top() + 41.;
        double x = left;
        const auto box = [&](const RectF& r, Color fill) {
            windowTheme::field(painter, r, border, fill);
        };
        const auto button = [&](RectF r, const char16_t* caption, Action action, int id = 0, bool primary = false, bool enabled = true) {
            r=uiFitRow(painter,r,std::min(24.,r.width())); if(!r.isValid())return;
            windowTheme::fill(painter, r, primary && enabled ? selected : windowTheme::secondary);
            textButton(painter, buttons, r, caption, action, id, primary, enabled);
        };
        // A parameter caption is one semantic UI row. The previous
        // character-count heuristic broke translated labels despite room.
        const auto caption = [&](RectF r, const String& text, Color color) {
            label(painter,r,text,13,color);
        };
        const auto check = [&](RectF r, bool checked, bool radio, bool enabled, int id) {
            const RectF mark(r.left()+5.,r.center().y()-10.,20.,20.);
            if (radio) {
                drawFormRadio(painter,mark,checked,enabled,{},radioMotionKey(Action::LayoutPick,id,uint32_t(m_kind)));
            } else {
                drawCheckbox(painter,RectF(mark.center().x()-10.,mark.center().y()-10.,20.,20.),checked,false,enabled,{windowTheme::check,windowTheme::onCheck},controlMotionKey(Action::LayoutPick,id,104));
            }
        };
        label(painter, RectF(left + 5., panel.top() + 4., width - 10., 30.), heading, 16, ink);
        painter.fillRect(RectF(panel.left(), top - 6., panel.width(), 1.), border);
        if (pageSpread) {
            // The desktop page form places the fields around each printable area.
            const double half = (width - 10.) * .5;
            const double mid = left + half + 10.;
            const double unit = (footer - top - 6.) / 10.;
            const auto group = [&](double x0, double line, double bottom, const char16_t* name) {
                const double y = top + line * unit;
                label(painter, { x0 + 2., y, half, unit * .7 }, name, 12, ink);
                box({ x0, y + .7 * unit, half, (bottom - line - .7) * unit }, windowTheme::background);
            };
            const auto spinBox = [&](double x0, double y, double w, int id, bool enabled = true) {
                const RectF r(x0, y, w, unit * .78);
                String value = textValue(id);
                if (id != 10) { value += m_inches ? uiText(u" in") : uiText(u" (mm)"); }
                drawFormStepper(painter,buttons,r,value,Action::LayoutAdjust,-(id+1),id+1,enabled,true,true,
                                FormEditBinding{Action::LayoutText,id,textLabel(id)});
            };
            const auto option = [&](double x0, double line, const char16_t* name, bool active, int id, int choice=0) {
                const auto r=uiFitRow(painter,RectF(x0,top+line*unit,half*.49,unit*.78),40.);
                if(!r.isValid())return;
                check(r, active, id != 2, true, id*2+choice);
                label(painter, r.adjusted(29., 0., -1., 0.), name, 12, ink);
                if (!active || id == 2) { buttons.push_back({ r, Action::LayoutPick, id, uiText(name) }); }
            };
            group(left, 0., 5.4, u"Page size");
            const auto format=uiFitRow(painter,RectF(left+10.,top+unit,half-20.,unit*.9),72.);
            const size_t index = paperIndex(m_page);
            const auto formatName=uiText(index < std::size(papers) ? papers[index].name : u"Custom");
            if(format.isValid()){drawFormField(painter,format,formatName,true,FormAffordance::Choice,m_popup==0);
            formHit(buttons,format,Action::LayoutPick,0,formatName);}
            group(left, 5.5, 7.6, u"Scaling");
            for (int id = 0; id < 3; ++id) {
                const double y = top + (id == 2 ? 6.5 : 2.1 + id) * unit;
                label(painter, { left + 10., y, half * .5 - 12., unit * .78 }, pageFields[id].label, 12, ink);
                spinBox(left + half * .5, y, half * .5 - 10., id);
            }
            option(left + 4., 3.84, u"Portrait", m_page.width <= m_page.height, 1);
            option(left + half * .5, 3.84, u"Landscape", m_page.width > m_page.height, 1,1);
            option(left + 4., 4.55, u"Two sided", m_page.twoSided, 2);
            group(left, 7.7, 10., u"Unit");
            option(left + 4., 8.68, u"Inch (in)", m_inches, 3);
            option(left + half * .5, 8.68, u"Millimeter (mm)", !m_inches, 3,1);
            for (int even = 0; even <= 1; ++even) {
                const double line = 4.3 * even;
                group(mid, line, line + 4.15, even ? u"Even page margins" : u"Odd page margins");
                const bool enabled = !even || m_page.twoSided;
                spinBox(mid + half * .22, top + (line + 1.) * unit, half * .56, even ? 8 : 5, enabled);
                spinBox(mid + 9., top + (line + 2.) * unit, half * .39, even ? 7 : 3, enabled);
                spinBox(right - 9. - half * .39, top + (line + 2.) * unit, half * .39, even ? 11 : 4, enabled);
                spinBox(mid + half * .22, top + (line + 3.) * unit, half * .56, even ? 9 : 6, enabled);
            }
            label(painter, { mid, top + 8.9 * unit, half * .55, unit * .78 }, u"First page number:", 12, ink);
            spinBox(mid + half * .55, top + 8.9 * unit, half * .45, 10);
        }
        const bool sidebar = (isStyle || isText) && panel.width() >= 610. && panel.height() >= 320.;
        if (isText && sidebar && m_textStyle && m_tab != 0) {
            const double side = std::min(260., width * .32);
            windowTheme::fill(painter,{ left, top, side, footer - top - 6. },windowTheme::secondary);
            const auto find=uiFitRow(painter,RectF(left+2.,top+1.,side-4.,30.),48.);
            if(find.isValid()){drawFormSearch(painter,find,m_filter.empty()?uiText(u"Find text style"):m_filter,m_filter.empty());
            formHit(buttons,find,Action::LayoutText,int(textStyleSearch),uiText(u"Find text style"));}
            painter.fillRect({ left, top + 32., side, 1. }, border);
            const auto& styles = scoreTextStyles();
            std::vector<int> filtered;
            for (size_t i = 0; i < styles.size(); ++i) {
                if (m_filter.empty() || uiMessage(styles[i].name).contains(m_filter, CaseInsensitive) || styles[i].name.contains(m_filter, CaseInsensitive)) {
                    filtered.push_back(int(i));
                }
            }
            const RectF view(left + 1., top + 34., side - 2., footer - top - 41.);
            const double listRow = panel.width() >= 900. ? 22. : 26.;
            m_sidebar.layout(view,filtered.size()*listRow+(uiFitRow(painter,view,24.)!=view?view.height()*.5:0.));
            const double reserve = listScrollReserve(view, m_sidebar.content);
            const auto first = int(m_sidebar.offset / listRow);
            painter.save();
            painter.setClipRect(view);
            std::vector<RectF> cells;
            int current=-1;
            for(size_t i=0;i<filtered.size();++i) {
                cells.push_back(uiFitRow(painter,RectF(view.left(),view.top()+listRow*i-m_sidebar.offset,view.width()-reserve,listRow),40.));
                if(styles[filtered[i]].id==m_textStyle->id)current=int(i);
            }
            drawSelectionGroup(painter,cells,current,controlMotionKey(Action::LayoutPick,int(m_kind),106),false,true,
                               SelectionGroupStyle::SettingsRail,m_textStyle->id);
            for (int i = first; i < int(filtered.size()); ++i) {
                const auto area=cells[i];
                if(!area.isValid())continue;
                if (area.top() >= view.bottom()) break;
                const int index = filtered[i];
                const auto& item = styles[index];
                groupedTextButton(painter, buttons, area, uiMessage(item.name), Action::LayoutPick, -index - 1,
                           item.id == m_textStyle->id, true, true, view);
            }
            painter.restore();
            drawListScrollBar(painter, view, m_sidebar.content, m_sidebar.offset, &buttons);
            x += side + 12.;
            label(painter, { x + 3., top, right - x - 6., 28. }, u"Edit text style", 13, ink);
            top += 29.;
        } else if (isStyle && !sidebar) {
            button({ left, top, 34., 29. }, u"‹", Action::LayoutTab, m_tab - 1, false, m_tab > 0);
            button({ right - 34., top, 34., 29. }, u"›", Action::LayoutTab, m_tab + 1, false, m_tab + 1 < int(tabs.size()));
            label(painter, { left + 38., top, width - 76., 29. }, tabs[m_tab], 14, ink, AlignCenter);
            top += 34.;
        } else if (sidebar && !tabs.empty()) {
            const double side = std::min(260., width * .29);
            const double h = isStyle ? (panel.width() >= 900. ? 24. : 29.) : 28.;
            const double available = footer - top - 8.;
            windowTheme::fill(painter,{ left, top, side, available + 2. },windowTheme::secondary);
            const RectF view(left + 1., top + 1., side - 2., available);
            m_sidebar.layout(view,tabs.size()*h+(uiFitRow(painter,view,24.)!=view?view.height()*.5:0.));
            const double reserve = listScrollReserve(view, m_sidebar.content);
            const int first = int(m_sidebar.offset / h);
            painter.save();
            painter.setClipRect(view);
            std::vector<RectF> cells;
            for(size_t i=0;i<tabs.size();++i)
                cells.push_back(uiFitRow(painter,RectF(view.left(),view.top()+h*i-m_sidebar.offset,view.width()-reserve,h),40.));
            drawSelectionGroup(painter,cells,m_tab,controlMotionKey(Action::LayoutTab,int(m_kind),107),false,true,SelectionGroupStyle::SettingsRail);
            for (int i = first; i < int(tabs.size()); ++i) {
                const auto area=cells[i];
                if(!area.isValid())continue;
                if (area.top() >= view.bottom()) break;
                const auto hit = area.intersected(view);
                if (!hit.isValid()) continue;
                const auto name = uiText(tabs[i]);
                caption(area.adjusted(8., 0., -4., 0.), name, ink);
                buttons.push_back({ hit, Action::LayoutTab, i, name, i == m_tab });
            }
            painter.restore();
            drawListScrollBar(painter, view, m_sidebar.content, m_sidebar.offset, &buttons);
            x += side + 14.;
            label(painter, { x + 4., top, right - x - 8., 29. }, tabs[m_tab], 13, ink);
            top += 32.;
        } else if (!tabs.empty()) {
            const double w = width / tabs.size();
            std::vector<RectF> tabCells;for(size_t i=0;i<tabs.size();++i)tabCells.push_back(uiFitRow(painter,RectF(left+i*w,top,w-1.,29.),24.));
            drawSegmentedGroup(painter,tabCells,m_tab,controlMotionKey(Action::LayoutTab,int(m_kind),88));
            for (size_t i = 0; i < tabs.size(); ++i) {
                const auto r=tabCells[i];
                if(!r.isValid())continue;
                groupedTextButton(painter, buttons, r, uiText(tabs[i]), Action::LayoutTab, int(i),int(i)==m_tab);
            }
            top += 34.;
        }
        if (measureTable) {
            // Each cell targets its staff directly, independent of the current row.
            const int count = int(m_measure.staves.size());
            const int visible = int(std::count_if(m_measure.staves.begin(), m_measure.staves.end(), [](auto& st) { return st.visible; }));
            const int shown = std::min(count, std::clamp(int((footer - top - 226.) / 27.), 2, 6));
            label(painter, { left + 2., top, width - 4., 19. }, u"Staves", 12, ink);
            top += 19.;
            const double cell = (width - (count > shown ? scrollRailInset : 0.) - 12.) / 5.;
            const char16_t* headers[] { u"Staff", u"Visible", u"Stemless", u"Hide staff if empty" };
            painter.fillRect({ left, top, width - (count > shown ? scrollRailInset : 0.), 27. }, windowTheme::secondary);
            for (int j = 0; j < 4; ++j) {
                label(painter, { left + cell * j, top, cell * (j == 3 ? 2 : 1), 27. }, headers[j], 12, ink, AlignCenter);
            }
            top += 27.;
            const RectF view(left, top, width, shown * 27.);
            m_sidebar.layout(view, count * 27.);
            const int first = int(m_sidebar.offset / 27.);
            painter.save();
            painter.setClipRect(view);
            for (int i = first; i < count; ++i) {
                const double y = view.top() + i * 27. - m_sidebar.offset;
                if (y >= view.bottom()) break;
                const auto& st = m_measure.staves[i];
                painter.fillRect({ left, y, listScrollContent(view, m_sidebar.content).width(), 26. }, listBackground);
                label(painter, { left, y, cell, 26. }, String::number(i + 1), 12, ink, AlignCenter);
                for (int j = 0; j < 3; ++j) {
                    const auto r=uiFitRow(painter,RectF(left+cell*(j+1),y,cell*(j==2?2:1),26.),24.);
                    if(!r.isValid())continue;
                    const bool enabled = j != 0 || !st.visible || visible > 1;
                    if (j == 2) {
                        label(painter, r, settingOverrides[size_t(st.hideWhenEmpty)], 12, ink, AlignCenter);
                    } else {
                        check(r.translated(cell * .5 - 15., 0.), j ? st.stemless : st.visible, false, enabled,100+i*3+j);
                    }
                    const auto hit = r.intersected(view);
                    if (enabled && hit.isValid()) buttons.push_back({ hit, Action::LayoutPick, 100 + i * 3 + j });
                }
            }
            painter.restore();
            drawListScrollBar(painter, view, m_sidebar.content, m_sidebar.offset, &buttons);
            top = view.bottom() + 8.;
            rows.erase(rows.begin()); // Navigation lives in the footer.
        }
        const bool twin = measureTable;
        const int split = 2;
        if (twin) {
            label(painter, { x + 4., top, (right - x) * .5 - 8., 19. }, u"Measure duration", 12, ink);
            label(painter, { x + (right - x) * .5 + 8., top, (right - x) * .5 - 8., 19. }, u"Other", 12, ink);
            top += 20.;
        }
        const bool continuous = !pageSpread;
        const bool staffGrid = isStaff && m_tab == 0 && panel.width() >= 700.;
        // Grid/column layout may adapt, but every ordinary form row uses the
        // same full-height numeric, text and selection controls.
        const double step = twin ? 30. : 34.;
        const RectF contentView(x, top, right - x, std::max(0., footer - top - 3.));
        size_t rowCount = twin ? std::max<size_t>(split, rows.size() > size_t(split) ? rows.size() - split : 0) : rows.size();
        std::vector<std::pair<int, int>> staffCells;
        if (staffGrid) {
            staffCells.resize(rows.size());
            int line = 0;
            for (size_t i = 0; i < rows.size();) {
                if (rows[i].control == Control::Heading) {
                    staffCells[i++] = { line++, -1 };
                }
                const size_t begin = i;
                while (i < rows.size() && rows[i].control != Control::Heading) ++i;
                const size_t half = (i - begin + 1) / 2;
                for (size_t j = begin; j < i; ++j) staffCells[j] = { line + int((j - begin) % half), int(j - begin >= half) };
                line += int(half);
            }
            rowCount = size_t(line);
        }
        if (continuous) m_content.layout(contentView, rowCount * step + (uiFitRow(painter,contentView,24.)!=contentView?contentView.height()*.5:0.));
        const double reserve = continuous ? listScrollReserve(contentView, m_content.content) : 0.;
        const double col = (twin || staffGrid) ? (right - x - 12. - reserve) * .5 : right - x - reserve;
        const int capacity = continuous ? int(rows.size()) : twin ? int(rows.size()) : std::max(1, int((footer - top - 3.) / step));
        const int last = continuous ? 0 : std::max(0, (int(rows.size()) - 1) / std::max(1, capacity));
        m_firstPage = std::clamp(m_firstPage, 0, last);
        const int firstRow = continuous ? ((twin || staffGrid) ? 0 : int(m_content.offset / step)) : m_firstPage * capacity;
        const size_t rowButtonStart = buttons.size();
        if (continuous) {
            painter.save();
            painter.setClipRect(contentView);
        }
        for (int n = continuous ? firstRow : 0; n < capacity && (continuous ? n : n + firstRow) < int(rows.size()); ++n) {
            const int index = continuous ? n : n + firstRow;
            const auto& row = rows[index];
            const bool second = staffGrid ? staffCells[index].second == 1 : twin && n >= split;
            const bool full = staffGrid && staffCells[index].second == -1;
            const int resetId = row.control == Control::Heading || row.control == Control::Step ? row.id - 1 : row.id;
            const bool hasReset = isStyle && col > resetArrowWidth && resetId >= 0 && size_t(resetId) < m_style.size()
                                  && (row.control != Control::Heading || row.action == Action::LayoutReset);
            const double resetSpace = hasReset ? resetArrowWidth : 0.;
            const int line = staffGrid ? staffCells[index].first : twin && second ? n - split : n;
            const double y = top + step * line - (continuous ? m_content.offset : 0.);
            if (continuous && y >= contentView.bottom()) {
                if (twin || staffGrid) continue;
                break;
            }
            if (continuous && y + step <= contentView.top()) continue;
            const RectF original(x + (second ? col + 12. : 0.), y, full ? right - x - reserve : col, step - 2.);
            const double minimum=std::min(original.width(), row.control==Control::Heading?48.:row.control==Control::StylePoint?200.:row.control==Control::TextFontStyle||row.control==Control::TextAlign?155.:row.control==Control::StyleChoices?160.:inlineInterval&&row.id==0?300.:96.);
            const auto fitted=uiFitRow(painter,original,minimum);
            if(!fitted.isValid())continue;
            const RectF r=fitted.adjusted(0.,0.,-resetSpace,0.);
            if (hasReset) {
                // Compare the live draft with the score-version defaults, not
                // the snapshot from dialog opening. A combined tab row resets
                // both independent fields; an XY row compares both coordinates.
                const bool modified = m_style[resetId] != (*styleDefaults)[resetId]
                    || (row.control == Control::StyleTabPair && m_style[resetId + 1] != (*styleDefaults)[resetId + 1]);
                drawResetArrow(painter, buttons, { r.right(), r.top(), resetSpace, r.height() },
                               Action::LayoutReset, resetId + 1, row.enabled && modified,
                               continuous ? contentView : RectF());
            }
            if (row.control == Control::Heading) {
                label(painter, r.adjusted(4., 0., -4., 0.), uiMessage(row.label), 12, ink);
                painter.fillRect({ r.left(), r.bottom() - 1., r.width(), 1. }, border);
                continue;
            }
            if (row.control == Control::StyleTabPair) {
                const double itemWidth = std::min(110., r.width() * .25);
                caption(r.adjusted(5., 0., -2. * itemWidth, 0.), uiMessage(row.label), ink);
                for (int side = 0; side < 2; ++side) {
                    const int field = row.id + side;
                    const RectF option(r.right() - (2 - side) * itemWidth, r.top(), itemWidth, r.height());
                    check(option, m_style[field].number != 0., false, true,field);
                    caption(option.adjusted(28., 0., -2., 0.), uiText(side ? u"Common" : u"Simple"), ink);
                    buttons.push_back({ option, Action::LayoutPick, field, uiText(styleFieldSpec(StyleField(field)).label), m_style[field].number != 0. });
                }
                continue;
            }
            if (row.control == Control::StylePoint) {
                const double itemWidth = std::min(150., r.width() * .38);
                caption(r.adjusted(5., 0., -2. * (itemWidth + 2.), 0.), uiMessage(row.label), row.enabled ? ink : muted);
                for (int axis = 0; axis < 2; ++axis) {
                    const int field = row.id + (axis ? styleYBase : 0);
                    const RectF input(r.right() - (2 - axis) * (itemWidth + 2.), r.top() + 1., itemWidth, r.height() - 2.);
                    drawFormStepper(painter,buttons,input,String(axis?u"Y ":u"X ")+textValue(field),
                                    Action::LayoutAdjust,-(field+1),field+1,row.enabled,true,true,
                                    FormEditBinding{Action::LayoutText,field,textLabel(field)});
                }
                continue;
            }
            if (row.control == Control::TextFontStyle || row.control == Control::TextAlign) {
                using Icon = ui::IconCode::Code;
                const bool fontStyle = row.control == Control::TextFontStyle;
                const bool horizontal = row.id == int(TextStyleField::HorizontalAlign);
                const std::array<Icon, 4> icons = fontStyle
                    ? std::array { Icon::TEXT_BOLD, Icon::TEXT_ITALIC, Icon::TEXT_UNDERLINE, Icon::TEXT_STRIKE }
                    : horizontal ? std::array { Icon::TEXT_ALIGN_LEFT, Icon::TEXT_ALIGN_RIGHT, Icon::TEXT_ALIGN_CENTER, Icon::TEXT_ALIGN_JUSTIFY }
                                 : std::array { Icon::TEXT_ALIGN_TOP, Icon::TEXT_ALIGN_MIDDLE, Icon::TEXT_ALIGN_BOTTOM, Icon::TEXT_ALIGN_BASELINE };
                caption(r.adjusted(5., 0., -140., 0.), uiMessage(row.label), ink);
                const double itemWidth = 30.;
                std::array<RectF,4> group;
                for(int i=0;i<4;++i)group[i]={r.right()-(4-i)*itemWidth,r.top(),itemWidth-2.,r.height()};
                if(!fontStyle){const auto& v=m_textStyle->fields[size_t(row.id)];drawSegmentedGroup(painter,group,v?int(v->number):-1,controlMotionKey(Action::LayoutPick,row.id,89),true,v.has_value());}
                for (int i = 0; i < 4; ++i) {
                    const int field = fontStyle ? row.id + i : row.id;
                    const auto& value = m_textStyle->fields[size_t(field)];
                    const bool active = value && (fontStyle ? value->number != 0. : int(value->number) == i);
                    const RectF option(r.right() - (4 - i) * itemWidth, r.top(), itemWidth - 2., r.height());
                    const auto progress=fontStyle?drawToggleSurface(painter,windowTheme::segmentedSurfaceBounds(option),Action::LayoutPick,field,active,value.has_value(),windowTheme::selected,windowTheme::raised,90)
                        :buttonMotionValue(controlMotionKey(Action::LayoutPick,textAlignChoiceBase+field*4+i,91),active,value.has_value());
                    drawToggleIcon(painter,option,icons[i],value.has_value(),progress);
                    if (value) {
                        const auto name = fontStyle ? uiText(textStyleFieldSpec(TextStyleField(field)).label)
                                                   : uiText(horizontal ? horizontalTextAlignment[i] : verticalTextAlignment[i]);
                        buttons.push_back({ option, Action::LayoutPick,
                                            fontStyle ? field : textAlignChoiceBase + field * 4 + i, name, active });
                    }
                }
                continue;
            }
            if (row.control == Control::StyleChoices) {
                const auto key = static_cast<StyleField>(row.id);
                const bool swing = key == StyleField::Studio_swingUnit;
                const auto& choices = swing ? swingChoices : instrumentNameChoices;
                const int choice = swing ? swingChoice(m_style[row.id]) : int(m_style[row.id].number);
                const double labelWidth = std::min(175., r.width() * .40);
                caption(r.adjusted(4., 0., labelWidth - r.width(), 0.), uiMessage(row.label), ink);
                const double choiceWidth = (r.width() - labelWidth) / 3.;
                std::array<RectF,3> cells;
                for(int i=0;i<3;++i)cells[i]={r.left()+labelWidth+i*choiceWidth,r.top(),choiceWidth,r.height()};
                for (int i = 0; i < 3; ++i) {
                    const RectF option=cells[i];
                    check(option, choice == i, true, true,-styleChoiceBase-row.id*3-i);
                    caption(option.adjusted(28., 0., -2., 0.), uiText(choices[i]), ink);
                    buttons.push_back({ option, Action::LayoutPick, -styleChoiceBase - row.id * 3 - i, uiText(choices[i]), choice == i });
                }
                continue;
            }
            const auto color = row.enabled ? ink : muted;
            const auto name = uiMessage(row.label);
            if (row.control == Control::Toggle || row.control == Control::Radio) {
                check(r, row.value == u"On", row.control == Control::Radio, row.enabled,row.id);
                caption(r.adjusted(32., 0., -3., 0.), name, color);
                if (row.enabled) { buttons.push_back({ r, row.action, row.id, name, row.value == u"On" }); }
                if (inlineInterval && row.id == 0) {
                    const RectF entry(r.left() + 198., r.top() + 1., 78., 26.);
                    drawFormStepper(painter,buttons,entry,row.value==u"On"?textValue(0):String(u"–"),
                                    Action::LayoutAdjust,-1,1,m_lockMode==LockMode::Interval,true,true,
                                    FormEditBinding{Action::LayoutText,0,name});
                    label(painter, r.adjusted(282., 0., -1., 0.), u"measure(s) per system", 12, ink);
                }
                continue;
            }
            if (isText && m_tab == 0 && row.action == Action::LayoutPick) {
                windowTheme::fill(painter, r, windowTheme::fieldColor);
                textButton(painter, buttons, r, name, row.action, row.id, m_textStyle && m_textStyle->id == scoreTextStyles()[row.id].id, true, true);
                continue;
            }
            const bool spin = row.control == Control::Step;
            const RectF control=formRowField(r,spin);
            caption(r.adjusted(5.,0.,control.left()-r.right()-4.,0.),name,color);
            if (spin) {
                const int field=row.id-1;
                const bool adjacent=isMeasure&&field==AdjacentMeasure;
                const auto edit=textLabel(field).empty()?std::optional<FormEditBinding>{}
                    :std::optional<FormEditBinding>{FormEditBinding{Action::LayoutText,field,name}};
                drawFormStepper(painter,buttons,control,row.value,row.action,-row.id,row.id,row.enabled,
                                !adjacent||m_measure.hasPrevious,!adjacent||m_measure.hasNext,edit,adjacent);
            } else {
                const bool literal=row.action==Action::LayoutText&&!textValue(row.id).empty();
                const String value=literal?row.value:uiMessage(row.value);
                const bool swatch=literal&&value.startsWith(u"#")&&(value.size()==7||value.size()==9);
                drawFormField(painter,control,swatch?String():value,row.enabled,
                              row.action==Action::LayoutText?FormAffordance::Edit:FormAffordance::Choice);
                if(swatch)windowTheme::fill(painter,formFieldRects(control,true).text.adjusted(1.,2.,-1.,-2.),
                                             Color::fromString(value),windowTheme::Shape::Compact);
                // The entire labeled row remains the original activation target.
                formHit(buttons,r,row.action,row.id,name,row.enabled);
            }
        }
        if (continuous) {
            painter.restore();
            // Vertically clipped rows must not intercept taps on the header or footer.
            for (size_t i = rowButtonStart; i < buttons.size(); ++i) {
                buttons[i].bounds = buttons[i].bounds.intersected(contentView);
            }
            buttons.erase(std::remove_if(buttons.begin() + rowButtonStart, buttons.end(),
                                         [](const EditorButton& button) { return !button.bounds.isValid(); }), buttons.end());
            drawListScrollBar(painter, contentView, m_content.content, m_content.offset, &buttons);
        }
        painter.fillRect(RectF(panel.left(), footer, panel.width(), 1.), border);
        double start = left;
        const auto footerStart = buttons.size();
        if (last > 0) {
            button({ start, footer + 6., 29., 30. }, u"‹", Action::LayoutMore, -1, false, m_firstPage > 0);
            label(painter, { start + 29., footer + 6., 48., 30. }, String(u"%1/%2").arg(m_firstPage + 1, last + 1), 11, ink, AlignCenter);
            button({ start + 77., footer + 6., 29., 30. }, u"›", Action::LayoutMore, 1, false, m_firstPage < last);
            start += 112.;
        }
        if (measureTable) {
            // These actions navigate to a different measure, not a page of this dialog.
            const double navWidth = std::min(140., (width - 162.) * .5);
            button({ start, footer + 6., navWidth - 4., 30. }, u"Previous measure", Action::LayoutAdjust,
                   -(AdjacentMeasure + 1), false, m_measure.hasPrevious);
            button({ start + navWidth, footer + 6., navWidth - 4., 30. }, u"Next measure", Action::LayoutAdjust,
                   AdjacentMeasure + 1, false, m_measure.hasNext);
            start += navWidth * 2. + 4.;
        }
        const bool canApply = !isText || (m_textStyle && m_tab != 0);
        if (pageSpread) {
            button({ left, footer + 6., width - 367., 30. },
                   width > 715. ? u"Reset all page settings to default" : u"Reset", Action::LayoutReset);
            button({ right - 362., footer + 6., 206., 30. }, u"Apply to all parts", Action::LayoutPick, -1, m_includeParts);
            start = right;
        } else if (isPage || isStyle || (isText && canApply)) {
            button({ start, footer + 6., 76., 30. }, u"Reset", Action::LayoutReset);
            start += 82.;
        }
        if (!m_error.empty()) { buttons.resize(footerStart); }
        button({ right - 72., footer + 6., 72., 30. }, u"OK", Action::LayoutApply, 0, true, canApply);
        button({ right - 151., footer + 6., 74., 30. }, u"Cancel", Action::LayoutCancel);
        if (!m_error.empty()) {
            painter.fillRect({ left, footer + 2., width - 154., 40. }, windowTheme::background);
            label(painter, { left, footer + 3., width - 154., 38. }, uiMessage(m_error), 11, windowTheme::error);
        } else if (!systems && canApply && right - start > 256.) {
            button({ right - 251., footer + 6., 95., 30. }, u"Apply", Action::LayoutApply, 1);
        }
        if (m_popup == 1 && isStyle) {
            buttons.clear();
            buttons.push_back({ screen, Action::LayoutCancel });
            const double h = std::min(36., (panel.height() - 25.) / 4.);
            const RectF popup(panel.center().x() - 166., panel.center().y() - 2. * h - 6., 332., 4. * h + 12.);
            windowTheme::menuFrame(painter, popup);
            std::vector<RectF> cells;
            int current=-1;
            for(int i=0;i<int(std::size(engravingFonts));++i){
                cells.push_back(uiFitRow(painter,RectF(popup.left()+6.+(i%2)*160.,popup.top()+6.+(i/2)*h,158.,h-2.),24.));
                if(m_style[size_t(StyleField::MusicFont)].text==engravingFonts[i])current=i;
            }
            drawSelectionGroup(painter,cells,current,controlMotionKey(Action::LayoutPick,int(StyleField::MusicFont),113));
            for(int i=0;i<int(cells.size());++i)
                if(cells[i].isValid())groupedTextButton(painter,buttons,cells[i],uiText(engravingFonts[i]),Action::LayoutPick,-i-1,current==i);
        }
        if (m_popup == 2 && isStyle) {
            const auto options = styleFieldOptions(m_styleChoiceField);
            if (!options.empty()) {
                buttons.clear();
                buttons.push_back({ screen, Action::LayoutCancel });
                const double h = std::min(34., (panel.height() - 18.) / options.size());
                const double w = std::min(390., panel.width() - 18.);
                const RectF popup(panel.center().x() - w * .5, panel.center().y() - h * options.size() * .5 - 6., w, h * options.size() + 12.);
                windowTheme::menuFrame(painter, popup);
                std::vector<RectF> cells;
                int current=-1;
                for(size_t i=0;i<options.size();++i){
                    cells.emplace_back(popup.left()+6.,popup.top()+6.+h*i,w-12.,h-2.);
                    if(optionSelected(options[i],m_style[size_t(m_styleChoiceField)]))current=int(i);
                }
                drawSelectionGroup(painter,cells,current,controlMotionKey(Action::LayoutPick,int(m_styleChoiceField),112),false,true,SelectionGroupStyle::SettingsRail);
                for (size_t i = 0; i < options.size(); ++i) {
                    groupedTextButton(painter,buttons,cells[i],uiText(options[i].label),Action::LayoutPick,
                                      styleOptionAction(m_styleChoiceField,int(i)),current==int(i),true,true);
                }
            }
        }
        if (m_popup == 0 && isPage) {
            buttons.clear();
            buttons.push_back({ screen, Action::LayoutCancel });
            constexpr int columns = 3;
            constexpr int lines = (std::size(papers) + columns - 1) / columns;
            const double w = std::min(125., (width - 14.) / columns);
            const double h = std::min(35., (panel.height() - 26.) / lines);
            RectF popup(panel.center().x() - 1.5 * w - 6., panel.center().y() - lines * h / 2. - 6., 3. * w + 12., lines * h + 12.);
            windowTheme::menuFrame(painter, popup);
            std::vector<RectF> cells;
            for(int i=0;i<int(std::size(papers));++i)
                cells.push_back(uiFitRow(painter,RectF(popup.left()+6.+i%columns*w,popup.top()+6.+i/columns*h,w-2.,h-2.),24.));
            const int current=int(paperIndex(m_page));
            drawSelectionGroup(painter,cells,current,controlMotionKey(Action::LayoutPick,0,114));
            for(int i=0;i<int(cells.size());++i)
                if(cells[i].isValid())groupedTextButton(painter,buttons,cells[i],uiText(papers[i].name),Action::LayoutPick,i+4,i==current);
        }
        return panel;
    }
    label(painter, RectF(left + 3., panel.top() + 11., right - left - 6., 25.), heading, 17, windowTheme::title);
    double body = panel.top() + 38.;
    const double footer = panel.bottom() - 40.;
    if (!tabs.empty()) {
        const double tabWidth = (right - left) / tabs.size();
        std::vector<RectF> preferred;for(size_t i=0;i<tabs.size();++i)preferred.emplace_back(left+i*tabWidth,body,tabWidth-1.,27.);
        const auto plan=uiFitDenseRow(painter,preferred,RectF(left,body,right-left,27.),24.);
        std::vector<uint8_t> enabledCells(tabs.size(),1);
        if(m_kind==LayoutDialogKind::Elements)for(size_t i=0;i<tabs.size();++i)enabledCells[i]=propertyTabsEnabled[i];
        drawSelectionGroup(painter,plan,m_tab,controlMotionKey(Action::LayoutTab,int(m_kind),92),true,true,SelectionGroupStyle::Rounded,-1,enabledCells);
        for (size_t i = 0; i < tabs.size(); ++i) {
            const auto tab=plan[i];
            if(!tab.isValid())continue;
            const bool active = m_tab == static_cast<int>(i);
            const bool enabled = m_kind != LayoutDialogKind::Elements || propertyTabsEnabled[i];
            const auto before = buttons.size();
            groupedTextButton(painter, buttons, tab, uiText(tabs[i]), Action::LayoutTab, static_cast<int>(i), active, enabled);
            if (buttons.size() > before) buttons.back().active = active;
        }
        body += 29.;
    }
    constexpr double rowHeight = 31.;
    const auto slots=uiFixedRows(painter,RectF(left,body,right-left,footer-body-2.),rowHeight,size_t(std::max(1,static_cast<int>((footer-body-2.)/rowHeight))),std::min(100.,right-left));
    const int capacity=std::max(1,int(slots.size()));
    const int lastPage = std::max(0, (static_cast<int>(rows.size()) - 1) / capacity);
    m_firstPage = std::clamp(m_firstPage, 0, lastPage);
    const double column = right - left;
    for (int i = 0; i < int(slots.size()) && m_firstPage * capacity + i < static_cast<int>(rows.size()); ++i) {
        const Row& row = rows[m_firstPage * capacity + i];
        const double y = slots[size_t(i)].top();
        const auto area=slots[size_t(i)].adjusted(0.,0.,0.,-2.);
        if(!area.isValid())continue;
        if (row.control == Control::Step) {
            const RectF control=formRowField(area,true);
            label(painter,area.adjusted(7.,0.,control.left()-area.right()-3.,0.),row.label,13,windowTheme::title);
            drawFormStepper(painter,buttons,control,row.value,row.action,-row.id,row.id,row.enabled);
        } else {
            const double split = area.left() + area.width() * .57;
            const bool hasGlyph = row.glyph != SymId::noSym;
            if (hasGlyph) {
                score.paintEngravingSymbol(painter, row.glyph, RectF(area.left() + 6., y + 4., 25., rowHeight - 10.));
            }
            label(painter, area.adjusted(hasGlyph ? 38. : 7., 0., split - area.right(), 0.), row.label, 13, windowTheme::title);
            const RectF field(split,y,area.right()-split,rowHeight-2.);
            if(row.control==Control::Toggle||row.control==Control::Radio) {
                const RectF mark(field.center().x()-10.,field.center().y()-10.,20.,20.);
                if(row.control==Control::Toggle)drawCheckbox(painter,mark,row.value==u"On",false,row.enabled,{windowTheme::check,windowTheme::onCheck},controlMotionKey(row.action,row.id,3));
                else drawFormRadio(painter,mark,row.value==u"On",row.enabled,{},radioMotionKey(row.action,row.id,uint32_t(m_kind)));
                formHit(buttons,field,row.action,row.id,uiMessage(row.label),row.enabled,{},row.value==u"On");
            } else if(row.action==Action::LayoutText||row.action==Action::LayoutPick) {
                const auto value=row.action==Action::LayoutText&&!textValue(row.id).empty()?row.value:uiMessage(row.value);
                drawFormField(painter,field,value,row.enabled,
                              row.action==Action::LayoutText?FormAffordance::Edit:FormAffordance::Choice);
                formHit(buttons,field,row.action,row.id,uiMessage(row.label),row.enabled);
            } else {
                textButton(painter,buttons,field,row.value,row.action,row.id,false,row.enabled);
            }
            formHit(buttons,area.adjusted(0.,0.,split-area.right(),0.),row.action,row.id,uiMessage(row.label),row.enabled);
        }
        painter.fillRect(RectF(left, y + rowHeight - 1., column, 1.), windowTheme::divider);
    }
    if (lastPage > 0) {
        textButton(painter, buttons, RectF(left, footer + 5., 30., 29.), u"‹", Action::LayoutMore, -1, false, m_firstPage > 0);
        textButton(painter, buttons, RectF(left + 32., footer + 5., 30., 29.), u"›", Action::LayoutMore, 1, false, m_firstPage < lastPage);
        label(painter, RectF(left + 66., footer + 5., 54., 29.), String(u"%1/%2").arg(m_firstPage + 1, lastPage + 1), 11, windowTheme::muted);
    }
    if (!m_error.empty()) {
        label(painter, RectF(left + (lastPage > 0 ? 105. : 0.), footer + 5., column - (lastPage > 0 ? 245. : 140.), 29.),
              m_error, 11, windowTheme::error);
    } else if (m_kind == LayoutDialogKind::Style || (m_kind == LayoutDialogKind::TextStyles && m_textStyle && m_tab != 0)) {
        textButton(painter, buttons, RectF(left + (lastPage > 0 ? 105. : 0.), footer + 5., 60., 29.), u"Reset", Action::LayoutReset);
    }
    const bool done = m_kind == LayoutDialogKind::Elements;
    const bool inDrumSubpage = m_kind == LayoutDialogKind::Drums && m_drumPage != DrumPage::Main;
    const bool editDrumVariant = inDrumSubpage && m_drumPage == DrumPage::Variant;
    if (m_itemChoice || inDrumSubpage) {
        textButton(painter, buttons, RectF(right - 142., footer + 5., 67., 29.), u"Back", Action::LayoutTab, m_tab);
    } else if (!done) {
        textButton(painter, buttons, RectF(right - 142., footer + 5., 67., 29.), u"Cancel", Action::LayoutCancel);
    }
    const bool canApply = (m_kind != LayoutDialogKind::TextStyles || (m_textStyle && m_tab != 0)) && !inDrumSubpage;
    if (editDrumVariant) {
        textButton(painter, buttons, RectF(right - 70., footer + 5., 70., 29.), u"Save", Action::LayoutApply, 0, true);
    } else if (!inDrumSubpage) {
        textButton(painter, buttons, RectF(right - 70., footer + 5., 70., 29.), done ? u"Done" : u"Apply", Action::LayoutApply, 0, true, canApply);
    }
    return panel;
}

void LayoutDialog::change(Action action, int argument, ScoreSession& score)
{
    m_error.clear();
    if (action == Action::LayoutTab) {
        if (goBack()) {
            return;
        }
        if (m_itemChoice) {
            m_itemChoice.reset();
            m_firstPage = m_propertyPage;
            return;
        }
        m_tab = argument;
        m_content.offset = 0.;
        m_firstPage = 0;
        return;
    }
    if (action == Action::LayoutMore) {
        if (pageScroll(argument)) return;
        m_firstPage = std::max(0, m_firstPage + argument);
        return;
    }
    if (action == Action::LayoutReset) {
        if (m_kind == LayoutDialogKind::Page) {
            m_page = score.pageSettings(true);
        } else if (m_kind == LayoutDialogKind::Style) {
            auto defaults = score.layoutStyle(true);
            if (argument > 0 && size_t(argument) <= defaults.size()) {
                const auto field = static_cast<StyleField>(argument - 1);
                m_style[argument - 1] = defaults[argument - 1];
                if (simpleTabField(field) && size_t(argument) < defaults.size()) {
                    m_style[argument] = defaults[argument];
                }
                return;
            }
            for (const auto key : { StyleField::ConcertPitch, StyleField::MultiMeasureRests }) {
                defaults[size_t(key)] = m_style[size_t(key)];
            }
            m_style = std::move(defaults);
            m_optimizedFonts.clear();
        } else if (m_textStyle) {
            m_textStyle = score.textStyleSettings(m_textStyle->id, true);
        }
        return;
    }
    const bool adjust = action == Action::LayoutAdjust;
    const int sign = argument < 0 ? -1 : 1;
    int id = adjust ? std::abs(argument) - 1 : argument;
    if (m_kind == LayoutDialogKind::Page && adjust && id == 11) { id = 3; }
    switch (m_kind) {
    case LayoutDialogKind::Page:
        if (!adjust && id == -1) {
            m_includeParts = !m_includeParts;
        } else if (adjust) {
            if (id == static_cast<int>(std::size(pageFields))) {
                m_page.firstPage = std::clamp(m_page.firstPage + sign, 1, 9999);
            } else {
                const auto& spec = pageFields[id];
                setPageField(id, std::clamp(m_page.*(spec.member) + sign * spec.step, spec.minimum, spec.maximum));
            }
        } else if (id == 0) {
            m_popup = 0;
        } else if (id >= 4 && size_t(id - 4) < std::size(papers)) {
            const auto& paper = papers[id - 4];
            const bool portrait = m_page.width <= m_page.height;
            m_page.width = portrait ? paper.width : paper.height;
            m_page.height = portrait ? paper.height : paper.width;
            m_popup = -1;
        } else if (id == 1) {
            std::swap(m_page.width, m_page.height);
        } else if (id == 3) {
            m_inches = !m_inches;
        } else if (id == 2) {
            m_page.twoSided = !m_page.twoSided;
            m_page.evenLeft = m_page.twoSided ? m_page.right : m_page.left;
        }
        break;
    case LayoutDialogKind::Style: {
        if(!adjust&&id==styleOptimizeFontAction) {
            m_optimizeFontStyle=!m_optimizeFontStyle;
            break;
        }
        if (!adjust && id <= -styleOptionBase) {
            const int encoded = -id - styleOptionBase;
            const size_t field = size_t(encoded / styleOptionStride);
            const size_t choice = size_t(encoded % styleOptionStride);
            if (field < m_style.size()) {
                const auto key = StyleField(field);
                const auto options = styleFieldOptions(key);
                if (choice < options.size() && styleFieldEnabled(key, m_style)
                    && (key != StyleField::Parity_singleMeasureMMRestUseNormalRest || options[choice].value != 0 || !m_style[size_t(StyleField::Parity_oldStyleMultiMeasureRests)].number)) {
                    if (options[choice].text) m_style[field].text = options[choice].text;
                    else m_style[field].number = options[choice].value;
                }
            }
            m_popup = -1;
            break;
        }
        if (!adjust && id <= -styleChoiceBase) {
            const int encoded = -id - styleChoiceBase;
            const size_t field = size_t(encoded / 3);
            const int choice = encoded % 3;
            if (field < m_style.size() && styleFieldSpec(StyleField(field)).kind == StyleKind::Choice) {
                if (StyleField(field) == StyleField::Studio_swingUnit) {
                    const auto unit = choice == 1 ? mu::engraving::DurationType::V_EIGHTH : choice == 2 ? mu::engraving::DurationType::V_16TH : mu::engraving::DurationType::V_ZERO;
                    m_style[field].text = String::fromAscii(TConv::toXml(unit).ascii());
                    auto& ratio = m_style[size_t(StyleField::Studio_swingRatio)].number;
                    if (choice && (ratio < 50. || ratio > 100.)) ratio = 60.;
                } else m_style[field].number = choice;
            }
            break;
        }
        if (!adjust && id < 0 && size_t(-id) <= std::size(engravingFonts)) {
            const String font(engravingFonts[-id-1]);
            if(m_style[size_t(StyleField::MusicFont)].text!=font) {
                auto draft=m_style;
                if(m_optimizeFontStyle) {
                    if(!score.stageLayoutFontDefaults(draft,font)) {
                        m_error=u"Check spacing and font sizes";
                        m_popup=-1;
                        break;
                    }
                    // The last selection of a font supersedes its earlier
                    // hidden defaults; retain order for different fonts.
                    std::erase(m_optimizedFonts,font);
                    m_optimizedFonts.push_back(font);
                }
                draft[size_t(StyleField::MusicFont)].text=font;
                if(!draft[size_t(StyleField::Parity_dynamicsOverrideFont)].number)
                    draft[size_t(StyleField::Parity_dynamicsFont)].text=font;
                m_style=std::move(draft);
            }
            m_popup = -1;
            break;
        }
        const bool second = adjust && id >= styleYBase;
        if (second) id -= styleYBase;
        if (id < 0 || size_t(id) >= m_style.size()) break;
        const auto key = StyleField(id);
        const auto& spec = styleFieldSpec(key);
        auto& setting = m_style[id];
        if (!styleFieldEnabled(key, m_style)) break;
        if (adjust && isNumericStyle(spec.kind)) {
            auto& number = second ? setting.second : setting.number;
            number = std::clamp(number + sign * spec.step, spec.minimum, spec.maximum);
        } else if (spec.kind == StyleKind::Toggle && !adjust) {
            setting.number = setting.number == 0.;
            if (key == StyleField::Parity_oldStyleMultiMeasureRests && setting.number)
                m_style[size_t(StyleField::Parity_singleMeasureMMRestUseNormalRest)].number = 1.;
            if (key == StyleField::Parity_dynamicsOverrideFont && !setting.number)
                m_style[size_t(StyleField::Parity_dynamicsFont)].text = m_style[size_t(StyleField::MusicFont)].text;
        } else if (spec.kind == StyleKind::MusicFont) {
            m_popup = 1;
        } else if (spec.kind == StyleKind::Combo) {
            m_styleChoiceField = key;
            m_popup = 2;
        }
        break;
    }
    case LayoutDialogKind::Measure:
        if (!adjust && id >= 100) {
            m_measureStaff = size_t(id - 100) / 3;
            if (m_measureStaff < m_measure.staves.size()) {
                change(Action::LayoutPick, MeasureStaffVisible + (id - 100) % 3, score);
            }
            break;
        }
        switch (id) {
        case AdjacentMeasure:
            if ((sign < 0 && m_measure.hasPrevious) || (sign > 0 && m_measure.hasNext)) {
                if (!apply(score)) {
                    break;
                }
                if (auto measure = score.selectAdjacentMeasure(m_measure.startTick, sign)) {
                    m_measure = std::move(*measure);
                    m_measureStaff = 0;
                    m_sidebar.offset = 0.;
                    m_content.offset = 0.;
                    m_firstPage = 0;
                }
            }
            break;
        case MeasureStretch: m_measure.stretch = std::clamp(m_measure.stretch + .1 * sign, 0., 20.); break;
        case MeasureRepeatCount: m_measure.repeatCount = std::clamp(m_measure.repeatCount + sign, 2, 99); break;
        case MeasureNumbering:
            m_measure.numbering = static_cast<MeasureNumber>((static_cast<int>(m_measure.numbering) + 1) % 3);
            break;
        case MeasureIrregular: m_measure.excludeFromNumbering = !m_measure.excludeFromNumbering; break;
        case MeasureBreak: m_measure.breakMultiRest = !m_measure.breakMultiRest; break;
        case MeasureStaff:
            m_measureStaff = static_cast<size_t>(std::clamp(static_cast<int>(m_measureStaff) + sign, 0, int(m_measure.staves.size()) - 1));
            break;
        case MeasureStaffVisible: m_measure.staves[m_measureStaff].visible = !m_measure.staves[m_measureStaff].visible; break;
        case MeasureStaffStemless: m_measure.staves[m_measureStaff].stemless = !m_measure.staves[m_measureStaff].stemless; break;
        case MeasureStaffHideEmpty: {
            auto& mode = m_measure.staves[m_measureStaff].hideWhenEmpty;
            mode = static_cast<SettingOverride>((static_cast<int>(mode) + 1) % 3);
            break;
        }
        default: break;
        }
        break;
    case LayoutDialogKind::Elements: {
        if (m_itemChoice) {
            score.changeItemProperty(*m_itemChoice, 0., argument);
            m_itemChoice.reset();
            m_firstPage = m_propertyPage;
            readElementProperties(score);
            break;
        }
        const auto property = static_cast<ItemProperty>(id);
        if (!adjust && property != ItemProperty::Reset && itemPropertySpec(property).control == ItemPropertyControl::Choice) {
            m_itemChoice = property;
            m_propertyPage = m_firstPage;
            m_firstPage = 0;
            break;
        }
        double delta = property == ItemProperty::Reset ? 0. : sign * itemPropertySpec(property).step;
        if (property == ItemProperty::Color) {
            const auto value = m_itemProperties[id];
            const auto existing = value.mixed ? std::end(colors) : std::find(std::begin(colors), std::end(colors), static_cast<unsigned>(value.number));
            delta = existing == std::end(colors) ? colors[0] : colors[(existing - std::begin(colors) + 1) % std::size(colors)];
        }
        score.changeItemProperty(property, delta);
        readElementProperties(score);
        break;
    }
    case LayoutDialogKind::Systems:
        if (adjust) {
            m_measuresPerSystem = std::clamp(m_measuresPerSystem + sign, 1, 64);
        } else {
            m_lockMode = static_cast<LockMode>(id);
        }
        break;
    case LayoutDialogKind::Harmony:
        if (adjust && id == 0) {
            m_harmonyVoicing = std::clamp(m_harmonyVoicing + sign, 0, static_cast<int>(Voicing::THREE_NOTE));
        } else if (adjust && id == 1) {
            m_harmonyDuration = std::clamp(m_harmonyDuration + sign, 0, static_cast<int>(HDuration::SEGMENT_DURATION));
        } else if (id == 0) {
            m_useChordSettings = !m_useChordSettings;
        } else if (id == 1) {
            m_harmonyLiteral = !m_harmonyLiteral;
        }
        break;
    case LayoutDialogKind::FretLegend:
        if (adjust && id >= 0 && id + sign >= 0 && static_cast<size_t>(std::max(id, id + sign)) < m_legendOrder.size()) {
            std::swap(m_legendOrder[id], m_legendOrder[id + sign]);
        }
        break;
    case LayoutDialogKind::Transpose:
        if (adjust) {
            if (m_transpose.byKey) {
                m_transpose.fifths = std::clamp(m_transpose.fifths + sign, -7, 7);
            } else {
                m_transpose.interval = std::clamp(m_transpose.interval + sign, 0, static_cast<int>(std::size(intervals)) - 1);
            }
        } else if (id == 0) {
            m_transpose.byKey = !m_transpose.byKey;
            if (!m_transpose.byKey && m_transpose.direction == 2) {
                m_transpose.direction = 0;
            }
        } else if (id == 1) {
            m_transpose.direction = (m_transpose.direction + 1) % (m_transpose.byKey ? 3 : 2);
        } else if (id == 2) {
            m_transpose.keys = !m_transpose.keys;
        } else if (id == 3) {
            m_transpose.chords = !m_transpose.chords;
        } else if (id == 4) {
            m_transpose.doubleAccidentals = !m_transpose.doubleAccidentals;
        } else if (id == 5) {
            m_transpose.wholeScore = !m_transpose.wholeScore;
        }
        break;
    case LayoutDialogKind::Staff: {
        if(m_tab==0 && id==StaffAdjacent && adjust) {
            const int next=m_staff.number+sign;
            const auto parts=score.scoreInstruments();
            int count=0;
            for(size_t p=0;p<parts.size();++p) {
                if(next>count && next<=count+int(parts[p].staffCount)) {
                    if(apply(score) && score.selectInstrumentStaff(p,size_t(next-count-1))) *this=LayoutDialog(LayoutDialogKind::Staff,score);
                    break;
                }
                count+=int(parts[p].staffCount);
            }
            break;
        }
        if(m_tab==0 && !adjust) {
            if(id==StaffDropdownClose){m_popup=-1;break;}
            if(id==StaffTransposeInterval||id==StaffPreferSharpFlat||id==StaffMergeRests){m_popup=id;m_sidebar.offset=0.;break;}
            if(id>=StaffIntervalFirst && id<StaffIntervalFirst+int(std::size(staffIntervals)) && m_instrumentPart){
                m_instrumentPart->interval=id-StaffIntervalFirst;m_popup=-1;break;
            }
            if(id>=StaffMergeFirst&&id<StaffMergeFirst+3){m_staff.mergeRests=static_cast<SettingOverride>(id-StaffMergeFirst);m_popup=-1;break;}
            if(id>=StaffPreferFirst&&id<StaffPreferFirst+4&&m_instrumentPart){m_instrumentPart->preferSharpFlat=id-StaffPreferFirst;m_popup=-1;break;}
            if((id==StaffTransposeUp||id==StaffTransposeDown)&&m_instrumentPart){m_instrumentPart->up=id==StaffTransposeUp;break;}
        }
        if(m_instrumentPart && id==StaffTransposeOctaves && adjust){m_instrumentPart->octaves=std::clamp(m_instrumentPart->octaves+sign,0,7);break;}
        if (m_tab == 2) {
            const auto preset = id < 0 ? (m_staffPreset ? m_staffPreset : score.staffResetPreset()) : std::optional<int>(id);
            if (preset) {
                if (auto settings = score.staffSettings(preset)) {
                    settings->extraDistance = m_staff.extraDistance;
                    settings->spanBarlines = m_staff.spanBarlines;
                    settings->barlineFrom = m_staff.barlineFrom;
                    settings->barlineTo = m_staff.barlineTo;
                    settings->hideInitialBarline = m_staff.hideInitialBarline;
                    settings->cutaway = m_staff.cutaway;
                    settings->mergeRests = m_staff.mergeRests;
                    settings->reflectTransposition = m_staff.reflectTransposition;
                    m_staff = std::move(*settings);
                    m_staffPreset = preset;
                    m_tab = 0;
                    m_firstPage = 0;
                }
            }
            break;
        }
        const auto toggle = std::find_if(std::begin(staffToggles), std::end(staffToggles), [id](const auto& field) { return field.field == id; });
        if (toggle != std::end(staffToggles)) {
            m_staff.*(toggle->member) = !(m_staff.*(toggle->member));
            break;
        }
        switch (id) {
        case StaffScale: m_staff.scale = std::clamp(m_staff.scale + sign, 10., 1000.); break;
        case StaffDistance: m_staff.extraDistance = std::clamp(m_staff.extraDistance + .25 * sign, -50., 50.); break;
        case StaffLines: m_staff.lines = std::clamp(m_staff.lines + sign, 1, 14); break;
        case StaffLineSpacing: m_staff.lineDistance = std::clamp(m_staff.lineDistance + .25 * sign, .25, 20.); break;
        case StaffBarlineFrom: m_staff.barlineFrom = std::clamp(m_staff.barlineFrom + sign, -32, 32); break;
        case StaffBarlineTo: m_staff.barlineTo = std::clamp(m_staff.barlineTo + sign, -32, 32); break;
        case StaffMergeRests: m_staff.mergeRests = static_cast<SettingOverride>((int(m_staff.mergeRests) + 1) % 3); break;
        case StaffHeadScheme:
            if (m_staff.noteHeadScheme && ++*m_staff.noteHeadScheme >= static_cast<int>(mu::engraving::NoteHeadScheme::HEAD_SCHEMES)) {
                m_staff.noteHeadScheme = -1;
            }
            break;
        default:
            if (m_staff.tablature) {
                changeTablatureField(id, sign);
            }
            break;
        }
        break;
    }
    case LayoutDialogKind::Capo:
        if (adjust) {
            m_capo.fret = std::clamp(m_capo.fret + sign, 0, 24);
        } else if (m_tab == 1) {
            const auto found = std::lower_bound(m_capo.ignoredStrings.begin(), m_capo.ignoredStrings.end(), id);
            if (found != m_capo.ignoredStrings.end() && *found == id) {
                m_capo.ignoredStrings.erase(found);
            } else {
                m_capo.ignoredStrings.insert(found, id);
            }
        } else if (id == 0) {
            m_capo.active = !m_capo.active;
        } else if (id == 1) {
            m_capo.transposeMode = (m_capo.transposeMode + 1) % 3;
        } else if (id == 2) {
            m_capo.aboveStaff = !m_capo.aboveStaff;
        } else {
            m_capo.automaticLabel = !m_capo.automaticLabel;
        }
        break;
    case LayoutDialogKind::Harp:
        m_harp[id] = (m_harp[id] + 1) % 3;
        break;
    case LayoutDialogKind::Strings:
        if (id == 0) {
            m_strings.frets = std::clamp(m_strings.frets + sign, 0, 40);
        } else {
            auto& pitch = m_strings.pitches[id - 1];
            pitch = std::clamp(pitch + sign, 0, 127);
        }
        break;
    case LayoutDialogKind::Drums:
        changeDrumField(id, sign);
        break;
    case LayoutDialogKind::TextStyles:
        if (m_textStyle && !adjust && id >= textAlignChoiceBase) {
            const int encoded = id - textAlignChoiceBase;
            const size_t field = size_t(encoded / 4);
            if ((field == size_t(TextStyleField::HorizontalAlign) || field == size_t(TextStyleField::VerticalAlign))
                && m_textStyle->fields[field]) m_textStyle->fields[field]->number = encoded % 4;
        } else if (!m_textStyle || m_tab == 0 || (!adjust && id < 0)) {
            if (id < 0) { id = -id - 1; }
            const auto& styles = scoreTextStyles();
            if (!adjust && static_cast<size_t>(id) < styles.size()) {
                if (!m_textStyle || m_textStyle->id != styles[id].id) {
                    if (m_textStyle) { m_textDrafts[m_textStyle->id] = *m_textStyle; }
                    const auto draft = m_textDrafts.find(styles[id].id);
                    if (draft != m_textDrafts.end()) {
                        m_textStyle = draft->second;
                        m_textDrafts.erase(draft);
                    } else {
                        m_textStyle = score.textStyleSettings(styles[id].id);
                    }
                }
                if (m_tab == 0) { m_tab = 1; }
                m_content.offset = 0.;
                m_firstPage = 0;
            }
        } else if (static_cast<size_t>(id) < m_textStyle->fields.size() && m_textStyle->fields[id]) {
            const auto& spec = textStyleFieldSpec(static_cast<TextStyleField>(id));
            auto& value = m_textStyle->fields[id]->number;
            if (adjust) {
                value = std::clamp(value + sign * spec.step, spec.minimum, spec.maximum);
            } else if (spec.control == TextStyleControl::Toggle) {
                value = value == 0.;
            } else if (spec.control == TextStyleControl::Choice) {
                value = (static_cast<int>(value) + 1) % (static_cast<int>(spec.maximum) + 1);
            }
        }
        break;
    }
}

bool LayoutDialog::apply(ScoreSession& score)
{
    switch (m_kind) {
    case LayoutDialogKind::Page:
        if (score.applyPageSettings(m_page, m_includeParts)) {
            return true;
        }
        m_error = u"Check paper size and margins";
        return false;
    case LayoutDialogKind::Style:
        if (score.applyLayoutStyle(m_style,m_optimizedFonts,false)) {
            m_style=score.layoutStyle();
            m_optimizedFonts.clear();
            return true;
        }
        m_error = u"Check spacing and font sizes";
        return false;
    case LayoutDialogKind::Measure:
        if (score.applyMeasureSettings(m_measure)) {
            return true;
        }
        m_error = u"Check the duration and staff visibility";
        return false;
    case LayoutDialogKind::Elements: return true;
    case LayoutDialogKind::Systems:
        return m_tab != 0 || score.setMeasuresPerSystem(m_lockMode == LockMode::Interval ? m_measuresPerSystem : 0,
                                                        m_lockMode == LockMode::Each);
    case LayoutDialogKind::Staff: {
        // Preserve the source markup when only staff settings changed.
        const auto rename = [&](bool abbreviated, const String& name) {
            return !m_partIndex || name == score.instrumentName(*m_partIndex, abbreviated)
                   || score.setInstrumentName(*m_partIndex, abbreviated, name);
        };
        if (m_instrumentPart && (m_instrumentPart->minAmateur>m_instrumentPart->maxAmateur || m_instrumentPart->minProfessional>m_instrumentPart->maxProfessional)) {
            m_error=u"Check the usable pitch range";return false;
        }
        const auto index=score.historyIndex();
        if(m_replacementCatalog&&m_partIndex){
            const auto parts=score.scoreInstruments();
            size_t first=0;for(size_t p=0;p<*m_partIndex;++p)first+=parts[p].staffCount;
            const size_t staff=size_t(m_staff.number-1)-first;
            if(!score.replaceInstrument(*m_partIndex,*m_replacementCatalog,false) || !score.selectInstrumentStaff(*m_partIndex,staff)){
                m_error=u"Cannot replace the instrument";return false;
            }
            m_replacementCatalog.reset();
        }
        if (score.applyStaffSettings(m_staff, m_staffPreset) && rename(false, m_longName) && rename(true, m_shortName)
            && (!m_instrumentPart || !m_partIndex || score.applyInstrumentPartSettings(*m_partIndex,*m_instrumentPart))) {
            score.mergeHistoryFrom(index); // Original EditStaff applies one undo macro.
            return true;
        }
        m_error = u"Check the staff settings";
        return false;
    }
    case LayoutDialogKind::Capo: return score.applyCapoSettings(m_capo);
    case LayoutDialogKind::Harp: return score.applyHarpPedals(m_harp);
    case LayoutDialogKind::Strings: return score.applyStringTuningSettings(m_strings);
    case LayoutDialogKind::Drums:
        if (m_drumPage == DrumPage::Variant && m_drumset) {
            if (setDrumVariant(m_drumset->drum(m_drumPitch), m_variantIndex, m_variant)) {
                showDrumPage(DrumPage::Main);
            } else {
                m_error = u"A variant already uses this trigger";
            }
            return false;
        }
        if (m_drumPage != DrumPage::Main) {
            return false;
        }
        if (m_drumset && score.applyDrumset(*m_drumset)) {
            return true;
        }
        m_error = u"Check drumset mappings";
        return false;
    case LayoutDialogKind::Harmony: {
        const auto voicing = m_useChordSettings ? Voicing::INVALID : static_cast<Voicing>(m_harmonyVoicing);
        const auto duration = m_useChordSettings ? HDuration::INVALID : static_cast<HDuration>(m_harmonyDuration);
        if (score.realizeHarmony(m_harmonyLiteral, voicing, duration)) {
            return true;
        }
        m_error = u"Select one or more chord symbols";
        return false;
    }
    case LayoutDialogKind::FretLegend:
        return score.reorderFretLegend(m_legendOrder);
    case LayoutDialogKind::Transpose:
        if (score.transposeScore(m_transpose)) {
            return true;
        }
        m_error = u"Some notes are out of range";
        return false;
    case LayoutDialogKind::TextStyles:
        if (!m_textStyle || m_tab == 0) {
            return false;
        }
        for (const auto& [id, draft] : m_textDrafts) {
            if (!score.applyTextStyle(draft)) {
                m_error = u"Check the style values";
                return false;
            }
        }
        m_textDrafts.clear();
        if (score.applyTextStyle(*m_textStyle)) {
            return true;
        }
        m_error = u"Check the style values";
        return false;
    }
    return false;
}
}
