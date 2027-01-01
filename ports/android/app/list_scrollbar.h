// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "editor_controls.h"
#include "scrollbar_geometry.h"
#include "window_theme.h"

namespace muse::android {
// A quiet neutral pill, not an accent-colored strip. The standard interface
// color mapper adapts the neutral foreground to dark and high-contrast themes.
inline void drawListScrollBar(draw::Painter& painter, const RectF& viewport, double contentHeight, double scroll, std::vector<EditorButton>* buttons = nullptr)
{
    const auto geometry = listScrollGeometry(viewport, contentHeight, scroll);
    if (!geometry.valid()) return;
    windowTheme::fill(painter, geometry.thumb, windowTheme::withAlpha(windowTheme::scrollbar,168), windowTheme::Shape::Track);
    if (buttons) buttons->push_back({ geometry.hit, Action::BlockInput, 0, {}, false, geometry.contentDelta(1.) });
}
}
