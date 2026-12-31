// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include "panel_deck.h"

namespace muse::android {
class DialogWindow
{
public:
    explicit DialogWindow(SizeF minimum) : m_deck(minimum, true) {}

    RectF layout(const RectF& area, const SizeF& preferred, double now, bool reducedMotion, bool alignTop = false,
                 std::optional<PointF> anchor = {}, bool reopening = false)
    {
        m_deck.setReducedMotion(reducedMotion);
        m_deck.setStage(area);
        if (!m_deck.isOpen(slot) || (!m_deck.transientScaled() && !m_positioned && (preferred != m_preferred || anchor != m_anchor) && !m_deck.mode())) {
            auto positions = m_deck.layout();
            auto& window = positions[panelIndex(slot)];
            window.open = true;
            if (!m_positioned) {
                window.width = preferred.width();
                window.height = preferred.height();
                window.x = .5;
                window.y = alignTop ? 0. : .5;
                if (anchor) {
                    const double x = anchor->x() - window.width / 2.;
                    const double y = anchor->y() + 26. + window.height <= area.bottom()
                                     ? anchor->y() + 26. : anchor->y() - 26. - window.height;
                    window.x = std::clamp((x - area.left()) / std::max(1., area.width() - window.width), 0., 1.);
                    window.y = std::clamp((y - area.top()) / std::max(1., area.height() - window.height), 0., 1.);
                }
                m_anchor = anchor;
            }
            m_deck.restore(positions);
            m_preferred = preferred;
        }
        if (reopening) m_deck.recoverTitle(slot);
        m_deck.advance(now);
        return bounds();
    }

    RectF bounds() const { return m_deck.bounds(slot); }
    void setTransientScale(const SizeF& scale) { m_deck.setTransientScale(scale); }
    void setOutlineDrag(bool enabled) { m_deck.setOutlineDrag(enabled); }
    std::optional<RectF> outlineBounds() const { return m_deck.outlineBounds(); }
    WindowEdges resizeEdges(const PointF& point, bool touch = false) const { return m_deck.resizeEdges(slot, point, touch); }
    const RectF& stage() const { return m_deck.stage(); }
    DockEdge candidate() const { return m_deck.candidate(); }
    bool animating(double now) const { return m_deck.animating(now); }
    double resizeHighlight(double now) const { return m_deck.resizeHighlight(slot, now); }
    std::optional<PanelDeck::Mode> mode() const { return m_deck.mode(); }

    PanelDeck::Mode begin(const PointF& point, bool touch, double now, bool allowTitleDrag, bool allowTouchResize = true)
    {
        return m_deck.begin(slot, point, touch, now, allowTitleDrag, allowTouchResize);
    }

    void checkEdgeHold(const PointF& point, double now) { m_deck.checkEdgeHold(point, now); }
    void move(const PointF& point, double now) { m_deck.update(point, now); }
    void beginPinch(const PointF& a, const PointF& b) { m_deck.beginPinch(a, b); }
    void pinch(const PointF& a, const PointF& b) { m_deck.pinch(a, b); }
    void hold() { m_deck.hold(); }

    bool finish(const PointF& point, double now, bool cancelled)
    {
        const auto previous = m_deck.layout()[panelIndex(slot)];
        m_deck.finish(point, now, cancelled);
        const auto& current = m_deck.layout()[panelIndex(slot)];
        m_positioned = m_positioned || current.x != previous.x || current.y != previous.y
                       || current.width != previous.width || current.height != previous.height || current.edge != previous.edge
                       || current.absolute != previous.absolute;
        return !m_deck.isOpen(slot);
    }

    void cancel() { m_deck.cancel(); }

private:
    // A modal dialog occupies one slot in the same window model used by the dock panels.
    static constexpr Panel slot = static_cast<Panel>(0);
    PanelDeck m_deck;
    SizeF m_preferred;
    std::optional<PointF> m_anchor;
    bool m_positioned = false;
};
}
