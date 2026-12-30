// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include "draw/types/geometry.h"

namespace muse::android {
// An IME translates, never resizes, the logical workspace. Both drawing and
// pointer conversion use the same physical translation.
inline double imeVisibleBottom(double height, double occlusion)
{
    if(!std::isfinite(height)||height<=0.)return 0.;
    return height-std::clamp(std::isfinite(occlusion)?occlusion:0.,0.,height);
}

inline double imePanForFocus(double height,double occlusion,const RectF& focus,double reserveTop=0.,double margin=6.)
{
    if(occlusion<=0.||!focus.isValid()||!std::isfinite(focus.top())||!std::isfinite(focus.bottom()))return 0.;
    const double bottom=imeVisibleBottom(height,occlusion);
    margin=std::min(margin,bottom/4.);
    const double wanted=std::max(0.,focus.bottom()+margin-bottom);
    // Keep the focused rectangle's top (or the pinned inline controls) reachable
    // even on an unusually short landscape window. Long fields scroll internally.
    const double maxPan=std::max(0.,focus.top()-std::max(0.,reserveTop)-margin);
    return std::clamp(wanted,0.,maxPan);
}

inline RectF imeFitDialog(const RectF& original,double height,double occlusion,double margin=6.)
{
    if(occlusion<=0.||!original.isValid())return original;
    const auto visible=imeVisibleBottom(height,occlusion);
    margin=std::min(margin,visible/4.);
    // Do not change the stored DialogWindow geometry. The compact rendering
    // exists only for this IME frame and the text field scrolls to the caret.
    const double fit=std::max(1.,visible-2.*margin);
    const double fittedHeight=std::min(original.height(),fit);
    const double top=std::clamp(original.top(),margin,std::max(margin,height-fittedHeight-margin));
    return RectF(original.left(),top,original.width(),fittedHeight);
}

inline PointF imeLogicalPoint(double physicalX,double physicalY,double density,double pan,double workspaceDensity)
{
    return PointF(physicalX/density,(physicalY+pan*workspaceDensity)/density);
}
}
