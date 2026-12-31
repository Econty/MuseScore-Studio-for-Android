// SPDX-License-Identifier: GPL-3.0-only
#include "../app/splash_cutout_layout.h"
#include <cassert>
using namespace muse;using namespace muse::android;
int main(){
    const RectF full(0,0,1280,800);
    auto base=makeSplashForeground(full,{},4);
    const RectF left(0,250,150,160),right(1190,340,90,200);
    auto adaptive=makeSplashForeground(full,{left},4);
    for(const auto& row:{adaptive.layout.logo,adaptive.layout.creditBox,adaptive.layout.progress,adaptive.layout.web,adaptive.layout.github})
        assert(!cutoutOverlap(adaptive.physical(row),left.padded(4.)));
    assert(adaptive.physical(adaptive.layout.web)==base.physical(base.layout.web));
    auto rightFit=makeSplashForeground(full,{right},4);
    assert(rightFit.physical(rightFit.layout.logo)==base.physical(base.layout.logo));
    const RectF portrait(0,0,720,1080),notch(310,0,100,72);
    auto top=makeSplashForeground(portrait,{notch},4);
    for(const auto& row:{top.layout.logo,top.layout.creditBox,top.layout.progress,top.layout.web,top.layout.github})
        assert(!cutoutOverlap(top.physical(row),notch.padded(4.)));
    auto decorative=makeSplashForeground(RectF(80,0,1200,800),{},4);
    const auto hit=decorative.physical(decorative.layout.web).center();
    assert(decorative.layout.web.contains(decorative.design(hit)));
    assert(decorative.origin==PointF(80,0));
    // Dense actual path bands must not freeze launch on a crowded cutout.
    std::vector<RectF> crowded;
    for(int y=0;y<512;++y)crowded.emplace_back(0.,double(y),800.,1.);
    auto bounded=makeSplashForeground(full,crowded,4);
    if(bounded.valid)for(const auto& row:{bounded.layout.logo,bounded.layout.creditBox,bounded.layout.progress,bounded.layout.web,bounded.layout.github})
        for(const auto& cut:crowded)assert(!cutoutOverlap(bounded.physical(row),cut.padded(4.)));
    assert(!makeSplashForeground(full,{full},4).valid);
}
