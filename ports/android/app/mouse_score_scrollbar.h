// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include "draw/types/geometry.h"
namespace muse::android {
struct MouseScoreRail {
    RectF bounds,thumb;
    bool vertical=false;
    double overflow=0.,travel=0.;
    bool valid() const {return travel>0.&&thumb.isValid();}
    double coordinate(PointF p) const {return vertical?p.y():p.x();}
    double thumbStart() const {return vertical?thumb.top():thumb.left();}
    double thumbLength() const {return vertical?thumb.height():thumb.width();}
    double trackStart() const {return (vertical?bounds.top():bounds.left())+4.;}
    double panAt(PointF p,double grab) const {
        return valid()?-overflow*std::clamp((coordinate(p)-grab-trackStart())/travel,0.,1.):0.;
    }
};
inline MouseScoreRail mouseScoreRail(const RectF& viewport,double minimum,double pan,bool vertical)
{
    MouseScoreRail r;r.vertical=vertical;r.overflow=-minimum;
    if(!viewport.isValid()||r.overflow<=0.)return r;
    const double length=(vertical?viewport.height():viewport.width())-14.;
    if(length<=38.)return r;
    r.bounds=vertical?RectF(viewport.right()-14.,viewport.top(),14.,length):
        RectF(viewport.left(),viewport.bottom()-14.,length,14.);
    const double available=length-8.;
    const double viewportLength=vertical?viewport.height():viewport.width();
    const double thumb=std::min(available,std::max(30.,available*viewportLength/(viewportLength+r.overflow)));
    r.travel=available-thumb;
    if(r.travel<=0.)return r;
    const double along=r.trackStart()+r.travel*std::clamp(-pan/r.overflow,0.,1.);
    r.thumb=vertical?RectF(r.bounds.right()-12.,along,10.,thumb):
        RectF(along,r.bounds.bottom()-12.,thumb,10.);
    return r;
}
}
