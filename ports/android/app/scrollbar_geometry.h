// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include "draw/types/geometry.h"

namespace muse::android {
// Overlay-inspired, trackless scrollbar. Coordinates are logical UI units,
// independent of screen density. Keep painted geometry and drag math together.
inline constexpr double scrollRailWidth = 5.;
inline constexpr double scrollRailEdge = 6.;
inline constexpr double scrollRailEnd = 7.;
inline constexpr double scrollRailInset = 15.;
inline constexpr double scrollMinThumb = 24.;

struct ListScrollGeometry {
    RectF rail;
    RectF thumb;
    RectF hit;
    double overflow = 0.;
    double travel = 0.;

    bool valid() const { return thumb.isValid() && travel > 0.; }
    double contentDelta(double pointerDelta) const
    {
        return valid() && std::isfinite(pointerDelta) ? pointerDelta * overflow / travel : 0.;
    }
};

inline ListScrollGeometry listScrollGeometry(const RectF& viewport, double contentHeight, double offset)
{
    ListScrollGeometry result;
    if (!viewport.isValid() || !std::isfinite(contentHeight) || contentHeight <= viewport.height()
        || viewport.width() < 12. || viewport.height() < 5.) return result;
    const double edge = std::min(scrollRailEdge, viewport.width() / 5.);
    const double end = std::min(scrollRailEnd, viewport.height() / 5.);
    const double railHeight = viewport.height() - 2. * end;
    const double width = std::min(scrollRailWidth, viewport.width() - 2. * edge);
    result.overflow = contentHeight - viewport.height();
    result.rail = RectF(viewport.right() - edge - width, viewport.top() + end, width, railHeight);
    // For very short views, retain some travel rather than filling the rail.
    const double minimum = std::min(scrollMinThumb, railHeight * .65);
    const double thumbHeight = std::min(railHeight, std::max(minimum, railHeight * viewport.height() / contentHeight));
    result.travel = railHeight - thumbHeight;
    const double fraction = std::isfinite(offset) ? std::clamp(offset / result.overflow, 0., 1.) : 0.;
    result.thumb = RectF(result.rail.left(), result.rail.top() + fraction * result.travel, width, thumbHeight);
    // The target is much wider than the visual pill, without extending into
    // neighboring windows or the resize border. Include the entire rail.
    result.hit = RectF(std::max(viewport.left(), viewport.right() - scrollRailInset),
                       viewport.top(), std::max(1., std::min(scrollRailInset, viewport.width()) - 2.), viewport.height());
    return result;
}

// Same gutter for every list with edge-aligned rows. Don't waste width on
// lists which fit, and don't collapse content in extremely narrow controls.
inline double listScrollReserve(const RectF& viewport, double contentHeight)
{
    return listScrollGeometry(viewport, contentHeight, 0.).valid() ? scrollRailInset : 0.;
}
inline RectF listScrollContent(const RectF& viewport, double contentHeight)
{
    return viewport.adjusted(0., 0., -listScrollReserve(viewport, contentHeight), 0.);
}
}
