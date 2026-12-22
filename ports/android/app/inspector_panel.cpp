// SPDX-License-Identifier: GPL-3.0-only
// Adapted from src/inspector/qml/MuseScore/Inspector (MuseScore Limited and contributors).
#include "inspector_panel.h"

#include <algorithm>
#include "draw/fontmetrics.h"
#include "draw/types/fontstypes.h"
#include "interface_preferences.h"
#include "layout_dialog.h"
#include "score_session.h"
#include "window_theme.h"

namespace muse::android {
namespace {
using namespace draw;
using Icon = ui::IconCode::Code;
using Field = ItemProperty;
using Control = ItemPropertyControl;

// InspectorForm.qml uses 12 px margins and section spacing. Lay out once before
// painting so closing a section at the bottom also clamps its hit rectangles.
struct Cell {
    enum Kind { TabLabel, Glyph, Paint, Header, Check, Eye, Button, Caption, Value, Swatch, Symbol };
    RectF bounds;
    String text;
    Action action;
    int argument;
    Kind kind;
    bool active;
    bool enabled;
    bool mixed;
    Icon icon;
    String glyph {};
};

void drawCell(Painter& painter, std::vector<EditorButton>& buttons, const RectF& panel, const Cell& cell, double scroll)
{
    using namespace windowTheme;
    const RectF rect = cell.bounds.translated(0., -scroll);
    const auto hit = rect.intersected(panel);
    if (!hit.isValid()) {
        return;
    }
    if (cell.enabled && cell.kind != Cell::Caption) {
        buttons.push_back({ hit, cell.action, cell.argument, cell.text, cell.active });
    }
    auto area = rect;
    auto icon = cell.icon;
    bool centered = false;
    switch (cell.kind) {
    case Cell::Paint:
        painter.fillRect(rect, Color((cell.argument >> 16) & 255, (cell.argument >> 8) & 255, cell.argument & 255));
        if (cell.active) {
            painter.fillRect(rect.adjusted(0., rect.height() - 3., 0., 0.), accent);
        }
        return;
    case Cell::Glyph: {
        painter.fillRect(rect, cell.active ? Color("#B5D9F7") : Color("#FFFFFF"));
        Font music(u"Bravura", Font::Type::MusicSymbol);
        music.setPointSizeF(32. * 72. / draw::DPI);
        painter.setFont(music);
        painter.setPen(Pen(title));
        painter.drawText(rect, AlignCenter, cell.glyph);
        return;
    }
    case Cell::TabLabel:
        if (cell.active) {
            painter.fillRect(rect.adjusted(0., rect.height() - 2., 0., 0.), accent);
        }
        centered = true;
        break;
    case Cell::Header:
        if (rect.top() > panel.top() + 16.) {
            painter.fillRect(RectF(panel.left(), rect.top() - 6., panel.width(), 1.), stroke);
        }
        icon = cell.active ? Icon::SMALL_ARROW_DOWN : Icon::SMALL_ARROW_RIGHT;
        break;
    case Cell::Check: {
        const RectF box(rect.left(), rect.center().y() - 10., 20., 20.);
        painter.fillRect(box, Color("#DBE0E6"));
        if (cell.mixed || cell.active) {
            drawEditorIcon(painter, box, cell.mixed ? Icon::MINUS : Icon::TICK, cell.enabled);
        }
        area = rect.adjusted(26., 0., 0., 0.);
        break;
    }
    case Cell::Eye:
        icon = cell.active ? Icon::EYE_OPEN : Icon::EYE_CLOSED;
        break;
    case Cell::Symbol:
    case Cell::Button:
    case Cell::Value:
    case Cell::Swatch:
        if (cell.kind == Cell::Value || cell.kind == Cell::Swatch) {
            painter.fillRect(rect, stroke);
            painter.fillRect(rect.adjusted(1., 1., -1., -1.), Color("#FFFFFF"));
        } else if (cell.action != Action::InspectorReset && cell.action != Action::InspectorSaveStyle) {
            painter.fillRect(rect, cell.active ? Color("#99C6F1") : Color("#DBE0E6"));
        }
        if (cell.action == Action::InspectorPopup && (icon == Icon::AUDIO || icon == Icon::POSITION_ARROWS)) {
            drawEditorIcon(painter, RectF(rect.left(), rect.top(), rect.width(), 25.), icon, cell.enabled);
            label(painter, rect.adjusted(0., 21., 0., -2.), cell.text, 12, cell.enabled ? title : stroke, AlignCenter);
            return;
        }
        area = rect.adjusted(4., 0., -4., 0.);
        if (cell.kind == Cell::Symbol) {
            drawEditorIcon(painter, rect, icon, cell.enabled);
            return;
        }
        centered = true;
        if (cell.kind == Cell::Swatch && !cell.mixed) {
            painter.fillRect(RectF(area.left(), rect.top() + 5., 24., rect.height() - 10.), Color::fromString(cell.text));
            area = area.adjusted(26., 0., 0., 0.);
        }
        break;
    case Cell::Caption: break;
    }
    if (icon != Icon::NONE) {
        const RectF glyph(area.left(), area.top(), 22., area.height());
        drawEditorIcon(painter, glyph, icon, cell.enabled);
        area = area.adjusted(24., 0., 0., 0.);
    }
    const auto color = cell.enabled ? title : Color("#868995");
    const auto alignment = centered ? AlignCenter : AlignVCenter;
    int size = 12;
    Font font(u"Studio UI", Font::Type::Text);
    font.setPointSizeF(size * 72. / draw::DPI);
    if (cell.kind == Cell::Header || (cell.kind == Cell::TabLabel && cell.active)) {
        font.setBold(true);
        if (FontMetrics(font).width(cell.text) <= area.width()) {
            painter.setFont(font);
            painter.setPen(Pen(color));
            painter.drawText(area, alignment, cell.text);
            return;
        }
    }
    const double advance = FontMetrics(font).width(cell.text);
    if (advance > area.width() && advance > 0.) {
        const auto text = cell.text.toStdU16String();
        auto split = text.find(u' ', text.size() / 2);
        const auto before = text.rfind(u' ', text.size() / 2);
        if (before != text.npos && (split == text.npos || split + before > text.size())) {
            split = before;
        }
        if (area.height() >= 28. && split != text.npos) {
            auto top = area.adjusted(0., 0., 0., -area.height() / 2.);
            label(painter, top, String(text.substr(0, split).c_str()), 11, color, alignment);
            label(painter, top.translated(0., top.height()), String(text.substr(split + 1).c_str()), 11, color, alignment);
            return;
        }
        size = std::max(10, int(size * area.width() / advance));
    }
    label(painter, area, cell.text, size, color, alignment);
}
}

void InspectorPanel::paint(draw::Painter& painter, std::vector<EditorButton>& buttons, const RectF& panel,
                           double& scroll, const ScoreSession& score)
{
    using namespace draw;
    const int context = score.hasRangeSelection() ? 2 : score.hasSelection() ? 1 : 0;
    const auto name = score.selectedItemName();
    if (context != m_context || name != m_selectionName) {
        m_selectionName = name;
        m_context = context;
        m_more = m_colors = false;
        m_revision.reset();
        m_popup = None;
        m_choice.reset();
        m_tab = Head;
        scroll = 0.;
    }
    std::vector<Cell> cells;
    std::vector<Cell> popupCells;
    double popupAnchor = 0.;
    const double x = panel.left() + 12., width = panel.width() - 24.;
    double y = panel.top() + 16.;
    const bool editable = score.canChangeLayout();
    auto row = [&](double h = 30.) {
        const RectF rect(x, y, width, h);
        y += h + 6.;
        return rect;
    };
    auto part = [](const RectF& rect, int i, int count) {
        const double step = (rect.width() + 4.) / count;
        return RectF(rect.left() + i * step, rect.top(), step - 4., rect.height());
    };
    auto pairRows = [&](double h = 30.) {
        // Keep touch targets readable in narrow docks and longer translations.
        if (width < (russianInterface() ? 270. : 202.)) {
            return std::array { row(h), row(h) };
        }
        const auto line = row(h);
        return std::array { part(line, 0, 2), part(line, 1, 2) };
    };
    auto add = [&](RectF rect, const String& text, Action action, int id = 0, Cell::Kind kind = Cell::Button,
                   bool active = false, bool enabled = true, bool mixed = false, Icon icon = Icon::NONE) {
        const bool rawText = action == Action::InspectorText && !mixed;
        cells.push_back({ rect, rawText ? text : uiMessage(text), action, id, kind, active, enabled, mixed, icon });
    };
    auto section = [&](Section id, const String& title) {
        if (!cells.empty()) {
            y += 10.;
        }
        add(row(30.), title, Action::InspectorSection, id, Cell::Header, !m_collapsed[id]);
        return !m_collapsed[id];
    };
    auto caption = [&](const String& text) {
        add(row(28.), text, Action::BlockInput, 0, Cell::Caption);
    };
    if (!context) {
        // ScoreDisplayInspectorView.qml and ScoreAppearanceInspectorView.qml
        if (section(Show, u"Show")) {
            auto line = pairRows();
            add(line[0], u"Invisible", Action::ShowInvisible, 0, Cell::Eye, score.showsInvisible());
            add(line[1], u"Formatting", Action::ShowUnprintable, 0, Cell::Eye, score.showsUnprintable());
            line = pairRows();
            auto mark = [&](RectF rect, const char16_t* text, ScoreDisplayMark id) {
                add(rect, text, Action::ShowScoreMarks, int(id), Cell::Eye, score.showsMark(id));
            };
            mark(line[0], u"Frames", ScoreDisplayMark::Frames);
            mark(line[1], u"Page margins", ScoreDisplayMark::PageMargins);
            mark(row(), u"Sound flags", ScoreDisplayMark::SoundFlags);
        }
        if (section(ScoreAppearance, u"Score appearance")) {
            const auto style = score.layoutStyle();
            auto toggle = [&](RectF rect, const char16_t* text, StyleField id) {
                add(rect, text, Action::InspectorStyle, int(id), Cell::Check, style[size_t(id)].number != 0., editable);
            };
            auto line = row();
            toggle(line.adjusted(0., 0., -34., 0.), u"Automatically hide all empty staves", StyleField::EmptyStaves);
            add(RectF(line.right() - 30., line.top(), 30., 30.), {}, Action::InspectorPopup, EmptyStaves, Cell::Symbol, m_popup == EmptyStaves, true, false, Icon::SETTINGS_COG);
            if (m_popup == EmptyStaves) {
                for (auto field : { StyleField::KeepFirstSystem, StyleField::SingleStaffBrackets }) {
                    toggle(row(), styleFieldSpec(field).label, field);
                }
            }
            add(row(), u"Page settings", Action::LayoutDialog, int(LayoutDialogKind::Page), Cell::Button, false, editable);
            add(row(), u"Style settings", Action::LayoutDialog, int(LayoutDialogKind::Style), Cell::Button, false, editable);
        }
    } else {
        if (!m_revision || *m_revision != score.paintRevision()) {
            m_values = score.itemProperties();
            m_revision = score.paintRevision();
        }
        const auto& values = m_values;
        auto supported = [&](Field field) { return values[size_t(field)].supported; };
        if (m_choice && !supported(*m_choice)) {
            m_choice.reset();
        }
        auto check = [&](RectF rect, Field field, const char16_t* text) {
            const auto& value = values[size_t(field)];
            add(rect, text, Action::InspectorPick, int(field), Cell::Check,
                value.supported && !value.mixed && value.number != 0., value.supported && editable, value.mixed);
        };
        auto property = [&](Field field) {
            const auto& spec = itemPropertySpec(field);
            const auto& value = values[size_t(field)];
            if (field == Field::DotPosition || field == Field::StemDirection || field == Field::BeamDirection) {
                const bool dot = field == Field::DotPosition;
                caption(dot ? u"Duration dot position" : spec.label);
                const auto line = row();
                for (int i = 0; i < 3; ++i) {
                    const int option = dot && i ? 3 - i : i;
                    const Icon icon = !i ? Icon::AUTO_TEXT : dot ? (option == 1 ? Icon::DOT_ABOVE_LINE : Icon::DOT_BELOW_LINE)
                                                               : (option == 1 ? Icon::ARROW_UP : Icon::ARROW_DOWN);
                    add(part(line, i, 3), score.itemPropertyChoice(field, option), Action::InspectorHead,
                        int(field) * 100 + option, Cell::Symbol, !value.mixed && value.number == option, editable, false, icon);
                }
                return;
            }
            if (spec.control != Control::Toggle || field == Field::NoteParentheses) {
                const auto header = row(28.);
                add(header.adjusted(0., 0., value.styled ? -58. : -30., 0.),
                    field == Field::NoteHead ? u"Notehead type" : field == Field::BeamMode ? u"Beam type" : spec.label,
                    Action::BlockInput, 0, Cell::Caption);
                if (value.styled) {
                    add(RectF(header.right() - 56., header.top(), 28., 28.), u"Save as default style for this score",
                        Action::InspectorSaveStyle, int(field), Cell::Symbol, false, editable && !value.mixed && value.modified, false, Icon::SAVE);
                }
                add(RectF(header.right() - 28., header.top(), 28., 28.), u"Reset to default",
                    Action::InspectorReset, int(field), Cell::Symbol, false,
                    editable && (value.modified || value.mixed || field == Field::BeamLeft || field == Field::BeamRight), false, Icon::UNDO);
            }
            if (field == Field::NoteHead) {
                const int columns = std::clamp(int((width - 12.) / 40.), 3, 6);
                RectF line;
                const int last = m_more ? int(spec.maximum) : std::min(int(spec.maximum), columns * 3 - 1);
                for (int i = 0; i <= last; ++i) {
                    if (i % columns == 0) {
                        line = row(40.);
                        y -= 6.;
                    }
                    const double step = width / columns;
                    add(RectF(x + (i % columns) * step, line.top(), step, 40.), score.itemPropertyChoice(field, i),
                        Action::InspectorHead, int(field) * 100 + i, Cell::Glyph, !value.mixed && value.number == i, editable);
                    cells.back().glyph = score.inspectorHeadGlyph(i);
                }
                y += 12.;
                return;
            }
            if (field == Field::NoteParentheses) {
                const auto line = row();
                for (int i = 0; i < 2; ++i) {
                    const bool active = !value.mixed && value.number == i;
                    add(part(line, i, 2), i ? u"Notehead with parentheses" : u"Normal notehead",
                        Action::InspectorParentheses, i, Cell::Symbol, active, editable, false,
                        i ? Icon::NOTE_HEAD_PARENTHESES : Icon::NOTE_HEAD);
                }
                return;
            }
            if (field == Field::BeamMode) {
                // BeamTypeSelector.qml presents six icon choices in 40 px cells.
                constexpr Icon modes[] { Icon::AUTO_TEXT, Icon::BEAM_NONE, Icon::BEAM_BREAK_LEFT,
                                         Icon::BEAM_BREAK_INNER_8TH, Icon::BEAM_BREAK_INNER_16TH, Icon::BEAM_JOIN };
                const int columns = std::clamp(int(width / 40.), 1, 6);
                RectF line;
                for (int i = 0; i < int(std::size(modes)); ++i) {
                    if (i % columns == 0) {
                        line = row(40.);
                    }
                    add(part(line, i % columns, columns), score.itemPropertyChoice(field, i), Action::InspectorBeamMode,
                        i, Cell::Symbol, !value.mixed && value.number == i, editable, false, modes[i]);
                }
                return;
            }
            if (spec.control == Control::Toggle) {
                check(row(), field, spec.label);
                return;
            }
            const String mixed = uiText(u"Mixed");
            auto line = row();
            if (spec.control == Control::Number) {
                const int step = int(field) + 1;
                add(RectF(x, line.top(), 32., 30.), u"−", Action::InspectorAdjust, -step, Cell::Button, false,
                    editable && (value.mixed || value.number > spec.minimum));
                add(line.adjusted(34., 0., -34., 0.), value.mixed ? mixed : String::number(value.number, 2),
                    Action::InspectorText, int(field), Cell::Value, false, editable);
                add(RectF(line.right() - 32., line.top(), 32., 30.), u"+", Action::InspectorAdjust, step, Cell::Button, false,
                    editable && (value.mixed || value.number < spec.maximum));
            } else if (spec.control == Control::Color) {
                add(line.adjusted(0., 0., -42., 0.), value.mixed ? mixed : value.text, Action::InspectorColor,
                    -1, Cell::Swatch, m_colors, editable, value.mixed);
                add(RectF(line.right() - 40., line.top(), 40., 30.), u"HEX", Action::InspectorText, int(field), Cell::Button, false, editable);
                if (m_colors) {
                    constexpr int palette[] = {
                        0, 0x444444, 0x888888, 0xcccccc, 0xeeeeee, 0xffffff,
                        0x990000, 0xcc4400, 0x997700, 0x006633, 0x003399, 0x660099,
                        0xff0000, 0xff8800, 0xffdd00, 0x00aa44, 0x0066ff, 0xaa00ff,
                        0xff9999, 0xffcc99, 0xffff99, 0x99ffaa, 0x99ccff, 0xdd99ff
                    };
                    for (size_t i = 0; i < std::size(palette); ++i) {
                        if (!(i % 6)) {
                            line = row();
                        }
                        add(part(line, i % 6, 6), String::number(palette[i]), Action::InspectorColor, palette[i],
                            Cell::Paint, !value.mixed && value.number == palette[i], editable);
                    }
                }
            } else if (spec.control == Control::Choice) {
                add(line, value.mixed ? mixed : score.itemPropertyChoice(field, int(value.number)),
                    Action::InspectorPick, int(field), Cell::Value, m_choice == field, editable, false, Icon::SMALL_ARROW_DOWN);
                if (m_choice == field) {
                    for (int i = int(spec.minimum); i <= spec.maximum; ++i) {
                        add(row(), score.itemPropertyChoice(field, i), Action::InspectorChoice, i, Cell::Button,
                            !value.mixed && value.number == i, editable);
                    }
                }
            } else {
                add(line, value.mixed ? mixed : value.text, Action::InspectorText, int(field),
                    spec.control == Control::Color ? Cell::Swatch : Cell::Value, false, editable, value.mixed);
            }
        };
        // Each field has one owner, including parent chord and tuplet properties.
        auto group = [](Field f) {
            if (f == Field::Visible || f == Field::Small || f == Field::Autoplace || f == Field::Play) {
                return General;
            }
            if (f >= Field::PositionLinked) {
                return Parts;
            }
            if (f == Field::TupletNumber || f == Field::TupletBracket || f == Field::TupletDirection || f == Field::TupletWidth) {
                return Tuplet;
            }
            if (f == Field::AccidentalBrackets || f == Field::AccidentalOrder) {
                return Accidental;
            }
            if ((f >= Field::NoteHead && f <= Field::StemWidth) || (f >= Field::BeamMode && f <= Field::FlagY)) {
                return Note;
            }
            switch (itemPropertySpec(f).section) {
            case ItemPropertySection::Text: return Text;
            case ItemPropertySection::Notation: return Notation;
            default: return General;
            }
        };
        std::bitset<Count> available;
        for (size_t i = 0; i < values.size(); ++i) {
            if (values[i].supported) {
                available.set(group(Field(i)));
            }
        }
        if (available[General] && section(General, u"General")) {
            auto line = pairRows(26.);
            check(line[0], Field::Visible, u"Visible");
            check(line[1], Field::Small, u"Cue size");
            line = pairRows(26.);
            check(line[0], Field::Autoplace, u"Auto-place");
            check(line[1], Field::Play, u"Play");
            line = pairRows(48.);
            for (auto popup : { Playback, Appearance }) {
                const size_t first = cells.size();
                const double previousY = y;
                bool enabled = false;
                const auto type = popup == Playback ? ItemPropertySection::Playback : ItemPropertySection::General;
                for (size_t i = 0; i < values.size(); ++i) {
                    const auto f = Field(i);
                    if (!values[i].supported || group(f) != General || itemPropertySpec(f).section != type || f == Field::Play
                        || f == Field::Visible || f == Field::Small || f == Field::Autoplace) {
                        continue;
                    }
                    enabled = true;
                    if (m_popup == popup) {
                        property(f);
                    }
                }
                if (m_popup == popup && enabled) {
                    popupAnchor = line[popup == Playback ? 0 : 1].bottom();
                    popupCells.assign(cells.begin() + first, cells.end());
                    cells.resize(first);
                    for (auto& item : popupCells) {
                        item.bounds.translate(0., -previousY);
                    }
                    y = previousY;
                }
                add(line[popup == Playback ? 0 : 1], popup == Playback ? u"Playback" : u"Appearance",
                    Action::InspectorPopup, popup, Cell::Button, enabled && m_popup == popup, enabled, false,
                    popup == Playback ? Icon::AUDIO : Icon::POSITION_ARROWS);
            }
        }
        if (context == 2 && section(Measures, u"Measures")) {
            auto line = row();
            add(line.adjusted(0., 0., -36., 0.), u"Insert measures", Action::InspectorPopup, Insert, Cell::Button, m_popup == Insert, editable);
            add(RectF(line.right() - 32., line.top(), 32., 30.), {}, Action::MeasureEdit, int(MeasureEdit::Delete),
                Cell::Button, false, score.canEditMeasures(MeasureEdit::Delete), false, Icon::DELETE_TANK);
            if (m_popup == Insert) {
                auto insert = [&](const char16_t* text, MeasureEdit command) {
                    add(row(), text, Action::MeasureEdit, int(command), Cell::Button, false, score.canEditMeasures(command));
                };
                insert(u"After selection", MeasureEdit::InsertAfter);
                insert(u"Before selection", MeasureEdit::InsertBefore);
                insert(u"At start of score", MeasureEdit::InsertAtStart);
                insert(u"At end of score", MeasureEdit::Append);
            }
            auto command = [&](RectF rect, const char16_t* text, LayoutCommand id) {
                add(rect, text, Action::RunLayoutCommand, int(id), Cell::Button, false, score.canRunLayoutCommand(id));
            };
            caption(u"Move to system");
            line = row();
            command(part(line, 0, 2), u"Previous", LayoutCommand::PreviousSystem);
            command(part(line, 1, 2), u"Next", LayoutCommand::NextSystem);
            command(row(), score.selectedSystemsLocked() ? u"Unlock selected systems" : u"Lock selected systems", LayoutCommand::LockSelectedSystems);
            command(row(), u"Create system from selection", LayoutCommand::MakeSystem);
        }
        if (context == 2 && section(Visibility, u"Empty staves visibility")) {
            auto visibility = [&](const char16_t* title, LayoutCommand command) {
                add(row(), title, Action::RunLayoutCommand, int(command), Cell::Button, false, score.canRunLayoutCommand(command));
            };
            visibility(u"Hide empty staves", LayoutCommand::HideEmpty);
            visibility(u"Show empty staves", LayoutCommand::ShowEmpty);
            visibility(u"Reset to default", LayoutCommand::ResetEmpty);
        }
        for (auto id : { Note, Accidental, Tuplet, Notation, Text }) {
            if (!available[id]) {
                continue;
            }
            const String title = id == Text ? u"Text" : id == Note ? u"Note" : id == Accidental ? u"Accidental"
                                 : id == Tuplet ? u"Tuplet" : name.empty() || available[Note] ? String(u"Notation") : name;
            if (!section(id, title)) {
                continue;
            }
            auto tab = [](Field f) {
                if (f >= Field::BeamMode && f <= Field::BeamCross) {
                    return Beam;
                }
                return f >= Field::StemDirection && f != Field::CombineVoices ? Stem : Head;
            };
            if (id == Note) {
                std::bitset<3> enabled;
                for (size_t i = 0; i < values.size(); ++i) {
                    if (values[i].supported && group(Field(i)) == Note) {
                        enabled.set(tab(Field(i)));
                    }
                }
                if (!enabled[m_tab]) {
                    m_tab = enabled[Head] ? Head : enabled[Stem] ? Stem : Beam;
                }
                auto line = row();
                for (auto t : { Head, Stem, Beam }) {
                    add(part(line, t, 3), t == Head ? u"Head" : t == Stem ? u"Stem" : u"Beam",
                        Action::InspectorTab, t, Cell::TabLabel, m_tab == t, enabled[t]);
                }
            }
            if (id == Note && m_tab == Head) {
                for (auto f : { Field::NoteParentheses, Field::NoteHead }) {
                    if (supported(f)) {
                        property(f);
                    }
                }
                if (supported(Field::Visible)) {
                    check(row(26.), Field::Visible, u"Hide notehead");
                    cells.back().active = !cells.back().active && !cells.back().mixed;
                }
                if (supported(Field::Small)) {
                    check(row(26.), Field::Small, u"Small notehead");
                }
                if (supported(Field::DotPosition)) {
                    property(Field::DotPosition);
                }
                add(row(), m_more ? u"Show less" : u"Show more", Action::InspectorMore);
                if (m_more) {
                    for (auto f : { Field::NoteHeadScheme, Field::NoteHeadType, Field::NoteHeadSide,
                                    Field::OffsetX, Field::OffsetY, Field::CombineVoices }) {
                        if (supported(f)) {
                            property(f);
                        }
                    }
                }
                continue;
            }
            for (size_t i = 0; i < values.size(); ++i) {
                if (values[i].supported && group(Field(i)) == id && (id != Note || tab(Field(i)) == m_tab)) {
                    property(Field(i));
                }
            }
        }
        if (available[Parts] && section(Parts, u"Score and part synchronization")) {
            if (supported(Field::PositionLinked)) {
                caption(u"Synchronize with main score");
            }
            for (auto field : { Field::PositionLinked, Field::AppearanceLinked, Field::TextLinked, Field::ExcludeFromParts }) {
                if (supported(field)) {
                    check(row(), field, field == Field::ExcludeFromParts && score.activePart() ? u"Exclude from score"
                                                                                              : itemPropertySpec(field).label);
                }
            }
        }
        if (available.any()) {
            add(row(), u"Reset selected properties", Action::InspectorPick, int(Field::Reset), Cell::Button, false, editable);
        }
    }
    const double height = y + 6. - panel.top();
    if (!popupCells.empty()) {
        m_popupScroll = std::max(0., m_popupScroll + scroll - m_lastScroll);
        scroll = m_lastScroll;
    }
    scroll = std::clamp(scroll, 0., std::max(0., height - panel.height()));
    m_lastScroll = scroll;
    painter.fillRect(panel, windowTheme::background);
    const auto firstButton = buttons.size();
    for (const auto& cell : cells) {
        drawCell(painter, buttons, panel, cell, scroll);
    }
    if (!popupCells.empty()) {
        const double content = popupCells.back().bounds.bottom() + 16.;
        const double h = std::min(content, panel.height() - 12.);
        const double top = std::clamp(popupAnchor - scroll + 8., panel.top() + 6., panel.bottom() - h - 6.);
        const RectF popup(panel.left() + 4., top, panel.width() - 8., h);
        buttons.resize(firstButton);
        buttons.push_back({ panel, Action::InspectorPopup, m_popup, uiText(u"Close") });
        buttons.push_back({ popup, Action::BlockInput });
        painter.save();
        windowTheme::frame(painter, popup, true);
        painter.setClipRect(popup);
        m_popupScroll = std::clamp(m_popupScroll, 0., std::max(0., content - h));
        for (const auto& cell : popupCells) {
            drawCell(painter, buttons, popup, cell, m_popupScroll - top - 8.);
        }
        painter.restore();
    } else if (height > panel.height()) {
        const double scale = panel.height() / height;
        painter.fillRect(RectF(panel.right() - 4., panel.top() + scroll * scale, 3., panel.height() * scale), windowTheme::stroke);
    }
}

void InspectorPanel::activate(Action action, int argument, ScoreSession& score)
{
    switch (action) {
    case Action::InspectorHead:
        score.changeItemProperty(Field(argument / 100), 0., argument % 100);
        break;
    case Action::InspectorSaveStyle: score.saveItemStyle(Field(argument)); break;
    case Action::InspectorMore: m_more = !m_more; break;
    case Action::InspectorColor:
        if (argument >= 0) {
            score.changeItemProperty(Field::Color, argument);
        }
        m_colors = argument < 0 && !m_colors;
        break;
    case Action::InspectorSection: m_collapsed.flip(argument); break;
    case Action::InspectorPopup: m_popupScroll = 0.; m_colors = false; m_popup = m_popup == argument ? None : argument; break;
    case Action::InspectorTab: m_tab = argument; break;
    case Action::InspectorStyle: {
        auto style = score.layoutStyle();
        auto& setting = style[argument].number;
        setting = !setting;
        score.applyLayoutStyle(style);
        break;
    }
    case Action::InspectorAdjust: {
        const auto field = Field(std::abs(argument) - 1);
        score.changeItemProperty(field, itemPropertySpec(field).step * (argument < 0 ? -1. : 1.));
        break;
    }
    case Action::InspectorPick: {
        const auto field = Field(argument);
        if (field != Field::Reset && itemPropertySpec(field).control == Control::Choice) {
            if (m_choice != field) {
                m_choice = field;
                return;
            }
        } else {
            score.changeItemProperty(field);
        }
        break;
    }
    case Action::InspectorReset: score.resetItemProperty(Field(argument)); break;
    case Action::InspectorParentheses: score.changeItemProperty(Field::NoteParentheses, 0., argument); break;
    case Action::InspectorBeamMode:
        score.changeItemProperty(Field::BeamMode, 0., argument);
        break;
    case Action::InspectorChoice:
        if (m_choice) {
            score.changeItemProperty(*m_choice, 0., argument);
        }
        break;
    default: break;
    }
    m_choice.reset();
}
}
