// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "splash_scene.h"
#include "cutout_flow.h"
namespace muse::android {
struct SplashForeground {
    splash::Layout layout;
    PointF origin;
    bool valid=true;
    RectF physical(splash::Box b) const
    {
        return RectF(origin.x()+b.x*layout.scale,origin.y()+b.y*layout.scale,b.w*layout.scale,b.h*layout.scale);
    }
    splash::Vec design(PointF physical) const
    {
        return layout.design(float(physical.x()-origin.x()),float(physical.y()-origin.y()));
    }
};
inline RectF splashRect(splash::Box b){return RectF(b.x,b.y,b.w,b.h);}
inline splash::Box splashBox(const RectF& r){return {float(r.x()),float(r.y()),float(r.width()),float(r.height())};}
inline SplashForeground makeSplashForeground(const RectF& workspace,const std::vector<RectF>& obstacles,double paddingPixels)
{
    SplashForeground result{splash::layoutFor(float(std::max(1.,workspace.width())),float(std::max(1.,workspace.height()))),workspace.topLeft()};
    if(!workspace.isValid()){result.valid=false;return result;}
    if(obstacles.empty())return result;
    auto& l=result.layout;
    const double scale=l.scale;
    std::vector<RectF> cuts;
    for(const auto& c:obstacles){
        auto physical=c.padded(std::max(0.,paddingPixels)).intersected(workspace);
        if(physical.isValid())cuts.push_back(physical.translated(-workspace.topLeft()).scaled(SizeF(1./scale,1./scale)));
    }
    if(cuts.empty())return result;
    auto fit=[&](const RectF& row){
        return fitCutoutRow(row,cuts,std::min(row.width(),std::max(50.,row.width()*.46)));
    };
    bool failed=false;
    // Fit each semantic foreground row, not the decorative ribbons or
    // viewport, and preserve brand aspect ratio. An unaffected row keeps
    // precisely its original coordinates and scale.
    const auto logo=splashRect(l.logo),logoFit=fit(logo);
    if(!logoFit.isValid())failed=true;
    else if(logoFit!=logo){
        const float ratio=float(logoFit.width()/logo.width());
        l.brandScale*=ratio;
        l.brand={float(logoFit.left())+14*l.brandScale,float(logoFit.top())+7*l.brandScale};
        l.logo={l.brand.x-14*l.brandScale,l.brand.y-7*l.brandScale,498*l.brandScale,99*l.brandScale};
        l.brandContent={l.brand.x+3*l.brandScale,l.brand.y+8*l.brandScale,461*l.brandScale,68.5f*l.brandScale};
    }
    const auto credit=splashRect(l.creditBox),creditFit=fit(credit);
    if(!creditFit.isValid())failed=true;
    else if(creditFit!=credit){
        l.creditBox=splashBox(creditFit);l.credit={l.creditBox.x,l.creditBox.y+l.creditBox.h};
        l.creditScale*=float(std::min(1.,creditFit.width()/credit.width()));
    }
    const auto progress=splashRect(l.progress),progressFit=fit(progress);
    if(!progressFit.isValid())failed=true;
    else if(progressFit!=progress){
        l.progress=splashBox(progressFit);
        l.metaScale*=float(std::min(1.,progressFit.width()/progress.width()));
    }
    const RectF links(l.web.x,l.web.y,l.github.x+l.github.w-l.web.x,std::max(l.web.h,l.github.h));
    const auto linksFit=fit(links);
    if(!linksFit.isValid())failed=true;
    else if(linksFit!=links){
        const float ratio=float(linksFit.width()/links.width());
        const auto adjust=[&](splash::Box box){return splash::Box{float(linksFit.left())+(box.x-l.web.x)*ratio,box.y,box.w*ratio,box.h*ratio};};
        const auto web=adjust(l.web),github=adjust(l.github);
        l.web=web;l.github=github;l.linksScale*=ratio;l.links={web.x,web.y};
    }
    if(!failed)return result;

    // Exceptional crowded contours: evaluate real safe strips and a
    // conservative central rectangle. Bounded even for 512 path bands,
    // never enumerate every edge-coordinate rectangle.
    std::vector<RectF> physicalCuts;
    double left=0.,top=0.,right=0.,bottom=0.;
    for(const auto& c:obstacles){
        const auto r=c.padded(std::max(0.,paddingPixels)).intersected(workspace);
        if(!r.isValid())continue;
        physicalCuts.push_back(r);
        const double distances[]={r.left()-workspace.left(),r.top()-workspace.top(),workspace.right()-r.right(),workspace.bottom()-r.bottom()};
        const auto edge=std::min_element(std::begin(distances),std::end(distances))-std::begin(distances);
        if(edge==0)left=std::max(left,r.right()-workspace.left());
        else if(edge==1)top=std::max(top,r.bottom()-workspace.top());
        else if(edge==2)right=std::max(right,workspace.right()-r.left());
        else bottom=std::max(bottom,workspace.bottom()-r.top());
    }
    RectF best;
    auto consider=[&](const RectF& r){
        if(r.isValid()&&r.width()*r.height()>best.width()*best.height()
            &&std::none_of(physicalCuts.begin(),physicalCuts.end(),[&](auto c){return cutoutOverlap(r,c);}))best=r;
    };
    consider(workspace.adjusted(left,top,-right,-bottom));
    for(const auto& strip:cutoutRowIntervals(workspace,physicalCuts))consider(strip);
    const RectF transposed(workspace.top(),workspace.left(),workspace.height(),workspace.width());
    std::vector<RectF> rotated;
    for(const auto& r:physicalCuts)rotated.emplace_back(r.top(),r.left(),r.height(),r.width());
    for(const auto& strip:cutoutRowIntervals(transposed,rotated))
        consider(RectF(strip.top(),strip.left(),strip.height(),strip.width()));
    if(best.isValid()&&best.width()>=120.&&best.height()>=100.)
        return {splash::layoutFor(float(best.width()),float(best.height())),best.topLeft(),true};
    // No safe actionable foreground: keep drawing the decorative ribbons
    // and defer labels/links instead of placing controls under the camera.
    result.valid=false;
    return result;
}
}
