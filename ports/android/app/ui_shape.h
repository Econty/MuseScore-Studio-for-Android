// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include <utility>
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

// Only the visual paper in workspace/reader is rounded. Keep a subtle
// radius even at extreme zoom so small pages retain almost all content.
inline double scorePaperRadius(const RectF& paper, bool enabled = true)
{
    return enabled && paper.isValid()?std::min(radius(paper,Shape::Window),.025*std::min(paper.width(),paper.height())):0.;
}
inline bool visibleRoundedCorner(const RectF& paper,const RectF& viewport,double r)
{
    if(r<=0.||!paper.intersects(viewport))return false;
    for(const double x:{paper.left(),paper.right()-r})
        for(const double y:{paper.top(),paper.bottom()-r})
            if(RectF(x,y,r,r).intersects(viewport))return true;
    return false;
}

// A docked surface touches the workspace edge and always has square
// outer corners, regardless of its window category or the display density.
inline double outerRadius(const RectF& bounds, Shape shape, bool docked)
{
    return docked ? 0. : radius(bounds, shape);
}

// Reveal the same anchored menu geometry on each frame, instead of cropping
// a fully rendered rectangular snapshot. The moving edge has its own radius.
inline RectF revealBounds(const RectF& bounds, double fraction, bool child, bool left, bool above)
{
    const double progress = std::clamp(fraction, 0., 1.);
    const double w = bounds.width() * (child ? progress : 1.);
    const double h = bounds.height() * (child ? 1. : progress);
    return RectF(left ? bounds.right() - w : bounds.left(),
                 above ? bounds.bottom() - h : bounds.top(), w, h);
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
    // The contour never changes its 36 unit directions. Compute the exact
    // same trigonometry once, not for every rounded surface and its shadows.
    static const auto unit = [] {
        std::array<PointF, 36> points;
        constexpr double halfPi = 1.57079632679489661923;
        for (int corner = 0; corner < 4; ++corner) {
            for (int step = 0; step <= 8; ++step) {
                const double angle = (corner - 1. + step / 8.) * halfPi;
                points[corner * 9 + step] = PointF(std::cos(angle), std::sin(angle));
            }
        }
        return points;
    }();
    for (int corner = 0; corner < 4; ++corner) {
        if (r <= 0. || !(corners & flags[corner])) {
            result.points[result.size++] = peaks[corner];
        } else {
            for (int step = 0; step <= 8; ++step) {
                result.points[result.size++] = centers[corner] + unit[corner * 9 + step] * r;
            }
        }
    }
    return result;
}
// Intersect two convex contours in screen coordinates. Used for stacked
// rounded clips, including the case of an orientation-reversing transform.
inline std::vector<PointF> intersectContours(std::vector<PointF> result, const std::vector<PointF>& clip)
{
    if (result.size() < 3 || clip.size() < 3) return {};
    const auto cross = [](const PointF& a, const PointF& b) { return a.x() * b.y() - a.y() * b.x(); };
    double area = 0.;
    for (size_t i = 0; i < clip.size(); ++i) area += cross(clip[i], clip[(i + 1) % clip.size()]);
    if (std::abs(area) < 1e-9) return {};
    const double orientation = area > 0. ? 1. : -1.;
    for (size_t i = 0; i < clip.size() && !result.empty(); ++i) {
        const auto a = clip[i];
        const auto edge = clip[(i + 1) % clip.size()] - a;
        if (std::abs(edge.x()) + std::abs(edge.y()) < 1e-9) continue;
        const auto distance = [&](const PointF& point) { return orientation * cross(edge, point - a); };
        auto input = std::move(result);
        result.clear();
        auto previous = input.back();
        double prev = distance(previous);
        for (const auto& point : input) {
            const double next = distance(point);
            const bool wasInside = prev >= -1e-9, inside = next >= -1e-9;
            if (wasInside != inside && std::abs(prev - next) > 1e-12)
                result.push_back(previous + (point - previous) * std::clamp(prev / (prev - next), 0., 1.));
            if (inside) result.push_back(point);
            previous = point;
            prev = next;
        }
    }
    return result.size() >= 3 ? result : std::vector<PointF>{};
}

}
