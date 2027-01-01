// SPDX-License-Identifier: GPL-3.0-only
#include "panel_deck.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace muse::android {
namespace {
constexpr DockEdge edges[] { DockEdge::Left, DockEdge::Right, DockEdge::Top, DockEdge::Bottom };
constexpr double maxSidebarFraction = .36;

double length(const PointF& p) { return std::hypot(p.x(), p.y()); }
double dot(const PointF& a, const PointF& b) { return a.x() * b.x() + a.y() * b.y(); }
double mix(double a, double b, double t) { return a + (b - a) * t; }
double dockEase(double t) {
    t=std::clamp(t,0.,1.);
    if(t>=1.)return 1.;
    constexpr double k=8.;
    return (1.-(1.+k*t)*std::exp(-k*t))/(1.-(1.+k)*std::exp(-k));
}
RectF mixRect(const RectF& a,const RectF& b,double t){
    return {mix(a.x(),b.x(),t),mix(a.y(),b.y(),t),mix(a.width(),b.width(),t),mix(a.height(),b.height(),t)};
}
double ease(double t) { return 1. - std::pow(1. - std::clamp(t, 0., 1.), 3); }
double common(double a, double b) { return a * b > 0. ? std::copysign(std::min(std::abs(a), std::abs(b)), a) : 0.; }

PointF inward(DockEdge edge)
{
    const auto x = horizontalDock(edge);
    const auto y = verticalDock(edge);
    return { x == DockEdge::Left ? 1. : x == DockEdge::Right ? -1. : 0.,
             y == DockEdge::Top ? 1. : y == DockEdge::Bottom ? -1. : 0. };
}

struct PaneSize { double width, height; };
constexpr std::array<PaneSize, panelIndex(Panel::Count)> preferred {{
    { 250., 305. }, { 276., 315. }, { 245., 305. }, { 265., 305. }, { 270., 290. },
    { 278., 334. }, { 278., 315. }, { 768., 411. }, { 565., 184. }, { 484., 190. },
    { 380., 168. }, { 430., 200. }, { 505., 117. }, { 720., 101. }, { 300., 137. }, { 350., 111. },
}};

std::pair<double, double> resizeAxis(double start, double end, double near, double far,
                                     double minimum, double low, double high)
{
    low = std::min(low, start);
    high = std::max(high, end);
    if (!near) {
        return { start, std::clamp(end + far, start + minimum, high) };
    }
    if (!far) {
        return { std::clamp(start + near, low, end - minimum), end };
    }
    if (near * far > 0.) {
        const double translation = common(near, far);
        const double s = std::clamp(start + near - translation, low, end - minimum);
        const double e = std::clamp(end + far - translation, start + minimum, high);
        const double moved = std::clamp(translation, low - s, high - e);
        return { s + moved, e + moved };
    }
    const double s = std::clamp(start + near, low, high - minimum);
    const double e = std::clamp(end + far, low + minimum, high);
    if (e - s >= minimum) {
        return { s, e };
    }
    const double x = std::clamp((s + e - minimum) * .5, low, high - minimum);
    return { x, x + minimum };
}

}

void PanelDeck::restore(const PanelPlacements& layout)
{
    m_layout = layout;
    m_reservationStart=-10000.;
    m_transientCanonical.fill(RectF{});m_transientPresented.fill(RectF{});
    if (!m_dialog) {
        for (size_t i = 0; i < m_layout.size(); ++i) {
            auto& state = m_layout[i];
            state.edge = panelDestination(Panel(i), state.edge);
            // A top-docked note input toolbar has one canonical layout. Old
            // workspace entries can carry a positive floating width; that
            // must not make an attached, square, titled floating hybrid.
            if (Panel(i)==Panel::NoteInput&&state.edge==DockEdge::Top) {
                state.absolute=false;state.x=.5;state.y=0.;state.width=0.;
            }
            if (state.edge != DockEdge::None && verticalDockPanel(Panel(i),state.edge)) {
                state.height = 0.;
            }
        }
    }
    m_input.reset();
    m_active.reset();
    m_layer = 0;
    for (size_t index = 0; index < m_windows.size(); ++index) {
        m_windows[index] = Window();
        m_layer = std::max(m_layer, m_layout[index].layer);
        if (m_layout[index].open && !(Panel(index) == Panel::ScoreControls && dockedScoreControls()) && (!m_active || m_layout[index].layer >= m_layout[panelIndex(*m_active)].layer)) {
            m_active = static_cast<Panel>(index);
        }
        m_windows[index].bounds = m_windows[index].target = initialBounds(static_cast<Panel>(index));
    }
}

RectF PanelDeck::visualBounds(Panel panel,double now) const
{
    const auto& w=m_windows[panelIndex(panel)];
    if(m_reducedMotion||m_outlineDrag||!w.morph)return w.bounds;
    const auto& m=*w.morph;
    const auto shift=m.followsPointer?w.bounds.topLeft()-m.anchor.topLeft():PointF();
    return mixRect(m.origin.translated(shift),w.bounds,dockEase((now-m.begin)/dockMorphMs));
}

double PanelDeck::visualDockBlend(Panel panel,double now) const
{
    const auto& w=m_windows[panelIndex(panel)];
    if(m_reducedMotion||m_outlineDrag||!w.morph)return m_layout[panelIndex(panel)].edge!=DockEdge::None?1.:0.;
    const auto& m=*w.morph;
    return mix(m.from,m.to,dockEase((now-m.begin)/dockMorphMs));
}

void PanelDeck::beginDockMorph(Panel panel,const RectF& origin,double from,double to,double now,bool followPointer,bool headerReturn)
{
    auto& w=m_windows[panelIndex(panel)];
    w.morph.reset();
    if(m_reducedMotion||m_outlineDrag||m_dialog||!origin.isValid()||!w.bounds.isValid())return;
    w.morph=Window::Morph{origin,w.bounds,now,from,to,followPointer,headerReturn};
}

std::array<double,4> PanelDeck::logicalReservations() const
{
    std::array<double,4> extents{};
    for(size_t i=0;i<4;++i)if(const auto pane=sidebar(edges[i])){
        const auto rect=bounds(*pane);
        extents[i]=i<2?rect.width():rect.height();
    }
    return extents;
}
double PanelDeck::reservedDockExtent(DockEdge edge,double now) const
{
    const auto index=std::find(std::begin(edges),std::end(edges),edge)-std::begin(edges);
    if(index>=4)return 0.;
    const auto target=logicalReservations()[index];
    if(m_reducedMotion||m_outlineDrag)return target;
    return mix(m_reservationOrigin[index],target,dockEase((now-m_reservationStart)/dockMorphMs));
}
void PanelDeck::beginReservationMorph(double now)
{
    for(size_t i=0;i<4;++i)m_reservationOrigin[i]=reservedDockExtent(edges[i],now);
    m_reservationStart=now;
}

void PanelDeck::setTransientScale(const SizeF& requested)
{
    const SizeF scale(std::clamp(requested.width(),.1,1.),std::clamp(requested.height(),.1,1.));
    if(scale==m_transientScale)return;
    // The pointer's coordinates change with the visible window origin.
    // Complete/cancel the current gesture under its old mapping before
    // applying a new one; a new gesture at a stable scale remains valid.
    cancel();
    for(size_t i=0;i<m_windows.size();++i){
        auto& window=m_windows[i];
        if(m_layout[i].edge!=DockEdge::None||!window.bounds.isValid()){
            m_transientCanonical[i]={};m_transientPresented[i]={};continue;
        }
        // A first show snapshots the actual rectangle, including default
        // relative layouts and offscreen coordinates. Subsequent frames use
        // that exact canonical rectangle, not the previous scaled result.
        if(!m_transientCanonical[i].isValid()||window.target!=m_transientPresented[i]){
            const auto actual=window.target.isValid()?window.target:window.bounds;
            m_transientCanonical[i]=canonicalFloating(actual);
        }
        const auto presented=m_transientCanonical[i].scaled(scale);
        window.bounds=window.target=window.origin=presented;
        window.animation=Animation::None;
        m_transientPresented[i]=presented;
    }
    m_transientScale=scale;m_preserveFloatingStage=true;
    if(!transientScaled()){m_transientCanonical.fill(RectF{});m_transientPresented.fill(RectF{});}
}

void PanelDeck::setStage(const RectF& stage)
{
    const bool preserve=std::exchange(m_preserveFloatingStage,false)||transientScaled();
    if (stage == m_stage) {
        return;
    }
    const auto dragging = m_input && m_layout[panelIndex(m_input->panel)].edge == DockEdge::None
                          ? std::optional(m_input->panel) : std::nullopt;
    if (!dragging) cancel();
    m_stage = stage;
    for (size_t index = 0; index < m_windows.size(); ++index) {
        if (dragging && *dragging == static_cast<Panel>(index)) continue;
        auto& window = m_windows[index];
        if(window.morph&&window.morph->headerReturn)continue;
        if(preserve&&m_layout[index].edge==DockEdge::None&&window.bounds.isValid())continue;
        window.origin = window.bounds = window.target = initialBounds(static_cast<Panel>(index));
        window.animation = Animation::None;
    }
}

bool PanelDeck::navigatorDocked() const
{
    const auto& state = m_layout[panelIndex(Panel::Navigator)];
    return state.open && dockedSidebar(Panel::Navigator);
}

bool PanelDeck::dockedToolbar() const
{
    const auto& placement = m_layout[panelIndex(Panel::NoteInput)];
    return !m_dialog && placement.open && placement.edge == DockEdge::Top;
}

bool PanelDeck::dockedScoreControls() const
{
    const auto& state = m_layout[panelIndex(Panel::ScoreControls)];
    return !m_dialog && state.open && state.edge == DockEdge::Top;
}

void PanelDeck::dockScoreControls(double now)
{
    if (m_dialog) return;
    auto& state = m_layout[panelIndex(Panel::ScoreControls)];
    state.open = true;
    state.edge = DockEdge::Top;
    state.absolute = false;
    state.x = .5;
    state.y = 0.;
    auto& window = m_windows[panelIndex(Panel::ScoreControls)];
    window = Window();
    if (m_active == Panel::ScoreControls) m_active.reset();
    (void)now;
}

void PanelDeck::returnToFixedHeader(Panel panel,const RectF& destination,double now)
{
    if(panel!=Panel::ScoreControls&&panel!=Panel::Playback)return;
    const auto origin=visualBounds(panel,now);
    const auto from=visualDockBlend(panel,now);
    if(panel==Panel::ScoreControls)dockScoreControls(now);
    else setOpen(panel,false,now);
    if(!destination.isValid()||m_reducedMotion||m_outlineDrag||!origin.isValid())return;
    auto& w=m_windows[panelIndex(panel)];
    w.bounds=w.target=destination;
    w.animation=Animation::None;
    beginDockMorph(panel,origin,from,1.,now,false,true);
}

bool PanelDeck::headerReturning(Panel panel) const
{
    const auto& morph=m_windows[panelIndex(panel)].morph;
    return morph&&morph->headerReturn;
}

void PanelDeck::retargetHeaderReturn(Panel panel,const RectF& actualDestination)
{
    if(!headerReturning(panel)||!actualDestination.isValid())return;
    auto& w=m_windows[panelIndex(panel)];
    // The magnetic zone can span the header; the visual destination is
    // the actual toolbar allocation, known only after responsive layout.
    w.bounds=w.target=actualDestination;
}

bool PanelDeck::dockedSidebar(Panel panel) const
{
    const auto& state = m_layout[panelIndex(panel)];
    return !m_dialog && state.edge != DockEdge::None && (verticalDockPanel(panel,m_layout[panelIndex(panel)].edge) || horizontalDockPanel(panel,m_layout[panelIndex(panel)].edge));
}

std::optional<Panel> PanelDeck::sidebar(DockEdge edge) const
{
    std::optional<Panel> front;
    for (const auto panel : dockTabs) {
        const auto& placement = m_layout[panelIndex(panel)];
        if (placement.open && placement.edge == edge && dockedSidebar(panel)
            && (!front || placement.layer >= m_layout[panelIndex(*front)].layer)) {
            front = panel;
        }
    }
    return front;
}

void PanelDeck::selectSidebar(Panel panel, double now)
{
    if (dockedSidebar(panel) && isOpen(panel)) {
        const auto edge = m_layout[panelIndex(panel)].edge;
        const auto previous = sidebar(edge);
        const bool changedTab=previous&&*previous!=panel;
        auto& selected=m_windows[panelIndex(panel)];
        if(changedTab){
            // Tabs replace content in one existing dock. Its extent belongs
            // to the slot, not to whichever tab was previously visible.
            auto& layout=m_layout[panelIndex(panel)];
            const auto extent=bounds(*previous);
            if(horizontalDockPanel(panel,edge))layout.height=extent.height();
            else layout.width=extent.width();
            selected.target=selected.bounds=initialBounds(panel);
            auto& old=m_windows[panelIndex(*previous)];
            if(old.animation==Animation::Yield||old.animation==Animation::Surface)old.animation=Animation::None;
        }
        const bool coveredByWindow=covered(panel)&&m_active!=panel;
        if(changedTab||coveredByWindow){
            // Keep the discrete selection immediate. A sibling dock tab
            // must not receive a second 430ms Yield or 380ms Surface:
            // both were painting an identical tab rail with conflicting
            // active identities, repeatedly restarting the shared pill.
            if(selected.animation==Animation::Surface||selected.animation==Animation::Yield)selected.animation=Animation::None;
            const double start=now<0.?m_lastFrame:now;
            const PointF direction=edge==DockEdge::Left?PointF(12.,0.):edge==DockEdge::Right?PointF(-12.,0.)
                :edge==DockEdge::Top?PointF(0.,10.):PointF(0.,-10.);
            for(size_t i=0;i<m_windows.size();++i){
                const auto other=static_cast<Panel>(i);
                // An unrelated overlapping floating surface may still yield
                // on a layer raise; it is never another member of this rail.
                if(other!=panel&&m_layout[i].open&&m_layout[i].layer>m_layout[panelIndex(panel)].layer
                    &&!dockedSidebar(other)&&visibleBounds(other).intersects(visibleBounds(panel))){
                    m_windows[i].yield=-direction;
                    animate(other,Animation::Yield,start);
                }
            }
        }
        m_layout[panelIndex(panel)].layer = ++m_layer;
        m_active = panel;
    }
}

RectF PanelDeck::floatingStage() const
{
    if (m_dialog || !m_stage.isValid()) {
        return m_stage;
    }
    const double top = std::min(m_stage.bottom(), m_stage.top() + (dockedToolbar() ? toolbarHeight : 0.) + tabHeight);
    return { m_stage.left(), top, m_stage.width(), m_stage.bottom() - top };
}

RectF PanelDeck::panelStage(Panel panel) const
{
    if (m_dialog || (panel == Panel::NoteInput && dockedToolbar())) {
        return m_stage;
    }
    if (dockedSidebar(panel) && verticalDockPanel(panel,m_layout[panelIndex(panel)].edge)) {
        // Vertical dock headers occupy the same row as score tabs, but only
        // inside their dock; the fixed note-entry toolbar remains protected.
        const double top = std::min(m_stage.bottom(), m_stage.top() + (dockedToolbar() ? toolbarHeight : 0.));
        return { m_stage.left(), top, m_stage.width(), m_stage.bottom() - top };
    }
    return floatingStage();
}

void PanelDeck::reflowHeaderDependentWindows(std::optional<Panel> except)
{
    for (size_t i = 0; i < m_windows.size(); ++i) {
        const auto panel = static_cast<Panel>(i);
        if (panel == except) {
            continue;
        }
        auto& window = m_windows[i];
        if(window.morph&&window.morph->headerReturn)continue;
        if(transientScaled()&&m_layout[i].edge==DockEdge::None&&window.bounds.isValid())continue;
        window.bounds = window.target = window.origin = initialBounds(panel);
        window.animation = Animation::None;
    }
}

RectF PanelDeck::visibleBounds(Panel panel) const
{
    return panelViewport(panel).intersected(m_windows[panelIndex(panel)].bounds);
}

RectF PanelDeck::clampRect(Panel panel, const RectF& rect) const
{
    const auto area = panelStage(panel);
    if (!area.isValid()) {
        return {};
    }
    const auto minimum=m_layout[panelIndex(panel)].edge==DockEdge::None?floatingSize(m_minimum):m_minimum;
    const double width = std::clamp(rect.width(), std::min(minimum.width(), area.width()), area.width());
    const double height = std::clamp(rect.height(), std::min(minimum.height(), area.height()), area.height());
    return { std::clamp(rect.left(), area.left(), area.right() - width),
             std::clamp(rect.top(), area.top(), area.bottom() - height), width, height };
}

RectF PanelDeck::snap(Panel panel, const RectF& rect, DockEdge edge) const
{
    const auto x = horizontalDock(edge);
    const auto y = verticalDock(edge);
    return rect.translated(x == DockEdge::None ? 0. : inward(x).x() * -edgeGap(panel, rect, x),
                           y == DockEdge::None ? 0. : inward(y).y() * -edgeGap(panel, rect, y));
}

double PanelDeck::edgeGap(Panel panel, const RectF& rect, DockEdge edge) const
{
    const auto area = panelStage(panel);
    switch (edge) {
    case DockEdge::Left: return rect.left() - area.left();
    case DockEdge::Right: return area.right() - rect.right();
    case DockEdge::Top: return rect.top() - area.top();
    case DockEdge::Bottom: return area.bottom() - rect.bottom();
    case DockEdge::None: return 0.;
    default: return std::max(edgeGap(panel, rect, horizontalDock(edge)), edgeGap(panel, rect, verticalDock(edge)));
    }
}

RectF PanelDeck::initialBounds(Panel panel) const
{
    if (!m_stage.isValid()) {
        return {};
    }
    const auto& layout = m_layout[panelIndex(panel)];
    const auto size = preferred[panelIndex(panel)];
    if (!m_dialog && panel == Panel::ScoreControls && layout.edge == DockEdge::Top) return {};
    if (panel == Panel::NoteInput && dockedToolbar()) {
        return RectF(m_stage.left(), m_stage.top(), m_stage.width(), std::min(m_stage.height(), toolbarHeight));
    }
    if (dockedSidebar(panel) && horizontalDockPanel(panel,m_layout[panelIndex(panel)].edge)) {
        const auto left = sidebar(DockEdge::Left), right = sidebar(DockEdge::Right);
        const double x = left ? initialBounds(*left).right() : m_stage.left();
        const double end = right ? initialBounds(*right).left() : m_stage.right();
        const double top = m_stage.top() + (dockedToolbar() ? toolbarHeight : 0.) + tabHeight;
        const double available = std::max(0., m_stage.bottom() - top);
        const bool both = sidebar(DockEdge::Top) && sidebar(DockEdge::Bottom);
        const double wanted = layout.height > 0. ? layout.height : (panel==Panel::Navigator?navigatorHorizontalHeight:size.height);
        const double height = std::min(wanted, available * (both ? .41 : .68));
        return { x, layout.edge == DockEdge::Top ? top : m_stage.bottom() - height, end - x, height };
    }
    if (dockedSidebar(panel)) {
        const double width = std::min(layout.width > 0. ? layout.width : (panel==Panel::Navigator?navigatorSideWidth:size.width), m_stage.width() * maxSidebarFraction);
        const double top = m_stage.top() + (dockedToolbar() ? toolbarHeight : 0.);
        return RectF(layout.edge == DockEdge::Left ? m_stage.left() : m_stage.right() - width,
                     top, width, std::max(0., m_stage.bottom() - top));
    }
    const auto area = panelStage(panel);
    if (!area.isValid()) {
        return {};
    }
    if (layout.edge == DockEdge::None && layout.absolute) {
        return presentFloating(RectF(layout.x,layout.y,layout.width,layout.height));
    }
    // Fit legacy/default placements only. Once explicitly positioned,
    // the floating rectangle never changes size to fit the display.
    const SizeF desired(layout.width>0.?layout.width:size.width,layout.height>0.?layout.height:size.height);
    const auto actual=layout.edge==DockEdge::None?floatingSize(desired):desired;
    const auto base = clampRect(panel, { area.left(), area.top(), actual.width(), actual.height() });
    const auto bounds = base.translated(std::clamp(layout.x, 0., 1.) * (area.width() - base.width()),
                                       std::clamp(layout.y, 0., 1.) * (area.height() - base.height()));
    return snap(panel, bounds, layout.edge);
}

void PanelDeck::remember(Panel panel)
{
    const auto area = panelStage(panel);
    if (!area.isValid()) {
        return;
    }
    auto& state = m_layout[panelIndex(panel)];
    const auto r = m_windows[panelIndex(panel)].target;
    if (!m_dialog && panel==Panel::NoteInput && state.edge==DockEdge::Top) {
        // Do not serialize a docked workspace width as a floating size.
        state.absolute=false;state.x=.5;state.y=0.;state.width=0.;
        return;
    }
    if (state.edge == DockEdge::None) {
        if (!r.isValid()) return;
        const auto canonical=canonicalFloating(r);
        state.absolute = true;
        state.x = canonical.x();
        state.y = canonical.y();
        state.width = canonical.width();
        state.height = canonical.height();
        if(transientScaled()){
            m_transientCanonical[panelIndex(panel)]=canonical;
            m_transientPresented[panelIndex(panel)]=r;
        }
        return;
    }
    if (state.absolute) {
        state.absolute = false;
        state.x = state.y = .5;
    }
    if (dockedSidebar(panel) && horizontalDockPanel(panel,m_layout[panelIndex(panel)].edge)) {
        state.height = r.height();
        return;
    }
    state.width = r.width();
    if (!dockedSidebar(panel)) {
        state.height = r.height();
    }
    const double xRoom = area.width() - r.width();
    const double yRoom = area.height() - r.height();
    if (xRoom > 0.) {
        state.x = std::clamp((r.x() - area.x()) / xRoom, 0., 1.);
    }
    if (yRoom > 0.) {
        state.y = std::clamp((r.y() - area.y()) / yRoom, 0., 1.);
    }
}

// A dock is a workspace split, not an isolated floating rectangle. Commit
// its current extent to the shared geometry model at every changed pointer
// position. The same code handles all four sides and two-finger resizing.
void PanelDeck::resizeDockExtent(Panel panel,double requested)
{
    if(!dockedSidebar(panel)||!std::isfinite(requested))return;
    const auto edge=m_layout[panelIndex(panel)].edge;
    const bool horizontal=horizontalDockPanel(panel,edge);
    const auto before=bounds(panel);
    const double maximum=m_stage.width()*maxSidebarFraction;
    const double minimum=panel==Panel::Navigator?navigatorSideMinimum:m_minimum.width();
    requested=horizontal?std::clamp(requested,100.,520.)
                        :std::clamp(requested,std::min(minimum,maximum),maximum);
    const double previous=horizontal?m_layout[panelIndex(panel)].height:m_layout[panelIndex(panel)].width;
    auto& state=m_layout[panelIndex(panel)];
    (horizontal?state.height:state.width)=requested;
    const auto next=initialBounds(panel);
    const double actual=horizontal?next.height():next.width();
    if(!next.isValid()||actual<=0.){(horizontal?state.height:state.width)=previous;return;}
    if(next==before){(horizontal?state.height:state.width)=previous;return;}
    // All tabs occupying a single dock share its extent. Reflow each dock,
    // including perpendicular neighbors, from the same canonical state.
    for(const auto other:dockTabs){
        auto& placement=m_layout[panelIndex(other)];
        if(placement.open&&dockedSidebar(other)&&placement.edge==edge)
            (horizontal?placement.height:placement.width)=actual;
    }
    m_reservationStart=-10000.; // pointer-following geometry, no animation lag
    for(const auto other:dockTabs){
        if(!isOpen(other)||!dockedSidebar(other))continue;
        auto& w=m_windows[panelIndex(other)];
        const auto rect=initialBounds(other);
        if(w.target==rect&&w.bounds==rect)continue;
        w.target=w.bounds=rect;
        if(w.animation==Animation::Settle)w.animation=Animation::None;
    }
}

// Snap every in-flight transition to its final logical state immediately.
void PanelDeck::setReducedMotion(bool reduced)
{
    if (m_reducedMotion == reduced) return;
    m_reducedMotion = reduced;
    if (!reduced) return;
    for (auto& w : m_windows) {
        w.bounds = w.target;
        w.animation = Animation::None;
        w.morph.reset();
    }
    m_reservationStart=-10000.;
}

std::optional<RectF> PanelDeck::outlineBounds() const
{
    if (!m_outlineDrag || !m_input || !m_input->moved) return {};
    switch(m_input->mode) {
    case Mode::Move: case Mode::Resize: case Mode::Pinch: case Mode::Held:
        if (const auto& r=m_windows[panelIndex(m_input->panel)].target; r.isValid()) return r;
        break;
    default: break;
    }
    return {};
}

void PanelDeck::animate(Panel panel, Animation animation, double now)
{
    auto& window = m_windows[panelIndex(panel)];
    if (m_reducedMotion || (m_outlineDrag && animation == Animation::Settle)) {
        window.bounds = window.target;
        window.animation = Animation::None;
        return;
    }
    window.origin = window.bounds;
    window.animation = animation;
    window.start = now;
}

void PanelDeck::recoverTitle(Panel panel)
{
    const auto& layout = m_layout[panelIndex(panel)];
    auto& window = m_windows[panelIndex(panel)];
    const auto area = panelStage(panel);
    if (layout.edge != DockEdge::None || !window.bounds.isValid() || !area.isValid()) return;
    const auto rect = window.target;
    const auto visible = grip(panel).intersected(panelViewport(panel));
    if (visible.width() >= std::min(42., area.width()) && visible.height() >= std::min(16., area.height())) return;
    window.bounds = window.target = window.origin =
        RectF(area.left() + std::max(0., (area.width() - rect.width()) / 2.),
              area.top() + std::max(0., (area.height() - rect.height()) / 2.), rect.width(), rect.height());
    remember(panel);
}

void PanelDeck::setOpen(Panel panel, bool open, double now)
{
    auto& layout = m_layout[panelIndex(panel)];
    if (layout.open == open) {
        return;
    }
    const bool toolbarBefore = dockedToolbar();
    layout.open = open;
    auto& window = m_windows[panelIndex(panel)];
    window.lastTap = -1000.;
    window.morph.reset();
    if (!m_dialog && panel == Panel::ScoreControls && layout.edge == DockEdge::Top) {
        window = Window();
        if (m_active == panel) m_active.reset();
        return;
    }
    if (open) {
        m_transientCanonical[panelIndex(panel)]={};m_transientPresented[panelIndex(panel)]={};
        window.bounds = window.target = initialBounds(panel);
        recoverTitle(panel);
        raise(panel, now);
        animate(panel, Animation::Opening, now);
    } else {
        window.target = window.bounds;
        layout.layer = ++m_layer;
        animate(panel, Animation::Closing, now);
        if (m_active == panel) {
            m_active.reset();
            for (size_t index = 0; index < m_layout.size(); ++index) {
                if (m_layout[index].open && !(Panel(index) == Panel::ScoreControls && dockedScoreControls()) && (!m_active || m_layout[index].layer > m_layout[panelIndex(*m_active)].layer)) {
                    m_active = static_cast<Panel>(index);
                }
            }
        }
    }
    if (toolbarBefore != dockedToolbar()) {
        // The score tab row moves immediately, so no stale window animation
        // may leave a floating title under the newly fixed score header.
        reflowHeaderDependentWindows(panel);
        if (!open && panel == Panel::NoteInput) {
            // This is the fixed note-input strip being removed, not a
            // floating panel. Its former rectangle overlaps the new tabs.
            window.animation = Animation::None;
        }
    }
}

void PanelDeck::raise(Panel panel, double now)
{
    if (m_active == panel) {
        return;
    }
    if (dockedSidebar(panel)) {
        selectSidebar(panel, now);
        return;
    }
    auto& layout = m_layout[panelIndex(panel)];
    auto& window = m_windows[panelIndex(panel)];
    bool overlaps = false;
    for (size_t index = 0; index < m_layout.size(); ++index) {
        auto& other = m_windows[index];
        if (m_layout[index].open && m_layout[index].layer > layout.layer && visibleBounds(static_cast<Panel>(index)).intersects(visibleBounds(panel))) {
            const PointF offset = other.bounds.center() - window.bounds.center();
            other.yield = length(offset) > 1. ? PointF(13. * offset.x() / length(offset), 10. * offset.y() / length(offset) + 2.)
                                              : PointF(0., 11.);
            if (other.animation != Animation::Opening && other.animation != Animation::Settle) {
                animate(static_cast<Panel>(index), Animation::Yield, now);
            }
            overlaps = true;
        }
    }
    if (m_active) {
        m_windows[panelIndex(*m_active)].lastTap = -1000.;
    }
    m_active = panel;
    layout.layer = ++m_layer;
    if (overlaps) {
        animate(panel, Animation::Surface, now);
    }
}

bool PanelDeck::covered(Panel panel, bool samePlane) const
{
    const auto index = panelIndex(panel);
    for (size_t i = 0; i < m_layout.size(); ++i) {
        if (m_layout[i].open && (!samePlane || freePanel(static_cast<Panel>(i)) == freePanel(panel)) && above(static_cast<Panel>(i), panel) && visibleBounds(static_cast<Panel>(i)).intersects(visibleBounds(panel))) {
            return true;
        }
    }
    return false;
}

std::optional<Panel> PanelDeck::hit(const PointF& point, bool touch) const
{
    std::optional<Panel> result;
    for (size_t index = 0; index < m_layout.size(); ++index) {
        const auto candidate = static_cast<Panel>(index);
        if (candidate == Panel::ScoreControls && dockedScoreControls()) continue;
        if (dockedSidebar(candidate) && sidebar(m_layout[index].edge) != candidate) {
            continue;
        }
        if (m_layout[index].open && panelViewport(candidate).contains(point) && m_windows[index].bounds.contains(point)
            && (!result || !above(*result, candidate))) {
            result = static_cast<Panel>(index);
        }
    }
    // The normal hit always wins, including the contents of other windows.
    // Only touch may acquire the small invisible outer edge strip of a
    // floating pane, and never through the fixed chrome's clipping boundary.
    if (!result && touch) {
        for (size_t index = 0; index < m_layout.size(); ++index) {
            const auto panel = static_cast<Panel>(index);
            if (m_layout[index].open && m_layout[index].edge == DockEdge::None
                && panelStage(panel).contains(point) && resizeEdges(panel, point, true)
                && (!result || !above(*result, panel))) {
                result = panel;
            }
        }
    }
    return result;
}

RectF PanelDeck::grip(Panel panel) const
{
    const auto& bounds = m_windows[panelIndex(panel)].bounds;
    if (panel == Panel::NoteInput && dockedToolbar()) {
        return RectF(bounds.left(), bounds.top(), std::min(dockGripWidth, bounds.width()), bounds.height());
    }
    if (dockedSidebar(panel)) {
        return RectF(bounds.left(), bounds.top(), std::min(dockGripWidth, bounds.width()), std::min(tabHeight, bounds.height()));
    }
    return { bounds.left(), bounds.top(), bounds.width(), header };
}

RectF PanelDeck::touchGrip(Panel panel) const
{
    const auto bounds = m_windows[panelIndex(panel)].bounds;
    if ((panel == Panel::NoteInput && dockedToolbar()) || dockedSidebar(panel)) {
        return { bounds.left(), bounds.top(), std::min(touchGripSize, bounds.width()),
                 std::min(touchGripSize, bounds.height()) };
    }
    return grip(panel);
}

// The extra finger target includes a small strip of neighboring controls.
// It only takes an inward swipe; an ordinary tap still belongs to its
// button/tab, and a vertical list scroll does not undock a vertical pane.
bool PanelDeck::checkTouchGrip(const PointF& point)
{
    if (!m_input || !m_input->pendingGrip) {
        return false;
    }
    auto& input = *m_input;
    const auto direction = inward(m_layout[panelIndex(input.panel)].edge);
    const PointF delta = point - input.start;
    const double travel = dot(delta, direction);
    const double across = std::abs(dot(delta, PointF(-direction.y(), direction.x())));
    if (travel >= 14. && travel >= across * 1.2) {
        input.mode = Mode::Move;
        input.pendingGrip = false;
        input.resizeEdges = {};
        return true;
    }
    if ((across >= 8. && across > travel) || travel < -5.) {
        input.pendingGrip = false;
    }
    return false;
}

WindowEdges PanelDeck::resizeEdges(Panel panel, const PointF& point, bool touch) const
{
    if (panel == Panel::NoteInput && dockedToolbar()) {
        return {};
    }
    const bool free = m_layout[panelIndex(panel)].edge == DockEdge::None;
    auto result = windowEdgesAt(m_windows[panelIndex(panel)].bounds, point,
                                touch ? (free ? touchEdgeBand : 13.) : 6.,
                                touch && free ? touchEdgeOutside : 0.);
    if (dockedSidebar(panel) && horizontalDockPanel(panel,m_layout[panelIndex(panel)].edge)) {
        const bool top = m_layout[panelIndex(panel)].edge == DockEdge::Top;
        return { false, false, !top && result.top, top && result.bottom };
    }
    if (dockedSidebar(panel)) {
        result.top = result.bottom = false;
        if (m_layout[panelIndex(panel)].edge == DockEdge::Left) {
            result.left = false;
        } else {
            result.right = false;
        }
    }
    return result;
}

void PanelDeck::detach(Panel panel, double now)
{
    auto& layout = m_layout[panelIndex(panel)];
    if (layout.edge != DockEdge::None) {
        const bool toolbar = panel == Panel::NoteInput && dockedToolbar();
        const bool sidebar = dockedSidebar(panel);
        const auto origin=visualBounds(panel,now);
        const auto from=visualDockBlend(panel,now);
        beginReservationMorph(now);
        layout.edge = DockEdge::None;
        layout.absolute = false;
        if (toolbar || sidebar) {
            auto& window = m_windows[panelIndex(panel)];
            if(window.lastFloatingSize.width()>0.&&window.lastFloatingSize.height()>0.){
                layout.width=window.lastFloatingSize.width();layout.height=window.lastFloatingSize.height();
            }else{layout.width=preferred[panelIndex(panel)].width;layout.height=preferred[panelIndex(panel)].height;}
            window.bounds = window.target = initialBounds(panel);
            if (toolbar) {
                reflowHeaderDependentWindows(panel);
            }
        }
        remember(panel);
        animate(panel, Animation::Detach, now);
        beginDockMorph(panel,origin,from,0.,now);
    }
}

void PanelDeck::swapSideEdges(double now)
{
    for (size_t i = 0; i < m_layout.size(); ++i) {
        auto& state = m_layout[i];
        if (const auto side = horizontalDock(state.edge); side != DockEdge::None) {
            state.edge = combineDock(side == DockEdge::Left ? DockEdge::Right : DockEdge::Left, verticalDock(state.edge));
            const auto pane = static_cast<Panel>(i);
            auto& window = m_windows[i];
            window.target = snap(pane, window.bounds, state.edge);
            animate(pane, Animation::Settle, now);
            remember(pane);
        }
    }
}

bool PanelDeck::focusNext(bool backwards, double now)
{
    const size_t count = m_layout.size();
    const size_t from = m_active ? panelIndex(*m_active) : (backwards ? 0 : count - 1);
    for (size_t offset = 1; offset <= count; ++offset) {
        const size_t index = (from + (backwards ? count - offset : offset)) % count;
        if (m_layout[index].open && !(Panel(index) == Panel::ScoreControls && dockedScoreControls())) {
            raise(static_cast<Panel>(index), now);
            return true;
        }
    }
    return false;
}

bool PanelDeck::nudge(const PointF& movement, double now)
{
    if (!m_active || !m_stage.isValid() || m_input) {
        return false;
    }
    const auto panel = *m_active;
    auto& layout = m_layout[panelIndex(panel)];
    auto& window = m_windows[panelIndex(panel)];
    if (panel == Panel::ScoreControls && dockedScoreControls()) { return false; }
    const bool toolbarBefore = dockedToolbar();
    const auto rect = window.bounds.translated(movement);
    const auto startingEdge = layout.edge;
    auto x = horizontalDock(startingEdge);
    auto y = verticalDock(startingEdge);
    for (auto* axis : { &x, &y }) {
        if (dot(movement, inward(*axis)) > 0.) {
            *axis = DockEdge::None;
        }
    }
    if (combineDock(x, y) != startingEdge) {
        animate(panel, Animation::Detach, now);
    }
    const auto area = panelStage(panel);
    for (auto edge : edges) {
        const bool verticalEdge = horizontalDock(edge) != DockEdge::None;
        const bool overlaps = verticalEdge ? rect.top() < area.bottom() && rect.bottom() > area.top()
                                           : rect.left() < area.right() && rect.right() > area.left();
        if (overlaps && dot(movement, inward(edge)) < 0. && std::abs(edgeGap(panel, rect, edge)) < 8.) {
            (horizontalDock(edge) != DockEdge::None ? x : y) = edge;
        }
    }
    layout.edge = panelDragDestination(panel, combineDock(x, y));
    if (panel == Panel::ScoreControls && layout.edge == DockEdge::Top) {
        dockScoreControls(now);
        return true;
    }
    if (panel == Panel::NoteInput && layout.edge == DockEdge::Top) {
        layout.absolute = false;
        layout.x = .5;
        layout.y = 0.;
        layout.width = 0.;
        window.target = window.bounds = initialBounds(panel);
    }else {
        window.target = window.bounds = dockedSidebar(panel) ? initialBounds(panel)
            : snap(panel, layout.edge == DockEdge::None ? rect : clampRect(panel, rect), layout.edge);
        remember(panel);
    }
    if (toolbarBefore != dockedToolbar()) {
        reflowHeaderDependentWindows(panel);
    }
    return true;
}

PanelDeck::Mode PanelDeck::begin(Panel panel, const PointF& point, bool touch, double now, bool allowTitleDrag, bool allowTouchResize)
{
    auto& window = m_windows[panelIndex(panel)];
    const bool integrated = (panel == Panel::NoteInput && dockedToolbar()) || dockedSidebar(panel);
    const bool handle = allowTitleDrag && grip(panel).contains(point);
    const bool pendingGrip = touch && integrated && allowTitleDrag && !handle && touchGrip(panel).contains(point);
    const auto edges = touch ? WindowEdges() : resizeEdges(panel, point);
    const Mode mode = edges ? Mode::Resize : handle ? Mode::Move : covered(panel, true) ? Mode::Raise : Mode::Body;
    raise(panel, now);
    if (mode != Mode::Raise) {
        window.animation = Animation::None;
        window.morph.reset();
        window.target = window.bounds;
    }
    // The entire dock's title/tab strip can close on a double tap. A single
    // tap on it still belongs to the ordinary tab-selection action.
    const bool tabTitle = dockedSidebar(panel) && window.bounds.contains(point)
                          && point.y() < window.bounds.top() + tabHeight;
    const bool titleTap = allowTitleDrag && (handle || tabTitle);
    if (!titleTap) {
        window.lastTap = -1000.;
    }
    m_input = Input { panel, mode, window.bounds, point, {}, {}, {}, {}, 0., now, touch };
    m_input->pendingGrip = pendingGrip;
    m_input->titleTap = titleTap;
    m_input->resizeEdges = touch ? ((!allowTouchResize || (integrated && (handle || pendingGrip))) ? WindowEdges() : resizeEdges(panel, point, true)) : edges;
    if (mode == Mode::Resize) {
        m_input->resizeReadyAt = now;
    }
    return mode;
}

bool PanelDeck::beginExternalDrag(Panel panel, const PointF& point, bool touch, double now, const RectF& source)
{
    if (m_dialog || (panel != Panel::Playback && panel != Panel::ScoreControls) || m_input || !floatingStage().isValid()) {
        return false;
    }
    const auto dimensions = preferred[panelIndex(panel)];
    auto& placement = m_layout[panelIndex(panel)];
    auto& window = m_windows[panelIndex(panel)];
    // Retain a user-resized panel, but never use the fixed header's geometry.
    const auto presented=floatingSize(SizeF(placement.width>0.?placement.width:dimensions.width,
                                             placement.height>0.?placement.height:dimensions.height));
    const double width=presented.width(),height=presented.height();
    placement.edge = DockEdge::None;
    const RectF rect(point.x() - 13., point.y() - 15., width, height);
    if (!rect.isValid()) {
        return false;
    }
    placement.open = true;
    window.bounds = window.target = window.origin = rect;
    window.animation = Animation::None;
    window.lastTap = -1000.;
    raise(panel, now);
    // Keep a constant grip-to-pointer offset even beyond the workspace.
    const auto anchor = rect.topLeft() + PointF(13., 15.);
    m_input = Input { panel, Mode::Move, rect, anchor, {}, {}, {}, {}, 0., now, touch };
    m_input->moved = true;
    m_input->movePointer = point;
    remember(panel);
    beginDockMorph(panel,source,1.,0.,now,true);
    return true;
}

bool PanelDeck::pendingEdgeHold() const
{
    return m_input && m_input->touch && m_input->resizeEdges
           && (m_input->mode == Mode::Body || m_input->mode == Mode::Move || m_input->mode == Mode::Raise);
}

void PanelDeck::cancelEdgeHold()
{
    if (pendingEdgeHold()) {
        m_input->resizeEdges = {};
    }
}

// An early drag permanently gives this contact to scrolling/moving.
// advance() also checks a stationary touch, so the highlight appears
// before the first resize movement rather than only after the finger moves.
void PanelDeck::checkEdgeHold(const PointF& point, double now)
{
    if (!pendingEdgeHold()) {
        return;
    }
    if (now - m_input->startTime >= edgeHoldMs) {
        m_input->mode = Mode::Resize;
        m_input->resizeReadyAt = now;
        m_input->candidate = DockEdge::None;
        auto& window = m_windows[panelIndex(m_input->panel)];
        window.lastTap = -1000.;
        window.animation = Animation::None;
        window.target = window.bounds;
    } else if (length(point - m_input->start) >= 5.) {
        cancelEdgeHold();
    }
}

double PanelDeck::resizeHighlight(Panel panel, double now) const
{
    if (!m_input || m_input->panel != panel || m_input->mode != Mode::Resize) {
        return 0.;
    }
    // Even with reduced motion, keep the visual state indicator.
    return m_reducedMotion ? 1. : .4 + .6 * ease((now - m_input->resizeReadyAt) / resizeHighlightMs);
}

void PanelDeck::update(const PointF& point, double now)
{
    checkTouchGrip(point);
    checkEdgeHold(point, now);
    if (!m_input || m_input->mode == Mode::Pinch || m_input->mode == Mode::Held || m_input->mode == Mode::Raise) {
        return;
    }
    auto& input = *m_input;
    auto& window = m_windows[panelIndex(input.panel)];
    auto& layout = m_layout[panelIndex(input.panel)];
    const auto delta = point - input.start;
    if (input.mode == Mode::Move) input.movePointer = point;
    if (!input.moved && length(delta) < 5.) {
        return;
    }
    const bool integrated = (input.panel == Panel::NoteInput && dockedToolbar()) || dockedSidebar(input.panel);
    if (integrated && input.mode == Mode::Move) {
        if (dot(delta, inward(layout.edge)) < (input.touch ? 14. : 28.)) {
            return;
        }
        const auto dimensions = preferred[panelIndex(input.panel)];
        const auto oldEdge=layout.edge;
        const auto source=visualBounds(input.panel,now);
        const auto normal=inward(oldEdge);
        const auto resistance=normal*(std::max(0.,dot(delta,normal))*.24);
        beginReservationMorph(now);
        layout.edge = DockEdge::None;
        const auto canonical=window.lastFloatingSize.width()>0.&&window.lastFloatingSize.height()>0.
                             ?window.lastFloatingSize:SizeF(dimensions.width,dimensions.height);
        const auto presented=floatingSize(canonical);
        const auto anchor=input.start-input.startBounds.topLeft();
        const RectF floating(point.x()-std::clamp(anchor.x(),0.,presented.width()-1.),
                             point.y()-std::clamp(anchor.y(),0.,header-1.),presented.width(),presented.height());
        input.start = point;
        input.startBounds = window.bounds = window.target = floating;
        input.detachedFrom=DockEdge::None;
        beginDockMorph(input.panel,source.translated(resistance),1.,0.,now,true);
        if (input.panel == Panel::NoteInput) {
            reflowHeaderDependentWindows(input.panel);
        }
        input.moved = true;
        return;
    }
    input.moved = true;
    window.lastTap = -1000.;
    if (input.mode == Mode::Resize) {
        if (dockedSidebar(input.panel)) {
            const bool horizontal=horizontalDockPanel(input.panel,layout.edge);
            const double change=horizontal?(layout.edge==DockEdge::Top?delta.y():-delta.y())
                                          :(layout.edge==DockEdge::Left?delta.x():-delta.x());
            resizeDockExtent(input.panel,(horizontal?input.startBounds.height():input.startBounds.width())+change);
            return;
        }
        const auto area = panelStage(input.panel);
        if (!area.isValid()) {
            return;
        }
        const SizeF maximum(area.width() * (integrated ? maxSidebarFraction : 1.), area.height());
        const SizeF dockMinimum(input.panel==Panel::Navigator&&integrated&&horizontalDock(layout.edge)!=DockEdge::None
                               ? navigatorSideMinimum : m_minimum.width(),m_minimum.height());
        const auto minimum=layout.edge==DockEdge::None?floatingSize(m_minimum):dockMinimum;
        const auto rect = layout.edge == DockEdge::None
            ? resizeFreeWindowFromEdges(input.startBounds, minimum, input.resizeEdges, delta)
            : resizeWindowFromEdges(input.startBounds, area, minimum, maximum, input.resizeEdges, delta);
        // A dragged boundary releases its own attachment and leaves the other axis anchored.
        auto x = horizontalDock(layout.edge);
        auto y = verticalDock(layout.edge);
        if (edgeGap(input.panel, rect, x) > .01) {
            x = DockEdge::None;
        }
        if (edgeGap(input.panel, rect, y) > .01) {
            y = DockEdge::None;
        }
        layout.edge = combineDock(x, y);
        window.bounds = window.target = rect;
    } else if (input.mode == Mode::Move) {
        auto rect = input.startBounds.translated(delta);
        const auto startingEdge = layout.edge;
        auto x = horizontalDock(startingEdge);
        auto y = verticalDock(startingEdge);
        auto detachedX = horizontalDock(input.detachedFrom);
        auto detachedY = verticalDock(input.detachedFrom);
        const auto pullAxis = [&](DockEdge& dock, DockEdge& detached) {
            if (dot(delta, inward(dock)) >= 28.) {
                detached = std::exchange(dock, DockEdge::None);
            }
            if (detached != DockEdge::None) {
                const auto normal = inward(detached);
                rect.translate(-normal * (21.28 * std::exp(-std::max(0., dot(delta, normal) - 28.) / 24.)));
            }
        };
        pullAxis(x, detachedX);
        pullAxis(y, detachedY);
        layout.edge = combineDock(x, y);
        input.detachedFrom = combineDock(detachedX, detachedY);
        if (layout.edge != startingEdge) {
            animate(input.panel, Animation::Detach, now);
        }
        auto nearest = [&](DockEdge first, DockEdge second, DockEdge pinned, DockEdge detached, bool nearCorner) {
            if (pinned != DockEdge::None) {
                return pinned;
            }
            if (nearCorner && std::abs(std::abs(edgeGap(input.panel, rect, first)) - std::abs(edgeGap(input.panel, rect, second))) < 2.) {
                return DockEdge::None;
            }
            DockEdge candidate = DockEdge::None;
            double best = nearCorner ? 14. : 30.;
            for (auto edge : { first, second }) {
                const double travel = dot(delta, inward(edge));
                const double threshold = edge == detached ? 10. : nearCorner ? 3. : -10.;
                const auto area = panelStage(input.panel);
                const bool verticalEdge = horizontalDock(edge) != DockEdge::None;
                const bool overlaps = verticalEdge ? rect.top() < area.bottom() && rect.bottom() > area.top()
                                                   : rect.left() < area.right() && rect.right() > area.left();
                const double gap = std::abs(edgeGap(input.panel, rect, edge));
                if (overlaps && travel <= threshold && gap < best) {
                    best = gap;
                    candidate = edge;
                }
            }
            return candidate;
        };
        auto candidateX = nearest(DockEdge::Left, DockEdge::Right, x, detachedX, false);
        auto candidateY = nearest(DockEdge::Top, DockEdge::Bottom, y, detachedY, false);
        if (candidateX != DockEdge::None && candidateY == DockEdge::None) {
            candidateY = nearest(DockEdge::Top, DockEdge::Bottom, y, detachedY, true);
        } else if (candidateY != DockEdge::None && candidateX == DockEdge::None) {
            candidateX = nearest(DockEdge::Left, DockEdge::Right, x, detachedX, true);
        }
        const auto edge = combineDock(candidateX, candidateY);
        auto candidate = m_dialog ? DockEdge::None : panelDragDestination(input.panel, edge);
        if (!m_dialog && input.panel == Panel::Navigator) {
            candidate = candidateX;
            if(candidateY!=DockEdge::None&&(candidate==DockEdge::None||
                std::abs(edgeGap(input.panel,rect,candidateY))<std::abs(edgeGap(input.panel,rect,candidate))))
                candidate=candidateY;
        }
        input.candidate = candidate == layout.edge ? DockEdge::None : candidate;
        if(!m_reducedMotion&&!m_outlineDrag&&!m_dialog&&input.candidate!=DockEdge::None&&layout.edge==DockEdge::None){
            const auto snapped=snap(input.panel,rect,input.candidate);
            const double distance=length(snapped.topLeft()-rect.topLeft());
            const double t=std::clamp(1.-distance/30.,0.,1.);
            rect.translate((snapped.topLeft()-rect.topLeft())*(.34*t*t*(3.-2.*t)));
        }
        const auto normal = inward(layout.edge);
        rect = snap(input.panel, rect, layout.edge);
        rect.translate(normal.x() * .24 * std::max(0., normal.x() * delta.x()),
                       normal.y() * .24 * std::max(0., normal.y() * delta.y()));
        window.bounds = window.target = rect;
    }
}

RectF PanelDeck::resize(Panel panel, const RectF& rect, double left, double right, double top, double bottom) const
{
    const auto area = panelStage(panel);
    if (!area.isValid()) {
        return {};
    }
    const bool free = m_layout[panelIndex(panel)].edge == DockEdge::None;
    const double inf = std::numeric_limits<double>::infinity();
    const auto minimum=free?floatingSize(m_minimum):m_minimum;
    const auto [l, r] = resizeAxis(rect.left(), rect.right(), left, right,
                                  std::min(minimum.width(), free ? rect.width() : area.width()), free ? -inf : area.left(), free ? inf : area.right());
    const auto [t, b] = resizeAxis(rect.top(), rect.bottom(), top, bottom,
                                  std::min(minimum.height(), free ? rect.height() : area.height()), free ? -inf : area.top(), free ? inf : area.bottom());
    return { l, t, std::min(r - l, 16384.), std::min(b - t, 16384.) };
}

void PanelDeck::beginPinch(const PointF& a, const PointF& b)
{
    if (!m_input || (m_input->panel == Panel::NoteInput && dockedToolbar())
        || m_input->mode == Mode::Raise || m_input->mode == Mode::Held) {
        return;
    }
    auto& input = *m_input;
    auto& window = m_windows[panelIndex(input.panel)];
    window.animation = Animation::None;
    input.mode = Mode::Pinch;
    input.moved = true;
    input.candidate = DockEdge::None;
    input.previousA = a;
    input.previousB = b;
    input.distance = length(b - a);
    const auto edge = m_layout[panelIndex(input.panel)].edge;
    window.bounds = window.target = snap(input.panel, edge == DockEdge::None ? window.bounds : clampRect(input.panel, window.bounds), edge);
}

void PanelDeck::pinch(const PointF& a, const PointF& b)
{
    if (!m_input || m_input->mode != Mode::Pinch) {
        return;
    }
    auto& input = *m_input;
    auto& window = m_windows[panelIndex(input.panel)];
    const PointF oldAxis = input.previousB - input.previousA;
    const PointF newAxis = b - a;
    const PointF da = a - input.previousA;
    const PointF db = b - input.previousB;
    input.previousA = a;
    input.previousB = b;
    if (da.isNull() && db.isNull()) {
        return;
    }
    const double distance = length(newAxis);
    const PointF direction = distance > .01 ? newAxis * (1. / distance) : PointF(1., 0.);
    const PointF oldDirection = length(oldAxis) > .01 ? oldAxis * (1. / length(oldAxis)) : direction;
    const PointF mean = direction + oldDirection;
    const PointF axis = length(mean) > .01 ? mean * (1. / length(mean)) : direction;
    const PointF cross(-axis.y(), axis.x());
    const double rotation = std::abs(dot(db - da, cross));
    double damping = std::clamp((rotation - .25) / 1.75, 0., 1.);
    damping *= damping * (3. - 2. * damping);
    const double newDistance = std::clamp(input.distance, distance - 2.6 * damping, distance + 2.6 * damping);
    const double stretch = newDistance - input.distance;
    input.distance = newDistance;

    input.motionA += (da - input.motionA) * .4;
    input.motionB += (db - input.motionB) * .4;
    const double shared = length(input.motionA + input.motionB) * .5;
    double together = shared < .01 ? 0. : std::clamp((1.95 - length(input.motionA - input.motionB) / shared) / .75, 0., 1.);
    together *= together * (3. - 2. * together);
    const double pa = dot(da, axis), pb = dot(db, axis);
    const double along = common(pa, pb);
    const double across = common(dot(da, cross), dot(db, cross));
    const double rejection = std::clamp(std::abs(stretch) / (.5 * rotation + .5), 0., 1.);
    const double weight = (1. - together) * (1. - damping * (1. - rejection));
    auto movement = (da + db) * (.5 * together) + (axis * along + cross * across) * weight;
    const auto edge = m_layout[panelIndex(input.panel)].edge;
    const auto normal = inward(edge);
    if (normal.x()) {
        movement.setX(0.);
    }
    if (normal.y()) {
        movement.setY(0.);
    }
    auto rect = window.target.translated(movement);
    if (edge != DockEdge::None) rect = clampRect(input.panel, rect);
    const double fromA = std::abs(pa - along), fromB = std::abs(pb - along);
    const double ratio = fromA + fromB > .01 ? fromA / (fromA + fromB) : .5;
    const double first = stretch * mix(ratio, .5, together);
    const double second = stretch - first;
    const double x = std::abs(direction.x());
    const double y = std::abs(direction.y());
    rect = resize(input.panel, rect, -x * (direction.x() < 0. ? second : first), x * (direction.x() < 0. ? first : second),
                  -y * (direction.y() < 0. ? second : first), y * (direction.y() < 0. ? first : second));
    if (dockedSidebar(input.panel)) {
        resizeDockExtent(input.panel,horizontalDockPanel(input.panel,edge)?rect.height():rect.width());
    } else {
        window.target = snap(input.panel, edge == DockEdge::None ? rect : clampRect(input.panel, rect), edge);
    }
    if (m_reducedMotion) {
        window.bounds = window.target;
    }
}

void PanelDeck::hold()
{
    if (m_input && m_input->mode == Mode::Pinch) {
        m_input->mode = Mode::Held;
    }
}

void PanelDeck::finish(const PointF& point, double now, bool cancelled)
{
    if (!m_input) {
        return;
    }
    if (!cancelled) {
        checkEdgeHold(point, now);
        if (m_input->mode == Mode::Move || m_input->mode == Mode::Resize) {
            update(point, now);
        }
    }
    const auto input = *m_input;
    const auto mode = input.mode;
    const auto visual=visualBounds(input.panel,now);
    const auto blend=visualDockBlend(input.panel,now);
    m_input.reset();
    auto& window = m_windows[panelIndex(input.panel)];
    auto& layout = m_layout[panelIndex(input.panel)];
    if (m_outlineDrag && input.moved) { window.bounds=window.target; window.animation=Animation::None; }
    if (mode == Mode::Move && input.moved) {
        const bool newlyDocked=!cancelled&&input.candidate!=DockEdge::None;
        if (newlyDocked) {
            beginReservationMorph(now);
            if(layout.edge==DockEdge::None)window.lastFloatingSize=canonicalFloating(window.bounds).size();
            layout.edge=input.candidate;
        }
        if (layout.edge != DockEdge::None && layout.absolute) {
            layout.absolute = false;
            layout.x = layout.y = .5;
        }
        if (input.panel == Panel::ScoreControls && layout.edge == DockEdge::Top) {
            dockScoreControls(now);
            return;
        }
        if (input.panel == Panel::NoteInput && layout.edge == DockEdge::Top) {
            layout.width = 0.;
            window.bounds = window.target = initialBounds(input.panel);
            reflowHeaderDependentWindows(input.panel);
            if(newlyDocked)beginDockMorph(input.panel,visual,blend,1.,now);
            return;
        }
        if (dockedSidebar(input.panel) && horizontalDockPanel(input.panel,m_layout[panelIndex(input.panel)].edge)) {
            layout.height = input.panel==Panel::Navigator && input.candidate!=DockEdge::None ? navigatorHorizontalHeight : std::clamp(window.bounds.height(), 100., 520.);
            window.bounds = window.target = initialBounds(input.panel);
            if(newlyDocked)beginDockMorph(input.panel,visual,blend,1.,now);
            return;
        }
        if (dockedSidebar(input.panel)) {
            if(input.panel==Panel::Navigator&&input.candidate!=DockEdge::None) {
                const auto previous=sidebar(layout.edge);
                layout.width=previous&&*previous!=input.panel ? bounds(*previous).width() : navigatorSideWidth;
            } else layout.width = window.bounds.width();
            layout.height = 0.;
            window.bounds = window.target = initialBounds(input.panel);
            if(newlyDocked)beginDockMorph(input.panel,visual,blend,1.,now);
            return;
        }
        window.target = snap(input.panel, layout.edge == DockEdge::None ? window.bounds : clampRect(input.panel, window.bounds), layout.edge);
        if(newlyDocked&&!m_reducedMotion&&!m_outlineDrag){
            window.bounds=window.target;window.animation=Animation::None;
            beginDockMorph(input.panel,visual,blend,1.,now);
        }else if (window.target != window.bounds) animate(input.panel, Animation::Settle, now);
        remember(input.panel);
    } else if (mode == Mode::Resize || mode == Mode::Pinch || mode == Mode::Held) {
        if (input.moved) {
            remember(input.panel);
        }
    }
    if(mode==Mode::Move&&!input.moved&&layout.edge!=DockEdge::None&&input.movePointer&&
       !m_reducedMotion&&!m_outlineDrag){
        const auto normal=inward(layout.edge);
        const auto shift=normal*(.24*std::max(0.,dot(*input.movePointer-input.start,normal)));
        if(!shift.isNull())beginDockMorph(input.panel,window.bounds.translated(shift),1.,1.,now);
    }
    if (input.titleTap && !input.moved && !cancelled && mode != Mode::Pinch && mode != Mode::Held
        && !(input.touch && mode == Mode::Resize)
        && now - input.startTime < edgeHoldMs && length(point - input.start) < 8.) {
        if (now - window.lastTap < 340. && input.touch == window.tapTouch && length(window.tapPoint - point) < 26.) {
            setOpen(input.panel, false, now);
        } else {
            window.lastTap = now;
            window.tapPoint = point;
            window.tapTouch = input.touch;
        }
    } else {
        window.lastTap = -1000.;
    }
}

void PanelDeck::cancel()
{
    if (m_input) {
        finish(m_input->start, m_lastFrame, true);
    }
}

double PanelDeck::duration(Animation animation)
{
    switch (animation) {
    case Animation::Opening: return openingMs;
    case Animation::Settle: return 340.;
    case Animation::Closing: return 560.;
    case Animation::Detach: return 310.;
    case Animation::Surface: return 380.;
    case Animation::Yield: return 430.;
    case Animation::None: return 0.;
    }
    return 0.;
}

void PanelDeck::advance(double now)
{
    if (pendingEdgeHold()) {
        checkEdgeHold(m_input->start, now);
    }
    for (const auto panel : dockTabs) {
        if (horizontalDockPanel(panel,m_layout[panelIndex(panel)].edge) && isOpen(panel) && dockedSidebar(panel)) {
            auto& window = m_windows[panelIndex(panel)];
            window.target = window.bounds = initialBounds(panel);
        }
    }
    const double dt = std::clamp(now - m_lastFrame, 1., 21.);
    m_lastFrame = now;
    for (size_t i = 0; i < m_windows.size(); ++i) {
        auto& window = m_windows[i];
        const auto panel = static_cast<Panel>(i);
        if(window.morph&&now>=window.morph->begin+dockMorphMs){
            const bool headerReturn=window.morph->headerReturn;
            window.morph.reset();
            if(headerReturn)window.bounds=window.target={};
        }
        if (panel == Panel::ScoreControls && m_layout[i].edge == DockEdge::Top) continue;
        const bool floating = !(panel == Panel::NoteInput && dockedToolbar()) && !dockedSidebar(panel);
        if (floating && m_layout[i].edge != DockEdge::None && (m_layout[i].open || window.animation == Animation::Closing)) {
            window.bounds = clampRect(panel, window.bounds);
            window.target = clampRect(panel, window.target);
            if (window.animation == Animation::Settle) {
                window.origin = clampRect(panel, window.origin);
            }
        }
        if (m_reducedMotion) {
            window.bounds = window.target;
            window.animation = Animation::None;
            continue;
        }
        if (window.animation == Animation::Settle) {
            const double t = ease((now - window.start) / 340.);
            window.bounds = window.origin.translated((window.target.topLeft() - window.origin.topLeft()) * t);
            if (t >= 1.) {
                window.bounds = window.target;
                window.animation = Animation::None;
            }
            continue;
        }
        if (now >= window.start + duration(window.animation)) {
            window.animation = Animation::None;
        }
        if (window.animation == Animation::None && window.bounds != window.target) {
            const auto a = window.bounds;
            const auto b = window.target;
            const double t = 1. - std::exp(-dt / 13.);
            const double remaining = std::max({ std::abs(a.x() - b.x()), std::abs(a.y() - b.y()),
                                                std::abs(a.width() - b.width()), std::abs(a.height() - b.height()) });
            window.bounds = remaining < .12 ? b : RectF(mix(a.x(), b.x(), t), mix(a.y(), b.y(), t),
                                                        mix(a.width(), b.width(), t), mix(a.height(), b.height(), t));
        }
    }
}

void PanelDeck::closeFrame(PanelFrame& frame, double elapsed)
{
    const double t = std::clamp(elapsed / 560., 0., 1.);
    constexpr double times[] { 0., .23, .52, .76, 1. };
    const double scales[] { 1., .94, .61, .24, std::min(42. / frame.bounds.width(), 5. / frame.bounds.height()) };
    constexpr double alphas[] { 1., 1., .72, .22, 0. };
    const size_t end = std::min<size_t>(4, std::upper_bound(std::begin(times), std::end(times), t) - std::begin(times));
    const double fraction = (t - times[end - 1]) / (times[end] - times[end - 1]);
    frame.scale = mix(scales[end - 1], scales[end], fraction);
    frame.opacity = mix(alphas[end - 1], alphas[end], fraction);
    frame.blur = t < .62 ? 6. * std::clamp((t - .28) / .34, 0., 1.) : mix(6., 15., (t - .62) / .38);
}

void PanelDeck::openFrame(PanelFrame& frame,double elapsed)
{
    // Exact reverse of the common closing curve, with a shorter entrance.
    closeFrame(frame,560.*(1.-std::clamp(elapsed/openingMs,0.,1.)));
}
bool PanelDeck::opening(Panel panel,double now) const
{
    const auto& window=m_windows[panelIndex(panel)];
    return !m_reducedMotion&&window.animation==Animation::Opening&&now-window.start<openingMs&&!window.morph;
}

std::vector<PanelFrame> PanelDeck::frames(double now) const
{
    std::vector<PanelFrame> result;
    for (size_t index = 0; index < m_windows.size(); ++index) {
        const auto panel = static_cast<Panel>(index);
        const auto& window = m_windows[index];
        const bool morphing=window.morph&&now<window.morph->begin+dockMorphMs&&!m_reducedMotion&&!m_outlineDrag;
        const bool headerReturn=morphing&&window.morph->headerReturn;
        if (panel == Panel::ScoreControls && m_layout[index].edge == DockEdge::Top&&!headerReturn) continue;
        const bool backgroundTab = dockedSidebar(panel) && sidebar(m_layout[index].edge) != panel;
        if (backgroundTab && window.animation != Animation::Closing) {
            continue;
        }
        if (!window.bounds.isValid()) {
            continue;
        }
        const bool open = m_layout[index].open;
        const double elapsed = std::max(0., now - window.start);
        if (!open && !headerReturn && (window.animation != Animation::Closing || elapsed >= 560.)) {
            continue;
        }
        PanelFrame frame { panel, visualBounds(panel,now), {}, 1., 1., open && !backgroundTab, m_active == panel, m_input && m_input->panel == panel && m_input->moved };
        frame.morphing=morphing;frame.headerReturn=headerReturn;
        frame.dockBlend=visualDockBlend(panel,now);
        if(headerReturn){
            frame.interactive=false;frame.opacity=1.;
            result.push_back(frame);continue;
        }
        switch (window.animation) {
        case Animation::Opening:
            if(!morphing){
                openFrame(frame,elapsed);
                // The presentation is not the input geometry. Reuse the
                // same frozen rounded body as closing until the full frame
                // has arrived; the canonical layout never shrinks.
                frame.opening=elapsed<openingMs;
            }
            break;
        case Animation::Closing: closeFrame(frame, elapsed); break;
        case Animation::Surface: {
            const double t = std::min(1., elapsed / 380.);
            frame.scale = 1. - .012 * (1. - t) + .021 * std::sin(t * 3.141592653589793);
            frame.opacity = mix(.8, 1., ease(t));
            if (dockedSidebar(panel)) {
                frame.offset = window.yield * (std::sin(t * 2. * 3.141592653589793) * (1. - t));
            }
            break;
        }
        case Animation::Yield: {
            const double t = std::min(1., elapsed / 430.);
            const double pulse = std::sin(t * 3.141592653589793);
            frame.offset = window.yield * pulse;
            frame.scale = 1. - .017 * pulse;
            if (backgroundTab) {
                frame.opacity = 1. - ease(t);
            }
            break;
        }
        case Animation::Detach:
            frame.scale = 1. + .013 * std::sin(std::min(1., elapsed / 310.) * 3.141592653589793);
            break;
        case Animation::None: case Animation::Settle: break;
        }
        if(morphing){frame.scale=1.;frame.offset={};}
        if(m_input&&m_input->panel==panel&&m_input->mode==Mode::Move&&!m_input->moved&&m_input->movePointer&&
           m_layout[index].edge!=DockEdge::None&&!m_reducedMotion&&!m_outlineDrag){
            const auto normal=inward(m_layout[index].edge);
            frame.offset+=normal*(.24*std::max(0.,dot(*m_input->movePointer-m_input->start,normal)));
        }
        if (frame.raised && m_input->mode == Mode::Move && m_layout[index].edge == DockEdge::None) {
            frame.scale = 1.;
            frame.offset = {};
        } else if (!morphing&&!m_reducedMotion && frame.raised && (m_input->mode == Mode::Move || m_input->mode == Mode::Pinch)) {
            frame.offset += PointF(0., -5.);
        }
        // Animation scale, shadow lift and yield must not visually move
        // an otherwise valid floating frame above the fixed score tabs.
        if (!morphing&&m_layout[index].edge != DockEdge::None && !(panel == Panel::NoteInput && dockedToolbar()) && !dockedSidebar(panel)) {
            const auto area = panelStage(panel);
            if (!area.isValid()) { continue; }
            frame.scale = std::min({ frame.scale, area.width() / frame.bounds.width(), area.height() / frame.bounds.height() });
            const PointF pivot(frame.bounds.center().x(), frame.bounds.top() + header / 2.);
            const PointF visualOrigin = frame.bounds.topLeft() * frame.scale + pivot * (1. - frame.scale);
            const SizeF visualSize(frame.bounds.width() * frame.scale, frame.bounds.height() * frame.scale);
            const double x = std::clamp(visualOrigin.x() + frame.offset.x(), area.left(),
                                        std::max(area.left(), area.right() - visualSize.width()));
            const double y = std::clamp(visualOrigin.y() + frame.offset.y(), area.top(),
                                        std::max(area.top(), area.bottom() - visualSize.height()));
            frame.offset = PointF(x, y) - visualOrigin;
        }
        result.push_back(frame);
    }
    std::stable_sort(result.begin(), result.end(), [&](const PanelFrame& a, const PanelFrame& b) {
        return m_layout[panelIndex(a.panel)].layer < m_layout[panelIndex(b.panel)].layer;
    });
    return result;
}

bool PanelDeck::animating(double now) const
{
    if (pendingEdgeHold() || (m_input && m_input->mode == Mode::Resize && !m_reducedMotion
                              && now - m_input->resizeReadyAt < resizeHighlightMs)) {
        return true;
    }
    if (m_reducedMotion) return false;
    if(!m_outlineDrag&&now<m_reservationStart+dockMorphMs)return true;
    for (const auto& window : m_windows) {
        if(window.morph&&now<window.morph->begin+dockMorphMs&&!m_outlineDrag)return true;
        if ((window.animation != Animation::None && now - window.start < duration(window.animation))
            || window.bounds != window.target) {
            return true;
        }
    }
    return false;
}
}
