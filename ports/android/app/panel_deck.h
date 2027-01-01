// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <optional>
#include <vector>

#include "draw/types/geometry.h"
#include "panel_placement.h"
#include "window_geometry.h"

namespace muse::android {
struct PanelFrame {
    Panel panel;
    RectF bounds;
    PointF offset;
    double scale;
    double opacity;
    bool interactive;
    bool active;
    bool raised;
    double blur = 0.;
    // Presentation-only morph. Logical bounds and destinations are unchanged
    // so persisted placement, keyboard nudges, and pointer ownership stay exact.
    double dockBlend = 0.;
    bool morphing = false;
    bool headerReturn = false;
    bool opening = false;
};

class PanelDeck
{
public:
    static constexpr double header = 32.;
    static constexpr double toolbarHeight = 42.;
    static constexpr double dockGripWidth = panelDockGripWidth;
    static constexpr double touchGripSize = panelTouchGripSize;

    explicit PanelDeck(SizeF minimum = { 202., 86. }, bool dialog = false) : m_minimum(minimum), m_dialog(dialog) {}
    void restore(const PanelPlacements& layout);
    const PanelPlacements& layout() const { return m_layout; }
    void setStage(const RectF& stage);
    // Temporary scale only for system-bar workspace changes. Geometry in
    // PanelPlacements always remains in the canonical, bar-hidden space.
    void setTransientScale(const SizeF& scale);
    bool transientScaled() const { return m_transientScale!=SizeF(1.,1.); }
    // The full framebuffer is only a floating paint/hit viewport. Magnetic
    // destinations and initial/recalled placement still use the workspace stage.
    void setViewport(const RectF& viewport) { m_viewport = viewport; }
    bool freePanel(Panel panel) const { return !m_dialog && m_layout[panelIndex(panel)].edge == DockEdge::None; }
    RectF panelViewport(Panel panel) const { return freePanel(panel) && m_viewport.isValid() ? m_viewport : panelStage(panel); }
    bool navigatorDocked() const;
    bool navigatorHorizontalDocked() const { return navigatorDocked() && horizontalDockPanel(Panel::Navigator,m_layout[panelIndex(Panel::Navigator)].edge); }
    void setReducedMotion(bool reduced);
    bool reducedMotion() const { return m_reducedMotion; }
    void setOutlineDrag(bool enabled) { m_outlineDrag=enabled; }
    std::optional<RectF> outlineBounds() const;
    bool dockedToolbar() const;
    bool dockedScoreControls() const;
    void dockScoreControls(double now);
    void returnToFixedHeader(Panel panel,const RectF& destination,double now);
    bool headerReturning(Panel panel) const;
    void retargetHeaderReturn(Panel panel,const RectF& actualDestination);
    static constexpr double dockMorphMs=360.;
    RectF presentationViewport() const { return m_viewport.isValid()?m_viewport:m_stage; }
    double reservedDockExtent(DockEdge edge,double now) const;
    static constexpr double tabHeight = 27.;
    bool dockedSidebar(Panel panel) const;
    std::optional<Panel> sidebar(DockEdge edge) const;
    void selectSidebar(Panel panel, double now = -1.);
    static constexpr double openingMs=340.;
    static void closeFrame(PanelFrame& frame, double elapsed);
    static void openFrame(PanelFrame& frame, double elapsed);
    bool opening(Panel panel,double now) const;
    void setOpen(Panel panel, bool open, double now);
    // Only explicit reopen recalls an unreachable floating title.
    void recoverTitle(Panel panel);
    bool isOpen(Panel panel) const { return m_layout[panelIndex(panel)].open; }
    void detach(Panel panel, double now);
    void swapSideEdges(double now);
    bool focusNext(bool backwards, double now);
    bool nudge(const PointF& movement, double now);

    std::vector<PanelFrame> frames(double now) const;
    std::optional<Panel> hit(const PointF& point, bool touch = false) const;
    RectF bounds(Panel panel) const { return m_windows[panelIndex(panel)].bounds; }
    const RectF& stage() const { return m_stage; }
    // The score tab strip and docked note-entry toolbar are fixed chrome.
    // Dock destinations and clipped viewport, not floating movement limits.
    RectF floatingStage() const;
    RectF panelStage(Panel panel) const;
    RectF grip(Panel panel) const;
    RectF touchGrip(Panel panel) const;
    bool checkTouchGrip(const PointF& point);
    WindowEdges resizeEdges(Panel panel, const PointF& point, bool touch = false) const;
    static constexpr double edgeHoldMs = 230.;
    static constexpr double touchEdgeBand = 21.;
    static constexpr double touchEdgeOutside = 8.;
    static constexpr double resizeHighlightMs = 150.;
    void checkEdgeHold(const PointF& point, double now);
    void cancelEdgeHold();
    // Zero until the hold wins the gesture; then ease in to a steady accent.
    double resizeHighlight(Panel panel, double now) const;
    bool covered(Panel panel, bool samePlane = false) const;
    bool animating(double now) const;

    enum class Mode { Raise, Body, Move, Resize, Pinch, Held };
    Mode begin(Panel panel, const PointF& point, bool touch, double now, bool allowTitleDrag = true, bool allowTouchResize = true);
    // The playback toolbar is docked in fixed header chrome, outside deck.stage().
    // Adopt a deliberate drag from that grip into the same floating window model.
    bool beginExternalDrag(Panel panel, const PointF& point, bool touch, double now, const RectF& source = {});
    void beginPinch(const PointF& a, const PointF& b);
    void update(const PointF& point, double now);
    void pinch(const PointF& a, const PointF& b);
    void hold();
    void finish(const PointF& point, double now, bool cancelled);
    void cancel();
    std::optional<Mode> mode() const { return m_input ? std::optional(m_input->mode) : std::nullopt; }
    bool moved() const { return m_input && m_input->moved; }
    // The live pointer is part of the drag model, just like the edge
    // candidate. Header zones and frozen outline rendering must not keep
    // independent, stale copies of it.
    std::optional<PointF> movePointer() const
    {
        return m_input && m_input->mode == Mode::Move && m_input->moved
            ? m_input->movePointer : std::nullopt;
    }
    DockEdge candidate() const { return m_input ? m_input->candidate : DockEdge::None; }
    std::optional<Panel> active() const { return m_active; }
    std::optional<Panel> inputPanel() const { return m_input ? std::optional(m_input->panel) : std::nullopt; }
    void advance(double now);

private:
    enum class Animation { None, Opening, Closing, Settle, Detach, Surface, Yield };
    struct Window {
        RectF bounds;
        RectF target;
        RectF origin;
        Animation animation = Animation::None;
        double start = 0.;
        PointF yield;
        double lastTap = -1000.;
        PointF tapPoint;
        struct Morph {
            RectF origin;
            RectF anchor;
            double begin=0.;
            double from=0.,to=0.;
            bool followsPointer=false,headerReturn=false;
        };
        std::optional<Morph> morph;
        SizeF lastFloatingSize;
        bool tapTouch = false;
    };
    struct Input {
        Panel panel;
        Mode mode;
        RectF startBounds;
        PointF start;
        PointF previousA;
        PointF previousB;
        PointF motionA;
        PointF motionB;
        double distance = 0.;
        double startTime;
        bool touch;
        bool moved = false;
        DockEdge candidate = DockEdge::None;
        DockEdge detachedFrom = DockEdge::None;
        WindowEdges resizeEdges {};
        bool pendingGrip = false;
        bool titleTap = false;
        double resizeReadyAt = -1.;
        std::optional<PointF> movePointer;
    };
    bool pendingEdgeHold() const;
    static double duration(Animation animation);
    void raise(Panel panel, double now);
    void reflowHeaderDependentWindows(std::optional<Panel> except = {});
    void remember(Panel panel);
    void resizeDockExtent(Panel panel,double requested);
    RectF visibleBounds(Panel panel) const;
    bool above(Panel a, Panel b) const
    {
        if (freePanel(a) != freePanel(b)) return freePanel(a);
        return m_layout[panelIndex(a)].layer > m_layout[panelIndex(b)].layer;
    }
    RectF clampRect(Panel panel, const RectF& rect) const;
    RectF snap(Panel panel, const RectF& rect, DockEdge edge) const;
    RectF resize(Panel panel, const RectF& rect, double left, double right, double top, double bottom) const;
    double edgeGap(Panel panel, const RectF& rect, DockEdge edge) const;
    RectF initialBounds(Panel panel) const;
    RectF canonicalFloating(const RectF& rect) const {return rect.scaled(SizeF(1./m_transientScale.width(),1./m_transientScale.height()));}
    RectF presentFloating(const RectF& rect) const {return rect.scaled(m_transientScale);}
    SizeF floatingSize(const SizeF& size) const {return SizeF(size.width()*m_transientScale.width(),size.height()*m_transientScale.height());}
    void animate(Panel panel, Animation animation, double now);
    RectF visualBounds(Panel panel,double now) const;
    double visualDockBlend(Panel panel,double now) const;
    void beginDockMorph(Panel panel,const RectF& origin,double from,double to,double now,bool followPointer=false,bool headerReturn=false);
    void beginReservationMorph(double now);
    std::array<double,4> logicalReservations() const;
    std::array<double,4> m_reservationOrigin{};
    double m_reservationStart=-10000.;

    PanelPlacements m_layout {};
    std::array<Window, panelIndex(Panel::Count)> m_windows {};
    RectF m_stage;
    RectF m_viewport;
    SizeF m_transientScale{1.,1.};
    bool m_preserveFloatingStage=false;
    std::array<RectF,panelIndex(Panel::Count)> m_transientCanonical{},m_transientPresented{};
    SizeF m_minimum;
    size_t m_layer = 0;
    std::optional<Panel> m_active;
    std::optional<Input> m_input;
    double m_lastFrame = 0.;
    bool m_dialog;
    bool m_reducedMotion = false;
    bool m_outlineDrag = false;
};
}
