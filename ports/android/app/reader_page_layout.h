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
inline constexpr double readerControlsHeight = 62.;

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
