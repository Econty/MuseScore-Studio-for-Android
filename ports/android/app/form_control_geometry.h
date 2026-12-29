// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include "draw/types/geometry.h"

namespace muse::android {
struct FormStepperRects {
    RectF decrease, value, increase;
};
inline constexpr double formStepGap = 2.;
inline constexpr double formStepButtonWidth = 30.;
// Same three independent full-height targets on a phone, tablet and desktop.
// A narrower field changes proportions only, never the control type.
inline FormStepperRects formStepperRects(const RectF& bounds)
{
    if (!bounds.isValid()) return {};
    const double gap = std::min(formStepGap, bounds.width()*.025);
    const double side = std::min(formStepButtonWidth, bounds.width()*.24);
    return { RectF(bounds.left(),bounds.top(),side,bounds.height()),
             bounds.adjusted(side+gap,0.,-side-gap,0.),
             RectF(bounds.right()-side,bounds.top(),side,bounds.height()) };
}
struct FormFieldRects {
    RectF text, trailing;
};
inline FormFieldRects formFieldRects(const RectF& bounds, bool affordance)
{
    if (!bounds.isValid()) return {};
    const double end = affordance ? std::min(20., bounds.width()*.25) : 0.;
    const double inset = std::min(4., bounds.width()*.05);
    return { bounds.adjusted(inset,0.,-end-inset,0.),
             affordance ? RectF(bounds.right()-end,bounds.top(),end,bounds.height()) : RectF() };
}
inline RectF formRowField(const RectF& row, bool numeric)
{
    const double w = std::min(numeric ? 155. : 255., row.width()*(numeric ? .46 : .48));
    return { row.right()-w,row.top()+1.,w,std::max(0.,row.height()-2.) };
}
}
