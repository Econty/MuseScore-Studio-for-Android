// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>
#include "draw/types/geometry.h"
namespace muse::android {
inline bool cutoutOverlap(const RectF& a,const RectF& b)
{
    return a.left()<b.right()&&a.right()>b.left()&&a.top()<b.bottom()&&a.bottom()>b.top();
}
// In physical screen coordinates. Each result retains the row's height and
// original y; all ordinary rows are exactly unchanged. Obstacles can be
// camera bounds + padding, waterfall edges, or already reserved siblings.
inline std::vector<RectF> cutoutRowIntervals(const RectF& row,const std::vector<RectF>& obstacles)
{
    std::vector<RectF> spans;
    if(!row.isValid())return spans;
    // Complex contours arrive as conservative, overlapping scan bands.
    // Subtract their union projected over the complete control height,
    // not the bounding box of the entire camera. O(n log n) with no
    // allocation per band; keep independent gaps between multiple holes.
    std::vector<std::pair<double,double>> blocked;
    for(const auto& obstacle:obstacles)if(cutoutOverlap(row,obstacle))
        blocked.emplace_back(std::max(row.left(),obstacle.left()),std::min(row.right(),obstacle.right()));
    if(blocked.empty())return {row};
    std::sort(blocked.begin(),blocked.end());
    double cursor=row.left();
    for(const auto& [left,right]:blocked){
        if(left>cursor)spans.emplace_back(cursor,row.top(),left-cursor,row.height());
        cursor=std::max(cursor,right);
    }
    if(cursor<row.right())spans.emplace_back(cursor,row.top(),row.right()-cursor,row.height());
    return spans;
}
// Extra scroll runway on both sides keeps a covered first/last row reachable.
// No contour intersection means exact baseline content and offset.
struct CutoutScrollPadding {
    double leading=0.,trailing=0.;
    double total() const { return leading+trailing; }
};
inline CutoutScrollPadding cutoutScrollPadding(const RectF& viewport,
                                               const std::vector<RectF>& obstacles,double rowHeight)
{
    if(!viewport.isValid()||rowHeight<=0.)return {};
    double top=viewport.bottom(),bottom=viewport.top();
    for(const auto& obstacle:obstacles)if(cutoutOverlap(obstacle,viewport)){
        top=std::min(top,std::max(obstacle.top(),viewport.top()));
        bottom=std::max(bottom,std::min(obstacle.bottom(),viewport.bottom()));
    }
    if(bottom<=top)return {};
    // First entries otherwise can only scroll up into a top-edge camera.
    const auto leading=top<viewport.top()+rowHeight?bottom-viewport.top():0.;
    return {leading,std::min(viewport.height(),bottom-top)+rowHeight};
}
inline RectF fitCutoutRow(const RectF& preferred,const std::vector<RectF>& obstacles,double minWidth)
{
    const auto spans=cutoutRowIntervals(preferred,obstacles);
    RectF chosen;
    for(const auto& span:spans)if(span.width()>=minWidth&&span.width()>chosen.width())chosen=span;
    return chosen;
}
struct CutoutRowControl { RectF preferred; double minWidth=0.; };
struct CutoutRowResult { std::vector<RectF> slots; std::vector<size_t> overflow; };
// A semantic row is allocated in two passes: unaffected siblings reserve
// their exact baseline placement first, then blocked siblings are placed
// in remaining intervals. Never trespass into an unaffected element; the
// caller must wrap/scroll controls with no space, not merely drop them.
inline CutoutRowResult flowCutoutRow(const RectF& row,const std::vector<CutoutRowControl>& controls,
                                    const std::vector<RectF>& obstacles,double gap=0.)
{
    CutoutRowResult result;result.slots.resize(controls.size());
    auto reserved=obstacles;std::vector<size_t> pending;
    for(size_t i=0;i<controls.size();++i) {
        const auto& r=controls[i].preferred;
        if(!r.isValid()||std::any_of(obstacles.begin(),obstacles.end(),[&](const auto& cut){return cutoutOverlap(r,cut);}))
            pending.push_back(i);
        else {result.slots[i]=r;reserved.push_back(r.padded(gap*.5));}
    }
    // If no camera intersects the row, retain baseline even where controls
    // are intentionally layered (e.g. checked icons inside a row).
    if(pending.empty())return result;
    for(size_t i:pending) {
        const auto& control=controls[i];const auto& preferred=control.preferred;
        if(!preferred.isValid()){result.overflow.push_back(i);continue;}
        RectF lane(row.left(),preferred.top(),row.width(),preferred.height());
        RectF best;double distance=std::numeric_limits<double>::infinity();
        for(const auto& span:cutoutRowIntervals(lane,reserved)) {
            const double width=std::min(preferred.width(),span.width());
            if(width<control.minWidth||width<=0.)continue;
            const double x=std::clamp(preferred.left(),span.left(),span.right()-width);
            const double displacement=std::abs(x-preferred.left());
            // A full-width slot always wins over a nearby truncated control.
            // Among equally wide candidates choose the nearest baseline.
            if(!best.isValid()||width>best.width()+1.e-7||(std::abs(width-best.width())<=1.e-7&&displacement<distance)){
                distance=displacement;best=RectF(x,preferred.top(),width,preferred.height());
            }
        }
        if(best.isValid()){result.slots[i]=best;reserved.push_back(best.padded(gap*.5));}
        else result.overflow.push_back(i);
    }
    return result;
}
// When the fixed, unaffected siblings make a complete layout impossible,
// try a compact ordered allocation. Only use if *every* real sibling fits.
// No control is dropped to make another one visible. Scrollable/offscreen
// rows keep their original allocation instead of being compacted.
inline std::vector<RectF> packCutoutRow(const RectF& row,const std::vector<CutoutRowControl>& controls,
                                       const std::vector<RectF>& obstacles,double gap=0.)
{
    for(const auto& c:controls)if(c.preferred.isValid()){
        const auto& r=c.preferred;
        if(r.left()<row.left()-.1||r.right()>row.right()+.1
           ||r.top()<row.top()-.1||r.top()>=row.bottom()||r.bottom()<=row.top()
           ||r.bottom()>row.bottom()+row.height()*.2)return {};
    }
    const auto spans=cutoutRowIntervals(row,obstacles);
    auto attempt=[&](double scale){
        std::vector<RectF> result(controls.size());
        size_t lane=0;double x=spans.empty()?0.:spans[0].left();
        for(size_t i=0;i<controls.size();++i){
            const auto& c=controls[i];if(!c.preferred.isValid())continue;
            const double w=std::clamp(c.preferred.width()*scale,std::min(c.minWidth,c.preferred.width()),c.preferred.width());
            while(lane<spans.size()&&x+w>spans[lane].right()+1.e-7){++lane;if(lane<spans.size())x=spans[lane].left();}
            if(lane>=spans.size())return std::vector<RectF>{};
            result[i]=RectF(x,c.preferred.top(),w,c.preferred.height());
            x+=w+gap;
        }
        return result;
    };
    auto best=attempt(0.);
    if(best.empty())return best;
    double low=0.,high=1.;
    for(int i=0;i<12;++i){
        const double scale=(low+high)*.5;
        auto plan=attempt(scale);
        if(plan.empty())high=scale;
        else{low=scale;best=std::move(plan);}
    }
    return best;
}
}
