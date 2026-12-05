// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>

#include "draw/types/geometry.h"

namespace muse::android {
struct WindowEdges {
    bool left = false;
    bool right = false;
    bool top = false;
    bool bottom = false;

    explicit operator bool() const { return left || right || top || bottom; }

    int pointerShape() const
    {
        if ((left || right) && (top || bottom)) {
            return left == top ? 3 : 4;
        }
        return left || right ? 1 : top || bottom ? 2 : 0;
    }
};

inline WindowEdges windowEdgesAt(const RectF& bounds, const PointF& point)
{
    if (!bounds.isValid() || !bounds.contains(point)) {
        return {};
    }
    constexpr double edgeBand = 6.;
    const double x = std::min(edgeBand, bounds.width() / 3.);
    const double y = std::min(edgeBand, bounds.height() / 3.);
    return { point.x() - bounds.left() <= x, bounds.right() - point.x() <= x,
             point.y() - bounds.top() <= y, bounds.bottom() - point.y() <= y };
}

// Each dragged edge follows the pointer while its opposite edge stays fixed.
inline RectF resizeWindowFromEdges(const RectF& bounds, const RectF& limits, const SizeF& minimum,
                                   const SizeF& maximum, WindowEdges edges, const PointF& delta)
{
    // A new gesture can interrupt the short dock settle animation.
    const auto area = limits.united(bounds);
    const double minWidth = std::min(minimum.width(), bounds.width());
    const double minHeight = std::min(minimum.height(), bounds.height());
    const double maxWidth = std::max(bounds.width(), maximum.width());
    const double maxHeight = std::max(bounds.height(), maximum.height());
    double left = bounds.left(), right = bounds.right(), top = bounds.top(), bottom = bounds.bottom();
    if (edges.left) {
        left = std::clamp(left + delta.x(), std::max(area.left(), right - maxWidth), right - minWidth);
    } else if (edges.right) {
        right = std::clamp(right + delta.x(), left + minWidth, std::min(area.right(), left + maxWidth));
    }
    if (edges.top) {
        top = std::clamp(top + delta.y(), std::max(area.top(), bottom - maxHeight), bottom - minHeight);
    } else if (edges.bottom) {
        bottom = std::clamp(bottom + delta.y(), top + minHeight, std::min(area.bottom(), top + maxHeight));
    }
    return { left, top, edges.left || edges.right ? right - left : bounds.width(),
             edges.top || edges.bottom ? bottom - top : bounds.height() };
}
}
