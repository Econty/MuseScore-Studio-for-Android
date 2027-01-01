// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <functional>
#include "draw/painter.h"
#include "ui_shape.h"
#include "ui_color_palette.h"

namespace muse::android::windowTheme {
inline void fillRadius(draw::Painter& painter, const RectF& bounds, const draw::Color& color,
                       double cornerRadius, unsigned corners = AllCorners)
{
    if (!bounds.isValid()) return;
    if (cornerRadius <= 0. || !corners) {
        painter.fillRect(bounds, color);
        return;
    }
    const auto shape = roundedContour(bounds, cornerRadius, corners);
    if (!shape.size) return;
    painter.save();
    painter.setNoPen();
    painter.setBrush(color);
    painter.drawConvexPolygon(shape.points.data(), shape.size);
    painter.restore();
}

// The common control primitive. Only explicit UI surfaces use this, never
// the score renderer, music symbols, divider lines or fixed dock backgrounds.
inline void fill(draw::Painter& painter, const RectF& bounds, const draw::Color& color,
                 Shape shape = Shape::Control, unsigned corners = AllCorners)
{
    fillRadius(painter, bounds, color, radius(bounds, shape), corners);
}

// One surface for score tabs, dock tabs, status-bar controls, navigation
// tabs and segmented inspectors. Fixed strip/window backgrounds stay square.
inline void segmentedSurface(draw::Painter& painter, const RectF& bounds, bool active = false, bool enabled = true)
{
    auto color = active && enabled ? selected : raised;
    if (!enabled) color.setAlpha(112);
    fill(painter, segmentedSurfaceBounds(bounds), color);
}

inline void field(draw::Painter& painter, const RectF& bounds, const draw::Color& border,
                  const draw::Color& color, Shape shape = Shape::Control)
{
    const double r = radius(bounds, shape);
    fillRadius(painter, bounds, border, r);
    fillRadius(painter, bounds.adjusted(1., 1., -1., -1.), color, std::max(0., r - 1.));
}

inline void outline(draw::Painter& painter, const RectF& bounds, const draw::Color& color,
                    double width, double cornerRadius, unsigned corners = AllCorners)
{
    if (!bounds.isValid() || width <= 0.) return;
    const double inset = width / 2.;
    const auto shape = roundedContour(bounds.adjusted(inset, inset, -inset, -inset),
                                      std::max(0., cornerRadius - inset), corners);
    if (!shape.size) return;
    painter.save();
    painter.setPen(draw::Pen(color, width));
    painter.setBrush(draw::BrushStyle::NoBrush);
    painter.drawConvexPolygon(shape.points.data(), shape.size);
    painter.restore();
}

// Docked panels use a zero outer radius; all floating windows use the same
// frame/shadow radius. Menus share the frame with a smaller semantic radius.
// Scoped semantic presentation hook, never applied to a generic fill/label
// or to the scrim. Only the exact window frame can start its entrance.
inline thread_local std::function<void(draw::Painter&,const RectF&)> openingFrameHook;
inline void frame(draw::Painter& painter, const RectF& bounds, bool lifted = false,
                  Shape shape = Shape::Window, bool docked = false)
{
    if(openingFrameHook)openingFrameHook(painter,bounds);
    const double r = outerRadius(bounds, shape, docked);
    for (int depth = 8; depth > 0; --depth) {
        const double spread = depth * (lifted ? 1.5 : 1.);
        fillRadius(painter, bounds.padded(spread).translated(0., lifted ? 6. : 3.),
                   shadow(lifted ? 7 : 4), docked ? 0. : r + spread);
    }
    fillRadius(painter, bounds, stroke, r);
    fillRadius(painter, bounds.adjusted(1., 1., -1., -1.), background, std::max(0., r - 1.));
}

inline void menuFrame(draw::Painter& painter, const RectF& bounds)
{
    frame(painter, bounds, true, Shape::Menu);
}
}
