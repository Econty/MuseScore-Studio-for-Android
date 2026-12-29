// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include "draw/types/geometry.h"

namespace muse::android {
// The document is one continuous coordinate space. Center its whole bounds,
// not the first sheet, in axes that fit; leave overflowing axes at their
// original inset so negative panning and zoom anchoring work as before.
inline PointF scoreViewportOrigin(const RectF& canvas, const RectF& document,
                                  double scale, double marginX, double marginY,
                                  bool centerX, bool centerY)
{
    const double x = centerX ? std::max(marginX, (canvas.width() - document.width() * scale) / 2.) : marginX;
    const double y = centerY ? std::max(marginY, (canvas.height() - document.height() * scale) / 2.) : marginY;
    return canvas.topLeft() + PointF(x, y) - document.topLeft() * scale;
}

inline PointF scoreMinimumPan(const RectF& canvas, const RectF& document,
                              double scale, double marginX, double marginY)
{
    return { std::min(0., canvas.width() - document.width() * scale - 2. * marginX),
             std::min(0., canvas.height() - document.height() * scale - 2. * marginY) };
}

inline PointF clampScorePan(const PointF& pan, const PointF& minimum)
{
    return { std::clamp(pan.x(), minimum.x(), 0.), std::clamp(pan.y(), minimum.y(), 0.) };
}

// Keep this inverse transform shared by note seeking and pinch anchoring.
inline PointF scoreDocumentPoint(const PointF& screen, const PointF& origin, const PointF& pan, double scale)
{
    return (screen - origin - pan) * (1. / scale);
}
inline PointF scorePanForAnchor(const PointF& screen, const PointF& origin, const PointF& document, double scale)
{
    return screen - origin - document * scale;
}
}
