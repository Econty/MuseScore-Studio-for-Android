// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>

namespace muse::android {
// Same geometry and visibility rules for every horizontally scrolling toolbar.
// Fade only toward content that is genuinely outside the viewport.
struct HorizontalOverflowFade {
    double width = 0., left = 0., right = 0.;
};
inline HorizontalOverflowFade horizontalOverflowFade(double viewportWidth,double contentWidth,double scroll)
{
    HorizontalOverflowFade result;
    if(viewportWidth<=0.||contentWidth<=viewportWidth)return result;
    const double overflow=std::max(0.,contentWidth-viewportWidth);
    const double offset=std::clamp(std::isfinite(scroll)?scroll:0.,0.,overflow);
    result.width=std::min(42.,viewportWidth/4.);
    result.left=std::clamp(offset/14.,0.,1.);
    result.right=std::clamp((overflow-offset)/14.,0.,1.);
    return result;
}
inline int horizontalOverflowDissolveAlpha(double strength,double distance)
{
    const double t=1.-std::clamp(distance,0.,1.);
    return int(std::lround(255.*std::clamp(strength,0.,1.)*t*t*(3.-2.*t)));
}
}
