// SPDX-License-Identifier: GPL-3.0-only
#include "../app/system_bars_viewport.h"
#include <cassert>
using namespace muse;using namespace muse::android;
int main(){
    const RectF landscape(0,0,1280,800),cutout(0,0,1200,800);
    SystemBarInsets hidden{1280,800,0,0,0,0},shown{1280,800,0,0,96,0};
    assert(systemBarsWorkspace(landscape,landscape,hidden)==landscape);
    assert(systemBarsWorkspace(landscape,cutout,shown)==RectF(0,0,1184,800));
    // Native animation tracks the real incoming inset; never subtract the
    // same-edge cutout and bar twice.
    auto current=hidden;
    for(int inset:{0,16,32,64,96,64,32,16,0}){
        auto next=hidden;next.right=inset;
        current=applyBarInsets(current,next,BarInsetsPhase::Progress,false);
        assert(systemBarsWorkspace(landscape,landscape,current).width()==1280-inset);
    }
    assert(applyBarInsets(hidden,shown,BarInsetsPhase::Target,false)==hidden);
    current=applyBarInsets(hidden,shown,BarInsetsPhase::Target,true);
    assert(current==shown);
    assert(applyBarInsets(current,hidden,BarInsetsPhase::Progress,true)==shown);
    assert(applyBarInsets(current,hidden,BarInsetsPhase::Target,true)==shown);
    assert(applyBarInsets(current,hidden,BarInsetsPhase::Stable,true)==hidden);
    const RectF portrait(0,0,800,1280);
    assert(systemBarsWorkspace(portrait,portrait,{800,1280,0,20,0,60})==RectF(0,20,800,1200));
    assert(systemBarsWorkspace(portrait,portrait,shown)==portrait);
    assert(systemBarsWorkspace(landscape,landscape,{1280,800,80,0,0,0})==RectF(80,0,1200,800));
}
