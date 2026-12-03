// SPDX-License-Identifier: GPL-3.0-only
#include "layout_dialog.h"

#include <algorithm>
#include <cmath>

#include "score_session.h"

namespace muse::android {
namespace {
using namespace draw;

enum class Control { Step, Toggle, Pick };
struct Row {
    String label;
    String value;
    Action action;
    int id = 0;
    Control control = Control::Pick;
    bool enabled = true;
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
    m_staff(score.staffSettings().value_or(StaffSettings{})), m_harp(score.harpPedals().value_or(std::array<int, 7>{})),
    m_strings(score.stringTuningSettings().value_or(StringTuningSettings{}))
{
    m_transpose.interval = 4;
    if (kind == LayoutDialogKind::Elements) {
        readElementProperties(score);
    }
}

void LayoutDialog::readElementProperties(const ScoreSession& score)
{
    for (size_t index = 0; index < m_itemProperties.size(); ++index) {
        m_itemProperties[index] = score.itemProperty(static_cast<ItemProperty>(index));
    }
}

RectF LayoutDialog::paint(Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
                          double offset, const ScoreSession& score)
{
    const std::array<const char16_t*, 2> pageTabs { u"Paper", u"Margins" };
    const std::array<const char16_t*, 4> styleTabs { u"Spacing", u"Numbers", u"Header / Footer", u"Text" };
    const std::span<const char16_t* const> tabs = m_kind == LayoutDialogKind::Page ? std::span<const char16_t* const>(pageTabs)
                                                : m_kind == LayoutDialogKind::Style ? std::span<const char16_t* const>(styleTabs)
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
        constexpr StyleField first[] { StyleField::StaffDistance, StyleField::PageNumbers, StyleField::Header,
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
        rows.push_back({ u"Layout stretch", number(m_measure.stretch), Action::LayoutAdjust, 1, Control::Step });
        rows.push_back({ u"Measure number", measureNumbers[static_cast<size_t>(m_measure.numbering)], Action::LayoutPick, 0 });
        toggleRow(rows, u"Exclude from numbering", m_measure.excludeFromNumbering, Action::LayoutPick, 1);
        toggleRow(rows, u"Break multi-measure rest", m_measure.breakMultiRest, Action::LayoutPick, 2);
        if (m_measure.repeatEnd) {
            rows.push_back({ u"Repeat count", String::number(m_measure.repeatCount), Action::LayoutAdjust, 2, Control::Step });
        }
        break;
    case LayoutDialogKind::Elements: {
        constexpr const char16_t* names[] { u"Visibility", u"Automatic placement", u"Horizontal offset (sp)", u"Vertical offset (sp)",
                                           u"Minimum distance (sp)", u"Color", u"Play", u"Small", u"Leading space (sp)", u"Font size (pt)",
                                           u"Dynamic velocity", u"Velocity change", u"Capo fret", u"Tuplet number", u"Tuplet bracket" };
        for (size_t index = 0; index < std::size(names); ++index) {
            const auto prop = static_cast<ItemProperty>(index);
            const auto value = m_itemProperties[index];
            if (!value.supported) {
                continue;
            }
            const bool stepper = prop == ItemProperty::OffsetX || prop == ItemProperty::OffsetY || prop == ItemProperty::MinimumDistance
                                 || (prop >= ItemProperty::LeadingSpace && prop <= ItemProperty::CapoFret);
            String display = stepper ? number(value.number) : prop == ItemProperty::Visible
                             ? String(value.number != 0. ? u"Visible" : u"Hidden") : String(onOff(value.number != 0.));
            if (prop == ItemProperty::Color) {
                const auto color = std::find(std::begin(colors), std::end(colors), static_cast<unsigned>(value.number));
                display = color == std::end(colors) ? String(u"Custom") : String::fromAscii(colorNames[color - std::begin(colors)]);
            }
            if (prop == ItemProperty::TupletNumber || prop == ItemProperty::TupletBracket) {
                constexpr const char16_t* numberOptions[] { u"Number", u"Ratio", u"None" };
                constexpr const char16_t* bracketOptions[] { u"Auto", u"Show", u"Hide" };
                const auto choice = std::clamp(static_cast<int>(value.number), 0, 2);
                display = prop == ItemProperty::TupletNumber ? numberOptions[choice] : bracketOptions[choice];
            }
            rows.push_back({ names[index], value.mixed ? String(u"Mixed") : display,
                             stepper ? Action::LayoutAdjust : Action::LayoutPick, static_cast<int>(index) + (stepper ? 1 : 0),
                             stepper ? Control::Step : Control::Pick });
        }
        rows.push_back({ u"Reset selected properties", u"Reset", Action::LayoutPick, static_cast<int>(ItemProperty::Reset) });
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
    case LayoutDialogKind::Transpose:
        rows.push_back({ u"Transpose", m_transpose.byKey ? u"To key" : u"By interval", Action::LayoutPick, 0 });
        rows.push_back({ u"Direction", directions[m_transpose.direction], Action::LayoutPick, 1 });
        rows.push_back({ m_transpose.byKey ? u"Target key" : u"Interval",
                         m_transpose.byKey ? keys[m_transpose.fifths + 7] : intervals[m_transpose.interval],
                         Action::LayoutAdjust, 1, Control::Step });
        toggleRow(rows, u"Transpose key signatures", m_transpose.keys, Action::LayoutPick, 2);
        toggleRow(rows, u"Transpose chord symbols", m_transpose.chords, Action::LayoutPick, 3);
        toggleRow(rows, u"Allow double sharps / flats", m_transpose.doubleAccidentals, Action::LayoutPick, 4);
        break;
    case LayoutDialogKind::Staff:
        rows.push_back({ u"Scale (%)", number(m_staff.scale), Action::LayoutAdjust, 1, Control::Step });
        rows.push_back({ u"Extra distance (sp)", number(m_staff.extraDistance), Action::LayoutAdjust, 2, Control::Step });
        toggleRow(rows, u"Small staff", m_staff.small, Action::LayoutPick, 0);
        toggleRow(rows, u"Hide staff lines", m_staff.invisible, Action::LayoutPick, 1);
        toggleRow(rows, u"Extend barlines to next staff", m_staff.spanBarlines, Action::LayoutPick, 2);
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
    }

    painter.fillRect(screen, Color(17, 17, 50, 85));
    buttons.clear();
    buttons.push_back({ screen, Action::BlockInput });
    const double width = std::min(552., screen.width() - 18.);
    const double height = std::min(394., screen.height() - 12.);
    const RectF panel(screen.center().x() - width / 2., screen.center().y() - height / 2. + offset, width, height);
    painter.fillRect(panel, Color("#F5F5F6"));
    const double left = panel.left() + 10., right = panel.right() - 10.;
    String heading(title(m_kind));
    if (m_kind == LayoutDialogKind::Measure) {
        heading += u"  ·  " + String::number(m_measure.number);
    } else if (m_kind == LayoutDialogKind::Staff) {
        heading += u"  ·  " + String::number(m_staff.number);
    }
    label(painter, RectF(left + 3., panel.top() + 11., right - left - 6., 25.), heading, 17, Color("#111132"));
    double body = panel.top() + 38.;
    const double footer = panel.bottom() - 40.;
    if (!tabs.empty()) {
        const double tabWidth = (right - left) / tabs.size();
        for (size_t i = 0; i < tabs.size(); ++i) {
            textButton(painter, buttons, RectF(left + i * tabWidth, body, tabWidth - 1., 27.), tabs[i], Action::LayoutTab,
                       static_cast<int>(i), m_tab == static_cast<int>(i));
        }
        body += 29.;
    }
    constexpr double rowHeight = 31.;
    const int capacity = std::max(1, static_cast<int>((footer - body - 2.) / rowHeight));
    const int lastPage = (static_cast<int>(rows.size()) - 1) / capacity;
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
            label(painter, area.adjusted(7., 0., split - right, 0.), row.label, 13, Color("#111132"));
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
    } else if (m_kind == LayoutDialogKind::Style) {
        textButton(painter, buttons, RectF(left + (lastPage > 0 ? 105. : 0.), footer + 5., 60., 29.), u"Reset", Action::LayoutReset);
    }
    const bool done = m_kind == LayoutDialogKind::Elements;
    if (!done) {
        textButton(painter, buttons, RectF(right - 142., footer + 5., 67., 29.), u"Cancel", Action::LayoutCancel);
    }
    textButton(painter, buttons, RectF(right - 70., footer + 5., 70., 29.), done ? u"Done" : u"Apply", Action::LayoutApply, 0, true);
    return panel;
}

void LayoutDialog::change(Action action, int argument, ScoreSession& score)
{
    m_error.clear();
    if (action == Action::LayoutTab) {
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
            setting.text = setting.text == u"Leland" ? u"Bravura" : u"Leland";
        }
        break;
    }
    case LayoutDialogKind::Measure:
        if (adjust) {
            if (id == 0) {
                m_measure.stretch = std::clamp(m_measure.stretch + .1 * sign, 0., 20.);
            } else {
                m_measure.repeatCount = std::clamp(m_measure.repeatCount + sign, 2, 99);
            }
        } else if (id == 0) {
            m_measure.numbering = static_cast<MeasureNumber>((static_cast<int>(m_measure.numbering) + 1) % 3);
        } else if (id == 1) {
            m_measure.excludeFromNumbering = !m_measure.excludeFromNumbering;
        } else {
            m_measure.breakMultiRest = !m_measure.breakMultiRest;
        }
        break;
    case LayoutDialogKind::Elements: {
        const auto property = static_cast<ItemProperty>(id);
        double delta = property >= ItemProperty::FontSize && property <= ItemProperty::CapoFret ? sign : sign * .25;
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
        } else {
            m_transpose.doubleAccidentals = !m_transpose.doubleAccidentals;
        }
        break;
    case LayoutDialogKind::Staff:
        if (adjust) {
            if (id == 0) {
                m_staff.scale = std::clamp(m_staff.scale + 5 * sign, 25., 250.);
            } else {
                m_staff.extraDistance = std::clamp(m_staff.extraDistance + .5 * sign, 0., 30.);
            }
        } else if (id == 0) {
            m_staff.small = !m_staff.small;
        } else if (id == 1) {
            m_staff.invisible = !m_staff.invisible;
        } else {
            m_staff.spanBarlines = !m_staff.spanBarlines;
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
    case LayoutDialogKind::Measure: return score.applyMeasureSettings(m_measure);
    case LayoutDialogKind::Elements: return true;
    case LayoutDialogKind::Systems: return score.setMeasuresPerSystem(m_measuresPerSystem);
    case LayoutDialogKind::Staff: return score.applyStaffSettings(m_staff);
    case LayoutDialogKind::Harp: return score.applyHarpPedals(m_harp);
    case LayoutDialogKind::Strings: return score.applyStringTuningSettings(m_strings);
    case LayoutDialogKind::Transpose:
        if (score.transposeScore(m_transpose)) {
            return true;
        }
        m_error = u"Some notes are out of range";
        return false;
    }
    return false;
}
}
