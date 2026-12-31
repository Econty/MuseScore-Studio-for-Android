// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <functional>
#include <vector>
#include "draw/types/geometry.h"
namespace muse::android {
// Inputs are window-relative physical pixels from Android DisplayCutout.
// Decorative mode follows the platform safe insets. Adaptive chooses the
// greatest contiguous rectangle avoiding every real cutout bounding rect;
// controls never overlap a notch, including non-central/corner cutouts.
inline RectF cutoutWorkspace(const RectF& screen, const RectF& safe,
                            const std::vector<RectF>& bounds, bool adaptive)
{
    const auto fallback=screen.intersected(safe);
    if(!adaptive||bounds.empty()||!fallback.isValid())return fallback;
    std::vector<double> xs{screen.left(), screen.right()}, ys{screen.top(),screen.bottom()};
    std::vector<RectF> cuts;
    for(const auto& b:bounds) {
        const auto c=screen.intersected(b);
        if(!c.isValid())continue;
        cuts.push_back(c);xs.push_back(c.left());xs.push_back(c.right());
        ys.push_back(c.top());ys.push_back(c.bottom());
    }
    if(cuts.empty())return fallback;
    RectF best=fallback;
    for(auto l:xs)for(auto r:xs)for(auto t:ys)for(auto b:ys) {
        if(r<=l||b<=t)continue;
        const RectF candidate(l,t,r-l,b-t);
        // Do not claim extra workspace if the Android safe rectangle is
        // larger, or if the candidate would make a usable axis much smaller.
        if(candidate.width()<fallback.width()*.65 || candidate.height()<fallback.height()*.65
           ||candidate.width()*candidate.height()<=best.width()*best.height())continue;
        if(std::none_of(cuts.begin(),cuts.end(),[&](const RectF& cut){
            return l<cut.right()&&r>cut.left()&&t<cut.bottom()&&b>cut.top();
        }))best=candidate;
    }
    return best;
}
// Find an actual input-sized square outside the contiguous workspace,
// still on screen and outside every cutout. Prefer the upper/right edge.
inline RectF adaptiveCutoutControl(const RectF& screen,const RectF& workspace,
                                  const std::vector<RectF>& cuts,double density)
{
    if(cuts.empty()||density<=0.)return {};
    for(double side:{44.*density,36.*density}) {
        std::vector<double> xs{screen.left(),screen.right()-side,workspace.left()-side,workspace.right()};
        std::vector<double> ys{screen.top(),screen.bottom()-side,workspace.top()-side,workspace.bottom()};
        for(const auto& c:cuts){xs.push_back(c.left()-side);xs.push_back(c.right());ys.push_back(c.top()-side);ys.push_back(c.bottom());}
        std::sort(ys.begin(),ys.end());std::sort(xs.begin(),xs.end(),std::greater<double>());
        auto overlaps=[](const RectF& a,const RectF& b){
            return a.left()<b.right()&&a.right()>b.left()&&a.top()<b.bottom()&&a.bottom()>b.top();
        };
        for(double y:ys)for(double x:xs){
            RectF rect(x,y,side,side);
            if(x<screen.left()||y<screen.top()||rect.right()>screen.right()||rect.bottom()>screen.bottom()||overlaps(rect,workspace))continue;
            if(std::none_of(cuts.begin(),cuts.end(),[&](const RectF& cut){return overlaps(rect,cut);}))return rect;
        }
    }
    return {};
}
inline PointF cutoutLogicalPoint(PointF physical,const RectF& workspace,double density)
{return (physical-workspace.topLeft())/density;}
}
