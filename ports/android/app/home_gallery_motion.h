// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace muse::android {
// One shared presentation timeline for touch and mouse. Layout slots remain
// logical, so lift/shadow/reflow never changes hit tests or persistence.
inline double galleryMotionEase(double elapsed,double duration)
{
    const double t=std::clamp(elapsed/duration,0.,1.);
    return t*t*(3.-2.*t);
}
inline double galleryLiftAmount(double elapsed,bool reducedMotion)
{return reducedMotion?0.:galleryMotionEase(elapsed,135.);}
inline double gallerySettleAmount(double elapsed,bool reducedMotion)
{return reducedMotion?1.:galleryMotionEase(elapsed,210.);}
inline double galleryNeighborAmount(double elapsed,bool reducedMotion)
{return reducedMotion?1.:galleryMotionEase(elapsed,180.);}
inline double galleryLiftScale(double amount){return 1.+.045*amount;}
struct GalleryMotionRect { double x,y,w,h; };
inline GalleryMotionRect galleryLiftedBounds(GalleryMotionRect base,double originX,double originY,double pointerX,double pointerY,double lift)
{
    const double scale=galleryLiftScale(lift);
    return {pointerX+(base.x-originX)*scale,pointerY+(base.y-originY)*scale,base.w*scale,base.h*scale};
}
inline GalleryMotionRect gallerySettledBounds(GalleryMotionRect from,GalleryMotionRect to,double amount)
{
    const auto lerp=[&](double a,double b){return a+(b-a)*amount;};
    return {lerp(from.x,to.x),lerp(from.y,to.y),lerp(from.w,to.w),lerp(from.h,to.h)};
}
// The anchor is rank zero; six visible surfaces are enough to communicate
// even a very large selection. Extra cards converge beneath the back card.
inline constexpr unsigned galleryDeckMaxDepth=5;
inline unsigned galleryDeckDepth(unsigned rank){return std::min(rank,galleryDeckMaxDepth);}
// A card deck deliberately gathers and fans in a visible, staggered
// sequence. Quintic easing has zero velocity AND acceleration at both ends.
inline double galleryDeckEase(double elapsed,double duration)
{
    const double t=std::clamp(elapsed/duration,0.,1.);
    return t*t*t*(t*(6.*t-15.)+10.);
}
inline double galleryGatherDelay(unsigned rank){return rank?105.*galleryDeckDepth(rank):0.;}
inline double galleryGatherSpan(unsigned rank){return rank?480.:330.;}
inline double galleryGatherAmount(double elapsed,unsigned rank,bool reducedMotion)
{return reducedMotion?1.:galleryDeckEase(elapsed-galleryGatherDelay(rank),galleryGatherSpan(rank));}
inline double galleryFanDelay(unsigned rank){return 95.*galleryDeckDepth(rank);}
inline double galleryFanAmount(double elapsed,unsigned rank,bool reducedMotion)
{return reducedMotion?1.:galleryDeckEase(elapsed-galleryFanDelay(rank),480.);}
inline double galleryGatherDurationForRank(unsigned rank){return galleryGatherDelay(rank)+galleryGatherSpan(rank);}
inline double galleryFanDurationForRank(unsigned rank){return galleryFanDelay(rank)+480.;}
inline constexpr double galleryGatherDuration=1005.,galleryFanDuration=955.;
inline double galleryDeckFollow(double current,double desired,double elapsed,unsigned rank,bool reducedMotion)
{
    if(!rank||reducedMotion)return desired;
    // An exponential time-based trailing response, independent of frame rate.
    // The maximum time constant is 78 ms; a stopped finger converges exactly.
    const double tau=28.+10.*galleryDeckDepth(rank);
    const double d=desired-current;
    if(std::abs(d)<.05)return desired;
    return current+d*(1.-std::exp(-std::max(0.,elapsed)/tau));
}
// A cascade of damped followers: rank n tracks rank n-1, not the finger.
// Solve the equal-time-constant first-order chain analytically for a held
// pointer sample. This makes motion independent of display refresh rate.
struct GalleryDeckPoint {double x=0.,y=0.;};
struct GalleryDeckChain {
    std::array<GalleryDeckPoint,galleryDeckMaxDepth+1> position{};
    std::array<double,galleryDeckMaxDepth+1> angle{};
    void reset(GalleryDeckPoint p){position.fill(p);angle.fill(0.);}
};
inline GalleryDeckPoint galleryChainLimit(GalleryDeckPoint p,GalleryDeckPoint pivot,double limit)
{
    const double x=p.x-pivot.x,y=p.y-pivot.y,d=std::hypot(x,y);
    if(d<=limit||d==0.)return p;
    return {pivot.x+x*limit/d,pivot.y+y*limit/d};
}
inline double galleryDeckRestTilt(unsigned depth){return depth?(depth%2?1.:-1.)*std::min(3.2,1.25+.4*depth):0.;}
inline void galleryAdvanceChain(GalleryDeckChain& chain,GalleryDeckPoint pointer,double elapsed,bool reducedMotion)
{
    if(reducedMotion){chain.reset(pointer);return;}
    const auto previous=chain.position;
    // An intentionally visible inertial tail: normal finger motion can
    // separate successive full-size sheets by a substantial distance.
    const double dt=std::clamp(elapsed,0.,1000.),u=dt/150.,decay=std::exp(-u);
    chain.position[0]=pointer;chain.angle[0]=0.;
    for(unsigned i=1;i<=galleryDeckMaxDepth;++i){
        GalleryDeckPoint p=pointer;double weight=decay;
        for(unsigned k=0;k<i;++k){
            p.x+=weight*(previous[i-k].x-pointer.x);p.y+=weight*(previous[i-k].y-pointer.y);
            weight*=u/double(k+1);
        }
        // Safety cap only engages on a large pointer discontinuity, not
        // ordinary motion. Both per-link and total tail length are bounded.
        p=galleryChainLimit(p,pointer,320.);
        p=galleryChainLimit(p,chain.position[i-1],104.);
        const double dx=chain.position[i-1].x-p.x,dy=chain.position[i-1].y-p.y;
        if(chain.position[i-1].x==pointer.x&&chain.position[i-1].y==pointer.y&&std::hypot(p.x-pointer.x,p.y-pointer.y)<.05)p=pointer;
        chain.position[i]=p;
        const double vx=dt>0.?(p.x-previous[i].x)/dt:0.,vy=dt>0.?(p.y-previous[i].y)/dt:0.;
        const double curve=(dx*vy-dy*vx)*.22;
        const double target=std::clamp(galleryDeckRestTilt(i)+dx*.075+curve,-8.,8.);
        chain.angle[i]=std::clamp(chain.angle[i]+(target-chain.angle[i])*(1.-std::exp(-dt/92.)),-8.,8.);
        if(std::abs(chain.angle[i]-target)<.025)chain.angle[i]=target;
    }
}
inline GalleryMotionRect galleryDeckTarget(GalleryMotionRect anchor,unsigned rank)
{
    const auto depth=galleryDeckDepth(rank);
    // Preserve the actual paper/card size for every rank; offset only.
    const double step=std::clamp(std::min(anchor.w,anchor.h)*.035,3.,7.);
    return {anchor.x+step*depth,anchor.y+step*.78*depth,anchor.w,anchor.h};
}
// Group dragging morphs ONLY the selected backing/captions into a sheet.
// The visible paper remains 100% of the thumbnail's normal dimensions.
inline constexpr double galleryCompactScale=1.;
inline GalleryMotionRect galleryCompactAnchor(GalleryMotionRect normal,double paperCenterY,double pointerX,double pointerY)
{
    return {pointerX-normal.w*galleryCompactScale/2.,pointerY-paperCenterY*galleryCompactScale,
            normal.w*galleryCompactScale,normal.h*galleryCompactScale};
}
inline GalleryMotionRect galleryCompactSurface(GalleryMotionRect full,GalleryMotionRect paper,double compactness)
{
    // Two logical units of soft edge around the sheet, no caption backdrop.
    const double edge=2.;
    const GalleryMotionRect sheet{paper.x-edge,paper.y-edge,paper.w+2.*edge,paper.h+2.*edge};
    return gallerySettledBounds(full,sheet,std::clamp(compactness,0.,1.));
}
inline double galleryCaptionOpacity(double compactness)
{return 1.-galleryMotionEase(compactness,.85);}
inline double galleryCompactAmount(double initial,double progress,bool compact)
{return std::clamp(initial+(double(compact)-initial)*progress,0.,1.);}
inline bool galleryDeckPaintCard(unsigned rank,double gather,bool settling)
{return settling||rank<=galleryDeckMaxDepth||gather<1.;}
inline bool galleryDeckDetailedCard(unsigned rank,bool settling,double fan)
{
    // A small/ordinary group keeps every moving thumbnail. Large groups
    // retain at most sixteen detailed cards during gathering; other cards
    // use their cheap paper silhouette until they fan back into the grid.
    return rank<16||(settling&&fan>.32);
}
inline int galleryEdgeScrollDirection(double top,double bottom,double position,double offset,double maxOffset)
{
    if(position<top||position>bottom||std::min(position-top,bottom-position)>=25.)return 0;
    return position<(top+bottom)/2.?(offset>0.?-1:0):(offset<maxOffset?1:0);
}
enum class GalleryHoldAction { SelectRange, Reorder };
inline GalleryHoldAction galleryHoldAction(bool alreadySelected)
{return alreadySelected?GalleryHoldAction::Reorder:GalleryHoldAction::SelectRange;}
}
