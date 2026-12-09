// SPDX-License-Identifier: GPL-3.0-only
#include "window_theme.h"
#include "layout_dialog.h"

#include <algorithm>
#include <cmath>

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
    TabDurationFont, TabDurationSize, TabDurationOffset, TabFretStyle, TabFretPreset, TabFretSize, TabFretOffset
};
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
    return tremolo == TremoloType::INVALID_TREMOLO ? String(u"None") : TConv::userName(tremolo).translated();
}

String drumPitchLabel(const mu::engraving::Drumset& kit, int pitch)
{
    auto caption = String(u"%1").arg(pitch);
    if (kit.isValid(pitch)) {
        caption += u"  ·  " + kit.translatedName(pitch);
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

enum class Control { Step, Toggle, Pick };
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
    { u"Letter", 215.9, 279.4 }, { u"Legal", 215.9, 355.6 }, { u"Tabloid", 279.4, 431.8 }
};

constexpr struct PageField {
    const char16_t* label;
    double PageSettings::* member;
    double step;
    double minimum;
    double maximum;
} pageFields[] {
    { u"Width (mm)", &PageSettings::width, 1., 30., 2000. },
    { u"Height (mm)", &PageSettings::height, 1., 30., 2000. },
    { u"Staff space (mm)", &PageSettings::staffSpace, .05, .3, 12. },
    { u"Left margin (mm)", &PageSettings::left, 1., 0., 1000. },
    { u"Right margin (mm)", &PageSettings::right, 1., 0., 1000. },
    { u"Top margin (mm)", &PageSettings::top, 1., 0., 1000. },
    { u"Bottom margin (mm)", &PageSettings::bottom, 1., 0., 1000. },
    { u"Even left margin (mm)", &PageSettings::evenLeft, 1., 0., 1000. },
    { u"Even top margin (mm)", &PageSettings::evenTop, 1., 0., 1000. },
    { u"Even bottom margin (mm)", &PageSettings::evenBottom, 1., 0., 1000. },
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

constexpr const char16_t* measureNumbers[] { u"Auto", u"Show", u"Hide" };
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
    case LayoutDialogKind::Staff: return u"Staff Properties";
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

String LayoutDialog::textLabel(size_t field) const
{
    if (m_kind == LayoutDialogKind::Measure) {
        switch (field) {
        case MeasureLength: return u"Actual duration (e.g. 3/4)";
        case MeasureOffset: return u"Measure number offset";
        default: return {};
        }
    }
    if (m_kind == LayoutDialogKind::Staff) {
        switch (field) {
        case StaffName: return u"Staff type name";
        case StaffColor: return u"Staff line color (hex)";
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
    if (m_kind == LayoutDialogKind::Style && field < static_cast<size_t>(StyleField::Count)) {
        const auto& spec = styleFieldSpec(static_cast<StyleField>(field));
        return spec.kind == StyleKind::Text ? String(spec.label) : String();
    }
    if (m_textStyle && field < m_textStyle->fields.size() && m_textStyle->fields[field]) {
        const auto& spec = textStyleFieldSpec(static_cast<TextStyleField>(field));
        return spec.control == TextStyleControl::Text ? String(spec.label) : String();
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
    if (m_kind == LayoutDialogKind::Measure) {
        return field == MeasureLength ? String(u"%1/%2").arg(m_measure.actualNumerator, m_measure.actualDenominator)
                                      : String::number(m_measure.numberOffset);
    }
    if (m_kind == LayoutDialogKind::Staff) {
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
        return m_style[field].text;
    }
    if (m_textStyle) {
        return m_textStyle->fields[field]->text;
    }
    const auto& drum = m_drumset->drum(m_drumPitch);
    return field == DrumName ? drum.name : drum.shortcut;
}

bool LayoutDialog::setTextValue(size_t field, const String& value, ScoreSession& score)
{
    if (textLabel(field).empty()) {
        return false;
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
        auto text = value.trimmed();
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

RectF LayoutDialog::paint(Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
                          const RectF& panel, const ScoreSession& score)
{
    const std::array<const char16_t*, 2> pageTabs { u"Paper", u"Margins" };
    const std::array<const char16_t*, 5> styleTabs { u"Spacing", u"Engraving", u"Numbers", u"Headers", u"Text" };
    const std::array<const char16_t*, 4> drumTabs { u"Sounds", u"Sound", u"Variants", u"Kit" };
    const std::array<const char16_t*, 4> textTabs { u"Styles", u"Font", u"Placement", u"Frame" };
    const std::array<const char16_t*, 2> capoTabs { u"General", u"Strings" };
    const std::array<const char16_t*, 2> measureTabs { u"Measure", u"Staves" };
    const std::array<const char16_t*, 5> staffTabs { u"Staff", u"Notation", u"Presets", u"Tablature", u"Tab fonts" };
    const std::array<const char16_t*, 4> propertyTabs { u"General", u"Notation", u"Text", u"Playback" };
    std::array<bool, propertyTabs.size()> propertyTabsEnabled {};
    const std::span<const char16_t* const> tabs = m_kind == LayoutDialogKind::Page ? std::span<const char16_t* const>(pageTabs)
                                                : m_kind == LayoutDialogKind::Style ? std::span<const char16_t* const>(styleTabs)
                                                : m_kind == LayoutDialogKind::Drums && m_drumPage == DrumPage::Main
                                                ? std::span<const char16_t* const>(drumTabs)
                                                : m_kind == LayoutDialogKind::TextStyles && m_textStyle ? std::span<const char16_t* const>(textTabs)
                                                : m_kind == LayoutDialogKind::Capo ? std::span<const char16_t* const>(capoTabs)
                                                : m_kind == LayoutDialogKind::Measure ? std::span<const char16_t* const>(measureTabs)
                                                : m_kind == LayoutDialogKind::Staff ? std::span<const char16_t* const>(staffTabs).first(m_staff.tablature ? 5 : 3)
                                                : m_kind == LayoutDialogKind::Elements && !m_itemChoice ? std::span<const char16_t* const>(propertyTabs)
                                                : std::span<const char16_t* const>();
    std::vector<Row> rows;
    switch (m_kind) {
    case LayoutDialogKind::Page: {
        if (m_tab == 0) {
            const size_t paper = paperIndex(m_page);
            rows.push_back({ u"Paper size", paper < std::size(papers) ? papers[paper].name : u"Custom", Action::LayoutPick, 0 });
            rows.push_back({ u"Orientation", m_page.width <= m_page.height ? u"Portrait" : u"Landscape", Action::LayoutPick, 1 });
        }
        const size_t first = m_tab == 0 ? 0 : 3;
        const size_t end = m_tab == 0 ? 3 : m_page.twoSided ? std::size(pageFields) : 7;
        for (size_t field = first; field < end; ++field) {
            const auto& spec = pageFields[field];
            rows.push_back({ spec.label, number(m_page.*(spec.member)), Action::LayoutAdjust, static_cast<int>(field) + 1, Control::Step });
        }
        if (m_tab == 0) {
            rows.push_back({ u"First page number", String::number(m_page.firstPage), Action::LayoutAdjust, 11, Control::Step });
        } else {
            toggleRow(rows, u"Two-sided", m_page.twoSided, Action::LayoutPick, 2);
        }
        break;
    }
    case LayoutDialogKind::Style: {
        constexpr StyleField first[] { StyleField::StaffDistance, StyleField::MeasureSpacing, StyleField::PageNumbers, StyleField::Header,
                                       StyleField::MusicFont, StyleField::Count };
        for (size_t field = static_cast<size_t>(first[m_tab]); field < static_cast<size_t>(first[m_tab + 1]); ++field) {
            const auto& spec = styleFieldSpec(static_cast<StyleField>(field));
            const auto& value = m_style[field];
            const int id = static_cast<int>(field);
            switch (spec.kind) {
            case StyleKind::Number: rows.push_back({ spec.label, number(value.number), Action::LayoutAdjust, id + 1, Control::Step }); break;
            case StyleKind::Toggle: toggleRow(rows, spec.label, value.number != 0., Action::LayoutPick, id); break;
            case StyleKind::Text: rows.push_back({ spec.label, value.text.empty() ? String(u"Edit…") : value.text, Action::LayoutText, id }); break;
            case StyleKind::MusicFont: rows.push_back({ spec.label, value.text, Action::LayoutPick, id }); break;
            }
        }
        break;
    }
    case LayoutDialogKind::Measure:
        if (m_tab == 0) {
            rows.push_back({ u"Adjacent measure", String::number(m_measure.number), Action::LayoutAdjust, AdjacentMeasure + 1, Control::Step,
                             m_measure.hasPrevious || m_measure.hasNext });
            rows.push_back({ u"Nominal time signature", String(u"%1/%2").arg(m_measure.nominalNumerator, m_measure.nominalDenominator),
                             Action::BlockInput, 0, Control::Pick, false });
            rows.push_back({ u"Actual duration", textValue(MeasureLength), Action::LayoutText, MeasureLength });
            rows.push_back({ u"Measure number offset", textValue(MeasureOffset), Action::LayoutText, MeasureOffset });
            rows.push_back({ u"Layout stretch", number(m_measure.stretch), Action::LayoutAdjust, MeasureStretch + 1, Control::Step });
            rows.push_back({ u"Measure number", measureNumbers[static_cast<size_t>(m_measure.numbering)], Action::LayoutPick, MeasureNumbering });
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
        rows.push_back({ u"Measures per system", String::number(m_measuresPerSystem), Action::LayoutAdjust, 1, Control::Step });
        rows.push_back({ u"Selection as one system", u"Apply", Action::RunLayoutCommand, int(LayoutCommand::MakeSystem), Control::Pick,
                         score.canRunLayoutCommand(LayoutCommand::MakeSystem) });
        rows.push_back({ u"Lock / unlock selected systems", u"Toggle", Action::RunLayoutCommand, int(LayoutCommand::LockSelectedSystems),
                         Control::Pick, score.canRunLayoutCommand(LayoutCommand::LockSelectedSystems) });
        rows.push_back({ u"Lock / unlock all systems", u"Toggle", Action::RunLayoutCommand, int(LayoutCommand::LockAllSystems) });
        rows.push_back({ u"Clear locks in selection / score", u"Clear", Action::LayoutPick, 0 });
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
        for (const auto& field : staffToggles) {
            if (field.tab == m_tab && (!field.standardOnly || !m_staff.tablature)) {
                toggleRow(rows, field.label, m_staff.*(field.member), Action::LayoutPick, field.field);
            }
        }
        if (m_tab == 0) {
            rows.push_back({ u"Staff type name", m_staff.typeName.empty() ? String(u"Edit…") : m_staff.typeName, Action::LayoutText, StaffName });
            rows.push_back({ u"Staff line color", m_staff.lineColor, Action::LayoutText, StaffColor });
            rows.push_back({ u"Scale (%)", number(m_staff.scale), Action::LayoutAdjust, StaffScale + 1, Control::Step });
            rows.push_back({ u"Extra distance (sp)", number(m_staff.extraDistance), Action::LayoutAdjust, StaffDistance + 1, Control::Step });
            rows.push_back({ u"Staff lines", String::number(m_staff.lines), Action::LayoutAdjust, StaffLines + 1, Control::Step });
            rows.push_back({ u"Line spacing (sp)", number(m_staff.lineDistance), Action::LayoutAdjust, StaffLineSpacing + 1, Control::Step });
        } else if (m_tab == 1) {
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
                choiceRow(TConv::translatedUserName(group), static_cast<int>(group), drum.notehead == group,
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
                    const String name = mapped ? m_drumset->translatedName(pitch) : String(u"Unassigned");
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
                rows.push_back({ u"Notehead group", TConv::translatedUserName(drum.notehead), Action::LayoutPick, DrumHead, Control::Pick,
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
                if (m_filter.empty() || styles[i].name.contains(m_filter, CaseInsensitive)) {
                    rows.push_back({ styles[i].name, u"Edit…", Action::LayoutPick, static_cast<int>(i) });
                }
            }
        } else {
            const auto section = static_cast<TextStyleSection>(m_tab - 1);
            for (size_t i = 0; i < m_textStyle->fields.size(); ++i) {
                const auto& setting = m_textStyle->fields[i];
                const auto field = static_cast<TextStyleField>(i);
                const auto& spec = textStyleFieldSpec(field);
                if (!setting || spec.section != section) {
                    continue;
                }
                const int id = static_cast<int>(i);
                switch (spec.control) {
                case TextStyleControl::Toggle: toggleRow(rows, spec.label, setting->number != 0., Action::LayoutPick, id); break;
                case TextStyleControl::Choice: rows.push_back({ spec.label, textStyleChoice(field, setting->number), Action::LayoutPick, id }); break;
                case TextStyleControl::Text: rows.push_back({ spec.label, setting->text, Action::LayoutText, id }); break;
                case TextStyleControl::Number:
                    rows.push_back({ spec.label, number(setting->number), Action::LayoutAdjust, id + 1, Control::Step });
                    break;
                }
            }
        }
        break;
    }

    painter.fillRect(screen, Color(17, 17, 50, 85));
    buttons.clear();
    buttons.push_back({ screen, Action::BlockInput });
    windowTheme::frame(painter, panel);
    const double left = panel.left() + 10., right = panel.right() - 10.;
    String heading(title(m_kind));
    if (m_kind == LayoutDialogKind::Measure) {
        heading += u"  ·  " + String::number(m_measure.number);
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
        case DrumPage::Glyphs: heading = TConv::translatedUserName(m_drumHeadDuration) + u" notehead"; break;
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
            heading = it->name;
        }
    }
    label(painter, RectF(left + 3., panel.top() + 11., right - left - 6., 25.), heading, 17, Color("#111132"));
    double body = panel.top() + 38.;
    const double footer = panel.bottom() - 40.;
    if (!tabs.empty()) {
        const double tabWidth = (right - left) / tabs.size();
        for (size_t i = 0; i < tabs.size(); ++i) {
            textButton(painter, buttons, RectF(left + i * tabWidth, body, tabWidth - 1., 27.), tabs[i], Action::LayoutTab,
                       static_cast<int>(i), m_tab == static_cast<int>(i), m_kind != LayoutDialogKind::Elements || propertyTabsEnabled[i]);
        }
        body += 29.;
    }
    constexpr double rowHeight = 31.;
    const int capacity = std::max(1, static_cast<int>((footer - body - 2.) / rowHeight));
    const int lastPage = std::max(0, (static_cast<int>(rows.size()) - 1) / capacity);
    m_firstPage = std::clamp(m_firstPage, 0, lastPage);
    const double column = right - left;
    for (int i = 0; i < capacity && m_firstPage * capacity + i < static_cast<int>(rows.size()); ++i) {
        const Row& row = rows[m_firstPage * capacity + i];
        const double y = body + i * rowHeight;
        const RectF area(left, y, column, rowHeight - 2.);
        if (row.control == Control::Step) {
            const double valueWidth = std::min(108., column * .29);
            const double step = right - valueWidth - 60.;
            label(painter, area.adjusted(7., 0., step - right - 3., 0.), row.label, 13, Color("#111132"));
            textButton(painter, buttons, RectF(step, y, 28., rowHeight - 2.), u"−", row.action, -row.id, false, row.enabled);
            label(painter, RectF(step + 28., y, valueWidth, rowHeight - 2.), row.value, 13, Color("#365DB6"), AlignCenter);
            textButton(painter, buttons, RectF(right - 30., y, 29., rowHeight - 2.), u"+", row.action, row.id, false, row.enabled);
        } else {
            const double split = left + column * .57;
            const bool hasGlyph = row.glyph != SymId::noSym;
            if (hasGlyph) {
                score.paintEngravingSymbol(painter, row.glyph, RectF(left + 6., y + 4., 25., rowHeight - 10.));
            }
            label(painter, area.adjusted(hasGlyph ? 38. : 7., 0., split - right, 0.), row.label, 13, Color("#111132"));
            textButton(painter, buttons, RectF(split, y, right - split, rowHeight - 2.), row.value, row.action, row.id,
                       row.control == Control::Toggle && row.value == u"On", row.enabled);
            if (row.enabled) {
                buttons.push_back({ area.adjusted(0., 0., split - right, 0.), row.action, row.id });
            }
        }
        painter.fillRect(RectF(left, y + rowHeight - 1., column, 1.), Color("#DDE1E8"));
    }
    if (lastPage > 0) {
        textButton(painter, buttons, RectF(left, footer + 5., 30., 29.), u"‹", Action::LayoutMore, -1, false, m_firstPage > 0);
        textButton(painter, buttons, RectF(left + 32., footer + 5., 30., 29.), u"›", Action::LayoutMore, 1, false, m_firstPage < lastPage);
        label(painter, RectF(left + 66., footer + 5., 54., 29.), String(u"%1/%2").arg(m_firstPage + 1, lastPage + 1), 11, Color("#536073"));
    }
    if (!m_error.empty()) {
        label(painter, RectF(left + (lastPage > 0 ? 105. : 0.), footer + 5., column - (lastPage > 0 ? 245. : 140.), 29.),
              m_error, 11, Color("#9E3434"));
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
        m_firstPage = 0;
        return;
    }
    if (action == Action::LayoutMore) {
        m_firstPage = std::max(0, m_firstPage + argument);
        return;
    }
    if (action == Action::LayoutReset) {
        if (m_kind == LayoutDialogKind::Style) {
            m_style = score.layoutStyle(true);
        } else if (m_textStyle) {
            m_textStyle = score.textStyleSettings(m_textStyle->id, true);
        }
        return;
    }
    const bool adjust = action == Action::LayoutAdjust;
    const int sign = argument < 0 ? -1 : 1;
    const int id = adjust ? std::abs(argument) - 1 : argument;
    switch (m_kind) {
    case LayoutDialogKind::Page:
        if (adjust) {
            if (id == static_cast<int>(std::size(pageFields))) {
                m_page.firstPage = std::clamp(m_page.firstPage + sign, 1, 9999);
            } else {
                const auto& spec = pageFields[id];
                auto& value = m_page.*(spec.member);
                value = std::clamp(value + sign * spec.step, spec.minimum, spec.maximum);
            }
        } else if (id == 0) {
            const auto index = paperIndex(m_page);
            const auto& paper = papers[index == std::size(papers) ? 1 : (index + 1) % std::size(papers)];
            const bool portrait = m_page.width <= m_page.height;
            m_page.width = portrait ? paper.width : paper.height;
            m_page.height = portrait ? paper.height : paper.width;
        } else if (id == 1) {
            std::swap(m_page.width, m_page.height);
        } else {
            m_page.twoSided = !m_page.twoSided;
        }
        break;
    case LayoutDialogKind::Style: {
        const auto& spec = styleFieldSpec(static_cast<StyleField>(id));
        auto& setting = m_style[id];
        if (adjust) {
            setting.number = std::clamp(setting.number + sign * spec.step, spec.minimum, spec.maximum);
        } else if (spec.kind == StyleKind::Toggle) {
            setting.number = setting.number == 0.;
        } else if (spec.kind == StyleKind::MusicFont) {
            const auto font = std::find_if(std::begin(engravingFonts), std::end(engravingFonts), [&](const char16_t* name) {
                return setting.text == name;
            });
            const auto next = font == std::end(engravingFonts) ? 0 : (font - std::begin(engravingFonts) + 1) % std::size(engravingFonts);
            setting.text = engravingFonts[next];
        }
        break;
    }
    case LayoutDialogKind::Measure:
        switch (id) {
        case AdjacentMeasure:
            if ((sign < 0 && m_measure.hasPrevious) || (sign > 0 && m_measure.hasNext)) {
                if (!apply(score)) {
                    break;
                }
                if (auto measure = score.selectAdjacentMeasure(m_measure.startTick, sign)) {
                    m_measure = std::move(*measure);
                    m_measureStaff = 0;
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
            score.setMeasuresPerSystem(0);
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
        case StaffScale: m_staff.scale = std::clamp(m_staff.scale + 5 * sign, 25., 250.); break;
        case StaffDistance: m_staff.extraDistance = std::clamp(m_staff.extraDistance + .5 * sign, 0., 30.); break;
        case StaffLines: m_staff.lines = std::clamp(m_staff.lines + sign, 1, 12); break;
        case StaffLineSpacing: m_staff.lineDistance = std::clamp(m_staff.lineDistance + .1 * sign, .25, 4.); break;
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
        if (!m_textStyle || m_tab == 0) {
            const auto& styles = scoreTextStyles();
            if (!adjust && static_cast<size_t>(id) < styles.size()) {
                if (!m_textStyle || m_textStyle->id != styles[id].id) {
                    m_textStyle = score.textStyleSettings(styles[id].id);
                }
                m_tab = 1;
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
        if (score.applyPageSettings(m_page)) {
            return true;
        }
        m_error = u"Check paper size and margins";
        return false;
    case LayoutDialogKind::Style:
        if (score.applyLayoutStyle(m_style)) {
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
    case LayoutDialogKind::Systems: return score.setMeasuresPerSystem(m_measuresPerSystem);
    case LayoutDialogKind::Staff:
        if (score.applyStaffSettings(m_staff, m_staffPreset)) {
            return true;
        }
        m_error = u"Check the staff settings";
        return false;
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
        if (score.applyTextStyle(*m_textStyle)) {
            return true;
        }
        m_error = u"Check the style values";
        return false;
    }
    return false;
}
}
