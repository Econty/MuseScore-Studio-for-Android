// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "editor_controls.h"
#include "interface_preferences.h"

namespace muse::android {
// Studio's PropertyResetButton.qml and StyleResetButton.qml both use the
// MuseScore UNDO glyph (U+EF19), without a button background. The larger
// common touch slot keeps the 18-unit glyph identical on all screen sizes.
inline constexpr double resetArrowWidth = 28.;

inline void drawResetArrow(draw::Painter& painter, std::vector<EditorButton>& buttons,
                           const RectF& bounds, Action action, int argument, bool modified,
                           const RectF& clip = {})
{
    iconButton(painter, buttons, bounds, ui::IconCode::Code::UNDO, action, argument,
               false, modified, clip, uiText(u"Reset to default"));
}
}
