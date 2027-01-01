// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "effect_knob_geometry.h"
#include "form_controls.h"
#include "window_theme.h"
#include <numbers>
namespace muse::android {
// Shared hardware-inspired control: 270-degree scale, readable indicator,
// restrained accent ring, circular cap and separate editable value readout.
inline void drawEffectKnob(draw::Painter& painter,const RectF& knob,double fraction,bool enabled,bool active)
{
    using namespace draw;
    if(!knob.isValid())return;
    const PointF c=knob.center();
    const double r=std::min(knob.width(),knob.height())*.5-5.;
    if(r<=4.)return;
    constexpr double start=-std::numbers::pi*.75;
    constexpr double sweep=std::numbers::pi*1.5;
    const auto point=[&](double angle,double radius) {
        return PointF(c.x()+std::sin(angle)*radius,c.y()-std::cos(angle)*radius);
    };
    painter.save();
    painter.setNoPen();painter.setBrush(windowTheme::stroke);
    painter.drawEllipse(RectF(c.x()-r,c.y()-r,r*2.,r*2.));
    const double cap=r-5.;
    painter.setBrush(windowTheme::background);
    painter.drawEllipse(RectF(c.x()-cap,c.y()-cap,cap*2.,cap*2.));
    const double ring=r+2.;
    constexpr int ticks=27;
    fraction=std::clamp(fraction,0.,1.);
    for(int i=0;i<=ticks;++i) {
        const double t=double(i)/ticks,angle=start+sweep*t;
        painter.setPen(Pen(enabled&&t<=fraction?windowTheme::link:windowTheme::stroke,i%9==0?2.:1.3));
        painter.drawLine(point(angle,ring),point(angle,ring+(i%9==0?4.:2.)));
    }
    const double angle=start+sweep*fraction;
    painter.setPen(Pen(enabled?windowTheme::title:windowTheme::disabled,active?3.:2.4));
    painter.drawLine(point(angle,cap*.4),point(angle,cap*.82));
    painter.restore();
}
}
