// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <span>
#include <vector>
#include "draw/types/geometry.h"

namespace muse::android {
// Reader ordering is a view concern, independent of the engraving's page
// arrangement or the user's saved editing layout.
enum class ReaderAxis { Vertical, Horizontal };
inline constexpr double readerPageGap = 12.;
inline constexpr double readerMargin = 6.;
inline constexpr double readerControlsHeight = 50.;
inline constexpr double readerControlsTimeout = 3500.; // milliseconds of inactivity

// Keep the score viewport identical while showing/hiding the floating tools.
struct ReaderOverlay {
    double deadline = 0.;
    bool held = false;
    void show(double now) { deadline = now + readerControlsTimeout; }
    void begin(double now) { held = true; show(now); }
    void end(double now) { held = false; show(now); }
    bool visible(double now) const { return held || now < deadline; }
    double remaining(double now) const { return std::max(0., deadline - now); }
};

inline RectF readerControlsBounds(const RectF& screen)
{
    const double width = std::min(390., std::max(1., screen.width() - 16.));
    const double height = std::min(readerControlsHeight, std::max(1., screen.height() - 16.));
    return RectF(screen.center().x() - width * .5, screen.bottom() - height - 10., width, height);
}

inline int readerTempoAt(const RectF& track, double x)
{
    if (!track.isValid()) return 100;
    const double fraction = std::clamp((x - track.left()) / track.width(), 0., 1.);
    return 25 + int(std::lround(fraction * 35.)) * 5;
}
inline double readerRetimedSeconds(double seconds, int previous, int next)
{
    return seconds * double(previous) / double(next);
}

struct ReaderPageLayout {
    std::vector<RectF> pages;
    RectF document;
    ReaderAxis axis = ReaderAxis::Vertical;

    size_t firstAt(const PointF& point) const
    {
        return size_t(std::lower_bound(pages.begin(), pages.end(), point, [&](const RectF& page, const PointF& p) {
            return axis == ReaderAxis::Vertical ? page.bottom() <= p.y() : page.right() <= p.x();
        }) - pages.begin());
    }
};

inline ReaderPageLayout layoutReaderPages(std::span<const SizeF> sizes, ReaderAxis axis)
{
    ReaderPageLayout layout;
    layout.axis = axis;
    double cross = 0.;
    for (const auto& size : sizes) cross = std::max(cross, axis == ReaderAxis::Vertical ? size.width() : size.height());
    double offset = 0.;
    for (const auto& size : sizes) {
        const RectF bounds(axis == ReaderAxis::Vertical ? PointF((cross - size.width()) / 2., offset)
                                                       : PointF(offset, (cross - size.height()) / 2.), size);
        layout.pages.push_back(bounds);
        layout.document = layout.document.isValid() ? layout.document.united(bounds) : bounds;
        offset += (axis == ReaderAxis::Vertical ? size.height() : size.width()) + readerPageGap;
    }
    return layout;
}

inline double readerFitScale(const RectF& canvas, const SizeF& page, ReaderAxis axis)
{
    if (!canvas.isValid() || page.width() <= 0. || page.height() <= 0.) return 1.;
    const double horizontal = std::max(1., canvas.width() - 2. * readerMargin) / page.width();
    const double vertical = std::max(1., canvas.height() - 2. * readerMargin) / page.height();
    // Portrait vertical reading fits the music to the phone width. Horizontal
    // paging shows a complete sheet by default; landscape never blows the
    // sheet up to a huge, unusable width.
    return axis == ReaderAxis::Vertical && canvas.height() >= canvas.width()
           ? horizontal : std::min(horizontal, vertical);
}

inline PointF readerOrigin(const RectF& canvas, const RectF& document, double scale, ReaderAxis axis)
{
    const double x = axis == ReaderAxis::Vertical
                     ? std::max(readerMargin, (canvas.width() - document.width() * scale) / 2.) : readerMargin;
    const double y = axis == ReaderAxis::Horizontal
                     ? std::max(readerMargin, (canvas.height() - document.height() * scale) / 2.) : readerMargin;
    return canvas.topLeft() + PointF(x,y);
}

inline PointF readerWheel(ReaderAxis axis, double dx, double dy)
{
    // A normal mouse wheel also pages horizontally if that mode is selected.
    return axis == ReaderAxis::Horizontal ? PointF(std::abs(dx) > .01 ? dx : dy, 0.)
                                          : PointF(0., std::abs(dy) > .01 ? dy : dx);
}
}
