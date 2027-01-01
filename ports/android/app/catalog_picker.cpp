#include "ui_cutout_controls.h"
// SPDX-License-Identifier: GPL-3.0-only
#include "ui_text_fit.h"
#include "multiline_text.h"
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

// Wizard buttons use the common rounded surfaces and actual caption/hit path.
void wizardButton(Painter& painter,std::vector<EditorButton>& buttons,RectF bounds,const String& title,Action action,int arg=0,bool primary=false,bool enabled=true)
{
    bounds=uiFitControl(painter,bounds,std::min(36.,bounds.width()),std::min(22.,bounds.height()));
    if(!bounds.isValid())return;
    windowTheme::fill(painter,bounds,enabled?(primary?windowTheme::selected:windowTheme::track):windowTheme::secondary);
    groupedTextButton(painter,buttons,bounds,title,action,arg,primary,enabled);
}
void wizardHeading(Painter& painter,const RectF& bounds,const String& title,int size=13,int align=AlignVCenter)
{
    Font font(u"Studio UI",Font::Type::Text);font.setPointSizeF(size*72./draw::DPI);font.setBold(true);
    painter.setPen(Pen(windowTheme::title));drawFittedUiText(painter,bounds,align,title,font);
}
void wizardTabs(Painter& painter,std::vector<EditorButton>& buttons,const RectF& panel,bool templates)
{
    const double w=std::min(176.,(panel.width()-32.)*.5);
    const double x=panel.center().x()-w-2.;
    const std::array cells{RectF(x,panel.top()+13.,w,28.),RectF(x+w+4.,panel.top()+13.,w,28.)};
    drawSelectionGroup(painter,cells,int(templates),controlMotionKey(Action::CatalogInstruments,0,84),false);
    const std::array titles{uiText(u"Choose instruments"),uiOriginal(u"musescore",u"project/newscore",u"Create from template")};
    for(int i=0;i<2;++i){
        if(templates==bool(i))wizardHeading(painter,cells[i],titles[i],13,AlignCenter);
        else label(painter,cells[i],titles[i],13,windowTheme::muted,AlignCenter);
        buttons.push_back({cells[i],i?Action::CatalogTemplates:Action::CatalogInstruments,0,titles[i],templates==bool(i)});
    }
}
void wizardSearch(Painter& painter,std::vector<EditorButton>& buttons,const RectF& search,const String& value)
{
    if(!search.isValid())return;
    drawFormSearch(painter,search,value.empty()?uiText(u"Search"):value,value.empty());
    RectF text=search;
    if(!value.empty()){
        const RectF clear(search.right()-27.,search.top(),27.,search.height());
        windowTheme::fill(painter,clear.adjusted(1.,1.,-1.,-1.),windowTheme::fieldColor);
        iconButton(painter,buttons,clear,ui::IconCode::Code::CROSS,Action::CatalogFilter,-100,false,true,{},uiText(u"Clear"));
        text=search.adjusted(0.,0.,-27.,0.);
    }
    formHit(buttons,text,Action::CatalogSearch,0,uiText(u"Search instruments"));
}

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
    painter.fillRect(screen, windowTheme::scrim(85));
    buttons.clear();
    buttons.push_back({ screen, Action::BlockInput });
    windowTheme::frame(painter, panel);
    const double left = panel.left() + 12., right = panel.right() - 12.;
    label(painter, RectF(left, panel.top() + 12., right - left, 25.),
          newScore ? u"Score details" : u"Project Properties", 17, windowTheme::title);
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
        label(painter, captionRect, captionText, 11, windowTheme::muted);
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
    painter.fillRect(screen, windowTheme::scrim(85));
    buttons.clear();
    buttons.push_back({ screen, Action::BlockInput });
    windowTheme::frame(painter, panel);
    const double left = panel.left() + 12., right = panel.right() - 12.;
    label(painter, RectF(left, panel.top() + 10., right - left - 100., 29.), u"Custom fields", 17, windowTheme::title);
    textButton(painter, buttons, RectF(right - 95., panel.top() + 10., 95., 29.), u"Add field…", Action::ProjectMetadataAdd);
    const double footer = panel.bottom() - 35.;
    const double top = panel.top() + 46.;
    constexpr double row = 32.;
    const auto slots=uiFixedRows(painter,RectF(left,top,right-left,footer-top-4.),row,size_t(std::max(1,static_cast<int>((footer-top-4.)/row))),140.);
    const int rows=std::max(1,int(slots.size()));
    const int lastPage = fields.empty() ? 0 : static_cast<int>((fields.size() - 1) / rows);
    page = std::clamp(page, 0, lastPage);
    if (fields.empty()) {
        label(painter, RectF(left, top, right - left, row), u"No custom fields", 13, windowTheme::muted);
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
              11, windowTheme::muted, AlignCenter);
    }
    textButton(painter, buttons, RectF(right - 88., footer, 88., 29.), u"Apply", Action::ProjectPropertiesSave, 0, true);
}

void CatalogPicker::open(Mode mode)
{
    m_mode = mode;
    m_plan.clear();
    m_variant.clear();
    dismissInstrumentDropdown();
    m_existing.clear();
    m_selected.reset();
    m_highlight.reset();
    m_genreMenu = false;
    m_order=mode==Mode::NewScore&&!instrumentOrders.empty()?1:0;
    m_chosenOrder=mode==Mode::NewScore?std::optional<size_t>(m_order):std::nullopt;
    m_orderMenu = false;
    m_genres = { u"All instruments" };
    m_genre = 0;
    if (mode != Mode::Closed) {
        for (const auto* genre : mu::engraving::instrumentGenres) {
            m_genres.push_back(genre->name);
            if (genre->id == u"common") {
                m_genre = m_genres.size() - 1;
            }
        }
    }
    m_template.reset();m_templatePreview.reset();m_previewTemplate.reset();m_previewViewport={};
    m_instruments.clear();
    m_solo.clear();
    m_query.clear();
    m_useTemplateSettings=mode!=Mode::NewScore;
    m_filterByCategory = true;
    m_showSettings = false;
    m_showDetails = false;
    m_settings={};m_settings.pickupDenominator=4;
    m_infoPopup=0; m_minorKey=false;m_denominatorMenu=0;m_savedPickup=1; m_savedTempo=120; m_savedNumerator=4; m_savedDenominator=4; m_searchGenreSaved=false;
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
    syncNewInstrumentPlan();
}

void CatalogPicker::syncNewInstrumentPlan()
{
    if(m_mode!=Mode::NewScore)return;
    m_instruments.clear();m_solo.clear();
    for(const auto& item:m_plan)if(item.catalogIndex){m_instruments.push_back(*item.catalogIndex);m_solo.push_back(item.soloist);}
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
    dismissInstrumentDropdown();
    m_templatePreview.reset();m_previewTemplate.reset();m_previewViewport={};
    m_showDetails = false;
    m_lists = {};
}

const std::vector<CatalogEntry>& CatalogPicker::entries() const
{
    return m_templates ? scoreTemplates() : instrumentCatalog();
}

void CatalogPicker::selectTab(bool templates)
{
    dismissInstrumentDropdown();
    if(m_templates!=templates){m_query.clear();if(m_searchGenreSaved){m_genre=m_savedGenre;m_searchGenreSaved=false;}}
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
    if(m_templates&&!m_groups.empty()&&!m_template)selectTemplate(m_groups[m_group].first);
    m_scroll = {};
}

void CatalogPicker::selectTemplate(size_t index)
{
    if(index>=scoreTemplates().size())return;
    m_template=index;
    if(m_previewTemplate==index)return;
    m_previewTemplate=index;m_previewZoom=1.;m_previewOffset=0.;
    m_templatePreview=std::make_unique<ScoreSession>();
    if(!m_templatePreview->newScoreFromTemplate(index))m_templatePreview.reset();
}

void CatalogPicker::setQuery(const String& query)
{
    dismissInstrumentDropdown();
    const auto trimmed=query.trimmed();
    if(!m_templates && m_query.empty() && !trimmed.empty()){m_savedGenre=m_genre;m_savedGroup=m_group;m_searchGenreSaved=true;m_genre=0;}
    if(!m_templates && trimmed.empty() && m_searchGenreSaved){m_genre=m_savedGenre;m_group=m_savedGroup;m_searchGenreSaved=false;}
    m_query=trimmed;
    m_highlight.reset();
    if (pickingInstrument()) { m_instruments.clear(); }
    m_filterByCategory=m_query.empty();
    if(m_templates){
        const auto& items=scoreTemplates();
        const auto first=m_filterByCategory&&!m_groups.empty()?m_groups[m_group].first:0;
        const auto end=m_filterByCategory&&!m_groups.empty()?first+m_groups[m_group].count:items.size();
        size_t match=first;
        while(match<end&&!m_query.empty()&&!items[match].name.contains(m_query,CaseInsensitive)&&!items[match].group.contains(m_query,CaseInsensitive))++match;
        if(match<end)selectTemplate(match);else{m_template.reset();m_templatePreview.reset();m_previewTemplate.reset();}
    }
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
    if (addingInstruments() || pickingInstrument() || m_showDetails) return Action::CatalogDone;
    return Action::CatalogDetails;
}

void CatalogPicker::dismissInstrumentDropdown()
{
    m_traitMenu.reset();m_genreMenu=false;m_orderMenu=false;
    m_dropdownViewport={};m_dropdownOffset=0.;m_dropdownOverflow=0.;m_dropdownInitial=false;
}

bool CatalogPicker::activate(Action action, int argument)
{
    if(action==Action::CatalogFilter&&argument==-100){setQuery(String());return true;}
    const size_t index = static_cast<size_t>(argument);
    if (addingInstruments() || pickingInstrument() || newInstrumentSelection()) {
        if(instrumentDropdownOpen()){
            // The modal menu owns input. A tap outside, Escape, or switching
            // to another control only closes it; never activates the covered row.
            const bool choice=(m_traitMenu&&action==Action::CatalogHighlight&&argument>=0)
                ||(m_orderMenu&&action==Action::CatalogOrder&&argument>=0)
                ||(m_genreMenu&&action==Action::CatalogGenre&&argument>=0);
            dismissInstrumentDropdown();
            if(!choice)return true;
        }
        switch (action) {
        case Action::CatalogGenre:
            if (argument < 0) {
                m_genreMenu=true;m_dropdownInitial=true;
            } else if (index < m_genres.size()) {
                m_genre = index;
                m_genreMenu = false;
                m_scroll = {};
                m_highlight.reset();
                if(pickingInstrument())m_instruments.clear();
                m_query.clear();m_searchGenreSaved=false;
                m_group = 0;
            }
            return true;
        case Action::CatalogGroup:
            if(m_searchGenreSaved){m_searchGenreSaved=false;}
            m_query.clear();
            m_highlight.reset();
            if(pickingInstrument())m_instruments.clear();
            break;
        case Action::CatalogFilter:
            if (index < instrumentCatalog().size()) {
                m_traitMenu=instrumentCatalog()[index].name;m_dropdownInitial=true;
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
            if (m_highlight && (addingInstruments() || newInstrumentSelection())) {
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
            syncNewInstrumentPlan();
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
            syncNewInstrumentPlan();
            return true;
        case Action::CatalogRemove:
            if (m_selected && *m_selected < m_plan.size()) {
                m_plan.erase(m_plan.begin() + *m_selected);
                m_selected.reset();
            }
            syncNewInstrumentPlan();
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
            syncNewInstrumentPlan();
            return true;
        case Action::CatalogOrder:
            if(argument<0){
                m_orderMenu=true;m_dropdownInitial=true;
            }else{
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
            m_group=index;
            if(m_templates){m_query.clear();m_filterByCategory=true;selectTemplate(m_groups[index].first);}
            m_scroll[1]=0.;
        }
        return true;
    case Action::CatalogEntry:
        if (index < entries().size()) {
            if (m_templates) {
                selectTemplate(index);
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
    case Action::CatalogTemplateSetup: if(m_templates&&!m_showDetails&&argument!=0){m_previewZoom=std::clamp(m_previewZoom*(argument>0?1.25:.8),1.,4.);m_previewOffset=0.;}else m_useTemplateSettings=!m_useTemplateSettings; return true;
    case Action::CatalogTempoUnit:
        if(argument>=110&&argument<=118){const int i=argument-110;m_settings.tempoBeatUnit=16>>(i/2);m_settings.dottedTempo=i%2==1;m_useTemplateSettings=false;return true;}
        m_settings.tempoBeatUnit = std::clamp(argument > 0 ? m_settings.tempoBeatUnit * 2 : m_settings.tempoBeatUnit / 2, 1, 16); if(m_settings.tempoBeatUnit==1)m_settings.dottedTempo=false;m_useTemplateSettings=false;
        return true;
    case Action::CatalogTempoDot: if(m_settings.tempoBeatUnit!=1)m_settings.dottedTempo=!m_settings.dottedTempo; m_useTemplateSettings=false; return true;
    case Action::CatalogSettings: m_showSettings = argument != 0; return true;
    case Action::CatalogDetails: m_showDetails=canFinish()&&!addingInstruments()&&!pickingInstrument(); m_infoPopup=0; return true;
    case Action::CatalogDetailsBack: if(m_denominatorMenu)m_denominatorMenu=0;else if(m_infoPopup)m_infoPopup=0;else m_showDetails=false; return true;
    case Action::CatalogMeasures: if(argument==100){m_infoPopup=m_infoPopup==4?0:4;return true;}m_settings.measures=std::clamp(m_settings.measures+argument,1,256);m_useTemplateSettings=false;return true;
    case Action::CatalogBeats:
        if(argument==100){m_infoPopup=m_infoPopup==2?0:2;return true;}
        if(argument>=101&&argument<=103){
            if(m_settings.meterType==0){m_savedNumerator=m_settings.numerator;m_savedDenominator=m_settings.denominator;}
            m_settings.meterType=argument-101;
            m_settings.numerator=m_settings.meterType==1?4:m_settings.meterType==2?2:m_savedNumerator;
            m_settings.denominator=m_settings.meterType==1?4:m_settings.meterType==2?2:m_savedDenominator;
            m_settings.pickupBeats=0;m_useTemplateSettings=false;return true;
        }
        m_settings.numerator = std::clamp(m_settings.numerator + argument, 1, 63);
        m_settings.pickupBeats=0;m_useTemplateSettings=false;
        return true;
    case Action::CatalogBeatUnit:
        if(argument==100){m_denominatorMenu=1;return true;}
        if(argument>=1001&&argument<=1128){const int d=argument-1000;if(!(d&(d-1)))m_settings.denominator=d;m_denominatorMenu=0;m_settings.pickupBeats=0;return true;}
        m_settings.denominator = std::clamp(argument > 0 ? m_settings.denominator * 2 : m_settings.denominator / 2, 1, 128); m_settings.pickupBeats=0;m_useTemplateSettings=false;
        return true;
    case Action::CatalogKey:
        if(argument==100){m_infoPopup=m_infoPopup==1?0:1;return true;}
        if(argument==101||argument==102){m_minorKey=argument==102;return true;}
        if(argument>=110&&argument<=125){m_settings.atonal=argument==118;m_settings.keyFifths=argument<=117?argument-110:argument>=119?-(argument-118):0;m_useTemplateSettings=false;return true;}
        m_settings.keyFifths=std::clamp(m_settings.keyFifths+argument,-7,7);m_settings.atonal=false;return true;
    case Action::CatalogPickup: {
        const int den=m_settings.pickupDenominator?m_settings.pickupDenominator:m_settings.denominator;
        if(argument==102){if(m_settings.pickupBeats){m_savedPickup=m_settings.pickupBeats;m_settings.pickupBeats=0;}else {m_settings.pickupBeats=m_savedPickup;while(m_settings.numerator*m_settings.pickupDenominator<=m_settings.denominator&&m_settings.pickupDenominator<128)m_settings.pickupDenominator*=2;}}
        else if(argument==103){m_denominatorMenu=2;return true;}
        else if(argument>=1001&&argument<=1128){const int d=argument-1000;if(!(d&(d-1)))m_settings.pickupDenominator=d;m_denominatorMenu=0;}
        else if(argument==100||argument==101) m_settings.pickupDenominator=std::clamp(argument==100?den/2:den*2,1,128);
        else m_settings.pickupBeats=std::max(0,m_settings.pickupBeats+argument);
        const int max=(m_settings.numerator*(m_settings.pickupDenominator?m_settings.pickupDenominator:m_settings.denominator)-1)/m_settings.denominator;
        m_settings.pickupBeats=std::clamp(m_settings.pickupBeats,0,max);m_useTemplateSettings=false;
        }
        return true;
    case Action::CatalogTempo:
        if(argument==100){m_infoPopup=m_infoPopup==3?0:3;return true;}
        if(argument==101){if(m_settings.bpm){m_savedTempo=m_settings.bpm;m_settings.bpm=0;}else m_settings.bpm=m_savedTempo;m_useTemplateSettings=false;return true;}
        m_useTemplateSettings=false;
        if (m_settings.bpm == 0) {
            m_settings.bpm = 120;
        } else {
            m_settings.bpm = std::clamp(m_settings.bpm+argument,20,400);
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
    if(instrumentDropdownOpen()){
        if(m_dropdownViewport.contains(origin))m_dropdownOffset=std::clamp(m_dropdownOffset+delta,0.,m_dropdownOverflow);
        return true;
    }
    if(m_templates&&!m_showDetails&&m_previewViewport.contains(origin)){m_previewOffset=std::clamp(m_previewOffset+delta,0.,m_previewOverflow);return true;}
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
    const bool add = addingInstruments() || newInstrumentSelection();
    const bool compact = panel.width() < (add ? 720. : 540.);
    const double pad = compact ? 6. : 12.;
    const double left = panel.left() + pad, right = panel.right() - pad;
    const bool wizard=newInstrumentSelection();
    const double top=panel.top()+pad,footer=panel.bottom()-(wizard?46.:42.);
    const double gap = compact ? 28. : 48.;
    const double family = std::min(add ? 200. : 242., panel.width() * (add ? .217 : .39));
    const double middle = left + family + 2. * pad;
    const double sharedColumn=(right-middle-(add?2.*gap+3.*pad:0.))/(add?2.:1.);
    const double column=wizard&&!compact?(right-left)*.276:sharedColumn;
    const double rosterW=wizard&&!compact?(right-left)*.364:sharedColumn;
    const double chosen=wizard&&!compact?right-rosterW-51.:middle+column+gap+2.*pad;
    const double fieldY = top + 32., listY = fieldY + 38.;
    const double height = std::max(1., footer - listY - 19.);
    const auto ink = windowTheme::title;
    auto heading = [&](double x, double width, const char16_t* title) {
        Font font(u"Studio UI", Font::Type::Text);
        font.setPointSizeF(14. * 72. / draw::DPI);
        font.setBold(true);
        painter.setFont(font);
        painter.setPen(Pen(ink));
        drawFittedUiText(painter,RectF(x,top-5.,width,25.),AlignVCenter,uiText(title),font);
    };
    auto listButton = [&](const RectF& rect, const String& title, Action action, int index, bool selected, const RectF& area,bool grouped=false) {
        const auto hit = rect.intersected(area);
        if (!hit.isValid()) {
            return;
        }
        if(!grouped)drawToggleSurface(painter,rect.adjusted(2.,1.,-2.,-1.),action,index,selected,true);
        Font font(u"Studio UI", Font::Type::Text);
        font.setPointSizeF(12. * 72. / draw::DPI);
        font.setBold(true);
        painter.setFont(font);
        painter.setPen(Pen(ink));
        drawFittedUiText(painter,rect.adjusted(compact?6.:12.,0.,-4.,0.),AlignVCenter,title,font);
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
    RectF dropdownAnchor;
    std::vector<std::pair<int,String>> dropdownItems;
    int dropdownSelected=-1;Action dropdownAction=Action::BlockInput;
    const auto genreName=m_genre?translatedInstrument(m_genres[m_genre]):uiText(u"All instruments");
    if(genre.isValid()){FormPalette choice;choice.field=windowTheme::track;drawFormField(painter,genre,String(),true,FormAffordance::Choice,m_genreMenu,choice);
    drawFormText(painter,genre.adjusted(12.,0.,-26.,0.),genreName,true,choice,AlignVCenter);
    formHit(buttons,genre,Action::CatalogGenre,-1,genreName);}
    const auto search=uiFitRow(painter,RectF(middle,fieldY,column,30.),40.);
    wizardSearch(painter,buttons,search,m_query);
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
        bool visible=false;
        for(size_t j=g.first;j<g.first+g.count&&!visible;++j){
            const auto* t=instrumentAt(j);const auto& item=catalog[j];
            if(!t||t->trackName.empty()||t->longNames.empty())continue;
            visible=query.empty()?accepts(item):folded(item.name).contains(query)||folded(uiInstrument(item.name,item.identifier)).contains(query);
        }
        if(visible) {
            families.push_back(i);
        }
    }
    if (!families.empty() && std::find(families.begin(), families.end(), m_group) == families.end()) {
        m_group = families.front();
    }
    for (size_t i = 0; i < catalog.size(); ++i) {
        const auto& item = catalog[i];
        const auto* templ = instrumentAt(i);
        if (!templ || templ->trackName.empty() || templ->longNames.empty()) {
            continue;
        }
        if (query.empty()) {
            if (m_group >= m_groups.size() || item.group != m_groups[m_group].name || !accepts(item)) { continue; }
        } else if (!folded(item.name).contains(query) && !folded(uiInstrument(item.name, item.identifier)).contains(query)) {
            continue;
        }
        if (!templ->trait.isValid()) {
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
    // Desktop combines by track name, preferring the default trait and then
    // ordering by search position followed by original XML sequenceOrder.
    std::stable_sort(matches.begin(),matches.end(),[&](const auto& a,const auto& b){
        auto name=[&](const auto& group){return folded(group.size()==1?instrumentTitle(group.front()):uiInstrument(catalog[group.front()].name,catalog[group.front()].identifier));};
        if(!query.empty()){
            const auto ax=name(a).indexOf(query),bx=name(b).indexOf(query);
            if(ax!=bx)return ax<bx;
        }
        return instrumentAt(a.front())->sequenceOrder<instrumentAt(b.front())->sequenceOrder;
    });
    auto list = [&](size_t n, size_t count, const auto& paint,int groupSelection=-1,uint64_t groupKey=0,int identity=-1) {
        const auto& area = m_lists[n];
        const double content=count*rowHeight+(uiFitRow(painter,area,24.)!=area?area.height()*.5:0.);
        m_scrollMax[n] = std::max(0., content - area.height());
        m_scroll[n] = std::clamp(m_scroll[n], 0., m_scrollMax[n]);
        painter.save();
        const auto rows = listScrollContent(area,content);
        painter.setClipRect(rows);
        std::vector<RectF> cells;std::vector<size_t> indices;int selected=-1;
        for (size_t i = size_t(m_scroll[n] / rowHeight); i < count; ++i) {
            const double y=area.top()+i*rowHeight-m_scroll[n];if(y>=area.bottom())break;
            const auto fitted=uiFitRow(painter,RectF(rows.left(),y,rows.width(),rowHeight),std::min(48.,rows.width()));
            if(int(i)==groupSelection)selected=int(cells.size());
            cells.push_back(fitted);indices.push_back(i);
        }
        if(groupKey)drawSelectionGroup(painter,cells,selected,groupKey,false,true,SelectionGroupStyle::Rounded,identity);
        for(size_t j=0;j<cells.size();++j)if(cells[j].isValid())paint(indices[j],cells[j],rows);
        painter.restore();
        drawListScrollBar(painter,area,content,m_scroll[n],&buttons);
    };
    {
        const auto current=std::find(families.begin(),families.end(),m_group);
        const int selected=query.empty()&&current!=families.end()?int(current-families.begin()):-1;
        list(0, families.size(), [&](size_t i, const RectF& row, const RectF& area) {
            const auto index = families[i];
            listButton(row, translatedInstrument(m_groups[index].name), Action::CatalogGroup,
                       int(index), query.empty() && index == m_group, area,true);
        },selected,controlMotionKey(Action::CatalogGroup,0,105),int(m_group));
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
        FormPalette dropPalette;dropPalette.field=windowTheme::track;
        drawFormField(painter,drop,String(),true,FormAffordance::Choice,m_traitMenu&&*m_traitMenu==name,dropPalette);
        drawFormText(painter,drop.adjusted(8.,0.,-22.,0.),traitName,true,dropPalette,AlignVCenter);
        formHit(buttons,drop,Action::CatalogFilter,int(index),traitName,true,area);
        if(m_traitMenu&&*m_traitMenu==name&&drop.intersected(area).isValid()){
            dropdownAnchor=drop;dropdownAction=Action::CatalogHighlight;dropdownSelected=int(index);
            // Original QML keeps the default trait first and preserves XML sequence.
            for(size_t variant:variants)dropdownItems.emplace_back(int(variant),uiInstrument(instrumentAt(variant)->trait.name,catalog[variant].identifier,u"traitName"));
        }
    });
    if (matches.empty()) {
        label(painter, m_lists[1], u"No matches", 13, ink, AlignCenter);
    }
    if (add) {
        separator(middle + column + pad);
        separator(chosen - pad);
        separator(chosen+rosterW+pad);
        heading(chosen,rosterW,u"Your score");
        const RectF orderOriginal(chosen,fieldY,rosterW-35.,30.);
        const auto order=uiFitRow(painter,orderOriginal,40.);
        const auto orderTitle = [](size_t index) {
            return index ? uiOriginal(instrumentOrders[index - 1].name) : uiText(u"Custom");
        };
        const auto orderName=m_order?uiText(u"Order: %1").arg(orderTitle(m_order)):uiText(u"Order: Custom");
        if(order.isValid()){FormPalette choice;choice.field=windowTheme::track;drawFormField(painter,order,String(),true,FormAffordance::Choice,m_orderMenu,choice);
        drawFormText(painter,order.adjusted(12.,0.,-26.,0.),orderName,true,choice,AlignVCenter);
        formHit(buttons,order,Action::CatalogOrder,-1,orderName); }
        const double size = std::min(30., gap);
        const double center = (top + listY + height) / 2.;
        auto tool = [&](double x, double y, Icon icon, Action action, int arg, bool enabled, const char16_t* title) {
            const auto rect=uiFitControl(painter,RectF(x,y,size,30.),std::min(20.,size),20.);
            if(!rect.isValid())return;
            windowTheme::fill(painter, rect, enabled ? windowTheme::raised : windowTheme::secondary);
            iconButton(painter, buttons, rect, icon, action, arg, false, enabled, {}, uiText(title));
        };
        tool((middle+column+chosen-size)*.5,center-15., Icon::ARROW_RIGHT, Action::CatalogAdd, 0,
             bool(m_highlight), u"Add to score");
        tool(orderOriginal.right() + 2., fieldY, Icon::DELETE_TANK, Action::CatalogRemove, 0, bool(m_selected), u"Remove instrument");
        tool(right - size, center - 37., Icon::ARROW_UP, Action::CatalogMove, -1, m_selected && *m_selected > 0, u"Move up");
        tool(right - size, center + 7., Icon::ARROW_DOWN, Action::CatalogMove, 1,
             m_selected && *m_selected + 1 < m_plan.size(), u"Move down");
        m_lists[2]=RectF(chosen,listY,rosterW,height);
        if(m_plan.empty())multilineLabel(painter,m_lists[2].adjusted(8.,8.,-8.,-8.),uiOriginal(u"musescore",u"instruments",u"Choose your instruments by adding them to this list"),12,ink,AlignCenter);
        if(m_orderMenu&&order.isValid()){
            dropdownAnchor=order;dropdownAction=Action::CatalogOrder;dropdownSelected=int(m_order);
            // Desktop repository orders first; Custom is the final fallback.
            for(size_t i=1;i<=instrumentOrders.size();++i)dropdownItems.emplace_back(int(i),orderTitle(i));
            dropdownItems.emplace_back(0,orderTitle(0));
        }
        {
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
    if(m_genreMenu&&genre.isValid()){
        dropdownAnchor=genre;dropdownAction=Action::CatalogGenre;dropdownSelected=int(m_genre);
        const auto common=std::find_if(mu::engraving::instrumentGenres.begin(),mu::engraving::instrumentGenres.end(),[](const auto* g){return g->id==u"common";});
        const size_t commonIndex=common==mu::engraving::instrumentGenres.end()?0:size_t(common-mu::engraving::instrumentGenres.begin())+1;
        if(commonIndex)dropdownItems.emplace_back(int(commonIndex),translatedInstrument(m_genres[commonIndex]));
        dropdownItems.emplace_back(0,uiText(u"All instruments"));
        for(size_t i=1;i<m_genres.size();++i)if(i!=commonIndex)dropdownItems.emplace_back(int(i),translatedInstrument(m_genres[i]));
    }
    if(newInstrumentSelection()){
        const double w=std::min(132.,(right-left-24.)/3.);
        if(m_highlight){const auto* item=instrumentAt(*m_highlight);if(item)drawFormText(painter,RectF(left,footer,std::max(1.,right-left-3*w-36.),30.),uiInstrument(item->description,instrumentCatalog()[*m_highlight].identifier,u"description"),true,{},AlignVCenter);}
        wizardButton(painter,buttons,RectF(right-3*w-24.,footer,w,30.),uiText(u"Cancel"),Action::CatalogCancel);
        wizardButton(painter,buttons,RectF(right-2*w-12.,footer,w,30.),uiText(u"Next"),Action::CatalogDetails,0,false,canFinish());
        wizardButton(painter,buttons,RectF(right-w,footer,w,30.),uiText(u"Done"),Action::CatalogDone,0,true,canFinish());
    }else{
        const double w=std::min(132.,(right-left-12.)/2.);
        const RectF cancel(right-2*w-12.,footer,w,30.),ok(right-w,footer,w,30.);
        windowTheme::fill(painter,cancel,windowTheme::raised);
        windowTheme::fill(painter,ok,canFinish()?windowTheme::active:windowTheme::secondary);
        textButton(painter,buttons,cancel,u"Cancel",Action::CatalogCancel);
        textButton(painter,buttons,ok,u"OK",Action::CatalogDone,0,false,canFinish());
    }
    if(!instrumentDropdownOpen())return;
    if(!dropdownAnchor.isValid()||dropdownItems.empty()){
        // An anchor may become unavailable after a resize/cutout change.
        dismissInstrumentDropdown();return;
    }
    constexpr double menuPad=4.,itemH=24.;
    const double menuW=std::clamp(dropdownAnchor.width()+2*menuPad,48.,std::max(48.,panel.width()-12.));
    const double innerH=std::min(itemH*dropdownItems.size(),std::max(itemH,panel.height()-20.));
    const double menuH=innerH+2*menuPad;
    const auto selectedIt=std::find_if(dropdownItems.begin(),dropdownItems.end(),[&](const auto& item){return item.first==dropdownSelected;});
    const size_t selectedRow=selectedIt==dropdownItems.end()?0:size_t(selectedIt-dropdownItems.begin());
    m_dropdownOverflow=std::max(0.,itemH*dropdownItems.size()-innerH);
    const double initialOffset=std::clamp(selectedRow*itemH,0.,m_dropdownOverflow);
    if(m_dropdownInitial){m_dropdownOffset=initialOffset;m_dropdownInitial=false;}
    m_dropdownOffset=std::clamp(m_dropdownOffset,0.,m_dropdownOverflow);
    const double preferredY=dropdownAnchor.center().y()-menuPad-itemH*.5-selectedRow*itemH+initialOffset;
    const RectF menu(std::clamp(dropdownAnchor.left()-menuPad,panel.left()+4.,panel.right()-menuW-4.),
                     std::clamp(preferredY,panel.top()+4.,panel.bottom()-menuH-4.),menuW,menuH);
    // Keep menu bounds stable while its own rows scroll. The ordinary lists
    // continue rendering unchanged but are no longer keyboard/pointer targets.
    windowTheme::menuFrame(painter,menu);
    m_dropdownViewport=menu.adjusted(menuPad,menuPad,-menuPad,-menuPad);
    const auto dismiss=buttons.empty()?panel:buttons.front().bounds;
    buttons.clear();buttons.push_back({dismiss,Action::BlockInput});
    painter.save();painter.setClipRect(m_dropdownViewport);
    const auto rows=listScrollContent(m_dropdownViewport,dropdownItems.size()*itemH);
    for(size_t i=size_t(m_dropdownOffset/itemH);i<dropdownItems.size();++i){
        const double y=m_dropdownViewport.top()+i*itemH-m_dropdownOffset;
        if(y>=m_dropdownViewport.bottom())break;
        const auto row=uiFitRow(painter,RectF(rows.left(),y,rows.width(),itemH),24.);
        if(!row.isValid())continue;
        const auto& item=dropdownItems[i];
        textButton(painter,buttons,row,item.second,dropdownAction,item.first,item.first==dropdownSelected,true,true,rows);
    }
    painter.restore();drawListScrollBar(painter,m_dropdownViewport,dropdownItems.size()*itemH,m_dropdownOffset,&buttons);
}

void CatalogPicker::paintScoreInfo(Painter& painter,std::vector<EditorButton>& buttons,const RectF& screen,const RectF& panel)
{
    using Icon=ui::IconCode::Code;
    painter.fillRect(screen,windowTheme::scrim(85));
    buttons.clear();buttons.push_back({screen,Action::BlockInput});
    windowTheme::frame(painter,panel);
    // Keep the outer wizard stable, but ordinary form controls retain
    // desktop-like content proportions instead of expanding to fill it.
    const double width=std::min(984.,std::max(1.,panel.width()-24.)),gap=std::clamp(width*.0203,8.,20.);
    const double left=panel.center().x()-width*.5,right=left+width,top=panel.top()+14.,bottom=panel.bottom()-46.;
    static const char16_t* major[]={u"C major",u"G major",u"D major",u"A major",u"E major",u"B major",u"F♯ major",u"C♯ major",u"Open/Atonal",u"F major",u"B♭ major",u"E♭ major",u"A♭ major",u"D♭ major",u"G♭ major",u"C♭ major"};
    static const char16_t* minor[]={u"A minor",u"E minor",u"B minor",u"F♯ minor",u"C♯ minor",u"G♯ minor",u"D♯ minor",u"A♯ minor",u"Open/Atonal",u"D minor",u"G minor",u"C minor",u"F minor",u"B♭ minor",u"E♭ minor",u"A♭ minor"};
    const int key=m_settings.atonal?8:m_settings.keyFifths>=0?m_settings.keyFifths:8-m_settings.keyFifths;
    auto keyIcon=[](int index){return Icon(int(Icon::KEY_SIGNATURE_NONE)+(index==8?0:index>8?index-1:index));};
    // Upstream MuseScore icon font places the staff signs in consecutive glyphs.
    auto keyName=[&](int index){return uiOriginal(u"musescore",u"project/newscore",(m_minorKey?minor:major)[index]);};
    auto keyCard=[&](RectF r,int index,bool selected,Action action,int arg){
        if(selected||arg==100)windowTheme::fill(painter,r,selected?windowTheme::selected:windowTheme::track);
        Font glyph(u"MusescoreIcon",Font::Type::Icon);glyph.setPointSizeF(std::clamp(std::min(r.width()*.78,r.height()*.80),20.,64.)*72./draw::DPI);painter.setFont(glyph);painter.setPen(Pen(windowTheme::title));
        painter.drawText(RectF(r.left()+4.,r.top()+2.,r.width()-8.,std::max(18.,r.height()*.65)),AlignCenter,String::fromUcs4(static_cast<char32_t>(keyIcon(index))));
        label(painter,RectF(r.left()+2.,r.top()+r.height()*.66,r.width()-4.,std::min(24.,r.height()*.30)),keyName(index),12,windowTheme::title,AlignCenter);
        buttons.push_back({r,action,arg,keyName(index),selected});
    };
    auto meterText=[&](){return String::number(m_settings.numerator)+u"/"+String::number(m_settings.denominator);};
    auto meterGlyph=[&](RectF r,int type,int n,int d){
        // Meter digits are one compact stacked symbol, not two independent
        // labels separated by whatever height the surrounding card has.
        const double row=std::min(60.,r.height()*.65)*.5;
        Font font(u"Bravura",Font::Type::MusicSymbol);font.setPointSizeF(std::clamp(type?r.height()*.62:row*2.6,12.,type?52.:66.)*72./draw::DPI);
        painter.setFont(font);painter.setPen(Pen(windowTheme::title));
        if(type){painter.drawText(r,AlignCenter,String::fromUcs4(type==1?0xE08A:0xE08B));return;}
        auto digits=[](int count){String result;const auto text=String::number(count);for(size_t i=0;i<text.size();++i)result+=String::fromUcs4(0xE080+text[i]-u'0');return result;};
        painter.drawText(RectF(r.left(),r.center().y()-row,r.width(),row),AlignCenter,digits(n));
        painter.drawText(RectF(r.left(),r.center().y(),r.width(),row),AlignCenter,digits(d));
    };
    wizardHeading(painter,RectF(left,top,width,30.),uiOriginal(u"musescore",u"project/newscore",u"Additional score information"),15,AlignCenter);
    const bool roomy=panel.height()>=500.;
    const double cardY=top+(roomy?83.:48.),cardH=std::clamp((bottom-cardY)*.38,48.,120.);
    const char16_t* titles[]={u"Key signature",u"Time signature",u"Tempo",u"Measures"};
    const Action actions[]={Action::CatalogKey,Action::CatalogBeats,Action::CatalogTempo,Action::CatalogMeasures};
    const double cardW=(width-3*gap)/4.;
    for(int i=0;i<4;++i){const RectF card(left+i*(cardW+gap),cardY,cardW,cardH);
        wizardHeading(painter,RectF(card.left(),card.top()-27.,card.width(),20.),i==3?uiOriginal(u"musescore",u"project/newscore",u"Measures"):uiText(titles[i]),12);
        if(i==0) keyCard(card,key,m_infoPopup==1,actions[i],100);
        else if(i==1){windowTheme::fill(painter,card,m_infoPopup==2?windowTheme::selected:windowTheme::track);meterGlyph(card.adjusted(5.,5.,-5.,-5.),m_settings.meterType,m_settings.numerator,m_settings.denominator);buttons.push_back({card,actions[i],100,meterText(),m_infoPopup==2});}
        else {
            windowTheme::fill(painter,card,m_infoPopup==i+1?windowTheme::selected:windowTheme::track);
            if(i==2){
                const char32_t code=m_settings.tempoBeatUnit==16?0xE1D9:m_settings.tempoBeatUnit==8?0xE1D7:m_settings.tempoBeatUnit==4?0xE1D5:m_settings.tempoBeatUnit==2?0xE1D3:0xE1D2;
                Font glyph(u"Bravura",Font::Type::MusicSymbol);glyph.setPointSizeF(std::clamp(card.height()*.34,15.,38.)*72./draw::DPI);
                Font valueFont(u"Studio UI",Font::Type::Text);valueFont.setPointSizeF(std::clamp(card.height()*.19,13.,22.)*72./draw::DPI);
                const String note=String::fromUcs4(code)+(m_settings.dottedTempo?String::fromUcs4(0xE1E7):String());
                const auto bpm=String(u"= ")+String::number(m_settings.bpm?m_settings.bpm:m_savedTempo);
                const std::array<UiInlineRun,2> runs{{{glyph,note,windowTheme::title,UiInlineAnchor::InkBottom},{valueFont,bpm,windowTheme::title}}};
                drawInlineUiLabel(painter,card.adjusted(5.,0.,-5.,0.),runs,AlignCenter,4.);
                buttons.push_back({card,actions[i],100,bpm,m_infoPopup==i+1});
            }else{
                const auto count=uiOriginal(TranslatableString("project/newscore","%Ln measure(s),",nullptr,m_settings.measures));
                const auto pickup=m_settings.pickupBeats?uiOriginal(u"musescore",u"project/newscore",u"pickup:")+u" "+String::number(m_settings.pickupBeats)+u"/"+String::number(m_settings.pickupDenominator):uiOriginal(u"musescore",u"project/newscore",u"no pickup");
                const auto text=count+u"\n"+pickup;
                multilineLabel(painter,card.adjusted(4.,0.,-4.,0.),text,14,windowTheme::title,AlignCenter);
                buttons.push_back({card,actions[i],100,text,m_infoPopup==i+1});
            }
        }
    }
    // Upstream uses 60dp form rows, 20dp spacing and 120dp cards.
    // Reduce gaps before field heights on short mobile viewports.
    const double fieldsTop=cardY+cardH+std::clamp((bottom-cardY-cardH-180.)*.20,12.,33.);
    const double rowGap=std::clamp((bottom-fieldsTop-210.)*.5,0.,20.);
    const double fieldH=std::clamp((bottom-fieldsTop-2.*rowGap-4.)/3.,24.,60.);
    const double cw=(width-gap)/2.;
    const int order[]={0,2,1,3,4};
    for(int i=0;i<5;++i){
        const int n=order[i];const auto& field=scoreMetadataFields[n];const auto& value=m_metadata.*(field.value);
        const RectF box(left+(i%2)*(cw+gap),fieldsTop+(i/2)*(fieldH+rowGap),i==4?width:cw,fieldH);
        wizardHeading(painter,box.adjusted(0.,0.,0.,-fieldH+17.),uiText(field.label),12);
        const double inputH=std::max(10.,std::min(30.,fieldH-17.));
        const double editY=box.top()+std::max(15.,fieldH-inputH-3.);
        const double editH=i==4&&roomy?std::max(inputH,std::min(90.,bottom-editY-25.)):inputH;
        const RectF edit(box.left(),editY,box.width(),editH);
        drawFormFieldSurface(painter,edit);
        const auto placeholder=n==2?uiOriginal(u"musescore",u"project",u"Composer / arranger"):n==0?uiText(u"Untitled score"):String();
        if(i==4)multilineLabel(painter,edit.adjusted(10.,4.,-10.,-4.),value,12,windowTheme::title,AlignLeft|AlignTop);
        else drawFormText(painter,edit.adjusted(10.,0.,-10.,0.),value.empty()?placeholder:value,!value.empty(),{},AlignVCenter);
        formHit(buttons,edit,Action::MetadataField,n,uiText(field.label));
    }
    const double bw=std::min(132.,(width-24.)/3.),footerRight=panel.right()-16.;
    wizardButton(painter,buttons,RectF(footerRight-3*bw-24.,bottom,bw,30.),uiText(u"Cancel"),Action::CatalogCancel);
    wizardButton(painter,buttons,RectF(footerRight-2*bw-12.,bottom,bw,30.),uiText(u"Back"),Action::CatalogDetailsBack);
    wizardButton(painter,buttons,RectF(footerRight-bw,bottom,bw,30.),uiText(u"Done"),Action::CatalogDone,0,true,canFinish());
    if(!m_infoPopup)return;
    // Popup replaces hit map while keeping surrounding form visible. Outside tap closes.
    const int popupKind=m_infoPopup;
    buttons.clear();buttons.push_back({screen,Action::CatalogDetailsBack});
    const double pw=std::min(popupKind==1?724.:popupKind==2?272.:popupKind==3?420.:310.,width);
    const double ph=std::min(popupKind==1?276.:popupKind==4?276.:popupKind==3?216.:225.,panel.height()-18.);
    const double anchor=left+(popupKind-1)*(cardW+gap)+cardW*.5;
    const double px=std::clamp(anchor-pw*.5,left,right-pw);
    const double preferredY=cardY+cardH+12.;
    const double py=preferredY+ph<=panel.bottom()-8.?preferredY:cardY-ph-12.>=panel.top()+8.?cardY-ph-12.:std::clamp(preferredY,panel.top()+8.,panel.bottom()-ph-8.);
    const RectF popup(px,py,pw,ph);
    windowTheme::menuFrame(painter,popup);
    // Paint the pointer after the frame/shadow, only where a real gap exists.
    const bool below=py>=cardY+cardH+9.,above=popup.bottom()<=cardY-9.;
    if(below||above){
        const double arrow=std::clamp(anchor,popup.left()+14.,popup.right()-14.);
        const double edge=below?popup.top():popup.bottom(),sign=below?-1.:1.;
        painter.save();painter.setNoPen();painter.setBrush(windowTheme::background);
        const std::array<PointF,3> tip{PointF(arrow-10.,edge-sign),PointF(arrow,edge+9.*sign),PointF(arrow+10.,edge-sign)};
        painter.drawConvexPolygon(tip.data(),tip.size());painter.restore();
    }
    const double margin=std::clamp(pw*.065,8.,20.);
    const double x=popup.left()+margin,y=popup.top()+margin,w=pw-2*margin;
    RectF denominatorAnchor;
    if(popupKind==1){
        const double tw=std::min(90.,w*.4);const std::array cells{RectF(popup.center().x()-tw-2.,y,tw,28.),RectF(popup.center().x()+2.,y,tw,28.)};
        drawSelectionGroup(painter,cells,int(m_minorKey),controlMotionKey(Action::CatalogKey,101,108),false);
        for(int i=0;i<2;++i){const auto name=uiOriginal(u"musescore",u"project/newscore",i?u"Minor":u"Major",u"key signature mode");if(m_minorKey==bool(i))wizardHeading(painter,cells[i],name,13,AlignCenter);else label(painter,cells[i],name,13,windowTheme::muted,AlignCenter);buttons.push_back({cells[i],Action::CatalogKey,101+i,name,m_minorKey==bool(i)});}
        const int cols=pw>=510.?8:4;const int lines=16/cols;
        const double hh=(ph-2*margin-42.)/lines,ww=w/cols;
        for(int i=0;i<16;++i)keyCard(RectF(x+(i%cols)*ww,y+38.+(i/cols)*hh,ww-3.,hh-3.),i,i==key,Action::CatalogKey,110+i);
    }else if(popupKind==2){
        const double h=(ph-2*margin)/3.;
        const RectF fraction(x,y,w,h-4.);
        drawFormRadio(painter,RectF(x+8.,fraction.center().y()-10.,20.,20.),m_settings.meterType==0,true,{},radioMotionKey(Action::CatalogBeats,101));
        buttons.push_back({fraction,Action::CatalogBeats,101,uiText(u"Fraction"),m_settings.meterType==0});
        const double boxH=std::min(30.,h-4.),boxY=fraction.center().y()-boxH*.5;
        const double available=w-44.,numW=std::max(60.,available*.54);
        drawFormStepper(painter,buttons,RectF(x+44.,boxY,numW,boxH),String::number(m_settings.numerator),Action::CatalogBeats,-1,1,m_settings.meterType==0,true,true);
        label(painter,RectF(x+44.+numW,boxY,16.,boxH),u"/",13,windowTheme::title,AlignCenter);
        const RectF denominator(x+60.+numW,boxY,std::max(28.,available-numW-16.),boxH);
        drawFormField(painter,denominator,String::number(m_settings.denominator),m_settings.meterType==0,FormAffordance::Choice,m_denominatorMenu==1);
        formHit(buttons,denominator,Action::CatalogBeatUnit,100,String::number(m_settings.denominator),m_settings.meterType==0);denominatorAnchor=denominator;
        for(int kind=1;kind<=2;++kind){
            const RectF option(x,y+kind*h,w,h-4.);
            // A radio has its own selected indicator; do not paint a second
            // selected surface around the engraving symbol or its circle.
            drawFormRadio(painter,RectF(x+8.,option.center().y()-10.,20.,20.),m_settings.meterType==kind,true,{},radioMotionKey(Action::CatalogBeats,101+kind));
            meterGlyph(RectF(x+36.,option.center().y()-28.,56.,56.),kind,4,4);
            buttons.push_back({option,Action::CatalogBeats,101+kind,kind==1?String(u"4/4"):String(u"2/2"),m_settings.meterType==kind});
        }
    }else{
        const double h=(ph-2*margin)/4.;
        auto checkRow=[&](RectF r,const String& title,bool checked,Action action,int argument){
            drawCheckbox(painter,RectF(r.left()+4.,r.center().y()-10.,20.,20.),checked);
            label(painter,r.adjusted(30.,0.,0.,0.),title,12,windowTheme::title);
            buttons.push_back({r,action,argument,title,checked});
        };
        if(popupKind==3){
            const auto title=uiOriginal(u"musescore",u"project/newscore",u"Show tempo marking on my score");
            checkRow(RectF(x,y,w,h-3.),title,m_settings.bpm>0,Action::CatalogTempo,101);
            const char32_t glyphs[]={0xE1D9,0xE1D7,0xE1D5,0xE1D3,0xE1D2};
            const char16_t* names[]={u"16th note",u"Dotted 16th note",u"Eighth note",u"Dotted eighth note",u"Quarter note",u"Dotted quarter note",u"Half note",u"Dotted half note",u"Whole note"};
            const int cols=w>=315.?9:5, rows=(9+cols-1)/cols;
            const double cellW=w/cols,cellH=std::min(38.,(2*h-4.)/rows);
            painter.fillRect(RectF(x,y+h,w,1.),windowTheme::divider);
            for(int i=0;i<9;++i){
                const RectF cell(x+(i%cols)*cellW,y+h+std::max(2.,(2*h-rows*cellH)*.5)+(i/cols)*cellH,cellW-2.,cellH-2.);
                const bool checked=m_settings.tempoBeatUnit==(16>>(i/2))&&m_settings.dottedTempo==(i%2==1);
                windowTheme::segmentedSurface(painter,cell,checked,m_settings.bpm>0);
                Font glyph(u"Bravura",Font::Type::MusicSymbol);glyph.setPointSizeF(std::clamp(cellH*.55,11.,24.)*72./draw::DPI);
                painter.setFont(glyph);painter.setPen(Pen(m_settings.bpm>0?windowTheme::title:windowTheme::muted));
                painter.drawText(cell,AlignCenter,String::fromUcs4(glyphs[i/2])+(i%2?String::fromUcs4(0xE1E7):String()));
                if(m_settings.bpm>0)buttons.push_back({cell,Action::CatalogTempoUnit,110+i,uiOriginal(u"musescore",u"project/newscore",names[i]),checked});
            }
            label(painter,RectF(x+w*.20,y+3*h,w*.12,h-3.),u"=",14,windowTheme::title,AlignCenter);
            drawFormStepper(painter,buttons,RectF(x+w*.32,y+3*h+std::max(0.,(h-30.)*.5),w*.4,std::min(30.,h-3.)),String::number(m_settings.bpm?m_settings.bpm:m_savedTempo),Action::CatalogTempo,-1,1,m_settings.bpm>0,m_settings.bpm>20,m_settings.bpm<400);
        }else{
            checkRow(RectF(x,y,w,h*.7),uiOriginal(u"musescore",u"project/newscore",u"Create pickup measure"),m_settings.pickupBeats>0,Action::CatalogPickup,102);
            const double boxH=std::min(30.,h*.65),numW=w*.43;
            drawFormStepper(painter,buttons,RectF(x+4.,y+h*.82,numW,boxH),String::number(m_settings.pickupBeats?m_settings.pickupBeats:m_savedPickup),Action::CatalogPickup,-1,1,m_settings.pickupBeats>0,m_settings.pickupBeats>1,true);
            label(painter,RectF(x+numW+7.,y+h*.82,18.,boxH),u"/",13,windowTheme::title,AlignCenter);
            const RectF denominator(x+numW+28.,y+h*.82,w*.30,boxH);
            drawFormField(painter,denominator,String::number(m_settings.pickupDenominator),m_settings.pickupBeats>0,FormAffordance::Choice,m_denominatorMenu==2);
            formHit(buttons,denominator,Action::CatalogPickup,103,String::number(m_settings.pickupDenominator),m_settings.pickupBeats>0);denominatorAnchor=denominator;
            painter.fillRect(RectF(x,y+1.75*h,w,1.),windowTheme::divider);
            label(painter,RectF(x,y+2*h,w,h*.5),uiOriginal(u"musescore",u"project/newscore",u"Initial number of measures"),12,windowTheme::title);
            drawFormStepper(painter,buttons,RectF(x,y+2.5*h,w*.58,h*.5),String::number(m_settings.measures),Action::CatalogMeasures,-1,1,true,m_settings.measures>1,m_settings.measures<256);
            multilineLabel(painter,RectF(x,y+3*h,w,h-3.),uiOriginal(u"musescore",u"project/newscore",u"Hint: You can also add & delete measures after you have created your score"),11,windowTheme::muted,AlignTop);
        }

    }
    if(m_denominatorMenu){
        const double dw=std::min(120.,width),dh=std::min(8*29.+8.,panel.height()-14.);
        const double dx=denominatorAnchor.isValid()?std::clamp(denominatorAnchor.left(),panel.left()+8.,panel.right()-dw-8.):panel.center().x()-dw*.5;
        const double dy=denominatorAnchor.isValid()?std::clamp(denominatorAnchor.bottom(),panel.top()+8.,panel.bottom()-dh-8.):panel.center().y()-dh*.5;
        const RectF menu(dx,dy,dw,dh);
        windowTheme::menuFrame(painter,menu);buttons.clear();buttons.push_back({screen,Action::CatalogDetailsBack});
        for(int i=0;i<8;++i){
            const int d=1<<i;const double h=(dh-8.)/8.;
            textButton(painter,buttons,RectF(menu.left()+4.,menu.top()+4.+i*h,dw-8.,h),String::number(d),m_denominatorMenu==1?Action::CatalogBeatUnit:Action::CatalogPickup,1000+d,d==(m_denominatorMenu==1?m_settings.denominator:m_settings.pickupDenominator),true,true);
        }
    }
}

RectF CatalogPicker::paint(Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen, const RectF& panel)
{
    if (!isOpen()) {
        return {};
    }
    if (m_showDetails) {
        m_lists = {};
        paintScoreInfo(painter,buttons,screen,panel);return panel;
    }
    if (!addingInstruments() && !pickingInstrument()) {
        painter.fillRect(screen, windowTheme::scrim(85));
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
    const double footer=dialog.bottom()-46.;
    if(newInstrumentSelection()){
        wizardTabs(painter,buttons,dialog,false);
        paintInstruments(painter,buttons,dialog.adjusted(0.,52.,0.,0.));
        return dialog;
    }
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
            label(painter, RectF(x + 4., y, available - 5., row), name, 13, windowTheme::title);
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

    wizardTabs(painter,buttons,dialog,m_templates);
    const double usable=right-left,groupWidth=std::min(200.,usable*.21);
    const double separatorGap=std::clamp(usable*.024,8.,24.);
    const double itemLeft=left+groupWidth+separatorGap;
    const double itemWidth=usable*.276;
    const double selectedLeft=itemLeft+itemWidth+std::clamp(usable*.078,24.,78.);
    const double selectedWidth=right-selectedLeft;
    const double titleY=top+61.,searchY=top+97.,listTop=top+135.;
    const double previewTop=searchY,listHeight=std::max(0.,footer-listTop-16.);
    const RectF search=uiFitRow(painter,RectF(itemLeft,searchY,itemWidth,30.),48.);
    wizardSearch(painter,buttons,search,m_query);
    m_lists={RectF(left,searchY,groupWidth,std::max(0.,footer-searchY-16.)),RectF(itemLeft,listTop,itemWidth,listHeight),RectF()};
    wizardHeading(painter,RectF(left,titleY,groupWidth,25.),uiOriginal(u"musescore",u"project/newscore",u"Category"),12);
    wizardHeading(painter,RectF(itemLeft,titleY,itemWidth,25.),uiOriginal(u"musescore",u"project/newscore",u"Template"),12);
    for(double sx:{itemLeft-separatorGap*.5,itemLeft+itemWidth+separatorGap*.5,selectedLeft-separatorGap*.5,right-39.})
        painter.fillRect(RectF(sx,titleY,1.,std::max(0.,footer-titleY-16.)),windowTheme::stroke);

    auto paintList = [&](size_t column, size_t count, const auto& paintRow,int groupSelection=-1,uint64_t groupKey=0,int identity=-1) {
        const RectF& list = m_lists[column];
        if (!list.isValid()) {
            return;
        }
        if(!m_templates)windowTheme::fill(painter,list,windowTheme::fieldColor);
        const double content=count*rowHeight+(uiFitRow(painter,list,24.)!=list?list.height()*.5:0.);
        m_scrollMax[column]=std::max(0.,content-list.height());
        m_scroll[column] = std::clamp(m_scroll[column], 0., m_scrollMax[column]);
        const size_t first = static_cast<size_t>(m_scroll[column] / rowHeight);
        painter.save();
        const auto rows = listScrollContent(list,content);
        painter.setClipRect(rows);
        std::vector<RectF> cells;std::vector<size_t> indices;int selected=-1;
        for(size_t i=first;i<count;++i){
            const double y=list.top()+i*rowHeight-m_scroll[column];if(y>=list.bottom())break;
            const auto fitted=uiFitRow(painter,RectF(rows.left(),y,rows.width(),rowHeight),std::min(100.,rows.width()));
            if(int(i)==groupSelection)selected=int(cells.size());
            cells.push_back(fitted);indices.push_back(i);
        }
        if(groupKey)drawSelectionGroup(painter,cells,selected,groupKey,false,true,SelectionGroupStyle::Rounded,identity);
        for(size_t j=0;j<cells.size();++j)if(cells[j].isValid())paintRow(indices[j],cells[j],rows);
        painter.restore();
        drawListScrollBar(painter,list,content,m_scroll[column],&buttons);
    };

    paintList(0, m_groups.size(), [&](size_t i, const RectF& row, const RectF& list) {
        const auto title=translatedInstrument(m_groups[i].name);
        wizardHeading(painter,row.adjusted(10.,0.,-4.,0.),title,12);
        formHit(buttons,row,Action::CatalogGroup,int(i),title,true,list,i==m_group);
    },int(m_group),controlMotionKey(Action::CatalogGroup,0,106),int(m_group));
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
            const auto title=uiInstrument(items[index].name,items[index].identifier);
            const bool selected=(m_templates&&m_template==index)||(pickingInstrument()&&!m_instruments.empty()&&m_instruments.front()==index);
            drawToggleSurface(painter,row.adjusted(2.,1.,-2.,-1.),Action::CatalogEntry,int(index),selected,true);
            wizardHeading(painter,row.adjusted(10.,0.,-4.,0.),title,12);
            formHit(buttons,row,Action::CatalogEntry,int(index),title,true,list,selected);
        });
        if (matches.empty()) {
            label(painter, m_lists[1], u"No matches", 13, windowTheme::muted, AlignCenter);
        }
    }
    if (!m_templates) {
        paintList(2, m_instruments.size(), [&](size_t i, const RectF& row, const RectF& list) {
            const double controls = pickingInstrument() ? 27. : 98.;
            const RectF name(row.left() + 7., row.top(), row.width() - controls - 8., row.height());
            painter.save();
            painter.setClipRect(name.intersected(list));
            label(painter, name, uiInstrument(instrumentCatalog()[m_instruments[i]].name, instrumentCatalog()[m_instruments[i]].identifier), 13, windowTheme::title);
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

    if(m_templates){
        const RectF preview(selectedLeft,previewTop,std::max(1.,selectedWidth-50.),std::max(1.,footer-previewTop-16.));
        m_previewViewport=preview;
        wizardHeading(painter,RectF(preview.left(),titleY,preview.width(),25.),uiOriginal(u"musescore",u"project/newscore",u"Preview"),12);
        painter.fillRect(preview,windowTheme::withAlpha(windowTheme::muted,88));
        if(m_templatePreview&&m_templatePreview->pageCount()>0&&preview.isValid()){
            const auto paper=m_templatePreview->pageSize(0);
            if(paper.width()>0.&&paper.height()>0.){
                const double pad=std::clamp(preview.height()*.084,8.,37.);
                const double fit=std::min((preview.width()-2*pad)/paper.width(),(preview.height()-2*pad)/paper.height());
                const double scale=std::max(.001,fit*m_previewZoom);
                m_previewOverflow=std::max(0.,paper.height()*scale-preview.height()+8.);
                m_previewOffset=std::clamp(m_previewOffset,0.,m_previewOverflow);
                const double py=m_previewOverflow?preview.top()+4.-m_previewOffset:preview.center().y()-paper.height()*scale*.5;
                painter.save();painter.setClipRect(preview);painter.translate(preview.center().x()-paper.width()*scale*.5,py);painter.scale(scale,scale);
                m_templatePreview->paintPage(painter,0,{},ScorePaper{.printPreview=true});
                painter.restore();
            }
        }
        for(int direction:{1,-1}){
            const RectF zoom(right-29.,preview.center().y()+(direction>0?-32.:4.),28.,28.);
            const bool enabled=direction>0?m_previewZoom<4.:m_previewZoom>1.;
            windowTheme::fill(painter,zoom,enabled?windowTheme::track:windowTheme::secondary);
            iconButton(painter,buttons,zoom,direction>0?ui::IconCode::Code::ZOOM_IN:ui::IconCode::Code::ZOOM_OUT,Action::CatalogTemplateSetup,direction,false,enabled);
        }
    }

    const double bw=std::min(132.,(right-left-24.)/3.);
    wizardButton(painter,buttons,RectF(right-3*bw-24.,footer,bw,30.),uiText(u"Cancel"),Action::CatalogCancel);
    wizardButton(painter,buttons,RectF(right-2*bw-12.,footer,bw,30.),uiText(u"Next"),Action::CatalogDetails,0,false,canFinish());
    wizardButton(painter,buttons,RectF(right-bw,footer,bw,30.),uiText(u"Done"),Action::CatalogDone,0,true,canFinish());
    return dialog;
}
}
