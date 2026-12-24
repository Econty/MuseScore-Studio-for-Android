// SPDX-License-Identifier: GPL-3.0-only
#include "panel_deck.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace muse::android {
namespace {
constexpr DockEdge edges[] { DockEdge::Left, DockEdge::Right, DockEdge::Top, DockEdge::Bottom };
constexpr double maxSidebarFraction = .36;

double length(const PointF& p) { return std::hypot(p.x(), p.y()); }
double dot(const PointF& a, const PointF& b) { return a.x() * b.x() + a.y() * b.y(); }
double mix(double a, double b, double t) { return a + (b - a) * t; }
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
    { 380., 168. }, { 430., 200. }, { 505., 117. }, { 720., 101. }, { 300., 137. },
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
    if (!m_dialog) {
        for (size_t i = 0; i < m_layout.size(); ++i) {
            auto& state = m_layout[i];
            state.edge = panelDestination(Panel(i), state.edge);
            if (state.edge != DockEdge::None && verticalPanel(Panel(i))) {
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
        if (m_layout[index].open && (!m_active || m_layout[index].layer >= m_layout[panelIndex(*m_active)].layer)) {
            m_active = static_cast<Panel>(index);
        }
        m_windows[index].bounds = m_windows[index].target = initialBounds(static_cast<Panel>(index));
    }
}

void PanelDeck::setStage(const RectF& stage)
{
    if (stage == m_stage) {
        return;
    }
    cancel();
    m_stage = stage;
    for (size_t index = 0; index < m_windows.size(); ++index) {
        m_windows[index].bounds = m_windows[index].target = initialBounds(static_cast<Panel>(index));
    }
}

bool PanelDeck::dockedToolbar() const
{
    const auto& placement = m_layout[panelIndex(Panel::NoteInput)];
    return placement.open && placement.edge == DockEdge::Top && placement.width == 0.;
}

bool PanelDeck::dockedSidebar(Panel panel) const
{
    const auto& state = m_layout[panelIndex(panel)];
    return !m_dialog && state.edge != DockEdge::None && (verticalPanel(panel) || horizontalPanel(panel));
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
        if (previous && *previous != panel && verticalPanel(panel)) {
            // The width belongs to the dock. Keep the score still when the
            // incoming tab was last used at a different width.
            auto& selected = m_windows[panelIndex(panel)];
            m_layout[panelIndex(panel)].width = bounds(*previous).width();
            selected.target = selected.bounds = initialBounds(panel);
        }
        const bool coveredByWindow = covered(panel) && m_active != panel;
        if ((previous && *previous != panel) || coveredByWindow) {
            const double start = now < 0. ? m_lastFrame : now;
            const PointF direction = edge == DockEdge::Left ? PointF(12., 0.) : edge == DockEdge::Right ? PointF(-12., 0.)
                                     : edge == DockEdge::Top ? PointF(0., 10.) : PointF(0., -10.);
            // Displace visible windows crossed by this layer, including a
            // floating window covering the already selected tab of a dock.
            const auto& selected = m_windows[panelIndex(panel)];
            for (size_t i = 0; i < m_windows.size(); ++i) {
                const auto other = static_cast<Panel>(i);
                if (other != panel && m_layout[i].open && m_layout[i].layer > m_layout[panelIndex(panel)].layer
                    && m_windows[i].bounds.intersects(selected.bounds)
                    && (!dockedSidebar(other) || sidebar(m_layout[i].edge) == other)) {
                    m_windows[i].yield = -direction;
                    animate(other, Animation::Yield, start);
                }
            }
            m_windows[panelIndex(panel)].yield = direction;
            animate(panel, Animation::Surface, start);
        }
        m_layout[panelIndex(panel)].layer = ++m_layer;
        m_active = panel;
    }
}

void PanelDeck::reflowDockedSidebars()
{
    for (const auto panel : dockTabs) {
        if (dockedSidebar(panel)) {
            auto& window = m_windows[panelIndex(panel)];
            window.bounds = window.target = initialBounds(panel);
        }
    }
}

RectF PanelDeck::clampRect(const RectF& rect) const
{
    if (!m_stage.isValid()) {
        return {};
    }
    const double width = std::clamp(rect.width(), std::min(m_minimum.width(), m_stage.width()), m_stage.width());
    const double height = std::clamp(rect.height(), std::min(m_minimum.height(), m_stage.height()), m_stage.height());
    return { std::clamp(rect.left(), m_stage.left(), m_stage.right() - width),
             std::clamp(rect.top(), m_stage.top(), m_stage.bottom() - height), width, height };
}

RectF PanelDeck::snap(const RectF& rect, DockEdge edge) const
{
    const auto x = horizontalDock(edge);
    const auto y = verticalDock(edge);
    return rect.translated(x == DockEdge::None ? 0. : inward(x).x() * -edgeGap(rect, x),
                           y == DockEdge::None ? 0. : inward(y).y() * -edgeGap(rect, y));
}

double PanelDeck::edgeGap(const RectF& rect, DockEdge edge) const
{
    switch (edge) {
    case DockEdge::Left: return rect.left() - m_stage.left();
    case DockEdge::Right: return m_stage.right() - rect.right();
    case DockEdge::Top: return rect.top() - m_stage.top();
    case DockEdge::Bottom: return m_stage.bottom() - rect.bottom();
    case DockEdge::None: return 0.;
    default: return std::max(edgeGap(rect, horizontalDock(edge)), edgeGap(rect, verticalDock(edge)));
    }
}

RectF PanelDeck::initialBounds(Panel panel) const
{
    if (!m_stage.isValid()) {
        return {};
    }
    const auto& layout = m_layout[panelIndex(panel)];
    const auto size = preferred[panelIndex(panel)];
    if (panel == Panel::NoteInput && dockedToolbar()) {
        return RectF(m_stage.left(), m_stage.top(), m_stage.width(), std::min(m_stage.height(), toolbarHeight));
    }
    if (dockedSidebar(panel) && horizontalPanel(panel)) {
        const auto left = sidebar(DockEdge::Left), right = sidebar(DockEdge::Right);
        const double x = left ? initialBounds(*left).right() : m_stage.left();
        const double end = right ? initialBounds(*right).left() : m_stage.right();
        const double top = m_stage.top() + (dockedToolbar() ? toolbarHeight : 0.) + tabHeight;
        const double available = std::max(0., m_stage.bottom() - top);
        const bool both = sidebar(DockEdge::Top) && sidebar(DockEdge::Bottom);
        const double wanted = panel == Panel::Drumset ? 64. + tabHeight : layout.height > 0. ? layout.height : size.height;
        const double height = std::min(wanted, available * (both ? .41 : .68));
        return { x, layout.edge == DockEdge::Top ? top : m_stage.bottom() - height, end - x, height };
    }
    if (dockedSidebar(panel)) {
        const double width = std::min(layout.width > 0. ? layout.width : size.width, m_stage.width() * maxSidebarFraction);
        const double top = m_stage.top() + (dockedToolbar() ? toolbarHeight : 0.);
        return RectF(layout.edge == DockEdge::Left ? m_stage.left() : m_stage.right() - width,
                     top, width, std::max(0., m_stage.bottom() - top));
    }
    const auto base = clampRect({ m_stage.left(), m_stage.top(), layout.width > 0. ? layout.width : size.width,
                                  layout.height > 0. ? layout.height : size.height });
    const auto bounds = base.translated(layout.x * (m_stage.width() - base.width()), layout.y * (m_stage.height() - base.height()));
    return snap(bounds, layout.edge);
}

void PanelDeck::remember(Panel panel)
{
    if (!m_stage.isValid()) {
        return;
    }
    auto& state = m_layout[panelIndex(panel)];
    const auto r = m_windows[panelIndex(panel)].target;
    if (dockedSidebar(panel) && horizontalPanel(panel)) {
        state.height = r.height();
        return;
    }
    state.width = r.width();
    if (!dockedSidebar(panel)) {
        state.height = r.height();
    }
    const double xRoom = m_stage.width() - r.width();
    const double yRoom = m_stage.height() - r.height();
    if (xRoom > 0.) {
        state.x = std::clamp((r.x() - m_stage.x()) / xRoom, 0., 1.);
    }
    if (yRoom > 0.) {
        state.y = std::clamp((r.y() - m_stage.y()) / yRoom, 0., 1.);
    }
}

void PanelDeck::animate(Panel panel, Animation animation, double now)
{
    auto& window = m_windows[panelIndex(panel)];
    if (m_reducedMotion) {
        window.bounds = window.target;
        window.animation = Animation::None;
        return;
    }
    window.origin = window.bounds;
    window.animation = animation;
    window.start = now;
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
    if (open) {
        window.bounds = window.target = initialBounds(panel);
        raise(panel, now);
        animate(panel, Animation::Opening, now);
    } else {
        window.target = window.bounds;
        layout.layer = ++m_layer;
        animate(panel, Animation::Closing, now);
        if (m_active == panel) {
            m_active.reset();
            for (size_t index = 0; index < m_layout.size(); ++index) {
                if (m_layout[index].open && (!m_active || m_layout[index].layer > m_layout[panelIndex(*m_active)].layer)) {
                    m_active = static_cast<Panel>(index);
                }
            }
        }
    }
    if (toolbarBefore != dockedToolbar()) {
        reflowDockedSidebars();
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
        if (m_layout[index].open && m_layout[index].layer > layout.layer && other.bounds.intersects(window.bounds)) {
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

bool PanelDeck::covered(Panel panel) const
{
    const auto index = panelIndex(panel);
    for (size_t i = 0; i < m_layout.size(); ++i) {
        if (m_layout[i].open && m_layout[i].layer > m_layout[index].layer && m_windows[i].bounds.intersects(m_windows[index].bounds)) {
            return true;
        }
    }
    return false;
}

std::optional<Panel> PanelDeck::hit(const PointF& point) const
{
    std::optional<Panel> result;
    for (size_t index = 0; index < m_layout.size(); ++index) {
        const auto candidate = static_cast<Panel>(index);
        if (dockedSidebar(candidate) && sidebar(m_layout[index].edge) != candidate) {
            continue;
        }
        if (m_layout[index].open && m_windows[index].bounds.contains(point)
            && (!result || m_layout[index].layer >= m_layout[panelIndex(*result)].layer)) {
            result = static_cast<Panel>(index);
        }
    }
    return result;
}

RectF PanelDeck::grip(Panel panel) const
{
    const auto& bounds = m_windows[panelIndex(panel)].bounds;
    if (panel == Panel::NoteInput && dockedToolbar()) {
        return RectF(bounds.left(), bounds.top(), 17., bounds.height());
    }
    if (dockedSidebar(panel)) {
        return RectF(bounds.left(), bounds.top(), 16., header);
    }
    return { bounds.left(), bounds.top(), bounds.width(), header };
}

WindowEdges PanelDeck::resizeEdges(Panel panel, const PointF& point, bool touch) const
{
    if (panel == Panel::NoteInput && dockedToolbar()) {
        return {};
    }
    auto result = windowEdgesAt(m_windows[panelIndex(panel)].bounds, point, touch ? 13. : 6.);
    if (panel == Panel::Drumset) {
        return {};
    }
    if (dockedSidebar(panel) && horizontalPanel(panel)) {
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
    if (panel != Panel::Drumset && layout.edge != DockEdge::None) {
        const bool toolbar = panel == Panel::NoteInput && dockedToolbar();
        const bool sidebar = dockedSidebar(panel);
        layout.edge = DockEdge::None;
        if (toolbar || sidebar) {
            auto& window = m_windows[panelIndex(panel)];
            window.bounds = window.target = initialBounds(panel);
            if (toolbar) {
                reflowDockedSidebars();
            }
        }
        animate(panel, Animation::Detach, now);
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
            window.target = snap(window.bounds, state.edge);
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
        if (m_layout[index].open) {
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
    if (panel == Panel::Drumset) { return false; }
    const auto rect = clampRect(window.bounds.translated(movement));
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
    for (auto edge : edges) {
        if (dot(movement, inward(edge)) < 0. && edgeGap(rect, edge) < .01) {
            (horizontalDock(edge) != DockEdge::None ? x : y) = edge;
        }
    }
    layout.edge = panelDestination(panel, combineDock(x, y));
    window.target = window.bounds = dockedSidebar(panel) ? initialBounds(panel) : snap(rect, layout.edge);
    remember(panel);
    return true;
}

PanelDeck::Mode PanelDeck::begin(Panel panel, const PointF& point, bool touch, double now, bool allowTitleDrag)
{
    auto& window = m_windows[panelIndex(panel)];
    const bool handle = panel != Panel::Drumset && allowTitleDrag && grip(panel).contains(point);
    const auto edges = touch ? WindowEdges() : resizeEdges(panel, point);
    const Mode mode = edges ? Mode::Resize : handle ? Mode::Move : covered(panel) ? Mode::Raise : Mode::Body;
    raise(panel, now);
    if (mode != Mode::Raise) {
        window.animation = Animation::None;
        window.target = window.bounds;
    }
    if (mode != Mode::Move) {
        window.lastTap = -1000.;
    }
    m_input = Input { panel, mode, window.bounds, point, {}, {}, {}, {}, 0., now, touch };
    m_input->resizeEdges = touch ? resizeEdges(panel, point, true) : edges;
    return mode;
}

// Resolve on the first motion after the hold, even if Android sends no
// stationary events. An early drag permanently gives this contact to scrolling.
void PanelDeck::checkEdgeHold(const PointF& point, double now)
{
    if (!m_input || !m_input->touch || !m_input->resizeEdges
        || (m_input->mode != Mode::Body && m_input->mode != Mode::Move)) {
        return;
    }
    if (now - m_input->startTime >= 230.) {
        m_input->mode = Mode::Resize;
        m_input->candidate = DockEdge::None;
        m_windows[panelIndex(m_input->panel)].lastTap = -1000.;
    } else if (length(point - m_input->start) >= 5.) {
        m_input->resizeEdges = {};
    }
}

void PanelDeck::update(const PointF& point, double now)
{
    checkEdgeHold(point, now);
    if (!m_input || m_input->mode == Mode::Pinch || m_input->mode == Mode::Held || m_input->mode == Mode::Raise) {
        return;
    }
    auto& input = *m_input;
    auto& window = m_windows[panelIndex(input.panel)];
    auto& layout = m_layout[panelIndex(input.panel)];
    const auto delta = point - input.start;
    if (!input.moved && length(delta) < 5.) {
        return;
    }
    const bool integrated = (input.panel == Panel::NoteInput && dockedToolbar()) || dockedSidebar(input.panel);
    if (integrated && input.mode == Mode::Move) {
        if (dot(delta, inward(layout.edge)) < 28.) {
            return;
        }
        const auto dimensions = preferred[panelIndex(input.panel)];
        const auto floating = clampRect({ point.x() - 13., point.y() - 15., dimensions.width, dimensions.height });
        layout.edge = DockEdge::None;
        input.start = point;
        input.startBounds = window.bounds = window.target = floating;
        if (input.panel == Panel::NoteInput) {
            reflowDockedSidebars();
        }
        input.moved = true;
        return;
    }
    input.moved = true;
    window.lastTap = -1000.;
    if (input.mode == Mode::Resize) {
        if (integrated && horizontalPanel(input.panel)) {
            const double change = layout.edge == DockEdge::Top ? delta.y() : -delta.y();
            layout.height = std::clamp(input.startBounds.height() + change, 100., 520.);
            window.bounds = window.target = initialBounds(input.panel);
            return;
        }
        const SizeF maximum(m_stage.width() * (integrated ? maxSidebarFraction : 1.), m_stage.height());
        const auto rect = resizeWindowFromEdges(input.startBounds, m_stage, m_minimum, maximum, input.resizeEdges, delta);
        // A dragged boundary releases its own attachment and leaves the other axis anchored.
        auto x = horizontalDock(layout.edge);
        auto y = verticalDock(layout.edge);
        if (edgeGap(rect, x) > .01) {
            x = DockEdge::None;
        }
        if (edgeGap(rect, y) > .01) {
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
            if (nearCorner && std::abs(edgeGap(rect, first) - edgeGap(rect, second)) < 2.) {
                return DockEdge::None;
            }
            DockEdge candidate = DockEdge::None;
            double best = nearCorner ? 14. : 30.;
            for (auto edge : { first, second }) {
                const double travel = dot(delta, inward(edge));
                const double threshold = edge == detached ? 10. : nearCorner ? 3. : -10.;
                if (travel <= threshold && edgeGap(rect, edge) < best) {
                    best = edgeGap(rect, edge);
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
        const auto candidate = m_dialog ? DockEdge::None : panelDestination(input.panel, edge);
        input.candidate = candidate == layout.edge ? DockEdge::None : candidate;
        const auto normal = inward(layout.edge);
        rect = snap(clampRect(rect), layout.edge);
        rect.translate(normal.x() * .24 * std::max(0., normal.x() * delta.x()),
                       normal.y() * .24 * std::max(0., normal.y() * delta.y()));
        window.bounds = window.target = clampRect(rect);
    }
}

RectF PanelDeck::resize(const RectF& rect, double left, double right, double top, double bottom) const
{
    const auto [l, r] = resizeAxis(rect.left(), rect.right(), left, right, std::min(m_minimum.width(), m_stage.width()), m_stage.left(), m_stage.right());
    const auto [t, b] = resizeAxis(rect.top(), rect.bottom(), top, bottom, std::min(m_minimum.height(), m_stage.height()), m_stage.top(), m_stage.bottom());
    return { l, t, r - l, b - t };
}

void PanelDeck::beginPinch(const PointF& a, const PointF& b)
{
    if (!m_input || m_input->panel == Panel::Drumset || m_input->mode == Mode::Raise || m_input->mode == Mode::Held) {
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
    window.bounds = window.target = snap(clampRect(window.bounds), edge);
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
    auto rect = clampRect(window.target.translated(movement));
    const double fromA = std::abs(pa - along), fromB = std::abs(pb - along);
    const double ratio = fromA + fromB > .01 ? fromA / (fromA + fromB) : .5;
    const double first = stretch * mix(ratio, .5, together);
    const double second = stretch - first;
    const double x = std::abs(direction.x());
    const double y = std::abs(direction.y());
    rect = resize(rect, -x * (direction.x() < 0. ? second : first), x * (direction.x() < 0. ? first : second),
                  -y * (direction.y() < 0. ? second : first), y * (direction.y() < 0. ? first : second));
    if (dockedSidebar(input.panel)) {
        auto& placement = m_layout[panelIndex(input.panel)];
        if (horizontalPanel(input.panel)) {
            placement.height = std::clamp(rect.height(), 100., 520.);
        } else {
            placement.width = rect.width();
        }
        window.target = initialBounds(input.panel);
    } else {
        window.target = snap(rect, edge);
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
    const auto mode = m_input->mode;
    if (!cancelled && (mode == Mode::Move || mode == Mode::Resize)) {
        update(point, now);
    }
    const auto input = *m_input;
    m_input.reset();
    auto& window = m_windows[panelIndex(input.panel)];
    auto& layout = m_layout[panelIndex(input.panel)];
    if (mode == Mode::Move && input.moved) {
        if (!cancelled && input.candidate != DockEdge::None) {
            layout.edge = input.candidate;
        }
        if (input.panel == Panel::NoteInput && layout.edge == DockEdge::Top) {
            layout.width = 0.;
            window.bounds = window.target = initialBounds(input.panel);
            reflowDockedSidebars();
            return;
        }
        if (dockedSidebar(input.panel) && horizontalPanel(input.panel)) {
            layout.height = std::clamp(window.bounds.height(), 100., 520.);
            window.bounds = window.target = initialBounds(input.panel);
            return;
        }
        if (dockedSidebar(input.panel)) {
            layout.width = window.bounds.width();
            layout.height = 0.;
            window.bounds = window.target = initialBounds(input.panel);
            return;
        }
        window.target = snap(clampRect(window.bounds), layout.edge);
        if (window.target != window.bounds) {
            animate(input.panel, Animation::Settle, now);
        }
        remember(input.panel);
    } else if (mode == Mode::Resize || mode == Mode::Pinch || mode == Mode::Held) {
        if (input.moved) {
            remember(input.panel);
        }
    } else if (mode == Mode::Move && !cancelled && now - input.startTime < 260. && length(point - input.start) < 8.) {
        if (now - window.lastTap < 340. && input.touch == window.tapTouch && length(window.tapPoint - point) < 26.) {
            setOpen(input.panel, false, now);
        } else {
            window.lastTap = now;
            window.tapPoint = point;
            window.tapTouch = input.touch;
        }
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
    case Animation::Opening: case Animation::Settle: return 340.;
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
    for (const auto panel : dockTabs) {
        if (horizontalPanel(panel) && isOpen(panel) && dockedSidebar(panel)) {
            auto& window = m_windows[panelIndex(panel)];
            window.target = window.bounds = initialBounds(panel);
        }
    }
    const double dt = std::clamp(now - m_lastFrame, 1., 21.);
    m_lastFrame = now;
    for (auto& window : m_windows) {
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

std::vector<PanelFrame> PanelDeck::frames(double now) const
{
    std::vector<PanelFrame> result;
    for (size_t index = 0; index < m_windows.size(); ++index) {
        const auto panel = static_cast<Panel>(index);
        const auto& window = m_windows[index];
        const bool backgroundTab = dockedSidebar(panel) && sidebar(m_layout[index].edge) != panel;
        if (backgroundTab && window.animation != Animation::Closing && window.animation != Animation::Yield) {
            continue;
        }
        if (!window.bounds.isValid()) {
            continue;
        }
        const bool open = m_layout[index].open;
        const double elapsed = std::max(0., now - window.start);
        if (!open && (window.animation != Animation::Closing || elapsed >= 560.)) {
            continue;
        }
        PanelFrame frame { panel, window.bounds, {}, 1., 1., open && !backgroundTab, m_active == panel, m_input && m_input->panel == panel && m_input->moved };
        switch (window.animation) {
        case Animation::Opening: {
            const double t = ease(elapsed / 340.);
            frame.scale = mix(.94, 1., t);
            frame.opacity = t;
            frame.offset = PointF(0., 12. * (1. - t));
            break;
        }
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
        if (!m_reducedMotion && frame.raised && (m_input->mode == Mode::Move || m_input->mode == Mode::Pinch)) {
            frame.offset += PointF(0., -5.);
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
    for (const auto& window : m_windows) {
        if ((window.animation != Animation::None && now - window.start < duration(window.animation))
            || window.bounds != window.target) {
            return true;
        }
    }
    return false;
}
}
