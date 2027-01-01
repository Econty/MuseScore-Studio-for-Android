// SPDX-License-Identifier: GPL-3.0-only
#include "window_theme.h"
#include "list_scrollbar.h"
#include "horizontal_overflow_painter.h"
#include "editor_controls.h"
#include "ui_text_fit.h"
#include "ui_cutout_controls.h"
#include "interface_preferences.h"

#include <algorithm>
#include <array>

#include "draw/types/fontstypes.h"
#include "draw/fontmetrics.h"
#include "engraving/dom/score.h"

#include "score_session.h"

namespace muse::android {
using namespace draw;
using namespace mu::engraving;
using Icon = ui::IconCode::Code;

static void paintTextButton(Painter& painter, std::vector<EditorButton>& buttons, const RectF& original,
                const String& title, Action action, int argument, bool active, bool enabled, bool leftAligned, const RectF& clip,bool grouped)
{
    const auto bounds=uiFitOrOriginal(painter,original,std::min(42.,original.width()),std::min(24.,original.height()));
    const RectF hitArea = clip.isValid() ? bounds.intersected(clip) : bounds;
    if (!hitArea.isValid()) {
        return;
    }
    if(!grouped)drawToggleSurface(painter,bounds.adjusted(1,1,-1,-1),action,argument,active,enabled,windowTheme::selected,std::nullopt,1);
    label(painter, leftAligned ? bounds.adjusted(9, 0, -5, 0) : bounds, title, 13,
          enabled ? windowTheme::title : windowTheme::disabled, leftAligned ? AlignVCenter : AlignCenter);
    if (enabled) {
        buttons.push_back({ hitArea, action, argument, title, active });
    }
}

void textButton(Painter& painter,std::vector<EditorButton>& buttons,const RectF& bounds,const String& title,
                Action action,int argument,bool active,bool enabled,bool leftAligned,const RectF& clip)
{
    paintTextButton(painter,buttons,bounds,title,action,argument,active,enabled,leftAligned,clip,false);
}

void groupedTextButton(Painter& painter,std::vector<EditorButton>& buttons,const RectF& bounds,const String& title,
                       Action action,int argument,bool active,bool enabled,bool leftAligned,const RectF& clip)
{
    paintTextButton(painter,buttons,bounds,title,action,argument,active,enabled,leftAligned,clip,true);
}

void textButton(Painter& painter, std::vector<EditorButton>& buttons, const RectF& bounds,
                const char16_t* title, Action action, int argument, bool active, bool enabled, bool leftAligned, const RectF& clip)
{
    textButton(painter, buttons, bounds, title ? uiText(title) : String(), action, argument, active, enabled, leftAligned, clip);
}

namespace {
constexpr double buttonWidth = 28.;
constexpr double separatorWidth = 11.;

struct ToolbarItem {
    Icon icon;
    const char16_t* name = u"";
    Action action = Action::Pad;
    int argument = 0;
    DurationType duration = DurationType::V_INVALID;
};

constexpr ToolbarItem separator { Icon::NONE };
constexpr auto items = std::to_array<ToolbarItem>({
    { Icon::EDIT, u"By note name", Action::NoteInput, int(NoteEntryMethod::BY_NOTE_NAME) },
    { Icon::DURATION_CURSOR, u"By duration", Action::NoteInput, int(NoteEntryMethod::BY_DURATION) },
    separator,
    { Icon::NOTE_64TH, u"64th note", Action::Pad, int(Pad::NOTE64), DurationType::V_64TH },
    { Icon::NOTE_32ND, u"32nd note", Action::Pad, int(Pad::NOTE32), DurationType::V_32ND },
    { Icon::NOTE_16TH, u"16th note", Action::Pad, int(Pad::NOTE16), DurationType::V_16TH },
    { Icon::NOTE_8TH, u"Eighth note", Action::Pad, int(Pad::NOTE8), DurationType::V_EIGHTH },
    { Icon::NOTE_QUARTER, u"Quarter note", Action::Pad, int(Pad::NOTE4), DurationType::V_QUARTER },
    { Icon::NOTE_HALF, u"Half note", Action::Pad, int(Pad::NOTE2), DurationType::V_HALF },
    { Icon::NOTE_WHOLE, u"Whole note", Action::Pad, int(Pad::NOTE1), DurationType::V_WHOLE },
    separator,
    { Icon::NOTE_DOTTED, u"Dot", Action::Pad, int(Pad::DOT) },
    { Icon::REST, u"Rest", Action::Pad, int(Pad::REST) },
    separator,
    { Icon::FLAT_DOUBLE, u"Double flat", Action::Accidental, int(AccidentalType::FLAT2) },
    { Icon::FLAT, u"Flat", Action::Accidental, int(AccidentalType::FLAT) },
    { Icon::NATURAL, u"Natural", Action::Accidental, int(AccidentalType::NATURAL) },
    { Icon::SHARP, u"Sharp", Action::Accidental, int(AccidentalType::SHARP) },
    { Icon::SHARP_DOUBLE, u"Double sharp", Action::Accidental, int(AccidentalType::SHARP2) },
    separator,
    { Icon::NOTE_TIE, u"Tie", Action::Tie },
    { Icon::NOTE_SLUR, u"Slur", Action::Slur },
    separator,
    { Icon::MARCATO, u"Marcato", Action::Articulation, int(SymId::articMarcatoAbove) },
    { Icon::ACCENT, u"Accent", Action::Articulation, int(SymId::articAccentAbove) },
    { Icon::TENUTO, u"Tenuto", Action::Articulation, int(SymId::articTenutoAbove) },
    { Icon::STACCATO, u"Staccato", Action::Articulation, int(SymId::articStaccatoAbove) },
    separator,
    { Icon::NOTE_TUPLET, u"Triplet", Action::Triplet },
    { Icon::NOTE_FLIP, u"Flip", Action::Flip },
    separator,
    { Icon::VOICE_1, u"Voice 1", Action::Voice, 0 },
    { Icon::VOICE_2, u"Voice 2", Action::Voice, 1 },
    { Icon::VOICE_3, u"Voice 3", Action::Voice, 2 },
    { Icon::VOICE_4, u"Voice 4", Action::Voice, 3 },
    separator,
    { Icon::EDIT, u"Repitch", Action::NoteInput, int(NoteEntryMethod::REPITCH) },
    { Icon::RHYTHM_ONLY, u"Rhythm", Action::NoteInput, int(NoteEntryMethod::RHYTHM) },
    { Icon::METRONOME, u"Real-time (automatic)", Action::NoteInput, int(NoteEntryMethod::REALTIME_AUTO) },
    { Icon::METRONOME, u"Real-time (manual)", Action::NoteInput, int(NoteEntryMethod::REALTIME_MANUAL) },
    { Icon::INSERT_ONE_MEASURE, u"Timewise", Action::NoteInput, int(NoteEntryMethod::TIMEWISE) },
    { Icon::NOTE_128TH, u"128th note", Action::Pad, int(Pad::NOTE128), DurationType::V_128TH },
    { Icon::NOTE_256TH, u"256th note", Action::Pad, int(Pad::NOTE256), DurationType::V_256TH },
    { Icon::NOTE_512TH, u"512th note", Action::Pad, int(Pad::NOTE512), DurationType::V_512TH },
    { Icon::NOTE_1024TH, u"1024th note", Action::Pad, int(Pad::NOTE1024), DurationType::V_1024TH },
    { Icon::NOTE_DOTTED_2, u"Double dot", Action::Pad, int(Pad::DOT2) },
    { Icon::NOTE_DOTTED_3, u"Triple dot", Action::Pad, int(Pad::DOT3) },
    { Icon::NOTE_DOTTED_4, u"Quadruple dot", Action::Pad, int(Pad::DOT4) },
});

// Indices are persisted with the workspace. Append new entries to keep existing indices stable.
static_assert(items.size() <= 64);
static_assert(items[44].action==Action::Pad&&items[44].argument==int(Pad::NOTE1024));
static_assert(items[45].argument==int(Pad::DOT2)&&items[46].argument==int(Pad::DOT3)&&items[47].argument==int(Pad::DOT4));
static_assert(items[11].argument==int(Pad::DOT)&&(defaultNoteToolbar&(uint64_t{1}<<11)));
constexpr uint64_t toolbarBit(size_t index) { return uint64_t{1} << index; }

template<typename Draw>
void forVisibleToolbarItem(uint64_t visible, Draw&& draw)
{
    bool started = false;
    bool separatorPending = false;
    for (size_t index = 0; index < items.size(); ++index) {
        const auto& item = items[index];
        if (item.icon == Icon::NONE) {
            separatorPending = started;
        } else if (visible & toolbarBit(index)) {
            if (separatorPending) {
                draw(separator);
                separatorPending = false;
            }
            draw(item);
            started = true;
        }
    }
}

bool checked(const ToolbarItem& item, const InputState& input)
{
    switch (item.action) {
    case Action::NoteInput: return input.noteEntryMode() && int(input.noteEntryMethod()) == item.argument;
    case Action::Accidental: return int(input.accidentalType()) == item.argument;
    case Action::Voice: return int(input.voice()) == item.argument;
    case Action::Slur: return input.noteEntryMode() && input.slur();
    case Action::Articulation: return input.articulationIds().contains(static_cast<SymId>(item.argument));
    case Action::Pad:
        if (item.argument == int(Pad::REST)) {
            return input.rest();
        }
        if (item.argument >= int(Pad::DOT) && item.argument <= int(Pad::DOT4)) {
            return input.duration().dots() == item.argument - int(Pad::DOT) + 1;
        }
        return input.duration().type() == item.duration;
    default: return false;
    }
}
}

double localizedWidth(std::u16string_view key, int fontSize)
{
    Font font(u"Studio UI", Font::Type::Text);
    font.setPointSizeF((fontSize == 13 ? 12 : fontSize) * 72. / draw::DPI);
    return uiTextRequiredWidth(FontMetrics(font),uiText(key));
}

void label(Painter& painter, const RectF& bounds, const String& value, int fontSize, Color color, int alignment)
{
    if (!bounds.isValid() || value.empty()) {
        return;
    }
    Font font(u"Studio UI", Font::Type::Text);
    font.setPointSizeF((fontSize == 13 ? 12 : fontSize) * 72. / draw::DPI);
    painter.setFont(font);
    painter.setPen(Pen(color));
    drawFittedUiText(painter,bounds,alignment,value,font);
}

void label(Painter& painter, const RectF& bounds, const char16_t* value, int fontSize, Color color, int alignment)
{
    if (value) {
        label(painter, bounds, uiText(value), fontSize, color, alignment);
    }
}

String actionTitle(Action action, int argument)
{
    for (const auto& item : items) {
        if (item.icon != Icon::NONE && item.action == action && item.argument == argument) {
            return uiText(item.name);
        }
    }
    switch (action) {
    case Action::Preferences: return uiText(u"Preferences");
    case Action::Undo: return uiText(u"Undo");
    case Action::Redo: return uiText(u"Redo");
    case Action::Play: return uiText(u"Play");
    case Action::PlaybackStop: return uiText(u"Stop Playback");
    case Action::Previous: return uiText(u"Previous page");
    case Action::Next: return uiText(u"Next page");
    case Action::NavNote: return uiText(argument < 0 ? u"Previous note" : u"Next note");
    case Action::Enlarge: return uiText(u"Zoom in");
    case Action::Shrink: return uiText(u"Zoom out");
    case Action::Fit: return uiText(u"Fit");
    case Action::Save: return uiText(u"Save");
    case Action::OpenScore: return uiText(u"Open…");
    case Action::PanelToggle: return uiText(u"Toggle panels");
    case Action::PlaybackControls: return uiText(u"Playback controls");
    case Action::ZoomOptions: return uiText(u"Zoom…");
    case Action::NewScore: return uiText(u"New Score");
    default: return {};
    }
}

CheckboxPalette checkboxPalette(InterfaceTheme theme)
{
    return {interfaceColor(windowTheme::check,theme),interfaceColor(windowTheme::onCheck,theme)};
}

void drawCheckbox(Painter& painter,const RectF& box,bool checked,bool mixed,bool enabled,CheckboxPalette palette,uint64_t motionKey)
{
    if(!box.isValid())return;
    windowTheme::fill(painter,box,palette.field,windowTheme::Shape::Compact);
    const double progress=motionKey?buttonMotionValue(motionKey,checked||mixed,enabled):(checked||mixed?1.:0.);
    if(progress<=0.)return;
    Font font(u"MusescoreIcon",Font::Type::Icon);
    font.setPointSizeF(15.*72./draw::DPI);
    painter.setFont(font);
    auto mark=enabled?palette.mark:windowTheme::disabled;mark.setAlpha(int(std::round(mark.alpha()*progress)));
    painter.setPen(Pen(mark));
    painter.drawText(box,AlignCenter,String::fromUcs4(static_cast<char32_t>(mixed?Icon::MINUS:Icon::TICK)));
}

void drawEditorIcon(Painter& painter, const RectF& bounds, Icon icon, bool enabled)
{
    Font font(u"MusescoreIcon", Font::Type::Icon);
    font.setPointSizeF(18. * 72. / draw::DPI);
    painter.setFont(font);
    painter.setPen(Pen(enabled ? windowTheme::title : windowTheme::disabled));
    painter.drawText(bounds, AlignCenter, String::fromUcs4(static_cast<char32_t>(icon)));
}

bool drawInlineUiLabel(Painter& painter,const RectF& bounds,std::span<const UiInlineRun> runs,int alignment,double gap)
{
    if(!bounds.isValid()||runs.empty())return false;
    std::vector<UiInlineMetric> metrics; metrics.reserve(runs.size());
    for(const auto& run:runs){
        if(run.text.empty()||run.text.toStdU16String().find_first_of(u"\r\n")!=std::u16string::npos)return false;
        const FontMetrics fm(run.font);const auto ink=fm.tightBoundingRect(run.text);
        metrics.push_back({fm.horizontalAdvance(run.text),ink.left(),ink.top(),ink.right(),ink.bottom(),run.anchor,run.reservedWidth});
    }
    const auto fit=fitUiInlineGeometry(metrics,bounds.width(),bounds.height(),gap,
                                       alignment&AlignHCenter?.5:alignment&AlignRight?1.:0.);
    if(fit.runs.size()!=runs.size())return false;
    painter.save();painter.setClipRect(bounds);
    for(size_t i=0;i<runs.size();++i) {
        const auto& position=fit.runs[i];
        painter.save();
        painter.translate(bounds.left()+position.x,bounds.top()+position.baseline);
        painter.scale(fit.horizontalScale,1.);
        painter.setFont(runs[i].font);painter.setPen(Pen(runs[i].color));
        if(runs[i].literalColor){ScopedLiteralColors literal(uiCutoutPainter(painter));painter.drawText(PointF(0.,0.),runs[i].text);}
        else painter.drawText(PointF(0.,0.),runs[i].text);
        painter.restore();
    }
    painter.restore();return true;
}

void drawInlineEditorLabel(Painter& painter,const RectF& bounds,Icon icon,const String& text,int textSize,Color color,
                           int alignment,double reservedIconWidth,UiInlineAnchor anchor,double gap,double progress)
{
    Font font(u"Studio UI",Font::Type::Text);
    font.setPointSizeF((textSize==13?12:textSize)*72./draw::DPI);
    Font glyph(u"MusescoreIcon",Font::Type::Icon);
    glyph.setPointSizeF(18.*72./draw::DPI);
    // Keep the existing theme/active icon treatment where requested; both
    // glyph and value are measured and transformed as a single line.
    Color glyphColor=color;bool literal=false;
    if(progress>0.&&color==windowTheme::title){
        if(auto* provider=uiCutoutPainter(painter)){
            const auto theme=provider->interfaceTheme();const auto accent=provider->interfaceAccent();
            const auto base=uiRoleRgb(UiColorRole::Title,theme,accent);
            const auto selected=uiRoleRgb(UiColorRole::Selected,theme,accent);
            const auto link=uiRoleRgb(UiColorRole::Link,theme,accent);
            const auto target=uiContrast(link,selected)>=4.5?link:base;
            glyphColor=uiColor(mixUiRgb(base,target,int(std::round(progress*100.))));literal=true;
        }
    }
    const std::array<UiInlineRun,2> runs{{{glyph,String::fromUcs4(static_cast<char32_t>(icon)),glyphColor,anchor,reservedIconWidth,literal},
                                         {font,text,color,UiInlineAnchor::Baseline,0.}}};
    if(text.empty()){drawEditorIcon(painter,bounds,icon,color!=windowTheme::disabled);return;}
    drawInlineUiLabel(painter,bounds,runs,alignment,gap);
}

double drawToggleSurface(Painter& painter,const RectF& bounds,Action action,int argument,bool active,bool enabled,
                         Color on,std::optional<Color> off,uint32_t kind)
{
    if(!bounds.isValid())return active?1.:0.;
    const double progress=buttonMotionValue(controlMotionKey(action,argument,kind),active,enabled);
    if(off)windowTheme::fill(painter,bounds,*off);
    if(progress>0.){on.setAlpha(int(std::round(on.alpha()*progress)));windowTheme::fill(painter,bounds,on);}
    return progress;
}

void drawToggleIcon(Painter& painter,const RectF& bounds,Icon icon,bool enabled,double progress)
{
    if(!enabled||progress<=0.){drawEditorIcon(painter,bounds,icon,enabled);return;}
    auto* provider=uiCutoutPainter(painter);
    if(!provider){drawEditorIcon(painter,bounds,icon,enabled);return;}
    const auto theme=provider->interfaceTheme();const auto accent=provider->interfaceAccent();
    const auto base=uiRoleRgb(UiColorRole::Title,theme,accent);
    const auto selected=uiRoleRgb(UiColorRole::Selected,theme,accent);
    const auto link=uiRoleRgb(UiColorRole::Link,theme,accent);
    // Choose an accent treatment that stays readable on the selected tint.
    const auto target=uiContrast(link,selected)>=4.5?link:base;
    const auto rgb=mixUiRgb(base,target,int(std::round(progress*100.)));
    Font font(u"MusescoreIcon",Font::Type::Icon);font.setPointSizeF(18.*72./draw::DPI);
    painter.setFont(font);ScopedLiteralColors literal(provider);painter.setPen(Pen(uiColor(rgb)));
    painter.drawText(bounds,AlignCenter,String::fromUcs4(static_cast<char32_t>(icon)));
}

void drawSelectionGroup(Painter& painter,std::span<const RectF> cells,int selected,uint64_t groupKey,
                        bool raised,bool enabled,SelectionGroupStyle style,int selectedIdentity,std::span<const uint8_t> enabledCells)
{
    auto usable=[&](size_t i){return enabled&&(enabledCells.empty()||(i<enabledCells.size()&&enabledCells[i]));};
    bool slide=!cells.empty()&&selected>=0&&size_t(selected)<cells.size()&&usable(size_t(selected));
    std::vector<ButtonMotion::Box> boxes;boxes.reserve(cells.size());
    RectF extent;
    for(const auto& r:cells){
        boxes.push_back({r.x(),r.y(),r.width(),r.height()});
        if(r.isValid())extent=extent.isValid()?extent.united(r):r;
    }
    slide=slide&&selectionLane(boxes)!=SelectionLane::None;
    if(auto* provider=uiCutoutPainter(painter);provider&&provider->uiCutoutsActive()&&!provider->hardUiObstacles(extent).empty())slide=false;
    const bool rail=style==SelectionGroupStyle::Sidebar;
    const bool settingsRail=style==SelectionGroupStyle::SettingsRail;
    // Settings have the exact common selected colour/radius and equal
    // insets on all four edges, without Home's separate accent marker.
    const auto surface=[&](const RectF& r){
        return rail?r:(raised||settingsRail)?windowTheme::segmentedSurfaceBounds(r):r.adjusted(1.,1.,-1.,-1.);
    };
    const auto paintIndicator=[&](const RectF& r,double opacity){
        if(!r.isValid()||opacity<=0.)return;
        auto on=rail?windowTheme::hover:windowTheme::selected;
        on.setAlpha(int(std::round(on.alpha()*opacity)));
        windowTheme::fill(painter,rail?r.adjusted(3.,2.,-3.,-2.):r,on);
        if(rail&&r.height()>10.){
            auto accent=windowTheme::accent;accent.setAlpha(int(std::round(accent.alpha()*opacity)));
            windowTheme::fill(painter,RectF(r.left()+1.,r.top()+5.,3.,r.height()-10.),accent,windowTheme::Shape::Track);
        }
    };
    for(size_t i=0;i<cells.size();++i)if(cells[i].isValid()&&raised&&!rail){auto off=windowTheme::raised;if(!usable(i))off.setAlpha(112);windowTheme::fill(painter,surface(cells[i]),off);}
    const RectF target=selected>=0&&size_t(selected)<cells.size()&&usable(size_t(selected))?surface(cells[size_t(selected)]):RectF{};
    const ButtonMotion::Box box{target.x(),target.y(),target.width(),target.height()};
    const int identity=target.isValid()?(selectedIdentity>=0?selectedIdentity:selected):-1;
    const auto current=currentButtonMotion?currentButtonMotion->group(groupKey,identity,box,slide):box;
    if(slide){paintIndicator(RectF(current[0],current[1],current[2],current[3]),1.);return;}
    for(size_t i=0;i<cells.size();++i)if(cells[i].isValid())
        paintIndicator(surface(cells[i]),buttonMotionValue(mixButtonKey(groupKey,i),int(i)==selected&&usable(i),usable(i)));
}

void drawSegmentedGroup(Painter& painter,std::span<const RectF> cells,int selected,uint64_t groupKey,bool raised,bool enabled)
{
    drawSelectionGroup(painter,cells,selected,groupKey,raised,enabled);
}

void iconButton(Painter& painter, std::vector<EditorButton>& buttons, const RectF& original,
                Icon icon, Action action, int argument, bool active, bool enabled, const RectF& clip, const String& title,bool groupPainted)
{
    const auto bounds=uiFitOrOriginal(painter,original,std::min(24.,original.width()),std::min(24.,original.height()));
    const auto progress=groupPainted?buttonMotionValue(controlMotionKey(action,argument,4),active,enabled)
        :drawToggleSurface(painter,bounds.adjusted(1,1,-1,-1),action,argument,active,enabled,windowTheme::selected,std::nullopt,2);
    drawToggleIcon(painter,bounds,icon,enabled,progress);
    const RectF hitArea = clip.isValid() ? bounds.intersected(clip) : bounds;
    if (enabled && hitArea.isValid()) {
        buttons.push_back({ hitArea, action, argument, title.empty() ? actionTitle(action, argument) : title, active });
    }
}

void drawGridSnapButton(Painter& painter, std::vector<EditorButton>& buttons, const ScoreSession& score,
                        const RectF& bounds, const RectF& clip)
{
    iconButton(painter, buttons, bounds, Icon::MAGNET, Action::InspectorGridSnap, 0, score.snapToGrid(), true,
               clip, uiText(u"Snap to grid"));
}

double noteInputToolbarWidth(uint64_t visible, bool tabInput)
{
    double width = 8. + (tabInput ? 5. * buttonWidth + 100. + separatorWidth : 0.);
    forVisibleToolbarItem(visible, [&](const ToolbarItem& item) {
        width += item.icon == Icon::NONE ? separatorWidth : buttonWidth;
    });
    return width;
}

uint64_t toggleNoteToolbarItem(uint64_t visible, int index)
{
    if (index < 0 || static_cast<size_t>(index) >= items.size() || items[index].icon == Icon::NONE) {
        return visible;
    }
    return visible ^ toolbarBit(static_cast<size_t>(index));
}

int adjacentNoteToolbarItem(int index, int direction)
{
    const int step = direction < 0 ? -1 : 1;
    for (int next = index + step; next >= 0 && next < static_cast<int>(items.size()); next += step) {
        if (items[next].icon != Icon::NONE) {
            return next;
        }
    }
    return index;
}

RectF drawNoteToolbarOptions(Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen, const RectF& panel,
                             uint64_t visible, double& scroll, int focused, bool revealFocus)
{
    painter.fillRect(screen, windowTheme::scrim(85));
    buttons.clear();
    buttons.push_back({ screen, Action::BlockInput });
    const double width = panel.width();
    windowTheme::frame(painter, panel);
    label(painter, RectF(panel.left() + 12., panel.top() + 11., width - 24., 30.), u"Customize note input toolbar", 17, windowTheme::title);
    const RectF list = panel.adjusted(7., 45., -7., -44.);
    if (list.isValid()) {
        constexpr double rowHeight = 34.;
        const int columns = width >= 320. ? 2 : 1;
        const auto count = std::count_if(items.begin(), items.end(), [](const auto& item) { return item.icon != Icon::NONE; });
        const double total = ((count + columns - 1) / columns) * rowHeight;
        if (revealFocus && focused >= 0 && focused < static_cast<int>(items.size())) {
            const auto previous = std::count_if(items.begin(), items.begin() + focused,
                                                [](const auto& item) { return item.icon != Icon::NONE; });
            const double top = (previous / columns) * rowHeight;
            if (top < scroll) {
                scroll = top;
            } else if (top + rowHeight > scroll + list.height()) {
                scroll = top + rowHeight - list.height();
            }
        }
        scroll = std::clamp(scroll, 0., std::max(0., total - list.height()));
        painter.save();
        const auto rows = listScrollContent(list, total);
        painter.setClipRect(rows);
        const double colWidth = rows.width() / columns;
        int row = 0;
        for (size_t index = 0; index < items.size(); ++index) {
            const auto& item = items[index];
            if (item.icon == Icon::NONE) {
                continue;
            }
            const RectF bounds(list.left() + (row % columns) * colWidth, list.top() + (row / columns) * rowHeight - scroll,
                               colWidth - 2., rowHeight - 2.);
            const bool checked=(visible&toolbarBit(index))!=0;
            drawToggleSurface(painter,bounds,Action::ToolbarToggle,int(index),checked);
            const RectF mark(bounds.left()+6.,bounds.center().y()-10.,20.,20.);
            drawCheckbox(painter,mark,checked,false,true,{windowTheme::check,windowTheme::onCheck},controlMotionKey(Action::ToolbarToggle,int(index),3));
            const auto title=uiText(item.name);
            label(painter,bounds.adjusted(32.,0.,-3.,0.),title,13,windowTheme::title);
            const auto hit=bounds.intersected(rows);
            if(hit.isValid())buttons.push_back({hit,Action::ToolbarToggle,static_cast<int>(index),title,checked});
            if (focused == static_cast<int>(index) && bounds.intersects(list)) {
                windowTheme::fill(painter, RectF(bounds.left() + 3., bounds.bottom() - 3., bounds.width() - 6., 2.), windowTheme::link, windowTheme::Shape::Track);
            }
            ++row;
        }
        painter.restore();
        drawListScrollBar(painter, list, total, scroll, &buttons);
    }
    textButton(painter, buttons, RectF(panel.left() + 8., panel.bottom() - 36., 95., 30.), u"Reset",
               Action::ToolbarDefaults);
    textButton(painter, buttons, RectF(panel.right() - 94., panel.bottom() - 36., 74., 30.), u"Done",
               Action::ToolbarClose, 0, true);
    return list;
}

void drawNoteInputToolbar(Painter& painter, std::vector<EditorButton>& buttons, const ScoreSession& score,
                          const RectF& bounds, double scroll, uint64_t visible, bool editing)
{
    painter.fillRect(bounds, windowTheme::background);
    painter.fillRect(RectF(bounds.left(), bounds.bottom() - 1., bounds.width(), 1.), windowTheme::stroke);
    if (!bounds.isValid()) {
        return;
    }
    painter.save();
    painter.setClipRect(bounds);
    const InputState* input = score.inputState();
    const bool entry = input && input->noteEntryMode();
    const bool hasSelection = score.hasSelection();
    double x = bounds.left() + 4. - scroll;
    const auto tab = score.tabInput();
    if (tab) {
        const auto control = [&](double w, const String& title, Action action, int value, bool enabled) {
            const RectF cell(x, bounds.top() + 3., w, bounds.height() - 7.);
            textButton(painter, buttons, cell, title, action, value, false, editing && enabled, false, bounds);
            x += w;
        };
        control(buttonWidth, u"−", Action::TabString, -1, tab->string > 0);
        control(100., uiText(u"String %1").arg(tab->string + 1), Action::TabFret, -1, true);
        control(buttonWidth, u"+", Action::TabString, 1, tab->string + 1 < tab->strings);
        const String fret = tab->currentFret >= 0 ? String::number(tab->currentFret) : String(u"…");
        control(buttonWidth * 2., fret + u"  ▾", Action::TabFret, -1, true);
        const RectF next(x, bounds.top() + 3., buttonWidth, bounds.height() - 7.);
        // Same forward arrow as desktop TAB cursor movement.
        textButton(painter, buttons, next, u"→", Action::TabAdvance, 0, false, editing, false, bounds);
        x += buttonWidth;
        painter.fillRect(RectF(x + (separatorWidth - 1.) / 2., bounds.top() + 8., 1., bounds.height() - 16.), windowTheme::stroke);
        x += separatorWidth;
    }
    struct GroupSlot {const ToolbarItem* item;RectF bounds;};
    std::vector<GroupSlot> durations,voices;
    double gx=x;
    forVisibleToolbarItem(visible,[&](const ToolbarItem& item){
        if(item.icon==Icon::NONE){gx+=separatorWidth;return;}
        const RectF r(gx,bounds.top()+3.,buttonWidth,bounds.height()-7.);gx+=buttonWidth;
        if(item.action==Action::Voice)voices.push_back({&item,r});
        else if(item.duration!=DurationType::V_INVALID&&int(item.duration)>=int(DurationType::V_WHOLE)&&int(item.duration)<=int(DurationType::V_64TH))durations.push_back({&item,r});
    });
    auto group=[&](const std::vector<GroupSlot>& slots,uint32_t kind){
        if(!editing||!input||slots.size()<2||std::any_of(slots.begin(),slots.end(),[&](const auto& slot){return !bounds.contains(slot.bounds.topLeft())||!bounds.contains(slot.bounds.bottomRight());}))return false;
        std::vector<RectF> r;int selected=-1;for(size_t i=0;i<slots.size();++i){r.push_back(uiFitOrOriginal(painter,slots[i].bounds,std::min(24.,slots[i].bounds.width()),std::min(24.,slots[i].bounds.height())));if(checked(*slots[i].item,*input))selected=int(i);}
        if(selected<0)return false;
        drawSegmentedGroup(painter,r,selected,controlMotionKey(Action::NoteInput,0,kind),false);return true;
    };
    const bool durationGroup=group(durations,50),voiceGroup=group(voices,51);
    forVisibleToolbarItem(visible, [&](const ToolbarItem& item) {
        if (item.icon == Icon::NONE) {
            painter.fillRect(RectF(x + (separatorWidth - 1.) / 2., bounds.top() + 8., 1., bounds.height() - 16.), windowTheme::stroke);
            x += separatorWidth;
            return;
        }
        const RectF button(x, bounds.top() + 3., buttonWidth, bounds.height() - 7.);
        if (button.intersects(bounds)) {
            const bool needsSelection = item.action == Action::Tie || item.action == Action::Slur
                                        || item.action == Action::Flip || item.action == Action::Triplet;
            iconButton(painter, buttons, button, item.icon, item.action, item.argument,
                       input && checked(item, *input), editing && input && (!needsSelection || hasSelection || entry), bounds,{},
                       (voiceGroup&&item.action==Action::Voice)||(durationGroup&&std::any_of(durations.begin(),durations.end(),[&](const auto& s){return s.item==&item;})));
        }
        x += buttonWidth;
    });
    painter.restore();
    paintHorizontalOverflowDissolve(painter,bounds.adjusted(0.,0.,0.,-1.),noteInputToolbarWidth(visible, tab.has_value()),scroll,windowTheme::background);
}
}
