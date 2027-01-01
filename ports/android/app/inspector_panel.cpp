// SPDX-License-Identifier: GPL-3.0-only
// Adapted from src/inspector/qml/MuseScore/Inspector (MuseScore Limited and contributors).
#include "ui_text_fit.h"
#include "list_scrollbar.h"
#include "inspector_panel.h"

#include <algorithm>
#include "draw/fontmetrics.h"
#include "draw/types/fontstypes.h"
#include "interface_preferences.h"
#include "layout_dialog.h"
#include "reset_arrow.h"
#include "score_session.h"
#include "window_theme.h"
#include <array>
#include "form_controls.h"
#include "ui_cutout_controls.h"

namespace muse::android {
namespace {
using namespace draw;
using Icon = ui::IconCode::Code;
using Field = ItemProperty;
using Control = ItemPropertyControl;

// InspectorForm.qml uses 12 px margins and section spacing. Lay out once before
// painting so closing a section at the bottom also clamps its hit rectangles.
struct Cell {
    enum Kind { TabLabel, Glyph, Paint, Header, Expandable, Check, Eye, Button, Caption, Value, NumericValue, Swatch, Symbol, GridBox, Spinner, BigIcon, RadioGlyph, TremoloCurve };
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
    RectF clip {};
    std::vector<std::pair<int, int>> points {};
    bool groupPainted=false;
};


void drawCellContent(Painter& painter, std::vector<EditorButton>& buttons, const RectF& panel, const Cell& cell, double scroll)
{
    using namespace windowTheme;
    const RectF rect = cell.bounds.translated(0., -scroll);
    const auto hit = rect.intersected(panel);
    if (!hit.isValid()) {
        return;
    }
    if (cell.action == Action::InspectorReset && cell.kind == Cell::Symbol) {
        // Shared transparent reset icon, with no hit target when disabled.
        drawResetArrow(painter, buttons, rect, cell.action, cell.argument, cell.enabled, panel);
        return;
    }
    if (cell.kind == Cell::TremoloCurve) {
        painter.save();
        painter.setClipRect(hit);
        windowTheme::fill(painter, rect, windowTheme::fieldColor);
        const double dx = rect.width() / 13., dy = rect.height() / 33.;
        const double x0 = rect.left() + dx / 2, y0 = rect.top() + dy / 2;
        for (int col = 0; col < 13; ++col) {
            Pen pen(col % 3 ? windowTheme::scrollbar : title);
            painter.setPen(pen);
            painter.drawLine(x0 + col * dx, y0, x0 + col * dx, y0 + 32 * dy);
        }
        for (int r = 0; r < 33; ++r) {
            Pen pen(r % 8 ? windowTheme::scrollbar : title);
            if (r == 16) pen.setWidthF(3);
            painter.setPen(pen);
            painter.drawLine(x0, y0 + r * dy, x0 + 12 * dx, y0 + r * dy);
        }
        std::vector<PointF> points;
        for (const auto& [time, pitch] : cell.points)
            points.emplace_back(x0 + std::round(time * 12. / 60) * dx, y0 + (16 - std::round(pitch * 32. / 400)) * dy);
        Pen line(windowTheme::error);
        line.setWidthF(3.);
        painter.setPen(line);
        for (size_t i = 1; i < points.size(); ++i) painter.drawLine(points[i-1], points[i]);
        painter.setPen(PenStyle::NoPen);
        painter.setBrush(Brush(windowTheme::accent));
        for (const auto& point : points) painter.drawEllipse(point, 5, 5);
        painter.restore();
        if (cell.enabled) for (int col = 0; col < 13; ++col) for (int r = 0; r < 33; ++r) {
            const auto area = RectF(rect.left() + dx * col, rect.top() + dy * r, dx, dy).intersected(panel);
            if (area.isValid()) buttons.push_back({area, Action::InspectorTremoloPoint, col * 33 + r});
        }
        return;
    }
    if (cell.enabled && cell.kind != Cell::Caption && cell.kind != Cell::GridBox) {
        buttons.push_back({ hit, cell.action, cell.argument, cell.text, cell.active });
    }
    auto area = rect;
    auto icon = cell.icon;
    if (cell.kind==Cell::Value) {
        drawFormField(painter,rect,cell.text,cell.enabled,
                      icon==Icon::SMALL_ARROW_DOWN?FormAffordance::Choice:FormAffordance::Edit,
                      cell.active);
        return;
    }
    if (cell.kind==Cell::NumericValue) {
        drawFormField(painter,rect,cell.text,cell.enabled);
        return;
    }
    bool centered = false;
    switch (cell.kind) {
    case Cell::TremoloCurve: return;
    case Cell::Paint:
        {ScopedLiteralColors literal(uiCutoutPainter(painter));windowTheme::fill(painter,rect,Color((cell.argument >> 16)&255,(cell.argument >> 8)&255,cell.argument&255));}
        if (cell.active) {
            windowTheme::outline(painter, rect, accent, 2., windowTheme::controlRadius);
        }
        return;
    case Cell::GridBox:
        windowTheme::fill(painter, rect, windowTheme::fieldColor);
        return;
    case Cell::Spinner:
        drawFormStepGlyph(painter,rect,cell.argument<0?-1:1,cell.enabled);
        return;
    case Cell::BigIcon:
        drawToggleSurface(painter,rect,cell.action,cell.argument,cell.active,cell.enabled,windowTheme::active,windowTheme::raised);
        drawEditorIcon(painter, RectF(rect.left(), rect.top() + 3., rect.width(), 39.), icon, cell.enabled);
        label(painter, rect.adjusted(0., 41., 0., 0.), cell.text, 12, cell.enabled ? title : stroke, AlignCenter);
        return;
    case Cell::Glyph: {
        drawToggleSurface(painter,rect,cell.action,cell.argument,cell.active,cell.enabled);
        Font music(u"Bravura", Font::Type::MusicSymbol);
        music.setPointSizeF(30. * 72. / draw::DPI);
        painter.setFont(music);
        painter.setPen(Pen(title));
        painter.drawText(rect, AlignCenter, cell.glyph);
        return;
    }
    case Cell::TabLabel:
        if(!cell.groupPainted){auto off=windowTheme::raised;if(!cell.enabled)off.setAlpha(112);drawToggleSurface(painter,windowTheme::segmentedSurfaceBounds(rect),cell.action,cell.argument,cell.active&&cell.enabled,cell.enabled,windowTheme::selected,off,98);}
        centered = true;
        break;
    case Cell::Header:
        if (cell.mixed) painter.fillRect(RectF(panel.left(), rect.top() - 8., panel.width(), 1.), stroke);
        [[fallthrough]];
    case Cell::Expandable:
        icon = cell.active ? Icon::SMALL_ARROW_DOWN : Icon::SMALL_ARROW_RIGHT;
        break;
    case Cell::Check: {
        const RectF box(rect.left(), rect.center().y() - 10., 20., 20.);
        drawCheckbox(painter,box,cell.active,cell.mixed,cell.enabled,{windowTheme::check,windowTheme::onCheck},controlMotionKey(cell.action,cell.argument,3));
        area = rect.adjusted(26., 0., 0., 0.);
        break;
    }
    case Cell::Eye:
        icon = cell.active ? Icon::EYE_OPEN : Icon::EYE_CLOSED;
        break;
    case Cell::RadioGlyph:
        if(!cell.groupPainted)drawToggleSurface(painter,rect,cell.action,cell.argument,cell.active,cell.enabled);
        drawEditorIcon(painter, rect, icon, cell.enabled);
        return;
    case Cell::Symbol:
    case Cell::Button:
    case Cell::Value: case Cell::NumericValue: return; // canonical fields above
    case Cell::Swatch:
        if (cell.kind == Cell::Swatch) {
            drawFormFieldSurface(painter,rect,cell.enabled);
        } else if (!cell.groupPainted && cell.action != Action::InspectorReset && cell.action != Action::InspectorSaveStyle) {
            drawToggleSurface(painter,rect,cell.action,cell.argument,cell.active,cell.enabled,windowTheme::active,windowTheme::raised);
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
            {ScopedLiteralColors literal(uiCutoutPainter(painter));windowTheme::fillRadius(painter,rect.adjusted(1.,1.,-1.,-1.),Color::fromString(cell.text),controlRadius-1.);}
            return;
        }
        break;
    case Cell::Caption: break;
    }
    const auto color=cell.enabled?title:windowTheme::disabled;
    const auto alignment=centered?AlignCenter:AlignVCenter;
    Font font(u"Studio UI",Font::Type::Text);font.setPointSizeF(12.*72./draw::DPI);
    font.setBold(cell.kind==Cell::Header||cell.kind==Cell::Expandable||cell.kind==Cell::TabLabel);
    if(icon!=Icon::NONE&&!cell.text.empty()){
        const bool heading=cell.kind==Cell::Header||cell.kind==Cell::Expandable;
        const double glyphWidth=heading?13.:cell.kind==Cell::Eye?30.:22.;
        Font iconFont(u"MusescoreIcon",Font::Type::Icon);iconFont.setPointSizeF(18.*72./draw::DPI);
        const std::array<UiInlineRun,2> runs{{{iconFont,String::fromUcs4(static_cast<char32_t>(icon)),color,UiInlineAnchor::OpticalCenter,glyphWidth},{font,cell.text,color}}};
        drawInlineUiLabel(painter,area,runs,alignment,1.);
    }else if(icon!=Icon::NONE)drawEditorIcon(painter,area,icon,cell.enabled);
    else{painter.setPen(Pen(color));drawFittedUiText(painter,area,alignment,cell.text,font);}

}

void drawCell(Painter& painter, std::vector<EditorButton>& buttons, const RectF& panel, const Cell& cell, double scroll)
{
    if (!cell.clip.isValid()) {
        drawCellContent(painter, buttons, panel, cell, scroll);
        return;
    }
    const auto clip = panel.intersected(cell.clip.translated(0., -scroll));
    if (!clip.isValid()) return;
    painter.save();
    painter.setClipRect(clip);
    drawCellContent(painter, buttons, clip, cell, scroll);
    painter.restore();
}

// Layout semantic rows after scroll, so only rows physically touching the
// camera change. Never alter measured content height or scroll offset.
void drawCells(Painter& painter,std::vector<EditorButton>& buttons,const RectF& panel,
               const std::vector<Cell>& cells,double scroll)
{
    const auto* provider=uiCutoutPainter(painter);
    const bool cutout=provider&&provider->uiCutoutsActive();
    auto adjusted=cells;
    if(cutout){
    std::vector<bool> done(cells.size(),false);
    for(size_t i=0;i<cells.size();++i){
        if(done[i])continue;
        const auto& first=cells[i];
        const auto firstRect=first.bounds.translated(0.,-scroll);
        if(!firstRect.intersects(panel)||first.kind==Cell::GridBox){done[i]=true;continue;}
        std::vector<size_t> indices;
        std::vector<RectF> preferred;
        double l=firstRect.left(),r=firstRect.right();
        for(size_t j=i;j<cells.size();++j){
            const auto& cell=cells[j];const auto rect=cell.bounds.translated(0.,-scroll);
            if(done[j]||cell.kind==Cell::GridBox||cell.clip!=first.clip||
               std::abs(rect.top()-firstRect.top())>.01||std::abs(rect.height()-firstRect.height())>.01)continue;
            done[j]=true;indices.push_back(j);preferred.push_back(rect);
            l=std::min(l,rect.left());r=std::max(r,rect.right());
        }
        const RectF row(l,firstRect.top(),r-l,firstRect.height());
        painter.save();
        painter.setClipRect(first.clip.isValid()?panel.intersected(first.clip.translated(0.,-scroll)):panel);
        auto placed=uiFitControls(painter,preferred,row,24.);
        if(std::any_of(placed.begin(),placed.end(),[](const RectF& rect){return !rect.isValid();})){
            // Dense rows (numeric steppers, reset arrows) are a compound
            // control. Fit the entire row in one free interval, preserving
            // relative positions instead of losing individual actions.
            const auto span=uiFitRow(painter,row,1.);
            if(span.isValid()&&row.width()>0.){
                const double scale=span.width()/row.width();
                for(size_t k=0;k<preferred.size();++k){
                    const auto& b=preferred[k];
                    placed[k]=RectF(span.left()+(b.left()-row.left())*scale,b.top(),b.width()*scale,b.height());
                }
            }
        }
        painter.restore();
        for(size_t k=0;k<indices.size();++k)
            if(placed[k].isValid())adjusted[indices[k]].bounds=placed[k].translated(0.,scroll);
    }
    }
    // Group only exclusive model-backed choices, not independent checkboxes,
    // mixed properties, swatches, or scrollable notehead grids.
    const auto keyFor=[](const Cell& c)->std::optional<std::pair<Action,int>>{
        if(c.kind==Cell::TabLabel||c.kind==Cell::RadioGlyph||c.action==Action::InspectorParentheses)
            return std::pair(c.action,0);
        if(c.action==Action::InspectorHead&&(c.kind==Cell::Button||c.kind==Cell::Symbol))
            return std::pair(c.action,c.argument/100);
        return std::nullopt;
    };
    std::map<std::pair<Action,int>,std::vector<size_t>> groups;
    for(size_t i=0;i<adjusted.size();++i)if(auto key=keyFor(adjusted[i]))groups[*key].push_back(i);
    for(const auto& c:adjusted)if(c.kind==Cell::GridBox)drawCell(painter,buttons,panel,c,scroll);
    for(const auto& [key,indices]:groups){
        if(indices.size()<2)continue;
        std::vector<RectF> rects;std::vector<uint8_t> enabled;
        int selected=-1;int activeCount=0;
        for(size_t i:indices){
            const auto& c=adjusted[i];rects.push_back(c.bounds.translated(0.,-scroll));enabled.push_back(c.enabled);
            if(c.active&&c.enabled){selected=int(rects.size()-1);++activeCount;}
        }
        if(activeCount>1)continue;
        painter.save();painter.setClipRect(panel);
        drawSelectionGroup(painter,rects,selected,controlMotionKey(key.first,key.second,104),adjusted[indices.front()].kind==Cell::TabLabel||adjusted[indices.front()].kind==Cell::Button||adjusted[indices.front()].kind==Cell::Symbol,true,SelectionGroupStyle::Rounded,-1,enabled);
        painter.restore();
        for(size_t i:indices)adjusted[i].groupPainted=true;
    }
    for(const auto& cell:adjusted){
        if(cell.kind==Cell::GridBox)continue;
        const auto visible=cell.bounds.translated(0.,-scroll).intersected(panel);
        if(!visible.isValid())continue;
        if(cutout){painter.save();painter.setClipRect(visible);}
        drawCell(painter,buttons,panel,cell,scroll);
        if(cutout)painter.restore();
    }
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
        m_headScroll = 0.;
        m_revealHead = true;
        scroll = 0.;
    }
    std::vector<Cell> cells;
    std::vector<Cell> popupCells;
    double popupAnchor = 0.;
    const double x = panel.left() + 9., width = std::max(1., panel.width() - 9. - scrollRailInset - 4.);
    double y = panel.top() + 25.;
    RectF headGrid;
    double headContent = 0.;
    m_headViewport = {};
    const bool editable = score.canChangeLayout();
    auto row = [&](double h = 30., double gap = 6.) {
        const RectF rect(x, y, width, h);
        y += h + gap;
        return rect;
    };
    auto part = [](const RectF& rect, int i, int count) {
        const double step = (rect.width() + 4.) / count;
        return RectF(rect.left() + i * step, rect.top(), step - 4., rect.height());
    };
    auto pairRows = [&](const char16_t* first, const char16_t* second, double h = 30., double gap = 6.) {
        // Keep touch targets readable in narrow docks and longer translations.
        if (width < std::max(202., 2. * (std::max(localizedWidth(first, 13), localizedWidth(second, 13)) + 42.) + 4.)) {
            return std::array { row(h, gap), row(h, gap) };
        }
        const auto line = row(h, gap);
        return std::array { part(line, 0, 2), part(line, 1, 2) };
    };
    auto add = [&](RectF rect, const String& text, Action action, int id = 0, Cell::Kind kind = Cell::Button,
                   bool active = false, bool enabled = true, bool mixed = false, Icon icon = Icon::NONE) {
        const bool rawText = action == Action::InspectorText && !mixed;
        cells.push_back({ rect, rawText ? text : uiMessage(text), action, id, kind, active, enabled, mixed, icon });
    };
    auto section = [&](Section id, const String& title) {
        const bool subsequent = !cells.empty();
        if (subsequent) y += 12.;
        add(row(30.), title, Action::InspectorSection, id, Cell::Header, !m_collapsed[id], true, subsequent);
        return !m_collapsed[id];
    };
    auto caption = [&](const String& text) {
        add(row(28.), text, Action::BlockInput, 0, Cell::Caption);
    };
    if (!context) {
        // ScoreDisplayInspectorView.qml and ScoreAppearanceInspectorView.qml
        if (section(Show, u"Show")) {
            auto line = pairRows(u"Invisible", u"Formatting", 30., 12.);
            add(line[0], u"Invisible", Action::ShowInvisible, 0, Cell::Eye, score.showsInvisible());
            add(line[1], u"Formatting", Action::ShowUnprintable, 0, Cell::Eye, score.showsUnprintable());
            line = pairRows(u"Frames", u"Page margins", 30., 12.);
            auto mark = [&](RectF rect, const char16_t* text, ScoreDisplayMark id) {
                add(rect, text, Action::ShowScoreMarks, int(id), Cell::Eye, score.showsMark(id));
            };
            mark(line[0], u"Frames", ScoreDisplayMark::Frames);
            mark(line[1], u"Page margins", ScoreDisplayMark::PageMargins);
            mark(row(30., 12.), u"Sound flags", ScoreDisplayMark::SoundFlags);
            mark(row(30., 0.), u"Irregular measures", ScoreDisplayMark::IrregularMeasures);
        }
        if (section(ScoreAppearance, u"Score appearance")) {
            const auto style = score.layoutStyle();
            auto toggle = [&](RectF rect, const char16_t* text, StyleField id) {
                add(rect, text, Action::InspectorStyle, int(id), Cell::Check, style[size_t(id)].number != 0., editable);
            };
            auto line = row(30., 8.);
            toggle(line.adjusted(0., 0., -34., 0.), u"Automatically hide all empty staves", StyleField::EmptyStaves);
            add(RectF(line.right() - 30., line.top(), 30., 30.), u"Hide empty staves settings", Action::InspectorPopup,
                EmptyStaves, Cell::Symbol, m_popup == EmptyStaves, editable, false, Icon::SETTINGS_COG);
            if (m_popup == EmptyStaves) {
                const size_t first = cells.size();
                const double previousY = y;
                toggle(row(32.), u"Don't hide empty staves in first system", StyleField::KeepFirstSystem);
                toggle(row(42.), u"Show brackets when spanning a single staff", StyleField::SingleStaffBrackets);
                popupAnchor = line.bottom();
                popupCells.assign(cells.begin() + first, cells.end());
                cells.resize(first);
                for (auto& item : popupCells) item.bounds.translate(0., -previousY);
                y = previousY;
            }
            add(row(30., 8.), u"Page settings", Action::LayoutDialog, int(LayoutDialogKind::Page), Cell::Button, false, editable);
            add(row(30., 8.), u"Style settings", Action::LayoutDialog, int(LayoutDialogKind::Style), Cell::Button, false, editable);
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
        auto numberControl = [&](RectF line, Field field, const String& suffix = String()) {
            const auto& value = values[size_t(field)];
            const auto& spec = itemPropertySpec(field);
            const int step = int(field) + 1;
            const auto r=formStepperRects(line);
            add(r.value,value.mixed?uiText(u"Mixed"):String::number(value.number,2)+suffix,
                Action::InspectorText,int(field),Cell::NumericValue,false,value.supported&&editable);
            add(r.decrease,u"Decrease",Action::InspectorAdjust,-step,Cell::Spinner,false,
                value.supported&&editable&&(value.mixed||value.number>spec.minimum));
            add(r.increase,u"Increase",Action::InspectorAdjust,step,Cell::Spinner,false,
                value.supported&&editable&&(value.mixed||value.number<spec.maximum));
        };
        auto propertyHeader = [&](RectF header, Field field, const String& title, bool saveStyle = false) {
            const auto& value = values[size_t(field)];
            add(header.adjusted(0., 0., value.styled && saveStyle ? -58. : -30., 0.), title, Action::BlockInput, 0, Cell::Caption);
            if (value.styled && saveStyle) {
                add(RectF(header.right() - 56., header.top(), 28., header.height()), u"Save as default style for this score",
                    Action::InspectorSaveStyle, int(field), Cell::Symbol, false, editable && !value.mixed && value.modified, false, Icon::SAVE);
            }
            add(RectF(header.right() - resetArrowWidth, header.top(), resetArrowWidth, header.height()), u"Reset to default", Action::InspectorReset, int(field),
                Cell::Symbol, false, value.supported && editable && value.modified,
                false, Icon::UNDO);
        };
        auto scalar = [&](Field field, const String& title, const String& suffix = String()) {
            propertyHeader(row(24., 4.), field, title);
            numberControl(row(30., 10.), field, suffix);
        };
        auto paired = [&](Field first, const String& firstTitle, const String& firstSuffix, Field second, const String& secondTitle, const String& secondSuffix) {
            if (width < std::max(200., 2. * (std::max(localizedWidth(firstTitle.toStdU16String(), 13), localizedWidth(secondTitle.toStdU16String(), 13)) + 36.) + 4.)) {
                scalar(first, firstTitle, firstSuffix);
                scalar(second, secondTitle, secondSuffix);
            } else {
                auto line = row(24., 4.);
                propertyHeader(part(line, 0, 2), first, firstTitle);
                propertyHeader(part(line, 1, 2), second, secondTitle);
                line = row(30., 10.);
                numberControl(part(line, 0, 2), first, firstSuffix);
                numberControl(part(line, 1, 2), second, secondSuffix);
            }
        };
        auto property = [&](Field field) {
            const auto& spec = itemPropertySpec(field);
            const auto& value = values[size_t(field)];
            if (field == Field::DotPosition || field == Field::StemDirection || field == Field::BeamDirection) {
                const bool dot = field == Field::DotPosition;
                propertyHeader(row(26., 5.), field, dot ? u"Duration dot position" : spec.label);
                const auto line = row(30., 10.);
                for (int i = 0; i < 3; ++i) {
                    const int option = i ? 3 - i : i;
                    const Icon icon = !i ? Icon::AUTO_TEXT : dot ? (option == 1 ? Icon::DOT_ABOVE_LINE : Icon::DOT_BELOW_LINE)
                                                               : (option == 1 ? Icon::ARROW_UP : Icon::ARROW_DOWN);
                    add(part(line, i, 3), score.itemPropertyChoice(field, option), Action::InspectorHead,
                        int(field) * 100 + option, i ? Cell::Symbol : Cell::Button,
                        value.supported && !value.mixed && value.number == option, editable && value.supported, false, i ? icon : Icon::NONE);
                }
                return;
            }
            if (field == Field::NativeSymbolName || field == Field::StartOnUpperNote) return; // Desktop loads these for reset only.
            if (field == Field::NativeTremoloBarCurve) {
                const auto points = score.inspectorTremoloPoints();
                if (!points) {
                    caption(u"Select a single tremolo bar to edit its settings");
                    return;
                }
                propertyHeader(row(28.,4.), field, u"Click to add or remove points");
                add(row(300., 12.), {}, Action::BlockInput, 0, Cell::TremoloCurve, false, editable);
                cells.back().points = *points;
                return;
            }
            if (field == Field::NativeFretFingerings) {
                const auto fingers = score.inspectorFingerings();
                if (fingers.empty()) return;
                caption(u"Fingerings");
                const int columns = std::clamp(int(width / 40.), 1, 6);
                for (int first = int(fingers.size()) - 1; first >= 0; first -= columns) {
                    auto labels = row(24.,4.);
                    auto inputs = row(30.,8.);
                    for (int col = 0; col < columns && first - col >= 0; ++col) {
                        const int f = first - col;
                        add(part(labels,col,columns), String::number(f+1), Action::BlockInput, 0, Cell::Caption);
                        add(part(inputs,col,columns), fingers[f] <= 0 ? String(u"-") : String::number(fingers[f]),
                            Action::InspectorFretFinger, f, Cell::Value, false, editable);
                    }
                }
                add(row(),u"Clear",Action::InspectorReset,int(field),Cell::Button,false,editable);
                return;
            }
            if (field == Field::NativeArticulationAnchor || field == Field::NativeOrnamentShowCueNote || field == Field::NativeLineStyle) {
                propertyHeader(row(26., 5.), field, field == Field::NativeArticulationAnchor ? u"Placement"
                               : field == Field::NativeOrnamentShowCueNote ? u"Cue note visibility" : spec.label);
                const auto line = row(30., 10.);
                for (int i = 0; i < 3; ++i) {
                    const int option = field == Field::NativeArticulationAnchor ? (i + 2) % 3 : i;
                    add(part(line, i, 3), score.itemPropertyChoice(field, option), Action::InspectorHead,
                        int(field) * 100 + option, Cell::Button, !value.mixed && value.number == option, editable);
                }
                return;
            }
            if (spec.control != Control::Toggle || field == Field::NoteParentheses) {
                propertyHeader(row(28., 4.), field, field == Field::NoteHead ? u"Notehead type" : field == Field::BeamMode ? u"Beam type"
                               : field == Field::NativeOrnamentAccidental ? u"Accidental visibility"
                               : field == Field::NativeBarlineType ? u"Type" : spec.label, true);
            }
            if (field == Field::NoteHead) {
                const int columns = std::clamp(int((width - 16. - scrollRailInset) / 40.), 2, 6);
                const int total = int(spec.maximum) + 1;
                headContent = 40. * ((total + columns - 1) / columns);
                const double viewportHeight = std::min(120., headContent);
                const auto outer = row(viewportHeight + 16., 12.);
                add(outer, {}, Action::BlockInput, 0, Cell::GridBox, false, false);
                headGrid = outer.adjusted(8., 8., -8., -8.);
                m_headMaxScroll = std::max(0., headContent - viewportHeight);
                if (m_revealHead && !value.mixed) {
                    const double selected = (int(value.number) / columns) * 40.;
                    m_headScroll = std::clamp(selected - viewportHeight + 40., 0., m_headMaxScroll);
                }
                m_revealHead = false;
                m_headScroll = std::clamp(m_headScroll, 0., m_headMaxScroll);
                for (int i = 0; i < total; ++i) {
                    const RectF cell(headGrid.left() + (i % columns) * 40., headGrid.top() + (i / columns) * 40. - m_headScroll, 40., 40.);
                    if (!cell.intersects(headGrid)) continue;
                    add(cell, score.itemPropertyChoice(field, i), Action::InspectorHead, int(field) * 100 + i,
                        Cell::Glyph, !value.mixed && value.number == i, editable);
                    cells.back().glyph = score.inspectorHeadGlyph(i);
                    cells.back().clip = headGrid;
                }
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
                const int columns = std::clamp(int((width - 16.) / 40.), 1, 6);
                const int rows = (int(std::size(modes)) + columns - 1) / columns;
                const auto outer = row(40. * rows + 16., 12.);
                add(outer, {}, Action::BlockInput, 0, Cell::GridBox, false, false);
                for (int i = 0; i < int(std::size(modes)); ++i) {
                    const RectF rect(outer.left() + 8. + (i % columns) * 40., outer.top() + 8. + (i / columns) * 40., 40., 40.);
                    add(rect, score.itemPropertyChoice(field, i), Action::InspectorBeamMode,
                        i, Cell::RadioGlyph, value.supported && !value.mixed && value.number == i, editable && value.supported, false, modes[i]);
                }
                return;
            }
            if (spec.control == Control::Toggle) {
                check(row(), field, field == Field::Courtesy && supported(Field::NativeKeyMode) ? u"Show courtesy key signature"
                                    : field == Field::Courtesy && supported(Field::ClefPosition) ? u"Show courtesy clef" : spec.label);
                return;
            }
            const String mixed = uiText(u"Mixed");
            auto line = row();
            if (spec.control == Control::Number) {
                numberControl(line, field);
            } else if (spec.control == Control::Color) {
                add(line, value.mixed ? mixed : value.text, Action::InspectorColor,
                    field == Field::Color ? -1 : -int(field) - 2, Cell::Swatch, m_colors && m_colorField == field, editable, value.mixed);
                if (m_colors && m_colorField == field) {
                    add(row(), u"HEX", Action::InspectorText, int(field), Cell::Button, false, editable);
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
                    for (int j = int(spec.minimum); j <= spec.maximum; ++j) {
                        constexpr int barlineOrder[] { 0, 1, 4, 5, 7, 8, 9, 10, 2, 3, 6 };
                        const int i = field == Field::NativeBarlineType ? barlineOrder[j] : j;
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
            if (f >= Field::PositionLinked && f <= Field::ExcludeFromParts) {
                return Parts;
            }
            if (f == Field::TupletNumber || f == Field::TupletBracket || f == Field::TupletDirection || f == Field::TupletWidth) {
                return Tuplet;
            }
            if (f == Field::AccidentalBrackets || f == Field::AccidentalOrder) {
                return Accidental;
            }
            if ((f >= Field::NoteHead && f <= Field::StemWidth) || (f >= Field::BeamMode && f <= Field::FlagY) || f == Field::NativeBeamUserModified) {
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
            auto line = pairRows(u"Visible", u"Cue size", 26.);
            check(line[0], Field::Visible, u"Visible");
            check(line[1], Field::Small, u"Cue size");
            line = pairRows(u"Auto-place", u"Play", 26.);
            check(line[0], Field::Autoplace, u"Auto-place");
            check(line[1], Field::Play, u"Play");
            line = pairRows(u"Playback", u"Appearance", 48.);
            for (auto popup : { Playback, Appearance }) {
                const size_t first = cells.size();
                const double previousY = y;
                bool enabled = false;
                const auto type = popup == Playback ? ItemPropertySection::Playback : ItemPropertySection::General;
                for (size_t i = 0; i < values.size(); ++i) {
                    const auto f = Field(i);
                    if (values[i].supported && group(f) == General && itemPropertySpec(f).section == type
                        && f != Field::Play && f != Field::Visible && f != Field::Small && f != Field::Autoplace) enabled = true;
                }
                if (m_popup == popup && enabled) {
                    if (popup == Playback && supported(Field::NoteVelocity) && supported(Field::NoteTuning)) {
                        add(row(28.), u"Notes", Action::InspectorSection, PlaybackNotes, Cell::Header, !m_collapsed[PlaybackNotes]);
                        if (!m_collapsed[PlaybackNotes]) paired(Field::NoteVelocity, u"Velocity", {}, Field::NoteTuning, u"Tuning (cents)", {});
                    }
                    if (popup == Appearance) {
                        paired(Field::LeadingSpace, u"Leading space", u" sp", Field::MeasureWidth, u"Measure width", u"%");
                        scalar(Field::MinimumDistance, u"Minimum distance", u" sp");
                        if (supported(Field::AppearanceOffsetX) || supported(Field::AppearanceOffsetY)) {
                            paired(Field::AppearanceOffsetX, u"Offset X", u" sp", Field::AppearanceOffsetY, u"Offset Y", u" sp");
                            add(row(26., 10.), u"Snap to grid", Action::InspectorGridSnap, 0, Cell::Check, score.snapToGrid(), editable);
                            if (score.snapToGrid()) add(row(), u"Configure grid", Action::InspectorGridConfig, 0, Cell::Button, false, editable);
                        }
                        if (supported(Field::Z)) {
                            propertyHeader(row(28., 8.), Field::Z, u"Arrange");
                            auto order = row();
                            add(part(order, 0, 2), u"Forwards", Action::InspectorArrange, 0, Cell::Button, false, editable);
                            add(part(order, 1, 2), u"To front", Action::InspectorArrange, 1, Cell::Button, false, editable);
                            order = row(30., 12.);
                            add(part(order, 0, 2), u"Backwards", Action::InspectorArrange, 2, Cell::Button, false, editable);
                            add(part(order, 1, 2), u"To back", Action::InspectorArrange, 3, Cell::Button, false, editable);
                        }
                        if (supported(Field::Color)) property(Field::Color);
                    }
                    for (size_t i = 0; i < values.size(); ++i) {
                        const auto f = Field(i);
                        if (!values[i].supported || group(f) != General || itemPropertySpec(f).section != type
                            || f == Field::Play || f == Field::Visible || f == Field::Small || f == Field::Autoplace) continue;
                        if (popup == Playback && supported(Field::NoteVelocity) && supported(Field::NoteTuning)
                            && (f == Field::NoteVelocity || f == Field::NoteTuning)) continue;
                        if (popup == Appearance && (f == Field::LeadingSpace || f == Field::MeasureWidth || f == Field::MinimumDistance
                            || f == Field::OffsetX || f == Field::OffsetY || f == Field::AppearanceOffsetX || f == Field::AppearanceOffsetY
                            || f == Field::Z || f == Field::Color)) continue;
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
                                 : id == Tuplet ? u"Tuplet"
                                 : id == Notation && supported(Field::NativeTimeScaleX) ? u"Time signature"
                                 : id == Notation && supported(Field::NativeTremoloBarType) ? u"Tremolo bar"
                                 : id == Notation && supported(Field::FretShowFingerings) ? u"Fretboard diagram"
                                 : id == Notation && supported(Field::NativeBarlineType) ? u"Barline"
                                 : id == Notation && supported(Field::NativeOrnamentAccidental) ? u"Ornament"
                                 : id == Notation && supported(Field::NativeArticulationAnchor) ? u"Articulation"
                                 : name.empty() || available[Note] ? String(u"Notation") : name;
            if (!section(id, title)) {
                continue;
            }
            auto tab = [](Field f) {
                if ((f >= Field::BeamMode && f <= Field::BeamCross) || f == Field::NativeBeamUserModified) {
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
                add(row(), m_more ? u"Show less" : u"Show more", Action::InspectorMore, 0, Cell::Expandable, m_more);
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
            if (id == Note && m_tab == Stem) {
                for (auto f : { Field::Stemless, Field::StemSlash, Field::StemDirection }) if (supported(f)) property(f);
                caption(u"Flag style");
                const auto flags = score.layoutStyle()[size_t(StyleField::Studio_useStraightNoteFlags)].number != 0.;
                auto line = row(70., 8.);
                add(part(line, 0, 2), u"Traditional", Action::InspectorFlagStyle, 0, Cell::BigIcon, !flags, editable, false, Icon::NOTEFLAGS_TRADITIONAL);
                add(part(line, 1, 2), u"Straight", Action::InspectorFlagStyle, 1, Cell::BigIcon, flags, editable, false, Icon::NOTEFLAGS_STRAIGHT);
                add(row(), m_more ? u"Show less" : u"Show more", Action::InspectorMore, 0, Cell::Expandable, m_more);
                if (m_more) {
                    paired(Field::StemWidth, u"Thickness", u" sp", Field::StemLength, u"Length", u" sp");
                    paired(Field::StemX, u"Stem offset X", u" sp", Field::StemY, u"Stem offset Y", u" sp");
                    paired(Field::FlagX, u"Flag offset X", u" sp", Field::FlagY, u"Flag offset Y", u" sp");
                }
                continue;
            }
            if (id == Note && m_tab == Beam) {
                if (supported(Field::BeamMode)) property(Field::BeamMode);
                if (supported(Field::BeamGrowLeft) && supported(Field::BeamGrowRight) && score.canFeatherBeam()) {
                    caption(u"Feathered beams");
                    auto line = row(30., 8.);
                    const auto& left = values[size_t(Field::BeamGrowLeft)];
                    const auto& right = values[size_t(Field::BeamGrowRight)];
                    const int mode = left.mixed || right.mixed ? -1 : left.number > right.number ? 1 : left.number < right.number ? 2 : 0;
                    add(part(line, 0, 3), u"None", Action::InspectorFeathering, 0, Cell::Button, mode == 0, editable);
                    add(part(line, 1, 3), u"Decelerate", Action::InspectorFeathering, 1, Cell::Symbol, mode == 1, editable, false, Icon::BEAM_FEATHERED_DECELERATE);
                    add(part(line, 2, 3), u"Accelerate", Action::InspectorFeathering, 2, Cell::Symbol, mode == 2, editable, false, Icon::BEAM_FEATHERED_ACCELERATE);
                    paired(Field::BeamGrowLeft, u"Feathering left", {}, Field::BeamGrowRight, u"Feathering right", {});
                }
                if (supported(Field::BeamCross)) property(Field::BeamCross);
                else property(Field::BeamDirection);
                property(Field::BeamHorizontal);
                const bool moreEnabled = supported(Field::BeamLeft) || supported(Field::BeamRight);
                add(row(), m_more && moreEnabled ? u"Show less" : u"Show more", Action::InspectorMore, 0, Cell::Expandable,
                    m_more && moreEnabled, moreEnabled && editable);
                if (m_more && moreEnabled) {
                    if (supported(Field::NativeBeamUserModified)) property(Field::NativeBeamUserModified);
                    paired(Field::BeamLeft, u"Beam height left", u" sp", Field::BeamRight, u"Beam height right", u" sp");
                }
                continue;
            }
            if (id == Notation && supported(Field::NativeTimeScaleX)) {
                propertyHeader(row(28.,4.),Field::NativeTimeScaleX,u"Scale",true);
                const auto line = row(30.,10.);
                numberControl(part(line,0,2),Field::NativeTimeScaleX,u" x");
                numberControl(part(line,1,2),Field::NativeTimeScaleY,u" x");
                if (supported(Field::Courtesy)) check(row(26.),Field::Courtesy,u"Show courtesy time signature");
                continue;
            }
            if (id == Notation && supported(Field::NativeBarlineType)) {
                property(Field::NativeBarlineType);
                if (supported(Field::BarlineShowTips)) {
                    propertyHeader(row(26.,4.), Field::BarlineShowTips, u"Repeat style");
                    const auto line = row();
                    const auto& value = values[size_t(Field::BarlineShowTips)];
                    for (int i = 0; i < 2; ++i)
                        add(part(line,i,2), i ? u"Winged" : u"Unwinged", Action::InspectorHead,
                            int(Field::BarlineShowTips) * 100 + i, Cell::Symbol, !value.mixed && value.number == i,
                            editable, false, i ? Icon::BARLINE_WINGED : Icon::BARLINE_UNWINGED);
                }
                for (auto field : { Field::RepeatCount, Field::NativePlayCountTextSetting, Field::NativePlayCountText })
                    if (supported(field)) property(field);
                add(row(),m_more ? u"Show less" : u"Show more", Action::InspectorMore,0,Cell::Expandable,m_more);
                if (m_more) {
                    check(row(26.),Field::BarlineSpan,u"Span to next staff");
                    paired(Field::BarlineFrom,u"Span from",{},Field::BarlineTo,u"Span to",{});
                    add(row(),u"Set as staff default",Action::InspectorBarlineDefaults,0,Cell::Button,false,editable);
                    caption(u"Span presets");
                    auto line = row();
                    add(part(line,0,3),u"Default",Action::InspectorBarlinePreset,0,Cell::Button,false,editable);
                    add(part(line,1,3),u"Tick 1",Action::InspectorBarlinePreset,1,Cell::Button,false,editable);
                    add(part(line,2,3),u"Tick 2",Action::InspectorBarlinePreset,2,Cell::Button,false,editable);
                    line = row();
                    add(part(line,0,2),u"Short 1",Action::InspectorBarlinePreset,3,Cell::Button,false,editable);
                    add(part(line,1,2),u"Short 2",Action::InspectorBarlinePreset,4,Cell::Button,false,editable);
                }
                continue;
            }
            if (id == Notation && supported(Field::NativeOrnamentAboveType)) {
                // For trills, the original shows quality and interval side by side.
                if (supported(Field::NativeOrnamentAboveStep) && width >= 200.) {
                    auto header = row(24., 4.);
                    propertyHeader(part(header, 0, 2), Field::NativeOrnamentAboveType, u"Interval quality");
                    propertyHeader(part(header, 1, 2), Field::NativeOrnamentAboveStep, u"Interval");
                    const auto line = row(30., 8.);
                    for (int column = 0; column < 2; ++column) {
                        auto field = column ? Field::NativeOrnamentAboveStep : Field::NativeOrnamentAboveType;
                        const auto& value = values[size_t(field)];
                        add(part(line, column, 2), value.mixed ? uiText(u"Mixed") : score.itemPropertyChoice(field, int(value.number)),
                            Action::InspectorPick, int(field), Cell::Value, m_choice == field, editable, false, Icon::SMALL_ARROW_DOWN);
                    }
                    if (m_choice == Field::NativeOrnamentAboveStep || m_choice == Field::NativeOrnamentAboveType) {
                        const auto field = *m_choice;
                        const auto& value = values[size_t(field)];
                        const auto& spec = itemPropertySpec(field);
                        for (int i = int(spec.minimum); i <= spec.maximum; ++i) {
                            const int step = int(values[size_t(Field::NativeOrnamentAboveStep)].number);
                            const bool perfect = step == 0 || step == 3 || step == 4 || step == 7;
                            if (field == Field::NativeOrnamentAboveType && ((perfect && (i == 2 || i == 4)) || (!perfect && i == 3))) continue;
                            add(row(), score.itemPropertyChoice(field, i), Action::InspectorChoice, i, Cell::Button, !value.mixed && value.number == i, editable);
                        }
                    }
                } else {
                    if (supported(Field::NativeOrnamentAboveStep)) property(Field::NativeOrnamentAboveStep);
                    property(Field::NativeOrnamentAboveType);
                }
                for (auto field : { Field::NativeOrnamentBelowType, Field::NativeOrnamentAccidental, Field::NativeOrnamentShowCueNote, Field::NativeArticulationAnchor })
                    if (supported(field)) property(field);
            }
            if (id == Notation && supported(Field::NativeTremoloBarType)) {
                if (score.inspectorTremoloPoints()) property(Field::NativeTremoloBarType);
                property(Field::NativeTremoloBarCurve);
            }
            for (size_t i = 0; i < values.size(); ++i) {
                if (id == Notation && (Field(i) == Field::NativeTremoloBarType || Field(i) == Field::NativeTremoloBarCurve)) continue;
                if (id == Notation && supported(Field::NativeOrnamentAboveType)
                    && (Field(i) == Field::NativeOrnamentAboveStep || Field(i) == Field::NativeOrnamentAboveType
                        || Field(i) == Field::NativeOrnamentBelowType || Field(i) == Field::NativeOrnamentAccidental
                        || Field(i) == Field::NativeOrnamentShowCueNote || Field(i) == Field::NativeArticulationAnchor)) continue;
                if (values[i].supported && group(Field(i)) == id && (id != Note || tab(Field(i)) == m_tab)) {
                    if (Field(i) != Field::NativeAmbitusTopPitch && Field(i) != Field::NativeAmbitusBottomPitch) property(Field(i));
                }
            }
            if (id == Notation && supported(Field::BarlineSpan))
                add(row(), u"Set as staff default", Action::InspectorBarlineDefaults, 0, Cell::Button, false, editable);
            if (id == Notation && supported(Field::NativeAmbitusTopTpc))
                add(row(), u"Update to match notes on staff", Action::InspectorAmbitusMatch, 0, Cell::Button, false, editable);
            if (id == Notation && !score.fretLegendOrder().empty())
                add(row(), u"Reorder chord diagrams", Action::LayoutDialog, int(LayoutDialogKind::FretLegend), Cell::Button, false, editable);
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
        if (available.any() && !supported(Field::NativeArticulationAnchor) && !supported(Field::NativeBarlineType) && !supported(Field::NativeTimeScaleX)) {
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
    drawCells(painter,buttons,panel,cells,scroll);
    if (headGrid.isValid() && popupCells.empty()) {
        const auto gridViewport = headGrid.translated(0., -scroll);
        m_headViewport = gridViewport.intersected(panel);
        if (m_headViewport.isValid()) {
            painter.save();
            painter.setClipRect(panel);
            drawListScrollBar(painter, gridViewport, headContent, m_headScroll, &buttons);
            painter.restore();
        }
    }
    if (!popupCells.empty()) {
        const double content = std::max_element(popupCells.begin(), popupCells.end(), [](const Cell& a, const Cell& b) {
            return a.bounds.bottom() < b.bounds.bottom();
        })->bounds.bottom() + 16.;
        // A nested inspector has its own stationary navigation header and
        // scrollable body. Even when the content fills the entire panel, the
        // user can return without tapping outside or scrolling back to the top.
        const double margin = std::min(6., panel.height() / 8.);
        const double h = std::min(content + 38., panel.height() - 2. * margin);
        const double top = std::clamp(popupAnchor - scroll + 8., panel.top() + margin, panel.bottom() - h - margin);
        const RectF popup(panel.left() + 4., top, panel.width() - 8., h);
        const RectF headerBase(popup.left() + 1., popup.top() + 1., popup.width() - 2., std::min(36., h - 2.));
        const auto fittedHeader=uiFitRow(painter,headerBase,48.);
        const RectF header=fittedHeader.isValid()?fittedHeader:headerBase;
        const RectF body = popup.adjusted(1., headerBase.height() + 2., -1., -1.);
        buttons.resize(firstButton);
        buttons.push_back({ panel, Action::InspectorPopup, m_popup, uiText(u"Close") });
        buttons.push_back({ popup, Action::BlockInput });
        painter.save();
        windowTheme::menuFrame(painter, popup);
        if (body.isValid()) {
            painter.save();
            painter.setClipRect(body);
            m_popupScroll = std::clamp(m_popupScroll, 0., std::max(0., content - body.height()));
            drawCells(painter,buttons,body,popupCells,m_popupScroll-body.top()-8.);
            drawListScrollBar(painter, body, content, m_popupScroll, &buttons);
            painter.restore();
        }
        // Paint the header above the controls and register its hit area last
        // so it stays operable after any amount of touch or wheel scrolling.
        if (header.isValid()) {
            painter.setClipRect(header);
            windowTheme::fillRadius(painter, header, windowTheme::secondary, windowTheme::menuRadius - 1., windowTheme::TopCorners);
            drawInlineEditorLabel(painter,RectF(header.left()+2.,header.top(),std::min(75.,header.width()-4.),header.height()),
                                  Icon::ARROW_LEFT,uiText(u"Back"),12,windowTheme::title,AlignVCenter,30.);
            const auto title = uiText(m_popup == Appearance ? u"Appearance" : m_popup == Playback ? u"Playback" : u"Hide empty staves settings");
            const RectF titleRect = header.adjusted(79., 0., -7., 0.);
            if (titleRect.isValid()) {
                painter.save();
                painter.setClipRect(titleRect);
                label(painter, titleRect, title, 12, windowTheme::title, AlignRight | AlignVCenter);
                painter.restore();
            }
            painter.fillRect(RectF(header.left(), header.bottom() - 1., header.width(), 1.), windowTheme::stroke);
            buttons.push_back({ header, Action::InspectorPopup, m_popup, uiText(u"Back") });
        }
        painter.restore();
    } else {
        drawListScrollBar(painter, panel, height, scroll, &buttons);
    }
}

bool InspectorPanel::scrollHeadGrid(const PointF& point, double delta)
{
    if (!m_headViewport.contains(point) || m_headMaxScroll <= 0.) return false;
    const auto old = m_headScroll;
    m_headScroll = std::clamp(m_headScroll + delta, 0., m_headMaxScroll);
    return old != m_headScroll;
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
            score.changeItemProperty(m_colorField, argument);
            m_colors = false;
        } else {
            auto requested = argument == -1 ? Field::Color : Field(-argument - 2);
            m_colors = !m_colors || m_colorField != requested;
            m_colorField = requested;
        }
        break;
    case Action::InspectorSection: m_collapsed.flip(argument); break;
    case Action::InspectorPopup: m_popupScroll = 0.; m_colors = false; m_popup = m_popup == argument ? None : argument; break;
    case Action::InspectorTab: m_tab = argument; m_more = false; m_revealHead = true; break;
    case Action::InspectorArrange: score.arrangeSelectedItems(argument); break;
    case Action::InspectorBarlineDefaults: score.setBarlineSpanAsStaffDefault(); break;
    case Action::InspectorBarlinePreset: score.setBarlineSpanPreset(argument); break;
    case Action::InspectorAmbitusMatch: score.matchAmbitusToStaff(); break;
    case Action::InspectorTremoloPoint: score.editInspectorTremoloPoint(argument / 33, argument % 33); break;
    case Action::InspectorGridSnap: score.setSnapToGrid(!score.snapToGrid()); break;
    case Action::InspectorFeathering: score.setBeamFeathering(argument); break;
    case Action::InspectorFlagStyle: {
        auto style = score.layoutStyle();
        style[size_t(StyleField::Studio_useStraightNoteFlags)].number = argument != 0;
        score.applyLayoutStyle(style);
        break;
    }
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
