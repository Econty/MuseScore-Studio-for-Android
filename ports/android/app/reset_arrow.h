// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "editor_controls.h"
#include "interface_preferences.h"
#include "form_controls.h"

namespace muse::android {
// Studio's PropertyResetButton.qml and StyleResetButton.qml both use the
// MuseScore UNDO glyph (U+EF19), without a button background. The larger
// common touch slot keeps the 18-unit glyph identical on all screen sizes.
inline constexpr double resetArrowWidth = 28.;
inline constexpr auto resetArrowGlyph = ui::IconCode::Code::UNDO;

inline void drawResetArrow(draw::Painter& painter, std::vector<EditorButton>& buttons,
                           const RectF& bounds, Action action, int argument, bool modified,
                           const RectF& clip = {})
{
    iconButton(painter, buttons, bounds, resetArrowGlyph, action, argument,
               false, modified, clip, uiText(u"Reset to default"));
}

// Dialog-wide reset uses the same glyph/disabled semantics as the small
// property arrow, with a quiet neutral action surface distinct from OK.
inline void drawResetButton(draw::Painter& painter, std::vector<EditorButton>& buttons,
                            const RectF& bounds, Action action, bool modified)
{
    if(!bounds.isValid())return;
    windowTheme::fill(painter,bounds,modified?windowTheme::secondary:windowTheme::background);
    const auto title=uiText(u"Reset");
    const RectF glyph(bounds.left()+3.,bounds.top(),resetArrowWidth,bounds.height());
    drawEditorIcon(painter,glyph,resetArrowGlyph,modified);
    drawFormText(painter,bounds.adjusted(resetArrowWidth+3.,0.,-5.,0.),title,modified);
    if(modified)buttons.push_back({bounds,action,0,uiText(u"Reset to default")});
}
}
