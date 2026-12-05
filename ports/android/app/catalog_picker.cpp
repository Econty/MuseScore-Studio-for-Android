// SPDX-License-Identifier: GPL-3.0-only
#include "window_theme.h"
#include "catalog_picker.h"

#include <algorithm>
#include <cmath>

namespace muse::android {
using namespace draw;

namespace {
constexpr double rowHeight = 30.;
}

RectF drawScoreMetadata(Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
                        const ScoreMetadata& metadata, bool newScore, double offset)
{
    painter.fillRect(screen, Color(17, 17, 50, 85));
    buttons.clear();
    buttons.push_back({ screen, Action::BlockInput });
    const double width = std::min(650., screen.width() - 20.);
    const double height = std::min(294., screen.height() - 12.);
    const RectF panel(screen.center().x() - width / 2., screen.center().y() - height / 2. + offset, width, height);
    windowTheme::frame(painter, panel);
    const double left = panel.left() + 12., right = panel.right() - 12.;
    label(painter, RectF(left, panel.top() + 12., right - left, 25.),
          newScore ? u"Score details" : u"Project Properties", 17, Color("#111132"));
    constexpr double gap = 10.;
    const double column = (right - left - gap) / 2.;
    const double row = std::min(48., (height - 81.) / 4.);
    const bool compact = row < 38.;
    for (size_t i = 0; i < std::size(scoreMetadataFields); ++i) {
        const auto& field = scoreMetadataFields[i];
        const double x = left + (i % 2) * (column + gap);
        const double y = panel.top() + 39. + (i / 2) * row;
        const auto& value = metadata.*(field.value);
        const double caption = compact ? std::min(72., column * .45) : 0.;
        const RectF fieldRect(x + caption, y + (compact ? 1. : 14.), column - caption, row - (compact ? 2. : 15.));
        label(painter, RectF(x + 3., y, (compact ? caption : column) - 6., compact ? row : 15.), field.label, 11, Color("#435168"));
        painter.fillRect(fieldRect, Color::WHITE);
        painter.save();
        painter.setClipRect(fieldRect);
        label(painter, fieldRect.adjusted(6., 0., -4., 0.), value.empty() ? String(u"Edit…") : value, 13,
              value.empty() ? Color("#536073") : Color("#111132"));
        painter.restore();
        buttons.push_back({ RectF(x, y, column, row - 1.), Action::MetadataField, static_cast<int>(i) });
    }
    const double bottom = panel.bottom() - 35.;
    textButton(painter, buttons, RectF(left, bottom, 82., 29.), newScore ? u"Back" : u"Cancel",
               newScore ? Action::CatalogDetailsBack : Action::ProjectPropertiesCancel);
    if (newScore) {
        textButton(painter, buttons, RectF(left + 86., bottom, 82., 29.), u"Cancel", Action::CatalogCancel);
    }
    textButton(painter, buttons, RectF(right - 88., bottom, 88., 29.), newScore ? u"Create" : u"Apply",
               newScore ? Action::CatalogDone : Action::ProjectPropertiesSave, 0, true);
    return panel;
}

void CatalogPicker::open(Mode mode)
{
    m_mode = mode;
    m_template.reset();
    m_instruments.clear();
    m_showSettings = false;
    m_showDetails = false;
    m_settings = {};
    m_metadata = {};
    selectTab(false);
}

void CatalogPicker::close()
{
    m_mode = Mode::Closed;
    m_showDetails = false;
    m_lists = {};
}

const std::vector<CatalogEntry>& CatalogPicker::entries() const
{
    return m_templates ? scoreTemplates() : instrumentCatalog();
}

void CatalogPicker::selectTab(bool templates)
{
    m_templates = templates;
    m_groups.clear();
    const auto& items = entries();
    for (size_t index = 0; index < items.size(); ++index) {
        if (m_groups.empty() || m_groups.back().name != items[index].group) {
            m_groups.push_back({ items[index].group, index, 0 });
        }
        ++m_groups.back().count;
    }
    m_group = 0;
    if (m_templates && m_template) {
        const auto group = std::find_if(m_groups.begin(), m_groups.end(), [&](const Group& candidate) {
            return *m_template >= candidate.first && *m_template - candidate.first < candidate.count;
        });
        if (group != m_groups.end()) {
            m_group = static_cast<size_t>(group - m_groups.begin());
        }
    }
    m_scroll = {};
}

bool CatalogPicker::canFinish() const
{
    return isOpen() && (m_templates ? m_template.has_value() : !m_instruments.empty());
}

Action CatalogPicker::nextAction() const
{
    if (addingInstruments() || m_showDetails) {
        return Action::CatalogDone;
    }
    return m_showSettings || m_templates ? Action::CatalogDetails : Action::CatalogSettings;
}

bool CatalogPicker::activate(Action action, int argument)
{
    const size_t index = static_cast<size_t>(argument);
    switch (action) {
    case Action::CatalogInstruments: selectTab(false); return true;
    case Action::CatalogTemplates: if (!addingInstruments()) { selectTab(true); } return true;
    case Action::CatalogGroup:
        if (index < m_groups.size()) {
            m_group = index;
            m_scroll[1] = 0.;
        }
        return true;
    case Action::CatalogEntry:
        if (index < entries().size()) {
            if (m_templates) {
                m_template = index;
            } else {
                m_instruments.push_back(index);
                m_scroll[2] = m_instruments.size() * rowHeight;
            }
        }
        return true;
    case Action::CatalogRemove:
        if (index < m_instruments.size()) {
            m_instruments.erase(m_instruments.begin() + index);
        }
        return true;
    case Action::CatalogSettings: m_showSettings = argument != 0; return true;
    case Action::CatalogDetails: m_showDetails = canFinish() && !addingInstruments(); return true;
    case Action::CatalogDetailsBack: m_showDetails = false; return true;
    case Action::CatalogMeasures: m_settings.measures = std::clamp(m_settings.measures + argument, 1, 256); return true;
    case Action::CatalogBeats:
        m_settings.numerator = std::clamp(m_settings.numerator + argument, 1, 32);
        m_settings.pickupBeats = std::min(m_settings.pickupBeats, m_settings.numerator - 1);
        return true;
    case Action::CatalogBeatUnit:
        m_settings.denominator = std::clamp(argument > 0 ? m_settings.denominator * 2 : m_settings.denominator / 2, 1, 32);
        return true;
    case Action::CatalogKey: m_settings.keyFifths = std::clamp(m_settings.keyFifths + argument, -7, 7); return true;
    case Action::CatalogPickup:
        m_settings.pickupBeats = std::clamp(m_settings.pickupBeats + argument, 0, m_settings.numerator - 1);
        return true;
    case Action::CatalogTempo:
        if (m_settings.bpm == 0) {
            m_settings.bpm = 120;
        } else {
            m_settings.bpm = m_settings.bpm + argument < 20 ? 0 : std::min(m_settings.bpm + argument, 300);
        }
        return true;
    case Action::CatalogCancel: close(); return true;
    case Action::BlockInput: return true;
    default: return false;
    }
}

bool CatalogPicker::scroll(const PointF& origin, double delta)
{
    if (!isOpen()) {
        return false;
    }
    for (size_t i = 0; i < m_lists.size(); ++i) {
        if (m_lists[i].isValid() && m_lists[i].contains(origin)) {
            m_scroll[i] = std::clamp(m_scroll[i] + delta, 0., m_scrollMax[i]);
            return true;
        }
    }
    return false;
}

RectF CatalogPicker::paint(Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen, double offset)
{
    if (!isOpen()) {
        return {};
    }
    if (m_showDetails) {
        m_lists = {};
        return drawScoreMetadata(painter, buttons, screen, m_metadata, true, offset);
    }
    painter.fillRect(screen, Color(17, 17, 50, 85));
    buttons.clear();
    buttons.push_back({ screen, Action::BlockInput });
    const RectF dialog = screen.adjusted(12., 8., -12., -8.).translated(0., offset);
    painter.fillRect(dialog, Color("#F5F5F6"));
    const double left = dialog.left() + 10.;
    const double right = dialog.right() - 10.;
    const double top = dialog.top();
    const double footer = dialog.bottom() - 38.;
    label(painter, RectF(left, top, right - left, 30.),
          addingInstruments() ? u"Add instruments" : u"New score", 18, Color("#111132"));

    if (m_showSettings) {
        m_lists = {};
        const double width = (right - left) / 2.;
        const double height = std::min(60., (footer - top - 33.) / 3.);
        auto step = [&](size_t index, const String& name, const String& value, Action action, bool down, bool up) {
            const double x = left + (index % 2) * width;
            const double y = top + 32. + (index / 2) * height;
            const double row = height / 2.;
            label(painter, RectF(x + 4., y, width - 10., row), name, 13, Color("#111132"));
            textButton(painter, buttons, RectF(x, y + row, 33., row), u"−", action, -1, false, down);
            label(painter, RectF(x + 35., y + row, width - 76., row), value, 14, Color("#111132"), AlignCenter);
            textButton(painter, buttons, RectF(x + width - 38., y + row, 33., row), u"+", action, 1, false, up);
        };
        const auto& s = m_settings;
        constexpr const char16_t* keys[] { u"C♭ major", u"G♭ major", u"D♭ major", u"A♭ major", u"E♭ major", u"B♭ major",
                                            u"F major", u"C major", u"G major", u"D major", u"A major", u"E major",
                                            u"B major", u"F♯ major", u"C♯ major" };
        step(0, u"Number of measures", String::number(s.measures), Action::CatalogMeasures, s.measures > 1, s.measures < 256);
        step(1, u"Key signature", keys[s.keyFifths + 7], Action::CatalogKey, s.keyFifths > -7, s.keyFifths < 7);
        step(2, u"Beats per measure", String::number(s.numerator), Action::CatalogBeats, s.numerator > 1, s.numerator < 32);
        step(3, u"Beat unit", String(u"1/") + String::number(s.denominator), Action::CatalogBeatUnit, s.denominator > 1,
             s.denominator < 32);
        step(4, u"Pickup measure (beats)", s.pickupBeats ? String::number(s.pickupBeats) : String(u"None"),
             Action::CatalogPickup, s.pickupBeats > 0, s.pickupBeats < s.numerator - 1);
        step(5, u"Tempo (quarter notes per minute)", s.bpm ? String::number(s.bpm) : String(u"None"),
             Action::CatalogTempo, s.bpm > 0, s.bpm < 300);
        textButton(painter, buttons, RectF(right - 214., footer, 67., 31.), u"Cancel", Action::CatalogCancel);
        textButton(painter, buttons, RectF(right - 142., footer, 67., 31.), u"Back", Action::CatalogSettings);
        textButton(painter, buttons, RectF(right - 70., footer, 70., 31.), u"Next", Action::CatalogDetails, 0, true);
        return dialog;
    }

    const double tabs = top + 31.;
    double listTop = top + 58.;
    if (!addingInstruments()) {
        textButton(painter, buttons, RectF(left, tabs, 133., 27.), u"Choose instruments",
                   Action::CatalogInstruments, 0, !m_templates);
        textButton(painter, buttons, RectF(left + 137., tabs, 127., 27.), u"Choose template",
                   Action::CatalogTemplates, 0, m_templates);
        listTop += 30.;
    }
    const double groupWidth = std::min(206., (right - left) * .26);
    const double selectedWidth = m_templates ? 0. : (right - left - groupWidth) * .46;
    const double itemLeft = left + groupWidth + 5.;
    const double selectedLeft = right - selectedWidth;
    const double listHeight = std::max(0., footer - listTop - 5.);
    m_lists = { RectF(left, listTop, groupWidth, listHeight),
                RectF(itemLeft, listTop, selectedLeft - itemLeft - (m_templates ? 0. : 5.), listHeight),
                RectF(selectedLeft, listTop, selectedWidth, listHeight) };

    const double titleY = listTop - 28.;
    label(painter, RectF(left + 5., titleY, groupWidth - 5., 28.), u"Categories", 13, Color("#111132"));
    label(painter, RectF(itemLeft + 5., titleY, m_lists[1].width() - 5., 28.),
          m_templates ? u"Templates" : u"Instruments", 13, Color("#111132"));
    if (!m_templates) {
        label(painter, RectF(selectedLeft + 5., titleY, selectedWidth - 5., 28.), u"Your score", 13, Color("#111132"));
    }

    auto paintList = [&](size_t column, size_t count, const auto& paintRow) {
        const RectF& list = m_lists[column];
        if (!list.isValid()) {
            return;
        }
        painter.fillRect(list, Color::WHITE);
        m_scrollMax[column] = std::max(0., count * rowHeight - list.height());
        m_scroll[column] = std::clamp(m_scroll[column], 0., m_scrollMax[column]);
        const size_t first = static_cast<size_t>(m_scroll[column] / rowHeight);
        painter.save();
        painter.setClipRect(list);
        for (size_t i = first; i < count; ++i) {
            const double y = list.top() + i * rowHeight - m_scroll[column];
            if (y >= list.bottom()) {
                break;
            }
            paintRow(i, RectF(list.left(), y, list.width(), rowHeight), list);
        }
        painter.restore();
    };

    paintList(0, m_groups.size(), [&](size_t i, const RectF& row, const RectF& list) {
        textButton(painter, buttons, row, m_groups[i].name, Action::CatalogGroup, int(i), i == m_group, true, true, list);
    });
    if (!m_groups.empty()) {
        const auto& group = m_groups[m_group];
        paintList(1, group.count, [&](size_t i, const RectF& row, const RectF& list) {
            const size_t index = i + group.first;
            textButton(painter, buttons, row, entries()[index].name, Action::CatalogEntry, int(index),
                       m_templates && m_template == index, true, true, list);
        });
    }
    if (!m_templates) {
        paintList(2, m_instruments.size(), [&](size_t i, const RectF& row, const RectF& list) {
            const RectF name(row.left() + 7., row.top(), row.width() - 31., row.height());
            painter.save();
            painter.setClipRect(name.intersected(list));
            label(painter, name, instrumentCatalog()[m_instruments[i]].name, 13, Color("#111132"));
            painter.restore();
            textButton(painter, buttons, RectF(row.right() - 28., row.top(), 28., row.height()),
                       u"×", Action::CatalogRemove, int(i), false, true, false, list);
        });
    }

    textButton(painter, buttons, RectF(right - 142., footer, 67., 31.), u"Cancel", Action::CatalogCancel);
    textButton(painter, buttons, RectF(right - 70., footer, 70., 31.), addingInstruments() ? u"Add" : u"Next",
               nextAction(), 1, canFinish(), canFinish());
    return dialog;
}
}
