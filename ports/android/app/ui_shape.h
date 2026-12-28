// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include "draw/types/geometry.h"

namespace muse::android::windowTheme {
// Radius in logical UI units. Keep this independent from the engraving
// renderer, whose rectangles, selection spans and paper must stay exact.
enum class Shape { Compact, Control, Menu, Window, Track };
enum Corners : unsigned { NoCorners = 0, TopLeft = 1, TopRight = 2, BottomRight = 4, BottomLeft = 8,
                          TopCorners = TopLeft | TopRight, BottomCorners = BottomLeft | BottomRight,
                          AllCorners = TopCorners | BottomCorners };

inline constexpr double compactRadius = 4.;
inline constexpr double controlRadius = 7.;
inline constexpr double menuRadius = 11.;
inline constexpr double windowRadius = 14.;

// A tab/status cell remains a full rectangular touch target. Its visible
// surface has breathing room on every side, including the bottom corners.
inline RectF segmentedSurfaceBounds(const RectF& bounds)
{
    if (!bounds.isValid()) return {};
    const double x = std::min(2., bounds.width() / 5.);
    const double y = std::min(2., bounds.height() / 5.);
    return bounds.adjusted(x, y, -x, -y);
}

inline double radius(const RectF& bounds, Shape shape)
{
    const double limit = std::max(0., std::min(bounds.width(), bounds.height()) / 2.);
    double preferred = limit;
    switch (shape) {
    case Shape::Compact: preferred = compactRadius; break;
    case Shape::Control: preferred = controlRadius; break;
    case Shape::Menu: preferred = menuRadius; break;
    case Shape::Window: preferred = windowRadius; break;
    case Shape::Track: break;
    }
    return std::min(preferred, limit);
}

// A docked surface touches the workspace edge and always has square
// outer corners, regardless of its window category or the display density.
inline double outerRadius(const RectF& bounds, Shape shape, bool docked)
{
    return docked ? 0. : radius(bounds, shape);
}

struct RoundedContour {
    std::array<PointF, 36> points {};
    size_t size = 0;
};

// Four convex quarter circles, approximated with 8 segments apiece (subpixel
// error at these radii). Convex fans batch with ordinary OpenGL ES UI fills;
// no per-button stencil clear or theme-dependent geometry is required.
inline RoundedContour roundedContour(const RectF& bounds, double requested, unsigned corners = AllCorners)
{
    RoundedContour result;
    if (!bounds.isValid()) return result;
    const double r = std::clamp(requested, 0., std::min(bounds.width(), bounds.height()) / 2.);
    const PointF peaks[] { bounds.topRight(), bounds.bottomRight(), bounds.bottomLeft(), bounds.topLeft() };
    const PointF centers[] { peaks[0] + PointF(-r, r), peaks[1] + PointF(-r, -r),
                             peaks[2] + PointF(r, -r), peaks[3] + PointF(r, r) };
    constexpr unsigned flags[] { TopRight, BottomRight, BottomLeft, TopLeft };
    constexpr double halfPi = 1.57079632679489661923;
    for (int corner = 0; corner < 4; ++corner) {
        if (r <= 0. || !(corners & flags[corner])) {
            result.points[result.size++] = peaks[corner];
        } else {
            for (int step = 0; step <= 8; ++step) {
                const double angle = (corner - 1. + step / 8.) * halfPi;
                result.points[result.size++] = centers[corner] + PointF(std::cos(angle) * r, std::sin(angle) * r);
            }
        }
    }
    return result;
}
}
