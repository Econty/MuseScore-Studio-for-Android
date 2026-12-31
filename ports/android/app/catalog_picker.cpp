#include "ui_cutout_controls.h"
// SPDX-License-Identifier: GPL-3.0-only
#include "window_theme.h"
#include "form_controls.h"
#include "catalog_picker.h"
#include "list_scrollbar.h"
#include "engraving/dom/instrtemplate.h"
#include "engraving/dom/scoreorder.h"
#include "draw/types/fontstypes.h"
#include "interface_preferences.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace muse::android {
using namespace draw;
using mu::engraving::instrumentOrders;

namespace {
constexpr double rowHeight = 30.;

String translatedInstrument(const String& name)
{
    return uiInstrument(name);
}

const mu::engraving::InstrumentTemplate* instrumentAt(size_t index)
{
    static const auto templates = [] {
        std::vector<const mu::engraving::InstrumentTemplate*> result;
        for (const auto& item : instrumentCatalog()) {
            result.push_back(mu::engraving::searchTemplate(String::fromStdString(item.identifier)));
        }
        return result;
    }();
    return templates.at(index);
}

// Same trait placement as notation::formatInstrumentTitle, using the native UI locale.
String instrumentTitle(size_t index)
{
    using mu::engraving::TraitType;
    const String name = uiInstrument(instrumentCatalog()[index].name, instrumentCatalog()[index].identifier);
    const auto* item = instrumentAt(index);
    if (!item || !item->trait.isValid()) {
        return name;
    }
    const String trait = uiInstrument(item->trait.name, instrumentCatalog()[index].identifier, u"traitName");
    switch (item->trait.type) {
    case TraitType::Transposition:
        return uiOriginal(u"musescore", u"notation", u"%1 in %2", u"Transposing instrument displayed in the UI").arg(name, trait);
    case TraitType::Course: return uiOriginal(u"musescore", u"notation", u"%1 (%2)", u"String instrument displayed in the UI").arg(name, trait);
    case TraitType::Tuning: return uiOriginal(u"musescore", u"notation", u"%1 %2", u"Tuned instrument displayed in the UI").arg(trait, name);
    default: return name;
    }
}

String folded(String text)
{
    for (size_t i = 0; i < text.size(); ++i) {
        if ((text[i] >= u'А' && text[i] <= u'Я') || (text[i] >= u'A' && text[i] <= u'Z')) {
            text[i] += 32;
        } else if (text[i] == u'Ё') {
            text[i] = u'ё';
        }
    }
    return text;
}
}

RectF drawScoreMetadata(Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
                        const ScoreMetadata& metadata, bool newScore, const RectF& panel, const ScoreProjectDetails* details)
{
    painter.fillRect(screen, Color(17, 17, 50, 85));
    buttons.clear();
    buttons.push_back({ screen, Action::BlockInput });
    windowTheme::frame(painter, panel);
    const double left = panel.left() + 12., right = panel.right() - 12.;
    label(painter, RectF(left, panel.top() + 12., right - left, 25.),
          newScore ? u"Score details" : u"Project Properties", 17, Color("#111132"));
    constexpr double gap = 10.;
    const double column = (right - left - gap) / 2.;
    const double row = std::min(48., (panel.height() - 81.) / (details ? 6. : 4.));
    const bool compact = row < 38.;
    const auto drawField = [&](size_t i, const char16_t* captionText, const String& value) {
        const double y = panel.top() + 39. + (i / 2) * row;
        const std::vector<RectF> preferred={RectF(left,y,column,row-1.),RectF(left+column+gap,y,column,row-1.)};
        const auto plan=uiFitDenseRow(painter,preferred,RectF(left,y,right-left,row-1.),std::min(72.,column),28.);
        const auto cell=plan[i%2];
        if(!cell.isValid())return;
        const double x=cell.left(), cellWidth=cell.width();
        const double caption = compact ? std::min(112., cellWidth * .54) : 0.;
        const RectF fieldRect(x + caption, y + (compact ? 1. : 14.), cellWidth - caption, row - (compact ? 2. : 15.));
        const RectF captionRect(x + 3., y, (compact ? caption : cellWidth) - 6., compact ? row : 15.);
        painter.save();
        painter.setClipRect(captionRect);
        label(painter, captionRect, captionText, 11, Color("#435168"));
        painter.restore();
        drawFormField(painter,fieldRect,value.empty()?uiText(u"Edit…"):value,true,FormAffordance::Edit);
        buttons.push_back({ cell, Action::MetadataField, static_cast<int>(i) });
        buttons.back().title = uiText(captionText) + (value.empty() ? String() : u" · " + value);
    };
    for (size_t i = 0; i < std::size(scoreMetadataFields); ++i) {
        const auto& field = scoreMetadataFields[i];
        drawField(i, field.label, metadata.*(field.value));
    }
    if (details) {
        for (size_t i = 0; i < std::size(scoreProjectDetailFields); ++i) {
            const auto& field = scoreProjectDetailFields[i];
            drawField(std::size(scoreMetadataFields) + i, field.label, details->*(field.value));
        }
    }
    const double bottom = panel.bottom() - 35.;
    textButton(painter, buttons, RectF(left, bottom, 82., 29.), newScore ? u"Back" : u"Cancel",
               newScore ? Action::CatalogDetailsBack : Action::ProjectPropertiesCancel);
    if (newScore) {
        textButton(painter, buttons, RectF(left + 86., bottom, 82., 29.), u"Cancel", Action::CatalogCancel);
    } else {
        textButton(painter, buttons, RectF(left + 87., bottom, std::min(140., right - left - 180.), 29.), u"Custom fields…",
                   Action::ProjectMetadataTab);
    }
    textButton(painter, buttons, RectF(right - 88., bottom, 88., 29.), newScore ? u"Create" : u"Apply",
               newScore ? Action::CatalogDone : Action::ProjectPropertiesSave, 0, true);
    return panel;
}

void drawCustomMetadata(Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
                        const RectF& panel, const std::map<String, String>& fields, int& page)
{
    painter.fillRect(screen, Color(17, 17, 50, 85));
    buttons.clear();
    buttons.push_back({ screen, Action::BlockInput });
    windowTheme::frame(painter, panel);
    const double left = panel.left() + 12., right = panel.right() - 12.;
    label(painter, RectF(left, panel.top() + 10., right - left - 100., 29.), u"Custom fields", 17, Color("#111132"));
    textButton(painter, buttons, RectF(right - 95., panel.top() + 10., 95., 29.), u"Add field…", Action::ProjectMetadataAdd);
    const double footer = panel.bottom() - 35.;
    const double top = panel.top() + 46.;
    constexpr double row = 32.;
    const auto slots=uiFixedRows(painter,RectF(left,top,right-left,footer-top-4.),row,size_t(std::max(1,static_cast<int>((footer-top-4.)/row))),140.);
    const int rows=std::max(1,int(slots.size()));
    const int lastPage = fields.empty() ? 0 : static_cast<int>((fields.size() - 1) / rows);
    page = std::clamp(page, 0, lastPage);
    if (fields.empty()) {
        label(painter, RectF(left, top, right - left, row), u"No custom fields", 13, Color("#536073"));
    }
    const double keyWidth = (right - left - 82.) * .40;
    auto field = std::next(fields.begin(), page * rows);
    for (int i = 0; field != fields.end() && i < int(slots.size()); ++i, ++field) {
        const double y = slots[size_t(i)].top();
        const int index = page * rows + i;
        const auto adjusted=slots[size_t(i)].adjusted(0.,0.,0.,-2.);
        if(!adjusted.isValid())continue;
        const double kw=std::min(keyWidth,(adjusted.width()-78.)*.40);
        const RectF key(adjusted.left(),y,kw,row-2.);
        const RectF value(key.right()+4.,y,adjusted.right()-78.-key.right()-4.,row-2.);
        const auto keyName=field->first.empty()?uiText(u"Field name…"):field->first;
        const auto valueName=field->second.empty()?uiText(u"Edit…"):field->second;
        drawFormField(painter,key,keyName,true,FormAffordance::Edit);
        formHit(buttons,key,Action::ProjectMetadataRename,index,keyName);
        drawFormField(painter,value,valueName,true,FormAffordance::Edit);
        formHit(buttons,value,Action::ProjectMetadataValue,index,field->first+u" · "+valueName);
        textButton(painter, buttons, RectF(adjusted.right() - 74., y, 74., row - 2.), u"Remove", Action::ProjectMetadataRemove, index);
    }
    textButton(painter, buttons, RectF(left, footer, 82., 29.), u"Back", Action::ProjectMetadataTab);
    if (lastPage > 0) {
        textButton(painter, buttons, RectF(left + 88., footer, 28., 29.), u"‹", Action::ProjectMetadataPage, -1, false, page > 0);
        textButton(painter, buttons, RectF(left + 118., footer, 28., 29.), u"›", Action::ProjectMetadataPage, 1, false, page < lastPage);
        label(painter, RectF(left + 149., footer, right - left - 240., 29.), String(u"%1/%2").arg(page + 1, lastPage + 1),
              11, Color("#536073"), AlignCenter);
    }
    textButton(painter, buttons, RectF(right - 88., footer, 88., 29.), u"Apply", Action::ProjectPropertiesSave, 0, true);
}

void CatalogPicker::open(Mode mode)
{
    m_mode = mode;
    m_plan.clear();
    m_variant.clear();
    m_traitMenu.reset();
    m_existing.clear();
    m_selected.reset();
    m_highlight.reset();
    m_genreMenu = false;
    m_order = 0;
    m_chosenOrder.reset();
    m_orderMenu = false;
    m_genres = { u"All instruments" };
    m_genre = 0;
    if (addingInstruments() || pickingInstrument()) {
        for (const auto* genre : mu::engraving::instrumentGenres) {
            m_genres.push_back(genre->name);
            if (genre->id == u"common") {
                m_genre = m_genres.size() - 1;
            }
        }
    }
    m_template.reset();
    m_instruments.clear();
    m_solo.clear();
    m_query.clear();
    m_useTemplateSettings = true;
    m_filterByCategory = true;
    m_showSettings = false;
    m_showDetails = false;
    m_settings = {};
    m_metadata = {};
    selectTab(false);
}

void CatalogPicker::replaceInstrument(const String& templateId)
{
    open(Mode::PickInstrument);
    const auto& catalog = instrumentCatalog();
    const auto id = templateId.toStdString();
    for (size_t i = 0; i < m_groups.size(); ++i) {
        const auto& group = m_groups[i];
        for (size_t j = group.first; j < group.first + group.count; ++j) {
            const auto& entry = catalog[j];
            if (entry.identifier == id) {
                m_group = i;
                if (m_genre && std::find(entry.filters.begin(), entry.filters.end(), m_genres[m_genre]) == entry.filters.end()) {
                    m_genre = 0;
                }
                return;
            }
        }
    }
}

void CatalogPicker::editInstruments(std::vector<ScoreInstrument> existing, size_t order)
{
    open(Mode::AddInstruments);
    m_existing = std::move(existing);
    m_order = order <= instrumentOrders.size() ? order : 0;
    for (const auto& part : m_existing) {
        m_plan.push_back({ part.id, {}, part.soloist });
    }
}

void CatalogPicker::sortInstruments()
{
    m_chosenOrder = m_order;
    if (!m_order) {
        return;
    }
    const auto& order = instrumentOrders[m_order - 1];
    auto rank = [&](const InstrumentRow& row) {
        if (row.catalogIndex) {
            const auto& entry = instrumentCatalog()[*row.catalogIndex];
            return order.instrumentSortingIndex(String::fromStdString(entry.identifier), row.soloist);
        }
        for (const auto& part : m_existing) {
            if (part.id == row.partId) {
                return order.instrumentSortingIndex(part.templateId, row.soloist);
            }
        }
        return 0;
    };
    std::stable_sort(m_plan.begin(), m_plan.end(), [&](const auto& a, const auto& b) { return rank(a) < rank(b); });
    m_selected.reset();
}

String CatalogPicker::partName(const InstrumentRow& row) const
{
    if (row.catalogIndex) {
        return instrumentTitle(*row.catalogIndex);
    }
    for (const auto& part : m_existing) {
        if (part.id == row.partId) {
            return part.name;
        }
    }
    return {};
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

void CatalogPicker::setQuery(const String& query)
{
    m_query = query.trimmed();
    m_highlight.reset();
    if (pickingInstrument()) { m_instruments.clear(); }
    m_filterByCategory = m_query.empty();
    m_scroll[1] = 0.;
}

std::vector<size_t> CatalogPicker::soloists() const
{
    std::vector<size_t> result;
    for (size_t index = 0; index < m_solo.size(); ++index) {
        if (m_solo[index]) {
            result.push_back(index);
        }
    }
    return result;
}

bool CatalogPicker::canFinish() const
{
    if (addingInstruments()) { return !m_plan.empty(); }
    return isOpen() && (m_templates ? m_template.has_value() : !m_instruments.empty());
}

Action CatalogPicker::nextAction() const
{
    if (addingInstruments() || pickingInstrument() || m_showDetails) {
        return Action::CatalogDone;
    }
    return m_showSettings ? Action::CatalogDetails : Action::CatalogSettings;
}

bool CatalogPicker::activate(Action action, int argument)
{
    const size_t index = static_cast<size_t>(argument);
    if (addingInstruments() || pickingInstrument()) {
        if (m_traitMenu) {
            m_traitMenu.reset();
            m_scroll[1] = m_savedInstrumentScroll;
            if (action != Action::CatalogHighlight) {
                return true;
            }
        }
        if (m_orderMenu && action != Action::CatalogOrder) {
            m_orderMenu = false;
            m_scroll[2] = m_savedPlanScroll;
            return true;
        }
        if (m_genreMenu && action != Action::CatalogGenre) {
            m_genreMenu = false;
            return true;
        }
        switch (action) {
        case Action::CatalogGenre:
            if (argument < 0) {
                m_genreMenu = !m_genreMenu;
                m_scroll[0] = 0.;
            } else if (index < m_genres.size()) {
                m_genre = index;
                m_genreMenu = false;
                m_scroll = {};
                m_highlight.reset();
                m_instruments.clear();
                m_group = 0;
            }
            return true;
        case Action::CatalogGroup:
            m_query.clear();
            m_highlight.reset();
            m_instruments.clear();
            break;
        case Action::CatalogFilter:
            if (index < instrumentCatalog().size()) {
                m_traitMenu = instrumentCatalog()[index].name;
                m_savedInstrumentScroll = m_scroll[1];
                m_scroll[1] = 0.;
            }
            return true;
        case Action::CatalogHighlight:
            if (index < instrumentCatalog().size()) {
                m_variant[instrumentCatalog()[index].name] = index;
                m_highlight = index;
                if (pickingInstrument()) {
                    m_instruments = { index };
                }
            }
            return true;
        case Action::CatalogAdd:
            if (m_highlight && addingInstruments()) {
                m_plan.push_back({ 0, m_highlight, false });
                if (m_order) {
                    sortInstruments();
                }
                for (size_t i = m_plan.size(); i-- > 0;) {
                    if (m_plan[i].catalogIndex == m_highlight && !m_plan[i].soloist) {
                        m_selected = i;
                        m_scroll[2] = std::max(0., (i + 1) * rowHeight - m_lists[2].height());
                        break;
                    }
                }
            }
            return true;
        case Action::CatalogSelected:
            if (index < m_plan.size()) { m_selected = index; }
            return true;
        case Action::CatalogSolo:
            if (index < m_plan.size()) {
                m_plan[index].soloist = !m_plan[index].soloist;
                if (m_order) {
                    sortInstruments();
                }
            }
            return true;
        case Action::CatalogRemove:
            if (m_selected && *m_selected < m_plan.size()) {
                m_plan.erase(m_plan.begin() + *m_selected);
                m_selected.reset();
            }
            return true;
        case Action::CatalogMove:
            if (m_selected && size_t(int(*m_selected) + argument) < m_plan.size()) {
                const size_t next = int(*m_selected) + argument;
                std::swap(m_plan[*m_selected], m_plan[next]);
                m_selected = next;
                m_order = 0;
                m_chosenOrder = 0;
                m_scroll[2] = std::max(0., std::clamp(m_scroll[2], (next + 1) * rowHeight - std::max(rowHeight, m_lists[2].height()), next * rowHeight));
            }
            return true;
        case Action::CatalogOrder:
            if (argument < 0 && !m_orderMenu) {
                m_orderMenu = true;
                m_savedPlanScroll = m_scroll[2];
                m_scroll[2] = 0.;
            } else {
                m_orderMenu = false;
                m_scroll[2] = m_savedPlanScroll;
                if (index <= instrumentOrders.size()) {
                    m_order = index;
                    sortInstruments();
                    m_scroll[2] = 0.;
                }
            }
            return true;
        default: break;
        }
    }
    switch (action) {
    case Action::CatalogInstruments: selectTab(false); return true;
    case Action::CatalogTemplates: if (!addingInstruments() && !pickingInstrument()) { selectTab(true); } return true;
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
                if (pickingInstrument()) {
                    m_instruments.clear();
                    m_solo.clear();
                }
                m_instruments.push_back(index);
                m_solo.push_back(false);
                m_scroll[2] = m_instruments.size() * rowHeight;
            }
        }
        return true;
    case Action::CatalogRemove:
        if (index < m_instruments.size()) {
            m_instruments.erase(m_instruments.begin() + index);
            m_solo.erase(m_solo.begin() + index);
        }
        return true;
    case Action::CatalogMove: {
        const auto source = index / 2;
        const auto destination = (index % 2) ? source + 1 : (source ? source - 1 : source);
        if (source < m_instruments.size() && destination < m_instruments.size()) {
            std::swap(m_instruments[source], m_instruments[destination]);
            const bool solo = m_solo[source];
            m_solo[source] = m_solo[destination];
            m_solo[destination] = solo;
        }
        return true;
    }
    case Action::CatalogSolo:
        if (index < m_solo.size()) {
            m_solo[index] = !m_solo[index];
        }
        return true;
    case Action::CatalogFilter: m_filterByCategory = !m_filterByCategory; m_scroll[1] = 0.; return true;
    case Action::CatalogTemplateSetup: m_useTemplateSettings = !m_useTemplateSettings; return true;
    case Action::CatalogTempoUnit:
        m_settings.tempoBeatUnit = std::clamp(argument > 0 ? m_settings.tempoBeatUnit * 2 : m_settings.tempoBeatUnit / 2, 2, 16);
        return true;
    case Action::CatalogTempoDot: m_settings.dottedTempo = !m_settings.dottedTempo; return true;
    case Action::CatalogSettings: m_showSettings = argument != 0; return true;
    case Action::CatalogDetails: m_showDetails = canFinish() && !addingInstruments() && !pickingInstrument(); return true;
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

void CatalogPicker::paintInstruments(Painter& painter, std::vector<EditorButton>& buttons, const RectF& panel)
{
    using Icon = ui::IconCode::Code;
    const bool add = addingInstruments();
    const bool compact = panel.width() < (add ? 720. : 540.);
    const double pad = compact ? 6. : 12.;
    const double left = panel.left() + pad, right = panel.right() - pad;
    const double top = panel.top() + pad, footer = panel.bottom() - 42.;
    const double gap = compact ? 28. : 48.;
    const double family = std::min(add ? 200. : 242., panel.width() * (add ? .217 : .39));
    const double middle = left + family + 2. * pad;
    const double column = (right - middle - (add ? 2. * gap + 3. * pad : 0.)) / (add ? 2. : 1.);
    const double chosen = middle + column + gap + 2. * pad;
    const double fieldY = top + 32., listY = fieldY + 38.;
    const double height = std::max(1., footer - listY - 19.);
    const auto ink = windowTheme::title;
    auto heading = [&](double x, double width, const char16_t* title) {
        Font font(u"Studio UI", Font::Type::Text);
        font.setPointSizeF(14. * 72. / draw::DPI);
        font.setBold(true);
        painter.setFont(font);
        painter.setPen(Pen(ink));
        painter.drawText(RectF(x, top - 5., width, 25.), AlignVCenter, uiText(title));
    };
    auto listButton = [&](const RectF& rect, const String& title, Action action, int index, bool selected, const RectF& area) {
        const auto hit = rect.intersected(area);
        if (!hit.isValid()) {
            return;
        }
        if (selected) {
            windowTheme::fill(painter, rect.adjusted(2.,1.,-2.,-1.), Color("#B5D4F1"));
        }
        Font font(u"Studio UI", Font::Type::Text);
        font.setPointSizeF(12. * 72. / draw::DPI);
        font.setBold(true);
        painter.setFont(font);
        painter.setPen(Pen(ink));
        painter.drawText(rect.adjusted(compact ? 6. : 12., 0., -4., 0.), AlignVCenter, title);
        buttons.push_back({ hit, action, index, title, selected });
    };
    auto separator = [&](double x) {
        painter.fillRect(RectF(x, top, 1., listY + height - top), windowTheme::stroke);
    };
    heading(left, family, u"Family");
    separator(middle - pad);
    heading(middle, column, u"Instruments");
    m_lists = { RectF(left, listY, family, height), RectF(middle, listY, column, height), RectF() };
    const auto genre=uiFitRow(painter,RectF(left,fieldY,family,30.),40.);
    const auto genreName=m_genre?translatedInstrument(m_genres[m_genre]):uiText(u"All instruments");
    if(genre.isValid()){drawFormField(painter,genre,genreName,true,FormAffordance::Choice,m_genreMenu);
    formHit(buttons,genre,Action::CatalogGenre,-1,genreName);}
    const auto search=uiFitRow(painter,RectF(middle,fieldY,column,30.),40.);
    if(search.isValid()){drawFormSearch(painter,search,m_query.empty()?uiText(u"Search"):m_query,m_query.empty());
    formHit(buttons,search,Action::CatalogSearch,0,uiText(u"Search instruments"));}
    const auto& catalog = instrumentCatalog();
    auto accepts = [&](const auto& item) {
        return !m_genre || std::find(item.filters.begin(), item.filters.end(), m_genres[m_genre]) != item.filters.end();
    };
    std::vector<size_t> families;
    std::vector<std::vector<size_t>> matches;
    std::map<String, size_t> combined;
    const auto query = folded(m_query);
    for (size_t i = 0; i < m_groups.size(); ++i) {
        const auto& g = m_groups[i];
        if (std::any_of(catalog.begin() + g.first, catalog.begin() + g.first + g.count, accepts)) {
            families.push_back(i);
        }
    }
    if (!families.empty() && std::find(families.begin(), families.end(), m_group) == families.end()) {
        m_group = families.front();
    }
    for (size_t i = 0; i < catalog.size(); ++i) {
        const auto& item = catalog[i];
        const auto* templ = instrumentAt(i);
        if (!templ || templ->trackName.empty()) {
            continue;
        }
        if (query.empty()) {
            if (m_group >= m_groups.size() || item.group != m_groups[m_group].name || !accepts(item)) { continue; }
        } else if (!folded(item.name).contains(query) && !folded(uiInstrument(item.name, item.identifier)).contains(query)) {
            continue;
        }
        if (m_traitMenu && item.name != *m_traitMenu) {
            continue;
        }
        if (m_traitMenu || !templ->trait.isValid()) {
            matches.push_back({ i });
        } else {
            const auto [it, inserted] = combined.emplace(item.name, matches.size());
            if (inserted) {
                matches.emplace_back();
            }
            auto& variants = matches[it->second];
            if (templ->trait.isDefault) {
                variants.insert(variants.begin(), i);
            } else {
                variants.push_back(i);
            }
        }
    }
    auto list = [&](size_t n, size_t count, const auto& paint) {
        const auto& area = m_lists[n];
        const double content=count*rowHeight+(uiFitRow(painter,area,24.)!=area?area.height()*.5:0.);
        m_scrollMax[n] = std::max(0., content - area.height());
        m_scroll[n] = std::clamp(m_scroll[n], 0., m_scrollMax[n]);
        painter.save();
        const auto rows = listScrollContent(area,content);
        painter.setClipRect(rows);
        for (size_t i = size_t(m_scroll[n] / rowHeight); i < count; ++i) {
            const double y = area.top() + i * rowHeight - m_scroll[n];
            if (y >= area.bottom()) { break; }
            const auto fitted=uiFitRow(painter,RectF(rows.left(),y,rows.width(),rowHeight),std::min(48.,rows.width()));
            if(fitted.isValid())paint(i,fitted,rows);
        }
        painter.restore();
        drawListScrollBar(painter,area,content,m_scroll[n],&buttons);
    };
    if (!m_genreMenu) {
        list(0, families.size(), [&](size_t i, const RectF& row, const RectF& area) {
            const auto index = families[i];
            listButton(row, translatedInstrument(m_groups[index].name), Action::CatalogGroup,
                       int(index), query.empty() && index == m_group, area);
        });
    }
    if (m_traitMenu) {
        windowTheme::fill(painter, m_lists[1], Color::WHITE);
    }
    list(1, matches.size(), [&](size_t i, const RectF& row, const RectF& area) {
        const auto& variants = matches[i];
        auto index = variants.front();
        if (variants.size() == 1) {
            listButton(row, instrumentTitle(index), Action::CatalogHighlight, int(index), m_highlight == index, area);
            return;
        }
        const auto& name = catalog[index].name;
        const auto choice = m_variant.find(name);
        if (choice != m_variant.end() && std::find(variants.begin(), variants.end(), choice->second) != variants.end()) {
            index = choice->second;
        }
        const double w = std::min(86., row.width() * .39);
        listButton(row.adjusted(0., 0., -w, 0.), uiInstrument(name, instrumentCatalog()[index].identifier), Action::CatalogHighlight, int(index),
                   m_highlight == index, area);
        const RectF drop(row.right() - w, row.top() + 3., w, row.height() - 6.);
        const auto traitName=uiInstrument(instrumentAt(index)->trait.name,instrumentCatalog()[index].identifier,u"traitName");
        drawFormField(painter,drop,traitName,true,FormAffordance::Choice,m_traitMenu&&*m_traitMenu==name);
        formHit(buttons,drop,Action::CatalogFilter,int(index),traitName,true,area);
    });
    if (matches.empty()) {
        label(painter, m_lists[1], u"No matches", 13, ink, AlignCenter);
    }
    if (add) {
        separator(middle + column + pad);
        separator(chosen - pad);
        separator(chosen + column + pad);
        heading(chosen, column, u"Your score");
        const RectF orderOriginal(chosen,fieldY,column-32.,30.);
        const auto order=uiFitRow(painter,orderOriginal,40.);
        const auto orderTitle = [](size_t index) {
            return index ? uiOriginal(instrumentOrders[index - 1].name) : uiText(u"Custom");
        };
        const auto orderName=m_order?uiText(u"Order: %1").arg(orderTitle(m_order)):uiText(u"Order: Custom");
        if(order.isValid()){drawFormField(painter,order,orderName,true,FormAffordance::Choice,m_orderMenu);
        formHit(buttons,order,Action::CatalogOrder,-1,orderName); }
        const double size = std::min(30., gap);
        const double center = (top + listY + height) / 2.;
        auto tool = [&](double x, double y, Icon icon, Action action, int arg, bool enabled, const char16_t* title) {
            const auto rect=uiFitControl(painter,RectF(x,y,size,30.),std::min(20.,size),20.);
            if(!rect.isValid())return;
            windowTheme::fill(painter, rect, enabled ? Color("#DCE0E6") : Color("#EDEEF0"));
            iconButton(painter, buttons, rect, icon, action, arg, false, enabled, {}, uiText(title));
        };
        tool(middle + column + pad + (gap - size) / 2., center - 15., Icon::ARROW_RIGHT, Action::CatalogAdd, 0,
             bool(m_highlight), u"Add to score");
        tool(orderOriginal.right() + 2., fieldY, Icon::DELETE_TANK, Action::CatalogRemove, 0, bool(m_selected), u"Remove instrument");
        tool(right - size, center - 37., Icon::ARROW_UP, Action::CatalogMove, -1, m_selected && *m_selected > 0, u"Move up");
        tool(right - size, center + 7., Icon::ARROW_DOWN, Action::CatalogMove, 1,
             m_selected && *m_selected + 1 < m_plan.size(), u"Move down");
        m_lists[2] = RectF(chosen, listY, column, height);
        if (m_orderMenu) {
            windowTheme::fill(painter, m_lists[2], Color::WHITE);
            list(2, instrumentOrders.size() + 1, [&](size_t i, const RectF& row, const RectF& area) {
                textButton(painter, buttons, row, orderTitle(i), Action::CatalogOrder, int(i), m_order == i, true, true, area);
            });
        } else {
            list(2, m_plan.size(), [&](size_t i, const RectF& row, const RectF& area) {
                const auto& part = m_plan[i];
                const bool show = m_selected == i || part.soloist;
                listButton(row.adjusted(0., 0., show ? -28. : 0., 0.), partName(part), Action::CatalogSelected,
                           int(i), m_selected == i, area);
                if (show) {
                    textButton(painter, buttons, RectF(row.right() - 28., row.top(), 28., row.height()), u"S", Action::CatalogSolo,
                               int(i), part.soloist, true, false, area);
                }
            });
        }
    }
    if (m_genreMenu) {
        windowTheme::fill(painter, m_lists[0], Color::WHITE);
        list(0, m_genres.size(), [&](size_t i, const RectF& row, const RectF& area) {
            textButton(painter, buttons, row, i ? translatedInstrument(m_genres[i]) : uiText(u"All instruments"),
                       Action::CatalogGenre, int(i), m_genre == i, true, true, area);
        });
    }
    const double w = std::min(132., (right - left - 12.) / 2.);
    const RectF cancel(right - 2. * w - 12., footer, w, 30.), ok(right - w, footer, w, 30.);
    windowTheme::fill(painter, cancel, Color("#DCE0E6"));
    windowTheme::fill(painter, ok, canFinish() ? Color("#93C3EF") : Color("#E3E6EB"));
    textButton(painter, buttons, cancel, u"Cancel", Action::CatalogCancel);
    textButton(painter, buttons, ok, u"OK", Action::CatalogDone, 0, false, canFinish());
}

RectF CatalogPicker::paint(Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen, const RectF& panel)
{
    if (!isOpen()) {
        return {};
    }
    if (m_showDetails) {
        m_lists = {};
        return drawScoreMetadata(painter, buttons, screen, m_metadata, true, panel);
    }
    if (!addingInstruments() && !pickingInstrument()) {
        painter.fillRect(screen, Color(17, 17, 50, 85));
    }
    buttons.clear();
    buttons.push_back({ screen, Action::BlockInput });
    const RectF& dialog = panel;
    windowTheme::frame(painter, dialog);
    if (addingInstruments() || pickingInstrument()) {
        paintInstruments(painter, buttons, dialog);
        return dialog;
    }
    const double left = dialog.left() + 10.;
    const double right = dialog.right() - 10.;
    const double top = dialog.top();
    const double footer = dialog.bottom() - 38.;
    label(painter, RectF(left, top, right - left, 30.),
          pickingInstrument() ? u"Choose instrument" : addingInstruments() ? u"Add instruments" : u"New score", 18, Color("#111132"));

    if (m_showSettings) {
        m_lists = {};
        const double width = (right - left) / 2.;
        const double controlsTop = top + (m_templates ? 57. : 32.);
        const double height = std::min(52., (footer - controlsTop - 3.) / 4.);
        if (m_templates) {
            textButton(painter, buttons, RectF(left, top + 30., right - left, 26.),
                       m_useTemplateSettings ? u"Keep template settings" : u"Use custom score settings",
                       Action::CatalogTemplateSetup, 0, !m_useTemplateSettings, true, true);
        }
        auto step = [&](size_t index, const char16_t* name, const String& value, Action action, bool down, bool up) {
            const double y=controlsTop+(index/2)*height;
            const auto plan=uiFitDenseRow(painter,{RectF(left,y,width-5.,height),RectF(left+width,y,width-5.,height)},RectF(left,y,right-left,height),std::min(72.,width-5.),36.);
            const auto cell=plan[index%2];
            if(!cell.isValid())return;
            const double x=cell.left(), available=cell.width();
            const double row = height / 2.;
            label(painter, RectF(x + 4., y, available - 5., row), name, 13, Color("#111132"));
            drawFormStepper(painter,buttons,RectF(x,y+row,available,row),value,action,-1,1,true,down,up);
        };
        const auto& s = m_settings;
        constexpr const char16_t* keys[] { u"C♭ major", u"G♭ major", u"D♭ major", u"A♭ major", u"E♭ major", u"B♭ major",
                                            u"F major", u"C major", u"G major", u"D major", u"A major", u"E major",
                                            u"B major", u"F♯ major", u"C♯ major" };
        if (!m_templates || !m_useTemplateSettings) {
            step(0, u"Number of measures", String::number(s.measures), Action::CatalogMeasures, s.measures > 1, s.measures < 256);
            step(1, u"Key signature", uiText(keys[s.keyFifths + 7]), Action::CatalogKey, s.keyFifths > -7, s.keyFifths < 7);
            step(2, u"Beats per measure", String::number(s.numerator), Action::CatalogBeats, s.numerator > 1, s.numerator < 32);
            step(3, u"Beat unit", String(u"1/") + String::number(s.denominator), Action::CatalogBeatUnit, s.denominator > 1,
                 s.denominator < 32);
            step(4, u"Pickup measure (beats)", s.pickupBeats ? String::number(s.pickupBeats) : uiText(u"None"),
                 Action::CatalogPickup, s.pickupBeats > 0, s.pickupBeats < s.numerator - 1);
            step(5, u"Tempo (beats per minute)", s.bpm ? String::number(s.bpm) : uiText(u"None"),
                 Action::CatalogTempo, s.bpm > 0, s.bpm < 300);
            step(6, u"Tempo beat unit", String(u"1/") + String::number(s.tempoBeatUnit), Action::CatalogTempoUnit,
                 s.tempoBeatUnit > 2, s.tempoBeatUnit < 16);
            const double y=controlsTop+3.*height;
            const auto plan=uiFitDenseRow(painter,{RectF(left,y,width-5.,height),RectF(left+width,y,width-5.,height)},RectF(left,y,right-left,height),std::min(72.,width-5.),36.);
            if(plan[1].isValid())textButton(painter,buttons,RectF(plan[1].left(),y+height/2.,plan[1].width(),height/2.),u"Dotted tempo beat",Action::CatalogTempoDot,0,s.dottedTempo,true,true);
        }
        textButton(painter, buttons, RectF(right - 214., footer, 67., 31.), u"Cancel", Action::CatalogCancel);
        textButton(painter, buttons, RectF(right - 142., footer, 67., 31.), u"Back", Action::CatalogSettings);
        textButton(painter, buttons, RectF(right - 70., footer, 70., 31.), u"Next", Action::CatalogDetails, 0, true);
        return dialog;
    }

    const double tabs = top + 31.;
    double listTop = top + 58.;
    if (!addingInstruments() && !pickingInstrument()) {
        const RectF instruments(left, tabs, 133., 27.), templates(left + 137., tabs, 127., 27.);
        windowTheme::segmentedSurface(painter, instruments, !m_templates);
        windowTheme::segmentedSurface(painter, templates, m_templates);
        auto previous = buttons.size();
        textButton(painter, buttons, instruments, u"Choose instruments", Action::CatalogInstruments);
        if (buttons.size() > previous) buttons.back().active = !m_templates;
        previous = buttons.size();
        textButton(painter, buttons, templates, u"Choose template", Action::CatalogTemplates);
        if (buttons.size() > previous) buttons.back().active = m_templates;
        listTop += 30.;
    }
    const double searchY = listTop - 27.;
    const auto search=uiFitRow(painter,RectF(left,searchY,(right-left)*.67,24.),48.);
    if(search.isValid()){drawFormSearch(painter,search,m_query.empty()?uiText(u"Search…"):m_query,m_query.empty());
    formHit(buttons,search,Action::CatalogSearch,0,uiText(u"Search…"));}
    textButton(painter, buttons, RectF(left + (right - left) * .68, searchY, (right - left) * .32, 24.),
               m_filterByCategory ? u"Current category" : u"All categories", Action::CatalogFilter, 0, !m_filterByCategory);
    listTop += 23.;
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
        windowTheme::fill(painter, list, Color::WHITE);
        const double content=count*rowHeight+(uiFitRow(painter,list,24.)!=list?list.height()*.5:0.);
        m_scrollMax[column]=std::max(0.,content-list.height());
        m_scroll[column] = std::clamp(m_scroll[column], 0., m_scrollMax[column]);
        const size_t first = static_cast<size_t>(m_scroll[column] / rowHeight);
        painter.save();
        const auto rows = listScrollContent(list,content);
        painter.setClipRect(rows);
        for (size_t i = first; i < count; ++i) {
            const double y = list.top() + i * rowHeight - m_scroll[column];
            if (y >= list.bottom()) {
                break;
            }
            const auto fitted=uiFitRow(painter,RectF(rows.left(),y,rows.width(),rowHeight),std::min(100.,rows.width()));
            if(fitted.isValid())paintRow(i,fitted,rows);
        }
        painter.restore();
        drawListScrollBar(painter,list,content,m_scroll[column],&buttons);
    };

    paintList(0, m_groups.size(), [&](size_t i, const RectF& row, const RectF& list) {
        textButton(painter, buttons, row, translatedInstrument(m_groups[i].name), Action::CatalogGroup, int(i), i == m_group, true, true, list);
    });
    if (!m_groups.empty()) {
        const auto& group = m_groups[m_group];
        const auto& items = entries();
        const size_t first = m_filterByCategory ? group.first : 0;
        const size_t end = m_filterByCategory ? group.first + group.count : items.size();
        std::vector<size_t> matches;
        for (size_t index = first; index < end; ++index) {
            const auto& item = items[index];
            if (m_query.empty() || item.name.contains(m_query, CaseInsensitive) || item.group.contains(m_query, CaseInsensitive)
                || std::any_of(item.filters.begin(), item.filters.end(), [&](const String& filter) { return filter.contains(m_query, CaseInsensitive); })) {
                matches.push_back(index);
            }
        }
        paintList(1, matches.size(), [&](size_t i, const RectF& row, const RectF& list) {
            const size_t index = matches[i];
            textButton(painter, buttons, row, uiInstrument(items[index].name, items[index].identifier), Action::CatalogEntry, int(index),
                       (m_templates && m_template == index) || (pickingInstrument() && !m_instruments.empty() && m_instruments.front() == index),
                       true, true, list);
        });
        if (matches.empty()) {
            label(painter, m_lists[1], u"No matches", 13, Color("#536073"), AlignCenter);
        }
    }
    if (!m_templates) {
        paintList(2, m_instruments.size(), [&](size_t i, const RectF& row, const RectF& list) {
            const double controls = pickingInstrument() ? 27. : 98.;
            const RectF name(row.left() + 7., row.top(), row.width() - controls - 8., row.height());
            painter.save();
            painter.setClipRect(name.intersected(list));
            label(painter, name, uiInstrument(instrumentCatalog()[m_instruments[i]].name, instrumentCatalog()[m_instruments[i]].identifier), 13, Color("#111132"));
            painter.restore();
            if (!pickingInstrument()) {
                textButton(painter, buttons, RectF(row.right() - 96., row.top(), 26., row.height()),
                           u"S", Action::CatalogSolo, int(i), m_solo[i], true, false, list);
                textButton(painter, buttons, RectF(row.right() - 69., row.top(), 22., row.height()),
                           u"↑", Action::CatalogMove, int(i * 2), false, i > 0, false, list);
                textButton(painter, buttons, RectF(row.right() - 46., row.top(), 22., row.height()),
                           u"↓", Action::CatalogMove, int(i * 2 + 1), false, i + 1 < m_instruments.size(), false, list);
            }
            textButton(painter, buttons, RectF(row.right() - 28., row.top(), 28., row.height()),
                       u"×", Action::CatalogRemove, int(i), false, true, false, list);
        });
    }

    textButton(painter, buttons, RectF(right - 142., footer, 67., 31.), u"Cancel", Action::CatalogCancel);
    textButton(painter, buttons, RectF(right - 70., footer, 70., 31.), pickingInstrument() ? u"Choose" : addingInstruments() ? u"Add" : u"Next",
               nextAction(), 1, canFinish(), canFinish());
    return dialog;
}
}
