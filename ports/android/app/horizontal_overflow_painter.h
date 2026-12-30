// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "horizontal_overflow_fade.h"
#include "draw/painter.h"

namespace muse::android {
inline void paintHorizontalOverflowDissolve(draw::Painter& painter,const RectF& viewport,double contentWidth,double scroll,const draw::Color& background)
{
    const auto fade=horizontalOverflowFade(viewport.width(),contentWidth,scroll);
    if(fade.width<=0.)return;
    // Blend hidden content back into its own themed toolbar background.
    // The longer 42 dp curve places no actual scrollbar over the controls.
    constexpr int bands=40;
    const double step=fade.width/bands;
    auto edge=[&](bool right,double strength) {
        if(strength<=0.)return;
        for(int i=0;i<bands;++i) {
            auto color=background;
            color.setAlpha(horizontalOverflowDissolveAlpha(strength,(i+.5)/bands));
            const double x=right?viewport.right()-(i+1)*step:viewport.left()+i*step;
            painter.fillRect(RectF(x,viewport.top(),step+.05,viewport.height()),color);
        }
    };
    painter.save();painter.setClipRect(viewport);
    edge(false,fade.left);edge(true,fade.right);
    painter.restore();
}
}
