// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include "window_theme.h"

namespace muse::android {
inline void drawListScrollBar(draw::Painter& painter, const RectF& viewport, double contentHeight, double scroll)
{
    const double overflow = contentHeight - viewport.height();
    if (!viewport.isValid() || overflow <= 0.) {
        return;
    }
    const double height = std::min(viewport.height(), std::max(8., viewport.height() * viewport.height() / contentHeight));
    const double top = viewport.top() + scroll / overflow * (viewport.height() - height);
    windowTheme::fill(painter, RectF(viewport.right() - 3., top, 3., height), draw::Color("#939DB0"), windowTheme::Shape::Track);
}
}
